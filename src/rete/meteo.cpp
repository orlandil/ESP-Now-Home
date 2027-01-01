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
#include <Preferences.h>
#include <algorithm>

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

// ---- in più, ognuno acceso a parte (spenti di serie; NVS "meteo") ----
// Aria e pollini: Open-Meteo Air Quality (CAMS europeo), ogni ora dopo le previsioni.
// Allerte: MeteoAlarm (feeds.meteoalarm.org, per l'Italia i dati dell'Aeronautica Militare), per regione, ogni 3 ore.
// Il file dell'Italia è grande (~800 KB): si legge mentre arriva e si tiene solo la regione scelta.
#define ARIA_POLLINI   6
#define ALLERTE_MAX    6
#define ALLERTE_OGNI_MS (3UL * 3600 * 1000)
struct Aria { bool ok; int aqi; float pm25, pm10; float poll[ARIA_POLLINI]; time_t quando; };
struct Allerta { uint8_t livello; uint8_t tipo; time_t da, a; };   // livello 2 gialla, 3 arancione, 4 rossa
static const char* const POLLINI[ARIA_POLLINI] = {"ontano", "betulla", "graminacee", "artemisia", "olivo", "ambrosia"};
static const char* const POLLINI_API[ARIA_POLLINI] = {"alder_pollen", "birch_pollen", "grass_pollen", "mugwort_pollen", "olive_pollen", "ragweed_pollen"};
// awareness_type di MeteoAlarm (1..13)
static const char* const TIPI_ALLERTA[] = {"", "vento", "neve e ghiaccio", "temporali", "nebbia", "caldo", "freddo",
  "mareggiate", "incendi boschivi", "valanghe", "pioggia", "", "alluvioni", "pioggia e alluvioni"};
static Preferences prefs;
static bool ariaOn = false, allerteOn = false;
static char regione[32];                  // come in MeteoAlarm: "Lombardia", "Emilia e Romagna"...
static Aria aria;                         // sotto mtx
static Allerta allerte[ALLERTE_MAX];
static int nAllerte = 0;
static bool allerteLette = false;
static char allerteErr[64];
static volatile bool rileggiExtra = false;   // opzioni cambiate: di nuovo subito
static volatile uint32_t pilaMin = 0;        // byte di pila mai usati dal task (controllo, in meteoJson)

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

// ---------- aria e pollini ----------
static bool scaricaAria(float lat, float lon) {
  char url[400];
  String cur;
  for (const char* k : POLLINI_API) { cur += ","; cur += k; }
  snprintf(url, sizeof(url), "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.4f&longitude=%.4f"
           "&current=european_aqi,pm10,pm2_5%s&timezone=auto", lat, lon, cur.c_str());
  Corpo c = {(char*)ps_malloc(4096), 0, false};
  if (!c.buf) return false;
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.timeout_ms = 15000;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.event_handler = evento;
  cfg.user_data = &c;
  cfg.buffer_size = 1024;
  bool turno = tlsPrendi(30000);
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  esp_err_t err = h ? esp_http_client_perform(h) : ESP_FAIL;
  int stato = h ? esp_http_client_get_status_code(h) : 0;
  if (h) esp_http_client_cleanup(h);
  if (turno) tlsLascia();
  bool ok = false;
  if (err == ESP_OK && stato == 200 && !c.troppo) {
    JsonDocument d(&psAlloc);
    if (!deserializeJson(d, c.buf, c.len)) {
      JsonObject x = d["current"];
      Aria a = {};
      a.ok = true;
      a.aqi = x["european_aqi"] | -1;
      a.pm25 = x["pm2_5"] | NAN;
      a.pm10 = x["pm10"] | NAN;
      for (int k = 0; k < ARIA_POLLINI; k++) a.poll[k] = x[POLLINI_API[k]] | NAN;
      a.quando = time(nullptr);
      xSemaphoreTake(mtx, portMAX_DELAY);
      aria = a;
      xSemaphoreGive(mtx);
      nuovo = true;
      ok = true;
    }
  }
  free(c.buf);
  if (!ok) Serial.printf("Meteo: aria non letta (%d)\n", stato);
  return ok;
}

// ---------- allerte MeteoAlarm ----------
// "2026-12-29T23:59:00+01:00" -> epoch
static time_t isoEpoch(const char* s) {
  int Y, M, D, h, m, sec = 0, oh = 0, om = 0;
  char segno = '+';
  if (sscanf(s, "%d-%d-%dT%d:%d:%d%c%d:%d", &Y, &M, &D, &h, &m, &sec, &segno, &oh, &om) < 5) return 0;
  // giorni dal 1970 (algoritmo di Howard Hinnant)
  int y = Y - (M <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long giorni = era * 146097L + (long)doe - 719468L;
  long off = (oh * 3600L + om * 60L) * (segno == '-' ? -1 : 1);
  return (time_t)(giorni * 86400L + h * 3600L + m * 60L + sec - off);
}

// ArduinoJson legge la risposta a pezzi direttamente dalla connessione (niente 800 KB in memoria)
struct Lettore {
  esp_http_client_handle_t h;
  char* buf;
  int n = 0, i = 0;
  bool fine = false;
  int read() {
    if (i >= n) {
      if (fine) return -1;
      n = esp_http_client_read(h, buf, 1024);
      i = 0;
      if (n <= 0) { fine = true; return -1; }
    }
    return (uint8_t)buf[i++];
  }
  size_t readBytes(char* p, size_t k) {
    size_t c = 0;
    for (int x; c < k && (x = read()) >= 0;) p[c++] = (char)x;
    return c;
  }
};

// "Emilia e Romagna" = "emilia e romagna", "Trentino-Alto Adige" = "Trentino Alto Adige": solo le lettere
static bool stessaRegione(const char* a, const char* b) {
  for (;;) {
    while (*a && !isalpha((unsigned char)*a)) a++;
    while (*b && !isalpha((unsigned char)*b)) b++;
    if (!*a || !*b) return !*a && !*b;
    if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return false;
  }
}

static bool scaricaAllerte() {
  char reg[sizeof(regione)];
  xSemaphoreTake(mtx, portMAX_DELAY);
  strlcpy(reg, regione, sizeof(reg));
  xSemaphoreGive(mtx);
  if (!reg[0]) return false;
  char* buf = (char*)ps_malloc(1024);
  if (!buf) return false;
  esp_http_client_config_t cfg = {};
  cfg.url = "https://feeds.meteoalarm.org/api/v1/warnings/feeds-italy";
  cfg.timeout_ms = 20000;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.buffer_size = 2048;
  bool turno = tlsPrendi(30000);
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  int stato = -1;
  bool ok = false;
  Allerta nuove[ALLERTE_MAX];
  int n = 0;
  if (h && esp_http_client_open(h, 0) == ESP_OK) {
    esp_http_client_fetch_headers(h);
    stato = esp_http_client_get_status_code(h);
    if (stato == 200) {
      JsonDocument filtro;
      JsonObject f = filtro["warnings"][0]["alert"]["info"][0].to<JsonObject>();
      f["language"] = f["onset"] = f["expires"] = true;
      f["area"][0]["areaDesc"] = true;
      f["parameter"][0]["value"] = true;
      f["parameter"][0]["valueName"] = true;
      JsonDocument d(&psAlloc);
      Lettore l{h, buf};
      DeserializationError e = deserializeJson(d, l, DeserializationOption::Filter(filtro));
      if (!e) {
        time_t ora = time(nullptr);
        for (JsonObjectConst w : d["warnings"].as<JsonArrayConst>())
          for (JsonObjectConst i : w["alert"]["info"].as<JsonArrayConst>()) {
            if (strncmp(i["language"] | "", "it", 2)) continue;   // c'è anche in inglese: una volta sola
            bool qui = false;
            for (JsonObjectConst a : i["area"].as<JsonArrayConst>()) if (stessaRegione(a["areaDesc"] | "", reg)) qui = true;
            if (!qui) continue;
            int livello = 0, tipo = 0;
            for (JsonObjectConst p : i["parameter"].as<JsonArrayConst>()) {
              const char* nome = p["valueName"] | "";
              if (!strcmp(nome, "awareness_level")) livello = atoi(p["value"] | "0");
              else if (!strcmp(nome, "awareness_type")) tipo = atoi(p["value"] | "0");
            }
            time_t da = isoEpoch(i["onset"] | ""), fino = isoEpoch(i["expires"] | "");
            if (livello < 2 || livello > 4 || tipo <= 0 || tipo >= (int)(sizeof(TIPI_ALLERTA) / sizeof(*TIPI_ALLERTA)) ||
                !TIPI_ALLERTA[tipo][0] || fino <= ora || da > ora + 48 * 3600)
              continue;
            int k = 0;   // stesso tipo: si tiene la più grave (e la più lunga)
            while (k < n && nuove[k].tipo != tipo) k++;
            if (k == n) { if (n >= ALLERTE_MAX) continue; nuove[n++] = {(uint8_t)livello, (uint8_t)tipo, da, fino}; }
            else if (livello > nuove[k].livello || (livello == nuove[k].livello && fino > nuove[k].a)) nuove[k] = {(uint8_t)livello, (uint8_t)tipo, da, fino};
          }
        ok = true;
      } else Serial.printf("Meteo: allerte non leggibili (%s)\n", e.c_str());
    }
  }
  if (h) { esp_http_client_close(h); esp_http_client_cleanup(h); }
  if (turno) tlsLascia();
  free(buf);
  std::sort(nuove, nuove + n, [](const Allerta& a, const Allerta& b) { return a.livello > b.livello; });
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (ok) {
    memcpy(allerte, nuove, n * sizeof(Allerta));
    nAllerte = n;
    allerteLette = true;
    allerteErr[0] = 0;
  } else snprintf(allerteErr, sizeof(allerteErr), stato < 0 ? "MeteoAlarm non raggiungibile" : "MeteoAlarm ha risposto %d", stato);
  xSemaphoreGive(mtx);
  nuovo = true;
  Serial.printf("Meteo: allerte %s, %d per %s\n", ok ? "lette" : "non lette", n, reg);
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
    static uint32_t ultimaPrev = 0, ultimaAllerte = 0;
    static bool primaPrev = false;
    bool extra = rileggiExtra;
    rileggiExtra = false;
    if (!extra || !primaPrev) {   // opzioni cambiate: solo le cose in più, non di nuovo le previsioni
      attesa = scarica(lat, lon) ? METEO_OGNI_MS : METEO_RIPROVA_MS;
      primaPrev = true;
      ultimaPrev = millis();
    } else attesa = METEO_OGNI_MS - std::min<uint32_t>(METEO_OGNI_MS, millis() - ultimaPrev);
    // a scaglioni, una connessione dopo l'altra con una pausa: aria ogni ora, allerte ogni 3 ore
    if (ariaOn) { vTaskDelay(pdMS_TO_TICKS(3000)); scaricaAria(lat, lon); }
    if (allerteOn && (extra || !ultimaAllerte || millis() - ultimaAllerte >= ALLERTE_OGNI_MS)) {
      vTaskDelay(pdMS_TO_TICKS(3000));
      ultimaAllerte = scaricaAllerte() ? millis() : millis() - ALLERTE_OGNI_MS + 30 * 60 * 1000UL;   // non riuscito: fra 30 min
    }
    if (attesa < 60000) attesa = 60000;
    pilaMin = uxTaskGetStackHighWaterMark(nullptr);
  }
}

void meteoBegin() {
  mtx = xSemaphoreCreateMutex();
  prefs.begin("meteo", false);
  ariaOn = prefs.getBool("aria", false);
  allerteOn = prefs.getBool("allerte", false);
  prefs.getString("regione", regione, sizeof(regione));
  dati = (Meteo*)heap_caps_calloc(1, sizeof(Meteo), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!dati) dati = (Meteo*)calloc(1, sizeof(Meteo));
  // 8 KB: la connessione TLS usa soprattutto l'heap, non lo stack
  xTaskCreatePinnedToCore(meteoTask, "meteo", 8192, nullptr, 1, &task, 0);
}

void meteoAggiorna() {
  if (task) xTaskNotifyGive(task);
}

// {aria, allerte, regione} (ognuno facoltativo); true = cambiato
bool meteoOpzioni(JsonObjectConst d) {
  if (!d["aria"].isNull()) { ariaOn = d["aria"] | false; prefs.putBool("aria", ariaOn); }
  if (!d["allerte"].isNull()) { allerteOn = d["allerte"] | false; prefs.putBool("allerte", allerteOn); }
  if (d["regione"].is<const char*>()) {
    xSemaphoreTake(mtx, portMAX_DELAY);
    strlcpy(regione, d["regione"] | "", sizeof(regione));
    nAllerte = 0;
    allerteLette = false;
    xSemaphoreGive(mtx);
    prefs.putString("regione", regione);
  }
  if (!ariaOn) { xSemaphoreTake(mtx, portMAX_DELAY); aria.ok = false; xSemaphoreGive(mtx); }
  if (!allerteOn) { xSemaphoreTake(mtx, portMAX_DELAY); nAllerte = 0; allerteLette = false; xSemaphoreGive(mtx); }
  rileggiExtra = true;
  meteoAggiorna();
  nuovo = true;
  return true;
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
  JsonObject op = o["opz"].to<JsonObject>();
  op["aria"] = ariaOn;
  op["allerte"] = allerteOn;
  op["regione"] = (const char*)regione;
  if (pilaMin) op["pila"] = pilaMin;
  xSemaphoreTake(mtx, portMAX_DELAY);
  Aria ar = aria;
  Allerta al[ALLERTE_MAX];
  int na = nAllerte;
  memcpy(al, allerte, sizeof(al));
  bool lette = allerteLette;
  char aErr[sizeof(allerteErr)];
  strlcpy(aErr, allerteErr, sizeof(aErr));
  xSemaphoreGive(mtx);
  if (ariaOn && ar.ok) {
    JsonObject x = o["aria"].to<JsonObject>();
    if (ar.aqi >= 0) x["aqi"] = ar.aqi;
    if (!isnan(ar.pm25)) x["pm25"] = arrot(ar.pm25);
    if (!isnan(ar.pm10)) x["pm10"] = arrot(ar.pm10);
    JsonArray pl = x["pollini"].to<JsonArray>();   // [nome, granuli/m³], solo quelli presenti
    for (int k = 0; k < ARIA_POLLINI; k++)
      if (!isnan(ar.poll[k]) && ar.poll[k] >= 1) { JsonArray p = pl.add<JsonArray>(); p.add(POLLINI[k]); p.add((int)lroundf(ar.poll[k])); }
  }
  if (allerteOn && (lette || aErr[0])) {
    JsonArray x = o["allerte"].to<JsonArray>();   // [{l: 2 gialla, 3 arancione, 4 rossa; t: tipo; da, a: epoch}]
    time_t ora = time(nullptr);
    for (int k = 0; k < na; k++) {
      if (al[k].a <= ora) continue;
      JsonObject j = x.add<JsonObject>();
      j["l"] = al[k].livello;
      j["t"] = TIPI_ALLERTA[al[k].tipo];
      j["da"] = (uint32_t)al[k].da;
      j["a"] = (uint32_t)al[k].a;
    }
    if (aErr[0]) o["allerteErr"] = (const char*)aErr;
  }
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
