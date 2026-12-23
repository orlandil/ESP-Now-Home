// ESP rete — aggiornamenti da GitHub: "Aggiorna tutto".
// Una volta al giorno (e con "Controlla adesso") l'ESP rete chiede a GitHub l'ultima release di ESP-NOW Home
// (api.github.com, HTTPS con il turno di tls_turno.h). Se è più nuova di ENH_VERSIONE (versione.h) lo dice alla
// pagina e ai pannelli; con "Aggiorna tutto" scarica i .bin della release uno alla volta (in PSRAM) e aggiorna,
// in quest'ordine:
//   1. i nodi radio (prima quelli a rete, poi quelli a batteria, che lo ricevono al risveglio), via radio come l'OTA
//      dalla pagina (ota.h);
//   2. i dispositivi WiFi (telecamere, citofono, pannelli C++, stampante 3D): POST /api/ota direttamente a loro;
//   3. la radio;
//   4. la pagina (LittleFS: automazioni e calendari si tengono) e per ultima l'ESP rete, che si riavvia.
// Il file giusto si sceglie dal tipo del dispositivo: <ambiente>.bin della release (nodo_rele.bin, camera_s3.bin...);
// quello che la release non ha si salta. Un dispositivo già alla versione si salta: i nodi e la radio non dicono la
// loro versione, l'ESP rete ricorda quella che ha installato (NVS "agg"); i dispositivi WiFi la dicono in /enh.json.
// Spenti, non raggiungibili, senza file: saltati, con il motivo. "Ferma" non interrompe il dispositivo in corso.
// Chi è rimasto indietro (spento, errore, fermato, o WiFi che in /enh.json dice una versione più vecchia) si ricorda:
// con l'ESP rete già alla versione "Aggiorna tutto" resta proposto e aggiorna solo loro ("rimasti" nel JSON).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

void aggiornaBegin();                // dopo webBegin e coreBegin
void aggiornaPoll();                 // da loop()
void aggiornaJson(JsonObject o);     // {versione, ultima, pagina, controllato, errore, attivo, passi:[{nome, stato, msg}]}
void aggiornaControlla(const char* url = nullptr);   // chiede subito l'ultima release (url: release di prova, vedi aggiorna.cpp)
bool aggiornaTutto(String& errore);  // prepara il piano e parte
void aggiornaFerma();                // dopo il dispositivo in corso non va avanti
// un aggiornamento fatto a mano (pagina, ota.py) cambia il firmware: la versione installata non si sa più
void aggiornaDimentica(uint16_t id); // id 0 = la radio
