// ESP rete — come la pagina conta l'energia: quale dispositivo misura tutta la casa (contatore generale) e quali
// dispositivi con la potenza restano fuori dal riassunto. NVS namespace "energia": "gen" = id del contatore generale
// (0 = nessuno: si sommano i dispositivi), "via" = id esclusi (int16).
// WebSocket: {"cmd":"energia","gen":5,"via":[7,9]}; evento {"evt":"energia","energia":{"gen","via"}} (anche nello
// snapshot). Con il contatore generale la pagina mostra la sua potenza e i suoi kWh; gli altri dispositivi ci passano
// dentro: si mostrano ma non si sommano.
#pragma once
#include <ArduinoJson.h>

void energiaBegin();
bool energiaSet(int gen, JsonVariantConst via);   // true = cambiato
void energiaCosto(JsonObjectConst d);   // {"on", "prezzo"}: costo in euro accanto ai kWh (spento di serie; NVS "costo", "prezzo")
void energiaJson(JsonObject o);          // gen, via, costo, prezzo (euro al kWh)
void uiEnergia();   // in web.cpp
