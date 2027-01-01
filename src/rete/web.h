// ESP rete — WiFi (con pagina di configurazione), mDNS, pagina web e WebSocket.
#pragma once

#define HOSTNAME     "esp-now-home"   // http://esp-now-home.local
#define AP_SSID      "ESP-NOW-Home"   // rete di configurazione
#define DEFAULT_PIN  "1234"

void webBegin();
void webPoll();

// Per la console seriale
void webPrintStatus();
void webForgetWifi();              // cancella la rete salvata e riavvia in configurazione
bool webSetPin(const char* pin);   // 4-8 cifre; scollega tutte le sessioni
String webPin();                   // PIN attuale (aggiorna.cpp: i pannelli C++ si aggiornano con il PIN dell'ESP rete)
void uiAggiorna();                 // evento "aggiorna" a pagina e pannelli (aggiorna.h)
void uiDiag(int i);   // rapporto di diagnosi cambiato (diagnosi.cpp): a tutte le pagine
