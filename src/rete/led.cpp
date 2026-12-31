#include "led.h"
#include <Arduino.h>
#include <WiFi.h>
#include "core.h"
#include "ota.h"

bool autoEnabled();  // auto_engine.cpp

#define LED_PIN    48
#define LED_BRIGHT 255  // allarmi, su 255: al massimo, si vede attraverso la scatola nera (scelta dell'utente 2026-12-31)
#define BREATH_EVERY_MS 10000  // un respiro ogni 10 s
#define BREATH_MS       1000   // durata del respiro (sale e scende)
#define LED_BREATH 255  // massimo del respiro verde "tutto a posto" (provato a passi dall'utente il 2026-12-31: 8 non si vedeva dalla scatola)

struct Rgb { uint8_t r, g, b; };
static Rgb shown = {1, 1, 1};  // diverso da tutto: il primo ledPoll scrive

static void show(Rgb c) {
  if (c.r == shown.r && c.g == shown.g && c.b == shown.b) return;  // scrivere il LED costa: solo se cambia
  shown = c;
  rgbLedWrite(LED_PIN, c.r, c.g, c.b);
}

static Rgb scale(uint8_t r, uint8_t g, uint8_t b) {
  return {(uint8_t)(r * LED_BRIGHT / 255), (uint8_t)(g * LED_BRIGHT / 255), (uint8_t)(b * LED_BRIGHT / 255)};
}

void ledBegin() { show({0, 0, 0}); }

void ledPoll() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < 20) return;
  last = now;

  bool configAp = (WiFi.getMode() & WIFI_MODE_AP) && WiFi.status() != WL_CONNECTED;
  Rgb c;
  uint8_t r, g, b;
  uint32_t period, onMs;
  if (otaBusy())                    { r = 160; g = 0;   b = 255; period = 300;  onMs = 150; }
  else if (configAp)                { r = 0;   g = 0;   b = 255; period = 2000; onMs = 1000; }
  else if (now > 30000 && !radioAlive()) { r = 255; g = 0; b = 0; period = 1500; onMs = 0; }  // respiro continuo
  else if (!autoEnabled())          { r = 255; g = 160; b = 0;   period = 2000; onMs = 1000; }
  else if (pairSecondsLeft())       { r = 0;   g = 200; b = 255; period = 600;  onMs = 300; }
  else                              { r = 0;   g = 255; b = 0;   period = BREATH_EVERY_MS; onMs = 0; }
  if (period == BREATH_EVERY_MS) {
    // tutto a posto: "respiro" verde, sale e scende in BREATH_MS (curva del seno al quadrato, morbida per l'occhio),
    // poi spento fino al prossimo; più tenue degli allarmi (LED_BREATH)
    uint32_t t = now % period;
    float k = t < BREATH_MS ? sinf(PI * t / (float)BREATH_MS) : 0;
    k *= k;
    c = {(uint8_t)(r * k * LED_BREATH / 255 + 0.5f), (uint8_t)(g * k * LED_BREATH / 255 + 0.5f),
         (uint8_t)(b * k * LED_BREATH / 255 + 0.5f)};
  } else if (!onMs) {
    // allarme della radio: respiro continuo (sale e scende per tutto il periodo) alla luminosità degli allarmi
    float k = sinf(PI * (now % period) / (float)period);
    k *= k;
    c = scale((uint8_t)(r * k), (uint8_t)(g * k), (uint8_t)(b * k));
  } else {
    c = (now % period) < onMs ? scale(r, g, b) : Rgb{0, 0, 0};
  }
  show(c);
}
