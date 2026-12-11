// Ordine di stanze e dispositivi dal pannello (Impostazioni → Schermo → Riordina).
// Lo stesso comando della pagina: {"cmd":"ordine","disp":[...]} o {"cmd":"ordine","stanze":[...]}, mandati separati
// (i comandi del WebSocket sono di 400 byte al massimo). L'ordine resta sull'ESP rete: vale per pagina e pannelli.
// Due livelli: elenco delle stanze (▲ ▼, tocco = i suoi dispositivi) → dispositivi della stanza (▲ ▼).
#include "ui_int.h"
#include "rete.h"
#include "font_data.h"
#include "schermo.h"
#include <algorithm>
#include <ArduinoJson.h>

static const size_t MAX_ORDINE = 76;   // ORD_DISP_MAX dell'ESP rete (MAX_PEERS + 16)

static lv_obj_t *scr, *tit, *cont;
static bool inStanza = false;     // false = elenco delle stanze
static std::string stanzaAperta;
static std::string firma;

// stanze con almeno un dispositivo, nell'ordine scelto ("senza stanza" esclusa: sta sempre in fondo)
static std::vector<std::string> stanze() {
  std::vector<std::string> v;
  for (auto& n : nodi())
    if (!n.stanza.empty() && std::find(v.begin(), v.end(), n.stanza) == v.end()) v.push_back(n.stanza);
  std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) {
    int oa = ordineStanza(a), ob = ordineStanza(b);
    return oa != ob ? oa < ob : a < b;
  });
  return v;
}

static bool cmpDisp(const Nodo* a, const Nodo* b) {
  int oa = ordineDisp(a->id), ob = ordineDisp(b->id);
  return oa != ob ? oa < ob : a->nome < b->nome;
}

static std::vector<const Nodo*> dispDi(const std::string& st) {
  std::vector<const Nodo*> v;
  for (auto& n : nodi()) if (n.stanza == st) v.push_back(&n);
  std::sort(v.begin(), v.end(), cmpDisp);
  return v;
}

// ordine completo dei dispositivi: stanze nel loro ordine, "senza stanza" in fondo.
// Le telecamere di altri sistemi (id < 0) il pannello non le conosce: restano dopo il dispositivo che le precedeva.
static void mandaDisp(const std::string& st, const std::vector<const Nodo*>& nuova) {
  std::vector<int> pos;
  auto ss = stanze();
  ss.push_back("");
  for (auto& s : ss) {
    if (s == st) for (auto n : nuova) pos.push_back(n->id);
    else for (auto n : dispDi(s)) pos.push_back(n->id);
  }
  const auto& vecchio = ordineDispLista();
  std::vector<std::pair<int, int>> est;   // {dispositivo che la precedeva (0 = in testa), telecamera}
  int prima = 0;
  for (int id : vecchio) {
    if (id > 0) prima = id;
    else est.push_back({prima, id});
  }
  std::vector<int> out;
  auto aggiungiDopo = [&](int ancora) {
    for (auto& e : est) if (e.first == ancora) { out.push_back(e.second); e.second = 0; }
  };
  aggiungiDopo(0);
  for (int id : pos) { out.push_back(id); aggiungiDopo(id); }
  for (auto& e : est) if (e.second) out.push_back(e.second);
  if (out.size() > MAX_ORDINE) out.resize(MAX_ORDINE);

  JsonDocument d;
  d["cmd"] = "ordine";
  JsonArray a = d["disp"].to<JsonArray>();
  for (int id : out) a.add(id);
  reteInvia(d);
  ordineLocale(&out, nullptr);
}

static void mandaStanze(const std::vector<std::string>& nuova) {
  // le stanze già in elenco ma senza dispositivi sul pannello (es. solo telecamere di altri sistemi) restano in fondo
  std::vector<std::string> out = nuova;
  for (auto& s : ordineStanzeLista())
    if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
  if (out.size() > 32) out.resize(32);
  JsonDocument d;
  d["cmd"] = "ordine";
  JsonArray a = d["stanze"].to<JsonArray>();
  for (auto& s : out) a.add(s.c_str());
  reteInvia(d);
  ordineLocale(nullptr, &out);
}

// ud = indice * 2 + (1 = giù)
static void sposta(lv_event_t* e) {
  int ud = (int)(intptr_t)lv_event_get_user_data(e);
  int i = ud / 2, j = (ud & 1) ? i + 1 : i - 1;
  if (inStanza) {
    auto v = dispDi(stanzaAperta);
    if (j < 0 || j >= (int)v.size()) return;
    std::swap(v[i], v[j]);
    mandaDisp(stanzaAperta, v);
  } else {
    auto v = stanze();
    if (j < 0 || j >= (int)v.size()) return;
    std::swap(v[i], v[j]);
    mandaStanze(v);
  }
}

static void costruisci();

static void apriStanza(lv_event_t* e) {
  auto v = stanze();
  size_t i = (size_t)(intptr_t)lv_event_get_user_data(e);
  if (i < v.size()) stanzaAperta = v[i];
  else stanzaAperta.clear();   // "senza stanza"
  inStanza = true;
  costruisci();
  lv_obj_scroll_to_y(cont, 0, LV_ANIM_OFF);
}

static lv_obj_t* freccia(lv_obj_t* r, const char* ic, int ud, bool attiva, int x) {
  lv_obj_t* b = bottone(r, ic, attiva ? sposta : nullptr, (void*)(intptr_t)ud, 30);
  lv_obj_set_size(b, 64, 52);
  lv_obj_align(b, LV_ALIGN_RIGHT_MID, x, 0);
  if (!attiva) { lv_obj_set_style_bg_opa(b, LV_OPA_20, 0); lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE); }
  return b;
}

static lv_obj_t* riga(const char* nome, int i, int n, bool apribile, size_t idx) {
  lv_obj_t* r = scheda(cont);
  lv_obj_set_size(r, lv_pct(100), 72);
  lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  int destra = 0;
  if (apribile) {
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    premuto(r);
    lv_obj_add_event_cb(r, apriStanza, LV_EVENT_CLICKED, (void*)(intptr_t)idx);
    lv_obj_t* fr = icona(r, MDI_CHEVRON_RIGHT, 28, C_TENUE);
    lv_obj_align(fr, LV_ALIGN_RIGHT_MID, 0, 0);
    destra = -36;
  }
  if (i >= 0) {
    freccia(r, MDI_ARROW_DOWN, i * 2 + 1, i < n - 1, destra);
    freccia(r, MDI_ARROW_UP, i * 2, i > 0, destra - 72);
    destra -= 144;
  }
  lv_obj_t* l = etichetta(r, nome, 22);
  lv_obj_set_width(l, SCHERMO_L - 60 + destra);
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
  return r;
}

// Elenco da riordinare: le stanze, oppure i dispositivi della stanza aperta. Si ridisegna solo se la "firma"
// (nomi e ordine) è cambiata, tenendo lo scorrimento.
static void costruisci() {
  std::string f = inStanza ? "D" + stanzaAperta : "S";
  auto ss = stanze();
  if (inStanza) for (auto n : dispDi(stanzaAperta)) f += "|" + std::to_string(n->id) + n->nome;
  else for (auto& s : ss) f += "|" + s;
  bool senza = false;
  for (auto& n : nodi()) if (n.stanza.empty()) senza = true;
  f += senza ? "+" : "-";
  if (f == firma) return;
  firma = f;
  int32_t sy = lv_obj_get_scroll_y(cont);
  lv_obj_clean(cont);
  if (inStanza) {
    lv_label_set_text(tit, stanzaAperta.empty() ? "Senza stanza" : stanzaAperta.c_str());
    auto v = dispDi(stanzaAperta);
    if (v.empty()) etichetta(cont, "Nessun dispositivo in questa stanza", 18, C_TENUE);
    for (size_t i = 0; i < v.size(); i++) riga(v[i]->nome.c_str(), i, v.size(), false, 0);
  } else {
    lv_label_set_text(tit, "Ordine");
    lv_obj_t* n = etichetta(cont, "Frecce = ordine delle stanze; tocca una stanza per ordinare i suoi dispositivi. "
                                  "Vale anche per la pagina e gli altri pannelli.", 16, C_TENUE);
    lv_obj_set_width(n, lv_pct(100));
    lv_label_set_long_mode(n, LV_LABEL_LONG_WRAP);
    for (size_t i = 0; i < ss.size(); i++) riga(ss[i].c_str(), i, ss.size(), true, i);
    if (senza) riga("Senza stanza (sempre in fondo)", -1, 0, true, ss.size());
  }
  lv_obj_update_layout(cont);
  lv_obj_scroll_to_y(cont, sy, LV_ANIM_OFF);
}

static void indietro(lv_event_t*) {
  if (inStanza) {
    inStanza = false;
    costruisci();
    lv_obj_scroll_to_y(cont, 0, LV_ANIM_OFF);
  } else impRiapri(0);   // gruppo Schermo
}

void ordineApri() {
  if (!scr) {
    scr = schermata();
    tit = intestazione(scr, "Ordine", indietro);
    cont = contenitore(scr);
    lv_obj_set_pos(cont, 0, 60);
    lv_obj_set_size(cont, SCHERMO_L, SCHERMO_A - 60);
    lv_obj_add_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(cont, 10, 0);
    lv_obj_set_style_pad_row(cont, 10, 0);
    lv_obj_set_style_pad_bottom(cont, 16, 0);
  }
  inStanza = false;
  firma.clear();
  costruisci();
  lv_obj_scroll_to_y(cont, 0, LV_ANIM_OFF);
  lv_screen_load(scr);
}

void ordinePoll() {
  static uint32_t v;
  if (!scr || lv_screen_active() != scr || v == verNodi) return;
  v = verNodi;
  costruisci();
}
