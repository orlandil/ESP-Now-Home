// HMI — foto delle telecamere: un task scarica /foto.jpg ogni 2 s mentre la finestra è aperta e la decodifica
// (esp_jpeg, direttamente in RGB565, ridotta se è più larga dello schermo) in uno dei due buffer in PSRAM;
// l'interfaccia mostra l'ultima pronta. LVGL non si tocca dal task.
#pragma once
#include <lvgl.h>
#include <string>

void fotoBegin();
void fotoApri(const std::string& url);  // "" = chiude
// nuova immagine pronta da mostrare (nullptr se non ce n'è una nuova dall'ultima chiamata)
const lv_image_dsc_t* fotoNuova();
const char* fotoErrore();               // "" se l'ultima è arrivata
