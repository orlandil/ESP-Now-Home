// LED RGB dell'ESP rete (GPIO48): mostra lo stato del sistema, visibile da fuori della scatola.
//   viola, lampeggio veloce    aggiornamento del firmware in corso
//   rosso, lampeggio veloce    manca la corrente e la batteria dell'UPS è quasi scarica
//   rosso, lampi brevi         temperatura pericolosa nella scatola (da 85 °C)
//   arancione, respiro lento   manca la corrente (va a batteria)
//   blu, lampeggio lento       nessun WiFi: rete di configurazione "ESP-NOW-Home" accesa
//   rosso, lampeggio           la radio non risponde (cavo UART, alimentazione della radio)
//   bianco, lampeggio          la microSD che c'era non funziona più (lo storico non si salva)
//   giallo, lampeggio lento    automazioni disattivate dopo 3 riavvii per errore
//   rosa, respiro              temperatura alta nella scatola (da 70 °C)
//   azzurro, lampeggio         finestra di abbinamento aperta ("Aggiungi dispositivo")
//   verde, respiro ogni 10 s   tutto a posto
// All'avvio, solo dopo RST (PIN dimenticato): lampi bianchi = pressioni contate (1-4), 3 lampi verdi lunghi = PIN
// riportato a quello predefinito.
// Luminosità piena (2026-12-31): con quella bassa di prima il LED non si vedeva attraverso la scatola nera.
#pragma once

void ledBegin();
void ledPoll();
