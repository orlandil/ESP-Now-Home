// ESP-NOW Home — firmware "camera" (ESP32-CAM AI-Thinker). Descrizione in camera.h.
#include "ap_pass.h"
#include "camera.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <time.h>
#include "protocol.h"
#include "riavvio.h"

static const char FW_ID[] = ENH_FW_ID("camera", 0, 0);

#define STA_FALLBACK_MS 30000    // senza WiFi per 30 s -> rete di configurazione
#define AP_RETRY_MS     120000   // con la rete di configurazione accesa, riprova il WiFi di casa
#define AP_LINGER_MS    120000   // dopo il collegamento la rete di configurazione resta 2 min

CamConfig cfg = {60, 0, FRAMESIZE_SVGA, 12, 0};

// Ultimi messaggi di log (anche quelli dei driver ESP-IDF, es. la camera), letti da /api/log
#define LOG_SIZE 4096
static char logBuf[LOG_SIZE];
static size_t logPos = 0;
static bool logFull = false;
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;

static void logAppend(const char* s, size_t n) {
  portENTER_CRITICAL(&logMux);
  for (size_t k = 0; k < n; k++) {
    logBuf[logPos++] = s[k];
    if (logPos == LOG_SIZE) { logPos = 0; logFull = true; }
  }
  portEXIT_CRITICAL(&logMux);
}

static int logVprintf(const char* fmt, va_list ap) {
  char tmp[256];
  va_list copy;
  va_copy(copy, ap);
  int n = vsnprintf(tmp, sizeof(tmp), fmt, copy);
  va_end(copy);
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

void configSave() {
  prefs.putBytes("cfg", &cfg, sizeof(cfg));
  prefs.putString("key", camKey);
  prefs.putBytes("mov", &mcfg, sizeof(mcfg));
}

void wifiSalva(const char* s, const char* p) {
  prefs.putString("ssid", s);
  prefs.putString("pass", p);
  Log.printf("WiFi salvato: \"%s\". Riavvio.\n", s);
  delay(500);
  riavvia();  // vedi riavvio.h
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

static void serviceWifi() {
  bool c = WiFi.status() == WL_CONNECTED;
  if (c != staConn) {
    staConn = c;
    if (c) {
      Log.printf("WiFi collegato a \"%s\": http://%s.local  (IP %s, RSSI %d)\n", ssid.c_str(), CAM_HOSTNAME,
                    WiFi.localIP().toString().c_str(), WiFi.RSSI());
      if (apOn) apStopAt = millis() + AP_LINGER_MS;
      if (!ntpOn) {
        configTzTime(CAM_TZ, "pool.ntp.org", "time.inrim.it", "time.google.com");
        ntpOn = true;
      }
    } else {
      staLostAt = millis();
      Log.println("WiFi perso, riprovo...");
    }
  }
  if (!ssid.length()) {
    if (!apOn) startAp();
  } else if (!c && !apOn && millis() - staLostAt > STA_FALLBACK_MS) {
    startAp();
  } else if (!c && apOn && (int32_t)(millis() - apRetryAt) >= 0) {
    apRetryAt = millis() + AP_RETRY_MS;
    if (WiFi.softAPgetStationNum() == 0) WiFi.begin(ssid.c_str(), pass.c_str());
  }
  if (apOn && c && apStopAt && (int32_t)(millis() - apStopAt) >= 0) {
    apStopAt = 0;
    stopAp();
  }
  if (apOn) dns.processNextRequest();
}

void setup() {
  if (FLASH_LED >= 0) {
    pinMode(FLASH_LED, OUTPUT);
    digitalWrite(FLASH_LED, LOW);
  }
#ifdef CAM_RGB_PIN
  rgbLedWrite(CAM_RGB_PIN, 0, 0, 0);  // spenti: dopo un OTA potrebbero essere rimasti accesi
  pinMode(CAM_LED_PIN, OUTPUT);
  digitalWrite(CAM_LED_PIN, LOW);
#endif
  Serial.begin(115200);
  esp_log_set_vprintf(logVprintf);
  esp_log_level_set("*", ESP_LOG_WARN);  // errori e avvisi dei driver anche nel log di /api/log
  delay(300);
  Log.printf("\nESP-NOW Home: telecamera\n%s\n", FW_ID);
  setenv("TZ", CAM_TZ, 1);
  tzset();

  prefs.begin("cam", false);
  if (prefs.getBytesLength("cfg") == sizeof(cfg)) prefs.getBytes("cfg", &cfg, sizeof(cfg));
  prefs.getString("key", camKey, sizeof(camKey));
  if (prefs.getBytesLength("mov") == sizeof(mcfg)) prefs.getBytes("mov", &mcfg, sizeof(mcfg));
  ssid = prefs.getString("ssid", "");
  pass = prefs.getString("pass", "");

  if (!psramFound()) Log.println("ATTENZIONE: PSRAM non trovata");
  delay(700);  // all'accensione il sensore ha bisogno di un attimo prima di rispondere
  if (!camBegin()) Log.println("La camera non e' partita: riprovo ogni 10 s");
  archivioBegin();

  WiFi.persistent(false);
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
  if (MDNS.begin(CAM_HOSTNAME)) MDNS.addService("http", "tcp", 80);
  httpBegin();
  enhBegin();
}

void loop() {
  serviceWifi();
  delay(5);
}
