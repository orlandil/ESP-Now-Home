// Stampa di un file dalla microSD (vedi stampa.h).
#include "stampa.h"
#include "stampante.h"
#include "scheda.h"
#include <SD.h>

#define Z_MAX          250.0f   // altezza massima della Ender 3 V3 SE
#define PAUSA_ALZA     10.0f    // mm di cui si alza l'ugello in pausa
#define PAUSA_RITRAI   1.0f     // mm di filo ritratti in pausa
#define BUF_FILE       1024

static StatoStampa s;
static File f;
static uint8_t buf[BUF_FILE];
static size_t bufLung = 0, bufPos = 0;
static bool fineFile = false;
static uint8_t passo = 0;                  // passi della pausa
static float pausaZ = NAN;                 // Z prima della pausa (NAN = non alzato)
static unsigned long inizioMs = 0, pausaDa = 0, tempoPause = 0, riscaldoMs = 0, ultimoGiro = 0;
static unsigned long fineMs = 0;
// modi lasciati dal file: servono per rimetterli dopo la pausa
static bool xyzRelativi = false, eRelativo = false;
static float ultimaF = NAN;
// stima dello slicer con M73 (P percento, R minuti che mancano)
static int32_t m73Manca = -1;
// livellamento del piano scelto dalla pagina
// livellamento: 0 = niente da fare, 1 = aspetta il G28 completo del file, 2 = G28 fatto: G29 dopo l'M190 che
// segue (piatto in temperatura) o, se il file non lo aspetta, prima della prima riga che estrude
static uint8_t g29Stato = 0;
// Prima del primo G28 l'ugello va almeno a UGELLO_AZZERA °C: un grumo freddo sulla punta
// verrebbe schiacciato sul piano (molti slicer azzerano e scendono prima di scaldare)
#define UGELLO_AZZERA 150
static bool ugelloPronto = false;
static String aggiunte[2];                 // righe da mandare prima di leggere ancora il file
static uint8_t nAggiunte = 0, aggiunta = 0;

const StatoStampa &stampaStato() { return s; }

const char *stampaFaseNome(FaseStampa f) {
  switch (f) {
    case FS_STAMPA: return "stampa";
    case FS_VA_IN_PAUSA: return "vaInPausa";
    case FS_PAUSA: return "pausa";
    case FS_FERMA: return "ferma";
    case FS_FINITA: return "finita";
    case FS_FERMATA: return "fermata";
    case FS_ERRORE: return "errore";
    default: return "niente";
  }
}

bool stampaInCorso() {
  return s.fase == FS_STAMPA || s.fase == FS_VA_IN_PAUSA || s.fase == FS_PAUSA || s.fase == FS_FERMA;
}

static void chiudiFile() {
  if (f) f.close();
  bufLung = bufPos = 0;
}

static void errore(const String &perche) {
  if (!stampaInCorso()) return;
  chiudiFile();
  stampanteSvuota();
  s.fase = FS_ERRORE;
  s.errore = perche;
  fineMs = millis();
  consoleScrivi("stampa interrotta: " + perche);
}

// ---- lettura del file ----

// Prossima riga del file (senza \r\n), false a fine file
static bool leggiRiga(String &out) {
  out = "";
  for (;;) {
    if (bufPos >= bufLung) {
      int n = f.read(buf, BUF_FILE);
      if (n < 0) {
        schedaGuasta("errore di lettura");
        errore("errore di lettura della microSD");
        return false;
      }
      if (n == 0) return out.length() > 0;
      bufLung = n;
      bufPos = 0;
    }
    char c = (char)buf[bufPos++];
    s.byteLetti++;
    if (c == '\n') return true;
    if (c != '\r' && out.length() < 200) out += c;
  }
}

// Parametro numerico di una riga G-code: "G1 X10 F1200", 'F' → 1200 (NAN se manca)
static float parametro(const String &r, char lettera) {
  for (int i = 1; i < (int)r.length(); i++) {
    if (r[i] == lettera && r[i - 1] == ' ') return r.substring(i + 1).toFloat();
  }
  return NAN;
}

// Tiene conto dei modi e della velocità di avanzamento; false = la riga non va mandata (M73)
static bool segui(const String &r) {
  int sp = r.indexOf(' ');
  String c = sp < 0 ? r : r.substring(0, sp);
  c.toUpperCase();
  if (c == "G90") xyzRelativi = eRelativo = false;   // in Marlin G90 rimette assoluto anche E
  else if (c == "G91") xyzRelativi = eRelativo = true;
  else if (c == "M82") eRelativo = false;
  else if (c == "M83") eRelativo = true;
  else if (c == "G0" || c == "G1" || c == "G2" || c == "G3") {
    float v = parametro(r, 'F');
    if (!isnan(v) && v > 0) ultimaF = v;
  } else if (c == "M73") {
    // avanzamento scritto dallo slicer: la stampante non lo usa, a noi serve per il tempo che manca
    float m = parametro(r, 'R');
    if (!isnan(m)) m73Manca = (int32_t)(m * 60);
    return false;
  }
  return true;
}

// Codice del comando di una riga, in maiuscolo: "g28 X" → "G28"
static String codice(const String &r) {
  int sp = r.indexOf(' ');
  String c = sp < 0 ? r : r.substring(0, sp);
  c.toUpperCase();
  return c;
}

// G28 che azzera anche Z (senza assi = tutti): dopo di lui si può livellare
static bool g28ConZ(const String &r) {
  if (codice(r) != "G28") return false;
  String u = r;
  u.toUpperCase();
  bool assi = u.indexOf(" X") >= 0 || u.indexOf(" Y") >= 0 || u.indexOf(" Z") >= 0;
  return !assi || u.indexOf(" Z") >= 0;
}

// Fornisce a stampante.cpp la prossima riga da mandare
static bool fornisci(String &riga) {
  if (s.fase != FS_STAMPA || !f) return false;
  if (aggiunta < nAggiunte) {   // righe nostre (livellamento) prima del resto del file
    riga = aggiunte[aggiunta++];
    s.righe++;
    return true;
  }
  if (fineFile) return false;
  String r;
  while (leggiRiga(r)) {
    int c = r.indexOf(';');
    if (c >= 0) r = r.substring(0, c);
    r.trim();
    if (!r.length() || r[0] == '(') continue;
    if (!segui(r)) continue;
    if (!s.livella && codice(r) == "G29") r = "M420 S1";   // niente livellamento: la mesh salvata
    if (!ugelloPronto) {
      String c = codice(r);
      float t = parametro(r, 'S');
      if ((c == "M104" || c == "M109") && !isnan(t) && t >= UGELLO_AZZERA) ugelloPronto = true;   // scalda già lui
      else if (c == "G28") {        // ugello freddo: prima lo scaldiamo, poi questa riga
        ugelloPronto = true;
        aggiunte[0] = r;
        nAggiunte = 1;
        aggiunta = 0;
        if (g29Stato == 1 && g28ConZ(r)) g29Stato = 2;
        s.righe++;
        riga = "M109 S" + String(UGELLO_AZZERA);
        return true;
      }
    }
    if (g29Stato == 1 && g28ConZ(r)) g29Stato = 2;
    else if (g29Stato == 2) {
      String c = codice(r);
      bool estrude = (c == "G0" || c == "G1" || c == "G2" || c == "G3") && !isnan(parametro(r, 'E')) && parametro(r, 'E') > 0;
      if (c == "M190") {            // piatto in temperatura: si livella subito dopo
        g29Stato = 0;
        aggiunte[0] = "G29";
        nAggiunte = 1;
        aggiunta = 0;
      } else if (estrude) {         // il file non aspetta il piatto: G29 prima di estrudere, poi questa riga
        g29Stato = 0;
        aggiunte[0] = r;
        nAggiunte = 1;
        aggiunta = 0;
        r = "G29";
      }
    }
    s.righe++;
    riga = r;
    return true;
  }
  if (s.fase == FS_STAMPA) fineFile = true;   // (se c'era un errore di lettura la fase è cambiata)
  return false;
}

// "2h 3m 4s", "1d 2h 3m" → secondi (-1 se non si legge)
static int32_t durata(const char *p) {
  int32_t tot = 0;
  bool trovato = false;
  while (*p) {
    while (*p == ' ') p++;
    char *e;
    long v = strtol(p, &e, 10);
    if (e == p) break;
    int mult = *e == 'd' ? 86400 : *e == 'h' ? 3600 : *e == 'm' ? 60 : *e == 's' ? 1 : 0;
    if (!mult) break;
    tot += v * mult;
    trovato = true;
    p = e + 1;
  }
  return trovato ? tot : -1;
}

// Cerca la durata scritta dallo slicer in un pezzo di testo
static int32_t stimaIn(const String &t) {
  int i = t.indexOf(";TIME:");                       // Cura, Creality Print
  if (i >= 0) return t.substring(i + 6).toInt();
  i = t.indexOf("estimated printing time (normal mode) = ");   // PrusaSlicer, OrcaSlicer
  if (i >= 0) return durata(t.c_str() + i + 41);
  i = t.indexOf("total estimated time: ");            // OrcaSlicer recenti
  if (i >= 0) return durata(t.c_str() + i + 22);
  return -1;
}

// C'è una riga che comincia con questo comando? (cmd seguito da spazio, ';' o fine riga)
static bool haComando(const char *t, const char *cmd) {
  size_t l = strlen(cmd);
  for (const char *p = t; *p;) {
    while (*p == ' ' || *p == '\t') p++;
    if (!strncasecmp(p, cmd, l)) {
      char d = p[l];
      if (!d || d == ' ' || d == ';' || d == '\r' || d == '\n') return true;
    }
    const char *e = strchr(p, '\n');
    if (!e) break;
    p = e + 1;
  }
  return false;
}

// Legge l'inizio e la fine del file per la durata dello slicer (e guarda se c'è già G28/G29 all'inizio)
static bool g28Inizio = false;
static int32_t stimaSlicer() {
  const size_t pezzo = 16384;
  char *t = (char *)malloc(pezzo + 1);
  if (!t) return -1;
  int32_t r = -1;
  size_t n = f.read((uint8_t *)t, pezzo);
  t[n] = 0;
  s.g29NelFile = haComando(t, "G29");
  g28Inizio = haComando(t, "G28");
  r = stimaIn(String(t));
  if (r < 0 && f.size() > pezzo) {
    f.seek(f.size() - pezzo);
    n = f.read((uint8_t *)t, pezzo);
    t[n] = 0;
    r = stimaIn(String(t));
  }
  free(t);
  f.seek(0);
  return r > 0 ? r : -1;
}

// ---- comandi ----

void stampaAvvia() {
  stampanteFornitore(fornisci);
  stampanteAscolta([](EventoStampante e, const String &t) {
    switch (e) {
      case EV_ERRORE: errore("la stampante segnala: " + t); break;
      case EV_RIAVVIATA: errore("la stampante si è riavviata"); break;
      case EV_STACCATA: errore("USB staccata"); break;
      case EV_MUTA: errore("la stampante non risponde più"); break;
      case EV_RESEND_KO: errore(t); break;
    }
  });
}

String stampaInizia(const String &nome, bool livella) {
  if (stampaInCorso()) return "Sta già stampando";
  if (!stampante().risponde) return "La stampante non risponde";
  if (!scheda().ok) return "microSD non pronta";
  String n = schedaNomeValido(nome);
  if (!n.length()) return "Nome del file non valido";
  chiudiFile();
  f = SD.open("/" + n, FILE_READ);
  if (!f) return "File non trovato";
  s = StatoStampa();
  s.file = n;
  s.byteTot = f.size();
  s.livella = livella;
  s.stimaSlicer = stimaSlicer();
  nAggiunte = aggiunta = 0;
  g29Stato = 0;
  ugelloPronto = false;
  if (livella && !s.g29NelFile) {
    if (g28Inizio) g29Stato = 1;        // aspetta il G28 del file, poi il piatto caldo
    else {                              // il file non azzera gli assi: lo facciamo noi, poi come sopra
      aggiunte[0] = "M109 S" + String(UGELLO_AZZERA);
      aggiunte[1] = "G28";
      nAggiunte = 2;
      ugelloPronto = true;
      g29Stato = 2;
    }
  }
  s.inizio = time(nullptr) > 1600000000 ? time(nullptr) : 0;
  fineFile = false;
  passo = 0;
  pausaZ = NAN;
  xyzRelativi = eRelativo = false;
  ultimaF = NAN;
  m73Manca = -1;
  inizioMs = ultimoGiro = millis();
  tempoPause = riscaldoMs = 0;
  stampanteNumeraDaCapo();
  s.fase = FS_STAMPA;
  consoleScrivi("stampa di " + n + (!livella ? (s.g29NelFile ? " (G29 del file sostituito da M420 S1: mesh salvata)" : "")
                                             : s.g29NelFile ? " (livella: il G29 è già nel file)"
                                             : " (livella il piano: G29 con il piatto in temperatura)"));
  return "";
}

static String fmt(float v) { return String(v, 2); }

// Rimette i modi del file dopo i nostri movimenti (G90/G91 cambiano anche E: prima loro, poi M82/M83)
static void rimettiModi() {
  stampanteInterno(xyzRelativi ? "G91" : "G90");
  stampanteInterno(eRelativo ? "M83" : "M82");
}

String stampaPausa() {
  if (s.fase == FS_VA_IN_PAUSA || s.fase == FS_PAUSA) return "";
  if (s.fase != FS_STAMPA) return "Non sta stampando";
  s.fase = FS_VA_IN_PAUSA;
  passo = 1;
  stampanteInterno("M400");
  stampanteInterno("M114");
  consoleScrivi("pausa: aspetto la fine dei movimenti");
  return "";
}

String stampaRiprendi() {
  if (s.fase != FS_PAUSA) return "Non è in pausa";
  stampanteInterno("G90");
  if (!isnan(pausaZ)) stampanteInterno("G1 Z" + fmt(pausaZ) + " F600");
  stampanteInterno("M83");
  stampanteInterno("G1 E" + fmt(PAUSA_RITRAI) + " F2400");
  rimettiModi();
  if (!isnan(ultimaF)) stampanteInterno("G1 F" + String((int)ultimaF));
  tempoPause += millis() - pausaDa;
  s.fase = FS_STAMPA;   // le righe del file ripartono dopo questi comandi (la coda passa prima)
  consoleScrivi("ripresa");
  return "";
}

String stampaFerma() {
  if (!stampaInCorso()) return "Non sta stampando";
  if (s.fase == FS_FERMA) return "";
  bool alzato = s.fase == FS_PAUSA && !isnan(pausaZ);
  // G28 e G29 Marlin non li interrompe (solo M112): i comandi qui sotto partono quando finisce
  const String &occupata = stampante().attesa;
  if (occupata == "G28" || occupata == "G29")
    consoleScrivi("la stampante finisce il " + occupata + " (non si interrompe), poi spegne riscaldatori e motori");
  chiudiFile();
  stampanteSvuota();
  stampanteSblocca();               // se aspettava il riscaldamento, smette
  stampanteInterno("M104 S0");
  stampanteInterno("M140 S0");
  stampanteInterno("M106 S0");
  if (!alzato) {
    stampanteInterno("G91");
    stampanteInterno("G1 Z10 F600");  // Marlin si ferma da solo al limite dell'asse
    stampanteInterno("G90");
  }
  stampanteInterno("M84");
  s.fase = FS_FERMA;
  consoleScrivi("stampa fermata");
  return "";
}

void stampaEmergenza() {
  stampanteEmergenza();
  if (stampaInCorso()) {
    chiudiFile();
    s.fase = FS_ERRORE;
    s.errore = "stop d'emergenza: spegni e riaccendi la stampante";
    fineMs = millis();
  }
}

// ---- ogni giro di loop() ----

void stampaPoll() {
  unsigned long ora = millis();
  unsigned long dt = ora - ultimoGiro;
  ultimoGiro = ora;
  const StatoStampante &p = stampante();

  if (s.fase == FS_VA_IN_PAUSA && stampanteLibera()) {
    if (passo == 1) {
      // M400 e M114 fatti: p.z è la Z dove si è fermato
      pausaZ = p.z;
      stampanteInterno("M83");
      stampanteInterno("G1 E-" + fmt(PAUSA_RITRAI) + " F2400");
      if (!isnan(pausaZ)) {
        float su = min(pausaZ + PAUSA_ALZA, Z_MAX);
        stampanteInterno("G90");
        stampanteInterno("G1 Z" + fmt(su) + " F600");
      } else {
        consoleScrivi("posizione non letta: l'ugello resta dov'è");
      }
      rimettiModi();
      passo = 2;
    } else {
      s.fase = FS_PAUSA;
      pausaDa = ora;
      consoleScrivi("in pausa");
    }
  }
  if (s.fase == FS_FERMA && stampanteLibera()) {
    s.fase = FS_FERMATA;
    fineMs = ora;
  }
  if (s.fase == FS_STAMPA && fineFile && stampanteLibera()) {
    chiudiFile();
    s.fase = FS_FINITA;
    fineMs = ora;
    consoleScrivi("stampa finita");
  }

  // tempi
  if (stampaInCorso()) {
    unsigned long pause = tempoPause + (s.fase == FS_PAUSA ? ora - pausaDa : 0);
    s.secondi = (ora - inizioMs - pause) / 1000;
    // il riscaldamento non dice niente sul ritmo della stampa
    if (p.attesa == "M109" || p.attesa == "M190" || p.attesa == "M191") riscaldoMs += dt;
    float frazione = s.byteTot ? (float)s.byteLetti / s.byteTot : 0;
    uint32_t netti = s.secondi > riscaldoMs / 1000 ? s.secondi - riscaldoMs / 1000 : 0;
    if (m73Manca >= 0) s.manca = m73Manca;
    else if (frazione >= 0.1f && netti > 60) s.manca = (int32_t)(netti * (1 - frazione) / frazione);
    else if (s.stimaSlicer > 0) s.manca = (int32_t)(s.stimaSlicer * (1 - frazione));
    else if (frazione >= 0.02f && netti > 60) s.manca = (int32_t)(netti * (1 - frazione) / frazione);
    else s.manca = -1;
  } else if (s.fase == FS_FINITA || s.fase == FS_FERMATA || s.fase == FS_ERRORE) {
    s.manca = s.fase == FS_FINITA ? 0 : -1;
  }
}
