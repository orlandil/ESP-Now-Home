// ESP-NOW Home — firmware "camera" (ESP32-CAM AI-Thinker). Descrizione in camera.h.
#include "wifi_vivo.h"
#include "ap_pass.h"
#include "camera.h"
#include "diag_comune.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <time.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include "protocol.h"
#include "riavvio.h"
#include "fabbrica.h"
#include "annuncio.h"
#include "wifi_prova.h"

static const char FW_ID[] = ENH_FW_ID(CAM_RUOLO, 0, 0);

#define STA_FALLBACK_MS 30000    // senza WiFi per 30 s -> rete di configurazione
#define AP_RETRY_MS     120000   // con la rete di configurazione accesa, riprova il WiFi di casa
#define AP_LINGER_MS    120000   // dopo il collegamento la rete di configurazione resta 2 min
// Senza WiFi di casa da 15 min e nessuno sulla rete di configurazione: riavvio. Il 2026-12-04 una telecamera è
// rimasta ore sulla rete di configurazione senza più ricollegarsi, pur con il router acceso.
#define STA_REBOOT_MS   900000

CamConfig cfg = {60, 0, FRAMESIZE_SVGA, 12, 0};

// Ultimi messaggi di log (anche quelli dei driver ESP-IDF, es. la camera), letti da /api/log
#define LOG_SIZE 4096
static char logBuf[LOG_SIZE];
static size_t logPos = 0;
static bool logFull = false;
static uint32_t logTot = 0;  // byte scritti dall'avvio (per il log su microSD)
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;

static void logAppend(const char* s, size_t n) {
  portENTER_CRITICAL(&logMux);
  for (size_t k = 0; k < n; k++) {
    logBuf[logPos++] = s[k];
    logTot++;
    if (logPos == LOG_SIZE) { logPos = 0; logFull = true; }
  }
  portEXIT_CRITICAL(&logMux);
}

// Durante un tentativo di montare la microSD i messaggi dei suoi driver non vanno nel log (con la scheda assente
// si ripeterebbero ogni 30 s) ma qui, da cui foto.cpp capisce la causa (scheda assente, non formattata...).
static volatile bool sdCattura = false;
static char sdCatturato[384];

void logSdCattura(bool on) {
  if (on) sdCatturato[0] = 0;
  sdCattura = on;
}
const char* logSdCatturato() { return sdCatturato; }

static int logVprintf(const char* fmt, va_list ap) {
  char tmp[256];
  va_list copy;
  va_copy(copy, ap);
  int n = vsnprintf(tmp, sizeof(tmp), fmt, copy);
  va_end(copy);
  if (sdCattura && (strstr(tmp, "sdmmc") || strstr(tmp, "vfs_fat") || strstr(tmp, "diskio"))) {
    strlcat(sdCatturato, tmp, sizeof(sdCatturato));
    return n;
  }
  if (n > 0) logAppend(tmp, n < (int)sizeof(tmp) ? n : sizeof(tmp) - 1);
  return vprintf(fmt, ap);
}

// Serial.print e i log di ESP-IDF finiscono anche nel buffer
class LogSerial : public Print {
 public:
  size_t write(uint8_t c) override { logAppend((const char*)&c, 1); return Serial.write(c); }
  size_t write(const uint8_t* b, size_t n) override { logAppend((const char*)b, n); return Serial.write(b, n); }
};

static LogSerial logSerial;
Print& Log = logSerial;

String logText() {
  String out;
  portENTER_CRITICAL(&logMux);
  size_t start = logFull ? logPos : 0, len = logFull ? LOG_SIZE : logPos;
  portEXIT_CRITICAL(&logMux);
  out.reserve(len);
  for (size_t k = 0; k < len; k++) out += logBuf[(start + k) % LOG_SIZE];
  return out;
}
// Byte del log arrivati dopo `cursore` (al massimo `max`); `persi` = byte già sovrascritti nel buffer
size_t logNuovo(uint32_t& cursore, char* out, size_t max, uint32_t& persi) {
  portENTER_CRITICAL(&logMux);
  persi = 0;
  if (logTot - cursore > LOG_SIZE) {
    persi = logTot - cursore - LOG_SIZE;
    cursore = logTot - LOG_SIZE;
  }
  size_t n = logTot - cursore;
  if (n > max) n = max;
  size_t start = (logPos + LOG_SIZE - (logTot - cursore) % LOG_SIZE) % LOG_SIZE;
  if (logTot - cursore == LOG_SIZE) start = logPos;
  for (size_t k = 0; k < n; k++) out[k] = logBuf[(start + k) % LOG_SIZE];
  cursore += n;
  portEXIT_CRITICAL(&logMux);
  return n;
}

char camKey[33] = "";

static Preferences prefs;
static DNSServer dns;
static String ssid, pass;
static bool apOn = false, staConn = false, ntpOn = false;
static uint32_t staLostAt = 0, apRetryAt = 0, apStopAt = 0;

bool oraValida() { return time(nullptr) > 1735689600; }  // dopo il 1/1/2025
bool wifiCollegato() { return staConn; }
bool apAttivo() { return apOn; }
String wifiSsid() { return ssid; }

// ============================================================
// Copia di riserva delle impostazioni
// ============================================================
// Il 2026-12-04 una telecamera ha perso tutta la NVS (WiFi, chiave, impostazioni): il core Arduino la cancella da
// solo se all'avvio la trova rovinata. Copia nella partizione "spiffs" (la telecamera non la usa), non sulla
// microSD: lì chiunque la sfili leggerebbe la password della WiFi di casa. Due settori a turno, ognuno con
// contatore e CRC: un calo di tensione mentre se ne scrive uno lascia valido l'altro. Si scrive solo quando
// qualcosa cambia. All'avvio, se nella NVS manca la rete WiFi e la copia c'è, la NVS viene ricostruita.
struct Riserva {
  uint32_t magic;           // RISERVA_MAGIC
  uint32_t seq;             // la copia valida con il seq più alto è la più recente
  uint16_t cfgLen, movLen;  // sizeof di CamConfig e MovConfig quando è stata scritta
  char ssid[33], pass[65], key[33], apPass[24];
  uint8_t cfg[64], mov[64];
  uint32_t crc;             // di tutto quello che precede
};
#define RISERVA_MAGIC 0x31424E45  // "ENB1"
#define RISERVA_SETT  4096
static_assert(sizeof(CamConfig) <= 64 && sizeof(MovConfig) <= 64, "copia di riserva: aumentare cfg/mov");

static const esp_partition_t* riservaPart() {
  return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
}

static uint32_t riservaCrc(const Riserva& r) { return esp_rom_crc32_le(0, (const uint8_t*)&r, offsetof(Riserva, crc)); }

// La copia valida più recente (false se non ce n'è); *slot = settore che la contiene
static bool riservaLeggi(Riserva& out, int* slot = nullptr) {
  const esp_partition_t* p = riservaPart();
  if (!p || p->size < 2 * RISERVA_SETT) return false;
  bool ok = false;
  for (int k = 0; k < 2; k++) {
    Riserva r;
    if (esp_partition_read(p, k * RISERVA_SETT, &r, sizeof(r)) != ESP_OK) continue;
    if (r.magic != RISERVA_MAGIC || r.crc != riservaCrc(r)) continue;
    if (!ok || (int32_t)(r.seq - out.seq) > 0) {
      out = r;
      ok = true;
      if (slot) *slot = k;
    }
  }
  return ok;
}

static SemaphoreHandle_t riservaMutex;  // configSave() arriva dal server HTTP e dal task del WebSocket

static void riservaScrivi();
static void riservaSalva() {
  if (!riservaMutex) return;
  xSemaphoreTake(riservaMutex, portMAX_DELAY);
  riservaScrivi();
  xSemaphoreGive(riservaMutex);
}

static void riservaScrivi() {
  const esp_partition_t* p = riservaPart();
  if (!p || p->size < 2 * RISERVA_SETT) return;
  Riserva r = {};
  r.magic = RISERVA_MAGIC;
  r.cfgLen = sizeof(cfg);
  r.movLen = sizeof(mcfg);
  strlcpy(r.ssid, ssid.c_str(), sizeof(r.ssid));
  strlcpy(r.pass, pass.c_str(), sizeof(r.pass));
  strlcpy(r.key, camKey, sizeof(r.key));
  strlcpy(r.apPass, apPassword("cam").c_str(), sizeof(r.apPass));
  memcpy(r.cfg, &cfg, sizeof(cfg));
  memcpy(r.mov, &mcfg, sizeof(mcfg));
  Riserva old;
  int slot = 1;
  if (riservaLeggi(old, &slot)) {
    r.seq = old.seq;
    r.crc = riservaCrc(r);
    if (r.crc == old.crc && !memcmp(&r, &old, sizeof(r))) return;  // niente di nuovo
    r.seq = old.seq + 1;
  }
  r.crc = riservaCrc(r);
  int dest = 1 - slot;  // si scrive sull'altro settore: quello buono resta intatto
  if (esp_partition_erase_range(p, dest * RISERVA_SETT, RISERVA_SETT) != ESP_OK ||
      esp_partition_write(p, dest * RISERVA_SETT, &r, sizeof(r)) != ESP_OK) {
    Log.println("Copia di riserva delle impostazioni: scrittura non riuscita");
    return;
  }
  Log.printf("Copia di riserva delle impostazioni aggiornata (%u)\n", (unsigned)r.seq);
}

// All'avvio, con la NVS già aperta: se manca la WiFi (NVS cancellata) e c'è la copia, la rimette nella NVS
static void riservaRipristina() {
  if (ssid.length()) return;
  Riserva r;
  if (!riservaLeggi(r) || !r.ssid[0]) return;
  ssid = r.ssid;
  pass = r.pass;
  strlcpy(camKey, r.key, sizeof(camKey));
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.putString("key", camKey);
  if (r.apPass[0]) prefs.putString("appass", r.apPass);  // stessa password della rete di configurazione (etichetta)
  cfgCarica(r.cfg, r.cfgLen);
  if (r.movLen == sizeof(mcfg)) memcpy(&mcfg, r.mov, sizeof(mcfg));
  prefs.putBytes("cfg", &cfg, sizeof(cfg));
  prefs.putBytes("mov", &mcfg, sizeof(mcfg));
  Log.printf("ATTENZIONE: impostazioni perse, ripristinate dalla copia di riserva (WiFi \"%s\")\n", ssid.c_str());
}

// Impostazioni salvate: quelle di adesso o quelle di prima del 2026-12-07 (più corte: niente specchio né regolazioni;
// "capovolta" voleva dire ruotata di 180°, cioè ribaltata e specchiata). Di un'altra lunghezza: ignorate.
void cfgCarica(const uint8_t* p, size_t len) {
  if (len == sizeof(cfg)) {
    memcpy(&cfg, p, sizeof(cfg));
  } else if (len == CAMCFG_V1) {
    memcpy(&cfg, p, CAMCFG_V1);
    cfg.specchiata = cfg.capovolta;
    cfg.regMask = 0;
  } else {
    return;
  }
  cfg.capovolta = cfg.capovolta ? 1 : 0;
  cfg.specchiata = cfg.specchiata ? 1 : 0;
  cfg.regMask &= (1UL << R_NUM) - 1;
}

// ---- impostazioni di fabbrica ----
// Cancella WiFi, chiave, nome scelto, impostazioni e movimento, e la copia di riserva (altrimenti all'avvio tornerebbe
// tutto). Resta "appass": la password della rete di configurazione è sull'etichetta. La copia va per prima: se la
// corrente manca a metà, la NVS è ancora intera.
static volatile bool azzeramento = false;   // da qui al riavvio nessuno deve riscrivere le impostazioni
static volatile bool fabbricaChiesta = false;
static uint32_t fabbricaAlle = 0;

static bool impostazioniAzzera() {
  azzeramento = true;
  if (riservaMutex) xSemaphoreTake(riservaMutex, portMAX_DELAY);
  const esp_partition_t* p = riservaPart();
  bool ok = !p || p->size < 2 * RISERVA_SETT || esp_partition_erase_range(p, 0, 2 * RISERVA_SETT) == ESP_OK;
  if (ok) {
    for (const char* k : {"ssid", "pass", "key", "nome", "cfg", "mov"})
      if (prefs.isKey(k) && !prefs.remove(k)) ok = false;
  }
  if (riservaMutex) xSemaphoreGive(riservaMutex);
  azzeramento = false;
  Log.println(ok ? "Impostazioni di fabbrica ripristinate" : "Impostazioni di fabbrica: cancellazione non riuscita");
  return ok;
}

// Dalla pagina (task del server HTTP): lo fa loop() dopo aver dato il tempo alla risposta di partire
void fabbricaChiedi() {
  fabbricaAlle = millis() + 700;
  fabbricaChiesta = true;
}

static void serviceFabbrica() {
  fabbricaPoll();
  if (!fabbricaChiesta || (int32_t)(millis() - fabbricaAlle) < 0) return;
  fabbricaChiesta = false;
  if (!impostazioniAzzera()) return;
  azzeramento = true;
  enhAnnunciaRiavvio("ripristino di fabbrica");
  delay(300);
  riavvia();
}

void configSave() {
  if (azzeramento) return;
  prefs.putBytes("cfg", &cfg, sizeof(cfg));
  prefs.putString("key", camKey);
  prefs.putBytes("mov", &mcfg, sizeof(mcfg));
  riservaSalva();
}

// Nome scelto per l'indirizzo, già ripulito ("" = nessuno). Solo in NVS: se si perde resta il nome fisso
void nomeSalva(const char* n) {
  if (!strcmp(n, annuncioScelto)) return;
  prefs.putString("nome", n);
  strlcpy(annuncioScelto, n, sizeof(annuncioScelto));
  annuncioRifai = true;
}

void wifiSalva(const char* s, const char* p) {
  prefs.putString("ssid", s);
  prefs.putString("pass", p);
  ssid = s;
  pass = p;
  riservaSalva();
  Log.printf("WiFi salvato: \"%s\". Riavvio.\n", s);
  enhAnnunciaRiavvio("cambio del WiFi");
  delay(500);
  riavvia();  // vedi riavvio.h
}

// Prova di un altro WiFi (wifi_prova.h). Stessa rete e password vuota = quella già salvata
#define AP_DOPO_PROVA_MS 300000UL   // per leggere con calma l'indirizzo
bool wifiCambia(const char* s, const char* p) { return wifiProva(s, !*p && ssid == s ? pass.c_str() : p); }

static void serviceProva() {
  WifiProvaEsito e = wifiProvaPoll();
  if (e == WPE_RIUSCITA) {
    prefs.putString("ssid", wifiProvaSsid);
    prefs.putString("pass", wifiProvaPass);
    ssid = wifiProvaSsid;
    pass = wifiProvaPass;
    riservaSalva();
    if (apOn) apStopAt = millis() + AP_DOPO_PROVA_MS;
    Log.printf("WiFi \"%s\" provato e salvato: http://%s\n", wifiProvaSsid, WiFi.localIP().toString().c_str());
  } else if (e == WPE_FALLITA) {
    Log.printf("WiFi \"%s\" non riuscito: %s (motivo %d)\n", wifiProvaSsid, wifiProvaErrore(), wifiProvaMotivo);
    staLostAt = millis();
    apRetryAt = millis() + AP_RETRY_MS;
    if (ssid.length()) {
      delay(300);
      WiFi.begin(ssid.c_str(), pass.c_str());
    }
  }
}

static void startAp() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(CAM_AP_SSID, apPassword("cam").c_str());
  dns.start(53, "*", WiFi.softAPIP());
  apOn = true;
  apRetryAt = millis() + AP_RETRY_MS;
  Log.printf("Rete di configurazione: \"%s\", password \"%s\", poi apri http://%s\n", CAM_AP_SSID, apPassword("cam").c_str(),
                WiFi.softAPIP().toString().c_str());
}

static void stopAp() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
  Log.println("Rete di configurazione spenta");
}

// Gestione del WiFi dal loop: NTP al primo collegamento; senza rete salvata o senza WiFi per STA_FALLBACK_MS si
// accende la rete di configurazione; da lì si riprova il WiFi di casa ogni AP_RETRY_MS se nessuno è collegato
// (riavvio dopo STA_REBOOT_MS); la rete di configurazione si spegne AP_LINGER_MS dopo il collegamento.
static void serviceWifi() {
  serviceProva();
  bool c = WiFi.status() == WL_CONNECTED;
  // collegata solo per la scheda: il router non la sente più (wifi_vivo.h)
  if (wifiProvaStato != WP_CORSO && wifiVivoPoll(c)) {
    Log.printf("WiFi: il router non risponde piu', lo rifaccio (%lu)\n", (unsigned long)wifiVivoRipristini());
    WiFi.disconnect();
    delay(100);
    WiFi.begin(ssid.c_str(), pass.c_str());
    staLostAt = millis();
    return;
  }
  if (c != staConn) {
    staConn = c;
    if (c) {
      Log.printf("WiFi collegato a \"%s\": http://%s.local  (IP %s, RSSI %d)\n", ssid.c_str(), CAM_HOSTNAME,
                    WiFi.localIP().toString().c_str(), WiFi.RSSI());
      if (apOn && wifiProvaStato != WP_OK) apStopAt = millis() + AP_LINGER_MS;
      if (!ntpOn) {
        configTzTime(CAM_TZ, "pool.ntp.org", "time.inrim.it", "time.google.com");
        ntpOn = true;
      }
    } else {
      staLostAt = millis();
      Log.println("WiFi perso, riprovo...");
    }
  }
  if (wifiProvaStato == WP_CORSO) {
    // ci pensa serviceProva()
  } else if (!ssid.length()) {
    if (!apOn) startAp();
  } else if (!c && !apOn && millis() - staLostAt > STA_FALLBACK_MS) {
    startAp();
  } else if (!c && apOn && (int32_t)(millis() - apRetryAt) >= 0) {
    apRetryAt = millis() + AP_RETRY_MS;
    if (WiFi.softAPgetStationNum() == 0) {
      if (millis() - staLostAt > STA_REBOOT_MS) {
        Log.printf("WiFi \"%s\" assente da %lu min: riavvio\n", ssid.c_str(), (unsigned long)((millis() - staLostAt) / 60000));
        diagSegnaRiavvio("WiFi assente da troppo tempo");
        delay(200);
        riavvia();
      }
      Log.printf("Riprovo il WiFi \"%s\" (stato %d)\n", ssid.c_str(), (int)WiFi.status());
      WiFi.disconnect();
      WiFi.begin(ssid.c_str(), pass.c_str());
    }
  }
  if (apOn && c && apStopAt && (int32_t)(millis() - apStopAt) >= 0) {
    apStopAt = 0;
    stopAp();
  }
  if (apOn) dns.processNextRequest();
}

void setup() {
  diagPreparaLog();   // vedi diag_comune.h
  if (FLASH_LED >= 0) {
    pinMode(FLASH_LED, OUTPUT);
    digitalWrite(FLASH_LED, LOW);
  }
#ifdef CITOFONO
  citofonoPreinit();
#endif
#ifdef CAM_RGB_PIN
  rgbLedWrite(CAM_RGB_PIN, 0, 0, 0);  // spenti: dopo un OTA potrebbero essere rimasti accesi
#endif
#ifdef CAM_LED_PIN
  pinMode(CAM_LED_PIN, OUTPUT);
  digitalWrite(CAM_LED_PIN, LOW);
#endif
  Serial.begin(115200);
  esp_log_set_vprintf(logVprintf);
  esp_log_level_set("*", ESP_LOG_WARN);  // errori e avvisi dei driver anche nel log di /api/log
  delay(300);
  Log.printf("\nESP-NOW Home: %s\n%s\n", CAM_RUOLO, FW_ID);
  {
    static const char* const MOTIVI[] = {"sconosciuto", "accensione", "esterno", "software", "crash", "watchdog interrupt",
                                         "watchdog task", "watchdog", "deep sleep", "calo di tensione", "SDIO"};
    int m = (int)esp_reset_reason();
    Log.printf("Motivo dell'avvio: %s (%d)\n", m >= 0 && m <= 10 ? MOTIVI[m] : "altro", m);
  }
  setenv("TZ", CAM_TZ, 1);
  tzset();

  prefs.begin("cam", false);
  // RST: un colpetto di flash a ogni pressione contata (quindi anche a ogni accensione); alla quinta di fila una
  // serie di lampi e si riparte come nuova
  if (fabbricaPressioni()) {
    Log.println("RST premuto 5 volte: impostazioni di fabbrica");
    for (int k = 0; k < 6; k++) {
      flashLampo(120);
      delay(130);
    }
    impostazioniAzzera();
  } else if (fabbricaAperta) {
    flashLampo(60);
  }
  {
    uint8_t b[sizeof(cfg)];
    size_t n = prefs.getBytesLength("cfg");
    if (n <= sizeof(b) && prefs.getBytes("cfg", b, n) == n) cfgCarica(b, n);
  }
  prefs.getString("key", camKey, sizeof(camKey));
  if (prefs.getBytesLength("mov") == sizeof(mcfg)) prefs.getBytes("mov", &mcfg, sizeof(mcfg));
  ssid = prefs.getString("ssid", "");
  pass = prefs.getString("pass", "");
  riservaMutex = xSemaphoreCreateMutex();
  riservaRipristina();
  riservaSalva();  // la prima volta (o dopo un cambio fatto con un firmware precedente) crea la copia

  if (!psramFound()) Log.println("ATTENZIONE: PSRAM non trovata");
  delay(700);  // all'accensione il sensore ha bisogno di un attimo prima di rispondere
  if (!camBegin()) Log.println("La camera non e' partita: riprovo ogni 10 s");
  archivioBegin();
#ifdef CITOFONO
  citofonoBegin();
#endif

  WiFi.persistent(false);
  WiFi.onEvent(wifiProvaEvento, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.setHostname(CAM_HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // diretta fluida
  Log.printf("Rete di configurazione (quando serve): \"%s\", password \"%s\"\n", CAM_AP_SSID, apPassword("cam").c_str());
  if (ssid.length()) {
    Log.printf("Mi collego al WiFi \"%s\"...\n", ssid.c_str());
    WiFi.begin(ssid.c_str(), pass.c_str());
    WiFi.setAutoReconnect(true);
    staLostAt = millis();
  } else {
    Log.println("Nessun WiFi salvato.");
    startAp();
  }
  if (MDNS.begin(CAM_HOSTNAME)) annuncioServizi(CAM_RUOLO);
  annuncioNomi(CAM_HOSTNAME, prefs.getString("nome", ""));
  Log.printf("Indirizzo fisso: http://%s.local\n", annuncioUnico);
  httpBegin();
  enhBegin();
}

void loop() {
  serviceWifi();
  serviceFabbrica();
  annuncioPoll();
  delay(5);
}
