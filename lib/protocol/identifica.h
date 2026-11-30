// "Identifica" (CMD_IDENTIFY): il LED della scheda lampeggia veloce per qualche secondo, per capire quale nodo è
// quale quando ce ne sono diversi uguali. Non blocca: identifyStart() e poi identifyPoll() nel loop.
//
// LED: quello della scheda (LED_BUILTIN). ESP32-C3 Super Mini: LED blu su GPIO8, acceso a livello basso.
// ESP32-C3 DevKitM-1: LED RGB su GPIO8, digitalWrite() del core lo accende bianco. Altri: -DIDENT_LED=<gpio>
// e, se si accende a livello alto, -DIDENT_LED_ON=HIGH (-DIDENT_LED=-1 = nessun LED: il comando riesce lo stesso).
#pragma once
#include <Arduino.h>

#ifndef IDENT_LED
#ifdef LED_BUILTIN
#define IDENT_LED LED_BUILTIN
#else
#define IDENT_LED -1
#endif
#endif
#ifndef IDENT_LED_ON
#ifdef RGB_BUILTIN
#define IDENT_LED_ON HIGH   // LED RGB: il core lo accende con HIGH
#else
#define IDENT_LED_ON LOW    // LED semplice verso 3V3 (Super Mini)
#endif
#endif
#define IDENT_MS        10000  // durata
#define IDENT_PERIOD_MS 200    // 100 ms acceso, 100 ms spento

static uint32_t identUntil = 0, identNext = 0;
static bool identOn = false, identActive = false;

inline void identLed(bool on) {
  if (IDENT_LED < 0) return;
  identOn = on;
  digitalWrite(IDENT_LED, on ? IDENT_LED_ON : !IDENT_LED_ON);
}

inline void identifyStart() {
  if (IDENT_LED >= 0 && !identActive) {
#ifndef RGB_BUILTIN
    pinMode(IDENT_LED, OUTPUT);
#endif
  }
  identActive = true;
  identUntil = millis() + IDENT_MS;
  identNext = millis();
  Serial.println("Identifica: LED lampeggiante per 10 s");
}

inline bool identifyActive() { return identActive; }

inline void identifyPoll() {
  if (!identActive) return;
  if ((int32_t)(millis() - identUntil) >= 0) {
    identLed(false);
    identActive = false;
    return;
  }
  if ((int32_t)(millis() - identNext) >= 0) {
    identLed(!identOn);
    identNext += IDENT_PERIOD_MS / 2;
  }
}

// A batteria: si lampeggia prima di tornare a dormire (bloccante)
inline void identifyWait() {
  while (identActive) { identifyPoll(); delay(5); }
}
