#include "meteo.h"
#include "casa.h"
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include "tls_turno.h"
#include <freertos/semphr.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <time.h>

void uiMeteo();  // in web.cpp

#define METEO_GIORNI     3
#define METEO_OGNI_MS    (60UL * 60 * 1000)  // dati buoni: di nuovo tra un'ora
#define METEO_RIPROVA_MS (5UL * 60 * 1000)   // errore: riprova tra 5 minuti
#define METEO_MAX_BYTE   16384               // la risposta è di ~6 KB (con le 72 ore), in PSRAM

// Condizioni con i nomi di Home Assistant; nelle ore si tiene solo l'indice (la struttura resta piccola)
static const char* const CONDIZIONI[] = {"sunny", "clear-night", "partlycloudy", "cloudy", "fog", "rainy", "pouring",
                                         "snowy-rainy", "snowy", "lightning-rainy", "exceptional"};
#define N_COND (sizeof(CONDIZIONI) / sizeof(*CONDIZIONI))

struct Ora {       // previsione di un'ora (per il dettaglio di un giorno sulla pagina e sui pannelli)
  float temp;
  uint8_t cond;    // indice in CONDIZIONI
  int8_t prob;     // probabilità di pioggia in %, -1 = non data
  uint16_t mm10;   // pioggia in decimi di mm
  uint8_t vento;   // km/h
};
struct Giorno {
  char data[11];   // AAAA-MM-GG
  char cond[18];
  int codice;      // codice WMO di Open-Meteo
  float min, max;
  int pioggia;     // probabilità massima di pioggia in %, -1 = non data
  float mm;        // pioggia totale prevista, NAN = non data
  int vento;       // vento massimo in km/h, -1 = non dato
  float uv;        // indice UV massimo, NAN = non dato
  char alba[6], tramonto[6];   // "HH:MM"
  int nOre;
  Ora ore[24];
};
struct Meteo {
  bool ok;              // c'è almeno un aggiornamento riuscito
  time_t quando;        // ora dell'ultimo aggiornamento riuscito
  float temp;           // adesso
  char cond[18];
  int codice;
  int n;
  Giorno g[METEO_GIORNI];
  char errore[96];      // ultimo errore ("" = l'ultimo tentativo è andato bene)
};

static Meteo* dati;                   // in PSRAM; letto dal loop, scritto dal task (con il mutex)
static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static volatile bool nuovo = false;   // dati o errore nuovi: avvisare pagina e HMI

// Codici WMO (https://open-meteo.com/en/docs, "Weather variable documentation") → condizioni di Home Assistant
static const char* condizione(int c, bool giorno) {
  switch (c) {
    case 0: return giorno ? "sunny" : "clear-night";
    case 1: case 2: return "partlycloudy";
    case 3: return "cloudy";
    case 45: case 48: return "fog";
    case 51: case 53: case 55: case 56: case 57: case 61: case 63: case 80: case 81: return "rainy";
    case 65: case 82: return "pouring";
    case 66: case 67: return "snowy-rainy";
    case 71: case 73: case 75: case 77: case 85: case 86: return "snowy";
    case 95: case 96: case 99: return "lightning-rainy";
  }
  return "exceptional";
}

// Condizione di un giorno. Il weather_code giornaliero di Open-Meteo è la condizione PEGGIORE della giornata: un'ora
// di nebbia gelata all'alba fa "pioggerella gelata" anche con 0 % di probabilità e niente pioggia, mentre gli altri
// meteo mostrano la condizione tipica. Quindi: pioggia, neve o temporale solo se ne cade abbastanza (almeno
// PIOGGIA_MIN_MM e probabilità almeno PIOGGIA_MIN_PROB); nebbia o precipitazione trascurabile = icona dalla
// nuvolosità media del giorno. Il tempo attuale invece resta quello vero (se adesso c'è nebbia, è nebbia).
// Lo stesso per un'ora sola, con soglie più basse (0,1 mm, 30 %); lì la nebbia resta nebbia: è quella prevista.
#define PIOGGIA_MIN_MM   1.0f
#define PIOGGIA_MIN_PROB 40
#define ORA_MIN_MM       0.1f
#define ORA_MIN_PROB     30
static const char* condizioneSoglie(int c, float mm, int prob, int nuvole, bool giorno, float mmMin, int probMin,
                                    bool nebbiaVera) {
  bool nebbia = c == 45 || c == 48;
  bool cade = c >= 51;
  bool poca = (!isnan(mm) && mm < mmMin) || (prob >= 0 && prob < probMin);
  if (!((nebbia && !nebbiaVera) || (cade && poca))) return condizione(c, giorno);
  if (nuvole < 0) return nebbia ? "fog" : "cloudy";
  return nuvole < 25 ? (giorno ? "sunny" : "clear-night") : nuvole < 70 ? "partlycloudy" : "cloudy";
}
static const char* condizioneGiorno(int c, float mm, int prob, int nuvole) {
  return condizioneSoglie(c, mm, prob, nuvole, true, PIOGGIA_MIN_MM, PIOGGIA_MIN_PROB, false);
}
static uint8_t indiceCond(const char* c) {
  for (size_t i = 0; i < N_COND; i++) if (!strcmp(CONDIZIONI[i], c)) return i;
  return N_COND - 1;
}

// la risposta si legge con la memoria in PSRAM: quella interna serve a WiFi e TLS
struct PsAlloc : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsAlloc psAlloc;

static void setErrore(const char* e) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  strlcpy(dati->errore, e, sizeof(dati->errore));
  xSemaphoreGive(mtx);
  nuovo = true;
}

struct Corpo { char* buf; size_t len; bool troppo; };

static esp_err_t evento(esp_http_client_event_t* e) {
  Corpo* c = (Corpo*)e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && c) {
    if (c->len + e->data_len >= METEO_MAX_BYTE) c->troppo = true;
    else {
      memcpy(c->buf + c->len, e->data, e->data_len);
      c->len += e->data_len;
    }
  }
  return ESP_OK;
}

// Un tentativo: true se i dati sono arrivati e letti
static bool scarica(float lat, float lon) {
  char url[512];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum,"
           "cloud_cover_mean,wind_speed_10m_max,uv_index_max,sunrise,sunset"
           "&hourly=temperature_2m,weather_code,precipitation_probability,precipitation,cloud_cover,is_day,"
           "wind_speed_10m"
           "&timezone=auto&forecast_days=%d",
           lat, lon, METEO_GIORNI);
  Corpo c = {(char*)ps_malloc(METEO_MAX_BYTE), 0, false};
  if (!c.buf) { setErrore("memoria esaurita"); return false; }
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.timeout_ms = 15000;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.event_handler = evento;
  cfg.user_data = &c;
  cfg.buffer_size = 1024;
  bool turno = tlsPrendi(30000);   // una connessione HTTPS alla volta (tls_turno.h)
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  esp_err_t err = h ? esp_http_client_perform(h) : ESP_FAIL;
  int stato = h ? esp_http_client_get_status_code(h) : 0;
  char perche[56];
  if (err != ESP_OK) tlsErrore(h, err, perche, sizeof(perche));
  if (h) esp_http_client_cleanup(h);
  if (turno) tlsLascia();
  bool ok = false;
  char e[96];
  if (err != ESP_OK) snprintf(e, sizeof(e), "Open-Meteo non raggiungibile (%s)", perche);
  else if (stato != 200) snprintf(e, sizeof(e), "Open-Meteo ha risposto %d", stato);
  else if (c.troppo) strlcpy(e, "risposta troppo lunga", sizeof(e));
  else {
    JsonDocument d(&psAlloc);
    if (deserializeJson(d, c.buf, c.len)) strlcpy(e, "risposta non leggibile", sizeof(e));
    else {
      Meteo* mp = (Meteo*)heap_caps_calloc(1, sizeof(Meteo), MALLOC_CAP_SPIRAM);   // ~2 KB: non sullo stack del task
      if (!mp) { free(c.buf); setErrore("memoria esaurita"); return false; }
      Meteo& m = *mp;
      JsonObject cur = d["current"];
      JsonObject day = d["daily"];
      m.temp = cur["temperature_2m"] | NAN;
      m.codice = cur["weather_code"] | -1;
      strlcpy(m.cond, condizione(m.codice, (cur["is_day"] | 1) != 0), sizeof(m.cond));
      JsonArray date = day["time"];
      for (int i = 0; i < METEO_GIORNI && i < (int)date.size(); i++) {
        Giorno& g = m.g[m.n++];
        strlcpy(g.data, date[i] | "", sizeof(g.data));
        g.codice = day["weather_code"][i] | -1;
        g.min = day["temperature_2m_min"][i] | NAN;
        g.max = day["temperature_2m_max"][i] | NAN;
        g.pioggia = day["precipitation_probability_max"][i].isNull() ? -1 : (int)(day["precipitation_probability_max"][i] | 0);
        float mm = day["precipitation_sum"][i].isNull() ? NAN : (float)(day["precipitation_sum"][i] | 0.0f);
        int nuvole = day["cloud_cover_mean"][i].isNull() ? -1 : (int)lroundf(day["cloud_cover_mean"][i] | 0.0f);
        strlcpy(g.cond, condizioneGiorno(g.codice, mm, g.pioggia, nuvole), sizeof(g.cond));
        g.mm = mm;
        g.vento = day["wind_speed_10m_max"][i].isNull() ? -1 : (int)lroundf(day["wind_speed_10m_max"][i] | 0.0f);
        g.uv = day["uv_index_max"][i].isNull() ? NAN : (float)(day["uv_index_max"][i] | 0.0f);
        const char* al = day["sunrise"][i] | "";   // "2026-12-12T07:44"
        const char* tr = day["sunset"][i] | "";
        strlcpy(g.alba, strlen(al) >= 16 ? al + 11 : "", sizeof(g.alba));
        strlcpy(g.tramonto, strlen(tr) >= 16 ? tr + 11 : "", sizeof(g.tramonto));
      }
      // ore: 24 per giorno, nell'ordine dei giorni (timezone=auto: ore locali)
      JsonObject hr = d["hourly"];
      JsonArray ht = hr["time"];
      for (size_t k = 0; k < ht.size(); k++) {
        const char* t = ht[k] | "";
        int gi = -1;
        for (int i = 0; i < m.n; i++) if (!strncmp(t, m.g[i].data, 10)) gi = i;
        if (gi < 0 || strlen(t) < 13) continue;
        Giorno& g = m.g[gi];
        int h = atoi(t + 11);
        if (h < 0 || h > 23) continue;
        Ora& o = g.ore[h];
        if (h >= g.nOre) g.nOre = h + 1;
        float mm = hr["precipitation"][k].isNull() ? NAN : (float)(hr["precipitation"][k] | 0.0f);
        int prob = hr["precipitation_probability"][k].isNull() ? -1 : (int)(hr["precipitation_probability"][k] | 0);
        int nuv = hr["cloud_cover"][k].isNull() ? -1 : (int)(hr["cloud_cover"][k] | 0);
        o.temp = hr["temperature_2m"][k] | NAN;
        o.prob = prob;
        o.mm10 = isnan(mm) ? 0 : (uint16_t)lroundf(mm * 10);
        o.vento = (uint8_t)std::min(255L, lroundf(hr["wind_speed_10m"][k] | 0.0f));
        o.cond = indiceCond(condizioneSoglie(hr["weather_code"][k] | -1, mm, prob, nuv, (hr["is_day"][k] | 1) != 0,
                                             ORA_MIN_MM, ORA_MIN_PROB, true));
      }
      if (!m.n || isnan(m.temp)) strlcpy(e, "dati mancanti nella risposta", sizeof(e));
      else {
        m.ok = true;
        m.quando = time(nullptr);
        xSemaphoreTake(mtx, portMAX_DELAY);
        *dati = m;
        xSemaphoreGive(mtx);
        nuovo = true;
        ok = true;
      }
      heap_caps_free(mp);
    }
  }
  free(c.buf);
  if (!ok) {
    Serial.printf("Meteo: %s\n", e);
    setErrore(e);
  }
  return ok;
}

static void meteoTask(void*) {
  uint32_t attesa = 0;  // ms prima del prossimo tentativo
  for (;;) {
    // svegliato prima del tempo da meteoAggiorna(); controlla ogni 10 s se le condizioni ci sono
    uint32_t t0 = millis();
    while (millis() - t0 < attesa) {
      if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000))) break;
    }
    float lat, lon;
    if (WiFi.status() != WL_CONNECTED || !casaOraValida() || !casaPosizione(lat, lon)) {
      attesa = 10000;  // senza WiFi, ora o posizione non si può: si riguarda tra poco
      continue;
    }
    attesa = scarica(lat, lon) ? METEO_OGNI_MS : METEO_RIPROVA_MS;
  }
}

void meteoBegin() {
  mtx = xSemaphoreCreateMutex();
  dati = (Meteo*)heap_caps_calloc(1, sizeof(Meteo), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!dati) dati = (Meteo*)calloc(1, sizeof(Meteo));
  // 8 KB: la connessione TLS usa soprattutto l'heap, non lo stack
  xTaskCreatePinnedToCore(meteoTask, "meteo", 8192, nullptr, 1, &task, 0);
}

void meteoAggiorna() {
  if (task) xTaskNotifyGive(task);
}

void meteoPoll() {
  if (!nuovo) return;
  nuovo = false;
  uiMeteo();
}

bool meteoPronto() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = dati->ok;
  xSemaphoreGive(mtx);
  return ok;
}

static float arrot(float v) { return roundf(v * 10) / 10; }

void meteoJson(JsonObject o) {
  static Meteo* mp = (Meteo*)heap_caps_calloc(1, sizeof(Meteo), MALLOC_CAP_SPIRAM);   // copia: solo da loop()
  if (!mp) return;
  Meteo& m = *mp;
  xSemaphoreTake(mtx, portMAX_DELAY);
  m = *dati;
  xSemaphoreGive(mtx);
  o["ok"] = m.ok;
  if (m.errore[0]) o["errore"] = m.errore;
  if (!m.ok) return;
  o["ora"] = (uint32_t)m.quando;
  JsonObject a = o["attuale"].to<JsonObject>();
  a["temp"] = arrot(m.temp);
  a["cond"] = m.cond;
  a["codice"] = m.codice;
  JsonArray gg = o["giorni"].to<JsonArray>();
  String testo;  // "cond;min;max|..." come il vecchio sensore di Home Assistant (lo leggono i pannelli HMI)
  for (int i = 0; i < m.n; i++) {
    const Giorno& g = m.g[i];
    JsonObject j = gg.add<JsonObject>();
    j["data"] = (const char*)g.data;   // con il cast ArduinoJson copia: un char[] const lo terrebbe come puntatore (e m è locale)
    j["cond"] = (const char*)g.cond;
    j["codice"] = g.codice;
    j["min"] = arrot(g.min);
    j["max"] = arrot(g.max);
    if (g.pioggia >= 0) j["pioggia"] = g.pioggia;
    if (!isnan(g.mm)) j["mm"] = arrot(g.mm);
    if (g.vento >= 0) j["vento"] = g.vento;
    if (!isnan(g.uv)) j["uv"] = arrot(g.uv);
    if (g.alba[0]) j["alba"] = (const char*)g.alba;
    if (g.tramonto[0]) j["tramonto"] = (const char*)g.tramonto;
    // ore: [temperatura, condizione, probabilità di pioggia (-1 = non data), mm, vento km/h], indice = ora del giorno
    JsonArray ore = j["ore"].to<JsonArray>();
    for (int h = 0; h < g.nOre; h++) {
      const Ora& x = g.ore[h];
      JsonArray r = ore.add<JsonArray>();
      r.add(arrot(x.temp));
      r.add(CONDIZIONI[x.cond < N_COND ? x.cond : N_COND - 1]);
      r.add(x.prob);
      r.add(x.mm10 / 10.0f);
      r.add(x.vento);
    }
    if (i) testo += '|';
    testo += String(g.cond) + ';' + String((int)lroundf(g.min)) + ';' + String((int)lroundf(g.max));
  }
  o["testo"] = testo;
}

void meteoPrint() {
  static Meteo* mp = (Meteo*)heap_caps_calloc(1, sizeof(Meteo), MALLOC_CAP_SPIRAM);
  if (!mp) return;
  Meteo& m = *mp;
  xSemaphoreTake(mtx, portMAX_DELAY);
  m = *dati;
  xSemaphoreGive(mtx);
  float lat, lon;
  if (!casaPosizione(lat, lon)) Serial.println("Meteo: manca la posizione della casa (Impostazioni -> Generali -> Casa)");
  if (!m.ok) {
    Serial.printf("Meteo: nessun dato ancora%s%s\n", m.errore[0] ? " - " : "", m.errore);
    return;
  }
  struct tm t;
  localtime_r(&m.quando, &t);
  Serial.printf("Meteo delle %02d:%02d: adesso %.1f °C, %s\n", t.tm_hour, t.tm_min, m.temp, m.cond);
  for (int i = 0; i < m.n; i++)
    Serial.printf("  %s  %-16s %5.1f / %5.1f °C  pioggia %d%%\n", m.g[i].data, m.g[i].cond, m.g[i].min, m.g[i].max,
                  m.g[i].pioggia);
  if (m.errore[0]) Serial.printf("  ultimo tentativo: %s\n", m.errore);
}
