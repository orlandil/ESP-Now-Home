// Stampa di un file dalla microSD (vedi stampa.h).
#include "stampa.h"
#include "stampante.h"
#include "scheda.h"
#include "mappa.h"
#include <SD.h>
#include <Preferences.h>

#define Z_MAX          250.0f   // altezza massima della Ender 3 V3 SE
#define PAUSA_ALZA     10.0f    // mm di cui si alza l'ugello in pausa
#define PAUSA_RITRAI   4.0f     // mm di filo ritratti in pausa (con 1 mm il PETG colava sul pezzo)
// In pausa l'ugello va, alto sopra il pezzo, sul bordo sinistro del piatto (X -2.2 Y 155). Alla ripresa cerca
// nella mappa del piatto (mappa.h) una striscia dove non c'è niente di stampato: ci scende, rispinge il filo, tira
// la striscia (la goccia colata resta lì e la punta si pulisce strisciando), si rialza, torna sopra il punto e
// riscende. Se un posto sicuro non c'è, non scende: spinge il filo in aria, sopra il parcheggio.
#define PARCHEGGIO_X   -2.2f
#define PARCHEGGIO_Y   155.0f
#define SPURGO_LUNGO   30.0f    // mm della striscia che estrudono (poi altri 5 puliscono, MAPPA_STRISCIA)
#define SPURGO_Z       0.3f
#define SPURGO_E       1.5f     // mm di filo nella striscia (30 mm × 0.4 × 0.3)
#define VIAGGIO_RITRAI 0.8f     // ritrazione durante il ritorno sul pezzo
#define BUF_FILE       1024
#define RIPRESA_OGNI   20000    // ms tra due salvataggi del punto raggiunto (NVS)
#define RIPRESA_ATTESA 120000   // dopo il riavvio della S2: tempo massimo per microSD e stampante
#define RIPRESA_RIGHE  60000    // righe massime rilette dopo l'ultimo punto salvato

static StatoStampa s;
static File f;
static uint8_t buf[BUF_FILE];
static size_t bufLung = 0, bufPos = 0;
static bool fineFile = false;
static uint8_t passo = 0;                  // passi della pausa
static float pausaZ = NAN;                 // Z prima della pausa (NAN = non alzato)
static float pausaX = NAN, pausaY = NAN, pausaE = NAN;
static bool parcheggiato = false;          // in pausa l'ugello è andato sul bordo del piatto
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
static String aggiunte[10];                // righe da mandare prima di leggere ancora il file
// Durante il G29 aggiunto da noi l'ugello resta a UGELLO_AZZERA: un M104/M109 più caldo del file prima del G29
// (Creality Print scalda l'ugello mentre aspetta il piatto) si rimanda a dopo, altrimenti cola sul piano mentre misura
static float ugelloDopoG29 = NAN;
static bool limitiDetti = false;   // già scritto in console che M201/M203 del file sono saltati
static bool limitiStampante = true;   // vedi stampaLimitiStampante()
static uint8_t nAggiunte = 0, aggiunta = 0;

// ---- ripresa dopo uno spegnimento della S2 (vedi stampa.h) ----
// Posizione dell'ugello secondo il file, come la conta Marlin (float, coordinate logiche, E che si somma anche
// con M83): NAN = non si sa (dopo G28, G29...). Le temperature sono le ultime chieste dal file.
static float mx = NAN, my = NAN, mz = NAN, me = NAN;
static float ugelloT = NAN, piattoT = NAN;
// Un punto del file: dove si era arrivati e com'era tutto lì
struct Punto {
  bool valido;
  uint32_t offset, righe, n;   // n = numero che avrà la prossima riga mandata
  float x, y, z, e, f, ugello, piatto;
  int32_t m73;
  bool xyzRel, eRel;
};
static Punto conferma = {};   // all'ultima riga chiesta: tutte quelle prima sono state eseguite ("ok")
// Come va nella NVS ("stampa"/"ripresa")
#define RIPRESA_VER 1
struct Ripresa {
  uint8_t ver, pausa, parcheggiato, livella, g29File, xyzRel, eRel, _r;
  int16_t velMan, _r2;
  uint32_t byteTot, offset, righe, secondi, n;
  int32_t stimaSlicer, m73;
  int64_t inizio;
  float x, y, z, e, f, ugello, piatto;
  char file[84];
};
static Ripresa rip;                      // letta all'accensione
static bool ripresaSalvata = false;      // c'è un punto nella NVS
static bool salvaPresto = false;         // salvare al prossimo punto valido (dopo una ripresa)
static unsigned long ripresaMs = 0;
static uint8_t rpPasso = 0;              // FS_RIPRENDE: 0 aspetta, 1 chiede la posizione, 2 cerca la riga
static unsigned long rpDa = 0;
static uint32_t rpPos = 0, rpRighe = 0;
static bool rpSenzaE = false;            // seconda passata: confronta solo X Y Z
static int32_t rpSalta = -1;             // righe da saltare dopo il punto salvato (dal numero di riga)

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
    case FS_RIPRENDE: return "riprende";
    default: return "niente";
  }
}

bool stampaInCorso() {
  return s.fase == FS_STAMPA || s.fase == FS_VA_IN_PAUSA || s.fase == FS_PAUSA || s.fase == FS_FERMA ||
         s.fase == FS_RIPRENDE;
}

static void chiudiFile() {
  if (f) f.close();
  bufLung = bufPos = 0;
}

bool stampaDaRiprendere() {
  Preferences n;
  if (!n.begin("stampa", true)) return false;
  bool c = n.isKey("ripresa");
  n.end();
  return c;
}

static void dimenticaRipresa() {
  mappaDimentica();
  if (!ripresaSalvata) return;
  Preferences n;
  n.begin("stampa", false);
  n.remove("ripresa");
  n.end();
  ripresaSalvata = false;
}

static void errore(const String &perche) {
  if (!stampaInCorso()) return;
  dimenticaRipresa();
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
    if (r[i] == lettera && r[i - 1] == ' ') return strtof(r.c_str() + i + 1, nullptr);   // come Marlin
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
  } else if (c == "M104" || c == "M109") {
    float v = parametro(r, 'S');
    if (!isnan(v)) ugelloT = v;
  } else if (c == "M140" || c == "M190") {
    float v = parametro(r, 'S');
    if (!isnan(v)) piattoT = v;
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

// La posizione dell'ugello dopo questa riga (vedi mx...)
static void modello(const String &r) {
  String c = codice(r);
  float v;
  if (c == "G0" || c == "G1" || c == "G2" || c == "G3") {
    float px = mx, py = my;
    bool estrude = false;
    if (!isnan(v = parametro(r, 'X'))) mx = xyzRelativi ? mx + v : v;
    if (!isnan(v = parametro(r, 'Y'))) my = xyzRelativi ? my + v : v;
    if (!isnan(v = parametro(r, 'Z'))) mz = xyzRelativi ? mz + v : v;
    if (!isnan(v = parametro(r, 'E'))) {
      estrude = eRelativo ? v > 0 : isnan(me) || v > me;
      me = eRelativo ? me + v : v;
    }
    // filo sul piatto: lo segna nella mappa (un arco G2/G3 come la sua corda, il margine copre la pancia)
    if (estrude) mappaSegna(px, py, mx, my, mz);
  } else if (c == "G92") {
    bool qualcuno = false;
    if (!isnan(v = parametro(r, 'X'))) mx = v, qualcuno = true;
    if (!isnan(v = parametro(r, 'Y'))) my = v, qualcuno = true;
    if (!isnan(v = parametro(r, 'Z'))) mz = v, qualcuno = true;
    if (!isnan(v = parametro(r, 'E'))) me = v, qualcuno = true;
    if (!qualcuno) mx = my = mz = me = NAN;
  } else if (c == "G28") {
    String u = r;
    u.toUpperCase();
    bool x = u.indexOf(" X") >= 0, y = u.indexOf(" Y") >= 0, z = u.indexOf(" Z") >= 0;
    if (!x && !y && !z) x = y = z = true;
    if (x) mx = NAN;
    if (y) my = NAN;
    if (z) mz = NAN;
  } else if (c == "G29" || c == "G26" || c == "G27" || c == "G34" || c == "G35" || c == "M48" || c == "G12") {
    mx = my = mz = NAN;   // si muovono da soli: dove finiscono non si sa
  }
}

static Punto puntoOra() {
  return {true, s.byteLetti, s.righe, stampanteProssimoN(), mx, my, mz, me, ultimaF, ugelloT, piattoT, m73Manca, xyzRelativi, eRelativo};
}

static void salvaRipresa(const Punto &p, bool pausa) {
  Ripresa r = {};
  r.ver = RIPRESA_VER;
  r.pausa = pausa;
  r.parcheggiato = parcheggiato;
  r.livella = s.livella;
  r.g29File = s.g29NelFile;
  r.xyzRel = p.xyzRel;
  r.eRel = p.eRel;
  r.velMan = stampanteVelocitaManuale();
  r.byteTot = s.byteTot;
  r.offset = p.offset;
  r.righe = p.righe;
  r.n = p.n;
  r.secondi = s.secondi;
  r.stimaSlicer = s.stimaSlicer;
  r.m73 = p.m73;
  r.inizio = s.inizio;
  r.x = p.x;
  r.y = p.y;
  r.z = p.z;
  r.e = p.e;
  r.f = p.f;
  r.ugello = p.ugello;
  r.piatto = p.piatto;
  strlcpy(r.file, s.file.c_str(), sizeof(r.file));
  mappaSalva();
  Preferences n;
  n.begin("stampa", false);
  n.putBytes("ripresa", &r, sizeof(r));
  n.end();
  ripresaSalvata = true;
  ripresaMs = millis();
}

static String mm(float v) { return String(v, 3); }

// Il G29 aggiunto da noi lascia l'ugello sull'ultimo punto misurato, ma il file continua da dove l'aveva messo lui
// (Creality Print: X-2.1 Y20 Z0.28, poi "Draw the first line" con E15): senza tornarci la prima linea di spurgo
// partirebbe da lì estrudendo in diagonale sul piano. Quindi dopo il G29: su, sopra il punto del file, giù alla sua
// Z, poi l'ugello alla temperatura del file (con M109: lì cola come senza G29, sull'inizio dello spurgo). g29Primo: il G29 va tra le aggiunte (altrimenti lo manda chi chiama);
// poi = una riga del file da mandare alla fine.
static void dopoG29(bool g29Primo, const String &poi) {
  nAggiunte = aggiunta = 0;
  if (g29Primo) aggiunte[nAggiunte++] = "G29";
  bool xy = !isnan(mx) && !isnan(my);
  if (xy || !isnan(mz)) {
    if (xyzRelativi) aggiunte[nAggiunte++] = "G90";
    aggiunte[nAggiunte++] = "G1 Z" + mm(isnan(mz) || mz < 5 ? 5 : mz) + " F3000";
    if (xy) aggiunte[nAggiunte++] = "G1 X" + mm(mx) + " Y" + mm(my) + " F5000";
    if (!isnan(mz) && mz < 5) aggiunte[nAggiunte++] = "G1 Z" + mm(mz) + " F3000";
    if (xyzRelativi) {
      aggiunte[nAggiunte++] = "G91";                    // in Marlin rimette relativo anche E
      if (!eRelativo) aggiunte[nAggiunte++] = "M82";
    }
  }
  // aspettando (M109): se il file non lo fa, la riga dopo estruderebbe con l'ugello a 150 °C (Marlin la rifiuta)
  if (!isnan(ugelloDopoG29)) aggiunte[nAggiunte++] = "M109 S" + String((int)lroundf(ugelloDopoG29));
  ugelloDopoG29 = NAN;
  if (poi.length()) aggiunte[nAggiunte++] = poi;
}

// Fornisce a stampante.cpp la prossima riga da mandare
static bool fornisciRiga(String &riga) {
  if (s.fase != FS_STAMPA || !f) return false;
  if (aggiunta < nAggiunte) {   // righe nostre (livellamento) prima del resto del file
    riga = aggiunte[aggiunta++];
    s.righe++;
    return true;
  }
  if (fineFile) return false;
  // le righe chieste prima sono tutte eseguite: questo è un punto da cui si può riprendere
  conferma = puntoOra();
  conferma.valido = g29Stato == 0 && ugelloPronto;
  String r;
  while (leggiRiga(r)) {
    int c = r.indexOf(';');
    if (c >= 0) r = r.substring(0, c);
    r.trim();
    if (!r.length() || r[0] == '(') continue;
    if (!segui(r)) continue;
    if (!s.livella && codice(r) == "G29") r = "M420 S1";   // niente livellamento: la mesh salvata
    if (stampanteVelocitaManuale() && codice(r) == "M220")   // vale la velocità scelta a mano (anche M220 B/R)
      r = "M220 S" + String(stampanteVelocitaManuale());
    if (stampanteFlussoManuale() && codice(r) == "M221")     // vale il flusso scelto a mano
      r = "M221 S" + String(stampanteFlussoManuale());
    // Limiti della macchina (accelerazioni e velocità massime per asse): valgono quelli salvati nella stampante
    // (Parametri della pagina). Creality Print mette "M201 X5000 Y5000" e "M203 X500 Y500 Z30 E100" all'inizio di
    // ogni file: senza saltarli, un valore cambiato dall'utente varrebbe solo fino alla stampa successiva.
    if (limitiStampante && (codice(r) == "M201" || codice(r) == "M203")) {
      if (!limitiDetti) consoleScrivi("limiti del file ignorati (" + r + "): valgono quelli della stampante");
      limitiDetti = true;
      continue;
    }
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
    if (g29Stato) {   // ugello più caldo chiesto dal file prima del G29: a UGELLO_AZZERA fino a dopo
      String c = codice(r);
      float t = parametro(r, 'S');
      if ((c == "M104" || c == "M109") && !isnan(t) && t > UGELLO_AZZERA) {
        ugelloDopoG29 = t;
        r = c + " S" + String(UGELLO_AZZERA);
      }
    }
    if (g29Stato == 1 && g28ConZ(r)) g29Stato = 2;
    else if (g29Stato == 2) {
      String c = codice(r);
      bool estrude = (c == "G0" || c == "G1" || c == "G2" || c == "G3") && !isnan(parametro(r, 'E')) && parametro(r, 'E') > 0;
      if (c == "M190") {            // piatto in temperatura: si livella subito dopo
        g29Stato = 0;
        dopoG29(true, "");
      } else if (estrude) {         // il file non aspetta il piatto: G29 prima di estrudere, poi questa riga
        g29Stato = 0;
        dopoG29(false, r);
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

static bool fornisci(String &riga) {
  if (!fornisciRiga(riga)) return false;
  modello(riga);
  return true;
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

bool stampaLimitiStampante() { return limitiStampante; }

void stampaImpostaLimiti(bool v) {
  if (v == limitiStampante) return;
  limitiStampante = v;
  Preferences n;
  n.begin("stampa", false);
  n.putBool("limiti", v);
  n.end();
}

void stampaAvvia() {
  {
    Preferences n;
    n.begin("stampa", true);
    limitiStampante = n.getBool("limiti", true);
    n.end();
  }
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
  // la S2 si è spenta durante una stampa?
  Preferences n;
  bool c = false;
  if (n.begin("stampa", true)) {
    c = n.getBytesLength("ripresa") == sizeof(Ripresa) && n.getBytes("ripresa", &rip, sizeof(rip)) == sizeof(rip);
    n.end();
  }
  if (!c) return;
  ripresaSalvata = true;
  rip.file[sizeof(rip.file) - 1] = 0;
  if (rip.ver != RIPRESA_VER) {
    dimenticaRipresa();
    return;
  }
  s = StatoStampa();
  s.file = rip.file;
  s.byteTot = rip.byteTot;
  s.byteLetti = rip.offset;
  s.righe = rip.righe;
  s.livella = rip.livella;
  s.g29NelFile = rip.g29File;
  s.stimaSlicer = rip.stimaSlicer;
  s.inizio = rip.inizio;
  s.secondi = rip.secondi;
  m73Manca = rip.m73;
  ultimoGiro = millis();
  inizioMs = ultimoGiro - rip.secondi * 1000UL;   // il tempo trascorso continua (senza quello da spenta)
  tempoPause = riscaldoMs = 0;
  rpPasso = 0;
  rpDa = ultimoGiro;
  s.fase = FS_RIPRENDE;
  consoleScrivi("la S2 si è spenta mentre stampava " + s.file + ": provo a riprendere");
  if (!mappaCarica()) consoleScrivi("la mappa del piatto non c'è: alla ripresa lo spurgo si fa in aria");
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
  dimenticaRipresa();
  s = StatoStampa();
  s.file = n;
  s.byteTot = f.size();
  s.livella = livella;
  s.stimaSlicer = stimaSlicer();
  nAggiunte = aggiunta = 0;
  g29Stato = 0;
  ugelloPronto = false;
  ugelloDopoG29 = NAN;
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
  pausaZ = pausaX = pausaY = pausaE = NAN;
  parcheggiato = false;
  xyzRelativi = eRelativo = false;
  ultimaF = NAN;
  m73Manca = -1;
  mx = my = mz = me = ugelloT = piattoT = NAN;
  mappaAzzera();
  conferma.valido = salvaPresto = false;
  inizioMs = ultimoGiro = millis();
  tempoPause = riscaldoMs = 0;
  stampanteNumeraDaCapo();
  stampanteVelocitaManualeAzzera();   // la velocità a mano vale solo per la stampa in cui la si sceglie
  if (stampanteFlussoManuale()) stampanteFlusso(stampanteFlussoManuale());   // il flusso a mano vale per ogni stampa
  limitiDetti = false;
  // i parametri salvati nella stampante (Parametri della pagina): una stampa fatta prima, o un comando dalla console,
  // può aver lasciato altri limiti in uso
  if (limitiStampante) stampanteInterno("M501");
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

// Ugello su di PAUSA_ALZA e sul bordo sinistro del piatto (il filo va ritratto prima)
static void parcheggia(float z) {
  stampanteInterno("G90");
  stampanteInterno("G1 Z" + fmt(min(z + PAUSA_ALZA, Z_MAX)) + " F600");
  stampanteInterno("G1 X" + fmt(PARCHEGGIO_X) + " Y" + fmt(PARCHEGGIO_Y) + " F6000");
  parcheggiato = true;
}

// Dal parcheggio torna sul pezzo (pausaX/Y/Z) strisciando sul piatto; rimette i modi del file.
// spintaIn = mm di filo spinti in più perché prima non era stato ritratto (per il conto della E)
static void tornaSulPezzo(float spintaIn) {
  float su = min(pausaZ + PAUSA_ALZA, Z_MAX);
  float x0, y0, x1, y1;
  stampanteInterno("G90");
  stampanteInterno("M83");
  if (mappaSpurgo(x0, y0, x1, y1)) {
    float k = SPURGO_LUNGO / MAPPA_STRISCIA;
    consoleScrivi("spurgo da X" + fmt(x0) + " Y" + fmt(y0) + " a X" + fmt(x1) + " Y" + fmt(y1) + ": lì il piatto è libero");
    stampanteInterno("G1 X" + fmt(x0) + " Y" + fmt(y0) + " F6000");          // in alto, sopra il posto libero
    stampanteInterno("G1 Z" + fmt(SPURGO_Z) + " F600");                       // giù sul piatto
    stampanteInterno("G1 E" + fmt(PAUSA_RITRAI) + " F1800");                  // rispinge il filo: la goccia resta qui
    stampanteInterno("G1 X" + fmt(x0 + (x1 - x0) * k) + " Y" + fmt(y0 + (y1 - y0) * k) + " E" + fmt(SPURGO_E) + " F1200");   // striscia
    stampanteInterno("G1 X" + fmt(x1) + " Y" + fmt(y1) + " F3000");          // pulisce la punta
    mappaSegna(x0, y0, x1, y1, SPURGO_Z);   // filo basso: la prossima striscia non va qui sopra, ma accanto sì
  } else {
    consoleScrivi("sul piatto non c'è un posto sicuro per lo spurgo: lo faccio in aria");
    stampanteInterno("G1 E" + fmt(PAUSA_RITRAI) + " F1800");
    stampanteInterno("G1 E" + fmt(SPURGO_E) + " F300");
  }
  stampanteInterno("G1 E-" + fmt(VIAGGIO_RITRAI) + " F2400");
  stampanteInterno("G1 Z" + fmt(su) + " F600");
  stampanteInterno("G1 X" + fmt(pausaX) + " Y" + fmt(pausaY) + " F6000");   // sopra il punto di prima
  stampanteInterno("G1 Z" + fmt(pausaZ) + " F600");
  stampanteInterno("G1 E" + fmt(VIAGGIO_RITRAI) + " F2400");
  // con la E assoluta del file lo spurgo ha spostato il contatore: si rimette quello di prima della pausa
  if (!eRelativo && !isnan(pausaE)) stampanteInterno("G92 E" + String(pausaE, 4));
  // dove è adesso per Marlin (con M83 la E si è sommata: -ritratto +rispinto +striscia)
  mx = pausaX;
  my = pausaY;
  mz = pausaZ;
  me = eRelativo ? pausaE + SPURGO_E + spintaIn : pausaE;
  parcheggiato = false;
  rimettiModi();
  if (!isnan(ultimaF)) stampanteInterno("G1 F" + String((int)ultimaF));
}

String stampaRiprendi() {
  if (s.fase != FS_PAUSA) return "Non è in pausa";
  if (parcheggiato) {
    tornaSulPezzo(0);
  } else {
    stampanteInterno("G90");
    stampanteInterno("M83");
    if (!isnan(pausaZ)) stampanteInterno("G1 Z" + fmt(pausaZ) + " F600");
    stampanteInterno("G1 E" + fmt(PAUSA_RITRAI) + " F2400");
    if (!eRelativo && !isnan(pausaE)) stampanteInterno("G92 E" + String(pausaE, 4));
    rimettiModi();
    if (!isnan(ultimaF)) stampanteInterno("G1 F" + String((int)ultimaF));
  }
  // il punto della pausa resta salvato finché le righe del file non ripartono: poi uno nuovo subito
  conferma.valido = false;
  salvaPresto = true;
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
  dimenticaRipresa();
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
    dimenticaRipresa();
    chiudiFile();
    s.fase = FS_ERRORE;
    s.errore = "stop d'emergenza: spegni e riaccendi la stampante";
    fineMs = millis();
  }
}

// ---- ripresa dopo uno spegnimento della S2 ----

// M114 dà due decimali: la differenza è al massimo 0,005
static bool vicino(float a, float b, float tolleranza = 0.006f) { return fabsf(a - b) <= tolleranza; }   // NAN: no

// La posizione seguita sul file è quella dove la stampante dice di essere?
static bool coincide(const StatoStampante &p) {
  if (!vicino(mx, p.x) || !vicino(my, p.y) || !vicino(mz, p.z)) return false;
  return rpSenzaE || isnan(me) || isnan(p.e) || vicino(me, p.e);
}

// Rimette il file e lo stato al punto salvato; false se il file non va
static bool tornaAlPunto() {
  chiudiFile();
  f = SD.open("/" + s.file, FILE_READ);
  if (!f || f.size() != s.byteTot || !f.seek(rip.offset)) return false;
  bufLung = bufPos = 0;
  fineFile = false;
  s.byteLetti = rip.offset;
  s.righe = rip.righe;
  mx = rip.x;
  my = rip.y;
  mz = rip.z;
  me = rip.e;
  ultimaF = rip.f;
  ugelloT = rip.ugello;
  piattoT = rip.piatto;
  m73Manca = rip.m73;
  xyzRelativi = rip.xyzRel;
  eRelativo = rip.eRel;
  rpRighe = 0;
  return true;
}

static void riprendiPoll(unsigned long ora) {
  const StatoStampante &p = stampante();
  if (rpPasso == 0) {   // aspetta microSD e stampante (M115, M220... già passati)
    if (scheda().ok && p.risponde && p.velocita >= 0 && stampanteLibera()) {
      stampanteChiediUltimaRiga();   // fin dove era arrivata, al numero di riga
      stampanteNumeraDaCapo();       // poi i numeri ripartono da capo
      stampanteInterno("M400");
      stampanteInterno("M114");
      rpPos = p.posizioni;
      rpPasso = 1;
    } else if (ora - rpDa > RIPRESA_ATTESA) {
      errore(!scheda().ok ? "dopo il riavvio della S2 la microSD non è pronta"
                          : "dopo il riavvio della S2 la stampante non risponde");
    }
    return;
  }
  if (rpPasso == 1) {
    if (!stampanteLibera()) return;
    if (p.posizioni == rpPos || isnan(p.x) || isnan(p.y) || isnan(p.z)) {
      errore("la stampante non dice dov'è l'ugello");
      return;
    }
    if (!tornaAlPunto()) {
      errore("il file in stampa non c'è più o è cambiato");
      return;
    }
    nAggiunte = aggiunta = 0;
    g29Stato = 0;
    ugelloPronto = true;
    conferma.valido = false;
    if (rip.velMan) stampanteVelocita(rip.velMan);
    consoleScrivi("l'ugello è a X" + fmt(p.x) + " Y" + fmt(p.y) + " Z" + fmt(p.z) + " E" + fmt(p.e));
    if (rip.pausa) {   // era in pausa: deve essere ancora lì
      pausaX = rip.x;
      pausaY = rip.y;
      pausaZ = rip.z;
      pausaE = rip.e;
      parcheggiato = rip.parcheggiato;
      float su = min(rip.z + PAUSA_ALZA, Z_MAX);
      bool fermo = parcheggiato ? vicino(p.x, PARCHEGGIO_X, 0.05f) && vicino(p.y, PARCHEGGIO_Y, 0.05f) && vicino(p.z, su, 0.05f)
                                : vicino(p.x, rip.x, 0.05f) && vicino(p.y, rip.y, 0.05f);
      if (!fermo) {
        errore("non si riprende: la stampante si è riavviata anche lei o l'ugello è stato spostato");
        return;
      }
      s.fase = FS_PAUSA;
      pausaDa = ora;
      consoleScrivi("era in pausa: resta in pausa");
      return;
    }
    rpSenzaE = false;
    rpSalta = -1;
    if (p.ultimaRiga >= 0) {   // la stampante ha detto l'ultima riga ricevuta: si salta esattamente lì
      if ((uint32_t)p.ultimaRiga + 1 < rip.n) {
        errore("non si riprende: la stampante si è riavviata anche lei");
        return;
      }
      rpSalta = p.ultimaRiga + 1 - rip.n;
      consoleScrivi("la stampante ha ricevuto fino alla riga N" + String(p.ultimaRiga) + ": " + String(rpSalta) +
                    " righe dopo l'ultimo punto salvato");
    } else {
      consoleScrivi("la stampante non dice l'ultima riga ricevuta: cerco il punto dalla posizione");
    }
    rpPasso = 2;
  }
  if (rpPasso == 2) {   // rilegge il file dal punto salvato: fino alla riga detta dalla stampante o alla posizione
    for (int k = 0; k < 300; k++) {
      if (rpSalta >= 0 ? (int32_t)rpRighe == rpSalta : coincide(p)) {
        rpPasso = 3;
        break;
      }
      String r;
      if (!leggiRiga(r) || rpRighe >= RIPRESA_RIGHE) {
        if (s.fase != FS_RIPRENDE) return;   // errore di lettura
        if (rpSalta >= 0) {
          errore("non si riprende: il file finisce prima della riga detta dalla stampante");
          return;
        }
        if (!rpSenzaE && !isnan(p.e)) {
          // con la E non torna: forse la conta diversamente; si riprova con X Y Z soltanto
          consoleScrivi("con la E non trovo il punto: riprovo solo con X Y Z");
          rpSenzaE = true;
          if (tornaAlPunto()) return;
        }
        errore("non si riprende: la stampante si è riavviata anche lei o l'ugello è stato spostato");
        return;
      }
      int c = r.indexOf(';');
      if (c >= 0) r = r.substring(0, c);
      r.trim();
      if (!r.length() || r[0] == '(') continue;
      if (!s.livella && codice(r) == "G29") r = "M420 S1";
      bool manda = segui(r);   // (gli M73 non si mandano e non hanno numero)
      modello(r);
      if (!manda) continue;
      s.righe++;
      rpRighe++;
    }
    if (rpPasso != 3) return;
    // con il numero di riga la posizione fa da controllo: se non torna, qualcosa ha mosso l'ugello
    if (rpSalta >= 0 && !isnan(mx) && !isnan(my) && !isnan(mz) &&
        (!vicino(mx, p.x, 0.05f) || !vicino(my, p.y, 0.05f) || !vicino(mz, p.z, 0.05f))) {
      errore("non si riprende: l'ugello non è dove dovrebbe (X" + fmt(mx) + " Y" + fmt(my) + " Z" + fmt(mz) + ")");
      return;
    }
    if (rpSalta >= 0 && !isnan(me) && !isnan(p.e) && !vicino(me, p.e, 0.05f))
      consoleScrivi("la E della stampante (" + fmt(p.e) + ") non è quella del file (" + fmt(me) + "): uso la sua");
  }
  // trovato: di qui in poi come alla fine di una pausa, tornando dove l'ugello è adesso
  pausaX = p.x;
  pausaY = p.y;
  pausaZ = p.z;
  pausaE = isnan(p.e) ? me : p.e;   // la E vera di Marlin, per il conto dopo lo spurgo
  consoleScrivi("riparto dalla riga " + String(s.righe + 1) + " del file");
  if (!isnan(ugelloT) && ugelloT >= UGELLO_AZZERA) {   // (a ugello spento dal file non c'è niente da pulire)
    bool scaldaU = isnan(p.ugelloObj) || p.ugelloObj < ugelloT - 1;   // la stampante ha spento da sola?
    bool scaldaP = !isnan(piattoT) && piattoT > 0 && (isnan(p.piattoObj) || p.piattoObj < piattoT - 1);
    stampanteInterno("M83");
    if (!scaldaU) stampanteInterno("G1 E-" + fmt(PAUSA_RITRAI) + " F2400");   // a freddo Marlin non estrude
    parcheggia(pausaZ);
    if (scaldaP) stampanteInterno("M140 S" + String((int)piattoT));
    if (scaldaU) stampanteInterno("M104 S" + String((int)ugelloT));
    if (scaldaP) stampanteInterno("M190 S" + String((int)piattoT));
    if (scaldaU) stampanteInterno("M109 S" + String((int)ugelloT));
    tornaSulPezzo(scaldaU ? PAUSA_RITRAI : 0);
  }
  salvaPresto = true;
  s.fase = FS_STAMPA;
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
      pausaX = p.x;
      pausaY = p.y;
      pausaE = p.e;
      mx = pausaX;   // la posizione vera vale più di quella seguita sul file
      my = pausaY;
      mz = pausaZ;
      me = pausaE;
      parcheggiato = false;
      stampanteInterno("M83");
      stampanteInterno("G1 E-" + fmt(PAUSA_RITRAI) + " F2400");
      if (!isnan(pausaZ)) {
        if (!isnan(pausaX) && !isnan(pausaY)) {
          parcheggia(pausaZ);
        } else {
          stampanteInterno("G90");
          stampanteInterno("G1 Z" + fmt(min(pausaZ + PAUSA_ALZA, Z_MAX)) + " F600");
        }
      } else {
        consoleScrivi("posizione non letta: l'ugello resta dov'è");
      }
      rimettiModi();
      passo = 2;
    } else {
      s.fase = FS_PAUSA;
      pausaDa = ora;
      consoleScrivi("in pausa");
      // se la S2 si spegne adesso, alla riaccensione resta in pausa
      Punto pp = puntoOra();
      pp.x = pausaX;
      pp.y = pausaY;
      pp.z = pausaZ;
      pp.e = pausaE;
      salvaRipresa(pp, true);
    }
  }
  if (s.fase == FS_RIPRENDE) riprendiPoll(ora);
  if (s.fase == FS_FERMA && stampanteLibera()) {
    dimenticaRipresa();
    s.fase = FS_FERMATA;
    fineMs = ora;
  }
  if (s.fase == FS_STAMPA && fineFile && stampanteLibera()) {
    chiudiFile();
    dimenticaRipresa();
    s.fase = FS_FINITA;
    fineMs = ora;
    consoleScrivi("stampa finita");
  }

  // il punto raggiunto, ogni RIPRESA_OGNI (solo se è andata avanti)
  if (s.fase == FS_STAMPA && conferma.valido &&
      (salvaPresto || (ora - ripresaMs > RIPRESA_OGNI && (!ripresaSalvata || conferma.offset != rip.offset)))) {
    salvaRipresa(conferma, false);
    rip.offset = conferma.offset;
    salvaPresto = false;
  }

  // tempi
  if (stampaInCorso()) {
    unsigned long pause = tempoPause + (s.fase == FS_PAUSA ? ora - pausaDa : 0);
    s.secondi = (ora - inizioMs - pause) / 1000;
    // il riscaldamento non dice niente sul ritmo della stampa
    if (p.attesa == "M109" || p.attesa == "M190" || p.attesa == "M191") riscaldoMs += dt;
    float frazione = s.byteTot ? (float)s.byteLetti / s.byteTot : 0;
    uint32_t netti = s.secondi > riscaldoMs / 1000 ? s.secondi - riscaldoMs / 1000 : 0;
    // i tempi dello slicer valgono al 100 %: con la velocità cambiata a mano si scalano (non è esatto: il
    // riscaldamento e le accelerazioni non cambiano, ma segue subito la manopola / il − +)
    float scala = p.velocita > 0 ? 100.0f / p.velocita : 1.0f;
    if (m73Manca >= 0) s.manca = (int32_t)(m73Manca * scala);
    else if (frazione >= 0.1f && netti > 60) s.manca = (int32_t)(netti * (1 - frazione) / frazione);
    else if (s.stimaSlicer > 0) s.manca = (int32_t)(s.stimaSlicer * (1 - frazione) * scala);
    else if (frazione >= 0.02f && netti > 60) s.manca = (int32_t)(netti * (1 - frazione) / frazione);
    else s.manca = -1;
  } else if (s.fase == FS_FINITA || s.fase == FS_FERMATA || s.fase == FS_ERRORE) {
    s.manca = s.fase == FS_FINITA ? 0 : -1;
  }
}
