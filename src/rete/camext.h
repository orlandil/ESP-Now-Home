// ESP rete — telecamere di altri sistemi (es. ESPHome / Home Assistant): solo anteprima e diretta sulla pagina.
// L'ESP rete tiene soltanto l'elenco (nome, stanza, indirizzi) e lo dà alla pagina: foto e diretta le legge il browser
// direttamente dalla telecamera, e solo con la pagina aperta. Non sono dispositivi abbinati: non occupano posti nel
// registro né collegamenti WiFi, niente comandi, movimento, archivio, automazioni.
// Elenco in NVS (namespace "camext", JSON). WebSocket: comandi extcam {"id":0 = nuova,"name","room","foto","live"},
// extcam_del {"id"}; evento {"evt":"extcams","extcams":[{"id","name","room","foto","live"}]} (anche nello snapshot).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define MAX_EXTCAMS 8

void camextBegin();
void camextJson(JsonArray a);
// false + messaggio per l'utente in err se i valori non vanno
bool camextSet(int id, const char* name, const char* room, const char* foto, const char* live, const char** err);
bool camextDel(int id);
void uiExtcams();   // in web.cpp
