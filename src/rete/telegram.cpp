#include "telegram.h"
#include "core.h"
#include "tls_turno.h"
#include <WiFi.h>
#include <Preferences.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <math.h>

#define TG_MAX_CHAT     4
#define TG_LINK_MS      (5UL * 60 * 1000)   // "Collega una chat"
#define TG_ATTESA_S     2                   // getUpdates: attesa lato server (= ritardo massimo di una notifica)
#define TG_RISPOSTA_MAX (32 * 1024)         // risposta di getUpdates (al più 3 messaggi)
#define TG_FOTO_MAX     (400 * 1024)        // foto della telecamera
#define TG_TESTO_MAX    3500                // Telegram ne accetta 4096
#define TG_CODA         16
#define TG_RIPROVA_MS   (60UL * 60 * 1000)  // un messaggio non partito per la rete si riprova fino a 1 ora

struct Chat { int64_t id; char nome[24]; };

// un messaggio da mandare: chat 0 = a tutte le chat collegate; foto = indirizzo della telecamera ("" = solo testo)
struct Uscita { int64_t chat; uint32_t nato; char testo[TG_TESTO_MAX]; char foto[96]; };
// un messaggio ricevuto, per loop()
struct Entrata { int64_t chat; bool collega; char nome[24]; char testo[200]; };

static Preferences prefs;
static bool attivo = false;
static String token;
static uint16_t notif = TN_PREDEFINITE;
static Chat chats[TG_MAX_CHAT];     // protette da mtx (le legge anche il task)
static int nChat = 0;
static uint32_t linkFino = 0;       // millis di fine di "Collega una chat" (0 = chiuso)

static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static QueueHandle_t qOut, qIn;     // puntatori a Uscita / Entrata in PSRAM
static volatile bool cambiato = false;   // stato nuovo per la pagina
static volatile uint32_t gen = 1;   // cambia quando cambiano token o accensione: il task ricomincia
// stato scritto dal task (con mtx)
static char botNome[40] = "";
static char errore[80] = "";
static char perche[56] = "";   // dettaglio dell'ultima richiesta non riuscita (tlsErrore)
static bool erroreRete = false;   // l'ultima richiesta non è arrivata a Telegram (rete o internet assenti)
static uint32_t inviati = 0, ricevuti = 0, persi = 0;

static void setErrore(const char* e) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (strcmp(errore, e)) { strlcpy(errore, e, sizeof(errore)); cambiato = true; }
  xSemaphoreGive(mtx);
}

// ============================================================
// Code
// ============================================================
static bool accoda(int64_t chat, const char* testo, const char* foto = "") {
  if (!attivo || !token.length()) return false;
  Uscita* u = (Uscita*)ps_malloc(sizeof(Uscita));
  if (!u) { persi++; return false; }
  u->chat = chat;
  u->nato = millis();
  strlcpy(u->testo, testo, sizeof(u->testo));
  strlcpy(u->foto, foto ? foto : "", sizeof(u->foto));
  if (xQueueSend(qOut, &u, 0) != pdTRUE) { free(u); persi++; return false; }
  if (task) xTaskNotifyGive(task);
  return true;
}

static bool chatAutorizzata(int64_t id) {
  bool ok = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int k = 0; k < nChat; k++) if (chats[k].id == id) ok = true;
  xSemaphoreGive(mtx);
  return ok;
}

static void salvaChat() {
  prefs.putBytes("chats", chats, sizeof(Chat) * nChat);
  if (!nChat) prefs.remove("chats");
}

// ============================================================
// HTTP (task)
// ============================================================
struct Corpo { char* buf; size_t len, max; bool troppo; };

static esp_err_t eventoHttp(esp_http_client_event_t* e) {
  Corpo* c = (Corpo*)e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && c && c->buf) {
    if (c->len + e->data_len >= c->max) c->troppo = true;
    else { memcpy(c->buf + c->len, e->data, e->data_len); c->len += e->data_len; }
  }
  return ESP_OK;
}

static esp_http_client_handle_t conn;   // collegamento con api.telegram.org, tenuto aperto
static String tokTask;                  // copia del token per il task (token lo cambia loop)
static Corpo risp;

static bool turnoMio = false;           // il turno HTTPS (tls_turno.h) è di Telegram finché conn è aperta

static void chiudiConn() {
  if (conn) esp_http_client_cleanup(conn);
  conn = nullptr;
  if (turnoMio) { tlsLascia(); turnoMio = false; }
}

// metodo dell'API: body nullptr = GET. Ritorna il codice HTTP (-1 = rete); la risposta è in risp
static int api(const char* metodo, const char* query, const char* body, size_t len, const char* tipo) {
  String url = "https://api.telegram.org/bot" + tokTask + "/" + metodo + (query ? query : "");
  if (!conn) {
    if (!turnoMio) turnoMio = tlsPrendi(60000);   // aspetta che meteo o calendari abbiano finito
    esp_http_client_config_t cfg = {};
    cfg.url = url.c_str();
    cfg.timeout_ms = (TG_ATTESA_S + 10) * 1000;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.event_handler = eventoHttp;
    cfg.user_data = &risp;
    cfg.buffer_size = 2048;
    cfg.buffer_size_tx = 1024;
    cfg.keep_alive_enable = true;
    conn = esp_http_client_init(&cfg);
    if (!conn) return -1;
  } else {
    esp_http_client_set_url(conn, url.c_str());
  }
  risp.len = 0;
  risp.troppo = false;
  esp_http_client_set_method(conn, body ? HTTP_METHOD_POST : HTTP_METHOD_GET);
  if (body) {
    esp_http_client_set_header(conn, "Content-Type", tipo);
    esp_http_client_set_post_field(conn, body, len);
  } else {
    esp_http_client_delete_header(conn, "Content-Type");
    esp_http_client_set_post_field(conn, nullptr, 0);
  }
  esp_err_t err = esp_http_client_perform(conn);
  erroreRete = err != ESP_OK;
  if (err != ESP_OK) {
    tlsErrore(conn, err, perche, sizeof(perche));
    chiudiConn();    // al prossimo giro una connessione nuova
    return -1;
  }
  if (risp.buf && risp.len < risp.max) risp.buf[risp.len] = 0;
  return esp_http_client_get_status_code(conn);
}

static bool inviaTesto(int64_t chat, const char* testo) {
  JsonDocument d;
  d["chat_id"] = chat;
  d["text"] = testo;
  d["disable_web_page_preview"] = true;
  String s;
  serializeJson(d, s);
  int c = api("sendMessage", nullptr, s.c_str(), s.length(), "application/json");
  return c == 200;
}

// foto della telecamera (http nella rete di casa) in PSRAM; nullptr se non arriva
static uint8_t* scaricaFoto(const char* url, size_t& len) {
  Corpo c = {(char*)ps_malloc(TG_FOTO_MAX), 0, TG_FOTO_MAX, false};
  if (!c.buf) return nullptr;
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.timeout_ms = 8000;
  cfg.event_handler = eventoHttp;
  cfg.user_data = &c;
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  esp_err_t err = h ? esp_http_client_perform(h) : ESP_FAIL;
  int stato = h ? esp_http_client_get_status_code(h) : 0;
  if (h) esp_http_client_cleanup(h);
  if (err != ESP_OK || stato != 200 || c.troppo || c.len < 4 || (uint8_t)c.buf[0] != 0xFF || (uint8_t)c.buf[1] != 0xD8) {
    free(c.buf);
    return nullptr;
  }
  len = c.len;
  return (uint8_t*)c.buf;
}

// sendPhoto in multipart/form-data, con la didascalia
static bool inviaFoto(int64_t chat, const uint8_t* jpg, size_t jlen, const char* didascalia) {
  static const char* B = "----enhTelegramConfine7f3a";
  char chatS[24];
  snprintf(chatS, sizeof(chatS), "%lld", (long long)chat);
  String testa = String("--") + B + "\r\nContent-Disposition: form-data; name=\"chat_id\"\r\n\r\n" + chatS + "\r\n";
  if (didascalia && *didascalia)
    testa += String("--") + B + "\r\nContent-Disposition: form-data; name=\"caption\"\r\n\r\n" + didascalia + "\r\n";
  testa += String("--") + B + "\r\nContent-Disposition: form-data; name=\"photo\"; filename=\"foto.jpg\"\r\n"
           "Content-Type: image/jpeg\r\n\r\n";
  String coda = String("\r\n--") + B + "--\r\n";
  size_t tot = testa.length() + jlen + coda.length();
  char* body = (char*)ps_malloc(tot);
  if (!body) return false;
  memcpy(body, testa.c_str(), testa.length());
  memcpy(body + testa.length(), jpg, jlen);
  memcpy(body + testa.length() + jlen, coda.c_str(), coda.length());
  String tipo = String("multipart/form-data; boundary=") + B;
  int c = api("sendPhoto", nullptr, body, tot, tipo.c_str());
  free(body);
  return c == 200;
}

// true = non è partito per nessuna chat a causa della rete (per esempio il router spento durante un blackout):
// il messaggio torna in coda e si riprova, fino a TG_RIPROVA_MS dalla sua nascita
static bool invia(Uscita* u) {
  int64_t dest[TG_MAX_CHAT];
  int n = 0;
  if (u->chat) dest[n++] = u->chat;
  else {
    xSemaphoreTake(mtx, portMAX_DELAY);
    for (int k = 0; k < nChat; k++) dest[n++] = chats[k].id;
    xSemaphoreGive(mtx);
  }
  if (!n) return false;
  uint8_t* jpg = nullptr;
  size_t jlen = 0;
  if (u->foto[0]) jpg = scaricaFoto(u->foto, jlen);
  int riusciti = 0, perRete = 0;
  for (int k = 0; k < n; k++) {
    bool ok = jpg ? inviaFoto(dest[k], jpg, jlen, u->testo) : false;
    if (!ok && u->foto[0] && !jpg) {   // telecamera muta: almeno il testo
      String t = String(u->testo) + "\n(foto non disponibile)";
      ok = inviaTesto(dest[k], t.c_str());
    } else if (!ok && !jpg) ok = inviaTesto(dest[k], u->testo);
    if (ok) riusciti++; else if (erroreRete) perRete++;
  }
  free(jpg);
  cambiato = true;
  if (!riusciti && perRete == n && millis() - u->nato < TG_RIPROVA_MS) return true;
  inviati += riusciti;
  persi += n - riusciti;
  return false;
}

// ---- ricezione ----
static int64_t prossimo = 0;   // offset di getUpdates

static void ricevi() {
  char q[96];
  snprintf(q, sizeof(q), "?timeout=%d&limit=3&offset=%lld&allowed_updates=%%5B%%22message%%22%%5D", TG_ATTESA_S, (long long)prossimo);
  int c = api("getUpdates", q, nullptr, 0, nullptr);
  if (c == 401 || c == 404) { setErrore("token non valido"); return; }
  if (c == 409) { setErrore("il bot è usato anche da un altro programma (webhook o getUpdates)"); return; }
  if (c != 200) { if (c > 0) { char e[48]; snprintf(e, sizeof(e), "Telegram ha risposto %d", c); setErrore(e); } else { char e[80]; snprintf(e, sizeof(e), "Telegram non raggiungibile (%s)", perche); setErrore(e); } return; }
  if (risp.troppo) { prossimo++; return; }   // risposta enorme: si salta un messaggio
  JsonDocument d;
  if (deserializeJson(d, risp.buf, risp.len)) return;
  setErrore("");
  for (JsonObject u : d["result"].as<JsonArray>()) {
    int64_t uid = u["update_id"] | (int64_t)0;
    if (uid >= prossimo) prossimo = uid + 1;
    JsonObject m = u["message"];
    if (m.isNull()) continue;
    int64_t chat = m["chat"]["id"] | (int64_t)0;
    const char* testo = m["text"] | "";
    if (!chat || !*testo) continue;
    Entrata* e = (Entrata*)ps_malloc(sizeof(Entrata));
    if (!e) continue;
    e->chat = chat;
    strlcpy(e->testo, testo, sizeof(e->testo));
    const char* nome = m["chat"]["title"] | (m["chat"]["first_name"] | (m["chat"]["username"] | "chat"));
    strlcpy(e->nome, nome, sizeof(e->nome));
    e->collega = !chatAutorizzata(chat);
    ricevuti++;
    if (xQueueSend(qIn, &e, 0) != pdTRUE) free(e);
  }
}

static void comandiDelBot() {
  static const char* C = R"({"commands":[{"command":"stato","description":"Stato dei dispositivi"},)"
                         R"({"command":"accendi","description":"Accendi: /accendi nome"},)"
                         R"({"command":"spegni","description":"Spegni: /spegni nome"},)"
                         R"({"command":"apri","description":"Apri una tenda: /apri nome"},)"
                         R"({"command":"chiudi","description":"Chiudi una tenda: /chiudi nome"},)"
                         R"({"command":"foto","description":"Foto di una telecamera: /foto nome"},)"
                         R"({"command":"aiuto","description":"Comandi"}]})";
  api("setMyCommands", nullptr, C, strlen(C), "application/json");
}

static void tgTask(void*) {
  uint32_t genVista = 0;
  bool pronto = false;     // getMe riuscito per questo token
  uint32_t riprova = 0;
  for (;;) {
    if (!attivo || !token.length() || WiFi.status() != WL_CONNECTED) {
      chiudiConn();
      pronto = false;
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(3000));
      continue;
    }
    if (genVista != gen) {
      xSemaphoreTake(mtx, portMAX_DELAY);
      genVista = gen;
      tokTask = token;
      xSemaphoreGive(mtx);
      pronto = false; chiudiConn(); prossimo = 0; riprova = 0;
    }
    if (!pronto) {
      if (riprova && millis() - riprova < 30000) { ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2000)); continue; }
      int c = api("getMe", nullptr, nullptr, 0, nullptr);
      JsonDocument d;
      if (c == 200 && !deserializeJson(d, risp.buf, risp.len)) {
        xSemaphoreTake(mtx, portMAX_DELAY);
        strlcpy(botNome, d["result"]["username"] | "", sizeof(botNome));
        errore[0] = 0;
        xSemaphoreGive(mtx);
        cambiato = true;
        comandiDelBot();
        pronto = true;
        Serial.printf("Telegram: bot @%s pronto\n", botNome);
      } else {
        char e[80];
        snprintf(e, sizeof(e), "Telegram non raggiungibile (%s)", perche);
        setErrore(c == 401 || c == 404 ? "token non valido" : c < 0 ? e : "risposta inattesa da Telegram");
        riprova = millis();
        if (!riprova) riprova = 1;
        continue;
      }
    }
    if (tlsQualcunoAspetta()) {   // meteo o calendari devono scaricare: si lascia la memoria per la loro connessione
      chiudiConn();
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    Uscita* u;
    while (xQueueReceive(qOut, &u, 0) == pdTRUE) {
      if (invia(u)) {   // rete assente: torna in testa alla coda; getMe dirà quando Telegram è di nuovo raggiungibile
        if (xQueueSendToFront(qOut, &u, 0) != pdTRUE) { free(u); persi++; }
        pronto = false;
        riprova = millis();
        if (!riprova) riprova = 1;
        break;
      }
      free(u);
    }
    if (!pronto) continue;
    ricevi();
  }
}

// ============================================================
// Comandi (loop)
// ============================================================
static void minuscole(char* s) { for (; *s; s++) *s = tolower((uint8_t)*s); }

// dispositivo per nome: uguale (senza maiuscole), poi l'unico che lo contiene; -1 = nessuno, -2 = più di uno
static int trova(const char* nome, bool (*adatto)(int)) {
  if (!*nome) return -1;
  char cerca[NAME_LEN + 8];
  strlcpy(cerca, nome, sizeof(cerca));
  minuscole(cerca);
  int quale = -1, quanti = 0;
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!nodes[i].id || (adatto && !adatto(i))) continue;
    char n[NAME_LEN];
    strlcpy(n, nodes[i].name, sizeof(n));
    minuscole(n);
    if (!strcmp(n, cerca)) return i;
    if (strstr(n, cerca)) { quale = i; quanti++; }
  }
  return quanti == 1 ? quale : quanti ? -2 : -1;
}

static bool comandabile(int i) { return rt[i].hasRelay || nodes[i].type == NODE_RELAY || nodes[i].type == NODE_THERMO || nodes[i].type == NODE_MOTOR; }
static bool tenda(int i) { return nodes[i].type == NODE_MOTOR; }
static bool telecamera(int i) { return nodes[i].type == NODE_CAMERA; }

static String gradi(float v) { char b[16]; snprintf(b, sizeof(b), "%.1f°", v); return b; }

// Stato di un dispositivo in poche parole, per /stato e per le risposte ai comandi (es. "automatico, 20.5° → 21.0°,
// scalda").
static String statoDi(int i) {
  const Node& n = nodes[i];
  const NodeRt& r = rt[i];
  if (!r.online) return "offline";
  String s;
  if (n.type == NODE_THERMO && r.hasThermo) {
    const ThermoState& t = r.thermo;
    s = t.mode == TM_OFF ? "spento" : t.mode == TM_ON ? "sempre acceso" : "automatico";
    if (t.temp_c10 != TEMP_NONE) s += ", " + gradi(t.temp_c10 / 10.0f);
    s += " → " + gradi(t.set_c10 / 10.0f);
    if (t.on) s += (t.flags & TF_COOL) ? ", raffresca" : ", scalda";
  } else if (n.type == NODE_MOTOR && r.hasMotor) {
    s = r.motor.moving == 1 ? "apre" : r.motor.moving == 2 ? "chiude" : r.motor.pct == 0 ? "chiusa" : "aperta";
    s += " " + String(r.motor.pct) + " %";
  } else if (r.hasRelay) {
    if (r.relay.channels <= 1) s = (r.relay.mask & 1) ? "acceso" : "spento";
    else for (int c = 0; c < r.relay.channels; c++) s += (c ? ", " : "") + String(c + 1) + ((r.relay.mask >> c) & 1 ? " acceso" : " spento");
  } else if (n.type == NODE_PIR) {
    s = r.active ? "movimento" : "calmo";
  } else if (n.type == NODE_CONTACT) {
    s = r.active ? "aperto" : "chiuso";
  } else if (n.type == NODE_CAMERA) {
    s = r.hasBin && r.active ? "telecamera, movimento" : "telecamera";
  } else if (n.type == NODE_PRINTER && r.hasPrinter) {
    const PrinterRt& p = r.printer;
    static const char* const F[] = {"pronta", "stampa", "va in pausa", "in pausa", "si ferma", "finita", "fermata", "errore"};
    s = p.fase <= PF_ERRORE ? F[p.fase] : "?";
    if (p.fase == PF_NIENTE && !p.ok) s = p.usb ? "non risponde" : "spenta";
    if (printerInCorso(p.fase)) {
      char b[48];
      snprintf(b, sizeof(b), " %.1f %%", p.pct / 10.0f);
      s += b;
      if (p.manca >= 0) { snprintf(b, sizeof(b), ", mancano %ld min", (long)(p.manca / 60)); s += b; }
    }
    if (p.prossimo[0]) s += String(", in coda ") + p.inCoda + (printerInCorso(p.fase) ? "" : " (aspetta Piatto libero)");
  }
  struct { uint8_t k; const char* u; int dec; } el[] = {{M_POWER, " W", 0}, {M_ENERGY, " kWh", 2}, {M_CURRENT, " A", 2}, {M_VOLTAGE, " V", 0}};
  for (auto& e : el) {   // consumi (Home Assistant)
    float v = nodeMeasure(i, e.k);
    if (!isnan(v)) s += (s.length() ? ", " : "") + String(v, e.dec) + e.u;
  }
  float t = nodeMeasure(i, M_TEMP), h = nodeMeasure(i, M_HUM);
  if (!isnan(t)) s += (s.length() ? ", " : "") + gradi(t);
  if (!isnan(h)) s += (s.length() ? ", " : "") + String((int)lroundf(h)) + " %";
  if (r.lowBattWarned) s += ", batteria scarica";
  return s.length() ? s : "online";
}

static String stato() {
  String s = "🏠 Stato della casa\n";
  // per stanza, nell'ordine in cui compaiono
  char stanze[MAX_PEERS][ROOM_LEN];
  int nSt = 0;
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!nodes[i].id) continue;
    bool gia = false;
    for (int k = 0; k < nSt; k++) if (!strcmp(stanze[k], nodes[i].room)) gia = true;
    if (!gia) strlcpy(stanze[nSt++], nodes[i].room, ROOM_LEN);
  }
  for (int k = 0; k < nSt; k++) {
    s += String("\n") + (stanze[k][0] ? stanze[k] : "Senza stanza") + "\n";
    for (int i = 0; i < MAX_PEERS; i++)
      if (nodes[i].id && !strcmp(nodes[i].room, stanze[k])) s += String("• ") + nodes[i].name + ": " + statoDi(i) + "\n";
    if (s.length() > TG_TESTO_MAX - 120) { s += "…"; break; }
  }
  return s;
}

static String fotoDi(int i) {
  if (i < 0 || !rt[i].online || !rt[i].ip) return "";
  char url[96], k[KEY_LEN * 2 + 1];
  for (int j = 0; j < KEY_LEN; j++) sprintf(k + 2 * j, "%02x", nodes[i].key[j]);
  snprintf(url, sizeof(url), "http://%s/foto.jpg?k=%s", IPAddress(rt[i].ip).toString().c_str(), k);
  return url;
}

static const char* AIUTO =
  "Comandi:\n"
  "/stato – come sta la casa\n"
  "/accendi nome – relè (anche \"nome 2\" per il canale 2), termostato in automatico\n"
  "/spegni nome\n"
  "/apri nome, /chiudi nome – tende\n"
  "/foto nome – foto di una telecamera\n"
  "Il nome può essere anche solo una parte (\"cucina\").";

static void rispondi(int64_t chat, const String& t) { accoda(chat, t.c_str()); }

static void comando(int64_t chat, const char* testo) {
  char buf[200];
  strlcpy(buf, testo[0] == '/' ? testo + 1 : testo, sizeof(buf));
  char* arg = strchr(buf, ' ');
  if (arg) { *arg++ = 0; while (*arg == ' ') arg++; } else arg = (char*)"";
  char* chiocciola = strchr(buf, '@');   // "/stato@nomebot" nei gruppi
  if (chiocciola) *chiocciola = 0;
  minuscole(buf);
  // spazi in fondo
  for (size_t l = strlen(arg); l && arg[l - 1] == ' '; l--) arg[l - 1] = 0;

  if (!strcmp(buf, "start") || !strcmp(buf, "aiuto") || !strcmp(buf, "help")) { rispondi(chat, AIUTO); return; }
  if (!strcmp(buf, "stato")) { rispondi(chat, stato()); return; }

  bool acc = !strcmp(buf, "accendi"), spe = !strcmp(buf, "spegni"), apr = !strcmp(buf, "apri"), chi = !strcmp(buf, "chiudi");
  if (acc || spe || apr || chi) {
    if (!*arg) { rispondi(chat, String("Scrivi anche il nome, per esempio /") + buf + " cucina"); return; }
    int canale = -1;   // "Prese studio 2": canale 2
    char nome[64];
    strlcpy(nome, arg, sizeof(nome));
    char* sp = strrchr(nome, ' ');
    int i = trova(nome, (apr || chi) ? tenda : comandabile);
    if (i == -1 && sp && atoi(sp + 1) > 0) {
      canale = atoi(sp + 1) - 1;
      *sp = 0;
      i = trova(nome, comandabile);
    }
    if (i == -2) { rispondi(chat, String("Più dispositivi si chiamano \"") + nome + "\": scrivi un nome più preciso (/stato li elenca)."); return; }
    if (i < 0) { rispondi(chat, String("Non trovo \"") + nome + "\" (/stato elenca i dispositivi)."); return; }
    const Node& n = nodes[i];
    if (!rt[i].online && !(n.caps & CAP_BATTERY)) { rispondi(chat, String(n.name) + " è offline."); return; }
    bool ok;
    String fatto;
    if (n.type == NODE_MOTOR) {
      bool su = acc || apr;
      ok = nodeMove(i, su ? 100 : 0);
      fatto = su ? "apro" : "chiudo";
    } else if (n.type == NODE_THERMO) {
      ok = nodeThermoMode(i, acc || apr ? TM_AUTO : TM_OFF);
      fatto = acc || apr ? "in automatico" : "spento";
    } else {
      int canali = std::max<int>(1, rt[i].hasRelay ? rt[i].relay.channels : n.channels);
      if (canale >= canali) { rispondi(chat, String(n.name) + " ha " + canali + " canali."); return; }
      ok = true;
      for (int c = 0; c < canali; c++) if (canale < 0 || c == canale) ok = nodeSet(i, c, acc || apr) && ok;
      fatto = acc || apr ? "acceso" : "spento";
      if (canale >= 0) fatto += " (canale " + String(canale + 1) + ")";
    }
    rispondi(chat, ok ? String("👍 ") + n.name + ": " + fatto : String("Non riesco a mandare il comando a ") + n.name + ".");
    return;
  }
  if (!strcmp(buf, "foto")) {
    int i = *arg ? trova(arg, telecamera) : -1;
    if (!*arg) {   // una sola telecamera: quella
      int quante = 0;
      for (int k = 0; k < MAX_PEERS; k++) if (nodes[k].id && telecamera(k)) { i = k; quante++; }
      if (quante != 1) { rispondi(chat, quante ? "Quale telecamera? Per esempio /foto ingresso" : "Non ci sono telecamere."); return; }
    }
    if (i == -2) { rispondi(chat, "Più telecamere con quel nome: scrivi un nome più preciso."); return; }
    if (i < 0) { rispondi(chat, String("Non trovo la telecamera \"") + arg + "\"."); return; }
    String url = fotoDi(i);
    if (!url.length()) { rispondi(chat, String(nodes[i].name) + " è offline."); return; }
    accoda(chat, (String("📷 ") + nodes[i].name).c_str(), url.c_str());
    return;
  }
  rispondi(chat, String("Non ho capito \"") + testo + "\".\n\n" + AIUTO);
}

// ============================================================
// Notifiche
// ============================================================
void telegramEvento(const char* tipo, uint16_t id, const char* nome, const char* testo) {
  if (!attivo || !nChat) return;
  struct T { const char* tipo; uint16_t bit; const char* icona; };
  static const T TIPI[] = {{"avviso", TN_AVVISI, "⚠️"}, {"errore", TN_ERRORI, "❌"}, {"batteria", TN_BATTERIA, "🔋"},
                           {"avvio", TN_AVVIO, "🔄"}, {"offline", TN_RETE, "📴"}, {"online", TN_RETE, "✅"},
                           {"movimento", TN_MOVIMENTO, "🚶"}, {"aperto", TN_PORTE, "🚪"}, {"chiuso", TN_PORTE, "🚪"},
                           {"stampa", TN_STAMPA, "🖨️"}};
  const T* t = nullptr;
  for (auto& x : TIPI) if (!strcmp(x.tipo, tipo)) t = &x;
  if (!t || !(notif & t->bit)) return;
  String s = String(t->icona) + " ";
  if (!strcmp(tipo, "avvio")) s += String("ESP rete accesa") + (*testo ? String(" (") + testo + ")" : "");
  else if (!strcmp(tipo, "offline")) s += String(nome) + " non risponde più";
  else if (!strcmp(tipo, "online")) s += String(nome) + " di nuovo raggiungibile";
  else if (!strcmp(tipo, "movimento")) s += String("Movimento: ") + nome;
  else if (!strcmp(tipo, "aperto")) s += String(nome) + " aperto";
  else if (!strcmp(tipo, "chiuso")) s += String(nome) + " chiuso";
  else if (!strcmp(tipo, "stampa")) s += String(nome) + ": stampa " + testo;
  else if (!strcmp(tipo, "batteria")) s += String(nome) + ": batteria scarica" + (*testo ? String(" (") + testo + ")" : "");
  else s += *nome ? String(nome) + (*testo ? String(": ") + testo : "") : String(testo);
  accoda(0, s.c_str());
}

void telegramRing(int i) {
  if (!attivo || !nChat || !(notif & TN_CITOFONO) || i < 0) return;
  accoda(0, (String("🔔 Suonano alla porta · ") + nodes[i].name).c_str(), fotoDi(i).c_str());
}

// ============================================================
void telegramBegin() {
  mtx = xSemaphoreCreateMutex();
  qOut = xQueueCreate(TG_CODA, sizeof(Uscita*));
  qIn = xQueueCreate(8, sizeof(Entrata*));
  prefs.begin("tg", false);
  attivo = prefs.getBool("on", false);
  token = prefs.getString("token", "");
  notif = prefs.getUShort("notif", TN_PREDEFINITE);
  nChat = prefs.getBytesLength("chats") / sizeof(Chat);
  if (nChat > TG_MAX_CHAT) nChat = 0;
  if (nChat) prefs.getBytes("chats", chats, sizeof(Chat) * nChat);
  risp.max = TG_RISPOSTA_MAX;
  risp.buf = (char*)ps_malloc(TG_RISPOSTA_MAX + 1);
  // 10 KB: TLS e JSON della risposta (la memoria grande è nell'heap)
  xTaskCreatePinnedToCore(tgTask, "telegram", 10240, nullptr, 1, &task, 0);
}

// Dal loop: messaggi arrivati dal task "telegram". /start durante la finestra "Collega una chat" = chat
// autorizzata; fuori dalla finestra = rifiuto; il resto sono comandi. Avvisa la pagina se qualcosa è cambiato.
void telegramPoll() {
  Entrata* e;
  while (xQueueReceive(qIn, &e, 0) == pdTRUE) {
    if (e->collega) {
      if (linkFino && (int32_t)(millis() - linkFino) < 0) {
        if (nChat >= TG_MAX_CHAT) accoda(e->chat, "Ci sono già 4 chat collegate: togline una dalla pagina.");
        else {
          xSemaphoreTake(mtx, portMAX_DELAY);
          chats[nChat].id = e->chat;
          strlcpy(chats[nChat].nome, e->nome, sizeof(chats[nChat].nome));
          nChat++;
          xSemaphoreGive(mtx);
          salvaChat();
          linkFino = 0;
          accoda(e->chat, (String("✅ Chat collegata a ESP-NOW Home.\n\n") + AIUTO).c_str());
          notify(false, "Telegram: chat \"%s\" collegata", e->nome);
          cambiato = true;
        }
      } else {
        accoda(e->chat, "🔒 Questa chat non è collegata. Sulla pagina di ESP-NOW Home: Impostazioni → Collegamenti → "
                        "Telegram → \"Collega una chat\", poi scrivi di nuovo qui.");
      }
    } else {
      comando(e->chat, e->testo);
    }
    free(e);
  }
  if (linkFino && (int32_t)(millis() - linkFino) >= 0) { linkFino = 0; cambiato = true; }
  if (cambiato) { cambiato = false; uiTelegram(); }
}

bool telegramSet(bool on, const char* tok, uint16_t n, const char** err) {
  String t = tok ? String(tok) : token;
  t.trim();
  if (on && !t.length()) { *err = "Telegram: manca il token del bot (lo dà @BotFather)"; return false; }
  if (t.length() && (t.length() > 80 || t.indexOf(':') < 1)) { *err = "Telegram: il token non sembra giusto (numero:lettere)"; return false; }
  bool nuovoTok = t != token;
  if (nuovoTok) {
    prefs.putString("token", t);
    xSemaphoreTake(mtx, portMAX_DELAY);
    token = t;
    botNome[0] = 0;
    errore[0] = 0;
    gen = gen + 1;
    xSemaphoreGive(mtx);
  }
  if (on != attivo) { attivo = on; prefs.putBool("on", on); if (!on) gen = gen + 1; }
  if (n != notif) { notif = n; prefs.putUShort("notif", n); }
  if (task) xTaskNotifyGive(task);
  cambiato = true;
  return true;
}

void telegramLink() { linkFino = millis() + TG_LINK_MS; if (!linkFino) linkFino = 1; cambiato = true; }
void telegramLinkStop() { linkFino = 0; cambiato = true; }

bool telegramForget(int64_t chat) {
  bool tolta = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int k = 0; k < nChat; k++)
    if (chats[k].id == chat) { chats[k] = chats[--nChat]; tolta = true; break; }
  xSemaphoreGive(mtx);
  if (tolta) { salvaChat(); cambiato = true; }
  return tolta;
}

void telegramTest() { accoda(0, "👋 Prova da ESP-NOW Home: le notifiche arrivano."); }

void telegramJson(JsonObject o) {
  o["on"] = attivo;
  if (!mtx) return;   // prima di telegramBegin()
  o["hasToken"] = token.length() > 0;
  o["notif"] = notif;
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (botNome[0]) o["bot"] = (const char*)botNome;
  if (errore[0]) o["errore"] = (const char*)errore;
  JsonArray a = o["chats"].to<JsonArray>();
  for (int k = 0; k < nChat; k++) {
    JsonObject c = a.add<JsonObject>();
    c["id"] = chats[k].id;
    c["nome"] = (const char*)chats[k].nome;
  }
  xSemaphoreGive(mtx);
  if (linkFino) o["link"] = (uint32_t)(((int32_t)(linkFino - millis()) > 0 ? linkFino - millis() : 0) / 1000);
  o["inviati"] = inviati;
  o["ricevuti"] = ricevuti;
  o["persi"] = persi;
}
