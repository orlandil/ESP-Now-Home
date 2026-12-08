#include "foto.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <jpeg_decoder.h>
#include <freertos/semphr.h>

#define FOTO_OGNI_MS  250            // senza diretta: una foto dopo l'altra (3-4 al secondo)
#define DIRETTA_RIPROVA_MS 15000     // diretta occupata (la guarda già qualcun altro): si riprova dopo
#define FOTO_MAX      (400 * 1024)   // JPEG più grande: si rifiuta
#define FOTO_MAX_PX   (800 * 600)    // pixel dopo la riduzione (RGB565 in PSRAM)

static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static std::string url;              // protetto da mtx
static uint32_t generazione = 0;     // cambia a ogni fotoApri: una foto vecchia non si mostra
static lv_image_dsc_t dsc[2];
static uint8_t* pix[2];
static volatile int pronta = -1;     // buffer appena decodificato, da mostrare
static int mostrata = -1;            // buffer che LVGL sta usando
static char errore[48] = "";

static bool scarica(const std::string& u, uint8_t* jpg, size_t& len) {
  HTTPClient h;
  h.setTimeout(5000);
  h.setConnectTimeout(3000);
  if (!h.begin(u.c_str())) { strlcpy(errore, "indirizzo non valido", sizeof(errore)); return false; }
  int c = h.GET();
  if (c != 200) {
    snprintf(errore, sizeof(errore), c < 0 ? "telecamera non raggiungibile" : "la telecamera ha risposto %d", c);
    h.end();
    return false;
  }
  int tot = h.getSize();
  WiFiClient* s = h.getStreamPtr();
  len = 0;
  uint32_t t0 = millis();
  while ((tot < 0 || (int)len < tot) && len < FOTO_MAX && millis() - t0 < 8000) {
    int a = s->available();
    if (!a) {
      if (!s->connected()) break;
      delay(2);
      continue;
    }
    len += s->read(jpg + len, std::min((size_t)a, FOTO_MAX - len));
  }
  h.end();
  if (len < 4 || jpg[0] != 0xFF || jpg[1] != 0xD8) { strlcpy(errore, "foto non valida", sizeof(errore)); return false; }
  return true;
}

static bool decodifica(uint8_t* jpg, size_t len, int b) {
  esp_jpeg_image_cfg_t c = {};
  c.indata = jpg;
  c.indata_size = len;
  c.out_format = JPEG_IMAGE_FORMAT_RGB565;
  esp_jpeg_image_output_t info;
  if (esp_jpeg_get_image_info(&c, &info) != ESP_OK) { strlcpy(errore, "foto non leggibile", sizeof(errore)); return false; }
  // riduzione: la più piccola che sta nello schermo con il lato lungo, senza scendere sotto la metà
  int sc = 0;
  while (sc < 3 && ((info.width >> sc) > 480 * 1.2 || (uint32_t)(info.width >> sc) * (info.height >> sc) > FOTO_MAX_PX)) sc++;
  c.out_scale = (esp_jpeg_image_scale_t)sc;
  c.outbuf = pix[b];
  c.outbuf_size = FOTO_MAX_PX * 2;
  if (esp_jpeg_decode(&c, &info) != ESP_OK) { strlcpy(errore, "foto non leggibile", sizeof(errore)); return false; }
  lv_image_dsc_t& d = dsc[b];
  d = {};
  d.header.magic = LV_IMAGE_HEADER_MAGIC;
  d.header.cf = LV_COLOR_FORMAT_RGB565;
  d.header.w = info.width;
  d.header.h = info.height;
  d.header.stride = info.width * 2;
  d.data = pix[b];
  d.data_size = info.width * info.height * 2;
  return true;
}

// ---------------- diretta MJPEG (porta 81 delle nostre telecamere) ----------------
// http://ip/foto.jpg?k=... -> host "ip" e percorso "/stream?k=..." ("" se non è una nostra telecamera)
static bool urlDiretta(const std::string& u, std::string& host, std::string& percorso) {
  size_t p = u.find("/foto.jpg");
  if (u.rfind("http://", 0) != 0 || p == std::string::npos) return false;
  host = u.substr(7, p - 7);
  if (host.empty() || host.find(':') != std::string::npos) return false;
  percorso = "/stream" + u.substr(p + 9);
  return true;
}

// lettura del corpo HTTP con il suo buffer, anche "chunked" (la telecamera manda la diretta così)
struct Flusso {
  WiFiClient c;
  uint8_t buf[2048];
  int pos = 0, len = 0;
  bool chunked = false;
  long resto = 0;   // byte rimasti nel pezzo "chunked" in corso
  int grezzo(uint32_t fino) {
    while (pos >= len) {
      int a = c.available();
      if (!a) {
        if (!c.connected() || (int32_t)(millis() - fino) >= 0) return -1;
        delay(2);
        continue;
      }
      len = c.read(buf, std::min(a, (int)sizeof(buf)));
      pos = 0;
      if (len <= 0) len = 0;
    }
    return buf[pos++];
  }
  bool rigaGrezza(char* b, size_t n, uint32_t fino) {
    size_t i = 0;
    for (;;) {
      int ch = grezzo(fino);
      if (ch < 0) return false;
      if (ch == '\n') break;
      if (ch != '\r' && i < n - 1) b[i++] = ch;
    }
    b[i] = 0;
    return true;
  }
  int byte(uint32_t fino) {
    if (!chunked) return grezzo(fino);
    if (resto == 0) {
      char l[20];
      if (!rigaGrezza(l, sizeof(l), fino)) return -1;
      if (!l[0] && !rigaGrezza(l, sizeof(l), fino)) return -1;   // "\r\n" in fondo al pezzo precedente
      resto = strtol(l, nullptr, 16);
      if (resto <= 0) return -1;
    }
    int ch = grezzo(fino);
    if (ch >= 0) resto--;
    return ch;
  }
  bool riga(char* b, size_t n, uint32_t fino) {
    size_t i = 0;
    for (;;) {
      int ch = byte(fino);
      if (ch < 0) return false;
      if (ch == '\n') break;
      if (ch != '\r' && i < n - 1) b[i++] = ch;
    }
    b[i] = 0;
    return true;
  }
};

static bool stessaFoto(uint32_t gen) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = gen == generazione && !url.empty();
  xSemaphoreGive(mtx);
  return ok;
}

// mette la foto decodificata in un buffer libero, se c'è (altrimenti la foto si salta)
static void consegna(uint8_t* jpg, size_t len, uint32_t gen) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  int libero = (mostrata == 0) ? 1 : 0;   // mai quello che LVGL sta disegnando
  bool attesa = pronta >= 0;              // l'altro aspetta ancora di essere mostrato
  xSemaphoreGive(mtx);
  if (attesa || !decodifica(jpg, len, libero)) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (gen == generazione && mostrata != libero) { pronta = libero; errore[0] = 0; }
  xSemaphoreGive(mtx);
}

// guarda la diretta finché la finestra resta aperta; false = non disponibile (si passa alle foto singole)
static bool diretta(const std::string& u, uint32_t gen, uint8_t* jpg) {
  std::string host, percorso;
  if (!urlDiretta(u, host, percorso)) return false;
  static Flusso f;   // 2 KB di buffer: non sullo stack del task
  f.pos = f.len = 0;
  f.resto = 0;
  f.chunked = false;
  if (!f.c.connect(host.c_str(), 81, 3000)) return false;
  f.c.setNoDelay(true);
  f.c.printf("GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", percorso.c_str(), host.c_str());
  char r[128];
  bool ok = f.rigaGrezza(r, sizeof(r), millis() + 5000) && strstr(r, " 200");
  while (ok) {   // intestazioni della risposta
    if (!f.rigaGrezza(r, sizeof(r), millis() + 5000)) { ok = false; break; }
    if (!r[0]) break;
    if (!strncasecmp(r, "Transfer-Encoding:", 18) && strcasestr(r, "chunked")) f.chunked = true;
  }
  if (!ok) { f.c.stop(); return false; }
  int foto = 0;
  while (stessaFoto(gen)) {
    long n = -1;
    bool letta = false;
    for (;;) {   // "--enhframe", Content-Type, Content-Length, riga vuota, poi il JPEG
      if (!f.riga(r, sizeof(r), millis() + 5000)) break;
      if (!strncasecmp(r, "Content-Length:", 15)) n = atol(r + 15);
      else if (!r[0] && n > 0) { letta = true; break; }
    }
    if (!letta || n > (long)FOTO_MAX) break;
    uint32_t fino = millis() + 5000;
    long i = 0;
    for (; i < n; i++) {
      int ch = f.byte(fino);
      if (ch < 0) break;
      jpg[i] = ch;
    }
    if (i < n) break;
    foto++;
    if (jpg[0] == 0xFF && jpg[1] == 0xD8) consegna(jpg, n, gen);
  }
  f.c.stop();
  return foto > 0;   // si è vista almeno una foto: se la finestra è ancora aperta si ricollega
}

static void fotoTask(void*) {
  uint8_t* jpg = (uint8_t*)ps_malloc(FOTO_MAX);
  uint32_t direttaNo = 0, genNo = 0;   // quando la diretta non è riuscita (per riprovare dopo un po')
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(FOTO_OGNI_MS));
    xSemaphoreTake(mtx, portMAX_DELAY);
    std::string u = url;
    uint32_t gen = generazione;
    xSemaphoreGive(mtx);
    if (u.empty() || !jpg || WiFi.status() != WL_CONNECTED) continue;
    if (gen != genNo || millis() - direttaNo > DIRETTA_RIPROVA_MS) {
      if (diretta(u, gen, jpg)) continue;
      direttaNo = millis();
      genNo = gen;
      if (!stessaFoto(gen)) continue;
    }
    size_t len;
    if (scarica(u, jpg, len)) consegna(jpg, len, gen);
  }
}

void fotoBegin() {
  mtx = xSemaphoreCreateMutex();
  for (int i = 0; i < 2; i++) pix[i] = (uint8_t*)ps_malloc(FOTO_MAX_PX * 2);
  xTaskCreatePinnedToCore(fotoTask, "foto", 8192, nullptr, 1, &task, 0);
}

void fotoApri(const std::string& u) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  url = u;
  generazione++;
  pronta = -1;
  if (u.empty()) mostrata = -1;
  strlcpy(errore, u.empty() ? "" : "carico la foto...", sizeof(errore));
  xSemaphoreGive(mtx);
  if (!u.empty()) xTaskNotifyGive(task);
}

const lv_image_dsc_t* fotoNuova() {
  const lv_image_dsc_t* r = nullptr;
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (pronta >= 0) {
    mostrata = pronta;
    pronta = -1;
    r = &dsc[mostrata];
  }
  xSemaphoreGive(mtx);
  if (r) lv_image_cache_drop(r);
  return r;
}

const char* fotoErrore() { return errore; }
