// Gruppo: più dispositivi in una scheda sola (gruppi.h dell'ESP rete). Sulla home è una tessera; il tocco apre questa
// schermata: prima i componenti "in vista" (e quelli in allarme), gli altri con "Mostra altri N".
// Relè: il tocco lo comanda; pressione lunga, o tocco sugli altri, = dettaglio del dispositivo.
// Nome, etichette e componenti si scelgono dalla pagina.
#include "ui_int.h"
#include "rete.h"
#include "font_data.h"
#include "schermo.h"

static lv_obj_t *scr, *tit, *cont;
static uint8_t gid = 0;          // gruppo aperto, 0 = nessuno
static bool esteso = false;
static std::string firma;
struct Riga { uint16_t id; uint8_t ch; lv_obj_t *box, *valore; Attesa att; };
static std::vector<Riga> righe;

static const Gruppo* gr() {
  for (auto& g : gruppi()) if (g.id == gid) return &g;
  return nullptr;
}

const char* testoBin(const Nodo& n, bool* allarme) {
  if (allarme) *allarme = n.attivo && n.bin == "allarme";
  if (n.tipo == NODE_PIR) return n.attivo ? "Movimento" : "Calmo";
  if (n.bin == "allarme") return n.attivo ? "Allarme" : "OK";
  if (n.bin == "stato") return n.attivo ? "Attivo" : "Non attivo";
  return n.attivo ? "Aperto" : "Chiuso";
}

// valore di un componente che non è un relè
static std::string valore(const Nodo& n, bool* allarme) {
  *allarme = false;
  if (!n.online) return "Offline";
  if (n.tipo == NODE_PIR || n.tipo == NODE_CONTACT) return n.haBin ? testoBin(n, allarme) : "--";
  std::string s;
  auto piu = [&](const String& t) { if (!s.empty()) s += " \xC2\xB7 "; s += t.c_str(); };
  if (n.misure.empty()) {
    if (!isnan(n.temp)) piu(gradi(n.temp));
    if (!isnan(n.umid)) piu(String((int)lroundf(n.umid)) + " %");
  } else for (auto& m : n.misure) piu(valoreMisura(m.chiave, m.v));
  return s.empty() ? "--" : s;
}

// tessera della home: valori in vista, oppure il primo allarme
std::string gruppoTesto(const Gruppo& g, bool* allarme, bool* online) {
  std::string s;
  *allarme = false;
  *online = false;
  for (auto& c : g.m) {
    const Nodo* n = nodo(c.id);
    if (!n || !n->online) continue;
    *online = true;
    bool al = false;
    std::string v = n->tipo == NODE_RELAY ? (n->mask & 1 ? "Acceso" : "Spento") : valore(*n, &al);
    if (al) { *allarme = true; return c.et.empty() ? n->nome : c.et; }
    if (c.vista) s += (s.empty() ? "" : " \xC2\xB7 ") + v;
  }
  return *online ? s : "Offline";
}

static void aggiornaValori() {
  for (auto& r : righe) {
    const Nodo* n = nodo(r.id);
    if (!n) continue;
    bool acceso = false, al = false;
    std::string v;
    if (n->tipo == NODE_RELAY) {
      acceso = n->online && attesaStato(r.att, (n->mask >> r.ch) & 1);
      v = !n->online ? "Offline" : attesaTesto(r.att, acceso);
      al = n->online && r.att.chiesto;
    } else v = valore(*n, &al);
    lv_label_set_text(r.valore, v.c_str());
    lv_obj_set_style_bg_color(r.box, lv_color_hex(al ? C_ERRORE : acceso ? C_ACCESO : C_SCHEDA), 0);
    lv_obj_set_style_opa(r.box, n->online ? LV_OPA_COVER : LV_OPA_60, 0);
  }
}

static void rigaClic(lv_event_t* e) {
  Riga* r = (Riga*)lv_event_get_user_data(e);
  const Nodo* n = nodo(r->id);
  if (!n) return;
  if (n->tipo != NODE_RELAY) { dettaglioApri(n->id, scr); return; }
  if (!n->online || !n->haRele || !attesaTocco(r->att)) return;
  bool ora = attesaStato(r->att, (n->mask >> r->ch) & 1);
  if (!attesaConferma(r->att, n->conferma)) { aggiornaValori(); return; }
  if (!reteSet(n->id, r->ch, !ora)) return;
  attesaVia(r->att, !ora);
  aggiornaValori();
}
static void rigaLunga(lv_event_t* e) {
  Riga* r = (Riga*)lv_event_get_user_data(e);
  if (nodo(r->id)) dettaglioApri(r->id, scr);
}

// Si ridisegna solo se cambia la "firma" (componenti mostrati, nomi), altrimenti si aggiornano i valori.
static void costruisci() {
  const Gruppo* g = gr();
  if (!g) return;
  std::vector<const Componente*> v;
  int altri = 0;
  bool nascosti = false;
  std::string f = g->nome + (esteso ? "+" : "-");
  for (auto& c : g->m) {
    const Nodo* n = nodo(c.id);
    if (!n) continue;
    bool al = n->online && n->tipo == NODE_CONTACT && n->attivo && n->bin == "allarme";
    if (!c.vista) nascosti = true;
    if (!esteso && !c.vista && !al) { altri++; continue; }
    v.push_back(&c);
    f += "|" + std::to_string(c.id) + c.et + n->nome + std::to_string(n->canali);
  }
  f += "#" + std::to_string(altri);
  if (f != firma) {
    firma = f;
    int32_t sy = lv_obj_get_scroll_y(cont);
    righe.clear();
    lv_obj_clean(cont);
    righe.reserve(v.size() * 8);   // i puntatori alle righe sono nei callback
    lv_label_set_text(tit, g->nome.c_str());
    for (auto c : v) {
      const Nodo* n = nodo(c->id);
      int canali = n->tipo == NODE_RELAY && n->canali > 1 ? std::min<int>(n->canali, 8) : 1;
      for (int ch = 0; ch < canali; ch++) {
        righe.push_back({c->id, (uint8_t)ch});
        Riga& r = righe.back();
        r.box = scheda(cont);
        lv_obj_set_size(r.box, lv_pct(100), 60);
        lv_obj_remove_flag(r.box, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(r.box, LV_OBJ_FLAG_CLICKABLE);
        premuto(r.box);
        std::string nome = c->et.empty() ? n->nome : c->et;
        if (canali > 1) nome += " " + std::to_string(ch + 1);
        lv_obj_t* l = etichetta(r.box, nome.c_str(), 20);
        lv_obj_set_width(l, 250);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
        r.valore = etichetta(r.box, "", 20);
        lv_obj_set_width(r.valore, 170);
        lv_label_set_long_mode(r.valore, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(r.valore, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(r.valore, LV_ALIGN_RIGHT_MID, -4, 0);
        lv_obj_add_event_cb(r.box, rigaClic, LV_EVENT_SHORT_CLICKED, &r);
        lv_obj_add_event_cb(r.box, rigaLunga, LV_EVENT_LONG_PRESSED, &r);
      }
    }
    if (altri || (esteso && nascosti)) {
      std::string t = esteso ? "Mostra meno" : "Mostra altri " + std::to_string(altri);
      bottone(cont, t.c_str(), [](lv_event_t*) { esteso = !esteso; lv_async_call([](void*) { if (gid) costruisci(); }, nullptr); });
    }
    lv_obj_update_layout(cont);
    lv_obj_scroll_to_y(cont, sy, LV_ANIM_OFF);
  }
  aggiornaValori();
}

void gruppoApri(uint8_t id) {
  gid = id;
  if (!gr()) { gid = 0; return; }
  if (!scr) {
    scr = schermata();
    tit = intestazione(scr, "", [](lv_event_t*) { gruppoChiudi(); });
    cont = contenitore(scr);
    lv_obj_set_pos(cont, 0, 60);
    lv_obj_set_size(cont, SCHERMO_L, SCHERMO_A - 60);
    lv_obj_add_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(cont, 10, 0);
    lv_obj_set_style_pad_row(cont, 8, 0);
    lv_obj_set_style_pad_bottom(cont, 16, 0);
  }
  esteso = false;
  firma.clear();
  costruisci();
  lv_obj_scroll_to_y(cont, 0, LV_ANIM_OFF);
  lv_screen_load(scr);
}

void gruppoChiudi() {
  if (!gid) return;
  gid = 0;
  if (lv_screen_active() == scr) lv_screen_load(scrHome);
}

bool gruppoAperto() { return gid != 0; }
bool gruppoAttivo() { return gid && lv_screen_active() == scr; }

void gruppoAggiorna() {
  if (!gid) return;
  if (!gr()) { gruppoChiudi(); return; }
  costruisci();
}

void gruppoPoll() {
  static uint32_t ultimo = 0;
  if (!gid || millis() - ultimo < 200) return;
  ultimo = millis();
  for (auto& r : righe) if (attesaRivedi(r.att)) { aggiornaValori(); break; }
}
