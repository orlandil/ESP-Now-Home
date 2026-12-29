// Diario della rete: cosa succede al WiFi, per capire perché a volte la scheda sparisce dalla rete.
// Ogni riga va subito in memoria RTC (sopravvive ai riavvii da firmware e da watchdog) e, ogni 30 s, in coda al
// file rete.log sulla microSD (resta anche dopo il pulsante RST o lo spegnimento). Righe con ora di casa (se
// nota) e secondi da quando è accesa.
//   GET /api/diario               le ultime righe (memoria RTC)
//   GET /api/scarica?p=rete.log   tutto il file (oltre 256 KB il vecchio diventa rete.old.log)
#pragma once
#include <Arduino.h>

void diarioAvvia(const char *motivoAvvio);   // in setup(), dopo schedaAvvia()
void diario(const char *fmt, ...);            // da qualsiasi task (anche dagli eventi del WiFi)
void diarioPoll();                            // da loop()
String diarioTesto();
