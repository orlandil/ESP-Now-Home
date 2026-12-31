// ESP rete — ventolina della scatola (ESP rete + ESP radio) comandata dalla temperatura interna del chip.
//
// Collegamento (modulo MOSFET HW-517, ventola da 5 V o 12 V):
//   GPIO21 ESP rete -> SIG (o IN) del modulo, GND ESP rete -> GND del modulo
//   alimentazione della ventola (5 V o 12 V) -> VIN+/VIN- del modulo, ventola -> OUT+/OUT- (rosso su +)
//   Con la ventola a 12 V serve un alimentatore da 12 V: i GND vanno in comune.
// Il modulo accende la ventola con il pin ALTO. All'avvio il pin è basso (ventola spenta) finché il firmware non
// decide; se il sensore non risponde, in automatico la ventola resta accesa (meglio rumorosa che calda).
//
// Modalità (salvate in NVS, namespace "fan"): automatica (accesa sopra "accendi" °C, spenta sotto "spegni" °C,
// accesa almeno 60 s), sempre accesa, spenta. Pagina: Impostazioni -> Sistema -> Ventola. WebSocket: comando
// {"cmd":"fan","mode":"auto|on|off","onC":55,"offC":47}, evento {"evt":"fan","fan":{...}} (anche nello snapshot).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define FAN_PIN          21
#define FAN_ACTIVE_HIGH  1      // 0 se il modulo usato accende la ventola con il pin BASSO

void  fanBegin();
void  fanPoll();
float fanChipTemp();            // °C (media), NAN se non ancora letta
// 0 = normale, 1 = alta (da FAN_ALTA °C: la ventola non basta), 2 = pericolosa (da FAN_PERICOLO °C: rischio di danni,
// avviso su Telegram, nello storico e nella pagina). Si torna giù 3 °C sotto la soglia.
#define FAN_ALTA      70.0f
#define FAN_PERICOLO  85.0f
int   fanLivello();
bool  fanOn();
// mode: "auto" | "on" | "off". false = valori non validi (spegni < accendi, tra 30 e 85 °C, almeno 3 °C di scarto)
bool  fanSet(const char* mode, float onC, float offC);
void  fanJson(JsonObject o);
void  uiFan();                  // in web.cpp
