// ESP-NOW Home — prova della scheda ESP32-CAM (AI-Thinker) prima di usarla come telecamera.
//
// Controlla PSRAM, camera e microSD e scrive il risultato sul monitor seriale (115200).
// Poi accende una rete WiFi "ESP32-CAM-Prova" (password "provacam"): collegati dal telefono e apri
// http://192.168.4.1 per vedere la foto aggiornata ogni secondo. Il tasto in pagina accende il flash.
//
// Caricamento con la basetta ESP32-CAM-MB: pio run -e camera_test -t upload, poi pio device monitor -e camera_test
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <SD_MMC.h>
#include "esp_camera.h"

// Pin della AI-Thinker ESP32-CAM
#define PWDN_GPIO_NUM  32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM  0
#define SIOD_GPIO_NUM  26
#define SIOC_GPIO_NUM  27
#define Y9_GPIO_NUM    35
#define Y8_GPIO_NUM    34
#define Y7_GPIO_NUM    39
#define Y6_GPIO_NUM    36
#define Y5_GPIO_NUM    21
#define Y4_GPIO_NUM    19
#define Y3_GPIO_NUM    18
#define Y2_GPIO_NUM    5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM  23
#define PCLK_GPIO_NUM  22
#define FLASH_LED      4

static WebServer server(80);
static bool camOk = false, sdOk = false;
static String report;

static void line(const String& s) {
  Serial.println(s);
  report += s + "\n";
}

static void testPsram() {
  if (psramFound()) line("PSRAM: OK, " + String(ESP.getPsramSize() / 1024) + " KB");
  else line("PSRAM: NON TROVATA (senza PSRAM solo foto piccole)");
}

// Prova della camera: avvio con i pin dell'AI-Thinker (SVGA con PSRAM, QVGA senza), modello del sensore, una foto.
// Il risultato va nella pagina di prova (line()).
static void testCamera() {
  camera_config_t c = {};
  c.pin_pwdn = PWDN_GPIO_NUM;
  c.pin_reset = RESET_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM;
  c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_d6 = Y8_GPIO_NUM;
  c.pin_d5 = Y7_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;
  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d2 = Y4_GPIO_NUM;
  c.pin_d1 = Y3_GPIO_NUM;
  c.pin_d0 = Y2_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM;
  c.pin_href = HREF_GPIO_NUM;
  c.pin_pclk = PCLK_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.ledc_timer = LEDC_TIMER_0;
  c.ledc_channel = LEDC_CHANNEL_0;
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = psramFound() ? FRAMESIZE_SVGA : FRAMESIZE_QVGA;  // 800x600 o 320x240
  c.jpeg_quality = 12;
  c.fb_count = psramFound() ? 2 : 1;
  c.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    line("CAMERA: ERRORE all'avvio (0x" + String(err, HEX) + "): cavetto flat inserito bene? camera rotta?");
    return;
  }
  sensor_t* s = esp_camera_sensor_get();
  String model = s->id.PID == OV2640_PID ? "OV2640" : s->id.PID == OV5640_PID ? "OV5640"
               : s->id.PID == OV3660_PID ? "OV3660" : "sconosciuto (PID 0x" + String(s->id.PID, HEX) + ")";
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    line("CAMERA: " + model + " trovata, ma la foto non arriva");
    return;
  }
  line("CAMERA: OK, " + model + ", foto " + String(fb->width) + "x" + String(fb->height) + " (" +
       String(fb->len / 1024) + " KB)");
  esp_camera_fb_return(fb);
  camOk = true;
}

static void testSd() {
  // modalità a 1 bit: non usa il GPIO4 (flash)
  if (!SD_MMC.begin("/sdcard", true)) {
    line("MICROSD: non trovata (nessuna scheda inserita, o lettore guasto)");
    return;
  }
  uint64_t mb = SD_MMC.cardSize() / (1024 * 1024);
  File f = SD_MMC.open("/prova.txt", FILE_WRITE);
  bool w = f && f.print("ESP-NOW Home: prova microSD") > 0;
  if (f) f.close();
  f = SD_MMC.open("/prova.txt");
  bool r = f && f.readString() == "ESP-NOW Home: prova microSD";
  if (f) f.close();
  SD_MMC.remove("/prova.txt");
  if (w && r) {
    line("MICROSD: OK, " + String((uint32_t)mb) + " MB, lettura e scrittura riuscite");
    sdOk = true;
  } else {
    line("MICROSD: trovata (" + String((uint32_t)mb) + " MB) ma " + (w ? "la lettura" : "la scrittura") + " fallisce");
  }
  SD_MMC.end();  // libera i pin
}

static void handleRoot() {
  String html =
      "<!DOCTYPE html><html lang=it><meta charset=utf-8><meta name=viewport content='width=device-width'>"
      "<title>Prova ESP32-CAM</title><body style='font-family:sans-serif;background:#111;color:#eee;margin:12px'>"
      "<h2>Prova ESP32-CAM</h2><pre>" + report + "</pre>"
      "<img id=f style='width:100%;max-width:800px;border-radius:8px' src='/foto.jpg'>"
      "<p><button onclick=\"fetch('/flash')\" style='font-size:18px;padding:10px'>Flash acceso/spento</button></p>"
      "<script>const f=document.getElementById('f');f.onload=f.onerror=()=>setTimeout(()=>f.src='/foto.jpg?'+Date.now(),1000)"
      "</script></body></html>";
  server.send(200, "text/html; charset=utf-8", html);
}

static void handlePhoto() {
  if (!camOk) { server.send(503, "text/plain", "camera non funzionante"); return; }
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { server.send(503, "text/plain", "foto non riuscita"); return; }
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "image/jpeg", (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);
}

static void handleFlash() {
  static bool on = false;
  on = !on;
  digitalWrite(FLASH_LED, on);
  server.send(200, "text/plain", on ? "acceso" : "spento");
}

void setup() {
  pinMode(FLASH_LED, OUTPUT);
  digitalWrite(FLASH_LED, LOW);
  Serial.begin(115200);
  delay(500);
  line("\n=== Prova ESP32-CAM ===");
  line("Chip: " + String(ESP.getChipModel()) + " rev " + String(ESP.getChipRevision()) + ", flash " +
       String(ESP.getFlashChipSize() / (1024 * 1024)) + " MB");
  testPsram();
  testSd();       // prima della camera: SD_MMC e camera condividono alcune risorse all'avvio
  testCamera();
  line(camOk ? "RISULTATO: la scheda si può usare come telecamera" : "RISULTATO: la camera non funziona");

  WiFi.softAP("ESP32-CAM-Prova", "provacam");
  line("WiFi \"ESP32-CAM-Prova\" (password provacam) -> http://" + WiFi.softAPIP().toString());
  server.on("/", handleRoot);
  server.on("/foto.jpg", handlePhoto);
  server.on("/flash", handleFlash);
  server.begin();
}

void loop() {
  server.handleClient();
  delay(2);
}
