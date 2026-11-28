// Pacchetti UART radio <-> rete: 0xAA | len | type | payload[len] | CRC16 (big endian).
// CRC16-CCITT (poly 0x1021, init 0xFFFF) calcolato su len, type e payload.
// Usato dalla fase 2 (ESP rete); qui c'è già il formato.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define UART_START       0xAA
#define UART_BAUD        921600
#define UART_MAX_PAYLOAD 255

uint16_t crc16(const uint8_t* data, size_t len, uint16_t crc = 0xFFFF);

// Scrive il pacchetto in `out` (almeno len + 5 byte). Restituisce la lunghezza.
size_t uartFrameBuild(uint8_t* out, uint8_t type, const uint8_t* payload, uint8_t len);

// Riceve un byte alla volta; quando un pacchetto è completo e il CRC torna, feed() restituisce true.
class UartFrameParser {
 public:
  bool feed(uint8_t b);
  uint8_t type() const { return buf_[1]; }
  uint8_t len() const { return buf_[0]; }
  const uint8_t* payload() const { return buf_ + 2; }
  uint32_t crcErrors() const { return crcErrors_; }
 private:
  enum { WAIT_START, LEN, BODY } st_ = WAIT_START;
  uint8_t buf_[2 + UART_MAX_PAYLOAD + 2];  // len, type, payload, crc
  size_t pos_ = 0;
  uint32_t crcErrors_ = 0;
};
