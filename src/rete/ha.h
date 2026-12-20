// ESP rete — dispositivi di Home Assistant (facoltativo, spento di serie): il contrario di MQTT. L'ESP rete si
// collega all'API WebSocket di Home Assistant (ws://<indirizzo>:8123/api/websocket) con un token di accesso a lunga
// durata, si iscrive solo alle entità scelte (subscribe_entities) e le comanda con call_service. Niente broker.
//
// Ogni entità scelta diventa un dispositivo del registro (CAP_WIFI | CAP_HA, MAC locale casuale, nessun
// abbinamento): card sulla pagina e sul pannello, automazioni per nome, storico, Telegram, come gli altri.
//   switch, light, input_boolean, fan           -> relè a 1 canale (accendi / spegni / commuta)
//   binary_sensor (motion, occupancy, presence,  -> PIR; gli altri binary_sensor -> contatto (on = aperto)
//                  moving, vibration)
//   sensor con device_class o unità di            -> nodo "sensori" (MeasKind): temperatura (°C, °F), umidità (%),
//          temperatura, umidità, pressione,           pressione (hPa, mbar, kPa, Pa, inHg), luce (lx), CO2 (ppm),
//                                                     potenza (W, kW), energia (Wh, kWh), corrente (A), tensione (V);
//          luce, CO2                                  più sensori possono stare nello stesso dispositivo (una
//                                                     seconda temperatura diventa la "sonda", M_TEMP2)
// Se Home Assistant non risponde i suoi dispositivi vanno offline (senza un evento per ciascuno nello storico); quelli
// ESP-NOW non ne risentono. Su MQTT non vanno mai (sarebbero doppi in Home Assistant), su Alexa solo se lo si sceglie.
//
// Il task "ha" (core 0) tiene la connessione e passa a loop() stati e risposte con una coda, come Telegram.
// Impostazioni in NVS (namespace "ha"): on, host, port, token, ent (entità scelte). Il token non torna mai alla pagina.
// WebSocket: ha {"on","host","port","token" (assente = resta)}, ha_elenco (entità di Home Assistant, solo a chi lo
// chiede: {"evt":"ha_elenco","ok","voci":[{"e","n","d","s","u","t"}]}), ha_aggiungi {"entity","name","room","to"}
// (to = id di un dispositivo "sensori" di Home Assistant a cui aggiungerla, 0 = nuovo), ha_togli {"entity"};
// evento {"evt":"ha","ha":{...}} (anche nello snapshot).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "protocol.h"

void haBegin();
void haPoll();          // task di loop: stati arrivati, risposte, dispositivi tolti dal registro
// token nullptr = resta quello salvato; false + messaggio per l'utente in err
bool haSet(bool on, const char* host, uint16_t port, const char* token, const char** err);
void haElenco(uint32_t client);   // chiede a Home Assistant le entità: la risposta va solo a quel client
bool haAggiungi(const char* entity, const char* name, const char* room, uint16_t to, String& err);
bool haTogli(const char* entity, String& err);
// comando per un dispositivo di Home Assistant (core.cpp, sendCmd). false = Home Assistant non collegato
bool haComando(int i, uint16_t tag, const CmdPayload& c);
void haNodoJson(int i, JsonObject o);   // "ha": [entità] del dispositivo
void haJson(JsonObject o);
// in web.cpp
void uiHa();
void uiHaElenco(uint32_t client, JsonDocument& d);
