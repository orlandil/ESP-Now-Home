// Telecamera — collegamento con l'ESP rete (WebSocket ws://esp-now-home.local/ws, come dispositivo WiFi).
//
// Protocollo (in testa a src/rete/web.cpp): la telecamera manda dev_hello con il suo MAC, tipo NODE_CAMERA e la
// chiave ricevuta all'abbinamento (vuota se nuova). Finché non è abbinata lo ripete ogni 5 s, così compare tra i
// dispositivi trovati quando qualcuno apre "Aggiungi dispositivo". All'abbinamento l'ESP rete risponde dev_status
// con la chiave: la telecamera la salva e da lì serve per foto, diretta e archivio (?k=...).
// Abbinata: dev_hb ogni 60 s (segno di vita), risponde ai dev_cmd (CMD_UNPAIR: dimentica la chiave).
// Movimento: {"cmd":"dev_state","motion":1|0} a ogni cambio e al collegamento (-1 = rilevamento spento).
// Gira in un suo task con WiFiClient bloccante (timeout brevi): non disturba il server HTTP né l'archivio.
#include "camera.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include "protocol.h"

#define RETE_HOST      "esp-now-home"   // esp-now-home.local
#define HELLO_MS       5000
#define HB_MS          60000
#define PING_MS        30000
#define RX_TIMEOUT_MS  75000

static volatile uint32_t identUntil = 0;  // CMD_IDENTIFY: lampeggio fino a quest'istante (0 = no)
static WiFiClient cli;
static volatile bool collegata = false;
static volatile uint16_t enhId = 0;
static uint32_t lastRx = 0;

static volatile bool motion = false, motionDirty = true;

bool enhCollegata() { return collegata; }
void enhMovimento(bool on) {
  motion = on;
  motionDirty = true;
}

uint16_t enhIdNodo() { return enhId; }

// ---------------- frame WebSocket ----------------
static bool sendFrame(uint8_t op, const char* data, size_t len) {
  uint8_t h[8];
  size_t n = 0;
  h[n++] = 0x80 | op;
  if (len < 126) h[n++] = 0x80 | len;
  else { h[n++] = 0x80 | 126; h[n++] = len >> 8; h[n++] = len & 0xFF; }
  uint8_t mask[4];
  esp_fill_random(mask, 4);
  memcpy(h + n, mask, 4);
  n += 4;
  if (cli.write(h, n) != n) return false;
  uint8_t buf[256];
  for (size_t off = 0; off < len; off += sizeof(buf)) {
    size_t m = min(sizeof(buf), len - off);
    for (size_t k = 0; k < m; k++) buf[k] = data[off + k] ^ mask[(off + k) & 3];
    if (cli.write(buf, m) != m) return false;
  }
  return true;
}

static bool sendJson(JsonDocument& d) {
  String s;
  serializeJson(d, s);
  return sendFrame(0x1, s.c_str(), s.length());
}

static bool readExact(uint8_t* b, size_t n, uint32_t ms) {
  uint32_t t0 = millis();
  size_t got = 0;
  while (got < n) {
    if (!cli.connected()) return false;
    int a = cli.available();
    if (a > 0) {
      int r = cli.read(b + got, min((size_t)a, n - got));
      if (r > 0) got += r;
    } else if (millis() - t0 > ms) {
      return false;
    } else {
      vTaskDelay(pdMS_TO_TICKS(2));
    }
  }
  return true;
}

// ---------------- messaggi ----------------
static void sendMotion() {
  motionDirty = false;
  JsonDocument d;
  d["cmd"] = "dev_state";
  d["motion"] = mcfg.attivo ? (motion ? 1 : 0) : -1;  // -1 = rilevamento spento: l'ESP rete non mostra lo stato
  sendJson(d);
}

static void hello() {
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  char mac[18];
  snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  JsonDocument d;
  d["cmd"] = "dev_hello";
  d["mac"] = mac;
  d["type"] = NODE_CAMERA;
  d["channels"] = 0;
  d["key"] = camKey;
  sendJson(d);
}

static void onMessage(const char* text) {
  JsonDocument d;
  if (deserializeJson(d, text)) return;
  const char* evt = d["evt"] | "";
  if (!strcmp(evt, "dev_status")) {
    bool paired = d["paired"] | false;
    const char* key = d["key"] | "";
    if (paired && strlen(key) == 32) {
      enhId = d["id"] | 0;
      motionDirty = true;  // stato del movimento appena collegata
      if (strcmp(key, camKey)) {
        strlcpy(camKey, key, sizeof(camKey));
        configSave();
        Log.printf("Abbinata a ESP-NOW Home (id %u): accesso con chiave attivo\n", enhId);
      }
    } else {
      enhId = 0;
      if (camKey[0]) {
        // l'ESP rete non ci riconosce più (rimossa o registro azzerato): si torna "nuova"
        camKey[0] = 0;
        configSave();
        Log.println("Non piu' abbinata a ESP-NOW Home: accesso libero finche' non viene riabbinata");
      }
    }
  } else if (!strcmp(evt, "dev_cmd")) {
    uint8_t code = d["code"] | 0, res = ACK_OK;
    if (code == CMD_UNPAIR) {
      camKey[0] = 0;
      configSave();
      enhId = 0;
      Log.println("Rimossa da ESP-NOW Home");
    } else if (code == CMD_IDENTIFY) {
      identUntil = millis() + 10000;   // il LED (flash) lampeggia per 10 s: vedi enhTask
      Log.println("Identifica: LED lampeggiante per 10 s");
    } else if (code != CMD_GET) {
      res = ACK_ERR_CMD;
    }
    JsonDocument r;
    r["cmd"] = "dev_result";
    r["tag"] = d["tag"] | 0;
    r["result"] = res;
    sendJson(r);
  }
}

// Legge un frame se ce n'è uno. false = collegamento da chiudere
static bool pollFrame() {
  if (!cli.available()) return cli.connected();
  uint8_t h[2];
  if (!readExact(h, 2, 2000)) return false;
  uint8_t op = h[0] & 0x0F;
  size_t len = h[1] & 0x7F;
  if (len == 126) {
    uint8_t e[2];
    if (!readExact(e, 2, 2000)) return false;
    len = (e[0] << 8) | e[1];
  } else if (len == 127) {
    return false;  // messaggi così lunghi non arrivano mai a un dispositivo
  }
  if (h[1] & 0x80) {
    uint8_t m[4];
    if (!readExact(m, 4, 2000)) return false;  // il server non maschera, ma per sicurezza
  }
  if (len > 4096) return false;
  std::unique_ptr<char[]> buf(new char[len + 1]);
  if (len && !readExact((uint8_t*)buf.get(), len, 3000)) return false;
  buf[len] = 0;
  lastRx = millis();
  if (op == 0x1) onMessage(buf.get());
  else if (op == 0x9) sendFrame(0xA, buf.get(), len);  // ping -> pong
  else if (op == 0x8) return false;
  return true;
}

static bool connetti() {
  IPAddress ip = MDNS.queryHost(RETE_HOST, 3000);
  if ((uint32_t)ip == 0) return false;
  if (!cli.connect(ip, 80, 3000)) return false;
  cli.setNoDelay(true);
  uint8_t key[16];
  esp_fill_random(key, 16);
  static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String k;
  for (int i = 0; i < 16; i += 3) {
    uint32_t v = key[i] << 16 | (i + 1 < 16 ? key[i + 1] << 8 : 0) | (i + 2 < 16 ? key[i + 2] : 0);
    k += T[(v >> 18) & 63];
    k += T[(v >> 12) & 63];
    k += i + 1 < 16 ? T[(v >> 6) & 63] : '=';
    k += i + 2 < 16 ? T[v & 63] : '=';
  }
  cli.print("GET /ws HTTP/1.1\r\nHost: " RETE_HOST ".local\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: " + k + "\r\nSec-WebSocket-Version: 13\r\n\r\n");
  String head;
  uint32_t t0 = millis();
  while (!head.endsWith("\r\n\r\n")) {
    if (millis() - t0 > 3000 || !cli.connected()) return false;
    if (cli.available()) head += (char)cli.read();
    else vTaskDelay(pdMS_TO_TICKS(5));
  }
  return head.startsWith("HTTP/1.1 101");
}

// "Identifica": il flash (LED RGB bianco sulla S3-CAM) lampeggia; alla fine resta spento
static void serviceIdentify() {
  static bool acceso = false;
  if (!identUntil) return;
  if ((int32_t)(millis() - identUntil) >= 0) { identUntil = 0; flashSet(false); acceso = false; return; }
  bool on = (millis() / 100) % 2;
  if (on != acceso) { acceso = on; flashSet(on); }
}

static void enhTask(void*) {
  for (;;) {
    if (!wifiCollegato()) { vTaskDelay(pdMS_TO_TICKS(2000)); continue; }
    if (!connetti()) {
      cli.stop();
      vTaskDelay(pdMS_TO_TICKS(10000));
      continue;
    }
    collegata = true;
    Log.println("Collegata all'ESP rete");
    lastRx = millis();
    uint32_t lastHello = 0, lastHb = millis(), lastPing = millis();
    hello();
    lastHello = millis();
    while (cli.connected() && wifiCollegato()) {
      if (!pollFrame()) break;
      uint32_t now = millis();
      if (!enhId && now - lastHello > HELLO_MS) { hello(); lastHello = now; }
      if (enhId && motionDirty) sendMotion();
      if (enhId && now - lastHb > HB_MS) {
        lastHb = now;
        JsonDocument d;
        d["cmd"] = "dev_hb";
        d["rssi"] = WiFi.RSSI();
        sendJson(d);
      }
      if (now - lastPing > PING_MS) { lastPing = now; sendFrame(0x9, "", 0); }
      if (now - lastRx > RX_TIMEOUT_MS) break;
      serviceIdentify();
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    cli.stop();
    collegata = false;
    enhId = 0;
    Log.println("Scollegata dall'ESP rete: riprovo");
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
}

void enhBegin() { xTaskCreatePinnedToCore(enhTask, "enh", 6144, nullptr, 1, nullptr, 0); }
