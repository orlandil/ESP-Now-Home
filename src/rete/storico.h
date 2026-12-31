// ESP rete — storico su microSD: misure dei sensori ed eventi (avvisi, online/offline, movimento, contatti).
//
// Modulo microSD SPI a 3,3 V (piedini 3V3 CS MOSI CLK MISO GND), FAT32:
//   3V3 -> 3V3 · GND -> GND · CS -> GPIO10 · MOSI -> GPIO11 · CLK -> GPIO12 · MISO -> GPIO13
// (NON l'OpenLog: scrive soltanto quello che riceve sulla seriale e non può rileggere i file.)
// La scheda si può togliere e rimettere: l'ESP rete riprova a montarla ogni 30 s.
//
// File (CSV con ";" e la virgola decimale, si aprono con Excel/LibreOffice):
//   /storico/eventi/AAAA-MM.csv            data ora;tipo;id;nome;testo
//   /storico/dati/<MAC>/AAAA-MM-GG.csv     ogni 5 minuti: ora;temp;hum;...;batt     (una cartella per dispositivo,
//   /storico/dati/<MAC>/ore-AAAA-MM.csv    ogni ora: data;ora;temp_min;temp_med;temp_max;...   per MAC: un id
//   /storico/dati/<MAC>/nome.txt           nome del dispositivo                              riusato non mescola)
//   /storico/script/automazioni-AAAA-MM-GG_HH-MM-SS.c   copia di ogni versione salvata delle automazioni della pagina
//   /storico/config/registro.bin           copia del registro dei dispositivi (con le chiavi!), del MAC della radio
//                                          e dei suoi numeri di sequenza; registro-prec.bin = la copia di prima
//                                          (l'originale resta in LittleFS: senza scheda le automazioni girano lo stesso)
// La riga d'intestazione si ripete quando cambiano le colonne (e a ogni riavvio): chi legge la prende dove la trova.
// Con meno del 10 % libero si cancellano i file da 5 minuti più vecchi (le medie orarie e gli eventi restano).
//
// Le scritture le fa un task a parte (la SD può fermarsi decine di ms: il loop deve rispondere alla radio).
// La pagina legge i file con GET /storico/file?p=<percorso sotto /storico> (X-Token o X-Pin).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define SD_CS_PIN   10
#define SD_MOSI_PIN 11
#define SD_CLK_PIN  12
#define SD_MISO_PIN 13

enum EvTipo : uint8_t {
  EV_AVVIO,       // l'ESP rete si è accesa (testo = motivo)
  EV_AVVISO,      // avviso() delle automazioni
  EV_ERRORE,      // automazioni ferme, dispositivo che non risponde
  EV_BATTERIA,    // batteria scarica
  EV_ONLINE,      // tornato raggiungibile
  EV_OFFLINE,
  EV_MOVIMENTO,   // PIR o telecamera
  EV_APERTO,      // contatto
  EV_CHIUSO,
  EV_STAMPA,      // stampante 3D: iniziata, finita, fermata (testo)
};

void storicoBegin();
void storicoPoll();
// i = indice nel registro (-1 = nessun dispositivo)
void storicoEvento(EvTipo tipo, int i, const char* testo = "");
// Prima di un riavvio voluto: il motivo va nell'evento "avvio" (il riavvio con il watchdog RTC, vedi riavvio.h,
// il chip lo segnala come un'accensione). Salvato in NVS e cancellato all'avvio.
void storicoMotivoRiavvio(const char* motivo);
// Dopo "Salva e attiva": copia lo script sulla microSD (appena la scheda c'è e l'ora è valida; solo se è cambiato)
void storicoCopiaScript();
// A ogni modifica del registro (saveNodes): copia del registro sulla microSD (solo se è cambiato)
void storicoCopiaRegistro();
// Dalla pagina: rimette nel registro la copia della microSD (poi l'ESP rete va riavviato). false + err se non si può
bool storicoRipristinaRegistro(String& err);
// Dalla pagina, come nei browser: cancella gli eventi dell'ultima ora / di oggi / dell'ultima settimana / tutti
// (periodo = "ora" | "oggi" | "settimana" | "tutto"). La fa il task della scheda; l'esito arriva con l'evento "sd"
// (cancella {attiva, righe, fatte}). false + err se non si può. Le misure non si toccano.
bool storicoCancellaEventi(const char* periodo, String& err);
void storicoJson(JsonObject o);       // stato della microSD per la pagina
// La microSD c'era (montata almeno una volta, NVS "storico"/"usata") e da almeno 1 minuto non funziona: avviso grave
// (LED, pagina, Telegram). storicoDimentica() = "non la uso più": spegne l'avviso finché una scheda torna a funzionare.
bool storicoGuasta();
void storicoDimentica();
bool storicoSdPronta();
void storicoPrint();                  // per la console
