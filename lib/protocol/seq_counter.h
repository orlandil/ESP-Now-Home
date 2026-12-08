// Contatore di sequenza che non si ripete mai, neanche dopo un riavvio o un blackout.
// In NVS si salva solo il limite del blocco riservato: al riavvio si riparte da lì
// (si saltano al massimo SEQ_BLOCK valori), e la flash si scrive una volta ogni SEQ_BLOCK messaggi.
// Nodi a batteria: passando una SeqRtc in memoria RTC, dopo il deep sleep il contatore riparte
// da lì senza toccare la flash; la NVS serve solo dopo un'accensione o un reset.
#pragma once
#include <Preferences.h>
#include "protocol.h"

#define SEQ_RTC_MAGIC 0x53455131  // "SEQ1"

struct SeqRtc { uint32_t magic, cur, reserved; };

class SeqCounter {
 public:
  void begin(const char* ns, SeqRtc* rtc = nullptr) {
    ns_ = ns;
    rtc_ = rtc;
    if (rtc && rtc->magic == SEQ_RTC_MAGIC && rtc->cur < rtc->reserved) {
      cur_ = rtc->cur;
      reserved_ = rtc->reserved;
      return;
    }
    open();
    cur_ = prefs_.getUInt("seqres", 0);
    reserve();
  }
  uint32_t next() {
    if (++cur_ >= reserved_) reserve();
    if (rtc_) rtc_->cur = cur_;
    return cur_;
  }
  uint32_t reserved() const { return reserved_; }   // nessun valore usato finora arriva a questo
 private:
  void open() {
    if (!open_) open_ = prefs_.begin(ns_, false);
  }
  void reserve() {
    open();
    reserved_ = cur_ + SEQ_BLOCK;
    prefs_.putUInt("seqres", reserved_);
    if (rtc_) *rtc_ = {SEQ_RTC_MAGIC, cur_, reserved_};
  }
  Preferences prefs_;
  const char* ns_ = nullptr;
  SeqRtc* rtc_ = nullptr;
  bool open_ = false;
  uint32_t cur_ = 0;
  uint32_t reserved_ = 0;
};
