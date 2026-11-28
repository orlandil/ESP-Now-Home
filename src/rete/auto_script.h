// ESP rete — automazioni scritte dalla pagina web (C interpretato da PicoC, lib/picoc).
//
// Lo script sta in LittleFS (/automazioni.c, conservato anche quando si aggiorna la pagina con otafs) e definisce
// void automazioni(), chiamata 10 volte al secondo insieme a quella compilata di automazioni.cpp, con le stesse
// funzioni (elenco in lib/picoc/src/platform_enh.c). Dalla pagina: Verifica (prova a secco, i comandi non partono)
// e Salva e attiva (verifica, salva, attiva subito senza riavviare). Un errore mentre gira ferma solo lo script.
//
// Tutto l'interprete gira nel task di loop() (stack portato a 32 KB in main.cpp): le richieste della pagina arrivano
// dal task del web server e vengono eseguite qui (scriptRequest aspetta il risultato).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define SCRIPT_PATH "/automazioni.c"
#define SCRIPT_MAX  (32 * 1024)

void scriptBegin();                      // dopo LittleFS: carica e attiva lo script salvato
void scriptTick();                       // un giro (chiamato dal motore delle automazioni)
void scriptPoll();                       // esegue le richieste della pagina (task di loop)
void scriptResetEvents();                // quando()/ogni()/cambiato() da capo (ora appena valida)

// Dal task del web server: esegue nel task di loop e aspetta il risultato (al massimo 5 s).
// salva = false: solo verifica. Restituisce false con errore e riga (0 = riga non nota).
bool scriptRequest(bool salva, const String& src, String& errore, int& riga);

String scriptSource();                   // testo salvato (o l'esempio iniziale)
void scriptStatusJson(JsonObject o);     // attivo, errore, riga
