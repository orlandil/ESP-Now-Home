// La stampante vista dall'ESP: invio dei comandi, risposte, temperature, velocità e flusso, console.
// Tutto gira in loop(): stampantePoll() legge la USB, divide in righe e le interpreta.
//
// Un comando alla volta: il successivo parte solo dopo l'"ok" del precedente (come OctoPrint).
// Ordine: prima le righe del file da rimandare (Resend), poi la coda dei comandi (console, velocità,
// pausa...), poi le righe nuove del file in stampa.
// Le righe del file hanno numero e checksum ("N12 G1 X10*45"): se la stampante chiede "Resend: N"
// si rimandano da lì (le ultime 64 restano in memoria). Le righe senza numero (console, velocità)
// si possono mescolare a quelle numerate: Marlin non le conta.
//
// Un "ok" che non arriva: per i comandi che durano (M109, M190, G28, G29, M400...) si aspetta finché
// la stampante parla; per gli altri, dopo 10 s senza "busy:" si va avanti (se la riga non era
// arrivata la stampante chiede un Resend, grazie ai numeri).
#pragma once
#include <Arduino.h>

struct StatoStampante {
  bool usb = false;          // convertitore USB collegato
  bool risponde = false;     // la stampante ha parlato negli ultimi 10 s
  String firmware;           // da M115, es. "Marlin V1.1.0 (Apr 22 2025 10:23:51)"
  String macchina;           // da M115, es. "Ender-3 V3 SE"
  float ugello = NAN, ugelloObj = NAN;
  float piatto = NAN, piattoObj = NAN;
  int velocita = -1;         // % (M220), -1 = non ancora letta
  int flusso = -1;           // % (M221)
  float x = NAN, y = NAN, z = NAN, e = NAN;   // ultima posizione letta con M114
  uint32_t posizioni = 0;    // quante risposte a M114 sono arrivate (per sapere se quella letta è nuova)
  int32_t ultimaRiga = -1;   // numero dell'ultima riga ricevuta dalla stampante (stampanteChiediUltimaRiga), -1 = non si sa
  String attesa;             // comando lungo in corso ("M109", "G28"...), "" = nessuno
  uint32_t rimandate = 0;    // righe rimandate su richiesta (Resend) da quando è collegata
  uint32_t okPersi = 0;      // "ok" non arrivati (si è andati avanti lo stesso)
  uint32_t guasti = 0;       // eventi gravi (errore, riavvio, USB staccata, muta): chi aspetta una sequenza vede se è cambiato
};

// Una riga della console: inviata da noi ('>') o ricevuta ('<'), con un numero progressivo
struct RigaConsole {
  uint32_t n;
  char verso;
  String testo;
};

// Fatti che interessano chi stampa (stampa.cpp)
enum EventoStampante : uint8_t {
  EV_ERRORE,        // la stampante ha segnalato un errore grave (si è fermata): testo = la riga
  EV_RIAVVIATA,     // la stampante si è riavviata ("start")
  EV_STACCATA,      // USB staccata
  EV_MUTA,          // la stampante non parla da 60 s mentre si aspettava un "ok"
  EV_RESEND_KO      // chiesto di rimandare una riga che non si ha più
};
typedef void (*AscoltoStampante)(EventoStampante e, const String &testo);
// Chi stampa fornisce le righe del file: true = in riga c'è la prossima, false = per ora niente
typedef bool (*FornitoreRighe)(String &riga);

void stampanteAvvia();
void stampantePoll();
const StatoStampante &stampante();
void stampanteAscolta(AscoltoStampante f);
void stampanteFornitore(FornitoreRighe f);

// Comandi in coda. Utente = si vede in console con la sua risposta; interno = nascosto.
bool stampanteComando(const String &gcode);
bool stampanteInterno(const String &gcode);
// Velocità e flusso in percento (M220 / M221), limitati a valori sensati; passano davanti agli altri
bool stampanteVelocita(int percento);
// La velocità scelta a mano (pagina, ESP-NOW Home, pannello) vale per la stampa in corso finché non si torna al 100 %:
// gli M220 del file (es. "M220 S100 ;Reset Feedrate" all'inizio) la rimettono uguale. 0 = nessuna.
// Ogni stampa nuova riparte da zero (stampaInizia chiama ...Azzera).
int stampanteVelocitaManuale();
void stampanteVelocitaManualeAzzera();
// Il flusso scelto a mano invece vale per tutte le stampe (salvato, anche dopo un riavvio) finché non si torna al 100 %:
// a ogni stampa si rimanda e gli M221 del file lo rimettono uguale. 0 = nessuno.
int stampanteFlussoManuale();
bool stampanteFlusso(int percento);
// Tetto all'accelerazione della Y (il piatto avanti/indietro), in mm/s², per tutte le stampe (salvato) finché non lo si
// toglie (0): ogni M201 del file con una Y più alta viene riscritto con il tetto (Creality Print mette "M201 X5000
// Y5000" all'inizio, quindi cambiarlo solo nella memoria della stampante non basterebbe). Mandato subito anche alla
// stampante; tolto, si rimanda la Y dell'ultimo M201 del file.
#define ACC_Y_MIN 100
#define ACC_Y_MAX 10000
int stampanteAccY();
bool stampanteImpostaAccY(int mm_s2);
void stampanteAccYFile(int mm_s2);   // la Y chiesta dal file (stampa.cpp)
// M112 subito, senza coda (la stampante lo esegue appena lo legge); svuota la coda
void stampanteEmergenza();
// M108 subito, senza coda: fa uscire la stampante da un'attesa di riscaldamento (M109/M190)
void stampanteSblocca();
// Toglie i comandi non ancora partiti
void stampanteSvuota();
// Niente in viaggio e niente in coda
bool stampanteLibera();
// Riparte con i numeri di riga (M110 N0): da chiamare prima di una stampa
void stampanteNumeraDaCapo();
// Il numero che avrà la prossima riga del file
uint32_t stampanteProssimoN();
// Chiede alla stampante il numero dell'ultima riga che ha ricevuto (dopo un riavvio della S2): una riga con un numero
// impossibile, Marlin risponde "Error:Line Number is not Last Line Number+1, Last Line: N" e "Resend: N+1".
// Il risultato va in stampante().ultimaRiga (resta -1 se non risponde così). Da chiamare prima di stampanteNumeraDaCapo().
void stampanteChiediUltimaRiga();

// Parametri: manda M503 e raccoglie tutte le righe fino all'"ok"
bool stampanteLeggiParametri();
// true una volta sola quando la lettura è finita: testo = le righe di M503
bool stampanteParametriPronti(String &testo);

// Prova del Resend: la prossima riga numerata parte con il checksum sbagliato (una volta)
void stampanteRovinaChecksum();

// Righe della console con numero > dopo (al massimo max): per mandarle alla pagina
int consoleDopo(uint32_t dopo, RigaConsole *out, int max);
uint32_t consoleUltima();
void consoleScrivi(const String &testo);   // una nota nostra, tra parentesi quadre
