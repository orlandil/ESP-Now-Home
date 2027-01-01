// Telecamera — server HTTP (esp_http_server: la diretta gira nel task del server sulla porta 81,
// così pagina, foto e archivio sulla porta 80 restano sempre disponibili).
//
// Porta 80 (tutte le risposte hanno Access-Control-Allow-Origin: *, per la pagina dell'ESP rete):
//   /                     pagina (con la rete di configurazione accesa e senza WiFi: scelta del WiFi)
//   /wifi                 scelta del WiFi
//   /etichetta            etichetta da stampare: QR della rete di configurazione e dell'indirizzo (etichetta.h)
//   /api/nome?v=giardino  nome scelto: http://giardino.local (vuoto = solo quello fisso con le cifre del MAC)
//   /enh.json             che dispositivo è (senza chiave: serve al programma che li cerca in rete, annuncio.h)
//   /foto.jpg             foto adesso
//   /api/stato            JSON: WiFi, ora, microSD, impostazioni, foto salvate
//   /api/config?intervallo=60&giorni=30&risoluzione=9&qualita=12&capovolta=0   (solo i parametri da cambiare)
//   /api/giorni           ["20261126", ...]        /api/ore?giorno=20261126   [{"ora":"20","n":60}, ...]
//   /api/foto?giorno=20261126&ora=20   ["201500", ...]   /sd/20261126/20/201500.jpg   la foto salvata
//   /api/eventi?giorno=20261126   [{"ora":"143022","n":40}, ...]   movimenti del giorno (dal più recente)
//   /api/evento?giorno=20261126&ora=143022   ["000", ...]   /sd/20261126/EV/143022/000.jpg   foto della raffica
//   /api/movimento        JSON: in corso, livello attuale e soglia (% della zona), per la taratura
//   /api/config?mov=1&sens=6&durata=30&fps=2&zona=<12 cifre esadecimali>   impostazioni del movimento
//   /api/flash?on=1       flash acceso/spento
//   /api/log              ultimi messaggi del firmware e dei driver (diagnostica senza cavo)
//   /api/log?sd=1         log completo sulla microSD (/log.txt, con data e ora); ?sd=vecchio il file precedente
//   /api/reti             reti WiFi visibili         POST /api/wifi (ssid=...&pass=...)  lo prova, lo salva se va  GET /api/wifi/esito
//   POST /api/ota         nuovo firmware (corpo = firmware.bin della camera)
// Porta 81:
//   /stream               diretta MJPEG (un solo spettatore alla volta, al massimo 10 minuti per collegamento)
// Porta 82 (solo citofono):
//   /audio                microfono: PCM 16 bit little endian, mono, 16 kHz, senza intestazione (un solo ascoltatore,
//                         al massimo 10 minuti; solo per prove: la pagina ascolta passando dall'ESP rete)
// Porta 80, solo citofono: /api/eco  misura il ritardo dell'eco (un soffio di 32 ms dall'altoparlante);
//                            /api/eco?aec=0|1  spegne/riaccende la cancellazione d'eco (prove, fino al riavvio)
// Con una chiave impostata (camKey) serve ?k=<chiave> o l'intestazione X-Key.
#include "ap_pass.h"
#include "camera.h"
#include <esp_http_server.h>
#include <WiFi.h>
#include <SD_MMC.h>
#include <Update.h>
#include <ArduinoJson.h>
#include "pagina.h"
#include "etichetta.h"
#include "riavvio.h"
#include "annuncio.h"
#include "wifi_prova.h"
#include <lwip/sockets.h>   // dopo Arduino: prima, INADDR_NONE non compila

#define STREAM_MAX_MS (10UL * 60000)

static httpd_handle_t web = nullptr, streamSrv = nullptr;
static volatile bool streaming = false;
#ifdef CITOFONO
static httpd_handle_t audioSrv = nullptr;
static volatile bool ascolto = false;
#endif

// ============================================================
// Utilità
// ============================================================
static String urlDecode(const char* s) {
  String out;
  for (; *s; s++) {
    if (*s == '+') out += ' ';
    else if (*s == '%' && s[1] && s[2]) {
      char h[3] = {s[1], s[2], 0};
      out += (char)strtol(h, nullptr, 16);
      s += 2;
    } else out += *s;
  }
  return out;
}

static String param(const char* q, const char* key) {
  char v[128];
  if (!q || httpd_query_key_value(q, key, v, sizeof(v)) != ESP_OK) return "";
  return urlDecode(v);
}

static String query(httpd_req_t* r, const char* key) {
  char q[256];
  if (httpd_req_get_url_query_str(r, q, sizeof(q)) != ESP_OK) return "";
  return param(q, key);
}

static void common(httpd_req_t* r) {
  httpd_resp_set_hdr(r, "Access-Control-Allow-Origin", "*");
}

static bool auth(httpd_req_t* r) {
  if (!camKey[0]) return true;
  String k = query(r, "k");
  if (!k.length()) {
    char h[40];
    if (httpd_req_get_hdr_value_str(r, "X-Key", h, sizeof(h)) == ESP_OK) k = h;
  }
  if (k == camKey) return true;
  common(r);
  httpd_resp_set_status(r, "401 Unauthorized");
  httpd_resp_sendstr(r, "chiave non valida");
  return false;
}

// Rete di configurazione accesa e WiFi di casa non collegato: la scelta del WiFi è libera
static bool setupMode() { return apAttivo() && !wifiCollegato(); }

// Chi chiede è collegato alla rete di configurazione (e non alla WiFi di casa)?
static bool dallAp(httpd_req_t* r) {
  if (!apAttivo()) return false;
  sockaddr_in6 a = {};
  socklen_t n = sizeof(a);
  if (getsockname(httpd_req_to_sockfd(r), (sockaddr*)&a, &n)) return false;
  uint32_t ip = a.sin6_family == AF_INET ? ((sockaddr_in*)&a)->sin_addr.s_addr : a.sin6_addr.un.u32_addr[3];
  return ip == (uint32_t)WiFi.softAPIP();
}

static esp_err_t sendJson(httpd_req_t* r, const String& s) {
  common(r);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, s.c_str(), s.length());
}

static esp_err_t sendError(httpd_req_t* r, const char* status, const char* msg) {
  common(r);
  httpd_resp_set_status(r, status);
  return httpd_resp_sendstr(r, msg);
}

// ============================================================
// Pagine e foto
// ============================================================
static esp_err_t hRoot(httpd_req_t* r) {
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  return httpd_resp_sendstr(r, setupMode() || dallAp(r) ? PAGINA_WIFI : PAGINA);
}

static esp_err_t hWifiPage(httpd_req_t* r) {
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  return httpd_resp_sendstr(r, PAGINA_WIFI);
}

static esp_err_t hFoto(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  camera_fb_t* fb = camGrab();
  if (!fb) return sendError(r, "503 Service Unavailable", "foto non riuscita");
  common(r);
  httpd_resp_set_type(r, "image/jpeg");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  esp_err_t e = httpd_resp_send(r, (const char*)fb->buf, fb->len);
  camRelease(fb);
  return e;
}

static esp_err_t hStream(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  if (streaming) return sendError(r, "503 Service Unavailable", "diretta gia' in uso");
  streaming = true;
  common(r);
  httpd_resp_set_type(r, "multipart/x-mixed-replace;boundary=enhframe");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  uint32_t t0 = millis();
  esp_err_t e = ESP_OK;
  char head[96];
  while (e == ESP_OK && millis() - t0 < STREAM_MAX_MS) {
    camera_fb_t* fb = camGrab();
    if (!fb) { e = ESP_FAIL; break; }
    int n = snprintf(head, sizeof(head), "\r\n--enhframe\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
                     (unsigned)fb->len);
    e = httpd_resp_send_chunk(r, head, n);
    if (e == ESP_OK) e = httpd_resp_send_chunk(r, (const char*)fb->buf, fb->len);
    camRelease(fb);
  }
  streaming = false;
  return ESP_OK;  // collegamento chiuso dallo spettatore o tempo scaduto
}

#ifdef CITOFONO
static esp_err_t hAudio(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  if (!citofonoAudio()) return sendError(r, "503 Service Unavailable", "audio non disponibile");
  if (ascolto) return sendError(r, "503 Service Unavailable", "audio gia' in ascolto");
  ascolto = true;
  common(r);
  httpd_resp_set_type(r, "application/octet-stream");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  static int16_t buf[256];
  uint32_t t0 = millis();
  Log.println("Audio: qualcuno ascolta");
  while (millis() - t0 < STREAM_MAX_MS) {
    size_t n = citofonoMic(buf, 256);
    if (n && httpd_resp_send_chunk(r, (const char*)buf, n * 2) != ESP_OK) break;
  }
  httpd_resp_send_chunk(r, nullptr, 0);
  Log.println("Audio: ascolto finito");
  ascolto = false;
  return ESP_OK;
}

static esp_err_t hEco(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  String a = query(r, "aec");
  return sendJson(r, citofonoEco(a.length() ? a.toInt() : -1));
}
#endif

// ============================================================
// API
// ============================================================
static String statoJson() {
  JsonDocument d;
  d["ip"] = WiFi.localIP().toString();
  d["ssid"] = wifiSsid();
  d["apSsid"] = CAM_AP_SSID;
  d["indirizzo"] = String(annuncioUnico) + ".local";
  d["nome"] = (const char*)annuncioScelto;
  d["apPass"] = apPassword("cam");   // /api/stato vuole la chiave (se la telecamera è abbinata)
  d["wifi"] = wifiCollegato();
  if (wifiCollegato()) d["rssi"] = WiFi.RSSI();
  d["oraOk"] = oraValida();
  d["ora"] = (uint32_t)time(nullptr);
  d["uptime"] = millis() / 1000;
  JsonObject sd = d["sd"].to<JsonObject>();
  sd["ok"] = sdPronta();
  sd["totale"] = (uint32_t)(sdTotale() >> 20);
  sd["usata"] = (uint32_t)(sdUsata() >> 20);
  if (!sdPronta()) sd["errore"] = sdErrore();
  sdInfoJson(sd);
  cancellaJson(d["cancella"].to<JsonObject>());
  d["salvate"] = fotoSalvate();
  d["ultima"] = ultimaFoto();
  d["diretta"] = (bool)streaming;
  d["chiave"] = camKey[0] != 0;
#ifdef CITOFONO
  d["audio"] = citofonoAudio();   // la pagina dell'ESP rete mostra "Ascolta"
  d["ascolto"] = (bool)ascolto;
#endif
  d["espRete"] = enhCollegata();
  if (enhIdNodo()) d["id"] = enhIdNodo();
#ifdef CAM_RGB_PIN
  d["flash"] = true;  // LED RGB in bianco
#else
  d["flash"] = FLASH_LED >= 0;
#endif
  camStatoJson(d["camera"].to<JsonObject>());
  JsonObject c = d["cfg"].to<JsonObject>();
  c["intervallo"] = cfg.intervallo;
  c["giorni"] = cfg.giorni;
  c["risoluzione"] = cfg.risoluzione;
  c["qualita"] = cfg.qualita;
  c["capovolta"] = cfg.capovolta;
  c["specchiata"] = cfg.specchiata;
  camRegJson(d["reg"].to<JsonObject>());
  JsonObject m = d["mov"].to<JsonObject>();
  m["attivo"] = mcfg.attivo;
  m["sens"] = mcfg.sensibilita;
  m["durata"] = mcfg.durata;
  m["fps"] = mcfg.fps;
  char z[17];
  snprintf(z, sizeof(z), "%012llx", (unsigned long long)(mcfg.zona ? mcfg.zona : MOV_ZONA_TUTTA));
  m["zona"] = z;
  movStatoJson(d["movimento"].to<JsonObject>());
  String s;
  serializeJson(d, s);
  return s;
}

static esp_err_t hStato(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  return sendJson(r, statoJson());
}

// Senza chiave: solo tipo, nome, MAC e versione (vedi annuncio.h)
static esp_err_t hAnnuncio(httpd_req_t* r) { return sendJson(r, annuncioJson(CAM_RUOLO, annuncioVersione(), camKey[0] != 0)); }

static esp_err_t hConfig(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  char q[256];
  if (httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK) {
    String v;
    bool cam = false;
    if ((v = param(q, "intervallo")).length()) cfg.intervallo = constrain(v.toInt(), 0, 3600);
    if ((v = param(q, "giorni")).length()) cfg.giorni = constrain(v.toInt(), 0, 3650);
    if ((v = param(q, "risoluzione")).length()) { cfg.risoluzione = constrain(v.toInt(), FRAMESIZE_QVGA, FRAMESIZE_UXGA); cam = true; }
    if ((v = param(q, "qualita")).length()) { cfg.qualita = constrain(v.toInt(), 4, 63); cam = true; }
    if ((v = param(q, "capovolta")).length()) { cfg.capovolta = v.toInt() ? 1 : 0; cam = true; }
    if ((v = param(q, "specchiata")).length()) { cfg.specchiata = v.toInt() ? 1 : 0; cam = true; }
    // regolazioni: reg=<nome>&v=<valore> (vedi REG_NOMI in foto.cpp), reg=predefinite = tutte come le lascia il driver
    bool riavvia = false;
    if ((v = param(q, "reg")).length()) {
      int i, lo, hi;
      if (v == "predefinite") {
        cfg.regMask = 0;
        riavvia = cam = true;
      } else if (camRegNome(v.c_str(), i) && camRegLimiti(i, lo, hi) && param(q, "v").length()) {
        cfg.reg[i] = constrain(param(q, "v").toInt(), lo, hi);
        cfg.regMask |= 1UL << i;
        cam = true;
      } else {
        return sendError(r, "400 Bad Request", "regolazione sconosciuta");
      }
    }
    bool mov = false;
    if ((v = param(q, "mov")).length()) { mcfg.attivo = v.toInt() ? 1 : 0; mov = true; }
    if ((v = param(q, "sens")).length()) { mcfg.sensibilita = constrain(v.toInt(), 1, 10); mov = true; }
    if ((v = param(q, "durata")).length()) mcfg.durata = constrain(v.toInt(), 5, 300);
    if ((v = param(q, "fps")).length()) mcfg.fps = constrain(v.toInt(), 1, 2);
    if ((v = param(q, "zona")).length()) {
      uint64_t z = strtoull(v.c_str(), nullptr, 16) & MOV_ZONA_TUTTA;
      mcfg.zona = z ? z : MOV_ZONA_TUTTA;
      mov = true;
    }
    if (cam) camApplyConfig(riavvia);
    if (cam || mov) movReset();
    if (mov) enhMovimento(movInCorso());  // anche acceso/spento: l'ESP rete aggiorna la scheda
    configSave();
  }
  return sendJson(r, statoJson());
}

// Cancellazione: /api/cancella?periodo=ora|oggi|settimana|tutto&foto=0|1&log=0|1 (come nei browser: ultima ora,
// da mezzanotte, ultimi 7 giorni, tutto). Si fa in sottofondo: l'avanzamento è in /api/stato → cancella.
static esp_err_t hCancella(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  if (!sdPronta()) return sendError(r, "409 Conflict", "microSD assente");
  String p = query(r, "periodo");
  bool foto = query(r, "foto") != "0", log = query(r, "log") != "0";
  if (!foto && !log) return sendError(r, "400 Bad Request", "niente da cancellare");
  time_t now = time(nullptr), da = 0;
  if (p != "tutto") {
    if (!oraValida()) return sendError(r, "409 Conflict", "ora non ancora sincronizzata");
    if (p == "ora") da = now - 3600;
    else if (p == "settimana") da = now - 7 * 86400;
    else if (p == "oggi") {
      struct tm t;
      localtime_r(&now, &t);
      t.tm_hour = t.tm_min = t.tm_sec = 0;
      t.tm_isdst = -1;
      da = mktime(&t);
    } else return sendError(r, "400 Bad Request", "periodo non valido");
  }
  if (!cancellaAvvia(da, foto, log)) return sendError(r, "409 Conflict", "cancellazione già in corso");
  Log.printf("Archivio: cancellazione richiesta (%s%s%s)\n", p.c_str(), foto ? ", foto" : "", log ? ", log" : "");
  return sendJson(r, statoJson());
}

static esp_err_t hGiorni(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  return sendJson(r, sdPronta() ? listaGiorni() : "[]");
}

static esp_err_t hOre(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  String g = query(r, "giorno");
  if (!nomeValido(g, 8)) return sendError(r, "400 Bad Request", "giorno non valido");
  return sendJson(r, listaOre(g));
}

static esp_err_t hListaFoto(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  String g = query(r, "giorno"), h = query(r, "ora");
  if (!nomeValido(g, 8) || !nomeValido(h, 2)) return sendError(r, "400 Bad Request", "giorno o ora non validi");
  return sendJson(r, listaFoto(g, h));
}

static esp_err_t hEventi(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  String g = query(r, "giorno");
  if (!nomeValido(g, 8)) return sendError(r, "400 Bad Request", "giorno non valido");
  return sendJson(r, sdPronta() ? listaEventi(g) : "[]");
}

static esp_err_t hEvento(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  String g = query(r, "giorno"), e = query(r, "ora");
  if (!nomeValido(g, 8) || !nomeValido(e, 6)) return sendError(r, "400 Bad Request", "giorno o ora non validi");
  return sendJson(r, listaEvento(g, e));
}

static esp_err_t hMovimento(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  JsonDocument d;
  movStatoJson(d.to<JsonObject>());
  String s;
  serializeJson(d, s);
  return sendJson(r, s);
}

// /sd/AAAAMMGG/HH/HHMMSS.jpg  oppure  /sd/AAAAMMGG/EV/HHMMSS/NNN.jpg (raffica)
static bool sdPathOk(const String& u) {
  if (!u.endsWith(".jpg") || u.length() < 22 || !nomeValido(u.substring(4, 12), 8) || u[12] != '/') return false;
  if (u.length() == 4 + 8 + 1 + 2 + 1 + 6 + 4)
    return nomeValido(u.substring(13, 15), 2) && u[15] == '/' && nomeValido(u.substring(16, 22), 6);
  if (u.length() == 4 + 8 + 1 + 2 + 1 + 6 + 1 + 3 + 4)
    return u.substring(13, 15) == "EV" && u[15] == '/' && nomeValido(u.substring(16, 22), 6) && u[22] == '/' &&
           nomeValido(u.substring(23, 26), 3);
  return false;
}

static esp_err_t hSd(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  String uri = r->uri;
  int qm = uri.indexOf('?');
  if (qm >= 0) uri = uri.substring(0, qm);
  if (!sdPathOk(uri)) return sendError(r, "400 Bad Request", "percorso non valido");
  File f = SD_MMC.open(uri.substring(3));
  if (!f) return sendError(r, "404 Not Found", "foto non trovata");
  common(r);
  httpd_resp_set_type(r, "image/jpeg");
  httpd_resp_set_hdr(r, "Cache-Control", "public, max-age=86400");  // una foto salvata non cambia più
  static uint8_t buf[4096];
  size_t n;
  esp_err_t e = ESP_OK;
  while (e == ESP_OK && (n = f.read(buf, sizeof(buf))) > 0) e = httpd_resp_send_chunk(r, (const char*)buf, n);
  f.close();
  if (e == ESP_OK) httpd_resp_send_chunk(r, nullptr, 0);
  return ESP_OK;
}

static esp_err_t hLog(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  String sd = query(r, "sd");
  if (sd.length()) {
    File f = SD_MMC.open(sd == "vecchio" ? LOG_SD_OLD : LOG_SD);
    if (!f) return sendError(r, "404 Not Found", "log non trovato sulla microSD");
    common(r);
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    static uint8_t buf[2048];
    size_t n;
    esp_err_t e = ESP_OK;
    while (e == ESP_OK && (n = f.read(buf, sizeof(buf))) > 0) e = httpd_resp_send_chunk(r, (const char*)buf, n);
    f.close();
    if (e == ESP_OK) httpd_resp_send_chunk(r, nullptr, 0);
    return ESP_OK;
  }
  common(r);
  httpd_resp_set_type(r, "text/plain; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  String t = logText();
  return httpd_resp_send(r, t.c_str(), t.length());
}

static esp_err_t hFlash(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  bool on = query(r, "on").toInt() != 0;
  flashSet(on);
  return sendJson(r, on ? "{\"flash\":true}" : "{\"flash\":false}");
}

// Prova di un pin libero (per trovare il LED del flash di una scheda): /api/pin?n=48&v=1
static esp_err_t hPin(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
#if defined(CITOFONO)
  static const int liberi[] = {45, 48};   // 1, 2, 3, 14, 21, 41, 42, 46, 47: audio (ES8388, I2S, amplificatore) e pulsante K2
#elif defined(CAM_BOARD_S3)
  static const int liberi[] = {1, 2, 3, 14, 21, 41, 42, 45, 46, 47, 48};  // niente camera, microSD, PSRAM, USB, UART
#else
  static const int liberi[] = {4, 12, 13, 33};
#endif
  int n = query(r, "n").toInt();
  bool ok = false;
  for (int p : liberi) ok |= p == n && query(r, "n").length();
  if (!ok) return sendError(r, "400 Bad Request", "pin non permesso");
  pinMode(n, OUTPUT);
  digitalWrite(n, query(r, "v").toInt() ? HIGH : LOW);
  return sendJson(r, "{\"ok\":true}");
}

static esp_err_t hReti(httpd_req_t* r) {
  if (!setupMode() && !auth(r)) return ESP_OK;
  int n = WiFi.scanNetworks();
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int k = 0; k < n && k < 30; k++) {
    if (!WiFi.SSID(k).length()) continue;
    JsonObject o = a.add<JsonObject>();
    o["ssid"] = WiFi.SSID(k);
    o["rssi"] = WiFi.RSSI(k);
  }
  WiFi.scanDelete();
  String s;
  serializeJson(d, s);
  return sendJson(r, s);
}

static esp_err_t hWifiSave(httpd_req_t* r) {
  if (!setupMode() && !auth(r)) return ESP_OK;
  char body[512] = {0};
  int len = r->content_len < sizeof(body) - 1 ? r->content_len : sizeof(body) - 1;
  int got = 0;
  while (got < len) {
    int n = httpd_req_recv(r, body + got, len - got);
    if (n <= 0) return sendError(r, "400 Bad Request", "dati non ricevuti");
    got += n;
  }
  String s = param(body, "ssid"), p = param(body, "pass");
  if (!s.length()) return sendError(r, "400 Bad Request", "scegli una rete");
  if (s.length() > 32 || p.length() > 64) return sendError(r, "400 Bad Request", "nome o password troppo lunghi");
  nomeSalva(annuncioPulisci(param(body, "nome")).c_str());
  if (param(body, "forza") == "1") {   // rete che adesso non si può provare (telecamera preparata per un'altra casa)
    sendJson(r, "{\"salvato\":true}");
    wifiSalva(s.c_str(), p.c_str());  // riavvia
    return ESP_OK;
  }
  if (!wifiCambia(s.c_str(), p.c_str())) return sendError(r, "409 Conflict", "prova già in corso");
  return sendJson(r, "{\"prova\":true}");
}

// Com'è andata la prova del WiFi: la pagina di configurazione la chiede ogni secondo
static esp_err_t hWifiEsito(httpd_req_t* r) {
  if (!dallAp(r) && !setupMode() && !auth(r)) return ESP_OK;
  WifiProva st = wifiProvaStato;
  JsonDocument d;
  d["stato"] = wifiProvaStatoNome();
  if (st == WP_ERRORE) d["errore"] = wifiProvaErrore();
  if (st == WP_OK) {
    d["ssid"] = wifiSsid();
    d["ip"] = WiFi.localIP().toString();
  }
  String s;
  serializeJson(d, s);
  return sendJson(r, s);
}

static esp_err_t hNome(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  char q[256] = "";
  httpd_req_get_url_query_str(r, q, sizeof(q));
  String v = param(q, "v"), n = annuncioPulisci(v);
  if (v.length() && !n.length()) return sendError(r, "400 Bad Request", "nome non utilizzabile");
  if (n.length() && n != annuncioScelto && (uint32_t)MDNS.queryHost(n.c_str(), 1500))
    return sendError(r, "409 Conflict", "nome già usato da un altro dispositivo");
  nomeSalva(n.c_str());
  return sendJson(r, statoJson());
}

// Impostazioni di fabbrica: POST, così un indirizzo aperto per sbaglio non cancella niente
static esp_err_t hFabbrica(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  sendJson(r, "{\"ok\":true}");
  fabbricaChiedi();
  return ESP_OK;
}

// Etichetta da stampare: i dati (anche la password della rete di configurazione) li chiede a /api/stato, con la chiave
static esp_err_t hEtichetta(httpd_req_t* r) {
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  return httpd_resp_sendstr(r, PAGINA_ETICHETTA);
}

// Aggiornamento del firmware: solo un .bin per ESP32 con la carta d'identità della camera
static esp_err_t hOta(httpd_req_t* r) {
  if (!auth(r)) return ESP_OK;
  size_t total = r->content_len;
  if (!total) return sendError(r, "411 Length Required", "manca il file");
  static char buf[2048];
  static const char PAT[] = "ENHFW1|" CAM_RUOLO "|";  // telecamera e citofono non si scambiano il firmware
#ifdef CITOFONO
  // fino al 2026-12-10 il citofono si chiamava "campanello": il firmware vecchio va ancora bene (per tornare indietro),
  // e questa stringa nel .bin nuovo fa sì che il firmware vecchio accetti il nuovo
  static const char PAT_VECCHIO[] = "ENHFW1|campanello|";
#endif
  std::string window;
  bool marker = false, first = true;
  size_t got = 0;
  while (got < total) {
    int n = httpd_req_recv(r, buf, sizeof(buf));
    if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (n <= 0) { Update.abort(); return sendError(r, "400 Bad Request", "trasferimento interrotto"); }
    if (first) {
      first = false;
      uint16_t chip = n >= 14 ? (uint8_t)buf[12] | ((uint8_t)buf[13] << 8) : 0xFFFF;
      if (n < 14 || (uint8_t)buf[0] != 0xE9 || chip != CONFIG_IDF_FIRMWARE_CHIP_ID)
        return sendError(r, "400 Bad Request", "non e' un firmware per questa scheda (ESP32)");
      enhAnnunciaRiavvio("aggiornamento");   // prima di scrivere: se non torna, l'ESP rete sa che stava aggiornando
      if (!Update.begin(total)) return sendError(r, "413 Payload Too Large", Update.errorString());
    }
    if (!marker) {
      window.append(buf, n);
      marker = window.find(PAT) != std::string::npos;
#ifdef CITOFONO
      marker = marker || window.find(PAT_VECCHIO) != std::string::npos;
#endif
      if (window.size() > 32) window.erase(0, window.size() - 32);
    }
    if (Update.write((uint8_t*)buf, n) != (size_t)n) { Update.abort(); return sendError(r, "500 Internal Server Error", Update.errorString()); }
    got += n;
  }
  if (!marker) { Update.abort(); return sendError(r, "400 Bad Request", "non e' il firmware \"" CAM_RUOLO "\" di ESP-NOW Home"); }
  if (!Update.end(true)) return sendError(r, "500 Internal Server Error", Update.errorString());
  sendJson(r, "{\"ok\":true,\"msg\":\"Telecamera aggiornata: riavvio\"}");
  Log.println("Firmware aggiornato: riavvio");
  delay(1000);
  riavvia();  // vedi riavvio.h
  return ESP_OK;
}

// ============================================================
static void reg(httpd_handle_t s, const char* uri, httpd_method_t m, esp_err_t (*h)(httpd_req_t*)) {
  httpd_uri_t u = {};
  u.uri = uri;
  u.method = m;
  u.handler = h;
  httpd_register_uri_handler(s, &u);
}

void httpBegin() {
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.server_port = 80;
  c.ctrl_port = 32768;
  c.max_uri_handlers = 30;
  c.stack_size = 8192;
  c.lru_purge_enable = true;
  c.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&web, &c) == ESP_OK) {
    reg(web, "/", HTTP_GET, hRoot);
    reg(web, "/wifi", HTTP_GET, hWifiPage);
    reg(web, "/enh.json", HTTP_GET, hAnnuncio);
    reg(web, "/etichetta", HTTP_GET, hEtichetta);
    reg(web, "/api/nome", HTTP_GET, hNome);
    reg(web, "/foto.jpg", HTTP_GET, hFoto);
    reg(web, "/api/stato", HTTP_GET, hStato);
    reg(web, "/api/config", HTTP_GET, hConfig);
    reg(web, "/api/giorni", HTTP_GET, hGiorni);
    reg(web, "/api/cancella", HTTP_GET, hCancella);
    reg(web, "/api/ore", HTTP_GET, hOre);
    reg(web, "/api/foto", HTTP_GET, hListaFoto);
    reg(web, "/api/flash", HTTP_GET, hFlash);
    reg(web, "/api/eventi", HTTP_GET, hEventi);
    reg(web, "/api/evento", HTTP_GET, hEvento);
    reg(web, "/api/movimento", HTTP_GET, hMovimento);
    reg(web, "/api/log", HTTP_GET, hLog);
    reg(web, "/api/pin", HTTP_GET, hPin);
    reg(web, "/api/reti", HTTP_GET, hReti);
#ifdef CITOFONO
    reg(web, "/api/eco", HTTP_GET, hEco);
#endif
    reg(web, "/api/wifi", HTTP_POST, hWifiSave);
    reg(web, "/api/wifi/esito", HTTP_GET, hWifiEsito);
    reg(web, "/api/ota", HTTP_POST, hOta);
    reg(web, "/api/fabbrica", HTTP_POST, hFabbrica);
    reg(web, "/sd/*", HTTP_GET, hSd);
    reg(web, "/*", HTTP_GET, hRoot);  // portale: qualsiasi indirizzo porta alla pagina
  }
  httpd_config_t s = HTTPD_DEFAULT_CONFIG();
  s.server_port = 81;
  s.ctrl_port = 32769;
  s.stack_size = 4096;
  s.lru_purge_enable = true;
  if (httpd_start(&streamSrv, &s) == ESP_OK) reg(streamSrv, "/stream", HTTP_GET, hStream);
#ifdef CITOFONO
  httpd_config_t a = HTTPD_DEFAULT_CONFIG();
  a.server_port = 82;
  a.ctrl_port = 32770;
  a.stack_size = 4096;
  a.lru_purge_enable = true;
  if (httpd_start(&audioSrv, &a) == ESP_OK) reg(audioSrv, "/audio", HTTP_GET, hAudio);
#endif
}
