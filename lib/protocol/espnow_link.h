// Strato ESP-NOW comune a radio e nodi: WiFi su canale fisso, coda di ricezione, peer al volo.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "protocol.h"

struct RxPacket {
  uint8_t mac[6];
  int8_t  rssi;
  uint8_t len;
  uint8_t data[ESPNOW_MAX_LEN];
};

extern const uint8_t BROADCAST_MAC[6];

// WiFi in STA senza collegarsi al router, canale ESPNOW_CHANNEL, ESP-NOW avviato.
// mac: MAC da usare al posto di quello della scheda (radio sostituita, vedi U_SET_MAC); nullptr = il suo.
bool linkBegin(const uint8_t* mac = nullptr);

// Preleva un pacchetto ricevuto (riempito dal callback ESP-NOW). wait_ms = 0: non attende.
bool linkReceive(RxPacket& p, uint32_t wait_ms = 0);

// Invia a `mac`. Se il peer non è registrato lo aggiunge; oltre ESPNOW_PEERS toglie il meno usato.
bool linkSend(const uint8_t mac[6], const uint8_t* data, size_t len);

// Toglie un peer (per esempio dopo la rimozione di un nodo).
void linkRemovePeer(const uint8_t mac[6]);

// "AA:BB:CC:DD:EE:FF" in un buffer statico (non rientrante, solo per i log).
const char* macStr(const uint8_t mac[6]);
