// WiFi (vedi rete.h).
#include "rete.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "annuncio.h"
#include "wifi_prova.h"
#include "wifi_vivo.h"

#define ATTESA_AP_MS     60000UL    // senza WiFi di casa per tanto: rete di configurazione
#define RIPROVA_MS       120000UL   // ogni quanto si riprova la WiFi di casa
#define AP_DOPO_MS       120000UL   // dopo il collegamento la rete di configurazione resta tanto

static String ssid, pass, apSsid;
static DNSServer dns;
static bool apAcceso = false, mdnsAvviato = false, eraCollegata = false;
static unsigned long persaDa = 0, ultimoTentativo = 0, collegataDa = 0, ultimoAp = 0;

static void accendiAp() {
  if (apAcceso || (ultimoAp && millis() - ultimoAp < 10000)) return;
  ultimoAp = millis();
  WiFi.mode(WIFI_AP_STA);
  // con una WiFi di casa salvata la sua password protegge anche questa (se è valida per un AP)
  bool ok = ssid.length() && pass.length() >= 8 ? WiFi.softAP(apSsid.c_str(), pass.c_str()) : WiFi.softAP(apSsid.c_str());
  if (!ok) return;   // non si è accesa: si riprova tra 10 s (prima si credeva accesa e non si riprovava più)
  dns.start(53, "*", WiFi.softAPIP());   // captive portal: ogni nome porta alla pagina
  apAcceso = true;
}

static void spegniAp();

// Il WiFi da capo (non tocca USB né microSD: va bene anche durante una stampa)
static void rifaiWifi() {
  bool ap = apAcceso;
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
  if (!apAcceso && ora - persaDa > ATTESA_AP_MS) accendiAp();
  // con qualcuno collegato alla rete di configurazione non si cambia canale sotto i suoi piedi
  if (ora - ultimoTentativo > RIPROVA_MS && (!apAcceso || WiFi.softAPgetStationNum() == 0)) provaCasa();
}

bool reteCollegata() { return WiFi.status() == WL_CONNECTED; }
uint32_t reteRipristini() { return wifiVivoRipristini(); }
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
