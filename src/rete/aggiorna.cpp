// ESP rete — aggiornamenti da GitHub: "Aggiorna tutto" (vedi aggiorna.h)
#include "aggiorna.h"
#include "regole.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include "versione.h"
#include "core.h"
#include "ota.h"
#include "web.h"
#include "tls_turno.h"
#include "storico.h"
#include "riavvio.h"
#include "calendario.h"
#include "auto_script.h"

#define GITHUB_API      "https://api.github.com/repos/orlandil/ESP-Now-Home/releases/latest"
// Per provare senza pubblicare: {"cmd":"aggiorna_controlla","url":"http://<PC>/latest.json"} (con il PIN) fa leggere la
// release da lì, finché l'ESP rete non si riavvia (solo in RAM). Il JSON ha la forma di quello di GitHub.
static char urlProva[128] = "";
#define CONTROLLO_MS    (24UL * 3600 * 1000)   // un controllo al giorno
#define PRIMO_MS        (2UL * 60 * 1000)      // il primo 2 minuti dopo l'avvio (WiFi e ora pronti)
#define RIPROVA_MS      (60UL * 60 * 1000)     // controllo fallito: si riprova tra un'ora
#define MAX_API         (256 * 1024)           // risposta di GitHub
#define MAX_BIN         (6 * 1024 * 1024)      // un .bin (la pagina è l'immagine intera della partizione)
#define MAX_ASSET       64
#define MAX_PASSI       (MAX_PEERS + 4)
#define OTA_NODO_MAX_MS (70UL * 60 * 1000)     // un nodo a batteria può metterci molto (fino a 3 risvegli, 2 tentativi: ota.cpp)
#define WIFI_TORNA_MS   (150UL * 1000)         // un dispositivo WiFi aggiornato deve tornare entro così

enum Tipo : uint8_t { P_NODO, P_WIFI, P_RADIO, P_PAGINA, P_RETE };
enum Stato : uint8_t { S_ATTESA, S_CORSO, S_FATTO, S_SALTATO, S_ERRORE };
static const char* const STATO_NOME[] = {"attesa", "corso", "fatto", "saltato", "errore"};

struct Passo {
  Tipo tipo;
  uint8_t stato;
  uint16_t id;          // nodo (P_NODO, P_WIFI)
  char nome[24];
  char env[24];         // ambiente = nome del .bin (P_WIFI: si decide al momento da /enh.json)
  char msg[96];
  bool rimanda;         // saltato ma da riprovare (spento, non raggiungibile, fermato): resta tra i "rimasti"
};

struct Asset { char nome[40]; char url[200]; uint32_t size; };

static struct {
  SemaphoreHandle_t mtx;
  // ultima release
  char ultima[16];       // "2.3.0" ("" = non si sa)
  char pagina[120];      // la pagina della release su GitHub (novità)
  time_t controllato;
  uint16_t controlli;     // quante volte ha chiesto (riuscito o no): la pagina e i pannelli capiscono che è arrivata la risposta
  char errore[96];
  Asset* asset;          // MAX_ASSET in PSRAM
  int nAsset;
  // piano
  Passo* passi;          // MAX_PASSI in PSRAM
  int nPassi, corrente;
  bool attivo, ferma;
  volatile bool controlla, parti;
  bool dirty;
} A;

// consegna di un'immagine al task di loop() per l'invio via radio (ota.h vuole il task di loop)
static struct {
  volatile bool pronta, fatta, ok;
  OtaTarget t;
  uint16_t id;
  uint8_t* buf;
  size_t size;
  bool avviata;
  char msg[96];
} C;

static Preferences prefs;   // "agg": n<id> / radio = versione installata da qui, avvisata = ultima già segnalata

static void sporco() { A.dirty = true; }

// Dispositivi rimasti indietro rispetto all'ultima release (spenti o non raggiungibili durante "Aggiorna tutto", non
// riusciti, fermati; i dispositivi WiFi anche se in /enh.json dicono una versione più vecchia). Con l'ESP rete già
// alla versione nuova "Aggiorna tutto" resta proposto e aggiorna solo loro. NVS "rim" = id separati da virgole
// (0 = la radio), "rimver" = la release a cui si riferiscono. Si usano con A.mtx preso.
static uint16_t rim[MAX_PEERS + 1];
static int nRim = 0;
static char rimVer[16] = "";

static bool rimHa(uint16_t id) {
  if (strcmp(rimVer, A.ultima)) return false;
  for (int k = 0; k < nRim; k++) if (rim[k] == id) return true;
  return false;
}
// la lista vale per la release ver: se era di un'altra, si riparte da vuota
static void rimPer(const char* ver) {
  if (strcmp(rimVer, ver)) { nRim = 0; strlcpy(rimVer, ver, sizeof(rimVer)); }
}
static void rimMetti(uint16_t id) {
  for (int k = 0; k < nRim; k++) if (rim[k] == id) return;
  if (nRim < MAX_PEERS + 1) rim[nRim++] = id;
}
static void rimTogli(uint16_t id) {
  for (int k = 0; k < nRim; k++) if (rim[k] == id) { rim[k] = rim[--nRim]; return; }
}
static void rimSalva() {
  String v;
  for (int k = 0; k < nRim; k++) v += (k ? "," : "") + String(rim[k]);
  prefs.putString("rim", v);
  prefs.putString("rimver", rimVer);
}
static void rimCarica() {
  strlcpy(rimVer, prefs.getString("rimver", "").c_str(), sizeof(rimVer));
  String v = prefs.getString("rim", "");
  nRim = 0;
  for (int a = 0; a < (int)v.length() && nRim < MAX_PEERS + 1;) {
    int b = v.indexOf(',', a);
    if (b < 0) b = v.length();
    rim[nRim++] = v.substring(a, b).toInt();
    a = b + 1;
  }
}
// si propone solo chi adesso si vede (acceso, online; 0 = la radio che risponde): uno spento resta nell'elenco ma
// non fa comparire avvisi finché non torna
static bool rimVisibile(uint16_t id) {
  if (!id) return radioAlive();
  int i = findById(id);
  return i >= 0 && rt[i].online;
}
// quanti dei rimasti si vedono adesso; 0 se la lista è di un'altra release
static int rimContati() {
  if (!A.ultima[0] || strcmp(rimVer, A.ultima)) return 0;
  int n = 0;
  for (int k = 0; k < nRim; k++) if (rimVisibile(rim[k])) n++;
  return n;
}

// confronto tra versioni "a.b.c": >0 se a è più nuova di b
static int confronta(const char* a, const char* b) {
  int x[3] = {0}, y[3] = {0};
  sscanf(a, "%d.%d.%d", &x[0], &x[1], &x[2]);
  sscanf(b, "%d.%d.%d", &y[0], &y[1], &y[2]);
  for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] - y[i];
  return 0;
}

static const Asset* trovaAsset(const char* nome) {
  for (int i = 0; i < A.nAsset; i++) if (!strcmp(A.asset[i].nome, nome)) return &A.asset[i];
  return nullptr;
}

static bool cePiuNuova() { return A.ultima[0] && confronta(A.ultima, ENH_VERSIONE) > 0; }

// ============================================================
// HTTP
// ============================================================
struct Corpo { uint8_t* buf; size_t len, max; bool troppo; };

static esp_err_t evento(esp_http_client_event_t* e) {
  Corpo* c = (Corpo*)e->user_data;
  if (e->event_id != HTTP_EVENT_ON_DATA || !c) return ESP_OK;
  if (esp_http_client_get_status_code(e->client) != 200) return ESP_OK;   // corpo di un rinvio (302): non è il file
  if (c->len + e->data_len > c->max) { c->troppo = true; return ESP_OK; }
  memcpy(c->buf + c->len, e->data, e->data_len);
  c->len += e->data_len;
  return ESP_OK;
}

// GET in un buffer PSRAM (da liberare con free()); nullptr = errore, motivo in err
static uint8_t* scarica(const char* url, size_t max, size_t& len, char* err, size_t errMax, bool api = false) {
  Corpo c = {(uint8_t*)heap_caps_malloc(max + 1, MALLOC_CAP_SPIRAM), 0, max, false};
  if (!c.buf) { strlcpy(err, "memoria insufficiente", errMax); return nullptr; }
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.timeout_ms = 20000;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.event_handler = evento;
  cfg.user_data = &c;
  cfg.buffer_size = 4096;
  cfg.buffer_size_tx = 1024;
  cfg.user_agent = "ESP-NOW-Home";   // GitHub vuole uno User-Agent
  bool turno = tlsPrendi(60000);   // una connessione HTTPS alla volta (tls_turno.h)
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  if (h && api) esp_http_client_set_header(h, "Accept", "application/vnd.github+json");
  esp_err_t e = h ? esp_http_client_perform(h) : ESP_FAIL;
  int stato = h ? esp_http_client_get_status_code(h) : 0;
  char perche[56] = "";
  if (e != ESP_OK) tlsErrore(h, e, perche, sizeof(perche));
  if (h) esp_http_client_cleanup(h);
  if (turno) tlsLascia();
  if (e != ESP_OK) snprintf(err, errMax, "GitHub non raggiungibile (%s)", perche);
  else if (stato != 200) snprintf(err, errMax, "GitHub ha risposto %d", stato);
  else if (c.troppo) strlcpy(err, "file troppo grande", errMax);
  else {
    c.buf[c.len] = 0;
    len = c.len;
    return c.buf;
  }
  free(c.buf);
  return nullptr;
}

// GET http://ip/enh.json di un dispositivo WiFi (rete di casa, senza TLS)
static bool chiediEnh(uint32_t ip, JsonDocument& d) {
  char url[48];
  snprintf(url, sizeof(url), "http://%s/enh.json", IPAddress(ip).toString().c_str());
  char b[640];
  Corpo c = {(uint8_t*)b, 0, sizeof(b) - 1, false};
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.timeout_ms = 4000;
  cfg.event_handler = evento;
  cfg.user_data = &c;
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  bool ok = h && esp_http_client_perform(h) == ESP_OK && esp_http_client_get_status_code(h) == 200 && !c.troppo;
  if (h) esp_http_client_cleanup(h);
  if (!ok) return false;
  b[c.len] = 0;
  return !deserializeJson(d, b);
}

// POST http://ip/api/ota con il .bin; true = accettato (il dispositivo poi si riavvia)
static bool mandaWifi(uint32_t ip, const char* hdr, const String& val, const uint8_t* img, size_t n, char* err, size_t errMax) {
  char url[48];
  snprintf(url, sizeof(url), "http://%s/api/ota", IPAddress(ip).toString().c_str());
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.method = HTTP_METHOD_POST;
  cfg.timeout_ms = 60000;
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  if (!h) { strlcpy(err, "memoria insufficiente", errMax); return false; }
  esp_http_client_set_header(h, "Content-Type", "application/octet-stream");
  if (hdr) esp_http_client_set_header(h, hdr, val.c_str());
  bool ok = false;
  if (esp_http_client_open(h, n) != ESP_OK) snprintf(err, errMax, "non raggiungibile");
  else {
    size_t fatto = 0;
    while (fatto < n) {
      int k = esp_http_client_write(h, (const char*)img + fatto, std::min<size_t>(4096, n - fatto));
      if (k <= 0) break;
      fatto += k;
    }
    if (fatto < n) snprintf(err, errMax, "invio interrotto");
    else {
      esp_http_client_fetch_headers(h);
      int stato = esp_http_client_get_status_code(h);
      char r[160] = "";
      int k = esp_http_client_read(h, r, sizeof(r) - 1);
      r[k > 0 ? k : 0] = 0;
      ok = stato == 200;
      if (!ok) snprintf(err, errMax, "rifiutato (%d): %s", stato, r);
    }
  }
  esp_http_client_close(h);
  esp_http_client_cleanup(h);
  return ok;
}

// ============================================================
// Controllo dell'ultima release
// ============================================================
static bool chiediEnh(uint32_t ip, JsonDocument& d);
// i dispositivi WiFi accesi dicono la loro versione in /enh.json: chi è più vecchio dell'ultima release va tra i
// rimasti (anche se era spento durante "Aggiorna tutto" o è stato aggiornato a mano), chi è alla versione ne esce
static void controllaWifi() {
  struct { uint16_t id; uint32_t ip; } da[MAX_PEERS];
  int n = 0;
  for (int i = 0; i < MAX_PEERS; i++)
    if (nodes[i].id && nodeOnWifi(i) && !(nodes[i].caps & (CAP_HA | CAP_TUYA)) && rt[i].online && rt[i].ip) da[n++] = {nodes[i].id, rt[i].ip};
  bool cambiato = false;
  for (int k = 0; k < n; k++) {
    JsonDocument e;
    if (!chiediEnh(da[k].ip, e)) continue;   // spento o firmware senza /enh.json: resta com'era
    const char* r = e["rilascio"] | "";
    if (!r[0]) continue;
    xSemaphoreTake(A.mtx, portMAX_DELAY);
    rimPer(A.ultima);
    bool era = rimHa(da[k].id);
    if (confronta(r, A.ultima) < 0) rimMetti(da[k].id); else rimTogli(da[k].id);
    if (era != rimHa(da[k].id)) cambiato = true;
    xSemaphoreGive(A.mtx);
  }
  if (cambiato) { xSemaphoreTake(A.mtx, portMAX_DELAY); rimSalva(); xSemaphoreGive(A.mtx); }
}

static void controlla() {
  char err[96] = "";
  size_t n = 0;
  uint8_t* b = scarica(urlProva[0] ? urlProva : GITHUB_API, MAX_API, n, err, sizeof(err), true);
  if (!b) {
    xSemaphoreTake(A.mtx, portMAX_DELAY);
    strlcpy(A.errore, err, sizeof(A.errore));
    A.controlli++;
    xSemaphoreGive(A.mtx);
    sporco();
    return;
  }
  JsonDocument filtro;
  filtro["tag_name"] = true;
  filtro["html_url"] = true;
  filtro["assets"][0]["name"] = true;
  filtro["assets"][0]["browser_download_url"] = true;
  filtro["assets"][0]["size"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, (const char*)b, n, DeserializationOption::Filter(filtro));
  free(b);
  xSemaphoreTake(A.mtx, portMAX_DELAY);
  if (e || !d["tag_name"].is<const char*>()) strlcpy(A.errore, "risposta di GitHub non leggibile", sizeof(A.errore));
  else {
    const char* tag = d["tag_name"];
    strlcpy(A.ultima, tag[0] == 'v' ? tag + 1 : tag, sizeof(A.ultima));
    strlcpy(A.pagina, d["html_url"] | "", sizeof(A.pagina));
    if (!A.attivo) {   // durante un aggiornamento l'elenco dei file resta quello del piano
      A.nAsset = 0;
      for (JsonObject a : d["assets"].as<JsonArray>()) {
        if (A.nAsset >= MAX_ASSET) break;
        Asset& x = A.asset[A.nAsset++];
        strlcpy(x.nome, a["name"] | "", sizeof(x.nome));
        strlcpy(x.url, a["browser_download_url"] | "", sizeof(x.url));
        x.size = a["size"] | 0;
      }
    }
    A.errore[0] = 0;
    A.controllato = time(nullptr);
  }
  A.controlli++;
  bool nuova = cePiuNuova();
  char ver[16];
  strlcpy(ver, A.ultima, sizeof(ver));
  xSemaphoreGive(A.mtx);
  sporco();
  Serial.printf("Aggiornamenti: ultima release %s (installata %s)\n", ver[0] ? ver : "?", ENH_VERSIONE);
  if (ver[0] && !A.attivo) controllaWifi();
  // la prima volta che si vede una versione nuova: un avviso (anche su Telegram, se è acceso)
  if (nuova && prefs.getString("avvisata", "") != ver) {
    prefs.putString("avvisata", ver);
    char t[96];
    snprintf(t, sizeof(t), "È disponibile ESP-NOW Home %s (installata %s)", ver, ENH_VERSIONE);
    storicoEvento(EV_AVVISO, -1, t);
  }
}

// ============================================================
// Piano
// ============================================================
// ambiente (= nome del .bin nella release) per un nodo radio; nullptr = nessun firmware nella release
static const char* ambienteNodo(const Node& n) {
  bool batt = n.caps & CAP_BATTERY;
  if (n.caps & CAP_ESP8266) {
    if (n.caps & ~(CAP_ESP8266 | CAP_BUTTON)) return nullptr;   // varianti che la release non ha
    return n.type == NODE_RELAY ? "nodo_esp01s" : n.type == NODE_SENSORS ? "nodo_esp01s_sensori" : nullptr;
  }
  switch (n.type) {
    case NODE_RELAY: return "nodo_rele";
    case NODE_MOTOR: return "nodo_motore";
    case NODE_THERMO: return "nodo_termostato";
    case NODE_SENSORS: return batt ? "nodo_sensori_batt" : "nodo_sensori";
    case NODE_PIR: return batt ? "nodo_pir_batt" : "nodo_pir";
    case NODE_CONTACT: return batt ? nullptr : "nodo_contatto";   // il reed a batteria è un progetto a sé (reed_batt)
    default: return nullptr;
  }
}

static String chiaveNodo(uint16_t id) { return "n" + String(id); }

static Passo& nuovoPasso(Tipo t, uint16_t id, const char* nome, const char* env) {
  Passo& p = A.passi[A.nPassi++];
  memset(&p, 0, sizeof(p));
  p.tipo = t;
  p.id = id;
  strlcpy(p.nome, nome, sizeof(p.nome));
  if (env) strlcpy(p.env, env, sizeof(p.env));
  return p;
}

static void salta(Passo& p, const char* perche) {
  p.stato = S_SALTATO;
  strlcpy(p.msg, perche, sizeof(p.msg));
}

bool aggiornaTutto(String& errore) {
  if (A.attivo) { errore = "Aggiornamento già in corso"; return false; }
  if (otaBusy()) { errore = "C'è già un aggiornamento in corso"; return false; }
  xSemaphoreTake(A.mtx, portMAX_DELAY);
  // ESP rete più vecchia della release = tutto; altrimenti solo i dispositivi rimasti indietro
  const bool tutto = cePiuNuova();
  if (!tutto && !rimContati()) { xSemaphoreGive(A.mtx); errore = "Non ci sono versioni nuove"; return false; }
  A.nPassi = 0;
  A.corrente = -1;
  const char* ver = A.ultima;
  // 1. nodi radio: prima quelli a rete, poi quelli a batteria
  for (int giro = 0; giro < 2; giro++) {
    for (int i = 0; i < MAX_PEERS; i++) {
      const Node& n = nodes[i];
      if (!n.id || nodeOnWifi(i) || nodeOnBattery(i) != (giro == 1)) continue;
      if (!tutto && !(rimHa(n.id) && rt[i].online)) continue;   // solo i rimasti che adesso si vedono
      const char* env = ambienteNodo(n);
      Passo& p = nuovoPasso(P_NODO, n.id, n.name, env);
      String bin = env ? String(env) + ".bin" : "";
      if (!env || !trovaAsset(bin.c_str())) salta(p, "la release non ha il suo firmware: aggiornalo a mano");
      else if (prefs.getString(chiaveNodo(n.id).c_str(), "") == ver) salta(p, "già aggiornato");
      else if (!rt[i].online && !nodeOnBattery(i)) { salta(p, "non raggiungibile"); p.rimanda = true; }
    }
  }
  // 2. dispositivi WiFi (non quelli di Home Assistant): il file si sceglie al momento da /enh.json
  for (int i = 0; i < MAX_PEERS; i++) {
    const Node& n = nodes[i];
    if (!n.id || !nodeOnWifi(i) || (n.caps & (CAP_HA | CAP_TUYA))) continue;
    if (!tutto && !(rimHa(n.id) && rt[i].online)) continue;
    Passo& p = nuovoPasso(P_WIFI, n.id, n.name, nullptr);
    if (!rt[i].online || !rt[i].ip) { salta(p, "non raggiungibile"); p.rimanda = true; }
  }
  // 3. radio, 4. pagina ed ESP rete (questi due solo se l'ESP rete è indietro)
  if (tutto || (rimHa(0) && radioAlive())) {
    Passo& r = nuovoPasso(P_RADIO, 0, "Radio", "radio");
    if (!trovaAsset("radio.bin")) salta(r, "la release non ha il suo firmware");
    else if (prefs.getString("radio", "") == ver) salta(r, "già aggiornata");
    else if (!radioAlive()) { salta(r, "non risponde"); r.rimanda = true; }
  }
  if (tutto) {
    Passo& pg = nuovoPasso(P_PAGINA, 0, "Pagina web", "rete-page-littlefs");
    Passo& rr = nuovoPasso(P_RETE, 0, "ESP rete", "rete");
    if (!trovaAsset("rete-page-littlefs.bin")) salta(pg, "la release non ha la pagina");
    if (!trovaAsset("rete.bin")) salta(rr, "la release non ha il suo firmware");
  }
  A.attivo = true;
  A.ferma = false;
  xSemaphoreGive(A.mtx);
  A.parti = true;
  sporco();
  if (tutto) notify(false, "Aggiornamento a ESP-NOW Home %s: parto (%d passi)", ver, A.nPassi);
  else notify(false, "Aggiorno a ESP-NOW Home %s i dispositivi rimasti indietro (%d)", ver, A.nPassi);
  return true;
}

void aggiornaFerma() {
  if (!A.attivo) return;
  A.ferma = true;
  sporco();
}

void aggiornaControlla(const char* url) {
  if (url && !strncmp(url, "http", 4)) strlcpy(urlProva, url, sizeof(urlProva));
  A.controlla = true;
}

void aggiornaDimentica(uint16_t id) {
  String k = id ? chiaveNodo(id) : String("radio");
  if (prefs.isKey(k.c_str())) prefs.remove(k.c_str());
  if (!A.mtx) return;
  // aggiornato a mano: non è più "rimasto indietro" (se è un dispositivo WiFi vecchio, il prossimo controllo lo rivede)
  xSemaphoreTake(A.mtx, portMAX_DELAY);
  int prima = nRim;
  rimTogli(id);
  if (nRim != prima) rimSalva();
  xSemaphoreGive(A.mtx);
  sporco();
}

// ============================================================
// Esecuzione (task "aggiorna")
// ============================================================
static void passoStato(Passo& p, uint8_t s, const char* fmt = nullptr, ...) {
  xSemaphoreTake(A.mtx, portMAX_DELAY);
  p.stato = s;
  if (fmt) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(p.msg, sizeof(p.msg), fmt, ap);
    va_end(ap);
  }
  xSemaphoreGive(A.mtx);
  sporco();
}

static uint8_t* scaricaBin(Passo& p, const char* env, size_t& n) {
  String nome = String(env) + ".bin";
  const Asset* a = trovaAsset(nome.c_str());
  if (!a) { passoStato(p, S_SALTATO, "la release non ha %s", nome.c_str()); return nullptr; }
  passoStato(p, S_CORSO, "scarico %s (%u KB)", nome.c_str(), (unsigned)(a->size / 1024));
  char err[96];
  uint8_t* b = scarica(a->url, std::max<size_t>(a->size, 1024) + 1024, n, err, sizeof(err));
  if (!b) passoStato(p, S_ERRORE, "download non riuscito: %s", err);
  else if (a->size && n != a->size) { free(b); b = nullptr; passoStato(p, S_ERRORE, "download incompleto"); }
  return b;
}

// radio e nodi: l'immagine va al task di loop() (ota.h) e si aspetta com'è finita
static bool consegna(Passo& p, OtaTarget t, uint8_t* img, size_t n) {
  C.t = t;
  C.id = p.id;
  C.buf = img;
  C.size = n;
  C.fatta = false;
  C.avviata = false;
  C.msg[0] = 0;
  C.pronta = true;
  passoStato(p, S_CORSO, t == OTA_RADIO ? "invio alla radio" : "invio via radio");
  uint32_t t0 = millis();
  while (!C.fatta) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (millis() - t0 > OTA_NODO_MAX_MS) { C.pronta = false; break; }   // loop() non l'ha ancora preso: si lascia
  }
  if (!C.fatta) { passoStato(p, S_ERRORE, "troppo tempo"); return false; }
  if (!C.ok) { passoStato(p, S_ERRORE, "%s", C.msg[0] ? C.msg : "non riuscito"); return false; }
  return true;
}

static void eseguiNodo(Passo& p, bool radio) {
  size_t n;
  uint8_t* img = scaricaBin(p, p.env, n);
  if (!img) return;
  if (!consegna(p, radio ? OTA_RADIO : OTA_NODE, img, n)) return;
  prefs.putString(radio ? "radio" : chiaveNodo(p.id).c_str(), A.ultima);
  passoStato(p, S_FATTO, "aggiornato");
}

static String hex(const uint8_t* k, size_t n) {
  String s;
  char b[3];
  for (size_t i = 0; i < n; i++) { snprintf(b, sizeof(b), "%02x", k[i]); s += b; }
  return s;
}

static void eseguiWifi(Passo& p) {
  int i = findById(p.id);
  if (i < 0) { passoStato(p, S_SALTATO, "rimosso"); return; }
  uint32_t ip = rt[i].ip;
  JsonDocument d;
  if (!ip || !chiediEnh(ip, d)) { passoStato(p, S_SALTATO, "non risponde (firmware vecchio? aggiornalo a mano)"); return; }
  const char* tipo = d["tipo"] | "";
  const char* chip = d["chip"] | "";
  if (!strcmp(d["rilascio"] | "", A.ultima)) { passoStato(p, S_SALTATO, "già aggiornato"); return; }
  // quale .bin e come si entra
  const char* envs[2] = {nullptr, nullptr};
  const char* hdr = nullptr;
  String val;
  if (!strcmp(tipo, "camera")) {
    // il chip lo dice il firmware nuovo; con quello vecchio si prova S3 e poi ESP32 (quello sbagliato è rifiutato)
    if (!strcmp(chip, "esp32s3")) envs[0] = "camera_s3";
    else if (!strcmp(chip, "esp32")) envs[0] = "camera";
    else { envs[0] = "camera_s3"; envs[1] = "camera"; }
    hdr = "X-Key"; val = hex(nodes[i].key, KEY_LEN);
  } else if (!strcmp(tipo, "citofono")) { envs[0] = "citofono"; hdr = "X-Key"; val = hex(nodes[i].key, KEY_LEN); }
  else if (!strcmp(tipo, "hmi")) { envs[0] = "hmi"; hdr = "X-Pin"; val = webPin(); }
  else if (!strcmp(tipo, "stampante")) envs[0] = "stampante";
  else { passoStato(p, S_SALTATO, "tipo sconosciuto: aggiornalo a mano"); return; }
  char err[128] = "";
  bool mandato = false;
  for (const char* env : envs) {
    if (!env) break;
    strlcpy(p.env, env, sizeof(p.env));
    size_t n;
    uint8_t* img = scaricaBin(p, env, n);
    if (!img) { if (p.stato == S_SALTATO && env == envs[0] && envs[1]) continue; return; }
    passoStato(p, S_CORSO, "invio a %s", IPAddress(ip).toString().c_str());
    nodeRiavvio(i, "aggiornamento");   // se va, si riavvia: non è un "offline" qualsiasi
    mandato = mandaWifi(ip, hdr, val, img, n, err, sizeof(err));
    free(img);
    if (mandato) break;
  }
  if (!mandato) { passoStato(p, S_ERRORE, "%s", err[0] ? err : "non riuscito"); return; }
  // si aspetta che torni con la versione nuova
  passoStato(p, S_CORSO, "riavvio...");
  uint32_t t0 = millis();
  while (millis() - t0 < WIFI_TORNA_MS) {
    vTaskDelay(pdMS_TO_TICKS(5000));
    JsonDocument e;
    if (chiediEnh(ip, e) && !strcmp(e["rilascio"] | "", A.ultima)) { passoStato(p, S_FATTO, "aggiornato"); return; }
  }
  passoStato(p, S_FATTO, "inviato: controlla che sia ripartito");
}

// pagina: l'immagine LittleFS sostituisce la partizione; automazioni e calendari caricati come file si rimettono
struct FileTenuto { char path[24]; uint8_t* dati; size_t len; };
static FileTenuto tenuti[8];
static int nTenuti = 0;
static void tieni(const char* path) {
  if (nTenuti >= 8) return;
  File f = LittleFS.open(path, "r");
  if (!f) return;
  FileTenuto& k = tenuti[nTenuti];
  k.len = f.size();
  k.dati = (uint8_t*)heap_caps_malloc(k.len + 1, MALLOC_CAP_SPIRAM);
  if (k.dati && f.read(k.dati, k.len) == k.len) { strlcpy(k.path, path, sizeof(k.path)); nTenuti++; }
  else free(k.dati);
  f.close();
}

static bool scriviImmagine(Passo& p, const uint8_t* img, size_t n, int dove) {
  if (!Update.begin(n, dove)) { passoStato(p, S_ERRORE, "rifiutato: %s", Update.errorString()); return false; }
  for (size_t off = 0; off < n; off += 4096) {
    size_t k = std::min<size_t>(4096, n - off);
    if (Update.write((uint8_t*)img + off, k) != k) { Update.abort(); passoStato(p, S_ERRORE, "errore di scrittura"); return false; }
  }
  if (!Update.end(true)) { passoStato(p, S_ERRORE, "verifica non riuscita: %s", Update.errorString()); return false; }
  return true;
}

static bool eseguiPagina(Passo& p) {
  size_t n;
  uint8_t* img = scaricaBin(p, p.env, n);
  if (!img) return false;
  passoStato(p, S_CORSO, "scrivo la pagina");
  nTenuti = 0;
  tieni(SCRIPT_PATH);
  tieni(REGOLE_PATH);
  calFileDaTenere(tieni);
  LittleFS.end();
  bool ok = scriviImmagine(p, img, n, U_SPIFFS);
  free(img);
  LittleFS.begin(true);
  for (int i = 0; i < nTenuti; i++) {
    File f = LittleFS.open(tenuti[i].path, "w");
    if (f) { f.write(tenuti[i].dati, tenuti[i].len); f.close(); }
    free(tenuti[i].dati);
  }
  nTenuti = 0;
  if (ok) passoStato(p, S_FATTO, "aggiornata");
  return ok;
}

// Riepilogo: evento nello storico ed elenco dei passi in NVS ("esito"), che si rilegge dopo il riavvio dell'ESP rete
// (che è l'ultimo passo: senza questo, al ritorno l'elenco sarebbe sparito)
static void riepilogo() {
  int fatti = 0, errori = 0;
  String e;
  // chi non si è aggiornato per un motivo passeggero resta tra i rimasti; chi è andato (o non si può fare) ne esce
  xSemaphoreTake(A.mtx, portMAX_DELAY);
  rimPer(A.ultima);
  for (int k = 0; k < A.nPassi; k++) {
    const Passo& q = A.passi[k];
    if (q.tipo != P_NODO && q.tipo != P_WIFI && q.tipo != P_RADIO) continue;
    uint16_t id = q.tipo == P_RADIO ? 0 : q.id;
    if (q.stato == S_ERRORE || q.stato == S_ATTESA || (q.stato == S_SALTATO && q.rimanda)) rimMetti(id);
    else rimTogli(id);
  }
  rimSalva();
  xSemaphoreGive(A.mtx);
  for (int k = 0; k < A.nPassi; k++) {
    const Passo& q = A.passi[k];
    if (q.stato == S_FATTO) fatti++;
    if (q.stato == S_ERRORE) errori++;
    e += String((int)q.stato) + "|" + q.nome + "|" + q.msg + "\n";
  }
  prefs.putString("esito", e);
  prefs.putString("esitover", A.ultima);
  char t[120];
  snprintf(t, sizeof(t), "Aggiornamento finito: %d aggiornati, %d non riusciti", fatti, errori);
  storicoEvento(errori ? EV_ERRORE : EV_AVVISO, -1, t);
}

// dopo il riavvio: l'elenco dell'ultimo aggiornamento torna visibile; l'ESP rete è andata se ha la versione nuova
static void rileggiEsito() {
  String e = prefs.getString("esito", "");
  String ver = prefs.getString("esitover", "");
  const bool ricava = !prefs.isKey("rimver") && ver == ENH_VERSIONE;   // primo avvio con i "rimasti"
  if (ricava) rimPer(ver.c_str());
  int a = 0;
  while (a < (int)e.length() && A.nPassi < MAX_PASSI) {
    int b = e.indexOf('\n', a);
    if (b < 0) break;
    String riga = e.substring(a, b);
    a = b + 1;
    int x = riga.indexOf('|'), y = riga.indexOf('|', x + 1);
    if (x < 0 || y < 0) continue;
    Passo& q = A.passi[A.nPassi++];
    memset(&q, 0, sizeof(q));
    q.tipo = P_NODO;
    q.stato = riga.substring(0, x).toInt();
    strlcpy(q.nome, riga.substring(x + 1, y).c_str(), sizeof(q.nome));
    strlcpy(q.msg, riga.substring(y + 1).c_str(), sizeof(q.msg));
    if (ricava && (q.stato == S_ERRORE || (q.stato == S_SALTATO && (!strcmp(q.msg, "non raggiungibile") ||
                                                                    !strcmp(q.msg, "non risponde") || !strcmp(q.msg, "fermato"))))) {
      if (!strcmp(q.nome, "Radio")) rimMetti(0);
      else for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id && !strcmp(nodes[i].name, q.nome)) { rimMetti(nodes[i].id); break; }
    }
    if (!strcmp(q.nome, "ESP rete") && q.stato == S_FATTO) {
      // non riuscita solo se gira una versione più vecchia: dopo un aggiornamento a mano può essere più nuova
      if (confronta(ver.c_str(), ENH_VERSIONE) <= 0) strlcpy(q.msg, "aggiornata", sizeof(q.msg));
      else { q.stato = S_ERRORE; strlcpy(q.msg, "è ripartita con la versione di prima", sizeof(q.msg)); }
    }
  }
  if (ricava) rimSalva();
}

static void eseguiRete(Passo& p) {
  size_t n;
  uint8_t* img = scaricaBin(p, p.env, n);
  if (!img) return;
  if (n < 14 || img[0] != 0xE9 || (img[12] | img[13] << 8) != CONFIG_IDF_FIRMWARE_CHIP_ID) {
    free(img);
    passoStato(p, S_ERRORE, "il file non è per l'ESP rete");
    return;
  }
  passoStato(p, S_CORSO, "scrivo il firmware");
  bool ok = scriviImmagine(p, img, n, U_FLASH);
  free(img);
  if (!ok) return;
  passoStato(p, S_FATTO, "aggiornata: riavvio");
  riepilogo();
  char t[96];
  snprintf(t, sizeof(t), "aggiornamento a ESP-NOW Home %s", A.ultima);
  storicoMotivoRiavvio(t);
  vTaskDelay(pdMS_TO_TICKS(2500));   // il riepilogo arriva alla pagina
  riavvia();
}

static void esegui() {
  for (int k = 0; k < A.nPassi; k++) {
    Passo& p = A.passi[k];
    A.corrente = k;
    if (p.stato != S_ATTESA) continue;
    if (A.ferma) { p.rimanda = true; passoStato(p, S_SALTATO, "fermato"); continue; }
    switch (p.tipo) {
      case P_NODO: eseguiNodo(p, false); break;
      case P_RADIO: eseguiNodo(p, true); break;
      case P_WIFI: eseguiWifi(p); break;
      case P_PAGINA: eseguiPagina(p); break;
      case P_RETE: {
        // l'ESP rete solo se la pagina è andata (o non c'era): firmware e pagina vanno insieme
        bool pagOk = true;
        for (int j = 0; j < A.nPassi; j++) if (A.passi[j].tipo == P_PAGINA && A.passi[j].stato == S_ERRORE) pagOk = false;
        if (!pagOk) passoStato(p, S_SALTATO, "la pagina non si è aggiornata: riprova");
        else eseguiRete(p);
        break;
      }
    }
  }
  A.corrente = -1;
  A.attivo = false;
  sporco();
  riepilogo();
}

static void task(void*) {
  uint32_t prossimo = millis() + PRIMO_MS;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (A.parti) { A.parti = false; esegui(); continue; }
    bool pronto = WiFi.status() == WL_CONNECTED && time(nullptr) > 1700000000;
    if (!pronto) continue;
    if (A.controlla || (int32_t)(millis() - prossimo) >= 0) {
      A.controlla = false;
      controlla();
      prossimo = millis() + (A.errore[0] ? RIPROVA_MS : CONTROLLO_MS);
    }
  }
}

// ============================================================
void aggiornaBegin() {
  A.mtx = xSemaphoreCreateMutex();
  A.asset = (Asset*)heap_caps_calloc(MAX_ASSET, sizeof(Asset), MALLOC_CAP_SPIRAM);
  A.passi = (Passo*)heap_caps_calloc(MAX_PASSI, sizeof(Passo), MALLOC_CAP_SPIRAM);
  A.corrente = -1;
  prefs.begin("agg", false);
  if (!A.asset || !A.passi) return;
  rimCarica();
  rileggiEsito();
  xTaskCreatePinnedToCore(task, "aggiorna", 8192, nullptr, 1, nullptr, 0);
}

// task di loop(): le immagini per radio e nodi (ota.h si usa da qui) e l'evento per pagina e pannelli
void aggiornaPoll() {
  if (C.pronta && !C.avviata && !otaBusy()) {
    C.pronta = false;
    int idx = C.t == OTA_NODE ? findById(C.id) : -1;
    FwIdScanner sc;
    sc.reset();
    sc.feed(C.buf, C.size);
    char err[96];
    if (C.t == OTA_NODE && idx < 0) { free(C.buf); strlcpy(C.msg, "rimosso", sizeof(C.msg)); C.ok = false; C.fatta = true; }
    else if (!otaCheckId(sc, C.t, idx, err, sizeof(err))) { free(C.buf); strlcpy(C.msg, err, sizeof(C.msg)); C.ok = false; C.fatta = true; }
    else {
      otaRecvBegin(C.t, idx, C.size);
      otaStart(C.t, idx, C.buf, C.size);   // l'immagine ora è di ota.cpp
      C.avviata = true;
    }
  } else if (C.avviata && !otaBusy()) {
    C.avviata = false;
    C.ok = otaRiuscito();
    if (!C.ok) strlcpy(C.msg, "invio non riuscito (vedi il messaggio dell'aggiornamento)", sizeof(C.msg));
    C.fatta = true;
  }
  // un rimasto che si accende (o si spegne) cambia l'avviso della pagina e dei pannelli
  static uint32_t visto = 0, firmaVisti = 0;
  if (A.mtx && millis() - visto > 2000) {
    visto = millis();
    uint32_t f = 0;
    xSemaphoreTake(A.mtx, portMAX_DELAY);
    if (A.ultima[0] && !strcmp(rimVer, A.ultima))
      for (int k = 0; k < nRim; k++) if (rimVisibile(rim[k])) f = f * 31 + rim[k] + 1;
    xSemaphoreGive(A.mtx);
    if (f != firmaVisti) { firmaVisti = f; sporco(); }
  }
  static uint32_t ultimo = 0;
  if (A.dirty && millis() - ultimo > 700) {
    ultimo = millis();
    A.dirty = false;
    uiAggiorna();
  }
}

void aggiornaJson(JsonObject o) {
  if (!A.mtx) return;
  xSemaphoreTake(A.mtx, portMAX_DELAY);
  o["versione"] = ENH_VERSIONE;
  if (A.ultima[0]) o["ultima"] = (const char*)A.ultima;
  if (A.pagina[0]) o["pagina"] = (const char*)A.pagina;
  if (A.controllato) o["controllato"] = (uint32_t)A.controllato;
  o["controlli"] = A.controlli;
  if (A.errore[0]) o["errore"] = (const char*)A.errore;
  o["nuova"] = cePiuNuova();
  o["attivo"] = A.attivo;
  // ESP rete alla versione ma qualcuno rimasto indietro: "Aggiorna tutto" aggiorna solo loro
  if (rimContati()) {
    JsonArray r = o["rimasti"].to<JsonArray>();
    for (int k = 0; k < nRim; k++) {
      if (!rimVisibile(rim[k])) continue;
      if (!rim[k]) { r.add("Radio"); continue; }
      r.add((const char*)nodes[findById(rim[k])].name);
    }
  }
  if (A.nPassi && A.passi) {
    o["corrente"] = A.corrente;
    JsonArray a = o["passi"].to<JsonArray>();
    for (int k = 0; k < A.nPassi; k++) {
      JsonObject p = a.add<JsonObject>();
      p["nome"] = (const char*)A.passi[k].nome;
      p["stato"] = STATO_NOME[A.passi[k].stato];
      if (A.passi[k].msg[0]) p["msg"] = (const char*)A.passi[k].msg;
    }
  }
  xSemaphoreGive(A.mtx);
}
