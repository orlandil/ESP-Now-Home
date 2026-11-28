// Riavvio affidabile per le schede ESP32-S3 con PSRAM octal (N16R8: ESP rete, telecamera S3).
//
// Dopo esp_restart() a volte non ripartono (si bloccano scrivendo caratteri a caso sulla seriale, serve togliere
// corrente). Il deep sleep breve non va bene: con CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP il bootloader al
// risveglio riavvia il firmware di prima e ignora quello appena scritto da un OTA.
// Si fa come esptool --after watchdog-reset (che con queste schede funziona sempre): il watchdog RTC con timeout
// brevissimo e azione di reset completo; il bootloader rifà tutto e legge la partizione scelta dall'OTA.
// Il motivo del riavvio risulta ESP_RST_WDT (non contato come crash dalle automazioni).
#pragma once
#include <Arduino.h>

#if CONFIG_IDF_TARGET_ESP32S3
#include "soc/rtc_cntl_reg.h"

inline void riavvia() {
  Serial.flush();
  delay(50);
  REG_WRITE(RTC_CNTL_WDTWPROTECT_REG, 0x50D83AA1);                             // sblocca
  REG_WRITE(RTC_CNTL_WDTCONFIG1_REG, 2000);                                    // ~13 ms
  REG_WRITE(RTC_CNTL_WDTCONFIG0_REG, (1u << 31) | (5u << 28) | (1u << 8) | 2);  // attivo, reset completo
  REG_WRITE(RTC_CNTL_WDTWPROTECT_REG, 0);                                      // blocca
  while (true) {}
}
#else
inline void riavvia() {
  Serial.flush();
  delay(50);
  ESP.restart();
}
#endif
