// HMI — audio del campanello: si sente chi è alla porta e si risponde, tutte e due le cose insieme (come il
// campanello stesso, src/campanello/campanello.cpp).
//
// Hardware (pannello 4848S040 "V1.2" senza relè): amplificatore I2S NS4168 già montato (connettore "Speak" per
// l'altoparlante), sui piedini che nella versione con relè vanno ai relè: BCLK GPIO1, LRCLK GPIO2, dati GPIO40
// (dal forum, da confermare: se tace o gracchia scambiare AUDIO_PIN_BCLK e AUDIO_PIN_LRCLK).
// Microfono (opzionale, da montare): INMP441 sullo stesso bus (SCK = BCLK, WS = LRCLK, L/R a GND = canale sinistro),
// SD su AUDIO_PIN_MIC: -DAUDIO_PIN_MIC=41 in platformio.ini quando c'è. Senza: si ascolta soltanto.
//
// Un solo task, il "motore", scrive l'altoparlante e legge il microfono a blocchi, in passo; l'eco (la voce del
// campanello che esce dall'altoparlante e rientra nel microfono) la toglie la cancellazione d'eco di Espressif
// (esp-sr AEC, memoria in PSRAM) con il blocco suonato ECO_RITARDO_MS prima. Il motore gira solo durante una
// chiamata (audioAvvia / audioFerma): a riposo l'I2S è spento.
// Audio in rete: PCM 16 bit mono 16 kHz nei frame binari del WebSocket dell'ESP rete (rete.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifndef AUDIO_PIN_BCLK
#define AUDIO_PIN_BCLK 1
#endif
#ifndef AUDIO_PIN_LRCLK
#define AUDIO_PIN_LRCLK 2
#endif
#ifndef AUDIO_PIN_DOUT
#define AUDIO_PIN_DOUT 40
#endif
#ifndef AUDIO_PIN_MIC
#define AUDIO_PIN_MIC -1   // INMP441 non montato
#endif

#define AUDIO_FS 16000

void audioBegin();
bool audioHaMic();
void audioAvvia();          // inizio della chiamata: I2S acceso, motore in moto
void audioFerma();          // fine della chiamata
bool audioAttivo();
// dalla rete: voce del campanello (guadagno con limitatore, riserva di 0,1 s, oltre 0,3 s di ritardo si butta)
void audioAltoparlante(const int16_t* pcm, size_t campioni);
// verso la rete: microfono già senza eco; n campioni o 0 se non ce ne sono abbastanza
size_t audioMicLeggi(int16_t* pcm, size_t n);
