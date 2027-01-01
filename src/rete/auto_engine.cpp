// ESP rete — motore delle automazioni: funzioni di auto_api.h e chiamata periodica di automazioni().
//
// Protezione: il ciclo principale ha il watchdog (5 s, enableLoopWDT in main.cpp). Se l'ESP rete si riavvia
// per un crash o per il watchdog 3 volte di fila, le automazioni restano spente (tutto il resto funziona,
// OTA compresa) finché non si carica un firmware nuovo. Il conteggio sta in memoria RTC (RTC_NOINIT):
// sopravvive ai riavvii, si azzera togliendo corrente.
#include "auto_api.h"
#include "core.h"
#include "casa.h"
#include "auto_script.h"
#include "regole.h"
#include "enh_bridge.h"
#include "storico.h"
#include "liste.h"
#include <esp_system.h>
#include <Preferences.h>
#include <esp_attr.h>
#include <stdarg.h>
#include <time.h>

#define AUTO_PERIOD_MS  100
#define MAX_EDGES       256
#define MAX_TIMERS      16
#define MAX_UNKNOWN     8
#define MAX_CH          8
#define RESEND_MS       5000     // comando non ancora confermato: non si rimanda prima di 5 s
#define AVVISO_SAME_MS  60000
#define CRASH_MAGIC     0x41555431  // "AUT1"
#define CRASH_LIMIT     3
#define CRASH_CLEAR_MS  120000      // dopo 2 minuti senza problemi il conteggio si azzera

RTC_NOINIT_ATTR static uint32_t crashMagic;
RTC_NOINIT_ATTR static uint32_t crashCount;

static bool enabled = true;
static bool pausa = false;   // messe in pausa dalla pagina: automazioni() e lo script non girano
static uint32_t lastRun = 0;

// ============================================================
// Dispositivi per nome
// ============================================================
static char unknownNames[MAX_UNKNOWN][NAME_LEN];
static int nUnknown = 0;

static int find(const char* name) {
  if (!name) return -1;
  for (int i = 0; i < MAX_PEERS; i++)
    if (nodes[i].id && !strcmp(nodes[i].name, name)) return i;
  for (int k = 0; k < nUnknown; k++)
    if (!strcmp(unknownNames[k], name)) return -1;
  if (nUnknown < MAX_UNKNOWN) {
    strlcpy(unknownNames[nUnknown++], name, NAME_LEN);
    notify(true, "Automazioni: nessun dispositivo si chiama \"%s\"", name);
  }
  return -1;
}

// ============================================================
// Letture
// ============================================================
static float misura(const char* n, uint8_t kind) {
  int i = find(n);
  return i >= 0 && rt[i].online ? nodeMeasure(i, kind) : NAN;
}
float temperatura(const char* n) { return misura(n, M_TEMP); }
float umidita(const char* n) { return misura(n, M_HUM); }
float pressione(const char* n) { return misura(n, M_PRESS); }
float luce(const char* n) { return misura(n, M_LUX); }
float co2(const char* n) { return misura(n, M_CO2); }
float rumore(const char* n) { return misura(n, M_SOUND); }
float rumore_picco(const char* n) { return misura(n, M_SOUND_PEAK); }
float aria(const char* n) { return misura(n, M_GAS); }
float potenza(const char* n) { return misura(n, M_POWER); }
float energia(const char* n) { return misura(n, M_ENERGY); }
float corrente(const char* n) { return misura(n, M_CURRENT); }
float tensione(const char* n) { return misura(n, M_VOLTAGE); }
float temperatura_sonda(const char* n) { return misura(n, M_TEMP2); }
float batteria(const char* n) {
  int i = find(n);
  return i >= 0 && rt[i].batt_mV ? rt[i].batt_mV / 1000.0f : NAN;
}
bool acceso(const char* n, int ch) {
  int i = find(n);
  if (i >= 0 && nodes[i].type == NODE_THERMO) return rt[i].online && rt[i].hasThermo && ch == 0 && rt[i].thermo.on;
  return i >= 0 && rt[i].online && rt[i].hasRelay && ch >= 0 && ch < rt[i].relay.channels &&
         ((rt[i].relay.mask >> ch) & 1);
}
bool spento(const char* n, int ch) {
  int i = find(n);
  if (i >= 0 && nodes[i].type == NODE_THERMO) return rt[i].online && rt[i].hasThermo && ch == 0 && !rt[i].thermo.on;
  return i >= 0 && rt[i].online && rt[i].hasRelay && ch >= 0 && ch < rt[i].relay.channels &&
         !((rt[i].relay.mask >> ch) & 1);
}
bool chiuso(const char* n) {
  int i = find(n);
  return i >= 0 && nodes[i].type == NODE_CONTACT && rt[i].online && rt[i].hasBin && !rt[i].active;
}
bool aperto(const char* n) {
  int i = find(n);
  return i >= 0 && nodes[i].type == NODE_CONTACT && rt[i].online && rt[i].hasBin && rt[i].active;
}
bool movimento(const char* n) {
  int i = find(n);
  return i >= 0 && (nodes[i].type == NODE_PIR || nodes[i].type == NODE_CAMERA) && rt[i].online && rt[i].hasBin &&
         rt[i].active;
}
bool online(const char* n) {
  int i = find(n);
  return i >= 0 && rt[i].online;
}
long da_quanto(const char* n) {
  int i = find(n);
  return i >= 0 && rt[i].hasBin ? (long)((millis() - rt[i].changedAt) / 1000) : -1;
}

// ============================================================
// Comandi
// ============================================================
static struct { bool valid, on; uint32_t at; } pend[MAX_PEERS][MAX_CH];
static struct { uint16_t id; uint8_t ch; uint32_t until; } timers[MAX_TIMERS];

static bool relayOk(int i, int ch) {
  if ((nodes[i].type != NODE_RELAY && nodes[i].type != NODE_THERMO) || ch < 0 || ch >= nodes[i].channels || ch >= MAX_CH) {
    static uint16_t warned = 0;
    if (warned != nodes[i].id) {
      warned = nodes[i].id;
      notify(true, "Automazioni: \"%s\" non è un relè (o non ha il canale %d)", nodes[i].name, ch);
    }
    return false;
  }
  return true;
}

static void want(int i, int ch, bool on) {
  if (!relayOk(i, ch) || !rt[i].online) return;
  // termostato: accendi = automatico, spegni = spento (il relè lo decide lui)
  bool now = nodes[i].type == NODE_THERMO ? rt[i].hasThermo && rt[i].thermo.mode != TM_OFF
                                          : rt[i].hasRelay && ((rt[i].relay.mask >> ch) & 1);
  if ((nodes[i].type == NODE_THERMO ? rt[i].hasThermo : rt[i].hasRelay) && now == on) {
    pend[i][ch].valid = false;
    return;
  }
  auto& p = pend[i][ch];
  if (p.valid && p.on == on && millis() - p.at < RESEND_MS) return;
  nodeSet(i, ch, on);
  p.valid = true;
  p.on = on;
  p.at = millis();
}

void accendi(const char* n, int ch) {
  int i = find(n);
  if (i >= 0) want(i, ch, true);
}
void spegni(const char* n, int ch) {
  int i = find(n);
  if (i >= 0) want(i, ch, false);
}
void commuta(const char* n, int ch) {
  int i = find(n);
  if (i >= 0 && relayOk(i, ch) && rt[i].online) nodeToggle(i, ch);
}

// ---------------- Motore ----------------
static struct { bool valid; uint8_t pct; uint32_t at; } mpend[MAX_PEERS];
static bool motorOkAuto(int i) {
  if (nodes[i].type == NODE_MOTOR) return true;
  static uint16_t warned = 0;
  if (warned != nodes[i].id) { warned = nodes[i].id; notify(true, "Automazioni: \"%s\" non è un motore", nodes[i].name); }
  return false;
}
void muovi(const char* n, int pct) {
  int i = find(n);
  if (i < 0 || !motorOkAuto(i) || !rt[i].online) return;
  pct = constrain(pct, 0, 100);
  const MotorState& m = rt[i].motor;
  if (rt[i].hasMotor && (m.moving ? m.target : m.pct) == pct) { mpend[i].valid = false; return; }   // già lì o ci sta andando
  auto& p = mpend[i];
  if (p.valid && p.pct == pct && millis() - p.at < RESEND_MS) return;
  nodeMove(i, pct);
  p = {true, (uint8_t)pct, millis()};
}
void ferma(const char* n) {
  int i = find(n);
  if (i >= 0 && motorOkAuto(i) && rt[i].online && rt[i].hasMotor && rt[i].motor.moving) nodeStop(i);
}
float posizione(const char* n) {
  int i = find(n);
  return i >= 0 && rt[i].online && rt[i].hasMotor ? rt[i].motor.pct : NAN;
}
bool in_movimento(const char* n) {
  int i = find(n);
  return i >= 0 && rt[i].online && rt[i].hasMotor && rt[i].motor.moving;
}

// ---------------- Stampante 3D ----------------
static bool stampaVista(int i) { return i >= 0 && nodes[i].type == NODE_PRINTER && rt[i].online && rt[i].hasPrinter; }
bool stampa_in_corso(const char* n) {
  int i = find(n);
  return stampaVista(i) && printerInCorso(rt[i].printer.fase);
}
float stampa_percentuale(const char* n) {
  int i = find(n);
  return stampaVista(i) && printerInCorso(rt[i].printer.fase) ? rt[i].printer.pct / 10.0f : NAN;
}
float stampa_manca(const char* n) {
  int i = find(n);
  return stampaVista(i) && printerInCorso(rt[i].printer.fase) && rt[i].printer.manca >= 0 ? rt[i].printer.manca / 60.0f : NAN;
}

// ---------------- Termostato ----------------
static struct { bool valid; int16_t c10; uint32_t at; } tpend[MAX_PEERS];
static bool thermoOkAuto(int i) {
  if (nodes[i].type == NODE_THERMO) return true;
  static uint16_t warned = 0;
  if (warned != nodes[i].id) { warned = nodes[i].id; notify(true, "Automazioni: \"%s\" non è un termostato", nodes[i].name); }
  return false;
}
void imposta_soglia(const char* n, float gradi) {
  int i = find(n);
  if (i < 0 || !thermoOkAuto(i) || !rt[i].online || isnan(gradi)) return;
  int16_t c10 = lroundf(constrain(gradi, -20.0f, 90.0f) * 10);
  if (rt[i].hasThermo && rt[i].thermo.set_c10 == c10) { tpend[i].valid = false; return; }   // è già quella
  auto& p = tpend[i];
  if (p.valid && p.c10 == c10 && millis() - p.at < RESEND_MS) return;
  nodeSetpoint(i, c10 / 10.0f);
  p = {true, c10, millis()};
}
float soglia(const char* n) {
  int i = find(n);
  return i >= 0 && nodes[i].type == NODE_THERMO && rt[i].online && rt[i].hasThermo ? rt[i].thermo.set_c10 / 10.0f : NAN;
}

void accendi_per(const char* n, uint32_t secondi, int ch) {
  int i = find(n);
  if (i < 0 || !relayOk(i, ch)) return;
  want(i, ch, true);
  int slot = -1;
  for (int k = 0; k < MAX_TIMERS; k++)
    if (timers[k].id == nodes[i].id && timers[k].ch == ch) { slot = k; break; }
  if (slot < 0)
    for (int k = 0; k < MAX_TIMERS; k++)
      if (!timers[k].id) { slot = k; break; }
  if (slot < 0) { notify(true, "Automazioni: troppi accendi_per() contemporanei"); return; }
  timers[slot] = {nodes[i].id, (uint8_t)ch, millis() + secondi * 1000};
}

static void serviceTimers() {
  for (auto& t : timers) {
    if (!t.id || (int32_t)(millis() - t.until) < 0) continue;
    int i = findById(t.id);
    if (i >= 0) want(i, t.ch, false);
    // si toglie quando il relè risulta spento (o il dispositivo è sparito)
    if (i < 0 || !rt[i].hasRelay || !((rt[i].relay.mask >> t.ch) & 1)) t.id = 0;
  }
}

void avviso(const char* fmt, ...) {
  char buf[140];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  static char last[140];
  static uint32_t lastAt = 0;
  if (!strcmp(buf, last) && millis() - lastAt < AVVISO_SAME_MS) return;
  strlcpy(last, buf, sizeof(last));
  lastAt = millis();
  notify(false, "%s", buf);
  storicoEvento(EV_AVVISO, -1, buf);
}

void annuncia(const char* fmt, ...) {
  char buf[140];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  static char last[140];
  static uint32_t lastAt = 0;
  if (!strcmp(buf, last) && millis() - lastAt < AVVISO_SAME_MS) return;
  strlcpy(last, buf, sizeof(last));
  lastAt = millis();
  echoAnnuncia(buf);
}

// ============================================================
// Tempo e sole
// ============================================================
bool ora_valida() { return casaOraValida(); }
int ora() { int m = casaMinuti(); return m < 0 ? -1 : m / 60; }
int minuto() { int m = casaMinuti(); return m < 0 ? -1 : m % 60; }

int giorno_settimana() {
  if (!casaOraValida()) return -1;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  return (t.tm_wday + 6) % 7 + 1;
}

bool alle(int h, int m) { return casaMinuti() == h * 60 + m; }

bool tra(int h1, int m1, int h2, int m2) {
  int m = casaMinuti();
  if (m < 0) return false;
  int a = h1 * 60 + m1, b = h2 * 60 + m2;
  return a <= b ? (m >= a && m < b) : (m >= a || m < b);
}

int minuti_alba() { return casaAlba(); }
int minuti_tramonto() { return casaTramonto(); }

bool dopo_alba(int min) {
  int m = casaMinuti(), r = casaAlba();
  return m >= 0 && r >= 0 && m >= r + min;
}
bool dopo_tramonto(int min) {
  int m = casaMinuti(), s = casaTramonto();
  return m >= 0 && s >= 0 && m >= s + min;
}
bool buio(int min) {
  int m = casaMinuti(), r = casaAlba(), s = casaTramonto();
  if (m < 0 || r < 0 || s < 0) return false;
  return m < r + min || m >= s - min;
}
bool giorno(int min) {
  int m = casaMinuti(), r = casaAlba(), s = casaTramonto();
  if (m < 0 || r < 0 || s < 0) return false;
  return !buio(min);
}

// ============================================================
// Eventi
// ============================================================
static bool seen[MAX_EDGES];
static bool prevB[MAX_EDGES];
static float prevF[MAX_EDGES];
static uint32_t lastEvery[MAX_EDGES];

static bool idOk(int id) {
  if (id >= 0 && id < MAX_EDGES) return true;
  static bool told = false;
  if (!told) { told = true; notify(true, "Automazioni: troppi appena()/ogni()/cambiato() (massimo %d)", MAX_EDGES); }
  return false;
}

bool auto_edge(int id, bool v) {
  if (!idOk(id)) return false;
  if (!seen[id]) { seen[id] = true; prevB[id] = v; return false; }  // primo giro: solo memoria
  bool r = v && !prevB[id];
  prevB[id] = v;
  return r;
}

bool auto_every(int id, uint32_t s) {
  if (!idOk(id)) return false;
  if (!seen[id]) { seen[id] = true; lastEvery[id] = millis(); return false; }
  if (millis() - lastEvery[id] < s * 1000) return false;
  lastEvery[id] = millis();
  return true;
}

bool auto_changed(int id, float v) {
  if (!idOk(id)) return false;
  if (!seen[id]) { seen[id] = true; prevF[id] = v; return false; }
  bool c = isnan(v) != isnan(prevF[id]) || (!isnan(v) && v != prevF[id]);
  prevF[id] = v;
  return c;
}

// ============================================================
void autoBegin() {
  esp_reset_reason_t r = esp_reset_reason();
  // ESP_RST_WDT (watchdog RTC) non conta: è il riavvio voluto di riavvio.h
  bool crash = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT;
  if (crashMagic != CRASH_MAGIC) { crashMagic = CRASH_MAGIC; crashCount = 0; }
  crashCount = crash ? crashCount + 1 : 0;
  enabled = crashCount < CRASH_LIMIT;
  if (crash) Serial.printf("Riavvio per un errore (%d di fila)\n", crashCount);
  if (!enabled) Serial.println("AUTOMAZIONI DISATTIVATE: correggi automazioni.cpp e ricarica il firmware");
  Preferences p;
  if (p.begin("auto", true)) { pausa = p.getBool("pausa", false); p.end(); }
  if (pausa) Serial.println("Automazioni in pausa (si riprendono dalla pagina)");
}

bool autoEnabled() { return enabled; }
bool autoInPausa() { return pausa; }

void autoPausa(bool on) {
  if (on == pausa) return;
  pausa = on;
  Preferences p;
  if (p.begin("auto", false)) { p.putBool("pausa", on); p.end(); }
  if (!on) {
    // si riparte da capo: appena()/cambiato() non scattano per quello che è cambiato durante la pausa
    memset(seen, 0, sizeof(seen));
    scriptResetEvents();
    regoleResetEventi();
  }
  notify(false, on ? "Automazioni in pausa" : "Automazioni riprese");
  storicoEvento(EV_AVVISO, -1, on ? "Automazioni messe in pausa" : "Automazioni riprese");
  uiAutoChanged();
}

void autoPoll() {
  if (!enabled) {
    static bool told = false;
    if (!told && millis() > 15000) {
      told = true;
      notify(true, "Automazioni disattivate: l'ESP rete si è bloccata %u volte di fila. Correggi automazioni.cpp "
                   "e ricarica (pio run -e rete -t ota)", crashCount);
      storicoEvento(EV_ERRORE, -1, "Automazioni disattivate: l'ESP rete si è bloccata più volte");
    }
    return;
  }
  if (crashCount && millis() > CRASH_CLEAR_MS) crashCount = 0;

  // appena l'ora diventa valida gli eventi ripartono da zero: un riavvio alle 22 non "vede" il tramonto passato
  static bool timeWas = false;
  bool timeNow = casaOraValida();
  if (timeNow && !timeWas) {
    memset(seen, 0, sizeof(seen));
    scriptResetEvents();
    regoleResetEventi();
  }
  timeWas = timeNow;

  if (millis() - lastRun < AUTO_PERIOD_MS) return;
  lastRun = millis();
  serviceTimers();   // anche in pausa: un accendi_per() già partito si spegne all'ora prevista
  if (pausa) return;
  automazioni();
  scriptTick();
  regoleTick();
}

// ============================================================
// Per l'interprete (lib/picoc/src/enh_bridge.h)
// ============================================================
extern "C" {
double enh_temperatura(const char* n) { return temperatura(n); }
double enh_umidita(const char* n) { return umidita(n); }
void enh_muovi(const char* n, int pct) { muovi(n, pct); }
void enh_ferma(const char* n) { ferma(n); }
double enh_posizione(const char* n) { return posizione(n); }
int enh_in_movimento(const char* n) { return in_movimento(n); }
int enh_stampa_in_corso(const char* n) { return stampa_in_corso(n); }
double enh_stampa_percentuale(const char* n) { return stampa_percentuale(n); }
double enh_stampa_manca(const char* n) { return stampa_manca(n); }
void enh_imposta_soglia(const char* n, double gradi) { imposta_soglia(n, gradi); }
double enh_soglia(const char* n) { return soglia(n); }
double enh_pressione(const char* n) { return pressione(n); }
double enh_luce(const char* n) { return luce(n); }
double enh_co2(const char* n) { return co2(n); }
double enh_rumore(const char* n) { return rumore(n); }
double enh_rumore_picco(const char* n) { return rumore_picco(n); }
double enh_aria(const char* n) { return aria(n); }
double enh_potenza(const char* n) { return potenza(n); }
double enh_energia(const char* n) { return energia(n); }
double enh_corrente(const char* n) { return corrente(n); }
double enh_tensione(const char* n) { return tensione(n); }
double enh_temperatura_sonda(const char* n) { return temperatura_sonda(n); }
double enh_batteria(const char* n) { return batteria(n); }
int enh_acceso(const char* n, int ch) { return acceso(n, ch); }
int enh_spento(const char* n, int ch) { return spento(n, ch); }
int enh_aperto(const char* n) { return aperto(n); }
int enh_chiuso(const char* n) { return chiuso(n); }
int enh_movimento(const char* n) { return movimento(n); }
int enh_online(const char* n) { return online(n); }
long enh_da_quanto(const char* n) { return da_quanto(n); }
void enh_accendi(const char* n, int ch) { accendi(n, ch); }
void enh_spegni(const char* n, int ch) { spegni(n, ch); }
void enh_commuta(const char* n, int ch) { commuta(n, ch); }
void enh_accendi_per(const char* n, unsigned long s, int ch) { accendi_per(n, s, ch); }
void enh_avviso(const char* t) { avviso("%s", t); }
void enh_annuncia(const char* t) { annuncia("%s", t); }
int enh_ora_valida(void) { return ora_valida(); }
int enh_ora(void) { return ora(); }
int enh_minuto(void) { return minuto(); }
int enh_giorno_settimana(void) { return giorno_settimana(); }
int enh_alle(int h, int m) { return alle(h, m); }
int enh_tra(int h1, int m1, int h2, int m2) { return tra(h1, m1, h2, m2); }
int enh_dopo_alba(int m) { return dopo_alba(m); }
int enh_dopo_tramonto(int m) { return dopo_tramonto(m); }
int enh_buio(int m) { return buio(m); }
int enh_giorno(int m) { return giorno(m); }
int enh_minuti_alba(void) { return minuti_alba(); }
int enh_minuti_tramonto(void) { return minuti_tramonto(); }
unsigned long enh_millis(void) { return millis(); }
}
