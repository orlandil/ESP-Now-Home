#include "core.h"
#include "diagnosi.h"
#include "telegram.h"
#include <Preferences.h>
#include <esp_random.h>
#include <esp_rom_crc.h>
#include <stdarg.h>
#include "espnow_link.h"  // macStr()
#include "uart_link.h"
#include "reset_altra.h"
#include "riavvio.h"
#include "ota.h"
#include "storico.h"
#include "ha.h"
#include "tuya.h"
#include "shelly.h"

#define TAG_SILENT        0     // comandi interni: esito segnalato solo se fallisce
#define STRESS_TIMEOUT_MS 2000

Node nodes[MAX_PEERS];
NodeRt* rt = nullptr;   // MAX_PEERS elementi (~12 KB) in PSRAM: la RAM interna serve a WiFi, TCP e task (coreMemoria)
Candidate cands[MAX_CANDS];
int nCands = 0;
bool coreVerbose = false;

static Preferences prefs;
static UartLink radio;
static ResetAltra resetRadio;   // riavvia la radio se tace (reset_altra.h, pin RETE_RESET_RADIO_PIN)
static uint16_t lastTag = 0;
static uint32_t pairUntil = 0;   // millis di chiusura finestra, 0 = chiusa
static char radioMacTxt[18] = "";

const char* radioMac() { return radioMacTxt; }
bool radioAlive() {
  uint32_t a = radio.lastAckMs();
  return a && millis() - a < 45000;
}

static struct {
  bool active;
  bool pausa;        // invio fallito (coda piena): il prossimo dopo 50 ms
  int idx;
  uint16_t tag;
  uint32_t total, sent, ok, fail, retx;
  uint32_t minUs, maxUs, t0us, sentAt, tStart;
  uint64_t sumUs, sumRadioUs;
} stress;

void notify(bool error, const char* fmt, ...) {
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial.println(buf);
  uiMessage(error, buf);
}

// ============================================================
// Registro
// ============================================================
// In NVS a blocchi di 20 posti: "nodes", "nodes1", "nodes2". Il primo è uguale al registro di quando i posti erano 20
// (nessuna conversione) e si riscrive solo il blocco cambiato (la NVS è di 20 KB e tiene il vecchio finché scrive il nuovo).
#define REG_BLOCK 20
#define REG_BLOCKS (MAX_PEERS / REG_BLOCK)
static_assert(MAX_PEERS % REG_BLOCK == 0, "MAX_PEERS deve essere un multiplo di REG_BLOCK");
static uint32_t regCrc[REG_BLOCKS];   // di ciò che è salvato

static const char* regKey(int b) {
  static char k[8];
  if (b) snprintf(k, sizeof(k), "nodes%d", b);
  else strcpy(k, "nodes");
  return k;
}

static uint32_t regBlockCrc(int b) {
  return esp_rom_crc32_le(0, (const uint8_t*)&nodes[b * REG_BLOCK], sizeof(Node) * REG_BLOCK);
}

static void saveNodes() {
  const size_t size = sizeof(Node) * REG_BLOCK;
  bool scritto = false;
  for (int b = 0; b < REG_BLOCKS; b++) {
    uint32_t crc = regBlockCrc(b);
    if (crc == regCrc[b]) continue;
    if (prefs.putBytes(regKey(b), &nodes[b * REG_BLOCK], size) == size) { regCrc[b] = crc; scritto = true; }
    else notify(true, "Registro non salvato: memoria piena");
  }
  if (scritto) storicoCopiaRegistro();   // copia sulla microSD (storico.h)
}

// Il registro è stato salvato almeno una volta su questo ESP rete. Un ESP rete nuovo (registro mai salvato) non deve
// sovrascrivere con un registro vuoto la copia sulla microSD che serve proprio a ripristinarlo.
bool registroSalvato() { return prefs.isKey("nodes"); }

// Ripristino dalla copia della microSD: il chiamante poi riavvia l'ESP rete
void registroSostituisci(const Node* src, const uint8_t* radioMacPrec, uint32_t radioSeq) {
  memcpy(nodes, src, sizeof(nodes));
  for (int b = 0; b < REG_BLOCKS; b++) regCrc[b] = ~regBlockCrc(b);   // si riscrivono tutti i blocchi
  saveNodes();
  if (radioMacPrec) radioMacRemember(radioMacPrec);
  radioSeqRemember(radioSeq);
}

// Registro delle fasi 2-3 (senza caps): si converte al primo avvio
struct NodeV1 {
  uint16_t id; uint8_t mac[6]; uint8_t key[KEY_LEN]; uint8_t type, channels, confirmed;
  char name[NAME_LEN]; char room[ROOM_LEN];
};

// Carica il registro dalla NVS, blocco per blocco ("nodes", "nodes1", ...); il CRC di ogni blocco serve a
// riscrivere solo quelli cambiati. Il formato delle fasi 2-3 (NodeV1) si converte una volta e si salva.
static void loadNodes() {
  memset(nodes, 0, sizeof(nodes));
  const size_t size = sizeof(Node) * REG_BLOCK;
  for (int b = 0; b < REG_BLOCKS; b++) {
    regCrc[b] = regBlockCrc(b);   // blocco vuoto: non si scrive finché non serve
    if (prefs.getBytesLength(regKey(b)) != size) continue;
    prefs.getBytes(regKey(b), &nodes[b * REG_BLOCK], size);
    regCrc[b] = regBlockCrc(b);
  }
  size_t len = prefs.getBytesLength("nodes");
  if (len == sizeof(NodeV1) * REG_BLOCK) {
    NodeV1* old = (NodeV1*)calloc(REG_BLOCK, sizeof(NodeV1));
    prefs.getBytes("nodes", old, len);
    for (int i = 0; i < REG_BLOCK; i++) {
      Node& n = nodes[i];
      n.id = old[i].id;
      memcpy(n.mac, old[i].mac, 6);
      memcpy(n.key, old[i].key, KEY_LEN);
      n.type = old[i].type;
      n.channels = old[i].channels;
      n.confirmed = old[i].confirmed;
      memcpy(n.name, old[i].name, NAME_LEN);
      memcpy(n.room, old[i].room, ROOM_LEN);
    }
    free(old);
    saveNodes();
    Serial.println("Registro convertito al nuovo formato");
  }
}

static uint32_t offlineMs(int i) {
  return nodeOnBattery(i) ? 3 * SENSOR_REPORT_MS + 60000 : OFFLINE_MS;
}
uint32_t offlineDopoMs(int i) { return offlineMs(i); }

void nodeRiavvio(int i, const char* perche) {
  rt[i].riavvioAt = millis() | 1;
  rt[i].riavvioNonTornato = false;
  strlcpy(rt[i].riavvioPerche, perche && *perche ? perche : "riavvio", sizeof(rt[i].riavvioPerche));
  Serial.printf("[nodo %u %s] riavvio per %s\n", nodes[i].id, nodes[i].name, rt[i].riavvioPerche);
}

const char* nodeRiavvioPerche(int i) {
  return rt[i].riavvioAt && millis() - rt[i].riavvioAt < 180000 ? rt[i].riavvioPerche : nullptr;
}

// offline: se il riavvio era annunciato lo storico dice perché, non un semplice "offline"
static void eventoOffline(int i) {
  const char* r = nodeRiavvioPerche(i);
  if (!r) { storicoEvento(EV_OFFLINE, i); return; }
  char t[48];
  snprintf(t, sizeof(t), "riavvio per %s", r);
  storicoEvento(EV_AVVISO, i, t);
}

int findById(uint16_t id) {
  if (!id) return -1;
  for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id == id) return i;
  return -1;
}

static int findByMac(const uint8_t mac[6]) {
  for (int i = 0; i < MAX_PEERS; i++)
    if (nodes[i].id && memcmp(nodes[i].mac, mac, 6) == 0) return i;
  return -1;
}

static uint16_t freeId() {
  for (uint16_t id = 1; id < 1000; id++) if (findById(id) < 0) return id;
  return 0;
}

// I tag con OTA_TAG_BIT sono di ota.cpp
static uint16_t newTag() {
  lastTag = (lastTag + 1) & ~OTA_TAG_BIT;
  if (lastTag == TAG_SILENT) ++lastTag;
  return lastTag;
}

bool radioSend(uint8_t type, const void* data, uint8_t len) { return radio.send(type, data, len); }

const char* nodeStatus(int i) {
  if (!nodes[i].confirmed) return "attesa";
  if (rt[i].online) return "online";
  return rt[i].lastSeen ? "offline" : "mai";
}

static void copyText(char* dst, size_t size, const char* src) {
  strncpy(dst, src ? src : "", size - 1);
  dst[size - 1] = 0;
}

// ============================================================
// Verso la radio
// ============================================================
static void onResult(const UResult& r);

static void sendPeerSet(int i) {
  if (nodeOnWifi(i)) return;  // non passa dalla radio
  UPeerSet s;
  s.id = nodes[i].id;
  memcpy(s.mac, nodes[i].mac, 6);
  memcpy(s.key, nodes[i].key, KEY_LEN);
  s.type = nodes[i].type;
  s.flags = nodeOnBattery(i) ? PEER_SLEEPY : 0;
  s.via = nodeRoute(i);
  radio.send(U_PEER_SET, &s, sizeof(s));
}

static void sendPeerSync() {
  uint16_t ids[MAX_PEERS];
  int n = 0;
  for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id && !nodeOnWifi(i)) ids[n++] = nodes[i].id;
  radio.send(U_PEER_SYNC, ids, n * 2);
}

static bool sendCmd(int i, uint8_t code, uint8_t ch, uint8_t val, uint16_t tag) {
  if (nodeOnWifi(i)) {
    CmdPayload p = {code, ch, val};
    if (!(nodeFromHa(i) ? haComando(i, tag, p) : nodeFromTuya(i) ? tuyaComando(i, tag, p) : nodeFromShelly(i) ? shellyComando(i, tag, p) : wifiDevSendCmd(nodes[i].id, tag, p))) {
      UResult r = {nodes[i].id, tag, RES_NO_ACK, 0, 1, 0, 0};  // non collegato: come un nodo che non risponde
      onResult(r);
    }
    return true;
  }
  UCmd c = {nodes[i].id, tag, {code, ch, val}};
  if (radio.send(U_CMD, &c, sizeof(c))) return true;
  notify(true, "Coda verso la radio piena: comando non inviato");
  return false;
}

bool nodeSendCmd(int i, uint8_t code, uint8_t ch, uint8_t val, uint16_t tag) { return sendCmd(i, code, ch, val, tag); }

// Manda alla radio tutto il registro e chiede lo stato ai relè
void radioSync() {
  for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id) sendPeerSet(i);
  sendPeerSync();
  for (int i = 0; i < MAX_PEERS; i++)
    if (nodes[i].id && nodes[i].confirmed && !nodeOnWifi(i) &&
        (nodes[i].type == NODE_RELAY || nodes[i].type == NODE_MOTOR || nodes[i].type == NODE_THERMO)) {
      sendCmd(i, CMD_GET, 0, 0, TAG_SILENT);
      rt[i].thermoSentAt = 0;   // termostati: la temperatura si rimanda subito
    }
}

static void forgetNode(int i) {
  uint16_t id = nodes[i].id;
  memset(&nodes[i], 0, sizeof(Node));
  memset(&rt[i], 0, sizeof(NodeRt));
  for (int k = 0; k < MAX_PEERS; k++) {
    if (!nodes[k].id) continue;
    // termostati che usavano questo sensore: restano senza
    if (nodes[k].thermoSrc == id) { nodes[k].thermoSrc = 0; uiNodeChanged(k); }
    // strade scelte che passavano da lui: tornano automatiche
    if (nodes[k].route == i + 1) { nodes[k].route = 0; sendPeerSet(k); uiNodeChanged(k); }
  }
  saveNodes();
  sendPeerSync();
  uiNodeRemoved(id);
}

// ============================================================
// Comandi
// ============================================================
static bool checkChannel(int i, uint8_t ch) {
  if (ch < nodes[i].channels) return true;
  notify(true, "%s: canale %u inesistente", nodes[i].name, ch);
  return false;
}

bool nodeSet(int i, uint8_t ch, bool on) {
  return checkChannel(i, ch) && sendCmd(i, CMD_SET, ch, on, newTag());
}

bool nodeToggle(int i, uint8_t ch) {
  return checkChannel(i, ch) && sendCmd(i, CMD_TOGGLE, ch, 0, newTag());
}

bool nodeGet(int i) { return sendCmd(i, CMD_GET, 0, 0, newTag()); }

bool nodePowerOn(int i, uint8_t mode) {
  if (mode > POWER_ON_LAST) return false;
  return sendCmd(i, CMD_POWER_ON, 0, mode, newTag());
}

static bool motorOk(int i) {
  if (nodes[i].type == NODE_MOTOR) return true;
  notify(true, "%s non è un motore", nodes[i].name);
  return false;
}
bool nodeMove(int i, uint8_t pct) { return motorOk(i) && pct <= 100 && sendCmd(i, CMD_MOVE, 0, pct, newTag()); }
bool nodeStop(int i) { return motorOk(i) && sendCmd(i, CMD_STOP, 0, 0, newTag()); }
bool nodeJog(int i, int steps) {   // fino a 4080 passi in sedicesimi, oltre in quarti di giro (max 64 giri)
  int a = abs(steps);
  bool coarse = a > 255 * 16;
  int v = coarse ? min(255, max(1, (a + 512) / 1024)) : min(255, max(1, a / 16));
  return motorOk(i) && sendCmd(i, CMD_JOG, (steps < 0 ? 1 : 0) | (coarse ? 2 : 0), v, newTag());
}
bool nodeCalib(int i, uint8_t what, uint8_t value) { return motorOk(i) && sendCmd(i, CMD_CALIB, what, value, newTag()); }

// ---------------- Termostato ----------------
static bool thermoOk(int i) {
  if (nodes[i].type == NODE_THERMO) return true;
  notify(true, "%s non è un termostato", nodes[i].name);
  return false;
}
static bool sendCmd16(int i, uint8_t code, int16_t v, uint16_t tag) {
  return sendCmd(i, code, (uint16_t)v >> 8, v & 0xFF, tag);
}
bool nodeThermoMode(int i, uint8_t mode) { return thermoOk(i) && mode <= TM_ON && sendCmd(i, CMD_THERMO, TC_MODE, mode, newTag()); }
bool nodeSetpoint(int i, float c) {
  if (!thermoOk(i)) return false;
  if (isnan(c) || c < -20 || c > 90) { notify(true, "%s: soglia fuori dai limiti (da -20 a 90 °C)", nodes[i].name); return false; }
  return sendCmd16(i, CMD_SETPOINT, lroundf(c * 10), newTag());
}
bool nodeHyst(int i, float c) {
  if (!thermoOk(i)) return false;
  int v = lroundf(c * 10);
  if (isnan(c) || v < 1 || v > 50) { notify(true, "%s: isteresi fuori dai limiti (da 0,1 a 5 °C)", nodes[i].name); return false; }
  return sendCmd(i, CMD_THERMO, TC_HYST, v, newTag());
}
static bool printerOk(int i) {
  if (nodes[i].type == NODE_PRINTER) return true;
  notify(true, "%s non è una stampante", nodes[i].name);
  return false;
}
bool nodePrinterSpeed(int i, int pct) {
  if (!printerOk(i)) return false;
  if (pct < 10 || pct > 300) { notify(true, "%s: velocità fuori dai limiti (da 10 a 300 %%)", nodes[i].name); return false; }
  return sendCmd16(i, CMD_SPEED, pct, newTag());
}
bool nodePrinterPause(int i, bool pausa) { return printerOk(i) && sendCmd(i, CMD_PAUSE, 0, pausa, newTag()); }
bool nodePrinterAvanti(int i) { return printerOk(i) && sendCmd(i, CMD_PAUSE, 0, 2, newTag()); }
bool nodeThermoCool(int i, bool cool) { return thermoOk(i) && sendCmd(i, CMD_THERMO, TC_COOL, cool, newTag()); }
bool nodeThermoSource(int i, uint16_t srcId, uint8_t kind) {
  if (!thermoOk(i)) return false;
  if (kind != M_TEMP && kind != M_TEMP2) kind = M_TEMP;
  if (srcId && findById(srcId) < 0) { notify(true, "Sensore non trovato"); return false; }
  nodes[i].thermoSrc = srcId;
  nodes[i].thermoKind = kind;
  saveNodes();
  rt[i].thermoSentAt = 0;   // la nuova temperatura parte subito
  uiNodeChanged(i);
  return true;
}
float thermoSourceTemp(int i) {
  int j = findById(nodes[i].thermoSrc);
  if (j < 0 || !rt[j].online) return NAN;
  return nodeMeasure(j, nodes[i].thermoKind == M_TEMP2 ? M_TEMP2 : M_TEMP);
}
// Manda a ogni termostato la temperatura del suo sensore: subito quando cambia, comunque ogni minuto.
// Il nodo decide da solo; se non riceve niente per 5 minuti spegne il relè.
static void thermoFeed() {
  static uint32_t last = 0;
  if (millis() - last < 500) return;
  last = millis();
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!nodes[i].id || nodes[i].type != NODE_THERMO || !nodes[i].confirmed || nodeOnWifi(i)) continue;
    if (!rt[i].online) { rt[i].thermoSentAt = 0; continue; }
    float t = thermoSourceTemp(i);
    int16_t v = isnan(t) ? TEMP_NONE : (int16_t)lroundf(t * 10);
    if (rt[i].thermoSentAt && v == rt[i].thermoSent && millis() - rt[i].thermoSentAt < 60000) continue;
    if (!sendCmd16(i, CMD_TEMP, v, TAG_SILENT)) continue;
    if (v != rt[i].thermoSent) uiNodeChanged(i);   // pagina e HMI vedono la temperatura nuova anche sul termostato
    rt[i].thermoSent = v;
    rt[i].thermoSentAt = millis() | 1;
  }
}

bool nodeRemove(int i) {
  if (nodeOnBattery(i)) {
    // un sensore a batteria potrebbe non svegliarsi più (spento, batteria scarica): si toglie subito dal registro.
    // Se è acceso continua a mandare i suoi messaggi alla radio, che li scarta: va resettato a mano per riabbinarlo.
    notify(false, "%s rimosso. Per riabbinarlo resetta il sensore: premi RST 5 volte di fila",
           nodes[i].name);
    forgetNode(i);
    return true;
  }
  rt[i].removeTag = newTag();
  if (sendCmd(i, CMD_UNPAIR, 0, 0, rt[i].removeTag)) return true;
  rt[i].removeTag = 0;
  return false;
}

void nodeSetAlexa(int i, bool visible) {
  if (visible) nodes[i].opts &= ~OPT_NO_ALEXA;
  else nodes[i].opts |= OPT_NO_ALEXA;
  saveNodes();
  uiNodeChanged(i);
}

void nodeSetConferma(int i, bool on) {
  if (on) nodes[i].opts |= OPT_CONFERMA;
  else nodes[i].opts &= ~OPT_CONFERMA;
  saveNodes();
  uiNodeChanged(i);
}

void nodeSetMqtt(int i, bool visible) {
  if (visible) nodes[i].opts &= ~OPT_NO_MQTT;
  else nodes[i].opts |= OPT_NO_MQTT;
  saveNodes();
  uiNodeChanged(i);
}

// ============================================================
// Rete a maglia
// ============================================================
bool nodeCanRepeat(int i) { return !nodeOnWifi(i) && !nodeOnBattery(i) && rt[i].fw >= 3; }
bool nodeRepeats(int i) { return !(nodes[i].opts & OPT_NO_REPEAT); }

static uint16_t repeaterTag = 0;   // ultimo CMD_REPEATER: l'esito lo dice a parole

bool nodeSetRepeater(int i, bool on) {
  if (nodeOnWifi(i) || nodeOnBattery(i)) return false;
  if (on) nodes[i].opts &= ~OPT_NO_REPEAT;
  else nodes[i].opts |= OPT_NO_REPEAT;
  saveNodes();
  uiNodeChanged(i);
  repeaterTag = newTag();
  return sendCmd(i, CMD_REPEATER, 0, on, repeaterTag);
}

uint16_t nodeRoute(int i) {
  uint8_t r = nodes[i].route;
  if (r == ROUTE_DIRECT) return VIA_DIRECT;
  if (r && r <= MAX_PEERS && nodes[r - 1].id) return nodes[r - 1].id;
  return 0;
}

bool nodeSetRoute(int i, uint16_t via) {
  if (nodeOnWifi(i)) return false;
  uint8_t r = 0;
  if (via == VIA_DIRECT) r = ROUTE_DIRECT;
  else if (via) {
    int k = findById(via);
    if (k < 0 || k == i || nodeOnWifi(k) || nodeOnBattery(k)) { notify(true, "Ripetitore non valido"); return false; }
    r = k + 1;
  }
  nodes[i].route = r;
  saveNodes();
  sendPeerSet(i);
  uiNodeChanged(i);
  return true;
}

static void linkCount(int i, bool ok, int n = 1) {
  NodeRt& r = rt[i];
  for (; n > 0; n--) {
    if (r.linkTot >= 64) { r.linkTot /= 2; r.linkOk /= 2; }
    r.linkTot++;
    if (ok) r.linkOk++;
  }
}

int nodeLinkPct(int i) { return rt[i].linkTot >= 8 ? (rt[i].linkOk * 100 + rt[i].linkTot / 2) / rt[i].linkTot : -1; }

void nodeEdit(int i, const char* name, const char* room) {
  if (name && *name) copyText(nodes[i].name, NAME_LEN, name);
  if (room) copyText(nodes[i].room, ROOM_LEN, room);
  saveNodes();
  uiNodeChanged(i);
}

// ============================================================
// Abbinamento
// ============================================================
// Apre la finestra per 60 s; se è già aperta la allunga e tiene i dispositivi già trovati.
void pairOpen() {
  if (!pairUntil) nCands = 0;
  pairUntil = millis() + PAIR_WINDOW_MS;
  if (!pairUntil) pairUntil = 1;
  Serial.println("Abbinamento aperto per 60 s: accendi il nodo, o se era già abbinato premi il suo RST 5 volte di fila.");
  uiPairChanged();
}

void pairClose() {
  if (!pairUntil) return;
  pairUntil = 0;
  Serial.println("Finestra di abbinamento chiusa.");
  uiPairChanged();
}

uint32_t pairSecondsLeft() {
  if (!pairUntil) return 0;
  int32_t left = (int32_t)(pairUntil - millis());
  return left > 0 ? (left + 999) / 1000 : 0;
}

bool pairAccept(int k, const char* name, const char* room) {
  if (!pairUntil) { notify(true, "Finestra di abbinamento chiusa: riaprila"); return false; }
  if (k < 0 || k >= nCands) { notify(true, "Dispositivo non valido"); return false; }
  Candidate& c = cands[k];
  int i = findByMac(c.mac);
  uint16_t id = i >= 0 ? nodes[i].id : freeId();
  if (i < 0) for (int s = 0; s < MAX_PEERS; s++) if (!nodes[s].id) { i = s; break; }
  if (i < 0 || !id) { notify(true, "Registro pieno (massimo %d dispositivi)", MAX_PEERS); return false; }

  // scheda già nel registro e dello stesso tipo (caricata via USB, RST 5 volte, tornata da un'altra casa): restano
  // le scelte fatte dalla pagina (Alexa/MQTT, conferma, ripetitore, strada, sensore del termostato, misure viste)
  Node prima = nodes[i];
  bool stessa = prima.id && prima.type == c.hello.nodeType;
  memset(&nodes[i], 0, sizeof(Node));
  memset(&rt[i], 0, sizeof(NodeRt));
  if (stessa) {
    nodes[i].opts = prima.opts;
    nodes[i].route = prima.route;
    nodes[i].thermoSrc = prima.thermoSrc;
    nodes[i].thermoKind = prima.thermoKind;
    nodes[i].measKinds = prima.measKinds;
  }
  nodes[i].id = id;
  memcpy(nodes[i].mac, c.mac, 6);
  bool wifi = c.hello.caps & CAP_WIFI;
  // RNG hardware (la radio WiFi è accesa). Per i dispositivi WiFi è la chiave con cui si fanno riconoscere
  // (telecamera: anche la chiave d'accesso a foto e diretta)
  esp_fill_random(nodes[i].key, KEY_LEN);
  nodes[i].type = c.hello.nodeType;
  nodes[i].channels = c.hello.channels;
  nodes[i].caps = c.hello.caps;
  rt[i].fw = c.hello.fw;
  rt[i].via = c.via;
  if (name && *name) copyText(nodes[i].name, NAME_LEN, name);
  else snprintf(nodes[i].name, NAME_LEN, "%s_%u", nodeTypeName(c.hello.nodeType), id);
  copyText(nodes[i].room, ROOM_LEN, room);
  saveNodes();

  if (wifi) {
    wifiDevPaired(c.mac, id);  // il dispositivo risponde con il suo stato: da lì è confermato
  } else {
    sendPeerSet(i);
    radio.send(U_PAIR_OK, &id, 2);
  }
  Serial.printf("Inviato PAIR_OK a %s: id %u \"%s\". Attendo conferma dal nodo...\n", macStr(c.mac), id, nodes[i].name);

  // tolto dall'elenco dei trovati
  for (int m = k; m < nCands - 1; m++) cands[m] = cands[m + 1];
  nCands--;
  uiNodeChanged(i);
  uiPairChanged();
  return true;
}

// ============================================================
// Stato dei nodi
// ============================================================
static void printRelay(int i) {
  const RelayState& r = rt[i].relay;
  Serial.printf("[nodo %u %s] stato:", nodes[i].id, nodes[i].name);
  for (int c = 0; c < r.channels; c++) Serial.printf(" ch%d=%s", c, (r.mask >> c) & 1 ? "ON" : "off");
  static const char* po[] = {"off", "on", "ultimo"};
  Serial.printf("  (dopo blackout: %s)\n", r.powerOn <= 2 ? po[r.powerOn] : "?");
}

static void setBattery(int i, uint16_t mV) {
  if (!mV) return;
  rt[i].batt_mV = mV;
  if (mV < LOW_BATT_MV && !rt[i].lowBattWarned) {
    rt[i].lowBattWarned = true;
    notify(true, "%s: batteria scarica (%.2f V)", nodes[i].name, mV / 1000.0);
    char v[16];
    snprintf(v, sizeof(v), "%.2f V", mV / 1000.0);
    storicoEvento(EV_BATTERIA, i, v);
  } else if (mV > LOW_BATT_MV + 100) {
    rt[i].lowBattWarned = false;
  }
}

// STATE di un sensore. true = riconosciuto
// Un sensore che c'era (misura già vista e salvata in nodes[].measKinds) e ora manca: contatto, chip guasto o non
// trovato all'avvio. Una riga nello storico quando comincia e una quando torna. Le misure già viste restano salvate
// (si tolgono solo togliendo il dispositivo). Home Assistant e Tuya mandano anche stati parziali: esclusi.
static void controllaMisure(int i) {
  NodeRt& r = rt[i];
  if (nodeEsterno(i)) {
    if (nodes[i].measKinds != r.measMask) { nodes[i].measKinds = r.measMask; saveNodes(); }
    return;
  }
  static const char* nome[M_COUNT] = {"?", "temperatura", "umidità", "pressione", "luce", "CO2", "rumore",
                                      "picco di rumore", "gas", "temperatura 2", "potenza", "energia", "corrente",
                                      "tensione"};
  uint16_t manca = nodes[i].measKinds & ~r.measMask;
  if (manca != r.measManca) {
    char t[96];
    if (manca) {
      int n = snprintf(t, sizeof(t), "sensore non risponde, manca");
      const char* sep = ": ";
      for (uint8_t k = 1; k < M_COUNT && n < (int)sizeof(t) - 20; k++)
        if (manca & (1 << k)) { n += snprintf(t + n, sizeof(t) - n, "%s%s", sep, nome[k]); sep = ", "; }
      storicoEvento(EV_AVVISO, i, t);
    } else {
      storicoEvento(EV_AVVISO, i, "sensore di nuovo a posto");
    }
    r.measManca = manca;
  }
  uint16_t tutte = nodes[i].measKinds | r.measMask;
  if (nodes[i].measKinds != tutte) { nodes[i].measKinds = tutte; saveNodes(); }
}

static bool sensorState(int i, const uint8_t* pl, uint8_t len) {
  NodeRt& r = rt[i];
  uint8_t t = nodes[i].type;
  if (t == NODE_TEMP_HUM && len == sizeof(TempHumState)) {
    TempHumState s;
    memcpy(&s, pl, sizeof(s));
    r.hasTH = true;
    r.temp_c100 = s.temp_c100;
    r.hum_c100 = s.hum_c100;
    setBattery(i, s.batt_mV);
    Serial.printf("[nodo %u %s] %.2f °C  %.1f %%", nodes[i].id, nodes[i].name, s.temp_c100 / 100.0, s.hum_c100 / 100.0);
  } else if (t == NODE_SENSORS && len >= SENSORS_STATE_LEN(0)) {
    SensorsState s;
    memset(&s, 0, sizeof(s));
    memcpy(&s, pl, min((size_t)len, sizeof(s)));
    uint8_t cnt = min((uint8_t)s.count, (uint8_t)MAX_MEASURES);
    if (len < SENSORS_STATE_LEN(cnt)) return false;
    r.measMask = 0;
    Serial.printf("[nodo %u %s]", nodes[i].id, nodes[i].name);
    for (int k = 0; k < cnt; k++) {
      uint8_t kind = s.m[k].kind;
      if (!kind || kind >= M_COUNT) continue;
      r.meas[kind] = s.m[k].value;
      r.measChip[kind] = s.m[k].chip;
      r.measMask |= 1 << kind;
      Serial.printf(" %s=%.1f(%s)", measKey(kind), measValue(kind, s.m[k].value), chipName(s.m[k].chip));
    }
    controllaMisure(i);
    setBattery(i, s.batt_mV);
  } else if ((t == NODE_PIR || t == NODE_CONTACT) && len == sizeof(BinaryState)) {
    BinaryState s;
    memcpy(&s, pl, sizeof(s));
    // storico: movimento quando comincia, contatto a ogni cambio (non il primo stato dopo un riavvio)
    if (t == NODE_PIR && s.active && !(r.hasBin && r.active)) storicoEvento(EV_MOVIMENTO, i);
    if (t == NODE_CONTACT && r.hasBin && r.active != (bool)s.active) storicoEvento(s.active ? EV_APERTO : EV_CHIUSO, i);
    if (!r.hasBin || r.active != (bool)s.active) r.changedAt = millis();
    r.hasBin = true;
    r.active = s.active;
    setBattery(i, s.batt_mV);
    Serial.printf("[nodo %u %s] %s", nodes[i].id, nodes[i].name,
                  t == NODE_PIR ? (s.active ? "MOVIMENTO" : "nessun movimento") : (s.active ? "APERTO" : "chiuso"));
  } else {
    return false;
  }
  if (r.batt_mV) Serial.printf("  batteria %.2f V", r.batt_mV / 1000.0);
  Serial.println();
  return true;
}

float nodeMeasure(int i, uint8_t kind) {
  if (i < 0 || kind >= M_COUNT) return NAN;
  const NodeRt& r = rt[i];
  if (r.measMask & (1 << kind)) return measValue(kind, r.meas[kind]);
  if (r.hasTH && kind == M_TEMP) return r.temp_c100 / 100.0f;
  if (r.hasTH && kind == M_HUM) return r.hum_c100 / 100.0f;
  return NAN;
}

static void touch(int i, int8_t rssi) {
  rt[i].lastSeen = millis();
  if (!rt[i].lastSeen) rt[i].lastSeen = 1;
  rt[i].rssi = rssi;
  bool changed = false;
  if (!nodes[i].confirmed) {
    nodes[i].confirmed = 1;
    saveNodes();
    notify(false, "%s abbinato", nodes[i].name);
    changed = true;
  }
  if (!rt[i].online) {
    rt[i].online = true;
    if (rt[i].wentOffline) { storicoEvento(EV_ONLINE, i); diagTornato(i); }
    rt[i].riavvioAt = 0;
    Serial.printf("[nodo %u %s] online (RSSI %d)\n", nodes[i].id, nodes[i].name, rssi);
    changed = true;
  }
  if (changed) uiNodeChanged(i);
}

static void checkTimers() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  for (int i = 0; i < MAX_PEERS; i++) {
    // riavvio annunciato (aggiornamento...) e non tornato dopo 3 minuti: si scrive, così si sa cosa stava facendo
    if (nodes[i].id && !rt[i].online && rt[i].riavvioAt && !rt[i].riavvioNonTornato && millis() - rt[i].riavvioAt > 180000) {
      rt[i].riavvioNonTornato = true;
      char t[64];
      snprintf(t, sizeof(t), "non è tornato dopo il riavvio per %s", rt[i].riavvioPerche);
      storicoEvento(EV_ERRORE, i, t);
      uiNodeChanged(i);
    }
    if (!nodes[i].id || !rt[i].online) continue;
    if (millis() - rt[i].lastSeen > offlineMs(i)) {
      rt[i].online = false;
      rt[i].wentOffline = true;
      eventoOffline(i);
      Serial.printf("[nodo %u %s] OFFLINE (nessun messaggio da %u s)\n", nodes[i].id, nodes[i].name,
                    (millis() - rt[i].lastSeen) / 1000);
      uiNodeChanged(i);
    }
  }
  if (pairUntil && (int32_t)(millis() - pairUntil) >= 0) pairClose();

  static uint32_t lastDropped = 0;
  uint32_t d = radio.stats().dropped;
  if (d != lastDropped) {
    notify(true, "La radio non risponde sulla UART (%u pacchetti persi): radio accesa? fili?", d);
    lastDropped = d;
  }
}

// ============================================================
// Prova di carico
// ============================================================
static void stressNext() {
  if (!stress.active) return;
  if (stress.sent >= stress.total) {
    stress.active = false;
    uint32_t ms = millis() - stress.tStart;
    Serial.println("\n===== PROVA COMPLETATA =====");
    Serial.printf("comandi: %u  ok: %u  falliti: %u  ritrasmissioni ESP-NOW: %u\n",
                  stress.total, stress.ok, stress.fail, stress.retx);
    if (stress.ok) {
      Serial.printf("latenza totale ms (ESP rete -> nodo -> ESP rete): min %.2f  media %.2f  max %.2f\n",
                    stress.minUs / 1000.0, stress.sumUs / 1000.0 / stress.ok, stress.maxUs / 1000.0);
      Serial.printf("di cui ESP-NOW (radio <-> nodo), media ms: %.2f\n", stress.sumRadioUs / 1000.0 / stress.ok);
    }
    Serial.printf("durata: %.1f s (%.0f comandi/s)\n", ms / 1000.0, stress.total * 1000.0 / (ms ? ms : 1));
    Serial.println("Confronta con 'stato' sul monitor del nodo: comandi eseguiti = ok.");
    nodeGet(stress.idx);  // aggiorna lo stato sulla pagina web
    return;
  }
  stress.sent++;
  stress.tag = newTag();
  stress.t0us = micros();
  stress.sentAt = millis();
  // coda verso la radio piena: conta come fallito e riprova al prossimo giro di checkStress (non ricorsivo: con
  // migliaia di comandi la ricorsione consumava tutto lo stack)
  if (!sendCmd(stress.idx, CMD_TOGGLE, 0, 0, stress.tag)) { stress.fail++; stress.pausa = true; }
}

bool stressStart(int i, uint32_t n) {
  if (stress.active) return false;
  memset(&stress, 0, sizeof(stress));
  stress.active = true;
  stress.idx = i;
  stress.total = n;
  stress.minUs = UINT32_MAX;
  stress.tStart = millis();
  Serial.printf("Prova: %u toggle verso il nodo %u...\n", n, nodes[i].id);
  stressNext();
  return true;
}

void stressStop() {
  if (stress.active) { stress.total = stress.sent; Serial.println("interrotta, attendo l'ultimo comando"); }
}

static void stressResult(const UResult& r) {
  if (r.status == RES_OK) {
    uint32_t us = micros() - stress.t0us;
    stress.ok++;
    stress.sumUs += us;
    stress.sumRadioUs += r.latency_us;
    if (us < stress.minUs) stress.minUs = us;
    if (us > stress.maxUs) stress.maxUs = us;
  } else {
    stress.fail++;
  }
  if (r.attempts) stress.retx += r.attempts - 1;
  stressNext();
}

static void checkStress() {
  if (stress.active && stress.pausa) {
    if (millis() - stress.sentAt > 50) { stress.pausa = false; stressNext(); }
    return;
  }
  // risultato mai arrivato (pacchetto UART perso): conta come fallito e prosegue
  if (stress.active && millis() - stress.sentAt > STRESS_TIMEOUT_MS) {
    stress.fail++;
    stressNext();
  }
}

// ============================================================
// Messaggi dalla radio
// ============================================================
static void onHello(const UHello& u) {
  if (!pairUntil) {
    if (coreVerbose) Serial.printf("HELLO da %s ignorato (abbinamento chiuso)\n", macStr(u.mac));
    return;
  }
  // nodo già accettato che non ha ricevuto il PAIR_OK: lo rimando
  int i = findByMac(u.mac);
  if (i >= 0 && !nodes[i].confirmed) {
    radio.send(U_PAIR_OK, &nodes[i].id, 2);
    return;
  }
  for (int k = 0; k < nCands; k++)
    if (memcmp(cands[k].mac, u.mac, 6) == 0) {
      bool cambia = cands[k].via != u.via;
      cands[k].rssi = u.rssi;
      cands[k].via = u.via;
      if (cambia) uiPairChanged();
      return;
    }
  if (nCands >= MAX_CANDS) return;
  Candidate& c = cands[nCands];
  memcpy(c.mac, u.mac, 6);
  c.hello = u.hello;
  c.rssi = u.rssi;
  c.known = i;
  c.via = u.via;
  Serial.printf("TROVATO [%d] %s  tipo %s  canali %u  RSSI %d  fw %u%s\n", nCands, macStr(c.mac),
                nodeTypeName(c.hello.nodeType), c.hello.channels, c.rssi, c.hello.fw,
                i >= 0 ? "  (gia' registrato, verra' riabbinato)" : "");
  Serial.printf("  -> 'accetta %d [nome] [stanza]'\n", nCands);
  nCands++;
  uiPairChanged();
}

static void onResult(const UResult& r) {  // (dichiarata più in alto)
  int i = findById(r.id);
  if (i < 0) return;
  if (r.status == RES_OK) touch(i, r.rssi);
  if (!nodeOnWifi(i) && (r.status == RES_OK || r.status == RES_NO_ACK)) linkCount(i, r.status == RES_OK);
  if (diagTag(r.tag)) { diagEsito(i, r.status == RES_OK, r.ackResult); return; }
  if (r.tag & OTA_TAG_BIT) { otaOnResult(r); return; }
  if (repeaterTag && r.tag == repeaterTag) {
    repeaterTag = 0;
    if (r.status == RES_OK && r.ackResult == ACK_OK)
      notify(false, nodeRepeats(i) ? "%s: fa da ripetitore" : "%s: non fa più da ripetitore", nodes[i].name);
    else if (r.status == RES_OK) notify(true, "%s: il firmware non fa da ripetitore, aggiornalo", nodes[i].name);
    else notify(true, "%s non risponde: riprova quando è online", nodes[i].name);
    return;
  }

  if (rt[i].removeTag && r.tag == rt[i].removeTag) {
    if (r.status == RES_OK || nodeOnWifi(i)) notify(false, "%s rimosso", nodes[i].name);
    else notify(true, "%s rimosso, ma non ha risposto: resettalo a mano (RST 5 volte di fila)", nodes[i].name);
    forgetNode(i);
    return;
  }
  if (stress.active && r.tag == stress.tag) { stressResult(r); return; }

  const char* name = nodes[i].name;
  switch (r.status) {
    case RES_OK:
      if (r.ackResult != ACK_OK) notify(true, "%s: comando rifiutato (codice %u)", name, r.ackResult);
      else if (r.tag != TAG_SILENT)
        Serial.printf("[nodo %u %s] ACK in %.1f ms (%u tentativi)\n", r.id, name, r.latency_us / 1000.0, r.attempts);
      break;
    case RES_NO_ACK:
      if (r.tag == TAG_SILENT) Serial.printf("[nodo %u %s] non risponde\n", r.id, name);
      else {
        notify(true, "%s non risponde", name);
        storicoEvento(EV_ERRORE, i, "non risponde");
      }
      break;
    case RES_QUEUE_FULL:
      notify(true, "%s: troppi comandi in coda", name);
      break;
    case RES_UNKNOWN_ID:
      Serial.printf("[nodo %u %s] la radio non lo conosce: risincronizzo\n", r.id, name);
      {
        static uint32_t last = 0;   // più comandi rifiutati insieme: una risincronizzazione basta
        if (!last || millis() - last > 2000) { last = millis(); radioSync(); }
      }
      break;
  }
}

// ============================================================
// MAC della radio
// ============================================================
// I nodi abbinati mandano i messaggi al MAC della radio che li ha abbinati. L'ESP rete lo ricorda (NVS "radiomac",
// anche nella copia del registro sulla microSD): se si presenta una radio diversa e ci sono nodi radio nel
// registro, le manda U_SET_MAC con quello vecchio; la radio lo salva e si riavvia, e i nodi continuano a funzionare.
// Con il MAC va anche il limite dei numeri di sequenza della radio di prima (U_RADIO_SEQ, NVS "radioseq"): i nodi
// accettano solo numeri più alti dell'ultimo ricevuto.
static uint8_t radioMacSaved[6];
static bool radioMacKnown = false;
static uint32_t radioSeqMax = 0;
static uint32_t macSentAt = 0;          // U_SET_MAC mandato (0 = no): se la radio non lo prende, si avvisa
static bool macTried = false;           // già mandato a questa radio (si riprova al suo prossimo avvio)

static bool anyRadioNode() {
  for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id && !nodeOnWifi(i)) return true;
  return false;
}

void radioMacRemember(const uint8_t mac[6]) {
  memcpy(radioMacSaved, mac, 6);
  radioMacKnown = true;
  prefs.putBytes("radiomac", mac, 6);
  storicoCopiaRegistro();
}

void radioSeqRemember(uint32_t seq) {
  if (seq <= radioSeqMax) return;
  radioSeqMax = seq;
  prefs.putUInt("radioseq", seq);   // una volta ogni SEQ_BLOCK messaggi della radio
  storicoCopiaRegistro();
}

bool radioMacGet(uint8_t mac[6], uint32_t* seq) {
  if (radioMacKnown) memcpy(mac, radioMacSaved, 6);
  if (seq) *seq = radioSeqMax;
  return radioMacKnown;
}

// false = U_SET_MAC mandato: la radio si riavvia e si ripresenta
static bool checkRadioMac(const uint8_t mac[6]) {
  if (!radioMacKnown || !anyRadioNode()) {   // prima radio, o nessun nodo da tenere: si prende questa
    if (!radioMacKnown || memcmp(radioMacSaved, mac, 6)) radioMacRemember(mac);
    macSentAt = 0;
    return true;
  }
  if (!memcmp(radioMacSaved, mac, 6)) {
    if (macSentAt) notify(false, "Radio nuova: ora usa il MAC della precedente, i dispositivi restano abbinati");
    macSentAt = 0;
    return true;
  }
  if (macTried) return true;   // in attesa (o non lo prende: l'avviso lo dà checkRadioMacTimeout)
  macTried = true;
  macSentAt = millis() | 1;
  char nuovo[18];
  strlcpy(nuovo, macStr(mac), sizeof(nuovo));
  notify(false, "Radio nuova (MAC %s): le do il MAC della precedente (%s) per non riabbinare i dispositivi",
         nuovo, macStr(radioMacSaved));
  USetMac m;
  memcpy(m.mac, radioMacSaved, 6);
  m.seqMin = radioSeqMax + SEQ_BLOCK;   // la precedente può aver usato tutto il blocco che aveva riservato
  radio.send(U_SET_MAC, &m, sizeof(m));
  return false;
}

static void checkRadioMacTimeout() {
  if (macSentAt && millis() - macSentAt > 10000) {
    macSentAt = 0;
    macTried = false;   // al prossimo avvio della radio (per esempio dopo il suo aggiornamento) si riprova
    notify(true, "La radio non ha preso il MAC della precedente: aggiornane il firmware");
    radioSync();
  }
}

static void onUart(uint8_t type, const uint8_t* data, uint8_t len) {
  switch (type) {
    case U_RETE_RIAVVIATA: {   // la radio ci ha riavviato dal pin RST perché tacevamo
      if (len != sizeof(URiavviata)) return;
      URiavviata r;
      memcpy(&r, data, sizeof(r));
      char t[120];
      snprintf(t, sizeof(t), "ESP rete riavviata dalla radio: non rispondeva da %u minuti", r.minuti);
      if (r.volte > 1) snprintf(t + strlen(t), sizeof(t) - strlen(t), " (%u tentativi)", r.volte);
      notify(true, "%s", t);
      storicoEvento(EV_ERRORE, -1, t);
      break;
    }

    case U_RADIO_SEQ: {
      if (len != 4) return;
      uint32_t s;
      memcpy(&s, data, 4);
      radioSeqRemember(s);
      break;
    }

    case U_READY: {
      if (len != sizeof(URadioReady)) return;
      URadioReady r;
      memcpy(&r, data, sizeof(r));
      if (!checkRadioMac(r.mac)) break;   // radio sostituita: prende il MAC della precedente e si riavvia
      Serial.printf("Radio pronta (MAC %s, fw %u): invio il registro\n", macStr(r.mac), r.fw);
      if (strcmp(radioMacTxt, macStr(r.mac))) {
        strlcpy(radioMacTxt, macStr(r.mac), sizeof(radioMacTxt));
        uiWifiChanged();
      }
      radioSync();
      otaOnRadioReady();
      break;
    }

    case U_HELLO: {
      if (len != sizeof(UHello) && len != UHELLO_V1_LEN) return;
      UHello u = {};
      memcpy(&u, data, len);
      onHello(u);
      break;
    }

    case U_LINK: {
      if (len != sizeof(ULink)) return;
      ULink l;
      memcpy(&l, data, sizeof(l));
      int i = findById(l.id);
      if (i < 0) return;
      if (l.lost) linkCount(i, false, l.lost);
      if (rt[i].via != l.via) {
        rt[i].via = l.via;
        int k = findById(l.via);
        Serial.printf("[nodo %u %s] strada: %s%s\n", nodes[i].id, nodes[i].name, l.via ? "tramite " : "diretta",
                      l.via ? (k >= 0 ? nodes[k].name : "?") : "");
        uiNodeChanged(i);
      }
      break;
    }

    case U_STATE:
    case U_HEARTBEAT: {
      if (len < sizeof(UNodeMsg)) return;
      UNodeMsg m;
      memcpy(&m, data, sizeof(m));
      int i = findById(m.id);
      if (i < 0) return;
      touch(i, m.rssi);
      linkCount(i, true);
      const uint8_t* pl = data + sizeof(m);
      uint8_t plen = len - sizeof(m);
      if (type == U_STATE) {
        if (nodes[i].type == NODE_RELAY && plen == sizeof(RelayState)) {
          memcpy(&rt[i].relay, pl, sizeof(RelayState));
          rt[i].hasRelay = true;
          if (!stress.active) {
            printRelay(i);
            uiNodeChanged(i);
          }
        } else if (nodes[i].type == NODE_MOTOR && plen == sizeof(MotorState)) {
          memcpy(&rt[i].motor, pl, sizeof(MotorState));
          rt[i].hasMotor = true;
          const MotorState& m = rt[i].motor;
          if (coreVerbose || !m.moving)
            Serial.printf("[nodo %u %s] motore %u %%%s\n", nodes[i].id, nodes[i].name, m.pct,
                          m.moving ? (m.moving == 1 ? " (apre)" : " (chiude)") : "");
          uiNodeChanged(i);
        } else if (nodes[i].type == NODE_THERMO && plen == sizeof(ThermoState)) {
          memcpy(&rt[i].thermo, pl, sizeof(ThermoState));
          rt[i].hasThermo = true;
          const ThermoState& t = rt[i].thermo;
          Serial.printf("[nodo %u %s] termostato %s, soglia %.1f, rele' %s\n", nodes[i].id, nodes[i].name,
                        t.mode == TM_OFF ? "spento" : t.mode == TM_ON ? "sempre acceso" : "automatico",
                        t.set_c10 / 10.0, t.on ? "ACCESO" : "spento");
          uiNodeChanged(i);
        } else if (plen >= 4 && !memcmp(pl, DIAG_MAGIC, 4)) {
          diagRicevuto(i, (const char*)pl + 4, plen - 4);
        } else if (sensorState(i, pl, plen)) {
          uiNodeChanged(i);
        } else if (coreVerbose) {
          Serial.printf("[nodo %u] STATE %u byte\n", m.id, plen);
        }
      } else {
        if (plen == sizeof(HeartbeatPayload)) {
          HeartbeatPayload hb;
          memcpy(&hb, pl, sizeof(hb));
          setBattery(i, hb.batt_mV);
          if (rt[i].fw != hb.fw) { rt[i].fw = hb.fw; uiNodeChanged(i); }
          if (coreVerbose) Serial.printf("[nodo %u] heartbeat: acceso da %u s, RSSI %d\n", m.id, hb.uptime_s, m.rssi);
        }
        uiNodeChanged(i);  // RSSI aggiornato
      }
      break;
    }

    case U_RESULT: {
      if (len != sizeof(UResult)) return;
      UResult r;
      memcpy(&r, data, sizeof(r));
      onResult(r);
      break;
    }

    case U_RADIO_OTA_RES: {
      if (len != sizeof(URadioOtaRes)) return;
      URadioOtaRes r;
      memcpy(&r, data, sizeof(r));
      otaOnRadioRes(r);
      break;
    }

    case U_STATS: {
      if (len != sizeof(URadioStats)) return;
      URadioStats s;
      memcpy(&s, data, sizeof(s));
      Serial.printf("Radio, ESP-NOW: non validi %u, nodo sconosciuto %u, autenticazione fallita %u, "
                    "replay scartati %u, STATE duplicati %u\n",
                    s.bad, s.unknown, s.authFail, s.replay, s.dupState);
      Serial.printf("Radio, UART: CRC errati %u, pacchetti persi %u, ritrasmissioni %u\n",
                    s.uartCrc, s.uartDropped, s.uartRetries);
      break;
    }
  }
}

// ============================================================
// Dispositivi WiFi
// ============================================================
int nodeByMac(const uint8_t mac[6]) { return findByMac(mac); }

void wifiDevSetIp(int i, uint32_t ip) {
  if (rt[i].ip == ip) return;
  rt[i].ip = ip;
  uiNodeChanged(i);
}

int wifiDevHello(const uint8_t mac[6], uint8_t type, uint8_t channels) {
  int i = findByMac(mac);
  // stesso MAC ma tipo diverso (es. pannello HMI passato da ESPHome, dove era un relè, al firmware nuovo, dove è un
  // nodo sensori): non è più quel dispositivo, si fa trovare come nuovo e accettandolo prende il posto del vecchio
  if (i >= 0 && nodeOnWifi(i) && nodes[i].type == type) {
    touch(i, 0);  // abbinato (alla prima volta diventa confermato)
    return i;
  }
  wifiDevCandidate(mac, type, channels);
  return -1;
}

void wifiDevCandidate(const uint8_t mac[6], uint8_t type, uint8_t channels) {
  UHello u = {};
  memcpy(u.mac, mac, 6);
  u.hello.nodeType = type;
  u.hello.channels = channels;
  u.hello.caps = CAP_WIFI;
  onHello(u);  // candidato, se la finestra di abbinamento è aperta
}

void wifiDevState(int i, const RelayState& s) {
  touch(i, rt[i].rssi);
  if (nodes[i].type != NODE_RELAY) return;
  memcpy(&rt[i].relay, &s, sizeof(s));
  rt[i].hasRelay = true;
  printRelay(i);
  uiNodeChanged(i);
}

// Dispositivo WiFi con sensori (es. il pannello HMI con il suo AHT10): stessa strada dello STATE dei nodi "sensori"
void wifiDevSensors(int i, const SensorsState& s) {
  touch(i, rt[i].rssi);
  uint8_t cnt = min((uint8_t)s.count, (uint8_t)MAX_MEASURES);
  if (sensorState(i, (const uint8_t*)&s, SENSORS_STATE_LEN(cnt))) uiNodeChanged(i);
}

void wifiDevMotion(int i, int motion) {
  touch(i, rt[i].rssi);
  if (nodes[i].type != NODE_CAMERA) return;
  NodeRt& r = rt[i];
  if (motion < 0) {
    r.hasBin = false;
  } else {
    if (motion == 1 && !(r.hasBin && r.active)) storicoEvento(EV_MOVIMENTO, i);
    if (!r.hasBin || r.active != (motion == 1)) r.changedAt = millis();
    r.hasBin = true;
    r.active = motion == 1;
    Serial.printf("[nodo %u %s] %s\n", nodes[i].id, nodes[i].name, r.active ? "MOVIMENTO" : "nessun movimento");
  }
  uiNodeChanged(i);
}

static const char* const FASI_STAMPA[] = {"niente", "stampa", "vaInPausa", "pausa", "ferma", "finita", "fermata", "errore"};
const char* printerFaseNome(uint8_t f) { return f <= PF_ERRORE ? FASI_STAMPA[f] : "niente"; }
uint8_t printerFaseDa(const char* nome) {
  for (uint8_t f = 0; f <= PF_ERRORE; f++) if (!strcmp(nome, FASI_STAMPA[f])) return f;
  return PF_NIENTE;
}

// "2 h 13 min", "45 min", "30 s"
static String durataTesto(uint32_t s) {
  char b[24];
  if (s >= 3600) snprintf(b, sizeof(b), "%lu h %lu min", (unsigned long)(s / 3600), (unsigned long)(s % 3600 / 60));
  else if (s >= 60) snprintf(b, sizeof(b), "%lu min", (unsigned long)(s / 60));
  else snprintf(b, sizeof(b), "%lu s", (unsigned long)s);
  return b;
}

// Stampante 3D: stato nuovo. Ai cambi di fase un evento nello storico (e quindi Telegram): iniziata, finita,
// fermata (tipo "stampa"), interrotta da un errore (tipo "errore"). Il primo stato dopo un riavvio dell'ESP rete
// o un ricollegamento non è un cambio (niente "stampa iniziata" a metà stampa).
void wifiDevPrinter(int i, const PrinterRt& p) {
  touch(i, rt[i].rssi);
  if (nodes[i].type != NODE_PRINTER) return;
  NodeRt& r = rt[i];
  if (r.hasPrinter && p.fase != r.printer.fase) {
    const char* f = p.file;
    if (p.fase == PF_STAMPA && !printerInCorso(r.printer.fase)) storicoEvento(EV_STAMPA, i, (String("iniziata: ") + f).c_str());
    else if (p.fase == PF_FINITA) storicoEvento(EV_STAMPA, i, (String("finita in ") + durataTesto(p.sec) + ": " + f +
                                                 (p.prossimo[0] ? String(". Togli il pezzo e premi Piatto libero: poi stampa ") + p.prossimo : String(""))).c_str());
    else if (p.fase == PF_FERMATA) storicoEvento(EV_STAMPA, i, (String("fermata: ") + f).c_str());
    else if (p.fase == PF_ERRORE) storicoEvento(EV_ERRORE, i, (String("stampa interrotta: ") + p.errore).c_str());
    Serial.printf("[nodo %u %s] stampa: %s\n", nodes[i].id, nodes[i].name, printerFaseNome(p.fase));
  }
  r.printer = p;
  r.hasPrinter = true;
  uiNodeChanged(i);
}

// Citofono: per ora è una telecamera che manda anche {"cmd":"dev_state","ring":1} quando premono il pulsante.
// Più pressioni ravvicinate valgono una sola (pagina e HMI si aprono una volta).
bool wifiDevRing(int i) {
  static const uint32_t RING_GAP_MS = 5000;
  static uint32_t lastRing[MAX_PEERS];
  static bool rang[MAX_PEERS];
  if (i < 0 || i >= MAX_PEERS || !nodes[i].id || nodes[i].type != NODE_CAMERA) return false;
  uint32_t now = millis();
  if (rang[i] && now - lastRing[i] < RING_GAP_MS) return false;
  rang[i] = true;
  lastRing[i] = now;
  Serial.printf("[nodo %u %s] SUONANO AL CITOFONO\n", nodes[i].id, nodes[i].name);
  uiRing(i);
  telegramRing(i);
  return true;
}

void wifiDevAlive(int i, int8_t rssi) {
  touch(i, rssi);
  uiNodeChanged(i);
}

void wifiDevTouch(int i) { touch(i, rt[i].rssi); }

void wifiDevBinary(int i, bool active) {
  touch(i, rt[i].rssi);
  BinaryState s = {active, 0};
  if (sensorState(i, (const uint8_t*)&s, sizeof(s))) uiNodeChanged(i);
}

void wifiDevResult(int i, uint16_t tag, uint8_t ackResult) {
  UResult r = {nodes[i].id, tag, RES_OK, ackResult, 1, rt[i].rssi, 0};
  onResult(r);
}

void wifiDevNoAck(int i, uint16_t tag) {
  UResult r = {nodes[i].id, tag, RES_NO_ACK, 0, 1, 0, 0};
  onResult(r);
}

// Aggiunge al registro un dispositivo che non passa dalla radio (es. un'entità di Home Assistant): id libero, MAC
// locale casuale (serve per la cartella dello storico), chiave casuale, già confermato. Ritorna l'indice o -1.
int nodeAddVirtual(uint8_t type, uint8_t channels, uint8_t caps, uint8_t opts, const char* name, const char* room) {
  uint16_t id = freeId();
  int i = -1;
  for (int s = 0; s < MAX_PEERS; s++) if (!nodes[s].id) { i = s; break; }
  if (i < 0 || !id) return -1;
  memset(&nodes[i], 0, sizeof(Node));
  memset(&rt[i], 0, sizeof(NodeRt));
  nodes[i].id = id;
  do {   // MAC "amministrato localmente" (02:48 = 'H'), diverso da quelli già nel registro: cartella dello storico
    esp_fill_random(nodes[i].mac, 6);
    nodes[i].mac[0] = 0x02;
    nodes[i].mac[1] = 0x48;
  } while (findByMac(nodes[i].mac) != i);
  esp_fill_random(nodes[i].key, KEY_LEN);
  nodes[i].type = type;
  nodes[i].channels = channels;
  nodes[i].caps = caps;
  nodes[i].opts = opts;
  nodes[i].confirmed = 1;
  copyText(nodes[i].name, NAME_LEN, name);
  copyText(nodes[i].room, ROOM_LEN, room);
  saveNodes();
  Serial.printf("[nodo %u %s] aggiunto (%s)\n", id, nodes[i].name, nodeTypeName(type));
  uiNodeChanged(i);
  return i;
}

void wifiDevGone(int i, bool evento) {
  if (!rt[i].online) return;
  rt[i].online = false;
  rt[i].wentOffline = evento;
  if (evento) eventoOffline(i);
  Serial.printf("[nodo %u %s] OFFLINE (WebSocket chiuso)\n", nodes[i].id, nodes[i].name);
  uiNodeChanged(i);
}

void radioPrintStats() {
  const UartLink::Stats& u = radio.stats();
  uint32_t ack = radio.lastAckMs();
  Serial.printf("ESP rete, UART: inviati %u, ricevuti %u, ritrasmissioni %u, persi %u, duplicati %u, "
                "CRC errati %u, coda piena %u; ultimo ACK dalla radio: ",
                u.sent, u.received, u.retries, u.dropped, u.dups, radio.crcErrors(), u.overflow);
  if (ack) Serial.printf("%u s fa\n", (millis() - ack) / 1000);
  else Serial.println("mai");
  radio.send(U_GET_STATS);
}

// ============================================================
void coreMemoria() {
  if (rt) return;
  rt = (NodeRt*)heap_caps_calloc(MAX_PEERS, sizeof(NodeRt), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!rt) rt = (NodeRt*)calloc(MAX_PEERS, sizeof(NodeRt));
  if (!rt) { Serial.println("ERRORE: memoria per lo stato dei nodi esaurita"); abort(); }
}

static TaskHandle_t taskLoop = nullptr;
static volatile bool riavvioChiesto = false;

[[noreturn]] static void riavviaAnnunciando() {
  tuyaSalvaEnergia();   // altrimenti il contatore torna all'ultimo salvataggio (fino a 5 minuti prima)
  radio.send(U_RETE_RIAVVIO);
  uint32_t t0 = millis();
  while (radio.inCoda() && millis() - t0 < 500) { radio.poll(); delay(1); }   // fino all'ACK della radio
  riavvia();
  while (true) {}
}

void reteRiavvia() {
  if (!taskLoop || xTaskGetCurrentTaskHandle() == taskLoop) riavviaAnnunciando();
  riavvioChiesto = true;   // la UART la usa solo il loop
  uint32_t t0 = millis();
  while (millis() - t0 < 3000) delay(10);
  riavvia();   // il loop non ha risposto: senza annuncio
  while (true) {}
}

void coreBegin() {
  taskLoop = xTaskGetCurrentTaskHandle();
  coreMemoria();
  prefs.begin("rete", false);
  loadNodes();
  radioMacKnown = prefs.getBytesLength("radiomac") == 6 && prefs.getBytes("radiomac", radioMacSaved, 6) == 6;
  radioSeqMax = prefs.getUInt("radioseq", 0);
  resetRadio.begin(RETE_RESET_RADIO_PIN);
  radio.begin(Serial1, RETE_UART_RX_PIN, RETE_UART_TX_PIN, onUart, 250);  // due radioSync() di 60 nodi (in PSRAM)
  radioSync();  // se la radio è già accesa; altrimenti lo rifà al suo U_READY
  radio.send(U_WHO);  // la radio si presenta (MAC) anche se era già accesa
}

void corePoll() {
  if (riavvioChiesto) riavviaAnnunciando();
  radio.poll();
  // se la radio tace da 20 s le si manda un pacchetto vuoto: il suo ACK dice che è viva (vedi radioAlive)
  static uint32_t lastPing = 0;
  if (millis() - radio.lastAckMs() > 20000 && millis() - lastPing > 20000) {
    lastPing = millis();
    radio.send(U_PING);
  }
  if (resetRadio.poll(radio.lastRxMs(), otaBusy())) {
    char t[100];
    snprintf(t, sizeof(t), "La radio non risponde da %u minuti: la riavvio", resetRadio.minuti());
    notify(true, "%s", t);
    storicoEvento(EV_ERRORE, -1, t);
  }
  uint16_t minRadio;
  if (uint8_t n = resetRadio.tornata(&minRadio)) {
    char t[100];
    snprintf(t, sizeof(t), "Radio di nuovo raggiungibile (riavvii: %u)", n);
    notify(false, "%s", t);
    radio.send(U_WHO);   // se il suo U_READY di avvio si è perso: si ripresenta e riceve il registro
  }
  checkTimers();
  checkRadioMacTimeout();
  thermoFeed();
  checkStress();
  otaPoll();
}
