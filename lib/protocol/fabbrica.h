// Ripristino con RST, uguale su tutti i dispositivi: FABBRICA_VOLTE pressioni di fila, ognuna entro FABBRICA_MS
// dall'avvio della scheda. Vale anche togliendo e ridando corrente. Che cosa si azzera dipende dal dispositivo:
// telecamere, citofono, stampante e pannello C++ = impostazioni di fabbrica; nodi = abbinamento; ESP rete = solo il PIN.
// (L'ESP-01S, ESP8266, fa lo stesso conteggio per conto suo in src/esp01s/main.cpp.)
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
inline uint8_t fabbricaContate = 0;   // pressioni contate finora (per far lampeggiare un LED: 1..FABBRICA_VOLTE)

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
    fabbricaContate = FABBRICA_VOLTE;
    fatto = true;
  } else {
    p.putUChar("n", n + 1);
    fabbricaContate = n + 1;
    fabbricaAperta = true;
  }
  p.end();
  return fatto;
}

// Conferma con un LED semplice (acceso/spento) appena contato: tanti lampi brevi quante le pressioni fino a lì, alla
// quinta 3 lampi lunghi. Così si sa quando premere di nuovo ("premi, aspetta il lampo, premi"). pin < 0 = nessun LED.
inline void fabbricaLampi(int pin, bool attivoBasso, bool fatto) {
  if (pin < 0 || (!fatto && !fabbricaAperta)) return;
  pinMode(pin, OUTPUT);
  int volte = fatto ? 3 : fabbricaContate, acceso = fatto ? 400 : 90, spento = fatto ? 250 : 160;
  for (int i = 0; i < volte; i++) {
    digitalWrite(pin, attivoBasso ? LOW : HIGH);
    delay(acceso);
    digitalWrite(pin, attivoBasso ? HIGH : LOW);
    delay(spento);
  }
}

// Si ricomincia a contare da zero
inline void fabbricaAzzera() {
  fabbricaAperta = false;
  Preferences p;
  if (p.begin("fabbrica", false)) {
    p.remove("n");
    p.end();
  }
}

// Da loop(): la scheda è rimasta accesa abbastanza, il conteggio riparte
inline void fabbricaPoll() {
  if (fabbricaAperta && millis() >= FABBRICA_MS) fabbricaAzzera();
}
