#include "uart_link.h"
#include <esp_random.h>
#include <esp_heap_caps.h>
#include <string.h>

void UartLink::begin(HardwareSerial& s, int rxPin, int txPin, Handler h, uint8_t queueLen) {
  q_ = (Item*)heap_caps_calloc(queueLen, sizeof(Item), MALLOC_CAP_SPIRAM);
  if (!q_) {   // senza PSRAM: in RAM interna, non più di quella di serie
    if (queueLen > ULINK_QUEUE_LEN) queueLen = ULINK_QUEUE_LEN;
    q_ = (Item*)calloc(queueLen, sizeof(Item));
  }
  qLen_ = q_ ? queueLen : 0;
  s_ = &s;
  h_ = h;
  session_ = (uint16_t)esp_random();
  s.setRxBufferSize(2048);  // prima di begin()
  s.begin(UART_BAUD, SERIAL_8N1, rxPin, txPin);
}

bool UartLink::send(uint8_t type, const void* data, uint8_t len) {
  if (len > ULINK_MAX_DATA || type == ULINK_ACK_TYPE) return false;
  if (qCount_ >= qLen_) { stats_.overflow++; return false; }
  Item& it = q_[(qHead_ + qCount_) % qLen_];
  it.type = type;
  it.len = len;
  if (len) memcpy(it.data, data, len);
  qCount_++;
  return true;
}

void UartLink::writeFrame(uint8_t type, const uint8_t* payload, uint8_t len) {
  uint8_t buf[UART_MAX_PAYLOAD + 5];
  s_->write(buf, uartFrameBuild(buf, type, payload, len));
}

void UartLink::transmit() {
  const Item& it = q_[qHead_];
  uint8_t pl[UART_MAX_PAYLOAD];
  pl[0] = session_ & 0xFF;
  pl[1] = session_ >> 8;
  pl[2] = txSeq_;
  memcpy(pl + ULINK_HDR, it.data, it.len);
  writeFrame(it.type, pl, it.len + ULINK_HDR);
  sentAt_ = millis();
  attempts_++;
}

void UartLink::popHead() {
  inFlight_ = false;
  qHead_ = (qHead_ + 1) % qLen_;
  qCount_--;
}

// Pacchetto UART completo e con CRC giusto. Un ACK libera il pacchetto in volo (se porta il suo seq); un dato
// si conferma sempre, ma si consegna solo se è nuovo: stessa sessione e stesso seq = ritrasmissione già ricevuta.
void UartLink::onFrame() {
  uint8_t type = parser_.type(), len = parser_.len();
  const uint8_t* p = parser_.payload();
  lastRx_ = millis();
  if (!lastRx_) lastRx_ = 1;

  if (type == ULINK_ACK_TYPE) {
    if (inFlight_ && len == 1 && p[0] == txSeq_) {
      popHead();
      lastAck_ = millis();
      if (!lastAck_) lastAck_ = 1;
    }
    return;
  }

  if (len < ULINK_HDR) return;
  uint16_t sess = p[0] | (p[1] << 8);
  uint8_t seq = p[2];
  writeFrame(ULINK_ACK_TYPE, &seq, 1);
  if (rxValid_ && sess == rxSession_ && seq == rxSeq_) { stats_.dups++; return; }
  rxValid_ = true;
  rxSession_ = sess;
  rxSeq_ = seq;
  stats_.received++;
  if (h_) h_(type, p + ULINK_HDR, len - ULINK_HDR);
}

void UartLink::poll() {
  if (!s_) return;
  while (s_->available()) {
    if (parser_.feed((uint8_t)s_->read())) onFrame();
  }
  if (inFlight_ && millis() - sentAt_ >= ULINK_ACK_TIMEOUT_MS) {
    if (attempts_ <= ULINK_MAX_RETRIES) {
      stats_.retries++;
      transmit();
    } else {
      stats_.dropped++;
      popHead();
    }
  }
  if (!inFlight_ && qCount_) {
    if (++txSeq_ == 0) txSeq_ = 1;
    attempts_ = 0;
    inFlight_ = true;
    stats_.sent++;
    transmit();
  }
}
