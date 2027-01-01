#include "schermo.h"
#include "ancs.h"
#include "font_data.h"
#include "emoji_data.h"
#include <Arduino.h>
#include <Wire.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_heap_caps.h>
#include <map>
#include <Preferences.h>

// ---- pin ----
#define PIN_LUCE   38
#define PIN_CS     39   // SPI a 9 bit dei comandi d'avvio
#define PIN_SCK    48
#define PIN_SDA_LCD 47
#define PIN_DE     18
#define PIN_VSYNC  17
#define PIN_HSYNC  16
#define PIN_PCLK   21
#define PIN_T_SDA  19   // tocco GT911
#define PIN_T_SCL  45
// bit 0-15 del colore RGB565 (little endian, come lo disegna LVGL): blu 0-4, verde 5-10, rosso 11-15
static const int8_t DATI[16] = {4, 5, 6, 7, 15, 8, 20, 3, 46, 9, 10, 11, 12, 13, 14, 0};

#define RIGHE_BUF  40   // righe per buffer di disegno (due, in RAM interna)
#define RIGHE_BUF_BT 16 // con il Bluetooth acceso (ancs.cpp): la pila e il WiFi non ci starebbero

static esp_lcd_panel_handle_t pannello;
static lv_display_t* disp;
static uint8_t gtAddr = 0;

// ============================================================
// ST7701S: sequenza d'avvio (la "1" di ESPHome, più BK0 e CD 00 della configurazione di hmi_sala)
// ============================================================
static void spi9(uint16_t v) {  // modo 3: clock a riposo alto, il dato si legge sul fronte di salita
  digitalWrite(PIN_CS, LOW);
  for (int b = 8; b >= 0; b--) {
    digitalWrite(PIN_SCK, LOW);
    digitalWrite(PIN_SDA_LCD, (v >> b) & 1);
    delayMicroseconds(1);
    digitalWrite(PIN_SCK, HIGH);
    delayMicroseconds(1);
  }
  digitalWrite(PIN_CS, HIGH);
}
static void cmd(uint8_t c, std::initializer_list<uint8_t> dati = {}) {
  spi9(c);
  for (uint8_t d : dati) spi9(0x100 | d);
}

static void st7701Avvio() {
  pinMode(PIN_CS, OUTPUT);
  pinMode(PIN_SCK, OUTPUT);
  pinMode(PIN_SDA_LCD, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  digitalWrite(PIN_SCK, HIGH);
  cmd(0x01);  // reset software
  delay(120);
  cmd(0xFF, {0x77, 0x01, 0x00, 0x00, 0x10});
  cmd(0xC0, {0x3B, 0x00});
  cmd(0xC1, {0x0D, 0x02});
  cmd(0xC2, {0x31, 0x05});
  cmd(0xCD, {0x08});
  cmd(0xB0, {0x00, 0x11, 0x18, 0x0E, 0x11, 0x06, 0x07, 0x08, 0x07, 0x22, 0x04, 0x12, 0x0F, 0xAA, 0x31, 0x18});
  cmd(0xB1, {0x00, 0x11, 0x19, 0x0E, 0x12, 0x07, 0x08, 0x08, 0x08, 0x22, 0x04, 0x11, 0x11, 0xA9, 0x32, 0x18});
  cmd(0xFF, {0x77, 0x01, 0x00, 0x00, 0x11});
  cmd(0xB0, {0x60});
  cmd(0xB1, {0x32});
  cmd(0xB2, {0x07});
  cmd(0xB3, {0x80});
  cmd(0xB5, {0x49});
  cmd(0xB7, {0x85});
  cmd(0xB8, {0x21});
  cmd(0xC1, {0x78});
  cmd(0xC2, {0x78});
  cmd(0xE0, {0x00, 0x1B, 0x02});
  cmd(0xE1, {0x08, 0xA0, 0x00, 0x00, 0x07, 0xA0, 0x00, 0x00, 0x00, 0x44, 0x44});
  cmd(0xE2, {0x11, 0x11, 0x44, 0x44, 0xED, 0xA0, 0x00, 0x00, 0xEC, 0xA0, 0x00, 0x00});
  cmd(0xE3, {0x00, 0x00, 0x11, 0x11});
  cmd(0xE4, {0x44, 0x44});
  cmd(0xE5, {0x0A, 0xE9, 0xD8, 0xA0, 0x0C, 0xEB, 0xD8, 0xA0, 0x0E, 0xED, 0xD8, 0xA0, 0x10, 0xEF, 0xD8, 0xA0});
  cmd(0xE6, {0x00, 0x00, 0x11, 0x11});
  cmd(0xE7, {0x44, 0x44});
  cmd(0xE8, {0x09, 0xE8, 0xD8, 0xA0, 0x0B, 0xEA, 0xD8, 0xA0, 0x0D, 0xEC, 0xD8, 0xA0, 0x0F, 0xEE, 0xD8, 0xA0});
  cmd(0xEB, {0x02, 0x00, 0xE4, 0xE4, 0x88, 0x00, 0x40});
  cmd(0xEC, {0x3C, 0x00});
  cmd(0xED, {0xAB, 0x89, 0x76, 0x54, 0x02, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x20, 0x45, 0x67, 0x98, 0xBA});
  cmd(0xFF, {0x77, 0x01, 0x00, 0x00, 0x13});
  cmd(0xE5, {0xE4});
  cmd(0x3A, {0x60});
  cmd(0xFF, {0x77, 0x01, 0x00, 0x00, 0x10});  // da hmi_sala: BK0 e "MDT" spento
  cmd(0xCD, {0x00});
  cmd(0xC7, {0x00});  // senza specchio orizzontale
  cmd(0x36, {0x00});  // RGB, senza specchio verticale
  cmd(0x20);          // colori non invertiti
  cmd(0x11);          // fuori dal sonno
  delay(120);
  cmd(0x29);          // acceso
  delay(10);
}

// ============================================================
// LVGL
// ============================================================
static void disegna(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  // il bus RGB legge dal frame buffer in PSRAM: qui è solo una copia
  esp_lcd_panel_draw_bitmap(pannello, a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);
  lv_display_flush_ready(d);
}

// Orientamento: lo fa il driver RGB nella copia dal buffer di LVGL al frame buffer (esp_lcd swap_xy + mirror;
// lo schermo è quadrato, la risoluzione per LVGL non cambia). 90° = swap + specchio X: il punto (x, y) finisce
// in colonna 479 - y, riga x (giro orario); 270° = swap + specchio Y. A 90°/270° la copia va pixel per pixel:
// un po' più lenta, ma solo sulle parti che cambiano.
static int rotazione = SCHERMO_180 ? 180 : 0;

void schermoRuota(int gradi) {
  if (gradi != 90 && gradi != 180 && gradi != 270) gradi = 0;
  rotazione = gradi;
  if (!pannello) return;
  esp_lcd_panel_swap_xy(pannello, gradi == 90 || gradi == 270);
  esp_lcd_panel_mirror(pannello, gradi == 90 || gradi == 180, gradi == 180 || gradi == 270);
  if (disp) lv_obj_invalidate(lv_display_get_screen_active(disp));   // tutto da ridisegnare nel nuovo verso
  if (disp) lv_obj_invalidate(lv_display_get_layer_top(disp));
}

static bool gtLeggi(uint16_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(gtAddr);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)gtAddr, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
static void gtScrivi(uint16_t reg, uint8_t v) {
  Wire.beginTransmission(gtAddr);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  Wire.write(v);
  Wire.endTransmission();
}

static void tocco(lv_indev_t*, lv_indev_data_t* data) {
  static int16_t x = 0, y = 0;
  static bool giu = false;
  uint8_t st;
  if (gtAddr && gtLeggi(0x814E, &st, 1) && (st & 0x80)) {
    uint8_t p[4];
    giu = (st & 0x0F) && gtLeggi(0x8150, p, 4);
    if (giu) {
      x = p[0] | (p[1] << 8);
      y = p[2] | (p[3] << 8);
    }
    gtScrivi(0x814E, 0);
  }
  int16_t px = constrain(x, 0, SCHERMO_L - 1), py = constrain(y, 0, SCHERMO_A - 1);
  // il tocco gira con l'immagine: il contrario di quello che fa la copia verso il frame buffer (schermoRuota)
  switch (rotazione) {
    case 90:  data->point.x = py;                 data->point.y = SCHERMO_L - 1 - px; break;
    case 180: data->point.x = SCHERMO_L - 1 - px; data->point.y = SCHERMO_A - 1 - py; break;
    case 270: data->point.x = SCHERMO_A - 1 - py; data->point.y = px;                 break;
    default:  data->point.x = px;                 data->point.y = py;                 break;
  }
  data->state = giu ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static uint32_t tick() { return millis(); }

#if LV_USE_LOG
static void logLv(lv_log_level_t, const char* buf) { Serial.print(buf); }
#endif

// ============================================================
// Retroilluminazione
// ============================================================
static int luceOra = 0, luceVoluta = 0;

void schermoLuce(int pct) { luceVoluta = constrain(pct, 0, 100); }
void schermoSpegni() { luceVoluta = luceOra = 0; ledcWrite(PIN_LUCE, 0); }  // subito, senza dissolvenza

static const uint32_t LUCE_MIN = 25;  // su 1023

static void luceApplica() {
  if (luceOra == luceVoluta) return;
  static uint32_t t = 0;
  if (millis() - t < 15) return;
  t = millis();
  luceOra += luceVoluta > luceOra ? std::min(5, luceVoluta - luceOra) : -std::min(5, luceOra - luceVoluta);
  // curva: a occhio la luminosità non è lineare, così i valori bassi restano usabili; da 1 % c'è sempre un
  // minimo visibile (con la sola curva il 10 % era 1/100 del massimo, praticamente nero)
  ledcWrite(PIN_LUCE, luceOra ? LUCE_MIN + (uint32_t)(luceOra * luceOra * (1023UL - LUCE_MIN) / 10000) : 0);
}

// ============================================================
void schermoBegin() {
  ledcAttach(PIN_LUCE, 100, 10);  // 100 Hz come ESPHome: con 5 kHz il driver della retroilluminazione non segue
                                  // (100 % ok, valori intermedi spenti o a scatti)
  ledcWrite(PIN_LUCE, 0);
  st7701Avvio();

  esp_lcd_rgb_panel_config_t c = {};
  c.clk_src = LCD_CLK_SRC_PLL160M;
  c.timings.pclk_hz = 12 * 1000 * 1000;
  c.timings.h_res = SCHERMO_L;
  c.timings.v_res = SCHERMO_A;
  c.timings.hsync_pulse_width = 8;
  c.timings.hsync_front_porch = 10;
  c.timings.hsync_back_porch = 20;
  c.timings.vsync_pulse_width = 8;
  c.timings.vsync_front_porch = 10;
  c.timings.vsync_back_porch = 10;
  c.data_width = 16;
  c.in_color_format = LCD_COLOR_FMT_RGB565;
  c.out_color_format = LCD_COLOR_FMT_RGB565;
  c.num_fbs = 1;
  c.bounce_buffer_size_px = SCHERMO_L * 10;  // il DMA legge da RAM interna: niente righe storte quando lavora il WiFi
  c.hsync_gpio_num = (gpio_num_t)PIN_HSYNC;
  c.vsync_gpio_num = (gpio_num_t)PIN_VSYNC;
  c.de_gpio_num = (gpio_num_t)PIN_DE;
  c.pclk_gpio_num = (gpio_num_t)PIN_PCLK;
  c.disp_gpio_num = GPIO_NUM_NC;
  for (int i = 0; i < 16; i++) c.data_gpio_nums[i] = (gpio_num_t)DATI[i];
  c.flags.fb_in_psram = 1;
  esp_err_t e = esp_lcd_new_rgb_panel(&c, &pannello);
  if (e != ESP_OK) Serial.printf("Schermo: errore %s\n", esp_err_to_name(e));
  esp_lcd_panel_reset(pannello);
  esp_lcd_panel_init(pannello);
  // orientamento di serie (poi quello delle impostazioni, da setup()): l'immagine gira nella copia verso il frame
  // buffer, il tocco in tocco()
  schermoRuota(rotazione);

  // tocco GT911: l'indirizzo dipende da come si è avviato (0x5D o 0x14)
  Wire.begin(PIN_T_SDA, PIN_T_SCL, 400000);
  for (int t = 0; t < 3 && !gtAddr; t++) {   // 3 prove: appena acceso il GT911 può non rispondere ancora
    if (t) delay(200);
    for (uint8_t a : {0x5D, 0x14}) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) { gtAddr = a; break; }
    }
  }
  Serial.printf("Tocco GT911: %s\n", gtAddr ? (gtAddr == 0x5D ? "0x5D" : "0x14") : "non trovato");

  lv_init();
#if LV_USE_LOG
  lv_log_register_print_cb(logLv);
#endif
  lv_tick_set_cb(tick);
  disp = lv_display_create(SCHERMO_L, SCHERMO_A);
  // con "Abbina il telefono" acceso servono ~46 KB di RAM interna in più: buffer più bassi (si disegna a strisce)
  bool bt = ancsPartira();
  size_t n = SCHERMO_L * (bt ? RIGHE_BUF_BT : RIGHE_BUF) * 2;
  void* b1 = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  void* b2 = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_display_set_buffers(disp, b1, b2, n, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, disegna);
  lv_indev_t* in = lv_indev_create();
  lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(in, tocco);
}

void schermoPoll() {
  lv_timer_handler();
  luceApplica();
}

// Mentre si scrive la flash la PSRAM del frame buffer non si legge: il DMA dello schermo perde il passo e l'immagine
// resta spostata (righe ripetute, a strisce). Questo la rimette in passo al prossimo VSYNC: dopo ogni scrittura
// dell'OTA e comunque ogni secondo (salvataggi nella NVS).
uint8_t schermoTocco() { return gtAddr; }
void schermoRiallinea() { if (pannello) esp_lcd_rgb_panel_restart(pannello); }

uint32_t schermoInattivo() { return lv_display_get_inactive_time(disp); }
void schermoSveglia() { lv_display_trigger_activity(disp); }

// ============================================================
// Caratteri: i testi usano le icone come riserva (un'icona MDI si può scrivere dentro un testo), le icone le
// emoji (calendari, nomi), le emoji i simboli di DejaVu (frecce, matematica... che Nunito non ha: testi dello
// storico e dei calendari), i simboli quelli di LVGL (tastiera)
// ============================================================
static const lv_font_t* simboli(int px) {
  static std::map<int, lv_font_t*> f;
  lv_font_t*& p = f[px];
  if (!p) {
    p = lv_tiny_ttf_create_data_ex(FONT_SIMBOLI, sizeof(FONT_SIMBOLI), px, LV_FONT_KERNING_NONE, 16);
    p->fallback = px >= 18 ? &lv_font_montserrat_20 : &lv_font_montserrat_14;
  }
  return p;
}

static const lv_font_t* emoji(int px) {
  static std::map<int, lv_font_t*> f;
  lv_font_t*& p = f[px];
  if (!p) {
    p = lv_tiny_ttf_create_data_ex(FONT_EMOJI, sizeof(FONT_EMOJI), px, LV_FONT_KERNING_NONE, 16);
    p->fallback = simboli(px);
  }
  return p;
}

const lv_font_t* icone(int px) {
  static std::map<int, lv_font_t*> f;
  lv_font_t*& p = f[px];
  if (!p) {
    p = lv_tiny_ttf_create_data_ex(FONT_ICONE, sizeof(FONT_ICONE), px, LV_FONT_KERNING_NONE, 32);
    p->fallback = emoji(px);
  }
  return p;
}

const lv_font_t* testo(int px) {
  static std::map<int, lv_font_t*> f;
  lv_font_t*& p = f[px];
  if (!p) {
    p = lv_tiny_ttf_create_data_ex(FONT_TESTO, sizeof(FONT_TESTO), px, LV_FONT_KERNING_NORMAL, 96);
    p->fallback = icone(px);
  }
  return p;
}
