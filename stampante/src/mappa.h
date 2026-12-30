// Mappa del piatto: dove la stampa in corso ha già messo filo, per non spurgare sopra un pezzo.
// Griglia di quadretti da MAPPA_PASSO mm (da -10 a 240 mm in X e Y); ogni quadretto vale 0 = vuoto,
// 1 = filo basso (fino a MAPPA_BASSO mm, come la prima linea di spurgo dello slicer), 2 = pezzo alto.
// Si riempie con le righe del file mentre partono, quindi alla pausa contiene quello che è sul piatto.
#pragma once
#include <Arduino.h>

void mappaAzzera();                                                  // stampa nuova: piatto vuoto
void mappaSegna(float ax, float ay, float bx, float by, float z);   // filo da A a B, alla Z data (NAN = alto)
// Striscia libera per lo spurgo, lunga MAPPA_STRISCIA mm: da (x0,y0) a (x1,y1). false = nessun posto sicuro
// (o mappa non nota, dopo un riavvio senza mappa salvata): allora lo spurgo si fa in aria.
bool mappaSpurgo(float &x0, float &y0, float &x1, float &y1);
void mappaSalva();       // nella NVS ("stampa"/"mappa"), solo se è cambiata
bool mappaCarica();      // dopo un riavvio della S2 durante una stampa
void mappaDimentica();   // toglie quella salvata

#define MAPPA_STRISCIA 35.0f   // 30 mm che estrudono + 5 mm che puliscono la punta
