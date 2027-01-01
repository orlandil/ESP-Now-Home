#include "energia.h"
#include "core.h"
#include <Preferences.h>

#define EN_VIA_MAX MAX_PEERS

static Preferences prefs;
static int16_t gen = 0;
static int16_t via[EN_VIA_MAX];
static int nVia = 0;
static bool costoOn = false;
static float prezzo = 0;   // euro al kWh

void energiaBegin() {
  prefs.begin("energia", false);
  gen = prefs.getShort("gen", 0);
  size_t n = prefs.getBytesLength("via");
  if (n && n % 2 == 0 && n <= sizeof(via)) nVia = prefs.getBytes("via", via, n) / 2;
  costoOn = prefs.getBool("costo", false);
  prezzo = prefs.getFloat("prezzo", 0);
}

void energiaCosto(JsonObjectConst d) {
  if (!d["on"].isNull()) { costoOn = d["on"] | false; prefs.putBool("costo", costoOn); }
  if (!d["prezzo"].isNull()) {
    float p = d["prezzo"] | 0.0f;
    if (p >= 0 && p < 10) { prezzo = p; prefs.putFloat("prezzo", prezzo); }
  }
  uiEnergia();
}

// Nuove scelte: doppioni e id non validi tolti, salvate in NVS solo se cambiano, poi le pagine avvisate.
bool energiaSet(int g, JsonVariantConst v) {
  bool cambiato = false;
  if (g < 0 || g > INT16_MAX) g = 0;
  if (g != gen) {
    gen = g;
    if (gen) prefs.putShort("gen", gen);
    else prefs.remove("gen");
    cambiato = true;
  }
  if (v.is<JsonArrayConst>()) {
    int16_t nuovo[EN_VIA_MAX];
    int n = 0;
    for (JsonVariantConst x : v.as<JsonArrayConst>()) {
      int id = x | 0;
      if (id <= 0 || id > INT16_MAX || n >= EN_VIA_MAX) continue;
      bool doppio = false;
      for (int k = 0; k < n; k++) if (nuovo[k] == id) doppio = true;
      if (!doppio) nuovo[n++] = id;
    }
    if (n != nVia || memcmp(nuovo, via, n * 2)) {
      memcpy(via, nuovo, n * 2);
      nVia = n;
      if (n) prefs.putBytes("via", via, n * 2);
      else prefs.remove("via");
      cambiato = true;
    }
  }
  if (cambiato) uiEnergia();
  return cambiato;
}

void energiaJson(JsonObject o) {
  o["gen"] = gen;
  JsonArray a = o["via"].to<JsonArray>();
  for (int k = 0; k < nVia; k++) a.add(via[k]);
  o["costo"] = costoOn;
  if (prezzo > 0) o["prezzo"] = prezzo;
}
