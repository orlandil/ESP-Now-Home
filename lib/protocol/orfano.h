// Nodo abbinato che non sente la sua radio = si fa trovare di nuovo (solo nodi alimentati, non a batteria).
// Una schedina provata a casa di chi la prepara e poi consegnata a un'altra casa resta abbinata alla radio di prima:
// senza questo bisognerebbe premere RST 5 volte. Così:
//   - all'accensione, se entro ORFANO_AVVIO_MS la radio non ha mai risposto, il nodo manda anche gli HELLO;
//   - acceso da tempo, se non la sente da ORFANO_MS (ESP rete spenta, radio sparita) fa lo stesso. Per accorgersene
//     manda uno STATE (con ACK) ogni ORFANO_SONDA_MS di silenzio: relè e motori altrimenti mandano solo heartbeat,
//     che non hanno risposta.
// L'abbinamento resta: appena la sua radio risponde gli HELLO si fermano. Se invece un ESP rete lo accetta (PAIR_OK,
// ricerca aperta dalla pagina), il nodo passa a quello. Header-only: vale anche per l'ESP-01S.
#pragma once
#include <Arduino.h>

#define ORFANO_AVVIO_MS  30000UL            // dopo l'accensione
#define ORFANO_SONDA_MS  (10UL * 60 * 1000) // silenzio dopo cui si prova con uno STATE
#define ORFANO_MS        (11UL * 60 * 1000) // silenzio dopo cui ci si fa trovare (la sonda ha avuto il suo tempo)

struct Orfano {
  uint32_t sentita = 0;      // ultima volta che la radio ha risposto (messaggio cifrato valido)
  bool mai = true;           // dall'accensione mai sentita
  uint32_t sondaAlle = 0;
  bool avvisato = false;

  void senti() { sentita = millis(); mai = false; sondaAlle = 0; avvisato = false; }
  // true = mandare anche gli HELLO
  bool attivo(bool abbinato) {
    if (!abbinato) return false;
    bool si = millis() - sentita >= (mai ? ORFANO_AVVIO_MS : ORFANO_MS);
    if (si && !avvisato) {
      avvisato = true;
      Serial.println("La radio non risponde: mi faccio trovare (resto abbinato finché non mi accetta un'altra ESP rete).");
    }
    return si;
  }
  // true (una volta ogni ORFANO_SONDA_MS) = mandare uno STATE per vedere se la radio c'è ancora
  bool sonda() {
    if (mai || millis() - sentita < ORFANO_SONDA_MS) return false;
    if (sondaAlle && millis() - sondaAlle < ORFANO_SONDA_MS) return false;
    sondaAlle = millis();
    return true;
  }
};
