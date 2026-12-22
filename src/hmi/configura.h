// HMI — configurazione dal telefono ed etichetta da stampare.
// Rete di configurazione "ESP-NOW-Home-Pannello-xxxx" (password casuale, ap_pass.h, NVS "hmiap": resta anche dopo le
// impostazioni di fabbrica, così l'etichetta vale ancora). Si accende da sola quando il pannello non ha il WiFi o il
// PIN, quando il PIN è sbagliato o quando il WiFi manca da 2 minuti; si spegne 2 minuti dopo che tutto va. La si può
// accendere anche dallo schermo ("Configura dal telefono", QR).
// HTTP (server di main.cpp):
//   GET  /configura             pagina per scegliere WiFi e PIN dal telefono (dalla rete di configurazione, o con ?k=)
//   GET  /api/reti              reti WiFi intorno [{"s":nome,"r":dBm}]
//   POST /api/configura         {"ssid","pass","pin","host"}: campi vuoti = restano quelli di prima
//   GET  /api/configura/esito   {"wifi":"no|corso|ok|errore","motivo","ip","rete":testo,"ok":collegato all'ESP rete}
//   GET  /etichetta             etichetta da stampare con i QR (lib/protocol/etichetta.h)
//   GET  /api/stato             dati dell'etichetta: indirizzo, apSsid, apPass
// Accesso: dalla rete di configurazione, con X-Pin = PIN del pannello, oppure con ?k= codice mostrato sullo schermo
// (vale 15 minuti).
#pragma once
#include <Arduino.h>
#include <esp_http_server.h>

void configuraBegin(httpd_handle_t web);
void configuraPoll();                 // da loop()
void configuraForza(bool on);         // rete di configurazione accesa comunque (schermata dei QR aperta)
bool configuraApAttivo();
bool configuraDallAp(httpd_req_t* r);  // la richiesta arriva dalla rete di configurazione
String configuraApSsid();
String configuraApPass();
String configuraIndirizzo();          // esp-now-home-hmi-xxxx.local
String configuraCodice();             // nuovo codice per ?k= (15 minuti)
