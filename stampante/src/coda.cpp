// Coda di stampa: descrizione in coda.h
#include "coda.h"
#include "stampa.h"
#include "azioni.h"
#include "scheda.h"
#include <Preferences.h>

static VoceCoda voci[CODA_MAX];
static int n = 0;

// NVS: "nome\tlivella\n" per ogni voce, in una stringa sola
static void salva() {
  String t;
  for (int i = 0; i < n; i++) t += voci[i].nome + "\t" + (voci[i].livella ? "1" : "0") + "\n";
  Preferences p;
  p.begin("coda", false);
  if (t.length()) p.putString("file", t);
  else p.remove("file");
  p.end();
}

void codaAvvia() {
  Preferences p;
  p.begin("coda", true);
  String t = p.getString("file", "");
  p.end();
  n = 0;
  int da = 0;
  while (n < CODA_MAX) {
    int a = t.indexOf('\n', da);
    if (a < 0) break;
    String r = t.substring(da, a);
    da = a + 1;
    int tab = r.indexOf('\t');
    if (tab <= 0) continue;
    voci[n].nome = r.substring(0, tab);
    voci[n].livella = r.substring(tab + 1) == "1";
    n++;
  }
}

int codaQuanti() { return n; }
const VoceCoda &codaVoce(int i) { return voci[i]; }

String codaAggiungi(const String &nome, bool livella) {
  String v = schedaNomeValido(nome);
  if (!v.length()) return "Nome del file non valido";
  if (n >= CODA_MAX) return "Coda piena (massimo " + String(CODA_MAX) + " file)";
  voci[n++] = {v, livella};
  salva();
  return "";
}

void codaTogli(int i) {
  if (i < 0 || i >= n) return;
  for (int k = i; k < n - 1; k++) voci[k] = voci[k + 1];
  n--;
  voci[n] = VoceCoda();
  salva();
}

void codaTogliFile(const String &nome) {
  for (int i = n - 1; i >= 0; i--)
    if (voci[i].nome == nome) codaTogli(i);
}

void codaRinomina(const String &da, const String &a) {
  bool c = false;
  for (int i = 0; i < n; i++)
    if (voci[i].nome == da) { voci[i].nome = a; c = true; }
  if (c) salva();
}

String codaAvanti() {
  if (!n) return "La coda è vuota";
  if (stampaInCorso()) return "Sta ancora stampando";
  if (azioneInCorso()) return "Sta calibrando il piatto";
  String e = stampaInizia(voci[0].nome, voci[0].livella);
  if (e.length()) return e;
  codaTogli(0);
  return "";
}
