// WiFi (vedi rete.h).
#include "rete.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>

#define ATTESA_AP_MS     60000UL    // senza WiFi di casa per tanto: rete di configurazione
#define RIPROVA_MS       120000UL   // ogni quanto si riprova la WiFi di casa
#define AP_DOPO_MS       120000UL   // dopo il collegamento la rete di configurazione resta tanto

static String ssid, pass, apSsid;
static DNSServer dns;
static bool apAcceso = false, mdnsAvviato = false, eraCollegata = false;
static unsigned long persaDa = 0, ultimoTentativo = 0, collegataDa = 0;

static void accendiAp() {
  if (apAcceso) return;
  WiFi.mode(WIFI_AP_STA);
  // con una WiFi di casa salvata la sua password protegge anche questa (se è valida per un AP)
  if (ssid.length() && pass.length() >= 8) WiFi.softAP(apSsid.c_str(), pass.c_str());
  else WiFi.softAP(apSsid.c_str());
  dns.start(53, "*", WiFi.softAPIP());   // captive portal: ogni nome porta alla pagina
  apAcceso = true;
}

static void spegniAp() {
  if (!apAcceso) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apAcceso = false;
}

static void provaCasa() {
  ultimoTentativo = millis();
  if (!ssid.length()) return;
  WiFi.disconnect();
  WiFi.begin(ssid.c_str(), pass.c_str());
}

void reteAvvia() {
  Preferences p;
  p.begin("rete", true);
  ssid = p.getString("ssid", "");
  pass = p.getString("pass", "");
  p.end();
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char nome[32];
  snprintf(nome, sizeof(nome), "Stampante-3D-%02X%02X", mac[4], mac[5]);
  apSsid = nome;

  WiFi.persistent(false);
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
  bool coll = WiFi.status() == WL_CONNECTED;
  if (apAcceso) dns.processNextRequest();

  if (coll && !eraCollegata) {
    collegataDa = ora;
    if (!mdnsAvviato && MDNS.begin(RETE_NOME_MDNS)) {
      MDNS.addService("http", "tcp", 80);
      mdnsAvviato = true;
    }
  }
  if (!coll && eraCollegata) persaDa = ora;
  eraCollegata = coll;

  if (coll) {
    if (apAcceso && ora - collegataDa > AP_DOPO_MS && WiFi.softAPgetStationNum() == 0) spegniAp();
    return;
  }
  if (!ssid.length()) return;   // non configurata: resta la rete di configurazione
  if (!apAcceso && ora - persaDa > ATTESA_AP_MS) accendiAp();
  // con qualcuno collegato alla rete di configurazione non si cambia canale sotto i suoi piedi
  if (ora - ultimoTentativo > RIPROVA_MS && (!apAcceso || WiFi.softAPgetStationNum() == 0)) provaCasa();
}

bool reteCollegata() { return WiFi.status() == WL_CONNECTED; }
bool reteConfigurazioneAccesa() { return apAcceso; }
String reteSsid() { return ssid; }
String reteApSsid() { return apSsid; }

void reteImposta(const String &s, const String &pw) {
  ssid = s;
  pass = pw;
  Preferences p;
  p.begin("rete", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
  persaDa = millis();
  provaCasa();
}
