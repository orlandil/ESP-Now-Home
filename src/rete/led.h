// LED RGB dell'ESP rete (GPIO48): mostra lo stato del sistema, visibile da fuori della scatola.
//   viola, lampeggio veloce    aggiornamento del firmware in corso
//   blu, lampeggio lento       nessun WiFi: rete di configurazione "ESP-NOW-Home" accesa
//   rosso, lampeggio           la radio non risponde (cavo UART, alimentazione della radio)
//   giallo, lampeggio lento    automazioni disattivate dopo 3 riavvii per errore
//   azzurro, lampeggio         finestra di abbinamento aperta ("Aggiungi dispositivo")
//   verde, lampo ogni 5 s      tutto a posto
// Luminosità bassa: si vede attraverso una guida di luce senza dare fastidio di notte.
#pragma once

void ledBegin();
void ledPoll();
