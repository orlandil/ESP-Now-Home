#include "camera.h"
#include <SD_MMC.h>
#include <ArduinoJson.h>
#include <time.h>
#include <vector>
#include <algorithm>
#include <atomic>
#include <dirent.h>
#include <sys/stat.h>
#include <string.h>

#ifdef CAM_BOARD_S3
// ESP32-S3-CAM N16R8 (schema Freenove ESP32-S3-WROOM CAM / ESP32-S3-EYE)
#define PWDN_GPIO_NUM  -1
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM  15
#define SIOD_GPIO_NUM  4
#define SIOC_GPIO_NUM  5
#define Y9_GPIO_NUM    16
#define Y8_GPIO_NUM    17
#define Y7_GPIO_NUM    18
#define Y6_GPIO_NUM    12
#define Y5_GPIO_NUM    10
#define Y4_GPIO_NUM    8
#define Y3_GPIO_NUM    9
#define Y2_GPIO_NUM    11
#define VSYNC_GPIO_NUM 6
#define HREF_GPIO_NUM  7
#define PCLK_GPIO_NUM  13
#define SD_CLK_PIN     39
#define SD_CMD_PIN     38
#define SD_D0_PIN      40
#else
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
#endif

static bool sdBegin() {
#ifdef SD_CLK_PIN
  SD_MMC.setPins(SD_CLK_PIN, SD_CMD_PIN, SD_D0_PIN);
#endif
  return SD_MMC.begin("/sdcard", true);  // 1 bit (sulla AI-Thinker lascia libero il GPIO4 del flash)
}

#define SD_RIPROVA_MS  30000     // microSD non pronta: si riprova (anche infilata dopo l'avvio)
static bool sdOk = false;
static const char* sdErr = "non ancora controllata";
static uint8_t sdFallite = 0;            // scritture fallite di fila: a 3 si smonta e si riprova

// Monta la microSD e prova a scriverci e rileggere. Se non riesce, sdErr dice perché (scritto nel log solo
// quando cambia, così con la scheda assente il log non si riempie).
static void contiDimentica();

static bool sdMonta() {
  contiDimentica();  // scheda forse cambiata
  const char* prima = sdErr;
  logSdCattura(true);
  bool ok = sdBegin();
  logSdCattura(false);
  if (!ok) {
    const char* t = logSdCatturato();
    sdErr = strstr(t, "card_init") || strstr(t, "0x107") ? "nessuna scheda (o non risponde)"
            : strstr(t, "mount")                         ? "non formattata FAT32"
                                                         : "non montata";
  } else {
    static const char PROVA[] = "/.prova_scrittura";
    uint8_t w[512], r[512];
    for (int k = 0; k < 512; k++) w[k] = (uint8_t)(k * 7 + millis());
    File f = SD_MMC.open(PROVA, FILE_WRITE);
    ok = f && f.write(w, sizeof(w)) == sizeof(w);
    if (f) f.close();
    if (ok) {
      f = SD_MMC.open(PROVA, FILE_READ);
      ok = f && f.read(r, sizeof(r)) == sizeof(r) && !memcmp(w, r, sizeof(w));
      if (f) f.close();
    }
    SD_MMC.remove(PROVA);
    if (!ok) {
      SD_MMC.end();
      sdErr = "non scrive (rovinata o protetta)";
    }
  }
  if (ok) {
    sdErr = "";
    sdFallite = 0;
    Log.printf("microSD: %llu MB, usati %llu MB, prova di scrittura riuscita\n", SD_MMC.totalBytes() >> 20,
               SD_MMC.usedBytes() >> 20);
  } else if (sdErr != prima) {
    Log.printf("microSD: %s (le foto non vengono salvate; riprovo ogni %d s)\n", sdErr, SD_RIPROVA_MS / 1000);
  }
  return ok;
}

void flashSet(bool on) {
#ifdef CAM_RGB_PIN
  rgbLedWrite(CAM_RGB_PIN, on ? 255 : 0, on ? 255 : 0, on ? 255 : 0);  // LED RGB bianco al massimo
#else
  if (FLASH_LED >= 0) digitalWrite(FLASH_LED, on);
#endif
}

// Lampo debole, per i segnali all'avvio (il flash al massimo acceca). PWM fatto a mano: i canali LEDC li usa la camera
void flashLampo(uint32_t ms) {
#ifdef CAM_RGB_PIN
  rgbLedWrite(CAM_RGB_PIN, 1, 1, 1);
  delay(ms);
  rgbLedWrite(CAM_RGB_PIN, 0, 0, 0);
#else
  if (FLASH_LED < 0) return;
  for (uint32_t t0 = millis(); millis() - t0 < ms;) {   // 0,15% a 500 Hz
    noInterrupts();   // un'interruzione a metà allungherebbe l'impulso: sfarfallio
    digitalWrite(FLASH_LED, HIGH);
    delayMicroseconds(3);
    digitalWrite(FLASH_LED, LOW);
    interrupts();
    delayMicroseconds(1997);
  }
#endif
}

#define SD_MIN_LIBERO  0.10      // sotto il 10% libero si cancellano i giorni più vecchi
#define PULIZIA_MS     (10UL * 60000)


static SemaphoreHandle_t camMutex;
static std::atomic<uint32_t> salvate{0};
static char ultima[32] = "";

static camera_config_t camCfg;
static bool camOk = false;
static int camErr = 0;                     // errore dell'ultima inizializzazione (0 = nessuno)
static std::atomic<uint32_t> fallite{0};   // foto non riuscite
static std::atomic<int> inUso{0};
static std::atomic<int> difilaFallite{0};   // foto fallite di fila: a 10 si riavvia la camera
static uint32_t ultimoTentativo = 0;
#define CAM_RETRY_MS 10000          // foto prese e non ancora restituite (diretta, archivio, /foto.jpg)

// ============================================================
// Camera
// ============================================================
// Regolazioni dell'immagine
// ============================================================
// Nomi usati da /api/config?reg=<nome>&v=<valore> e da /api/stato (nell'ordine di Reg in camera.h).
static const char* const REG_NOMI[R_NUM] = {
  "lum", "contr", "sat", "nitid", "rumore", "effetto",
  "awb", "awbGain", "wbModo",
  "aec", "aec2", "aeLiv", "aecVal",
  "agc", "agcGain", "gainMax",
  "bpc", "wpc", "gamma", "lente", "dcw", "barre"};

bool camRegNome(const char* nome, int& i) {
  for (i = 0; i < R_NUM; i++)
    if (!strcmp(nome, REG_NOMI[i])) return true;
  return false;
}

// Limiti presi dai driver di esp32-camera (sensors/ov2640.c, ov3660.c, ov5640.c): fuori dai limiti il driver rifiuta.
// OV3660 e OV5640 hanno nitidezza e riduzione del rumore; il loro "tetto del guadagno" è un registro grezzo (non
// proposto). Sensori diversi: i limiti dell'OV2640, i più stretti.
bool camRegLimiti(int i, int& lo, int& hi) {
  sensor_t* s = camOk ? esp_camera_sensor_get() : nullptr;
  bool ov3 = s && (s->id.PID == OV3660_PID || s->id.PID == OV5640_PID);
  lo = 0;
  hi = 1;
  switch (i) {
    case R_LUM: case R_CONTR: lo = ov3 ? -3 : -2; hi = -lo; return true;
    case R_SAT: lo = ov3 ? -4 : -2; hi = -lo; return true;
    case R_NITID: lo = -3; hi = 3; return ov3;
    case R_RUMORE: hi = 8; return ov3;
    case R_EFFETTO: hi = 6; return true;  // nessuno, negativo, bianco e nero, rossastro, verdastro, bluastro, seppia
    case R_WB_MODO: hi = 4; return true;  // automatico, sole, nuvoloso, ufficio, casa
    case R_AE_LIV: lo = ov3 ? -5 : -2; hi = -lo; return true;
    case R_AEC_VAL: hi = 1200; return true;
    case R_AGC_GAIN: hi = ov3 ? 64 : 30; return true;
    case R_GAIN_MAX: hi = 6; return !ov3;  // 2x, 4x, 8x, 16x, 32x, 64x, 128x
    default: return i >= 0 && i < R_NUM;  // interruttori 0/1
  }
}

// Valore attuale letto dal driver (s->status): anche quelle mai toccate dall'utente si vedono giuste sulla pagina
static int regAttuale(sensor_t* s, int i) {
  const camera_status_t& t = s->status;
  switch (i) {
    case R_LUM: return t.brightness;
    case R_CONTR: return t.contrast;
    case R_SAT: return t.saturation;
    case R_NITID: return t.sharpness;
    case R_RUMORE: return t.denoise;
    case R_EFFETTO: return t.special_effect;
    case R_AWB: return t.awb;
    case R_AWB_GAIN: return t.awb_gain;
    case R_WB_MODO: return t.wb_mode;
    case R_AEC: return t.aec;
    case R_AEC2: return t.aec2;
    case R_AE_LIV: return t.ae_level;
    case R_AEC_VAL: return t.aec_value;
    case R_AGC: return t.agc;
    case R_AGC_GAIN: return t.agc_gain;
    case R_GAIN_MAX: return t.gainceiling;
    case R_BPC: return t.bpc;
    case R_WPC: return t.wpc;
    case R_GAMMA: return t.raw_gma;
    case R_LENTE: return t.lenc;
    case R_DCW: return t.dcw;
    case R_BARRE: return t.colorbar;
  }
  return 0;
}

// Applica la regolazione i (enum Reg) con il valore v chiamando la funzione del driver del sensore. -1 se il
// sensore non ha quella regolazione (puntatore nullo nel driver).
static int regImposta(sensor_t* s, int i, int v) {
  int (*f)(sensor_t*, int) = nullptr;
  switch (i) {
    case R_LUM: f = s->set_brightness; break;
    case R_CONTR: f = s->set_contrast; break;
    case R_SAT: f = s->set_saturation; break;
    case R_NITID: f = s->set_sharpness; break;
    case R_RUMORE: f = s->set_denoise; break;
    case R_EFFETTO: f = s->set_special_effect; break;
    case R_AWB: f = s->set_whitebal; break;
    case R_AWB_GAIN: f = s->set_awb_gain; break;
    case R_WB_MODO: f = s->set_wb_mode; break;
    case R_AEC: f = s->set_exposure_ctrl; break;
    case R_AEC2: f = s->set_aec2; break;
    case R_AE_LIV: f = s->set_ae_level; break;
    case R_AEC_VAL: f = s->set_aec_value; break;
    case R_AGC: f = s->set_gain_ctrl; break;
    case R_AGC_GAIN: f = s->set_agc_gain; break;
    case R_GAIN_MAX:
      return s->set_gainceiling ? s->set_gainceiling(s, (gainceiling_t)v) : -1;
    case R_BPC: f = s->set_bpc; break;
    case R_WPC: f = s->set_wpc; break;
    case R_GAMMA: f = s->set_raw_gma; break;
    case R_LENTE: f = s->set_lenc; break;
    case R_DCW: f = s->set_dcw; break;
    case R_BARRE: f = s->set_colorbar; break;
  }
  return f ? f(s, v) : -1;
}

// Orientamento + le regolazioni scelte dall'utente (le altre restano come le ha lasciate il driver).
// Con il mutex della camera preso.
static void applicaRegolazioni() {
  sensor_t* s = esp_camera_sensor_get();
  if (!s) return;
  s->set_vflip(s, cfg.capovolta ? 1 : 0);
  s->set_hmirror(s, cfg.specchiata ? 1 : 0);
  for (int i = 0; i < R_NUM; i++) {
    if (!(cfg.regMask & (1UL << i))) continue;
    int lo, hi;
    if (!camRegLimiti(i, lo, hi)) continue;  // un sensore diverso da quello di quando è stata scelta
    // il valore a mano dell'esposizione e del guadagno conta solo con l'automatico spento
    if (i == R_AEC_VAL && s->status.aec) continue;
    if (i == R_AGC_GAIN && s->status.agc) continue;
    if (regImposta(s, i, constrain(cfg.reg[i], lo, hi)) != 0) Log.printf("Regolazione %s non accettata dal sensore\n", REG_NOMI[i]);
  }
}

void camRegJson(JsonObject o) {
  o["ribaltata"] = cfg.capovolta;
  o["specchiata"] = cfg.specchiata;
  sensor_t* s = camOk ? esp_camera_sensor_get() : nullptr;
  if (!s) return;
  for (int i = 0; i < R_NUM; i++) {
    int lo, hi;
    if (!camRegLimiti(i, lo, hi)) continue;
    JsonArray a = o[REG_NOMI[i]].to<JsonArray>();  // [valore, minimo, massimo, scelta dall'utente]
    a.add(regAttuale(s, i));
    a.add(lo);
    a.add(hi);
    a.add((cfg.regMask >> i) & 1);
  }
}

// ============================================================
// Inizializza alla risoluzione scelta (come il firmware di prova camera_test). Chiamata con il mutex preso.
static bool camInit(framesize_t fs) {
  // spegne e riaccende il sensore: all'accensione da spenta a volte non risponde al primo colpo
  if (PWDN_GPIO_NUM >= 0) {
    pinMode(PWDN_GPIO_NUM, OUTPUT);
    digitalWrite(PWDN_GPIO_NUM, HIGH);
    delay(100);
    digitalWrite(PWDN_GPIO_NUM, LOW);
    delay(200);
  }
  ultimoTentativo = millis();
  difilaFallite = 0;
  if (psramFound()) {
    camCfg.fb_count = 2;
    camCfg.fb_location = CAMERA_FB_IN_PSRAM;
    camCfg.grab_mode = CAMERA_GRAB_LATEST;
  } else {
    // senza PSRAM (scheda difettosa): una foto alla volta nella memoria interna, al massimo 640x480
    if (fs > FRAMESIZE_VGA) fs = FRAMESIZE_VGA;
    camCfg.fb_count = 1;
    camCfg.fb_location = CAMERA_FB_IN_DRAM;
    camCfg.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  }
  camCfg.frame_size = fs;
  camCfg.jpeg_quality = constrain(cfg.qualita, 4, 63);
  esp_err_t err = esp_camera_init(&camCfg);
  camErr = err;
  camOk = err == ESP_OK;
  if (!camOk) {
    Log.printf("ERRORE: camera non avviata (0x%x)\n", err);
    return false;
  }
  applicaRegolazioni();
  // le prime foto dopo l'avvio sono spesso troppo scure o verdi: si buttano
  for (int k = 0; k < 3; k++) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (fb) esp_camera_fb_return(fb);
  }
  Log.printf("Camera pronta (risoluzione %d, qualita' %d)\n", fs, camCfg.jpeg_quality);
  return true;
}

// Prepara la configurazione della camera (pin della scheda scelta in camera.h, JPEG, XCLK 20 MHz) e la avvia alla
// risoluzione salvata (SVGA se non valida). camMutex protegge ogni uso della camera da più task.
bool camBegin() {
  camMutex = xSemaphoreCreateMutex();
  camCfg = {};
  camCfg.pin_pwdn = PWDN_GPIO_NUM;
  camCfg.pin_reset = RESET_GPIO_NUM;
  camCfg.pin_xclk = XCLK_GPIO_NUM;
  camCfg.pin_sccb_sda = SIOD_GPIO_NUM;
  camCfg.pin_sccb_scl = SIOC_GPIO_NUM;
  camCfg.pin_d7 = Y9_GPIO_NUM;
  camCfg.pin_d6 = Y8_GPIO_NUM;
  camCfg.pin_d5 = Y7_GPIO_NUM;
  camCfg.pin_d4 = Y6_GPIO_NUM;
  camCfg.pin_d3 = Y5_GPIO_NUM;
  camCfg.pin_d2 = Y4_GPIO_NUM;
  camCfg.pin_d1 = Y3_GPIO_NUM;
  camCfg.pin_d0 = Y2_GPIO_NUM;
  camCfg.pin_vsync = VSYNC_GPIO_NUM;
  camCfg.pin_href = HREF_GPIO_NUM;
  camCfg.pin_pclk = PCLK_GPIO_NUM;
  camCfg.xclk_freq_hz = 20000000;
  camCfg.ledc_timer = LEDC_TIMER_0;
  camCfg.ledc_channel = LEDC_CHANNEL_0;
  camCfg.pixel_format = PIXFORMAT_JPEG;
  framesize_t fs = (framesize_t)cfg.risoluzione;
  if (fs < FRAMESIZE_QVGA || fs > FRAMESIZE_UXGA) fs = FRAMESIZE_SVGA;
  xSemaphoreTake(camMutex, portMAX_DELAY);
  bool ok = camInit(fs);
  xSemaphoreGive(camMutex);
  return ok;
}

void camApplyConfig(bool riavvia) {
  xSemaphoreTake(camMutex, portMAX_DELAY);
  framesize_t fs = (framesize_t)cfg.risoluzione;
  if (fs < FRAMESIZE_QVGA || fs > FRAMESIZE_UXGA) fs = FRAMESIZE_SVGA;
  if (!psramFound() && fs > FRAMESIZE_VGA) fs = FRAMESIZE_VGA;
  if (riavvia || !camOk || fs != camCfg.frame_size || (int)cfg.qualita != camCfg.jpeg_quality) {
    // risoluzione o qualità diverse: i buffer vanno rifatti, si riavvia la camera, ma solo quando nessuna foto è
    // in uso (con il mutex preso non se ne prendono di nuove; la diretta restituisce la sua entro un attimo)
    for (int k = 0; k < 200 && inUso > 0; k++) vTaskDelay(pdMS_TO_TICKS(10));
    if (camOk) esp_camera_deinit();
    camInit(fs);
  } else {
    applicaRegolazioni();
  }
  xSemaphoreGive(camMutex);
}

camera_fb_t* camGrab() {
  if (!camMutex || xSemaphoreTake(camMutex, pdMS_TO_TICKS(3000)) != pdTRUE) {
    fallite++;
    return nullptr;
  }
  camera_fb_t* fb = camOk ? esp_camera_fb_get() : nullptr;
  if (fb) inUso++;
  if (fb) difilaFallite = 0;
  else if (camOk && ++difilaFallite >= 10) {
    Log.println("Camera bloccata (10 foto fallite di fila): la riavvio");
    camOk = false;  // la riavvia camControlla()
  }
  xSemaphoreGive(camMutex);
  if (!fb) {
    uint32_t n = ++fallite;
    if (n <= 5 || n % 100 == 0) Log.printf("Foto non riuscita (%u)\n", n);
  }
  return fb;
}

// Camera non partita o bloccata: si riprova ogni 10 s (chiamata dal task dell'archivio)
static void camControlla() {
  if (camOk || millis() - ultimoTentativo < CAM_RETRY_MS) return;
  if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
  for (int k = 0; k < 200 && inUso > 0; k++) vTaskDelay(pdMS_TO_TICKS(10));
  esp_camera_deinit();  // anche dopo un avvio fallito a metà (se non era avviata non fa niente)
  framesize_t fs = (framesize_t)cfg.risoluzione;
  if (fs < FRAMESIZE_QVGA || fs > FRAMESIZE_UXGA) fs = FRAMESIZE_SVGA;
  Log.println("Riprovo ad avviare la camera...");
  // come nella prova camera_test: camera avviata con la microSD chiusa, poi la microSD si riapre
  if (sdOk) SD_MMC.end();
  camInit(fs);
  if (sdOk) sdOk = sdMonta();
  xSemaphoreGive(camMutex);
}

void camRelease(camera_fb_t* fb) {
  if (!fb) return;
  esp_camera_fb_return(fb);
  inUso--;
}

void camStatoJson(JsonObject o) {
  o["ok"] = camOk;
  if (camErr) o["errore"] = camErr;
  o["fallite"] = (uint32_t)fallite;
  o["psram"] = psramFound();
  if (camOk) o["risoluzione"] = (int)camCfg.frame_size;
  sensor_t* s = camOk ? esp_camera_sensor_get() : nullptr;
  if (s) o["sensore"] = s->id.PID == OV2640_PID ? "OV2640" : s->id.PID == OV3660_PID ? "OV3660"
                       : s->id.PID == OV5640_PID ? "OV5640" : "altro";
}

// ============================================================
// microSD
// ============================================================
bool sdPronta() { return sdOk; }
const char* sdErrore() { return sdOk ? "" : sdErr; }
uint64_t sdTotale() { return sdOk ? SD_MMC.totalBytes() : 0; }
uint64_t sdUsata() { return sdOk ? SD_MMC.usedBytes() : 0; }
uint32_t fotoSalvate() { return salvate; }
String ultimaFoto() { return ultima; }

bool nomeValido(const String& s, int cifre) {
  if ((int)s.length() != cifre) return false;
  for (char c : s) if (c < '0' || c > '9') return false;
  return true;
}

// Le cartelle si leggono con opendir/readdir: openNextFile() della libreria Arduino apre ogni file (fopen + fstat)
// solo per elencarlo, e con migliaia di foto l'archivio diventava lentissimo (il server HTTP intanto non risponde).
#define SD_MONTAGGIO "/sdcard"

// Chiama f(nome, èCartella) per ogni voce di `dir` (percorso sulla microSD, es. "/20261126/EV")
template <typename F>
static void perVoci(const String& dir, F f) {
  String p = dir == "/" ? String(SD_MONTAGGIO) : String(SD_MONTAGGIO) + dir;
  DIR* d = opendir(p.c_str());
  if (!d) return;
  while (struct dirent* e = readdir(d)) f(e->d_name, e->d_type == DT_DIR);
  closedir(d);
}

// Il nome `n` è fatto di `cifre` cifre (file: seguite da ".jpg")
static bool voceValida(const char* n, int cifre, bool file) {
  for (int i = 0; i < cifre; i++) if (n[i] < '0' || n[i] > '9') return false;
  return file ? !strcmp(n + cifre, ".jpg") : n[cifre] == 0;
}

// nomi delle sottocartelle (o dei file, senza ".jpg") fatti di `cifre` cifre
static std::vector<String> elenca(const String& dir, int cifre, bool cartelle) {
  std::vector<String> out;
  perVoci(dir, [&](const char* n, bool cartella) {
    if (cartella == cartelle && voceValida(n, cifre, !cartelle)) out.push_back(String(n).substring(0, cifre));
  });
  std::sort(out.begin(), out.end());
  return out;
}

// quante foto (nomi di `cifre` cifre + ".jpg") ci sono in `dir`
static uint16_t contaFoto(const String& dir, int cifre) {
  uint16_t n = 0;
  perVoci(dir, [&](const char* nome, bool cartella) {
    if (!cartella && voceValida(nome, cifre, true) && n < 65535) n++;
  });
  return n;
}

// ------------------------------------------------------------
// Conteggi delle foto ricordati: un'ora passata o una raffica finita non cambiano più, quindi l'elenco dell'archivio
// non deve ricontarle ogni volta. Si ricordano gli ultimi CONTI_GIORNI giorni chiesti; tutto si dimentica quando la
// microSD viene montata, a ogni cancellazione e durante una cancellazione dalla pagina (cartelle a metà).
// Le richieste arrivano dal server HTTP, le cancellazioni dal task dell'archivio: mutex.
// ------------------------------------------------------------
#define CONTI_GIORNI 4
struct Conti {
  String giorno;
  std::vector<std::pair<uint32_t, uint16_t>> v;  // chiave: ora HH, oppure 1000000 + HHMMSS per le raffiche
  uint32_t uso;
};
static Conti conti[CONTI_GIORNI];
static uint32_t contiUso = 0;
static uint32_t contiGen = 0;  // cresce a ogni contiDimentica(): un conteggio iniziato prima non si ricorda
static SemaphoreHandle_t contiMutex = nullptr;
static volatile bool canAttiva = false;  // cancellazione dalla pagina in corso (più sotto)

static void contiDimentica() {
  if (!contiMutex) return;
  xSemaphoreTake(contiMutex, portMAX_DELAY);
  contiGen++;
  for (Conti& c : conti) {
    c.giorno = "";
    c.v.clear();
  }
  xSemaphoreGive(contiMutex);
}

static time_t canOra(const String& g, int h, int m, int s);

// Numero di foto della cartella (ora o raffica) del giorno g. Ricordato solo se la cartella non può più cambiare:
// l'ora è finita (raffica: è passato il massimo di una raffica) da almeno un minuto.
static uint16_t contaRicordata(const String& g, uint32_t chiave, const String& dir, int cifre, time_t fine) {
  bool fissa = !canAttiva && oraValida() && fine + 60 < time(nullptr);
  if (!fissa || !contiMutex) return contaFoto(dir, cifre);
  xSemaphoreTake(contiMutex, portMAX_DELAY);
  for (Conti& c : conti)
    if (c.giorno == g)
      for (auto& p : c.v)
        if (p.first == chiave) {
          c.uso = ++contiUso;
          uint16_t n = p.second;
          xSemaphoreGive(contiMutex);
          return n;
        }
  uint32_t gen = contiGen;
  xSemaphoreGive(contiMutex);
  uint16_t n = contaFoto(dir, cifre);  // fuori dal mutex: la microSD può metterci un po'
  xSemaphoreTake(contiMutex, portMAX_DELAY);
  if (!canAttiva && gen == contiGen) {
    Conti* c = nullptr;
    for (Conti& x : conti) if (x.giorno == g) c = &x;
    if (!c) {  // giorno nuovo: prende il posto di quello usato meno di recente
      c = &conti[0];
      for (Conti& x : conti) if (x.uso < c->uso) c = &x;
      c->giorno = g;
      c->v.clear();
    }
    c->uso = ++contiUso;
    c->v.push_back({chiave, n});
  }
  xSemaphoreGive(contiMutex);
  return n;
}

static void cancellaGiorno(const String& g) {
  String base = "/" + g;
  for (const String& h : elenca(base, 2, true)) {
    String dir = base + "/" + h;
    for (const String& f : elenca(dir, 6, false)) SD_MMC.remove(dir + "/" + f + ".jpg");
    SD_MMC.rmdir(dir);
  }
  for (const String& e : elenca(base + "/EV", 6, true)) {
    String dir = base + "/EV/" + e;
    for (const String& f : elenca(dir, 3, false)) SD_MMC.remove(dir + "/" + f + ".jpg");
    SD_MMC.rmdir(dir);
  }
  SD_MMC.rmdir(base + "/EV");
  SD_MMC.rmdir(base);
  contiDimentica();
  Log.printf("Archivio: cancellato il giorno %s\n", g.c_str());
}

// Toglie i giorni oltre cfg.giorni e, se la microSD è quasi piena, i più vecchi (mai quello di oggi)
static void pulizia() {
  std::vector<String> giorni = elenca("/", 8, true);
  time_t now = time(nullptr);
  char oggi[9];
  struct tm t;
  localtime_r(&now, &t);
  strftime(oggi, sizeof(oggi), "%Y%m%d", &t);
  if (cfg.giorni) {
    time_t lim = now - (time_t)cfg.giorni * 86400;
    localtime_r(&lim, &t);
    char limite[9];
    strftime(limite, sizeof(limite), "%Y%m%d", &t);
    while (!giorni.empty() && giorni.front() < String(limite)) {
      cancellaGiorno(giorni.front());
      giorni.erase(giorni.begin());
    }
  }
  while (giorni.size() > 1 && giorni.front() != String(oggi) &&
         SD_MMC.usedBytes() > SD_MMC.totalBytes() * (1.0 - SD_MIN_LIBERO)) {
    cancellaGiorno(giorni.front());
    giorni.erase(giorni.begin());
  }
}

bool scriviFoto(const char* path, camera_fb_t* fb) {
#ifdef CAM_LED_PIN
  digitalWrite(CAM_LED_PIN, HIGH);  // LED IO2 acceso solo mentre scrive sulla microSD: segnale di registrazione
#endif
  File f = SD_MMC.open(path, FILE_WRITE);
  size_t n = f ? f.write(fb->buf, fb->len) : 0;
  if (f) f.close();
#ifdef CAM_LED_PIN
  digitalWrite(CAM_LED_PIN, LOW);
#endif
  if (n != fb->len) {
    Log.printf("Archivio: scrittura di %s non riuscita\n", path);
    if (++sdFallite >= 3) {  // la scheda non scrive più (tolta, rovinata): si smonta e si riprova ogni 30 s
      SD_MMC.end();
      sdOk = false;
      sdErr = "errori di scrittura";
      Log.println("microSD: 3 scritture fallite di fila, la smonto e riprovo");
    }
    return false;
  }
  sdFallite = 0;
  return true;
}

static void salva(time_t now) {
  struct tm t;
  localtime_r(&now, &t);
  char giorno[12], ora[16], path[32];
  strftime(giorno, sizeof(giorno), "/%Y%m%d", &t);
  snprintf(ora, sizeof(ora), "%s/%02d", giorno, t.tm_hour);
  snprintf(path, sizeof(path), "%s/%02d%02d%02d.jpg", ora, t.tm_hour, t.tm_min, t.tm_sec);
  if (!SD_MMC.exists(giorno)) SD_MMC.mkdir(giorno);
  if (!SD_MMC.exists(ora)) SD_MMC.mkdir(ora);
  camera_fb_t* fb = camGrab();
  if (!fb) return;
  bool ok = scriviFoto(path, fb);
  camRelease(fb);
  if (!ok) return;
  salvate++;
  strlcpy(ultima, path, sizeof(ultima));
}

// Log su microSD: ogni 2 s le righe nuove in fondo a LOG_SD, con l'ora di scrittura davanti a ogni riga
// (data e ora se note, altrimenti i secondi dall'accensione). Serve anche senza WiFi, quando /api/log non si legge.
static void logSuSd() {
  static uint32_t cursore = 0, ultimo = 0;
  static bool inizioRiga = true;
  if (millis() - ultimo < 2000) return;
  ultimo = millis();
  static char buf[1024];
  uint32_t persi;
  size_t n = logNuovo(cursore, buf, sizeof(buf), persi);
  if (!n && !persi) return;
  File f = SD_MMC.open(LOG_SD, FILE_APPEND);
  if (!f) return;
  char ts[32];
  if (oraValida()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S ", &t);
  } else {
    snprintf(ts, sizeof(ts), "+%lus ", (unsigned long)(millis() / 1000));
  }
  if (persi) {
    f.printf("%s[... %lu byte di log persi]\n", inizioRiga ? ts : "\n", (unsigned long)persi);
    inizioRiga = true;
  }
  while (n) {
    for (size_t k = 0; k < n; k++) {
      if (inizioRiga) f.print(ts);
      f.write((uint8_t)buf[k]);
      inizioRiga = buf[k] == '\n';
    }
    n = logNuovo(cursore, buf, sizeof(buf), persi);
  }
  size_t dim = f.size();
  f.close();
  if (dim > LOG_SD_MAX) {
    SD_MMC.remove(LOG_SD_OLD);
    SD_MMC.rename(LOG_SD, LOG_SD_OLD);
  }
}

// ============================================================
// Cancellazione a richiesta (cancellaAvvia, da /api/cancella)
// ============================================================
// Coda di cartelle: le ore (/AAAAMMGG/HH, file HHMMSS.jpg: si tolgono quelli da `canDa` in poi) e le raffiche
// (/AAAAMMGG/EV/HHMMSS, tolte intere se iniziate da `canDa` in poi). Le cartelle si tolgono quando restano vuote.
struct CanCartella { String dir; bool ev; time_t inizio; };
static std::atomic<bool> canRichiesta{false};
static time_t canDa = 0;
static bool canFoto = false, canLog = false, canFatta = false;
static uint32_t canFile = 0;
static std::vector<CanCartella> canCoda;
static std::vector<String> canGiorni, canNomi;
static size_t canIdx = 0;
static bool canAperta = false;

bool cancellaAvvia(time_t da, bool foto, bool log) {
  if (canAttiva || canRichiesta) return false;
  canDa = da;
  canFoto = foto;
  canLog = log;
  canRichiesta = true;  // la prende il task dell'archivio
  return true;
}

void cancellaJson(JsonObject o) {
  o["attiva"] = canAttiva || canRichiesta;
  o["file"] = canFile;
  o["fatta"] = canFatta;
}

// "20261209" + ora:min:sec → ora locale
static time_t canOra(const String& g, int h, int m, int s) {
  struct tm t = {};
  t.tm_year = g.substring(0, 4).toInt() - 1900;
  t.tm_mon = g.substring(4, 6).toInt() - 1;
  t.tm_mday = g.substring(6, 8).toInt();
  t.tm_hour = h;
  t.tm_min = m;
  t.tm_sec = s;
  t.tm_isdst = -1;
  return mktime(&t);
}

static void canInizia() {
  canCoda.clear();
  canGiorni.clear();
  canNomi.clear();
  canIdx = 0;
  canAperta = false;
  canFile = 0;
  canAttiva = true;
  contiDimentica();
  if (!canFoto) return;
  for (const String& g : elenca("/", 8, true)) {
    if (canDa && canOra(g, 23, 59, 59) < canDa) continue;  // giorno tutto prima del limite
    canGiorni.push_back(g);
    for (const String& h : elenca("/" + g, 2, true)) {
      time_t t = canOra(g, h.toInt(), 0, 0);
      if (canDa && t + 3600 <= canDa) continue;
      canCoda.push_back({"/" + g + "/" + h, false, t});
    }
    for (const String& e : elenca("/" + g + "/EV", 6, true)) {
      time_t t = canOra(g, e.substring(0, 2).toInt(), e.substring(2, 4).toInt(), e.substring(4, 6).toInt());
      if (canDa && t < canDa) continue;
      canCoda.push_back({"/" + g + "/EV/" + e, true, t});
    }
  }
}

// Riscrive il log senza le righe scritte da canDa in poi. Le righe "+Ns" (prima dell'ora di rete) vanno con la
// prima riga datata che le segue; quelle in fondo, ancora senza data, sono le più recenti e si tolgono.
static void canFiltraLog(const char* path) {
  if (!SD_MMC.exists(path)) return;
  if (!canDa) {
    SD_MMC.remove(path);
    return;
  }
  String tmp = String(path) + ".tmp";
  File in = SD_MMC.open(path);
  File out = SD_MMC.open(tmp, FILE_WRITE);
  if (!in || !out) {
    if (in) in.close();
    if (out) out.close();
    return;
  }
  static char riga[256];
  String attesa;          // righe "+Ns" in attesa della prossima data
  bool tieni = true;      // decisione dell'ultima riga datata (vale per le righe spezzate che seguono)
  while (in.available()) {
    size_t n = in.readBytesUntil('\n', riga, sizeof(riga) - 1);
    riga[n] = 0;
    struct tm t = {};
    if (n >= 19 && sscanf(riga, "%4d-%2d-%2d %2d:%2d:%2d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min,
                          &t.tm_sec) == 6) {
      t.tm_year -= 1900;
      t.tm_mon -= 1;
      t.tm_isdst = -1;
      tieni = mktime(&t) < canDa;
      if (tieni && attesa.length()) out.print(attesa);
      attesa = "";
      if (tieni) out.printf("%s\n", riga);
    } else if (riga[0] == '+' || attesa.length()) {
      if (attesa.length() > 16384) {  // troppe righe senza data: decide l'ultima data vista
        if (tieni) out.print(attesa);
        attesa = "";
      }
      attesa += riga;
      attesa += '\n';
    } else if (tieni) {
      out.printf("%s\n", riga);
    }
  }
  in.close();
  size_t dim = out.size();
  out.close();
  SD_MMC.remove(path);
  if (dim) SD_MMC.rename(tmp, path);
  else SD_MMC.remove(tmp);
}

static void canFine() {
  for (const String& g : canGiorni) {
    SD_MMC.rmdir("/" + g + "/EV");
    SD_MMC.rmdir("/" + g);
  }
  if (canLog) {
    canFiltraLog(LOG_SD_OLD);
    canFiltraLog(LOG_SD);
  }
  canCoda.clear();
  canGiorni.clear();
  canNomi.clear();
  canAttiva = false;
  canFatta = true;
  contiDimentica();
  if (canFoto) ultima[0] = 0;
  Log.printf("Archivio: cancellati %lu file%s\n", (unsigned long)canFile, canLog ? " e il log" : "");
}

// Un passo (al massimo ~80 ms) della cancellazione; true = ce n'è una in corso (il task non salva foto)
static bool canPasso() {
  if (canRichiesta) {
    canInizia();
    canRichiesta = false;
  }
  if (!canAttiva) return false;
  uint32_t t0 = millis();
  while (millis() - t0 < 80) {
    if (canCoda.empty()) {
      canFine();
      return false;
    }
    CanCartella& c = canCoda.back();
    if (!canAperta) {
      canNomi = elenca(c.dir, c.ev ? 3 : 6, false);
      canIdx = 0;
      canAperta = true;
      continue;
    }
    if (canIdx >= canNomi.size()) {
      SD_MMC.rmdir(c.dir);  // solo se è rimasta vuota
      canCoda.pop_back();
      canAperta = false;
      continue;
    }
    const String& f = canNomi[canIdx++];
    if (!c.ev && canDa) {
      time_t t = c.inizio + f.substring(2, 4).toInt() * 60 + f.substring(4, 6).toInt();
      if (t < canDa) continue;
    }
    if (SD_MMC.remove(c.dir + "/" + f + ".jpg")) canFile++;
  }
  return true;
}

// Task dell'archivio, un giro ogni 100 ms: controllo della camera, movimento, montaggio della microSD (riprovato),
// log su SD, cancellazioni in corso; poi pulizia periodica dei giorni vecchi e una foto per ogni intervallo.
static void archivioTask(void*) {
  time_t lastSlot = 0;
  uint32_t lastPulizia = 0;
  bool primaPulizia = true;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(100));
    camControlla();
    movimentoPasso();
    static uint32_t sdTentativo = 0;
    if (!sdOk && millis() - sdTentativo > SD_RIPROVA_MS) {
      sdTentativo = millis();
      sdOk = sdMonta();
    }
    if (sdOk) logSuSd();
    if (sdOk && canPasso()) continue;
    if (!sdOk || !oraValida()) continue;
    time_t now = time(nullptr);
    if (primaPulizia || millis() - lastPulizia > PULIZIA_MS) {
      primaPulizia = false;
      lastPulizia = millis();
      pulizia();
    }
    if (!cfg.intervallo) continue;
    time_t slot = now / cfg.intervallo;  // foto allineate: con 60 s sempre al secondo :00
    if (slot == lastSlot) continue;
    lastSlot = slot;
    salva(now);
  }
}

void archivioBegin() {
  contiMutex = xSemaphoreCreateMutex();
  sdOk = sdMonta();
  if (FLASH_LED >= 0) pinMode(FLASH_LED, OUTPUT);
  flashSet(false);
  xTaskCreatePinnedToCore(archivioTask, "archivio", 10240, nullptr, 1, nullptr, 1);
}

// ============================================================
// Elenchi per la pagina
// ============================================================
// stato della microSD per le impostazioni della pagina (oltre a ok/totale/usata/errore)
void sdInfoJson(JsonObject o) {
  if (!sdOk) return;
  uint8_t t = SD_MMC.cardType();
  o["tipo"] = t == CARD_SDHC ? "SDHC/SDXC" : t == CARD_SD ? "SD" : t == CARD_MMC ? "MMC" : "";
  std::vector<String> g = elenca("/", 8, true);
  o["giorni"] = (uint32_t)g.size();
  if (!g.empty()) o["dal"] = g.front();
  uint32_t log = 0;
  struct stat st;
  if (!stat(SD_MONTAGGIO LOG_SD, &st)) log += st.st_size;
  if (!stat(SD_MONTAGGIO LOG_SD_OLD, &st)) log += st.st_size;
  o["logKb"] = (log + 1023) / 1024;
  o["minLibero"] = (int)(SD_MIN_LIBERO * 100);
}

String listaGiorni() {
  std::vector<String> g = elenca("/", 8, true);
  String out = "[";
  for (int k = (int)g.size() - 1; k >= 0; k--) {
    if (out.length() > 1) out += ',';
    out += "\"" + g[k] + "\"";
  }
  return out + "]";
}

String listaOre(const String& g) {
  String out = "[";
  for (const String& h : elenca("/" + g, 2, true)) {
    if (out.length() > 1) out += ',';
    uint16_t n = contaRicordata(g, h.toInt(), "/" + g + "/" + h, 6, canOra(g, h.toInt(), 0, 0) + 3600);
    out += "{\"ora\":\"" + h + "\",\"n\":" + String((unsigned)n) + "}";
  }
  return out + "]";
}

String listaFoto(const String& g, const String& h) {
  String out = "[";
  for (const String& f : elenca("/" + g + "/" + h, 6, false)) {
    if (out.length() > 1) out += ',';
    out += "\"" + f + "\"";
  }
  return out + "]";
}

String listaEventi(const String& g) {
  std::vector<String> e = elenca("/" + g + "/EV", 6, true);
  String out = "[";
  for (int k = (int)e.size() - 1; k >= 0; k--) {
    if (out.length() > 1) out += ',';
    const String& x = e[k];
    time_t inizio = canOra(g, x.substring(0, 2).toInt(), x.substring(2, 4).toInt(), x.substring(4, 6).toInt());
    uint16_t n = contaRicordata(g, 1000000 + x.toInt(), "/" + g + "/EV/" + x, 3, inizio + MOV_RAFFICA_MAX_S);
    out += "{\"ora\":\"" + x + "\",\"n\":" + String((unsigned)n) + "}";
  }
  return out + "]";
}

String listaEvento(const String& g, const String& e) {
  String out = "[";
  for (const String& f : elenca("/" + g + "/EV/" + e, 3, false)) {
    if (out.length() > 1) out += ',';
    out += "\"" + f + "\"";
  }
  return out + "]";
}
