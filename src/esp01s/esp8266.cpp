#include "esp8266.h"
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#include <Updater.h>
#include <bearssl/bearssl.h>
extern "C" {
#include <espnow.h>
#include <user_interface.h>
}

const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// ============================================================
// ESP-NOW
// ============================================================
#define RX_SLOTS 4
static RxPacket rxBuf[RX_SLOTS];
static volatile uint8_t rxHead = 0, rxTail = 0;

// Gira nel contesto del sistema: copia e basta, l'elaborazione avviene in loop()
static void onRecv(uint8_t* mac, uint8_t* data, uint8_t len) {
  if (!len || len > ESPNOW_MAX_LEN) return;
  uint8_t next = (rxHead + 1) % RX_SLOTS;
  if (next == rxTail) return;  // pieno: il mittente ritrasmette
  RxPacket& p = rxBuf[rxHead];
  memcpy(p.mac, mac, 6);
  p.len = len;
  memcpy(p.data, data, len);
  rxHead = next;
}

bool linkReceive(RxPacket& p) {
  if (rxTail == rxHead) return false;
  p = rxBuf[rxTail];
  rxTail = (rxTail + 1) % RX_SLOTS;
  return true;
}

// L'ESP8266 tiene al massimo 20 peer: da ripetitore (maglia.h) se ne aggiunge uno per ogni nodo servito, quindi
// si ricordano gli ultimi PEER_MAX aggiunti e si toglie il più vecchio (se era la radio, linkSend la riaggiunge).
#define PEER_MAX 16
static uint8_t peerMac[PEER_MAX][6];
static uint8_t peerN = 0, peerNext = 0;

void linkAddPeer(const uint8_t mac[6]) {
  if (esp_now_is_peer_exist((uint8_t*)mac)) return;
  if (!memcmp(mac, BROADCAST_MAC, 6)) { esp_now_add_peer((uint8_t*)mac, ESP_NOW_ROLE_COMBO, ESPNOW_CHANNEL, nullptr, 0); return; }
  if (peerN == PEER_MAX) esp_now_del_peer(peerMac[peerNext]);
  else peerN++;
  memcpy(peerMac[peerNext], mac, 6);
  peerNext = (peerNext + 1) % PEER_MAX;
  esp_now_add_peer((uint8_t*)mac, ESP_NOW_ROLE_COMBO, ESPNOW_CHANNEL, nullptr, 0);
}

bool linkBegin() {
  WiFi.persistent(false);       // niente scritture in flash per il WiFi
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setSleepMode(WIFI_NONE_SLEEP);  // latenza bassa
  wifi_set_channel(ESPNOW_CHANNEL);
  if (esp_now_init() != 0) return false;
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_register_recv_cb(onRecv);
  linkAddPeer(BROADCAST_MAC);
  return true;
}

bool linkSend(const uint8_t mac[6], const uint8_t* data, size_t len) {
  if (!len) return false;
  linkAddPeer(mac);
  return esp_now_send((uint8_t*)mac, (uint8_t*)data, len) == 0;
}

const char* macStr(const uint8_t m[6]) {
  static char s[18];
  snprintf(s, sizeof(s), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return s;
}

// ============================================================
// Cifratura: AES-128-GCM con BearSSL, identica a lib/protocol/protocol.cpp
// (nonce = direzione | tipo | nodeId | seq | "ENH1", intestazione come dati autenticati, tag di 8 byte)
// ============================================================
static void makeNonce(uint8_t nonce[12], const MsgHeader* h, uint8_t dir) {
  nonce[0] = dir;
  nonce[1] = h->type;
  memcpy(nonce + 2, &h->nodeId, 2);
  memcpy(nonce + 4, &h->seq, 4);
  memcpy(nonce + 8, "ENH1", 4);
}

// Cifra (encrypt = 1) o decifra sul posto `data`; alla fine `gc` contiene il tag
static void gcmRun(br_gcm_context& gc, br_aes_ct_ctr_keys& aes, const uint8_t* key, const MsgHeader* h,
                   uint8_t dir, uint8_t* data, size_t len, int encrypt) {
  uint8_t nonce[12];
  makeNonce(nonce, h, dir);
  br_aes_ct_ctr_init(&aes, key, KEY_LEN);
  br_gcm_init(&gc, &aes.vtable, br_ghash_ctmul32);
  br_gcm_reset(&gc, nonce, sizeof(nonce));
  br_gcm_aad_inject(&gc, h, sizeof(MsgHeader));
  br_gcm_flip(&gc);
  if (len) br_gcm_run(&gc, encrypt, data, len);
}

size_t protoBuild(uint8_t* out, uint8_t type, uint16_t nodeId, uint32_t seq, const void* payload, uint8_t len,
                  const uint8_t* key, uint8_t dir) {
  if (len > MAX_PAYLOAD) return 0;
  bool enc = protoIsEncrypted(type);
  if (enc && !key) return 0;
  MsgHeader* h = (MsgHeader*)out;
  h->version = PROTO_VERSION;
  h->type = type;
  h->nodeId = nodeId;
  h->seq = seq;
  h->len = len;
  uint8_t* p = out + sizeof(MsgHeader);
  if (len) memcpy(p, payload, len);
  if (!enc) return sizeof(MsgHeader) + len;

  br_gcm_context gc;
  br_aes_ct_ctr_keys aes;
  gcmRun(gc, aes, key, h, dir, p, len, 1);
  uint8_t tag[16];
  br_gcm_get_tag(&gc, tag);
  memcpy(p + len, tag, TAG_LEN);  // tag accorciato = i primi 8 byte
  return sizeof(MsgHeader) + len + TAG_LEN;
}

const MsgHeader* protoCheck(const uint8_t* buf, size_t len) {
  if (len < sizeof(MsgHeader)) return nullptr;
  const MsgHeader* h = (const MsgHeader*)buf;
  if (h->version != PROTO_VERSION) return nullptr;
  size_t expected = sizeof(MsgHeader) + h->len + (protoIsEncrypted(h->type) ? TAG_LEN : 0);
  return len == expected ? h : nullptr;
}

bool protoDecrypt(uint8_t* buf, size_t len, const uint8_t* key, uint8_t dir) {
  const MsgHeader* h = protoCheck(buf, len);
  if (!h || !protoIsEncrypted(h->type) || !key) return false;
  uint8_t* p = buf + sizeof(MsgHeader);
  uint8_t plain[MAX_PAYLOAD];
  memcpy(plain, p, h->len);
  br_gcm_context gc;
  br_aes_ct_ctr_keys aes;
  gcmRun(gc, aes, key, h, dir, plain, h->len, 0);
  if (!br_gcm_check_tag_trunc(&gc, p + h->len, TAG_LEN)) return false;  // alterato o chiave sbagliata
  memcpy(p, plain, h->len);
  return true;
}

// ============================================================
// Memoria: un piccolo file per valore in LittleFS
// ============================================================
void storeBegin() { LittleFS.begin(); }  // al primo avvio formatta da solo

static String path(const char* name) { return String("/") + name; }

bool storeRead(const char* name, void* buf, size_t len) {
  File f = LittleFS.open(path(name), "r");
  if (!f) return false;
  bool ok = f.size() == len && f.read((uint8_t*)buf, len) == len;
  f.close();
  return ok;
}

void storeWrite(const char* name, const void* buf, size_t len) {
  File f = LittleFS.open(path(name), "w");
  if (!f) return;
  f.write((const uint8_t*)buf, len);
  f.close();
}

void storeRemove(const char* name) { LittleFS.remove(path(name)); }

// ============================================================
// OTA: come lib/protocol/ota_rx.cpp
// ============================================================
enum { OTA_IDLE, OTA_RUNNING, OTA_DONE };
static uint8_t otaState = OTA_IDLE;
static uint32_t otaTotal = 0, otaExpected = 0, otaLast = 0;
static uint8_t otaMd5[16];

static void otaAbort(const char* why) {
  if (otaState == OTA_RUNNING) {
    Update.end(true);  // scarta quanto scritto (l'immagine non viene attivata)
    Serial.printf("Aggiornamento annullato: %s\n", why);
  }
  otaState = OTA_IDLE;
}

static uint8_t otaBegin(const uint8_t* p, size_t len) {
  if (len != sizeof(OtaBegin)) return ACK_ERR_ARG;
  OtaBegin b;
  memcpy(&b, p, sizeof(b));
  if (otaState == OTA_RUNNING && otaExpected == 0 && b.size == otaTotal && !memcmp(b.md5, otaMd5, 16)) return ACK_OK;
  otaAbort("ricomincia da capo");
  Update.clearError();
  if (!b.size || !Update.begin(b.size)) {
    Serial.printf("Aggiornamento rifiutato (%u byte): %s\n", (unsigned)b.size, Update.getErrorString().c_str());
    return ACK_ERR_OTA;
  }
  char hex[33];
  for (int k = 0; k < 16; k++) sprintf(hex + 2 * k, "%02x", b.md5[k]);
  Update.setMD5(hex);
  otaTotal = b.size;
  memcpy(otaMd5, b.md5, 16);
  otaExpected = 0;
  otaState = OTA_RUNNING;
  Serial.printf("Aggiornamento del firmware: %u byte in arrivo...\n", (unsigned)otaTotal);
  return ACK_OK;
}

static uint8_t otaData(const uint8_t* p, size_t len) {
  if (otaState == OTA_DONE) return ACK_OK;
  if (otaState != OTA_RUNNING || len < 4) return ACK_ERR_OTA;
  uint32_t off;
  memcpy(&off, p, 4);
  p += 4;
  len -= 4;
  if (off + len <= otaExpected) return ACK_OK;  // già scritto (conferma persa)
  if (off != otaExpected || otaExpected + len > otaTotal) return ACK_ERR_ARG;
  if (Update.write((uint8_t*)p, len) != len) {
    Serial.printf("Errore di scrittura: %s\n", Update.getErrorString().c_str());
    otaAbort("errore di scrittura");
    return ACK_ERR_OTA;
  }
  uint32_t before = otaExpected * 10 / otaTotal;
  otaExpected += len;
  if (otaExpected * 10 / otaTotal != before) Serial.printf("  %u%%\n", (unsigned)(otaExpected * 100 / otaTotal));
  return ACK_OK;
}

static uint8_t otaEnd() {
  if (otaState == OTA_DONE) return ACK_OK;
  if (otaState != OTA_RUNNING || otaExpected != otaTotal) return ACK_ERR_OTA;
  if (!Update.end()) {  // controlla MD5 e intestazione dell'immagine
    Serial.printf("Aggiornamento non valido: %s\n", Update.getErrorString().c_str());
    otaState = OTA_IDLE;
    return ACK_ERR_OTA;
  }
  otaState = OTA_DONE;
  Serial.println("Aggiornamento completato e verificato: riavvio tra poco.");
  return ACK_OK;
}

uint8_t otaRxHandle(const uint8_t* pkt, size_t len) {
  if (!len) return ACK_ERR_ARG;
  otaLast = millis();
  switch (pkt[0]) {
    case OTA_BEGIN: return otaBegin(pkt + 1, len - 1);
    case OTA_DATA:  return otaData(pkt + 1, len - 1);
    case OTA_END:   return otaEnd();
    case OTA_ABORT: otaAbort("richiesto dall'ESP rete"); return ACK_OK;
  }
  return ACK_ERR_ARG;
}

bool otaRxBusy() { return otaState == OTA_RUNNING; }

void otaRxPoll() {
  if (otaState == OTA_RUNNING && millis() - otaLast > OTA_IDLE_MS) otaAbort("nessun dato da 30 s");
  if (otaState == OTA_DONE && millis() - otaLast > 1000) {
    Serial.println("Riavvio con il nuovo firmware.");
    uint8_t uno = 1;
    storeWrite("daota", &uno, 1);   // arrivato via radio: all'avvio non si dimentica l'abbinamento (main.cpp)
    Serial.flush();
    ESP.restart();
  }
}
