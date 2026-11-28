// ESP-NOW Home — LE TUE AUTOMAZIONI.
//
// Funzioni disponibili e regole d'uso: auto_api.h (letture, comandi, ora, alba/tramonto, eventi).
// automazioni() gira 10 volte al secondo: niente delay, i comandi partono solo se servono.
// Dopo una modifica: pio run -e rete -t ota   (circa 30 s, senza cavo)
//
// I nomi sono quelli della pagina web. Gli esempi qui sotto sono commentati: toglici le // per provarli.
#include "auto_api.h"

void automazioni() {
  // ---- Esempio: luce accesa 15 minuti prima del tramonto, spenta alle 23:30 ----
  // if (appena(dopo_tramonto(-15))) accendi("Prova");
  // if (appena(alle(23, 30)))       spegni("Prova");
  if (quando(aperto("porta"))) accendi("Prova");
  if (quando(chiuso("porta"))) spegni("Prova");
  // ---- Esempio: porta aperta quando è buio -> relè acceso per 2 minuti ----
  // if (appena(aperto("porta")) && buio()) accendi_per("Prova", 120);

  // ---- Esempio: avviso se la porta resta aperta più di 10 minuti ----
  // if (appena(aperto("porta") && da_quanto("porta") > 600)) avviso("La porta è aperta da più di 10 minuti");

  // ---- Esempio: differenza tra due sensori con isteresi ----
  // float diff = temperatura("Sala") - temperatura("Esterno");
  // if (diff > 3.0) accendi("Ventola");
  // if (diff < 1.5) spegni("Ventola");     // NAN (sensore mancante): nessuna delle due è vera, non cambia niente
}
