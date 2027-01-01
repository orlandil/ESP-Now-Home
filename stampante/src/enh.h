// Collegamento con ESP-NOW Home: la stampante è un dispositivo WiFi (NODE_PRINTER), come le telecamere.
// Si collega al WebSocket dell'ESP rete (ws://esp-now-home.local/ws), si presenta con dev_hello e, una volta
// abbinata da "Aggiungi dispositivo", manda il suo stato (dev_state "stampa") e riceve velocità e pausa.
#pragma once
#include <Arduino.h>

void enhAvvia();
void enhPoll();            // da loop(): prepara lo stato da mandare ed esegue i comandi arrivati
bool enhCollegata();       // WebSocket aperto con l'ESP rete
void enhAnnunciaRiavvio(const char *perche);   // prima di un riavvio voluto: motivo nella NVS e all'ESP rete
uint16_t enhId();          // id nel registro dell'ESP rete (0 = non abbinata)
