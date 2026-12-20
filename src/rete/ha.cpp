#include "ha.h"
#include "core.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_random.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <math.h>

#define HA_MAX_ENT     48          // entità scelte (in tutto)
#define HA_ENT_LEN     80
#define HA_VOCI_MAX    2000        // entità dell'elenco per la pagina (solo quelle che si possono usare)
#define HA_RX_MAX      (3u << 20)  // messaggio più grande accettato (get_states di una casa grande: ~1 MB)
#define HA_CODA        16
#define HA_RISPOSTA_MS 10000       // call_service senza risposta: il comando "non risponde"
#define HA_ELENCO_MS   30000
#define HA_PING_MS     30000
#define HA_SILENZIO_MS 75000       // niente da Home Assistant (nemmeno il pong): si ricollega
#define HA_RIPROVA_MS  10000
#define HA_TOKEN_MS    60000       // token rifiutato: si riprova più tardi (o subito se lo si cambia)
#define HA_VIVO_MS     60000       // ogni minuto i dispositivi disponibili risultano vivi (offline dopo ~3 min)

// ============================================================
// Entità scelte (di loop; salvate in NVS)
// ============================================================
struct __attribute__((packed)) EntSalvata {
  uint16_t node;          // id nel registro
  uint8_t  tipo;          // NodeType
  uint8_t  kind;          // MeasKind (nodo "sensori"), 0 per gli altri
  char     unita[12];     // unità quando è stata aggiunta (poi quella che arriva con lo stato)
  char     e[HA_ENT_LEN]; // entity_id
};
struct EntRt {
  bool  visto;            // stato ricevuto da questo collegamento
  bool  disp;             // disponibile (non "unavailable" / "unknown")
  bool  on;               // relè, PIR, contatto
  bool  valido;           // sensore: valore numerico
  float v;
  char  unita[12];
  char  dc[20];           // device_class ("problem", "door"...), "" = non data
};
static EntSalvata ent[HA_MAX_ENT];
static EntRt entRt[HA_MAX_ENT];
static int nEnt = 0;

// ============================================================
// Impostazioni e stato condiviso con il task
// ============================================================
static Preferences prefs;
static bool attivo = false;
static String host = "homeassistant.local";
static uint16_t porta = 8123;
static String token;

enum Stato : uint8_t { S_SPENTO, S_COLLEGO, S_COLLEGATO, S_ERRORE };
static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static QueueHandle_t qOut, qIn;
static volatile uint32_t gen = 1;        // cambia con le impostazioni: il task ricomincia
static volatile uint32_t iscrVer = 1;    // cambia con le entità scelte: il task si iscrive di nuovo
static String iscrizione;                // JSON ["light.x", ...] per il task (con mtx)
static Stato stato = S_SPENTO;           // scritti dal task (con mtx)
static char errore[96] = "";
static char versione[24] = "";
static volatile bool cambiato = false;   // stato nuovo per la pagina
static volatile bool collegato = false;

// elenco delle entità per la pagina (scritto dal task, letto da loop, con mtx)
struct Voce { char e[HA_ENT_LEN]; char n[48]; char s[24]; char u[12]; uint8_t tipo, kind; };
static Voce* voci = nullptr;
static int nVoci = 0;
static int32_t elencoClient = -1;        // client della pagina che l'ha chiesto (-1 = nessuno)

// da loop al task
enum OutTipo : uint8_t { O_SERVIZIO, O_ELENCO };
struct Uscita { uint8_t tipo; uint16_t node, tag; char dominio[24]; char servizio[16]; char e[HA_ENT_LEN]; };
// dal task a loop
enum InTipo : uint8_t { I_STATO, I_RISULTATO, I_COLLEGATO, I_SCOLLEGATO, I_ELENCO };
struct Entrata { uint8_t tipo; bool ok, scaduto, conUnita; uint16_t node, tag; char e[HA_ENT_LEN]; char s[48]; char u[12]; bool conDc; char dc[20]; };

// risposte che non passano da Home Assistant (CMD_GET, rimozione, comandi non previsti): date in haPoll, fuori da sendCmd
struct RispLocale { uint16_t node, tag; uint8_t ack; };
static RispLocale rispLocali[8];
static int nRispLocali = 0;

static void setStato(Stato s, const char* e = "") {
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (stato != s || strcmp(errore, e)) { stato = s; strlcpy(errore, e, sizeof(errore)); cambiato = true; }
  xSemaphoreGive(mtx);
}

static void mandaInLoop(Entrata* in) {
  if (xQueueSend(qIn, &in, pdMS_TO_TICKS(500)) != pdTRUE) free(in);
}
static Entrata* nuovaEntrata(uint8_t tipo) {
  Entrata* in = (Entrata*)ps_calloc(1, sizeof(Entrata));
  if (in) in->tipo = tipo;
  return in;
}

// ============================================================
// Che cosa diventa un'entità
// ============================================================
static void dominioDi(const char* e, char* d, size_t n) {
  const char* p = strchr(e, '.');
  size_t l = p ? min((size_t)(p - e), n - 1) : 0;
  memcpy(d, e, l);
  d[l] = 0;
}

static bool uguale(const char* a, const char* b) { return a && b && !strcmp(a, b); }

// tipo di dispositivo (0 = non si usa) e, per i sensori, la misura
static uint8_t classifica(const char* e, const char* dc, const char* u, uint8_t* kind) {
  char d[24];
  dominioDi(e, d, sizeof(d));
  *kind = 0;
  if (uguale(d, "switch") || uguale(d, "light") || uguale(d, "input_boolean") || uguale(d, "fan")) return NODE_RELAY;
  if (uguale(d, "binary_sensor")) {
    if (uguale(dc, "motion") || uguale(dc, "occupancy") || uguale(dc, "presence") || uguale(dc, "moving") ||
        uguale(dc, "vibration")) return NODE_PIR;
    return NODE_CONTACT;
  }
  if (!uguale(d, "sensor")) return 0;
  if (uguale(dc, "temperature") || uguale(u, "°C") || uguale(u, "°F")) *kind = M_TEMP;
  else if (uguale(dc, "humidity")) *kind = M_HUM;
  else if (uguale(dc, "pressure") || uguale(dc, "atmospheric_pressure") || uguale(u, "hPa") || uguale(u, "mbar") ||
           uguale(u, "kPa") || uguale(u, "inHg") || uguale(u, "mmHg")) *kind = M_PRESS;
  else if (uguale(dc, "illuminance") || uguale(u, "lx")) *kind = M_LUX;
  else if (uguale(dc, "carbon_dioxide")) *kind = M_CO2;
  else if (uguale(u, "W") || uguale(u, "kW")) *kind = M_POWER;
  else if (uguale(u, "Wh") || uguale(u, "kWh") || uguale(u, "MWh")) *kind = M_ENERGY;
  else if (uguale(u, "A") || uguale(u, "mA")) *kind = M_CURRENT;
  else if (uguale(u, "V") || uguale(u, "mV")) *kind = M_VOLTAGE;
  return *kind ? NODE_SENSORS : 0;
}

// valore di Home Assistant -> unità di MeasKind (protocol.h)
static int32_t misura(uint8_t kind, const char* u, float v) {
  switch (kind) {
    case M_TEMP: case M_TEMP2:
      if (uguale(u, "°F")) v = (v - 32) * 5 / 9;
      return lroundf(v * 100);
    case M_HUM: return lroundf(v * 100);
    case M_PRESS:
      if (uguale(u, "kPa")) return lroundf(v * 1000);
      if (uguale(u, "Pa")) return lroundf(v);
      if (uguale(u, "inHg")) return lroundf(v * 3386.39f);
      if (uguale(u, "mmHg")) return lroundf(v * 133.322f);
      return lroundf(v * 100);   // hPa, mbar
    case M_LUX: return lroundf(v * 10);
    case M_POWER: return lroundf(v * (uguale(u, "kW") ? 10000 : 10));
    case M_ENERGY: return lroundf(v * (uguale(u, "MWh") ? 1e6f : uguale(u, "Wh") ? 1 : 1000));
    case M_CURRENT: return lroundf(v * (uguale(u, "mA") ? 1 : 1000));
    case M_VOLTAGE: return lroundf(uguale(u, "mV") ? v / 100 : v * 10);
    default: return lroundf(v);
  }
}

static const char* nomeTipo(uint8_t t) {
  return t == NODE_RELAY ? "rele" : t == NODE_PIR ? "pir" : t == NODE_CONTACT ? "contatto" : "sensori";
}

// ============================================================
// WebSocket (task)
// ============================================================
static int sock = -1;
static uint8_t* rxBuf = nullptr;
static size_t rxCap = 0, rxLen = 0;
static uint32_t prossimoId = 1;

static void chiudiSock() {
  if (sock >= 0) ::close(sock);
  sock = -1;
}

// Manda un frame WebSocket a Home Assistant: intestazione con lunghezza a 7, 16 o 64 bit e maschera casuale
// (obbligatoria per un client), poi i dati mascherati a pezzi di 256 byte.
static bool inviaFrame(uint8_t op, const char* dati, size_t len) {
  if (sock < 0) return false;
  uint8_t h[14];
  size_t hl = 0;
  h[hl++] = 0x80 | op;
  if (len < 126) h[hl++] = 0x80 | len;
  else if (len < 65536) { h[hl++] = 0x80 | 126; h[hl++] = len >> 8; h[hl++] = len & 0xFF; }
  else { h[hl++] = 0x80 | 127; for (int k = 7; k >= 0; k--) h[hl++] = k < 4 ? (len >> (8 * k)) & 0xFF : 0; }
  uint8_t m[4];
  esp_fill_random(m, 4);
  memcpy(h + hl, m, 4);
  hl += 4;
  if (::send(sock, h, hl, 0) != (int)hl) return false;
  uint8_t b[256];
  for (size_t off = 0; off < len;) {
    size_t n = min(len - off, sizeof(b));
    for (size_t k = 0; k < n; k++) b[k] = dati[off + k] ^ m[(off + k) & 3];
    size_t inv = 0;
    while (inv < n) {
      int r = ::send(sock, b + inv, n - inv, 0);
      if (r <= 0) return false;
      inv += r;
    }
    off += n;
  }
  return true;
}

static bool inviaJson(JsonDocument& d) {
  String s;
  serializeJson(d, s);
  return inviaFrame(0x1, s.c_str(), s.length());
}

// legge esattamente n byte (recv con attesa di 100 ms per volta) entro ms; false = errore o tempo scaduto
static bool leggi(uint8_t* b, size_t n, uint32_t ms) {
  uint32_t t0 = millis();
  size_t off = 0;
  while (off < n) {
    int r = ::recv(sock, b + off, n - off, 0);
    if (r > 0) { off += r; continue; }
    if (r == 0) return false;
    if (errno != EAGAIN && errno != EWOULDBLOCK) return false;
    if (millis() - t0 > ms) return false;
  }
  return true;
}

static bool spazio(size_t n) {
  if (n <= rxCap) return true;
  if (n > HA_RX_MAX) return false;
  size_t c = max(n + 1, rxCap * 2);
  if (c > HA_RX_MAX + 1) c = HA_RX_MAX + 1;
  uint8_t* nb = (uint8_t*)heap_caps_realloc(rxBuf, c, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!nb) return false;
  rxBuf = nb;
  rxCap = c;
  return true;
}

// 1 = messaggio di testo completo in rxBuf[0..rxLen), 0 = niente (100 ms), -1 = collegamento da chiudere
static int leggiMessaggio(const char** perche) {
  rxLen = 0;
  for (;;) {
    uint8_t h[2];
    int r = ::recv(sock, h, 1, 0);
    if (r == 0) { *perche = "chiuso da Home Assistant"; return -1; }
    if (r < 0) {
      if ((errno == EAGAIN || errno == EWOULDBLOCK) && !rxLen) return 0;
      if (errno == EAGAIN || errno == EWOULDBLOCK) continue;   // frammento a metà: si aspetta il resto
      *perche = "errore di ricezione";
      return -1;
    }
    if (!leggi(h + 1, 1, 15000)) { *perche = "errore di ricezione"; return -1; }
    uint8_t op = h[0] & 0x0F;
    bool fin = h[0] & 0x80;
    uint64_t len = h[1] & 0x7F;
    uint8_t ext[8];
    if (len == 126) { if (!leggi(ext, 2, 15000)) { *perche = "errore di ricezione"; return -1; } len = ext[0] << 8 | ext[1]; }
    else if (len == 127) {
      if (!leggi(ext, 8, 15000)) { *perche = "errore di ricezione"; return -1; }
      len = 0;
      for (int k = 0; k < 8; k++) len = len << 8 | ext[k];
    }
    if (h[1] & 0x80) { *perche = "frame non valido"; return -1; }   // il server non maschera
    if (op >= 0x8) {   // controllo: al massimo 125 byte
      uint8_t c[125];
      if (len > sizeof(c) || !leggi(c, len, 5000)) { *perche = "frame non valido"; return -1; }
      if (op == 0x8) { *perche = "chiuso da Home Assistant"; return -1; }
      if (op == 0x9) inviaFrame(0xA, (const char*)c, len);
      continue;
    }
    if (!spazio(rxLen + len + 1)) { *perche = "messaggio troppo grande"; return -1; }
    if (!leggi(rxBuf + rxLen, len, 30000)) { *perche = "errore di ricezione"; return -1; }
    rxLen += len;
    if (fin) { rxBuf[rxLen] = 0; return op == 0x2 ? 0 : 1; }
  }
}

// Collegamento TCP a Home Assistant (IP, nome .local con mDNS o DNS) con 5 s di timeout, poi upgrade a WebSocket
// su /api/websocket. Dopo il connect il socket torna bloccante con ricezione a 100 ms. *perche = motivo dell'errore.
static bool collegaSocket(const String& h, uint16_t p, const char** perche) {
  IPAddress ip;
  if (!ip.fromString(h)) {
    if (h.endsWith(".local")) ip = MDNS.queryHost(h.substring(0, h.length() - 6).c_str(), 3000);
    else if (!WiFi.hostByName(h.c_str(), ip)) ip = IPAddress();
  }
  if (!(uint32_t)ip) { *perche = "indirizzo di Home Assistant non trovato"; return false; }
  sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sock < 0) { *perche = "memoria esaurita"; return false; }
  struct sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(p);
  a.sin_addr.s_addr = (uint32_t)ip;
  ::fcntl(sock, F_SETFL, ::fcntl(sock, F_GETFL, 0) | O_NONBLOCK);
  int r = ::connect(sock, (struct sockaddr*)&a, sizeof(a));
  if (r < 0 && errno != EINPROGRESS) { chiudiSock(); *perche = "Home Assistant non raggiungibile"; return false; }
  fd_set wr;
  FD_ZERO(&wr);
  FD_SET(sock, &wr);
  struct timeval tv = {5, 0};
  int err = 0;
  socklen_t l = sizeof(err);
  if (::select(sock + 1, nullptr, &wr, nullptr, &tv) <= 0 || ::getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &l) || err) {
    chiudiSock();
    *perche = "Home Assistant non raggiungibile";
    return false;
  }
  ::fcntl(sock, F_SETFL, ::fcntl(sock, F_GETFL, 0) & ~O_NONBLOCK);
  struct timeval rt = {0, 100000}, st = {5, 0};
  ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &rt, sizeof(rt));
  ::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &st, sizeof(st));
  int uno = 1;
  ::setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &uno, sizeof(uno));

  static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  uint8_t k[18] = {};
  esp_fill_random(k, 16);
  char chiave[25];
  for (int i = 0, o = 0; i < 18; i += 3) {
    uint32_t v = k[i] << 16 | k[i + 1] << 8 | k[i + 2];
    chiave[o++] = B64[(v >> 18) & 63];
    chiave[o++] = B64[(v >> 12) & 63];
    chiave[o++] = i + 1 < 16 ? B64[(v >> 6) & 63] : '=';
    chiave[o++] = i + 2 < 16 ? B64[v & 63] : '=';
  }
  chiave[24] = 0;
  String req = "GET /api/websocket HTTP/1.1\r\nHost: " + h + ":" + String(p) +
               "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + chiave +
               "\r\nSec-WebSocket-Version: 13\r\n\r\n";
  if (::send(sock, req.c_str(), req.length(), 0) != (int)req.length()) { chiudiSock(); *perche = "Home Assistant non raggiungibile"; return false; }
  String risp;
  uint32_t t0 = millis();
  while (risp.indexOf("\r\n\r\n") < 0) {
    char c;
    int n = ::recv(sock, &c, 1, 0);
    if (n == 1) { risp += c; if (risp.length() > 2048) break; continue; }
    if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK) || millis() - t0 > 5000) break;
  }
  if (!risp.startsWith("HTTP/1.1 101")) {
    chiudiSock();
    *perche = risp.length() ? "Home Assistant ha rifiutato il collegamento (indirizzo o porta giusti?)" : "nessuna risposta da Home Assistant";
    return false;
  }
  return true;
}

// ------------------------------------------------------------
struct PsAlloc : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsAlloc psAlloc;

struct Attesa { uint32_t id, da; uint16_t node, tag; };
static Attesa attese[16];
static int nAttese = 0;
static uint32_t subId = 0, elencoId = 0, elencoDa = 0;

static void rispostaComando(const Attesa& a, bool ok, bool scaduto, const char* msg) {
  Entrata* in = nuovaEntrata(I_RISULTATO);
  if (!in) return;
  in->ok = ok;
  in->scaduto = scaduto;
  in->node = a.node;
  in->tag = a.tag;
  strlcpy(in->s, msg ? msg : "", sizeof(in->s));
  mandaInLoop(in);
}

static void elencoFallito(const char* msg) {
  elencoId = 0;
  Entrata* in = nuovaEntrata(I_ELENCO);
  if (!in) return;
  in->ok = false;
  strlcpy(in->s, msg, sizeof(in->s));
  mandaInLoop(in);
}

static void statoEntita(const char* e, const char* s, const char* u, const char* dc = nullptr) {
  Entrata* in = nuovaEntrata(I_STATO);
  if (!in) return;
  strlcpy(in->e, e, sizeof(in->e));
  strlcpy(in->s, s, sizeof(in->s));
  in->conUnita = u != nullptr;
  if (u) strlcpy(in->u, u, sizeof(in->u));
  in->conDc = dc != nullptr;
  if (dc) strlcpy(in->dc, dc, sizeof(in->dc));
  mandaInLoop(in);
}

// risposta a get_states: si tengono solo le entità che si possono usare
static void leggiElenco() {
  JsonDocument filtro;
  filtro["success"] = true;
  filtro["error"]["message"] = true;
  JsonObject r = filtro["result"].add<JsonObject>();
  r["entity_id"] = true;
  r["state"] = true;
  r["attributes"]["friendly_name"] = true;
  r["attributes"]["unit_of_measurement"] = true;
  r["attributes"]["device_class"] = true;
  JsonDocument d(&psAlloc);
  elencoId = 0;
  if (deserializeJson(d, (const char*)rxBuf, rxLen, DeserializationOption::Filter(filtro))) { elencoFallito("risposta non valida"); return; }
  if (!(d["success"] | false)) { elencoFallito(d["error"]["message"] | "rifiutato"); return; }
  if (!voci) voci = (Voce*)ps_malloc(sizeof(Voce) * HA_VOCI_MAX);
  if (!voci) { elencoFallito("memoria esaurita"); return; }
  xSemaphoreTake(mtx, portMAX_DELAY);
  nVoci = 0;
  for (JsonObject o : d["result"].as<JsonArray>()) {
    if (nVoci >= HA_VOCI_MAX) break;
    const char* e = o["entity_id"] | "";
    if (strlen(e) >= HA_ENT_LEN) continue;
    JsonObject a = o["attributes"];
    const char* u = a["unit_of_measurement"] | (const char*)nullptr;
    uint8_t kind;
    uint8_t t = classifica(e, a["device_class"] | (const char*)nullptr, u, &kind);
    if (!t) continue;
    Voce& v = voci[nVoci++];
    strlcpy(v.e, e, sizeof(v.e));
    strlcpy(v.n, a["friendly_name"] | e, sizeof(v.n));
    strlcpy(v.s, o["state"] | "", sizeof(v.s));
    strlcpy(v.u, u ? u : "", sizeof(v.u));
    v.tipo = t;
    v.kind = kind;
  }
  xSemaphoreGive(mtx);
  Entrata* in = nuovaEntrata(I_ELENCO);
  if (in) { in->ok = true; mandaInLoop(in); }
}

static void leggiEvento(JsonObject ev) {
  for (JsonPair p : ev["a"].as<JsonObject>()) {   // stato completo (all'iscrizione)
    JsonObject v = p.value();
    statoEntita(p.key().c_str(), v["s"] | "unknown", v["a"]["unit_of_measurement"] | (const char*)nullptr,
                v["a"]["device_class"] | "");
  }
  for (JsonPair p : ev["c"].as<JsonObject>()) {   // cambi
    JsonObject piu = p.value()["+"];
    const char* s = piu["s"] | (const char*)nullptr;
    const char* u = piu["a"]["unit_of_measurement"] | (const char*)nullptr;
    if (s || u) statoEntita(p.key().c_str(), s ? s : "", u);
  }
  for (JsonVariant v : ev["r"].as<JsonArray>()) statoEntita(v | "", "unavailable", nullptr);   // tolte
}

// un messaggio da Home Assistant. false = collegamento da chiudere (perche)
static bool elabora(const String& tok, bool* autenticato, const char** perche) {
  if (elencoId) {   // la risposta a get_states è grande: si legge con il filtro
    unsigned id = 0;
    if (sscanf((const char*)rxBuf, "{\"id\":%u,", &id) == 1 && id == elencoId) { leggiElenco(); return true; }
  }
  JsonDocument d(&psAlloc);
  if (deserializeJson(d, (const char*)rxBuf, rxLen)) return true;
  const char* tipo = d["type"] | "";
  if (!strcmp(tipo, "auth_required")) {
    JsonDocument a;
    a["type"] = "auth";
    a["access_token"] = tok;
    if (!inviaJson(a)) { *perche = "invio non riuscito"; return false; }
  } else if (!strcmp(tipo, "auth_ok")) {
    *autenticato = true;
    xSemaphoreTake(mtx, portMAX_DELAY);
    strlcpy(versione, d["ha_version"] | "", sizeof(versione));
    xSemaphoreGive(mtx);
  } else if (!strcmp(tipo, "auth_invalid")) {
    *perche = "token rifiutato da Home Assistant";
    return false;
  } else if (!strcmp(tipo, "event")) {
    if ((d["id"] | 0u) == subId) leggiEvento(d["event"]);
  } else if (!strcmp(tipo, "result")) {
    uint32_t id = d["id"] | 0u;
    bool ok = d["success"] | false;
    if (id == subId && !ok) {
      static char e[96];
      snprintf(e, sizeof(e), "iscrizione rifiutata: %s", d["error"]["message"] | "?");
      setStato(S_ERRORE, e);
    }
    if (id == elencoId) elencoFallito(d["error"]["message"] | "rifiutato");
    for (int k = 0; k < nAttese; k++) {
      if (attese[k].id != id) continue;
      rispostaComando(attese[k], ok, false, ok ? "" : (d["error"]["message"] | "comando rifiutato"));
      attese[k] = attese[--nAttese];
      break;
    }
  }
  return true;
}

static void iscriviti() {
  if (subId) {
    JsonDocument u;
    u["id"] = prossimoId++;
    u["type"] = "unsubscribe_events";
    u["subscription"] = subId;
    inviaJson(u);
    subId = 0;
  }
  xSemaphoreTake(mtx, portMAX_DELAY);
  String lista = iscrizione;
  xSemaphoreGive(mtx);
  if (lista == "[]" || !lista.length()) return;
  String m = "{\"id\":" + String(prossimoId) + ",\"type\":\"subscribe_entities\",\"entity_ids\":" + lista + "}";
  subId = prossimoId++;
  inviaFrame(0x1, m.c_str(), m.length());
}

// Manda a Home Assistant le richieste arrivate dal loop: elenco delle entità (get_states, una alla volta) e comandi
// (call_service, ricordati in attese[] per abbinare la risposta). Non collegato o troppe attese: comando fallito.
static void svuotaUscite(bool collegatoOra) {
  Uscita* u;
  while (xQueueReceive(qOut, &u, 0) == pdTRUE) {
    if (u->tipo == O_ELENCO) {
      if (!collegatoOra) elencoFallito("Home Assistant non collegato");
      else if (!elencoId) {
        JsonDocument d;
        d["id"] = prossimoId;
        d["type"] = "get_states";
        if (inviaJson(d)) { elencoId = prossimoId; elencoDa = millis(); }
        prossimoId++;
      }
    } else {
      Attesa a = {prossimoId, millis(), u->node, u->tag};
      if (!collegatoOra || nAttese >= (int)(sizeof(attese) / sizeof(*attese))) {
        rispostaComando(a, false, true, "");
      } else {
        JsonDocument d;
        d["id"] = prossimoId++;
        d["type"] = "call_service";
        d["domain"] = u->dominio;
        d["service"] = u->servizio;
        d["target"]["entity_id"] = u->e;
        if (inviaJson(d)) attese[nAttese++] = a;
        else rispostaComando(a, false, true, "");
      }
    }
    free(u);
  }
}

// Un collegamento completo a Home Assistant: socket, accesso con il token, iscrizione alle entità, poi messaggi,
// comandi, ping e controlli di silenzio finché qualcosa non lo chiude. All'uscita i comandi in attesa falliscono;
// con il token rifiutato si aspetta HA_TOKEN_MS prima di riprovare.
static void sessione(const String& h, uint16_t p, const String& tok, uint32_t g) {
  const char* perche = "";
  setStato(S_COLLEGO);
  if (!collegaSocket(h, p, &perche)) { setStato(S_ERRORE, perche); return; }
  Serial.printf("Home Assistant: collegato a %s:%u\n", h.c_str(), p);
  bool autenticato = false, avvisato = false;
  uint32_t ver = 0, ultimoRx = millis(), ultimoPing = millis(), t0 = millis();
  prossimoId = 1;
  subId = elencoId = 0;
  nAttese = 0;
  for (;;) {
    if (g != gen || !attivo || WiFi.status() != WL_CONNECTED) { perche = "impostazioni cambiate"; break; }
    if (!autenticato && millis() - t0 > 10000) { perche = "nessuna risposta all'accesso"; break; }
    if (autenticato && !avvisato) {
      avvisato = true;
      setStato(S_COLLEGATO);
      collegato = true;
      Entrata* in = nuovaEntrata(I_COLLEGATO);
      if (in) mandaInLoop(in);
    }
    if (autenticato && ver != iscrVer) { ver = iscrVer; iscriviti(); }
    svuotaUscite(autenticato);
    int r = leggiMessaggio(&perche);
    if (r < 0) break;
    if (r > 0) {
      ultimoRx = millis();
      if (!elabora(tok, &autenticato, &perche)) break;
    }
    uint32_t ora = millis();
    for (int k = 0; k < nAttese;) {
      if (ora - attese[k].da > HA_RISPOSTA_MS) { rispostaComando(attese[k], false, true, ""); attese[k] = attese[--nAttese]; }
      else k++;
    }
    if (elencoId && ora - elencoDa > HA_ELENCO_MS) elencoFallito("nessuna risposta");
    if (autenticato && ora - ultimoPing > HA_PING_MS) {
      ultimoPing = ora;
      JsonDocument d;
      d["id"] = prossimoId++;
      d["type"] = "ping";
      inviaJson(d);
    }
    if (ora - ultimoRx > HA_SILENZIO_MS) { perche = "Home Assistant non risponde"; break; }
  }
  chiudiSock();
  collegato = false;
  for (int k = 0; k < nAttese; k++) rispostaComando(attese[k], false, true, "");
  nAttese = 0;
  if (elencoId) elencoFallito("collegamento interrotto");
  if (rxCap > 64 * 1024) { heap_caps_free(rxBuf); rxBuf = nullptr; rxCap = 0; }   // dopo un elenco grande
  Serial.printf("Home Assistant: scollegato (%s)\n", perche);
  bool tokenNo = !strcmp(perche, "token rifiutato da Home Assistant");
  setStato(tokenNo ? S_ERRORE : attivo ? S_COLLEGO : S_SPENTO, tokenNo || strcmp(perche, "impostazioni cambiate") ? perche : "");
  Entrata* in = nuovaEntrata(I_SCOLLEGATO);
  if (in) { strlcpy(in->s, perche, sizeof(in->s)); in->ok = autenticato; mandaInLoop(in); }
  if (tokenNo) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(HA_TOKEN_MS));
}

static void haTask(void*) {
  for (;;) {
    xSemaphoreTake(mtx, portMAX_DELAY);
    bool on = attivo && token.length() && host.length();
    String h = host, tok = token;
    uint16_t p = porta;
    uint32_t g = gen;
    xSemaphoreGive(mtx);
    if (!on || WiFi.status() != WL_CONNECTED) {
      svuotaUscite(false);
      if (!on) setStato(S_SPENTO);
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
      continue;
    }
    sessione(h, p, tok, g);
    if (g == gen && attivo) {   // si riprova dopo un po' (subito se cambiano le impostazioni)
      uint32_t t0 = millis();
      while (g == gen && millis() - t0 < HA_RIPROVA_MS) { svuotaUscite(false); ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500)); }
    }
  }
}

// ============================================================
// loop
// ============================================================
static void salvaEnt() {
  if (nEnt) prefs.putBytes("ent", ent, sizeof(EntSalvata) * nEnt);
  else prefs.remove("ent");
}

static void aggiornaIscrizione() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int k = 0; k < nEnt; k++) a.add((const char*)ent[k].e);
  String s;
  serializeJson(d, s);
  xSemaphoreTake(mtx, portMAX_DELAY);
  iscrizione = s;
  xSemaphoreGive(mtx);
  iscrVer++;
}

static int entIdx(const char* e) {
  for (int k = 0; k < nEnt; k++) if (!strcmp(ent[k].e, e)) return k;
  return -1;
}

// stato del dispositivo i dalle sue entità
static void aggiornaNodo(int i, bool forza = false) {
  uint16_t id = nodes[i].id;
  bool disp = false;
  for (int k = 0; k < nEnt; k++) if (ent[k].node == id && entRt[k].visto && entRt[k].disp) disp = true;
  if (!disp || !collegato) { wifiDevGone(i, false); return; }
  uint8_t t = nodes[i].type;
  int k0 = -1;
  for (int k = 0; k < nEnt && k0 < 0; k++) if (ent[k].node == id) k0 = k;
  if (t == NODE_RELAY && k0 >= 0) {
    RelayState s = {1, (uint8_t)(entRt[k0].on ? 1 : 0), POWER_ON_LAST};
    if (forza || !rt[i].online || !rt[i].hasRelay || rt[i].relay.mask != s.mask) wifiDevState(i, s);
    else wifiDevTouch(i);
  } else if ((t == NODE_PIR || t == NODE_CONTACT) && k0 >= 0) {
    if (forza || !rt[i].online || !rt[i].hasBin || rt[i].active != entRt[k0].on) wifiDevBinary(i, entRt[k0].on);
    else wifiDevTouch(i);
  } else if (t == NODE_SENSORS) {
    SensorsState s = {};
    for (int k = 0; k < nEnt && s.count < MAX_MEASURES; k++) {
      if (ent[k].node != id || !entRt[k].visto || !entRt[k].disp || !entRt[k].valido || !ent[k].kind) continue;
      const char* u = entRt[k].unita[0] ? entRt[k].unita : ent[k].unita;
      s.m[s.count++] = {ent[k].kind, CHIP_HA, misura(ent[k].kind, u, entRt[k].v)};
    }
    if (s.count) wifiDevSensors(i, s);
    else wifiDevTouch(i);
  }
}

static void nuovoStato(const Entrata& in) {
  int k = entIdx(in.e);
  if (k < 0) return;
  EntRt& r = entRt[k];
  if (in.conUnita) strlcpy(r.unita, in.u, sizeof(r.unita));
  bool nuovaDc = in.conDc && strcmp(r.dc, in.dc);
  if (nuovaDc) strlcpy(r.dc, in.dc, sizeof(r.dc));
  if (in.s[0] || !r.visto) {
    r.visto = true;
    r.disp = strcmp(in.s, "unavailable") && strcmp(in.s, "unknown") && in.s[0];
    r.on = !strcmp(in.s, "on") || !strcmp(in.s, "open");
    char* fine = nullptr;
    float v = strtof(in.s, &fine);
    r.valido = r.disp && fine && fine != in.s && !*fine && isfinite(v);
    if (r.valido) r.v = v;
  }
  int i = findById(ent[k].node);
  if (i >= 0 && nodeFromHa(i)) {
    aggiornaNodo(i);
    if (nuovaDc) uiNodeChanged(i);
  }
}

static void mandaElenco(bool ok, const char* msg) {
  if (elencoClient < 0) return;
  JsonDocument d(&psAlloc);   // con molte entità sono centinaia di KB
  d["evt"] = "ha_elenco";
  d["ok"] = ok;
  if (!ok) d["errore"] = msg;
  else {
    JsonArray a = d["voci"].to<JsonArray>();
    xSemaphoreTake(mtx, portMAX_DELAY);
    for (int k = 0; k < nVoci; k++) {
      const Voce& v = voci[k];
      JsonObject o = a.add<JsonObject>();
      o["e"] = (const char*)v.e;
      o["n"] = (const char*)v.n;
      o["s"] = (const char*)v.s;
      if (v.u[0]) o["u"] = (const char*)v.u;
      o["t"] = nomeTipo(v.tipo);
      if (v.kind) o["k"] = measKey(v.kind);
    }
    xSemaphoreGive(mtx);
  }
  uiHaElenco((uint32_t)elencoClient, d);
  elencoClient = -1;
}

void haPoll() {
  static bool eraCollegato = false;
  Entrata* in;
  while (xQueueReceive(qIn, &in, 0) == pdTRUE) {
    switch (in->tipo) {
      case I_STATO: nuovoStato(*in); break;
      case I_COLLEGATO:
        eraCollegato = true;
        notify(false, "Home Assistant collegato");
        break;
      case I_SCOLLEGATO:
        for (int k = 0; k < nEnt; k++) entRt[k].visto = false;
        for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id && nodeFromHa(i)) wifiDevGone(i, false);
        if (eraCollegato && attivo && strcmp(in->s, "impostazioni cambiate"))
          notify(true, "Home Assistant scollegato: %s", in->s);
        eraCollegato = false;
        break;
      case I_RISULTATO: {
        int i = findById(in->node);
        if (i < 0) break;
        if (in->ok) wifiDevResult(i, in->tag, ACK_OK);
        else if (in->scaduto) wifiDevNoAck(i, in->tag);
        else {
          notify(true, "%s: Home Assistant dice \"%s\"", nodes[i].name, in->s);
          wifiDevResult(i, in->tag, ACK_OK);
        }
        break;
      }
      case I_ELENCO: mandaElenco(in->ok, in->s); break;
    }
    free(in);
  }
  // risposte che non passano da Home Assistant
  for (int k = 0; k < nRispLocali; k++) {
    int i = findById(rispLocali[k].node);
    if (i >= 0) wifiDevResult(i, rispLocali[k].tag, rispLocali[k].ack);
  }
  nRispLocali = 0;
  // dispositivi tolti dal registro (Rimuovi, ripristino): le loro entità non servono più
  bool tolte = false;
  for (int k = 0; k < nEnt;) {
    int i = findById(ent[k].node);
    if (i >= 0 && nodeFromHa(i)) { k++; continue; }
    Serial.printf("Home Assistant: %s non è più usata\n", ent[k].e);
    for (int m = k; m < nEnt - 1; m++) { ent[m] = ent[m + 1]; entRt[m] = entRt[m + 1]; }
    nEnt--;
    tolte = true;
  }
  if (tolte) { salvaEnt(); aggiornaIscrizione(); uiHa(); }
  // segno di vita
  static uint32_t vivo = 0;
  if (collegato && millis() - vivo > HA_VIVO_MS) {
    vivo = millis();
    for (int i = 0; i < MAX_PEERS; i++) {
      if (!nodes[i].id || !nodeFromHa(i)) continue;
      for (int k = 0; k < nEnt; k++)
        if (ent[k].node == nodes[i].id && entRt[k].visto && entRt[k].disp) { wifiDevTouch(i); break; }
    }
  }
  if (cambiato) { cambiato = false; uiHa(); }
}

static void rispostaLocale(int i, uint16_t tag, uint8_t ack) {
  if (nRispLocali < (int)(sizeof(rispLocali) / sizeof(*rispLocali))) rispLocali[nRispLocali++] = {nodes[i].id, tag, ack};
}

// Comando dal core per un dispositivo di Home Assistant: CMD_UNPAIR e CMD_GET si rispondono qui, SET/TOGGLE del
// relè diventano un call_service per il task "ha". false = non collegato o coda piena (il core lo tratta come
// non inviato).
bool haComando(int i, uint16_t tag, const CmdPayload& c) {
  if (c.code == CMD_UNPAIR) { rispostaLocale(i, tag, ACK_OK); return true; }   // si toglie anche senza Home Assistant
  if (!collegato) return false;
  int k0 = -1;
  for (int k = 0; k < nEnt && k0 < 0; k++) if (ent[k].node == nodes[i].id) k0 = k;
  if (c.code == CMD_GET) {
    rispostaLocale(i, tag, ACK_OK);
    if (k0 >= 0) aggiornaNodo(i, true);
    return true;
  }
  if (k0 < 0 || nodes[i].type != NODE_RELAY || (c.code != CMD_SET && c.code != CMD_TOGGLE)) {
    rispostaLocale(i, tag, ACK_ERR_CMD);
    return true;
  }
  Uscita* u = (Uscita*)ps_calloc(1, sizeof(Uscita));
  if (!u) return false;
  u->tipo = O_SERVIZIO;
  u->node = nodes[i].id;
  u->tag = tag;
  dominioDi(ent[k0].e, u->dominio, sizeof(u->dominio));
  strlcpy(u->servizio, c.code == CMD_TOGGLE ? "toggle" : c.value ? "turn_on" : "turn_off", sizeof(u->servizio));
  strlcpy(u->e, ent[k0].e, sizeof(u->e));
  if (xQueueSend(qOut, &u, 0) != pdTRUE) { free(u); return false; }
  xTaskNotifyGive(task);
  return true;
}

void haElenco(uint32_t client) {
  elencoClient = client;
  Uscita* u = (Uscita*)ps_calloc(1, sizeof(Uscita));
  if (!u) { mandaElenco(false, "memoria esaurita"); return; }
  u->tipo = O_ELENCO;
  if (xQueueSend(qOut, &u, 0) != pdTRUE) { free(u); mandaElenco(false, "coda piena"); return; }
  xTaskNotifyGive(task);
}

// Aggiunge un'entità dall'elenco: nuovo dispositivo del registro, oppure (sensori con "to") un'altra misura di un
// dispositivo esistente (una seconda temperatura diventa la sonda). Salva la mappa e aggiorna l'iscrizione.
bool haAggiungi(const char* entity, const char* name, const char* room, uint16_t to, String& err) {
  if (!entity || !*entity || strlen(entity) >= HA_ENT_LEN) { err = "Entità non valida"; return false; }
  if (entIdx(entity) >= 0) { err = "Entità già aggiunta"; return false; }
  if (nEnt >= HA_MAX_ENT) { err = "Troppe entità di Home Assistant (massimo " + String(HA_MAX_ENT) + ")"; return false; }
  Voce v = {};
  bool trovata = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int k = 0; k < nVoci; k++) if (!strcmp(voci[k].e, entity)) { v = voci[k]; trovata = true; break; }
  xSemaphoreGive(mtx);
  if (!trovata) { err = "Entità non trovata: aggiorna l'elenco"; return false; }
  uint8_t kind = v.kind;
  int i = -1;
  if (v.tipo == NODE_SENSORS && to) {
    i = findById(to);
    if (i < 0 || !nodeFromHa(i) || nodes[i].type != NODE_SENSORS) { err = "Dispositivo non valido"; return false; }
    auto usata = [&](uint8_t kd) {
      for (int k = 0; k < nEnt; k++) if (ent[k].node == to && ent[k].kind == kd) return true;
      return false;
    };
    if (usata(kind) && kind == M_TEMP) kind = M_TEMP2;   // seconda temperatura = sonda
    if (usata(kind)) { err = String(nodes[i].name) + " ha già questa misura"; return false; }
  } else {
    i = nodeAddVirtual(v.tipo, v.tipo == NODE_RELAY ? 1 : 0, CAP_WIFI | CAP_HA, OPT_NO_ALEXA | OPT_NO_MQTT,
                       name && *name ? name : v.n, room ? room : "");
    if (i < 0) { err = "Registro pieno (massimo " + String(MAX_PEERS) + " dispositivi)"; return false; }
  }
  EntSalvata& s = ent[nEnt];
  memset(&s, 0, sizeof(s));
  s.node = nodes[i].id;
  s.tipo = v.tipo;
  s.kind = kind;
  strlcpy(s.unita, v.u, sizeof(s.unita));
  strlcpy(s.e, entity, sizeof(s.e));
  memset(&entRt[nEnt], 0, sizeof(EntRt));
  nEnt++;
  salvaEnt();
  aggiornaIscrizione();
  xTaskNotifyGive(task);
  Serial.printf("Home Assistant: %s -> %s\n", entity, nodes[i].name);
  uiNodeChanged(i);
  uiHa();
  return true;
}

bool haTogli(const char* entity, String& err) {
  int k = entIdx(entity ? entity : "");
  if (k < 0) { err = "Entità non trovata"; return false; }
  uint16_t id = ent[k].node;
  for (int m = k; m < nEnt - 1; m++) { ent[m] = ent[m + 1]; entRt[m] = entRt[m + 1]; }
  nEnt--;
  salvaEnt();
  aggiornaIscrizione();
  xTaskNotifyGive(task);
  int i = findById(id);
  if (i >= 0) {
    bool altre = false;
    for (int m = 0; m < nEnt; m++) if (ent[m].node == id) altre = true;
    if (altre) { aggiornaNodo(i, true); uiNodeChanged(i); }
    else nodeRemove(i);
  }
  uiHa();
  return true;
}

bool haSet(bool on, const char* h, uint16_t p, const char* tok, const char** err) {
  String nh = String(h ? h : "");
  nh.trim();
  if (nh.startsWith("http://")) nh = nh.substring(7);
  while (nh.endsWith("/")) nh.remove(nh.length() - 1);
  if (on && !nh.length()) { *err = "Scrivi l'indirizzo di Home Assistant"; return false; }
  if (!p) p = 8123;
  String nt = tok ? String(tok) : token;
  nt.trim();
  if (on && !nt.length()) { *err = "Manca il token di accesso"; return false; }
  xSemaphoreTake(mtx, portMAX_DELAY);
  attivo = on;
  host = nh;
  porta = p;
  token = nt;
  xSemaphoreGive(mtx);
  if (prefs.getBool("on", false) != on) prefs.putBool("on", on);
  if (prefs.getString("host", "") != nh) prefs.putString("host", nh);
  if (prefs.getUShort("port", 8123) != p) prefs.putUShort("port", p);
  if (prefs.getString("token", "") != nt) prefs.putString("token", nt);
  gen++;
  xTaskNotifyGive(task);
  cambiato = true;
  return true;
}

void haNodoJson(int i, JsonObject o) {
  if (!nodeFromHa(i)) return;
  JsonArray a = o["ha"].to<JsonArray>();
  for (int k = 0; k < nEnt; k++) if (ent[k].node == nodes[i].id) a.add((const char*)ent[k].e);
  if (nodes[i].type != NODE_CONTACT) return;
  // binary_sensor che non è una porta: "allarme" (OK / Allarme) o "stato" (Non attivo / Attivo) al posto di Chiuso / Aperto
  static const char* porte[] = {"door", "window", "opening", "garage_door"};
  static const char* allarmi[] = {"problem", "safety", "gas", "smoke", "carbon_monoxide", "moisture", "tamper", "heat", "battery"};
  for (int k = 0; k < nEnt; k++) {
    if (ent[k].node != nodes[i].id) continue;
    if (!entRt[k].visto) return;   // non si sa ancora
    for (const char* p : porte) if (uguale(entRt[k].dc, p)) return;
    const char* t = "stato";
    for (const char* p : allarmi) if (uguale(entRt[k].dc, p)) t = "allarme";
    o["bin"] = t;
    return;
  }
}

void haJson(JsonObject o) {
  static const char* nomi[] = {"spento", "collego", "collegato", "errore"};
  o["on"] = attivo;
  o["host"] = host;
  o["port"] = porta;
  o["hasToken"] = token.length() > 0;
  xSemaphoreTake(mtx, portMAX_DELAY);
  o["stato"] = nomi[stato];
  if (errore[0]) o["errore"] = (const char*)errore;
  if (versione[0]) o["versione"] = (const char*)versione;
  xSemaphoreGive(mtx);
  o["entita"] = nEnt;
  o["max"] = HA_MAX_ENT;
}

void haBegin() {
  mtx = xSemaphoreCreateMutex();
  qOut = xQueueCreate(HA_CODA, sizeof(Uscita*));
  qIn = xQueueCreate(HA_CODA * 4, sizeof(Entrata*));
  prefs.begin("ha", false);
  attivo = prefs.getBool("on", false);
  host = prefs.getString("host", "homeassistant.local");
  porta = prefs.getUShort("port", 8123);
  token = prefs.getString("token", "");
  size_t n = prefs.getBytesLength("ent");
  if (n && n % sizeof(EntSalvata) == 0 && n <= sizeof(ent)) {
    prefs.getBytes("ent", ent, n);
    nEnt = n / sizeof(EntSalvata);
  }
  aggiornaIscrizione();
  xTaskCreatePinnedToCore(haTask, "ha", 8192, nullptr, 1, &task, 0);
  if (attivo) Serial.printf("Home Assistant: %s:%u, %d entità\n", host.c_str(), porta, nEnt);
}
