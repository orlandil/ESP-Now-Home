// HMI — configurazione dal telefono ed etichetta da stampare (vedi configura.h)
#include "configura.h"
#include <WiFi.h>
#include <DNSServer.h>
#include <ArduinoJson.h>
#include <lwip/sockets.h>
#include <esp_mac.h>
#include "rete.h"
#include "ap_pass.h"
#include "etichetta.h"

#define AP_SPEGNI_MS    120000   // tutto a posto da così: la rete di configurazione si spegne
#define AP_WIFI_PERSO_MS 120000  // WiFi di casa perso da così: la rete di configurazione si accende
#define PROVA_MS        30000    // tempo per collegarsi a una WiFi scelta dal telefono
#define CODICE_MS       900000   // validità del codice ?k= mostrato sullo schermo

static DNSServer dns;
static bool apOn = false, forzata = false, staFermo = false;
static uint32_t tuttoOkDal = 0, wifiPersoDal = 0, provaDal = 0;
static char apSsid[33] = "";
static char codice[9] = "";
static uint32_t codiceDal = 0;

// configurazione arrivata dal telefono (task HTTP), applicata da loop()
static SemaphoreHandle_t mtx;
static bool daApplicare = false;
static String nSsid, nPass, nPin, nHost;

static const char PAGINA_CONFIGURA[] = R"HTML(<!DOCTYPE html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP-NOW Home</title>
<style>body{margin:0;padding:18px;background:#0f1d1f;color:#e8f1f2;font:16px/1.4 system-ui,sans-serif}
main{max-width:420px;margin:auto}h1{font-size:21px;margin:0 0 4px}p{color:#9fb6b9;margin:6px 0 14px}
label{display:block;margin:12px 0 4px;color:#9fb6b9;font-size:14px}input,select{width:100%;box-sizing:border-box;font:inherit;
padding:11px;border-radius:10px;border:1px solid #2f4a4d;background:#16292b;color:inherit}
button{width:100%;margin-top:18px;font:inherit;font-weight:600;padding:13px;border:0;border-radius:10px;background:#0E7C86;color:#fff}
button:disabled{opacity:.5}#esito{margin-top:16px;padding:12px;border-radius:10px;background:#16292b;display:none}
.ok{border-left:4px solid #4CC17D}.ko{border-left:4px solid #E5534B}details{margin-top:14px;color:#9fb6b9}</style></head><body><main>
<h1 id="t"></h1><p id="p"></p>
<label id="lw"></label><select id="w"></select><input id="wa" hidden>
<label id="lp"></label><input id="pw" type="password" autocomplete="off">
<label id="lpin"></label><input id="pin" type="password" inputmode="numeric" maxlength="8" autocomplete="off">
<details><summary id="av"></summary><label id="lh"></label><input id="host" autocomplete="off" placeholder="esp-now-home.local"></details>
<button id="b"></button><div id="esito"></div></main>
<script>
const EN=!(navigator.language||"it").startsWith("it"),I=(a,b)=>EN?b:a,$=i=>document.getElementById(i),
K=new URLSearchParams(location.search).get("k")||"",Q=K?"?k="+encodeURIComponent(K):"";
$("t").textContent=I("Configura il pannello","Set up the panel");
$("p").textContent=I("Scegli il WiFi di casa e scrivi il PIN della pagina di ESP-NOW Home (quello con cui entri nella pagina).","Choose your home WiFi and type the PIN of the ESP-NOW Home page (the one you log in with).");
$("lw").textContent=I("WiFi di casa","Home WiFi");$("lp").textContent=I("Password del WiFi","WiFi password");
$("lpin").textContent=I("PIN dell'ESP rete","ESP rete PIN");$("av").textContent=I("Avanzate","Advanced");
$("lh").textContent=I("Indirizzo dell'ESP rete (se il nome .local non funziona, il suo IP)","ESP rete address (if the .local name does not work, its IP)");
$("b").textContent=I("Collega","Connect");
const ALTRA=I("Altra rete…","Other network…");
function reti(){fetch("/api/reti"+Q).then(r=>r.json()).then(l=>{const w=$("w");w.innerHTML="";
 for(const x of l){const o=document.createElement("option");o.textContent=x.s;w.append(o)}
 const o=document.createElement("option");o.textContent=ALTRA;w.append(o);w.onchange()}).catch(()=>setTimeout(reti,3000))}
$("w").onchange=()=>{$("wa").hidden=$("w").value!==ALTRA};
function mostra(t,ok){const e=$("esito");e.style.display="block";e.className=ok==null?"":ok?"ok":"ko";e.textContent=t}
let giro=0;
function esito(){fetch("/api/configura/esito"+Q).then(r=>r.json()).then(s=>{
 if(s.wifi==="corso"){mostra(I("Mi collego al WiFi…","Connecting to the WiFi…"));return setTimeout(esito,1500)}
 if(s.wifi==="errore"){$("b").disabled=false;return mostra(I("Il WiFi non si collega: ","The WiFi does not connect: ")+s.motivo+I(". Controlla nome e password.",". Check name and password."),false)}
 if(s.ok){$("b").disabled=false;return mostra(I("Fatto! Il pannello è collegato all'ESP rete (indirizzo del pannello: ","Done! The panel is connected to the ESP rete (panel address: ")+s.ip+I("). Puoi chiudere questa pagina.","). You can close this page."),true)}
 if(++giro<20){mostra(I("WiFi collegato. Cerco l'ESP rete… ","WiFi connected. Looking for the ESP rete… ")+s.rete);return setTimeout(esito,1500)}
 $("b").disabled=false;mostra(I("WiFi collegato, ma l'ESP rete dice: ","WiFi connected, but the ESP rete says: ")+s.rete+I(". Controlla il PIN o l'indirizzo.",". Check the PIN or the address."),false)
}).catch(()=>setTimeout(esito,2000))}
$("b").onclick=()=>{const w=$("w").value===ALTRA?$("wa").value:$("w").value;
 $("b").disabled=true;giro=0;mostra(I("Invio…","Sending…"));
 fetch("/api/configura"+Q,{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({ssid:w,pass:$("pw").value,pin:$("pin").value,host:$("host").value})})
 .then(r=>{if(!r.ok)throw 0;setTimeout(esito,2500)}).catch(()=>{$("b").disabled=false;mostra(I("Non riesco a parlare con il pannello: riprova.","Cannot reach the panel: try again."),false)})};
reti();
</script></body></html>)HTML";

// ---- accesso ----
static bool dallAp(httpd_req_t* r) {
  if (!apOn) return false;
  sockaddr_in6 a = {};
  socklen_t n = sizeof(a);
  if (getsockname(httpd_req_to_sockfd(r), (sockaddr*)&a, &n)) return false;
  uint32_t ip = a.sin6_family == AF_INET ? ((sockaddr_in*)&a)->sin_addr.s_addr : a.sin6_addr.un.u32_addr[3];
  return ip == (uint32_t)WiFi.softAPIP();
}

static bool consentito(httpd_req_t* r) {
  if (dallAp(r)) return true;
  char v[24] = "";
  if (httpd_req_get_hdr_value_str(r, "X-Pin", v, sizeof(v)) == ESP_OK && imp.pin.length() && imp.pin == v) return true;
  char q[64] = "";
  if (codice[0] && millis() - codiceDal < CODICE_MS && httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK &&
      httpd_query_key_value(q, "k", v, sizeof(v)) == ESP_OK && !strcmp(v, codice)) return true;
  return false;
}

static esp_err_t invia(httpd_req_t* r, const char* tipo, const char* corpo, const char* stato = "200 OK") {
  httpd_resp_set_status(r, stato);
  httpd_resp_set_type(r, tipo);
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_sendstr(r, corpo);
}

static esp_err_t negato(httpd_req_t* r) {
  return invia(r, "text/plain; charset=utf-8", "Apri questa pagina dalla rete di configurazione del pannello, o dal codice QR mostrato sul pannello.", "401 Unauthorized");
}

// ---- pagine ----
static esp_err_t hConfigura(httpd_req_t* r) {
  if (!consentito(r)) return negato(r);
  return invia(r, "text/html; charset=utf-8", PAGINA_CONFIGURA);
}

static esp_err_t hReti(httpd_req_t* r) {
  if (!consentito(r)) return negato(r);
  int n = WiFi.scanComplete();
  if (n < 0) n = WiFi.scanNetworks(false, false, false, 150);
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool gia = false;
    for (JsonObject o : a) if (s == (const char*)o["s"]) { gia = true; break; }
    if (gia) continue;
    JsonObject o = a.add<JsonObject>();
    o["s"] = s;
    o["r"] = WiFi.RSSI(i);
  }
  WiFi.scanDelete();
  String out;
  serializeJson(d, out);
  return invia(r, "application/json", out.c_str());
}

static esp_err_t hApplica(httpd_req_t* r) {
  if (!consentito(r)) return negato(r);
  size_t n = r->content_len;
  if (!n || n > 512) return invia(r, "application/json", "{\"ok\":false}", "400 Bad Request");
  char b[513];
  size_t got = 0;
  while (got < n) {
    int k = httpd_req_recv(r, b + got, n - got);
    if (k == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (k <= 0) return ESP_FAIL;
    got += k;
  }
  b[got] = 0;
  JsonDocument d;
  if (deserializeJson(d, b)) return invia(r, "application/json", "{\"ok\":false}", "400 Bad Request");
  String pin = d["pin"] | "";
  if (pin.length() && (pin.length() < 4 || pin.length() > 8)) return invia(r, "application/json", "{\"ok\":false}", "400 Bad Request");
  xSemaphoreTake(mtx, portMAX_DELAY);
  nSsid = d["ssid"] | "";
  nPass = d["pass"] | "";
  nPin = pin;
  nHost = d["host"] | "";
  daApplicare = true;
  xSemaphoreGive(mtx);
  return invia(r, "application/json", "{\"ok\":true}");
}

static esp_err_t hEsito(httpd_req_t* r) {
  if (!consentito(r)) return negato(r);
  JsonDocument d;
  bool col = WiFi.status() == WL_CONNECTED;
  d["wifi"] = col ? "ok" : daApplicare || (provaDal && millis() - provaDal < PROVA_MS) ? "corso" : provaDal ? "errore" : "no";
  d["motivo"] = reteStatoTesto();
  d["ip"] = WiFi.localIP().toString();
  d["rete"] = reteStatoTesto();
  d["ok"] = reteStato() == R_COLLEGATO;
  String out;
  serializeJson(d, out);
  return invia(r, "application/json", out.c_str());
}

static esp_err_t hEtichetta(httpd_req_t* r) { return invia(r, "text/html; charset=utf-8", PAGINA_ETICHETTA); }

static esp_err_t hStatoEtichetta(httpd_req_t* r) {
  if (!consentito(r)) return invia(r, "application/json", "{\"ok\":false}", "401 Unauthorized");
  JsonDocument d;
  d["indirizzo"] = configuraIndirizzo();
  d["apSsid"] = configuraApSsid();
  d["apPass"] = configuraApPass();
  String out;
  serializeJson(d, out);
  return invia(r, "application/json", out.c_str());
}

// Portale: dalla rete di configurazione qualunque indirizzo porta alla pagina (il telefono la apre da solo)
static esp_err_t h404(httpd_req_t* r, httpd_err_code_t) {
  if (!dallAp(r)) return invia(r, "text/plain", "non trovato", "404 Not Found");
  httpd_resp_set_status(r, "302 Found");
  httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/configura");
  return httpd_resp_send(r, nullptr, 0);
}

void configuraBegin(httpd_handle_t web) {
  mtx = xSemaphoreCreateMutex();
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(apSsid, sizeof(apSsid), "ESP-NOW-Home-Pannello-%02X%02X", mac[4], mac[5]);
  if (!web) return;
  httpd_uri_t u = {};
  u.method = HTTP_GET;
  u.uri = "/configura"; u.handler = hConfigura; httpd_register_uri_handler(web, &u);
  u.uri = "/api/reti"; u.handler = hReti; httpd_register_uri_handler(web, &u);
  u.uri = "/api/configura/esito"; u.handler = hEsito; httpd_register_uri_handler(web, &u);
  u.uri = "/etichetta"; u.handler = hEtichetta; httpd_register_uri_handler(web, &u);
  u.uri = "/api/stato"; u.handler = hStatoEtichetta; httpd_register_uri_handler(web, &u);
  u.method = HTTP_POST;
  u.uri = "/api/configura"; u.handler = hApplica; httpd_register_uri_handler(web, &u);
  httpd_register_err_handler(web, HTTPD_404_NOT_FOUND, h404);
}

bool configuraDallAp(httpd_req_t* r) { return dallAp(r); }

static void apAccendi() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apSsid, apPassword("hmiap").c_str());
  dns.start(53, "*", WiFi.softAPIP());
  apOn = true;
  Serial.printf("Rete di configurazione \"%s\" accesa (password \"%s\"): http://192.168.4.1/configura\n", apSsid, apPassword("hmiap").c_str());
}

static void apSpegni() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
  if (staFermo && imp.ssid.length()) WiFi.begin(imp.ssid.c_str(), imp.pass.c_str());
  staFermo = false;
  Serial.println("Rete di configurazione spenta");
}

void configuraPoll() {
  // configurazione dal telefono
  if (daApplicare) {
    xSemaphoreTake(mtx, portMAX_DELAY);
    String s = nSsid, p = nPass, pin = nPin, host = nHost;
    daApplicare = false;
    xSemaphoreGive(mtx);
    if (host.length()) imp.host = host;
    if (pin.length()) imp.pin = pin;
    impSalva();
    if (s.length()) {
      if (s == imp.ssid && !p.length()) p = imp.pass;   // stessa rete, password vuota = quella salvata
      wifiUsa(s, p);
      provaDal = millis() | 1;
      staFermo = false;
    }
    tuttoOkDal = 0;
  }

  bool wifiOk = WiFi.status() == WL_CONNECTED;
  if (wifiOk) wifiPersoDal = 0;
  else if (!wifiPersoDal) wifiPersoDal = millis() | 1;
  StatoRete st = reteStato();
  bool manca = !imp.ssid.length() || !imp.pin.length() || st == R_PIN_ERRATO ||
               (wifiPersoDal && millis() - wifiPersoDal >= AP_WIFI_PERSO_MS);
  bool ok = wifiOk && imp.pin.length() && st != R_PIN_ERRATO;
  if (ok) { if (!tuttoOkDal) tuttoOkDal = millis() | 1; } else tuttoOkDal = 0;
  if (forzata || manca) apAccendi();
  else if (apOn && tuttoOkDal && millis() - tuttoOkDal >= AP_SPEGNI_MS) apSpegni();

  if (!apOn) return;
  dns.processNextRequest();
  // qualcuno è sulla rete di configurazione e il WiFi di casa non va: si smette di cercarlo (cercandolo la radio
  // cambia canale e il telefono perde la pagina), salvo durante la prova di una WiFi appena scelta
  bool ospiti = WiFi.softAPgetStationNum() > 0;
  bool inProva = provaDal && millis() - provaDal < PROVA_MS;
  if (ospiti && !wifiOk && !inProva && !staFermo && imp.ssid.length()) {
    WiFi.disconnect();
    staFermo = true;
  } else if (staFermo && (!ospiti || inProva)) {
    staFermo = false;
    if (!inProva && imp.ssid.length()) WiFi.begin(imp.ssid.c_str(), imp.pass.c_str());
  }
}

void configuraForza(bool on) { forzata = on; }
bool configuraApAttivo() { return apOn; }
String configuraApSsid() { return apSsid; }
String configuraApPass() { return apPassword("hmiap"); }

String configuraIndirizzo() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char b[40];
  snprintf(b, sizeof(b), "esp-now-home-hmi-%02x%02x.local", mac[4], mac[5]);
  return b;
}

String configuraCodice() {
  static const char ALF[] = "abcdefghjkmnpqrstuvwxyz23456789";
  for (int i = 0; i < 8; i++) codice[i] = ALF[esp_random() % (sizeof(ALF) - 1)];
  codice[8] = 0;
  codiceDal = millis();
  return codice;
}
