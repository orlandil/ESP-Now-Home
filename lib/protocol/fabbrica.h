// Ripristino delle impostazioni di fabbrica con RST (telecamere, citofono, stampante): FABBRICA_VOLTE pressioni di
// fila, ognuna entro FABBRICA_MS dall'avvio della scheda. Vale anche togliendo e ridando corrente.
//
// Il conteggio sta nella NVS ("fabbrica"/"n"): RST cancella anche la memoria RTC. Contano solo gli avvii da
// accensione/RST: un calo di tensione, un crash o un watchdog azzerano il conteggio. 5 e non 3 come sui moduli ESP-01S,
// dove un'alimentazione debole ha già cancellato un abbinamento da sola.
// Che cosa cancellare lo decide ogni firmware; la password della rete di configurazione resta (è sull'etichetta).
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>

#define FABBRICA_VOLTE 5
#define FABBRICA_MS    5000

inline bool fabbricaAperta = false;   // c'è un conteggio da azzerare quando la scheda resta accesa

// Una volta sola, all'inizio di setup(): true = ripristinare adesso. conta = false: queste accensioni non valgono
inline bool fabbricaPressioni(bool conta = true) {
  esp_reset_reason_t m = esp_reset_reason();
  Preferences p;
  if (!p.begin("fabbrica", false)) return false;
  uint8_t n = p.getUChar("n", 0);
  bool fatto = false;
  if (!conta || (m != ESP_RST_POWERON && m != ESP_RST_EXT)) {
    if (n) p.remove("n");
  } else if (n + 1 >= FABBRICA_VOLTE) {
    p.remove("n");
    fatto = true;
  } else {
    p.putUChar("n", n + 1);
    fabbricaAperta = true;
  }
  p.end();
  return fatto;
}

// Da loop(): la scheda è rimasta accesa, si ricomincia a contare da zero
inline void fabbricaPoll() {
  if (!fabbricaAperta || millis() < FABBRICA_MS) return;
  fabbricaAperta = false;
  Preferences p;
  if (p.begin("fabbrica", false)) {
    p.remove("n");
    p.end();
  }
}
