// Telecamera — collegamento con l'ESP rete (WebSocket ws://esp-now-home.local/ws, come dispositivo WiFi).
//
// Protocollo (in testa a src/rete/web.cpp): la telecamera manda dev_hello con il suo MAC, tipo NODE_CAMERA e la
// chiave ricevuta all'abbinamento (vuota se nuova). Finché non è abbinata lo ripete ogni 5 s, così compare tra i
// dispositivi trovati quando qualcuno apre "Aggiungi dispositivo". All'abbinamento l'ESP rete risponde dev_status
// con la chiave: la telecamera la salva e da lì serve per foto, diretta e archivio (?k=...).
// Abbinata: dev_hb ogni 60 s (segno di vita, con lo stato della microSD; il primo 3 s dopo il collegamento), risponde ai dev_cmd (CMD_UNPAIR: dimentica la chiave).
// Movimento: {"cmd":"dev_state","motion":1|0} a ogni cambio e al collegamento (-1 = rilevamento spento).
// Citofono: {"cmd":"dev_state","ring":1} quando premono il pulsante (se scollegata, appena si ricollega entro 30 s).
// Audio del citofono (dev_audio, frame binari: vedi in testa a web.cpp): con qualcuno in ascolto manda il microfono
// a pezzi di 16 ms; i frame di voce vanno all'altoparlante (citofonoVoce). Insieme: l'eco la toglie citofono.cpp.
// Gira in un suo task con WiFiClient bloccante (timeout brevi): non disturba il server HTTP né l'archivio.
#include "camera.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include "protocol.h"
#include "diag_comune.h"
#include "annuncio.h"

#define RETE_HOST      "esp-now-home"   // esp-now-home.local
#define HELLO_MS       5000
#define HB_MS          60000
#define PING_MS        30000
#define RX_TIMEOUT_MS  75000

static WiFiClient cli;
static volatile bool collegata = false;
static volatile uint16_t enhId = 0;
static uint32_t lastRx = 0;

static volatile bool motion = false, motionDirty = true;
static volatile bool audioAscolta = false, audioParla = false;   // dev_audio dall'ESP rete

bool enhCollegata() { return collegata; }
void enhMovimento(bool on) {
  motion = on;
  motionDirty = true;
}

uint16_t enhIdNodo() { return enhId; }

#define RING_VALIDO_MS 30000  // una pressione non ancora inviata vale ancora per 30 s (poi è vecchia)
static volatile bool ringDirty = false;
static volatile uint32_t ringAt = 0;
void enhSuonato() {
  ringAt = millis();
  ringDirty = true;
}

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
  if (n + len <= 1400) {  // frame corti (audio, JSON, diagnosi) in una sola scrittura: un pacchetto TCP, l'ESP rete
    static uint8_t f[1400];  // lo vuole intero
    memcpy(f, h, n);
    for (size_t k = 0; k < len; k++) f[n + k] = data[k] ^ mask[k & 3];
    return cli.write(f, n + len) == n + len;
  }
  if (cli.write(h, n) != n) return false;
  uint8_t buf[256];
  for (size_t off = 0; off < len; off += sizeof(buf)) {
    size_t m = min(sizeof(buf), len - off);
    for (size_t k = 0; k < m; k++) buf[k] = data[off + k] ^ mask[(off + k) & 3];
    if (cli.write(buf, m) != m) return false;
  }
  return true;
}

// riavvio voluto in arrivo: motivo nella NVS e annuncio all'ESP rete (se non torna, si sa cosa stava facendo)
static const char* volatile annRiavvio = nullptr;
void enhAnnunciaRiavvio(const char* perche) { diagSegnaRiavvio(perche); annRiavvio = perche; }

static bool sendJson(JsonDocument& d) {
  String s;
  serializeJson(d, s);
  return sendFrame(0x1, s.c_str(), s.length());
}

// rapporto di diagnosi (CMD_DIAG, Impostazioni → Diagnosi della pagina)
static void inviaDiagnosi() {
  static char b[900];   // non sulla pila
  int n = diagInizio(b, sizeof(b));
  n += diagUltimoErrore(b + n, sizeof(b) - n, true);   // ultimo errore del programma, se salvato
  JsonDocument c;
  camStatoJson(c.to<JsonObject>());
  String cs;
  serializeJson(c, cs);
  n += snprintf(b + n, sizeof(b) - n, "PSRAM libera: %u KB\nWiFi: \"%s\", %d dBm, canale %d\nFotocamera: %s\nmicroSD: %s\nFoto salvate dall'avvio: %u",
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.channel(), cs.c_str(),
                sdPronta() ? "pronta" : sdErrore(), (unsigned)fotoSalvate());
#ifdef CITOFONO
  if (n < (int)sizeof(b)) n += snprintf(b + n, sizeof(b) - n, "\nAudio del citofono: %s", citofonoAudio() ? "pronto" : "NON PRONTO");
#endif
  JsonDocument d;
  d["cmd"] = "dev_diag";
  d["testo"] = b;
  sendJson(d);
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
    strlcpy(annuncioNome, paired ? (d["name"] | "") : "", sizeof(annuncioNome));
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
  } else if (!strcmp(evt, "dev_audio")) {
    audioAscolta = d["listen"] | false;
    audioParla = d["talk"] | false;
    Log.printf("Audio: %s, %s\n", audioAscolta ? "qualcuno ascolta" : "nessuno ascolta", audioParla ? "qualcuno parla" : "nessuno parla");
#ifdef CITOFONO
    citofonoParla(audioParla);
#endif
  } else if (!strcmp(evt, "dev_cmd")) {
    uint8_t code = d["code"] | 0, res = ACK_OK;
    if (code == CMD_UNPAIR) {
      camKey[0] = 0;
      configSave();
      enhId = 0;
      Log.println("Rimossa da ESP-NOW Home");
    } else if (code != CMD_GET && code != CMD_DIAG) {
      res = ACK_ERR_CMD;
    }
    JsonDocument r;
    r["cmd"] = "dev_result";
    r["tag"] = d["tag"] | 0;
    r["result"] = res;
    sendJson(r);
    if (code == CMD_DIAG) inviaDiagnosi();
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
#ifdef CITOFONO
  else if (op == 0x2 && len > 3 && buf[0] == 1) citofonoVoce((const uint8_t*)buf.get() + 3, len - 3);
#endif
  else if (op == 0x9) sendFrame(0xA, buf.get(), len);  // ping -> pong
  else if (op == 0x8) return false;
  return true;
}

// Apre il WebSocket verso l'ESP rete: indirizzo con mDNS, richiesta di upgrade HTTP con una chiave base64 casuale
// (16 byte), attesa della risposta "101" per 3 s al massimo. true = collegato.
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
    uint32_t lastHello = 0, lastHb = millis() - HB_MS + 3000, lastPing = millis();
    hello();
    lastHello = millis();
    while (cli.connected() && wifiCollegato()) {
      bool ok = true;
      for (int f = 0; f < 16 && ok && cli.available(); f++) ok = pollFrame();  // la voce arriva a 50 frame/s
      if (!ok || !cli.connected()) break;
#ifdef CITOFONO
      bool mic = enhId && audioAscolta;
      if (mic) {  // fino a 32 ms di microfono (aspetta al massimo 100 ms): è anche il ritmo del giro
        static int16_t pcm[512];   // un blocco del motore audio (32 ms): il frame resta sotto i 1100 byte di sendFrame
        static uint8_t fr[3 + sizeof(pcm)];
        // tutto quello che c'è (il giro a volte dura più di un blocco: con un pezzo per giro restava indietro)
        bool inviato = true;
        for (int b = 0; b < 8 && inviato; b++) {
          size_t n = citofonoMic(pcm, 512, b ? 0 : 100);
          if (!n) break;
          fr[0] = 2;  // microfono
          fr[1] = enhId & 0xFF;
          fr[2] = enhId >> 8;
          memcpy(fr + 3, pcm, n * 2);
          inviato = sendFrame(0x2, (const char*)fr, 3 + n * 2);
        }
        if (!inviato) break;
      }
#else
      const bool mic = false;
#endif
      uint32_t now = millis();
      if (!enhId && now - lastHello > HELLO_MS) { hello(); lastHello = now; }
      if (enhId && annRiavvio) {
        JsonDocument d;
        d["cmd"] = "dev_riavvio";
        d["perche"] = (const char*)annRiavvio;
        sendJson(d);
        annRiavvio = nullptr;
      }
      if (enhId && motionDirty) sendMotion();
      if (ringDirty) {
        ringDirty = false;
        if (enhId && millis() - ringAt < RING_VALIDO_MS) {
          JsonDocument d;
          d["cmd"] = "dev_state";
          d["ring"] = 1;
          sendJson(d);
          Log.println("Pressione inviata all'ESP rete");
        } else {
          ringDirty = !enhId && millis() - ringAt < RING_VALIDO_MS;  // non ancora abbinata/collegata: aspetta
        }
      }
      if (enhId && now - lastHb > HB_MS) {
        lastHb = now;
        JsonDocument d;
        d["cmd"] = "dev_hb";
        d["rssi"] = WiFi.RSSI();
        JsonObject sd = d["sd"].to<JsonObject>();   // stato della microSD: l'ESP rete lo mostra nelle info del dispositivo
        sd["ok"] = sdPronta();
        sd["totale"] = (uint32_t)(sdTotale() >> 20);
        sd["usata"] = (uint32_t)(sdUsata() >> 20);
        if (!sdPronta()) sd["errore"] = sdErrore();
        sdInfoJson(sd);
        sendJson(d);
      }
      if (now - lastPing > PING_MS) { lastPing = now; sendFrame(0x9, "", 0); }
      if (now - lastRx > RX_TIMEOUT_MS) break;
      if (!mic) vTaskDelay(pdMS_TO_TICKS(audioParla ? 2 : 20));
    }
    cli.stop();
    collegata = false;
    enhId = 0;
    audioAscolta = audioParla = false;
#ifdef CITOFONO
    citofonoParla(false);
#endif
    Log.println("Scollegata dall'ESP rete: riprovo");
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
}

void enhBegin() { xTaskCreatePinnedToCore(enhTask, "enh", 6144, nullptr, 1, nullptr, 0); }
