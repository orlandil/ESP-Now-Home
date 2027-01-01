// ESP-NOW Home — firmware dei sensori (fase 4), ESP32-C3 Super Mini.
// NODE_TYPE (platformio.ini): 6 = sensori riconosciuti da soli (vedi rileva.h), 3 = PIR (AM312), 4 = contatto reed.
// (Il vecchio tipo 2, solo AHT20, è sostituito dal 6: l'ESP rete continua a capire i nodi di tipo 2.)
// BATTERY = 0: sempre acceso (USB), legge di continuo, heartbeat ogni 60 s, risponde subito ai comandi.
// BATTERY = 1: deep sleep. Si sveglia, legge, invia solo se serve, ascolta 100 ms i comandi in coda, dorme.
//   Sensori: lettura ogni 60 s (da USB ogni 10 s), invio se una misura cambia abbastanza (0,3 °C, 2 %, 0,5 hPa,
//   10 % di luce, 50 ppm di CO2, 5 punti di rumore) e comunque ogni 5 min.
//   PIR/contatto: si sveglia quando il pin cambia livello e comunque ogni 5 min.
// Aggiornamento del firmware via ESP-NOW dall'ESP rete (MSG_OTA, vedi ota_rx.h). A batteria arriva al
// primo risveglio dopo la richiesta: il sensore resta sveglio finché l'aggiornamento non finisce.
//
// Collegamenti predefiniti (modificabili con build_flags):
//   Sensori       vedi rileva.h: I2C SDA = GPIO6 / SCL = GPIO7, DS18B20 o DHT su GPIO10, MAX4466 su GPIO1
//   PIR / reed    SENSOR_PIN = GPIO3 (deve essere GPIO0-5: sono gli unici che svegliano il C3)
//                 PIR: uscita del modulo sul pin (1 = movimento).
//                 Reed: tra pin e GND (chiuso = 0, aperto = 1), basta così: si usa il pull-up interno (~45 kΩ),
//                 anche in deep sleep. A batteria costa ~70 µA a porta chiusa; con una resistenza esterna da 1 MΩ
//                 verso 3,3 V (~3 µA) si può spegnere quello interno: build_flags = -DSENSOR_PULLUP=0
//   Batteria      BATT_PIN = GPIO4 tramite partitore 1 MΩ + 1 MΩ (tensione / 2), condensatore 100 nF verso GND.
//   Reset         RST premuto 5 volte di fila (ognuna entro 5 s dall'avvio, fabbrica.h) = dimentica l'abbinamento.
//                 Anche a batteria: ogni pressione è un avvio "a freddo".
#include <Arduino.h>
#include <Preferences.h>
#include <sys/time.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "protocol.h"
#include "diag_comune.h"
#include "espnow_link.h"
#include "seq_counter.h"
#include "ota_rx.h"
#include "riavvio.h"
#include "maglia.h"
#include "fabbrica.h"
#include "fw_usb.h"
#include "orfano.h"
static Orfano orfano;   // orfano.h (solo da USB): abbinato ma la radio non risponde = si fa trovare
#include <esp_wifi.h>

#ifndef NODE_TYPE
#error "Definisci NODE_TYPE: 6 sensori, 3 PIR, 4 contatto"
#endif
#if NODE_TYPE != 3 && NODE_TYPE != 4 && NODE_TYPE != 6
#error "src/sensori gestisce NODE_TYPE 3, 4, 6 (i rele' sono in src/nodi)"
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
#ifndef SENSOR_PULLUP          // pull-up interno sul pin del reed (anche durante il deep sleep)
#define SENSOR_PULLUP (NODE_TYPE == 4)
#endif

#define IS_BINARY        (NODE_TYPE == 3 || NODE_TYPE == 4)
#define READ_EVERY_MS    (BATTERY ? 60000 : 10000)  // lettura dei sensori (tipo 6)
#define HELLO_EVERY_MS   3000
#define UNPAIRED_AWAKE_MS 180000                     // a batteria: HELLO per 3 min, poi dorme fino al RESET
#define FAIL_RETRY_S     30                          // a batteria: invio fallito, si riprova tra 30 s

#if NODE_TYPE == 6
#include "rileva.h"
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
static bool diagRequested = false;    // CMD_DIAG ricevuto: rapporto di diagnosi da mandare
static bool cercaRequested = false;   // CMD_DIAG value 1: prima cerca di nuovo i sensori
static bool sendPl(const uint8_t* pl, uint8_t n);
static bool linkUp = false;

// ---------------- Memoria RTC: sopravvive al deep sleep ----------------
#define LAST_MAGIC 0x4C415354
RTC_DATA_ATTR static SeqRtc seqRtc;
RTC_DATA_ATTR static struct { bool via; uint8_t rip[6]; } viaRtc;   // a batteria: strada verso la radio (maglia.h)
RTC_DATA_ATTR static struct {
  uint32_t magic;
  int32_t  val[M_COUNT];   // tipo 6: ultimo valore inviato per ogni misura
  uint16_t kinds;          // tipo 6: bit k = misura k inviata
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
  uint8_t  active;
  uint16_t batt;
  uint8_t  n;                   // tipo 6: misure lette
  Measure  m[MAX_MEASURES];
};

static uint16_t readBattery() {
  if (BATT_PIN < 0) return 0;
  uint32_t sum = 0;
  for (int k = 0; k < 8; k++) sum += analogReadMilliVolts(BATT_PIN);
  return (uint16_t)(sum / 8 * BATT_DIVIDER);
}

static void sensorBegin(bool cold) {
#if NODE_TYPE == 6
  sensorsBegin(BATTERY, cold);
#else
  gpio_hold_dis((gpio_num_t)SENSOR_PIN);  // tenuto fermo durante il deep sleep (vedi sleepNow)
  pinMode(SENSOR_PIN, SENSOR_PULLUP ? INPUT_PULLUP : INPUT);
#endif
}

// rapporto di diagnosi: STATE che comincia con DIAG_MAGIC (vedi CMD_DIAG in protocol.h)
static void sendDiag() {
  diagRequested = false;
#if NODE_TYPE == 6
  if (cercaRequested) sensorsRiprova();
#endif
  cercaRequested = false;
  uint8_t pl[4 + DIAG_MAX_TEXT + 1];
  memcpy(pl, DIAG_MAGIC, 4);
  char* b = (char*)pl + 4;
  size_t cap = DIAG_MAX_TEXT + 1;
  int n = diagInizio(b, cap);
#if NODE_TYPE == 6
  n += sensorsDiag(b + n, cap - n);
#endif
  uint16_t mv = readBattery();
  if (mv && n < (int)cap) n += snprintf(b + n, cap - n, "\nBatteria: %.2f V", mv / 1000.0f);
  if (maglia.via && n < (int)cap) n += snprintf(b + n, cap - n, "\nTramite un ripetitore");
  n = min(n, (int)DIAG_MAX_TEXT);
  sendPl(pl, 4 + n);
}

static Reading readSensor() {
  Reading r = {};
  r.batt = readBattery();
#if NODE_TYPE == 6
  r.n = sensorsRead(r.m);
  if (!r.n) return r;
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
#if NODE_TYPE == 6
  uint16_t kinds = 0;
  for (int k = 0; k < r.n; k++) {
    const Measure& m = r.m[k];
    kinds |= 1 << m.kind;
    int32_t old = last.val[m.kind], d = abs(m.value - old);
    switch (m.kind) {
      case M_TEMP: case M_TEMP2: if (d >= 30) return true; break;        // 0,3 °C
      case M_HUM: if (d >= 200) return true; break;                       // 2 %
      case M_PRESS: if (d >= 50) return true; break;                      // 0,5 hPa
      case M_LUX: if (d >= max((int32_t)50, abs(old) / 10)) return true; break;   // 10 % (almeno 5 lux)
      case M_CO2: if (d >= 50) return true; break;                        // 50 ppm
      case M_SOUND: if (d >= 50) return true; break;                      // 5 punti
      case M_GAS: if (d >= max((int32_t)1000, abs(old) / 10)) return true; break;
    }
  }
  return kinds != last.kinds;
#else
  return r.active != last.active;
#endif
}

static void remember(const Reading& r) {
  last.magic = LAST_MAGIC;
#if NODE_TYPE == 6
  last.kinds = 0;
  for (int k = 0; k < r.n; k++) { last.val[r.m[k].kind] = r.m[k].value; last.kinds |= 1 << r.m[k].kind; }
#endif
  last.active = r.active;
  last.sentAtS = nowS();
}

static void printReading(const Reading& r) {
  if (!r.ok) { Serial.println("lettura fallita"); return; }
#if NODE_TYPE == 6
  static const char* unit[] = {"", "°C", "%", "hPa", "lux", "ppm", "% rumore", "% picco", "kΩ gas", "°C sonda"};
  for (int k = 0; k < r.n; k++)
    Serial.printf("%s%.1f %s (%s)", k ? "  " : "", measValue(r.m[k].kind, r.m[k].value), unit[r.m[k].kind], chipName(r.m[k].chip));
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
  if (!linkUp) { Serial.println("ERRORE: ESP-NOW non avviato"); return; }
  uint8_t self[6];
  esp_wifi_get_mac(WIFI_IF_STA, self);
  // a batteria non ripete (dorme); da USB sì, se non è stato spento dalla pagina
  magliaBegin(self, pairing.radioMac, &pairing.id, !BATTERY && prefs.getBool("ripetitore", true));
#if BATTERY
  maglia.via = viaRtc.via;
  memcpy(maglia.rip, viaRtc.rip, 6);
#endif
}

static void sendRaw(const uint8_t* buf, size_t len, bool bcast = false) {
  magliaInvia(buf, len, bcast);
}

// ACK per la strada da cui è arrivato il messaggio (src = radio o ripetitore)
static void sendAck(const uint8_t src[6], uint32_t seq, uint8_t result) {
  AckPayload a = {result};
  uint8_t buf[ESPNOW_MAX_LEN];
  magliaRispondi(src, buf, protoBuild(buf, MSG_ACK, pairing.id, seq, &a, sizeof(a), pairing.key, DIR_FROM_NODE));
}

static void impara(const uint8_t src[6]) {
  magliaImpara(src);
  viaRtc.via = maglia.via;
  memcpy(viaRtc.rip, maglia.rip, 6);
}

static void unpair() {
  if (pairing.id && linkUp) linkRemovePeer(pairing.radioMac);
  memset(&pairing, 0, sizeof(pairing));
  prefs.remove("pairing");
  lastRxSeq = 0;
  prefs.putUInt("rxseq", 0);
  last.magic = 0;
  maglia.via = viaRtc.via = false;
  Serial.println("Abbinamento cancellato: invio HELLO (apri 'Aggiungi dispositivo' sulla pagina).");
}

// Gestisce un pacchetto. waitSeq: seq dello STATE in attesa di ACK (0 = nessuno).
// Restituisce true se è l'ACK atteso; *gotCmd = true se è arrivato un comando.
static bool handlePacket(RxPacket& p, uint32_t waitSeq, bool* gotCmd = nullptr) {
  if (!magliaRx(p)) return false;   // involucro da inoltrare (fatto) o da scartare
  const MsgHeader* hp = protoCheck(p.data, p.len);
  if (!hp) return false;
  MsgHeader h = *hp;
  uint8_t* pl = protoPayload(p.data);

  if (h.type == MSG_PAIR_OK) {
    if (pairing.id && (BATTERY || !orfano.attivo(true))) return false;   // da USB: anche se la sua radio tace
    PairOkPayload po;
    uint8_t radio[6];
    if (!magliaPairOk(p.mac, pl, h.len, po, radio) || !po.nodeId) return false;
    if (pairing.id) unpair();   // un'altra ESP rete lo ha accettato: si lascia la vecchia
    orfano.senti();
    pairing.id = po.nodeId;
    memcpy(pairing.radioMac, radio, 6);
    memcpy(pairing.key, po.key, KEY_LEN);
    prefs.putBytes("pairing", &pairing, sizeof(pairing));
    impara(p.mac);
    last.magic = 0;  // primo STATE subito
    Serial.printf("Abbinato: id %u, radio %s\n", pairing.id, macStr(pairing.radioMac));
    return false;
  }

  // dalla radio o da un ripetitore: chi l'ha mandato lo dice la cifratura, non il MAC
  if (!pairing.id || !protoIsEncrypted(h.type)) return false;
  if (h.nodeId != pairing.id) return false;
  if (!protoDecrypt(p.data, p.len, pairing.key, DIR_TO_NODE)) return false;
  orfano.senti();

  if (h.type == MSG_ACK) {
    if (!waitSeq || h.seq != waitSeq) return false;
    impara(p.mac);
    return true;
  }

  if (h.type == MSG_CMD && h.len == sizeof(CmdPayload)) {
    if (gotCmd) *gotCmd = true;
    if (h.seq < lastRxSeq) return false;
    if (h.seq == lastRxSeq) { sendAck(p.mac, h.seq, lastResult); return false; }
    CmdPayload c;
    memcpy(&c, pl, sizeof(c));
    lastRxSeq = h.seq;
    impara(p.mac);
    if (c.code == CMD_REPEATER && !BATTERY) { maglia.ripetitore = c.value; prefs.putBool("ripetitore", c.value); }
    lastResult = c.code == CMD_GET || c.code == CMD_DIAG || c.code == CMD_UNPAIR || (c.code == CMD_REPEATER && !BATTERY) ? ACK_OK : ACK_ERR_CMD;
    sendAck(p.mac, h.seq, lastResult);
    prefs.putUInt("rxseq", lastRxSeq);
    if (c.code == CMD_GET) stateRequested = true;
    if (c.code == CMD_DIAG) { diagRequested = true; cercaRequested = c.value == 1; }
    if (c.code == CMD_UNPAIR) unpair();
    return false;
  }

  if (h.type == MSG_OTA && h.len >= 1) {
    if (gotCmd) *gotCmd = true;
    if (h.seq < lastRxSeq) return false;
    if (h.seq == lastRxSeq) { sendAck(p.mac, h.seq, lastResult); return false; }
    lastRxSeq = h.seq;
    impara(p.mac);
    lastResult = otaRxHandle(pl, h.len);
    sendAck(p.mac, h.seq, lastResult);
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
#if NODE_TYPE == 6
  SensorsState s;
  s.batt_mV = r.batt;
  s.count = r.n;
  memcpy(s.m, r.m, r.n * sizeof(Measure));
  n = SENSORS_STATE_LEN(r.n);
#else
  BinaryState s = {r.active, r.batt};
  n = sizeof(s);
#endif
  memcpy(pl, &s, n);
  stateRequested = false;
  return sendPl(pl, n);
}

// uno STATE qualsiasi (misure o rapporto di diagnosi), con ACK e nuovi tentativi
static bool sendPl(const uint8_t* pl, uint8_t n) {
  ensureLink();
  uint32_t seq = seqCounter.next();
  uint8_t buf[ESPNOW_MAX_LEN];
  size_t len = protoBuild(buf, MSG_STATE, pairing.id, seq, pl, n, pairing.key, DIR_FROM_NODE);
  // prima per la strada solita, poi tramite chiunque ripeta (o direttamente): vedi maglia.h
  for (int attempt = 0; attempt <= 2 * MAX_RETRIES + 1; attempt++) {
    sendRaw(buf, len, attempt > MAX_RETRIES);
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
  // un HELLO sì e uno no anche tramite i ripetitori: la radio può essere lontana
  static bool tramite = false;
  if ((tramite = !tramite)) linkSend(BROADCAST_MAC, buf, n);
  else magliaInvia(buf, n, true);
}

static void loadPairing() {
  prefs.begin("nodo", false);
  memset(&pairing, 0, sizeof(pairing));
  if (prefs.getBytesLength("pairing") == sizeof(pairing)) prefs.getBytes("pairing", &pairing, sizeof(pairing));
  lastRxSeq = prefs.getUInt("rxseq", 0);
}

static const char* typeName() { return nodeTypeName(NODE_TYPE); }

// RST premuto 5 volte di fila = dimentica l'abbinamento (fabbrica.h). A batteria il sensore dorme prima dei 5 s:
// il conteggio si azzera al primo risveglio da timer o da pin (un RST cancella la memoria RTC, un risveglio no).
RTC_DATA_ATTR static bool fabbricaDaAzzerare = false;
#ifndef LED_STATO_PIN
#define LED_STATO_PIN 8   // LED blu della C3 Super Mini (acceso basso): lampi del reset con RST; -1 = nessuno
#endif
static bool rst5 = false;
// Prima cosa di setup() (solo ad accensione o RST): conta la pressione subito, così vale anche chi preme svelto,
// e la conferma con il LED (lampi = pressioni contate, 3 lunghi = abbinamento dimenticato)
static void contaReset() {
  rst5 = fabbricaPressioni();
  fabbricaLampi(LED_STATO_PIN, true, rst5);
}
static void checkReset(bool cold) {
  if (!cold) {
    if (fabbricaDaAzzerare) { fabbricaAzzera(); fabbricaDaAzzerare = false; }
    return;
  }
  if (rst5) {
    Serial.println("RST premuto 5 volte.");
    unpair();
  } else if (fwCaricatoViaUsb() && pairing.id) {   // fw_usb.h: caricato con il cavo = pronto per l'abbinamento
    Serial.println("Firmware nuovo caricato via USB: abbinamento dimenticato.");
    unpair();
  }
  if (fabbricaAperta) fabbricaDaAzzerare = BATTERY;
}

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
  }
  checkReset(cold);
  if (!pairing.id) {
    pairingLoop();
    if (!pairing.id) {
      Serial.println("Nessun abbinamento: dormo. Premi RESET per riprovare.");
      sleepNow(0, -1);
    }
  }

  sensorBegin(cold);
  Reading r = readSensor();
  if (cold) printReading(r);
  uint32_t next = IS_BINARY ? SENSOR_REPORT_MS / 1000 : READ_EVERY_MS / 1000;

  if (shouldSend(r)) {
    if (sendState(r)) {
      remember(r);
      listen(SENSOR_LISTEN_MS);              // comandi in coda nella radio
      if (stateRequested && pairing.id && sendState(r)) remember(r);
      if (diagRequested && pairing.id) sendDiag();
      if (cold) Serial.println("Inviato.");
    } else {
      if (cold) Serial.println("Nessun ACK dalla radio: riprovo tra 30 s.");
      next = FAIL_RETRY_S;
    }
  }
  if (!pairing.id) riavvia();              // UNPAIR ricevuto: si riparte con gli HELLO (vedi riavvio.h)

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
  if (!(esp_sleep_get_wakeup_causes() & (BIT(ESP_SLEEP_WAKEUP_TIMER) | BIT(ESP_SLEEP_WAKEUP_GPIO)))) contaReset();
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

// Comandi dal monitor seriale, una riga alla volta: stato (abbinamento, rete a maglia, sensori, lettura) e reset.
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
      Serial.printf("\nrete a maglia: parlo alla radio %s%s; ripetitore %s, messaggi inoltrati %u",
                    maglia.via ? "tramite " : "direttamente", maglia.via ? macStr(maglia.rip) : "",
                    maglia.ripetitore ? "acceso" : "spento", maglia.inoltrati);
      Serial.print("\nlettura: ");
#if NODE_TYPE == 6
      sensorsPrintFound();
#endif
      printReading(readSensor());
    } else if (!strcmp(line, "reset")) {
      unpair();
    } else {
      Serial.println("comandi: stato, reset");
    }
  }
}

void setup() {
  contaReset();
  Serial.begin(115200);
  delay(300);
  Serial.printf("\nESP-NOW Home: sensore %s da USB\n%s\n", typeName(), FW_ID);
  loadPairing();
  seqCounter.begin("nodoseq");
  checkReset(true);
  sensorBegin(true);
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
    // la radio non risponde (schedina portata in un'altra casa, ESP rete spenta): anche HELLO, per farsi trovare
    // (gli STATE ogni 5 min con ACK bastano come sonda)
    if (orfano.attivo(true) && millis() - lastHello >= HELLO_EVERY_MS) { sendHello(); lastHello = millis(); }
#if NODE_TYPE == 6
    // niente letture durante un aggiornamento (alcune bloccano per qualche centinaio di ms)
    if (!otaRxBusy()) {
      sensorsTick();
      if (millis() - lastRead >= READ_EVERY_MS || (!cur.ok && millis() - lastRead >= 2000)) { cur = readSensor(); lastRead = millis(); }
    }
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
    if (millis() - lastHeartbeat >= HEARTBEAT_MS) {
      sendHeartbeat();
      // tramite un ripetitore anche uno STATE (con ACK): se il ripetitore si spegne si cerca un'altra strada
      if (maglia.via) stateRequested = true;
    }
  }

  if (diagRequested && pairing.id) sendDiag();
  fabbricaPoll();
  readSerial();
  otaRxPoll();
  if (linkReceive(p, 5)) handlePacket(p, 0);  // attesa breve che si interrompe all'arrivo di un pacchetto
}
#endif
