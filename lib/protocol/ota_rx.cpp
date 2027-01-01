#include "ota_rx.h"
#include "diag_comune.h"
#include "riavvio.h"
#include "fw_usb.h"
#include <Arduino.h>
#include <Update.h>
#include "protocol.h"

static OtaRxState state = OTA_RX_IDLE;
static uint32_t total = 0, expected = 0, lastActivity = 0;
static uint8_t md5[16];
static uint8_t lastPct = 0;

OtaRxState otaRxState() { return state; }

static void abortUpdate(const char* why) {
  if (Update.isRunning()) Update.abort();
  if (state == OTA_RX_RUNNING) Serial.printf("Aggiornamento annullato: %s\n", why);
  state = OTA_RX_IDLE;
}

static uint8_t onBegin(const uint8_t* p, size_t len) {
  if (len != sizeof(OtaBegin)) return ACK_ERR_ARG;
  OtaBegin b;
  memcpy(&b, p, sizeof(b));
  // BEGIN ripetuto (conferma persa) prima di qualsiasi dato: va bene così
  if (state == OTA_RX_RUNNING && expected == 0 && b.size == total && !memcmp(b.md5, md5, 16)) return ACK_OK;
  abortUpdate("ricomincia da capo");
  if (!b.size || !Update.begin(b.size)) {
    Serial.printf("Aggiornamento rifiutato (%u byte): %s\n", (unsigned)b.size, Update.errorString());
    return ACK_ERR_OTA;
  }
  char hex[33];
  for (int k = 0; k < 16; k++) sprintf(hex + 2 * k, "%02x", b.md5[k]);
  Update.setMD5(hex);
  total = b.size;
  memcpy(md5, b.md5, 16);
  expected = 0;
  lastPct = 0;
  state = OTA_RX_RUNNING;
  Serial.printf("Aggiornamento del firmware: %u byte in arrivo...\n", (unsigned)total);
  return ACK_OK;
}

static uint8_t onData(const uint8_t* p, size_t len) {
  if (state == OTA_RX_DONE) return ACK_OK;  // pezzo ripetuto dopo la fine
  if (state != OTA_RX_RUNNING || len < 4) return ACK_ERR_OTA;
  uint32_t off;
  memcpy(&off, p, 4);
  p += 4;
  len -= 4;
  if (off + len <= expected) return ACK_OK;  // già scritto (conferma persa)
  if (off != expected || expected + len > total) return ACK_ERR_ARG;
  if (Update.write((uint8_t*)p, len) != len) {
    Serial.printf("Errore di scrittura: %s\n", Update.errorString());
    abortUpdate("errore di scrittura");
    return ACK_ERR_OTA;
  }
  expected += len;
  uint8_t pct = (uint64_t)expected * 100 / total;
  if (pct / 10 != lastPct / 10) Serial.printf("  %u%%\n", pct);
  lastPct = pct;
  return ACK_OK;
}

static uint8_t onEnd() {
  if (state == OTA_RX_DONE) return ACK_OK;
  if (state != OTA_RX_RUNNING || expected != total) return ACK_ERR_OTA;
  if (!Update.end()) {
    Serial.printf("Aggiornamento non valido: %s\n", Update.errorString());
    state = OTA_RX_IDLE;
    return ACK_ERR_OTA;
  }
  state = OTA_RX_DONE;
  Serial.println("Aggiornamento completato e verificato: riavvio tra poco.");
  return ACK_OK;
}

uint8_t otaRxHandle(const uint8_t* pkt, size_t len) {
  if (!len) return ACK_ERR_ARG;
  lastActivity = millis();
  switch (pkt[0]) {
    case OTA_BEGIN: return onBegin(pkt + 1, len - 1);
    case OTA_DATA:  return onData(pkt + 1, len - 1);
    case OTA_END:   return onEnd();
    case OTA_ABORT:
      if (state == OTA_RX_RUNNING) abortUpdate("richiesto dall'ESP rete");
      return ACK_OK;
  }
  return ACK_ERR_ARG;
}

void otaRxPoll() {
  if (state == OTA_RX_RUNNING && millis() - lastActivity > OTA_IDLE_MS) abortUpdate("nessun dato da 30 s");
  if (state == OTA_RX_DONE && millis() - lastActivity > 1000) {
    Serial.println("Riavvio con il nuovo firmware.");
    fwArrivatoDaOta();   // fw_usb.h: un firmware arrivato via radio non fa perdere l'abbinamento
    diagSegnaRiavvio("aggiornamento");
    Serial.flush();
    riavvia();  // vedi riavvio.h
  }
}
