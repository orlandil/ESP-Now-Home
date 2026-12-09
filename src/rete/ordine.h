// ESP rete — ordine scelto dall'utente per le stanze e per i dispositivi dentro le stanze (pagina e pannello HMI lo
// seguono; quello che non è nell'elenco va in fondo, in ordine alfabetico). NVS namespace "ordine": "disp" = id in
// ordine (int16: > 0 dispositivo del registro, < 0 telecamera di un altro sistema), "stanze" = nomi separati da "\n".
// WebSocket: {"cmd":"ordine","disp":[3,1,-2],"stanze":["Sala","Cucina"]} (anche uno solo dei due);
// evento {"evt":"ordine","ordine":{"disp":[..],"stanze":[..]}} (anche nello snapshot).
#pragma once
#include <ArduinoJson.h>

void ordineBegin();
bool ordineSet(JsonVariantConst disp, JsonVariantConst stanze);   // true = cambiato
void ordineJson(JsonObject o);
void uiOrdine();   // in web.cpp
