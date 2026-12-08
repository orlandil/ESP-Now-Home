// HMI — sensore di temperatura e umidità del pannello: AHT10 su GPIO43 (SDA) / GPIO44 (SCL), collegato come negli
// HMI di Home Assistant (bus_b, offset -2 °C: il pannello scalda il sensore).
// GPIO43/44 sono anche i piedini della seriale (UART0 → CH340): se il sensore risponde la seriale si ferma dopo i
// messaggi di avvio; se non risponde la seriale resta. Per le prove con la seriale: -DSENSORE_PANNELLO=0.
#pragma once
#include <stdint.h>

#ifndef SENSORE_PANNELLO
#define SENSORE_PANNELLO 1
#endif

#define ID_PANNELLO 0xFFFF   // "nodo" del sensore del pannello nelle scelte delle temperature

void sensoreBegin();
void sensorePoll();
bool sensorePresente();
float sensoreTemp();   // °C, NAN se manca
float sensoreUmid();   // %, NAN se manca
