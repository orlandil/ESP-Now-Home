// Collegamento con ESP-NOW Home (vedi enh.h). Protocollo dei dispositivi WiFi: in testa a src/rete/web.cpp
// del progetto principale.
//
// La stampante manda dev_hello con il suo MAC, tipo NODE_PRINTER e la chiave ricevuta all'abbinamento (vuota se
// nuova); finché non è abbinata lo ripete ogni 5 s, così compare tra i dispositivi trovati in "Aggiungi". Abbinata:
//   -> {"cmd":"dev_state","stampa":{"fase":"stampa","file":"cubo.gcode","pct":123,"manca":2400,"sec":360,
//        "u":2150,"uo":2150,"p":600,"po":600,"vel":100,"flu":100,"ok":true,"usb":true}}
//      pct in decimi di %, temperature in decimi di °C (assenti = non note), manca/sec in secondi
//      (manca assente = non si sa). Mandato a ogni cambio di fase, file, velocità, flusso o collegamento,
//      e ogni 15 s mentre stampa (60 s ferma).
//   -> {"cmd":"dev_hb","rssi":-60}   ogni 60 s
//      Con file in coda (coda.h) anche "prossimo" (il primo) e "coda" (quanti).
//   <- dev_cmd: CMD_GET (stato subito), CMD_SPEED (value = %), CMD_PAUSE (1 pausa, 0 riprendi, 2 piatto libero:
//      parte il primo della coda), CMD_UNPAIR.
//
// Il WebSocket gira in un suo task con WiFiClient bloccante (mDNS e connessione possono bloccare per secondi):
// loop() non deve mai aspettare, sta mandando righe alla stampante. Lo stato lo prepara loop() (enhPoll) in un
// buffer protetto; i comandi arrivano a loop() da una coda e le risposte tornano al task da un'altra.
#include "enh.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_mac.h>
#include <memory>
#include "protocol.h"
#include "diag_comune.h"
#include "diario.h"
#include "annuncio.h"
#include "rete.h"
#include "stampante.h"
#include "stampa.h"
#include "coda.h"

#define RETE_HOST      "esp-now-home"   // esp-now-home.local
#define HELLO_MS       5000
#define HB_MS          60000
#define PING_MS        30000
#define RX_TIMEOUT_MS  75000
#define STATO_STAMPA_MS 15000
#define STATO_FERMA_MS  60000
#define STATO_MAX      512

static WiFiClient cli;
static volatile bool collegata = false;
static volatile uint16_t idNodo = 0;
static char chiave[33] = "";           // chiave dell'abbinamento (32 cifre esadecimali), "" = nuova
static volatile bool chiaveCambiata = false;
static uint32_t ultimoRx = 0;

// stato preparato da loop()
static SemaphoreHandle_t mutex;
static char stato[STATO_MAX];
static volatile bool statoNuovo = false;
static volatile bool statoSubito = false;   // CMD_GET o appena abbinata: loop() lo rifà subito
static volatile bool diagSubito = false;    // CMD_DIAG: rapporto di diagnosi da mandare
static char extra[STATO_MAX];               // un messaggio in più preparato da loop() (diagnosi, annuncio di riavvio)
static volatile bool extraNuovo = false;

struct Comando { uint16_t tag; uint8_t code; uint16_t val; };
struct Esito { uint16_t tag; uint8_t res; };
static QueueHandle_t codaCmd, codaEsiti;

bool enhCollegata() { return collegata; }
uint16_t enhId() { return idNodo; }

// messaggio preparato da loop(): lo manda il task del WebSocket
static void mettiExtra(JsonDocument &d) {
  xSemaphoreTake(mutex, portMAX_DELAY);
  serializeJson(d, extra, sizeof(extra));
  extraNuovo = true;
  xSemaphoreGive(mutex);
}

// riavvio voluto in arrivo: motivo nella NVS e annuncio all'ESP rete (se non torna, si sa cosa stava facendo)
static const char* volatile annRiavvio = nullptr;
void enhAnnunciaRiavvio(const char *perche) { diagSegnaRiavvio(perche); annRiavvio = perche; }

// ---------------- frame WebSocket (come src/camera/enh.cpp) ----------------
static bool mandaFrame(uint8_t op, const char *data, size_t len) {
  uint8_t h[8];
  size_t n = 0;
  h[n++] = 0x80 | op;
  if (len < 126) h[n++] = 0x80 | len;
  else { h[n++] = 0x80 | 126; h[n++] = len >> 8; h[n++] = len & 0xFF; }
  uint8_t mask[4];
  esp_fill_random(mask, 4);
  memcpy(h + n, mask, 4);
  n += 4;
  static uint8_t f[STATO_MAX + 16];   // in una sola scrittura: un pacchetto TCP, l'ESP rete lo vuole intero
  if (n + len > sizeof(f)) return false;
  memcpy(f, h, n);
  for (size_t k = 0; k < len; k++) f[n + k] = data[k] ^ mask[k & 3];
  return cli.write(f, n + len) == n + len;
}

static bool mandaJson(JsonDocument &d) {
  char s[STATO_MAX];
  size_t n = serializeJson(d, s, sizeof(s));
  return mandaFrame(0x1, s, n);
}

static bool leggiTutto(uint8_t *b, size_t n, uint32_t ms) {
  uint32_t t0 = millis();
  size_t preso = 0;
  while (preso < n) {
    if (!cli.connected()) return false;
    int a = cli.available();
    if (a > 0) {
      int r = cli.read(b + preso, min((size_t)a, n - preso));
      if (r > 0) preso += r;
    } else if (millis() - t0 > ms) {
      return false;
    } else {
      vTaskDelay(pdMS_TO_TICKS(2));
    }
  }
  return true;
}

// ---------------- messaggi ----------------
static void hello() {
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  char mac[18];
  snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  JsonDocument d;
  d["cmd"] = "dev_hello";
  d["mac"] = mac;
  d["type"] = NODE_PRINTER;
  d["channels"] = 0;
  d["key"] = chiave;
  mandaJson(d);
}

static void suMessaggio(const char *testo) {
  JsonDocument d;
  if (deserializeJson(d, testo)) return;
  const char *evt = d["evt"] | "";
  if (!strcmp(evt, "dev_status")) {
    bool abbinata = d["paired"] | false;
    const char *k = d["key"] | "";
    strlcpy(annuncioNome, abbinata ? (d["name"] | "") : "", sizeof(annuncioNome));
    if (abbinata && strlen(k) == 32) {
      idNodo = d["id"] | 0;
      statoSubito = true;
      if (strcmp(k, chiave)) {
        strlcpy(chiave, k, sizeof(chiave));
        chiaveCambiata = true;
      }
    } else {
      idNodo = 0;
      if (chiave[0]) {   // l'ESP rete non ci riconosce più (rimossa o registro azzerato): si torna "nuova"
        chiave[0] = 0;
        chiaveCambiata = true;
      }
    }
  } else if (!strcmp(evt, "dev_cmd")) {
    // valore a 16 bit: (ch << 8) | val, come cmdValue16() di protocol.h (la velocità arriva a 300)
    Comando c = {(uint16_t)(d["tag"] | 0), (uint8_t)(d["code"] | 0),
                 (uint16_t)(((d["ch"] | 0) << 8) | (d["val"] | 0))};
    if (c.code == CMD_UNPAIR) {
      chiave[0] = 0;
      chiaveCambiata = true;
      idNodo = 0;
      JsonDocument r;
      r["cmd"] = "dev_result";
      r["tag"] = c.tag;
      r["result"] = ACK_OK;
      mandaJson(r);
    } else if (xQueueSend(codaCmd, &c, 0) != pdTRUE) {
      JsonDocument r;
      r["cmd"] = "dev_result";
      r["tag"] = c.tag;
      r["result"] = ACK_ERR_ARG;
      mandaJson(r);
    }
  }
}

// Legge un frame se ce n'è uno. false = collegamento da chiudere
static bool leggiFrame() {
  if (!cli.available()) return cli.connected();
  uint8_t h[2];
  if (!leggiTutto(h, 2, 2000)) return false;
  uint8_t op = h[0] & 0x0F;
  size_t len = h[1] & 0x7F;
  if (len == 126) {
    uint8_t e[2];
    if (!leggiTutto(e, 2, 2000)) return false;
    len = (e[0] << 8) | e[1];
  } else if (len == 127) {
    return false;
  }
  if (h[1] & 0x80) {
    uint8_t m[4];
    if (!leggiTutto(m, 4, 2000)) return false;
  }
  if (len > 4096) return false;
  std::unique_ptr<char[]> buf(new char[len + 1]);
  if (len && !leggiTutto((uint8_t *)buf.get(), len, 3000)) return false;
  buf[len] = 0;
  ultimoRx = millis();
  if (op == 0x1) suMessaggio(buf.get());
  else if (op == 0x9) mandaFrame(0xA, buf.get(), len);   // ping -> pong
  else if (op == 0x8) return false;
  return true;
}

// Apre il WebSocket verso l'ESP rete (indirizzo con mDNS). true = collegato
static bool connetti() {
  IPAddress ip = MDNS.queryHost(RETE_HOST, 3000);
  if ((uint32_t)ip == 0) return false;
  if (!cli.connect(ip, 80, 3000)) return false;
  cli.setNoDelay(true);
  uint8_t k[16];
  esp_fill_random(k, 16);
  static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String b;
  for (int i = 0; i < 16; i += 3) {
    uint32_t v = k[i] << 16 | (i + 1 < 16 ? k[i + 1] << 8 : 0) | (i + 2 < 16 ? k[i + 2] : 0);
    b += T[(v >> 18) & 63];
    b += T[(v >> 12) & 63];
    b += i + 1 < 16 ? T[(v >> 6) & 63] : '=';
    b += i + 2 < 16 ? T[v & 63] : '=';
  }
  cli.print("GET /ws HTTP/1.1\r\nHost: " RETE_HOST ".local\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: " + b + "\r\nSec-WebSocket-Version: 13\r\n\r\n");
  String testa;
  uint32_t t0 = millis();
  while (!testa.endsWith("\r\n\r\n")) {
    if (millis() - t0 > 3000 || !cli.connected()) return false;
    if (cli.available()) testa += (char)cli.read();
    else vTaskDelay(pdMS_TO_TICKS(5));
  }
  return testa.startsWith("HTTP/1.1 101");
}

static void task(void *) {
  for (;;) {
    if (!reteCollegata()) { vTaskDelay(pdMS_TO_TICKS(2000)); continue; }
    if (!connetti()) {
      cli.stop();
      vTaskDelay(pdMS_TO_TICKS(10000));
      continue;
    }
    collegata = true;
    ultimoRx = millis();
    uint32_t ultimoHello = millis(), ultimoHb = millis(), ultimoPing = millis();
    hello();
    while (cli.connected() && reteCollegata()) {
      bool ok = true;
      for (int f = 0; f < 8 && ok && cli.available(); f++) ok = leggiFrame();
      if (!ok || !cli.connected()) break;
      uint32_t ora = millis();
      if (!idNodo && ora - ultimoHello > HELLO_MS) { hello(); ultimoHello = ora; }
      Esito e;
      while (xQueueReceive(codaEsiti, &e, 0) == pdTRUE) {
        JsonDocument r;
        r["cmd"] = "dev_result";
        r["tag"] = e.tag;
        r["result"] = e.res;
        mandaJson(r);
      }
      if (idNodo && extraNuovo) {
        char s[STATO_MAX];
        xSemaphoreTake(mutex, portMAX_DELAY);
        strlcpy(s, extra, sizeof(s));
        extraNuovo = false;
        xSemaphoreGive(mutex);
        if (!mandaFrame(0x1, s, strlen(s))) break;
      }
      if (idNodo && statoNuovo) {
        char s[STATO_MAX];
        xSemaphoreTake(mutex, portMAX_DELAY);
        strlcpy(s, stato, sizeof(s));
        statoNuovo = false;
        xSemaphoreGive(mutex);
        if (!mandaFrame(0x1, s, strlen(s))) break;
      }
      if (idNodo && ora - ultimoHb > HB_MS) {
        ultimoHb = ora;
        JsonDocument d;
        d["cmd"] = "dev_hb";
        d["rssi"] = WiFi.RSSI();
        mandaJson(d);
      }
      if (ora - ultimoPing > PING_MS) { ultimoPing = ora; mandaFrame(0x9, "", 0); }
      if (ora - ultimoRx > RX_TIMEOUT_MS) break;
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    cli.stop();
    collegata = false;
    idNodo = 0;
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
}

// ---------------- lato loop() ----------------
static void salvaChiave() {
  Preferences p;
  p.begin("enh", false);
  p.putString("chiave", chiave);
  p.end();
}

void enhAvvia() {
  Preferences p;
  p.begin("enh", true);
  strlcpy(chiave, p.getString("chiave", "").c_str(), sizeof(chiave));
  p.end();
  mutex = xSemaphoreCreateMutex();
  codaCmd = xQueueCreate(8, sizeof(Comando));
  codaEsiti = xQueueCreate(8, sizeof(Esito));
  xTaskCreate(task, "enh", 6144, nullptr, 1, nullptr);
}

static int decimi(float v) { return (int)lroundf(v * 10); }

// Esegue un comando dell'ESP rete; restituisce l'AckResult
static uint8_t esegui(const Comando &c) {
  switch (c.code) {
    case CMD_GET:
      statoSubito = true;
      return ACK_OK;
    case CMD_DIAG:
      diagSubito = true;
      return ACK_OK;
    case CMD_SPEED:
      if (c.val < 10 || c.val > 300) return ACK_ERR_ARG;
      return stampanteVelocita(c.val) ? ACK_OK : ACK_ERR_ARG;
    case CMD_PAUSE: {
      String e = c.val == 2 ? codaAvanti() : c.val ? stampaPausa() : stampaRiprendi();
      statoSubito = true;
      return e.length() ? ACK_ERR_ARG : ACK_OK;
    }
    default:
      return ACK_ERR_CMD;
  }
}

void enhPoll() {
  if (chiaveCambiata) {
    chiaveCambiata = false;
    salvaChiave();
  }
  Comando c;
  while (xQueueReceive(codaCmd, &c, 0) == pdTRUE) {
    Esito e = {c.tag, esegui(c)};
    xQueueSend(codaEsiti, &e, 0);
  }
  if (!idNodo) return;
  if (annRiavvio) {
    JsonDocument d;
    d["cmd"] = "dev_riavvio";
    d["perche"] = (const char *)annRiavvio;
    mettiExtra(d);
    annRiavvio = nullptr;
  }
  if (diagSubito) {   // rapporto di diagnosi: stato della stampante e ultime righe del diario della rete
    diagSubito = false;
    char b[360];   // nel JSON gli a capo diventano due caratteri: resta sotto STATO_MAX
    const StatoStampante &st = stampante();
    int n = diagInizio(b, sizeof(b));
    n += snprintf(b + n, sizeof(b) - n, "WiFi: \"%s\", %d dBm, canale %d\nUSB: %s, stampante %s%s%s\nStampa: %s\nDiario:", WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.channel(),
                  st.usb ? "collegata" : "NON COLLEGATA", st.risponde ? "risponde" : "NON RISPONDE",
                  st.attesa.length() ? ", in attesa di " : "", st.attesa.c_str(), stampaFaseNome(stampaStato().fase));
    String dt = diarioTesto();   // le ultime righe che ci stanno
    int resto = (int)sizeof(b) - n - 2;
    if (resto > 0) {
      int da = max(0, (int)dt.length() - resto);
      int a_capo = dt.indexOf('\n', da);
      if (da > 0 && a_capo >= 0) da = a_capo;
      n += snprintf(b + n, sizeof(b) - n, "%s%s", dt[da] == '\n' ? "" : "\n", dt.c_str() + da);
    }
    JsonDocument d;
    d["cmd"] = "dev_diag";
    d["testo"] = b;
    mettiExtra(d);
  }

  // Stato da mandare: subito se cambia qualcosa che si vede, altrimenti ogni 15 s (stampa) o 60 s (ferma)
  static String firma;
  static unsigned long ultimo = 0;
  const StatoStampante &st = stampante();
  const StatoStampa &sp = stampaStato();
  String f = String(stampaFaseNome(sp.fase == FS_RIPRENDE ? FS_STAMPA : sp.fase)) + "|" + sp.file + "|" + st.velocita + "|" + st.flusso + "|" + st.risponde +
             "|" + st.usb + "|" + st.attesa + "|" + codaQuanti() + (codaQuanti() ? codaVoce(0).nome : String(""));
  unsigned long ora = millis();
  unsigned long ogni = stampaInCorso() ? STATO_STAMPA_MS : STATO_FERMA_MS;
  if (!statoSubito && f == firma && ora - ultimo < ogni) return;
  statoSubito = false;
  firma = f;
  ultimo = ora;

  JsonDocument d;
  d["cmd"] = "dev_state";
  JsonObject s = d["stampa"].to<JsonObject>();
  // la ripresa dopo uno spegnimento della S2 per ESP-NOW Home è la stampa che continua
  s["fase"] = stampaFaseNome(sp.fase == FS_RIPRENDE ? FS_STAMPA : sp.fase);
  if (sp.fase != FS_NIENTE) {
    s["file"] = sp.file;
    s["pct"] = sp.byteTot ? (uint32_t)((uint64_t)sp.byteLetti * 1000 / sp.byteTot) : 0;
    s["sec"] = sp.secondi;
    if (sp.manca >= 0 && stampaInCorso()) s["manca"] = sp.manca;
    if (sp.fase == FS_ERRORE) s["errore"] = sp.errore;
  }
  if (st.attesa.length()) s["attesa"] = st.attesa;
  if (codaQuanti()) {
    s["prossimo"] = codaVoce(0).nome.substring(0, 60);   // l'ESP rete prende messaggi fino a 400 byte
    s["coda"] = codaQuanti();
  }
  if (!isnan(st.ugello)) s["u"] = decimi(st.ugello);
  if (!isnan(st.ugelloObj)) s["uo"] = decimi(st.ugelloObj);
  if (!isnan(st.piatto)) s["p"] = decimi(st.piatto);
  if (!isnan(st.piattoObj)) s["po"] = decimi(st.piattoObj);
  if (st.velocita >= 0) s["vel"] = st.velocita;
  if (st.flusso >= 0) s["flu"] = st.flusso;
  s["ok"] = st.risponde;
  s["usb"] = st.usb;
  xSemaphoreTake(mutex, portMAX_DELAY);
  serializeJson(d, stato, sizeof(stato));
  statoNuovo = true;
  xSemaphoreGive(mutex);
}
