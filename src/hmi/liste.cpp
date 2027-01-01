// HMI — liste di Alexa (spesa, cose da fare e le altre), come la pagina web. I dati arrivano dall'ESP rete (evento
// "liste", rete.cpp); le modifiche vanno con i comandi liste_* e l'ESP rete le mostra subito a tutti, poi le manda ad
// Amazon con calma. Il collegamento ad Amazon si fa dalla pagina (serve il browser).
//   - riquadro sulla home (quarta scheda fissa di "lista" in ui.cpp): la spesa da fare, solo se c'è qualcosa;
//   - schermata: una scheda per lista, "+ Aggiungi" con la tastiera, tocco su una voce = fatta / da fare,
//     cestino con conferma (secondo tocco entro 3 s), le fatte in fondo dietro "Fatte (n)".
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"
#include <algorithm>
#include <time.h>

static lv_obj_t *riq, *riqTit, *riqVoci;        // riquadro della home
static lv_obj_t *svRiq, *svTesto;                // timer e sveglie degli Echo, nella home
static bool svContano = false;                   // c'è un timer che corre: si ridisegna ogni secondo
static lv_obj_t *scr, *schede, *corpo, *nota;   // schermata
static lv_obj_t* ritorno = nullptr;              // schermata del "<"
static int sel = 0;
static bool fatteAperte = false;
static std::string daTogliere;                   // voce col cestino premuto una volta
static uint32_t togliFino = 0;
static uint32_t vDisegnata = 0xFFFFFFFF;

// ---------- riquadro della home ----------
void listeRiquadro(lv_obj_t* p) {
  riq = scheda(p);
  lv_obj_set_size(riq, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(riq, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(riq, 2, 0);
  lv_obj_add_flag(riq, LV_OBJ_FLAG_CLICKABLE);
  premuto(riq);
  lv_obj_add_event_cb(riq, [](lv_event_t*) { listeApri(0, scrHome); }, LV_EVENT_CLICKED, nullptr);
  riqTit = etichetta(riq, "", 18, C_BLU);
  riqVoci = etichetta(riq, "", 20);
  lv_obj_set_width(riqVoci, lv_pct(100));
  lv_label_set_long_mode(riqVoci, LV_LABEL_LONG_WRAP);
  for (lv_obj_t* o : {riqTit, riqVoci}) lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(riq, LV_OBJ_FLAG_HIDDEN);
}

static void aggiornaRiquadro() {
  if (!riq) return;
  const ListeAlexa& L = listeAlexa;
  std::string t;
  int n = 0;
  if (L.collegate && !L.liste.empty())
    for (auto& v : L.liste[0].voci)
      if (!v.fatta && v.attesa != 2) { if (n < 8) t += (n ? " \xC2\xB7 " : "") + v.nome; n++; }
  if (!n) { lv_obj_add_flag(riq, LV_OBJ_FLAG_HIDDEN); return; }
  if (n > 8) t += " \xC2\xB7 ...";
  char b[64];
  snprintf(b, sizeof(b), "%s (%d)", L.liste[0].nome.c_str(), n);
  lv_label_set_text(riqTit, b);
  lv_label_set_text(riqVoci, t.c_str());
  lv_obj_remove_flag(riq, LV_OBJ_FLAG_HIDDEN);
}

// ---------- timer e sveglie degli Echo ----------
void sveglieRiquadro(lv_obj_t* p) {
  svRiq = scheda(p);
  lv_obj_set_size(svRiq, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(svRiq, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(svRiq, 2, 0);
  etichetta(svRiq, "Timer e sveglie", 18, C_BLU);
  svTesto = etichetta(svRiq, "", 20);
  lv_obj_set_width(svTesto, lv_pct(100));
  lv_label_set_long_mode(svTesto, LV_LABEL_LONG_WRAP);
  lv_obj_add_flag(svRiq, LV_OBJ_FLAG_HIDDEN);
}

static void aggiornaSveglie() {
  if (!svRiq) return;
  const ListeAlexa& L = listeAlexa;
  time_t ora = time(nullptr);
  std::string t;
  svContano = false;
  for (auto& v : L.sveglie) {
    char b[40];
    if (v.tipo == 'T') {
      long s = v.pausa >= 0 ? v.pausa : std::max<long>(0, (long)(v.quando - ora));
      if (s >= 3600) snprintf(b, sizeof(b), "Timer %ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
      else snprintf(b, sizeof(b), "Timer %ld:%02ld", s / 60, s % 60);
      if (v.pausa >= 0) strlcat(b, " (in pausa)", sizeof(b));
      else svContano = true;
    } else {
      time_t q = v.quando;
      struct tm tm;
      localtime_r(&q, &tm);
      snprintf(b, sizeof(b), "%s %02d:%02d", v.tipo == 'A' ? "Sveglia" : "Promemoria", tm.tm_hour, tm.tm_min);
    }
    if (!t.empty()) t += "\n";
    t += b;
    t += " \xC2\xB7 " + v.eco;
    if (!v.nome.empty()) t += " \xC2\xB7 " + v.nome;
  }
  if (t.empty()) { lv_obj_add_flag(svRiq, LV_OBJ_FLAG_HIDDEN); return; }
  lv_label_set_text(svTesto, t.c_str());
  lv_obj_remove_flag(svRiq, LV_OBJ_FLAG_HIDDEN);
}

// ---------- schermata ----------
static void indietro(lv_event_t*) { lv_screen_load(ritorno ? ritorno : scrHome); }

static const VoceLista* voce(int i) {
  const ListeAlexa& L = listeAlexa;
  if (sel >= (int)L.liste.size() || i < 0 || i >= (int)L.liste[sel].voci.size()) return nullptr;
  return &L.liste[sel].voci[i];
}

static void tocca(lv_event_t* e) {
  const VoceLista* v = voce((int)(intptr_t)lv_event_get_user_data(e));
  if (!v) return;
  if (v->id.empty()) { mostraAvviso("Voce appena aggiunta: aspetta che arrivi da Amazon", false); return; }
  if (v->attesa == 2) return;   // la si sta togliendo
  if (!reteListe("liste_spunta", sel, v->id.c_str(), nullptr, !v->fatta)) mostraAvviso("ESP rete non collegata", true);
}

static void disegna();
static void ridisegna() { lv_async_call([](void*) { disegna(); }, nullptr); }   // mai dentro il tocco: cancella il pulsante
static void cestino(lv_event_t* e) {
  const VoceLista* v = voce((int)(intptr_t)lv_event_get_user_data(e));
  if (!v || v->id.empty() || v->attesa == 2) return;
  if (daTogliere != v->id || millis() > togliFino) {   // primo tocco: chiede conferma
    daTogliere = v->id;
    togliFino = millis() + 3000;
    ridisegna();
    return;
  }
  daTogliere.clear();
  if (!reteListe("liste_togli", sel, v->id.c_str())) mostraAvviso("ESP rete non collegata", true);
}

static void aggiungi(lv_event_t*) {
  const ListeAlexa& L = listeAlexa;
  if (sel >= (int)L.liste.size()) return;
  std::string tit = "Aggiungi a " + L.liste[sel].nome;
  int l = sel;
  chiediTesto(tit.c_str(), "", 70, [l](const std::string& t) {
    if (t.empty()) return;
    if (!reteListe("liste_aggiungi", l, nullptr, t.c_str())) mostraAvviso("ESP rete non collegata", true);
  });
}

static void riga(lv_obj_t* p, const VoceLista& v, int i) {
  lv_obj_t* r = scheda(p, C_SCHEDA2);
  lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_min_height(r, 58, 0);
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
  premuto(r);
  lv_obj_add_event_cb(r, tocca, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  lv_obj_t* c = scheda(r, v.fatta ? C_PETROLIO : C_SCHEDA);   // casella
  lv_obj_set_size(c, 30, 30);
  lv_obj_set_style_radius(c, 6, 0);
  lv_obj_set_style_pad_all(c, 0, 0);
  lv_obj_set_style_border_width(c, 2, 0);
  lv_obj_set_style_border_color(c, lv_color_hex(v.fatta ? C_PETROLIO : C_TENUE), 0);
  lv_obj_align(c, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
  if (v.fatta) lv_obj_center(icona(c, MDI_CHECK, 22, C_TESTO));
  std::string testo = v.nome;
  if (v.attesa) testo += "  " MDI_HISTORY;   // non ancora confermata da Amazon
  lv_obj_t* n = etichetta(r, testo.c_str(), 20, v.fatta || v.attesa == 2 ? C_TENUE : C_TESTO);
  if (v.attesa == 2) lv_obj_set_style_text_decor(n, LV_TEXT_DECOR_STRIKETHROUGH, 0);
  lv_obj_set_width(n, SCHERMO_L - 150);
  lv_label_set_long_mode(n, LV_LABEL_LONG_WRAP);
  lv_obj_align(n, LV_ALIGN_LEFT_MID, 44, 0);
  lv_obj_remove_flag(n, LV_OBJ_FLAG_CLICKABLE);
  if (v.id.empty() || v.attesa == 2) return;
  bool conferma = daTogliere == v.id && millis() < togliFino;
  lv_obj_t* b = bottone(r, conferma ? "Togli?" : MDI_DELETE, cestino, (void*)(intptr_t)i, conferma ? 18 : 24);
  lv_obj_set_style_bg_color(b, lv_color_hex(conferma ? C_ERRORE : C_SCHEDA2), 0);
  lv_obj_set_size(b, conferma ? 84 : 52, 46);
  lv_obj_align(b, LV_ALIGN_RIGHT_MID, 0, 0);
}

static void disegna() {
  if (!scr) return;
  vDisegnata = verListe;
  const ListeAlexa& L = listeAlexa;
  if (sel >= (int)L.liste.size()) sel = 0;
  int32_t sy = lv_obj_get_scroll_y(corpo);
  lv_obj_clean(schede);
  for (int k = 0; k < (int)L.liste.size(); k++) {
    int n = 0;
    for (auto& v : L.liste[k].voci) if (!v.fatta && v.attesa != 2) n++;
    char b[72];
    snprintf(b, sizeof(b), "%s %d", L.liste[k].nome.c_str(), n);
    lv_obj_t* t = bottone(schede, b, [](lv_event_t* e) { sel = (int)(intptr_t)lv_event_get_user_data(e); fatteAperte = false; ridisegna(); },
                          (void*)(intptr_t)k, 18);
    lv_obj_set_height(t, 44);
    lv_obj_set_style_bg_color(t, lv_color_hex(k == sel ? C_ACCESO : C_SCHEDA2), 0);
  }
  lv_obj_clean(corpo);
  if (!L.collegate) {
    lv_obj_t* l = etichetta(corpo, "Liste di Alexa non collegate: si collegano dalla pagina web dell'ESP rete "
                                   "(Impostazioni, Collegamenti, Alexa).", 20, C_TENUE);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  } else if (L.liste.empty()) {
    etichetta(corpo, L.errore.empty() ? "Leggo le liste..." : L.errore.c_str(), 20, L.errore.empty() ? C_TENUE : C_ERRORE);
  } else {
    bottone(corpo, MDI_PLUS "  Aggiungi", aggiungi, nullptr, 20);
    const auto& vv = L.liste[sel].voci;
    int fatte = 0, da = 0;
    for (int i = 0; i < (int)vv.size(); i++) { if (vv[i].fatta) fatte++; else { riga(corpo, vv[i], i); da++; } }
    if (!da) etichetta(corpo, "Niente da fare qui.", 20, C_TENUE);
    if (fatte) {
      char b[48];
      snprintf(b, sizeof(b), "%s Fatte (%d)", fatteAperte ? MDI_ARROW_UP : MDI_ARROW_DOWN, fatte);
      lv_obj_t* f = bottone(corpo, b, [](lv_event_t*) { fatteAperte = !fatteAperte; ridisegna(); }, nullptr, 18);
      lv_obj_set_style_bg_opa(f, LV_OPA_TRANSP, 0);
      if (fatteAperte) for (int i = 0; i < (int)vv.size(); i++) if (vv[i].fatta) riga(corpo, vv[i], i);
    }
  }
  std::string t;
  if (!L.sito.empty()) t = "Da " + L.sito;
  if (L.fa >= 0) {
    char b[32];
    if (L.fa < 90) snprintf(b, sizeof(b), "letta adesso");
    else if (L.fa < 5400) snprintf(b, sizeof(b), "letta %d min fa", (L.fa + 30) / 60);
    else snprintf(b, sizeof(b), "letta %d h fa", (L.fa + 1800) / 3600);
    t += (t.empty() ? "" : " \xC2\xB7 ") + std::string(b);
  }
  if (!L.errore.empty() && !L.liste.empty()) t += "\n" + L.errore;
  lv_label_set_text(nota, t.c_str());
  lv_obj_set_style_text_color(nota, lv_color_hex(L.errore.empty() ? C_TENUE : C_ERRORE), 0);
  lv_obj_update_layout(corpo);
  lv_obj_scroll_to_y(corpo, sy, LV_ANIM_OFF);
}

static void crea() {
  scr = schermata();
  intestazione(scr, "Liste di Alexa", indietro);
  schede = contenitore(scr);
  lv_obj_set_pos(schede, 0, 62);
  lv_obj_set_size(schede, SCHERMO_L, 52);
  lv_obj_set_flex_flow(schede, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_hor(schede, 10, 0);
  lv_obj_set_style_pad_column(schede, 8, 0);
  lv_obj_add_flag(schede, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(schede, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(schede, LV_SCROLLBAR_MODE_OFF);
  corpo = contenitore(scr);
  lv_obj_set_pos(corpo, 0, 118);
  lv_obj_set_size(corpo, SCHERMO_L, SCHERMO_A - 118 - 44);
  lv_obj_add_flag(corpo, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(corpo, LV_DIR_VER);
  lv_obj_set_flex_flow(corpo, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(corpo, 10, 0);
  lv_obj_set_style_pad_row(corpo, 8, 0);
  lv_obj_set_style_pad_bottom(corpo, 12, 0);
  nota = etichetta(scr, "", 16, C_TENUE);
  lv_obj_set_width(nota, SCHERMO_L - 24);
  lv_label_set_long_mode(nota, LV_LABEL_LONG_DOT);
  lv_obj_align(nota, LV_ALIGN_BOTTOM_LEFT, 12, -8);
}

void listeApri(int lista, lv_obj_t* da) {
  if (!scr) crea();
  ritorno = da;
  if (lista >= 0) sel = lista;
  daTogliere.clear();
  disegna();
  lv_obj_scroll_to_y(corpo, 0, LV_ANIM_OFF);
  lv_screen_load(scr);
  reteListe("liste_aggiorna");
}

void listePoll() {
  static uint32_t v = 0xFFFFFFFF;
  static uint32_t secondo = 0;
  if (v != verListe) { v = verListe; aggiornaRiquadro(); aggiornaSveglie(); secondo = millis(); }
  else if (svContano && millis() - secondo >= 1000) { secondo = millis(); aggiornaSveglie(); }
  if (!scr || lv_screen_active() != scr) return;
  if (vDisegnata != verListe) disegna();
  if (!daTogliere.empty() && millis() > togliFino) { daTogliere.clear(); disegna(); }   // conferma scaduta
}
