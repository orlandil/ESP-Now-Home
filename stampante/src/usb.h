// Collegamento USB con la stampante: la S2 Mini fa da host USB e parla con il convertitore
// USB-seriale della stampante (CH340 sulla Ender 3 V3 SE; vanno anche CP210x e FTDI).
// Un task tiene aperto il collegamento e lo riapre quando si stacca e riattacca il cavo.
// I byte ricevuti finiscono in un buffer che loop() legge con usbRicevi().
#pragma once
#include <Arduino.h>

#define USB_BAUD 115200

void usbAvvia();
bool usbCollegata();
// Manda dei byte alla stampante (aspetta al massimo 200 ms). false = non collegata o errore.
bool usbInvia(const char *dati, size_t n);
// Copia in buf i byte arrivati (al massimo max), senza aspettare. Restituisce quanti.
size_t usbRicevi(uint8_t *buf, size_t max);
// Identità del convertitore collegato (0 se nessuno) e byte persi perché il buffer era pieno.
uint16_t usbVid();
uint16_t usbPid();
uint32_t usbPersi();
