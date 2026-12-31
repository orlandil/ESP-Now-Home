// ESP rete — controllo dell'alimentazione: si accorge quando manca la corrente (l'UPS della scatola tiene accese
// ESP rete e radio) e, se collegata, misura la batteria dell'UPS.
//
// Collegamento (due partitori 100 kΩ + 100 kΩ, ingressi analogici ADC1):
//   5 V in INGRESSO all'UPS (prima dell'UPS, cioè l'alimentatore) -- 100 kΩ --+-- GPIO4 ESP rete
//                                                                              |
//                                                                           100 kΩ
//                                                                              |
//                                                                             GND
//   + delle celle 18650 (B+ dell'UPS)                                -- 100 kΩ --+-- GPIO5 ESP rete
//                                                                              |
//                                                                           100 kΩ -- GND
//   (facoltativo: 100 nF tra ogni GPIO e GND per una lettura più ferma)
// Il partitore della batteria consuma ~20 µA: trascurabile.
//
// Spento di serie (senza i fili leggerebbe 0 V = "manca la corrente"): si accende da Impostazioni -> Sistema ->
// Alimentazione. Impostazioni in NVS "alim" (on, batt, sonno, soglia).
// Corrente mancante: ingresso sotto 4,0 V per 3 s; tornata: sopra 4,4 V per 3 s. Eventi dello storico (avviso,
// quindi anche Telegram) "Manca la corrente" / "Corrente tornata ...", con l'ora nel testo (con il router spento i
// messaggi partono quando la rete torna). Batteria dell'UPS sotto 3,4 V senza corrente: un avviso.
// Batteria sotto la soglia (3,3 V di serie, 3,0-3,6) per 30 s durante un blackout, con "sonno" acceso: avviso, poi
// la radio resta spenta (EN basso con il filo del riavvio reciproco, GPIO14) e l'ESP rete va in deep sleep; ogni
// minuto si sveglia, guarda l'ingresso dell'UPS e riparte da sola quando la corrente torna (alimRisveglio).
// Intanto anche il WiFi risparmia (web.cpp: spento, riprovato ogni 5 min, niente rete di configurazione) e la
// ventola si ferma salvo temperature alte (ventola.cpp).
// WebSocket: comando {"cmd":"alim","on":true,"batt":true,"sonno":true,"soglia":3.3}, evento {"evt":"alim","alim":{...}}
// (anche nello snapshot e in "info", per le tensioni aggiornate).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define ALIM_PIN_INGRESSO  4
#define ALIM_PIN_BATTERIA  5
#define ALIM_PARTITORE     2.0f     // (100k + 100k) / 100k

void alimBegin();
void alimPoll();
// -1 = non si sa (controllo spento o appena acceso), 0 = manca la corrente, 1 = c'è
int  alimCorrente();
// per il LED: 0 = niente, 1 = manca la corrente, 2 = manca e la batteria dell'UPS è quasi scarica (avviso già mandato)
int  alimLed();
bool alimSet(bool on, bool batt, bool sonno, float soglia);   // false = soglia fuori da 3,0-3,6 V
// primissima cosa di setup(): se l'ESP rete dorme per la batteria scarica e la corrente non è tornata, torna a
// dormire subito; altrimenti libera radio e ventola e prosegue l'avvio
void alimRisveglio();
void alimJson(JsonObject o);
void uiAlim();                      // in web.cpp
