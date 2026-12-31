// ESP rete — controllo dell'alimentazione: vedi alimentazione.h
#include "alimentazione.h"
#include "core.h"
#include "storico.h"
#include "casa.h"
#include "ota.h"
#include "ventola.h"
#include "uart_msgs.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>

#define LETTURA_MS     250       // una lettura ogni 250 ms
#define CONFERMA_MS    3000      // un cambio vale solo se dura 3 s (niente avvisi per un falso contatto)
#define SOGLIA_MANCA   4.0f      // V all'ingresso dell'UPS
#define SOGLIA_TORNA   4.4f
#define BATT_SCARICA   3.4f      // V della cella: avviso (una volta per blackout); col sonno: soglia + 0,1 V
#define BATT_MIN_VALIDA 2.0f     // sotto: batteria non collegata (o filo staccato)
#define SONNO_CONFERMA_MS 30000  // batteria sotto la soglia per 30 s di fila
#define SONNO_ATTESA_MS   3000   // tra l'avviso e il sonno: lo storico scrive l'evento sulla microSD
#define SONNO_CONTROLLO_S 60     // addormentata, si sveglia ogni minuto a guardare se la corrente è tornata
#define SOGLIA_SONNO_DEF  3.3f

// sopravvivono al deep sleep (non a un'accensione)
RTC_DATA_ATTR static bool rtcSonno = false;
RTC_DATA_ATTR static time_t rtcSonnoDalle = 0;
RTC_DATA_ATTR static uint32_t rtcSonnoGiri = 0;
static bool risvegliata = false;              // ripartita ora dal sonno: evento al primo giro
static uint32_t risvegliataMin = 0;

static bool attivo = false, conBatt = false;
static float vIn = NAN, vBat = NAN;           // medie mobili, in volt
static int stato = -1;                        // -1 non si sa, 0 manca, 1 c'è
static int candidato = -1;
static uint32_t ultimaLettura = 0, candidatoDa = 0, statoDa = 0;
static time_t mancaDalle = 0;                 // ora di inizio del blackout (0 = ora non valida)
static uint32_t mancaMs = 0;
static bool avvisoBatt = false;
static uint16_t blackout = 0;                 // dall'accensione
static float inviatoIn = NAN, inviatoBat = NAN;
static bool sonno = true;                     // addormentarsi con la batteria scarica
static float sogliaSonno = SOGLIA_SONNO_DEF;
static uint32_t sottoDa = 0, sonnoAt = 0;

static float leggi(int pin) {
  uint32_t mv = 0;
  for (int k = 0; k < 4; k++) mv += analogReadMilliVolts(pin);
  return mv / 4.0f / 1000.0f * ALIM_PARTITORE;
}

static void oraTesto(char* s, size_t n, time_t t) {
  if (!t) { s[0] = 0; return; }
  struct tm tm;
  localtime_r(&t, &tm);
  snprintf(s, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

static void cambia(int nuovo) {
  int prima = stato;
  stato = nuovo;
  statoDa = millis();
  if (nuovo == 0) {
    blackout++;
    avvisoBatt = false;
    mancaMs = millis();
    mancaDalle = casaOraValida() ? time(nullptr) : 0;
    char ora[8], t[96];
    oraTesto(ora, sizeof(ora), mancaDalle);
    if (*ora) snprintf(t, sizeof(t), "Manca la corrente (dalle %s): la centralina va a batteria", ora);
    else snprintf(t, sizeof(t), "Manca la corrente: la centralina va a batteria");
    notify(true, "%s", t);
    storicoEvento(EV_AVVISO, -1, t);
  } else if (nuovo == 1 && prima == 0) {
    uint32_t min = (millis() - mancaMs) / 60000;
    char ora[8], t[120];
    oraTesto(ora, sizeof(ora), casaOraValida() ? time(nullptr) : 0);
    if (*ora) snprintf(t, sizeof(t), "Corrente tornata alle %s (mancava da %u minut%s)", ora, (unsigned)min, min == 1 ? "o" : "i");
    else snprintf(t, sizeof(t), "Corrente tornata (mancava da %u minut%s)", (unsigned)min, min == 1 ? "o" : "i");
    notify(false, "%s", t);
    storicoEvento(EV_AVVISO, -1, t);
  }
  Serial.printf("Alimentazione: %s (ingresso %.2f V)\n", nuovo ? "corrente presente" : "MANCA LA CORRENTE", vIn);
  uiAlim();
  uiFan();   // la ventola cambia comportamento durante il blackout
}

// ---- sonno con la batteria scarica ----
// La radio resta spenta tenendo basso il suo EN con il filo del riavvio reciproco (GPIO14, uart_msgs.h); la ventola
// spenta. Ogni minuto l'ESP rete si sveglia, legge l'ingresso dell'UPS (alimRisveglio, primissima cosa di setup()) e
// se la corrente non c'è ancora torna a dormire subito; se c'è, riparte normalmente e libera la radio.
static void tieniPin(int pin, int livello) {
  rtc_gpio_init((gpio_num_t)pin);
  rtc_gpio_set_direction((gpio_num_t)pin, RTC_GPIO_MODE_OUTPUT_ONLY);
  rtc_gpio_set_level((gpio_num_t)pin, livello);
  rtc_gpio_hold_en((gpio_num_t)pin);
}
static void liberaPin(int pin) {
  rtc_gpio_hold_dis((gpio_num_t)pin);
  rtc_gpio_deinit((gpio_num_t)pin);
}
static void dormi() {
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);   // tiene i pin bloccati
  esp_sleep_enable_timer_wakeup((uint64_t)SONNO_CONTROLLO_S * 1000000ULL);
  esp_deep_sleep_start();
}
static void addormentati() {
  Serial.println("Batteria dell'UPS scarica: radio spenta, ESP rete addormentata finché torna la corrente");
  Serial.flush();
  rtcSonno = true;
  rtcSonnoDalle = casaOraValida() ? time(nullptr) : 0;
  rtcSonnoGiri = 0;
  storicoMotivoRiavvio("ripartita dopo lo spegnimento per batteria scarica");
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  rgbLedWrite(48, 0, 0, 0);
  tieniPin(RETE_RESET_RADIO_PIN, 0);               // radio spenta (se il filo c'è)
  tieniPin(FAN_PIN, FAN_ACTIVE_HIGH ? 0 : 1);       // ventola spenta
  dormi();
}

void alimRisveglio() {
  if (!rtcSonno) return;
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP) { rtcSonno = false; return; }
  uint32_t mv = 0;
  for (int k = 0; k < 8; k++) mv += analogReadMilliVolts(ALIM_PIN_INGRESSO);
  float v = mv / 8.0f / 1000.0f * ALIM_PARTITORE;
  rtcSonnoGiri++;
  if (v < SOGLIA_TORNA) dormi();                    // niente corrente: di nuovo a dormire (pin ancora bloccati)
  rtcSonno = false;
  risvegliata = true;
  risvegliataMin = rtcSonnoDalle && time(nullptr) > rtcSonnoDalle ? (time(nullptr) - rtcSonnoDalle) / 60
                                                                   : rtcSonnoGiri * SONNO_CONTROLLO_S / 60;
  liberaPin(FAN_PIN);
  liberaPin(RETE_RESET_RADIO_PIN);                  // la radio riparte (ResetAltra rimette il pin in alta impedenza)
}

void alimBegin() {
  Preferences p;
  if (p.begin("alim", true)) {
    attivo = p.getBool("on", false);
    conBatt = p.getBool("batt", false);
    sonno = p.getBool("sonno", true);
    sogliaSonno = p.getFloat("soglia", SOGLIA_SONNO_DEF);
    p.end();
  }
  pinMode(ALIM_PIN_INGRESSO, INPUT);     // niente pull-up: il partitore porta il pin a 0 V senza tensione
  pinMode(ALIM_PIN_BATTERIA, INPUT);
}

void alimPoll() {
  if (risvegliata && millis() > 5000) {   // evento dopo l'avvio (storico e notify pronti)
    risvegliata = false;
    char t[120];
    snprintf(t, sizeof(t), "Corrente tornata: centralina riaccesa dopo %u minuti spenta per la batteria scarica", (unsigned)risvegliataMin);
    notify(false, "%s", t);
    storicoEvento(EV_AVVISO, -1, t);
  }
  if (sonnoAt && (int32_t)(millis() - sonnoAt) >= 0) {
    sonnoAt = 0;
    if (alimCorrente() == 0 && !otaBusy()) addormentati();
  }
  if (!attivo) return;
  if (ultimaLettura && millis() - ultimaLettura < LETTURA_MS) return;
  ultimaLettura = millis();
  float i = leggi(ALIM_PIN_INGRESSO);
  vIn = isnan(vIn) ? i : vIn * 0.6f + i * 0.4f;
  if (conBatt) {
    float b = leggi(ALIM_PIN_BATTERIA);
    vBat = isnan(vBat) ? b : vBat * 0.8f + b * 0.2f;
  }
  int ora = vIn < SOGLIA_MANCA ? 0 : vIn > SOGLIA_TORNA ? 1 : (stato < 0 ? 1 : stato);
  if (ora != stato) {
    if (ora != candidato) { candidato = ora; candidatoDa = millis(); }
    else if (millis() - candidatoDa >= CONFERMA_MS) {
      if (stato == -1 && ora == 1) { stato = 1; statoDa = millis(); uiAlim(); }   // all'avvio: nessun avviso
      else cambia(ora);
    }
  } else candidato = -1;
  bool puoDormire = sonno && conBatt && stato == 0 && vBat >= BATT_MIN_VALIDA;
  float avvisoA = puoDormire ? sogliaSonno + 0.1f : BATT_SCARICA;
  if (puoDormire && vBat < sogliaSonno && !sonnoAt) {
    if (!sottoDa) sottoDa = millis() ? millis() : 1;
    else if (millis() - sottoDa >= SONNO_CONFERMA_MS) {
      char t[140];
      snprintf(t, sizeof(t), "Batteria dell'UPS a %.2f V: la centralina si spegne finché torna la corrente", vBat);
      notify(true, "%s", t);
      storicoEvento(EV_AVVISO, -1, t);
      sonnoAt = millis() + SONNO_ATTESA_MS;
    }
  } else if (!(puoDormire && vBat < sogliaSonno)) sottoDa = 0;
  if (stato == 0 && conBatt && !avvisoBatt && vBat >= BATT_MIN_VALIDA && vBat < avvisoA) {
    avvisoBatt = true;
    char t[96];
    snprintf(t, sizeof(t), "Batteria dell'UPS quasi scarica (%.2f V): la centralina si spegnerà presto", vBat);
    notify(true, "%s", t);
    storicoEvento(EV_AVVISO, -1, t);
  }
  // la pagina vede le tensioni: solo quando cambiano davvero (lo snapshot e "info" vanno a un client solo)
  if (isnan(inviatoIn) || fabsf(vIn - inviatoIn) >= 0.2f || (conBatt && (isnan(inviatoBat) || fabsf(vBat - inviatoBat) >= 0.05f))) {
    inviatoIn = vIn; inviatoBat = vBat;
    uiAlim();
  }
}

int alimCorrente() { return attivo ? stato : -1; }
int alimLed() { return !attivo || stato != 0 ? 0 : avvisoBatt ? 2 : 1; }

bool alimSet(bool on, bool batt, bool dormire, float soglia) {
  if (isnan(soglia)) soglia = sogliaSonno;
  if (soglia < 3.0f || soglia > 3.6f) return false;
  if (on != attivo || batt != conBatt || dormire != sonno || soglia != sogliaSonno) {
    Preferences p;
    if (p.begin("alim", false)) {
      p.putBool("on", on); p.putBool("batt", batt); p.putBool("sonno", dormire); p.putFloat("soglia", soglia);
      p.end();
    }
  }
  sonno = dormire;
  sogliaSonno = soglia;
  if (on && !attivo) { stato = -1; candidato = -1; vIn = NAN; ultimaLettura = 0; }
  if (!batt) vBat = NAN;
  attivo = on;
  conBatt = batt;
  uiAlim();
  uiFan();
  return true;
}

// % approssimata di una cella Li-ion a riposo (con il carico la tensione è un po' più bassa)
static int percento(float v) {
  static const float V[] = {3.0f, 3.45f, 3.6f, 3.7f, 3.8f, 3.9f, 4.0f, 4.1f, 4.2f};
  static const int P[] =   {0,    5,     15,   35,   55,   70,   82,   92,   100};
  if (v <= V[0]) return 0;
  for (int k = 1; k < 9; k++)
    if (v <= V[k]) return P[k - 1] + (int)((v - V[k - 1]) / (V[k] - V[k - 1]) * (P[k] - P[k - 1]));
  return 100;
}

void alimJson(JsonObject o) {
  o["on"] = attivo;
  o["batt"] = conBatt;
  o["pinIn"] = ALIM_PIN_INGRESSO;
  o["pinBat"] = ALIM_PIN_BATTERIA;
  o["blackout"] = blackout;
  o["sonno"] = sonno;
  o["soglia"] = roundf(sogliaSonno * 100) / 100;
  if (!attivo) return;
  if (!isnan(vIn)) o["vIn"] = roundf(vIn * 100) / 100;
  if (stato >= 0) { o["corrente"] = stato == 1; o["da"] = (millis() - statoDa) / 1000; }
  if (conBatt && !isnan(vBat)) {
    o["vBat"] = roundf(vBat * 100) / 100;
    if (vBat >= BATT_MIN_VALIDA) o["pct"] = percento(vBat);
  }
}
