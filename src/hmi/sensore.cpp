#include "sensore.h"
#include <Arduino.h>
#include <Wire.h>
#include <math.h>

static const uint8_t AHT_ADDR = 0x38;
static const float OFFSET_T = -2.0f;          // come l'offset del sensore negli HMI di Home Assistant
static const uint32_t OGNI_MS = 30000;
static bool presente = false;
static float temp = NAN, umid = NAN;
static uint32_t chiesto = 0, ultimo = 0;
static bool attesa = false;
static uint8_t errori = 0;

static bool scrivi(std::initializer_list<uint8_t> b) {
  Wire1.beginTransmission(AHT_ADDR);
  for (uint8_t x : b) Wire1.write(x);
  return Wire1.endTransmission() == 0;
}

void sensoreBegin() {
#if SENSORE_PANNELLO
  Serial.println("Sensore del pannello (AHT10 su GPIO43/44): da qui la seriale si ferma se risponde");
  Serial.flush();
  Serial.end();
  Wire1.begin(43, 44, 100000);
  delay(40);
  presente = scrivi({0xE1, 0x08, 0x00});  // calibrazione dell'AHT10 (l'AHT20 vorrebbe 0xBE)
  if (!presente) presente = scrivi({0xBE, 0x08, 0x00});
  if (!presente) {  // niente sensore: si ridà la seriale
    Wire1.end();
    Serial.begin(115200);
    Serial.println("Sensore del pannello: non trovato, la seriale resta");
  }
  ultimo = millis() - OGNI_MS + 2000;  // prima lettura dopo 2 s
#endif
}

void sensorePoll() {
  if (!presente) return;
  uint32_t ora = millis();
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
float sensoreTemp() { return temp; }
float sensoreUmid() { return umid; }
