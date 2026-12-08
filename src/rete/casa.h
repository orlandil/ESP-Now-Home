// ESP rete — configurazione della casa: posizione (per alba e tramonto) e ora.
//
// Posizione: scelta dalla pagina web (provincia italiana o coordinate precise), salvata in NVS (namespace "casa").
// Ora: NTP appena c'è il WiFi di casa, fuso orario italiano con l'ora legale (CET/CEST).
// Alba e tramonto: algoritmo dell'Almanacco nautico (zenit 90,833°, precisione ~1-2 minuti), ricalcolati ogni giorno.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define CASA_TZ "CET-1CEST,M3.5.0,M10.5.0/3"   // Italia: ora legale dall'ultima domenica di marzo a quella di ottobre

void casaBegin();
void casaPoll();

bool casaOraValida();                 // false finché l'NTP non ha risposto
bool casaHaPosizione();
bool casaPosizione(float& lat, float& lon);  // false se non è impostata
int  casaMinuti();                    // minuti dalla mezzanotte (ora locale), -1 se l'ora non è valida
int  casaAlba();                      // minuti dalla mezzanotte, -1 se non disponibile (o il sole non sorge)
int  casaTramonto();

// Imposta la posizione. label: es. "Modena" o "Casa al mare". false = coordinate non valide
bool casaSetPosizione(const char* label, float lat, float lon);

void casaJson(JsonObject o);          // per la pagina
void casaPrint();                     // per la console
