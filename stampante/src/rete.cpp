// WiFi (vedi rete.h).
#include "rete.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "annuncio.h"
#include "wifi_prova.h"
#include "wifi_vivo.h"
#include "diario.h"

#define ATTESA_AP_MS     60000UL    // senza WiFi di casa per tanto: rete di configurazione
#define RIPROVA_MS       120000UL   // ogni quanto si riprova la WiFi di casa
#define AP_DOPO_MS       120000UL   // dopo il collegamento la rete di configurazione resta tanto
#define WIFI_MORTO_MS    300000UL   // né WiFi di casa né rete di configurazione per tanto: WiFi spento e riacceso

static String ssid, pass, apSsid;
static DNSServer dns;
static bool apAcceso = false, mdnsAvviato = false, eraCollegata = false;
static unsigned long persaDa = 0, ultimoTentativo = 0, collegataDa = 0, ultimoAp = 0, ultimoSpegni = 0;
static uint32_t spegnimenti = 0;

static void accendiAp() {
  if (apAcceso || (ultimoAp && millis() - ultimoAp < 10000)) return;
  ultimoAp = millis();
  WiFi.mode(WIFI_AP_STA);
  // con una WiFi di casa salvata la sua password protegge anche questa (se è valida per un AP)
  bool ok = ssid.length() && pass.length() >= 8 ? WiFi.softAP(apSsid.c_str(), pass.c_str()) : WiFi.softAP(apSsid.c_str());
  diario(ok ? "rete di configurazione accesa" : "rete di configurazione: softAP non riuscito");
  if (!ok) return;   // non si è accesa: si riprova tra 10 s (prima si credeva accesa e non si riprovava più)
  dns.start(53, "*", WiFi.softAPIP());   // captive portal: ogni nome porta alla pagina
  apAcceso = true;
}

static void spegniAp();

// Gli eventi del WiFi nel diario (dal task degli eventi)
static void eventoDiario(arduino_event_id_t e, arduino_event_info_t info) {
  switch (e) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      diario("collegata a %.32s canale %u", (const char *)info.wifi_sta_connected.ssid, info.wifi_sta_connected.channel);
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      diario("scollegata: motivo %u, rssi %d", info.wifi_sta_disconnected.reason, info.wifi_sta_disconnected.rssi);
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP: diario("indirizzo %s", IPAddress(info.got_ip.ip_info.ip.addr).toString().c_str()); break;
    case ARDUINO_EVENT_WIFI_STA_LOST_IP: diario("indirizzo perso"); break;
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED: diario("qualcuno sulla rete di configurazione"); break;
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED: diario("uscito dalla rete di configurazione"); break;
    default: break;
  }
}

// Ogni 10 minuti una riga di stato; e ogni controllo del router andato a vuoto
static void statoDiario(bool coll) {
  static unsigned long ultimo = 0;
  static uint8_t mutiPrima = 0;
  if (wifiVivo.muti != mutiPrima) {
    if (wifiVivo.muti) diario("router non risponde al ping (%u di fila)", wifiVivo.muti);
    mutiPrima = wifiVivo.muti;
  }
  if (ultimo && millis() - ultimo < 600000UL) return;
  ultimo = millis();
  diario("stato %d%s rssi %d ip %s ap %d ping %s heap %u min %u", (int)WiFi.status(), coll ? "(ok)" : "", WiFi.RSSI(),
         WiFi.localIP().toString().c_str(), apAcceso, wifiVivo.risponde ? "si" : "mai", ESP.getFreeHeap() / 1024,
         ESP.getMinFreeHeap() / 1024);
}

// Il WiFi da capo (non tocca USB né microSD: va bene anche durante una stampa)
static void rifaiWifi() {
  bool ap = apAcceso;
  diario("router muto da %u controlli: WiFi rifatto (n. %lu)", WIFI_VIVO_MUTI, (unsigned long)wifiVivoRipristini());
  if (ap) spegniAp();
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  ultimoTentativo = millis();
  persaDa = millis();
  if (ssid.length()) WiFi.begin(ssid.c_str(), pass.c_str());
  if (ap) accendiAp();
}

static void spegniAp() {
  if (!apAcceso) return;
  diario("rete di configurazione spenta");
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apAcceso = false;
}

static void provaCasa() {
  ultimoTentativo = millis();
  if (!ssid.length()) return;
  diario("riprovo la WiFi di casa");
  WiFi.disconnect();
  WiFi.begin(ssid.c_str(), pass.c_str());
}

static void salva(const String &s, const String &pw) {
  ssid = s;
  pass = pw;
  Preferences p;
  p.begin("rete", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
}

void reteAvvia() {
  Preferences p;
  p.begin("rete", true);
  ssid = p.getString("ssid", "");
  pass = p.getString("pass", "");
  annuncioNomi(RETE_NOME_MDNS, p.getString("nome", ""));
  p.end();
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char nome[32];
  snprintf(nome, sizeof(nome), "Stampante-3D-%02X%02X", mac[4], mac[5]);
  apSsid = nome;

  WiFi.persistent(false);
  WiFi.onEvent(wifiProvaEvento, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.onEvent(eventoDiario);
  WiFi.setHostname(RETE_NOME_MDNS);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  // ora di casa per le date dei file e delle copie dei parametri (parte da sola quando c'è la WiFi)
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.inrim.it");
  persaDa = millis();
  if (ssid.length()) provaCasa();
  else accendiAp();
}

void retePoll() {
  unsigned long ora = millis();
  WifiProvaEsito esito = wifiProvaPoll();
  if (esito == WPE_RIUSCITA) {
    salva(wifiProvaSsid, wifiProvaPass);
  } else if (esito == WPE_FALLITA) {
    persaDa = ora;
    ultimoTentativo = ora;
    if (ssid.length()) WiFi.begin(ssid.c_str(), pass.c_str());
  }
  bool coll = WiFi.status() == WL_CONNECTED;
  if (apAcceso) dns.processNextRequest();

  if (coll && !eraCollegata) {
    collegataDa = ora;
    if (!mdnsAvviato && MDNS.begin(RETE_NOME_MDNS)) {
      annuncioServizi("stampante");
      mdnsAvviato = true;
    }
  }
  if (!coll && eraCollegata) persaDa = ora;
  eraCollegata = coll;
  statoDiario(coll);
  if (mdnsAvviato) annuncioPoll();
  if (wifiProvaStato == WP_CORSO) return;

  if (wifiVivoPoll(coll)) {   // collegata solo per la scheda: il router non la sente più (wifi_vivo.h)
    rifaiWifi();
    return;
  }
  if (coll) {
    if (apAcceso && ora - collegataDa > AP_DOPO_MS && WiFi.softAPgetStationNum() == 0) spegniAp();
    return;
  }
  if (!ssid.length()) return;   // non configurata: resta la rete di configurazione
  // Scollegata e la rete di configurazione non si accende: il WiFi della scheda è piantato (successo alla
  // stampante il 2026-12-28 a metà stampa, LED veloce e nessuna rete). Spento del tutto e riacceso.
  if (!apAcceso && ora - persaDa > WIFI_MORTO_MS && ora - ultimoSpegni > WIFI_MORTO_MS) {
    ultimoSpegni = ora;
    spegnimenti++;
    diario("WiFi piantato (stato %d): spento e riacceso (n. %lu)", (int)WiFi.status(), (unsigned long)spegnimenti);
    dns.stop();
    WiFi.mode(WIFI_OFF);
    delay(300);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    ultimoAp = 0;
    ultimoTentativo = ora;
    WiFi.begin(ssid.c_str(), pass.c_str());
    return;
  }
  if (!apAcceso && ora - persaDa > ATTESA_AP_MS) accendiAp();
  // con qualcuno collegato alla rete di configurazione non si cambia canale sotto i suoi piedi
  if (ora - ultimoTentativo > RIPROVA_MS && (!apAcceso || WiFi.softAPgetStationNum() == 0)) provaCasa();
}

bool reteCollegata() { return WiFi.status() == WL_CONNECTED; }
uint32_t reteRipristini() { return wifiVivoRipristini() + spegnimenti; }
bool reteConfigurazioneAccesa() { return apAcceso; }
String reteSsid() { return ssid; }
String reteApSsid() { return apSsid; }

void reteImposta(const String &s, const String &pw) {
  salva(s, pw);
  persaDa = millis();
  provaCasa();
}

// Stessa rete e password vuota = quella già salvata
bool reteCambia(const String &s, const String &pw) {
  return wifiProva(s.c_str(), !pw.length() && s == ssid ? pass.c_str() : pw.c_str());
}

void reteNome(const String &nome) {
  if (nome == annuncioScelto) return;
  Preferences p;
  p.begin("rete", false);
  p.putString("nome", nome);
  p.end();
  strlcpy(annuncioScelto, nome.c_str(), sizeof(annuncioScelto));
  annuncioRifai = true;
}
