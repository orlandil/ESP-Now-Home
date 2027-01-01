// ESP rete — liste di Alexa (vedi liste.h).
#include "liste.h"
#include "storico.h"
#include "tls_turno.h"
#include "casa.h"
#include <time.h>
#include <Preferences.h>
#include <algorithm>
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_random.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <psa/crypto.h>

void uiListe();   // web.cpp

#define LI_TIPO       "A2IVLV5VM2W81"
#define LI_APP_VER    "2.2.798175.0"
#define LI_OS_VER     "27.3.1"
#define LI_SDK        "6.20.0"
#define LI_UA         "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/152.0.0.0 Safari/537.36"
#define LI_RISPOSTA   (96 * 1024)         // risposta più lunga accettata (100 voci: ~40 KB)
#define LI_OGNI_MS    (10 * 60 * 1000UL)  // lettura normale
#define LI_COOKIE_MS  (12 * 3600 * 1000UL)
#define LI_PAUSA_MS   1500                // fra una richiesta e l'altra: piano, non serve andare veloci
#define LI_COOKIE_MAX 5000

struct PsAllocL : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsAllocL psAlloc;

struct Lista { char id[128]; char tipo[8]; char nome[48]; };
struct Voce { char id[40]; char nome[80]; uint32_t ver; uint8_t lista; bool fatto; uint8_t attesa; };   // attesa: 1 modifica, 2 da togliere, non ancora confermate da Amazon
enum : uint8_t { OP_CODICE, OP_AGGIORNA, OP_AGGIUNGI, OP_SPUNTA, OP_TOGLI, OP_SVEGLIA, OP_ANNUNCIO, OP_ECHO };
// SVEGLIA: c'è un'attesa nuova; ECHO: opzioni cambiate, rileggere Echo e sveglie
struct Op { uint8_t tipo; bool f; char lista[128]; char id[40]; char testo[144]; };

static Preferences prefs;
static QueueHandle_t coda = nullptr;
static SemaphoreHandle_t mtx = nullptr;
static TaskHandle_t task = nullptr;
static volatile uint32_t cambi = 0, cambiVisti = 0;
static volatile bool scaduta = false, scadutaScritta = false;   // l'accesso non vale più: nello storico una volta

// stato (scritto sotto mtx, letto da listeJson)
static char seriale[33], token[700], sito[12];   // sito: "it", "com", "co.uk"...
static char verifier[48];                          // solo mentre si aspetta il codice
static String urlAccesso;
static bool registra = false;                      // registrazione in corso
static char errore[112];
static Lista* liste = nullptr;                     // PSRAM, LISTE_MAX
static Voce* voci = nullptr;                       // PSRAM, LISTE_MAX_VOCI, in ordine di lista
static int nListe = 0, nVoci = 0;
static uint32_t aggiornataMs = 0;                  // millis() dell'ultima lettura riuscita (0 = mai)
// solo del task
static char* cookie = nullptr;                     // PSRAM, "nome=valore; ..."
static char csrf[160];
static uint32_t cookieMs = 0;
static Lista* nuoveListe = nullptr;                // PSRAM: lettura in corso, poi copiate sotto mtx
static Voce* nuoveVoci = nullptr;
static Voce* grezze = nullptr;                     // PSRAM: l'ultima lettura com'è su Amazon (senza le attese)
static int nGrezze = 0;
// Modifiche in attesa di conferma: ogni lettura controlla se su Amazon c'è già il risultato; se no si ritenta
// (al più LI_TENTATIVI volte). Finché sono in attesa, pagina e pannelli vedono la modifica come fatta.
#define LI_TENTATIVI 3
#define LI_ATTESE    12
struct Attesa { Op op; uint8_t tentativi; uint32_t prossimo; bool usata; };
static Attesa* attese = nullptr;                   // PSRAM, LI_ATTESE (sotto mtx)

// ---- Echo: annunci, timer, sveglie e promemoria (ognuno si accende da solo, spenti di serie) ----
#define LI_ECHO_MAX     16
#define LI_SVEGLIE_MAX  12
#define LI_ECHO_MS      (6 * 3600 * 1000UL)   // elenco degli Echo: cambia di rado
#define LI_SVEGLIE_MS   (120 * 1000UL)        // timer e sveglie: ogni 2 minuti (il conto alla rovescia lo fanno pagina e pannelli)
#define LI_SCELTI_MAX   240
struct Echo { char ser[24]; char tipo[16]; char nome[40]; bool online; };
struct Sveglia { char tipo; char eco[40]; char nome[48]; int64_t quando; int32_t manca; };   // tipo T/A/R; manca>=0: timer in pausa
static bool annOn = false, svOn = false;
static char scelti[LI_SCELTI_MAX];                 // seriali degli Echo per gli annunci, "a,b,c" (vuoto = tutti)
static char cliente[32];                           // customerId (api/users/me)
static Echo* echi = nullptr;                       // PSRAM, LI_ECHO_MAX (sotto mtx)
static Echo* nuoviEchi = nullptr;                  // PSRAM: lettura in corso (non sulla pila: la usa già tutta il TLS)
static int nEchi = 0;
static uint32_t echiMs = 0;
static Sveglia* sveglie = nullptr;                 // PSRAM, LI_SVEGLIE_MAX (sotto mtx)
static Sveglia* nuoveSveglie = nullptr;            // PSRAM: lettura in corso
static volatile uint32_t pilaMin = 0;              // byte di pila mai usati dal task (per controllo, in listeJson)
static int nSveglie = 0;
static bool sveglieLette = false;
static char annErr[96];                            // ultimo annuncio non riuscito (vuoto = andato)
static uint32_t annMs = 0;                         // millis() dell'ultimo annuncio mandato

static void cambia() { __sync_synchronize(); cambi = cambi + 1; }
static void sbaglia(const char* fmt, ...) {
  va_list a;
  va_start(a, fmt);
  xSemaphoreTake(mtx, portMAX_DELAY);
  vsnprintf(errore, sizeof(errore), fmt, a);
  xSemaphoreGive(mtx);
  va_end(a);
  Serial.printf("Liste: %s\n", errore);
  cambia();
}
static void nessunErrore() {
  if (!errore[0]) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  errore[0] = 0;
  xSemaphoreGive(mtx);
  cambia();
}
static void pausa() { vTaskDelay(pdMS_TO_TICKS(LI_PAUSA_MS)); }

// ---------- piccoli pezzi ----------
static void b64(const uint8_t* p, size_t n, String& out, bool url) {
  const char* A = url ? "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"
                      : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    out += A[v >> 18 & 63];
    out += A[v >> 12 & 63];
    if (i + 1 < n) out += A[v >> 6 & 63];
    if (i + 2 < n) out += A[v & 63];
  }
}
static void urlCod(const char* s, String& out) {
  for (; *s; s++) {
    unsigned char c = *s;
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
    else { char b[4]; snprintf(b, sizeof(b), "%%%02X", c); out += b; }
  }
}
static void hexStr(const uint8_t* p, size_t n, char* out, bool maiuscole) {
  const char* H = maiuscole ? "0123456789ABCDEF" : "0123456789abcdef";
  for (size_t i = 0; i < n; i++) { out[2 * i] = H[p[i] >> 4]; out[2 * i + 1] = H[p[i] & 15]; }
  out[2 * n] = 0;
}
static String clientId(const char* ser) {   // hex(seriale + "#" + tipo)
  String s = String(ser) + "#" LI_TIPO;
  char h[128];
  hexStr((const uint8_t*)s.c_str(), s.length(), h, false);
  return h;
}
static const char* lingua() {
  if (!strcmp(sito, "it")) return "it-IT";
  if (!strcmp(sito, "de")) return "de-DE";
  if (!strcmp(sito, "fr")) return "fr-FR";
  if (!strcmp(sito, "es")) return "es-ES";
  if (!strcmp(sito, "co.uk")) return "en-GB";
  return "en-US";
}

// ---------- HTTPS ----------
struct Corpo { char* buf; size_t len; bool troppo; };
static esp_err_t evento(esp_http_client_event_t* e) {
  Corpo* c = (Corpo*)e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && c) {
    if (c->len + e->data_len >= LI_RISPOSTA) c->troppo = true;
    else { memcpy(c->buf + c->len, e->data, e->data_len); c->len += e->data_len; }
  } else if (e->event_id == HTTP_EVENT_ON_HEADER && !strcasecmp(e->header_key, "Set-Cookie") &&
             !strncmp(e->header_value, "csrf=", 5)) {
    const char* v = e->header_value + 5;
    size_t n = strcspn(v, ";");
    if (n && n < sizeof(csrf)) { memcpy(csrf, v, n); csrf[n] = 0; }
  }
  return ESP_OK;
}

static bool nuovoCorpo(Corpo& c) {
  c = {(char*)ps_malloc(LI_RISPOSTA + 1), 0, false};
  if (!c.buf) sbaglia("memoria esaurita");
  return c.buf;
}

// Una richiesta; la risposta (testo) in c, terminata da 0. Ritorna lo stato HTTP, -1 = non raggiungibile.
// tipoCorpo: nullptr = niente corpo, "json" o "form". 500/503/429 si riprovano dopo 2 e 5 s.
static int chiama(esp_http_client_method_t metodo, const char* url, const char* corpo, const char* tipoCorpo,
                  bool conCookie, Corpo& c) {
  static const uint16_t ATTESE[] = {0, 2000, 5000};
  int stato = -1;
  for (uint16_t attesa : ATTESE) {
    if (attesa) vTaskDelay(pdMS_TO_TICKS(attesa));
    c.len = 0;
    c.troppo = false;
    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.method = metodo;
    cfg.timeout_ms = 20000;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.event_handler = evento;
    cfg.user_data = &c;
    cfg.buffer_size = 2048;
    cfg.buffer_size_tx = 6144;   // i cookie di Amazon sono lunghi
    cfg.disable_auto_redirect = true;
    bool turno = tlsPrendi(30000);
    esp_http_client_handle_t h = esp_http_client_init(&cfg);
    if (h) {
      esp_http_client_set_header(h, "User-Agent", LI_UA);
      esp_http_client_set_header(h, "Accept", "application/json");
      esp_http_client_set_header(h, "Accept-Language", lingua());
      if (conCookie && cookie[0]) esp_http_client_set_header(h, "Cookie", cookie);
      if (conCookie && csrf[0]) esp_http_client_set_header(h, "csrf", csrf);
      if (tipoCorpo) {
        esp_http_client_set_header(h, "Content-Type", !strcmp(tipoCorpo, "json") ? "application/json; charset=utf-8"
                                                                                : "application/x-www-form-urlencoded");
        esp_http_client_set_post_field(h, corpo, strlen(corpo));
      }
      esp_err_t err = esp_http_client_perform(h);
      stato = err == ESP_OK ? esp_http_client_get_status_code(h) : -1;
      if (err != ESP_OK) {
        char perche[56];
        tlsErrore(h, err, perche, sizeof(perche));
        Serial.printf("Liste: Amazon non raggiungibile (%s)\n", perche);
      }
      esp_http_client_cleanup(h);
    }
    if (turno) tlsLascia();
    c.buf[c.len] = 0;
    if (stato != 500 && stato != 503 && stato != 429) break;
  }
  return stato;
}

// ---------- accesso ----------
// cookie del sito "dom" ("com", "it"...) dal refresh_token; false = accesso non più valido o Amazon non risponde
static bool prendiCookie(const char* dom) {
  Corpo c;
  if (!nuovoCorpo(c)) return false;
  String f = "app_name=Amazon%20Alexa&app_version=" LI_APP_VER "&di.sdk.version=" LI_SDK "&source_token=";
  urlCod(token, f);
  f += "&package_name=com.amazon.echo&di.hw.version=iPhone&platform=iOS&requested_token_type=auth_cookies"
       "&source_token_type=refresh_token&di.os.name=iOS&di.os.version=" LI_OS_VER "&current_version=" LI_SDK
       "&previous_version=" LI_SDK "&domain=www.amazon.";
  f += dom;
  int st = chiama(HTTP_METHOD_POST, "https://api.amazon.com/auth/token", f.c_str(), "form", false, c);
  bool ok = false;
  if (st == 200) {
    JsonDocument d(&psAlloc);
    if (!deserializeJson(d, c.buf, c.len)) {
      String ck;
      for (JsonPairConst dm : d["response"]["tokens"]["cookies"].as<JsonObjectConst>())
        for (JsonObjectConst x : dm.value().as<JsonArrayConst>()) {
          String v = x["Value"] | "";
          v.replace("\"", "");
          if (ck.length()) ck += "; ";
          ck += (const char*)(x["Name"] | "");
          ck += "=";
          ck += v;
        }
      if (ck.length() && ck.length() < LI_COOKIE_MAX - 200) {
        strcpy(cookie, ck.c_str());
        csrf[0] = 0;
        cookieMs = millis();
        ok = true;
      }
    }
    if (!ok) sbaglia("risposta di Amazon non leggibile (cookie)");
  } else if (st == 400 || st == 401 || st == 403) {
    scaduta = true;
    sbaglia("Amazon non accetta pi\xC3\xB9 l'accesso: collega di nuovo le liste");
  } else sbaglia(st < 0 ? "Amazon non raggiungibile" : "Amazon ha risposto %d (cookie)", st);
  free(c.buf);
  return ok;
}

// csrf: arriva come cookie da una pagina di alexa.amazon.<sito>
static bool prendiCsrf() {
  Corpo c;
  if (!nuovoCorpo(c)) return false;
  csrf[0] = 0;
  String u = String("https://alexa.amazon.") + sito + "/api/language";
  int st = chiama(HTTP_METHOD_GET, u.c_str(), nullptr, nullptr, true, c);
  free(c.buf);
  if (csrf[0]) {
    size_t n = strlen(cookie);
    snprintf(cookie + n, LI_COOKIE_MAX - n, "; csrf=%s", csrf);
    return true;
  }
  sbaglia(st < 0 ? "Amazon non raggiungibile" : "Amazon non ha dato il permesso di leggere le liste (%d)", st);
  return false;
}

static bool sessione(bool forza) {
  if (!token[0]) return false;
  if (!forza && cookie[0] && csrf[0] && millis() - cookieMs < LI_COOKIE_MS) return true;
  if (!prendiCookie(sito)) return false;
  pausa();
  return prendiCsrf();
}

static void registraCodice(const char* codice) {
  Corpo c;
  if (!nuovoCorpo(c)) return;
  JsonDocument b(&psAlloc);
  b["requested_extensions"].add("device_info");
  b["requested_extensions"].add("customer_info");
  b["cookies"]["website_cookies"].to<JsonArray>();
  b["cookies"]["domain"] = ".amazon.com";
  JsonObject r = b["registration_data"].to<JsonObject>();
  r["domain"] = "Device";
  r["app_version"] = LI_APP_VER;
  r["device_type"] = LI_TIPO;
  r["device_name"] = "%FIRST_NAME%'s%DUPE_STRATEGY_1ST%ESP-NOW Home";
  r["os_version"] = LI_OS_VER;
  r["device_serial"] = seriale;
  r["device_model"] = "iPhone";
  r["app_name"] = "ESP-NOW Home";
  r["software_version"] = "1";
  JsonObject a = b["auth_data"].to<JsonObject>();
  a["use_global_authentication"] = "true";
  a["client_id"] = clientId(seriale);
  a["authorization_code"] = codice;
  a["code_verifier"] = verifier;
  a["code_algorithm"] = "SHA-256";
  a["client_domain"] = "DeviceLegacy";
  uint8_t rnd[313];
  esp_fill_random(rnd, sizeof(rnd));
  String frc;
  b64(rnd, sizeof(rnd), frc, false);
  b["user_context_map"]["frc"] = frc;
  JsonArray t = b["requested_token_type"].to<JsonArray>();
  t.add("bearer");
  t.add("mac_dms");
  t.add("website_cookies");
  t.add("store_authentication_cookie");
  String corpo;
  serializeJson(b, corpo);
  int st = chiama(HTTP_METHOD_POST, "https://api.amazon.com/auth/register", corpo.c_str(), "json", false, c);
  String tok;
  if (st == 200) {
    JsonDocument filtro;
    filtro["response"]["success"]["tokens"]["bearer"]["refresh_token"] = true;
    JsonDocument d(&psAlloc);
    if (!deserializeJson(d, c.buf, c.len, DeserializationOption::Filter(filtro)))
      tok = (const char*)(d["response"]["success"]["tokens"]["bearer"]["refresh_token"] | "");
  }
  free(c.buf);
  if (!tok.length() || tok.length() >= sizeof(token)) {
    xSemaphoreTake(mtx, portMAX_DELAY);
    registra = false;
    xSemaphoreGive(mtx);
    if (st == 200) sbaglia("risposta di Amazon non leggibile (registrazione)");
    else if (st < 0) sbaglia("Amazon non raggiungibile");
    else sbaglia("Amazon non ha accettato il codice (%d): rifai l'accesso, il codice vale pochi minuti", st);
    return;
  }
  xSemaphoreTake(mtx, portMAX_DELAY);
  strcpy(token, tok.c_str());
  strcpy(sito, "com");
  xSemaphoreGive(mtx);
  // sito del conto: alexa.amazon.com/api/welcome -> "alexaHostName":"alexa.amazon.it"
  if (prendiCookie("com")) {
    Corpo w;
    if (nuovoCorpo(w)) {
      pausa();
      if (chiama(HTTP_METHOD_GET, "https://alexa.amazon.com/api/welcome", nullptr, nullptr, true, w) == 200) {
        JsonDocument d(&psAlloc);
        const char* h = !deserializeJson(d, w.buf, w.len) ? (d["alexaHostName"] | "") : "";
        if (!strncmp(h, "alexa.amazon.", 13) && strlen(h + 13) < sizeof(sito)) {
          xSemaphoreTake(mtx, portMAX_DELAY);
          strcpy(sito, h + 13);
          xSemaphoreGive(mtx);
        }
      }
      free(w.buf);
    }
  }
  xSemaphoreTake(mtx, portMAX_DELAY);
  registra = false;
  verifier[0] = 0;
  urlAccesso = "";
  xSemaphoreGive(mtx);
  prefs.putString("ser", seriale);
  prefs.putString("tok", token);
  prefs.putString("sito", sito);
  scaduta = false;
  scadutaScritta = false;
  cookie[0] = csrf[0] = 0;
  cookieMs = 0;
  nessunErrore();
  Serial.printf("Liste: collegate (amazon.%s)\n", sito);
  cambia();
}

// ---------- liste ----------
static String base() { return String("https://www.amazon.") + sito + "/alexashoppinglists/api/v2/lists"; }

// chiamata alle liste con la sessione; rifà i cookie una volta se Amazon dice 401/403. -2 = niente sessione
static int chiamaListe(esp_http_client_method_t m, const String& url, const char* corpo, Corpo& c) {
  if (!sessione(false)) return -2;
  int st = chiama(m, url.c_str(), corpo, corpo ? "json" : nullptr, true, c);
  if (st == 401 || st == 403) {
    pausa();
    if (!sessione(true)) return -2;
    st = chiama(m, url.c_str(), corpo, corpo ? "json" : nullptr, true, c);
  }
  return st;
}

static int listaDi(const char* id) {   // posizione della lista con questo id (-1 = non c'è più)
  for (int k = 0; k < nListe; k++) if (!strcmp(liste[k].id, id)) return k;
  return -1;
}

// la modifica come se fosse già fatta, su voci (sotto mtx)
static void applica(const Op& op) {
  int li = listaDi(op.lista);
  if (li < 0) return;
  if (op.tipo == OP_AGGIUNGI) {
    for (int k = 0; k < nVoci; k++)
      if (voci[k].lista == li && !voci[k].fatto && voci[k].attesa != 2 && !strcasecmp(voci[k].nome, op.testo)) return;   // c'è già
    if (nVoci >= LISTE_MAX_VOCI) return;
    int k = 0;
    while (k < nVoci && voci[k].lista < li) k++;   // in cima alla sua lista
    memmove(&voci[k + 1], &voci[k], (nVoci - k) * sizeof(Voce));
    Voce& v = voci[k];
    v.id[0] = 0;   // l'id vero arriva con la conferma
    strlcpy(v.nome, op.testo, sizeof(v.nome));
    v.ver = 0;
    v.lista = li;
    v.fatto = false;
    v.attesa = 1;
    nVoci++;
    return;
  }
  for (int k = 0; k < nVoci; k++) {
    if (voci[k].lista != li || strcmp(voci[k].id, op.id)) continue;
    if (op.tipo == OP_SPUNTA) { voci[k].fatto = op.f; voci[k].attesa = 1; }
    else voci[k].attesa = 2;   // resta visibile, barrata, finché Amazon non la toglie
    return;
  }
}

// su Amazon (ultima lettura) c'è già il risultato della modifica?
static bool riuscita(const Op& op) {
  int li = listaDi(op.lista);
  if (li < 0) return true;   // lista sparita: niente da fare
  for (int k = 0; k < nGrezze; k++) {
    const Voce& v = grezze[k];
    if (v.lista != li) continue;
    if (op.tipo == OP_AGGIUNGI && !v.fatto && !strcasecmp(v.nome, op.testo)) return true;
    if (op.tipo != OP_AGGIUNGI && !strcmp(v.id, op.id)) return op.tipo == OP_SPUNTA && v.fatto == op.f;
  }
  return op.tipo != OP_AGGIUNGI;   // voce non c'è più: tolta (o spuntata e poi tolta altrove)
}

// dopo una lettura: confermate via; dopo l'ultimo tentativo non riuscite via con un avviso (tornano come su Amazon)
static void verifica() {
  char fallita[112] = "";
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int k = 0; k < LI_ATTESE; k++) {
    Attesa& a = attese[k];
    if (!a.usata || !a.tentativi) continue;
    if (riuscita(a.op)) { a.usata = false; continue; }
    if (a.tentativi < LI_TENTATIVI) continue;
    a.usata = false;
    const char* cosa = a.op.tipo == OP_AGGIUNGI ? "aggiungere" : a.op.tipo == OP_TOGLI ? "togliere" : a.op.f ? "spuntare" : "rimettere da fare";
    snprintf(fallita, sizeof(fallita), "Amazon non ha preso la modifica: non sono riuscito a %s \"%s\"", cosa, a.op.testo);
  }
  // voci = lettura + attese ancora aperte
  memcpy(voci, grezze, nGrezze * sizeof(Voce));
  nVoci = nGrezze;
  for (int k = 0; k < LI_ATTESE; k++) if (attese[k].usata) applica(attese[k].op);
  xSemaphoreGive(mtx);
  if (fallita[0]) sbaglia("%s", fallita);
  cambia();
}

static bool leggi() {
  Corpo c;
  if (!nuovoCorpo(c)) return false;
  int st = chiamaListe(HTTP_METHOD_POST, base() + "/fetch", "{}", c);
  int nl = 0, nv = 0;
  if (st == 200) {
    JsonDocument d(&psAlloc);
    if (!deserializeJson(d, c.buf, c.len)) {
      // prima la spesa, poi le cose da fare, poi le altre
      for (int giro = 0; giro < 3; giro++)
        for (JsonObjectConst l : d["listInfoList"].as<JsonArrayConst>()) {
          const char* tipo = l["listType"] | "";
          int g = !strcmp(tipo, "SHOP") ? 0 : !strcmp(tipo, "TODO") ? 1 : 2;
          if (g != giro || (l["archived"] | false) || nl >= LISTE_MAX || strlen(l["listId"] | "") >= sizeof(Lista::id)) continue;
          Lista& x = nuoveListe[nl++];
          strcpy(x.id, l["listId"] | "");
          strlcpy(x.tipo, tipo, sizeof(x.tipo));
          strlcpy(x.nome, l["listName"] | "", sizeof(x.nome));
        }
    }
    if (!nl) sbaglia("nell'account Amazon non ci sono liste");
  } else if (st != -2) sbaglia(st < 0 ? "Amazon non raggiungibile" : "Amazon ha risposto %d (liste)", st);
  for (int k = 0; k < nl; k++) {
    pausa();
    st = chiamaListe(HTTP_METHOD_POST, base() + "/" + nuoveListe[k].id + "/items/fetch?limit=100", "{}", c);
    if (st != 200) { if (st != -2) sbaglia(st < 0 ? "Amazon non raggiungibile" : "Amazon ha risposto %d (voci)", st); nl = 0; break; }
    JsonDocument filtro;
    JsonObject f = filtro["itemInfoList"].add<JsonObject>();
    f["itemId"] = f["itemName"] = f["itemStatus"] = f["version"] = true;
    JsonDocument d(&psAlloc);
    if (deserializeJson(d, c.buf, c.len, DeserializationOption::Filter(filtro))) { sbaglia("risposta di Amazon non leggibile (voci)"); nl = 0; break; }
    for (int giro = 0; giro < 2; giro++)   // prima quelle da fare, poi quelle fatte
      for (JsonObjectConst x : d["itemInfoList"].as<JsonArrayConst>()) {
        bool fatto = !strcmp(x["itemStatus"] | "", "COMPLETE");
        if (fatto != (giro == 1) || nv >= LISTE_MAX_VOCI) continue;
        Voce& v = nuoveVoci[nv++];
        strlcpy(v.id, x["itemId"] | "", sizeof(v.id));
        strlcpy(v.nome, x["itemName"] | "", sizeof(v.nome));
        v.ver = x["version"] | 0;
        v.lista = k;
        v.fatto = fatto;
        v.attesa = 0;
      }
  }
  free(c.buf);
  if (!nl) return false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  memcpy(liste, nuoveListe, nl * sizeof(Lista));
  memcpy(grezze, nuoveVoci, nv * sizeof(Voce));
  nListe = nl;
  nGrezze = nv;
  aggiornataMs = millis();
  xSemaphoreGive(mtx);
  nessunErrore();
  verifica();
  return true;
}

static bool cerca(const Op& op, Voce& out) {   // la voce com'è su Amazon (versione giusta)
  bool ok = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  int li = listaDi(op.lista);
  for (int k = 0; k < nGrezze && !ok; k++)
    if (grezze[k].lista == li && !strcmp(grezze[k].id, op.id)) { out = grezze[k]; ok = true; }
  xSemaphoreGive(mtx);
  return ok;
}

static void esegui(const Op& op) {
  Corpo c;
  if (!nuovoCorpo(c)) return;
  int st = 0;
  Voce v;
  String u = base() + "/" + op.lista + "/items";
  if (op.tipo == OP_AGGIUNGI) {
    JsonDocument b;
    JsonObject x = b["items"].add<JsonObject>();
    x["itemType"] = "KEYWORD";
    x["itemName"] = op.testo;
    String corpo;
    serializeJson(b, corpo);
    st = chiamaListe(HTTP_METHOD_POST, u, corpo.c_str(), c);
  } else if (cerca(op, v)) {
    u += String("/") + v.id + "?version=" + v.ver;
    if (op.tipo == OP_SPUNTA) {
      String corpo = String("{\"itemAttributesToUpdate\":[{\"type\":\"itemStatus\",\"value\":\"") +
                     (op.f ? "COMPLETE" : "ACTIVE") + "\"}],\"itemAttributesToRemove\":[]}";
      st = chiamaListe(HTTP_METHOD_PUT, u, corpo.c_str(), c);
    } else st = chiamaListe(HTTP_METHOD_DELETE, u, "{}", c);
  }
  free(c.buf);
  if (st && st != 200 && st != -2) Serial.printf("Liste: modifica non accettata (%d), si ritenta\n", st);
}

static void accoda(const Op& op) {   // nelle attese (dal task)
  xSemaphoreTake(mtx, portMAX_DELAY);
  int libera = -1;
  for (int k = 0; k < LI_ATTESE; k++) {
    Attesa& a = attese[k];
    if (!a.usata) { if (libera < 0) libera = k; continue; }
    // stessa voce: vale l'ultima richiesta (spunta e poi togli, spunta due volte...)
    if (op.tipo != OP_AGGIUNGI && a.op.tipo != OP_AGGIUNGI && !strcmp(a.op.id, op.id) && !strcmp(a.op.lista, op.lista)) { libera = k; break; }
  }
  if (libera >= 0) attese[libera] = {op, 0, millis(), true};
  xSemaphoreGive(mtx);
  if (libera < 0) sbaglia("troppe modifiche insieme: \"%s\" non fatta", op.testo);
}

// la prima attesa da (ri)tentare adesso; false = nessuna
static bool daTentare(Attesa& out, int& idx, uint32_t& fraMs) {
  bool ok = false;
  fraMs = 30000;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int k = 0; k < LI_ATTESE; k++) {
    Attesa& a = attese[k];
    if (!a.usata || a.tentativi >= LI_TENTATIVI) continue;
    int32_t d = (int32_t)(a.prossimo - millis());
    if (d <= 0 && !ok) { out = a; idx = k; ok = true; }
    else if (d > 0 && (uint32_t)d < fraMs) fraMs = d;
  }
  xSemaphoreGive(mtx);
  return ok;
}

// ---------- Echo ----------
static String alexaUrl(const char* percorso) { return String("https://alexa.amazon.") + sito + percorso; }

static bool sceltoEcho(const char* ser) {   // nell'elenco degli annunci (vuoto = tutti)
  if (!scelti[0]) return true;
  size_t n = strlen(ser);
  for (const char* p = scelti; (p = strstr(p, ser)); p += n)
    if ((p == scelti || p[-1] == ',') && (p[n] == ',' || !p[n])) return true;
  return false;
}

// elenco degli Echo (solo quelli che parlano: niente app, gruppi, telefoni) e il customerId
static bool leggiEcho() {
  Corpo c;
  if (!nuovoCorpo(c)) return false;
  bool ok = false;
  if (!cliente[0]) {
    int st = chiamaListe(HTTP_METHOD_GET, alexaUrl("/api/users/me"), nullptr, c);
    if (st == 200) {
      JsonDocument filtro;
      filtro["id"] = true;
      JsonDocument d(&psAlloc);
      if (!deserializeJson(d, c.buf, c.len, DeserializationOption::Filter(filtro))) {
        strlcpy(cliente, d["id"] | "", sizeof(cliente));
        if (cliente[0]) prefs.putString("cli", cliente);
      }
    }
    pausa();
  }
  int st = chiamaListe(HTTP_METHOD_GET, alexaUrl("/api/devices-v2/device?cached=true"), nullptr, c);
  if (st == 200) {
    JsonDocument filtro;
    JsonObject f = filtro["devices"].add<JsonObject>();
    f["accountName"] = f["deviceFamily"] = f["deviceType"] = f["serialNumber"] = f["online"] = true;
    JsonDocument d(&psAlloc);
    if (!deserializeJson(d, c.buf, c.len, DeserializationOption::Filter(filtro))) {
      Echo* nuovi = nuoviEchi;
      int n = 0;
      for (JsonObjectConst x : d["devices"].as<JsonArrayConst>()) {
        const char* fam = x["deviceFamily"] | "";
        if (strcmp(fam, "ECHO") && strcmp(fam, "KNIGHT") && strcmp(fam, "ROOK")) continue;   // Echo, Echo Show, Echo Spot
        if (n >= LI_ECHO_MAX || strlen(x["serialNumber"] | "") >= sizeof(Echo::ser)) continue;
        Echo& e = nuovi[n++];
        strcpy(e.ser, x["serialNumber"] | "");
        strlcpy(e.tipo, x["deviceType"] | "", sizeof(e.tipo));
        strlcpy(e.nome, x["accountName"] | "Echo", sizeof(e.nome));
        e.online = x["online"] | false;
      }
      std::sort(nuovi, nuovi + n, [](const Echo& a, const Echo& b) { return strcasecmp(a.nome, b.nome) < 0; });
      xSemaphoreTake(mtx, portMAX_DELAY);
      memcpy(echi, nuovi, n * sizeof(Echo));
      nEchi = n;
      xSemaphoreGive(mtx);
      echiMs = millis();
      ok = true;
      cambia();
    }
  }
  free(c.buf);
  return ok;
}

static const char* nomeEcho(const char* ser) {   // sotto mtx
  for (int k = 0; k < nEchi; k++) if (!strcmp(echi[k].ser, ser)) return echi[k].nome;
  return "Echo";
}

// prossima volta (epoch s) di una sveglia o di un promemoria; 0 = non suona più
static int64_t prossima(JsonObjectConst x, time_t ora) {
  int64_t at = (x["alarmTime"] | (int64_t)0) / 1000;
  if (at > ora - 60) return at;
  int hh = 0, mm = 0;
  if (sscanf(x["originalTime"] | "", "%d:%d", &hh, &mm) != 2) return 0;
  const char* rip = x["recurringPattern"] | "";
  int a = 0, me = 0, g = 0;
  bool conData = sscanf(x["originalDate"] | "", "%d-%d-%d", &a, &me, &g) == 3;
  for (int giorno = 0; giorno < 8; giorno++) {
    struct tm t;
    localtime_r(&ora, &t);
    t.tm_mday += giorno;
    t.tm_hour = hh; t.tm_min = mm; t.tm_sec = 0; t.tm_isdst = -1;
    time_t q = mktime(&t);
    localtime_r(&q, &t);
    int gs = (t.tm_wday + 6) % 7 + 1;   // 1 = lunedì
    bool va;
    if (!*rip) {
      if (!conData) return 0;
      if (giorno) break;
      struct tm u = {};
      u.tm_year = a - 1900; u.tm_mon = me - 1; u.tm_mday = g; u.tm_hour = hh; u.tm_min = mm; u.tm_isdst = -1;
      time_t w = mktime(&u);
      return w > ora - 60 ? w : 0;
    } else if (!strcmp(rip, "P1D")) va = true;
    else if (!strcmp(rip, "XXXX-WD")) va = gs <= 5;
    else if (!strcmp(rip, "XXXX-WE")) va = gs >= 6;
    else if (!strncmp(rip, "XXXX-WXX-", 9)) va = atoi(rip + 9) == gs;
    else return 0;   // regola che non conosco: meglio non mostrarla che mostrarla sbagliata
    if (va && q > ora - 60) return q;
  }
  return 0;
}

// timer, sveglie e promemoria attivi (timer tutti, sveglie e promemoria delle prossime 24 ore)
static bool leggiSveglie() {
  if (!casaOraValida()) return false;
  Corpo c;
  if (!nuovoCorpo(c)) return false;
  bool ok = false;
  int st = chiamaListe(HTTP_METHOD_GET, alexaUrl("/api/notifications"), nullptr, c);
  if (st == 200) {
    JsonDocument filtro;
    JsonObject f = filtro["notifications"].add<JsonObject>();
    for (const char* k : {"type", "status", "alarmTime", "remainingTime", "originalDate", "originalTime", "recurringPattern",
                          "deviceSerialNumber", "reminderLabel", "timerLabel", "alarmLabel"})
      f[k] = true;
    JsonDocument d(&psAlloc);
    if (!deserializeJson(d, c.buf, c.len, DeserializationOption::Filter(filtro))) {
      time_t ora = time(nullptr);
      Sveglia* nuove = nuoveSveglie;
      int n = 0;
      xSemaphoreTake(mtx, portMAX_DELAY);   // per i nomi degli Echo
      for (JsonObjectConst x : d["notifications"].as<JsonArrayConst>()) {
        const char* tipo = x["type"] | "";
        const char* stato = x["status"] | "";
        char t = !strcmp(tipo, "Timer") ? 'T' : !strcmp(tipo, "Alarm") || !strcmp(tipo, "MusicAlarm") ? 'A' : !strcmp(tipo, "Reminder") ? 'R' : 0;
        if (!t || n >= LI_SVEGLIE_MAX) continue;
        Sveglia v;
        memset(&v, 0, sizeof(v));
        v.tipo = t;
        v.manca = -1;
        if (t == 'T') {
          int64_t resta = (x["remainingTime"] | (int64_t)0) / 1000;
          if (!strcmp(stato, "ON") && resta > 0) v.quando = ora + resta;
          else if (!strcmp(stato, "PAUSED") && resta > 0) v.manca = resta;
          else continue;
        } else {
          if (strcmp(stato, "ON")) continue;
          v.quando = prossima(x, ora);
          if (!v.quando || v.quando > ora + 24 * 3600) continue;
        }
        strlcpy(v.eco, nomeEcho(x["deviceSerialNumber"] | ""), sizeof(v.eco));
        strlcpy(v.nome, x[t == 'T' ? "timerLabel" : t == 'A' ? "alarmLabel" : "reminderLabel"] | "", sizeof(v.nome));
        nuove[n++] = v;
      }
      std::sort(nuove, nuove + n, [](const Sveglia& a, const Sveglia& b) {
        int64_t qa = a.manca >= 0 ? INT64_MAX : a.quando, qb = b.manca >= 0 ? INT64_MAX : b.quando;
        return qa < qb;
      });
      bool diverse = n != nSveglie || memcmp(nuove, sveglie, n * sizeof(Sveglia));
      memcpy(sveglie, nuove, n * sizeof(Sveglia));
      nSveglie = n;
      sveglieLette = true;
      xSemaphoreGive(mtx);
      if (diverse) cambia();
      ok = true;
    }
  }
  free(c.buf);
  return ok;
}

// annuncio sugli Echo scelti: una sequenza "PREVIEW" come le routine dell'app Alexa
static void annuncia(const char* testo) {
  if (!cliente[0] || !nEchi) leggiEcho();
  JsonDocument nodo;
  xSemaphoreTake(mtx, portMAX_DELAY);
  int primo = -1;
  JsonObject pl = nodo["operationPayload"].to<JsonObject>();
  JsonObject tg = pl["target"].to<JsonObject>();
  tg["customerId"] = (const char*)cliente;
  JsonArray dv = tg["devices"].to<JsonArray>();
  for (int k = 0; k < nEchi; k++) {
    if (!sceltoEcho(echi[k].ser)) continue;
    if (primo < 0) primo = k;
    JsonObject x = dv.add<JsonObject>();
    x["deviceSerialNumber"] = (const char*)echi[k].ser;
    x["deviceTypeId"] = (const char*)echi[k].tipo;
  }
  if (primo >= 0) {
    pl["deviceType"] = (const char*)echi[primo].tipo;
    pl["deviceSerialNumber"] = (const char*)echi[primo].ser;
  }
  xSemaphoreGive(mtx);
  if (primo < 0 || !cliente[0]) {
    strlcpy(annErr, nEchi ? "nessuno degli Echo scelti \xC3\xA8 nell'account Amazon" : "non trovo gli Echo nell'account Amazon", sizeof(annErr));
    cambia();
    return;
  }
  nodo["@type"] = "com.amazon.alexa.behaviors.model.OpaquePayloadOperationNode";
  nodo["type"] = "AlexaAnnouncement";
  pl["locale"] = lingua();
  pl["customerId"] = (const char*)cliente;
  pl["expireAfter"] = "PT5S";
  JsonObject ct = pl["content"].to<JsonArray>().add<JsonObject>();
  ct["locale"] = lingua();
  ct["display"]["title"] = "ESP-NOW Home";
  ct["display"]["body"] = testo;
  ct["speak"]["type"] = "text";
  ct["speak"]["value"] = testo;
  pl["skillId"] = "amzn1.ask.1p.routines.messaging";
  JsonDocument seq;
  seq["@type"] = "com.amazon.alexa.behaviors.model.Sequence";
  seq["startNode"]["@type"] = "com.amazon.alexa.behaviors.model.SerialNode";
  seq["startNode"]["nodesToExecute"].add(nodo);
  String sj, corpo;
  serializeJson(seq, sj);
  JsonDocument b;
  b["behaviorId"] = "PREVIEW";
  b["sequenceJson"] = sj;
  b["status"] = "ENABLED";
  serializeJson(b, corpo);
  Corpo c;
  if (!nuovoCorpo(c)) return;
  int st = chiamaListe(HTTP_METHOD_POST, alexaUrl("/api/behaviors/preview"), corpo.c_str(), c);
  free(c.buf);
  if (st == 200) annErr[0] = 0;
  else snprintf(annErr, sizeof(annErr), st < 0 ? "Amazon non raggiungibile" : "Amazon ha risposto %d", st);
  annMs = millis();
  Serial.printf("Liste: annuncio %s (%d)\n", st == 200 ? "mandato" : "non riuscito", st);
  cambia();
}

static void listeTask(void*) {
  uint32_t ultima = 0, svMs = 0;
  bool letta = false, rileggi = false;
  vTaskDelay(pdMS_TO_TICKS(45000));   // all'avvio partono prima meteo, calendari, Tuya e Telegram: Amazon dopo
  for (;;) {
    Op op;
    Attesa a;
    int idx;
    uint32_t fra;
    daTentare(a, idx, fra);
    // dopo una modifica si rilegge quando la coda è vuota (la versione di ogni voce cambia a ogni modifica)
    pilaMin = uxTaskGetStackHighWaterMark(nullptr);
    if (svOn) fra = std::min<uint32_t>(fra, 15000);   // timer e sveglie: si guarda spesso se è l'ora di rileggerli
    bool c = xQueueReceive(coda, &op, pdMS_TO_TICKS(std::max<uint32_t>(200, rileggi ? std::min<uint32_t>(3000, fra) : fra))) == pdTRUE;
    if (c && op.tipo == OP_CODICE) { registraCodice(op.testo); letta = false; }
    if (!token[0] || scaduta || !WiFi.isConnected()) continue;
    if (c && op.tipo == OP_ANNUNCIO) { annuncia(op.testo); pausa(); continue; }   // prima di tutto: è atteso adesso
    if (c && op.tipo == OP_ECHO) { echiMs = 0; svMs = 0; }
    // a scaglioni: prima le liste, gli Echo e le sveglie almeno 20 s dopo l'ultima lettura; un comando delle liste
    // arrivato adesso va fatto prima
    bool libero = letta && millis() - ultima > 20000 && (!c || op.tipo == OP_ECHO);
    if (libero && (annOn || svOn) && (!echiMs || millis() - echiMs >= LI_ECHO_MS)) {
      if (!leggiEcho()) echiMs = millis() - LI_ECHO_MS + 5 * 60 * 1000UL;   // non riuscito: di nuovo fra 5 minuti
      pausa();
      continue;
    }
    if (libero && svOn && (!svMs || millis() - svMs >= LI_SVEGLIE_MS)) {
      leggiSveglie();
      svMs = millis();
      pausa();
      continue;
    }
    if (daTentare(a, idx, fra)) {
      if (a.tentativi) {   // prima di ritentare si guarda se nel frattempo è arrivata (niente doppioni)
        leggi();
        ultima = millis();
        pausa();
        xSemaphoreTake(mtx, portMAX_DELAY);
        bool ancora = attese[idx].usata && attese[idx].tentativi == a.tentativi;
        xSemaphoreGive(mtx);
        if (!ancora) continue;
      }
      esegui(a.op);
      xSemaphoreTake(mtx, portMAX_DELAY);
      if (attese[idx].usata) {
        attese[idx].tentativi++;
        attese[idx].prossimo = millis() + (attese[idx].tentativi == 1 ? 20000 : 40000);
      }
      xSemaphoreGive(mtx);
      pausa();
      rileggi = true;
      continue;
    }
    bool chiesto = c && op.tipo == OP_AGGIORNA && millis() - ultima > 20000;
    if (!letta || rileggi || chiesto || millis() - ultima >= LI_OGNI_MS) {
      leggi();
      letta = true;
      rileggi = false;
      ultima = millis();
    }
  }
}

// ---------- dal loop e dalla pagina ----------
void listeBegin() {
  mtx = xSemaphoreCreateMutex();
  coda = xQueueCreate(8, sizeof(Op));
  liste = (Lista*)ps_calloc(LISTE_MAX, sizeof(Lista));
  nuoveListe = (Lista*)ps_calloc(LISTE_MAX, sizeof(Lista));
  voci = (Voce*)ps_calloc(LISTE_MAX_VOCI, sizeof(Voce));
  nuoveVoci = (Voce*)ps_calloc(LISTE_MAX_VOCI, sizeof(Voce));
  grezze = (Voce*)ps_calloc(LISTE_MAX_VOCI, sizeof(Voce));
  attese = (Attesa*)ps_calloc(LI_ATTESE, sizeof(Attesa));
  cookie = (char*)ps_calloc(LI_COOKIE_MAX, 1);
  echi = (Echo*)ps_calloc(LI_ECHO_MAX, sizeof(Echo));
  nuoviEchi = (Echo*)ps_calloc(LI_ECHO_MAX, sizeof(Echo));
  sveglie = (Sveglia*)ps_calloc(LI_SVEGLIE_MAX, sizeof(Sveglia));
  nuoveSveglie = (Sveglia*)ps_calloc(LI_SVEGLIE_MAX, sizeof(Sveglia));
  prefs.begin("liste", false);
  annOn = prefs.getBool("ann", false);
  svOn = prefs.getBool("sv", false);
  prefs.getString("echi", scelti, sizeof(scelti));
  prefs.getString("cli", cliente, sizeof(cliente));
  prefs.getString("ser", seriale, sizeof(seriale));
  prefs.getString("tok", token, sizeof(token));
  prefs.getString("sito", sito, sizeof(sito));
  if (!sito[0]) strcpy(sito, "com");
  if (!liste || !nuoveListe || !voci || !nuoveVoci || !grezze || !attese || !cookie || !echi || !nuoviEchi || !sveglie || !nuoveSveglie || !coda) { Serial.println("Liste: memoria esaurita"); coda = nullptr; return; }
  xTaskCreatePinnedToCore(listeTask, "liste", 8192, nullptr, 1, &task, 0);
}

void listePoll() {
  if (scaduta && !scadutaScritta) {
    scadutaScritta = true;
    storicoEvento(EV_AVVISO, -1, "liste di Alexa scollegate: Amazon non accetta pi\xC3\xB9 l'accesso");
  }
  if (cambi != cambiVisti) { cambiVisti = cambi; uiListe(); }
}

static const char* nomeLista(const Lista& l) {
  if (!strcmp(l.tipo, "SHOP")) return "Spesa";
  if (!strcmp(l.tipo, "TODO")) return "Cose da fare";
  return l.nome[0] ? l.nome : "Lista";
}

void listeJson(JsonObject o) {
  if (!mtx) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  o["collegate"] = token[0] != 0;
  if (token[0]) o["sito"] = String("amazon.") + sito;
  if (registra) o["fase"] = "registra";
  else if (urlAccesso.length()) { o["fase"] = "collega"; o["url"] = urlAccesso; }
  if (errore[0]) o["errore"] = (const char*)errore;
  if (scaduta) o["scaduta"] = true;
  if (pilaMin) o["pila"] = pilaMin;   // byte di pila mai usati dal task (controllo)
  JsonObject an = o["annunci"].to<JsonObject>();
  an["on"] = annOn;
  if (annErr[0]) an["errore"] = (const char*)annErr;
  if (annMs) an["fa"] = (millis() - annMs) / 1000;
  JsonObject sv = o["sveglie"].to<JsonObject>();
  sv["on"] = svOn;
  if (token[0] && (annOn || svOn)) {
    JsonArray ea = o["echo"].to<JsonArray>();
    for (int k = 0; k < nEchi; k++) {
      JsonObject e = ea.add<JsonObject>();
      e["s"] = (const char*)echi[k].ser;
      e["n"] = (const char*)echi[k].nome;
      if (!echi[k].online) e["off"] = true;
      if (scelti[0] && sceltoEcho(echi[k].ser)) e["a"] = true;   // scelto per gli annunci (nessuno scelto = tutti)
    }
  }
  if (token[0] && svOn && sveglieLette) {
    JsonArray va = sv["v"].to<JsonArray>();
    for (int k = 0; k < nSveglie; k++) {
      JsonObject v = va.add<JsonObject>();
      char t[2] = {sveglie[k].tipo, 0};
      v["t"] = t;
      v["e"] = (const char*)sveglie[k].eco;
      if (sveglie[k].nome[0]) v["n"] = (const char*)sveglie[k].nome;
      if (sveglie[k].manca >= 0) v["p"] = sveglie[k].manca;   // timer in pausa: secondi che mancano
      else v["q"] = sveglie[k].quando;                        // epoch s
    }
  }
  if (aggiornataMs && token[0]) {
    o["fa"] = (millis() - aggiornataMs) / 1000;
    JsonArray a = o["liste"].to<JsonArray>();
    for (int k = 0; k < nListe; k++) {
      JsonObject l = a.add<JsonObject>();
      l["tipo"] = (const char*)liste[k].tipo;
      l["nome"] = nomeLista(liste[k]);
      JsonArray va = l["voci"].to<JsonArray>();
      for (int j = 0; j < nVoci; j++) {
        if (voci[j].lista != k) continue;
        JsonObject v = va.add<JsonObject>();
        v["id"] = (const char*)voci[j].id;
        v["n"] = (const char*)voci[j].nome;
        if (voci[j].fatto) v["f"] = true;
        if (voci[j].attesa) v["a"] = voci[j].attesa;
      }
    }
  }
  xSemaphoreGive(mtx);
}

// modifica vista subito (pagina e pannelli), poi mandata ad Amazon dal task; li = posizione della lista
static void subito(const Op& op) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  applica(op);
  xSemaphoreGive(mtx);
  cambia();
}

bool listeComando(const char* cmd, JsonObjectConst d, String& risposta) {
  if (!coda) { risposta = "liste di Alexa non disponibili"; return false; }
  Op op = {};
  if (!strcmp(cmd, "liste_collega")) {
    uint8_t r[32], h[32], s[16];
    esp_fill_random(r, sizeof(r));
    String ver;
    b64(r, sizeof(r), ver, true);
    psa_crypto_init();
    size_t n = 0;
    psa_hash_compute(PSA_ALG_SHA_256, (const uint8_t*)ver.c_str(), ver.length(), h, sizeof(h), &n);
    String sfida;
    b64(h, sizeof(h), sfida, true);
    xSemaphoreTake(mtx, portMAX_DELAY);
    if (!seriale[0]) {   // uno per ESP rete: collegando di nuovo, Amazon vede lo stesso dispositivo
      esp_fill_random(s, sizeof(s));
      hexStr(s, sizeof(s), seriale, true);
      prefs.putString("ser", seriale);
    }
    String u = "https://www.amazon.com/ap/signin?openid.return_to=https%3A%2F%2Fwww.amazon.com%2Fap%2Fmaplanding"
               "&openid.oa2.code_challenge_method=S256&openid.assoc_handle=amzn_dp_project_dee_ios"
               "&openid.identity=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0%2Fidentifier_select"
               "&pageId=amzn_dp_project_dee_ios&accountStatusPolicy=P1"
               "&openid.claimed_id=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0%2Fidentifier_select"
               "&openid.mode=checkid_setup&openid.ns.oa2=http%3A%2F%2Fwww.amazon.com%2Fap%2Fext%2Foauth%2F2"
               "&openid.oa2.client_id=device%3A" + clientId(seriale) +
               "&language=en-US&openid.ns.pape=http%3A%2F%2Fspecs.openid.net%2Fextensions%2Fpape%2F1.0"
               "&openid.oa2.code_challenge=" + sfida +
               "&openid.oa2.scope=device_auth_access&openid.ns=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0"
               "&openid.pape.max_auth_age=0&openid.oa2.response_type=code";
    strlcpy(verifier, ver.c_str(), sizeof(verifier));
    urlAccesso = u;
    errore[0] = 0;
    xSemaphoreGive(mtx);
    cambia();
    return true;
  }
  if (!strcmp(cmd, "liste_codice")) {
    const char* k = d["codice"] | "";
    if (!*k || strlen(k) >= sizeof(op.testo) || !verifier[0]) { risposta = "codice mancante: premi di nuovo Collega"; return false; }
    op.tipo = OP_CODICE;
    strlcpy(op.testo, k, sizeof(op.testo));
    if (xQueueSend(coda, &op, 0) != pdTRUE) { risposta = "occupato: riprova fra poco"; return false; }
    xSemaphoreTake(mtx, portMAX_DELAY);
    registra = true;
    errore[0] = 0;
    xSemaphoreGive(mtx);
    cambia();
    return true;
  }
  if (!strcmp(cmd, "liste_scollega")) {
    xSemaphoreTake(mtx, portMAX_DELAY);
    token[0] = verifier[0] = errore[0] = 0;
    urlAccesso = "";
    registra = false;
    nVoci = nListe = 0;
    aggiornataMs = 0;
    xSemaphoreGive(mtx);
    prefs.remove("tok");
    prefs.remove("cli");
    cliente[0] = 0;
    nEchi = nSveglie = 0;
    sveglieLette = false;
    scaduta = false;
    cambia();
    risposta = "Liste di Alexa scollegate. Su Amazon puoi togliere anche il dispositivo \"ESP-NOW Home\" (Il mio account, Dispositivi)";
    return true;
  }
  if (!token[0]) { risposta = "liste di Alexa non collegate"; return false; }
  if (!strcmp(cmd, "liste_aggiorna")) { op.tipo = OP_AGGIORNA; xQueueSend(coda, &op, 0); return true; }
  if (!strcmp(cmd, "liste_opzioni")) {   // {ann, sv, echi:[seriali]} (ognuno facoltativo)
    if (!d["ann"].isNull()) { annOn = d["ann"] | false; prefs.putBool("ann", annOn); }
    if (!d["sv"].isNull()) { svOn = d["sv"] | false; prefs.putBool("sv", svOn); }
    if (d["echi"].is<JsonArrayConst>()) {
      String l;
      for (JsonVariantConst x : d["echi"].as<JsonArrayConst>()) {
        const char* ser = x | "";
        if (!*ser || strchr(ser, ',') || l.length() + strlen(ser) + 1 >= sizeof(scelti)) continue;
        if (l.length()) l += ",";
        l += ser;
      }
      xSemaphoreTake(mtx, portMAX_DELAY);
      strlcpy(scelti, l.c_str(), sizeof(scelti));
      xSemaphoreGive(mtx);
      prefs.putString("echi", scelti);
    }
    if (!svOn) { xSemaphoreTake(mtx, portMAX_DELAY); nSveglie = 0; sveglieLette = false; xSemaphoreGive(mtx); }
    op.tipo = OP_ECHO;
    xQueueSend(coda, &op, 0);
    cambia();
    return true;
  }
  if (!strcmp(cmd, "liste_annuncio")) {   // {x}: prova dalla pagina
    String x = d["x"] | "Prova da ESP-NOW Home";
    if (!echoAnnuncia(x.c_str())) { risposta = annOn ? "occupato: riprova fra poco" : "accendi prima gli annunci"; return false; }
    risposta = "Annuncio mandato agli Echo";
    return true;
  }
  int li = d["l"] | -1;
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = li >= 0 && li < nListe;
  if (ok) strcpy(op.lista, liste[li].id);
  xSemaphoreGive(mtx);
  if (!ok) { risposta = "lista non trovata: riprova fra poco"; return false; }
  if (!strcmp(cmd, "liste_aggiungi")) {
    String n = d["n"] | "";
    n.trim();
    if (!n.length()) { risposta = "scrivi cosa aggiungere"; return false; }
    op.tipo = OP_AGGIUNGI;
    strlcpy(op.testo, n.c_str(), sizeof(op.testo));
  } else if (!strcmp(cmd, "liste_spunta") || !strcmp(cmd, "liste_togli")) {
    const char* id = d["id"] | "";
    if (!*id) { risposta = "voce appena aggiunta: aspetta che arrivi da Amazon"; return false; }
    op.tipo = !strcmp(cmd, "liste_spunta") ? OP_SPUNTA : OP_TOGLI;
    op.f = d["f"] | false;
    strlcpy(op.id, id, sizeof(op.id));
    xSemaphoreTake(mtx, portMAX_DELAY);   // il nome, per l'avviso se non riesce
    for (int k = 0; k < nGrezze; k++) if (!strcmp(grezze[k].id, id)) { strlcpy(op.testo, grezze[k].nome, sizeof(op.testo)); break; }
    xSemaphoreGive(mtx);
  } else { risposta = "comando sconosciuto"; return false; }
  accoda(op);      // in attesa di conferma da Amazon, ritentata se non arriva
  subito(op);      // vista subito da tutti
  Op sv = {};
  sv.tipo = OP_SVEGLIA;
  xQueueSend(coda, &sv, 0);
  return true;
}

bool echoAnnuncia(const char* testo) {
  if (!coda || !token[0] || scaduta || !annOn || !*testo) return false;
  Op op = {};
  op.tipo = OP_ANNUNCIO;
  strlcpy(op.testo, testo, sizeof(op.testo));
  return xQueueSendToFront(coda, &op, 0) == pdTRUE;
}
