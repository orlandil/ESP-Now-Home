#include "sensore.h"
#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include <Preferences.h>

static const uint8_t AHT_ADDR = 0x38;
static const float OFFSET_T = -2.0f;          // come l'offset del sensore negli HMI di Home Assistant
static const uint32_t OGNI_MS = 30000;
static bool presente = false;
static float temp = NAN, umid = NAN;
static uint32_t chiesto = 0, ultimo = 0;
static bool attesa = false;
static uint8_t errori = 0;
// Un avvio in cui il sensore non risponde (contatto incerto, calo di corrente) non basta per rinunciare: si riprova
// dopo 10 s, 1 min e 5 min. Se risponde tardi il pannello si ripresenta all'ESP rete.
static const uint32_t RIPROVA_MS[] = {10000, 60000, 300000};
static uint8_t tentativi = 0;          // nuovi tentativi già fatti
static uint32_t avvio = 0;
static bool appenaTrovato = false;

static bool scrivi(std::initializer_list<uint8_t> b) {
  Wire1.beginTransmission(AHT_ADDR);
  for (uint8_t x : b) Wire1.write(x);
  return Wire1.endTransmission() == 0;
}

static bool cerca() {
  Serial.println("Sensore del pannello (AHT10 su GPIO43/44): da qui la seriale si ferma se risponde");
  Serial.flush();
  Serial.end();
  Wire1.begin(43, 44, 100000);
  delay(40);
  bool ok = scrivi({0xE1, 0x08, 0x00});  // calibrazione dell'AHT10 (l'AHT20 vorrebbe 0xBE)
  if (!ok) ok = scrivi({0xBE, 0x08, 0x00});
  if (!ok) {  // niente sensore: si ridà la seriale
    Wire1.end();
    Serial.begin(115200);
    Serial.println("Sensore del pannello: non trovato, la seriale resta");
  }
  return ok;
}

void sensoreBegin() {
#if SENSORE_PANNELLO
  avvio = millis();
  presente = cerca();
  if (presente) sensoreSegna();
  ultimo = millis() - OGNI_MS + 2000;  // prima lettura dopo 2 s
#endif
}

void sensorePoll() {
  uint32_t ora = millis();
#if SENSORE_PANNELLO
  if (!presente && tentativi < sizeof(RIPROVA_MS) / sizeof(RIPROVA_MS[0]) && ora - avvio >= RIPROVA_MS[tentativi]) {
    tentativi++;
    presente = cerca();
    if (presente) { sensoreSegna(); appenaTrovato = true; ultimo = ora - OGNI_MS + 2000; }
  }
#endif
  if (!presente) return;
  if (!attesa && ora - ultimo >= OGNI_MS) {
    ultimo = ora;
    attesa = scrivi({0xAC, 0x33, 0x00});
    chiesto = ora;
    if (!attesa && ++errori >= 3) temp = umid = NAN;
    return;
  }
  if (attesa && ora - chiesto >= 100) {
    attesa = false;
    uint8_t d[6];
    bool ok = Wire1.requestFrom((int)AHT_ADDR, 6) == 6;
    for (int i = 0; i < 6; i++) d[i] = ok ? Wire1.read() : 0;
    if (!ok || (d[0] & 0x80)) {  // non risponde o ancora occupato
      if (++errori >= 3) temp = umid = NAN;
      return;
    }
    uint32_t h = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
    uint32_t t = (((uint32_t)d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
    float tt = t * 200.0f / 1048576.0f - 50.0f + OFFSET_T, uu = h * 100.0f / 1048576.0f;
    if (tt < -30 || tt > 70) return;  // lettura assurda
    errori = 0;
    temp = roundf(tt * 10) / 10;
    umid = constrain(roundf(uu), 0.0f, 100.0f);
  }
}

bool sensorePresente() { return presente; }

// "aht" nelle preferenze "hmi": il pannello ha già avuto il sensore (o è abbinato come dispositivo sensori)
bool sensoreAtteso() {
  if (presente) return true;
  Preferences p;
  if (!p.begin("hmi", true)) return false;
  bool c = p.getBool("aht", false);
  p.end();
  return c;
}

void sensoreSegna() {
  Preferences p;
  if (p.begin("hmi", false)) { if (!p.getBool("aht", false)) p.putBool("aht", true); p.end(); }
}
uint8_t sensoreTentativi() { return tentativi; }

// "Cerca di nuovo i sensori" dalla diagnosi: una ricerca subito, anche se i 3 tentativi sono finiti
bool sensoreRiprova() {
#if SENSORE_PANNELLO
  if (presente) {   // c'è ma non legge: si rifà il bus e la calibrazione
    Wire1.end();
    Wire1.begin(43, 44, 100000);
    delay(40);
    if (!scrivi({0xE1, 0x08, 0x00})) scrivi({0xBE, 0x08, 0x00});
    errori = 0;
    attesa = false;
    ultimo = millis() - OGNI_MS + 200;   // lettura fra poco
    return false;                        // era già presentato all'ESP rete
  }
  presente = cerca();
  if (presente) { sensoreSegna(); errori = 0; ultimo = millis() - OGNI_MS + 2000; }
  return presente;
#else
  return false;
#endif
}
bool sensoreAppenaTrovato() { bool a = appenaTrovato; appenaTrovato = false; return a; }
float sensoreTemp() { return temp; }
float sensoreUmid() { return umid; }
