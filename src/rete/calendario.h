// ESP rete — calendari per i pannelli HMI (pagina "Calendario"), senza Home Assistant.
//
// Fonti (max CAL_MAX_FONTI, NVS "cal"): un link iCal (https:// o webcal://, per esempio il "calendario pubblico" di
// iCloud o l'indirizzo segreto di Google) oppure un file .ics caricato dalla pagina (LittleFS /cal<id>.ics, tenuto
// anche quando si aggiorna la pagina con otafs). Un task le legge un pezzo alla volta (i calendari possono essere
// grandi: del file si tiene solo il mese corrente) ogni 15 minuti, a ogni modifica e al cambio di mese.
//
// Del formato iCalendar si capiscono: VEVENT con DTSTART/DTEND/DURATION (giorno intero, ora locale con TZID, UTC con
// Z), SUMMARY, LOCATION, STATUS:CANCELLED, RRULE (FREQ DAILY/WEEKLY/MONTHLY/YEARLY, INTERVAL, COUNT, UNTIL, BYDAY
// anche con il numero come 2SU o -1FR, BYMONTHDAY, BYMONTH), EXDATE e le singole ricorrenze modificate
// (RECURRENCE-ID). Un TZID diverso dal fuso di casa si legge come ora di casa.
//
// Uscita uguale al vecchio sensor.hmi_calendario di Home Assistant (la leggono gli HMI):
//   mese "AAAA-MM", calendari "Nome;#colore|...", eventi: righe "cal|giorno_inizio|giorno_fine|ora|titolo|luogo"
//   (ora "HH:MM-HH:MM" o vuota per il giorno intero), ordinate per giorno e ora, al massimo CAL_MAX_RIGHE.
// Evento WebSocket "calendario" (anche nella fotografia iniziale), comandi calendario {id, nome, colore, url} (una
// fonte per volta: i comandi WebSocket hanno al massimo 400 byte), calendario_del {id} e calendario_aggiorna; HTTP POST /calendario/file?id=<id> (corpo = file .ics); console "calendario [aggiorna]".
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define CAL_MAX_FONTI  6
#define CAL_MAX_RIGHE  80
#define CAL_MAX_FILE   (256 * 1024)

void calBegin();                  // dopo LittleFS (webBegin)
void calPoll();                   // dal loop: avvisa pagina e HMI quando ci sono dati nuovi
void calAggiorna();               // rilegge adesso
void calJson(JsonObject o);       // mese, calendari, eventi, fonti[{id,nome,colore,url,file,ok,n,errore,ora}]
bool calImposta(JsonArrayConst fonti, String& errore);  // [{id (0 = nuova), nome, colore, url}]: tutte insieme
bool calSalva(JsonObjectConst fonte, String& errore);   // una sola {id (0 = nuova), nome, colore, url}
bool calTogli(uint8_t id);
bool calSalvaFile(uint8_t id, const uint8_t* dati, size_t len, String& errore);
void calFileDaTenere(void (*f)(const char* path));  // file da conservare durante otafs
void calPrint();
