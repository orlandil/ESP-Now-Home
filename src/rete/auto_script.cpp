#include "auto_script.h"
#include "core.h"
#include "storico.h"
#include <LittleFS.h>
#include "enh_bridge.h"

static const char ESEMPIO[] =
    "// Automazioni scritte dalla pagina (C). Girano 10 volte al secondo: niente cicli lunghi.\n"
    "// Funzioni: vedi \"Aiuto\" qui sotto. I nomi sono quelli dei dispositivi sulla pagina.\n"
    "\n"
    "void automazioni() {\n"
    "  // Esempio: porta aperta -> luce accesa, chiusa -> spenta (togli le // per provarlo)\n"
    "  // if (quando(aperto(\"porta\"))) accendi(\"Prova\");\n"
    "  // if (quando(chiuso(\"porta\"))) spegni(\"Prova\");\n"
    "\n"
    "  // Esempio: 15 minuti prima del tramonto\n"
    "  // if (quando(dopo_tramonto(-15))) accendi(\"Prova\");\n"
    "}\n";

static SemaphoreHandle_t done = nullptr;
static portMUX_TYPE reqMux = portMUX_INITIALIZER_UNLOCKED;
static struct {
  bool busy;               // una richiesta della pagina alla volta
  volatile bool pending;   // pronta per il task di loop (impostata dopo aver riempito i campi)
  bool salva;
  String src, errore;
  int riga;
  bool ok;
} req;

static struct {
  bool attivo = false;
  String errore;
  int riga = 0;
} stato;

static void setErrore(const String& e, int riga) {
  stato.errore = e;
  stato.riga = riga;
}

String scriptSource() {
  File f = LittleFS.open(SCRIPT_PATH, "r");
  if (!f) return ESEMPIO;
  String s = f.readString();
  f.close();
  return s;
}

static bool load(const String& src) {
  char err[256];
  int riga = 0;
  if (!enh_script_load(src.c_str(), err, sizeof(err), &riga)) {
    stato.attivo = false;
    setErrore(err, riga);
    return false;
  }
  stato.attivo = true;
  setErrore("", 0);
  return true;
}

void scriptBegin() {
  done = xSemaphoreCreateBinary();
  if (!LittleFS.exists(SCRIPT_PATH)) {
    Serial.println("Automazioni della pagina: nessuno script salvato");
    return;
  }
  if (load(scriptSource())) Serial.println("Automazioni della pagina: attive");
  else Serial.printf("Automazioni della pagina: errore alla riga %d: %s\n", stato.riga, stato.errore.c_str());
}

void scriptTick() {
  if (!enh_script_loaded()) return;
  char err[256];
  int riga = 0;
  if (!enh_script_tick(err, sizeof(err), &riga)) {
    stato.attivo = false;
    setErrore(err, riga);
    char msg[300];
    if (riga) snprintf(msg, sizeof(msg), "Automazioni della pagina fermate: riga %d: %s", riga, err);
    else snprintf(msg, sizeof(msg), "Automazioni della pagina fermate: %s", err);
    notify(true, "%s", msg);
    storicoEvento(EV_ERRORE, -1, msg);
    uiAutoChanged();
  }
}

void scriptResetEvents() { enh_script_reset_events(); }

// ---------------- richieste della pagina ----------------
static void esegui() {
  char err[256];
  int riga = 0;
  req.ok = enh_script_check(req.src.c_str(), err, sizeof(err), &riga);
  if (!req.ok) {
    req.errore = err;
    req.riga = riga;
    return;
  }
  if (!req.salva) return;
  File f = LittleFS.open(SCRIPT_PATH, "w");
  if (!f || f.print(req.src) != req.src.length()) {
    if (f) f.close();
    req.ok = false;
    req.errore = "salvataggio non riuscito (memoria piena?)";
    req.riga = 0;
    return;
  }
  f.close();
  storicoCopiaScript();   // copia di sicurezza sulla microSD (anche se lo script non parte: è comunque salvato)
  req.ok = load(req.src);
  if (!req.ok) {
    req.errore = stato.errore;
    req.riga = stato.riga;
  }
  notify(!req.ok, req.ok ? "Automazioni della pagina salvate e attive" : "Automazioni salvate ma non attive");
  uiAutoChanged();
}

void scriptPoll() {
  if (!req.pending) return;
  esegui();
  req.pending = false;
  req.busy = false;
  xSemaphoreGive(done);
}

// Dal task HTTP: chiede al loop di verificare o salvare lo script e aspetta la risposta (5 s al massimo).
// Lo script si compila solo nel loop, dove gira PicoC; una richiesta alla volta (req.busy).
bool scriptRequest(bool salva, const String& src, String& errore, int& riga) {
  if (src.length() > SCRIPT_MAX) {
    errore = "script troppo lungo";
    riga = 0;
    return false;
  }
  portENTER_CRITICAL(&reqMux);
  bool busy = req.busy;
  if (!busy) req.busy = true;
  portEXIT_CRITICAL(&reqMux);
  if (busy) {
    errore = "un'altra richiesta e' in corso, riprova";
    riga = 0;
    return false;
  }
  req.salva = salva;
  req.src = src;
  req.errore = "";
  req.riga = 0;
  xSemaphoreTake(done, 0);
  req.pending = true;
  bool fatto = xSemaphoreTake(done, pdMS_TO_TICKS(5000)) == pdTRUE;
  if (!fatto) {
    errore = "l'ESP rete non ha risposto in tempo";
    riga = 0;
  } else {
    errore = req.errore;
    riga = req.riga;
  }
  bool ok = fatto && req.ok;
  if (fatto) req.busy = false;  // se non ha risposto resta occupata finché il loop non la chiude
  return ok;
}

void scriptStatusJson(JsonObject o) {
  o["attivo"] = stato.attivo;
  o["salvato"] = LittleFS.exists(SCRIPT_PATH);
  o["pausa"] = autoInPausa();   // tutte le automazioni (anche quelle di automazioni.cpp)
  if (stato.errore.length()) {
    o["errore"] = stato.errore;
    o["riga"] = stato.riga;
  }
}
