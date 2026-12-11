// ESP rete — telecamere di altri sistemi: vedi camext.h.
#include "camext.h"
#include "core.h"
#include <Preferences.h>

#define URL_LEN 100

struct ExtCam {
  uint8_t id;            // 0 = posto libero
  char    name[NAME_LEN], room[ROOM_LEN], foto[URL_LEN], live[URL_LEN];
};
static ExtCam cams[MAX_EXTCAMS];
static Preferences prefs;

void camextJson(JsonArray a) {
  for (auto& c : cams) {
    if (!c.id) continue;
    JsonObject o = a.add<JsonObject>();
    o["id"] = c.id;
    o["name"] = c.name;
    o["room"] = c.room;
    o["foto"] = c.foto;
    o["live"] = c.live;
  }
}

static bool save() {
  JsonDocument d;
  camextJson(d.to<JsonArray>());
  String s;
  serializeJson(d, s);
  return prefs.putBytes("elenco", s.c_str(), s.length()) == s.length();
}

void camextBegin() {
  prefs.begin("camext", false);
  size_t len = prefs.getBytesLength("elenco");
  if (!len) return;
  char* buf = (char*)malloc(len);
  if (!buf) return;
  prefs.getBytes("elenco", buf, len);
  JsonDocument d;
  if (!deserializeJson(d, (const char*)buf, len)) {
    int k = 0;
    for (JsonObject o : d.as<JsonArray>()) {
      if (k >= MAX_EXTCAMS) break;
      ExtCam& c = cams[k++];
      c.id = o["id"] | 0;
      strlcpy(c.name, o["name"] | "", sizeof(c.name));
      strlcpy(c.room, o["room"] | "", sizeof(c.room));
      strlcpy(c.foto, o["foto"] | "", sizeof(c.foto));
      strlcpy(c.live, o["live"] | "", sizeof(c.live));
    }
  }
  free(buf);
}

// http://..., senza spazi, virgolette né caratteri di controllo (finisce nella pagina)
static bool urlOk(const char* u) {
  if (strncmp(u, "http://", 7) || !u[7] || strlen(u) >= URL_LEN) return false;
  for (; *u; u++) if (*u <= ' ' || *u >= 127 || strchr("\"'<>\\`", *u)) return false;
  return true;
}

// Aggiunge (id 0) o modifica una telecamera di un altro sistema: controlla nome e indirizzi, sceglie il primo id
// libero, salva in NVS (se non ci sta, torna com'era) e avvisa pagina e pannelli.
bool camextSet(int id, const char* name, const char* room, const char* foto, const char* live, const char** err) {
  if (!*name) { *err = "Telecamera: manca il nome"; return false; }
  if (!urlOk(foto) || (*live && !urlOk(live))) { *err = "Telecamera: indirizzo non valido (es. http://192.168.1.50:8081/)"; return false; }
  ExtCam* c = nullptr;
  for (auto& x : cams) if (id > 0 && x.id == id) c = &x;
  if (id > 0 && !c) { *err = "Telecamera non trovata"; return false; }
  uint8_t newId = id;
  if (!c) {
    for (auto& x : cams) if (!x.id) { c = &x; break; }
    if (!c) { *err = "Telecamere: elenco pieno (massimo 8)"; return false; }
    for (newId = 1;; newId++) {
      bool used = false;
      for (auto& x : cams) used |= x.id == newId;
      if (!used) break;
    }
  }
  ExtCam old = *c;
  c->id = newId;
  strlcpy(c->name, name, sizeof(c->name));
  strlcpy(c->room, room, sizeof(c->room));
  strlcpy(c->foto, foto, sizeof(c->foto));
  strlcpy(c->live, live, sizeof(c->live));
  if (!save()) { *c = old; *err = "Telecamera non salvata: memoria piena"; return false; }
  uiExtcams();
  return true;
}

bool camextDel(int id) {
  for (auto& c : cams) {
    if (id <= 0 || c.id != id) continue;
    memset(&c, 0, sizeof(c));
    save();
    uiExtcams();
    return true;
  }
  return false;
}
