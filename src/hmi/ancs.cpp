#include "ancs.h"
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <esp_mac.h>
#include <esp_heap_caps.h>
#include <WiFi.h>
#include "rete.h"
#include "schermo.h"
#include "riavvio.h"
#ifndef ANCS_PROVA
#define ANCS_PROVA 0
#endif
#include <ArduinoJson.h>
#include <deque>

// UUID del servizio ANCS e delle sue tre caratteristiche (documentazione Apple "ANCS Specification")
static const char* ANCS_SVC = "7905F431-B5CE-4E99-A40F-4B1E122D00D0";
static const char* NS_UUID = "9FBF120D-6301-42D9-8C58-25E699A21DBD";   // Notification Source (notify)
static const char* CP_UUID = "69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9";   // Control Point (write)
static const char* DS_UUID = "22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB";   // Data Source (notify)

#define MAX_NOTIFICHE 20
#define MAX_TITOLO    64
#define MAX_TESTO     240
#define AVVIO_DOPO_MS 20000

uint32_t verAncs = 0;
static bool acceso = false, avviato = false;
static bool saltato = false;   // avvio senza Bluetooth dopo un WiFi mancato: col WiFi buono si riprova
static char nome[24] = "";
static std::vector<NotificaIos> lista;
static std::deque<uint32_t> viaCoda;   // tolte da dire all'ESP rete (ponte), una ogni 250 ms

// ---- stato condiviso con il task del Bluetooth ----
static SemaphoreHandle_t mtx;
static QueueHandle_t codaNs;                  // pacchetti da 8 byte della Notification Source
static volatile uint16_t conn = BLE_HS_CONN_HANDLE_NONE;
static volatile bool cifrato = false, daScoprire = false, perso = false;
static std::vector<uint8_t> ds;              // risposta della Data Source in arrivo (a pezzi)
static NimBLERemoteCharacteristic* cp = nullptr;
static std::deque<uint32_t> daChiedere;      // uid di cui chiedere i dati, uno alla volta
static uint32_t chiesto = 0, chiestoAt = 0;   // richiesta in corso (0 = nessuna)
static NimBLEServer* server = nullptr;

static std::deque<String> reg;
// le ultime righe sopravvivono a un riavvio (non a uno spegnimento): dopo un blocco si vede dove si era fermato
#define RTC_RIGHE 10
struct RtcReg { uint32_t magia; uint8_t n; char r[RTC_RIGHE][80]; };
RTC_NOINIT_ATTR static RtcReg rtc;
static void log(const char* fmt, ...) {
  char b[160];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof(b), fmt, a);
  va_end(a);
  Serial.printf("[ancs] %s\n", b);
  xSemaphoreTake(mtx, portMAX_DELAY);
  char t[12];
  snprintf(t, sizeof(t), "%lu ", (unsigned long)(millis() / 1000));
  reg.push_back(String(t) + b);
  while (reg.size() > 40) reg.pop_front();
  if (rtc.magia != 0xA7C5A7C5) { rtc.magia = 0xA7C5A7C5; rtc.n = 0; }
  if (rtc.n >= RTC_RIGHE) { memmove(rtc.r[0], rtc.r[1], sizeof(rtc.r[0]) * (RTC_RIGHE - 1)); rtc.n = RTC_RIGHE - 1; }
  snprintf(rtc.r[rtc.n++], sizeof(rtc.r[0]), "%s%s", t, b);
  xSemaphoreGive(mtx);
}

String ancsRegistro() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  String s;
  for (auto& r : reg) s += r + "\n";
  xSemaphoreGive(mtx);
  return s;
}

static const char* nomeApp(const std::string& id) {
  static const struct { const char* id; const char* nome; } A[] = {
    {"net.whatsapp.WhatsApp", "WhatsApp"}, {"net.whatsapp.WhatsAppSMB", "WhatsApp Business"},
    {"com.apple.mobilephone", "Telefono"}, {"com.apple.MobileSMS", "Messaggi"}, {"com.apple.facetime", "FaceTime"},
    {"com.apple.mobilemail", "Mail"}, {"com.apple.mobilecal", "Calendario"}, {"com.apple.reminders", "Promemoria"},
    {"ph.telegra.Telegraph", "Telegram"}, {"com.google.Gmail", "Gmail"}, {"com.burbn.instagram", "Instagram"},
    {"com.facebook.Messenger", "Messenger"}, {"com.amazon.echo", "Alexa"},
  };
  for (auto& a : A) if (id == a.id) return a.nome;
  return nullptr;
}

// ---- Bluetooth: annuncio, abbinamento, scoperta del servizio ----
class CbServer : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo& ci) override {
    conn = ci.getConnHandle();
    // l'iPhone già abbinato cifra da sé appena si ricollega (spesso prima di questa chiamata): chiedere di nuovo la
    // cifratura su un collegamento già cifrato restava appeso fino al tempo massimo del Bluetooth (30 s)
    if (ci.isEncrypted()) {
      cifrato = true;
      daScoprire = true;
      log("collegato %s: gi\xC3\xA0 cifrato", ci.getAddress().toString().c_str());
      return;
    }
    cifrato = false;
    log("collegato %s: chiedo la cifratura", ci.getAddress().toString().c_str());
    NimBLEDevice::startSecurity(conn);
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int reason) override {
    conn = BLE_HS_CONN_HANDLE_NONE;
    cifrato = false;
    perso = true;
    log("scollegato (motivo %d)", reason);
    NimBLEDevice::startAdvertising();
  }
  void onAuthenticationComplete(NimBLEConnInfo& ci) override {
    if (!ci.isEncrypted()) { log("abbinamento non riuscito"); return; }
    cifrato = true;
    daScoprire = true;
    log("cifrato%s", ci.isBonded() ? " (abbinato)" : "");
  }
};

static void onNs(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
  if (n == 8) xQueueSend(codaNs, d, 0);
}

static void onDs(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (ds.size() + n < 2048) ds.insert(ds.end(), d, d + n);
  xSemaphoreGive(mtx);
}

static void annuncia() {
  NimBLEAdvertising* a = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData ad, sr;
  ad.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  // "service solicitation" (tipo 0x15) del servizio ANCS: l'iPhone sa che l'accessorio vuole le notifiche
  static const uint8_t sol[18] = {17, 0x15, 0xD0, 0x00, 0x2D, 0x12, 0x1E, 0x4B, 0x0F, 0xA4,
                                  0x99, 0x4E, 0xCE, 0xB5, 0x31, 0xF4, 0x05, 0x79};
  bool okSol = ad.addData(sol, sizeof(sol));
  sr.setName(nome);
  bool okAd = a->setAdvertisementData(ad), okSr = a->setScanResponseData(sr);
  bool okStart = a->start();
  log("annuncio: dati %d/%d/%d, partito %d, indirizzo %s", okSol, okAd, okSr, okStart, NimBLEDevice::getAddress().toString().c_str());
}

static bool scopri() {
  NimBLEClient* c = server->getClient(conn);
  if (!c) { log("nessun client per il collegamento"); return false; }
  NimBLERemoteService* s = c->getService(ANCS_SVC);
  if (!s) { log("l'iPhone non offre ANCS (notifiche non condivise?)"); return false; }
  NimBLERemoteCharacteristic* ns = s->getCharacteristic(NS_UUID);
  NimBLERemoteCharacteristic* dsc = s->getCharacteristic(DS_UUID);
  cp = s->getCharacteristic(CP_UUID);
  if (!ns || !dsc || !cp) { log("caratteristiche ANCS mancanti"); cp = nullptr; return false; }
  if (!dsc->subscribe(true, onDs, true) || !ns->subscribe(true, onNs, true)) { log("iscrizione rifiutata"); cp = nullptr; return false; }
  log("pronto: ricevo le notifiche");
  return true;
}

// ---- richieste dei dati di una notifica ----
static void chiedi(uint32_t uid) {
  uint8_t b[] = {0, (uint8_t)uid, (uint8_t)(uid >> 8), (uint8_t)(uid >> 16), (uint8_t)(uid >> 24),
                 0,                                   // AppIdentifier
                 1, MAX_TITOLO, 0,                    // Title, lunghezza massima
                 3, MAX_TESTO, 0};                    // Message
  xSemaphoreTake(mtx, portMAX_DELAY);
  ds.clear();
  xSemaphoreGive(mtx);
  chiesto = uid;
  chiestoAt = millis();
  if (!cp || !cp->writeValue(b, sizeof(b), true)) { log("richiesta %lu non scritta", (unsigned long)uid); chiesto = 0; }
}

static NotificaIos* trova(uint32_t uid) {
  for (auto& x : lista) if (x.uid == uid) return &x;
  return nullptr;
}

// risposta completa? 0 = non ancora, 1 = letta, -1 = rovinata
static int leggiRisposta() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  std::vector<uint8_t> b = ds;
  xSemaphoreGive(mtx);
  if (b.size() < 5) return 0;
  if (b[0] != 0) return -1;
  uint32_t uid = b[1] | (b[2] << 8) | (b[3] << 16) | ((uint32_t)b[4] << 24);
  if (uid != chiesto) return -1;
  std::string v[3];
  size_t p = 5;
  for (int k = 0; k < 3; k++) {
    if (p + 3 > b.size()) return 0;
    uint8_t id = b[p];
    uint16_t len = b[p + 1] | (b[p + 2] << 8);
    if (p + 3 + len > b.size()) return 0;
    std::string s((const char*)&b[p + 3], len);
    if (id == 0) v[0] = s; else if (id == 1) v[1] = s; else if (id == 3) v[2] = s;
    p += 3 + len;
  }
  NotificaIos* x = trova(uid);
  if (x) {
    const char* nm = nomeApp(v[0]);
    x->app = nm ? nm : v[0];
    x->titolo = v[1];
    x->testo = v[2];
    x->pronta = true;
    verAncs++;
    log("%s: %s", x->app.c_str(), x->titolo.c_str());
  }
  return 1;
}

// ---- ponte: notifiche girate all'ESP rete e ricevute dagli altri pannelli ----
// al più n byte senza spezzare un carattere UTF-8 (accenti, emoji)
static std::string taglia(const std::string& t, size_t n) {
  if (t.size() <= n) return t;
  while (n && ((uint8_t)t[n] & 0xC0) == 0x80) n--;
  return t.substr(0, n) + "\xE2\x80\xA6";   // …
}
// L'ESP rete accetta comandi di al più 400 byte (WS_MSG_MAX in web.cpp): testo accorciato finché ci sta
static bool inoltra(const NotificaIos& n) {
  JsonDocument d;
  d["cmd"] = "notifica";
  d["uid"] = n.uid;
  d["cat"] = n.cat;
  d["pos"] = n.pos;
  d["neg"] = n.neg;
  d["app"] = taglia(n.app, 32);
  d["titolo"] = taglia(n.titolo, 64);
  size_t max = 200;
  do d["testo"] = taglia(n.testo, max);
  while (measureJson(d) > 380 && (max -= 20) > 0);
  return reteInvia(d);
}
static void inoltraVia(uint32_t uid) {
  JsonDocument d;
  d["cmd"] = "notifica_via";
  d["uid"] = uid;
  reteInvia(d);
}
void ancsRemota(uint32_t uid, uint8_t cat, bool pos, bool neg, const char* app, const char* titolo, const char* testo) {
  if (avviato) return;   // qui c'è già il telefono
  NotificaIos* x = trova(uid);
  if (!x) {
    if (lista.size() >= MAX_NOTIFICHE) lista.erase(lista.begin());
    lista.push_back({uid, cat, pos, neg, true, app, titolo, testo, millis()});
    x = &lista.back();
  } else { x->cat = cat; x->pos = pos; x->neg = neg; x->app = app; x->titolo = titolo; x->testo = testo; }
  x->remota = true;
  verAncs++;
}
void ancsRemotaVia(uint32_t uid) {
  for (size_t k = 0; k < lista.size();) {
    if (lista[k].remota && (!uid || lista[k].uid == uid)) { lista.erase(lista.begin() + k); verAncs++; }
    else k++;
  }
}
void ancsReteCollegata() {
  if (!avviato) return;
  JsonDocument d;
  d["cmd"] = "notifica_ponte";
  d["tel"] = ancsLivello();   // la pagina mostra se il telefono è collegato
  reteInvia(d);
}
void ancsAzioneDaRete(uint32_t uid, bool positiva) {
  if (avviato) { log("azione da un altro pannello o dalla pagina"); ancsAzione(uid, positiva); }
}

bool ancsAzione(uint32_t uid, bool positiva) {
  NotificaIos* r = trova(uid);
  if (r && r->remota) {   // il telefono è sul ponte: l'ESP rete gli gira il tasto
    JsonDocument d;
    d["cmd"] = "notifica_azione";
    d["uid"] = uid;
    d["pos"] = positiva;
    return reteInvia(d);
  }
  if (!cp || !cifrato) return false;
  uint8_t b[] = {2, (uint8_t)uid, (uint8_t)(uid >> 8), (uint8_t)(uid >> 16), (uint8_t)(uid >> 24), (uint8_t)(positiva ? 0 : 1)};
  bool ok = cp->writeValue(b, sizeof(b), true);
  log("azione %s su %lu: %s", positiva ? "positiva" : "negativa", (unsigned long)uid, ok ? "ok" : "rifiutata");
  return ok;
}

// riavvio voluto da qui: il motivo resta nella NVS (riavvia() azzera anche la memoria RTC del registro)
static void riparti(const char* perche) {
  Preferences p;
  if (p.begin("hmi", false)) { p.putString("ancsPerche", perche); p.end(); }
  char t[40];
  snprintf(t, sizeof(t), "Bluetooth (%s)", perche);
  static char fisso[40];
  strlcpy(fisso, t, sizeof(fisso));
  reteAnnunciaRiavvio(fisso);
  delay(600);
  riavvia();
}

// ---- memoria interna: richieste fallite e momento del minimo (GET /api/ancs) ----
static volatile uint32_t fallite = 0, fallitaB = 0, fallitaCaps = 0;
static void allocFallita(size_t b, uint32_t caps, const char*) { fallite++; fallitaB = b; fallitaCaps = caps; }
static uint32_t minVisto = UINT32_MAX, minAt = 0;
void ancsMemoria(uint32_t& nFallite, uint32_t& ultimaB, uint32_t& ultimaCaps, uint32_t& minimoAt) {
  nFallite = fallite; ultimaB = fallitaB; ultimaCaps = fallitaCaps; minimoAt = minAt;
}

// ---- si accende a questo avvio? ----
// NVS "hmi": "ancs" = voluto dall'utente; "ancsProva" = avvio della pila in corso (si toglie 30 s dopo);
// "ancsKo" = blocchi veri di fila durante l'avvio (panic o watchdog dei task: una staccata di corrente o un riavvio
// voluto non contano); "ancsSalta" = questo avvio senza Bluetooth (il WiFi non si era collegato col Bluetooth acceso);
// "ancsWifiKo" = volte di fila che è successo. Si spegne per sempre solo dopo 2 blocchi veri o 3 volte senza WiFi.
static bool deciso = false, decisione = false;
static char decisoPerche[96] = "", primaPerche[96] = "";
bool ancsPartira() {
  if (deciso) return decisione;
  deciso = true;
  Preferences p;
  if (!p.begin("hmi", false)) return false;
  bool voluto = p.getBool("ancs", false), prova = p.getBool("ancsProva", false), salta = p.getBool("ancsSalta", false);
  uint8_t ko = p.getUChar("ancsKo", 0);
  String perche = p.getString("ancsPerche", "");
  if (perche.length()) { p.remove("ancsPerche"); snprintf(primaPerche, sizeof(primaPerche), "[prima] %s", perche.c_str()); }
  esp_reset_reason_t m = esp_reset_reason();
  bool crash = m == ESP_RST_PANIC || m == ESP_RST_INT_WDT || m == ESP_RST_TASK_WDT;
  if (prova) {
    p.putBool("ancsProva", false);
    if (crash) p.putUChar("ancsKo", ++ko);
  }
  if (voluto && ko >= 2) {
    p.putBool("ancs", false);
    p.putUChar("ancsKo", 0);
    voluto = false;
    snprintf(decisoPerche, sizeof(decisoPerche), "il pannello si e' bloccato 2 volte avviando il Bluetooth: spento");
  } else if (voluto && salta) {
    p.putBool("ancsSalta", false);
    voluto = false;
    snprintf(decisoPerche, sizeof(decisoPerche), "avvio senza Bluetooth: prima il WiFi non si era collegato");
    saltato = true;
  } else if (prova && crash) snprintf(decisoPerche, sizeof(decisoPerche), "blocco durante l'avvio del Bluetooth (%u di 2): riprovo", ko);
  p.end();
  decisione = voluto;
  return decisione;
}

// ---- interfaccia ----
static void avvia();
void ancsBegin() {
  heap_caps_register_failed_alloc_callback(allocFallita);
  mtx = xSemaphoreCreateMutex();
  codaNs = xQueueCreate(32, 8);
  if (rtc.magia == 0xA7C5A7C5 && rtc.n && rtc.n <= RTC_RIGHE) {   // righe di prima del riavvio
    std::vector<String> prima;
    for (int k = 0; k < rtc.n; k++) prima.push_back(String("[prima] ") + String(rtc.r[k]).substring(0, 79));
    rtc.n = 0;
    for (auto& r : prima) reg.push_back(r);
    reg.push_back(String("[riavvio] motivo ") + (int)esp_reset_reason());
  }
  acceso = ancsPartira();
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(nome, sizeof(nome), "ESP-NOW Home %02X%02X", mac[4], mac[5]);
  if (primaPerche[0]) log("%s", primaPerche);
  if (decisoPerche[0]) log("%s", decisoPerche);
  if (!acceso) return;
  avvia();   // prima del WiFi: con il WiFi collegato la pila non trova un blocco abbastanza grande
}

// Avvio vero della pila: all'accensione, prima del WiFi (dopo non trova un blocco di RAM abbastanza grande), con la guardia in NVS:
// "ancsProva" si mette prima e si toglie 30 s dopo; se il pannello si blocca in mezzo, ancsPartira() lo conta.
static void segnaProva(bool on) {
  Preferences p;
  if (p.begin("hmi", false)) { p.putBool("ancsProva", on); p.end(); }
}

static uint32_t avviatoAt = 0;
static void avvia() {
  segnaProva(true);
  avviatoAt = millis() ? millis() : 1;
  bool ini = NimBLEDevice::init(nome);
  log("pila Bluetooth: %s, RAM interna libera %u KB", ini ? "avviata" : "NON avviata", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
  if (!ini) { segnaProva(false); avviatoAt = 0; acceso = false; return; }   // niente oggetti su una pila non partita
  NimBLEDevice::setSecurityAuth(true, false, true);          // abbinamento salvato, "Just Works", Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  server = NimBLEDevice::createServer();
  server->setCallbacks(new CbServer());
  server->start();
  avviato = true;   // l'annuncio parte da ancsPoll() col WiFi collegato: il telefono che si ricollega subito e il WiFi
                    // che si collega chiedono RAM insieme (minimo sceso a 8 KB)
  log("acceso: %s", nome);
}

void ancsAccendi(bool on) {
  Preferences p;
  if (p.begin("hmi", false)) {   // scelta dell'utente: si riparte da zero con i conti dei tentativi
    p.putBool("ancs", on);
    p.putUChar("ancsKo", 0);
    p.putUChar("ancsWifiKo", 0);
    p.putBool("ancsSalta", false);
    p.end();
  }
  saltato = false;
  if (on && !avviato) { acceso = true; log("acceso: parte al prossimo riavvio del pannello"); }
  else if (!on) acceso = false;                         // la pila resta fino al riavvio
}

bool ancsAcceso() { return acceso || saltato; }
const char* ancsNome() { return nome; }
const std::vector<NotificaIos>& ancsNotifiche() { return lista; }

int ancsLivello() {
  if (!acceso || !avviato) return 0;
  return conn != BLE_HS_CONN_HANDLE_NONE && cifrato && cp ? 2 : 1;
}

const char* ancsStato() {
  if (saltato) return "riparte quando il WiFi \xC3\xA8 buono";
  if (!acceso) return "spento";
  if (conn == BLE_HS_CONN_HANDLE_NONE) return "in attesa dell'iPhone";
  if (!cifrato) return "abbinamento...";
  return cp ? "collegato" : "collegato, servizio non trovato";
}

// com'è il Bluetooth, per la pagina (Impostazioni → Collegamenti): all'ingresso nell'ESP rete e quando cambia
static int btDetto = -1;
void ancsStatoARete() { btDetto = -1; }
static void btARete() {
  int ora = (ancsAcceso() ? 4 : 0) + ancsLivello();
  static uint32_t prova = 0;
  if (ora == btDetto || millis() - prova < 2000) return;
  prova = millis();
  JsonDocument d;
  d["cmd"] = "dev_bt";
  d["on"] = ancsAcceso();
  d["liv"] = ancsLivello();
  if (reteInvia(d)) btDetto = ora;
}

void ancsPoll() {
  btARete();
  uint32_t lib = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  if (lib < minVisto) { minVisto = lib; minAt = millis() / 1000; }
  if (saltato) {
    static uint32_t buonoDa = 0;
    if (!WiFi.isConnected()) buonoDa = 0;
    else if (!buonoDa) buonoDa = millis();
    else if (millis() - buonoDa > 60000 && schermoInattivo() > 30000) {
      log("WiFi buono da 1 minuto: riparto per riaccendere il Bluetooth");
      riparti("WiFi buono: ripartito per riaccendere il Bluetooth");
    }
  }
  if (!avviato) {
    return;   // acceso a pannello avviato (/api/ancs?on=1): parte al prossimo riavvio
  }
  // collegamento col telefono cambiato: lo si dice all'ESP rete (icona nella pagina); se non è raggiungibile si
  // riprova, e appena rientra lo manda comunque ancsReteCollegata()
  static int livDetto = -1;
  static uint32_t livProva = 0;
  if (ancsLivello() != livDetto && millis() - livProva > 1000) {
    livProva = millis();
    JsonDocument d;
    d["cmd"] = "notifica_ponte";
    d["tel"] = ancsLivello();
    if (reteInvia(d)) livDetto = d["tel"].as<int>();
  }
  // il Bluetooth prende RAM interna che al WiFi serve per collegarsi: se il WiFi non si collega entro 90 s (e c'è una
  // rete configurata e visibile: un router spento o che riparte dopo un blackout non è colpa del Bluetooth), il
  // pannello riparte una volta senza Bluetooth; col WiFi tornato riprova (ancsWifiKo, al più 3 volte di fila)
  static bool wifiVisto = false;
  static uint32_t attesaDa = 0;
#if ANCS_PROVA == 2   // solo per le prove: il WiFi "non si collega" col Bluetooth acceso
  if (false) wifiVisto = true;
  else if (!wifiVisto && imp.ssid.length()) {
#else
  if (WiFi.isConnected()) wifiVisto = true;
  else if (!wifiVisto && imp.ssid.length()) {
#endif
    if (WiFi.status() == WL_NO_SSID_AVAIL) attesaDa = millis();   // la rete non c'è: si aspetta il router
    else if (millis() - attesaDa > 90000) {
      Preferences p;
      uint8_t n = 0;
      if (p.begin("hmi", false)) {
        n = p.getUChar("ancsWifiKo", 0) + 1;
        if (n >= 3) { p.putBool("ancs", false); p.putUChar("ancsWifiKo", 0); }
        else { p.putUChar("ancsWifiKo", n); p.putBool("ancsSalta", true); }
        p.putBool("ancsProva", false);
        p.end();
      }
      const char* m = n >= 3 ? "WiFi mai collegato col Bluetooth acceso, 3 volte di fila: spento" : "WiFi non collegato col Bluetooth acceso: ripartito senza";
      log("%s", m);
      riparti(m);
    }
  }
#if ANCS_PROVA == 1   // solo per le prove: blocco finto durante l'avvio del Bluetooth
  if (avviatoAt && millis() - avviatoAt > 5000) abort();
#endif
  static bool annunciato = false;
  if (!annunciato && (WiFi.isConnected() || millis() > 60000)) {
    annunciato = true;
    annuncia();
    log("in attesa dell'iPhone (WiFi %s)", WiFi.isConnected() ? "collegato" : "assente");
  }
  if (avviatoAt && millis() - avviatoAt > 30000) {
    avviatoAt = 0;
    segnaProva(false);
    Preferences p;
    if (p.begin("hmi", false)) {
      if (p.getUChar("ancsKo", 0)) p.putUChar("ancsKo", 0);
      if (WiFi.isConnected() && !ANCS_PROVA && p.getUChar("ancsWifiKo", 0)) p.putUChar("ancsWifiKo", 0);
      p.end();
    }
    log("Bluetooth stabile, WiFi %s, RAM interna libera %u KB (minimo %u KB)", WiFi.isConnected() ? "collegato" : "SCOLLEGATO",
        (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
  }
  if (perso) {
    perso = false;
    cp = nullptr;
    chiesto = 0;
    daChiedere.clear();
    if (!lista.empty()) { lista.clear(); verAncs++; }   // al ricollegamento l'iPhone rimanda quelle presenti
    viaCoda.clear();
    inoltraVia(0);   // anche dagli altri pannelli e dalle pagine
  }
  static uint32_t riprovaAt = 0;
  static uint8_t tentativi = 0;
  if (daScoprire && cifrato && (int32_t)(millis() - riprovaAt) >= 0) {
    daScoprire = false;
    // blocca il loop per la scoperta (una volta per collegamento); cifrato prima che il collegamento sia registrato:
    // niente client ancora, si riprova tra poco (al più 10 volte)
    if (scopri()) tentativi = 0;
    else if (conn != BLE_HS_CONN_HANDLE_NONE && !server->getClient(conn) && ++tentativi < 10) { daScoprire = true; riprovaAt = millis() + 300; }
    else tentativi = 0;
  }
  uint8_t e[8];
  while (xQueueReceive(codaNs, e, 0) == pdTRUE) {
    uint8_t ev = e[0], fl = e[1], cat = e[2];
    uint32_t uid = e[4] | (e[5] << 8) | (e[6] << 16) | ((uint32_t)e[7] << 24);
    if (ev == 2) {   // tolta (letta sul telefono o cancellata)
      for (size_t k = 0; k < lista.size(); k++)
        if (lista[k].uid == uid) {
          if (lista[k].inviata) viaCoda.push_back(uid);
          lista.erase(lista.begin() + k);
          verAncs++;
          break;
        }
      continue;
    }
    if (fl & 0x01) continue;   // silenziosa
    NotificaIos* x = trova(uid);
    if (!x) {
      if (lista.size() >= MAX_NOTIFICHE) lista.erase(lista.begin());
      lista.push_back({uid, cat, false, false, false, "", "", "", millis()});
      x = &lista.back();
    }
    x->cat = cat;
    x->pos = fl & 0x08;
    x->neg = fl & 0x10;
    if (ev == 0 && (fl & 0x04)) { x->vecchia = true; x->quando = 0; }   // PreExisting: l'iPhone le rimanda tutte a ogni collegamento
    daChiedere.push_back(uid);
  }
  if (chiesto) {
    int r = leggiRisposta();
    if (r != 0 || millis() - chiestoAt > 3000) {
      if (r < 0) log("risposta rovinata per %lu", (unsigned long)chiesto);
      else if (r == 0) log("nessuna risposta per %lu", (unsigned long)chiesto);
      chiesto = 0;
    }
  }
  // all'ESP rete al più un messaggio ogni 250 ms: una raffica riempirebbe le code delle pagine, che l'ESP rete chiude
  // (WS_CODA_MAX). Prima le tolte, poi le pronte non ancora girate (se non è collegato si riprova, per al più 30 s).
  static uint32_t ultimoInvio = 0;
  if (millis() - ultimoInvio >= 250) {
    if (!viaCoda.empty()) {
      inoltraVia(viaCoda.front());
      viaCoda.pop_front();
      ultimoInvio = millis();
    } else
      for (auto& n : lista)
        if (n.pronta && !n.inviata && !n.vecchia) {
          n.inviata = inoltra(n) || millis() - n.quando > 30000;
          ultimoInvio = millis();
          break;
        }
  }
  if (!chiesto && !daChiedere.empty() && cp) {
    uint32_t uid = daChiedere.front();
    daChiedere.pop_front();
    if (trova(uid)) chiedi(uid);
  }
}
