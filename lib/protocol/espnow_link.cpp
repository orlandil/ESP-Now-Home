#include "espnow_link.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <string.h>
#include <atomic>

const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static QueueHandle_t rxQueue = nullptr;
static std::atomic<uint32_t> rxDropped{0};

struct PeerSlot { bool used; uint8_t mac[6]; uint32_t lastUse; };
static PeerSlot peers[ESPNOW_PEERS];

// Gira nel task WiFi: copia e basta, l'elaborazione avviene in loop().
static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len <= 0 || len > ESPNOW_MAX_LEN || !rxQueue) return;
  RxPacket p;
  memcpy(p.mac, info->src_addr, 6);
  p.rssi = info->rx_ctrl ? info->rx_ctrl->rssi : 0;
  p.len = (uint8_t)len;
  memcpy(p.data, data, len);
  if (xQueueSend(rxQueue, &p, 0) != pdTRUE) rxDropped++;
}

bool linkBegin(const uint8_t* mac) {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (mac && esp_wifi_set_mac(WIFI_IF_STA, mac) != ESP_OK) Serial.println("MAC impostato non accettato: uso quello della scheda");
  esp_wifi_set_ps(WIFI_PS_NONE);  // nessun risparmio energetico: latenza bassa
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  rxQueue = xQueueCreate(16, sizeof(RxPacket));
  if (!rxQueue) return false;
  if (esp_now_init() != ESP_OK) return false;
  return esp_now_register_recv_cb(onRecv) == ESP_OK;
}

bool linkReceive(RxPacket& p, uint32_t wait_ms) {
  return rxQueue && xQueueReceive(rxQueue, &p, pdMS_TO_TICKS(wait_ms)) == pdTRUE;
}

static int findSlot(const uint8_t mac[6]) {
  for (int i = 0; i < ESPNOW_PEERS; i++)
    if (peers[i].used && memcmp(peers[i].mac, mac, 6) == 0) return i;
  return -1;
}

static bool ensurePeer(const uint8_t mac[6]) {
  int i = findSlot(mac);
  if (i >= 0) { peers[i].lastUse = millis(); return true; }

  // posto libero, altrimenti il meno usato di recente
  int victim = -1;
  for (int k = 0; k < ESPNOW_PEERS; k++) if (!peers[k].used) { victim = k; break; }
  if (victim < 0) {
    victim = 0;
    for (int k = 1; k < ESPNOW_PEERS; k++)
      if ((int32_t)(peers[k].lastUse - peers[victim].lastUse) < 0) victim = k;
    esp_now_del_peer(peers[victim].mac);
    peers[victim].used = false;
  }

  esp_now_peer_info_t info = {};
  memcpy(info.peer_addr, mac, 6);
  info.channel = 0;          // canale corrente (ESPNOW_CHANNEL)
  info.ifidx = WIFI_IF_STA;
  info.encrypt = false;      // cifratura applicativa, non quella nativa
  if (esp_now_add_peer(&info) != ESP_OK) return false;
  peers[victim].used = true;
  memcpy(peers[victim].mac, mac, 6);
  peers[victim].lastUse = millis();
  return true;
}

bool linkSend(const uint8_t mac[6], const uint8_t* data, size_t len) {
  if (!ensurePeer(mac)) return false;
  return esp_now_send(mac, data, len) == ESP_OK;
}

void linkRemovePeer(const uint8_t mac[6]) {
  int i = findSlot(mac);
  if (i < 0) return;
  esp_now_del_peer(mac);
  peers[i].used = false;
}

const char* macStr(const uint8_t m[6]) {
  static char s[18];
  snprintf(s, sizeof(s), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return s;
}
