#include "protocol.h"
#include <string.h>
#include <psa/crypto.h>

// AES-128-GCM con tag accorciato a 8 byte, tramite l'API PSA (mbedtls 4 / core Arduino 4.x).
static const psa_algorithm_t AEAD_ALG = PSA_ALG_AEAD_WITH_SHORTENED_TAG(PSA_ALG_GCM, TAG_LEN);

static psa_key_id_t importKey(const uint8_t* key, psa_key_usage_t usage) {
  static bool ready = false;
  if (!ready) ready = psa_crypto_init() == PSA_SUCCESS;
  if (!ready) return 0;
  psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
  psa_set_key_bits(&attr, KEY_LEN * 8);
  psa_set_key_algorithm(&attr, AEAD_ALG);
  psa_set_key_usage_flags(&attr, usage);
  psa_key_id_t id = 0;
  if (psa_import_key(&attr, key, KEY_LEN, &id) != PSA_SUCCESS) return 0;
  return id;
}

// Nonce GCM (12 byte): direzione | tipo | nodeId | seq | "ENH1".
// È unico per chiave finché il contatore non si ripete: i messaggi dati usano il contatore
// del mittente, gli ACK il seq confermato (tipo diverso => nonce diverso).
static void makeNonce(uint8_t nonce[12], const MsgHeader* h, uint8_t dir) {
  nonce[0] = dir;
  nonce[1] = h->type;
  memcpy(nonce + 2, &h->nodeId, 2);
  memcpy(nonce + 4, &h->seq, 4);
  memcpy(nonce + 8, "ENH1", 4);
}

size_t protoBuild(uint8_t* out, uint8_t type, uint16_t nodeId, uint32_t seq,
                  const void* payload, uint8_t len, const uint8_t* key, uint8_t dir) {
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
  if (!enc) {
    if (len) memcpy(p, payload, len);
    return sizeof(MsgHeader) + len;
  }

  uint8_t nonce[12];
  makeNonce(nonce, h, dir);
  psa_key_id_t k = importKey(key, PSA_KEY_USAGE_ENCRYPT);
  if (!k) return 0;
  size_t outLen = 0;  // il risultato è testo cifrato seguito dal tag
  psa_status_t st = psa_aead_encrypt(k, AEAD_ALG, nonce, sizeof(nonce), out, sizeof(MsgHeader),
                                     (const uint8_t*)payload, len, p, len + TAG_LEN, &outLen);
  psa_destroy_key(k);
  return (st == PSA_SUCCESS && outLen == len + TAG_LEN) ? sizeof(MsgHeader) + outLen : 0;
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
  uint8_t nonce[12];
  makeNonce(nonce, h, dir);
  uint8_t* p = buf + sizeof(MsgHeader);
  uint8_t plain[MAX_PAYLOAD];
  psa_key_id_t k = importKey(key, PSA_KEY_USAGE_DECRYPT);
  if (!k) return false;
  size_t outLen = 0;
  psa_status_t st = psa_aead_decrypt(k, AEAD_ALG, nonce, sizeof(nonce), buf, sizeof(MsgHeader),
                                     p, h->len + TAG_LEN, plain, sizeof(plain), &outLen);
  psa_destroy_key(k);
  if (st != PSA_SUCCESS || outLen != h->len) return false;
  memcpy(p, plain, outLen);
  return true;
}

const char* msgTypeName(uint8_t t) {
  switch (t) {
    case MSG_HELLO: return "HELLO";
    case MSG_PAIR_OK: return "PAIR_OK";
    case MSG_CMD: return "CMD";
    case MSG_STATE: return "STATE";
    case MSG_ACK: return "ACK";
    case MSG_HEARTBEAT: return "HEARTBEAT";
    case MSG_OTA: return "OTA";
    case MSG_RELAY: return "RELAY";
    default: return "?";
  }
}

const char* nodeTypeName(uint8_t t) {
  switch (t) {
    case NODE_RELAY: return "rele";
    case NODE_TEMP_HUM: return "temp/umid";
    case NODE_PIR: return "PIR";
    case NODE_CONTACT: return "contatto";
    case NODE_CAMERA: return "telecamera";
    case NODE_SENSORS: return "sensori";
    case NODE_MOTOR: return "motore";
    case NODE_THERMO: return "termostato";
    default: return "?";
  }
}

const char* measKey(uint8_t kind) {
  static const char* k[] = {"?", "temp", "hum", "press", "lux", "co2", "sound", "soundPeak", "gas", "temp2"};
  return kind < M_COUNT ? k[kind] : "?";
}

float measValue(uint8_t kind, int32_t v) {
  switch (kind) {
    case M_TEMP: case M_TEMP2: case M_HUM: case M_PRESS: return v / 100.0f;   // °C, %, hPa
    case M_LUX: case M_SOUND: case M_SOUND_PEAK: return v / 10.0f;
    case M_GAS: return v / 1000.0f;                                          // kΩ
    default: return (float)v;                                                // ppm
  }
}

const char* chipName(uint8_t chip) {
  static const char* n[] = {"?", "AHT10", "AHT20", "BMP280", "BME280", "BME680", "SHT3x", "SHT4x", "HTU21D",
                            "BH1750", "SCD4x", "DS18B20", "DHT22", "DHT11", "MAX4466", "MiCS-5524", "Home Assistant"};
  return chip < CHIP_COUNT ? n[chip] : "?";
}
