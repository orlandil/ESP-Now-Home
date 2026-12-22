// ESP rete — copia di sicurezza in un file (Impostazioni → Sistema → Copia di sicurezza).
// Il file è un JSON con tutto quello che serve per rifare la casa su un'ESP rete nuova o dopo un guasto:
//   "nvs": tutte le impostazioni salvate (registro dei dispositivi con le chiavi, WiFi, PIN, casa, collegamenti, gruppi,
//          ordine, calendari, ...) chiave per chiave, tranne quelle del sistema e quelle che valgono solo per
//          questa scheda (ESCLUSI in copia.cpp);
//   "file": le automazioni della pagina (/automazioni.c) e i calendari caricati come file (/cal<id>.ics).
// Non è cifrato: contiene le chiavi dei dispositivi e le password (WiFi, Telegram, Home Assistant, MQTT), va tenuto
// per sé. Scaricarlo e ripristinarlo chiede il PIN (o il token della pagina).
// HTTP (web.cpp): GET /copia (scarica), POST /copia (corpo = il file; poi l'ESP rete si riavvia).
// Ripristino: i numeri di sequenza della radio ripartono molto più in alto di quelli della copia (COPIA_SEQ_SALTO):
// una radio nuova non deve riusare numeri già visti dai nodi.
#pragma once
#include <Arduino.h>

// Prepara la copia in PSRAM: restituisce il buffer (da liberare con free()) e la lunghezza, nullptr se manca memoria
char* copiaCrea(size_t& len);
// Controlla un file di copia (dal task del server web) e, se va bene, lo tiene per copiaPoll(): true = accettato.
// buf (PSRAM) passa a copia.cpp, che lo libera.
bool copiaAccetta(char* buf, size_t len, String& errore);
// Da loop(): scrive la copia accettata e riavvia (niente altro gira nel frattempo che possa riscrivere la NVS)
void copiaPoll();
