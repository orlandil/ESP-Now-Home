// WiFi collegato "solo per la scheda": a volte il router (o un ripetitore) stacca una ESP32 e lei non se ne accorge.
// WiFi.status() resta WL_CONNECTED, la riconnessione automatica non parte, la rete di configurazione nemmeno, e
// nessuno la raggiunge più finché non si riavvia (successo alla stampante il 2026-12-27, a metà stampa).
//
// Qui si chiede al router se la sente ancora: ping al gateway (3 colpi) ogni WIFI_VIVO_OGNI_MS. Dopo WIFI_VIVO_MUTI
// controlli di fila senza risposta wifiVivoPoll() restituisce true una volta: chi chiama rifà il WiFi a modo suo
// (disconnessione e WiFi.begin, rete di configurazione compresa). Il controllo vale solo dopo che il router ha
// risposto almeno una volta da quando la scheda è accesa: un router che non risponde mai ai ping non fa
// rifare il WiFi per niente. Non si dimentica dopo una riconnessione: se anche quella resta "solo per la scheda",
// dopo altri WIFI_VIVO_MUTI controlli si rifà di nuovo (prima restava così per sempre).
//
//   loop():  if (wifiVivoPoll(WiFi.status() == WL_CONNECTED)) { ...rifai il WiFi... }
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include "ping/ping_sock.h"

#ifndef WIFI_VIVO_OGNI_MS
#define WIFI_VIVO_OGNI_MS 30000UL
#endif
#ifndef WIFI_VIVO_MUTI
#define WIFI_VIVO_MUTI 3
#endif

struct WifiVivo {
  esp_ping_handle_t ping = nullptr;
  volatile uint8_t risposte = 0;
  volatile bool finito = false;
  bool risponde = false, eraCollegata = false;
  uint8_t muti = 0;
  uint32_t ultimo = 0, ripristini = 0;
};
inline WifiVivo wifiVivo;

inline void wifiVivoChiudi() {
  if (!wifiVivo.ping) return;
  esp_ping_stop(wifiVivo.ping);
  esp_ping_delete_session(wifiVivo.ping);
  wifiVivo.ping = nullptr;
}

inline void wifiVivoAvvia() {
  uint32_t gw = (uint32_t)WiFi.gatewayIP();
  if (!gw) return;
  esp_ping_config_t c = ESP_PING_DEFAULT_CONFIG();
  c.target_addr.type = IPADDR_TYPE_V4;
  c.target_addr.u_addr.ip4.addr = gw;
  c.count = 3;
  c.interval_ms = 500;
  c.timeout_ms = 1000;
  c.task_stack_size = 3072;   // con 2560 sull'ESP rete restavano 344-488 byte liberi (avviso dello stack)
  esp_ping_callbacks_t cb = {};
  cb.on_ping_success = [](esp_ping_handle_t, void *) { wifiVivo.risposte++; };
  cb.on_ping_end = [](esp_ping_handle_t, void *) { wifiVivo.finito = true; };
  wifiVivo.risposte = 0;
  wifiVivo.finito = false;
  if (esp_ping_new_session(&c, &cb, &wifiVivo.ping) != ESP_OK) {
    wifiVivo.ping = nullptr;
    return;
  }
  esp_ping_start(wifiVivo.ping);
}

// Da loop(). true = il router non la sente più: rifare il WiFi adesso
inline bool wifiVivoPoll(bool collegata) {
  WifiVivo &v = wifiVivo;
  uint32_t ora = millis();
  if (collegata != v.eraCollegata) {
    v.eraCollegata = collegata;
    wifiVivoChiudi();
    v.muti = 0;   // risponde resta: se il router ha risposto una volta, dopo una riconnessione deve rispondere ancora
    v.ultimo = ora - WIFI_VIVO_OGNI_MS + 5000;   // primo controllo 5 s dopo il collegamento
  }
  if (!collegata) return false;
  if (v.ping && v.finito) {
    bool ok = v.risposte > 0;
    wifiVivoChiudi();
    if (ok) {
      v.risponde = true;
      v.muti = 0;
    } else if (v.risponde && ++v.muti >= WIFI_VIVO_MUTI) {
      v.muti = 0;
      v.ripristini++;
      v.ultimo = ora;
      return true;
    }
  }
  if (!v.ping && ora - v.ultimo >= WIFI_VIVO_OGNI_MS) {
    v.ultimo = ora;
    wifiVivoAvvia();
  }
  return false;
}

// Quante volte il WiFi è stato rifatto perché il router non la sentiva più (da quando è accesa)
inline uint32_t wifiVivoRipristini() { return wifiVivo.ripristini; }
