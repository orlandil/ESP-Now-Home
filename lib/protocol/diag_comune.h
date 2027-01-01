// Pezzi comuni del rapporto di diagnosi (CMD_DIAG): perché si è riavviato, da quanto è acceso, memoria.
// Solo testo: niente librerie, così lo usa anche il firmware ESP8266.
#pragma once
#include <Arduino.h>
#ifndef ESP8266
#include <esp_system.h>
#include <esp_heap_caps.h>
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
