// Rete a maglia, parte dei nodi (vedi RelayHeader in protocol.h): un salto al massimo.
// Comune ai nodi ESP32 (src/nodi, src/sensori) e all'ESP-01S (src/esp01s): va incluso una volta sola, dal main,
// dopo espnow_link.h o esp8266.h (usa linkSend e BROADCAST_MAC).
//
//   magliaBegin(...)            all'avvio, dopo linkBegin(): MAC della scheda, abbinamento e scelta "ripetitore"
//   magliaRx(p)                 per ogni pacchetto ricevuto, prima di guardarlo: inoltra quello da inoltrare.
//                               true = pacchetto da gestire (se era per noi in un broadcast della radio è già aperto)
//   magliaInvia(buf, n, bcast)  verso la radio: diretto o tramite il ripetitore imparato; bcast = tramite chiunque
//   magliaRispondi(src, ...)    risposta (ACK) per la strada da cui è arrivato il messaggio
//   magliaImpara(src)           messaggio valido e nuovo dalla radio: la strada per parlarle è quella
#pragma once
#include <string.h>
#include "protocol.h"

static struct {
  uint8_t self[6];            // MAC di questa scheda
  const uint8_t* radio;       // MAC della radio (dentro la struttura dell'abbinamento del nodo)
  const uint16_t* id;         // id del nodo (0 = non abbinato)
  bool ripetitore;            // fa da ripetitore (a batteria mai: dorme)
  bool via;                   // si parla alla radio tramite il ripetitore `rip`
  uint8_t rip[6];
  uint32_t inoltrati;         // statistiche per la console
} maglia;

static bool magliaBcast(const uint8_t* m) { return !memcmp(m, BROADCAST_MAC, 6); }

static void magliaBegin(const uint8_t self[6], const uint8_t* radioMac, const uint16_t* id, bool ripetitore) {
  memcpy(maglia.self, self, 6);
  maglia.radio = radioMac;
  maglia.id = id;
  maglia.ripetitore = ripetitore;
  maglia.via = false;
}

// Involucro: RelayHeader (mac) + messaggio, mandato a `to`
static bool magliaIncarta(const uint8_t to[6], const uint8_t mac[6], const uint8_t* buf, size_t len) {
  if (len > RELAY_MAX_INNER) return false;
  uint8_t out[ESPNOW_MAX_LEN];
  RelayHeader h = {PROTO_VERSION, MSG_RELAY, {0}};
  memcpy(h.mac, mac, 6);
  memcpy(out, &h, sizeof(h));
  memcpy(out + sizeof(h), buf, len);
  return linkSend(to, out, sizeof(h) + len);
}

static bool magliaRx(RxPacket& p) {
  if (p.len < 2 || p.data[1] != MSG_RELAY) return true;
  if (p.len <= sizeof(RelayHeader) || p.data[0] != PROTO_VERSION) return false;
  RelayHeader h;
  memcpy(&h, p.data, sizeof(h));
  const uint8_t* in = p.data + sizeof(h);
  uint8_t n = p.len - sizeof(h);
  bool abbinato = *maglia.id != 0;
  bool dallaRadio = abbinato && !memcmp(p.mac, maglia.radio, 6);
  if (!memcmp(h.mac, maglia.self, 6)) {
    // per noi: un broadcast della radio (o di chi non è la nostra radio: il messaggio interno dirà se è valido)
    memmove(p.data, in, n);
    p.len = n;
    return true;
  }
  if (!abbinato || !maglia.ripetitore) return false;
  if (dallaRadio) {                       // giù: al nodo, senza involucro
    if (!magliaBcast(h.mac) && linkSend(h.mac, in, n)) maglia.inoltrati++;
    return false;
  }
  if (magliaBcast(h.mac) || !memcmp(h.mac, maglia.radio, 6)) {   // su: alla nostra radio, con il MAC di chi parte
    if (magliaIncarta(maglia.radio, p.mac, in, n)) maglia.inoltrati++;
  }
  return false;
}

static void magliaImpara(const uint8_t src[6]) {
  maglia.via = memcmp(src, maglia.radio, 6) != 0;
  if (maglia.via) memcpy(maglia.rip, src, 6);
}

static void magliaInvia(const uint8_t* buf, size_t len, bool bcast) {
  if (!len) return;
  if (bcast) magliaIncarta(BROADCAST_MAC, *maglia.id ? maglia.radio : BROADCAST_MAC, buf, len);
  else if (maglia.via) magliaIncarta(maglia.rip, maglia.radio, buf, len);
  else linkSend(maglia.radio, buf, len);
}

static void magliaRispondi(const uint8_t src[6], const uint8_t* buf, size_t len) {
  if (!len) return;
  if (!memcmp(src, maglia.radio, 6)) linkSend(maglia.radio, buf, len);
  else magliaIncarta(src, maglia.radio, buf, len);
}

// PAIR_OK: diretto (il mittente è la radio) o tramite un ripetitore (il MAC della radio è in fondo).
// false = lunghezza sbagliata.
static bool magliaPairOk(const uint8_t src[6], const uint8_t* pl, uint8_t len, PairOkPayload& po, uint8_t radio[6]) {
  if (len == sizeof(PairOkPayload)) {
    memcpy(&po, pl, sizeof(po));
    memcpy(radio, src, 6);
  } else if (len == sizeof(PairOkRelayed)) {
    PairOkRelayed r;
    memcpy(&r, pl, sizeof(r));
    po = r.p;
    memcpy(radio, r.radioMac, 6);
  } else {
    return false;
  }
  return true;
}
