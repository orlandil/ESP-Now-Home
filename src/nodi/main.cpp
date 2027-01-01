// ESP-NOW Home — firmware "nodi": nodo relè (NODE_TYPE 1), nodo motore passo-passo (NODE_TYPE 7, vedi motore.h)
// e termostato (NODE_TYPE 8, vedi termostato.h).
// I sensori sono in src/sensori.
//
// Collegamenti predefiniti (ESP32-C3 DevKitM-1), modificabili con build_flags:
//   RELAY_PINS    GPIO dei relè, separati da virgola     (predefinito 4)
//   RELAY_ACTIVE  livello che accende il relè            (predefinito HIGH)
//   BUTTON_PIN    tasto verso GND, pull-up interno       (predefinito 9 = tasto BOOT)
// Tasto: pressione breve = commuta il canale 0. RST premuto 5 volte di fila = dimentica l'abbinamento e ricomincia.
// Aggiornamento del firmware via ESP-NOW dall'ESP rete (MSG_OTA, vedi ota_rx.h): i relè restano comandabili.
#include <Arduino.h>
#include <Preferences.h>
#include "protocol.h"
#include "diag_comune.h"
#include "espnow_link.h"
#include "seq_counter.h"
#include "ota_rx.h"
#include "maglia.h"
#include "fabbrica.h"
#include "fw_usb.h"
#include "orfano.h"
static Orfano orfano;   // orfano.h: abbinato ma la radio non risponde = si fa trovare
#include <esp_wifi.h>

#ifndef NODE_TYPE
#define NODE_TYPE 1
#endif
#ifndef RELAY_PINS
#define RELAY_PINS 4
#endif
#ifndef LED_STATO_PIN
#define LED_STATO_PIN 8   // LED blu della C3 Super Mini (acceso basso): lampi del reset con RST; -1 = nessuno
#endif
#ifndef RELAY_ACTIVE
#define RELAY_ACTIVE HIGH
#endif
#ifndef BUTTON_PIN
#define BUTTON_PIN 9
#endif

#define HELLO_EVERY_MS 3000
#define STATE_RETRY_MS 10000   // se lo STATE non arriva, si riprova dopo 10 s

// ---------------- Abbinamento (NVS) ----------------
struct Pairing {
  uint16_t id;           // 0 = non abbinato
  uint8_t  radioMac[6];
  uint8_t  key[KEY_LEN];
};
static Pairing pairing;
static Preferences prefs;
static SeqCounter seqCounter;
static uint32_t lastRxSeq = 0;      // ultimo comando eseguito (salvato in NVS)
static uint8_t  lastResult = ACK_OK;

// ---------------- Invio affidabile (STATE) ----------------
static struct {
  bool busy;
  uint8_t buf[ESPNOW_MAX_LEN];
  uint8_t len;
  uint32_t seq, sentAt;
  uint8_t attempts;
  bool bcast;            // la strada solita non ha risposto: si riprova tramite chiunque ripeta (maglia.h)
} tx;
static bool stateDirty = false;
static bool diagDirty = false;   // CMD_DIAG: rapporto di diagnosi da mandare
static uint32_t stateRetryAt = 0;
static uint32_t lastHeartbeat = 0;
static uint32_t lastHello = 0;

static struct { uint32_t cmds, dups, replay, authFail, stateOk, stateFail; } stats;

// ============================================================
// Relè
// ============================================================
#if NODE_TYPE == 1
static const uint8_t relayPins[] = {RELAY_PINS};
static const uint8_t NCH = sizeof(relayPins);
static uint8_t mask = 0;
static uint8_t powerOn = POWER_ON_LAST;

static void applyRelays() {
  for (uint8_t c = 0; c < NCH; c++)
    digitalWrite(relayPins[c], ((mask >> c) & 1) ? RELAY_ACTIVE : !RELAY_ACTIVE);
}

static void setChannel(uint8_t ch, bool on) {
  uint8_t m = on ? (mask | (1 << ch)) : (mask & ~(1 << ch));
  if (m == mask) return;
  mask = m;
  applyRelays();
  stateDirty = true;
}

static void persistState() { prefs.putUChar("mask", mask); }
static void hwPoll() {}

static void hwBegin() {
  powerOn = prefs.getUChar("poweron", POWER_ON_LAST);
  uint8_t saved = prefs.getUChar("mask", 0);
  uint8_t all = (1 << NCH) - 1;
  mask = powerOn == POWER_ON_ON ? all : powerOn == POWER_ON_OFF ? 0 : (saved & all);
  for (uint8_t c = 0; c < NCH; c++) pinMode(relayPins[c], OUTPUT);
  applyRelays();
}

static void printState() {
  Serial.print("rele':");
  for (uint8_t c = 0; c < NCH; c++) Serial.printf(" ch%u=%s", c, (mask >> c) & 1 ? "ON" : "off");
  Serial.printf("  dopo blackout: %s\n", powerOn == 0 ? "off" : powerOn == 1 ? "on" : "ultimo");
}

static uint8_t execCmd(const CmdPayload& c) {
  switch (c.code) {
    case CMD_SET:
      if (c.channel >= NCH) return ACK_ERR_ARG;
      setChannel(c.channel, c.value);
      return ACK_OK;
    case CMD_TOGGLE:
      if (c.channel >= NCH) return ACK_ERR_ARG;
      setChannel(c.channel, !((mask >> c.channel) & 1));
      return ACK_OK;
    case CMD_GET:
      stateDirty = true;
      return ACK_OK;
    case CMD_POWER_ON:
      if (c.value > POWER_ON_LAST) return ACK_ERR_ARG;
      powerOn = c.value;
      prefs.putUChar("poweron", powerOn);
      stateDirty = true;
      return ACK_OK;
  }
  return ACK_ERR_CMD;
}

static uint8_t buildState(uint8_t* out) {
  RelayState s = {NCH, mask, powerOn};
  memcpy(out, &s, sizeof(s));
  return sizeof(s);
}

static void buttonShort() {
  setChannel(0, !(mask & 1));
  persistState();
  printState();
}

static bool consoleCmd(const char* cmd, const char* a1) {
  if (strcmp(cmd, "on") && strcmp(cmd, "off") && strcmp(cmd, "toggle")) return false;
  uint8_t ch = a1 ? atoi(a1) : 0;
  if (ch >= NCH) { Serial.println("canale non valido"); return true; }
  setChannel(ch, !strcmp(cmd, "toggle") ? !((mask >> ch) & 1) : !strcmp(cmd, "on"));
  persistState();
  printState();
  return true;
}
#define CONSOLE_HELP "comandi: stato, azzera, reset, on|off|toggle [ch]"

static const HelloPayload helloInfo = {NODE_RELAY, NCH, CAP_BUTTON, FW_VERSION};
static const char FW_ID[] = ENH_FW_ID("nodo", NODE_TYPE, 0);

#elif NODE_TYPE == 7
#include "motore.h"
#elif NODE_TYPE == 8
#include "termostato.h"
#else
#error "src/nodi: NODE_TYPE 1 (rele'), 7 (motore) o 8 (termostato); i sensori sono in src/sensori"
#endif

// ============================================================
// Invio
// ============================================================
static void sendRaw(const uint8_t* buf, size_t len, bool bcast = false) {
  magliaInvia(buf, len, bcast);
}

// ACK per la strada da cui è arrivato il messaggio (src = radio o ripetitore)
static void sendAck(const uint8_t src[6], uint32_t seq, uint8_t result) {
  AckPayload a = {result};
  uint8_t buf[ESPNOW_MAX_LEN];
  magliaRispondi(src, buf, protoBuild(buf, MSG_ACK, pairing.id, seq, &a, sizeof(a), pairing.key, DIR_FROM_NODE));
}

static void setRepeater(bool on) {
  maglia.ripetitore = on;
  prefs.putBool("ripetitore", on);
}

static void sendState() {
  uint8_t pl[MAX_PAYLOAD];
  uint8_t n = buildState(pl);
  stateDirty = false;
  if (!n) return;
  tx.seq = seqCounter.next();
  tx.len = protoBuild(tx.buf, MSG_STATE, pairing.id, tx.seq, pl, n, pairing.key, DIR_FROM_NODE);
  tx.busy = true;
  tx.attempts = 1;
  tx.bcast = false;
  tx.sentAt = millis();
  sendRaw(tx.buf, tx.len);
}

// rapporto di diagnosi: STATE che comincia con DIAG_MAGIC (vedi CMD_DIAG in protocol.h), con ACK come lo STATE
static void sendDiag() {
  diagDirty = false;
  uint8_t pl[4 + DIAG_MAX_TEXT + 1];
  memcpy(pl, DIAG_MAGIC, 4);
  char* b = (char*)pl + 4;
  size_t cap = DIAG_MAX_TEXT + 1;
  int n = diagInizio(b, cap);
  if (maglia.via && n < (int)cap) n += snprintf(b + n, cap - n, "Tramite un ripetitore\n");
  if (maglia.ripetitore && n < (int)cap) n += snprintf(b + n, cap - n, "Fa da ripetitore");
  n = min(n, (int)DIAG_MAX_TEXT);
  tx.seq = seqCounter.next();
  tx.len = protoBuild(tx.buf, MSG_STATE, pairing.id, tx.seq, pl, 4 + n, pairing.key, DIR_FROM_NODE);
  tx.busy = true;
  tx.attempts = 1;
  tx.bcast = false;
  tx.sentAt = millis();
  sendRaw(tx.buf, tx.len);
}

static void sendHeartbeat() {
  HeartbeatPayload hb = {millis() / 1000, 0, FW_VERSION};
  uint8_t buf[ESPNOW_MAX_LEN];
  sendRaw(buf, protoBuild(buf, MSG_HEARTBEAT, pairing.id, seqCounter.next(), &hb, sizeof(hb),
                          pairing.key, DIR_FROM_NODE));
  lastHeartbeat = millis();
}

static void sendHello() {
  uint8_t buf[ESPNOW_MAX_LEN];
  size_t n = protoBuild(buf, MSG_HELLO, 0, 0, &helloInfo, sizeof(helloInfo), nullptr, DIR_FROM_NODE);
  // un HELLO sì e uno no anche tramite i ripetitori: la radio può essere lontana
  static bool tramite = false;
  if ((tramite = !tramite)) linkSend(BROADCAST_MAC, buf, n);
  else magliaInvia(buf, n, true);
  lastHello = millis();
}

// ============================================================
// Abbinamento
// ============================================================
static void unpair() {
  if (pairing.id) linkRemovePeer(pairing.radioMac);
  memset(&pairing, 0, sizeof(pairing));
  maglia.via = false;
  prefs.remove("pairing");
  lastRxSeq = 0;
  prefs.putUInt("rxseq", 0);
  tx.busy = false;
  Serial.println("Abbinamento cancellato: invio HELLO ogni 3 s (apri 'abbina' sulla radio).");
  lastHello = millis() - HELLO_EVERY_MS;
}

static void onPaired() {
  Serial.printf("Abbinato: id %u, radio %s\n", pairing.id, macStr(pairing.radioMac));
  stateDirty = true;
  lastHeartbeat = millis() - HEARTBEAT_MS;  // heartbeat subito
}

// ============================================================
// Ricezione
// ============================================================
static void handlePacket(RxPacket& p) {
  if (!magliaRx(p)) return;   // involucro da inoltrare (fatto) o da scartare
  const MsgHeader* hp = protoCheck(p.data, p.len);
  if (!hp) return;
  MsgHeader h = *hp;
  uint8_t* pl = protoPayload(p.data);

  if (h.type == MSG_PAIR_OK) {
    if (pairing.id && !orfano.attivo(true)) return;  // accettato solo se non abbinato, o se la sua radio tace
    PairOkPayload po;
    uint8_t radio[6];
    if (!magliaPairOk(p.mac, pl, h.len, po, radio) || !po.nodeId) return;
    if (pairing.id) unpair();   // un'altra ESP rete lo ha accettato: si lascia la vecchia
    orfano.senti();
    pairing.id = po.nodeId;
    memcpy(pairing.radioMac, radio, 6);
    memcpy(pairing.key, po.key, KEY_LEN);
    prefs.putBytes("pairing", &pairing, sizeof(pairing));
    magliaImpara(p.mac);
    onPaired();
    return;
  }

  // dalla radio o da un ripetitore: chi l'ha mandato lo dice la cifratura, non il MAC
  if (!pairing.id || !protoIsEncrypted(h.type)) return;
  if (h.nodeId != pairing.id) return;
  if (!protoDecrypt(p.data, p.len, pairing.key, DIR_TO_NODE)) { stats.authFail++; return; }
  orfano.senti();

  if (h.type == MSG_ACK) {
    if (tx.busy && h.seq == tx.seq) { tx.busy = false; stats.stateOk++; magliaImpara(p.mac); }
    return;
  }

  if (h.type == MSG_CMD && h.len == sizeof(CmdPayload)) {
    if (h.seq < lastRxSeq) { stats.replay++; return; }
    if (h.seq == lastRxSeq) { stats.dups++; sendAck(p.mac, h.seq, lastResult); return; }  // ACK perso: lo rimando

    CmdPayload c;
    memcpy(&c, pl, sizeof(c));
    lastRxSeq = h.seq;
    magliaImpara(p.mac);
    if (c.code == CMD_REPEATER) setRepeater(c.value);
    if (c.code == CMD_DIAG) diagDirty = true;
    lastResult = c.code == CMD_UNPAIR || c.code == CMD_REPEATER || c.code == CMD_DIAG ? ACK_OK : execCmd(c);
    sendAck(p.mac, h.seq, lastResult);  // subito, prima delle scritture in flash
    stats.cmds++;
    prefs.putUInt("rxseq", lastRxSeq);
    persistState();
    if (c.code == CMD_UNPAIR) unpair();
    return;
  }

  if (h.type == MSG_OTA && h.len >= 1) {
    if (h.seq < lastRxSeq) { stats.replay++; return; }
    if (h.seq == lastRxSeq) { stats.dups++; sendAck(p.mac, h.seq, lastResult); return; }
    lastRxSeq = h.seq;
    magliaImpara(p.mac);
    lastResult = otaRxHandle(pl, h.len);
    sendAck(p.mac, h.seq, lastResult);
    if (pl[0] != OTA_DATA) prefs.putUInt("rxseq", lastRxSeq);  // non a ogni pezzo: troppe scritture in flash
  }
}

// ============================================================
// Tasto
// ============================================================
// Pressione breve = comando del nodo (relè, motore, termostato). L'abbinamento si cancella con RST 5 volte (setup()).
static void serviceButton() {
  static bool pressed = false;
  static uint32_t since = 0;
  bool now = digitalRead(BUTTON_PIN) == LOW;
  if (now && !pressed) { pressed = true; since = millis(); }
  else if (!now && pressed) {
    pressed = false;
    if (millis() - since >= 30) buttonShort();
  }
}

// ============================================================
// Console seriale (debug)
// ============================================================
static void handleLine(char* line) {
  char* cmd = strtok(line, " \t");
  if (!cmd) return;
  char* a1 = strtok(nullptr, " \t");
  if (!strcmp(cmd, "stato")) {
    Serial.printf("tipo %s, %s", nodeTypeName(helloInfo.nodeType), pairing.id ? "abbinato" : "NON abbinato");
    if (pairing.id) Serial.printf(" (id %u, radio %s)", pairing.id, macStr(pairing.radioMac));
    Serial.println();
    Serial.printf("rete a maglia: parlo alla radio %s%s; ripetitore %s, messaggi inoltrati %u\n",
                  maglia.via ? "tramite " : "direttamente", maglia.via ? macStr(maglia.rip) : "",
                  maglia.ripetitore ? "acceso" : "spento", maglia.inoltrati);
    printState();
    Serial.printf("comandi eseguiti %u, duplicati %u, replay scartati %u, autenticazione fallita %u, "
                  "STATE confermati %u, STATE persi %u\n",
                  stats.cmds, stats.dups, stats.replay, stats.authFail, stats.stateOk, stats.stateFail);
  } else if (!strcmp(cmd, "azzera")) {
    memset(&stats, 0, sizeof(stats));
    Serial.println("contatori azzerati");
  } else if (!strcmp(cmd, "reset")) {
    unpair();
  } else if (!consoleCmd(cmd, a1)) {
    Serial.println(CONSOLE_HELP);
  }
}

static void readSerial() {
  static char line[64];
  static size_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (n) { line[n] = 0; handleLine(line); n = 0; }
    } else if (n < sizeof(line) - 1) {
      line[n++] = c;
    }
  }
}

// ============================================================
void setup() {
  prefs.begin("nodo", false);
  hwBegin();  // prima di tutto: relè allo stato giusto / motore fermo, anche senza radio
  // RST premuto 5 volte di fila (fabbrica.h): si conta subito, così vale anche chi preme svelto; il LED blu della
  // Super Mini lo conferma (lampi = pressioni contate, 3 lunghi = abbinamento dimenticato)
  bool rst5 = fabbricaPressioni();
  fabbricaLampi(LED_STATO_PIN, true, rst5);
  Serial.begin(115200);
  delay(300);
  Serial.printf("\nESP-NOW Home: nodo %s\n%s\n", nodeTypeName(helloInfo.nodeType), FW_ID);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  seqCounter.begin("nodoseq");

  if (!linkBegin()) {
    Serial.println("ERRORE: ESP-NOW non avviato");
    while (true) delay(1000);
  }

  if (prefs.getBytesLength("pairing") == sizeof(pairing)) prefs.getBytes("pairing", &pairing, sizeof(pairing));
  uint8_t self[6];
  esp_wifi_get_mac(WIFI_IF_STA, self);
  magliaBegin(self, pairing.radioMac, &pairing.id, prefs.getBool("ripetitore", true));
  lastRxSeq = prefs.getUInt("rxseq", 0);
  // RST premuto 5 volte di fila (contato all'inizio): si dimentica l'abbinamento, come su tutti i dispositivi
  if (rst5) {
    Serial.println("RST premuto 5 volte.");
    unpair();
  } else if (fwCaricatoViaUsb() && pairing.id) {   // fw_usb.h: caricato con il cavo = pronto per l'abbinamento
    Serial.println("Firmware nuovo caricato via USB: abbinamento dimenticato.");
    unpair();
  }
  printState();
  if (pairing.id) onPaired();
  else Serial.println("Non abbinato: invio HELLO ogni 3 s (apri 'abbina' sulla radio).");
}

void loop() {
  fabbricaPoll();
  RxPacket p;
  while (linkReceive(p)) handlePacket(p);

  if (!pairing.id) {
    if (millis() - lastHello >= HELLO_EVERY_MS) sendHello();
  } else {
    // la radio non risponde (schedina portata in un'altra casa, ESP rete spenta): anche HELLO, per farsi trovare
    if (orfano.attivo(true) && millis() - lastHello >= HELLO_EVERY_MS) sendHello();
    if (orfano.sonda()) stateDirty = true;
    // ritrasmissione dello STATE
    if (tx.busy && millis() - tx.sentAt >= ACK_TIMEOUT_MS) {
      if (tx.attempts <= MAX_RETRIES) {
        tx.attempts++;
        tx.sentAt = millis();
        sendRaw(tx.buf, tx.len, tx.bcast);
      } else if (!tx.bcast) {   // la strada solita non risponde: tramite chiunque ripeta (o direttamente)
        tx.bcast = true;
        tx.attempts = 1;
        tx.sentAt = millis();
        sendRaw(tx.buf, tx.len, true);
      } else {
        tx.busy = false;
        stats.stateFail++;
        stateDirty = true;  // la radio non risponde: si riprova più tardi
        stateRetryAt = millis() + STATE_RETRY_MS;
      }
    }
    // niente heartbeat con uno STATE in volo: la sua ritrasmissione verrebbe presa per un replay
    if (!tx.busy && diagDirty) sendDiag();
    if (!tx.busy && stateDirty && (int32_t)(millis() - stateRetryAt) >= 0) sendState();
    if (!tx.busy && millis() - lastHeartbeat >= HEARTBEAT_MS) {
      sendHeartbeat();
      // tramite un ripetitore anche uno STATE (con ACK): se il ripetitore si spegne ce ne accorgiamo e si cerca
      // un'altra strada, invece di mandare heartbeat che non arrivano
      if (maglia.via) stateDirty = true;
    }
  }

  hwPoll();
  serviceButton();
  readSerial();
  otaRxPoll();
  if (linkReceive(p, 1)) handlePacket(p);
}
