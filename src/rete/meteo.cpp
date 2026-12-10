#include "meteo.h"
#include "casa.h"
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include "tls_turno.h"
#include <freertos/semphr.h>
#include <math.h>
#include <time.h>

void uiMeteo();  // in web.cpp

#define METEO_GIORNI     3
#define METEO_OGNI_MS    (60UL * 60 * 1000)  // dati buoni: di nuovo tra un'ora
#define METEO_RIPROVA_MS (5UL * 60 * 1000)   // errore: riprova tra 5 minuti
#define METEO_MAX_BYTE   4096                // la risposta è di ~1 KB

struct Giorno {
  char data[11];   // AAAA-MM-GG
  char cond[18];
  int codice;      // codice WMO di Open-Meteo
  float min, max;
  int pioggia;     // probabilità massima di pioggia in %, -1 = non data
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

static Meteo dati;                    // letto dal loop, scritto dal task (con il mutex)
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

static void setErrore(const char* e) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  strlcpy(dati.errore, e, sizeof(dati.errore));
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
  char url[320];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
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
    JsonDocument d;
    if (deserializeJson(d, c.buf, c.len)) strlcpy(e, "risposta non leggibile", sizeof(e));
    else {
      Meteo m = {};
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
        strlcpy(g.cond, condizione(g.codice, true), sizeof(g.cond));
        g.min = day["temperature_2m_min"][i] | NAN;
        g.max = day["temperature_2m_max"][i] | NAN;
        g.pioggia = day["precipitation_probability_max"][i].isNull() ? -1 : (int)(day["precipitation_probability_max"][i] | 0);
      }
      if (!m.n || isnan(m.temp)) strlcpy(e, "dati mancanti nella risposta", sizeof(e));
      else {
        m.ok = true;
        m.quando = time(nullptr);
        xSemaphoreTake(mtx, portMAX_DELAY);
        dati = m;
        xSemaphoreGive(mtx);
        nuovo = true;
        ok = true;
      }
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
  bool ok = dati.ok;
  xSemaphoreGive(mtx);
  return ok;
}

static float arrot(float v) { return roundf(v * 10) / 10; }

void meteoJson(JsonObject o) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  Meteo m = dati;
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
    if (i) testo += '|';
    testo += String(g.cond) + ';' + String((int)lroundf(g.min)) + ';' + String((int)lroundf(g.max));
  }
  o["testo"] = testo;
}

void meteoPrint() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  Meteo m = dati;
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
