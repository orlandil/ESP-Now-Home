#include "audio.h"
#include <Arduino.h>
#include <ESP_I2S.h>
#include <esp_heap_caps.h>
#include <freertos/stream_buffer.h>
#include "esp_aec.h"

#define SPK_PRE   3200     // byte: si comincia a suonare con 0,1 s di riserva (assorbe i ritardi della rete)
#define SPK_MAX   9600     // oltre 0,3 s di ritardo i pezzi nuovi si buttano
#define SPK_BUF   16384
#define SPK_GAIN  4.0f     // il microfono del citofono è basso (come la pagina)
#define SPK_PEAK  30000.0f // limitatore: oltre si abbassa il guadagno invece di saturare
#define MIC_BUF   16384    // byte: 0,5 s di microfono pulito per la rete
#define MIC_SHIFT 13       // INMP441: 24 bit in parole da 32; >> 13 = 16 bit con guadagno 8
#define RIF_MAX   16       // blocchi suonati ricordati per l'AEC
#define ECO_RITARDO_MS 91  // dall'invio al DMA all'eco nel microfono: misurato sul citofono (stesso DMA); da
                           // misurare sul pannello quando c'è il microfono

static I2SClass i2s;
static StreamBufferHandle_t spkBuf = nullptr, micBuf = nullptr;
static TaskHandle_t motoreTask = nullptr;
static volatile bool attivo = false, fermato = true;
static aec_handle_t* aec = nullptr;
static int N = 256;  // campioni per blocco (quelli dell'AEC quando c'è)
static int ecoRitardo = 0;
static int pinBclk = AUDIO_PIN_BCLK, pinLrclk = AUDIO_PIN_LRCLK, pinDout = AUDIO_PIN_DOUT;  // audioProva li cambia
static volatile bool inProva = false;

static int16_t* buffer(size_t campioni) {
  void* p = heap_caps_aligned_alloc(16, campioni * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_aligned_alloc(16, campioni * 2, MALLOC_CAP_SPIRAM);
  if (p) memset(p, 0, campioni * 2);
  return (int16_t*)p;
}

static void motore(void*) {
  int16_t* fuori = buffer(N);
  int16_t* mic = buffer(N);
  int16_t* pulito = buffer(N);
  int16_t* rif = audioHaMic() ? buffer(RIF_MAX * N) : nullptr;
  int32_t* st = (int32_t*)heap_caps_malloc(N * 8, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);  // stereo 32 bit
  if (!fuori || !mic || !pulito || !st || (audioHaMic() && !rif)) {
    Serial.println("Audio: memoria insufficiente");
    motoreTask = nullptr;
    vTaskDelete(nullptr);
  }
  for (;;) {
    if (!attivo) {
      fermato = true;
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);  // svegliato da audioAvvia()
      continue;
    }
    fermato = false;
    int rifPos = 0;
    bool riempi = true;
    uint32_t riempiDa = millis();
    memset(rif ? rif : fuori, 0, rif ? RIF_MAX * N * 2 : N * 2);
    while (attivo) {
      // 1) voce del citofono, con la riserva iniziale
      size_t n = 0;
      if (!(riempi && xStreamBufferBytesAvailable(spkBuf) < SPK_PRE && millis() - riempiDa < 300)) {
        n = xStreamBufferReceive(spkBuf, fuori, N * 2, 0) / 2;
        riempi = n == 0;
        if (riempi) riempiDa = millis();
      }
      if (n < (size_t)N) memset(fuori + n, 0, (N - n) * 2);
      // 2) altoparlante (si blocca finché il DMA ha posto: è il ritmo del giro); stessa voce sui due canali
      for (int k = 0; k < N; k++) st[2 * k] = st[2 * k + 1] = (int32_t)fuori[k] << 16;
      i2s.write((uint8_t*)st, N * 8);
      if (!audioHaMic()) continue;
      // 3) microfono (canale sinistro)
      size_t letti = i2s.readBytes((char*)st, N * 8) / 8;
      for (size_t k = 0; k < (size_t)N; k++) {
        int32_t v = k < letti ? st[2 * k] >> MIC_SHIFT : 0;
        mic[k] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
      }
      memcpy(rif + rifPos * N, fuori, N * 2);
      // 4) eco tolta e microfono alla rete
      const int16_t* r = rif + ((rifPos - ecoRitardo + RIF_MAX) % RIF_MAX) * N;
      if (aec) aec_process(aec, mic, (int16_t*)r, pulito);
      else memcpy(pulito, mic, N * 2);
      xStreamBufferSend(micBuf, pulito, N * 2, 0);  // pieno: il blocco si perde
      rifPos = (rifPos + 1) % RIF_MAX;
    }
    // fine chiamata: un po' di silenzio, così il DMA non ripete l'ultimo pezzo
    memset(st, 0, N * 8);
    for (int k = 0; k < 4; k++) i2s.write((uint8_t*)st, N * 8);
  }
}

void audioBegin() {
  spkBuf = xStreamBufferCreate(SPK_BUF, 2);
  if (audioHaMic()) {
    micBuf = xStreamBufferCreate(MIC_BUF, 2);
    aec_config_t c = {};
    c.mic_num = 1;
    c.ref_num = 1;
    c.out_num = 1;
    c.filter_length = 4;
    c.sample_rate = AUDIO_FS;
    c.caps = MALLOC_CAP_SPIRAM;        // in quella interna non resta posto per WiFi e schermo
    c.mode = AEC_MODE_FD_LOW_COST;     // pensato per l'audio bidirezionale
    c.nlp_level = AEC_NLP_LEVEL_AGGR;
    aec = aec_create_from_config(&c);
    if (aec) N = aec_get_chunksize(aec);
    if (N < 64 || N > 1024) N = 256;
    ecoRitardo = ECO_RITARDO_MS * AUDIO_FS / 1000 / N;
  }
  xTaskCreatePinnedToCore(motore, "audio", 12288, nullptr, 5, &motoreTask, 0);
  Serial.printf("Audio: altoparlante BCLK %d LRCLK %d DOUT %d, microfono %s%s\n", AUDIO_PIN_BCLK, AUDIO_PIN_LRCLK,
                AUDIO_PIN_DOUT, audioHaMic() ? "su GPIO" : "non montato", audioHaMic() ? String(AUDIO_PIN_MIC).c_str() : "");
  if (audioHaMic()) Serial.printf("Cancellazione d'eco: %s (blocco %d campioni)\n", aec ? "pronta" : "NON disponibile", N);
}

bool audioHaMic() { return AUDIO_PIN_MIC >= 0; }
bool audioAttivo() { return attivo; }

void audioAvvia() {
  if (attivo || !motoreTask) return;
  while (!fermato) delay(5);  // la chiamata prima sta ancora chiudendo
  i2s.setPins(pinBclk, pinLrclk, pinDout, AUDIO_PIN_MIC);
  if (!i2s.begin(I2S_MODE_STD, AUDIO_FS, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("Audio: I2S non partito");
    return;
  }
  xStreamBufferReset(spkBuf);
  if (micBuf) xStreamBufferReset(micBuf);
  attivo = true;
  xTaskNotifyGive(motoreTask);
}

void audioFerma() {
  if (!attivo) return;
  attivo = false;
  uint32_t t0 = millis();
  while (!fermato && millis() - t0 < 500) delay(5);
  i2s.end();
}

void audioAltoparlante(const int16_t* pcm, size_t n) {
  if (!attivo || !n || n > 2048) return;
  if (xStreamBufferBytesAvailable(spkBuf) > SPK_MAX) return;
  int16_t b[n];
  // guadagno con limitatore: il picco del pezzo decide quanto si può alzare, il guadagno risale piano
  int picco = 1;
  for (size_t i = 0; i < n; i++) picco = std::max(picco, abs((int)pcm[i]));
  static float g = SPK_GAIN;
  g = std::min(SPK_PEAK / picco, std::min(SPK_GAIN, g * 1.05f));
  for (size_t i = 0; i < n; i++) b[i] = (int16_t)lroundf(pcm[i] * g);
  xStreamBufferSend(spkBuf, b, n * 2, 0);
}

size_t audioMicLeggi(int16_t* pcm, size_t n) {
  if (!micBuf || xStreamBufferBytesAvailable(micBuf) < n * 2) return 0;
  return xStreamBufferReceive(micBuf, pcm, n * 2, 0) / 2;
}

// Suono di prova (tre note e un bip lungo, ~2,5 s) con i pin dati, per trovare quelli giusti dell'amplificatore.
// Le note vanno direttamente nel buffer dell'altoparlante, senza il guadagno della voce del citofono.
static int provaVol = 30;
static void prova(void*) {
  static const float NOTE[] = {523.25f, 659.25f, 783.99f, 1000.0f};
  static const int DURATA_MS[] = {350, 350, 350, 900};
  const float amp = 32000.0f * provaVol / 100;
  int16_t b[320];
  for (int i = 0; i < 4; i++) {
    int tot = AUDIO_FS * DURATA_MS[i] / 1000;
    for (int k = 0; k < tot; k += 320) {
      int n = std::min(320, tot - k);
      for (int j = 0; j < n; j++) {
        int t = k + j;
        float inv = std::min(1.0f, std::min(t, tot - t) / 400.0f);  // attacco e coda morbidi: niente clic
        b[j] = (int16_t)(amp * inv * sinf(2 * PI * NOTE[i] * t / AUDIO_FS));
      }
      while (xStreamBufferBytesAvailable(spkBuf) > SPK_MAX) delay(5);
      xStreamBufferSend(spkBuf, b, n * 2, portMAX_DELAY);
    }
  }
  while (xStreamBufferBytesAvailable(spkBuf)) delay(10);
  delay(200);
  audioFerma();
  pinBclk = AUDIO_PIN_BCLK; pinLrclk = AUDIO_PIN_LRCLK; pinDout = AUDIO_PIN_DOUT;
  inProva = false;
  vTaskDelete(nullptr);
}

bool audioProva(int bclk, int lrclk, int dout, int volume) {
  if (attivo || inProva || !motoreTask) return false;
  inProva = true;
  pinBclk = bclk; pinLrclk = lrclk; pinDout = dout;
  provaVol = volume < 1 ? 1 : volume > 100 ? 100 : volume;
  Serial.printf("Audio: prova con BCLK %d LRCLK %d DOUT %d, volume %d %%\n", bclk, lrclk, dout, provaVol);
  audioAvvia();
  if (!attivo) { inProva = false; return false; }
  xTaskCreatePinnedToCore(prova, "prova", 4096, nullptr, 4, nullptr, 0);
  return true;
}
