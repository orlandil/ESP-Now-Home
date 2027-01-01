// ESP-NOW Home — firmware dedicato all'ESP-01S (ESP8266, 1 MB di flash), in due versioni:
//   NODE_TYPE 1 (nodo_esp01s): modulo relè, si comporta come un nodo relè a un canale.
//   NODE_TYPE 6 (nodo_esp01s_sensori): nodo "sensori" come quello del C3 (src/sensori): riconosce da solo i sensori
//     su GPIO0/GPIO2 (I2C in tutti e due i versi, oppure DS18B20 / DHT; vedi src/sensori/rileva.h), lettura ogni
//     10 s, invio quando una misura cambia abbastanza e comunque ogni 5 min. Il LED blu (GPIO2) non si usa: è un
//     pin dei sensori.
// Stessi messaggi, stessa cifratura, stessa pagina degli ESP32. Ha un firmware a sé perché l'ESP8266 ha ESP-NOW,
// cifratura e memoria diverse dall'ESP32 (vedi esp8266.h).
//
// Collegamenti del modulo "ESP-01S Relay" (modificabili con build_flags):
//   RELAY_PIN     GPIO del relè                                 (predefinito 0)
//   RELAY_ACTIVE  livello che accende il relè                   (predefinito LOW, provato; se è al contrario: HIGH)
//   LED_PIN       LED blu dell'ESP-01S, acceso a livello basso  (predefinito 2; -1 = non usato)
//                 lampeggia finché il nodo non è abbinato, poi resta spento
//   BUTTON_PIN    tasto facoltativo verso GND                   (predefinito -1 = nessun tasto; il modulo non ne ha)
//                 pressione breve = commuta
// Per dimenticare l'abbinamento, come su tutti i dispositivi: 5 volte di fila RST (se il pin è raggiungibile)
// oppure spegni e riaccendi, restando acceso meno di 5 s ogni volta (alla quinta il LED lampeggia: è pronto per
// "Aggiungi dispositivo"). Contano solo accensioni e RST: un riavvio dopo un aggiornamento o un crash azzera il
// conteggio (come lib/protocol/fabbrica.h sugli ESP32).
// Aggiornamento del firmware via ESP-NOW dall'ESP rete come gli altri nodi (MSG_OTA).
#include <Arduino.h>
#include "protocol.h"
#include "diag_comune.h"
#include "esp8266.h"
#include "maglia.h"
#include "orfano.h"
#include <ESP8266WiFi.h>

#ifndef NODE_TYPE
#define NODE_TYPE 1
#endif
#if NODE_TYPE != 1 && NODE_TYPE != 6
#error "src/esp01s: NODE_TYPE 1 (rele') o 6 (sensori)"
#endif
#define SENSORI (NODE_TYPE == 6)
#if SENSORI
#include "rileva.h"
#define READ_EVERY_MS 10000
#define LED_PIN -1          // GPIO2 è un pin dei sensori
#endif

#ifndef RELAY_PIN
#define RELAY_PIN 0
#endif
#ifndef RELAY_ACTIVE
#define RELAY_ACTIVE LOW
#endif
#ifndef LED_PIN
#define LED_PIN 2
#endif
#ifndef BUTTON_PIN
#define BUTTON_PIN -1
#endif

#define HELLO_EVERY_MS  3000
#define STATE_RETRY_MS  10000
#define QUICK_BOOT_MS   5000   // acceso meno di così = accensione "rapida" (5 di fila = reset abbinamento)
#define QUICK_BOOTS     5

static const char FW_ID[] = ENH_FW_ID("nodo8266", NODE_TYPE, 0);
static const HelloPayload helloInfo = {NODE_TYPE, 1,
                                       (uint8_t)(CAP_ESP8266 | (BUTTON_PIN >= 0 && !SENSORI ? CAP_BUTTON : 0)),
                                       FW_VERSION};

static Orfano orfano;   // orfano.h: abbinato ma la radio non risponde = si fa trovare

// ---------------- Stato salvato (LittleFS) ----------------
struct Pairing {
  uint16_t id;           // 0 = non abbinato
  uint8_t  radioMac[6];
  uint8_t  key[KEY_LEN];
};
static Pairing pairing;
static uint32_t lastRxSeq = 0;
static uint8_t  lastResult = ACK_OK;
static uint32_t seqCur = 0, seqReserved = 0;

static bool relayOn = false;
static uint8_t powerOn = POWER_ON_LAST;

static struct {
  bool busy;
  uint8_t buf[ESPNOW_MAX_LEN];
  uint8_t len;
  uint32_t seq, sentAt;
  uint8_t attempts;
  bool bcast;            // la strada solita non ha risposto: tramite chiunque ripeta (maglia.h)
} tx;
static bool stateDirty = false;
static bool diagDirty = false;   // CMD_DIAG: rapporto di diagnosi da mandare
static bool cercaDirty = false;  // CMD_DIAG value 1: prima cerca di nuovo i sensori
static uint32_t stateRetryAt = 0, lastHeartbeat = 0, lastHello = 0;
static bool quickBootCleared = false;

// Contatore di sequenza che non si ripete mai: in flash solo il limite del blocco riservato (come SeqCounter)
static uint32_t nextSeq() {
  if (++seqCur >= seqReserved) {
    seqReserved = seqCur + SEQ_BLOCK;
    storeWrite("seqres", &seqReserved, sizeof(seqReserved));
  }
  return seqCur;
}

#if SENSORI
// ---------------- Sensori ----------------
static Measure cur[MAX_MEASURES];
static uint8_t curN = 0;
static uint32_t lastRead = 0;
static struct { bool valid; int32_t val[M_COUNT]; uint16_t kinds; uint32_t at; } sent;   // ultimo STATE inviato

static void leggi() {
  curN = sensorsRead(cur);
  lastRead = millis();
}

// come shouldSend() di src/sensori/main.cpp: 0,3 °C, 2 %, 0,5 hPa, 10 % di luce, 50 ppm, e comunque ogni 5 min
static bool daInviare() {
  if (!curN) return false;
  if (!sent.valid || millis() - sent.at >= SENSOR_REPORT_MS) return true;
  uint16_t kinds = 0;
  for (int k = 0; k < curN; k++) {
    const Measure& m = cur[k];
    kinds |= 1 << m.kind;
    int32_t old = sent.val[m.kind], d = abs(m.value - old);
    switch (m.kind) {
      case M_TEMP: case M_TEMP2: if (d >= 30) return true; break;
      case M_HUM: if (d >= 200) return true; break;
      case M_PRESS: if (d >= 50) return true; break;
      case M_LUX: if (d >= max((int32_t)50, abs(old) / 10)) return true; break;
      case M_CO2: if (d >= 50) return true; break;
      case M_GAS: if (d >= max((int32_t)1000, abs(old) / 10)) return true; break;
    }
  }
  return kinds != sent.kinds;
}

static void printState() {
  if (!curN) { Serial.println("nessuna misura"); return; }
  static const char* unit[] = {"", "°C", "%", "hPa", "lux", "ppm", "% rumore", "% picco", "kΩ gas", "°C sonda"};
  for (int k = 0; k < curN; k++)
    Serial.printf("%s%.1f %s (%s)", k ? "  " : "", measValue(cur[k].kind, cur[k].value), unit[cur[k].kind], chipName(cur[k].chip));
  Serial.println();
}

static uint8_t execCmd(const CmdPayload& c) {
  if (c.code == CMD_GET) { sent.valid = false; return ACK_OK; }   // STATE subito
  return ACK_ERR_CMD;
}
static void persistRelay() {}
#else
// ---------------- Relè ----------------
static void applyRelay() { digitalWrite(RELAY_PIN, relayOn ? RELAY_ACTIVE : !RELAY_ACTIVE); }

static void setRelay(bool on) {
  if (on == relayOn) return;
  relayOn = on;
  applyRelay();
  stateDirty = true;
}

static void persistRelay() {
  uint8_t v = relayOn;
  storeWrite("rele", &v, 1);
}

static void printState() {
  Serial.printf("rele': %s  dopo blackout: %s\n", relayOn ? "ON" : "off",
                powerOn == 0 ? "off" : powerOn == 1 ? "on" : "ultimo");
}

static uint8_t execCmd(const CmdPayload& c) {
  switch (c.code) {
    case CMD_SET:
      if (c.channel) return ACK_ERR_ARG;
      setRelay(c.value);
      return ACK_OK;
    case CMD_TOGGLE:
      if (c.channel) return ACK_ERR_ARG;
      setRelay(!relayOn);
      return ACK_OK;
    case CMD_GET:
      stateDirty = true;
      return ACK_OK;
    case CMD_POWER_ON:
      if (c.value > POWER_ON_LAST) return ACK_ERR_ARG;
      powerOn = c.value;
      storeWrite("poweron", &powerOn, 1);
      stateDirty = true;
      return ACK_OK;
  }
  return ACK_ERR_CMD;
}
#endif

// ---------------- Invio ----------------
// ACK per la strada da cui è arrivato il messaggio (src = radio o ripetitore)
static void sendAck(const uint8_t src[6], uint32_t seq, uint8_t result) {
  AckPayload a = {result};
  uint8_t buf[ESPNOW_MAX_LEN];
  magliaRispondi(src, buf, protoBuild(buf, MSG_ACK, pairing.id, seq, &a, sizeof(a), pairing.key, DIR_FROM_NODE));
}

// Prepara e manda lo STATE (misure dei sensori o stato del relè), cifrato, con un numero di sequenza nuovo; resta
// "in volo" (tx.busy) finché arriva l'ACK, altrimenti il loop lo ritrasmette (vedi magliaInvia).
static void sendState() {
  stateDirty = false;
  tx.seq = nextSeq();
#if SENSORI
  if (!curN) return;
  SensorsState s;
  s.batt_mV = 0;
  s.count = curN;
  memcpy(s.m, cur, curN * sizeof(Measure));
  tx.len = protoBuild(tx.buf, MSG_STATE, pairing.id, tx.seq, &s, SENSORS_STATE_LEN(curN), pairing.key, DIR_FROM_NODE);
  // ricordato subito; se nessuno conferma si rimanda (vedi loop)
  sent.valid = true;
  sent.at = millis();
  sent.kinds = 0;
  for (int k = 0; k < curN; k++) { sent.val[cur[k].kind] = cur[k].value; sent.kinds |= 1 << cur[k].kind; }
#else
  RelayState s = {1, (uint8_t)(relayOn ? 1 : 0), powerOn};
  tx.len = protoBuild(tx.buf, MSG_STATE, pairing.id, tx.seq, &s, sizeof(s), pairing.key, DIR_FROM_NODE);
#endif
  if (!tx.len) return;
  tx.busy = true;
  tx.attempts = 1;
  tx.bcast = false;
  tx.sentAt = millis();
  magliaInvia(tx.buf, tx.len, false);
}

// rapporto di diagnosi: STATE che comincia con DIAG_MAGIC (vedi CMD_DIAG in protocol.h), con ACK come lo STATE
static void sendDiag() {
  diagDirty = false;
#if SENSORI
  if (cercaDirty) { sensorsRiprova(); curN = 0; lastRead = 0; }
#endif
  cercaDirty = false;
  uint8_t pl[4 + DIAG_MAX_TEXT + 1];
  memcpy(pl, DIAG_MAGIC, 4);
  char* b = (char*)pl + 4;
  size_t cap = DIAG_MAX_TEXT + 1;
  int n = diagInizio(b, cap);
#if SENSORI
  n += sensorsDiag(b + n, cap - n);
#else
  n += snprintf(b + n, cap - n, "Rele': %s", relayOn ? "acceso" : "spento");
#endif
  if (maglia.via && n < (int)cap) n += snprintf(b + n, cap - n, "\nTramite un ripetitore");
  n = min(n, (int)DIAG_MAX_TEXT);
  tx.seq = nextSeq();
  tx.len = protoBuild(tx.buf, MSG_STATE, pairing.id, tx.seq, pl, 4 + n, pairing.key, DIR_FROM_NODE);
  if (!tx.len) return;
  tx.busy = true;
  tx.attempts = 1;
  tx.bcast = false;
  tx.sentAt = millis();
  magliaInvia(tx.buf, tx.len, false);
}

static void sendHeartbeat() {
  HeartbeatPayload hb = {millis() / 1000, 0, FW_VERSION};
  uint8_t buf[ESPNOW_MAX_LEN];
  size_t n = protoBuild(buf, MSG_HEARTBEAT, pairing.id, nextSeq(), &hb, sizeof(hb), pairing.key, DIR_FROM_NODE);
  magliaInvia(buf, n, false);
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

// ---------------- Abbinamento ----------------
static void unpair() {
  memset(&pairing, 0, sizeof(pairing));
  maglia.via = false;
  storeRemove("pairing");
  lastRxSeq = 0;
  storeWrite("rxseq", &lastRxSeq, sizeof(lastRxSeq));
  tx.busy = false;
  Serial.println("Abbinamento cancellato: invio HELLO ogni 3 s (\"Aggiungi dispositivo\" dalla pagina).");
  lastHello = millis() - HELLO_EVERY_MS;
}

static void onPaired() {
  linkAddPeer(pairing.radioMac);
  Serial.printf("Abbinato: id %u, radio %s\n", pairing.id, macStr(pairing.radioMac));
  stateDirty = true;
  lastHeartbeat = millis() - HEARTBEAT_MS;
}

// ---------------- Ricezione ----------------
static void handlePacket(RxPacket& p) {
  if (!magliaRx(p)) return;   // involucro da inoltrare (fatto) o da scartare
  const MsgHeader* hp = protoCheck(p.data, p.len);
  if (!hp) return;
  MsgHeader h = *hp;
  uint8_t* pl = protoPayload(p.data);

  if (h.type == MSG_PAIR_OK) {
    if (pairing.id && !orfano.attivo(true)) return;   // accettato solo se non abbinato, o se la sua radio tace
    PairOkPayload po;
    uint8_t radio[6];
    if (!magliaPairOk(p.mac, pl, h.len, po, radio) || !po.nodeId) return;
    if (pairing.id) unpair();   // un'altra ESP rete lo ha accettato: si lascia la vecchia
    orfano.senti();
    pairing.id = po.nodeId;
    memcpy(pairing.radioMac, radio, 6);
    memcpy(pairing.key, po.key, KEY_LEN);
    storeWrite("pairing", &pairing, sizeof(pairing));
    magliaImpara(p.mac);
    onPaired();
    return;
  }

  // dalla radio o da un ripetitore: chi l'ha mandato lo dice la cifratura, non il MAC
  if (!pairing.id || !protoIsEncrypted(h.type)) return;
  if (h.nodeId != pairing.id) return;
  if (!protoDecrypt(p.data, p.len, pairing.key, DIR_TO_NODE)) return;
  orfano.senti();

  if (h.type == MSG_ACK) {
    if (tx.busy && h.seq == tx.seq) { tx.busy = false; magliaImpara(p.mac); }
    return;
  }

  if (h.type == MSG_CMD && h.len == sizeof(CmdPayload)) {
    if (h.seq < lastRxSeq) return;                                       // replay
    if (h.seq == lastRxSeq) { sendAck(p.mac, h.seq, lastResult); return; }   // ACK perso: lo rimando
    CmdPayload c;
    memcpy(&c, pl, sizeof(c));
    lastRxSeq = h.seq;
    magliaImpara(p.mac);
    if (c.code == CMD_REPEATER) {
      maglia.ripetitore = c.value;
      uint8_t v = c.value ? 1 : 0;
      storeWrite("ripetitore", &v, 1);
    }
    if (c.code == CMD_DIAG) { diagDirty = true; cercaDirty = c.value == 1; }
    lastResult = c.code == CMD_UNPAIR || c.code == CMD_REPEATER || c.code == CMD_DIAG ? ACK_OK : execCmd(c);
    sendAck(p.mac, h.seq, lastResult);  // subito, prima delle scritture in flash
    storeWrite("rxseq", &lastRxSeq, sizeof(lastRxSeq));
    persistRelay();
    if (c.code == CMD_UNPAIR) unpair();
    return;
  }

  if (h.type == MSG_OTA && h.len >= 1) {
    if (h.seq < lastRxSeq) return;
    if (h.seq == lastRxSeq) { sendAck(p.mac, h.seq, lastResult); return; }
    lastRxSeq = h.seq;
    magliaImpara(p.mac);
    lastResult = otaRxHandle(pl, h.len);
    sendAck(p.mac, h.seq, lastResult);
    if (pl[0] != OTA_DATA) storeWrite("rxseq", &lastRxSeq, sizeof(lastRxSeq));
  }
}

// ---------------- Tasto facoltativo, LED, console ----------------
static void serviceButton() {
#if BUTTON_PIN >= 0 && !SENSORI
  static bool pressed = false;
  static uint32_t since = 0;
  bool now = digitalRead(BUTTON_PIN) == LOW;
  if (now && !pressed) { pressed = true; since = millis(); }
  else if (!now && pressed) {
    pressed = false;
    if (millis() - since >= 30) { setRelay(!relayOn); persistRelay(); printState(); }
  }
#endif
}

static void serviceLed() {
#if LED_PIN >= 0
  bool on = !pairing.id && (millis() / 250) % 2;   // lampeggia finché non è abbinato
  digitalWrite(LED_PIN, on ? LOW : HIGH);
#endif
}

// Comandi dal monitor seriale, una riga alla volta: stato, reset (dimentica l'abbinamento) e, per il relè, on/off/toggle.
static void readSerial() {
  static char line[32];
  static size_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\r' && c != '\n') { if (n < sizeof(line) - 1) line[n++] = c; continue; }
    if (!n) continue;
    line[n] = 0;
    n = 0;
    if (!strcmp(line, "stato")) {
      Serial.printf("%s", pairing.id ? "abbinato" : "NON abbinato");
      if (pairing.id) Serial.printf(" (id %u, radio %s)", pairing.id, macStr(pairing.radioMac));
      Serial.println();
      Serial.printf("rete a maglia: parlo alla radio %s%s; ripetitore %s, messaggi inoltrati %u\n",
                    maglia.via ? "tramite " : "direttamente", maglia.via ? macStr(maglia.rip) : "",
                    maglia.ripetitore ? "acceso" : "spento", maglia.inoltrati);
#if SENSORI
      sensorsPrintFound();
      leggi();
#endif
      printState();
    } else if (!strcmp(line, "reset")) unpair();
#if SENSORI
    else Serial.println("comandi: stato, reset");
#else
    else if (!strcmp(line, "on") || !strcmp(line, "off") || !strcmp(line, "toggle")) {
      setRelay(!strcmp(line, "toggle") ? !relayOn : !strcmp(line, "on"));
      persistRelay();
      printState();
    } else Serial.println("comandi: stato, reset, on, off, toggle");
#endif
  }
}

// ============================================================
// GPIO0 è alto all'accensione (se no l'ESP8266 parte in modalità di caricamento): sulla basetta alto = relè spento.
// preinit() gira prima di tutto il resto (prima dell'avvio del sistema e di setup()): fissa subito il pin su
// "spento", poi setup() rimette il relè com'era.
#if !SENSORI
extern "C" void preinit() {
  digitalWrite(RELAY_PIN, !RELAY_ACTIVE);
  pinMode(RELAY_PIN, OUTPUT);
}
#endif

void setup() {
  storeBegin();
#if !SENSORI
  // prima di tutto il relè allo stato giusto, anche senza radio
  storeRead("poweron", &powerOn, 1);
  uint8_t saved = 0;
  storeRead("rele", &saved, 1);
  relayOn = powerOn == POWER_ON_ON ? true : powerOn == POWER_ON_OFF ? false : saved;
  pinMode(RELAY_PIN, OUTPUT);
  applyRelay();
#endif
#if LED_PIN >= 0
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);
#endif
#if BUTTON_PIN == 3
  Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);  // GPIO3 (RX) fa da tasto: solo log, niente console
#else
  Serial.begin(115200);
#endif
#if BUTTON_PIN >= 0 && !SENSORI
  pinMode(BUTTON_PIN, INPUT_PULLUP);
#endif
#if SENSORI
  Serial.printf("\nESP-NOW Home: nodo sensori ESP-01S\n%s\n", FW_ID);
  sensorsBegin(false, true);
  leggi();
#else
  Serial.printf("\nESP-NOW Home: nodo rele' ESP-01S\n%s\n", FW_ID);
#endif

  storeRead("seqres", &seqReserved, sizeof(seqReserved));
  seqCur = seqReserved;  // si riparte dal blocco successivo: mai un numero già usato
  seqReserved = seqCur + SEQ_BLOCK;
  storeWrite("seqres", &seqReserved, sizeof(seqReserved));

  if (!storeRead("pairing", &pairing, sizeof(pairing))) memset(&pairing, 0, sizeof(pairing));
  storeRead("rxseq", &lastRxSeq, sizeof(lastRxSeq));

  // accensioni rapide di fila: alla quinta si dimentica l'abbinamento. Contano solo accensione e RST
  uint8_t boots = 0;
  storeRead("boots", &boots, 1);
  uint32_t motivo = ESP.getResetInfoPtr()->reason;
  bool reset5 = false;
  if (motivo != REASON_DEFAULT_RST && motivo != REASON_EXT_SYS_RST) {
    boots = 0;
    quickBootCleared = true;
  } else if (++boots >= QUICK_BOOTS) {
    boots = 0;
    quickBootCleared = true;
    if (pairing.id) { Serial.println("5 accensioni rapide di fila."); unpair(); }
    reset5 = true;
  }
  storeWrite("boots", &boots, 1);
#if LED_PIN >= 0
  // conferma col LED blu (come fabbrica.h sugli ESP32): lampi = accensioni contate, 3 lunghi = abbinamento dimenticato
  for (int i = 0, n = reset5 ? 3 : boots; i < n; i++) {
    digitalWrite(LED_PIN, LOW);
    delay(reset5 ? 400 : 90);
    digitalWrite(LED_PIN, HIGH);
    delay(reset5 ? 250 : 160);
  }
#endif

  // firmware caricato con il cavo (non arrivato via radio): si dimentica l'abbinamento e il nodo si fa trovare
  // dalla ricerca della pagina (come lib/protocol/fw_usb.h sugli ESP32; qui l'impronta è l'MD5 del firmware)
  {
    String md5 = ESP.getSketchMD5();
    char vecchia[32];
    bool cera = storeRead("fwmd5", vecchia, 32);
    uint8_t daOta = 0;
    bool ota = storeRead("daota", &daOta, 1) && daOta;
    bool cambiato = md5.length() == 32 && (!cera || memcmp(vecchia, md5.c_str(), 32));
    if (cambiato) storeWrite("fwmd5", md5.c_str(), 32);
    if (ota) storeRemove("daota");
    if (cera && cambiato && !ota && pairing.id) { Serial.println("Firmware nuovo caricato via USB."); unpair(); }
  }

  if (!linkBegin()) {
    Serial.println("ERRORE: ESP-NOW non avviato");
    while (true) delay(1000);
  }
  uint8_t self[6], rip = 1;
  WiFi.macAddress(self);
  storeRead("ripetitore", &rip, 1);
  magliaBegin(self, pairing.radioMac, &pairing.id, rip);
  printState();
  if (pairing.id) onPaired();
  else Serial.println("Non abbinato: invio HELLO ogni 3 s (\"Aggiungi dispositivo\" dalla pagina).");
}

void loop() {
  RxPacket p;
  while (linkReceive(p)) handlePacket(p);

  if (!quickBootCleared && millis() > QUICK_BOOT_MS) {
    uint8_t zero = 0;
    storeWrite("boots", &zero, 1);
    quickBootCleared = true;
  }

  if (!pairing.id) {
    if (millis() - lastHello >= HELLO_EVERY_MS) sendHello();
  } else {
    // la radio non risponde (schedina portata in un'altra casa, ESP rete spenta): anche HELLO, per farsi trovare
    if (orfano.attivo(true) && millis() - lastHello >= HELLO_EVERY_MS) sendHello();
    if (orfano.sonda()) stateDirty = true;
    if (tx.busy && millis() - tx.sentAt >= ACK_TIMEOUT_MS) {
      if (tx.attempts <= MAX_RETRIES) {
        tx.attempts++;
        tx.sentAt = millis();
        magliaInvia(tx.buf, tx.len, tx.bcast);
      } else if (!tx.bcast) {   // la strada solita non risponde: tramite chiunque ripeta (o direttamente)
        tx.bcast = true;
        tx.attempts = 1;
        tx.sentAt = millis();
        magliaInvia(tx.buf, tx.len, true);
      } else {
        tx.busy = false;
        stateDirty = true;
        stateRetryAt = millis() + STATE_RETRY_MS;
#if SENSORI
        sent.valid = false;   // non confermato: si rimanda appena si può
#endif
      }
    }
#if SENSORI
    // niente letture durante un aggiornamento (alcune bloccano per qualche centinaio di ms)
    if (!otaRxBusy() && !tx.busy && millis() - lastRead >= (curN ? READ_EVERY_MS : 2000)) leggi();
    if (!tx.busy && daInviare()) stateDirty = true;
#endif
    if (!tx.busy && diagDirty) sendDiag();
    if (!tx.busy && stateDirty && (int32_t)(millis() - stateRetryAt) >= 0) sendState();
    if (!tx.busy && millis() - lastHeartbeat >= HEARTBEAT_MS) {
      sendHeartbeat();
      if (maglia.via) stateDirty = true;   // tramite un ripetitore anche uno STATE con ACK (vedi src/nodi)
    }
  }

  serviceButton();
  serviceLed();
  readSerial();
  otaRxPoll();
  delay(1);
}
