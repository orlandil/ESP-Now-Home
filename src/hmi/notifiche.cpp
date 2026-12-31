// Riquadro della notifica del telefono ("Abbina il telefono", ancs.h): in cima allo schermo, sopra tutto.
// Chiamata in arrivo: "Rispondi" / "Rifiuta", resta finché squilla. Chiamata in corso (categoria 12, dopo la
// risposta): solo "Riaggancia", resta finché dura. Le altre: "Cancella" (anche sul telefono) e "Nascondi"
// (solo qui), spariscono da sole dopo NOTIFICA_MS.
#include "ancs.h"
#include "ui_int.h"
#include "schermo.h"

#define NOTIFICA_MS 15000

static lv_obj_t *box, *lApp, *lTitolo, *lTesto, *bPos, *bNeg, *bChiudi;
static uint32_t mostrata = 0, mostrataAt = 0, ultimoArrivo = 0, verVista = 0;
static bool chiamata = false, inCorso = false;

static void nascondi() {
  if (box) lv_obj_add_flag(box, LV_OBJ_FLAG_HIDDEN);
  mostrata = 0;
}

static void azione(lv_event_t* e) {
  bool positiva = lv_event_get_user_data(e) != nullptr;
  if (mostrata) ancsAzione(mostrata, positiva);
  nascondi();
}

static void crea() {
  box = scheda(lv_layer_top(), C_SCHEDA2);
  lv_obj_set_width(box, 456);
  lv_obj_set_height(box, LV_SIZE_CONTENT);
  lv_obj_align(box, LV_ALIGN_TOP_MID, 0, 10);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 4, 0);
  lv_obj_set_style_border_width(box, 2, 0);
  lv_obj_set_style_border_color(box, lv_color_hex(C_BLU), 0);
  lApp = etichetta(box, "", 16, C_TENUE);
  lTitolo = etichetta(box, "", 22);
  lTesto = etichetta(box, "", 18);
  for (lv_obj_t* l : {lTitolo, lTesto}) { lv_obj_set_width(l, 430); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP); }
  lv_obj_set_style_max_height(lTesto, 92, 0);   // al più 4 righe
  lv_obj_t* riga = contenitore(box);
  lv_obj_set_size(riga, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(riga, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(riga, 10, 0);
  lv_obj_set_style_pad_top(riga, 6, 0);
  bPos = bottone(riga, "Rispondi", azione, (void*)1, 20);
  lv_obj_set_style_bg_color(bPos, lv_color_hex(0x2F9E5B), 0);
  bNeg = bottone(riga, "Cancella", azione, nullptr, 20);
  bChiudi = bottone(riga, "Nascondi", [](lv_event_t*) { nascondi(); }, nullptr, 20);
  lv_obj_set_style_bg_color(bChiudi, lv_color_hex(C_SCHEDA), 0);
  for (lv_obj_t* b : {bPos, bNeg, bChiudi}) { lv_obj_set_height(b, 48); lv_obj_set_flex_grow(b, 1); }
  lv_obj_add_flag(box, LV_OBJ_FLAG_HIDDEN);
}

static void mostra(const NotificaIos& n) {
  if (!box) crea();
  chiamata = n.cat == 1;
  inCorso = n.cat == 12;
  lv_label_set_text(lApp, (n.app + (chiamata ? " · chiamata" : inCorso ? " · chiamata in corso" : "")).c_str());
  lv_label_set_text(lTitolo, n.titolo.c_str());
  lv_label_set_text(lTesto, n.testo.c_str());
  if (n.testo.empty()) lv_obj_add_flag(lTesto, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(lTesto, LV_OBJ_FLAG_HIDDEN);
  if (chiamata && n.pos) lv_obj_remove_flag(bPos, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(bPos, LV_OBJ_FLAG_HIDDEN);
  if (n.neg) lv_obj_remove_flag(bNeg, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(bNeg, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lv_obj_get_child(bNeg, 0), chiamata ? "Rifiuta" : inCorso ? "Riaggancia" : "Cancella");
  lv_obj_set_style_bg_color(bNeg, lv_color_hex(chiamata || inCorso ? C_ERRORE : C_PETROLIO), 0);
  if (chiamata || inCorso) lv_obj_add_flag(bChiudi, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(bChiudi, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(box);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_HIDDEN);
  mostrata = n.uid;
  mostrataAt = millis();
  schermoSveglia();
}

void notifichePoll() {
  if (verAncs != verVista) {
    verVista = verAncs;
    const auto& l = ancsNotifiche();
    bool ancora = false;
    const NotificaIos* nuova = nullptr;
    for (auto& n : l) {
      if (n.uid == mostrata) ancora = true;
      if (n.pronta && n.quando > ultimoArrivo && (!nuova || n.quando >= nuova->quando)) nuova = &n;
    }
    if (mostrata && !ancora) nascondi();   // tolta sul telefono (letta, cancellata, chiamata finita)
    // all'abbinamento l'iPhone manda anche le vecchie: si mostra solo quella arrivata da meno di 10 s
    if (nuova && millis() - nuova->quando < 10000) { ultimoArrivo = nuova->quando; mostra(*nuova); }
  }
  if (mostrata && !chiamata && !inCorso && millis() - mostrataAt > NOTIFICA_MS) nascondi();
  if (mostrata && chiamata && millis() - mostrataAt > 90000) nascondi();   // squilla al più 90 s (se il "via" si perde)
}
