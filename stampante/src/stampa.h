// Stampa di un file dalla microSD: legge le righe, le passa a stampante.cpp (che le numera e le
// manda una alla volta), segue avanzamento e tempo, pausa, ripresa e stop.
//
// Pausa (scelta dell'utente: la testa si alza soltanto): finita la riga in corso, M400 (aspetta i
// movimenti in coda), M114 (dov'è), ritrazione di 1 mm, ugello su di 10 mm in coordinate assolute
// (massimo fino a Z 250), temperature invariate. Ripresa: giù alla Z di prima, filo rimesso, modi
// G90/G91 e M82/M83 e velocità di avanzamento (F) come li aveva lasciati il file.
// Stop: niente più righe, M108 (esce da un'attesa di riscaldamento), ugello e piatto spenti, ventola
// spenta, ugello su di 10 mm (se non era già in pausa), motori spenti.
// Stop d'emergenza: M112, la stampante si blocca e va spenta e riaccesa.
//
// Ripresa dopo uno spegnimento della sola S2 (la stampante resta accesa, finisce i movimenti che ha e aspetta):
// ogni 20 s, e a ogni pausa, il punto del file a cui la stampante è arrivata va nella NVS ("stampa"/"ripresa"),
// con la posizione che il file ha dato all'ugello (X Y Z E seguiti riga per riga, come li conta Marlin). Quando la S2
// si riaccende chiede alla stampante dov'è (M400 + M114) e rilegge il file da quel punto finché la posizione
// coincide: lì si era fermata, al millimetro. Poi come dopo una pausa: ritrae, si alza, va sul bordo del piatto
// (riscalda se la stampante ha spento), striscia, torna sul pezzo e continua. Se la stampante si è riavviata
// anche lei (posizione persa) o non risponde entro 2 minuti, la stampa finisce in errore.
#pragma once
#include <Arduino.h>

enum FaseStampa : uint8_t {
  FS_NIENTE,       // mai stampato da quando è accesa
  FS_STAMPA,
  FS_VA_IN_PAUSA,  // aspetta la fine dei movimenti e alza l'ugello
  FS_PAUSA,
  FS_FERMA,        // spegne e alza dopo uno stop
  FS_FINITA,
  FS_FERMATA,
  FS_ERRORE,
  FS_RIPRENDE      // la S2 si è riavviata durante una stampa: cerca dove era arrivata e riparte
};

struct StatoStampa {
  FaseStampa fase = FS_NIENTE;
  String file;
  uint32_t byteTot = 0, byteLetti = 0;
  uint32_t righe = 0;          // righe mandate (senza commenti)
  time_t inizio = 0;           // ora di inizio (0 = ora non nota)
  uint32_t secondi = 0;        // trascorsi (senza le pause); a stampa finita = durata
  int32_t manca = -1;          // secondi che mancano, -1 = non si sa ancora
  int32_t stimaSlicer = -1;    // durata scritta dallo slicer nel file, -1 = non c'è
  bool livella = false;        // scelto dalla pagina: livellare il piano (G29) prima di stampare
  bool g29NelFile = false;     // il file ha già un G29 (lo slicer lo mette nel G-code iniziale)
  String errore;               // perché si è fermata (FS_ERRORE)
};

void stampaAvvia();
void stampaPoll();
const StatoStampa &stampaStato();
const char *stampaFaseNome(FaseStampa f);   // nome per la pagina: "stampa", "pausa"...
// Sta stampando (anche in pausa o mentre si ferma): niente parametri, niente cancellare quel file
bool stampaInCorso();
bool stampaDaRiprendere();   // nella NVS c'è una stampa lasciata a metà (anche prima di stampaAvvia())

// Ogni funzione restituisce "" se va bene, altrimenti il motivo (in italiano, per la pagina)
// livella = true: G29 subito dopo il primo G28 del file (se il file non ha già un G29);
// livella = false: i G29 del file diventano M420 S1 (usa la mesh salvata nella stampante)
String stampaInizia(const String &nome, bool livella);
// Limiti della macchina (M201 accelerazioni massime, M203 velocità massime): true = valgono quelli salvati nella
// stampante (le righe M201/M203 del file si saltano e a ogni inizio stampa M501 li rimette in uso), false = quelli
// dello slicer. Scelto dalla pagina, salvato (NVS "stampa"/"limiti"), predefinito true.
bool stampaLimitiStampante();
void stampaImpostaLimiti(bool stampante);
String stampaPausa();
String stampaRiprendi();
String stampaFerma();
void stampaEmergenza();
