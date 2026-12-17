// La stampante vista dall'ESP (vedi stampante.h).
#include "stampante.h"
#include "usb.h"
#include <deque>
#include <Preferences.h>

#define RIGA_MAX       256      // righe ricevute più lunghe vengono troncate
#define CONSOLE_RIGHE  150      // righe tenute per la pagina
#define SILENZIO_MS    10000    // senza notizie per tanto: "non risponde"
#define MUTA_MS        60000    // senza notizie per tanto mentre si aspetta un "ok": la si dà per persa
#define OK_PERSO_MS    10000    // un comando breve senza "ok" per tanto (e senza "busy:"): si va avanti
#define LEGGI_VEL_MS   3000     // ogni quanto si rilegge la velocità (può cambiarla la manopola)
#define CODA_MAX       40       // comandi in attesa di partire
#define STORIA         64       // righe numerate tenute per i Resend (potenza di 2)
#define RESEND_MAX     5        // la stessa riga chiesta di nuovo tante volte: c'è qualcosa che non va
#define PARAM_MAX      8192     // byte massimi di una risposta a M503
#define N_IMPOSSIBILE  2000000000UL   // numero di riga che la stampante non può aspettarsi

enum Tipo : uint8_t { T_UTENTE, T_INTERNO, T_CATTURA, T_FILE, T_NUMERO };

struct Cmd {
  String testo;
  Tipo tipo;
};

static StatoStampante st;
static RigaConsole console[CONSOLE_RIGHE];
static uint32_t ultimaN = 0;
static char riga[RIGA_MAX + 1];
static size_t lung = 0;
static unsigned long ultimaRx = 0, collegataDa = 0, ultimaLettura = 0, ultimoBusy = 0;
static bool salutata = false;

static std::deque<Cmd> coda;
static AscoltoStampante ascolto = nullptr;
static FornitoreRighe fornitore = nullptr;

// il comando in viaggio (uno solo)
static bool inVolo = false;
static Tipo voloTipo;
static String voloTesto;          // senza numero e checksum
static unsigned long voloDa = 0;
static bool voloLungo = false;

// numeri di riga
static uint32_t prossimoN = 1;          // numero della prossima riga nuova
static uint32_t rimandaDa = 0;          // 0 = niente da rimandare
static uint32_t ultimoResend = 0, resendUguali = 0;
static String storia[STORIA];           // testo della riga n in storia[n % STORIA]
static bool rovina = false;             // prova: checksum sbagliato sulla prossima

// cattura di M503
static String cattura;
static bool catturaPronta = false;

static void aggiungiConsole(char verso, const String &testo) {
  ultimaN++;
  RigaConsole &r = console[ultimaN % CONSOLE_RIGHE];
  r.n = ultimaN;
  r.verso = verso;
  r.testo = testo;
}

void consoleScrivi(const String &testo) { aggiungiConsole('<', "[" + testo + "]"); }

static void avvisa(EventoStampante e, const String &t) {
  st.guasti++;
  if (ascolto) ascolto(e, t);
}

// Toglie commento e spazi: "G1 X10 ; giù" → "G1 X10"
static String pulisci(const String &g) {
  String s = g;
  int c = s.indexOf(';');
  if (c >= 0) s = s.substring(0, c);
  s.trim();
  return s;
}

// Il codice del comando: "M109", "G28"... (maiuscolo)
static String codice(const String &s) {
  int i = 0;
  while (i < (int)s.length() && s[i] != ' ') i++;
  String c = s.substring(0, i);
  c.toUpperCase();
  return c;
}

// Comandi che possono durare minuti senza "ok" (la stampante intanto manda temperature o "busy:")
static bool lungo(const String &c) {
  static const char *lunghi[] = {"M109", "M190", "M191", "G28", "G29", "G34", "G35", "M400", "G4", "M303",
                                 "M600", "M48", "G26", "M0", "M1", "G76", "M701", "M702", "M1004"};
  for (const char *l : lunghi)
    if (c == l) return true;
  return false;
}

static bool scrivi(const String &linea) {
  String s = linea + '\n';
  return usbInvia(s.c_str(), s.length());
}

static bool mandaNumerata(uint32_t n, const String &testo) {
  String s = "N" + String(n) + " " + testo;
  uint8_t cs = 0;
  for (size_t i = 0; i < s.length(); i++) cs ^= (uint8_t)s[i];
  if (rovina) {
    rovina = false;
    cs ^= 0x55;
    consoleScrivi("prova: riga " + String(n) + " mandata con il checksum sbagliato");
  }
  s += "*" + String(cs);
  return scrivi(s);
}

static void parti(const String &testo, Tipo tipo) {
  inVolo = true;
  voloTipo = tipo;
  voloTesto = testo;
  voloDa = millis();
  String c = codice(testo);
  voloLungo = lungo(c);
  st.attesa = voloLungo ? c : "";
  if (tipo == T_CATTURA) {
    cattura = "";
    catturaPronta = false;
  }
}

// Fa partire il prossimo comando, se non ce n'è già uno in viaggio
static void prossimo() {
  if (inVolo || !st.usb) return;
  // prima le righe da rimandare: una pausa non deve passare davanti a righe che la stampante
  // non ha ancora eseguito
  if (rimandaDa) {
    uint32_t n = rimandaDa;
    if (!mandaNumerata(n, storia[n % STORIA])) return;
    st.rimandate++;
    rimandaDa = n + 1 < prossimoN ? n + 1 : 0;
    parti(storia[n % STORIA], T_FILE);
    return;
  }
  if (!coda.empty()) {
    Cmd c = coda.front();
    coda.pop_front();
    if (c.tipo == T_NUMERO) {          // la stampante la rifiuta dicendo l'ultima riga ricevuta
      if (!mandaNumerata(N_IMPOSSIBILE, c.testo)) return;
      parti(c.testo, c.tipo);
      return;
    }
    if (!scrivi(c.testo)) return;
    if (c.tipo == T_UTENTE) aggiungiConsole('>', c.testo);
    parti(c.testo, c.tipo);
    return;
  }
  if (!fornitore) return;
  String r;
  if (!fornitore(r)) return;
  uint32_t n = prossimoN++;
  storia[n % STORIA] = r;
  if (!mandaNumerata(n, r)) {
    rimandaDa = n;   // la USB ha rifiutato: si riprova da questa
    return;
  }
  parti(r, T_FILE);
}

static void accoda(const String &testo, Tipo tipo, bool davanti = false) {
  if (coda.size() >= CODA_MAX) {
    consoleScrivi("coda piena: comando scartato");
    return;
  }
  if (davanti) coda.push_front({testo, tipo});
  else coda.push_back({testo, tipo});
  prossimo();
}

static bool inCoda(const char *testo) {
  for (const Cmd &c : coda)
    if (c.testo == testo) return true;
  return false;
}

// Legge un numero decimale dopo "chiave" nella riga (NAN se non c'è)
static float numeroDopo(const char *r, const char *chiave, const char **fine = nullptr) {
  const char *p = strstr(r, chiave);
  if (!p) return NAN;
  p += strlen(chiave);
  char *e;
  float v = strtof(p, &e);
  if (e == p) return NAN;
  if (fine) *fine = e;
  return v;
}

// Temperature: " T:23.09 /0.00 B:23.30 /0.00 @:0 B@:0" (anche dopo "ok")
static bool leggiTemperature(const char *r) {
  const char *t = strstr(r, "T:");
  if (!t || (t != r && t[-1] != ' ')) return false;
  const char *e;
  float v = numeroDopo(t, "T:", &e);
  if (isnan(v)) return false;
  st.ugello = v;
  if (*e == ' ' && e[1] == '/') st.ugelloObj = strtof(e + 2, nullptr);
  const char *b = strstr(r, " B:");
  if (b) {
    v = numeroDopo(b, " B:", &e);
    if (!isnan(v)) {
      st.piatto = v;
      if (*e == ' ' && e[1] == '/') st.piattoObj = strtof(e + 2, nullptr);
    }
  }
  return true;
}

// Il comando in viaggio è finito (arrivato il suo "ok", o dato per perso)
static void finito() {
  if (!inVolo) return;
  inVolo = false;
  st.attesa = "";
  if (voloTipo == T_CATTURA) catturaPronta = true;
}

// Errori dopo cui la stampante si ferma da sola
static bool erroreGrave(const char *r) {
  static const char *gravi[] = {"halted", "kill", "Thermal", "MINTEMP", "MAXTEMP", "failed", "stopped",
                                "Runaway", "STOP"};
  for (const char *g : gravi)
    if (strstr(r, g)) return true;
  return false;
}

// Interpreta una riga ricevuta; restituisce true se va nascosta dalla console
static bool interpreta(const char *r) {
  // "ok" (anche "ok T:..." di M105, "ok N12 P15 B3" con ADVANCED_OK)
  if (!strncmp(r, "ok", 2) && (r[2] == 0 || r[2] == ' ')) {
    bool conTemp = leggiTemperature(r);
    bool nascondi = !inVolo || voloTipo != T_UTENTE || (conTemp && r[2] == ' ');
    finito();
    return nascondi;
  }
  // Resend: N (dopo un "Error:checksum mismatch" o "Line Number is not Last Line Number+1")
  if (!strncmp(r, "Resend:", 7) || !strncmp(r, "rs ", 3)) {
    uint32_t n = strtoul(r + (r[0] == 'R' ? 7 : 3), nullptr, 10);
    if (inVolo && voloTipo == T_NUMERO) {   // risposta a stampanteChiediUltimaRiga()
      if (n > 0) st.ultimaRiga = n - 1;
      return true;
    }
    if (n == ultimoResend) resendUguali++;
    else resendUguali = 0;
    ultimoResend = n;
    if (n >= prossimoN || prossimoN - n > STORIA - 1 || n == 0) {
      avvisa(EV_RESEND_KO, "la stampante chiede la riga " + String(n) + ", che non c'è più");
    } else if (resendUguali >= RESEND_MAX) {
      avvisa(EV_RESEND_KO, "la riga " + String(n) + " non arriva giusta neanche dopo " + String(RESEND_MAX) +
                               " tentativi");
    } else {
      rimandaDa = n;
    }
    return false;
  }
  if (!strncmp(r, "Error:", 6)) {
    if (inVolo && voloTipo == T_NUMERO) return true;   // "Line Number is not Last Line Number+1": voluto
    if (erroreGrave(r)) avvisa(EV_ERRORE, String(r + 6));
    return false;
  }
  if (!strcmp(r, "start")) {   // la stampante si è appena accesa o riavviata
    coda.clear();
    inVolo = false;
    rimandaDa = 0;
    salutata = false;
    collegataDa = millis();
    st.attesa = "";
    avvisa(EV_RIAVVIATA, "");
    return false;
  }
  if (strstr(r, "busy:")) {
    ultimoBusy = millis();
    return true;
  }
  // la risposta di M503 si raccoglie tutta (le temperature automatiche no)
  if (inVolo && voloTipo == T_CATTURA) {
    if (r[0] == ' ' && strstr(r, "T:") && leggiTemperature(r)) return true;
    if (cattura.length() < PARAM_MAX) {
      cattura += r;
      cattura += '\n';
    }
    return true;
  }
  if (r[0] == ' ' && strstr(r, "T:") && leggiTemperature(r)) return true;   // M155 automatico
  if (!strncmp(r, "T:", 2) && leggiTemperature(r)) return true;
  bool interno = inVolo && voloTipo != T_UTENTE;
  // Posizione (M114): "X:10.00 Y:20.00 Z:5.20 E:0.00 Count X:800 Y:1600 Z:2080"
  if (!strncmp(r, "X:", 2) && strstr(r, " Z:")) {
    st.x = numeroDopo(r, "X:");
    st.y = numeroDopo(r, " Y:");
    st.z = numeroDopo(r, " Z:");
    st.e = strstr(r, " E:") ? numeroDopo(r, " E:") : NAN;
    st.posizioni++;
    return interno;
  }
  // Velocità: "FR:110%"
  bool nascondi = false;
  const char *fr = strstr(r, "FR:");
  if (fr) {
    st.velocita = atoi(fr + 3);
    nascondi = interno;
  }
  // Flusso: "echo:E0 Flow: 95%" (o "Flow:95%")
  const char *fl = strstr(r, "Flow:");
  if (fl) {
    st.flusso = atoi(fl + 5 + (fl[5] == ' '));
    nascondi = interno;
  }
  // M115: "FIRMWARE_NAME:Marlin V1.1.0 (...) SOURCE_CODE_URL:... MACHINE_TYPE:Ender-3 V3 SE EXTRUDER_COUNT:1"
  const char *fw = strstr(r, "FIRMWARE_NAME:");
  if (fw) {
    String s(fw + 14);
    int f = s.indexOf(" SOURCE_CODE_URL");
    if (f < 0) f = s.indexOf(" PROTOCOL_VERSION");
    st.firmware = f > 0 ? s.substring(0, f) : s;
    const char *mt = strstr(r, "MACHINE_TYPE:");
    if (mt) {
      String m(mt + 13);
      int g = m.indexOf(" EXTRUDER_COUNT");
      st.macchina = g > 0 ? m.substring(0, g) : m;
    }
  }
  return nascondi;
}

static int flussoManuale = 0;   // scelto dall'utente, vale per tutte le stampe (NVS "stampa"/"flusso"); 0 = nessuno
static int accY = 0;            // tetto all'accelerazione della Y (piatto), NVS "stampa"/"accy"; 0 = nessuno
static int accYFile = 0;        // l'ultimo M201 Y chiesto dal file: rimandato quando il tetto si toglie

void stampanteAvvia() {
  Preferences p;
  p.begin("stampa", true);
  flussoManuale = p.getInt("flusso", 0);
  accY = p.getInt("accy", 0);
  p.end();
  usbAvvia();
}

int stampanteFlussoManuale() { return flussoManuale; }
int stampanteAccY() { return accY; }
void stampanteAccYFile(int v) { accYFile = v; }

bool stampanteImpostaAccY(int v) {
  v = v <= 0 ? 0 : constrain(v, ACC_Y_MIN, ACC_Y_MAX);
  if (v != accY) {   // scritto solo quando cambia
    accY = v;
    Preferences n;
    n.begin("stampa", false);
    n.putInt("accy", v);
    n.end();
  }
  if (!st.usb) return true;   // vale dalla prossima stampa
  if (v) accoda("M201 Y" + String(v), T_UTENTE);
  else if (accYFile) accoda("M201 Y" + String(accYFile), T_UTENTE);   // quello del file in stampa
  return true;
}
const StatoStampante &stampante() { return st; }
void stampanteAscolta(AscoltoStampante f) { ascolto = f; }
void stampanteFornitore(FornitoreRighe f) { fornitore = f; }

void stampantePoll() {
  unsigned long ora = millis();
  bool usb = usbCollegata();
  if (usb != st.usb) {
    st.usb = usb;
    aggiungiConsole('<', usb ? "[USB collegata]" : "[USB staccata]");
    lung = 0;
    coda.clear();
    inVolo = false;
    rimandaDa = 0;
    salutata = false;
    collegataDa = ora;
    st.attesa = "";
    if (!usb) {
      st.risponde = false;
      st.ugello = st.ugelloObj = st.piatto = st.piattoObj = NAN;
      st.velocita = st.flusso = -1;
      avvisa(EV_STACCATA, "");
    }
  }

  uint8_t buf[256];
  size_t n;
  while ((n = usbRicevi(buf, sizeof(buf))) > 0) {
    ultimaRx = ora;
    for (size_t i = 0; i < n; i++) {
      char c = (char)buf[i];
      if (c == '\n' || c == '\r') {
        if (lung) {
          riga[lung] = 0;
          if (!interpreta(riga)) aggiungiConsole('<', riga);
          lung = 0;
        }
      } else if (lung < RIGA_MAX) {
        riga[lung++] = (c >= 32 || c == '\t') ? c : '?';
      }
    }
  }
  st.risponde = usb && ultimaRx && ora - ultimaRx < SILENZIO_MS;
  if (!usb) return;

  // un "ok" che non arriva
  if (inVolo) {
    unsigned long notizie = ultimaRx > voloDa ? ultimaRx : voloDa;
    if (ora - notizie > MUTA_MS) {
      consoleScrivi("la stampante non risponde da " + String(MUTA_MS / 1000) + " s");
      finito();
      avvisa(EV_MUTA, "");
    } else if (!voloLungo && ora - voloDa > OK_PERSO_MS && ora - ultimoBusy > 5000) {
      st.okPersi++;
      consoleScrivi("nessun ok per " + voloTesto + ": vado avanti");
      finito();
    }
  }

  // Appena collegata: chi è, temperature automatiche ogni 2 s, velocità e flusso
  if (!salutata && ora - collegataDa > 1500) {
    salutata = true;
    accoda("M115", T_UTENTE);
    accoda("M155 S2", T_INTERNO);
    accoda("M220", T_INTERNO);
    accoda("M221", T_INTERNO);
    ultimaLettura = ora;
  }
  // La velocità si può cambiare anche dalla manopola: la rileggo ogni tanto
  if (salutata && ora - ultimaLettura > LEGGI_VEL_MS) {
    ultimaLettura = ora;
    if (!inCoda("M220")) accoda("M220", T_INTERNO);
    if (!inCoda("M221")) accoda("M221", T_INTERNO);
  }
  prossimo();
}

bool stampanteComando(const String &gcode) {
  String s = pulisci(gcode);
  if (!s.length() || !st.usb) return false;
  if (codice(s) == "M112") {
    stampanteEmergenza();
    return true;
  }
  accoda(s, T_UTENTE);
  return true;
}

bool stampanteInterno(const String &gcode) {
  String s = pulisci(gcode);
  if (!s.length() || !st.usb) return false;
  accoda(s, T_INTERNO);
  return true;
}

static int velocitaManuale = 0;   // scelta dall'utente (0 = nessuna, o tornato al 100 %)

int stampanteVelocitaManuale() { return velocitaManuale; }
void stampanteVelocitaManualeAzzera() { velocitaManuale = 0; }

bool stampanteVelocita(int p) {
  if (!st.usb) return false;
  p = constrain(p, 10, 500);
  velocitaManuale = p == 100 ? 0 : p;
  // davanti agli altri: durante la stampa si vede subito (dopo la riga in viaggio)
  accoda("M220 S" + String(p), T_INTERNO, true);
  st.velocita = p;
  aggiungiConsole('>', "M220 S" + String(p));
  return true;
}

bool stampanteFlusso(int p) {
  if (!st.usb) return false;
  p = constrain(p, 10, 300);
  int m = p == 100 ? 0 : p;
  if (m != flussoManuale) {   // scritto solo quando cambia
    flussoManuale = m;
    Preferences n;
    n.begin("stampa", false);
    n.putInt("flusso", m);
    n.end();
  }
  accoda("M221 S" + String(p), T_INTERNO, true);
  st.flusso = p;
  aggiungiConsole('>', "M221 S" + String(p));
  return true;
}

void stampanteEmergenza() {
  coda.clear();
  rimandaDa = 0;
  if (st.usb) scrivi("M112");
  aggiungiConsole('>', "M112");
  inVolo = false;
  st.attesa = "";
}

void stampanteSblocca() {
  if (st.usb) scrivi("M108");
}

void stampanteSvuota() {
  coda.clear();
  rimandaDa = 0;
}

bool stampanteLibera() { return !inVolo && coda.empty() && !rimandaDa; }

void stampanteNumeraDaCapo() {
  prossimoN = 1;
  rimandaDa = 0;
  resendUguali = 0;
  ultimoResend = 0;
  accoda("M110 N0", T_INTERNO);
}

uint32_t stampanteProssimoN() { return prossimoN; }

void stampanteChiediUltimaRiga() {
  st.ultimaRiga = -1;
  accoda("M105", T_NUMERO);
}

bool stampanteLeggiParametri() {
  if (!st.usb) return false;
  accoda("M503", T_CATTURA);
  return true;
}

bool stampanteParametriPronti(String &testo) {
  if (!catturaPronta) return false;
  catturaPronta = false;
  testo = cattura;
  cattura = "";
  return true;
}

int consoleDopo(uint32_t dopo, RigaConsole *out, int max) {
  if (ultimaN > dopo + CONSOLE_RIGHE) dopo = ultimaN - CONSOLE_RIGHE;
  int k = 0;
  for (uint32_t i = dopo + 1; i <= ultimaN && k < max; i++) out[k++] = console[i % CONSOLE_RIGHE];
  return k;
}

uint32_t consoleUltima() { return ultimaN; }

void stampanteRovinaChecksum() { rovina = true; }
