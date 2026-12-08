// HMI — foto delle telecamere: un task segue la diretta MJPEG (:81/stream) mentre la finestra è aperta, o se è
// occupata scarica /foto.jpg una dopo l'altra (riprova la diretta ogni 15 s), e decodifica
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
