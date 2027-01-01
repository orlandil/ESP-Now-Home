// Collegamento affidabile radio <-> rete sopra i pacchetti di uart_frame.h.
// Payload di ogni pacchetto dati: sessione (2 byte, casuale a ogni avvio) | seq (1 byte) | dati.
// Chi riceve risponde subito con un ACK (tipo 0, payload = seq). Senza ACK entro 20 ms il mittente
// ritrasmette, fino a 5 volte, poi scarta il pacchetto e passa al successivo.
// Un solo pacchetto in volo: l'ordine è garantito. Stessa sessione e stesso seq dell'ultimo
// ricevuto = duplicato (ACK perso): si rimanda l'ACK ma non lo si consegna di nuovo.
#pragma once
#include <Arduino.h>
#include "uart_frame.h"

#define ULINK_ACK_TIMEOUT_MS 20
#define ULINK_MAX_RETRIES    5
#define ULINK_QUEUE_LEN      48   // lunghezza di serie della coda di invio
#define ULINK_HDR            3
#define ULINK_MAX_DATA       (UART_MAX_PAYLOAD - ULINK_HDR)
#define ULINK_ACK_TYPE       0x00

class UartLink {
 public:
  // Chiamato da poll() per ogni pacchetto nuovo. `data` vale solo durante la chiamata.
  typedef void (*Handler)(uint8_t type, const uint8_t* data, uint8_t len);
  struct Stats { uint32_t sent, retries, dropped, received, dups, overflow; };

  // queueLen (max 255): pacchetti in attesa di invio; la coda va in PSRAM se c'è.
  void begin(HardwareSerial& s, int rxPin, int txPin, Handler h, uint8_t queueLen = ULINK_QUEUE_LEN);
  // Mette in coda un pacchetto. false = coda piena o dati troppo lunghi.
  bool send(uint8_t type, const void* data = nullptr, uint8_t len = 0);
  // Da chiamare spesso nel loop: legge, consegna, conferma, ritrasmette.
  void poll();

  const Stats& stats() const { return stats_; }
  uint32_t crcErrors() const { return parser_.crcErrors(); }
  uint32_t lastAckMs() const { return lastAck_; }  // millis dell'ultimo ACK ricevuto (0 = mai)
  uint32_t lastRxMs() const { return lastRx_; }    // millis dell'ultimo pacchetto valido, anche ACK (0 = mai)
  uint8_t inCoda() const { return qCount_; }         // pacchetti non ancora confermati (compreso quello in volo)

 private:
  struct Item { uint8_t type, len; uint8_t data[ULINK_MAX_DATA]; };
  void transmit();
  void writeFrame(uint8_t type, const uint8_t* payload, uint8_t len);
  void onFrame();
  void popHead();

  HardwareSerial* s_ = nullptr;
  Handler h_ = nullptr;
  UartFrameParser parser_;
  Item* q_ = nullptr;
  uint8_t qLen_ = 0;
  uint8_t qHead_ = 0, qCount_ = 0;
  bool inFlight_ = false;
  uint8_t txSeq_ = 0, attempts_ = 0;
  uint32_t sentAt_ = 0, lastAck_ = 0, lastRx_ = 0;
  uint16_t session_ = 0, rxSession_ = 0;
  uint8_t rxSeq_ = 0;
  bool rxValid_ = false;
  Stats stats_ = {};
};
