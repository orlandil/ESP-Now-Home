// Azioni fuori dalla stampa: preriscaldamento e calibrazione completa del piatto.
//
// Preriscaldamento: M104 (ugello) e M140 (piatto) senza aspettare; 0 = spento. Non durante una stampa né una
// calibrazione (lì le temperature le decide chi le sta usando).
//
// Calibrazione del piatto (livellamento automatico completo, come dal menu della stampante): piatto alla temperatura
// scelta e ugello a 150 °C (abbastanza caldo da staccare un residuo di filo, non tanto da colare), azzeramento (G28),
// misura del piano (G29), mesh salvata (M500) e accesa (M420 S1), poi tutto spento e parametri riletti (la pagina
// mostra la mesh nuova). I passi partono uno alla volta, ognuno solo quando il precedente ha avuto il suo "ok".
// Annulla: toglie i passi non partiti, esce da un'attesa di riscaldamento (M108) e spegne; un G28 o un G29 già
// partiti la stampante li finisce (solo M112 li interrompe).
#pragma once
#include <Arduino.h>

struct StatoAzione {
  bool attiva = false;     // calibrazione in corso
  String fase;             // "" = mai fatta, "calibra", "finita", "annullata", "errore"
  uint8_t passo = 0;       // passo in corso (0..passi-1)
  uint8_t passi = 0;
  String testo;            // cosa sta facendo, in italiano ("Misuro il piano")
  String errore;
  int piatto = 0;          // temperatura del piatto scelta
  uint32_t inizio = 0;     // millis() dell'inizio
  uint32_t durata = 0;     // secondi (a calibrazione finita)
};

void azioniPoll();
const StatoAzione &azione();
bool azioneInCorso();
// "" = fatto, altrimenti il motivo
String azionePreriscalda(int ugello, int piatto);
String azioneCalibra(int piatto);
String azioneAnnulla();
