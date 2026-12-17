// Preriscaldamento e calibrazione del piatto: descrizione in azioni.h
#include "azioni.h"
#include "stampante.h"
#include "stampa.h"

#define CALIBRA_UGELLO 150   // °C dell'ugello durante la calibrazione
#define UGELLO_MAX 280
#define PIATTO_MAX 110

static StatoAzione az;
static uint32_t guastiDa = 0;   // stampante().guasti all'inizio: se cambia, la sequenza si ferma
static bool inviato = false;    // il passo in corso è già in coda

struct Passo {
  const char *testo;
  String gcode[2];
};
static Passo passi[8];

const StatoAzione &azione() { return az; }
bool azioneInCorso() { return az.attiva; }

static String puoi() {
  if (stampaInCorso()) return "Sta stampando";
  if (!stampante().usb) return "Stampante non collegata";
  if (!stampante().risponde) return "La stampante non risponde";
  return "";
}

String azionePreriscalda(int ugello, int piatto) {
  if (az.attiva) return "Sta calibrando il piatto";
  String e = puoi();
  if (e.length()) return e;
  if (ugello < 0 || ugello > UGELLO_MAX || piatto < 0 || piatto > PIATTO_MAX) return "Temperatura non valida";
  stampanteComando("M104 S" + String(ugello));
  stampanteComando("M140 S" + String(piatto));
  return "";
}

static void finisci(const char *fase, const String &errore) {
  az.attiva = false;
  az.fase = fase;
  az.errore = errore;
  az.durata = (millis() - az.inizio) / 1000;
}

String azioneCalibra(int piatto) {
  if (az.attiva) return "Sta già calibrando";
  String e = puoi();
  if (e.length()) return e;
  if (piatto < 0 || piatto > PIATTO_MAX) return "Temperatura non valida";
  int n = 0;
  if (piatto > 0) {
    passi[n++] = {"Scaldo piatto e ugello", {"M140 S" + String(piatto), "M104 S" + String(CALIBRA_UGELLO)}};
    passi[n++] = {"Scaldo il piatto", {"M190 S" + String(piatto), ""}};
  } else {
    passi[n++] = {"Scaldo l'ugello", {"M104 S" + String(CALIBRA_UGELLO), ""}};
  }
  passi[n++] = {"Scaldo l'ugello", {"M109 S" + String(CALIBRA_UGELLO), ""}};
  passi[n++] = {"Azzero gli assi", {"G28", ""}};
  passi[n++] = {"Misuro il piano", {"G29", ""}};
  passi[n++] = {"Salvo la mesh", {"M500", "M420 S1"}};
  passi[n++] = {"Spengo", {"M104 S0", "M140 S0"}};
  az = StatoAzione();
  az.attiva = true;
  az.fase = "calibra";
  az.passi = n;
  az.piatto = piatto;
  az.inizio = millis();
  az.testo = passi[0].testo;
  guastiDa = stampante().guasti;
  inviato = false;
  consoleScrivi("calibrazione del piatto" + String(piatto > 0 ? " a " + String(piatto) + " °C" : " a freddo"));
  return "";
}

String azioneAnnulla() {
  if (!az.attiva) return "Non sta calibrando";
  stampanteSvuota();
  stampanteSblocca();   // esce da M109/M190
  stampanteComando("M104 S0");
  stampanteComando("M140 S0");
  bool lungo = stampante().attesa == "G28" || stampante().attesa == "G29";
  consoleScrivi(lungo ? "calibrazione annullata: la stampante finisce " + stampante().attesa + " e poi si ferma"
                      : "calibrazione annullata");
  finisci("annullata", "");
  return "";
}

void azioniPoll() {
  if (!az.attiva) return;
  const StatoStampante &s = stampante();
  if (s.guasti != guastiDa || !s.usb) {
    finisci("errore", !s.usb ? "USB staccata" : "La stampante si è fermata o riavviata");
    consoleScrivi("calibrazione interrotta: " + az.errore);
    return;
  }
  if (!stampanteLibera()) return;   // il passo in corso (o altro in coda) non è finito
  if (inviato) {
    az.passo++;
    inviato = false;
    if (az.passo >= az.passi) {
      finisci("finita", "");
      consoleScrivi("calibrazione finita in " + String(az.durata) + " s: mesh salvata");
      stampanteLeggiParametri();
      return;
    }
    az.testo = passi[az.passo].testo;
  }
  for (const String &g : passi[az.passo].gcode)
    if (g.length()) stampanteComando(g);
  inviato = true;
}
