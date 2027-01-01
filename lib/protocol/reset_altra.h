// Riavvio dell'altra scheda quando tace: la radio riavvia l'ESP rete e l'ESP rete riavvia la radio.
// Serve quando una delle due resta bloccata (per esempio la S3 che dopo un riavvio a volte non riparte): un filo
// dal pin indicato al pin EN/RST dell'altra, con una resistenza da 470 Ω-1 kΩ in serie (protegge le due schede se
// qualcuno preme il pulsante di reset mentre il pin tiene basso). Pin e collegamenti in uart_msgs.h.
//
// Il pin resta sempre in alta impedenza (come scollegato); per riavviare l'altra lo si porta a 0 per 200 ms.
// Silenzio = nessun pacchetto sulla UART (nemmeno un ACK): l'ESP rete manda U_PING ogni 20 s se la radio tace, e
// la radio risponde almeno con l'ACK, quindi due schede sane non stanno mai zitte più di ~20 s.
// Primo riavvio dopo 10 minuti di silenzio, poi dopo altri 30, poi ogni 60 (se il problema è un altro non la si
// riavvia di continuo). 10 minuti: anche il caricamento USB più lungo (immagine -factory.bin, 2-4 min, UART muta)
// finisce prima. Mai durante un aggiornamento OTA (occupata = true). Senza il filo l'impulso non fa niente.
// Riavvio annunciato (annunciato()): l'altra ha detto che sta per riavviarsi da sola; se non si fa risentire il
// primo impulso arriva dopo quel tempo più breve (3 minuti per l'ESP rete) invece che dopo 10 minuti.
#pragma once
#include <Arduino.h>

#define RESET_ALTRA_IMPULSO_MS 200

class ResetAltra {
 public:
  void begin(int pin) {
    pin_ = pin;
    if (pin_ >= 0) pinMode(pin_, INPUT);
    rif_ = millis();
  }

  // sentitaMs = millis dell'ultimo pacchetto ricevuto dall'altra (0 = mai). Da chiamare spesso.
  // true = l'ha appena riavviata (una volta per impulso).
  bool poll(uint32_t sentitaMs, bool occupata) {
    if (pin_ < 0) return false;
    uint32_t ora = millis();
    if (impulso_) {
      if (ora - tImp_ >= RESET_ALTRA_IMPULSO_MS) { pinMode(pin_, INPUT); impulso_ = false; }
      return false;
    }
    // l'ultimo segno di vita più recente tra pacchetto, avvio di questa scheda e ultimo impulso
    if (sentitaMs && (int32_t)(sentitaMs - rif_) > 0) {
      // l'annuncio stesso e i suoi ultimi ACK non contano: tornata = un pacchetto almeno 2 s dopo
      if (breve_ && (int32_t)(sentitaMs - tAvv_) > 2000) breve_ = 0;
      rif_ = sentitaMs;
      if (fatti_) { tornata_ = fatti_; minutiTornata_ = minuti_; fatti_ = 0; }
    }
    if (occupata) { rif_ = ora; return false; }
    uint32_t attesa = fatti_ == 0 ? (breve_ ? breve_ : 10 * 60000UL) : fatti_ == 1 ? 30 * 60000UL : 60 * 60000UL;
    if ((int32_t)(ora - rif_) < (int32_t)attesa) return false;
    // silenzio totale: da quando si è sentita l'ultima volta (somma delle attese se già riavviata)
    minuti_ = fatti_ == 0 ? attesa / 60000UL : minuti_ + attesa / 60000UL;
    fatti_++;
    totale_++;
    digitalWrite(pin_, LOW);
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    impulso_ = true;
    breve_ = 0;
    tImp_ = ora;
    rif_ = ora;
    return true;
  }

  // L'altra sta per riavviarsi da sola: se tace per `ms` dopo l'annuncio, primo impulso subito.
  void annunciato(uint32_t ms) {
    breve_ = ms;
    tAvv_ = millis();
    rif_ = tAvv_;
  }

  // Dopo uno o più riavvii l'altra si è fatta risentire: quante volte e dopo quanti minuti di silenzio
  // (una sola volta; 0 = niente da dire).
  uint8_t tornata(uint16_t* minuti) {
    uint8_t n = tornata_;
    if (minuti) *minuti = minutiTornata_;
    tornata_ = 0;
    return n;
  }
  uint8_t tentativi() const { return fatti_; }   // impulsi dati nel silenzio in corso
  uint16_t minuti() const { return minuti_; }    // minuti di silenzio al momento dell'ultimo impulso
  uint32_t totale() const { return totale_; }    // impulsi dati dall'accensione

 private:
  int pin_ = -1;
  bool impulso_ = false;
  uint32_t tImp_ = 0, rif_ = 0, totale_ = 0, breve_ = 0, tAvv_ = 0;
  uint8_t fatti_ = 0, tornata_ = 0;
  uint16_t minuti_ = 0, minutiTornata_ = 0;
};
