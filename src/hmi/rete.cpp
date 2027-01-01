#include "wifi_vivo.h"
#include "rete.h"
#include "ancs.h"
#include "ui.h"
#include "schermo.h"
#include "audio.h"
#include "sensore.h"
#include "versione.h"
#include "diag_comune.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_random.h>
#include <esp_mac.h>
#include <esp_wifi.h>
#include <fcntl.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <mdns.h>
#include "annuncio.h"
#include <algorithm>

static const uint32_t RETRY_MS = 5000;
static const uint32_t AUTH_FAIL_RETRY_MS = 65000;  // PIN sbagliato: oltre il blocco di 1 min dell'ESP rete
static const uint32_t CONNECT_TIMEOUT_MS = 5000;
static const uint32_t MDNS_TIMEOUT_MS = 3000;
static const uint32_t PING_MS = 30000;
static const uint32_t RX_TIMEOUT_MS = 20000;       // l'ESP rete manda un battito ogni 5 s
static const size_t MAX_MESSAGE = 65536;           // fotografia con 60 dispositivi

Impostazioni imp;
uint32_t verNodi, verMeteo, verCal, verStato, verMsg, verSuono, verRisposto;
uint32_t verSistema = 0, verTuya = 0, alexaLinkFine = 0, alimRicevuto = 0;
static JsonDocument sis;             // ultimi dati di sistema dell'ESP rete (vedi sistema())
static std::string pinNuovo;         // PIN appena chiesto all'ESP rete, in attesa della sua risposta
static const char* const SISTEMA[] = {"wifi", "casa", "fan", "alim", "mqtt", "sd", "alexa", "aggiorna", "tuya"};

static void prendiSistema(JsonDocument& d) {
  bool cambiato = false;
  for (const char* k : SISTEMA)
    if (d[k].is<JsonObject>()) {
      sis[k] = d[k];
      cambiato = true;
      if (!strcmp(k, "alim")) alimRicevuto = millis();   // "da" (secondi) vale da questo momento
      if (!strcmp(k, "tuya")) verTuya++;
      if (!strcmp(k, "alexa")) {
        int s = d[k]["link"] | 0;
        alexaLinkFine = s > 0 ? millis() + s * 1000UL : 0;
      }
    }
  if (cambiato) verSistema++;
}
JsonObjectConst sistema(const char* chiave) { return sis[chiave].as<JsonObjectConst>(); }
bool alexaAttiva = false, mqttAttivo = false;
static Ricerca ric;
uint32_t verRicerca = 0;
const Ricerca& ricercaNodi() { return ric; }

static void leggiRicerca(JsonObjectConst p) {
  ric.aperta = p["open"] | false;
  ric.fine = millis() + (uint32_t)(p["left"] | 0) * 1000;
  ric.trovati.clear();
  for (JsonObjectConst f : p["found"].as<JsonArrayConst>())
    ric.trovati.push_back({f["n"] | -1, f["mac"] | "", f["type"] | "", f["known"] | "", f["channels"] | 1, f["rssi"] | 0, f["via"] | ""});
  verRicerca++;
}
std::string ultimoMsg;
bool ultimoMsgErrore;
uint16_t suonatoId;
std::string suonatoNome;
uint16_t rispostoId;
std::string rispostoDa;

static Preferences prefs;
// ultimo indirizzo dell'ESP rete con cui l'accesso è riuscito (NVS "hmi"/"ipRete"): se la ricerca mDNS non risponde
// si prova questo. Senza, un pannello restava fuori finché l'ESP rete o il pannello non si riavviavano.
static uint32_t ipBuono = 0;
static std::vector<Nodo> lista;
static Meteo met;
static Calendari cals;

enum WsStato : uint8_t { WS_IDLE, WS_RESOLVING, WS_CONNECTING, WS_HANDSHAKE, WS_OPEN };
static WsStato ws = WS_IDLE;
static int sock = -1;
static mdns_search_once_t* ricerca = nullptr;
static uint32_t prossimo = 0, da = 0, ultimoRx = 0, ultimoPing = 0;
static std::string rx, frammento;
static bool dentro = false, pinErrato = false;

// ============================================================
// Impostazioni (NVS "hmi"): si scrivono solo quando cambiano
// ============================================================
static void impCarica() {
  prefs.begin("hmi", false);
  imp.ssid = prefs.getString("ssid", "");
  imp.pass = prefs.getString("pass", "");
  imp.host = prefs.getString("host", "esp-now-home.local");
  imp.pin = prefs.getString("pin", "");
  imp.luce = prefs.getInt("luce", 100);
  imp.luceRiposo = prefs.getInt("luceRip", 30);
  imp.riposoS = prefs.getInt("riposo", 30);
  imp.rotazione = prefs.getInt("rotaz", SCHERMO_180 ? 180 : 0);
  imp.esterno = prefs.getUShort("esterno", 0);
  imp.interno = prefs.getUShort("interno", 0xFFFF);  // di serie il sensore del pannello (ID_PANNELLO)
  imp.info = prefs.getString("info", "");
  ipBuono = prefs.getUInt("ipRete", 0);
}

void impSalva() {
  if (prefs.getString("ssid", "") != imp.ssid) prefs.putString("ssid", imp.ssid);
  if (prefs.getString("pass", "") != imp.pass) prefs.putString("pass", imp.pass);
  if (prefs.getString("host", "esp-now-home.local") != imp.host) prefs.putString("host", imp.host);
  if (prefs.getString("pin", "") != imp.pin) { prefs.putString("pin", imp.pin); pinErrato = false; prossimo = millis(); }
  if (prefs.getInt("luce", 100) != imp.luce) prefs.putInt("luce", imp.luce);
  if (prefs.getInt("luceRip", 30) != imp.luceRiposo) prefs.putInt("luceRip", imp.luceRiposo);
  if (prefs.getInt("riposo", 30) != imp.riposoS) prefs.putInt("riposo", imp.riposoS);
  if (prefs.getInt("rotaz", SCHERMO_180 ? 180 : 0) != imp.rotazione) prefs.putInt("rotaz", imp.rotazione);
  if (prefs.getUShort("esterno", 0) != imp.esterno) prefs.putUShort("esterno", imp.esterno);
  if (prefs.getUShort("interno", 0xFFFF) != imp.interno) prefs.putUShort("interno", imp.interno);
  if (prefs.getString("info", "") != imp.info) prefs.putString("info", imp.info);
}

// ============================================================
// WebSocket (client RFC 6455 minimo, come il componente ESPHome hmi/components/espnow_home)
// ============================================================
static std::string b64(const uint8_t* in, size_t len) {
  static const char* const T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (size_t i = 0; i < len; i += 3) {
    uint32_t v = in[i] << 16 | (i + 1 < len ? in[i + 1] << 8 : 0) | (i + 2 < len ? in[i + 2] : 0);
    out += T[(v >> 18) & 63];
    out += T[(v >> 12) & 63];
    out += i + 1 < len ? T[(v >> 6) & 63] : '=';
    out += i + 2 < len ? T[v & 63] : '=';
  }
  return out;
}

// ultimo motivo di scollegamento, per /  (diagnosi di un pannello che resta fuori)
static char motivo[48] = "";
static uint32_t scollegamenti = 0;
const char* reteUltimoMotivo() { return motivo; }
uint32_t reteScollegamenti() { return scollegamenti; }

static void chiudi(const char* perche, uint32_t riprova = RETRY_MS) {
  if (ws != WS_IDLE || dentro) { strlcpy(motivo, perche, sizeof(motivo)); scollegamenti++; }
  if (ricerca) { mdns_query_async_delete(ricerca); ricerca = nullptr; }
  if (sock >= 0) { ::close(sock); sock = -1; }
  if (ws != WS_IDLE) Serial.printf("ESP rete: scollegato (%s)\n", perche);
  ws = WS_IDLE;
  if (dentro) { dentro = false; verNodi++; }
  rx.clear();
  frammento.clear();
  prossimo = millis() + riprova;
  verStato++;
}

static bool inviaFrame(uint8_t op, const char* dati, size_t len) {
  if (sock < 0 || len >= 65536) return false;
  std::string f;
  f.reserve(len + 8);
  f += (char)(0x80 | op);
  if (len < 126) f += (char)(0x80 | len);
  else { f += (char)(0x80 | 126); f += (char)(len >> 8); f += (char)(len & 0xFF); }
  uint8_t m[4];
  esp_fill_random(m, 4);
  f.append((const char*)m, 4);
  for (size_t i = 0; i < len; i++) f += (char)(dati[i] ^ m[i & 3]);
  size_t off = 0;
  uint32_t t0 = millis();
  while (off < f.size()) {
    int n = ::send(sock, f.data() + off, f.size() - off, 0);
    if (n > 0) off += n;
    else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && millis() - t0 < 300) delay(1);
    else { chiudi("invio non riuscito"); return false; }
  }
  return true;
}

static bool inviaJson(JsonDocument& d);
static uint16_t audioId = 0;   // citofono con cui si parla (0 = nessuna chiamata)
static bool parlo = false;
static void audioComandi(bool on) {
  if (!dentro || !audioId) return;
  JsonDocument d;
  d["cmd"] = "listen"; d["id"] = audioId; d["on"] = on;
  inviaJson(d);
  if (!parlo) return;
  JsonDocument t;
  t["cmd"] = "talk"; t["id"] = audioId; t["on"] = on;
  inviaJson(t);
}

static bool inviaJson(JsonDocument& d) {
  if (ws != WS_OPEN) return false;
  std::string s;
  serializeJson(d, s);
  return inviaFrame(0x1, s.data(), s.size());
}

static uint32_t ipRete = 0;          // dell'ESP rete, per lo storico
static std::vector<EventoStorico> evNuovi;
uint32_t eventiTot = 0;

static void apriSocket(uint32_t ip) {
  ipRete = ip;
  sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sock < 0) { prossimo = millis() + RETRY_MS; return; }
  ::fcntl(sock, F_SETFL, ::fcntl(sock, F_GETFL, 0) | O_NONBLOCK);
  int uno = 1;
  ::setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &uno, sizeof(uno));
  struct sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(80);
  a.sin_addr.s_addr = ip;
  if (::connect(sock, (struct sockaddr*)&a, sizeof(a)) < 0 && errno != EINPROGRESS) { chiudi("collegamento rifiutato"); return; }
  ws = WS_CONNECTING;
  da = millis();
}

// nome .local: ricerca mDNS asincrona a ogni collegamento (se l'ESP rete cambia IP si ritrova da sola)
static void collega() {
  if (!imp.pin.length()) return;
  String h = imp.host;
  if (h.endsWith(".local")) {
    ricerca = mdns_query_async_new(h.substring(0, h.length() - 6).c_str(), nullptr, nullptr, MDNS_TYPE_A, MDNS_TIMEOUT_MS, 1, nullptr);
    if (!ricerca) {
      if (ipBuono) { strlcpy(motivo, "ricerca mDNS non partita: ultimo indirizzo", sizeof(motivo)); apriSocket(ipBuono); }
      else prossimo = millis() + RETRY_MS;
      return;
    }
    ws = WS_RESOLVING;
    da = millis();
    verStato++;
    return;
  }
  struct addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo* res = nullptr;
  if (getaddrinfo(h.c_str(), "80", &hints, &res) != 0 || !res) { prossimo = millis() + 2 * RETRY_MS; return; }
  uint32_t ip = ((struct sockaddr_in*)res->ai_addr)->sin_addr.s_addr;
  freeaddrinfo(res);
  apriSocket(ip);
  verStato++;
}

// ============================================================
// Messaggi
// ============================================================
ListeAlexa listeAlexa;
uint32_t verListe = 0;
static void leggiListe(JsonObjectConst o) {
  ListeAlexa l;
  l.collegate = o["collegate"] | false;
  l.scaduta = o["scaduta"] | false;
  l.sito = o["sito"] | "";
  l.errore = o["errore"] | "";
  l.fa = o["fa"].is<int>() ? o["fa"].as<int>() : -1;
  for (JsonObjectConst x : o["liste"].as<JsonArrayConst>()) {
    ListaAlexa a;
    a.tipo = x["tipo"] | "";
    a.nome = x["nome"] | "";
    for (JsonObjectConst v : x["voci"].as<JsonArrayConst>()) {
      VoceLista vl;
      vl.id = v["id"] | "";
      vl.nome = v["n"] | "";
      vl.fatta = v["f"] | false;
      vl.attesa = v["a"] | 0;
      a.voci.push_back(vl);
    }
    l.liste.push_back(a);
  }
  for (JsonObjectConst x : o["sveglie"]["v"].as<JsonArrayConst>()) {
    ListeAlexa::Sveglia v;
    v.tipo = (x["t"] | "T")[0];
    v.eco = x["e"] | "";
    v.nome = x["n"] | "";
    v.quando = x["q"] | (int64_t)0;
    v.pausa = x["p"].is<int>() ? x["p"].as<int>() : -1;
    l.sveglie.push_back(v);
  }
  listeAlexa = l;
  verListe++;
}

static void leggiNodo(JsonObjectConst o, Nodo& n) {
  n.id = o["id"] | 0;
  n.nome = o["name"] | "";
  n.stanza = o["room"] | "";
  n.tipo = o["typeId"] | 0;
  n.canali = o["channels"] | 1;
  n.online = !strcmp(o["status"] | "", "online");
  n.batteria = o["battery"] | false;
  n.battBassa = o["lowBatt"] | false;
  n.wifi = o["wifi"] | false;
  n.haTuya = !o["ha"].isNull() || !o["tuya"].isNull() || !o["shelly"].isNull();
  n.stato = o["status"] | "";
  n.riavvio = o["riavvio"] | "";
  JsonArrayConst on = o["on"];
  n.haRele = !on.isNull();
  n.mask = 0;
  int ch = 0;
  for (JsonVariantConst v : on) { if (v.as<bool>()) n.mask |= 1 << ch; ch++; }
  n.temp = o["temp"] | NAN;
  n.umid = o["hum"] | NAN;
  n.misure.clear();
  for (JsonPairConst kv : o["meas"].as<JsonObjectConst>()) n.misure.push_back({kv.key().c_str(), kv.value().as<float>()});
  n.tipiMisure.clear();
  for (JsonVariantConst k : o["kinds"].as<JsonArrayConst>()) n.tipiMisure.push_back(k.as<const char*>() ? k.as<const char*>() : "");
  if (n.tipo == NODE_TEMP_HUM) { n.tipiMisure.push_back("temp"); n.tipiMisure.push_back("hum"); }  // vecchio nodo T/U
  n.pos = o["pos"] | -1;
  n.muove = o["moving"] | 0;
  JsonObjectConst t = o["thermo"];
  n.haTermo = n.tipo == NODE_THERMO && t["mode"].is<const char*>();
  if (n.haTermo) {
    n.termoModo = t["mode"] | "off";
    n.termoAcceso = t["on"] | false;
    n.termoRaffresca = t["cool"] | false;
    n.termoSoglia = t["set"] | NAN;
    n.termoTemp = t["srcTemp"] | NAN;
  }
  JsonObjectConst sp = o["stampa"];
  n.haStampa = n.tipo == NODE_PRINTER && !sp.isNull();
  if (n.haStampa) {
    n.stFase = sp["fase"] | "niente";
    n.stFile = sp["file"] | "";
    n.stAttesa = sp["attesa"] | "";
    n.stErrore = sp["errore"] | "";
    n.stPct = sp["pct"] | 0.0f;
    n.stManca = sp["manca"] | -1;
    n.stSec = sp["sec"] | 0;
    n.stVel = sp["vel"] | -1;
    n.stU = sp["ugello"] | NAN;
    n.stUo = sp["ugelloObj"] | NAN;
    n.stP = sp["piatto"] | NAN;
    n.stPo = sp["piattoObj"] | NAN;
    n.stRisponde = sp["risponde"] | false;
    n.stUsb = sp["usb"] | false;
  }
  n.haBin = o["active"].is<bool>();
  n.bin = o["bin"] | "";
  n.conferma = o["conferma"] | false;
  n.attivo = o["active"] | false;
  n.batt = o["batt"] | 0;
  n.ip = o["ip"] | "";
  n.camKey = o["camKey"] | "";
  n.mac = o["mac"] | "";
  n.powerOn = o["powerOn"] | "";
  n.sd.clear();
  if (o["sd"].is<JsonObjectConst>()) {   // telecamera: microSD (dal suo heartbeat all'ESP rete)
    JsonObjectConst s = o["sd"];
    char b[160];
    if (!(s["ok"] | false)) snprintf(b, sizeof(b), "non pronta: %s", (const char*)(s["errore"] | "non montata"));
    else {
      uint32_t mb = s["mb"] | 0, us = s["usata"] | 0;
      auto dim = [](uint32_t v) {
        char t[16];
        if (v >= 1024) snprintf(t, sizeof(t), "%.1f GB", v / 1024.0f);
        else snprintf(t, sizeof(t), "%u MB", (unsigned)v);
        for (char* c = t; *c; c++) if (*c == '.') *c = ',';
        return std::string(t);
      };
      int p = mb ? (int)((uint64_t)us * 100 / mb) : 0;
      const char* tipo = s["tipo"] | "";
      int n0 = snprintf(b, sizeof(b), "%s%spiena al %d %% (%s di %s)", tipo, *tipo ? " \xC2\xB7 " : "", p, dim(us).c_str(), dim(mb).c_str());
      uint32_t g = s["giorni"] | 0, dal = s["dal"] | 0;
      if (g && dal && n0 > 0 && n0 < (int)sizeof(b))
        snprintf(b + n0, sizeof(b) - n0, "\n%u %s, dal %02u/%02u/%04u", (unsigned)g, g > 1 ? "giorni" : "giorno",
                 (unsigned)(dal % 100), (unsigned)(dal / 100 % 100), (unsigned)(dal / 10000));
    }
    n.sd = b;
  }
  n.entitaHa.clear();
  for (JsonVariantConst v : o["ha"].as<JsonArrayConst>()) n.entitaHa += (n.entitaHa.empty() ? "" : ", ") + std::string(v | "");
  n.rssi = o["rssi"] | 0;
  n.haAlexa = o["alexa"].is<bool>();
  n.alexa = o["alexa"] | true;
  n.mqtt = o["mqtt"] | true;
  n.esp8266 = o["esp8266"] | false;
  JsonObjectConst m = o["mesh"];
  n.haMaglia = !m.isNull();
  n.via = m["via"] | 0;
  n.viaNome = m["viaName"] | "";
  n.strada = m["route"] | 0;
  n.link = m["link"] | -1;
  n.ripete = m["repeater"].is<bool>() ? (m["repeater"].as<bool>() ? 1 : 0) : -1;
  n.sensori.clear();
  for (JsonVariantConst v : o["sensors"].as<JsonArrayConst>()) {
    if (!n.sensori.empty()) n.sensori += ", ";
    n.sensori += v.as<const char*>();
  }
  if (n.haTermo) {
    n.termoSrc = t["src"] | 0;
    n.termoKind = t["kind"] | "temp";
    n.termoIst = t["hyst"] | NAN;
    n.termoOk = t["tempOk"] | false;
  }
  n.calibrato = o["calibrated"] | false;
  n.incerto = o["uncertain"] | false;
  n.autocal = o["autocal"] | false;
  n.invertito = o["reversed"] | false;
  n.aChiuso = o["atClosed"] | false;
  n.aAperto = o["atOpen"] | false;
  n.finecorsa = o["ends"] | 0;
  n.passi = o["steps"] | 0;
  n.corsa = o["travel"] | 0;
  n.velocita = o["speed"] | 0;
}

static uint32_t coloreHex(const char* s) { return s[0] == '#' ? strtoul(s + 1, nullptr, 16) : 0x44739e; }

// ordine di stanze e dispositivi scelto sulla pagina
static std::vector<int> ordDisp;
static std::vector<std::string> ordStanze;
static void leggiOrdine(JsonObjectConst o) {
  ordDisp.clear();
  ordStanze.clear();
  for (JsonVariantConst v : o["disp"].as<JsonArrayConst>()) ordDisp.push_back(v | 0);
  for (JsonVariantConst v : o["stanze"].as<JsonArrayConst>()) ordStanze.push_back(v | "");
}
int ordineDisp(uint16_t id) {
  auto it = std::find(ordDisp.begin(), ordDisp.end(), (int)id);
  return it == ordDisp.end() ? 1 << 20 : it - ordDisp.begin();
}
const std::vector<int>& ordineDispLista() { return ordDisp; }
const std::vector<std::string>& ordineStanzeLista() { return ordStanze; }
void ordineLocale(const std::vector<int>* disp, const std::vector<std::string>* stanze) {
  if (disp) ordDisp = *disp;
  if (stanze) ordStanze = *stanze;
  verNodi++;
}
int ordineStanza(const std::string& stanza) {
  auto it = std::find(ordStanze.begin(), ordStanze.end(), stanza);
  return it == ordStanze.end() ? 1 << 20 : it - ordStanze.begin();
}

static std::vector<Gruppo> lGruppi;
const std::vector<Gruppo>& gruppi() { return lGruppi; }
static void leggiGruppi(JsonArrayConst a) {
  lGruppi.clear();
  for (JsonObjectConst o : a) {
    Gruppo g;
    g.id = o["id"] | 0;
    g.nome = o["nome"] | "";
    g.stanza = o["stanza"] | "";
    for (JsonVariantConst m : o["membri"].as<JsonArrayConst>()) g.m.push_back({(uint16_t)(m[0] | 0), (m[1] | 0) != 0, m[2] | ""});
    lGruppi.push_back(g);
  }
}

std::vector<Voce> voci() {
  std::vector<Voce> v;
  for (auto& n : lista) {
    bool dentro = false;
    for (auto& g : lGruppi) for (auto& c : g.m) if (c.id == n.id) dentro = true;
    if (!dentro) v.push_back({n.nome, n.stanza, {n.id}, &n, nullptr});
  }
  for (auto& g : lGruppi) {
    Voce x{g.nome, g.stanza, {}, nullptr, &g};
    for (auto& c : g.m) if (nodo(c.id)) x.ids.push_back(c.id);
    if (!x.ids.empty()) v.push_back(x);
  }
  auto pos = [](const Voce& x) { int p = 1 << 20; for (uint16_t id : x.ids) p = std::min(p, ordineDisp(id)); return p; };
  std::sort(v.begin(), v.end(), [&](const Voce& a, const Voce& b) {
    if (a.stanza != b.stanza) {
      if (a.stanza.empty() || b.stanza.empty()) return b.stanza.empty();
      int oa = ordineStanza(a.stanza), ob = ordineStanza(b.stanza);
      return oa != ob ? oa < ob : a.stanza < b.stanza;
    }
    int oa = pos(a), ob = pos(b);
    return oa != ob ? oa < ob : a.nome < b.nome;
  });
  return v;
}

static void leggiMeteo(JsonObjectConst m) {
  met = Meteo();
  met.ok = m["ok"] | false;
  met.temp = m["attuale"]["temp"] | NAN;
  met.cond = m["attuale"]["cond"] | "";
  for (JsonObjectConst g : m["giorni"].as<JsonArrayConst>()) {
    GiornoMeteo x{g["data"] | "", g["cond"] | "", g["min"] | NAN, g["max"] | NAN, g["pioggia"] | -1,
                  g["mm"] | NAN, g["uv"] | NAN, g["vento"] | -1, g["alba"] | "", g["tramonto"] | ""};
    // ore: [temperatura, condizione, probabilità di pioggia, mm, vento km/h], indice = ora del giorno
    for (JsonArrayConst o : g["ore"].as<JsonArrayConst>())
      x.ore.push_back({o[0] | NAN, o[1] | "", o[2] | -1, o[3] | 0.0f, o[4] | -1});
    met.giorni.push_back(std::move(x));
  }
  for (JsonObjectConst a : m["allerte"].as<JsonArrayConst>())
    met.allerte.push_back({a["l"] | 2, a["t"] | "", (time_t)(a["da"] | 0u), (time_t)(a["a"] | 0u)});
  met.aqi = m["aria"]["aqi"] | -1;
  std::vector<std::pair<int, std::string>> pl;
  for (JsonArrayConst p : m["aria"]["pollini"].as<JsonArrayConst>())
    if ((p[1] | 0) >= 10) pl.push_back({p[1] | 0, p[0] | ""});
  std::sort(pl.begin(), pl.end(), [](auto& a, auto& b) { return a.first > b.first; });
  for (size_t k = 0; k < pl.size() && k < 2; k++)
    met.pollini += (k ? ", " : "") + pl[k].second + (pl[k].first < 50 ? " medio" : " alto");
  verMeteo++;
}

static std::vector<std::string> dividi(const std::string& s, char sep) {
  std::vector<std::string> v;
  size_t a = 0;
  for (;;) {
    size_t b = s.find(sep, a);
    v.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
    if (b == std::string::npos) return v;
    a = b + 1;
  }
}

static void leggiCalendario(JsonObjectConst c) {
  cals = Calendari();
  sscanf(c["mese"] | "", "%d-%d", &cals.anno, &cals.mese);
  std::string cs = c["calendari"] | "";
  if (cs.size())
    for (auto& x : dividi(cs, '|')) {
      auto p = dividi(x, ';');
      cals.cal.push_back({p[0], coloreHex(p.size() > 1 ? p[1].c_str() : "")});
    }
  std::string ev = c["eventi"] | "";
  if (ev.size())
    for (auto& r : dividi(ev, '\n')) {
      auto p = dividi(r, '|');
      if (p.size() < 5) continue;
      cals.eventi.push_back({atoi(p[0].c_str()), atoi(p[1].c_str()), atoi(p[2].c_str()), p[3], p[4], p.size() > 5 ? p[5] : ""});
    }
  verCal++;
}

// ---- il pannello come dispositivo di ESP-NOW Home (WiFi): nodo "Sensori" con temperatura e umidità del suo AHT10.
// Si abbina dalla pagina (Aggiungi dispositivo) come gli altri; è riconosciuto dal MAC (l'accesso è già col PIN).
static uint16_t devId = 0;          // id nel registro dell'ESP rete (0 = non abbinato)
static uint32_t devStatoInviato = 0, devHb = 0;
static float devT = NAN, devH = NAN;

static void devHello() {
  if (!dentro || !sensoreAtteso()) return;
  JsonDocument d;
  d["cmd"] = "dev_hello";
  d["mac"] = WiFi.macAddress();
  d["type"] = NODE_SENSORS;
  d["channels"] = 0;
  inviaJson(d);
}

static void devStato() {
  if (!dentro || !devId) return;
  JsonDocument d;
  d["cmd"] = "dev_state";
  JsonArray m = d["meas"].to<JsonArray>();
  if (isnan(sensoreTemp())) {   // sensore assente o che non risponde: stato senza misure, l'ESP rete lo segna
    if (inviaJson(d)) { devStatoInviato = millis(); devT = devH = NAN; }
    return;
  }
  JsonObject t = m.add<JsonObject>();
  t["k"] = M_TEMP; t["c"] = CHIP_AHT10; t["v"] = (int32_t)lroundf(sensoreTemp() * 100);
  if (!isnan(sensoreUmid())) {
    JsonObject h = m.add<JsonObject>();
    h["k"] = M_HUM; h["c"] = CHIP_AHT10; h["v"] = (int32_t)lroundf(sensoreUmid() * 100);
  }
  if (inviaJson(d)) { devStatoInviato = millis(); devT = sensoreTemp(); devH = sensoreUmid(); }
}

// come i nodi sensori: subito se cambia di 0,3 °C o 2 %, comunque ogni 5 minuti; segno di vita ogni 60 s
// riavvio voluto in arrivo: l'ESP rete lo sa prima, così se il pannello non torna si sa cosa stava facendo
static const char* volatile annRiavvio = nullptr;
void reteAnnunciaRiavvio(const char* perche) { diagSegnaRiavvio(perche); annRiavvio = perche; }
bool reteAnnuncioFatto() { return !annRiavvio || !dentro || !devId; }

static void devPoll() {
  if (annRiavvio && dentro && devId) {
    JsonDocument d;
    d["cmd"] = "dev_riavvio";
    d["perche"] = (const char*)annRiavvio;
    inviaJson(d);
    annRiavvio = nullptr;
  }
  if (dentro && sensoreAppenaTrovato()) devHello();  // trovato a un nuovo tentativo: si ripresenta all'ESP rete
  if (!dentro || !devId) return;
  float t = sensoreTemp(), h = sensoreUmid();
  if (millis() - devStatoInviato > 300000 ||
      (!isnan(t) && (isnan(devT) || fabsf(t - devT) >= 0.3f || (!isnan(h) && (isnan(devH) || fabsf(h - devH) >= 2)))))
    devStato();
  if (millis() - devHb > 60000) {
    devHb = millis();
    JsonDocument d;
    d["cmd"] = "dev_hb";
    d["rssi"] = WiFi.RSSI();
    inviaJson(d);
  }
}

// rapporto di diagnosi (Impostazioni → Diagnosi della pagina)
static void devDiag() {
  static char b[900];   // non sulla pila
  int n = diagInizio(b, sizeof(b));
  n += diagUltimoErrore(b + n, sizeof(b) - n, true);   // ultimo errore del programma, se salvato
  n += snprintf(b + n, sizeof(b) - n, "PSRAM libera: %u KB\nWiFi: \"%s\", %d dBm, canale %d\nScollegamenti dall'ESP rete: %lu%s%s\n",
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.channel(),
                (unsigned long)reteScollegamenti(), *reteUltimoMotivo() ? ", ultimo: " : "", reteUltimoMotivo());
  if (sensorePresente())
    n += snprintf(b + n, sizeof(b) - n, "Sensore AHT10: trovato%s, %.1f °C %.0f %%\n",
                  sensoreTentativi() ? " a un nuovo tentativo" : " all'avvio", sensoreTemp(), sensoreUmid());
  else
    n += snprintf(b + n, sizeof(b) - n, "Sensore AHT10: NON TROVATO (tentativi dopo l'avvio %u di 3%s)\n",
                  sensoreTentativi(), sensoreAtteso() ? ", c'era prima" : "");
  n += snprintf(b + n, sizeof(b) - n, "Tocco GT911: %s\nBluetooth: %s\nFirmware: " ENH_VERSIONE,
                schermoTocco() ? (schermoTocco() == 0x5D ? "0x5D" : "0x14") : "NON TROVATO",
                ancsLivello() == 2 ? "collegato" : ancsLivello() == 1 ? "in attesa" : "spento");
  JsonDocument d;
  d["cmd"] = "dev_diag";
  d["testo"] = b;
  inviaJson(d);
}

static void devComando(uint16_t tag, uint8_t code, uint8_t val) {
  uint8_t res = ACK_OK;
  if (code == CMD_UNPAIR) { devId = 0; Serial.println("Pannello: tolto da ESP-NOW Home"); }
  else if (code != CMD_GET && code != CMD_DIAG) res = ACK_ERR_CMD;
  JsonDocument d;
  d["cmd"] = "dev_result";
  d["tag"] = tag;
  d["result"] = res;
  inviaJson(d);
  if (res == ACK_OK && code == CMD_GET) { devT = NAN; devStato(); }
  if (res == ACK_OK && code == CMD_DIAG) {
    if (val == 1 && sensoreRiprova()) devHello();   // "Cerca di nuovo i sensori": trovato, si ripresenta
    devDiag();
  }
}

static uint16_t memBassa = 0;   // dal battito "hb" dell'ESP rete (campo mem)

static void messaggio(const std::string& testo) {
  JsonDocument d;
  if (deserializeJson(d, testo)) return;
  const char* evt = d["evt"] | "";
  if (!strcmp(evt, "hb")) { memBassa = d["mem"] | 0; return; }
  if (!strcmp(evt, "auth")) {
    if (d["ok"] | false) {
      dentro = true;
      pinErrato = false;
      if (ipRete && ipRete != ipBuono) { ipBuono = ipRete; prefs.putUInt("ipRete", ipBuono); }
      Serial.printf("ESP rete: collegato (%s)\n", imp.host.c_str());
      audioComandi(true);  // chiamata in corso: si riprende
      ancsReteCollegata();  // se qui c'è il telefono, l'ESP rete sa a chi girare i tasti
      ancsStatoARete();     // e la pagina vede se il Bluetooth è acceso
    } else if (pinNuovo.size() && strstr(d["err"] | "", "PIN cambiato")) {
      // il cambio chiesto da qui è riuscito: l'ESP rete ha chiuso tutti gli accessi, si rientra col nuovo
      imp.pin = pinNuovo.c_str();
      pinNuovo.clear();
      impSalva();
      ultimoMsg = "PIN cambiato";
      ultimoMsgErrore = false;
      verMsg++;
      chiudi("PIN cambiato", 300);
    } else {
      pinErrato = true;
      ultimoMsg = d["err"] | "PIN errato";
      ultimoMsgErrore = true;
      verMsg++;
      chiudi("accesso rifiutato", AUTH_FAIL_RETRY_MS);
    }
    verStato++;
    return;
  }
  if (!strcmp(evt, "snapshot")) {
    prendiSistema(d);
    leggiOrdine(d["ordine"]);
    leggiGruppi(d["gruppi"]);
    lista.clear();
    for (JsonObjectConst o : d["nodes"].as<JsonArrayConst>()) { Nodo n; leggiNodo(o, n); lista.push_back(n); }
    verNodi++;
    if (d["meteo"].is<JsonObjectConst>()) leggiMeteo(d["meteo"]);
    if (d["calendario"].is<JsonObjectConst>()) leggiCalendario(d["calendario"]);
    leggiListe(d["liste"]);
    alexaAttiva = d["alexa"]["on"] | false;
    mqttAttivo = d["mqtt"]["on"] | false;
    leggiRicerca(d["pair"]);
    devHello();  // abbinato: risponde dev_status; altrimenti compare tra i trovati se l'abbinamento è aperto
  } else if (!strcmp(evt, "pair")) {
    leggiRicerca(d["pair"]);
    if ((d["pair"]["open"] | false) && !devId) devHello();
  } else if (!strcmp(evt, "dev_status")) {
    devId = (d["paired"] | false) ? (uint16_t)(d["id"] | 0) : 0;
    if (devId) sensoreSegna();
    strlcpy(annuncioNome, devId ? (d["name"] | "") : "", sizeof(annuncioNome));
    Serial.printf("Pannello come dispositivo: %s\n", devId ? "abbinato" : "non abbinato");
    devT = NAN;
    devStato();
    devHb = millis();
  } else if (!strcmp(evt, "dev_cmd")) {
    devComando(d["tag"] | 0, d["code"] | 0, d["val"] | 0);
  } else if (!strcmp(evt, "liste")) {
    leggiListe(d["liste"]);
  } else if (!strcmp(evt, "diag")) {
    JsonObjectConst g = d["diag"];
    diagUltimo = DiagRapporto();
    diagUltimo.id = g["id"] | 0;
    for (JsonVariantConst v : g["rete"].as<JsonArrayConst>()) diagUltimo.rete.push_back(v | "");
    diagUltimo.stato = g["stato"] | "";
    diagUltimo.disp = g["disp"] | "";
    diagUltimo.fa = g["fa"].is<int>() ? g["fa"].as<int>() : -1;
    verDiag++;
  } else if (!strcmp(evt, "node")) {
    Nodo n;
    leggiNodo(d["node"].as<JsonObjectConst>(), n);
    auto it = std::find_if(lista.begin(), lista.end(), [&](const Nodo& x) { return x.id == n.id; });
    if (it != lista.end()) *it = n; else lista.push_back(n);
    verNodi++;
  } else if (!strcmp(evt, "removed")) {
    uint16_t id = d["id"] | 0;
    lista.erase(std::remove_if(lista.begin(), lista.end(), [id](const Nodo& x) { return x.id == id; }), lista.end());
    verNodi++;
  } else if (!strcmp(evt, "mqtt")) {
    prendiSistema(d);
    bool on = d["mqtt"]["on"] | false;
    if (on != mqttAttivo) { mqttAttivo = on; verNodi++; }
  } else if (!strcmp(evt, "alexa")) {
    prendiSistema(d);
    alexaAttiva = d["alexa"]["on"] | false;
    verNodi++;
  } else if (!strcmp(evt, "ordine")) {
    leggiOrdine(d["ordine"]);
    verNodi++;
  } else if (!strcmp(evt, "gruppi")) {
    leggiGruppi(d["gruppi"]);
    verNodi++;
  } else if (!strcmp(evt, "meteo")) {
    leggiMeteo(d["meteo"]);
  } else if (!strcmp(evt, "calendario")) {
    leggiCalendario(d["calendario"]);
  } else if (!strcmp(evt, "info") || !strcmp(evt, "wifi") || !strcmp(evt, "casa") || !strcmp(evt, "fan") || !strcmp(evt, "alim") || !strcmp(evt, "sd") || !strcmp(evt, "aggiorna") || !strcmp(evt, "tuya")) {
    prendiSistema(d);
  } else if (!strcmp(evt, "msg")) {
    if (d["error"] | false) pinNuovo.clear();   // "PIN attuale errato", "Il nuovo PIN deve avere..."
    ultimoMsg = d["text"] | "";
    ultimoMsgErrore = d["error"] | false;
    verMsg++;
  } else if (!strcmp(evt, "evento")) {
    JsonObjectConst e = d["e"];
    if (evNuovi.size() >= 50) evNuovi.erase(evNuovi.begin());
    evNuovi.push_back({e["data"] | "", e["tipo"] | "", e["nome"] | "", e["testo"] | "", (uint16_t)(e["id"] | 0)});
    eventiTot++;
  } else if (!strcmp(evt, "ring")) {
    suonatoId = d["id"] | 0;
    const Nodo* n = nodo(suonatoId);
    suonatoNome = n ? n->nome : std::string(d["name"] | "");
    verSuono++;
  } else if (!strcmp(evt, "notifica")) {   // dal pannello abbinato al telefono (ancs.h)
    ancsRemota(d["uid"] | 0u, d["cat"] | 0, d["pos"] | false, d["neg"] | false, d["app"] | "", d["titolo"] | "", d["testo"] | "");
  } else if (!strcmp(evt, "notifica_via")) {
    ancsRemotaVia(d["uid"] | 0u);
  } else if (!strcmp(evt, "bt")) {   // dalla pagina: accendi o spegni "Abbina il telefono" (il pannello riparte)
    uiBtDaRete(d["on"] | false);
  } else if (!strcmp(evt, "notifica_azione")) {
    ancsAzioneDaRete(d["uid"] | 0u, d["pos"] | false);
  } else if (!strcmp(evt, "ring_end")) {   // ha risposto qualcun altro
    rispostoId = d["id"] | 0;
    rispostoDa = d["da"] | "";
    verRisposto++;
  }
}

static void leggiFrame() {
  while (sock >= 0 && rx.size() >= 2) {
    const uint8_t* p = (const uint8_t*)rx.data();
    bool fin = p[0] & 0x80;
    uint8_t op = p[0] & 0x0F;
    bool mascherato = p[1] & 0x80;
    uint64_t len = p[1] & 0x7F;
    size_t h = 2;
    if (len == 126) { if (rx.size() < 4) return; len = (p[2] << 8) | p[3]; h = 4; }
    else if (len == 127) {
      if (rx.size() < 10) return;
      len = 0;
      for (int k = 0; k < 8; k++) len = (len << 8) | p[2 + k];
      h = 10;
    }
    if (len > MAX_MESSAGE) { chiudi("messaggio troppo lungo"); return; }
    size_t mh = mascherato ? h + 4 : h;
    if (rx.size() < mh + len) return;
    std::string dati = rx.substr(mh, len);
    if (mascherato) for (size_t i = 0; i < len; i++) dati[i] ^= p[h + (i & 3)];
    rx.erase(0, mh + len);
    switch (op) {
      case 0x1: if (fin) messaggio(dati); else frammento = dati; break;
      case 0x0: frammento += dati; if (fin) { std::string m; m.swap(frammento); messaggio(m); } break;
      case 0x8: chiudi("chiuso dall'ESP rete"); return;
      case 0x9: inviaFrame(0xA, dati.data(), dati.size()); break;
      case 0x2:  // audio: [2, id basso, id alto, PCM 16 bit] = microfono del citofono
        if (fin && dati.size() >= 5 && (uint8_t)dati[0] == 2 && audioId &&
            ((uint8_t)dati[1] | ((uint8_t)dati[2] << 8)) == audioId) {
          size_t n = std::min<size_t>((dati.size() - 3) / 2, 2048);
          int16_t* b = (int16_t*)malloc(n * 2);
          if (b) { memcpy(b, dati.data() + 3, n * 2); audioAltoparlante(b, n); free(b); }
        }
        break;
      default: break;  // pong
    }
  }
}

// Collegamento all'ESP rete senza mai bloccare lo schermo, a stati: ricerca mDNS asincrona → connect non
// bloccante → richiesta di upgrade WebSocket → accesso con il PIN → lettura dei frame (max 32 KB per giro),
// ping periodico e chiusura se l'ESP rete tace per RX_TIMEOUT_MS.
static void wsPoll() {
  uint32_t ora = millis();
  if (WiFi.status() != WL_CONNECTED) { if (ws != WS_IDLE) chiudi("WiFi non collegato"); return; }
  switch (ws) {
    case WS_IDLE:
      if ((int32_t)(ora - prossimo) >= 0) collega();
      return;
    case WS_RESOLVING: {
      mdns_result_t* res = nullptr;
      uint8_t n = 0;
      if (!mdns_query_async_get_results(ricerca, 0, &res, &n)) {
        if (ora - da > MDNS_TIMEOUT_MS + 2000) chiudi("ricerca mDNS bloccata");
        return;
      }
      uint32_t ip = 0;
      for (mdns_result_t* r = res; r && !ip; r = r->next)
        for (mdns_ip_addr_t* a = r->addr; a && !ip; a = a->next)
          if (a->addr.type == ESP_IPADDR_TYPE_V4) ip = a->addr.u_addr.ip4.addr;
      if (res) mdns_query_results_free(res);
      mdns_query_async_delete(ricerca);
      ricerca = nullptr;
      ws = WS_IDLE;
      if (!ip && ipBuono) {   // mDNS muto: l'ultimo indirizzo buono (se l'ESP rete ha cambiato IP, mDNS tornerà)
        Serial.println("ESP rete: mDNS non risponde, provo l'ultimo indirizzo");
        strlcpy(motivo, "mDNS non risponde: ultimo indirizzo", sizeof(motivo));
        ip = ipBuono;
      }
      if (!ip) { prossimo = ora + RETRY_MS; verStato++; return; }
      apriSocket(ip);
      return;
    }
    case WS_CONNECTING: {
      fd_set wr;
      FD_ZERO(&wr);
      FD_SET(sock, &wr);
      struct timeval tv = {0, 0};
      if (::select(sock + 1, nullptr, &wr, nullptr, &tv) > 0) {
        int err = 0;
        socklen_t l = sizeof(err);
        ::getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &l);
        if (err) { chiudi("ESP rete non raggiungibile"); return; }
        uint8_t k[16];
        esp_fill_random(k, 16);
        std::string req = "GET /ws HTTP/1.1\r\nHost: " + std::string(imp.host.c_str()) +
                          "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + b64(k, 16) +
                          "\r\nSec-WebSocket-Version: 13\r\n\r\n";
        if (::send(sock, req.data(), req.size(), 0) != (int)req.size()) { chiudi("richiesta non inviata"); return; }
        ws = WS_HANDSHAKE;
        da = ora;
        rx.clear();
      } else if (ora - da > CONNECT_TIMEOUT_MS) chiudi("ESP rete non raggiungibile");
      return;
    }
    case WS_HANDSHAKE:
    case WS_OPEN:
      break;
  }
  char buf[1024];
  for (int k = 0; k < 32; k++) {  // al massimo 32 KB per giro: lo schermo non si blocca
    int n = ::recv(sock, buf, sizeof(buf), MSG_DONTWAIT);
    if (n > 0) { rx.append(buf, n); ultimoRx = ora; continue; }
    if (n == 0) { chiudi("chiuso dall'ESP rete"); return; }
    if (errno != EAGAIN && errno != EWOULDBLOCK) { chiudi("errore di ricezione"); return; }
    break;
  }
  if (ws == WS_HANDSHAKE) {
    size_t fine = rx.find("\r\n\r\n");
    if (fine == std::string::npos) { if (ora - da > CONNECT_TIMEOUT_MS) chiudi("nessuna risposta"); return; }
    if (rx.compare(0, 12, "HTTP/1.1 101")) { chiudi("WebSocket rifiutato"); return; }
    rx.erase(0, fine + 4);
    ws = WS_OPEN;
    ultimoRx = ultimoPing = ora;
    JsonDocument d;
    d["cmd"] = "auth";
    d["pin"] = imp.pin;
    d["session"] = false;
    inviaJson(d);
  }
  leggiFrame();
  if (ws != WS_OPEN) return;
  if (ora - ultimoPing > PING_MS) { ultimoPing = ora; inviaFrame(0x9, "", 0); }
  if (ora - ultimoRx > RX_TIMEOUT_MS) chiudi("l'ESP rete non risponde");
}

// perché il WiFi non si collega (dall'ultimo evento di scollegamento), per la seriale e lo schermo
static volatile uint8_t wifiMotivo = 0;
static const char* motivoTesto(uint8_t m) {
  switch (m) {
    case WIFI_REASON_AUTH_FAIL: case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE: return "password sbagliata?";
    case WIFI_REASON_NO_AP_FOUND: return "rete non trovata";
    case WIFI_REASON_ASSOC_FAIL: case WIFI_REASON_AUTH_EXPIRE: return "il router non risponde";
    case WIFI_REASON_BEACON_TIMEOUT: return "segnale perso";
    default: return nullptr;
  }
}

// ============================================================
void reteBegin() {
  impCarica();
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // risposte più pronte al tocco
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);  // dall'eFuse: WiFi.macAddress() qui dava ancora zeri
  char nome[32];
  snprintf(nome, sizeof(nome), "esp-now-home-hmi-%02x%02x", mac[4], mac[5]);
  WiFi.setHostname(nome);
  WiFi.onEvent([](arduino_event_id_t ev, arduino_event_info_t info) {
    if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      uint8_t m = info.wifi_sta_disconnected.reason;
      if (m != wifiMotivo) Serial.printf("WiFi: non collegato, motivo %u %s\n", m, motivoTesto(m) ? motivoTesto(m) : "");
      wifiMotivo = m;
    } else if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP) wifiMotivo = 0;
  });
  if (imp.ssid.length()) { Serial.printf("WiFi: provo \"%s\"\n", imp.ssid.c_str()); WiFi.begin(imp.ssid.c_str(), imp.pass.c_str()); }
  WiFi.setAutoReconnect(true);
  MDNS.begin(nome);  // anche il servizio mDNS per cercare l'ESP rete
  annuncioServizi("hmi");
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.inrim.it");
  Serial.printf("Pannello: %s.local\n", nome);
  Serial.printf("Luce %d %%, a riposo %d %% dopo %d s\n", imp.luce, imp.luceRiposo, imp.riposoS);
}

void retePoll() {
  static wl_status_t prima = WL_IDLE_STATUS;
  wl_status_t s = WiFi.status();
  if (s != prima) {
    prima = s;
    verStato++;
    if (s == WL_CONNECTED) Serial.printf("WiFi: collegato, %s\n", WiFi.localIP().toString().c_str());
  }
  // collegato solo per la scheda: il router non lo sente più (wifi_vivo.h)
  if (wifiVivoPoll(s == WL_CONNECTED) && imp.ssid.length()) {
    Serial.printf("WiFi: il router non risponde piu', lo rifaccio (%lu)\n", (unsigned long)wifiVivoRipristini());
    WiFi.disconnect();
    delay(100);
    WiFi.begin(imp.ssid.c_str(), imp.pass.c_str());
  }
  wsPoll();
  devPoll();
  // microfono del pannello al citofono: [1, id basso, id alto, 320 campioni] (20 ms), al massimo 8 per giro
  if (parlo && ws == WS_OPEN && dentro) {
    uint8_t f[3 + 640];
    for (int k = 0; k < 8 && audioMicLeggi((int16_t*)(f + 3), 320) == 320; k++) {
      f[0] = 1; f[1] = audioId & 0xFF; f[2] = audioId >> 8;
      if (!inviaFrame(0x2, (const char*)f, sizeof(f))) break;
    }
  }
}

// chiamata con il citofono id (0 = riaggancia): si ascolta e, se c'è il microfono, si parla insieme
void reteChiamata(uint16_t id) {
  if (id == audioId) return;
  if (audioId) { audioComandi(false); audioFerma(); audioId = 0; parlo = false; }
  if (!id) return;
  audioId = id;
  parlo = audioHaMic();
  audioAvvia();
  audioComandi(true);
}
uint16_t reteChiamataId() { return audioId; }

void reteRispondo(uint16_t id) {
  if (!dentro || !id) return;
  JsonDocument d;
  d["cmd"] = "ring_ack"; d["id"] = id;   // il nome lo mette l'ESP rete (questo pannello è un dispositivo WiFi)
  inviaJson(d);
}

StatoRete reteStato() {
  if (WiFi.status() != WL_CONNECTED) return R_NO_WIFI;
  if (dentro) return R_COLLEGATO;
  if (pinErrato) return R_PIN_ERRATO;
  return ws == WS_IDLE ? R_WIFI : R_CERCO;
}

const char* reteStatoTesto() {
  switch (reteStato()) {
    case R_NO_WIFI: {
      if (!imp.ssid.length()) return "WiFi da configurare";
      const char* m = motivoTesto(wifiMotivo);
      static char b[64];
      if (!m) return "WiFi non collegato";
      snprintf(b, sizeof(b), "WiFi non collegato: %s", m);
      return b;
    }
    case R_WIFI: return imp.pin.length() ? "ESP rete non trovata" : "PIN da impostare";
    case R_CERCO: return "Mi collego all'ESP rete...";
    case R_PIN_ERRATO: return "PIN errato";
    default: return "Collegato";
  }
}

const std::vector<Nodo>& nodi() { return lista; }
const Nodo* nodo(uint16_t id) {
  for (auto& n : lista) if (n.id == id) return &n;
  return nullptr;
}
const Meteo& meteo() { return met; }
const Calendari& calendari() { return cals; }

bool reteInvia(JsonDocument& d) { return inviaJson(d); }

bool reteListe(const char* cmd, int lista, const char* id, const char* testo, bool fatta) {
  JsonDocument d;
  d["cmd"] = cmd;
  if (lista >= 0) d["l"] = lista;
  if (id) d["id"] = id;
  if (testo) d["n"] = testo;
  if (!strcmp(cmd, "liste_spunta")) d["f"] = fatta;
  return inviaJson(d);
}

DiagRapporto diagUltimo;
uint32_t verDiag = 0;
bool reteDiag(uint16_t id, bool cercaSensori) {
  JsonDocument d;
  d["cmd"] = "diag";
  d["id"] = id;
  if (cercaSensori) d["cerca"] = true;
  return inviaJson(d);
}

uint32_t reteIp() { return dentro && ws == WS_OPEN ? ipRete : 0; }
uint16_t reteMemBassa() { return memBassa; }
bool reteSdPronta() { return sistema("sd")["ok"] | false; }
const std::vector<EventoStorico>& eventiNuovi() { return evNuovi; }

void reteInfo() {
  JsonDocument d;
  d["cmd"] = "info";
  inviaJson(d);
}

bool reteCambiaPin(const std::string& nuovo) {
  JsonDocument d;
  d["cmd"] = "pin";
  d["old"] = imp.pin;
  d["new"] = nuovo;
  if (!inviaJson(d)) return false;
  pinNuovo = nuovo;
  return true;
}

bool reteSet(uint16_t id, uint8_t ch, bool on) {
  JsonDocument d;
  d["cmd"] = "set";
  d["id"] = id;
  d["ch"] = ch;
  d["on"] = on;
  return inviaJson(d);
}

bool reteToggle(uint16_t id) {
  JsonDocument d;
  d["cmd"] = "toggle";
  d["id"] = id;
  d["ch"] = 0;
  return inviaJson(d);
}

bool reteMuovi(uint16_t id, int pct) {
  JsonDocument d;
  d["cmd"] = "move";
  d["id"] = id;
  d["pct"] = pct;
  return inviaJson(d);
}

bool reteFerma(uint16_t id) {
  JsonDocument d;
  d["cmd"] = "stop";
  d["id"] = id;
  return inviaJson(d);
}

bool reteTermoModo(uint16_t id, const char* modo) {
  JsonDocument d;
  d["cmd"] = "thermo";
  d["id"] = id;
  d["mode"] = modo;
  return inviaJson(d);
}

bool reteSoglia(uint16_t id, float c) {
  JsonDocument d;
  d["cmd"] = "thermo";
  d["id"] = id;
  d["set"] = c;
  return inviaJson(d);
}

bool reteStampaVel(uint16_t id, int pct) {
  JsonDocument d;
  d["cmd"] = "stampante";
  d["id"] = id;
  d["vel"] = pct;
  return inviaJson(d);
}

bool reteStampaPausa(uint16_t id, bool pausa) {
  JsonDocument d;
  d["cmd"] = "stampante";
  d["id"] = id;
  d["pausa"] = pausa;
  return inviaJson(d);
}

std::string fotoUrl(const Nodo& n) {
  if (n.tipo != NODE_CAMERA || n.ip.empty() || !n.online) return "";
  return "http://" + n.ip + "/foto.jpg?k=" + n.camKey;
}

// ============================================================
void wifiCerca() { WiFi.scanNetworks(true); }

int wifiRisultati(std::vector<std::pair<String, int>>& reti) {
  int n = WiFi.scanComplete();
  if (n < 0) return n == WIFI_SCAN_RUNNING ? -1 : (WiFi.scanNetworks(true), -1);
  reti.clear();
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool gia = false;
    for (auto& r : reti) if (r.first == s) { gia = true; r.second = std::max(r.second, (int)WiFi.RSSI(i)); }
    if (!gia) reti.push_back({s, WiFi.RSSI(i)});
  }
  std::sort(reti.begin(), reti.end(), [](auto& a, auto& b) { return a.second > b.second; });
  WiFi.scanDelete();
  return reti.size();
}

void wifiUsa(const String& ssid, const String& pass) {
  imp.ssid = ssid;
  imp.pass = pass;
  impSalva();
  // una ricerca delle reti ancora in corso fa fallire WiFi.begin(): la fermo
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) esp_wifi_scan_stop();
  WiFi.scanDelete();
  WiFi.disconnect();
  wifiMotivo = 0;
  Serial.printf("WiFi: provo \"%s\"\n", ssid.c_str());
  WiFi.begin(ssid.c_str(), pass.c_str());
  verStato++;
}
