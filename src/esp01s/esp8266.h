// Strato ESP8266 del firmware ESP-01S: le stesse funzioni che sull'ESP32 stanno in lib/protocol
// (espnow_link, cifratura di protocol.cpp, ota_rx), riscritte con le API dell'ESP8266:
//   ESP-NOW  espnow.h (SDK NONOS) invece di esp_now.h
//   AES-GCM  BearSSL (incluso nel core ESP8266) invece di PSA Crypto: stesso formato, tag accorciato a 8 byte
//   memoria  LittleFS (un file per valore, con wear leveling) invece di Preferences/NVS
//   OTA      Update dell'ESP8266, poi ESP.restart()
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "protocol.h"

// ---- ESP-NOW ----
struct RxPacket {
  uint8_t mac[6];
  uint8_t len;
  uint8_t data[ESPNOW_MAX_LEN];
};
extern const uint8_t BROADCAST_MAC[6];
bool linkBegin();                       // WiFi STA senza router, canale ESPNOW_CHANNEL, ESP-NOW avviato
bool linkReceive(RxPacket& p);          // un pacchetto ricevuto, se c'è
void linkAddPeer(const uint8_t mac[6]);
bool linkSend(const uint8_t mac[6], const uint8_t* data, size_t len);
const char* macStr(const uint8_t mac[6]);

// ---- Memoria permanente ----
void storeBegin();
bool storeRead(const char* name, void* buf, size_t len);   // false = assente o di lunghezza diversa
void storeWrite(const char* name, const void* buf, size_t len);
void storeRemove(const char* name);

// ---- OTA (come lib/protocol/ota_rx.h) ----
uint8_t otaRxHandle(const uint8_t* pkt, size_t len);
void otaRxPoll();
bool otaRxBusy();                       // aggiornamento in corso
