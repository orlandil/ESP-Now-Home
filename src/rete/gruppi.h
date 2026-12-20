// ESP rete — gruppi: più dispositivi del registro mostrati come una scheda sola (pagina e pannelli), per esempio le
// tante entità di Home Assistant di un unico apparecchio. I dispositivi restano quelli di prima (automazioni per nome,
// storico, Telegram, Alexa): cambia solo come si vedono. Un dispositivo sta in un gruppo al massimo.
// Ogni componente ha un'etichetta breve e "in vista" (sempre sulla scheda) oppure no (solo quando la si estende).
// NVS namespace "gruppi": "nomi" (GruppoNome[]) e "membri" (Membro[], nell'ordine in cui si vedono).
// WebSocket, a pezzi perché un comando è di 400 byte al massimo:
//   {"cmd":"gruppo","id" (0 = nuovo),"nome","stanza","da":0,"m":[[idNodo,inVista,"etichetta"],..],"fine":false}
//   {"cmd":"gruppo","id","da":6,"m":[..],"fine":true}   ("da" = quanti componenti già mandati; si salva solo con "fine")
//   {"cmd":"gruppo_del","id"}                            (i dispositivi tornano con la loro scheda)
// evento {"evt":"gruppi","gruppi":[{"id","nome","stanza","membri":[[idNodo,inVista,"etichetta"],..]}]} (anche snapshot).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define GRUPPI_MAX 12

void gruppiBegin();
void gruppiPoll();   // toglie i dispositivi non più nel registro (un gruppo vuoto sparisce)
// un pezzo del comando "gruppo"; finito = gruppo salvato. false + messaggio per l'utente in err
bool gruppoSet(uint32_t client, JsonDocument& d, bool* finito, const char** err);
bool gruppoDel(uint8_t id);
void gruppiJson(JsonArray a);
void uiGruppi();     // in web.cpp
