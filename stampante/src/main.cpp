// Stampante via USB — S2 Mini (ESP32-S2) collegata con la sua USB alla stampante 3D.
// Collegamento USB, temperature, velocità e flusso, console, WiFi, aggiornamento dalla pagina (fase 1);
// microSD, stampa dei file, pausa, parametri della stampante (fase 2); dispositivo di ESP-NOW Home (fase 3, enh.cpp). Descrizione: README.it.md.
//
// LED (GPIO15): acceso fisso = stampante collegata e risponde; lampeggio lento = USB staccata o
// stampante muta; lampeggio veloce = WiFi non collegata.
#include <Arduino.h>
#include <esp_task_wdt.h>
#include "fabbrica.h"
#include "rete.h"
#include "web.h"
#include "stampante.h"
#include "stampa.h"
#include "azioni.h"
#include "scheda.h"
#include "enh.h"
#include "diario.h"
#include "coda.h"

#define LED_PIN 15

// Il watchdog dei task, così com'è configurato nelle librerie della S2, non sorveglia nessuno: un blocco
// lasciava la scheda ferma per sempre (successo due volte durante un aggiornamento). Qui sorveglia loop() e il
// task idle: 15 s senza girare = riavvio.
static void watchdog() {
  esp_task_wdt_config_t c = {.timeout_ms = 15000, .idle_core_mask = 1, .trigger_panic = true};
  esp_task_wdt_reconfigure(&c);
  enableLoopWDT();
}

static void lampo(int ms) {
  digitalWrite(LED_PIN, HIGH);
  delay(ms);
  digitalWrite(LED_PIN, LOW);
  delay(130);
}

void setup() {
  watchdog();
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  // RST 5 volte di fila: impostazioni di fabbrica. Non con una stampa da riprendere: lì RST serve a ripartire
  if (fabbricaPressioni(!stampaDaRiprendere())) {
    for (int k = 0; k < 6; k++) lampo(120);
    webFabbrica();
  } else if (fabbricaAperta) {
    lampo(60);   // pressione contata
  }
  diarioAvvia(webMotivoAvvio());
  reteAvvia();
  schedaAvvia();
  webAvvia();
  stampanteAvvia();
  stampaAvvia();
  codaAvvia();
  enhAvvia();
}

static void led() {
  unsigned long ora = millis();
  bool acceso;
  if (!reteCollegata()) acceso = (ora / 150) % 2;
  else if (!stampante().risponde) acceso = (ora / 700) % 2;
  else acceso = true;
  digitalWrite(LED_PIN, acceso);
}

void loop() {
  fabbricaPoll();
  retePoll();
  if (!webOtaInCorso()) {   // durante un aggiornamento la USB resta zitta
    schedaPoll();
    stampantePoll();
    stampaPoll();
    azioniPoll();
  }
  webPoll();
  enhPoll();
  if (!webOtaInCorso()) diarioPoll();
  led();
  delay(2);
}
