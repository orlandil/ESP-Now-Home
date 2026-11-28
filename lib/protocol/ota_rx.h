// Ricezione di un aggiornamento del firmware a pezzi (OTA), comune a radio, relè e sensori.
// I pacchetti (formato in protocol.h, OtaOp) arrivano dall'ESP rete: ai nodi via ESP-NOW (MSG_OTA,
// cifrati con la chiave del nodo), alla radio via UART (U_RADIO_OTA). Ogni pacchetto si conferma con
// il risultato di otaRxHandle(); l'ESP rete manda il pezzo successivo solo dopo la conferma.
//
// Il nuovo firmware si scrive nell'altra partizione (Update): finché il controllo MD5 finale e la verifica
// dell'immagine non riescono, il firmware attuale resta quello di avvio. Ripetere BEGIN, un pezzo già
// scritto o END è innocuo (l'ESP rete ritrasmette quando una conferma si perde).
#pragma once
#include <stdint.h>
#include <stddef.h>

enum OtaRxState : uint8_t { OTA_RX_IDLE, OTA_RX_RUNNING, OTA_RX_DONE };

// Elabora un pacchetto OTA. Restituisce un AckResult (ACK_OK, ACK_ERR_OTA, ACK_ERR_ARG).
uint8_t otaRxHandle(const uint8_t* pkt, size_t len);

// Da chiamare spesso: annulla un aggiornamento fermo da OTA_IDLE_MS e, dopo un aggiornamento riuscito,
// riavvia la scheda appena l'ESP rete smette di scrivere (1 s di silenzio: le conferme ripetute arrivano).
void otaRxPoll();

OtaRxState otaRxState();
inline bool otaRxBusy() { return otaRxState() != OTA_RX_IDLE; }
