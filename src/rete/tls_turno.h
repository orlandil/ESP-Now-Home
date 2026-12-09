// ESP rete — turno per le connessioni HTTPS (meteo, calendari, Telegram).
// mbedTLS prende la memoria interna (decine di KB per connessione) e quella libera basta per una connessione alla
// volta: con Telegram collegato, i calendari iCloud fallivano con ESP_ERR_HTTP_CONNECT. Quindi una sola connessione
// HTTPS per volta: chi scarica ogni tanto (meteo, calendari) chiede il turno; Telegram, che tiene la sua connessione
// sempre aperta, la chiude appena qualcuno aspetta (tlsQualcunoAspetta) e la riapre dopo (al più ~2 s di ritardo).
#pragma once
#include <Arduino.h>

void tlsTurnoBegin();                  // in setup(), prima dei task che scaricano
bool tlsPrendi(uint32_t attesaMs);     // false = non arrivato in tempo (si prova lo stesso)
void tlsLascia();                      // solo dopo un tlsPrendi() riuscito
bool tlsQualcunoAspetta();             // per chi tiene la connessione aperta (Telegram)
