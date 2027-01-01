// ESP rete — WiFi, pagina web e WebSocket.
//
// WiFi: se non c'è una rete salvata, o se non si collega entro 30 s, l'ESP rete accende anche
// la propria rete "ESP-NOW-Home" (password casuale della scheda, vedi ap_pass.h) con portale: dal telefono si apre la pagina
// e si sceglie il WiFi di casa. Con la rete di configurazione accesa riprova il WiFi di casa ogni 2 min
// (quando nessuno è collegato alla rete di configurazione), così dopo un blackout torna da sola.
//
// WebSocket /ws (JSON, identico per pagina web e HMI). Prima di tutto ci si autentica:
//   {"cmd":"auth","pin":"1234"}  oppure  {"cmd":"auth","token":"..."}
//   -> {"evt":"auth","ok":true,"token":"..."} e subito {"evt":"snapshot",...}
// Poi solo variazioni: {"evt":"node",...}, {"evt":"removed","id":7}, {"evt":"pair",...},
// {"evt":"wifi",...}, {"evt":"msg","error":true,"text":"..."}, {"evt":"hb","up":s[,"mem":KB]} ogni 5 s (battito; mem = RAM interna poca).
// Snapshot con "guida":true = ESP rete nuova (PIN predefinito, nessun dispositivo): la pagina propone la procedura del
// primo avvio; {"cmd":"guida_fatta"} la chiude per sempre.
// Regole "Quando... allora..." (regole.h): GET/POST /regole; {"cmd":"regola_prova","id"} esegue subito le azioni.
// Aggiornamenti da GitHub (aggiorna.h): {"cmd":"aggiorna_controlla"}, {"cmd":"aggiorna_tutto"}, {"cmd":"aggiorna_ferma"};
// evento {"evt":"aggiorna","aggiorna":{versione, ultima, pagina, nuova, attivo, passi:[{nome, stato, msg}]}} (anche nello snapshot).
// {"evt":"ring","id":7,"name":"Porta"}: hanno suonato al citofono 7 (telecamera con pulsante; HMI: apre la camera).
// {"cmd":"ring","id":7}: prova, come se avessero premuto il pulsante del citofono 7.
// {"cmd":"ring_ack","id":7,"da":"iPhone"}: qualcuno ha preso la chiamata (tocco sulla finestra, diretta, audio; anche
// listen/talk on valgono come risposta). Agli altri client: {"evt":"ring_end","id":7,"name":"Porta","da":"iPhone"}
// Notifiche del telefono ("Abbina il telefono" di un pannello, il "ponte"): {"cmd":"notifica","uid","cat","app","titolo",
// "testo","pos","neg"} e {"cmd":"notifica_via","uid"} (uid 0 = tutte: telefono scollegato) dal ponte; agli altri client
// {"evt":"notifica",...} e {"evt":"notifica_via","uid"}. {"cmd":"notifica_azione","uid","pos"} da chiunque (rispondi,
// rifiuta, riaggancia, cancella): l'ESP rete lo gira al ponte come {"evt":"notifica_azione","uid","pos"}.
// {"cmd":"notifica_ponte","tel":0|1|2}: il ponte si fa riconoscere appena entra (anche dopo un riavvio dell'ESP rete) e
// ogni volta che cambia il collegamento col telefono (0 Bluetooth spento, 1 in attesa del telefono, 2 collegato).
// {"cmd":"dev_bt","on","liv"} da ogni pannello (anche col Bluetooth spento): nella pagina come "bt"/"btLiv" del suo
// dispositivo. {"cmd":"pannello_bt","id","on"} dalla pagina: l'ESP rete lo gira al pannello come {"evt":"bt","on"}.
// A tutti: {"evt":"telefono","tel":{"liv","ponte","da"}} (anche nello snapshot; liv -1 = nessun ponte, da = secondi
// dall'ultimo cambio). Un pannello con il telefono collegato resta il ponte anche se un altro dice "in attesa".
// (da = nome del pannello se è un dispositivo WiFi, altrimenti quello mandato dalla pagina; "" = sconosciuto): chiudono
// la finestra del citofono. Solo la prima risposta entro 3 minuti dallo squillo conta.
// Comandi: set, toggle, get, blackout, edit, remove, pair, pair_stop, accept, wifi_scan, wifi, pin,
// ota_abort, move/stop/jog/calib (motore, vedi handleCmd), stampante {"id","vel","pausa"} (stampante 3D), thermo {"id","mode","set","hyst","cool","src","kind"} (termostato), fan {"mode","onC","offC"} (ventola.h), alim {"on","batt","sonno","soglia"} (alimentazione.h), mqtt {"on","host","port","user","pass","prefix","disc"} (mqtt.h), telegram {"on","token","notif"} / telegram_link / telegram_link_stop / telegram_forget {"chat"} / telegram_test (telegram.h), extcam {"id","name","room","foto","live"} / extcam_del {"id"} (camext.h), ha {"on","host","port","token"} / ha_elenco / ha_aggiungi {"entity","name","room","to"} / ha_togli {"entity"} (ha.h), tuya_aggiungi {...} / tuya_togli {"id"} / tuya_qr {"uc"} / tuya_qr_ferma (tuya.h), shelly_aggiungi {"ip","name","room"} / shelly_togli {"mac"} / shelly_cerca (shelly.h), ordine {"disp","stanze"} (ordine.h), energia {"gen","via"} (energia.h), liste_collega / liste_codice {"codice"} / liste_scollega / liste_aggiorna / liste_aggiungi {"l","n"} / liste_spunta {"l","id","f"} / liste_togli {"l","id"} (liste di Alexa, evento "liste": liste.h), casa {"label","lat","lon"}, alexa {"on"}, alexa_link, alexa_link_stop, alexa_forget {"ip"}, alexa_dev {"id","visible"}, mqtt_dev {"id","visible"}, route {"id","via"}, repeater {"id","on"} (rete a maglia),
// sd_ripristina (dispositivi dalla copia sulla microSD, poi riavvio), storico_cancella {"periodo":"ora|oggi|settimana|tutto"}
// (eventi dello storico sulla microSD; l'esito arriva con l'evento "sd" → cancella)
// (vedi handleCmd()). Posizione, ora e alba/tramonto: {"evt":"casa"}. Previsioni del tempo: {"evt":"meteo","meteo":{...}}
// (anche nella fotografia iniziale, vedi meteoJson() in meteo.h). Calendari: {"evt":"calendario","calendario":{...}} (anche
// nella fotografia iniziale, vedi calJson() in calendario.h); comandi {"cmd":"calendario","id","nome","colore","url"}
// (uno per volta), {"cmd":"calendario_del","id"} e {"cmd":"calendario_aggiorna"}; il file .ics di un calendario si carica con POST /calendario/file?id=<id>. Aggiornamenti: {"evt":"ota","ota":{...}} (vedi otaStatusJson()).
// {"cmd":"info"} -> {"evt":"info","wifi":..,"casa":..,"fan":..,"alim":..,"mqtt":..,"sd":..} solo a chi lo chiede: la pagina lo manda
// ogni 5 s con le impostazioni aperte ("info":true nello snapshot = comando disponibile).
// {"cmd":"auth","pin":"...","session":false}: accesso senza creare un token (HMI, che ha il PIN nella sua configurazione).
//
// Dispositivi WiFi (CAP_WIFI, es. il relè interno dell'HMI), sullo stesso WebSocket dopo l'accesso:
//   -> {"cmd":"dev_hello","mac":"AA:BB:..","type":1,"channels":1,"key":"..."}   all'avvio e ogni pochi secondi finché
//      non è abbinato. Accesso: con il PIN prima (HMI) oppure con "key", la chiave ricevuta all'abbinamento
//      (telecamera). Senza nessuno dei due il dispositivo può solo comparire tra i trovati in "Aggiungi".
//   <- {"evt":"dev_status","paired":true,"id":7,"key":"<32 hex>","name":"..."}   abbinato (anche dopo "Aggiungi")
//   <- {"evt":"dev_cmd","tag":12,"code":1,"ch":0,"val":1}           comando (CmdCode di protocol.h)
//   -> {"cmd":"dev_result","tag":12,"result":0}                     esito (AckResult)
//   -> {"cmd":"dev_state","mask":1,"channels":1,"powerOn":2}        stato dei relè (dopo ogni cambio)
//   -> {"cmd":"dev_state","motion":1}                               telecamera: 1 movimento, 0 fermo, -1 rilevamento spento
//   -> {"cmd":"dev_riavvio","perche":"aggiornamento"}               sta per riavviarsi (non è un "offline" qualsiasi)
//   -> {"cmd":"dev_diag","testo":"riga\nriga"}                        rapporto di diagnosi, dopo un dev_cmd CMD_DIAG
//   -> {"cmd":"dev_state","ring":1}                                 citofono: hanno premuto il pulsante
//   -> {"cmd":"dev_state","stampa":{"fase","file","pct","manca","sec","u","uo","p","po","vel","flu","ok","usb"}}
//      stampante 3D (progetto stampante/, enh.cpp): pct in decimi di %, temperature in decimi di °C
//   -> {"cmd":"dev_state","meas":[{"k":1,"c":1,"v":2190},..]}       sensori (NODE_SENSORS, es. AHT10 del pannello HMI):
//      k = MeasKind, c = SensorChip, v = valore nell'unità di MeasKind (protocol.h)
//   -> {"cmd":"dev_hb","rssi":-60}                                  ogni 60 s (offline dopo 3 mancati)
//   -> {"cmd":"dev_hb","rssi":-60,"sd":{"ok":true,"totale":MB,"usata":MB,"tipo","giorni","dal":"AAAAMMGG","logKb"}}
//                                                                   telecamera: con la microSD (o "errore")
//   <- {"evt":"dev_audio","listen":true,"talk":false}               citofono: qualcuno ascolta / parla
//
// Audio del citofono (passa da qui: una pagina in HTTPS non può collegarsi a http://citofono). Frame binari
// [tipo, id basso, id alto, PCM 16 bit LE mono 16 kHz]: tipo 2 = microfono (citofono -> chi ascolta), tipo 1 =
// voce (chi parla -> citofono). La pagina chiede {"cmd":"listen","id":8,"on":true} e {"cmd":"talk","id":8,"on":true}
// (uno solo parla; tutte e due le direzioni insieme: l'eco la toglie il citofono con l'AEC). L'inoltro nel task di
// AsyncTCP (audioRelay), senza passare dalla coda dei messaggi; un client lento perde pezzi, non rallenta gli altri.
//
// Aggiornamento del firmware (ota.h), anche da PlatformIO (tools/ota.py):
//   POST /ota?dev=rete|fs|radio|<id del nodo>   corpo = file .bin, intestazione X-Token o X-Pin
//   GET  /ota/status                            avanzamento (JSON)
//   GET  /ota/devices                           nodi registrati (X-Token o X-Pin)
//   GET  /copia, POST /copia                    copia di sicurezza: scarica / ripristina (copia.h), X-Token o X-Pin
//   GET  /etichetta                             etichetta da stampare con i QR (etichetta.h); dati da /etichetta.json
//                                               (token della pagina, o senza dalla rete di configurazione)
//
// Storico su microSD (storico.h), X-Token o X-Pin:
//   GET  /storico/file?p=eventi/2026-11.csv     un file sotto /storico (404 = non c'è; 503 = scheda assente;
//                                               config/ no: la copia del registro contiene le chiavi dei nodi)
//   {"evt":"sd","sd":{"ok":true,"mb":..,"liberiMb":..}} quando la scheda viene montata o tolta (anche nello snapshot)
//   {"evt":"evento","e":{"data":"2026-11-29 15:42:07","tipo":"offline","id":7,"nome":"..","testo":".."}} a ogni evento
//
// Automazioni della pagina (auto_script.h), X-Token o X-Pin:
//   GET  /auto                                  testo dello script
//   POST /auto?azione=verifica|salva            corpo = testo; risposta {"ok":..,"errore":"..","riga":12,"stato":{..}}
//   {"evt":"script","script":{"attivo":true,"salvato":true,"pausa":false,"errore":"..","riga":12}} quando cambia
//                                               (anche nello snapshot); pausa = tutte le automazioni ferme
//   {"cmd":"auto_pausa","on":true|false}        mette in pausa / riprende tutte le automazioni (anche automazioni.cpp)
//
// I messaggi WebSocket arrivano nel task di AsyncTCP: si copiano in una coda e si elaborano in loop(),
// così il nucleo (core.cpp) gira sempre in un solo task.
#include "wifi_vivo.h"
#include "ap_pass.h"
#include "web.h"
#include "core.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <esp_random.h>
#include <Update.h>
#include "espnow_link.h"  // macStr()
#include "ota.h"
#include "casa.h"
#include "meteo.h"
#include "calendario.h"
#include "liste.h"
#include "riavvio.h"
#include "annuncio.h"
#include "auto_script.h"
#include "alexa.h"
#include "ventola.h"
#include "alimentazione.h"
#include "storico.h"
#include "mqtt.h"
#include "telegram.h"
#include "camext.h"
#include "ha.h"
#include "tuya.h"
#include "shelly.h"
#include "ordine.h"
#include "energia.h"
#include "diagnosi.h"
#include "gruppi.h"
#include "memoria.h"
#include "etichetta.h"
#include "copia.h"
#include "aggiorna.h"
#include "regole.h"
#include <SD.h>

#define MAX_SESSIONS     16       // token ricordati (dispositivi che restano collegati)
#define MAX_WS_CLIENTS   12       // lwIP regge 16 collegamenti TCP in tutto: 4 restano a HTTP e MQTT
#define WS_QUEUE_LEN     16
#define WS_MSG_MAX       400      // messaggi fino a qui nella coda (RAM interna)
#define WS_LUNGO_MAX     3000     // più lunghi (rapporti di diagnosi): il testo va in PSRAM, nella coda il puntatore
#define WS_CODA_MAX      12       // messaggi in coda per un client: oltre, il client non riceve più (schermo spento,
                                  // rete lenta) e si chiude: si ricollega da solo e riceve la fotografia completa.
                                  // Ogni messaggio piccolo sta nella RAM interna: senza limite un client fermo ne
                                  // tratteneva fino a 32 (~20 KB), e con l'audio del citofono fino a 32 KB
#define AUDIO_CODA_MAX   6        // frame audio in coda per chi ascolta (~0,2 s): oltre si perdono
#define WS_DISCONNECT    0xFFFF
#define STA_FALLBACK_MS  30000    // senza WiFi per 30 s -> rete di configurazione
#define AP_RETRY_MS      120000   // con la rete di configurazione accesa, riprova il WiFi di casa
#define AP_LINGER_MS     120000   // dopo il collegamento la rete di configurazione resta 2 min
// Blackout (alimentazione.h): senza router il WiFi si spegne e si riprova ogni 5 min per 30 s, niente rete di
// configurazione (trasmetterebbe a vuoto consumando la batteria dell'UPS). Tornata la corrente: subito il WiFi di
// casa, e la rete di configurazione non prima di 3 min (il router impiega un po' a ripartire).
// Il WiFi si spegne solo dopo 2 min senza collegamento (dall'avvio o da quando si è perso): prima di questa
// attesa, un riavvio a batteria (aggiornamento, OTA) spegneva il WiFi dopo 3 s, prima che si collegasse.
#define BLACKOUT_ATTESA_MS   120000
#define BLACKOUT_RIPROVA_MS  300000
#define BLACKOUT_PROVA_MS    30000
#define DOPO_BLACKOUT_AP_MS  180000
#define LOGIN_MAX_FAIL   5
#define LOGIN_LOCK_MS    60000
#define MAX_WIFI_DEVS    8        // telecamere e relè degli HMI collegati insieme
#define HEARTBEAT_UI_MS  5000     // {"evt":"hb"} a pagina e HMI
#define OTA_MAX_IMAGE    (2 * 1024 * 1024)  // firmware di radio e nodi, tenuto in PSRAM
#define OTA_STALL_MS     15000              // trasferimento HTTP fermo: si annulla

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
static DNSServer dns;
static Preferences wprefs;

static String ssid, pass, pin;
static char tokens[MAX_SESSIONS][17];
static uint8_t tokenNext = 0;
static uint32_t authed[MAX_WS_CLIENTS];   // id dei client autenticati (0 = libero)

static bool apOn = false, staConnected = false;
static uint32_t staLostAt = 0, apRetryAt = 0, apStopAt = 0, restartAt = 0;
static bool wifiRisparmio = false;                    // blackout: WiFi spento tra un tentativo e l'altro
static uint32_t risparmioProva = 0, risparmioFine = 0, apNonPrima = 0;
static bool scanPending = false;
static uint32_t scanClient = 0;
static uint8_t loginFails = 0;
static uint32_t lockUntil = 0;

struct WsMsg {
  uint32_t client;
  uint16_t len;              // WS_DISCONNECT = client scollegato
  char*    lungo;            // != nullptr: il testo è qui (PSRAM, lo libera webPoll), non in text
  char     text[WS_MSG_MAX];
};
static QueueHandle_t wsQueue;

// Dispositivi WiFi collegati: client WebSocket -> nodo del registro
static struct { uint32_t client; uint8_t mac[6]; uint16_t id; uint8_t bt; int8_t btLiv; } wdev[MAX_WIFI_DEVS];
// bt: Bluetooth del pannello ("Abbina il telefono") come lo dice il pannello (dev_bt): 0 non detto, 1 spento, 2 acceso;
// btLiv: 0 spento, 1 in attesa del telefono, 2 telefono collegato
// audio del citofono, per posto di wdev: chi ascolta e chi parla (id dei client WebSocket)
#define AUDIO_ASC_MAX 4
#define AUDIO_VOCE    1
#define AUDIO_MIC     2
static struct { uint32_t asc[AUDIO_ASC_MAX]; uint32_t parla; } wau[MAX_WIFI_DEVS];

static bool passed(uint32_t t) { return (int32_t)(millis() - t) >= 0; }

// ============================================================
// Sessioni
// ============================================================
static bool isAuthed(uint32_t c) {
  for (uint32_t a : authed) if (a == c) return true;
  return false;
}

static void addAuthed(uint32_t c) {
  if (isAuthed(c)) return;
  for (uint32_t& a : authed) if (!a) { a = c; return; }
  authed[0] = c;  // pieno: si sostituisce il primo (cleanupClients ne limita comunque il numero)
}

static void removeAuthed(uint32_t c) {
  for (uint32_t& a : authed) if (a == c) a = 0;
}

static const char* newToken() {
  char* t = tokens[tokenNext];
  snprintf(t, 17, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  tokenNext = (tokenNext + 1) % MAX_SESSIONS;
  wprefs.putBytes("tokens", tokens, sizeof(tokens));
  wprefs.putUChar("toknext", tokenNext);
  return t;
}

static bool validToken(const char* t) {
  if (!t || strlen(t) != 16) return false;
  for (auto& k : tokens) if (!strcmp(k, t)) return true;
  return false;
}

// ============================================================
// JSON
// ============================================================
static uint32_t lentiChiusi = 0;   // client chiusi perché non ricevevano (diagnostica: info)

// Manda un testo a un client, se non ha già troppi messaggi in coda (vedi WS_CODA_MAX)
static void inviaTesto(uint32_t client, const String& s) {
  AsyncWebSocketClient* c = ws.client(client);
  if (!c || c->status() != WS_CONNECTED) return;   // già in chiusura
  if (c->queueLen() >= WS_CODA_MAX) {
    lentiChiusi++;
    Serial.printf("WebSocket: client %u non riceve (%u messaggi in coda): chiuso\n", (unsigned)client, (unsigned)c->queueLen());
    c->close();
    return;
  }
  c->text(s);
}

static void sendTo(uint32_t client, JsonDocument& d) {
  String s;
  serializeJson(d, s);
  inviaTesto(client, s);
}

static void broadcast(JsonDocument& d) {
  String s;
  for (uint32_t a : authed) {
    if (!a) continue;
    if (!s.length()) serializeJson(d, s);
    inviaTesto(a, s);
  }
}

static bool anyAuthed() {
  for (uint32_t a : authed) if (a) return true;
  return false;
}

static String keyHex(const uint8_t* k) {
  char h[KEY_LEN * 2 + 1];
  for (int j = 0; j < KEY_LEN; j++) sprintf(h + 2 * j, "%02x", k[j]);
  return h;
}

static void nodeJson(JsonObject o, int i) {
  const Node& n = nodes[i];
  o["id"] = n.id;
  o["name"] = n.name;
  o["room"] = n.room;
  o["type"] = nodeTypeName(n.type);
  o["typeId"] = n.type;
  o["channels"] = n.channels;
  o["mac"] = macStr(n.mac);
  o["status"] = nodeStatus(i);
  for (int k = 0; k < MAX_WIFI_DEVS; k++)   // pannello collegato che ha detto com'è il suo Bluetooth
    if (wdev[k].client && wdev[k].id == n.id && wdev[k].bt) { o["bt"] = wdev[k].bt == 2; o["btLiv"] = wdev[k].btLiv; }
  if (!rt[i].online && nodeRiavvioPerche(i)) o["riavvio"] = nodeRiavvioPerche(i);
  if (rt[i].lastSeen) {
    o["rssi"] = rt[i].rssi;
    o["ago"] = (millis() - rt[i].lastSeen) / 1000;
  }
  if (rt[i].hasRelay) {
    JsonArray on = o["on"].to<JsonArray>();
    for (int c = 0; c < rt[i].relay.channels; c++) on.add((bool)((rt[i].relay.mask >> c) & 1));
    static const char* po[] = {"off", "on", "ultimo"};
    if (!nodeEsterno(i)) o["powerOn"] = rt[i].relay.powerOn <= 2 ? po[rt[i].relay.powerOn] : "?";
  }
  if (rt[i].hasTH) {
    o["temp"] = rt[i].temp_c100 / 100.0;
    o["hum"] = rt[i].hum_c100 / 100.0;
  }
  if (rt[i].hasMotor) {
    const MotorState& m = rt[i].motor;
    o["pos"] = m.pct;
    o["target"] = m.target;
    o["moving"] = m.moving;             // 0 fermo, 1 apre, 2 chiude
    o["calibrated"] = (bool)(m.flags & MF_CALIBRATED);
    o["uncertain"] = (bool)(m.flags & MF_UNCERTAIN);
    o["endstop"] = (bool)(m.flags & MF_ENDSTOP);       // finecorsa del chiuso in uso
    o["ends"] = ((m.flags & MF_ENDSTOP) ? 1 : 0) | ((m.flags & MF_END_OPEN) ? 2 : 0);
    o["atClosed"] = (bool)(m.flags & MF_AT_CLOSED);    // switch premuti adesso
    o["atOpen"] = (bool)(m.flags & MF_AT_OPEN);
    o["autocal"] = (bool)(m.flags & MF_AUTOCAL);
    o["reversed"] = (bool)(m.flags & MF_REVERSED);
    o["steps"] = m.pos;
    o["travel"] = m.travel;
    o["speed"] = m.speed;
  }
  if (n.type == NODE_THERMO) {
    JsonObject t = o["thermo"].to<JsonObject>();
    t["src"] = n.thermoSrc;                       // id del sensore scelto (0 = nessuno)
    t["kind"] = n.thermoKind == M_TEMP2 ? "temp2" : "temp";
    float st = thermoSourceTemp(i);
    if (!isnan(st)) t["srcTemp"] = roundf(st * 10) / 10;   // temperatura del sensore adesso
    if (rt[i].hasThermo) {
      const ThermoState& s = rt[i].thermo;
      static const char* modes[] = {"off", "auto", "on"};
      t["on"] = (bool)s.on;                       // relè acceso
      t["mode"] = s.mode <= TM_ON ? modes[s.mode] : "?";
      t["cool"] = (bool)(s.flags & TF_COOL);
      t["tempOk"] = (bool)(s.flags & TF_TEMP_OK); // il nodo ha una temperatura recente
      if (s.temp_c10 != TEMP_NONE) t["temp"] = s.temp_c10 / 10.0;   // quella che usa il nodo
      t["set"] = s.set_c10 / 10.0;
      t["hyst"] = s.hyst_c10 / 10.0;
    }
  }
  if (rt[i].measMask) {   // nodo "sensori": tutte le misure + i chip trovati; temp/hum anche come i vecchi nodi
    JsonObject m = o["meas"].to<JsonObject>();
    JsonArray chips = o["sensors"].to<JsonArray>();
    uint32_t seen = 0;
    for (uint8_t k = 1; k < M_COUNT; k++) {
      if (!(rt[i].measMask & (1 << k))) continue;
      float v = measValue(k, rt[i].meas[k]);
      v = measRound(k, v);
      m[measKey(k)] = v;
      if (k == M_TEMP) o["temp"] = v;
      if (k == M_HUM) o["hum"] = v;
      uint8_t c = rt[i].measChip[k];
      if (c < 32 && !(seen & (1u << c))) { seen |= 1u << c; chips.add(chipName(c)); }
    }
  } else if (n.type == NODE_SENSORS && n.measKinds) {   // prima del primo STATE dopo un riavvio: solo i tipi
    JsonArray kinds = o["kinds"].to<JsonArray>();
    for (uint8_t k = 1; k < M_COUNT; k++) if (n.measKinds & (1 << k)) kinds.add(measKey(k));
  }
  if (rt[i].hasPrinter) {   // stampante 3D
    const PrinterRt& p = rt[i].printer;
    JsonObject j = o["stampa"].to<JsonObject>();
    j["fase"] = printerFaseNome(p.fase);
    if (p.fase != PF_NIENTE) {
      j["file"] = (const char*)p.file;
      j["pct"] = p.pct / 10.0;
      j["sec"] = p.sec;
      if (p.manca >= 0) j["manca"] = p.manca;
      if (p.fase == PF_ERRORE) j["errore"] = (const char*)p.errore;
    }
    if (p.attesa[0]) j["attesa"] = (const char*)p.attesa;
    if (p.prossimo[0]) { j["prossimo"] = (const char*)p.prossimo; j["coda"] = p.inCoda; }
    if (p.u != PR_NONE) j["ugello"] = p.u / 10.0;
    if (p.uo != PR_NONE) j["ugelloObj"] = p.uo / 10.0;
    if (p.p != PR_NONE) j["piatto"] = p.p / 10.0;
    if (p.po != PR_NONE) j["piattoObj"] = p.po / 10.0;
    if (p.vel >= 0) j["vel"] = p.vel;
    if (p.flu >= 0) j["flu"] = p.flu;
    j["risponde"] = p.ok;
    j["usb"] = p.usb;
  }
  if (rt[i].hasBin) {
    o["active"] = rt[i].active;
    o["since"] = (millis() - rt[i].changedAt) / 1000;  // secondi dall'ultimo cambio
  }
  if (nodeOnBattery(i)) o["battery"] = true;
  if (nodes[i].caps & CAP_ESP8266) o["esp8266"] = true;
  if (n.type == NODE_RELAY || n.type == NODE_MOTOR || n.type == NODE_THERMO) o["alexa"] = !(n.opts & OPT_NO_ALEXA);
  if (n.type == NODE_RELAY && (n.opts & OPT_CONFERMA)) o["conferma"] = true;
  if (!nodeFromHa(i)) o["mqtt"] = !(n.opts & OPT_NO_MQTT);   // quelli di Home Assistant su MQTT mai
  haNodoJson(i, o);
  tuyaNodoJson(i, o);
  shellyNodoJson(i, o);
  if (!nodeOnWifi(i)) {   // rete a maglia e qualità del collegamento
    JsonObject m = o["mesh"].to<JsonObject>();
    m["via"] = rt[i].via;                         // da dove passa adesso: id del ripetitore, 0 = diretto
    int k = rt[i].via ? findById(rt[i].via) : -1;
    if (k >= 0) m["viaName"] = (const char*)nodes[k].name;
    uint16_t r = nodeRoute(i);
    m["route"] = r == VIA_DIRECT ? -1 : r;        // strada scelta: 0 = automatica, -1 = diretta, id del ripetitore
    int q = nodeLinkPct(i);
    if (q >= 0) m["link"] = q;                    // % dei messaggi arrivati
    if (nodeCanRepeat(i)) m["repeater"] = nodeRepeats(i);
  }
  if (nodeOnWifi(i)) {
    o["wifi"] = true;
    if (rt[i].ip) o["ip"] = IPAddress(rt[i].ip).toString();
    if (n.type == NODE_CAMERA) o["camKey"] = keyHex(n.key);  // solo a chi è entrato con il PIN
    if (rt[i].sdStato) {   // telecamera: microSD (dal dev_hb)
      JsonObject sd = o["sd"].to<JsonObject>();
      sd["ok"] = rt[i].sdStato == 1;
      if (rt[i].sdStato == 1) {
        sd["mb"] = rt[i].sdMb;
        sd["usata"] = rt[i].sdUsataMb;
        sd["giorni"] = rt[i].sdGiorni;
        if (rt[i].sdDal) sd["dal"] = rt[i].sdDal;
        sd["logKb"] = rt[i].sdLogKb;
        if (rt[i].sdTipo[0]) sd["tipo"] = (const char*)rt[i].sdTipo;
      } else sd["errore"] = (const char*)rt[i].sdErr;
    }
  }
  if (rt[i].batt_mV) {
    o["batt"] = rt[i].batt_mV;
    o["lowBatt"] = rt[i].batt_mV < LOW_BATT_MV;
  }
}

static void pairJson(JsonObject o) {
  uint32_t left = pairSecondsLeft();
  o["open"] = left > 0;
  o["left"] = left;
  JsonArray f = o["found"].to<JsonArray>();
  for (int k = 0; k < nCands; k++) {
    JsonObject c = f.add<JsonObject>();
    c["n"] = k;
    c["mac"] = macStr(cands[k].mac);
    c["type"] = nodeTypeName(cands[k].hello.nodeType);
    c["channels"] = cands[k].hello.channels;
    c["rssi"] = cands[k].rssi;
    if (cands[k].via) {   // sentito tramite un ripetitore
      int r = findById(cands[k].via);
      c["via"] = r >= 0 ? (const char*)nodes[r].name : "?";
    }
    if (cands[k].known >= 0 && nodes[cands[k].known].id) c["known"] = nodes[cands[k].known].name;
  }
}

static void wifiJson(JsonObject o) {
  o["configured"] = ssid.length() > 0;
  o["ssid"] = ssid;
  o["connected"] = staConnected;
  if (staConnected) {
    o["ip"] = WiFi.localIP().toString();
    o["rssi"] = WiFi.RSSI();
  }
  o["host"] = HOSTNAME ".local";
  o["mac"] = WiFi.macAddress();
  if (*radioMac()) o["radioMac"] = radioMac();
  o["ap"] = apOn;
  o["apSsid"] = AP_SSID;
  o["apPass"] = apPassword("web");   // solo ai client con il PIN (wifiJson va nello snapshot dopo l'accesso)
  // diagnostica: da quanto è accesa e perché è ripartita l'ultima volta
  o["uptime"] = (uint32_t)(esp_timer_get_time() / 1000000);
  static const char* why[] = {"sconosciuto", "accensione", "pin esterno", "software", "errore (panic)",
                              "watchdog interrupt", "watchdog task", "watchdog", "deep sleep", "calo di tensione", "SDIO"};
  int r = esp_reset_reason();
  o["reset"] = r >= 0 && r < (int)(sizeof(why) / sizeof(*why)) ? why[r] : "altro";
  memoriaJson(o);
}

// Snapshot completo per un client appena autenticato: dispositivi e lo stato di ogni modulo. Da lì in poi riceve
// solo le variazioni (eventi).
static void telJson(JsonObject o);   // telefono abbinato a un pannello (più sotto, con le notifiche)
static void telScollegato(uint32_t client);
static void sendSnapshot(uint32_t client) {
  JsonDocument d;
  d["evt"] = "snapshot";
  JsonArray arr = d["nodes"].to<JsonArray>();
  for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id) nodeJson(arr.add<JsonObject>(), i);
  pairJson(d["pair"].to<JsonObject>());
  wifiJson(d["wifi"].to<JsonObject>());
  d["defaultPin"] = pin == DEFAULT_PIN;
  // procedura del primo avvio sulla pagina: solo su un'ESP rete nuova, finché non la si finisce o la si salta
  if (pin == DEFAULT_PIN && !wprefs.getBool("guida", false)) {
    bool vuota = true;
    for (int i = 0; i < MAX_PEERS && vuota; i++) if (nodes[i].id) vuota = false;
    if (vuota) d["guida"] = true;
  }
  otaStatusJson(d["ota"].to<JsonObject>());
  aggiornaJson(d["aggiorna"].to<JsonObject>());
  JsonObject casa = d["casa"].to<JsonObject>();
  casaJson(casa);
  casa["auto"] = autoEnabled();
  scriptStatusJson(d["script"].to<JsonObject>());
  alexaStatusJson(d["alexa"].to<JsonObject>());
  fanJson(d["fan"].to<JsonObject>());
  alimJson(d["alim"].to<JsonObject>());
  mqttJson(d["mqtt"].to<JsonObject>());
  telegramJson(d["telegram"].to<JsonObject>());
  camextJson(d["extcams"].to<JsonArray>());
  haJson(d["ha"].to<JsonObject>());
  tuyaJson(d["tuya"].to<JsonObject>());
  shellyJson(d["shelly"].to<JsonObject>());
  ordineJson(d["ordine"].to<JsonObject>());
  energiaJson(d["energia"].to<JsonObject>());
  gruppiJson(d["gruppi"].to<JsonArray>());
  storicoJson(d["sd"].to<JsonObject>());
  meteoJson(d["meteo"].to<JsonObject>());
  calJson(d["calendario"].to<JsonObject>());
  listeJson(d["liste"].to<JsonObject>());
  telJson(d["tel"].to<JsonObject>());
  d["info"] = true;
  sendTo(client, d);
}

// dati delle impostazioni che cambiano senza un evento (segnale, tempo di accensione, ora, temperatura, contatori)
static volatile uint32_t audioIn = 0, audioOut = 0, audioPersi = 0, audioScarti = 0;   // diagnostica (info)

static void sendInfo(uint32_t client) {
  JsonDocument d;
  JsonObject au = d["audio"].to<JsonObject>();
  au["arrivati"] = audioIn;
  au["inoltrati"] = audioOut;
  au["persi"] = audioPersi;
  au["scartati"] = audioScarti;
  d["evt"] = "info";
  wifiJson(d["wifi"].to<JsonObject>());
  JsonObject casa = d["casa"].to<JsonObject>();
  casaJson(casa);
  casa["auto"] = autoEnabled();
  fanJson(d["fan"].to<JsonObject>());
  alimJson(d["alim"].to<JsonObject>());
  mqttJson(d["mqtt"].to<JsonObject>());
  storicoJson(d["sd"].to<JsonObject>());
  sendTo(client, d);
}

static void broadcastWifi() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "wifi";
  wifiJson(d["wifi"].to<JsonObject>());
  broadcast(d);
}

void uiWifiChanged() { broadcastWifi(); }

void uiAlexa() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "alexa";
  alexaStatusJson(d["alexa"].to<JsonObject>());
  broadcast(d);
}

void uiFan() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "fan";
  fanJson(d["fan"].to<JsonObject>());
  broadcast(d);
}

void uiAlim() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "alim";
  alimJson(d["alim"].to<JsonObject>());
  broadcast(d);
}

void uiExtcams() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "extcams";
  camextJson(d["extcams"].to<JsonArray>());
  broadcast(d);
}

void uiMqtt() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "mqtt";
  mqttJson(d["mqtt"].to<JsonObject>());
  broadcast(d);
}

void uiHa() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "ha";
  haJson(d["ha"].to<JsonObject>());
  broadcast(d);
}

void uiHaElenco(uint32_t client, JsonDocument& d) { sendTo(client, d); }

void uiShelly() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "shelly";
  shellyJson(d["shelly"].to<JsonObject>());
  broadcast(d);
}

static void msgTo(uint32_t client, bool error, const char* text);
void uiShellyEsito(uint32_t client, bool errore, const char* testo) { msgTo(client, errore, testo); }

void uiTuya() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "tuya";
  tuyaJson(d["tuya"].to<JsonObject>());
  broadcast(d);
}

void uiEnergia() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "energia";
  energiaJson(d["energia"].to<JsonObject>());
  broadcast(d);
}

void uiDiag(int i) {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "diag";
  diagJson(i, d["diag"].to<JsonObject>());
  broadcast(d);
}

void uiOrdine() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "ordine";
  ordineJson(d["ordine"].to<JsonObject>());
  broadcast(d);
}

void uiGruppi() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "gruppi";
  gruppiJson(d["gruppi"].to<JsonArray>());
  broadcast(d);
}

void uiTelegram() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "telegram";
  telegramJson(d["telegram"].to<JsonObject>());
  broadcast(d);
}

void uiSd() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "sd";
  storicoJson(d["sd"].to<JsonObject>());
  broadcast(d);
}

void uiEvento(const char* data, const char* tipo, uint16_t id, const char* nome, const char* testo) {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "evento";
  JsonObject e = d["e"].to<JsonObject>();
  e["data"] = data;
  e["tipo"] = tipo;
  if (id) e["id"] = id;
  e["nome"] = nome;
  e["testo"] = testo;
  broadcast(d);
}

void uiAutoChanged() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "script";
  scriptStatusJson(d["script"].to<JsonObject>());
  broadcast(d);
}

static void msgTo(uint32_t client, bool error, const char* text) {
  JsonDocument d;
  d["evt"] = "msg";
  d["error"] = error;
  d["text"] = text;
  sendTo(client, d);
}

// ---------------- Notifiche dal nucleo ----------------
void uiNodeChanged(int i) {
  mqttNodeChanged(i);
  if (!anyAuthed() || i < 0 || !nodes[i].id) return;
  JsonDocument d;
  d["evt"] = "node";
  nodeJson(d["node"].to<JsonObject>(), i);
  broadcast(d);
}

// chiamata del citofono ancora senza risposta: millis dello squillo (0 = nessuna)
static uint32_t ringAt[MAX_PEERS];
static const uint32_t RING_ATTIVO_MS = 180000;

void uiRing(int i) {
  if (i >= 0 && i < MAX_PEERS) ringAt[i] = millis() | 1;
  if (!anyAuthed() || i < 0 || !nodes[i].id) return;
  JsonDocument d;
  d["evt"] = "ring";
  d["id"] = nodes[i].id;
  d["name"] = nodes[i].name;
  broadcast(d);
}

void uiNodeRemoved(uint16_t id) {
  mqttNodeRemoved(id);
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "removed";
  d["id"] = id;
  broadcast(d);
}

void uiPairChanged() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "pair";
  pairJson(d["pair"].to<JsonObject>());
  broadcast(d);
}

void uiCasa() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "casa";
  JsonObject casa = d["casa"].to<JsonObject>();
  casaJson(casa);
  casa["auto"] = autoEnabled();
  broadcast(d);
}

void uiMeteo() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "meteo";
  meteoJson(d["meteo"].to<JsonObject>());
  broadcast(d);
}

void uiListe() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "liste";
  listeJson(d["liste"].to<JsonObject>());
  broadcast(d);
}

void uiCalendario() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "calendario";
  calJson(d["calendario"].to<JsonObject>());
  broadcast(d);
}

void uiOta() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "ota";
  otaStatusJson(d["ota"].to<JsonObject>());
  broadcast(d);
}

void uiAggiorna() {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "aggiorna";
  aggiornaJson(d["aggiorna"].to<JsonObject>());
  broadcast(d);
}

String webPin() { return pin; }

void uiMessage(bool error, const char* text) {
  if (!anyAuthed()) return;
  JsonDocument d;
  d["evt"] = "msg";
  d["error"] = error;
  d["text"] = text;
  broadcast(d);
}

// ============================================================
// WiFi
// ============================================================
static void startAp() {
  if (apOn) return;
  WiFi.setAutoReconnect(false);
  if (ssid.length() && !staConnected) WiFi.disconnect();  // i tentativi continui disturbano la rete AP
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, apPassword("web").c_str());
  dns.start(53, "*", WiFi.softAPIP());
  apOn = true;
  apRetryAt = millis() + AP_RETRY_MS;
  Serial.printf("Rete di configurazione accesa: \"%s\", password \"%s\", poi apri http://%s\n",
                AP_SSID, apPassword("web").c_str(), WiFi.softAPIP().toString().c_str());
  broadcastWifi();
}

static void stopAp() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
  Serial.println("Rete di configurazione spenta");
  broadcastWifi();
}

static void serviceWifi() {
  bool conn = WiFi.status() == WL_CONNECTED;
  // collegato solo per la scheda: il router non lo sente più (wifi_vivo.h). Si rifà il WiFi: ESP-NOW si ferma
  // un attimo (stessa radio), ma tanto senza WiFi da fuori non arrivava niente
  if (!wifiRisparmio && wifiVivoPoll(conn)) {
    Serial.printf("WiFi: il router non risponde piu', lo rifaccio (%lu)\n", (unsigned long)wifiVivoRipristini());
    WiFi.disconnect();
    delay(100);
    WiFi.begin(ssid.c_str(), pass.c_str());
    staLostAt = millis();
    return;
  }
  if (conn != staConnected) {
    staConnected = conn;
    if (conn) {
      WiFi.setAutoReconnect(true);
      Serial.printf("WiFi collegato a \"%s\": http://%s.local  (IP %s)\n", ssid.c_str(), HOSTNAME,
                    WiFi.localIP().toString().c_str());
      if (apOn) apStopAt = millis() + AP_LINGER_MS;
    } else {
      staLostAt = millis();
      Serial.println("WiFi perso, riprovo...");
    }
    broadcastWifi();
  }

  // ---- blackout: risparmio del WiFi ----
  bool blackout = alimCorrente() == 0;
  if (blackout && !conn && ssid.length() && (wifiRisparmio || millis() - staLostAt > BLACKOUT_ATTESA_MS)) {
    if (apOn && WiFi.softAPgetStationNum() == 0) stopAp();
    if (!apOn) {
      if (!wifiRisparmio) {
        wifiRisparmio = true;
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        risparmioProva = millis() + BLACKOUT_RIPROVA_MS;
        risparmioFine = 0;
        Serial.println("Blackout senza WiFi: WiFi spento, lo riprovo ogni 5 minuti");
      } else if (!risparmioFine && passed(risparmioProva)) {
        Serial.printf("Blackout: riprovo il WiFi \"%s\"...\n", ssid.c_str());
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);
        WiFi.begin(ssid.c_str(), pass.c_str());
        risparmioFine = millis() + BLACKOUT_PROVA_MS;
      } else if (risparmioFine && passed(risparmioFine)) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        risparmioFine = 0;
        risparmioProva = millis() + BLACKOUT_RIPROVA_MS;
      }
    }
    if (apOn) dns.processNextRequest();
    if (restartAt && passed(restartAt)) reteRiavvia();
    return;
  }
  if (wifiRisparmio) {   // collegato durante un tentativo, oppure la corrente è tornata
    wifiRisparmio = false;
    risparmioFine = 0;
    if (!conn) {
      Serial.println("Corrente tornata: riaccendo il WiFi");
      WiFi.mode(WIFI_STA);
      WiFi.setSleep(false);
      WiFi.setAutoReconnect(true);
      WiFi.begin(ssid.c_str(), pass.c_str());
      staLostAt = millis();
      apNonPrima = millis() + DOPO_BLACKOUT_AP_MS;
    }
  }

  if (!ssid.length()) {
    if (!apOn) startAp();
  } else if (!conn && !apOn && !blackout && millis() - staLostAt > STA_FALLBACK_MS && (!apNonPrima || passed(apNonPrima))) {
    startAp();
  } else if (!conn && apOn && passed(apRetryAt)) {
    apRetryAt = millis() + AP_RETRY_MS;
    if (WiFi.softAPgetStationNum() == 0) {
      Serial.printf("Riprovo il WiFi \"%s\"...\n", ssid.c_str());
      WiFi.begin(ssid.c_str(), pass.c_str());
    }
  }
  if (apOn && conn && apStopAt && passed(apStopAt)) {
    apStopAt = 0;
    stopAp();
  }
  if (apOn) dns.processNextRequest();

  if (scanPending) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {
      scanPending = false;
      msgTo(scanClient, true, "Ricerca delle reti fallita");
    } else if (n >= 0) {
      scanPending = false;
      JsonDocument d;
      d["evt"] = "wifi_scan";
      JsonArray nets = d["nets"].to<JsonArray>();
      for (int k = 0; k < n && k < 30; k++) {
        if (!WiFi.SSID(k).length()) continue;
        JsonObject o = nets.add<JsonObject>();
        o["ssid"] = WiFi.SSID(k);
        o["rssi"] = WiFi.RSSI(k);
        o["lock"] = WiFi.encryptionType(k) != WIFI_AUTH_OPEN;
      }
      WiFi.scanDelete();
      sendTo(scanClient, d);
    }
  }

  if (restartAt && passed(restartAt)) reteRiavvia();  // non ESP.restart(): vedi riavvio.h e core.h
}

// ============================================================
// Comandi dal WebSocket
// ============================================================
static void handleAuth(uint32_t client, JsonDocument& d) {
  JsonDocument r;
  r["evt"] = "auth";
  if (lockUntil && !passed(lockUntil)) {
    r["ok"] = false;
    r["err"] = "Troppi tentativi: riprova tra un minuto";
    sendTo(client, r);
    return;
  }
  const char* tok = d["token"] | (const char*)nullptr;
  const char* p = d["pin"] | (const char*)nullptr;
  bool session = d["session"] | true;  // false: niente token (l'HMI rimanda il PIN a ogni collegamento)
  bool ok = false;
  if (tok && validToken(tok)) {
    ok = true;
    r["token"] = tok;
  } else if (p) {
    if (pin == p) {
      ok = true;
      loginFails = 0;
      if (session) r["token"] = newToken();
    } else {
      r["err"] = "PIN errato";
      if (++loginFails >= LOGIN_MAX_FAIL) {
        loginFails = 0;
        lockUntil = millis() + LOGIN_LOCK_MS;
        r["err"] = "PIN errato. Troppi tentativi: riprova tra un minuto";
      }
    }
  }
  r["ok"] = ok;
  sendTo(client, r);
  if (ok) {
    addAuthed(client);
    sendSnapshot(client);
  }
}

static int nodeFromJson(uint32_t client, JsonDocument& d) {
  int i = findById(d["id"] | 0);
  if (i < 0) msgTo(client, true, "Dispositivo sconosciuto");
  return i;
}

// ============================================================
// Dispositivi WiFi
// ============================================================
static int wdevByClient(uint32_t c) {
  for (int k = 0; k < MAX_WIFI_DEVS; k++) if (wdev[k].client == c) return k;
  return -1;
}

static bool parseMac(const char* s, uint8_t mac[6]) {
  unsigned v[6];
  if (!s || sscanf(s, "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return false;
  for (int k = 0; k < 6; k++) mac[k] = v[k];
  return true;
}

// paired: id e chiave del dispositivo (la conserva e con quella si fa riconoscere senza PIN)
static void sendDevStatus(uint32_t client, uint16_t id) {
  JsonDocument d;
  d["evt"] = "dev_status";
  d["paired"] = id != 0;
  int i = id ? findById(id) : -1;
  if (i >= 0) {
    d["id"] = id;
    d["key"] = keyHex(nodes[i].key);
    d["name"] = (const char*)nodes[i].name;   // il dispositivo lo mostra a chi lo cerca in rete (annuncio.h)
  }
  sendTo(client, d);
}

static uint32_t clientIp(uint32_t client) {
  AsyncWebSocketClient* c = ws.client(client);
  return c ? (uint32_t)c->remoteIP() : 0;
}

static void handleDevCmd(uint32_t client, const char* cmd, JsonDocument& d) {
  int k = wdevByClient(client);
  if (!strcmp(cmd, "dev_bt")) {   // {"on", "liv"}: Bluetooth del pannello, per la pagina (Impostazioni → Collegamenti)
    if (k < 0) return;
    wdev[k].bt = (d["on"] | false) ? 2 : 1;
    wdev[k].btLiv = d["liv"] | 0;
    int j = findById(wdev[k].id);
    if (j >= 0) uiNodeChanged(j);
    return;
  }
  if (!strcmp(cmd, "dev_hello")) {
    uint8_t mac[6];
    if (!parseMac(d["mac"] | "", mac)) return;
    if (k < 0) for (int m = 0; m < MAX_WIFI_DEVS; m++) if (!wdev[m].client) { k = m; break; }
    if (k < 0) { msgTo(client, true, "Troppi dispositivi WiFi collegati"); return; }
    // Lo stesso dispositivo con un collegamento vecchio (riavviato senza chiuderlo, es. dopo un OTA): il posto vecchio
    // si libera subito, altrimenti due posti con lo stesso id (l'audio del citofono finiva in quello sbagliato)
    for (int m = 0; m < MAX_WIFI_DEVS; m++) {
      if (m == k || !wdev[m].client || memcmp(wdev[m].mac, mac, 6)) continue;
      AsyncWebSocketClient* vecchio = ws.client(wdev[m].client);
      if (vecchio) vecchio->close();
      memset(&wdev[m], 0, sizeof(wdev[m]));
      memset(&wau[m], 0, sizeof(wau[m]));
    }
    if (wdev[k].client != client) memset(&wau[k], 0, sizeof(wau[k]));
    wdev[k].client = client;
    memcpy(wdev[k].mac, mac, 6);
    wdev[k].id = 0;
    uint8_t type = d["type"] | NODE_RELAY, ch = d["channels"] | 1;
    // Accesso: con il PIN (HMI) oppure con la chiave ricevuta all'abbinamento (telecamera). Senza nessuno dei due
    // il dispositivo può solo farsi trovare durante la finestra di abbinamento.
    int r = nodeByMac(mac);
    bool ok = isAuthed(client) ||
              (r >= 0 && nodeOnWifi(r) && keyHex(nodes[r].key) == String(d["key"] | ""));
    if (!ok) {
      wifiDevCandidate(mac, type, ch);
      sendDevStatus(client, 0);
      return;
    }
    int i = wifiDevHello(mac, type, ch);
    if (i >= 0) {
      wdev[k].id = nodes[i].id;
      wifiDevSetIp(i, clientIp(client));
    }
    sendDevStatus(client, wdev[k].id);
    return;
  }
  if (k < 0 || !wdev[k].id) return;
  int i = findById(wdev[k].id);
  if (i < 0) { wdev[k].id = 0; sendDevStatus(client, 0); return; }  // rimosso nel frattempo
  if (!strcmp(cmd, "dev_riavvio")) {          // {"perche":"aggiornamento"}: sta per riavviarsi
    nodeRiavvio(i, d["perche"] | "");
    return;
  }
  if (!strcmp(cmd, "dev_diag")) {             // rapporto di diagnosi (CMD_DIAG)
    const char* t = d["testo"] | "";
    diagRicevuto(i, t, strlen(t));
    return;
  }
  if (!strcmp(cmd, "dev_state") && d["ring"].is<int>()) {
    if (d["ring"].as<int>()) wifiDevRing(i);
  } else if (!strcmp(cmd, "dev_state") && d["meas"].is<JsonArrayConst>()) {
    SensorsState s = {};
    for (JsonObjectConst m : d["meas"].as<JsonArrayConst>()) {
      if (s.count >= MAX_MEASURES) break;
      s.m[s.count].kind = m["k"] | 0;
      s.m[s.count].chip = m["c"] | 0;
      s.m[s.count].value = m["v"] | 0;
      s.count++;
    }
    s.batt_mV = d["batt"] | 0;
    wifiDevSensors(i, s);
  } else if (!strcmp(cmd, "dev_state") && d["stampa"].is<JsonObjectConst>()) {   // stampante 3D
    JsonObjectConst j = d["stampa"];
    PrinterRt p = {};
    p.fase = printerFaseDa(j["fase"] | "");
    p.pct = j["pct"] | 0;
    p.manca = j["manca"] | -1;
    p.sec = j["sec"] | 0;
    p.u = j["u"] | (int)PR_NONE;
    p.uo = j["uo"] | (int)PR_NONE;
    p.p = j["p"] | (int)PR_NONE;
    p.po = j["po"] | (int)PR_NONE;
    p.vel = j["vel"] | -1;
    p.flu = j["flu"] | -1;
    p.ok = j["ok"] | false;
    p.usb = j["usb"] | false;
    strlcpy(p.file, j["file"] | "", sizeof(p.file));
    strlcpy(p.attesa, j["attesa"] | "", sizeof(p.attesa));
    strlcpy(p.errore, j["errore"] | "", sizeof(p.errore));
    strlcpy(p.prossimo, j["prossimo"] | "", sizeof(p.prossimo));
    p.inCoda = j["coda"] | 0;
    wifiDevPrinter(i, p);
  } else if (!strcmp(cmd, "dev_state") && d["motion"].is<int>()) {
    wifiDevMotion(i, d["motion"].as<int>());
  } else if (!strcmp(cmd, "dev_state")) {
    RelayState s = {(uint8_t)(d["channels"] | 1), (uint8_t)(d["mask"] | 0), (uint8_t)(d["powerOn"] | POWER_ON_LAST)};
    wifiDevState(i, s);
  } else if (!strcmp(cmd, "dev_result")) {
    wifiDevResult(i, d["tag"] | 0, d["result"] | ACK_OK);
    if (findById(wdev[k].id) < 0) wdev[k].id = 0;   // era la risposta a CMD_UNPAIR: rimosso
  } else if (!strcmp(cmd, "dev_hb")) {
    JsonObjectConst sd = d["sd"];
    if (!sd.isNull()) {   // telecamera: stato della microSD
      NodeRt& r = rt[i];
      r.sdStato = (sd["ok"] | false) ? 1 : 2;
      r.sdMb = sd["totale"] | 0;
      r.sdUsataMb = sd["usata"] | 0;
      r.sdGiorni = sd["giorni"] | 0;
      r.sdDal = atol(sd["dal"] | "0");
      r.sdLogKb = sd["logKb"] | 0;
      strlcpy(r.sdTipo, sd["tipo"] | "", sizeof(r.sdTipo));
      strlcpy(r.sdErr, sd["errore"] | "", sizeof(r.sdErr));
    }
    wifiDevAlive(i, d["rssi"] | 0);
  }
}

bool wifiDevSendCmd(uint16_t id, uint16_t tag, const CmdPayload& c) {
  for (auto& w : wdev) {
    if (!w.client || w.id != id) continue;  // id impostato solo dopo l'accesso (PIN o chiave)
    JsonDocument d;
    d["evt"] = "dev_cmd";
    d["tag"] = tag;
    d["code"] = c.code;
    d["ch"] = c.channel;
    d["val"] = c.value;
    sendTo(w.client, d);
    // CMD_UNPAIR: l'id resta finché non arriva il dev_result, che toglie il nodo dal registro (azzerandolo qui
    // la risposta veniva scartata e il dispositivo restava registrato: serviva un secondo "Rimuovi")
    return true;
  }
  return false;
}

void wifiDevPaired(const uint8_t mac[6], uint16_t id) {
  for (auto& w : wdev) {
    if (!w.client || memcmp(w.mac, mac, 6)) continue;
    w.id = id;
    int i = findById(id);
    if (i >= 0) wifiDevSetIp(i, clientIp(w.client));
    sendDevStatus(w.client, id);
  }
}

// ---------------- Audio del citofono ----------------
static void audioAvvisa(int k) {
  JsonDocument d;
  d["evt"] = "dev_audio";
  bool asc = false;
  for (uint32_t a : wau[k].asc) asc |= a != 0;
  d["listen"] = asc;
  d["talk"] = wau[k].parla != 0;
  sendTo(wdev[k].client, d);
}

// Task di AsyncTCP: inoltra un frame binario (vedi in testa)
static void audioRelay(uint32_t from, const uint8_t* d, size_t len) {
  audioIn++;
  if (len < 3 || len > 2048) { audioScarti++; return; }
  uint16_t id = d[1] | d[2] << 8;
  for (int k = 0; k < MAX_WIFI_DEVS; k++) {
    if (!wdev[k].client || wdev[k].id != id) continue;
    if (d[0] == AUDIO_MIC && from == wdev[k].client) {
      for (uint32_t a : wau[k].asc) {
        AsyncWebSocketClient* c = a ? ws.client(a) : nullptr;
        if (!a) continue;
        if (c && c->queueLen() < AUDIO_CODA_MAX && c->binary(d, len)) audioOut++;
        else audioPersi++;
      }
    } else if (d[0] == AUDIO_VOCE && from && from == wau[k].parla) {
      AsyncWebSocketClient* c = ws.client(wdev[k].client);
      if (c && c->queueLen() < AUDIO_CODA_MAX && c->binary(d, len)) audioOut++;
      else audioPersi++;
    } else audioScarti++;
    return;
  }
  audioScarti++;
}

// Notifiche del telefono: il pannello abbinato (ponte) le manda, l'ESP rete le gira a tutti gli altri
static uint32_t notificaPonte = 0;
static int8_t telLiv = -1;      // collegamento del ponte col telefono: -1 nessun ponte, 0 spento, 1 in attesa, 2 collegato
static uint32_t telDa = 0;      // millis() dell'ultimo cambio
static void telJson(JsonObject o) {
  o["liv"] = telLiv;
  o["da"] = (millis() - telDa) / 1000;
  int k = notificaPonte ? wdevByClient(notificaPonte) : -1, j = k >= 0 ? findById(wdev[k].id) : -1;
  o["ponte"] = j >= 0 ? nodes[j].name : "";
}
static void telATutti() {
  JsonDocument e;
  e["evt"] = "telefono";
  telJson(e["tel"].to<JsonObject>());
  String s;
  serializeJson(e, s);
  for (uint32_t a : authed) if (a) inviaTesto(a, s);
}
static void telScollegato(uint32_t client) {   // il ponte è uscito dal WebSocket (spento, riavvio, WiFi perso)
  if (!client || client != notificaPonte) return;
  notificaPonte = 0;
  telLiv = -1;
  telDa = millis();
  telATutti();
}
static void notificaAgliAltri(uint32_t da, JsonDocument& e) {
  String s;
  serializeJson(e, s);
  for (uint32_t a : authed) if (a && a != da) inviaTesto(a, s);
}
// al più n byte senza spezzare un carattere UTF-8 (accenti, emoji)
static String taglia(const char* t, size_t n) {
  size_t l = strlen(t);
  if (l <= n) return t;
  while (n && ((uint8_t)t[n] & 0xC0) == 0x80) n--;
  return String(t).substring(0, n);
}
static void notificaCmd(uint32_t client, const char* cmd, JsonDocument& d) {
  JsonDocument e;
  if (!strcmp(cmd, "notifica_azione")) {
    e["evt"] = "notifica_azione";
    e["uid"] = d["uid"] | 0u;
    e["pos"] = d["pos"] | false;
    String s;
    serializeJson(e, s);
    if (notificaPonte && isAuthed(notificaPonte)) inviaTesto(notificaPonte, s);
    else for (uint32_t a : authed) if (a && a != client) inviaTesto(a, s);   // ponte non noto: lo esegue solo chi ha il telefono
    return;
  }
  if (!strcmp(cmd, "notifica_ponte")) {   // il ponte si fa riconoscere appena entra e quando cambia il telefono
    int liv = d["tel"] | -1;
    bool altro = notificaPonte && notificaPonte != client && isAuthed(notificaPonte);
    if (altro && telLiv == 2 && liv < 2) return;   // l'altro pannello ha il telefono collegato: resta lui il ponte
    if (liv != telLiv || client != notificaPonte) { telLiv = liv; telDa = millis(); }
    notificaPonte = client;
    telATutti();
    return;
  }
  notificaPonte = client;
  e["evt"] = cmd;
  e["uid"] = d["uid"] | 0u;
  if (!strcmp(cmd, "notifica")) {
    e["cat"] = d["cat"] | 0;
    e["pos"] = d["pos"] | false;
    e["neg"] = d["neg"] | false;
    e["app"] = taglia(d["app"] | "", 40);
    e["titolo"] = taglia(d["titolo"] | "", 80);
    e["testo"] = taglia(d["testo"] | "", 240);
  }
  notificaAgliAltri(client, e);
}

// qualcuno ha preso la chiamata del citofono i: gli altri chiudono la finestra (ring_end)
static void ringRisposto(uint32_t client, int i, const char* da) {
  if (i < 0 || i >= MAX_PEERS || !ringAt[i]) return;
  if (millis() - ringAt[i] > RING_ATTIVO_MS) { ringAt[i] = 0; return; }
  ringAt[i] = 0;
  String chi = da ? da : "";
  int k = wdevByClient(client);
  if (k >= 0) { int j = findById(wdev[k].id); if (j >= 0) chi = nodes[j].name; }
  if (chi.length() > 32) chi = chi.substring(0, 32);
  Serial.printf("[nodo %u %s] risposto da %s\n", nodes[i].id, nodes[i].name, chi.length() ? chi.c_str() : "?");
  JsonDocument d;
  d["evt"] = "ring_end";
  d["id"] = nodes[i].id;
  d["name"] = nodes[i].name;
  d["da"] = chi;
  String s;
  serializeJson(d, s);
  for (uint32_t a : authed) if (a && a != client) inviaTesto(a, s);
}

// {"cmd":"listen"|"talk","id","on"} dalla pagina
static void audioCmd(uint32_t client, JsonDocument& d, bool talk) {
  int i = nodeFromJson(client, d);
  if (i < 0) return;
  int k = -1;
  for (int m = 0; m < MAX_WIFI_DEVS; m++) if (wdev[m].client && wdev[m].id == nodes[i].id) k = m;
  bool on = d["on"] | false;
  if (on) ringRisposto(client, i, d["da"] | "");   // ascoltare o parlare = prendere la chiamata
  if (k < 0) { if (on) msgTo(client, true, "Citofono non collegato"); return; }
  if (talk) {
    if (on && wau[k].parla && wau[k].parla != client) { msgTo(client, true, "Sta già parlando qualcun altro"); return; }
    if (on) wau[k].parla = client;
    else if (wau[k].parla == client) wau[k].parla = 0;
  } else {
    int libero = -1, gia = -1;
    for (int a = 0; a < AUDIO_ASC_MAX; a++) {
      if (wau[k].asc[a] == client) gia = a;
      else if (!wau[k].asc[a] && libero < 0) libero = a;
    }
    if (on && gia < 0) {
      if (libero < 0) { msgTo(client, true, "Troppe persone in ascolto"); return; }
      wau[k].asc[libero] = client;
    } else if (!on && gia >= 0) wau[k].asc[gia] = 0;
  }
  audioAvvisa(k);
}

// client scollegato: non ascolta e non parla più
static void audioScollegato(uint32_t client) {
  for (int k = 0; k < MAX_WIFI_DEVS; k++) {
    bool cambiato = false;
    for (uint32_t& a : wau[k].asc) if (a == client) { a = 0; cambiato = true; }
    if (wau[k].parla == client) { wau[k].parla = 0; cambiato = true; }
    if (cambiato && wdev[k].client) audioAvvisa(k);
  }
}

static void wdevDisconnected(uint32_t client) {
  int k = wdevByClient(client);
  if (k < 0) return;
  memset(&wau[k], 0, sizeof(wau[k]));
  int i = findById(wdev[k].id);
  if (i >= 0 && nodeOnWifi(i)) wifiDevGone(i);
  memset(&wdev[k], 0, sizeof(wdev[k]));
}

static void handleCmd(uint32_t client, const char* text) {
  JsonDocument d;
  if (deserializeJson(d, text)) return;
  const char* cmd = d["cmd"] | "";

  if (!strcmp(cmd, "auth")) { handleAuth(client, d); return; }
  if (!strncmp(cmd, "dev_", 4)) { handleDevCmd(client, cmd, d); return; }  // dispositivi: anche senza PIN (chiave)
  if (!isAuthed(client)) {
    JsonDocument r;
    r["evt"] = "auth";
    r["ok"] = false;
    sendTo(client, r);
    return;
  }

  if (!strcmp(cmd, "info")) {
    sendInfo(client);
  } else if (!strcmp(cmd, "set")) {
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeSet(i, d["ch"] | 0, d["on"] | false);
  } else if (!strcmp(cmd, "toggle")) {
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeToggle(i, d["ch"] | 0);
  } else if (!strcmp(cmd, "get")) {
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeGet(i);
  } else if (!strcmp(cmd, "move")) {          // motore: {"id", "pct"}
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeMove(i, constrain(d["pct"] | 0, 0, 100));
  } else if (!strcmp(cmd, "stop")) {
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeStop(i);
  } else if (!strcmp(cmd, "jog")) {           // {"id", "steps"} (anche negativi)
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeJog(i, d["steps"] | 0);
  } else if (!strcmp(cmd, "calib")) {         // {"id", "what": "zero"|"max"|"speed"|"reset"|"ends"|"auto"|"reverse", "value"}
    int i = nodeFromJson(client, d);
    const char* w = d["what"] | "";
    int what = !strcmp(w, "zero") ? CAL_ZERO : !strcmp(w, "max") ? CAL_MAX : !strcmp(w, "speed") ? CAL_SPEED
             : !strcmp(w, "reset") ? CAL_RESET : !strcmp(w, "ends") ? CAL_ENDS : !strcmp(w, "auto") ? CAL_AUTO
             : !strcmp(w, "reverse") ? CAL_REVERSE : -1;
    if (i >= 0 && what >= 0) nodeCalib(i, what, d["value"] | 0);
  } else if (!strcmp(cmd, "stampante")) {     // stampante 3D: {"id", "vel"? (%), "pausa"? (true = pausa, false = riprendi), "avanti"? (piatto libero)}
    int i = nodeFromJson(client, d);
    if (i < 0) return;
    if (d["vel"].is<int>()) nodePrinterSpeed(i, d["vel"].as<int>());
    if (d["pausa"].is<bool>()) nodePrinterPause(i, d["pausa"].as<bool>());
    if (d["avanti"] | false) nodePrinterAvanti(i);
  } else if (!strcmp(cmd, "thermo")) {        // termostato: {"id", "mode"?, "set"?, "hyst"?, "cool"?, "src"?, "kind"?}
    int i = nodeFromJson(client, d);
    if (i < 0) return;
    const char* m = d["mode"] | "";
    int mode = !strcmp(m, "off") ? TM_OFF : !strcmp(m, "auto") ? TM_AUTO : !strcmp(m, "on") ? TM_ON : -1;
    if (mode >= 0) nodeThermoMode(i, mode);
    if (d["set"].is<float>()) nodeSetpoint(i, d["set"].as<float>());
    if (d["hyst"].is<float>()) nodeHyst(i, d["hyst"].as<float>());
    if (d["cool"].is<bool>()) nodeThermoCool(i, d["cool"].as<bool>());
    if (d["src"].is<int>()) nodeThermoSource(i, d["src"].as<int>(), !strcmp(d["kind"] | "", "temp2") ? M_TEMP2 : M_TEMP);
  } else if (!strcmp(cmd, "blackout")) {
    int i = nodeFromJson(client, d);
    const char* m = d["mode"] | "";
    int v = !strcmp(m, "off") ? POWER_ON_OFF : !strcmp(m, "on") ? POWER_ON_ON : !strcmp(m, "ultimo") ? POWER_ON_LAST : -1;
    if (i >= 0 && v >= 0) nodePowerOn(i, v);
  } else if (!strcmp(cmd, "edit")) {
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeEdit(i, d["name"] | (const char*)nullptr, d["room"] | (const char*)nullptr);
  } else if (!strcmp(cmd, "remove")) {
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeRemove(i);
  } else if (!strcmp(cmd, "pair")) {
    pairOpen();
  } else if (!strcmp(cmd, "pair_stop")) {
    pairClose();
  } else if (!strcmp(cmd, "accept")) {
    pairAccept(d["n"] | -1, d["name"] | "", d["room"] | "");
  } else if (!strcmp(cmd, "wifi_scan")) {
    if (!scanPending) {
      WiFi.scanNetworks(true);
      scanPending = true;
    }
    scanClient = client;
  } else if (!strcmp(cmd, "wifi")) {
    const char* s = d["ssid"] | "";
    if (!*s) { msgTo(client, true, "Scegli una rete"); return; }
    wprefs.putString("ssid", s);
    wprefs.putString("pass", d["pass"] | "");
    char t[96];
    snprintf(t, sizeof(t), "Salvato. Mi riavvio e mi collego a \"%s\": poi apri http://%s.local", s, HOSTNAME);
    msgTo(client, false, t);
    Serial.println(t);
    storicoMotivoRiavvio("WiFi cambiato");
    restartAt = millis() + 2000;
  } else if (!strcmp(cmd, "pin")) {
    const char* o = d["old"] | "";
    if (pin != o) { msgTo(client, true, "PIN attuale errato"); return; }
    if (!webSetPin(d["new"] | "")) msgTo(client, true, "Il nuovo PIN deve avere da 4 a 8 cifre");
  } else if (!strcmp(cmd, "regola_prova")) {   // regole.h: le azioni della regola subito
    if (!regolaProva(d["id"] | 0)) msgTo(client, true, "Regola non trovata: salvala prima");
  } else if (!strcmp(cmd, "aggiorna_controlla")) {   // aggiorna.h: chiede subito l'ultima release a GitHub
    aggiornaControlla(d["url"] | (const char*)nullptr);   // "url": release di prova (aggiorna.cpp)
  } else if (!strcmp(cmd, "aggiorna_tutto")) {
    String e;
    if (!aggiornaTutto(e)) msgTo(client, true, e.c_str());
  } else if (!strcmp(cmd, "aggiorna_ferma")) {
    aggiornaFerma();
  } else if (!strcmp(cmd, "guida_fatta")) {   // procedura del primo avvio finita o saltata: non si ripropone
    wprefs.putBool("guida", true);
  } else if (!strcmp(cmd, "alexa")) {
    alexaSetEnabled(d["on"] | false);
  } else if (!strcmp(cmd, "alexa_link")) {
    alexaLink();
  } else if (!strcmp(cmd, "alexa_link_stop")) {
    alexaLinkStop();
  } else if (!strcmp(cmd, "alexa_forget")) {
    alexaForget(d["ip"] | "");
  } else if (!strcmp(cmd, "sd_ripristina")) {  // rimette i dispositivi dalla copia sulla microSD, poi riavvio
    String err;
    if (storicoRipristinaRegistro(err)) restartAt = millis() + 2000;
    else msgTo(client, true, ("Ripristino non riuscito: " + err).c_str());
  } else if (!strcmp(cmd, "storico_cancella")) {  // eventi dello storico, come nei browser
    String err;
    if (!storicoCancellaEventi(d["periodo"] | "", err)) msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "alexa_dev")) {
    int i = nodeFromJson(client, d);
    if (i >= 0) nodeSetAlexa(i, d["visible"] | true);
  } else if (!strcmp(cmd, "conferma_dev")) {  // {"id", "on"}: relè che chiede conferma su pagina e pannelli
    int i = nodeFromJson(client, d);
    if (i >= 0 && nodes[i].type == NODE_RELAY) nodeSetConferma(i, d["on"] | false);
  } else if (!strcmp(cmd, "mqtt_dev")) {      // {"id", "visible"}: dispositivo pubblicato o no su MQTT
    int i = nodeFromJson(client, d);
    if (i >= 0 && !nodeFromHa(i)) nodeSetMqtt(i, d["visible"] | true);
  } else if (!strcmp(cmd, "route")) {         // {"id", "via"}: strada del nodo (0 = automatica, -1 = diretta, id)
    int i = nodeFromJson(client, d);
    int via = d["via"] | 0;
    if (i >= 0) nodeSetRoute(i, via < 0 ? VIA_DIRECT : (uint16_t)via);
  } else if (!strcmp(cmd, "repeater")) {      // {"id", "on"}: il nodo fa da ripetitore
    int i = nodeFromJson(client, d);
    if (i >= 0 && !nodeSetRepeater(i, d["on"] | true)) msgTo(client, true, "Questo dispositivo non può fare da ripetitore");
  } else if (!strcmp(cmd, "auto_pausa")) {    // {"on"}: tutte le automazioni in pausa / riprese
    autoPausa(d["on"] | true);
  } else if (!strcmp(cmd, "casa")) {
    float la = d["lat"] | NAN, lo = d["lon"] | NAN;
    if (casaSetPosizione(d["label"] | "", la, lo)) msgTo(client, false, "Posizione salvata");
    else msgTo(client, true, "Coordinate non valide");
  } else if (!strcmp(cmd, "fan")) {
    if (fanSet(d["mode"] | "auto", d["onC"] | NAN, d["offC"] | NAN)) msgTo(client, false, "Ventola: impostazioni salvate");
    else msgTo(client, true, "Soglie non valide: spegni almeno 3 °C sotto accendi, tra 30 e 85 °C");
  } else if (!strcmp(cmd, "sd_dimentica")) {   // "non uso più la microSD": spegne l'avviso (storico.h)
    storicoDimentica();
  } else if (!strcmp(cmd, "alim")) {         // {"on","batt"}: controllo della corrente (alimentazione.h)
    if (alimSet(d["on"] | false, d["batt"] | false, d["sonno"] | true, d["soglia"] | NAN))
      msgTo(client, false, "Alimentazione: impostazioni salvate");
    else msgTo(client, true, "Soglia della batteria non valida: tra 3,0 e 3,6 V");
  } else if (!strcmp(cmd, "mqtt")) {
    const char* err = "";
    if (mqttSet(d["on"] | false, d["host"] | "", d["port"] | 1883, d["user"] | "",
                d["pass"].is<const char*>() ? d["pass"].as<const char*>() : nullptr, d["prefix"] | "enh", d["disc"] | true, &err))
      msgTo(client, false, "MQTT: impostazioni salvate");
    else msgTo(client, true, err);
  } else if (!strcmp(cmd, "telegram")) {     // {"on","token" (assente = resta),"notif"}
    const char* err = "";
    if (telegramSet(d["on"] | false, d["token"].is<const char*>() ? d["token"].as<const char*>() : nullptr,
                    d["notif"] | (int)TN_PREDEFINITE, &err))
      msgTo(client, false, "Telegram: impostazioni salvate");
    else msgTo(client, true, err);
  } else if (!strcmp(cmd, "telegram_link")) {
    telegramLink();
  } else if (!strcmp(cmd, "telegram_link_stop")) {
    telegramLinkStop();
  } else if (!strcmp(cmd, "telegram_forget")) {   // {"chat"}
    if (telegramForget(d["chat"] | (int64_t)0)) msgTo(client, false, "Telegram: chat tolta");
  } else if (!strcmp(cmd, "telegram_test")) {
    telegramTest();
    msgTo(client, false, "Telegram: messaggio di prova in coda");
  } else if (!strcmp(cmd, "extcam")) {
    const char* err = "";
    if (camextSet(d["id"] | 0, d["name"] | "", d["room"] | "", d["foto"] | "", d["live"] | "", &err)) msgTo(client, false, "Telecamera salvata");
    else msgTo(client, true, err);
  } else if (!strcmp(cmd, "listen") || !strcmp(cmd, "talk")) {   // audio del citofono {"id","on"}
    audioCmd(client, d, cmd[0] == 't');
  } else if (!strncmp(cmd, "notifica", 8)) {   // notifica, notifica_via, notifica_azione, notifica_ponte
    notificaCmd(client, cmd, d);
  } else if (!strcmp(cmd, "ring_ack")) {      // chiamata presa {"id","da"}
    ringRisposto(client, nodeFromJson(client, d), d["da"] | "");
  } else if (!strcmp(cmd, "ring")) {          // prova del citofono {"id"}
    int i = nodeFromJson(client, d);
    if (i >= 0) wifiDevRing(i);
  } else if (!strcmp(cmd, "ha")) {            // {"on","host","port","token" (assente = resta)}
    const char* err = nullptr;
    if (haSet(d["on"] | false, d["host"] | "", d["port"] | 8123,
              d["token"].is<const char*>() ? d["token"].as<const char*>() : nullptr, &err))
      msgTo(client, false, "Home Assistant: impostazioni salvate");
    else msgTo(client, true, err);
  } else if (!strcmp(cmd, "diag")) {          // {"id","cerca"?}: quello che sa l'ESP rete subito, poi il rapporto del
    int i = findById(d["id"] | 0);             // dispositivo; cerca = prima cerca di nuovo i sensori
    if (i < 0) return;
    if (rt[i].online || nodeOnBattery(i)) diagChiedi(i, d["cerca"] | false);
    JsonDocument r;
    r["evt"] = "diag";
    diagJson(i, r["diag"].to<JsonObject>());
    sendTo(client, r);
  } else if (!strcmp(cmd, "energia")) {       // {"gen":id,"via":[id..]}
    energiaSet(d["gen"] | 0, d["via"]);
  } else if (!strcmp(cmd, "energia_costo")) { // {"on":true,"prezzo":0.25} (euro al kWh)
    energiaCosto(d.as<JsonObjectConst>());
  } else if (!strcmp(cmd, "pannello_bt")) {   // {"id", "on"}: accende o spegne il Bluetooth di un pannello (riparte)
    int id = d["id"] | 0;
    int k = -1;
    for (int m = 0; m < MAX_WIFI_DEVS; m++) if (wdev[m].client && wdev[m].id == id) k = m;
    if (k < 0) { msgTo(client, true, "Il pannello non è collegato"); return; }
    JsonDocument e;
    e["evt"] = "bt";
    e["on"] = d["on"] | false;
    String t;
    serializeJson(e, t);
    inviaTesto(wdev[k].client, t);
  } else if (!strcmp(cmd, "meteo_opzioni")) { // {"aria":true,"allerte":true,"regione":"Lombardia"}
    meteoOpzioni(d.as<JsonObjectConst>());
  } else if (!strcmp(cmd, "ordine")) {        // {"disp":[id..],"stanze":[nome..]} (anche uno solo)
    ordineSet(d["disp"], d["stanze"]);
  } else if (!strcmp(cmd, "gruppo")) {        // scheda unica di più dispositivi, a pezzi (gruppi.h)
    const char* err = "";
    bool finito = false;
    if (!gruppoSet(client, d, &finito, &err)) msgTo(client, true, err);
    else if (finito) msgTo(client, false, "Gruppo salvato");
  } else if (!strcmp(cmd, "gruppo_del")) {    // {"id"}
    if (gruppoDel(d["id"] | 0)) msgTo(client, false, "Gruppo sciolto");
  } else if (!strcmp(cmd, "ha_elenco")) {
    haElenco(client);
  } else if (!strcmp(cmd, "ha_aggiungi")) {   // {"entity","name","room","to"}
    String err;
    if (haAggiungi(d["entity"] | "", d["name"] | "", d["room"] | "", d["to"] | 0, err)) msgTo(client, false, "Aggiunto");
    else msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "ha_togli")) {      // {"entity"}
    String err;
    if (!haTogli(d["entity"] | "", err)) msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "tuya_aggiungi")) {   // {"id","key","name","room","ip","ver","sw","mis":[{"dp","k","e"}]}
    String err;
    if (tuyaAggiungi(d.as<JsonObjectConst>(), err)) msgTo(client, false, "Aggiunto");
    else msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "tuya_togli")) {      // {"id"}
    String err;
    if (tuyaTogli(d["id"] | "", err)) msgTo(client, false, "Tolto");
    else msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "tuya_qr")) {         // {"uc"}: accesso al cloud Tuya con il QR (tuyacloud.cpp)
    String err;
    if (!tuyaCloudAvvia(d["uc"] | "", err)) msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "tuya_qr_ferma")) {
    tuyaCloudFerma();
  } else if (!strcmp(cmd, "shelly_aggiungi")) {  // {"ip","name","room"}: l'esito arriva quando lo Shelly ha risposto
    shellyAggiungi(client, d.as<JsonObjectConst>());
  } else if (!strcmp(cmd, "shelly_togli")) {     // {"mac"}
    String err;
    if (shellyTogli(d["mac"] | "", err)) msgTo(client, false, "Tolto");
    else msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "shelly_cerca")) {
    shellyCerca();
  } else if (!strcmp(cmd, "extcam_del")) {
    if (camextDel(d["id"] | 0)) msgTo(client, false, "Telecamera tolta");
    else msgTo(client, true, "Telecamera non trovata");
  } else if (!strcmp(cmd, "calendario")) {       // una fonte {id (0 = nuova), nome, colore, url}
    String err;
    if (calSalva(d.as<JsonObjectConst>(), err)) { msgTo(client, false, "Calendario salvato"); uiCalendario(); }
    else msgTo(client, true, err.c_str());
  } else if (!strcmp(cmd, "calendario_del")) {
    calTogli(d["id"] | 0);
    msgTo(client, false, "Calendario tolto");
    uiCalendario();
  } else if (!strncmp(cmd, "liste_", 6)) {       // liste di Alexa (liste.h)
    String r;
    bool ok = listeComando(cmd, d.as<JsonObjectConst>(), r);
    if (!ok || r.length()) msgTo(client, !ok, r.c_str());
  } else if (!strcmp(cmd, "_lungo")) {          // messo in coda al posto di un comando oltre WS_MSG_MAX
    msgTo(client, true, "Comando troppo lungo");
  } else if (!strcmp(cmd, "calendario_aggiorna")) {
    calAggiorna();
  } else if (!strcmp(cmd, "ota_abort")) {
    otaAbort("annullato");
  } else {
    msgTo(client, true, "Comando sconosciuto");
  }
}

static void onWsEvent(AsyncWebSocket*, AsyncWebSocketClient* c, AwsEventType type, void* arg,
                      uint8_t* data, size_t len) {
  if (type == WS_EVT_DISCONNECT) {
    WsMsg m;
    m.client = c->id();
    m.len = WS_DISCONNECT;
    m.lungo = nullptr;
    xQueueSend(wsQueue, &m, 0);
  } else if (type == WS_EVT_DATA) {
    AwsFrameInfo* info = (AwsFrameInfo*)arg;
    if (!info->final || info->index != 0 || info->len != len) { if (info->opcode == WS_BINARY || info->message_opcode == WS_BINARY) audioScarti++; return; }
    if (info->opcode == WS_BINARY) { audioRelay(c->id(), data, len); return; }   // audio del citofono
    if (info->opcode != WS_TEXT) return;
    WsMsg m;
    m.client = c->id();
    m.lungo = nullptr;
    if (len >= WS_MSG_MAX && len <= WS_LUNGO_MAX) {
      m.lungo = (char*)heap_caps_malloc(len + 1, MALLOC_CAP_SPIRAM);
      if (m.lungo) {
        memcpy(m.lungo, data, len);
        m.lungo[len] = 0;
        m.len = len;
        m.text[0] = 0;
        if (xQueueSend(wsQueue, &m, 0) != pdTRUE) free(m.lungo);
        return;
      }
    }
    if (len >= WS_MSG_MAX) {  // prima si perdeva senza dirlo
      len = strlcpy(m.text, "{\"cmd\":\"_lungo\"}", sizeof(m.text));
      data = (uint8_t*)m.text;
    }
    m.len = len;
    memmove(m.text, data, len);
    m.text[len] = 0;
    xQueueSend(wsQueue, &m, 0);  // coda piena: il messaggio si perde
  }
}

// ============================================================
// Aggiornamento del firmware via HTTP
// ============================================================
// Le richieste arrivano nel task di AsyncTCP. Il firmware dell'ESP rete e la pagina si scrivono
// subito (Update); quello di radio e nodi si tiene in PSRAM e si passa al task di loop (otaStart).
struct ReqCtx { int code; char msg[160]; };   // in request->_tempObject (liberato dal server)

static struct {
  AsyncWebServerRequest* req;   // richiesta in corso (una alla volta)
  OtaTarget target;
  int nodeIdx;
  uint8_t* buf;                 // radio e nodi
  size_t total;
  volatile uint32_t lastData;   // scritto dal task del web server, letto anche da loop()
  FwIdScanner scan;
} up;

// Trasferimento fermo? Con il segno: lastData può essere appena più avanti di millis() letto prima
// (l'altro task lo aggiorna in mezzo), e senza segno la differenza diventerebbe enorme.
static bool upStalled() { return up.req && (int32_t)(millis() - up.lastData) > OTA_STALL_MS; }

// passaggio al task di loop
static volatile bool startPending = false;
static String fsKeep;  // script delle automazioni durante l'aggiornamento della pagina
// file dei calendari caricati, tenuti in PSRAM durante l'aggiornamento della pagina
struct FsFile { char path[20]; uint8_t* dati; size_t len; };
static FsFile fsFiles[CAL_MAX_FONTI + 1];   // calendari caricati come file + regole
static int fsNFiles = 0;
static void fsTieni(const char* p) {
  if (fsNFiles >= CAL_MAX_FONTI + 1) return;
  File f = LittleFS.open(p, "r");
  if (!f) return;
  FsFile& k = fsFiles[fsNFiles];
  k.len = f.size();
  k.dati = (uint8_t*)ps_malloc(k.len ? k.len : 1);
  if (k.dati && f.read(k.dati, k.len) == k.len) { strlcpy(k.path, p, sizeof(k.path)); fsNFiles++; }
  else free(k.dati);
  f.close();
}
static void fsLibera() {
  for (int i = 0; i < fsNFiles; i++) free(fsFiles[i].dati);
  fsNFiles = 0;
}
static OtaTarget startTarget;
static int startIdx;
static uint8_t* startBuf;
static size_t startSize;

static bool httpAuth(AsyncWebServerRequest* req) {
  if (lockUntil && !passed(lockUntil)) return false;
  const AsyncWebHeader* h = req->getHeader("X-Token");
  if (h && validToken(h->value().c_str())) return true;
  h = req->getHeader("X-Pin");
  if (!h) return false;
  if (pin == h->value()) { loginFails = 0; return true; }
  if (++loginFails >= LOGIN_MAX_FAIL) { loginFails = 0; lockUntil = millis() + LOGIN_LOCK_MS; }
  return false;
}

// Etichetta da stampare (lib/protocol/etichetta.h, la stessa delle telecamere): QR della rete di configurazione e
// dell'indirizzo. I dati vengono da /etichetta.json (non /api/stato: /api/... è di Alexa) con il token della pagina,
// che l'etichetta legge dal browser; dalla rete di configurazione bastano senza token (ci si è già entrati).
static void onEtichetta(AsyncWebServerRequest* req) {
  String h = PAGINA_ETICHETTA;
  h.replace("fetch(\"/api/stato\"", "fetch(\"/etichetta.json\"");
  h.replace("localStorage.getItem(\"camk\")", "localStorage.getItem(\"token\")");
  AsyncWebServerResponse* r = req->beginResponse(200, "text/html; charset=utf-8", h);
  r->addHeader("Cache-Control", "no-cache");
  req->send(r);
}

static void onEtichettaJson(AsyncWebServerRequest* req) {
  IPAddress da = req->client()->remoteIP();
  bool dallAp = (WiFi.getMode() & WIFI_AP) && da[0] == 192 && da[1] == 168 && da[2] == 4;
  bool ok = dallAp || httpAuth(req) || (req->hasParam("k") && validToken(req->getParam("k")->value().c_str()));
  if (!ok) { req->send(401, "application/json", "{\"ok\":false}"); return; }
  JsonDocument d;
  d["indirizzo"] = HOSTNAME ".local";
  d["apSsid"] = AP_SSID;
  d["apPass"] = apPassword("web");
  String s;
  serializeJson(d, s);
  req->send(200, "application/json", s);
}

static ReqCtx* ctxOf(AsyncWebServerRequest* req) {
  if (!req->_tempObject) req->_tempObject = calloc(1, sizeof(ReqCtx));
  return (ReqCtx*)req->_tempObject;
}

static void reqFail(AsyncWebServerRequest* req, int code, const char* msg) {
  ReqCtx* c = ctxOf(req);
  if (!c) return;
  c->code = code;
  strlcpy(c->msg, msg, sizeof(c->msg));
}

// Chiude il trasferimento in corso. msg != nullptr = fallito (stato e pagina avvisati)
static void upClose(const char* msg) {
  if (up.target == OTA_RETE || up.target == OTA_FS) {
    if (msg && Update.isRunning()) Update.abort();
    if (msg && up.target == OTA_FS) LittleFS.begin(false);  // pagina di prima (se la scrittura non l'ha toccata)
  }
  if (up.buf) { free(up.buf); up.buf = nullptr; }
  if (msg) otaRecvFail(msg);
  up.req = nullptr;
}

static void otaBegin(AsyncWebServerRequest* req, size_t total, const uint8_t* first, size_t len) {
  if (!httpAuth(req)) { reqFail(req, 401, "PIN o accesso non valido"); return; }
  if (upStalled()) upClose("trasferimento interrotto");
  if (up.req || otaBusy() || startPending) { reqFail(req, 409, "C'è già un aggiornamento in corso"); return; }
  if (!total) { reqFail(req, 411, "Manca la lunghezza del file"); return; }

  String dev = req->hasParam("dev") ? req->getParam("dev")->value() : "";
  OtaTarget t = OTA_NONE;
  int idx = -1;
  if (dev == "rete") t = OTA_RETE;
  else if (dev == "fs") t = OTA_FS;
  else if (dev == "radio") t = OTA_RADIO;
  else if (dev.toInt() > 0) {
    idx = findById(dev.toInt());
    if (idx < 0) { reqFail(req, 404, "Dispositivo sconosciuto"); return; }
    t = OTA_NODE;
  }
  if (t == OTA_NONE) { reqFail(req, 400, "Indica il dispositivo: dev=rete, fs, radio o l'id del nodo"); return; }

  if (t == OTA_RETE || t == OTA_FS) {
    if (t == OTA_RETE) {
      uint16_t chip = len >= 14 ? first[12] | (first[13] << 8) : 0xFFFF;
      if (len < 14 || first[0] != 0xE9 || chip != CONFIG_IDF_FIRMWARE_CHIP_ID) {
        reqFail(req, 400, "Il file non è un firmware per l'ESP rete (ESP32-S3)");
        return;
      }
    } else {
      // lo script delle automazioni sta nella stessa partizione: si tiene da parte e si rimette dopo
      fsKeep = LittleFS.exists(SCRIPT_PATH) ? scriptSource() : String();
      fsLibera();
      fsTieni(REGOLE_PATH);
      calFileDaTenere(fsTieni);
      LittleFS.end();  // si riscrive la sua partizione; dopo si riavvia
    }
    if (!Update.begin(total, t == OTA_RETE ? U_FLASH : U_SPIFFS)) {
      char m[120];
      snprintf(m, sizeof(m), "Aggiornamento rifiutato: %s", Update.errorString());
      reqFail(req, 413, m);
      if (t == OTA_FS) LittleFS.begin(true);
      return;
    }
  } else {
    if (total > OTA_MAX_IMAGE) { reqFail(req, 413, "File troppo grande"); return; }
    up.buf = (uint8_t*)ps_malloc(total);
    if (!up.buf) { reqFail(req, 507, "Memoria insufficiente"); return; }
  }
  up.lastData = millis();  // prima di up.req: loop() non deve vedere un trasferimento nuovo con l'ora vecchia
  up.req = req;
  up.target = t;
  up.nodeIdx = idx;
  up.total = total;
  up.scan.reset();
  otaRecvBegin(t, idx, total);
}

static void onOtaBody(AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
  if (index == 0) otaBegin(req, total, data, len);
  if (up.req != req) return;  // rifiutata (risposta in onOtaRequest) o di un trasferimento chiuso
  up.lastData = millis();
  if (index + len > up.total) { reqFail(req, 400, "File più lungo del previsto"); upClose("file più lungo del previsto"); return; }

  if (up.target == OTA_RETE || up.target == OTA_FS) {
    if (up.target == OTA_RETE) up.scan.feed(data, len);
    if (Update.write(data, len) != len) {
      char m[120];
      snprintf(m, sizeof(m), "Errore di scrittura: %s", Update.errorString());
      reqFail(req, 500, m);
      upClose(m);
      return;
    }
  } else {
    memcpy(up.buf + index, data, len);
  }
  otaRecvProgress(index + len);
  if (index + len < up.total) return;

  // ---- file completo ----
  char err[160];
  if (up.target == OTA_RETE || up.target == OTA_FS) {
    if (up.target == OTA_RETE && !otaCheckId(up.scan, OTA_RETE, -1, err, sizeof(err))) {
      reqFail(req, 400, err);
      upClose(err);
      return;
    }
    if (!Update.end(true)) {
      snprintf(err, sizeof(err), "Verifica fallita: %s", Update.errorString());
      reqFail(req, 500, err);
      upClose(err);
      return;
    }
    if (up.target == OTA_FS && (fsKeep.length() || fsNFiles) && LittleFS.begin(false)) {
      if (fsKeep.length()) {
        File f = LittleFS.open(SCRIPT_PATH, "w");
        if (f) { f.print(fsKeep); f.close(); }
      }
      for (int i = 0; i < fsNFiles; i++) {
        File f = LittleFS.open(fsFiles[i].path, "w");
        if (f) { f.write(fsFiles[i].dati, fsFiles[i].len); f.close(); }
      }
      LittleFS.end();
    }
    fsKeep = "";
    fsLibera();
    snprintf(err, sizeof(err), "%s aggiornata: riavvio tra 2 secondi",
             up.target == OTA_RETE ? "ESP rete" : "Pagina web");
    reqFail(req, 200, err);
    otaSelfDone(err);
    storicoMotivoRiavvio(up.target == OTA_RETE ? "aggiornamento del firmware" : "aggiornamento della pagina");
    restartAt = millis() + 2000;
    up.req = nullptr;
    return;
  }
  up.scan.feed(up.buf, up.total);
  if (!otaCheckId(up.scan, up.target, up.nodeIdx, err, sizeof(err))) {
    reqFail(req, 400, err);
    upClose(err);
    return;
  }
  startTarget = up.target;
  startIdx = up.nodeIdx;
  startBuf = up.buf;
  startSize = up.total;
  up.buf = nullptr;
  up.req = nullptr;
  startPending = true;
  reqFail(req, 200, "File ricevuto: invio in corso");
}

static void onOtaRequest(AsyncWebServerRequest* req) {
  ReqCtx* c = (ReqCtx*)req->_tempObject;
  if (up.req == req) upClose("trasferimento incompleto");  // corpo più corto del dichiarato
  JsonDocument d;
  int code = c && c->code ? c->code : 400;
  d["ok"] = code == 200;
  d["msg"] = c && c->code ? c->msg : "Nessun file ricevuto";
  String s;
  serializeJson(d, s);
  req->send(code, "application/json", s);
}

// ============================================================
// Automazioni della pagina
// ============================================================
struct AutoBody { int code; size_t len; char text[]; };  // in request->_tempObject (liberato dal server)

static void onAutoGet(AsyncWebServerRequest* req) {
  if (!httpAuth(req)) { req->send(401, "text/plain", "PIN o accesso non valido"); return; }
  AsyncWebServerResponse* r = req->beginResponse(200, "text/plain; charset=utf-8", scriptSource());
  r->addHeader("Cache-Control", "no-store");
  req->send(r);
}

static void onAutoBody(AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    if (!httpAuth(req)) return;  // _tempObject vuoto: risposta 401
    if (total > SCRIPT_MAX) return;
    AutoBody* b = (AutoBody*)ps_malloc(sizeof(AutoBody) + total + 1);   // fuori dalla RAM interna
    if (!b) return;
    b->code = 200;
    b->len = total;
    b->text[total] = 0;
    req->_tempObject = b;
  }
  AutoBody* b = (AutoBody*)req->_tempObject;
  if (b && index + len <= b->len) memcpy(b->text + index, data, len);
}

static void onAutoPost(AsyncWebServerRequest* req) {
  AutoBody* b = (AutoBody*)req->_tempObject;
  JsonDocument d;
  if (!b) {
    d["ok"] = false;
    d["errore"] = "accesso non valido o script troppo lungo";
  } else {
    bool salva = req->hasParam("azione") && req->getParam("azione")->value() == "salva";
    String errore;
    int riga = 0;
    bool ok = scriptRequest(salva, String(b->text), errore, riga);
    d["ok"] = ok;
    if (!ok) {
      d["errore"] = errore;
      d["riga"] = riga;
    }
  }
  scriptStatusJson(d["stato"].to<JsonObject>());
  String s;
  serializeJson(d, s);
  req->send(b ? 200 : 401, "application/json", s);
}

// Regole "Quando... allora..." (regole.h): GET = elenco, POST = elenco intero (application/json)
static void onRegoleGet(AsyncWebServerRequest* req) {
  if (!httpAuth(req)) { req->send(401, "text/plain", "PIN o accesso non valido"); return; }
  AsyncWebServerResponse* r = req->beginResponse(200, "application/json", regoleJson());
  r->addHeader("Cache-Control", "no-store");
  req->send(r);
}
static void onRegoleBody(AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    if (!httpAuth(req) || total > REGOLE_FILE_MAX) return;
    AutoBody* b = (AutoBody*)ps_malloc(sizeof(AutoBody) + total + 1);
    if (!b) return;
    b->code = 200;
    b->len = total;
    b->text[total] = 0;
    req->_tempObject = b;
  }
  AutoBody* b = (AutoBody*)req->_tempObject;
  if (b && index + len <= b->len) memcpy(b->text + index, data, len);
}
static void onRegolePost(AsyncWebServerRequest* req) {
  AutoBody* b = (AutoBody*)req->_tempObject;
  JsonDocument d;
  String e;
  if (!b) e = "accesso non valido o troppe regole";
  d["ok"] = b && regoleSalva(b->text, b->len, e);
  if (e.length()) d["errore"] = e;
  String s;
  serializeJson(d, s);
  req->send(b ? 200 : 401, "application/json", s);
}

// ============================================================
// Calendari: file .ics caricato dalla pagina (POST /calendario/file?id=<id>, corpo = file)
// ============================================================
static void onCalBody(AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    if (!httpAuth(req)) return;  // _tempObject vuoto: risposta 401
    if (total > CAL_MAX_FILE) { req->_tempObject = nullptr; return; }
    AutoBody* b = (AutoBody*)ps_malloc(sizeof(AutoBody) + total + 1);
    if (!b) return;
    b->code = 200;
    b->len = total;
    b->text[total] = 0;
    req->_tempObject = b;
  }
  AutoBody* b = (AutoBody*)req->_tempObject;
  if (b && index + len <= b->len) memcpy(b->text + index, data, len);
}

static void onCalPost(AsyncWebServerRequest* req) {
  AutoBody* b = (AutoBody*)req->_tempObject;
  JsonDocument d;
  String errore;
  int code = 200;
  if (!httpAuth(req)) { code = 401; errore = "PIN o accesso non valido"; }
  else if (!b) { code = 413; errore = "File troppo grande (al massimo 256 KB)"; }
  else {
    int id = req->hasParam("id") ? req->getParam("id")->value().toInt() : 0;
    if (id < 1 || id > 255 || !calSalvaFile(id, (const uint8_t*)b->text, b->len, errore)) {
      code = 400;
      if (!errore.length()) errore = "Calendario sconosciuto";
    }
  }
  d["ok"] = code == 200;
  if (errore.length()) d["errore"] = errore;
  String s;
  serializeJson(d, s);
  req->send(code, "application/json", s);
}

// Copia di sicurezza (copia.h): GET scarica il file, POST lo ripristina (poi riavvio)
#define COPIA_MAX (4 * 1024 * 1024)
static void onCopiaGet(AsyncWebServerRequest* req) {
  if (!httpAuth(req)) { req->send(401, "application/json", "{\"ok\":false,\"errore\":\"PIN o accesso non valido\"}"); return; }
  size_t len = 0;
  char* buf = copiaCrea(len);
  if (!buf) { req->send(507, "application/json", "{\"ok\":false,\"errore\":\"Memoria insufficiente\"}"); return; }
  AsyncWebServerResponse* r = req->beginResponse("application/json", len, [buf, len](uint8_t* out, size_t max, size_t index) -> size_t {
    size_t n = std::min(max, len - index);
    memcpy(out, buf + index, n);
    return n;
  });
  r->addHeader("Content-Disposition", "attachment; filename=\"esp-now-home-copia.json\"");
  r->addHeader("Cache-Control", "no-store");
  req->onDisconnect([buf]() { free(buf); });
  req->send(r);
}

static void onCopiaBody(AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    if (!httpAuth(req)) return;  // _tempObject vuoto: risposta 401
    if (total > COPIA_MAX) return;
    AutoBody* b = (AutoBody*)ps_malloc(sizeof(AutoBody) + total + 1);
    if (!b) return;
    b->code = 200;
    b->len = total;
    b->text[total] = 0;
    req->_tempObject = b;
  }
  AutoBody* b = (AutoBody*)req->_tempObject;
  if (b && index + len <= b->len) memcpy(b->text + index, data, len);
}

static void onCopiaPost(AsyncWebServerRequest* req) {
  AutoBody* b = (AutoBody*)req->_tempObject;
  JsonDocument d;
  String errore;
  int code = 200;
  if (!httpAuth(req)) { code = 401; errore = "PIN o accesso non valido"; }
  else if (!b) { code = 413; errore = "File troppo grande"; }
  else {
    char* copia = (char*)ps_malloc(b->len + 1);   // il corpo lo libera il server: la copia passa a copia.cpp
    if (!copia) { code = 507; errore = "Memoria insufficiente"; }
    else {
      memcpy(copia, b->text, b->len + 1);
      if (!copiaAccetta(copia, b->len, errore)) code = 400;
    }
  }
  d["ok"] = code == 200;
  if (errore.length()) d["errore"] = errore;
  String s;
  serializeJson(d, s);
  req->send(code, "application/json", s);
}

static void onOtaStatus(AsyncWebServerRequest* req) {
  JsonDocument d;
  otaStatusJson(d.to<JsonObject>());
  String s;
  serializeJson(d, s);
  req->send(200, "application/json", s);
}

// GET /ota/devices: dispositivi aggiornabili per la pagina e per tools/ota.py (tipo, alimentazione, stato; per le
// telecamere anche IP e chiave, così ota.py le aggiorna direttamente).
static void onOtaDevices(AsyncWebServerRequest* req) {
  if (!httpAuth(req)) { req->send(401, "application/json", "{\"ok\":false,\"msg\":\"PIN o accesso non valido\"}"); return; }
  JsonDocument d;
  d["ok"] = true;
  JsonArray arr = d["nodes"].to<JsonArray>();
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!nodes[i].id) continue;
    JsonObject o = arr.add<JsonObject>();
    o["id"] = nodes[i].id;
    o["name"] = nodes[i].name;
    o["room"] = nodes[i].room;
    o["type"] = nodeTypeName(nodes[i].type);
    o["typeId"] = nodes[i].type;
    o["battery"] = nodeOnBattery(i);
    o["esp8266"] = (bool)(nodes[i].caps & CAP_ESP8266);
    o["wifi"] = nodeOnWifi(i);
    o["status"] = nodeStatus(i);
    if (nodes[i].type == NODE_CAMERA) {  // per tools/ota.py: indirizzo e chiave della telecamera
      if (rt[i].ip) o["ip"] = IPAddress(rt[i].ip).toString();
      o["camKey"] = keyHex(nodes[i].key);
    }
  }
  String s;
  serializeJson(d, s);
  req->send(200, "application/json", s);
}

// ============================================================
// Storico (microSD)
// ============================================================
// I file si leggono dal task del web server mentre il task dello storico scrive: FATFS ha i suoi lock.
static void onStoricoFile(AsyncWebServerRequest* req) {
  if (!httpAuth(req)) { req->send(401, "text/plain", "PIN o accesso non valido"); return; }
  String p = req->hasParam("p") ? req->getParam("p")->value() : "";
  bool ok = p.length() && p.length() < 64 && p.indexOf("..") < 0 && p[0] != '/';
  for (size_t k = 0; ok && k < p.length(); k++) ok = isalnum((uint8_t)p[k]) || strchr("-_./", p[k]);
  if (!ok) { req->send(400, "text/plain", "Percorso non valido"); return; }
  if (p.indexOf("config") >= 0) { req->send(403, "text/plain", "Non disponibile"); return; }
  if (!storicoSdPronta()) { req->send(503, "text/plain", "microSD non disponibile"); return; }
  String path = "/storico/" + p;
  if (!SD.exists(path)) { req->send(404, "text/plain", "Non trovato"); return; }
  AsyncWebServerResponse* r = req->beginResponse(SD, path, "text/csv; charset=utf-8");
  r->addHeader("Cache-Control", "no-store");
  req->send(r);
}

// ============================================================
// HTTP
// ============================================================
static void onNotFound(AsyncWebServerRequest* req) {
  // portale: chi è collegato alla rete di configurazione finisce sulla pagina
  if (apOn && req->client()->localIP() == WiFi.softAPIP() &&
      req->host() != WiFi.softAPIP().toString()) {
    req->redirect("http://" + WiFi.softAPIP().toString() + "/");
    return;
  }
  if (req->url() == "/" && !LittleFS.exists("/index.html")) {
    req->send(200, "text/html; charset=utf-8",
              "<h1>ESP-NOW Home</h1><p>La pagina non è ancora caricata: "
              "<code>pio run -e rete -t uploadfs</code></p>");
    return;
  }
  req->send(404, "text/plain", "Non trovato");
}

// ============================================================
void webBegin() {
  wsQueue = xQueueCreate(WS_QUEUE_LEN, sizeof(WsMsg));

  wprefs.begin("web", false);
  ssid = wprefs.getString("ssid", "");
  pass = wprefs.getString("pass", "");
  pin = wprefs.getString("pin", DEFAULT_PIN);
  memset(tokens, 0, sizeof(tokens));
  // un elenco salvato più corto (erano 8 fino al 2026-12-02) si tiene com'è
  if (wprefs.getBytesLength("tokens") <= sizeof(tokens)) wprefs.getBytes("tokens", tokens, sizeof(tokens));
  tokenNext = wprefs.getUChar("toknext", 0) % MAX_SESSIONS;

  WiFi.persistent(false);
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  Serial.printf("Rete di configurazione (quando serve): \"%s\", password \"%s\"\n", AP_SSID, apPassword("web").c_str());
  if (ssid.length()) {
    Serial.printf("Mi collego al WiFi \"%s\"...\n", ssid.c_str());
    WiFi.begin(ssid.c_str(), pass.c_str());
    staLostAt = millis();
  } else {
    Serial.println("Nessun WiFi salvato.");
    startAp();
  }

  if (!LittleFS.begin(true)) Serial.println("LittleFS non disponibile");
  if (MDNS.begin(HOSTNAME)) annuncioServizi("rete");

  ws.onEvent(onWsEvent);
  server.addHandler(&ws);
  alexaBegin(server);  // /description.xml e /api/... (prima della pagina)
  server.on("/enh.json", HTTP_GET, [](AsyncWebServerRequest* r) { r->send(200, "application/json", annuncioJson("rete", annuncioVersione(), false)); });
  server.on("/etichetta", HTTP_GET, onEtichetta);
  server.on("/copia", HTTP_GET, onCopiaGet);
  server.on("/copia", HTTP_POST, onCopiaPost, nullptr, onCopiaBody);
  server.on("/etichetta.json", HTTP_GET, onEtichettaJson);
  server.on("/auto", HTTP_GET, onAutoGet);
  server.on("/regole", HTTP_GET, onRegoleGet);
  server.on("/regole", HTTP_POST, onRegolePost, nullptr, onRegoleBody);
  server.on("/auto", HTTP_POST, onAutoPost, nullptr, onAutoBody);
  server.on("/storico/file", HTTP_GET, onStoricoFile);
  server.on("/calendario/file", HTTP_POST, onCalPost, nullptr, onCalBody);
  server.on("/ota/status", HTTP_GET, onOtaStatus);
  server.on("/ota/devices", HTTP_GET, onOtaDevices);
  server.on("/ota", HTTP_POST, onOtaRequest, nullptr, onOtaBody);
  server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html").setCacheControl("no-cache");
  server.onNotFound(onNotFound);
  server.begin();
}

void webPoll() {
  WsMsg m;
  while (xQueueReceive(wsQueue, &m, 0) == pdTRUE) {
    if (m.len == WS_DISCONNECT) { removeAuthed(m.client); audioScollegato(m.client); telScollegato(m.client); wdevDisconnected(m.client); }
    else handleCmd(m.client, m.lungo ? m.lungo : m.text);
    free(m.lungo);
  }
  serviceWifi();

  // battito per pagina e HMI: la pagina fa lampeggiare il pallino e si accorge di un collegamento morto
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= HEARTBEAT_UI_MS) {
    lastBeat = millis();
    if (anyAuthed()) {
      JsonDocument d;
      d["evt"] = "hb";
      d["up"] = millis() / 1000;
      if (uint16_t kb = memoriaBassaKb()) d["mem"] = kb;   // RAM interna poca da un minuto: avviso su pagina e pannelli
      broadcast(d);
    }
  }

  if (startPending) {
    startPending = false;
    aggiornaDimentica(startTarget == OTA_NODE ? nodes[startIdx].id : 0);   // firmware scelto a mano: versione non nota
    otaStart(startTarget, startIdx, startBuf, startSize);
  }
  if (upStalled()) upClose("trasferimento interrotto");

  static uint32_t lastCleanup = 0;
  if (millis() - lastCleanup > 1000) {
    lastCleanup = millis();
    ws.cleanupClients(MAX_WS_CLIENTS);
    // il conto alla rovescia dell'abbinamento si aggiorna ogni 5 s
    static uint32_t lastPairLeft = 0;
    uint32_t left = pairSecondsLeft();
    if (left && left / 5 != lastPairLeft / 5) uiPairChanged();
    lastPairLeft = left;
  }
}

// ============================================================
// Per la console
// ============================================================
void webPrintStatus() {
  if (!ssid.length()) Serial.println("WiFi: nessuna rete salvata");
  else if (staConnected)
    Serial.printf("WiFi: collegato a \"%s\" (RSSI %d), http://%s.local  IP %s\n", ssid.c_str(), WiFi.RSSI(),
                  HOSTNAME, WiFi.localIP().toString().c_str());
  else Serial.printf("WiFi: \"%s\" non collegato\n", ssid.c_str());
  if (apOn)
    Serial.printf("Rete di configurazione: \"%s\" password \"%s\" -> http://%s (%d collegati)\n", AP_SSID,
                  apPassword("web").c_str(), WiFi.softAPIP().toString().c_str(), WiFi.softAPgetStationNum());
  int n = 0;
  for (uint32_t a : authed) if (a) n++;
  Serial.printf("Pagine collegate: %d%s\n", n, pin == DEFAULT_PIN ? "  (PIN predefinito " DEFAULT_PIN ": cambialo!)" : "");
}

void webForgetWifi() {
  wprefs.remove("ssid");
  wprefs.remove("pass");
  Serial.println("WiFi dimenticato: riavvio con la rete di configurazione");
  storicoMotivoRiavvio("WiFi dimenticato");
  restartAt = millis() + 500;
}

bool webSetPin(const char* p) {
  size_t n = strlen(p);
  if (n < 4 || n > 8) return false;
  for (size_t k = 0; k < n; k++) if (p[k] < '0' || p[k] > '9') return false;
  pin = p;
  wprefs.putString("pin", pin);
  // tutte le sessioni vanno rifatte con il nuovo PIN
  memset(tokens, 0, sizeof(tokens));
  wprefs.putBytes("tokens", tokens, sizeof(tokens));
  JsonDocument d;
  d["evt"] = "auth";
  d["ok"] = false;
  d["err"] = "PIN cambiato: accedi con il nuovo PIN";
  broadcast(d);
  memset(authed, 0, sizeof(authed));
  return true;
}
