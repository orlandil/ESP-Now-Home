// HMI — interfaccia (LVGL 9). Schermate:
//   home        ora, meteo, eventi di oggi e domani, dispositivi per stanza (tocco = accendi/spegni,
//               tocco lungo su termostato e motore = dettaglio con soglia / posizione)
//   riposo      dopo imp.riposoS secondi senza tocchi: ora grande, temperature, meteo, prossimi eventi
//   calendario  il mese con i pallini colorati, eventi del giorno scelto
//   foto        telecamera (tocco sulla sua scheda) o citofono che suona
//   impostazioni WiFi, ESP rete (indirizzo e PIN), schermo, temperature del riposo, informazioni
#pragma once

void uiBegin();
void uiPoll();
void uiBtDaRete(bool on);   // "Abbina il telefono" dalla pagina (il pannello riparte)

// aggiornamento del firmware via WiFi (scritto dal server HTTP in main.cpp): -1 nessuno, 0-100 in corso,
// -2 fallito (la UI torna alla home). In corso: schermata scura con la percentuale, ridisegnata solo a ogni 5 %
// (mentre si scrive la flash lo schermo RGB perde colpi: meno si disegna, meno si vede)
extern volatile int otaPct;
#define OTA_INSTALLO 101   // ricevuto: si scrive la flash (schermo spento)
