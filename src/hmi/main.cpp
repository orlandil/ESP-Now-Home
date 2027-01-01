// ESP-NOW Home — firmware "hmi": pannello Guition ESP32-S3-4848S040 senza Home Assistant.
//
// Mostra e comanda i dispositivi dell'ESP rete, il meteo e i calendari che l'ESP rete scarica (meteo.h,
// calendario.h), le telecamere e il citofono. Impostazioni dal pannello stesso (WiFi, indirizzo e PIN
// dell'ESP rete, luminosità), salvate nella NVS "hmi" solo quando cambiano.
//
// HTTP sulla porta 80:
//   GET  /          stato in JSON (nome, IP, versione, collegamento all'ESP rete)
//   GET  /enh.json  che dispositivo è, per il programma che cerca i dispositivi in rete (annuncio.h)
//   POST /api/ota   nuovo firmware (corpo = firmware.bin dell'ambiente hmi), intestazione X-Pin = PIN dell'ESP rete
//                   salvato nel pannello (pio run -e hmi -t ota)
//   GET  /api/ancs[?on=1|0][&riavvia=1]   "Abbina il telefono" (notifiche dell'iPhone, ancs.h): stato, notifiche, registro (X-Pin)
//   GET  /api/suono?bclk=1&lrclk=2&dout=40&vol=30   suono di prova sull'altoparlante (X-Pin); pin solo 1, 2, 40, 41, 42
#include "diag_comune.h"
#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <Arduino.h>
#include <WiFi.h>
#include <Update.h>
#include <esp_http_server.h>
#include "protocol.h"
#include "riavvio.h"
#include "fabbrica.h"
#include "annuncio.h"
#include "schermo.h"
#include "rete.h"
#include "foto.h"
#include "ui.h"
#include "sensore.h"
#include "audio.h"
#include "configura.h"
#include "ancs.h"
#include <ArduinoJson.h>

static const char FW_ID[] = ENH_FW_ID("hmi", 0, 0);
static httpd_handle_t web;

static esp_err_t rispondi(httpd_req_t* r, const char* stato, const char* json) {
  httpd_resp_set_status(r, stato);
  httpd_resp_set_type(r, "application/json");
  return httpd_resp_sendstr(r, json);
}

static esp_err_t hStato(httpd_req_t* r) {
  if (configuraDallAp(r)) {   // dalla rete di configurazione: la pagina per scegliere WiFi e PIN
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", "/configura");
    return httpd_resp_send(r, nullptr, 0);
  }
  char b[384], sha[9];
  // impronta del firmware che gira: __DATE__/__TIME__ cambiano solo se si ricompila questo file
  esp_app_get_elf_sha256(sha, sizeof(sha));
  snprintf(b, sizeof(b), "{\"ruolo\":\"hmi\",\"ip\":\"%s\",\"mac\":\"%s\",\"firmware\":\"%s\",\"espRete\":\"%s\",\"motivo\":\"%s\",\"scollegamenti\":%lu,\"acceso\":%lu,\"sensore\":%s,\"temp\":%.1f,\"hum\":%.0f}",
           WiFi.localIP().toString().c_str(), WiFi.macAddress().c_str(), sha, reteStatoTesto(),
           reteUltimoMotivo(), (unsigned long)reteScollegamenti(), (unsigned long)(millis() / 1000),
           sensorePresente() ? "true" : "false", isnan(sensoreTemp()) ? -99.0f : sensoreTemp(), isnan(sensoreUmid()) ? -1.0f : sensoreUmid());
  return rispondi(r, "200 OK", b);
}

static esp_err_t hAnnuncio(httpd_req_t* r) { return rispondi(r, "200 OK", annuncioJson("hmi", annuncioVersione(), false).c_str()); }

// Il firmware arriva tutto in PSRAM prima di scrivere la flash: mentre si scrive la flash la PSRAM del frame buffer
// non si legge e lo schermo RGB perde il passo (immagine spostata, a strisce). Così durante la ricezione (la parte
// lunga) la schermata dell'aggiornamento resta pulita; per la scrittura (pochi secondi) lo schermo si spegne.
static esp_err_t hOta(httpd_req_t* r) {
  char pin[16] = "";
  httpd_req_get_hdr_value_str(r, "X-Pin", pin, sizeof(pin));
  if (!imp.pin.length() || imp.pin != pin) return rispondi(r, "401 Unauthorized", "{\"ok\":false,\"msg\":\"PIN errato\"}");
  size_t tot = r->content_len;
  if (!tot) return rispondi(r, "411 Length Required", "{\"ok\":false,\"msg\":\"manca il file\"}");
  if (tot > 6 * 1024 * 1024) return rispondi(r, "413 Payload Too Large", "{\"ok\":false,\"msg\":\"file troppo grande\"}");
  uint8_t* img = (uint8_t*)heap_caps_malloc(tot, MALLOC_CAP_SPIRAM);
  if (!img) return rispondi(r, "507 Insufficient Storage", "{\"ok\":false,\"msg\":\"memoria insufficiente\"}");
  // prima di ricevere (durante l'aggiornamento il loop non parla con l'ESP rete): se il pannello non torna, lì si sa
  // che stava aggiornando
  reteAnnunciaRiavvio("aggiornamento");
  for (int k = 0; k < 25 && !reteAnnuncioFatto(); k++) delay(20);
  auto fallito = [&](const char* stato, const char* json) { free(img); otaPct = -2; return rispondi(r, stato, json); };
  size_t got = 0;
  while (got < tot) {
    int n = httpd_req_recv(r, (char*)img + got, std::min<size_t>(4096, tot - got));
    if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (n <= 0) return fallito("400 Bad Request", "{\"ok\":false,\"msg\":\"trasferimento interrotto\"}");
    if (got == 0) {
      uint16_t chip = n >= 14 ? img[12] | (img[13] << 8) : 0xFFFF;
      if (n < 14 || img[0] != 0xE9 || chip != CONFIG_IDF_FIRMWARE_CHIP_ID) {
        free(img);
        return rispondi(r, "400 Bad Request", "{\"ok\":false,\"msg\":\"non e' un firmware per questa scheda (ESP32-S3)\"}");
      }
    }
    got += n;
    otaPct = (int)(got * 100 / tot);  // la UI mostra la schermata dell'aggiornamento
  }
  static const char PAT[] = "ENHFW1|hmi|";  // carta d'identità del firmware (protocol.h)
  if (!memmem(img, tot, PAT, sizeof(PAT) - 1))
    return fallito("400 Bad Request", "{\"ok\":false,\"msg\":\"non e' il firmware \\\"hmi\\\" di ESP-NOW Home\"}");
  // scrittura: "Installo..." sullo schermo, poi luce spenta finché non riparte
  otaPct = OTA_INSTALLO;
  delay(400);  // il loop disegna la scritta
  schermoSpegni();
  if (!Update.begin(tot)) return fallito("413 Payload Too Large", "{\"ok\":false,\"msg\":\"file troppo grande\"}");
  for (size_t off = 0; off < tot; off += 4096) {
    size_t n = std::min<size_t>(4096, tot - off);
    if (Update.write(img + off, n) != n) { Update.abort(); schermoLuce(imp.luce); return fallito("500 Internal Server Error", "{\"ok\":false,\"msg\":\"errore di scrittura\"}"); }
  }
  free(img);
  if (!Update.end(true)) { schermoLuce(imp.luce); otaPct = -2; return rispondi(r, "500 Internal Server Error", "{\"ok\":false,\"msg\":\"verifica fallita\"}"); }
  rispondi(r, "200 OK", "{\"ok\":true,\"msg\":\"Pannello aggiornato: riavvio\"}");
  Serial.println("Firmware aggiornato: riavvio");
  delay(500);
  riavvia();
  return ESP_OK;
}

static esp_err_t hSuono(httpd_req_t* r) {
  char pin[16] = "", q[96] = "", v[8];
  httpd_req_get_hdr_value_str(r, "X-Pin", pin, sizeof(pin));
  if (!imp.pin.length() || imp.pin != pin) return rispondi(r, "401 Unauthorized", "{\"ok\":false,\"msg\":\"PIN errato\"}");
  httpd_req_get_url_query_str(r, q, sizeof(q));
  auto num = [&](const char* k, int def) { return httpd_query_key_value(q, k, v, sizeof(v)) == ESP_OK ? atoi(v) : def; };
  int b = num("bclk", AUDIO_PIN_BCLK), l = num("lrclk", AUDIO_PIN_LRCLK), d = num("dout", AUDIO_PIN_DOUT), vol = num("vol", 30);
  auto libero = [](int p) { return p == 1 || p == 2 || p == 40 || p == 41 || p == 42; };  // gli altri sono dello schermo
  if (!libero(b) || !libero(l) || !libero(d) || b == l || b == d || l == d)
    return rispondi(r, "400 Bad Request", "{\"ok\":false,\"msg\":\"pin non ammessi\"}");
  if (!audioProva(b, l, d, vol)) return rispondi(r, "409 Conflict", "{\"ok\":false,\"msg\":\"audio occupato\"}");
  return rispondi(r, "200 OK", "{\"ok\":true}");
}

static esp_err_t hAncs(httpd_req_t* r) {
  char pin[16] = "", q[32] = "", v[4];
  httpd_req_get_hdr_value_str(r, "X-Pin", pin, sizeof(pin));
  if (!imp.pin.length() || imp.pin != pin) return rispondi(r, "401 Unauthorized", "{\"ok\":false,\"msg\":\"PIN errato\"}");
  httpd_req_get_url_query_str(r, q, sizeof(q));
  if (httpd_query_key_value(q, "on", v, sizeof(v)) == ESP_OK) ancsAccendi(v[0] == '1');
  JsonDocument d;
  d["acceso"] = ancsAcceso();
  d["nome"] = ancsNome();
  d["stato"] = ancsStato();
  d["ramKB"] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
  d["ramMinKB"] = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024;
  d["bloccoKB"] = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024;
  uint32_t nf, fb, fc, ma;
  ancsMemoria(nf, fb, fc, ma);
  d["allocFallite"] = nf;     // richieste di memoria non riuscite (tutte, dall'avvio) e l'ultima: byte e capacità
  d["allocUltimaB"] = fb;
  d["allocUltimaCaps"] = fc;
  d["minimoAlSecondo"] = ma;  // quando il loop ha visto il minimo di RAM interna (secondi dall'avvio)
  d["suDaS"] = millis() / 1000;
  JsonArray a = d["notifiche"].to<JsonArray>();
  for (auto& n : ancsNotifiche()) {
    JsonObject o = a.add<JsonObject>();
    o["uid"] = n.uid; o["cat"] = n.cat; o["app"] = n.app; o["titolo"] = n.titolo; o["testo"] = n.testo; o["pos"] = n.pos; o["neg"] = n.neg;
  }
  d["registro"] = ancsRegistro();
  String s;
  serializeJson(d, s);
  rispondi(r, "200 OK", s.c_str());
  if (httpd_query_key_value(q, "riavvia", v, sizeof(v)) == ESP_OK && v[0] == '1') { reteAnnunciaRiavvio("richiesta"); delay(500); riavvia(); }
  return ESP_OK;
}

static void httpBegin() {
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.stack_size = 8192;
  c.lru_purge_enable = true;
  c.max_uri_handlers = 16;
  if (httpd_start(&web, &c) != ESP_OK) return;
  httpd_uri_t u = {};
  u.uri = "/";
  u.method = HTTP_GET;
  u.handler = hStato;
  httpd_register_uri_handler(web, &u);
  u.uri = "/enh.json";
  u.handler = hAnnuncio;
  httpd_register_uri_handler(web, &u);
  u.uri = "/api/ota";
  u.method = HTTP_POST;
  u.handler = hOta;
  httpd_register_uri_handler(web, &u);
  u.uri = "/api/ancs";
  u.method = HTTP_GET;
  u.handler = hAncs;
  httpd_register_uri_handler(web, &u);
  u.uri = "/api/suono";
  u.method = HTTP_GET;
  u.handler = hSuono;
  httpd_register_uri_handler(web, &u);
  configuraBegin(web);   // /configura, /api/reti, /api/configura, /etichetta, /api/stato
}

void setup() {
  diagPreparaLog();   // vedi diag_comune.h
  // blocchi piccoli nella PSRAM come sull'ESP rete (le librerie Arduino tengono nella RAM interna tutto sotto 4 KB):
  // la RAM interna serve a WiFi e Bluetooth ("Abbina il telefono": con 10 KB liberi la pila non partiva)
  heap_caps_malloc_extmem_enable(256);
  Serial.begin(115200);
  delay(200);
  Serial.println("\nESP-NOW Home: hmi");
  Serial.println(FW_ID);
  // RST premuto 5 volte di fila (o 5 accensioni rapide): impostazioni di fabbrica, come su tutti i dispositivi.
  // Si cancellano WiFi, PIN e preferenze del pannello; si riparte dalla schermata del WiFi. L'ESP rete lo riconosce
  // dal MAC: non va riabbinato.
  if (fabbricaPressioni()) {
    Preferences p;
    if (p.begin("hmi", false)) { p.clear(); p.end(); }
    Serial.println("RST premuto 5 volte: impostazioni di fabbrica");
  }
  schermoBegin();
  ancsBegin();     // prima del WiFi (ancs.h)
  reteBegin();
  schermoRuota(imp.rotazione);   // orientamento delle impostazioni (letto da reteBegin), prima del primo disegno
  fotoBegin();
  uiBegin();
  httpBegin();
  audioBegin();
  sensoreBegin();  // ultimo: se c'è il sensore la seriale si ferma
}

void loop() {
  if (otaPct >= 0) {  // aggiornamento in corso: niente rete, si disegna solo a ogni 5 %
    static int disegnato = -100;
    uiPoll();
    int q = otaPct == OTA_INSTALLO ? 1000 : otaPct / 5;
    if (q != disegnato) { disegnato = q; schermoPoll(); }
    delay(20);
    return;
  }
  static uint32_t riall = 0;
  if (millis() - riall > 1000) { riall = millis(); schermoRiallinea(); }
  fabbricaPoll();
  configuraPoll();
  retePoll();
  sensorePoll();
  ancsPoll();
  notifichePoll();
  uiPoll();
  schermoPoll();
  static uint32_t mem = 0;  // memoria libera sulla seriale ogni minuto (la interna serve al WiFi)
  if (millis() - mem > 60000) {
    mem = millis();
    Serial.printf("Memoria: interna %u KB (minimo %u KB), PSRAM %u KB\n", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                  (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
  }
  delay(2);
}
