#include "gruppi.h"
#include "core.h"
#include <Preferences.h>

struct __attribute__((packed)) GruppoNome { uint8_t id; char nome[NAME_LEN]; char stanza[ROOM_LEN]; };   // id 0 = libero
struct __attribute__((packed)) Membro { uint16_t nodo; uint8_t gruppo; uint8_t vista; char et[NAME_LEN]; };

static Preferences prefs;
static GruppoNome nomi[GRUPPI_MAX];
static Membro membri[MAX_PEERS];
static int nMembri = 0;

// gruppo che sta arrivando a pezzi
static GruppoNome bNome;
static Membro bMembri[MAX_PEERS];
static int bN = 0;
static uint32_t bClient = 0;
static bool bAperto = false;

void gruppiBegin() {
  prefs.begin("gruppi", false);
  if (prefs.getBytesLength("nomi") == sizeof(nomi)) prefs.getBytes("nomi", nomi, sizeof(nomi));
  size_t n = prefs.getBytesLength("membri");
  if (n && n % sizeof(Membro) == 0 && n <= sizeof(membri)) nMembri = prefs.getBytes("membri", membri, n) / sizeof(Membro);
}

static void salva() {
  prefs.putBytes("nomi", nomi, sizeof(nomi));
  if (nMembri) prefs.putBytes("membri", membri, sizeof(Membro) * nMembri);
  else prefs.remove("membri");
}

// copia tagliando, se serve, fra un carattere e l'altro (le lettere accentate sono di 2 byte)
static void copia(char* a, const char* da, size_t n) {
  strlcpy(a, da, n);
  if (strlen(da) < n) return;
  size_t l = n - 1;
  while (l && ((uint8_t)da[l] & 0xC0) == 0x80) l--;
  a[l] = 0;
}

static int posto(uint8_t id) {
  for (int k = 0; k < GRUPPI_MAX; k++) if (nomi[k].id == id) return k;
  return -1;
}

static void togliVuoti() {
  for (GruppoNome& g : nomi) {
    if (!g.id) continue;
    bool usato = false;
    for (int k = 0; k < nMembri; k++) if (membri[k].gruppo == g.id) usato = true;
    if (!usato) memset(&g, 0, sizeof(g));
  }
}

bool gruppoSet(uint32_t client, JsonDocument& d, bool* finito, const char** err) {
  *finito = false;
  int da = d["da"] | 0;
  if (da == 0) {
    uint8_t id = d["id"] | 0;
    memset(&bNome, 0, sizeof(bNome));
    bNome.id = id;
    copia(bNome.nome, d["nome"] | "", sizeof(bNome.nome));
    copia(bNome.stanza, d["stanza"] | "", sizeof(bNome.stanza));
    bN = 0;
    bClient = client;
    bAperto = false;
    if (!bNome.nome[0]) { *err = "Scrivi il nome del gruppo"; return false; }
    if (id && posto(id) < 0) { *err = "Gruppo non trovato"; return false; }
    if (!id && posto(0) < 0) { *err = "Troppi gruppi (massimo 12)"; return false; }
    bAperto = true;
  } else if (!bAperto || bClient != client || da != bN) {
    bAperto = false;
    *err = "Gruppo non salvato: riprova";
    return false;
  }
  for (JsonVariantConst v : d["m"].as<JsonArrayConst>()) {
    uint16_t nodo = v[0] | 0;
    if (bN >= MAX_PEERS) break;
    bool doppio = !nodo || findById(nodo) < 0;   // doppio o non (più) nel registro: non si tiene
    for (int k = 0; k < bN; k++) if (bMembri[k].nodo == nodo) doppio = true;
    Membro& m = bMembri[bN];
    memset(&m, 0, sizeof(m));
    m.nodo = doppio ? 0 : nodo;   // il posto si occupa lo stesso: "da" conta quelli mandati
    m.vista = (v[1] | 0) ? 1 : 0;
    copia(m.et, v[2] | "", sizeof(m.et));
    bN++;
  }
  if (!(d["fine"] | false)) return true;
  bAperto = false;
  int validi = 0;
  for (int k = 0; k < bN; k++) if (bMembri[k].nodo) validi++;
  if (!validi) { *err = "Scegli almeno un dispositivo"; return false; }
  if (!bNome.id) {   // nuovo: primo numero libero
    uint8_t id = 1;
    while (posto(id) >= 0) id++;
    nomi[posto(0)].id = id;
    bNome.id = id;
  }
  nomi[posto(bNome.id)] = bNome;
  // via i componenti di prima e quelli presi da altri gruppi, poi i nuovi in fondo
  int n = 0;
  for (int k = 0; k < nMembri; k++) {
    bool via = membri[k].gruppo == bNome.id;
    for (int j = 0; j < bN && !via; j++) if (bMembri[j].nodo == membri[k].nodo) via = true;
    if (!via) membri[n++] = membri[k];
  }
  for (int j = 0; j < bN && n < MAX_PEERS; j++) {
    if (!bMembri[j].nodo) continue;
    bMembri[j].gruppo = bNome.id;
    membri[n++] = bMembri[j];
  }
  nMembri = n;
  togliVuoti();
  salva();
  uiGruppi();
  *finito = true;
  return true;
}

bool gruppoDel(uint8_t id) {
  int p = id ? posto(id) : -1;
  if (p < 0) return false;
  int n = 0;
  for (int k = 0; k < nMembri; k++) if (membri[k].gruppo != id) membri[n++] = membri[k];
  nMembri = n;
  memset(&nomi[p], 0, sizeof(nomi[p]));
  salva();
  uiGruppi();
  return true;
}

void gruppiPoll() {
  static uint32_t ultimo = 0;
  if (millis() - ultimo < 500) return;
  ultimo = millis();
  int n = 0;
  for (int k = 0; k < nMembri; k++) if (findById(membri[k].nodo) >= 0) membri[n++] = membri[k];
  if (n == nMembri) return;
  nMembri = n;
  togliVuoti();
  salva();
  uiGruppi();
}

void gruppiJson(JsonArray a) {
  for (const GruppoNome& g : nomi) {
    if (!g.id) continue;
    JsonObject o = a.add<JsonObject>();
    o["id"] = g.id;
    o["nome"] = (const char*)g.nome;       // (const char*): copiato, vedi la trappola di ArduinoJson in CLAUDE.md
    o["stanza"] = (const char*)g.stanza;
    JsonArray m = o["membri"].to<JsonArray>();
    for (int k = 0; k < nMembri; k++) {
      if (membri[k].gruppo != g.id) continue;
      JsonArray r = m.add<JsonArray>();
      r.add(membri[k].nodo);
      r.add(membri[k].vista);
      r.add((const char*)membri[k].et);
    }
  }
}
