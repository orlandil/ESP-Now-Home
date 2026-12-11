#include "ordine.h"
#include "core.h"
#include <Preferences.h>

#define ORD_DISP_MAX   (MAX_PEERS + 16)   // dispositivi + telecamere di altri sistemi, con margine
#define ORD_STANZE_MAX 32

static Preferences prefs;
static int16_t disp[ORD_DISP_MAX];
static int nDisp = 0;
static String stanze;   // nomi separati da "\n"

void ordineBegin() {
  prefs.begin("ordine", false);
  size_t n = prefs.getBytesLength("disp");
  if (n && n % 2 == 0 && n <= sizeof(disp)) nDisp = prefs.getBytes("disp", disp, n) / 2;
  stanze = prefs.getString("stanze", "");
}

// Nuovo ordine dei dispositivi (d, id) e/o delle stanze (s, nomi): doppioni e voci vuote tolti, salvato in NVS solo
// se cambia, poi pagina e pannelli avvisati. true = qualcosa è cambiato.
bool ordineSet(JsonVariantConst d, JsonVariantConst s) {
  bool cambiato = false;
  if (d.is<JsonArrayConst>()) {
    int16_t nuovo[ORD_DISP_MAX];
    int n = 0;
    for (JsonVariantConst v : d.as<JsonArrayConst>()) {
      int id = v | 0;
      if (!id || id < INT16_MIN || id > INT16_MAX || n >= ORD_DISP_MAX) continue;
      bool doppio = false;
      for (int k = 0; k < n; k++) if (nuovo[k] == id) doppio = true;
      if (!doppio) nuovo[n++] = id;
    }
    if (n != nDisp || memcmp(nuovo, disp, n * 2)) {
      memcpy(disp, nuovo, n * 2);
      nDisp = n;
      if (n) prefs.putBytes("disp", disp, n * 2);
      else prefs.remove("disp");
      cambiato = true;
    }
  }
  if (s.is<JsonArrayConst>()) {
    String nuovo;
    int n = 0;
    for (JsonVariantConst v : s.as<JsonArrayConst>()) {
      String r = v | "";
      r.replace("\n", " ");
      r.trim();
      if (!r.length() || n >= ORD_STANZE_MAX) continue;
      if (("\n" + nuovo + "\n").indexOf("\n" + r + "\n") >= 0) continue;
      if (nuovo.length()) nuovo += "\n";
      nuovo += r;
      n++;
    }
    if (nuovo != stanze) {
      stanze = nuovo;
      if (stanze.length()) prefs.putString("stanze", stanze);
      else prefs.remove("stanze");
      cambiato = true;
    }
  }
  if (cambiato) uiOrdine();
  return cambiato;
}

void ordineJson(JsonObject o) {
  JsonArray d = o["disp"].to<JsonArray>();
  for (int k = 0; k < nDisp; k++) d.add(disp[k]);
  JsonArray s = o["stanze"].to<JsonArray>();
  int da = 0;
  while (da < (int)stanze.length()) {
    int a = stanze.indexOf('\n', da);
    if (a < 0) a = stanze.length();
    s.add(stanze.substring(da, a));
    da = a + 1;
  }
}
