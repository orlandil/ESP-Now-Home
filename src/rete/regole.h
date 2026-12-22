// ESP rete — regole "Quando… allora…" fatte con i menu della pagina (per chi non scrive codice).
//
// Le regole stanno in LittleFS (/regole.json, tenuto anche negli aggiornamenti della pagina e nella copia di
// sicurezza) e girano 10 volte al secondo insieme alle automazioni in C, con le stesse funzioni (auto_api.h):
// stessa pausa, stessi avvisi sui nomi sconosciuti. Una regola scatta nell'istante in cui il "quando" diventa vero
// (come quando() del codice), se è il giorno giusto e la condizione "solo se" è vera.
//
// Formato (lo stesso della pagina, che sa anche trasformare una regola in codice C):
//   {"id":3, "nome":"Luce scale", "on":true, "g":127 (giorni: bit 0 = lunedì ... bit 6 = domenica),
//    "quando": {"t":"stato", "n":"Porta", "ev":"aperto|chiuso|acceso|spento|movimento|fermo|online|offline", "ch":0, "min":0}
//            | {"t":"soglia", "n":"Sala", "m":"temperatura|umidita|...|batteria", "sopra":true, "v":25, "ist":0.3, "min":0}
//            | {"t":"ora", "h":7, "mi":30}
//            | {"t":"sole", "s":"alba|tramonto", "off":-15},
//    "se": {"t":"buio"|"giorno"} | {"t":"fascia", "h1":22, "m1":0, "h2":6, "m2":30}   (facoltativo),
//    "allora": [{"a":"accendi|spegni|commuta", "n":"Luce", "ch":0}, {"a":"accendi_per", "n":"Luce", "s":300, "ch":0},
//               {"a":"avviso", "x":"testo"}, {"a":"muovi", "n":"Tenda", "v":30}, {"a":"soglia", "n":"Termostato", "v":21}]}
// "min" = il "quando" deve restare vero per tanti minuti di fila.
//
// HTTP: GET /regole (elenco + ultima volta che ognuna è scattata), POST /regole (elenco intero, application/json).
// WebSocket: {"cmd":"regola_prova","id"} esegue subito le azioni.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define REGOLE_PATH "/regole.json"
#define REGOLE_MAX  32
#define REGOLE_FILE_MAX (24 * 1024)

void regoleBegin();                       // dopo LittleFS
void regoleTick();                        // un giro (dal motore delle automazioni, non in pausa)
void regoleResetEventi();                 // da capo: nessuna regola scatta per quello che è già vero
bool regoleSalva(const char* json, size_t n, String& errore);   // dal task HTTP: controlla, salva, attiva
String regoleJson();                      // elenco salvato + "ultima" (secondi epoch) per ogni id
bool regolaProva(int id);                 // azioni subito (dal task di loop)
int regoleQuante();
