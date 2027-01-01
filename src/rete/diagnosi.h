// ESP rete — diagnosi dei dispositivi (Impostazioni → Diagnosi della pagina).
// Per ogni dispositivo: quello che sa l'ESP rete (vale anche se è offline: ultimo contatto, segnale, strada radio,
// messaggi persi, batteria, misure viste e mancanti) e il rapporto del dispositivo stesso (CMD_DIAG: acceso da,
// perché si è riavviato, memoria, sensori e tentativi). L'ultimo rapporto resta in memoria con l'ora: quando un
// dispositivo torna online dopo un'assenza l'ESP rete lo chiede da solo, così resta il motivo anche se poi ricade.
#pragma once
#include <ArduinoJson.h>

void diagChiedi(int i, bool cercaSensori = false);    // manda CMD_DIAG (Home Assistant e Tuya: niente)
void diagRicevuto(int i, const char* testo, size_t n); // rapporto arrivato (STATE con DIAG_MAGIC o dev_diag)
void diagEsito(int i, bool risposto, uint8_t ack);    // ACK del CMD_DIAG: ACK_ERR_CMD = firmware che non lo conosce
void diagTornato(int i);                              // tornato online dopo un'assenza: rapporto chiesto tra poco
void diagPoll();
void diagJson(int i, JsonObject o);                   // {id, rete:[righe], disp, quando, stato}
bool diagTag(uint16_t tag);                           // tag di un CMD_DIAG in corso
