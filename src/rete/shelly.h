// ESP rete — dispositivi Shelly comandati in locale (facoltativo): relè, prese, misuratori.
// Niente cloud e niente Home Assistant: l'ESP rete li interroga in HTTP sulla rete di casa, senza chiavi.
//   Gen2 e successivi (Plus, Pro, Mini, Gen3, Gen4): /shelly, /rpc/Shelly.GetStatus, /rpc/Switch.Set
//   Gen1 (Shelly 1, 1PM, 2.5, Plug S, EM...): /shelly, /status, /relay/N?turn=on|off|toggle
// Con la password dello Shelly attiva non si collega (va tolta nell'app Shelly o nella sua pagina).
//
// Ogni Shelly diventa uno o due dispositivi del registro (CAP_WIFI | CAP_SHELLY, MAC locale casuale):
//   i suoi relè (switch:N / relays[N], fino a 4)         -> relè con 1-4 canali
//   le sue misure (potenza, tensione, corrente, energia,
//   temperatura; sommate se i canali sono più di uno)     -> nodo "sensori" "<nome> misure"
// L'energia è il contatore dello Shelly stesso (resta nello Shelly anche se l'ESP rete si riavvia).
//
// Il task "shelly" (core 0, priorità bassa) legge ogni Shelly ogni 5 s, uno dopo l'altro, con attese di 3 s al
// massimo: HTTP semplice, non usa il turno HTTPS (tls_turno.h). Dopo 3 letture non riuscite il dispositivo è offline.
// Parte solo quando serve (il primo Shelly, una prova o una ricerca): senza Shelly non usa memoria.
// "Cerca in rete": mDNS _shelly._tcp (Gen2+) e _http._tcp con nome "shelly..." (Gen1).
// WebSocket: shelly_aggiungi {"ip","name","room"}, shelly_togli {"mac"}, shelly_cerca; evento
// {"evt":"shelly","shelly":{"max","disp":[{"mac","name","ip","gen","modello","canali","online","errore"}],
// "cerca":bool,"trovati":[{"ip","nome","gen"}]}} (anche nello snapshot).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "protocol.h"

void shellyBegin();
void shellyPoll();   // task di loop: stati arrivati, esiti, dispositivi tolti dal registro
// comando per un dispositivo Shelly (core.cpp, sendCmd). false = non collegato o coda piena
bool shellyComando(int i, uint16_t tag, const CmdPayload& c);
void shellyAggiungi(uint32_t client, JsonObjectConst d);   // esito con uiShellyEsito quando il task l'ha provato
bool shellyTogli(const char* mac, String& err);
void shellyCerca();
void shellyNodoJson(int i, JsonObject o);   // "shelly": {"ip","gen","modello"} del dispositivo
void shellyJson(JsonObject o);
// in web.cpp
void uiShelly();
void uiShellyEsito(uint32_t client, bool errore, const char* testo);
