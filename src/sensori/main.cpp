// ESP-NOW Home — firmware dei sensori (fase 4), ESP32-C3 Super Mini.
// NODE_TYPE (platformio.ini): 2 = temperatura/umidità (AHT20), 3 = PIR (AM312), 4 = contatto reed.
// BATTERY = 0: sempre acceso (USB), legge di continuo, heartbeat ogni 60 s, risponde subito ai comandi.
// BATTERY = 1: deep sleep. Si sveglia, legge, invia solo se serve, ascolta 100 ms i comandi in coda, dorme.
//   T/U: lettura ogni 60 s, invio se cambia di 0,3 °C o 2 % e comunque ogni 5 min.
//   PIR/contatto: si sveglia quando il pin cambia livello e comunque ogni 5 min.
// Aggiornamento del firmware via ESP-NOW dall'ESP rete (MSG_OTA, vedi ota_rx.h). A batteria arriva al
// primo risveglio dopo la richiesta: il sensore resta sveglio finché l'aggiornamento non finisce.
//
// Collegamenti predefiniti (modificabili con build_flags):
//   AHT20         SDA = GPIO6, SCL = GPIO7, VCC 3,3 V
//   PIR / reed    SENSOR_PIN = GPIO3 (deve essere GPIO0-5: sono gli unici che svegliano il C3)
//                 PIR: uscita del modulo sul pin (1 = movimento).
//                 Reed: tra pin e GND (chiuso = 0, aperto = 1), basta così: si usa il pull-up interno (~45 kΩ),
//                 anche in deep sleep. A batteria costa ~70 µA a porta chiusa; con una resistenza esterna da 1 MΩ
//                 verso 3,3 V (~3 µA) si può spegnere quello interno: build_flags = -DSENSOR_PULLUP=0
//   Batteria      BATT_PIN = GPIO4 tramite partitore 1 MΩ + 1 MΩ (tensione / 2), condensatore 100 nF verso GND.
//   Tasto         BOOT (GPIO9): tenuto 5 s = dimentica l'abbinamento.
//                 A batteria: premi RESET, poi entro 1 s tieni premuto BOOT per 5 s.
#include <Arduino.h>
#include <Preferences.h>
#include <sys/time.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "protocol.h"
#include "espnow_link.h"
#include "seq_counter.h"
#include "ota_rx.h"

#ifndef NODE_TYPE
#error "Definisci NODE_TYPE: 2 temperatura/umidita', 3 PIR, 4 contatto"
#endif
#if NODE_TYPE < 2 || NODE_TYPE > 4
#error "src/sensori gestisce NODE_TYPE 2, 3, 4 (i rele' sono in src/nodi)"
#endif
#ifndef BATTERY
#define BATTERY 0
#endif
#ifndef SDA_PIN
#define SDA_PIN 6
#endif
#ifndef SCL_PIN
#define SCL_PIN 7
#endif
#ifndef SENSOR_PIN
#define SENSOR_PIN 3
#endif
#ifndef BATT_PIN
#if BATTERY
#define BATT_PIN 4
#else
#define BATT_PIN -1
#endif
#endif
#ifndef BATT_DIVIDER
#define BATT_DIVIDER 2.0f
#endif
#ifndef BUTTON_PIN
#define BUTTON_PIN 9
#endif
#ifndef SENSOR_PULLUP          // pull-up interno sul pin del reed (anche durante il deep sleep)
#define SENSOR_PULLUP (NODE_TYPE == 4)
#endif

#define IS_BINARY        (NODE_TYPE == 3 || NODE_TYPE == 4)
#define READ_EVERY_MS    (BATTERY ? 60000 : 10000)  // lettura T/U
#define TEMP_DELTA       30                          // 0,30 °C (centesimi)
#define HUM_DELTA        200                         // 2,00 %
#define HELLO_EVERY_MS   3000
#define UNPAIRED_AWAKE_MS 180000                     // a batteria: HELLO per 3 min, poi dorme fino al RESET
#define RESET_WINDOW_MS  1000                        // a batteria: tempo per iniziare a premere BOOT dopo il RESET
#define FAIL_RETRY_S     30                          // a batteria: invio fallito, si riprova tra 30 s

#if NODE_TYPE == 2
#include <Wire.h>
#include <Adafruit_AHTX0.h>
static Adafruit_AHTX0 aht;
static bool ahtOk = false;
#endif

// ---------------- Abbinamento (NVS, come il nodo relè) ----------------
struct Pairing {
  uint16_t id;
  uint8_t  radioMac[6];
  uint8_t  key[KEY_LEN];
};
static Pairing pairing;
static Preferences prefs;
static SeqCounter seqCounter;
static uint32_t lastRxSeq = 0;
static uint8_t lastResult = ACK_OK;
static bool stateRequested = false;   // CMD_GET ricevuto
static bool linkUp = false;

// ---------------- Memoria RTC: sopravvive al deep sleep ----------------
#define LAST_MAGIC 0x4C415354
RTC_DATA_ATTR static SeqRtc seqRtc;
RTC_DATA_ATTR static struct {
  uint32_t magic;
  int16_t  temp;
  uint16_t hum;
  uint8_t  active;
  uint32_t sentAtS;   // orologio RTC, secondi
} last;

static const HelloPayload helloInfo = {NODE_TYPE, 1, (uint8_t)(BATTERY ? CAP_BATTERY : 0), FW_VERSION};
static const char FW_ID[] = ENH_FW_ID("nodo", NODE_TYPE, BATTERY);

static uint32_t nowS() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);  // l'orologio RTC continua durante il deep sleep
  return tv.tv_sec;
}

// ============================================================
// Letture
// ============================================================
struct Reading {
  bool     ok;
  int16_t  temp;
  uint16_t hum;
  uint8_t  active;
  uint16_t batt;
};

static uint16_t readBattery() {
  if (BATT_PIN < 0) return 0;
  uint32_t sum = 0;
  for (int k = 0; k < 8; k++) sum += analogReadMilliVolts(BATT_PIN);
  return (uint16_t)(sum / 8 * BATT_DIVIDER);
}

static void sensorBegin() {
#if NODE_TYPE == 2
  Wire.begin(SDA_PIN, SCL_PIN);
  ahtOk = aht.begin(&Wire);
  if (!ahtOk) Serial.println("ERRORE: AHT20 non trovato (controlla SDA/SCL)");
#else
  gpio_hold_dis((gpio_num_t)SENSOR_PIN);  // tenuto fermo durante il deep sleep (vedi sleepNow)
  pinMode(SENSOR_PIN, SENSOR_PULLUP ? INPUT_PULLUP : INPUT);
#endif
}

static Reading readSensor() {
  Reading r = {};
  r.batt = readBattery();
#if NODE_TYPE == 2
  if (!ahtOk) return r;
  sensors_event_t h, t;
  if (!aht.getEvent(&h, &t)) return r;
  r.temp = (int16_t)lroundf(t.temperature * 100);
  r.hum = (uint16_t)lroundf(h.relative_humidity * 100);
#else
  // antirimbalzo (reed): due letture uguali a 30 ms di distanza
  uint8_t a = digitalRead(SENSOR_PIN);
  for (int k = 0; k < 5; k++) {
    delay(30);
    uint8_t b = digitalRead(SENSOR_PIN);
    if (a == b) break;
    a = b;
  }
  r.active = a;
#endif
  r.ok = true;
  return r;
}

static bool shouldSend(const Reading& r) {
  if (!r.ok) return false;
  if (last.magic != LAST_MAGIC || stateRequested) return true;
  if (nowS() - last.sentAtS >= SENSOR_REPORT_MS / 1000) return true;
#if NODE_TYPE == 2
  return abs(r.temp - last.temp) >= TEMP_DELTA || abs((int)r.hum - (int)last.hum) >= HUM_DELTA;
#else
  return r.active != last.active;
#endif
}

static void remember(const Reading& r) {
  last.magic = LAST_MAGIC;
  last.temp = r.temp;
  last.hum = r.hum;
  last.active = r.active;
  last.sentAtS = nowS();
}

static void printReading(const Reading& r) {
  if (!r.ok) { Serial.println("lettura fallita"); return; }
#if NODE_TYPE == 2
  Serial.printf("%.2f °C  %.1f %%", r.temp / 100.0, r.hum / 100.0);
#elif NODE_TYPE == 3
  Serial.print(r.active ? "MOVIMENTO" : "nessun movimento");
#else
  Serial.print(r.active ? "APERTO" : "chiuso");
#endif
  if (r.batt) Serial.printf("  batteria %.2f V", r.batt / 1000.0);
  Serial.println();
}

// ============================================================
// Radio
// ============================================================
static void ensureLink() {
  if (linkUp) return;
  linkUp = linkBegin();
  if (!linkUp) Serial.println("ERRORE: ESP-NOW non avviato");
}

static void sendRaw(const uint8_t* buf, size_t len) {
  if (len) linkSend(pairing.radioMac, buf, len);
}

static void sendAck(uint32_t seq, uint8_t result) {
  AckPayload a = {result};
  uint8_t buf[ESPNOW_MAX_LEN];
  sendRaw(buf, protoBuild(buf, MSG_ACK, pairing.id, seq, &a, sizeof(a), pairing.key, DIR_FROM_NODE));
}

static void unpair() {
  if (pairing.id && linkUp) linkRemovePeer(pairing.radioMac);
  memset(&pairing, 0, sizeof(pairing));
  prefs.remove("pairing");
  lastRxSeq = 0;
  prefs.putUInt("rxseq", 0);
  last.magic = 0;
  Serial.println("Abbinamento cancellato: invio HELLO (apri 'Aggiungi dispositivo' sulla pagina).");
}

// Gestisce un pacchetto. waitSeq: seq dello STATE in attesa di ACK (0 = nessuno).
// Restituisce true se è l'ACK atteso; *gotCmd = true se è arrivato un comando.
static bool handlePacket(RxPacket& p, uint32_t waitSeq, bool* gotCmd = nullptr) {
  const MsgHeader* hp = protoCheck(p.data, p.len);
  if (!hp) return false;
  MsgHeader h = *hp;
  uint8_t* pl = protoPayload(p.data);

  if (h.type == MSG_PAIR_OK) {
    if (pairing.id || h.len != sizeof(PairOkPayload)) return false;
    PairOkPayload po;
    memcpy(&po, pl, sizeof(po));
    if (!po.nodeId) return false;
    pairing.id = po.nodeId;
    memcpy(pairing.radioMac, p.mac, 6);
    memcpy(pairing.key, po.key, KEY_LEN);
    prefs.putBytes("pairing", &pairing, sizeof(pairing));
    last.magic = 0;  // primo STATE subito
    Serial.printf("Abbinato: id %u, radio %s\n", pairing.id, macStr(pairing.radioMac));
    return false;
  }

  if (!pairing.id || !protoIsEncrypted(h.type)) return false;
  if (h.nodeId != pairing.id || memcmp(p.mac, pairing.radioMac, 6) != 0) return false;
  if (!protoDecrypt(p.data, p.len, pairing.key, DIR_TO_NODE)) return false;

  if (h.type == MSG_ACK) return waitSeq && h.seq == waitSeq;

  if (h.type == MSG_CMD && h.len == sizeof(CmdPayload)) {
    if (gotCmd) *gotCmd = true;
    if (h.seq < lastRxSeq) return false;
    if (h.seq == lastRxSeq) { sendAck(h.seq, lastResult); return false; }
    CmdPayload c;
    memcpy(&c, pl, sizeof(c));
    lastRxSeq = h.seq;
    lastResult = c.code == CMD_GET || c.code == CMD_UNPAIR ? ACK_OK : ACK_ERR_CMD;
    sendAck(h.seq, lastResult);
    prefs.putUInt("rxseq", lastRxSeq);
    if (c.code == CMD_GET) stateRequested = true;
    if (c.code == CMD_UNPAIR) unpair();
    return false;
  }

  if (h.type == MSG_OTA && h.len >= 1) {
    if (gotCmd) *gotCmd = true;
    if (h.seq < lastRxSeq) return false;
    if (h.seq == lastRxSeq) { sendAck(h.seq, lastResult); return false; }
    lastRxSeq = h.seq;
    lastResult = otaRxHandle(pl, h.len);
    sendAck(h.seq, lastResult);
    if (pl[0] != OTA_DATA) prefs.putUInt("rxseq", lastRxSeq);  // non a ogni pezzo: troppe scritture in flash
  }
  return false;
}

// Riceve per `ms` millisecondi (gestendo i comandi). A batteria ogni comando allunga l'ascolto;
// durante un aggiornamento si resta in ascolto finché arrivano pezzi (dopo il successo otaRxPoll riavvia).
static void listen(uint32_t ms) {
  uint32_t until = millis() + ms;
  RxPacket p;
  while ((int32_t)(until - millis()) > 0) {
    otaRxPoll();
    if (!linkReceive(p, 1)) continue;
    bool cmd = false;
    handlePacket(p, 0, &cmd);
    if (cmd) until = millis() + (otaRxBusy() ? OTA_IDLE_MS : ms);
  }
}

// Invia lo STATE e aspetta l'ACK (con ritrasmissioni). true = confermato.
static bool sendState(const Reading& r) {
  uint8_t pl[MAX_PAYLOAD];
  uint8_t n;
#if NODE_TYPE == 2
  TempHumState s = {r.temp, r.hum, r.batt};
#else
  BinaryState s = {r.active, r.batt};
#endif
  memcpy(pl, &s, sizeof(s));
  n = sizeof(s);

  ensureLink();
  stateRequested = false;
  uint32_t seq = seqCounter.next();
  uint8_t buf[ESPNOW_MAX_LEN];
  size_t len = protoBuild(buf, MSG_STATE, pairing.id, seq, pl, n, pairing.key, DIR_FROM_NODE);
  for (int attempt = 0; attempt <= MAX_RETRIES; attempt++) {
    sendRaw(buf, len);
    uint32_t t0 = millis();
    RxPacket p;
    while (millis() - t0 < ACK_TIMEOUT_MS) {
      if (linkReceive(p, 1) && handlePacket(p, seq)) return true;
    }
  }
  return false;
}

static void sendHello() {
  ensureLink();
  uint8_t buf[ESPNOW_MAX_LEN];
  size_t n = protoBuild(buf, MSG_HELLO, 0, 0, &helloInfo, sizeof(helloInfo), nullptr, DIR_FROM_NODE);
  linkSend(BROADCAST_MAC, buf, n);
}

static void loadPairing() {
  prefs.begin("nodo", false);
  memset(&pairing, 0, sizeof(pairing));
  if (prefs.getBytesLength("pairing") == sizeof(pairing)) prefs.getBytes("pairing", &pairing, sizeof(pairing));
  lastRxSeq = prefs.getUInt("rxseq", 0);
}

static const char* typeName() { return nodeTypeName(NODE_TYPE); }

#if BATTERY
// ============================================================
// A batteria: tutto in setup(), poi deep sleep
// ============================================================
static void sleepNow(uint32_t seconds, int wakeLevel) {
  Serial.flush();
#if IS_BINARY && SENSOR_PULLUP
  // il pull-up interno resta attivo anche in deep sleep (l'SDK non tocca le resistenze: custom_sdkconfig)
  gpio_pullup_en((gpio_num_t)SENSOR_PIN);
  gpio_pulldown_dis((gpio_num_t)SENSOR_PIN);
  gpio_hold_en((gpio_num_t)SENSOR_PIN);
#endif
  if (seconds) esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
#if IS_BINARY
  if (wakeLevel >= 0)
    esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << SENSOR_PIN,
                                                        wakeLevel ? ESP_GPIO_WAKEUP_GPIO_HIGH : ESP_GPIO_WAKEUP_GPIO_LOW);
#endif
  esp_deep_sleep_start();
}

// Dopo un RESET: BOOT tenuto 5 s = dimentica l'abbinamento
static void checkResetButton() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Serial.println("Per cancellare l'abbinamento tieni premuto BOOT per 5 s, ora.");
  uint32_t t0 = millis();
  while (millis() - t0 < RESET_WINDOW_MS) {
    if (digitalRead(BUTTON_PIN) == LOW) {
      uint32_t p0 = millis();
      while (digitalRead(BUTTON_PIN) == LOW) {
        if (millis() - p0 >= HOLD_RESET_MS) { unpair(); return; }
        delay(10);
      }
      return;  // rilasciato prima dei 5 s
    }
    delay(10);
  }
}

// Non abbinato: HELLO ogni 3 s per 3 minuti
static void pairingLoop() {
  Serial.println("Non abbinato: invio HELLO ogni 3 s per 3 minuti (apri 'Aggiungi dispositivo').");
  uint32_t t0 = millis(), lastHello = 0;
  bool first = true;
  RxPacket p;
  while (!pairing.id && millis() - t0 < UNPAIRED_AWAKE_MS) {
    if (first || millis() - lastHello >= HELLO_EVERY_MS) { sendHello(); lastHello = millis(); first = false; }
    if (linkReceive(p, 10)) handlePacket(p, 0);
  }
}

static void batteryCycle() {
  // accensione o RESET (non un risveglio da timer o da pin)
  bool cold = !(esp_sleep_get_wakeup_causes() & (BIT(ESP_SLEEP_WAKEUP_TIMER) | BIT(ESP_SLEEP_WAKEUP_GPIO)));
  if (cold) {
    Serial.printf("\nESP-NOW Home: sensore %s a batteria\n%s\n", typeName(), FW_ID);
    last.magic = 0;  // dopo un reset si invia subito
    checkResetButton();
  }
  if (!pairing.id) {
    pairingLoop();
    if (!pairing.id) {
      Serial.println("Nessun abbinamento: dormo. Premi RESET per riprovare.");
      sleepNow(0, -1);
    }
  }

  sensorBegin();
  Reading r = readSensor();
  if (cold) printReading(r);
  uint32_t next = IS_BINARY ? SENSOR_REPORT_MS / 1000 : READ_EVERY_MS / 1000;

  if (shouldSend(r)) {
    if (sendState(r)) {
      remember(r);
      listen(SENSOR_LISTEN_MS);              // comandi in coda nella radio
      if (stateRequested && pairing.id && sendState(r)) remember(r);
      if (cold) Serial.println("Inviato.");
    } else {
      if (cold) Serial.println("Nessun ACK dalla radio: riprovo tra 30 s.");
      next = FAIL_RETRY_S;
    }
  }
  if (!pairing.id) { esp_restart(); }      // UNPAIR ricevuto: si riparte con gli HELLO

#if IS_BINARY
  // se il pin è cambiato durante l'invio ci si risveglia subito
  int level = digitalRead(SENSOR_PIN);
  if (level != r.active) next = 1;
  sleepNow(next, !level);
#else
  sleepNow(next, -1);
#endif
}

void setup() {
  Serial.begin(115200);
  loadPairing();
  seqCounter.begin("nodoseq", &seqRtc);
  batteryCycle();
}

void loop() {}

#else
// ============================================================
// Alimentato da USB: sempre acceso
// ============================================================
static uint32_t lastHello = 0, lastRead = 0, lastHeartbeat = 0, retryAt = 0;
static Reading cur;

static void sendHeartbeat() {
  HeartbeatPayload hb = {millis() / 1000, readBattery(), FW_VERSION};
  uint8_t buf[ESPNOW_MAX_LEN];
  sendRaw(buf, protoBuild(buf, MSG_HEARTBEAT, pairing.id, seqCounter.next(), &hb, sizeof(hb),
                          pairing.key, DIR_FROM_NODE));
  lastHeartbeat = millis();
}

static void serviceButton() {
  static bool pressed = false, done = false;
  static uint32_t since = 0;
  bool now = digitalRead(BUTTON_PIN) == LOW;
  if (now && !pressed) { pressed = true; done = false; since = millis(); }
  else if (now && pressed && !done && millis() - since >= HOLD_RESET_MS) { done = true; unpair(); }
  else if (!now) pressed = false;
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
    if (!strcmp(line, "stato")) {
      Serial.printf("sensore %s, %s", typeName(), pairing.id ? "abbinato" : "NON abbinato");
      if (pairing.id) Serial.printf(" (id %u)", pairing.id);
      Serial.print("\nlettura: ");
      printReading(readSensor());
    } else if (!strcmp(line, "reset")) {
      unpair();
    } else {
      Serial.println("comandi: stato, reset");
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("\nESP-NOW Home: sensore %s da USB\n%s\n", typeName(), FW_ID);
  loadPairing();
  seqCounter.begin("nodoseq");
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  sensorBegin();
  ensureLink();
  last.magic = 0;
  cur = readSensor();
  printReading(cur);
  if (!pairing.id) Serial.println("Non abbinato: invio HELLO ogni 3 s (apri 'Aggiungi dispositivo').");
}

void loop() {
  RxPacket p;
  while (linkReceive(p)) handlePacket(p, 0);

  if (!pairing.id) {
    if (millis() - lastHello >= HELLO_EVERY_MS) { sendHello(); lastHello = millis(); }
  } else {
#if NODE_TYPE == 2
    if (millis() - lastRead >= READ_EVERY_MS || !cur.ok) { cur = readSensor(); lastRead = millis(); }
#else
    if (digitalRead(SENSOR_PIN) != cur.active || !cur.ok) cur = readSensor();  // antirimbalzo dentro
#endif
    if (shouldSend(cur) && (int32_t)(millis() - retryAt) >= 0) {
      if (sendState(cur)) {
        remember(cur);
        printReading(cur);
        lastHeartbeat = millis();  // lo STATE vale anche come segno di vita
      } else {
        Serial.println("Nessun ACK dalla radio, riprovo tra 5 s");
        retryAt = millis() + 5000;
      }
    }
    if (millis() - lastHeartbeat >= HEARTBEAT_MS) sendHeartbeat();
  }

  serviceButton();
  readSerial();
  otaRxPoll();
  if (linkReceive(p, 5)) handlePacket(p, 0);  // attesa breve che si interrompe all'arrivo di un pacchetto
}
#endif
