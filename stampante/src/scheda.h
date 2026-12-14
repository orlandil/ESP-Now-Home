// microSD sulla S2 Mini (modulo SPI 3,3 V: CLK 7, MISO 9, MOSI 11, CS 12).
// File G-code nella radice della scheda; copie dei parametri della stampante in /parametri.
// Montata all'avvio e riprovata ogni 30 s se manca (si può inserire a caldo). Se una lettura o una
// scrittura fallisce la scheda viene smontata e riprovata più tardi.
//
// Il FAT di ESP-IDF è protetto da un mutex: leggono loop() (stampa, elenco, copie) e il task di
// AsyncTCP (caricamento e scaricamento dei file) senza pestarsi.
#pragma once
#include <Arduino.h>
#include <FS.h>

#define SD_PIN_CLK  7
#define SD_PIN_MISO 9
#define SD_PIN_MOSI 11
#define SD_PIN_CS   12

struct InfoScheda {
  bool ok = false;
  uint32_t mb = 0;          // capacità
  uint32_t liberiMb = 0;    // spazio libero (ricalcolato dopo ogni modifica)
  String tipo;              // "SDHC", "SDSC", ...
  String errore;            // perché non è pronta
};

struct VoceFile {
  String nome;
  uint32_t byte;
  time_t data;              // 0 = sconosciuta
};

void schedaAvvia();
void schedaPoll();
const InfoScheda &scheda();
fs::FS &schedaFs();

// Elenco dei file G-code (.gcode .gco .g), dal più recente; al massimo max
int schedaElenco(VoceFile *out, int max);
// Contatore che cresce a ogni modifica dei file: la pagina rilegge l'elenco quando cambia
uint32_t schedaVersione();
void schedaCambiata();          // da chiamare dopo aver scritto o cancellato un file

// Nome di file accettabile (solo il nome, senza cartelle, con estensione G-code); "" = no
String schedaNomeValido(const String &nome);
// Una lettura o scrittura è fallita: smonta, si riproverà
void schedaGuasta(const char *perche);
