// Telecamera — rilevamento del movimento confrontando le foto (niente intelligenza artificiale).
//
// Ogni MOV_PERIODO_MS la foto JPEG viene decodificata a 1/8 (il decodificatore usa solo i coefficienti DC: veloce),
// ridotta a una griglia fissa di 40x30 celle in bianco e nero e confrontata con lo "sfondo" (media lenta delle foto
// precedenti). Una cella è cambiata se differisce dallo sfondo più della soglia, dopo aver tolto la variazione di
// luminosità di tutta l'immagine (esposizione automatica, nuvole). Se cambia di colpo tutta l'immagine (luce accesa
// o spenta) lo sfondo riparte da capo senza dare l'allarme.
// Movimento = percentuale di celle cambiate (solo nella zona scelta) sopra la soglia per MOV_DI_FILA controlli.
// Allora parte una raffica: foto in /AAAAMMGG/EV/HHMMSS/NNN.jpg (NNN = 000, 001, ...) finché il movimento continua e
// per mcfg.durata secondi dopo l'ultimo (massimo MOV_RAFFICA_MAX_S). L'ESP rete riceve movimento sì/no (enhMovimento).
// Sfondo: le celle ferme si aggiornano in fretta (1/8), quelle cambiate piano (1/64): un oggetto lasciato lì
// entra nello sfondo in circa mezzo minuto.
// Gira nel task dell'archivio (stesse foto, nessuna scrittura contemporanea sulla microSD).
#include "camera.h"
#include <SD_MMC.h>
#include <time.h>
#include <atomic>
#include <esp_heap_caps.h>
#include "jpeg_decoder.h"

#define GW 40
#define GH 30
#define MOV_PERIODO_MS 500
#define MOV_DI_FILA    2
#define MOV_LUCE       35      // variazione media oltre la quale è un cambio di luce, non movimento
#define MOV_FOTO_MAX   600

MovConfig mcfg = {0, 6, 30, 2, {0, 0, 0}, MOV_ZONA_TUTTA};

static uint8_t* rgb = nullptr;     // foto decodificata a 1/8 (RGB888)
static size_t rgbSize = 0;
static float sfondo[GW * GH];
static uint8_t grigio[GW * GH];
static bool sfondoOk = false;
static uint16_t lastW = 0, lastH = 0;
static uint32_t lastCheck = 0, lastSave = 0, lastMotion = 0, startedAt = 0;
static int diFila = 0;
static volatile bool inCorso = false;
static volatile uint16_t livello10 = 0;  // ultima percentuale di celle cambiate x10 (per la taratura)
static std::atomic<uint32_t> eventi{0};
static volatile uint8_t luce = 0;        // luminosità media dell'ultima foto (0-255)
static volatile uint16_t analisiMs = 0;  // tempo dell'ultima analisi (decodifica + confronto)
static std::atomic<uint32_t> errori{0};  // foto non decodificate
static char evDir[32] = "";             // cartella della raffica in corso ("" = senza salvataggio)
static uint16_t evN = 0;

// soglia sulle celle (livelli di grigio) e sulla superficie (% x10) per sensibilità 1..10
static const uint8_t SOGLIA_CELLA[10] = {30, 28, 26, 24, 22, 20, 18, 16, 14, 12};
static const uint16_t SOGLIA_AREA[10] = {200, 150, 100, 70, 50, 35, 25, 18, 12, 8};

static int sens() { return constrain(mcfg.sensibilita, 1, 10) - 1; }
static bool inZona(int x, int y) {
  uint64_t z = mcfg.zona ? mcfg.zona : MOV_ZONA_TUTTA;
  return (z >> ((y * MOV_ZR / GH) * MOV_ZC + x * MOV_ZC / GW)) & 1;
}

bool movInCorso() { return inCorso; }

void movStatoJson(JsonObject o) {
  o["attivo"] = mcfg.attivo != 0;
  o["inCorso"] = (bool)inCorso;
  o["livello"] = livello10 / 10.0;
  o["soglia"] = SOGLIA_AREA[sens()] / 10.0;
  o["eventi"] = (uint32_t)eventi;
  o["luce"] = luce;
  o["ms"] = analisiMs;
  if (errori) o["errori"] = (uint32_t)errori;
}

void movReset() {
  sfondoOk = false;
  diFila = 0;
}

// Riduce la foto a GWxGH. false se la foto non si decodifica
static bool riduci(camera_fb_t* fb) {
  esp_jpeg_image_cfg_t c = {};
  c.indata = fb->buf;
  c.indata_size = fb->len;
  c.out_format = JPEG_IMAGE_FORMAT_RGB888;
  c.out_scale = JPEG_IMAGE_SCALE_1_8;
  esp_jpeg_image_output_t info;
  if (esp_jpeg_get_image_info(&c, &info) != ESP_OK || info.width < GW || info.height < GH) return false;
  if (info.output_len > rgbSize) {
    free(rgb);
    rgb = (uint8_t*)heap_caps_malloc(info.output_len, psramFound() ? MALLOC_CAP_SPIRAM : MALLOC_CAP_8BIT);
    rgbSize = rgb ? info.output_len : 0;
    if (!rgb) return false;
  }
  c.outbuf = rgb;
  c.outbuf_size = rgbSize;
  if (esp_jpeg_decode(&c, &info) != ESP_OK) return false;
  if (info.width != lastW || info.height != lastH) {  // risoluzione cambiata: sfondo da rifare
    lastW = info.width;
    lastH = info.height;
    sfondoOk = false;
  }
  static uint32_t somma[GW * GH];
  static uint16_t conta[GW * GH];
  memset(somma, 0, sizeof(somma));
  memset(conta, 0, sizeof(conta));
  const uint8_t* p = rgb;
  for (int y = 0; y < info.height; y++) {
    int row = (y * GH / info.height) * GW;
    for (int x = 0; x < info.width; x++, p += 3) {
      int k = row + x * GW / info.width;
      somma[k] += (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
      conta[k]++;
    }
  }
  uint32_t tot = 0;
  for (int k = 0; k < GW * GH; k++) tot += grigio[k] = conta[k] ? somma[k] / conta[k] : 0;
  luce = tot / (GW * GH);
  return true;
}

// Confronto con lo sfondo: true = movimento in questa foto
static bool confronta() {
  if (!sfondoOk) {
    for (int k = 0; k < GW * GH; k++) sfondo[k] = grigio[k];
    sfondoOk = true;
    livello10 = 0;
    return false;
  }
  float off = 0;
  int n = 0;
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      int k = y * GW + x;
      off += grigio[k] - sfondo[k];
      n++;
    }
  off /= n;
  if (fabsf(off) > MOV_LUCE) {  // luce accesa/spenta: si riparte dalla foto di adesso
    for (int k = 0; k < GW * GH; k++) sfondo[k] = grigio[k];
    livello10 = 0;
    return false;
  }
  int soglia = SOGLIA_CELLA[sens()], cambiate = 0, zona = 0;
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      int k = y * GW + x;
      float d = grigio[k] - sfondo[k] - off;
      bool c = fabsf(d) > soglia;
      if (inZona(x, y)) {
        zona++;
        if (c) cambiate++;
      }
      sfondo[k] += (grigio[k] - sfondo[k]) / (c ? 64.0f : 8.0f);
    }
  livello10 = zona ? cambiate * 1000 / zona : 0;
  return zona && livello10 > SOGLIA_AREA[sens()];
}

static void salvaRaffica(camera_fb_t* fb) {
  if (!evDir[0] || evN >= MOV_FOTO_MAX) return;
  char path[48];
  snprintf(path, sizeof(path), "%s/%03u.jpg", evDir, evN);
  if (scriviFoto(path, fb)) evN++;
  lastSave = millis();
}

static void inizia(camera_fb_t* fb) {
  inCorso = true;
  eventi++;
  startedAt = millis();
  evDir[0] = 0;
  evN = 0;
  if (sdPronta() && oraValida()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    char g[12], ev[20];
    strftime(g, sizeof(g), "/%Y%m%d", &t);
    snprintf(ev, sizeof(ev), "%s/EV", g);
    snprintf(evDir, sizeof(evDir), "%s/%02d%02d%02d", ev, t.tm_hour, t.tm_min, t.tm_sec);
    if (!SD_MMC.exists(g)) SD_MMC.mkdir(g);
    if (!SD_MMC.exists(ev)) SD_MMC.mkdir(ev);
    if (!SD_MMC.mkdir(evDir)) evDir[0] = 0;
  }
  Log.printf("Movimento (%.1f%% della zona)%s%s\n", livello10 / 10.0, evDir[0] ? ": raffica in " : "", evDir);
  enhMovimento(true);
  salvaRaffica(fb);
}

static void finisci() {
  inCorso = false;
  Log.printf("Movimento finito: %u foto\n", evN);
  evDir[0] = 0;
  enhMovimento(false);
}

// Un controllo del movimento (al massimo ogni MOV_PERIODO_MS): foto ridotta e confrontata con lo sfondo; dopo
// MOV_DI_FILA controlli positivi parte la raffica, che salva 1-2 foto al secondo e finisce "durata" secondi dopo
// l'ultimo movimento (o dopo MOV_RAFFICA_MAX_S).
void movimentoPasso() {
  uint32_t now = millis();
  if (!mcfg.attivo) {
    if (inCorso) finisci();
    sfondoOk = false;
    return;
  }
  if (now - lastCheck < MOV_PERIODO_MS) return;
  lastCheck = now;
  camera_fb_t* fb = camGrab();
  if (!fb) return;
  bool mosso = false;
  uint32_t t0 = millis();
  if (riduci(fb)) mosso = confronta();
  else errori++;
  analisiMs = millis() - t0;
  diFila = mosso ? diFila + 1 : 0;
  if (diFila >= MOV_DI_FILA) lastMotion = now;
  if (!inCorso && diFila >= MOV_DI_FILA) {
    inizia(fb);
  } else if (inCorso) {
    uint32_t passo = 1000 / constrain(mcfg.fps, 1, 2);
    if (now - lastSave + 50 >= passo) salvaRaffica(fb);
    if (now - lastMotion > (uint32_t)constrain(mcfg.durata, 5, 300) * 1000 || now - startedAt > MOV_RAFFICA_MAX_S * 1000UL)
      finisci();
  }
  camRelease(fb);
}
