// ESP-NOW Home — campanello (ambiente "campanello": codice della telecamera src/camera/ + questo file).
//
// Hardware (come ../Campanello_Smart_13_ESPHome, vedi docs/piedini_S3-CAM.md di quel progetto): ESP32-S3-CAM N16R8
// innestata sull'espansione audio del kit (codec ES8388, 2 microfoni, pulsanti, amplificatore HT6872), con 4 fili:
// MCLK 8->1, LRCK 9->42, RX 10->41, K2 11->21. Diretti: BCLK 3, TX 46, I2C SDA 14 / SCL 47.
//   - pulsante K2 = GPIO21, attivo basso
//   - amplificatore: GPIO2 -> 1 kOhm -> CTRL (piedino 1) dell'HT6872, alto = acceso (spento a riposo: niente fruscio)
//   - codec ES8388 su I2C 0x10 (0x11 se AD0 alto), I2S 16 kHz 16 bit stereo, MCLK = 256 x fs
//   - microfono sull'ingresso 2 del codec (registro 0x0A = 0x50: capta l'altoparlante 5-6 volte meno), canale destro
//
// Il codec si comanda con un I2C software sui pin 14/47: il driver della camera usa il vecchio driver I2C di
// ESP-IDF e Wire quello nuovo, e i due insieme possono fermare l'avvio. Per pochi registri il bit-bang basta.
//
// Quando premono K2: {"cmd":"dev_state","ring":1} all'ESP rete (enh.cpp: pagina e HMI si aprono) e "din-don"
// dall'altoparlante, così chi suona sente che ha funzionato.
// Ascolto e risposta passano dall'ESP rete (enh.cpp, protocollo in testa a src/rete/web.cpp): il microfono va a
// chi ascolta, la voce di chi ha acceso "Parla" esce dall'altoparlante, tutte e due insieme (bidirezionale). L'eco
// (la voce che esce dall'altoparlante e rientra nel microfono) la toglie la cancellazione d'eco di Espressif (esp-sr,
// AEC): un solo task, il "motore", scrive l'altoparlante e legge il microfono a blocchi, in passo, e passa all'AEC il
// blocco suonato ECO_RITARDO_MS prima (il tempo del DMA: misurato con /api/eco, campanelloEco()).
// http://<ip>:82/audio (http.cpp) resta per le prove dalla rete di casa.
#ifdef CAMPANELLO
#include "camera.h"
#include <ESP_I2S.h>
#include <math.h>
#include <esp_heap_caps.h>
#include "esp_aec.h"

#define PIN_AMP   2
#define PIN_K2    21
#define PIN_MCLK  1
#define PIN_BCLK  3
#define PIN_LRCK  42
#define PIN_DOUT  46
#define PIN_DIN   41
#define PIN_SDA   14
#define PIN_SCL   47
#define AUDIO_FS  16000
#define VOCE_BUF   16000   // byte: 0,5 s
#define VOCE_PRE   3200    // si comincia a suonare con 0,1 s di riserva
#define VOCE_MAX   9600    // oltre 0,3 s di ritardo i pezzi nuovi si buttano
#define VOCE_GAIN  2
#define VOCE_MUTA_MS 3000  // "parla" acceso ma niente voce da 3 s (pagina chiusa male): si spegne
#define MIC_BUF    16384   // byte: 0,5 s di microfono (già senza eco) per chi ascolta
#define RIF_MAX    16      // blocchi suonati ricordati per l'AEC
#define ECO_RITARDO_MS 91  // dall'invio di un blocco al DMA alla sua eco nel microfono (misurato con /api/eco il 2026-12-07)

static I2SClass i2s;
static uint8_t codecAddr = 0;
static bool audioOk = false;
static StreamBufferHandle_t voceBuf = nullptr, micBuf = nullptr;
static volatile bool parla = false;
static volatile uint32_t voceUltima = 0;
static volatile bool micVuole = false;      // qualcuno legge il microfono (campanelloMic chiamata da poco)
static volatile uint32_t micUltima = 0;
static aec_handle_t* aec = nullptr;
static int N = 256;                         // campioni per blocco (quelli dell'AEC: 16 ms a 16 kHz)
static int16_t* dinDonPcm = nullptr;        // din-don già calcolato (PSRAM)
static int dinDonLen = 0;
static volatile int dinDonPos = -1;         // -1 = non suona
static volatile int ecoRitardo = 0;         // in blocchi: ECO_RITARDO_MS (impostato quando si sa N)
static volatile uint32_t aecUs = 0, aecUsMax = 0, giroUsMax = 0, micPersi = 0;   // diagnostica (/api/eco)
static volatile bool aecUsa = true;         // false = microfono grezzo (solo per le prove: /api/eco?aec=0)
// Protezione: avviamenti con l'AEC finiti in un crash prima di 60 s. Dopo 2 di fila si parte senza AEC (mezzo duplex)
// finché non si carica un firmware nuovo (la RAM RTC_NOINIT sopravvive ai crash, non allo spegnimento né a un OTA)
#define AEC_CRASH_MAGIC 0xAEC0AEC0
RTC_NOINIT_ATTR static uint32_t aecCrashMagic, aecCrash;
// misura del ritardo dell'eco (campanelloEco)
#define MISURA_BLOCCHI 16
static volatile int misura = -1;            // blocco della misura in corso, -1 = nessuna
static int16_t* misuraMic = nullptr;        // MISURA_BLOCCHI * N campioni registrati
static int16_t* misuraRumore = nullptr;     // 2 * N campioni di rumore suonati
static SemaphoreHandle_t misuraFatta = nullptr;

// ============================================================
// I2C software (open drain: alto = ingresso con pull-up, basso = uscita a 0)
// ============================================================
static inline void linea(int pin, bool alta) {
  if (alta) pinMode(pin, INPUT_PULLUP);
  else { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
}
static inline void attesa() { delayMicroseconds(10); }  // ~50 kHz: la linea risale solo con le resistenze di pull-up

static void i2cStart() { linea(PIN_SDA, true); linea(PIN_SCL, true); attesa(); linea(PIN_SDA, false); attesa(); linea(PIN_SCL, false); }
static void i2cStop() { linea(PIN_SDA, false); attesa(); linea(PIN_SCL, true); attesa(); linea(PIN_SDA, true); attesa(); }

static bool i2cScrivi(uint8_t b) {  // true = il dispositivo ha confermato (ACK)
  for (int k = 7; k >= 0; k--) {
    linea(PIN_SDA, (b >> k) & 1);
    attesa();
    linea(PIN_SCL, true);
    attesa();
    linea(PIN_SCL, false);
  }
  linea(PIN_SDA, true);
  attesa();
  linea(PIN_SCL, true);
  attesa();
  bool ack = digitalRead(PIN_SDA) == LOW;
  linea(PIN_SCL, false);
  return ack;
}

static uint8_t i2cLeggi() {  // un byte, poi NACK (ultimo)
  uint8_t v = 0;
  linea(PIN_SDA, true);
  for (int k = 0; k < 8; k++) {
    attesa();
    linea(PIN_SCL, true);
    attesa();
    v = (v << 1) | (digitalRead(PIN_SDA) ? 1 : 0);
    linea(PIN_SCL, false);
  }
  linea(PIN_SDA, true);  // NACK
  attesa();
  linea(PIN_SCL, true);
  attesa();
  linea(PIN_SCL, false);
  return v;
}

static bool presente(uint8_t addr) {
  i2cStart();
  bool ok = i2cScrivi(addr << 1);
  i2cStop();
  return ok;
}

// All'avvio il codec ogni tanto non conferma una scrittura (contatto nello zoccolo?): fino a 5 tentativi
static bool wr(uint8_t reg, uint8_t val) {
  for (int k = 0; k < 5; k++) {
    i2cStart();
    bool ok = i2cScrivi(codecAddr << 1) && i2cScrivi(reg) && i2cScrivi(val);
    i2cStop();
    if (ok) return true;
    delay(2);
  }
  Log.printf("Codec: registro 0x%02X non scritto\n", reg);
  return false;
}

static int rd(uint8_t reg) {
  i2cStart();
  bool ok = i2cScrivi(codecAddr << 1) && i2cScrivi(reg);
  if (!ok) { i2cStop(); return -1; }
  i2cStart();  // ripartenza
  if (!i2cScrivi((codecAddr << 1) | 1)) { i2cStop(); return -1; }
  uint8_t v = i2cLeggi();
  i2cStop();
  return v;
}

// ============================================================
// Codec ES8388 (sequenza del driver Espressif, provata in Campanello_Test_Kit il 2026-12-03)
// ============================================================
static bool codecBegin() {
  for (uint8_t a : {0x10, 0x11})
    if (presente(a)) { codecAddr = a; break; }
  if (!codecAddr) {
    Log.println("Codec ES8388 non trovato su I2C 14/47 (0x10/0x11): espansione alimentata e innestata?");
    return false;
  }
  static const uint8_t seq[][2] = {
    {0x19, 0x04}, {0x01, 0x50}, {0x02, 0x00}, {0x08, 0x00},               // DAC muto, accensione, slave
    {0x04, 0xC0}, {0x00, 0x12}, {0x17, 0x18}, {0x18, 0x02},               // DAC: I2S 16 bit, 256 fs
    {0x26, 0x00}, {0x27, 0x90}, {0x2A, 0x90}, {0x2B, 0x80}, {0x2D, 0x00}, // mixer
    {0x1A, 0x00}, {0x1B, 0x00},                                           // volume digitale 0 dB
    {0x2E, 0x18}, {0x2F, 0x18}, {0x30, 0x18}, {0x31, 0x18},               // uscite 1 e 2, volume medio
    {0x04, 0x3C},                                                         // tutte le uscite attive
    {0x03, 0xFF}, {0x09, 0x88}, {0x0A, 0x50}, {0x0B, 0x02},               // ADC: +24 dB (massimo), ingresso 2
    {0x0C, 0x0C}, {0x0D, 0x02}, {0x10, 0x00}, {0x11, 0x00}, {0x03, 0x09},
    {0x02, 0xF0}, {0x02, 0x00}, {0x19, 0x00},                             // avvio, DAC non muto
  };
  bool ok = true;
  for (auto& s : seq) ok &= wr(s[0], s[1]);
  int a = rd(0x17), b = rd(0x2B), c = rd(0x0A);
  bool letti = a == 0x18 && b == 0x80;
  Log.printf("Codec ES8388 0x%02X: %s (riletti 0x17=0x%02X 0x2B=0x%02X 0x0A=0x%02X)\n", codecAddr,
             !ok ? "ERRORE di scrittura" : letti ? "pronto" : "scritto, ma la rilettura non torna", a & 0xFF, b & 0xFF,
             c & 0xFF);
  // Le scritture sono confermate (ACK): se è solo la rilettura a non tornare l'audio si prova lo stesso
  return ok;
}


// ============================================================
// Din-don (due note di campana che si spengono), calcolato una volta sola
// ============================================================
static void dinDonPrepara() {
  struct { float f; int ms; } note[] = {{659.3f, 450}, {523.3f, 900}};  // mi, do
  dinDonLen = AUDIO_FS * (40 + 450 + 900) / 1000;
  dinDonPcm = (int16_t*)heap_caps_calloc(dinDonLen, 2, MALLOC_CAP_SPIRAM);
  if (!dinDonPcm) { dinDonLen = 0; return; }
  int pos = AUDIO_FS * 40 / 1000;  // 40 ms di silenzio: l'amplificatore si accende
  for (auto& n : note) {
    int len = AUDIO_FS * n.ms / 1000;
    float tau = n.ms / 1000.0f / 4;  // si spegne in ~1/4 della durata
    for (int i = 0; i < len && pos < dinDonLen; i++, pos++) {
      float t = (float)i / AUDIO_FS;
      float inv = fminf(1.0f, t / 0.005f);  // attacco di 5 ms: niente "clic"
      dinDonPcm[pos] = (int16_t)(5000 * inv * expf(-t / tau) *
                                 (sinf(2 * PI * n.f * t) + 0.35f * sinf(2 * PI * 2 * n.f * t) +
                                  0.15f * sinf(2 * PI * 3 * n.f * t)));
    }
  }
}

// ============================================================
// Motore audio: a ogni giro un blocco all'altoparlante e uno dal microfono (16 ms)
// ============================================================
// memoria allineata per l'AEC: interna se c'è, altrimenti PSRAM
static int16_t* buffer(size_t campioni) {
  void* p = heap_caps_aligned_alloc(16, campioni * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_aligned_alloc(16, campioni * 2, MALLOC_CAP_SPIRAM);
  if (p) memset(p, 0, campioni * 2);
  return (int16_t*)p;
}

static void motore(void*) {
  int16_t* fuori = buffer(N);         // blocco suonato
  int16_t* st = buffer(2 * N);        // stereo per l'I2S
  int16_t* mic = buffer(N);
  int16_t* pulito = buffer(N);
  int16_t* rif = buffer(RIF_MAX * N);
  if (!fuori || !st || !mic || !pulito || !rif) {
    Log.println("Audio: memoria insufficiente, motore audio fermo");
    audioOk = false;
    vTaskDelete(nullptr);
  }
  int rifPos = 0;
  bool riempi = true, ampOn = false;
  uint32_t riempiDa = 0, ampFino = 0;
  for (;;) {
    // 1) cosa suona: misura, din-don, voce di chi risponde, oppure silenzio
    bool suona = true;
    int m = misura;
    if (m >= 0) {
      if (m < 2) memcpy(fuori, misuraRumore + m * N, N * 2);
      else memset(fuori, 0, N * 2);
    } else if (dinDonPos >= 0) {
      int p = dinDonPos, n = min(N, dinDonLen - p);
      memcpy(fuori, dinDonPcm + p, n * 2);
      if (n < N) memset(fuori + n, 0, (N - n) * 2);
      dinDonPos = p + n >= dinDonLen ? -1 : p + n;
    } else if (parla) {
      if (millis() - voceUltima > VOCE_MUTA_MS) { parla = false; Log.println("Voce: niente da 3 s, smetto"); }
      size_t n = 0;
      if (riempi && xStreamBufferBytesAvailable(voceBuf) < VOCE_PRE && millis() - riempiDa < 300) {
        // riserva: assorbe i ritardi della rete
      } else {
        n = xStreamBufferReceive(voceBuf, fuori, N * 2, 0) / 2;
        riempi = n == 0;
        if (riempi) riempiDa = millis();
      }
      for (size_t k = 0; k < n; k++) {
        int v = fuori[k] * VOCE_GAIN;
        fuori[k] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
      }
      if (n < (size_t)N) memset(fuori + n, 0, (N - n) * 2);
    } else {
      memset(fuori, 0, N * 2);
      suona = false;
      riempi = true;
      riempiDa = millis();
    }
    // amplificatore acceso solo mentre suona (+150 ms: gli ultimi blocchi nel DMA)
    if (suona) ampFino = millis() + 150;
    bool amp = (int32_t)(ampFino - millis()) > 0;
    if (amp != ampOn) { ampOn = amp; digitalWrite(PIN_AMP, amp ? HIGH : LOW); }

    // 2) altoparlante (si blocca finché il DMA ha posto: è il ritmo del giro)
    for (int k = 0; k < N; k++) st[2 * k] = st[2 * k + 1] = fuori[k];
    i2s.write((uint8_t*)st, N * 4);

    // 3) microfono (canale destro)
    size_t letti = i2s.readBytes((char*)st, N * 4) / 4;
    for (size_t k = 0; k < (size_t)N; k++) mic[k] = k < letti ? st[2 * k + 1] : 0;
    memcpy(rif + rifPos * N, fuori, N * 2);

    if (m >= 0) {  // misura dell'eco: si registra e basta
      if (m < MISURA_BLOCCHI) memcpy(misuraMic + m * N, mic, N * 2);
      if (m + 1 >= MISURA_BLOCCHI) { misura = -1; xSemaphoreGive(misuraFatta); }
      else misura = m + 1;
    }

    // 4) eco tolta e microfono a chi ascolta
    uint32_t g0 = micros();
    if (micVuole) {
      if (millis() - micUltima > 300) micVuole = false;  // nessuno lo legge più (chi ascolta legge ogni ~32 ms)
      const int16_t* r = rif + ((rifPos - ecoRitardo + RIF_MAX) % RIF_MAX) * N;
      if (aec && !aecUsa) {
        memcpy(pulito, mic, N * 2);   // prova: eco lasciata com'è
      } else if (aec) {
        uint32_t t0 = micros();
        aec_process(aec, mic, (int16_t*)r, pulito);
        aecUs = micros() - t0;
        if (aecUs > aecUsMax) aecUsMax = aecUs;
      } else {
        // senza AEC: mezzo duplex, mentre l'altoparlante suona il microfono tace
        if (ampOn) memset(pulito, 0, N * 2);
        else memcpy(pulito, mic, N * 2);
      }
      if (xStreamBufferSend(micBuf, pulito, N * 2, 0) < (size_t)N * 2) micPersi++;
    }
    rifPos = (rifPos + 1) % RIF_MAX;
    if (micros() - g0 > giroUsMax) giroUsMax = micros() - g0;
  }
}

void campanelloParla(bool on) {
  if (!audioOk || on == parla) return;
  if (on) {
    xStreamBufferReset(voceBuf);
    voceUltima = millis();
  }
  parla = on;
  Log.println(on ? "Voce: qualcuno parla" : "Voce: fine");
}

void campanelloVoce(const uint8_t* pcm, size_t bytes) {
  if (!parla || !voceBuf) return;
  voceUltima = millis();
  if (xStreamBufferBytesAvailable(voceBuf) > VOCE_MAX) return;
  xStreamBufferSend(voceBuf, pcm, bytes & ~1u, 0);
}

// Misura del ritardo dell'eco: 32 ms di rumore dall'altoparlante, poi si cerca dove ricompare nel microfono.
// JSON {"ritardoMs","blocchi","picco"}; se il picco è chiaro il ritardo dell'AEC si aggiorna (fino al riavvio).
String campanelloEco(int usa) {
  if (usa >= 0) {  // solo accende/spegne l'AEC (prove)
    aecUsa = usa;
    aecUsMax = giroUsMax = micPersi = 0;
    return aecUsa ? "{\"aec\":true}" : "{\"aec\":false}";
  }
  if (!audioOk) return "{\"errore\":\"audio non disponibile\"}";
  if (misura >= 0) return "{\"errore\":\"misura gia' in corso\"}";
  uint32_t x = esp_random();
  for (int k = 0; k < 2 * N; k++) {  // rumore bianco (xorshift), ampiezza moderata
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    misuraRumore[k] = (int16_t)((int32_t)(x & 0xFFFF) - 32768) / 6;
  }
  xSemaphoreTake(misuraFatta, 0);
  misura = 0;
  if (!xSemaphoreTake(misuraFatta, pdMS_TO_TICKS(2000))) { misura = -1; return "{\"errore\":\"misura non finita\"}"; }
  // correlazione del rumore con il microfono per ogni ritardo possibile
  int totale = MISURA_BLOCCHI * N, lungo = 2 * N, migliore = 0;
  float picco = 0, somma = 0;   // float: i double sull'S3 sono lenti (secondi)
  for (int lag = 0; lag + lungo <= totale; lag++) {
    int64_t ci = 0;
    for (int k = 0; k < lungo; k++) ci += (int32_t)misuraRumore[k] * misuraMic[lag + k];
    float c = fabsf((float)ci);
    somma += c;
    if (c > picco) { picco = c; migliore = lag; }
  }
  float media = somma / (totale - lungo + 1);
  float chiarezza = media > 0 ? picco / media : 0;  // > 5: picco netto
  int blocchi = migliore / N;
  if (chiarezza > 5) ecoRitardo = blocchi;
  char out[220];
  snprintf(out, sizeof(out), "{\"ritardoMs\":%.1f,\"blocchi\":%d,\"chiarezza\":%.1f,\"usato\":%d,\"aecUs\":%u,\"aecUsMax\":%u,\"giroUsMax\":%u,\"micPersi\":%u}",
           migliore * 1000.0 / AUDIO_FS, blocchi, chiarezza, (int)ecoRitardo, (unsigned)aecUs, (unsigned)aecUsMax,
           (unsigned)giroUsMax, (unsigned)micPersi);
  Log.printf("Eco: ritardo %.1f ms (%d blocchi, chiarezza %.1f)\n", migliore * 1000.0 / AUDIO_FS, blocchi, chiarezza);
  return out;
}

// ============================================================
// Pulsante K2
// ============================================================
static void pulsanteLoop(void*) {
  int stabile = HIGH, ultimo = HIGH;
  uint32_t cambiato = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(10));
    if (aecCrash && millis() > 60000) aecCrash = 0;  // un minuto senza crash: l'AEC va
    int v = digitalRead(PIN_K2);
    if (v != ultimo) { ultimo = v; cambiato = millis(); continue; }
    if (v == stabile || millis() - cambiato < 30) continue;  // 30 ms di antirimbalzo
    stabile = v;
    if (v != LOW) continue;
    Log.println("SUONANO: pulsante premuto");
    enhSuonato();
    if (audioOk && dinDonLen && dinDonPos < 0) dinDonPos = 0;
  }
}

// ============================================================
// Microfono (già senza eco) per chi ascolta: un solo lettore alla volta
// ============================================================
bool campanelloAudio() { return audioOk; }

size_t campanelloMic(int16_t* mono, size_t n, uint32_t attesaMs) {
  if (!audioOk || !micBuf) return 0;
  if (!micVuole) xStreamBufferReset(micBuf);  // niente pezzi vecchi dall'ascolto precedente
  micUltima = millis();
  micVuole = true;
  return xStreamBufferReceive(micBuf, mono, n * 2, pdMS_TO_TICKS(attesaMs)) / 2;
}

// ============================================================
void campanelloPreinit() {
  pinMode(PIN_AMP, OUTPUT);
  digitalWrite(PIN_AMP, LOW);
}

void campanelloBegin() {
  pinMode(PIN_K2, INPUT_PULLUP);
  i2s.setPins(PIN_BCLK, PIN_LRCK, PIN_DOUT, PIN_DIN, PIN_MCLK);
  if (!i2s.begin(I2S_MODE_STD, AUDIO_FS, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Log.println("Audio: I2S non partito");
  } else {
    audioOk = codecBegin();
  }
  xTaskCreatePinnedToCore(pulsanteLoop, "pulsante", 3072, nullptr, 2, nullptr, 1);
  if (audioOk) {
    esp_reset_reason_t rr = esp_reset_reason();
    bool crash = rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT;
    if (aecCrashMagic != AEC_CRASH_MAGIC || !crash) { aecCrashMagic = AEC_CRASH_MAGIC; aecCrash = 0; }
    if (aecCrash < 2) {
      aecCrash++;  // azzerato dopo 60 s senza crash (campanelloPoll)
      // memoria dell'AEC in PSRAM: in quella interna (con l'alta qualità) non restava posto per WiFi e microSD
      aec_config_t c = {};
      c.mic_num = 1;
      c.ref_num = 1;
      c.out_num = 1;
      c.filter_length = 4;
      c.sample_rate = AUDIO_FS;
      c.caps = MALLOC_CAP_SPIRAM;
      c.mode = AEC_MODE_FD_LOW_COST;   // pensato per l'audio bidirezionale
      c.nlp_level = AEC_NLP_LEVEL_AGGR;
      size_t prima = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
      aec = aec_create_from_config(&c);
      Log.printf("AEC: %u byte di memoria interna usati\n", (unsigned)(prima - heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
      if (aec) N = aec_get_chunksize(aec);
    } else {
      Log.println("Cancellazione d'eco SALTATA: gli ultimi avvii con l'AEC sono finiti in un crash");
    }
    if (N < 64 || N > 1024) N = 256;
    ecoRitardo = ECO_RITARDO_MS * AUDIO_FS / 1000 / N;  // blocchi interi: il resto lo copre il filtro dell'AEC
    Log.printf("Cancellazione d'eco: %s (blocco %d campioni, memoria interna libera %u)\n",
               aec ? "pronta" : "NON disponibile, mezzo duplex", N, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    dinDonPrepara();
    voceBuf = xStreamBufferCreate(VOCE_BUF, 2);
    micBuf = xStreamBufferCreate(MIC_BUF, 2);
    misuraMic = (int16_t*)heap_caps_calloc(MISURA_BLOCCHI * N, 2, MALLOC_CAP_SPIRAM);
    misuraRumore = (int16_t*)heap_caps_calloc(2 * N, 2, MALLOC_CAP_SPIRAM);
    misuraFatta = xSemaphoreCreateBinary();
    xTaskCreatePinnedToCore(motore, "audio", 16384, nullptr, 5, nullptr, 1);
  }
  Log.printf("Campanello: pulsante K2 su GPIO%d, audio %s\n", PIN_K2, audioOk ? "pronto" : "NON disponibile");
}
#endif
