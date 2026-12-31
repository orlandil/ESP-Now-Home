// ESP rete — ventolina della scatola: vedi ventola.h
#include "ventola.h"
#include "alimentazione.h"
#include <Preferences.h>
#include "core.h"
#include "storico.h"

#define FAN_READ_MS    2000     // una lettura del sensore ogni 2 s
#define FAN_MIN_ON_MS  60000    // accesa almeno 1 min: niente accendi/spegni continui intorno alla soglia
#define FAN_DEF_ON     55.0f
#define FAN_DEF_OFF    47.0f
// blackout (alimentazione.h): ferma per risparmiare la batteria dell'UPS, salvo temperature alte
#define FAN_BLACKOUT_ON  70.0f
#define FAN_BLACKOUT_OFF 62.0f

enum : uint8_t { MODE_AUTO = 0, MODE_ON = 1, MODE_OFF = 2 };
static const char* MODE_NAME[] = {"auto", "on", "off"};

static uint8_t mode = MODE_AUTO;
static float onC = FAN_DEF_ON, offC = FAN_DEF_OFF;
static float temp = NAN, sentTemp = NAN;
static bool on = false;
static uint32_t lastRead = 0, onSince = 0;

static void apply(bool v) {
  if (v == on) return;
  on = v;
  if (on) onSince = millis();
  digitalWrite(FAN_PIN, on == (bool)FAN_ACTIVE_HIGH ? HIGH : LOW);
  Serial.printf("Ventola %s (chip %.1f °C)\n", on ? "accesa" : "spenta", temp);
  uiFan();
}

static bool inBlackout() { return alimCorrente() == 0; }

static void decide() {
  bool want = on;
  if (inBlackout() && mode != MODE_OFF) {        // anche "sempre accesa": la batteria conta di più
    if (isnan(temp)) want = true;
    else if (!on && temp >= FAN_BLACKOUT_ON) want = true;
    else if (on && temp <= FAN_BLACKOUT_OFF && millis() - onSince >= FAN_MIN_ON_MS) want = false;
  } else if (mode == MODE_ON) want = true;
  else if (mode == MODE_OFF) want = false;
  else if (isnan(temp)) want = true;                       // sensore muto: per sicurezza accesa
  else if (!on && temp >= onC) want = true;
  else if (on && temp <= offC && millis() - onSince >= FAN_MIN_ON_MS) want = false;
  apply(want);
}

void fanBegin() {
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, FAN_ACTIVE_HIGH ? LOW : HIGH);    // spenta
  Preferences p;
  if (p.begin("fan", true)) {
    mode = p.getUChar("mode", MODE_AUTO);
    onC = p.getFloat("on", FAN_DEF_ON);
    offC = p.getFloat("off", FAN_DEF_OFF);
    p.end();
  }
  if (mode > MODE_OFF) mode = MODE_AUTO;
}

static int livello = 0;
static void livelloAggiorna() {
  if (isnan(temp)) return;
  int l = livello;
  if (temp >= FAN_PERICOLO) l = 2;
  else if (temp >= FAN_ALTA) l = l == 2 && temp > FAN_PERICOLO - 3 ? 2 : 1;
  else if (temp <= FAN_ALTA - 3) l = 0;
  else if (l == 2) l = 1;
  if (l == livello) return;
  if (l == 2) {
    char t[120];
    snprintf(t, sizeof(t), "Temperatura pericolosa nella scatola dell'ESP rete: %.0f °C (rischio di danni)", temp);
    notify(true, "%s", t);
    storicoEvento(EV_ERRORE, -1, t);
  } else if (livello == 2) notify(false, "Temperatura della scatola tornata a %.0f °C", temp);
  livello = l;
  uiFan();
}
int fanLivello() { return livello; }

void fanPoll() {
  if (lastRead && millis() - lastRead < FAN_READ_MS) return;
  lastRead = millis();
  float t = temperatureRead();                            // sensore interno dell'ESP32-S3
  if (!isnan(t) && t > -20 && t < 130) temp = isnan(temp) ? t : temp * 0.7f + t * 0.3f;   // media mobile
  decide();
  livelloAggiorna();
  if (!isnan(temp) && (isnan(sentTemp) || fabsf(temp - sentTemp) >= 1.0f)) {     // la pagina vede la temperatura
    sentTemp = temp;   // solo qui: uno snapshot o un "info" vanno a un client solo
    uiFan();
  }
}

float fanChipTemp() { return temp; }
bool fanOn() { return on; }

bool fanSet(const char* m, float newOn, float newOff) {
  uint8_t md = !strcmp(m, "on") ? MODE_ON : !strcmp(m, "off") ? MODE_OFF : !strcmp(m, "auto") ? MODE_AUTO : 0xFF;
  if (md == 0xFF || isnan(newOn) || isnan(newOff) || newOff < 30 || newOn > 85 || newOn - newOff < 3) return false;
  mode = md; onC = newOn; offC = newOff;
  Preferences p;
  if (p.begin("fan", false)) {
    p.putUChar("mode", mode); p.putFloat("on", onC); p.putFloat("off", offC);
    p.end();
  }
  decide();
  uiFan();
  return true;
}

void fanJson(JsonObject o) {
  if (!isnan(temp)) o["temp"] = roundf(temp * 10) / 10;
  o["on"] = on;
  o["mode"] = MODE_NAME[mode];
  o["onC"] = onC;
  o["offC"] = offC;
  o["pin"] = FAN_PIN;
  if (livello) o["livello"] = livello;
  if (inBlackout()) { o["blackout"] = true; o["blackoutC"] = FAN_BLACKOUT_ON; }
}
