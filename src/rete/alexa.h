// ESP rete — Alexa in locale: l'ESP rete si presenta come un bridge Philips Hue (come Espalexa/FauxmoESP).
//
// Gli Echo di casa trovano i relè ("Alexa, cerca dispositivi") e li comandano senza cloud: ogni canale di un relè è
// una luce con il nome della pagina (multicanale: "nome 1", "nome 2"). Solo on/off; i sensori non si vedono.
//   SSDP: risposta alle ricerche UDP 239.255.255.250:1900
//   HTTP (porta 80, insieme alla pagina): /description.xml, /api/<utente>/lights[/<id>[/state]]
// Protezione (il protocollo Hue non ha password): spento di serie; rispondono solo gli Echo collegati, cioè quelli che
// hanno fatto una richiesta durante la finestra "Collega un Echo" (5 minuti) aperta dalla pagina. IP salvati in NVS.
// Ogni relè può essere nascosto ad Alexa (Node.opts & OPT_NO_ALEXA, dalla finestra Modifica della pagina).
// I comandi arrivano nel task del web server e si eseguono nel task di loop (coda), come quelli del WebSocket.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

class AsyncWebServer;

void alexaBegin(AsyncWebServer& server);  // prima di serveStatic
void alexaPoll();                         // task di loop: comandi in coda, SSDP quando c'è il WiFi

void alexaSetEnabled(bool on);
void alexaLink();                         // apre la finestra di collegamento (5 min)
void alexaLinkStop();                     // la chiude prima
bool alexaForget(const char* ip);
void alexaStatusJson(JsonObject o);       // per la pagina
void uiAlexa();                           // in web.cpp
