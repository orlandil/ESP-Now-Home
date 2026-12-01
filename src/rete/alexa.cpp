#include "alexa.h"
#include "core.h"
#include <WiFi.h>
#include <AsyncUDP.h>
#include <Preferences.h>
#include <ESPAsyncWebServer.h>

#define MAX_ECHO      8
#define LINK_MS       (5UL * 60000)
#define CMD_QUEUE_LEN 16

static Preferences aprefs;
static bool enabled = false;
static uint32_t echos[MAX_ECHO];      // IP autorizzati (ordine di rete), 0 = libero
static volatile uint32_t linkUntil = 0;
static volatile bool listChanged = false;
static AsyncUDP udp;
static bool udpOn = false;
static QueueHandle_t cmdQueue;
static char macHex[13];               // MAC dell'ESP rete senza ':' (bridge id)

struct AlexaCmd { uint16_t id; uint8_t ch; uint8_t on; int16_t bri; };   // bri -1 = solo acceso/spento

static bool linking() { return linkUntil && (int32_t)(linkUntil - millis()) > 0; }

static void saveEchos() { aprefs.putBytes("echos", echos, sizeof(echos)); }

// Richiesta da un IP: ammessa se è un Echo collegato, oppure se la finestra è aperta (e allora lo si ricorda)
static bool allowed(uint32_t ip) {
  if (!enabled || !ip) return false;
  for (uint32_t e : echos) if (e == ip) return true;
  if (!linking()) return false;
  for (uint32_t& e : echos) {
    if (!e) {
      e = ip;
      saveEchos();
      listChanged = true;
      return true;
    }
  }
  return false;  // elenco pieno
}

// ============================================================
// Luci: ogni canale di un relè visibile. id Hue = id del nodo * 10 + canale
// ============================================================
static bool visible(int i) {
  return nodes[i].id && nodes[i].confirmed &&
         (nodes[i].type == NODE_RELAY || nodes[i].type == NODE_MOTOR || nodes[i].type == NODE_THERMO) &&
         !(nodes[i].opts & OPT_NO_ALEXA);
}

static void lightJson(JsonObject o, int i, int ch) {
  const Node& n = nodes[i];
  JsonObject st = o["state"].to<JsonObject>();
  if (n.type == NODE_MOTOR) {   // motore: luminosità = posizione (acceso = non chiuso)
    uint8_t pct = rt[i].hasMotor ? rt[i].motor.pct : 0;
    st["on"] = pct > 0;
    st["bri"] = max(1, pct * 254 / 100);
  } else if (n.type == NODE_THERMO) {   // termostato: acceso = automatico o sempre acceso, spento = spento
    st["on"] = rt[i].hasThermo && rt[i].thermo.mode != TM_OFF;
    st["bri"] = 254;
  } else {
    st["on"] = rt[i].hasRelay && ((rt[i].relay.mask >> ch) & 1);
    st["bri"] = 254;
  }
  st["alert"] = "none";
  st["mode"] = "homeautomation";
  st["reachable"] = rt[i].online;
  o["type"] = "Dimmable light";
  o["name"] = n.channels > 1 ? String(n.name) + " " + String(ch + 1) : String(n.name);
  o["modelid"] = "LWB010";
  o["manufacturername"] = "Philips";
  o["productname"] = "E1";
  char uid[40];
  snprintf(uid, sizeof(uid), "%02X:%02X:%02X:%02X:%02X:%02X:00:11-%02X", n.mac[0], n.mac[1], n.mac[2], n.mac[3],
           n.mac[4], n.mac[5], ch + 1);
  o["uniqueid"] = uid;
  o["swversion"] = "enh-1";
}

static void allLights(JsonObject o) {
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!visible(i)) continue;
    for (int ch = 0; ch < nodes[i].channels && ch < 10; ch++)
      lightJson(o[String(nodes[i].id * 10 + ch)].to<JsonObject>(), i, ch);
  }
}

static int lightIndex(long hueId, int& ch) {
  int i = findById(hueId / 10);
  ch = hueId % 10;
  if (i < 0 || !visible(i) || ch >= nodes[i].channels) return -1;
  return i;
}

// ============================================================
// HTTP
// ============================================================
static String descriptionXml() {
  String ip = WiFi.localIP().toString();
  return String("<?xml version=\"1.0\" ?><root xmlns=\"urn:schemas-upnp-org:device-1-0\">"
                "<specVersion><major>1</major><minor>0</minor></specVersion>"
                "<URLBase>http://") + ip + ":80/</URLBase><device>"
         "<deviceType>urn:schemas-upnp-org:device:Basic:1</deviceType>"
         "<friendlyName>ESP-NOW Home (" + ip + ")</friendlyName>"
         "<manufacturer>Royal Philips Electronics</manufacturer><manufacturerURL>http://www.philips.com</manufacturerURL>"
         "<modelDescription>Philips hue Personal Wireless Lighting</modelDescription>"
         "<modelName>Philips hue bridge 2012</modelName><modelNumber>929000226503</modelNumber>"
         "<modelURL>http://www.meethue.com</modelURL><serialNumber>" + macHex + "</serialNumber>"
         "<UDN>uuid:2f402f80-da50-11e1-9b23-" + macHex + "</UDN><presentationURL>index.html</presentationURL>"
         "</device></root>";
}

static void sendJson(AsyncWebServerRequest* req, int code, JsonDocument& d) {
  String s;
  serializeJson(d, s);
  req->send(code, "application/json", s);
}

class HueHandler : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest* r) const override {
    if (!enabled) return false;
    const String& u = r->url();
    return u == "/description.xml" || u == "/api" || u.startsWith("/api/");
  }
  bool isRequestHandlerTrivial() const override { return false; }

  void handleBody(AsyncWebServerRequest* r, uint8_t* data, size_t len, size_t index, size_t total) override {
    if (total > 1024) return;
    if (index == 0) {
      r->_tempObject = calloc(1, total + 1);  // liberato dal server
    }
    if (r->_tempObject && index + len <= total) memcpy((char*)r->_tempObject + index, data, len);
  }

  void handleRequest(AsyncWebServerRequest* r) override {
    const String& u = r->url();
    if (u == "/description.xml") {
      r->send(200, "text/xml", descriptionXml());
      return;
    }
    JsonDocument d;
    if (!allowed((uint32_t)r->client()->remoteIP())) {
      JsonObject e = d.add<JsonObject>()["error"].to<JsonObject>();
      e["type"] = 1;
      e["address"] = u;
      e["description"] = "unauthorized user";
      sendJson(r, 403, d);
      return;
    }
    // POST /api: creazione dell'utente (qualsiasi nome va bene)
    if (u == "/api" || u == "/api/") {
      d.add<JsonObject>()["success"].to<JsonObject>()["username"] = "esp-now-home";
      sendJson(r, 200, d);
      return;
    }
    // /api/<utente>[/lights[/<id>[/state]]]
    int s1 = u.indexOf('/', 5);
    String rest = s1 < 0 ? "" : u.substring(s1 + 1);  // "lights", "lights/12", "lights/12/state", ""
    if (rest == "" || rest == "/") {
      allLights(d["lights"].to<JsonObject>());
      sendJson(r, 200, d);
      return;
    }
    if (!rest.startsWith("lights")) {
      d.to<JsonObject>();
      sendJson(r, 200, d);
      return;
    }
    if (rest == "lights" || rest == "lights/") {
      allLights(d.to<JsonObject>());
      sendJson(r, 200, d);
      return;
    }
    long id = rest.substring(7).toInt();
    int ch;
    int i = lightIndex(id, ch);
    if (i < 0) {
      JsonObject e = d.add<JsonObject>()["error"].to<JsonObject>();
      e["type"] = 3;
      e["address"] = "/lights/" + String(id);
      e["description"] = "resource not available";
      sendJson(r, 404, d);
      return;
    }
    if (rest.endsWith("/state") && r->method() == HTTP_PUT) {
      // corpo JSON {"on":true}; alcuni Echo lo dichiarano come modulo web e il server lo spezza in parametri
      String txt = r->_tempObject ? String((const char*)r->_tempObject) : String();
      if (!txt.length())
        for (size_t k = 0; k < r->params(); k++) {
          const AsyncWebParameter* p = r->getParam(k);
          if (p->isPost()) txt += p->name() == "body" ? p->value() : p->name();  // il server lo chiama "body"
        }
      JsonDocument body;
      bool on = true;
      int bri = -1;
      if (!deserializeJson(body, txt)) {
        on = body["on"] | true;
        if (body["bri"].is<int>()) bri = constrain(body["bri"].as<int>(), 0, 254);
      }
      AlexaCmd c = {(uint16_t)nodes[i].id, (uint8_t)ch, (uint8_t)on, (int16_t)bri};
      xQueueSend(cmdQueue, &c, 0);
      JsonArray res = d.to<JsonArray>();
      res.add<JsonObject>()["success"].to<JsonObject>()["/lights/" + String(id) + "/state/on"] = on;
      if (bri >= 0) res.add<JsonObject>()["success"].to<JsonObject>()["/lights/" + String(id) + "/state/bri"] = bri;
      sendJson(r, 200, d);
      return;
    }
    lightJson(d.to<JsonObject>(), i, ch);
    sendJson(r, 200, d);
  }
};

static HueHandler hue;

// ============================================================
// SSDP
// ============================================================
static void onUdp(AsyncUDPPacket& p) {
  if (!enabled || !WiFi.isConnected()) return;
  String q((const char*)p.data(), p.length());
  if (!q.startsWith("M-SEARCH")) return;
  q.toLowerCase();
  if (q.indexOf("upnp:rootdevice") < 0 && q.indexOf("ssdp:all") < 0 && q.indexOf("device:basic:1") < 0) return;
  String ip = WiFi.localIP().toString();
  String r = "HTTP/1.1 200 OK\r\nEXT:\r\nCACHE-CONTROL: max-age=100\r\nLOCATION: http://" + ip +
             ":80/description.xml\r\nSERVER: FreeRTOS/6.0.5, UPnP/1.0, IpBridge/1.17.0\r\nhue-bridgeid: " +
             String(macHex) + "\r\nST: urn:schemas-upnp-org:device:basic:1\r\nUSN: uuid:2f402f80-da50-11e1-9b23-" +
             String(macHex) + "::upnp:rootdevice\r\n\r\n";
  udp.writeTo((const uint8_t*)r.c_str(), r.length(), p.remoteIP(), p.remotePort());
}

// ============================================================
void alexaBegin(AsyncWebServer& server) {
  cmdQueue = xQueueCreate(CMD_QUEUE_LEN, sizeof(AlexaCmd));
  aprefs.begin("alexa", false);
  enabled = aprefs.getBool("on", false);
  memset(echos, 0, sizeof(echos));
  if (aprefs.getBytesLength("echos") == sizeof(echos)) aprefs.getBytes("echos", echos, sizeof(echos));
  uint8_t m[6];
  WiFi.macAddress(m);
  snprintf(macHex, sizeof(macHex), "%02X%02X%02X%02X%02X%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  server.addHandler(&hue);
}

void alexaPoll() {
  AlexaCmd c;
  while (xQueueReceive(cmdQueue, &c, 0) == pdTRUE) {
    int i = findById(c.id);
    if (i < 0) continue;
    if (nodes[i].type == NODE_MOTOR && c.bri >= 0) nodeMove(i, (c.bri * 100 + 127) / 254);   // "al 30 %"
    else nodeSet(i, c.ch, c.on);
  }
  if (enabled && !udpOn && WiFi.isConnected()) {
    udpOn = udp.listenMulticast(IPAddress(239, 255, 255, 250), 1900);
    if (udpOn) udp.onPacket(onUdp);
  }
  static bool wasLinking = false;
  bool l = linking();
  if (wasLinking && !l) {
    linkUntil = 0;
    listChanged = true;
  }
  wasLinking = l;
  if (listChanged) {
    listChanged = false;
    uiAlexa();
  }
}

void alexaSetEnabled(bool on) {
  enabled = on;
  aprefs.putBool("on", on);
  if (!on) {
    linkUntil = 0;
    if (udpOn) { udp.close(); udpOn = false; }
  }
  notify(false, on ? "Alexa attiva: ora collega un Echo" : "Alexa spenta");
  uiAlexa();
}

void alexaLinkStop() {
  linkUntil = 0;
  uiAlexa();
}

void alexaLink() {
  if (!enabled) alexaSetEnabled(true);
  linkUntil = millis() + LINK_MS;
  if (!linkUntil) linkUntil = 1;
  notify(false, "Collegamento Alexa aperto per 5 minuti: di' \"Alexa, cerca dispositivi\"");
  uiAlexa();
}

bool alexaForget(const char* ip) {
  IPAddress a;
  if (!a.fromString(ip)) return false;
  for (uint32_t& e : echos)
    if (e == (uint32_t)a) {
      e = 0;
      saveEchos();
      uiAlexa();
      return true;
    }
  return false;
}

void alexaStatusJson(JsonObject o) {
  o["on"] = enabled;
  if (linking()) o["link"] = (int32_t)(linkUntil - millis()) / 1000;
  JsonArray a = o["echos"].to<JsonArray>();
  for (uint32_t e : echos) if (e) a.add(IPAddress(e).toString());
}
