// HMI — hardware del pannello Guition ESP32-S3-4848S040: schermo 480x480 ST7701S (bus RGB a 16 bit, comandi
// d'avvio su SPI a 9 bit), tocco GT911 (I2C 19/45), retroilluminazione GPIO38 (PWM). Più LVGL e i caratteri.
//
// Pin come nel file hardware di ESPHome usato fino a oggi (guition-esp32-s3-4848s040.yaml).
#pragma once
#include <lvgl.h>

#define SCHERMO_L 480
#define SCHERMO_A 480
#ifndef SCHERMO_180
#define SCHERMO_180 1   // orientamento di serie: 180° (pannello montato capovolto); si cambia dalle impostazioni
#endif

void schermoBegin();        // schermo, tocco, LVGL (la retroilluminazione resta spenta fino al primo disegno)
void schermoPoll();         // dal loop(): lv_timer_handler()
void schermoLuce(int pct);  // 0-100 %, con una breve dissolvenza
uint32_t schermoInattivo(); // ms dall'ultimo tocco
void schermoSpegni();       // retroilluminazione spenta subito (scrittura dell'OTA)
uint8_t schermoTocco();      // indirizzo del GT911 (0 = tocco non trovato)
void schermoRiallinea();    // rimette in passo lo schermo dopo una scrittura in flash
void schermoSveglia();      // conta come un tocco (citofono, avvisi)
void schermoRuota(int gradi);  // 0, 90, 180, 270 in senso orario: immagine e tocco insieme, ridisegna tutto

// caratteri: testo (Nunito SemiBold) e icone (Material Design Icons), una grandezza in pixel per volta
const lv_font_t* testo(int px);
const lv_font_t* icone(int px);
