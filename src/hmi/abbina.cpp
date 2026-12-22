// HMI — "Aggiungi dispositivo": come la finestra della pagina web. Dopo il PIN apre la ricerca dell'ESP rete
// (comando "pair", 60 s), mostra i dispositivi che si fanno sentire (evento "pair") e, scelto uno, chiede nome e
// stanza e lo abbina ("accept"). Tornando indietro con la ricerca aperta la si chiude ("pair_stop").
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"
#include <algorithm>

static lv_obj_t *scr, *lTesto, *lLista, *bAzione;

static const char* tipoNome(const std::string& t, int canali) {
  if (t == "rele") return canali > 1 ? "Rel\xC3\xA8 a pi\xC3\xB9 canali" : "Rel\xC3\xA8";
  if (t == "temp/umid") return "Temperatura e umidit\xC3\xA0";
  if (t == "PIR") return "Sensore di movimento";
  if (t == "contatto") return "Contatto porta/finestra";
  if (t == "telecamera") return "Telecamera";
  if (t == "sensori") return "Sensori";
  if (t == "motore") return "Motore passo-passo";
  if (t == "termostato") return "Termostato";
  if (t == "stampante 3D") return "Stampante 3D";
  return t.c_str();
}
static const char* segnale(int rssi) {
  return rssi >= -60 ? "segnale ottimo" : rssi >= -70 ? "segnale buono" : rssi >= -80 ? "segnale debole" : "segnale scarso";
}

static void invia(const char* cmd) {
  JsonDocument d;
  d["cmd"] = cmd;
  if (!reteInvia(d)) mostraAvviso("ESP rete non collegata", true);
}

static void indietro(lv_event_t*) {
  if (ricercaNodi().aperta) invia("pair_stop");
  lv_screen_load(scrHome);
}

static void azione(lv_event_t*) { invia(ricercaNodi().aperta ? "pair_stop" : "pair"); }

static void scegli(lv_event_t* e) {
  int n = (int)(intptr_t)lv_event_get_user_data(e);
  auto& tr = ricercaNodi().trovati;
  auto it = std::find_if(tr.begin(), tr.end(), [n](const Trovato& t) { return t.n == n; });
  if (it == tr.end()) return;
  std::string proposto = it->gia;
  chiediTesto("Nome del nuovo dispositivo", proposto, 23, [n](const std::string& nome) {
    if (nome.empty()) { mostraAvviso("Il nome non pu\xC3\xB2 essere vuoto", true); return; }
    std::vector<std::string> stanze;
    for (auto& x : nodi())
      if (!x.stanza.empty() && std::find(stanze.begin(), stanze.end(), x.stanza) == stanze.end()) stanze.push_back(x.stanza);
    std::sort(stanze.begin(), stanze.end());
    chiediTesto("Stanza", "", 15, [n, nome](const std::string& stanza) {
      JsonDocument d;
      d["cmd"] = "accept";
      d["n"] = n;
      d["name"] = nome;
      d["room"] = stanza;
      if (!reteInvia(d)) { mostraAvviso("ESP rete non collegata", true); return; }
      mostraAvviso(("Aggiungo " + nome + "...").c_str(), false);
      lv_screen_load(scrHome);
    }, stanze);
  });
}

// Ridisegna la schermata "Aggiungi dispositivo": stato della ricerca (aperta o chiusa) e una scheda per ogni
// dispositivo trovato (tipo, MAC, segnale, eventuale ripetitore); tocco = scegli nome e stanza.
static void disegna() {
  if (!scr) return;
  const Ricerca& r = ricercaNodi();
  lv_obj_clean(lLista);
  if (!r.aperta) {
    lv_label_set_text(lTesto, "La ricerca \xC3\xA8 chiusa.");
    lv_label_set_text(lv_obj_get_child(bAzione, 0), MDI_REFRESH "  Cerca di nuovo (60 s)");
    lv_obj_set_style_bg_color(bAzione, lv_color_hex(C_PETROLIO), 0);
    return;
  }
  lv_label_set_text(lv_obj_get_child(bAzione, 0), "Smetti di cercare");
  lv_obj_set_style_bg_color(bAzione, lv_color_hex(C_SCHEDA2), 0);
  if (r.trovati.empty()) {
    lv_obj_t* l = etichetta(lLista, "In ascolto...", 20, C_BLU);
    lv_obj_set_style_pad_ver(l, 10, 0);
  }
  for (auto& t : r.trovati) {
    lv_obj_t* c = scheda(lLista, C_SCHEDA2);
    lv_obj_set_size(c, lv_pct(100), 76);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_PETROLIO), LV_STATE_PRESSED);
    lv_obj_add_event_cb(c, scegli, LV_EVENT_CLICKED, (void*)(intptr_t)t.n);
    String nome = tipoNome(t.tipo, t.canali);
    if (!t.gia.empty()) nome += " \xC2\xB7 gi\xC3\xA0 \"" + String(t.gia.c_str()) + "\"";
    lv_obj_t* a = etichetta(c, nome.c_str(), 20);
    lv_obj_set_width(a, 330);
    lv_label_set_long_mode(a, LV_LABEL_LONG_DOT);
    lv_obj_align(a, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t* b = etichetta(c, (t.mac + " \xC2\xB7 " + segnale(t.rssi) + (t.via.empty() ? "" : " \xC2\xB7 tramite " + t.via)).c_str(), 16, C_TENUE);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_t* g = etichetta(c, "Aggiungi " MDI_CHEVRON_RIGHT, 18, C_BLU);
    lv_obj_align(g, LV_ALIGN_RIGHT_MID, 0, 0);
  }
}

static void conto() {  // secondi che restano, ogni secondo
  const Ricerca& r = ricercaNodi();
  if (!r.aperta) return;
  int s = std::max<int32_t>(0, (int32_t)(r.fine - millis()) / 1000);
  char b[200];
  snprintf(b, sizeof(b), "Accendi il nuovo dispositivo. Se era già abbinato, premi il suo tasto RST 5 volte di fila. "
                         "Ricerca attiva ancora per %d s.", s);
  lv_label_set_text(lTesto, b);
}

static void crea() {
  scr = schermata();
  intestazione(scr, "Aggiungi dispositivo", indietro);
  lv_obj_t* c = contenitore(scr);
  lv_obj_set_pos(c, 0, 62);
  lv_obj_set_size(c, SCHERMO_L, SCHERMO_A - 62);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(c, 12, 0);
  lv_obj_set_style_pad_row(c, 12, 0);
  lv_obj_set_style_pad_bottom(c, 20, 0);
  lTesto = etichetta(c, "", 18, C_TENUE);
  lv_obj_set_width(lTesto, lv_pct(100));
  lv_label_set_long_mode(lTesto, LV_LABEL_LONG_WRAP);
  lLista = contenitore(c);
  lv_obj_set_size(lLista, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(lLista, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(lLista, 8, 0);
  bAzione = bottone(c, "", azione, nullptr, 20);
  lv_obj_set_size(bAzione, lv_pct(100), 56);
}

void abbinaApri() {
  chiediPin("PIN per aggiungere un dispositivo", [] {
    if (!scr) crea();
    if (!ricercaNodi().aperta) invia("pair");
    disegna();
    conto();
    lv_screen_load(scr);
  });
}

bool abbinaAttivo() { return scr && lv_screen_active() == scr; }

void abbinaPoll() {
  static uint32_t v = 0, sec = 0;
  if (!abbinaAttivo()) return;
  if (v != verRicerca) { v = verRicerca; disegna(); conto(); }
  if (millis() - sec >= 1000) { sec = millis(); conto(); }
}
