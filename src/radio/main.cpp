// ESP-NOW Home — firmware "radio".
// Ponte tra i nodi (ESP-NOW) e l'ESP rete (UART2: GPIO17 TX, GPIO16 RX, 921600 baud).
// Registro, chiavi e decisioni stanno nell'ESP rete: la radio riceve id, MAC e chiavi via UART
// e li tiene solo in RAM. Qui restano cifratura, ACK, ritrasmissioni e anti-duplicati.
// Il monitor seriale (115200) serve solo per diagnostica: i comandi si danno dall'ESP rete.
// Anti-replay: il seq dell'ultimo STATE di ogni nodo si salva in NVS ("rxseq"), con l'impronta della chiave, e si
// riprende quando l'ESP rete rimanda il registro: dopo un riavvio della radio un vecchio STATE registrato da qualcuno
// non passa più. Gli HEARTBEAT non si salvano (ripeterne uno vecchio fa solo sembrare online il nodo; salvarli
// consumerebbe la flash): dopo un riavvio possono passare, ma non cambiano niente.
// OTA: l'ESP rete manda alla radio i pezzi del firmware dei nodi (U_NODE_OTA, inoltrati come MSG_OTA)
// e quelli del firmware della radio stessa (U_RADIO_OTA, scritti con ota_rx).
// Rete a maglia (RelayHeader in protocol.h): per ogni nodo la radio impara la strada dai suoi messaggi validi
// (diretta o tramite un ripetitore) e la usa per rispondergli; l'ESP rete può fissarla (UPeerSet.via). Se la strada
// non risponde, gli ultimi tentativi vanno in broadcast incartati: arrivano tramite qualunque ripetitore.
// L'ESP rete sa la strada e i messaggi persi (buchi nei numeri di sequenza del nodo) con U_LINK.
// Riavvio reciproco (reset_altra.h): se l'ESP rete tace per 10 minuti la radio le dà un impulso sul pin RST
// (GPIO33, RADIO_RESET_RETE_PIN); quando torna le dice quante volte e dopo quanto (U_RETE_RIAVVIATA).
#include <Arduino.h>
#include <Preferences.h>
#include <esp_mac.h>
#include <esp_rom_crc.h>
#include "protocol.h"
#include "espnow_link.h"
#include "seq_counter.h"
#include "uart_link.h"
#include "uart_msgs.h"
#include "ota_rx.h"
#include "riavvio.h"
#include "reset_altra.h"
#include <esp_wifi.h>

static const char FW_ID[] = ENH_FW_ID("radio", 0, 0);

#define TX_QUEUE_LEN 8        // messaggi in attesa per ogni nodo
#define TX_POOL_LEN  64       // messaggi in attesa in tutto: posti comuni a tutti i nodi (60 code da 8 non stanno in RAM)
#define TX_IN_FLIGHT 8        // nodi con un comando in volo insieme: oltre, la coda di invio di ESP-NOW si riempie
#define SLEEPY_WINDOW_MS 80   // dopo un messaggio di un nodo a batteria: tempo per mandargli i comandi
#define SLEEPY_MAX_WAKES 3    // risvegli senza ACK prima di dare il comando per perso
#define SLEEPY_OTA_MS    2000 // nodo a batteria che si aggiorna: resta sveglio, si continua a mandare

// Messaggio in coda verso un nodo: comando (MSG_CMD) o pezzo di aggiornamento (MSG_OTA)
struct QMsg {
  uint16_t tag;
  uint8_t  type;
  uint8_t  len;
  uint8_t  data[MAX_PAYLOAD];
  int8_t   next;         // prossimo della stessa coda (o dei posti liberi), -1 = ultimo
};

struct Peer {
  uint16_t id;           // 0 = posto libero
  uint8_t  mac[6];
  uint8_t  key[KEY_LEN];
  uint8_t  type;
  bool     sleepy;       // a batteria: si manda solo subito dopo un suo messaggio
  uint32_t awakeUntil;   // millis fino a cui il nodo è in ascolto
  bool     parked;       // comando in volo in attesa del prossimo risveglio
  uint8_t  wakeTries;
  uint32_t lastRxSeq;    // anti-replay / duplicati per i messaggi del nodo
  bool     seqDirty;     // seq dell'ultimo STATE da salvare in NVS (lo fa il loop, non la ricezione)
  uint32_t seqSavedAt;   // millis dell'ultimo salvataggio (0 = mai): al massimo uno ogni SEQ_SAVE_MS
  bool     seqFresh;     // primo messaggio dopo U_PEER_SET: i buchi nei seq non sono messaggi persi
  uint8_t  via1;         // strada imparata: indice del ripetitore in peers[] + 1, 0 = diretta
  uint16_t forcedVia;    // strada scelta dall'utente (UPeerSet.via)
  // comando in volo (uno per nodo, così l'ordine è garantito)
  bool     busy;
  uint8_t  buf[ESPNOW_MAX_LEN];
  uint8_t  len;
  uint32_t seq;
  uint32_t sentAt;       // millis dell'ultimo invio
  uint32_t t0us;         // micros del primo invio
  uint8_t  attempts;
  QMsg     cur;
  // coda dei messaggi in attesa
  int8_t   qHead, qTail; // indici in pool, validi se qCount > 0
  uint8_t  qCount;
};

static Peer peers[MAX_PEERS];
static QMsg pool[TX_POOL_LEN];
static int8_t poolFree = -1;   // primo posto libero
static uint32_t restartAt = 0;   // U_SET_MAC: riavvio a quest'istante (0 = no)
static uint32_t seqMinRiavvio = 0;   // U_SET_MAC: numeri di sequenza da cui ripartire (0 = i propri)
static Preferences rxSeq;   // namespace "rxseq": chiave "n<id>" -> SeqRec
static SeqCounter seqCounter;
static UartLink rete;
static bool verbose = false;

static struct {
  uint32_t bad, unknown, authFail, replay, dupState;
} stats;

// ============================================================
// seq dell'ultimo STATE in NVS
// ============================================================
struct SeqRec {
  uint32_t keyTag;   // impronta della chiave: un nodo riabbinato (chiave nuova) riparte da zero
  uint32_t seq;
};

static uint32_t keyTag(const uint8_t* key) { return esp_rom_crc32_le(0x454E4831, key, KEY_LEN); }

static void seqKey(char* k, uint16_t id) { snprintf(k, 8, "n%u", id); }

static uint32_t loadSeq(uint16_t id, const uint8_t* key) {
  char k[8];
  seqKey(k, id);
  SeqRec r;
  if (rxSeq.getBytes(k, &r, sizeof(r)) != sizeof(r) || r.keyTag != keyTag(key)) return 0;
  return r.seq;
}

// Salvataggio dell'ultimo seq di ogni nodo (anti-replay dopo un riavvio della radio). Al massimo uno al minuto per
// nodo: a ogni STATE erano migliaia di scritture all'ora (un motore in movimento ne manda uno ogni 2 s) e la flash
// della NVS si consumava in pochi anni. Il prezzo: dopo un riavvio della radio si potrebbero ripetere gli STATE
// dell'ultimo minuto (solo stati vecchi mostrati per poco, nessun comando); il nodo poi manda il suo seq vero.
#define SEQ_SAVE_MS 60000
static void saveSeqs() {
  for (int i = 0; i < MAX_PEERS; i++) {
    Peer& p = peers[i];
    if (!p.id || !p.seqDirty) continue;
    if (p.seqSavedAt && millis() - p.seqSavedAt < SEQ_SAVE_MS) continue;
    p.seqDirty = false;
    p.seqSavedAt = millis() | 1;
    char k[8];
    seqKey(k, p.id);
    SeqRec r = {keyTag(p.key), p.lastRxSeq};
    if (rxSeq.putBytes(k, &r, sizeof(r)) != sizeof(r)) Serial.printf("[nodo %u] seq non salvato in NVS\n", p.id);
  }
}

static void forgetSeq(uint16_t id) {
  char k[8];
  seqKey(k, id);
  if (rxSeq.isKey(k)) rxSeq.remove(k);
}

// ============================================================
static int findById(uint16_t id) {
  if (!id) return -1;
  for (int i = 0; i < MAX_PEERS; i++) if (peers[i].id == id) return i;
  return -1;
}

static void sendResult(uint16_t id, uint16_t tag, uint8_t status, uint8_t ackResult = 0,
                       uint8_t attempts = 0, uint32_t us = 0, int8_t rssi = 0) {
  UResult r = {id, tag, status, ackResult, attempts, rssi, us};
  rete.send(U_RESULT, &r, sizeof(r));
}

// ============================================================
// Invio comandi con ACK e ritrasmissione
// ============================================================
// ============================================================
// Rete a maglia
// ============================================================
#define PATH_DIRECT -1
#define PATH_BCAST  -2
static uint8_t myMac[6];

static int findByMac(const uint8_t mac[6]) {
  for (int i = 0; i < MAX_PEERS; i++) if (peers[i].id && !memcmp(peers[i].mac, mac, 6)) return i;
  return -1;
}

// Strada per parlare al nodo: indice del ripetitore, PATH_DIRECT
static int pathOf(const Peer& p) {
  if (p.forcedVia == VIA_DIRECT) return PATH_DIRECT;
  if (p.forcedVia) { int k = findById(p.forcedVia); if (k >= 0) return k; }
  return p.via1 ? p.via1 - 1 : PATH_DIRECT;
}

// Manda un messaggio al nodo i: diretto, tramite il ripetitore `path` o in broadcast (incartato)
static bool sendPath(int i, const uint8_t* buf, size_t len, int path) {
  if (path == PATH_DIRECT || len > RELAY_MAX_INNER) return linkSend(peers[i].mac, buf, len);
  uint8_t out[ESPNOW_MAX_LEN];
  RelayHeader h = {PROTO_VERSION, MSG_RELAY, {0}};
  memcpy(h.mac, peers[i].mac, 6);
  memcpy(out, &h, sizeof(h));
  memcpy(out + sizeof(h), buf, len);
  return linkSend(path == PATH_BCAST ? BROADCAST_MAC : peers[path].mac, out, sizeof(h) + len);
}

static void sendLink(int i, uint8_t lost) {
  Peer& p = peers[i];
  ULink l = {p.id, (uint16_t)(p.via1 ? peers[p.via1 - 1].id : 0), lost};
  rete.send(U_LINK, &l, sizeof(l));
}

// Messaggio valido e nuovo dal nodo i, arrivato per la strada `path` (PATH_DIRECT o indice del ripetitore)
static void learnPath(int i, int path) {
  uint8_t v = path >= 0 ? path + 1 : 0;
  if (peers[i].via1 == v) return;
  peers[i].via1 = v;
  if (verbose) Serial.printf("[nodo %u] strada: %s\n", peers[i].id, v ? "tramite un ripetitore" : "diretta");
  sendLink(i, 0);
}

// HELLO dei nodi non abbinati: da dove arrivano (il PAIR_OK torna per la stessa strada)
struct HelloRoute { uint8_t mac[6]; uint32_t directAt, viaAt; int8_t via; };
#define HELLO_ROUTES 8
#define HELLO_FRESH_MS 10000
static HelloRoute helloRoutes[HELLO_ROUTES];

static HelloRoute* helloRoute(const uint8_t mac[6], bool add) {
  HelloRoute* old = &helloRoutes[0];
  for (auto& r : helloRoutes) {
    if ((r.directAt || r.viaAt) && !memcmp(r.mac, mac, 6)) return &r;
    if (max(r.directAt, r.viaAt) < max(old->directAt, old->viaAt)) old = &r;
  }
  if (!add) return nullptr;
  memset(old, 0, sizeof(*old));
  memcpy(old->mac, mac, 6);
  return old;
}

// Strada migliore per un nodo che ha mandato HELLO: diretta se sentito direttamente da poco
static int helloPath(const uint8_t mac[6]) {
  HelloRoute* r = helloRoute(mac, false);
  if (!r) return PATH_DIRECT;
  if (r->directAt && millis() - r->directAt < HELLO_FRESH_MS) return PATH_DIRECT;
  if (r->viaAt && millis() - r->viaAt < HELLO_FRESH_MS && r->via >= 0 && peers[r->via].id) return r->via;
  return PATH_DIRECT;
}

static void sendCurrent(int i) {
  Peer& p = peers[i];
  p.sentAt = millis();
  p.attempts++;
  // i primi tentativi per la strada solita, gli altri in broadcast tramite qualunque ripetitore
  int path = p.attempts > MAX_RETRIES + 1 ? PATH_BCAST : pathOf(p);
  if (!sendPath(i, p.buf, p.len, path) && verbose) Serial.println("esp_now_send fallito");
}

static bool awake(const Peer& p) { return !p.sleepy || (int32_t)(p.awakeUntil - millis()) > 0; }

// Pezzo di un aggiornamento già accettato dal nodo (dopo OTA_BEGIN): il nodo ascolta di continuo, si manda
// sempre, anche se la radio si è appena riavviata e non sa più che il nodo a batteria è sveglio.
static bool otaFollowUp(const QMsg& m) { return m.type == MSG_OTA && m.data[0] != OTA_BEGIN; }

static void poolBegin() {
  for (int k = 0; k < TX_POOL_LEN; k++) pool[k].next = k + 1 < TX_POOL_LEN ? k + 1 : -1;
  poolFree = 0;
}

// Toglie il primo messaggio dalla coda del nodo e rende libero il suo posto
static void qPop(Peer& p) {
  int8_t k = p.qHead;
  p.qHead = pool[k].next;
  p.qCount--;
  pool[k].next = poolFree;
  poolFree = k;
}

static int inFlight() {
  int n = 0;
  for (int i = 0; i < MAX_PEERS; i++) if (peers[i].busy && !peers[i].parked) n++;
  return n;
}

static void pumpTx(int i) {
  Peer& p = peers[i];
  if (p.busy || p.qCount == 0) return;
  const QMsg& first = pool[p.qHead];
  if (!awake(p) && !otaFollowUp(first)) return;
  // chi dorme ascolta per pochi ms e un aggiornamento non deve rallentare: loro non aspettano il turno
  if (!p.sleepy && first.type != MSG_OTA && inFlight() >= TX_IN_FLIGHT) return;
  p.cur = first;
  qPop(p);
  p.seq = seqCounter.next();
  p.len = protoBuild(p.buf, p.cur.type, p.id, p.seq, p.cur.data, p.cur.len, p.key, DIR_TO_NODE);
  if (!p.len) return;
  p.busy = true;
  p.parked = false;
  p.wakeTries = 0;
  p.attempts = 0;
  p.t0us = micros();
  sendCurrent(i);
}

static void cmdDone(int i, bool ok, uint8_t result, int8_t rssi) {
  Peer& p = peers[i];
  p.busy = false;
  p.parked = false;
  uint32_t us = micros() - p.t0us;
  if (verbose) {
    if (ok) Serial.printf("[nodo %u] ACK in %.1f ms (%u tentativi)\n", p.id, us / 1000.0, p.attempts);
    else Serial.printf("[nodo %u] NESSUN ACK dopo %u tentativi\n", p.id, p.attempts);
  }
  sendResult(p.id, p.cur.tag, ok ? RES_OK : RES_NO_ACK, result, p.attempts, us, rssi);
}

// Un nodo a batteria che non risponde si riprova al suo prossimo risveglio, tranne durante un
// aggiornamento: lì il pezzo perso torna subito all'ESP rete, che lo ritrasmette.
static bool canPark(const Peer& p) { return !otaFollowUp(p.cur); }

static void serviceTx() {
  for (int i = 0; i < MAX_PEERS; i++) {
    Peer& p = peers[i];
    if (!p.id) continue;
    if (p.busy && !p.parked && millis() - p.sentAt >= ACK_TIMEOUT_MS) {
      // a batteria niente broadcast: è sveglio pochi ms e la strada l'ha appena detta il suo STATE
      uint8_t maxAttempts = p.sleepy ? MAX_RETRIES + 1 : 2 * (MAX_RETRIES + 1);
      if (p.attempts < maxAttempts && (awake(p) || otaFollowUp(p.cur))) {
        if (verbose) Serial.printf("[nodo %u] ritrasmissione %u\n", p.id, p.attempts);
        sendCurrent(i);
      } else if (p.sleepy && canPark(p) && ++p.wakeTries < SLEEPY_MAX_WAKES) {
        p.parked = true;  // si riprova al prossimo risveglio, con lo stesso seq
        p.attempts = 0;
      } else {
        cmdDone(i, false, 0, 0);
      }
    }
    pumpTx(i);
  }
}

// ============================================================
// Ricezione ESP-NOW
// ============================================================
static void sendPairOk(int i) {
  PairOkRelayed po;
  po.p.nodeId = peers[i].id;
  memcpy(po.p.key, peers[i].key, KEY_LEN);
  memcpy(po.radioMac, myMac, 6);
  int path = helloPath(peers[i].mac);
  // tramite un ripetitore il nodo non vede chi è la radio: il suo MAC va in fondo (PairOkRelayed)
  uint8_t len = path == PATH_DIRECT ? sizeof(PairOkPayload) : sizeof(PairOkRelayed);
  uint8_t buf[ESPNOW_MAX_LEN];
  size_t n = protoBuild(buf, MSG_PAIR_OK, peers[i].id, 0, &po, len, nullptr, DIR_TO_NODE);
  sendPath(i, buf, n, path);
  learnPath(i, path);
  if (verbose) Serial.printf("[nodo %u] PAIR_OK inviato a %s%s\n", peers[i].id, macStr(peers[i].mac),
                             path == PATH_DIRECT ? "" : " tramite un ripetitore");
}

// ACK per la strada da cui è arrivato il messaggio
static void sendAck(int i, uint32_t seq, int path) {
  AckPayload a = {ACK_OK};
  uint8_t buf[ESPNOW_MAX_LEN];
  size_t n = protoBuild(buf, MSG_ACK, peers[i].id, seq, &a, sizeof(a), peers[i].key, DIR_TO_NODE);
  if (n) sendPath(i, buf, n, path);
}

// Un nodo a batteria ha appena parlato (e ricevuto l'ACK): resta in ascolto per poco, si mandano i comandi
static void nodeAwake(int i) {
  Peer& p = peers[i];
  if (!p.sleepy) return;
  p.awakeUntil = millis() + SLEEPY_WINDOW_MS;
  if (p.busy && p.parked) {
    p.parked = false;
    sendCurrent(i);
  } else {
    pumpTx(i);
  }
}

static void forwardNodeMsg(uint8_t type, int i, int8_t rssi, const uint8_t* pl, uint8_t len) {
  uint8_t out[ULINK_MAX_DATA];
  if (sizeof(UNodeMsg) + len > sizeof(out)) return;
  UNodeMsg m = {peers[i].id, rssi};
  memcpy(out, &m, sizeof(m));
  memcpy(out + sizeof(m), pl, len);
  rete.send(type, out, sizeof(m) + len);
}

// Messaggio nuovo del nodo: i numeri saltati sono messaggi che non sono mai arrivati (oltre 20 = il nodo si è
// riavviato e ha saltato un blocco del contatore, vedi seq_counter.h)
static void countLost(int i, uint32_t seq) {
  Peer& r = peers[i];
  uint32_t gap = r.lastRxSeq && !r.seqFresh && seq > r.lastRxSeq + 1 ? seq - r.lastRxSeq - 1 : 0;
  r.seqFresh = false;
  if (gap && gap <= 20) sendLink(i, gap);
}

static void handlePacket(RxPacket& p) {
  // involucro della rete a maglia: dentro c'è il messaggio di un nodo
  int path = PATH_DIRECT;
  if (p.len > sizeof(RelayHeader) && p.data[1] == MSG_RELAY && p.data[0] == PROTO_VERSION) {
    RelayHeader rh;
    memcpy(&rh, p.data, sizeof(rh));
    if (memcmp(rh.mac, myMac, 6) && memcmp(rh.mac, BROADCAST_MAC, 6)) {
      path = findByMac(p.mac);              // inoltrato da un ripetitore: rh.mac = nodo di partenza
      if (path < 0) { stats.unknown++; return; }
      memcpy(p.mac, rh.mac, 6);
    }                                       // altrimenti è il broadcast del nodo, sentito direttamente
    p.len -= sizeof(rh);
    memmove(p.data, p.data + sizeof(rh), p.len);
  }
  const MsgHeader* hp = protoCheck(p.data, p.len);
  if (!hp) { stats.bad++; return; }
  MsgHeader h = *hp;

  if (h.type == MSG_HELLO) {
    if (h.len != sizeof(HelloPayload)) return;
    HelloRoute* hr = helloRoute(p.mac, true);
    if (path == PATH_DIRECT) hr->directAt = millis() | 1;
    else { hr->viaAt = millis() | 1; hr->via = path; }
    int best = helloPath(p.mac);
    UHello u;
    memcpy(u.mac, p.mac, 6);
    u.rssi = p.rssi;
    memcpy(&u.hello, p.data + sizeof(MsgHeader), sizeof(HelloPayload));
    u.via = best >= 0 ? peers[best].id : 0;
    rete.send(U_HELLO, &u, sizeof(u));
    if (verbose) Serial.printf("HELLO da %s, RSSI %d%s\n", macStr(p.mac), p.rssi, path >= 0 ? " (tramite un ripetitore)" : "");
    return;
  }
  if (!protoIsEncrypted(h.type)) return;

  int i = findById(h.nodeId);
  if (i < 0 || memcmp(peers[i].mac, p.mac, 6) != 0) { stats.unknown++; return; }
  if (!protoDecrypt(p.data, p.len, peers[i].key, DIR_FROM_NODE)) { stats.authFail++; return; }
  uint8_t* pl = protoPayload(p.data);
  Peer& r = peers[i];

  switch (h.type) {
    case MSG_ACK:
      if (r.busy && h.seq == r.seq && h.len == sizeof(AckPayload)) {
        // un nodo a batteria che risponde è sveglio; durante un aggiornamento resta in ascolto di continuo
        if (r.sleepy) r.awakeUntil = millis() + (r.cur.type == MSG_OTA ? SLEEPY_OTA_MS : SLEEPY_WINDOW_MS);
        learnPath(i, path);
        cmdDone(i, true, pl[0], p.rssi);
      }
      break;

    case MSG_STATE:
      if (h.seq < r.lastRxSeq) { stats.replay++; break; }
      sendAck(i, h.seq, path);
      if (h.seq == r.lastRxSeq) { stats.dupState++; nodeAwake(i); break; }  // ritrasmissione: solo ACK
      countLost(i, h.seq);
      learnPath(i, path);
      r.lastRxSeq = h.seq;
      r.seqDirty = true;
      forwardNodeMsg(U_STATE, i, p.rssi, pl, h.len);
      nodeAwake(i);
      break;

    case MSG_HEARTBEAT:
      if (h.seq <= r.lastRxSeq) { stats.replay++; break; }
      countLost(i, h.seq);
      learnPath(i, path);
      r.lastRxSeq = h.seq;
      forwardNodeMsg(U_HEARTBEAT, i, p.rssi, pl, h.len);
      nodeAwake(i);
      break;
  }
}

// ============================================================
// Messaggi dall'ESP rete
// ============================================================
static void removePeer(int i) {
  while (peers[i].qCount) qPop(peers[i]);
  linkRemovePeer(peers[i].mac);
  memset(&peers[i], 0, sizeof(Peer));
  for (int k = 0; k < MAX_PEERS; k++)   // chi passava da lui torna diretto (se non risponde: broadcast)
    if (peers[k].id && peers[k].via1 == i + 1) { peers[k].via1 = 0; sendLink(k, 0); }
}

static void enqueue(uint16_t id, uint16_t tag, uint8_t type, const uint8_t* data, uint8_t len) {
  int i = findById(id);
  if (i < 0) { sendResult(id, tag, RES_UNKNOWN_ID); return; }
  Peer& p = peers[i];
  if (p.qCount >= TX_QUEUE_LEN || poolFree < 0 || len > MAX_PAYLOAD) { sendResult(id, tag, RES_QUEUE_FULL); return; }
  int8_t k = poolFree;
  QMsg& m = pool[k];
  poolFree = m.next;
  m.next = -1;
  if (p.qCount) pool[p.qTail].next = k;
  else p.qHead = k;
  p.qTail = k;
  m.tag = tag;
  m.type = type;
  m.len = len;
  memcpy(m.data, data, len);
  p.qCount++;
}

static ResetAltra resetRete;
static uint32_t provaReset = 0;   // U_PROVA_RESET ricevuto: impulso 200 ms dopo (l'ACK deve partire prima)

static void onUart(uint8_t type, const uint8_t* data, uint8_t len) {
  switch (type) {
    case U_PEER_SET: {
      if (len != sizeof(UPeerSet) && len != UPEERSET_V1_LEN) return;
      UPeerSet s = {};
      memcpy(&s, data, len);
      if (!s.id) return;
      int i = findById(s.id);
      // stesso nodo, stessa chiave: si tiene lo stato (ultimo seq, coda dei comandi, strada imparata)
      if (i >= 0 && !memcmp(peers[i].mac, s.mac, 6) && !memcmp(peers[i].key, s.key, KEY_LEN)) {
        peers[i].type = s.type;
        peers[i].sleepy = s.flags & PEER_SLEEPY;
        peers[i].forcedVia = s.via;
        if (peers[i].via1) sendLink(i, 0);   // l'ESP rete si è riavviato: non sa più da dove passa
        return;
      }
      if (i >= 0) {
        removePeer(i);
      } else {
        for (int k = 0; k < MAX_PEERS; k++) if (!peers[k].id) { i = k; break; }
        if (i < 0) { Serial.println("registro pieno"); return; }
      }
      peers[i].id = s.id;
      memcpy(peers[i].mac, s.mac, 6);
      memcpy(peers[i].key, s.key, KEY_LEN);
      peers[i].type = s.type;
      peers[i].sleepy = s.flags & PEER_SLEEPY;
      peers[i].forcedVia = s.via;
      peers[i].seqFresh = true;
      peers[i].lastRxSeq = loadSeq(s.id, s.key);   // dopo un riavvio della radio: i vecchi STATE restano fuori
      Serial.printf("[nodo %u] %s, %s%s, ultimo seq %u\n", s.id, macStr(s.mac), nodeTypeName(s.type),
                    peers[i].sleepy ? ", a batteria" : "", (unsigned)peers[i].lastRxSeq);
      break;
    }

    case U_PEER_SYNC: {
      int n = len / 2, removed = 0, kept = 0;
      for (int i = 0; i < MAX_PEERS; i++) {
        if (!peers[i].id) continue;
        bool keep = false;
        for (int k = 0; k < n && !keep; k++) {
          uint16_t id;
          memcpy(&id, data + 2 * k, 2);
          keep = id == peers[i].id;
        }
        if (keep) kept++;
        else { Serial.printf("[nodo %u] tolto\n", peers[i].id); forgetSeq(peers[i].id); removePeer(i); removed++; }
      }
      Serial.printf("Registro dall'ESP rete: %d nodi\n", kept);
      break;
    }

    case U_PAIR_OK: {
      if (len != 2) return;
      uint16_t id;
      memcpy(&id, data, 2);
      int i = findById(id);
      if (i >= 0) sendPairOk(i);
      break;
    }

    case U_CMD: {
      if (len != sizeof(UCmd)) return;
      UCmd c;
      memcpy(&c, data, sizeof(c));
      enqueue(c.id, c.tag, MSG_CMD, (const uint8_t*)&c.cmd, sizeof(c.cmd));
      break;
    }

    case U_NODE_OTA: {
      if (len <= sizeof(UNodeOta)) return;
      UNodeOta o;
      memcpy(&o, data, sizeof(o));
      enqueue(o.id, o.tag, MSG_OTA, data + sizeof(o), len - sizeof(o));
      break;
    }

    case U_RADIO_OTA: {
      if (len < 3) return;
      URadioOtaRes r;
      memcpy(&r.tag, data, 2);
      r.result = otaRxHandle(data + 2, len - 2);
      rete.send(U_RADIO_OTA_RES, &r, sizeof(r));
      break;
    }

    case U_PROVA_RESET:   // prova del filo radio → RST dell'ESP rete: l'impulso parte dal loop (dopo l'ACK)
      provaReset = millis() | 1;
      break;

    case U_WHO: {
      URadioReady w;
      esp_wifi_get_mac(WIFI_IF_STA, w.mac);   // quello in uso (anche se impostato con U_SET_MAC)
      w.fw = FW_VERSION;
      rete.send(U_READY, &w, sizeof(w));
      break;
    }

    case U_SET_MAC: {   // radio sostituita: si prende il MAC della precedente, così i nodi restano abbinati
      if (len != sizeof(USetMac)) return;
      USetMac m;
      memcpy(&m, data, sizeof(m));
      static const uint8_t zero[6] = {0};
      Preferences p;
      p.begin("radiocfg", false);
      if (!memcmp(m.mac, zero, 6)) p.remove("mac");
      else p.putBytes("mac", m.mac, 6);
      p.end();
      // numeri di sequenza oltre quelli della radio precedente: i nodi li accettano (seq_counter.h riparte da "seqres")
      if (m.seqMin > seqCounter.reserved()) seqMinRiavvio = m.seqMin;   // scritto subito prima del riavvio
      Serial.printf("Nuovo MAC dall'ESP rete: %s. Mi riavvio.\n", memcmp(m.mac, zero, 6) ? macStr(m.mac) : "quello della scheda");
      restartAt = millis() + 300;   // dopo l'ACK UART (già partito) e qualche ms di margine
      break;
    }

    case U_GET_STATS: {
      URadioStats s = {stats.bad, stats.unknown, stats.authFail, stats.replay, stats.dupState,
                       rete.crcErrors(), rete.stats().dropped, rete.stats().retries};
      rete.send(U_STATS, &s, sizeof(s));
      break;
    }
  }
}

// ============================================================
// Console seriale (solo diagnostica)
// ============================================================
static void printStatus() {
  int n = 0;
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!peers[i].id) continue;
    n++;
    int path = pathOf(peers[i]);
    Serial.printf("  id %-3u %s  %s  in coda %u  strada: ", peers[i].id, macStr(peers[i].mac),
                  nodeTypeName(peers[i].type), peers[i].qCount + peers[i].busy);
    if (path == PATH_DIRECT) Serial.print("diretta");
    else Serial.printf("tramite id %u", peers[path].id);
    Serial.println(peers[i].forcedVia ? " (scelta dall'utente)" : "");
  }
  if (!n) Serial.println("  nessun nodo (il registro arriva dall'ESP rete)");
  const UartLink::Stats& u = rete.stats();
  uint32_t ack = rete.lastAckMs();
  Serial.printf("UART: inviati %u, ricevuti %u, ritrasmissioni %u, persi %u, duplicati %u, CRC errati %u, "
                "coda piena %u; ultimo ACK dall'ESP rete: %s",
                u.sent, u.received, u.retries, u.dropped, u.dups, rete.crcErrors(), u.overflow,
                ack ? "" : "mai\n");
  if (ack) Serial.printf("%u s fa\n", (millis() - ack) / 1000);
  Serial.printf("ESP-NOW: non validi %u, nodo sconosciuto %u, autenticazione fallita %u, replay %u, "
                "STATE duplicati %u\n",
                stats.bad, stats.unknown, stats.authFail, stats.replay, stats.dupState);
}

static void readSerial() {
  static char line[32];
  static size_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\r' && c != '\n') { if (n < sizeof(line) - 1) line[n++] = c; continue; }
    if (!n) continue;
    line[n] = 0;
    n = 0;
    if (!strcmp(line, "stato")) printStatus();
    else if (!strcmp(line, "log")) { verbose = !verbose; Serial.printf("log dettagliato %s\n", verbose ? "ON" : "off"); }
    else Serial.println("comandi: stato, log  (i comandi ai nodi si danno dall'ESP rete)");
  }
}

// ============================================================

void setup() {
  resetRete.begin(RADIO_RESET_RETE_PIN);   // subito: il pin resta in alta impedenza
  Serial.begin(115200);
  delay(300);
  Serial.println("\nESP-NOW Home: radio");
  Serial.println(FW_ID);

  // il registro della fase 1 non serve più: adesso sta nell'ESP rete
  Preferences old;
  old.begin("radio", false);
  if (old.isKey("peers")) old.clear();
  old.end();

  poolBegin();
  seqCounter.begin("radioseq");
  rxSeq.begin("rxseq", false);
  // MAC della radio precedente (U_SET_MAC): i nodi abbinati mandano i loro messaggi a quello
  uint8_t macSet[6];
  Preferences cfg;
  cfg.begin("radiocfg", true);
  bool haMac = cfg.getBytesLength("mac") == 6 && cfg.getBytes("mac", macSet, 6) == 6;
  cfg.end();
  if (!linkBegin(haMac ? macSet : nullptr)) {
    Serial.println("ERRORE: ESP-NOW non avviato");
    while (true) delay(1000);
  }
  rete.begin(Serial2, RADIO_UART_RX_PIN, RADIO_UART_TX_PIN, onUart);

  URadioReady r;
  esp_wifi_get_mac(WIFI_IF_STA, r.mac);
  memcpy(myMac, r.mac, 6);
  r.fw = FW_VERSION;
  rete.send(U_READY, &r, sizeof(r));
  Serial.printf("MAC %s%s, canale %d. Attendo il registro dall'ESP rete...\n", macStr(r.mac),
                haMac ? " (della radio precedente, impostato dall'ESP rete)" : "", ESPNOW_CHANNEL);
  Serial.println("Comandi: stato, log");
}

void loop() {
  RxPacket p;
  while (linkReceive(p)) handlePacket(p);
  rete.poll();
  serviceTx();
  rete.poll();
  readSerial();
  otaRxPoll();
  saveSeqs();
  if (provaReset && millis() - provaReset > 200) {
    provaReset = 0;
    Serial.println("Prova: riavvio l'ESP rete dal pin RST");
    resetRete.forza();
  }
  if (resetRete.poll(rete.lastRxMs(), otaRxBusy()))
    Serial.printf("L'ESP rete tace da %u minuti: la riavvio (pin %d)\n", resetRete.minuti(), RADIO_RESET_RETE_PIN);
  URiavviata ra;
  if ((ra.volte = resetRete.tornata(&ra.minuti))) {
    Serial.printf("ESP rete tornata dopo %u riavvii\n", ra.volte);
    rete.send(U_RETE_RIAVVIATA, &ra, sizeof(ra));
  }
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) {   // U_SET_MAC
    if (seqMinRiavvio) {   // dopo: nessun nuovo blocco del contatore può più sovrascriverlo
      Preferences p;
      p.begin("radioseq", false);
      p.putUInt("seqres", seqMinRiavvio);
      p.end();
    }
    riavvia();
  }
  static uint32_t seqDetto = 0;   // l'ESP rete ricorda fin dove sono arrivati i numeri di sequenza
  if (seqCounter.reserved() != seqDetto) {
    seqDetto = seqCounter.reserved();
    rete.send(U_RADIO_SEQ, &seqDetto, sizeof(seqDetto));
  }
  if (linkReceive(p, 1)) handlePacket(p);  // attesa di 1 ms che si interrompe all'arrivo di un pacchetto
}
