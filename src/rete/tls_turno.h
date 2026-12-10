// ESP rete — turno per le connessioni HTTPS (meteo, calendari, Telegram).
// mbedTLS prende la memoria interna (decine di KB per connessione) e quella libera basta per una connessione alla
// volta: con Telegram collegato, i calendari iCloud fallivano con ESP_ERR_HTTP_CONNECT. Quindi una sola connessione
// HTTPS per volta: chi scarica ogni tanto (meteo, calendari) chiede il turno; Telegram, che tiene la sua connessione
// sempre aperta, la chiude appena qualcuno aspetta (tlsQualcunoAspetta) e la riapre dopo (al più ~2 s di ritardo).
// Da 2026-12-10 mbedTLS prende la memoria dalla PSRAM (tlsTurnoBegin): le librerie Arduino hanno
// CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC e con ~40 KB interni liberi (frammentati) nessuna connessione HTTPS riusciva più
// (meteo, calendari e Telegram fermi per ore). Il turno resta: costa poco e tiene basso il picco.
#pragma once
#include <Arduino.h>
#include <esp_http_client.h>

void tlsTurnoBegin();                  // in setup(), prima dei task che scaricano
bool tlsPrendi(uint32_t attesaMs);     // false = non arrivato in tempo (si prova lo stesso)
void tlsLascia();                      // solo dopo un tlsPrendi() riuscito
bool tlsQualcunoAspetta();             // per chi tiene la connessione aperta (Telegram)
// perché una richiesta non è riuscita, in italiano (nome non trovato, connessione rifiutata, TLS...); da chiamare
// prima di esp_http_client_cleanup()
const char* tlsErrore(esp_http_client_handle_t h, esp_err_t err, char* buf, size_t max);
