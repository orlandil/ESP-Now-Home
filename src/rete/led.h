// LED RGB dell'ESP rete (GPIO48): mostra lo stato del sistema, visibile da fuori della scatola.
//   viola, lampeggio veloce    aggiornamento del firmware in corso
//   blu, lampeggio lento       nessun WiFi: rete di configurazione "ESP-NOW-Home" accesa
//   rosso, lampeggio           la radio non risponde (cavo UART, alimentazione della radio)
//   giallo, lampeggio lento    automazioni disattivate dopo 3 riavvii per errore
//   azzurro, lampeggio         finestra di abbinamento aperta ("Aggiungi dispositivo")
//   verde, respiro ogni 10 s   tutto a posto
// All'avvio, solo dopo RST (PIN dimenticato): lampi bianchi = pressioni contate (1-4), 3 lampi verdi lunghi = PIN
// riportato a quello predefinito.
// Luminosità piena (2026-12-31): con quella bassa di prima il LED non si vedeva attraverso la scatola nera.
#pragma once

void ledBegin();
void ledPoll();
