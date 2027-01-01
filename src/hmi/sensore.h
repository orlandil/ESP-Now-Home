// HMI — sensore di temperatura e umidità del pannello: AHT10 su GPIO43 (SDA) / GPIO44 (SCL), collegato come negli
// HMI di Home Assistant (bus_b, offset -2 °C: il pannello scalda il sensore).
// GPIO43/44 sono anche i piedini della seriale (UART0 → CH340): se il sensore risponde la seriale si ferma dopo i
// messaggi di avvio; se non risponde la seriale resta. Se non risponde si riprova dopo 10 s, 1 min e 5 min. Per le prove con la seriale: -DSENSORE_PANNELLO=0.
#pragma once
#include <stdint.h>

#ifndef SENSORE_PANNELLO
#define SENSORE_PANNELLO 1
#endif

#define ID_PANNELLO 0xFFFF   // "nodo" del sensore del pannello nelle scelte delle temperature

void sensoreBegin();
void sensorePoll();
bool sensorePresente();
bool sensoreAppenaTrovato();
bool sensoreAtteso();   // c'è, o c'era: il pannello si presenta all'ESP rete anche senza, così lì si vede che manca
void sensoreSegna();
bool sensoreRiprova();      // cerca di nuovo subito (diagnosi); true = trovato adesso
uint8_t sensoreTentativi();   // nuovi tentativi fatti dopo l'avvio (0-3)  // true una volta sola, se il sensore ha risposto a un nuovo tentativo dopo l'avvio
float sensoreTemp();   // °C, NAN se manca
float sensoreUmid();   // %, NAN se manca
