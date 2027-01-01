// ESP rete — regole "Quando… allora…" fatte dalla pagina (descrizione in regole.h).
#include "regole.h"
#include "auto_api.h"
#include "casa.h"
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <time.h>

enum Quando : uint8_t { Q_STATO, Q_SOGLIA, Q_ORA, Q_SOLE };
enum Evento : uint8_t { E_APERTO, E_CHIUSO, E_ACCESO, E_SPENTO, E_MOVIMENTO, E_FERMO, E_ONLINE, E_OFFLINE };
enum Se : uint8_t { SE_SEMPRE, SE_BUIO, SE_GIORNO, SE_FASCIA };
enum Azione : uint8_t { A_ACCENDI, A_SPEGNI, A_COMMUTA, A_ACCENDI_PER, A_AVVISO, A_MUOVI, A_SOGLIA, A_ANNUNCIA };
#define AZIONI_MAX 4
#define NOME_MAX 32   // nomi dei dispositivi (24 nel registro: margine per le telecamere e i gruppi)

struct Fare {
  Azione a;
  int8_t ch;
  float v;          // secondi, percentuale, gradi
  char n[NOME_MAX];
  char x[120];      // testo dell'avviso
};
struct Regola {
  int id;
  bool on;
  uint8_t giorni;
  Quando q;
  Evento ev;
  int8_t ch;
  bool sopra;
  float v, ist;
  uint16_t min;     // minuti di fila
  int16_t h, mi, off;
  bool alba;
  char n[NOME_MAX];
  float (*misura)(const char*);
  Se se;
  int16_t h1, m1, h2, m2;
  uint8_t nFare;
  Fare fare[AZIONI_MAX];
  // stato
  bool visto, prima, statoSoglia;
  uint32_t veroDa;
  time_t ultima;
};

static Regola* regole = nullptr;   // in PSRAM
static int nRegole = 0;
static char* testo = nullptr;      // il JSON salvato, per GET /regole (PSRAM)
static SemaphoreHandle_t mtx;

struct Misura { const char* k; float (*f)(const char*); };
static const Misura MISURE[] = {
  {"temperatura", temperatura}, {"umidita", umidita}, {"pressione", pressione}, {"luce", luce}, {"co2", co2},
  {"rumore", rumore}, {"rumore_picco", rumore_picco}, {"aria", aria}, {"temperatura_sonda", temperatura_sonda},
  {"potenza", potenza}, {"energia", energia}, {"corrente", corrente}, {"tensione", tensione}, {"batteria", batteria},
  {"posizione", posizione}, {"soglia", soglia}, {"stampa_percentuale", stampa_percentuale}};
static const char* const EVENTI[] = {"aperto", "chiuso", "acceso", "spento", "movimento", "fermo", "online", "offline"};
static const char* const AZIONI[] = {"accendi", "spegni", "commuta", "accendi_per", "avviso", "muovi", "soglia", "annuncia"};

template <size_t N> static int indice(const char* const (&v)[N], const char* s) {
  for (size_t i = 0; i < N; i++) if (s && !strcmp(v[i], s)) return i;
  return -1;
}

struct PsAlloc : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsAlloc psAlloc;

// Una regola dal JSON; false con il motivo se manca qualcosa
static bool leggi(JsonObjectConst o, Regola& r, String& e) {
  memset(&r, 0, sizeof(r));
  r.id = o["id"] | 0;
  r.on = o["on"] | true;
  r.giorni = o["g"] | 127;
  if (r.id <= 0) { e = "regola senza id"; return false; }
  JsonObjectConst q = o["quando"];
  const char* t = q["t"] | "";
  strlcpy(r.n, q["n"] | "", sizeof(r.n));
  r.ch = q["ch"] | 0;
  r.min = q["min"] | 0;
  if (!strcmp(t, "stato")) {
    int k = indice(EVENTI, q["ev"] | "");
    if (k < 0 || !r.n[0]) { e = "manca il dispositivo o l'evento"; return false; }
    r.q = Q_STATO;
    r.ev = (Evento)k;
  } else if (!strcmp(t, "soglia")) {
    const char* m = q["m"] | "";
    for (const Misura& x : MISURE) if (!strcmp(x.k, m)) r.misura = x.f;
    if (!r.misura || !r.n[0] || !q["v"].is<float>()) { e = "manca il dispositivo, la misura o il valore"; return false; }
    r.q = Q_SOGLIA;
    r.sopra = q["sopra"] | true;
    r.v = q["v"].as<float>();
    r.ist = fabsf(q["ist"] | 0.0f);
  } else if (!strcmp(t, "ora")) {
    r.q = Q_ORA;
    r.h = q["h"] | -1;
    r.mi = q["mi"] | 0;
    if (r.h < 0 || r.h > 23 || r.mi < 0 || r.mi > 59) { e = "ora non valida"; return false; }
  } else if (!strcmp(t, "sole")) {
    r.q = Q_SOLE;
    r.alba = !strcmp(q["s"] | "", "alba");
    r.off = q["off"] | 0;
  } else { e = "\"quando\" sconosciuto"; return false; }

  JsonObjectConst s = o["se"];
  const char* st = s["t"] | "";
  r.se = !strcmp(st, "buio") ? SE_BUIO : !strcmp(st, "giorno") ? SE_GIORNO : !strcmp(st, "fascia") ? SE_FASCIA : SE_SEMPRE;
  r.h1 = s["h1"] | 0; r.m1 = s["m1"] | 0; r.h2 = s["h2"] | 0; r.m2 = s["m2"] | 0;

  for (JsonObjectConst a : o["allora"].as<JsonArrayConst>()) {
    if (r.nFare >= AZIONI_MAX) break;
    Fare& f = r.fare[r.nFare];
    int k = indice(AZIONI, a["a"] | "");
    if (k < 0) { e = "azione sconosciuta"; return false; }
    f.a = (Azione)k;
    f.ch = a["ch"] | 0;
    f.v = a["v"] | (a["s"] | 0.0f);
    strlcpy(f.n, a["n"] | "", sizeof(f.n));
    strlcpy(f.x, a["x"] | "", sizeof(f.x));
    if (f.a == A_AVVISO || f.a == A_ANNUNCIA ? !f.x[0] : !f.n[0]) { e = "un'azione è incompleta"; return false; }
    r.nFare++;
  }
  if (!r.nFare) { e = "manca \"allora\""; return false; }
  return true;
}

// Dal testo JSON all'elenco attivo (sostituisce quello di prima); false = testo non valido, elenco invariato
static bool attiva(const char* json, size_t n, String& e) {
  JsonDocument d(&psAlloc);
  if (deserializeJson(d, json, n)) { e = "file delle regole non leggibile"; return false; }
  JsonArrayConst a = d.is<JsonArrayConst>() ? d.as<JsonArrayConst>() : d["regole"].as<JsonArrayConst>();
  if (a.size() > REGOLE_MAX) { e = "troppe regole (massimo 32)"; return false; }
  Regola* nuove = (Regola*)heap_caps_calloc(REGOLE_MAX, sizeof(Regola), MALLOC_CAP_SPIRAM);
  if (!nuove) { e = "memoria insufficiente"; return false; }
  int k = 0;
  for (JsonObjectConst o : a) {
    String perche;
    if (!leggi(o, nuove[k], perche)) {
      e = String("«") + (o["nome"] | "?") + "»: " + perche;
      free(nuove);
      return false;
    }
    k++;
  }
  char* t = (char*)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
  if (!t) { free(nuove); e = "memoria insufficiente"; return false; }
  memcpy(t, json, n);
  t[n] = 0;
  xSemaphoreTake(mtx, portMAX_DELAY);
  // chi c'era già tiene l'ultima volta che è scattata (e non riscatta: lo stato riparte da capo)
  for (int i = 0; i < k; i++)
    for (int j = 0; j < nRegole; j++)
      if (regole[j].id == nuove[i].id) nuove[i].ultima = regole[j].ultima;
  free(regole);
  free(testo);
  regole = nuove;
  testo = t;
  nRegole = k;
  xSemaphoreGive(mtx);
  return true;
}

void regoleBegin() {
  mtx = xSemaphoreCreateMutex();
  File f = LittleFS.open(REGOLE_PATH, "r");
  if (!f) return;
  size_t n = f.size();
  char* b = (char*)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
  if (b && f.read((uint8_t*)b, n) == n) {
    String e;
    if (!attiva(b, n, e)) Serial.printf("Regole: %s\n", e.c_str());
    else Serial.printf("Regole: %d\n", nRegole);
  }
  free(b);
  f.close();
}

int regoleQuante() { return nRegole; }

bool regoleSalva(const char* json, size_t n, String& e) {
  if (n > REGOLE_FILE_MAX) { e = "troppe regole"; return false; }
  if (!attiva(json, n, e)) return false;
  File f = LittleFS.open(REGOLE_PATH, "w");
  if (!f || f.write((const uint8_t*)json, n) != n) { e = "non riesco a salvare (memoria della pagina piena?)"; if (f) f.close(); return false; }
  f.close();
  return true;
}

String regoleJson() {
  JsonDocument d(&psAlloc);
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (testo) {
    JsonDocument r(&psAlloc);
    if (!deserializeJson(r, testo)) d["regole"] = r.is<JsonArray>() ? r.as<JsonVariant>() : r["regole"].as<JsonVariant>();
  }
  JsonObject u = d["ultima"].to<JsonObject>();
  for (int i = 0; i < nRegole; i++)
    if (regole[i].ultima) u[String(regole[i].id)] = (uint32_t)regole[i].ultima;
  xSemaphoreGive(mtx);
  if (!d["regole"].is<JsonArray>()) d["regole"].to<JsonArray>();
  String s;
  serializeJson(d, s);
  return s;
}

void regoleResetEventi() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int i = 0; i < nRegole; i++) { regole[i].visto = false; regole[i].veroDa = 0; regole[i].statoSoglia = false; }
  xSemaphoreGive(mtx);
}

// ---------------- valutazione ----------------
static bool statoVero(Regola& r) {
  switch (r.ev) {
    case E_APERTO: return aperto(r.n);
    case E_CHIUSO: return chiuso(r.n);
    case E_ACCESO: return acceso(r.n, r.ch);
    case E_SPENTO: return spento(r.n, r.ch);
    case E_MOVIMENTO: return movimento(r.n);
    case E_FERMO: return online(r.n) && !movimento(r.n);
    case E_ONLINE: return online(r.n);
    case E_OFFLINE: return !online(r.n);
  }
  return false;
}

static bool quandoVero(Regola& r) {
  switch (r.q) {
    case Q_STATO: return statoVero(r);
    case Q_SOGLIA: {
      // isteresi: torna falsa solo quando il valore rientra di "ist" (niente raffiche attorno alla soglia)
      float v = r.misura(r.n);
      if (isnan(v)) return r.statoSoglia = false;
      if (r.sopra) r.statoSoglia = v > r.v || (r.statoSoglia && v > r.v - r.ist);
      else r.statoSoglia = v < r.v || (r.statoSoglia && v < r.v + r.ist);
      return r.statoSoglia;
    }
    case Q_ORA: return alle(r.h, r.mi);
    case Q_SOLE: return r.alba ? dopo_alba(r.off) : dopo_tramonto(r.off);
  }
  return false;
}

static bool seVero(const Regola& r) {
  if (r.giorni != 127) {
    int g = giorno_settimana();
    if (g < 1 || !(r.giorni & (1 << (g - 1)))) return false;
  }
  switch (r.se) {
    case SE_BUIO: return buio();
    case SE_GIORNO: return giorno();
    case SE_FASCIA: return tra(r.h1, r.m1, r.h2, r.m2);
    default: return true;
  }
}

static void esegui(const Regola& r) {
  for (int k = 0; k < r.nFare; k++) {
    const Fare& f = r.fare[k];
    switch (f.a) {
      case A_ACCENDI: accendi(f.n, f.ch); break;
      case A_SPEGNI: spegni(f.n, f.ch); break;
      case A_COMMUTA: commuta(f.n, f.ch); break;
      case A_ACCENDI_PER: accendi_per(f.n, (uint32_t)f.v, f.ch); break;
      case A_AVVISO: avviso("%s", f.x); break;
      case A_ANNUNCIA: annuncia("%s", f.x); break;
      case A_MUOVI: muovi(f.n, (int)f.v); break;
      case A_SOGLIA: imposta_soglia(f.n, f.v); break;
    }
  }
}

void regoleTick() {
  if (!nRegole || xSemaphoreTake(mtx, 0) != pdTRUE) return;   // un salvataggio in corso: si salta un giro
  uint32_t adesso = millis();
  for (int i = 0; i < nRegole; i++) {
    Regola& r = regole[i];
    if (!r.on) continue;
    bool v = quandoVero(r);
    if (r.min) {   // vero da almeno "min" minuti di fila
      if (!v) r.veroDa = 0;
      else if (!r.veroDa) r.veroDa = adesso ? adesso : 1;
      v = v && adesso - r.veroDa >= r.min * 60000UL;
    }
    if (!r.visto) { r.visto = true; r.prima = v; continue; }   // primo giro: solo memoria, come quando()
    bool scatta = v && !r.prima;
    r.prima = v;
    if (scatta && seVero(r)) {
      esegui(r);
      r.ultima = time(nullptr);
    }
  }
  xSemaphoreGive(mtx);
}

bool regolaProva(int id) {
  bool trovata = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int i = 0; i < nRegole; i++)
    if (regole[i].id == id) { esegui(regole[i]); trovata = true; }
  xSemaphoreGive(mtx);
  return trovata;
}
