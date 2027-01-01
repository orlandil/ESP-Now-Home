// Pezzi comuni del rapporto di diagnosi (CMD_DIAG): perché si è riavviato, da quanto è acceso, memoria.
// Solo testo: niente librerie, così lo usa anche il firmware ESP8266.
#pragma once
#include <Arduino.h>
#ifndef ESP8266
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_core_dump.h>
#include <esp_app_desc.h>
#endif

#ifndef ESP8266
#include <Preferences.h>
// Riavvio voluto (aggiornamento, impostazioni, comando): il motivo si scrive nella NVS prima di riavvia(), perché
// riavvia() fa un reset completo che la scheda poi non distingue da un'accensione. Letto e cancellato all'avvio.
inline void diagSegnaRiavvio(const char* perche) {
  Preferences p;
  if (p.begin("diag", false)) { p.putString("perche", perche); p.end(); }
}
#endif

#ifndef ESP8266
// Da chiamare per prima cosa in setup(). La prima scritta di registro (ESP_LOG, printf) di tutta l'accensione crea il
// blocco della seriale in RAM interna; se capita in un task di rete con la RAM interna finita (WiFi debole, tanti
// pacchetti da ripetere) il programma si ferma (abort in lock_init_generic: telecamera del 2027-01-01).
// Una scritta subito, con la memoria libera, lo crea una volta per tutte.
inline void diagPreparaLog() {
  printf("\n");
  fflush(stdout);
}
#endif

inline const char* diagMotivoRiavvio() {
#ifdef ESP8266
  static String r;
  r = ESP.getResetReason();
  return r.c_str();
#else
  static char voluto[48] = "";
  static bool letto = false;
  if (!letto) {
    letto = true;
    Preferences p;
    if (p.begin("diag", false)) {
      String s = p.getString("perche", "");
      if (s.length()) { snprintf(voluto, sizeof(voluto), "per %s", s.c_str()); p.remove("perche"); }
      p.end();
    }
  }
  if (voluto[0]) return voluto;
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "acceso (corrente) o riavvio senza motivo segnato";
    case ESP_RST_EXT: return "pulsante RST";
    case ESP_RST_SW: return "riavvio voluto";
    case ESP_RST_PANIC: return "ERRORE del programma";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: return "BLOCCATO (watchdog)";
    case ESP_RST_WDT: return "watchdog (anche riavvio voluto senza motivo segnato)";
    case ESP_RST_DEEPSLEEP: return "risveglio dal sonno";
    case ESP_RST_BROWNOUT: return "CALO DI TENSIONE";
    default: return "sconosciuto";
  }
#endif
}

// "acceso da" con unità leggibili
inline void diagDurata(char* b, size_t n, uint32_t s) {
  if (s < 90) snprintf(b, n, "%u s", (unsigned)s);
  else if (s < 5400) snprintf(b, n, "%u min", (unsigned)((s + 30) / 60));
  else if (s < 172800) snprintf(b, n, "%u h %u min", (unsigned)(s / 3600), (unsigned)((s % 3600) / 60));
  else snprintf(b, n, "%u giorni", (unsigned)(s / 86400));
}

// prime righe uguali per tutti: acceso da, riavvio, memoria. Ritorna i byte scritti.
inline int diagInizio(char* b, size_t n) {
  char d[24];
  diagDurata(d, sizeof(d), millis() / 1000);
#ifdef ESP8266
  return snprintf(b, n, "Acceso da: %s\nRiavvio: %s\nRAM libera: %u KB\n", d, diagMotivoRiavvio(),
                  (unsigned)(ESP.getFreeHeap() / 1024));
#else
  return snprintf(b, n, "Acceso da: %s\nRiavvio: %s\nRAM libera: %u KB (minimo %u)\n", d, diagMotivoRiavvio(),
                  (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                  (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
#endif
}

#ifndef ESP8266
// Ultimo ERRORE del programma salvato dal framework nella partizione "coredump" (c'è nelle tabelle delle partizioni
// usate): task, indirizzo e, su ESP32/ESP32-S3, la sequenza delle chiamate. Si traduce nella riga del sorgente con
// l'ELF dello stesso firmware (addr2line; la sigla è l'inizio dello SHA256 dell'ELF). Resta finché non c'è un altro
// errore. Ritorna i byte scritti (0 = nessun errore salvato).
inline int diagUltimoErrore(char* b, size_t n, bool lungo) {
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
  if (!n || esp_core_dump_image_check() != ESP_OK) return 0;
  static esp_core_dump_summary_t s;
  if (esp_core_dump_get_summary(&s) != ESP_OK) return 0;
  char sha[12] = "";
  esp_app_get_elf_sha256(sha, sizeof(sha));
  bool questo = !strncmp((const char*)s.app_elf_sha256, sha, 8);
  size_t k = snprintf(b, n, "Ultimo errore salvato: %s, 0x%08lx, firmware %.8s%s\n", s.exc_task, (unsigned long)s.exc_pc,
                      (const char*)s.app_elf_sha256, questo ? "" : " (non questo)");
#if defined(__XTENSA__)
  if (lungo && k < n && s.exc_bt_info.depth) {
    k += snprintf(b + k, n - k, "Chiamate:");
    for (uint32_t i = 0; i < s.exc_bt_info.depth && i < 16 && k < n; i++) k += snprintf(b + k, n - k, " 0x%08lx", (unsigned long)s.exc_bt_info.bt[i]);
    if (k < n) k += snprintf(b + k, n - k, "%s\n", s.exc_bt_info.corrupted ? " (incompleta)" : "");
  }
#else
  (void)lungo;
#endif
  return k < n ? (int)k : (int)n - 1;
#else
  (void)b; (void)n; (void)lungo;
  return 0;
#endif
}
#endif
