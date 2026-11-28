// Riavvio affidabile per tutte le schede del progetto.
// Nato per le ESP32-S3 con PSRAM octal (N16R8: ESP rete, telecamera S3); dal 2026-11-28 anche radio (ESP32) e nodi
// (ESP32-C3), per prevenzione: lì esp_restart() non ha mai dato problemi.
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
// ESP32 e ESP32-C3: stesso principio con la HAL del watchdog RTC (reset completo, anche della memoria RTC: dopo
// un aggiornamento o un disabbinamento si riparte "a freddo"). Se il watchdog non scatta, riavvio normale.
#include "hal/wdt_hal.h"

inline void riavvia() {
  Serial.flush();
  delay(50);
  wdt_hal_context_t w = RWDT_HAL_CONTEXT_DEFAULT();
  wdt_hal_write_protect_disable(&w);
  wdt_hal_config_stage(&w, WDT_STAGE0, 2000, WDT_STAGE_ACTION_RESET_RTC);   // ~13 ms di clock lento
  wdt_hal_enable(&w);
  wdt_hal_write_protect_enable(&w);
  uint32_t t0 = millis();
  while (millis() - t0 < 500) {}
  ESP.restart();   // rete di sicurezza
}
#endif
