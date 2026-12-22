// ESP rete — aggiornamento del firmware (OTA) di tutte le schede.
//
//   ESP rete     il file arriva via HTTP (web.cpp) e si scrive subito nell'altra partizione (Update)
//   pagina web   come sopra, nella partizione LittleFS
//   radio        il file si tiene in PSRAM e si manda alla radio a pezzi via UART (U_RADIO_OTA)
//   nodi         il file si tiene in PSRAM e si manda a pezzi alla radio (U_NODE_OTA), che li inoltra
//                al nodo via ESP-NOW cifrati con la sua chiave (MSG_OTA). I nodi a batteria lo ricevono
//                al primo risveglio dopo la richiesta.
// Un pezzo alla volta, con conferma e ritrasmissione: l'MD5 finale e la verifica dell'immagine sul
// dispositivo garantiscono che parta solo un firmware integro. Un aggiornamento alla volta.
//
// Prima di iniziare si controlla la carta d'identità del firmware (ENH_FW_ID in protocol.h):
// ruolo, tipo di nodo e batteria devono corrispondere al dispositivo scelto.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "uart_msgs.h"

enum OtaTarget : uint8_t { OTA_NONE, OTA_RETE, OTA_FS, OTA_RADIO, OTA_NODE };

// Carta d'identità trovata in un file .bin
struct FwId {
  char role[10];
  int  type, batt;
  char date[24];
};

// Cerca la carta d'identità un pezzo alla volta (anche a cavallo tra due pezzi del file).
class FwIdScanner {
 public:
  void reset() { n_ = 0; found_ = false; }
  void feed(const uint8_t* d, size_t len);
  bool found() const { return found_; }
  const FwId& id() const { return id_; }
 private:
  bool parse();
  char buf_[64];
  uint8_t n_ = 0, m_ = 0, bars_ = 0;
  bool found_ = false;
  FwId id_;
};

// Controlla che il firmware vada bene per il dispositivo. false = rifiutato, motivo in err.
bool otaCheckId(const FwIdScanner& s, OtaTarget t, int nodeIdx, char* err, size_t errLen);

// ---- stato della ricezione HTTP (chiamate dal task del web server) ----
void otaRecvBegin(OtaTarget t, int nodeIdx, size_t total);
void otaRecvProgress(size_t got);
void otaRecvFail(const char* msg);
void otaSelfDone(const char* msg);       // ESP rete o pagina scritte: riavvio imminente

// ---- invio alla radio o a un nodo (task di loop) ----
// img in PSRAM: da qui in poi la libera ota.cpp
void otaStart(OtaTarget t, int nodeIdx, uint8_t* img, size_t size);
void otaAbort(const char* why);
bool otaBusy();
bool otaRiuscito();                      // l'ultimo aggiornamento è finito bene (aggiorna.cpp)
void otaPoll();

// dal nucleo (core.cpp)
void otaOnResult(const UResult& r);      // U_RESULT con tag OTA_TAG_BIT
void otaOnRadioRes(const URadioOtaRes& r);
void otaOnRadioReady();

// stato per la pagina / HMI e la console
void otaStatusJson(JsonObject o);
void otaPrintStatus();
void uiOta();                            // in web.cpp
