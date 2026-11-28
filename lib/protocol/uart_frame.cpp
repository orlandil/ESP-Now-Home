#include "uart_frame.h"
#include <string.h>

uint16_t crc16(const uint8_t* data, size_t len, uint16_t crc) {
  while (len--) {
    crc ^= (uint16_t)(*data++) << 8;
    for (int i = 0; i < 8; i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
  }
  return crc;
}

size_t uartFrameBuild(uint8_t* out, uint8_t type, const uint8_t* payload, uint8_t len) {
  out[0] = UART_START;
  out[1] = len;
  out[2] = type;
  if (len) memcpy(out + 3, payload, len);
  uint16_t c = crc16(out + 1, len + 2);
  out[3 + len] = c >> 8;
  out[4 + len] = c & 0xFF;
  return len + 5;
}

bool UartFrameParser::feed(uint8_t b) {
  switch (st_) {
    case WAIT_START:
      if (b == UART_START) st_ = LEN;
      return false;
    case LEN:
      buf_[0] = b;
      pos_ = 1;
      st_ = BODY;
      return false;
    case BODY: {
      buf_[pos_++] = b;
      size_t total = 2 + buf_[0] + 2;  // len, type, payload, crc
      if (pos_ < total) return false;
      st_ = WAIT_START;
      uint16_t got = ((uint16_t)buf_[total - 2] << 8) | buf_[total - 1];
      if (crc16(buf_, total - 2) == got) return true;
      crcErrors_++;
      return false;
    }
  }
  return false;
}
