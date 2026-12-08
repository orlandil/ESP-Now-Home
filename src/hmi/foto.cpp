#include "foto.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <jpeg_decoder.h>
#include <freertos/semphr.h>

#define FOTO_OGNI_MS  2000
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

static void fotoTask(void*) {
  uint8_t* jpg = (uint8_t*)ps_malloc(FOTO_MAX);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(FOTO_OGNI_MS));
    xSemaphoreTake(mtx, portMAX_DELAY);
    std::string u = url;
    uint32_t gen = generazione;
    int libero = (mostrata == 0) ? 1 : 0;   // mai quello che LVGL sta disegnando
    bool attesa = pronta >= 0;              // l'altro aspetta ancora di essere mostrato: niente buffer libero
    xSemaphoreGive(mtx);
    if (u.empty() || !jpg || attesa || WiFi.status() != WL_CONNECTED) continue;
    size_t len;
    if (!scarica(u, jpg, len) || !decodifica(jpg, len, libero)) continue;
    xSemaphoreTake(mtx, portMAX_DELAY);
    if (gen == generazione && mostrata != libero) { pronta = libero; errore[0] = 0; }
    xSemaphoreGive(mtx);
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
