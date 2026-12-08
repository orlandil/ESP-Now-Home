// HMI — finestre sopra lo schermo: testo con la tastiera (nomi, stanze) e richiesta del PIN prima delle modifiche
// importanti. Stanno nel livello superiore di LVGL (lv_layer_top), sopra qualsiasi schermata.
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"

static lv_obj_t* fin;                                     // finestra aperta (una per volta)
static lv_obj_t *fTa, *fErr;
static std::function<void(const std::string&)> fTesto;   // finestra di testo
static std::function<void()> fPin;                       // finestra del PIN
static uint8_t pinSbagliati = 0;

static lv_obj_t* kAttesa;
static void chiudi() {
  kAttesa = nullptr;
  if (fin) lv_obj_delete(fin);
  fin = nullptr;
  fTesto = nullptr;
  fPin = nullptr;
}

static lv_obj_t* apri(const char* titolo) {
  chiudi();
  fin = contenitore(lv_layer_top());
  lv_obj_set_size(fin, SCHERMO_L, SCHERMO_A);
  lv_obj_set_style_bg_opa(fin, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(fin, lv_color_hex(C_SFONDO), 0);
  lv_obj_add_flag(fin, LV_OBJ_FLAG_CLICKABLE);  // i tocchi non passano alla schermata sotto
  lv_obj_t* t = etichetta(fin, titolo, 18, C_BLU);
  lv_obj_set_width(t, SCHERMO_L - 24);
  lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
  lv_obj_set_pos(t, 12, 12);
  fTa = lv_textarea_create(fin);
  lv_textarea_set_one_line(fTa, true);
  lv_obj_set_style_text_font(fTa, testo(24), 0);
  lv_obj_set_size(fTa, SCHERMO_L - 24, LV_SIZE_CONTENT);
  lv_obj_set_pos(fTa, 12, 44);
  lv_obj_add_state(fTa, LV_STATE_FOCUSED);  // cursore visibile
  fErr = etichetta(fin, "", 16, C_ERRORE);
  lv_obj_set_pos(fErr, 12, 104);
  // il dito che ha aperto la finestra (es. OK della finestra prima) non deve premere anche questa
  lv_indev_t* i = lv_indev_active();
  if (i) lv_indev_wait_release(i);
  return fin;
}

static void tastieraFine(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_CANCEL) { chiudi(); return; }
  std::string v = lv_textarea_get_text(fTa);
  if (fTesto) {
    // spazi in testa e in coda tolti, come fa la pagina
    size_t a = v.find_first_not_of(' '), b = v.find_last_not_of(' ');
    v = a == std::string::npos ? "" : v.substr(a, b - a + 1);
    auto f = fTesto;
    chiudi();
    f(v);
    return;
  }
  if (fPin) {
    if (imp.pin.length() && v != imp.pin.c_str()) {
      lv_textarea_set_text(fTa, "");
      // dopo 5 errori la finestra si chiude, come il blocco dell'ESP rete
      if (++pinSbagliati >= 5) { pinSbagliati = 0; chiudi(); mostraAvviso("PIN errato", true); return; }
      lv_label_set_text(fErr, "PIN errato");
      return;
    }
    pinSbagliati = 0;
    auto f = fPin;
    chiudi();
    f();
  }
}

// riattiva la tastiera dopo i primi istanti (vedi tastiera())
// kAttesa: tastiera ancora "sorda" (nullptr se la finestra è stata chiusa)
static void tastieraPronta(lv_timer_t* t) {
  if (kAttesa && lv_obj_is_valid(kAttesa)) lv_obj_add_flag(kAttesa, LV_OBJ_FLAG_CLICKABLE);   // la finestra può essere già stata chiusa
  kAttesa = nullptr;
  lv_timer_delete(t);
}

static lv_obj_t* tastiera(lv_keyboard_mode_t modo) {
  lv_obj_t* k = lv_keyboard_create(fin);
  // per 0,4 s non accetta tocchi: il touch a volte ripete il tocco che ha aperto la finestra, e sotto il
  // pulsante "Cambia il PIN" c'era la × del tastierino, che chiudeva subito la finestra del PIN attuale
  lv_obj_remove_flag(k, LV_OBJ_FLAG_CLICKABLE);
  kAttesa = k;
  lv_timer_create(tastieraPronta, 400, nullptr);
  lv_obj_set_size(k, SCHERMO_L, 240);
  lv_obj_align(k, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_text_font(k, testo(22), 0);
  lv_keyboard_set_mode(k, modo);
  lv_keyboard_set_textarea(k, fTa);
  lv_obj_add_event_cb(k, tastieraFine, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(k, tastieraFine, LV_EVENT_CANCEL, nullptr);
  return k;
}

// fila di pulsanti piccoli che scrivono il loro testo (lettere accentate) o lo sostituiscono (proposte)
static void scrivi(lv_event_t* e) {
  lv_obj_t* b = (lv_obj_t*)lv_event_get_target(e);
  const char* t = lv_label_get_text(lv_obj_get_child(b, 0));
  if (lv_event_get_user_data(e)) lv_textarea_set_text(fTa, t);
  else lv_textarea_add_text(fTa, t);
}
static lv_obj_t* fila(lv_obj_t* p, int y) {
  lv_obj_t* r = contenitore(p);
  lv_obj_set_size(r, SCHERMO_L - 24, 46);
  lv_obj_set_pos(r, 12, y);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r, 8, 0);
  lv_obj_add_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(r, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(r, LV_SCROLLBAR_MODE_OFF);
  return r;
}
static void tasto(lv_obj_t* r, const char* t, bool sostituisce) {
  lv_obj_t* b = bottone(r, t, scrivi, sostituisce ? (void*)1 : nullptr, 20);
  lv_obj_set_style_bg_color(b, lv_color_hex(sostituisce ? C_PETROLIO : C_SCHEDA2), 0);
  lv_obj_set_size(b, LV_SIZE_CONTENT, 42);
  lv_obj_set_style_pad_hor(b, 14, 0);
}

void chiediTesto(const char* titolo, const std::string& valore, int maxLen, std::function<void(const std::string&)> fatto,
                 const std::vector<std::string>& proposte) {
  apri(titolo);
  fTesto = fatto;
  lv_textarea_set_max_length(fTa, maxLen);
  lv_textarea_set_text(fTa, valore.c_str());
  if (!proposte.empty()) {
    lv_obj_t* r = fila(fin, 120);
    for (auto& p : proposte) tasto(r, p.c_str(), true);
  }
  lv_obj_t* r = fila(fin, proposte.empty() ? 120 : 170);
  for (const char* a : {"\xC3\xA0", "\xC3\xA8", "\xC3\xA9", "\xC3\xAC", "\xC3\xB2", "\xC3\xB9", "\xC3\x88", "'"}) tasto(r, a, false);
  tastiera(LV_KEYBOARD_MODE_TEXT_LOWER);
}

// tastierino solo con le cifre (quello di LVGL ha anche +/- e il punto), per PIN
static void tastierino() {
  lv_textarea_set_password_mode(fTa, true);
  lv_textarea_set_accepted_chars(fTa, "0123456789");
  lv_textarea_set_max_length(fTa, 8);
  lv_textarea_set_placeholder_text(fTa, "PIN");
  static const char* const MAPPA[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n",
                                      LV_SYMBOL_CLOSE, "0", LV_SYMBOL_BACKSPACE, "\n", LV_SYMBOL_OK, ""};
  static const lv_buttonmatrix_ctrl_t W1 = (lv_buttonmatrix_ctrl_t)1;
  static const lv_buttonmatrix_ctrl_t CTRL[] = {W1, W1, W1, W1, W1, W1, W1, W1, W1, W1, W1, W1, W1};
  lv_obj_t* k = tastiera(LV_KEYBOARD_MODE_USER_1);
  lv_keyboard_set_map(k, LV_KEYBOARD_MODE_USER_1, MAPPA, CTRL);
  lv_keyboard_set_mode(k, LV_KEYBOARD_MODE_USER_1);
  lv_obj_set_height(k, 300);
}

void chiediPin(const char* perche, std::function<void()> ok) {
  if (!imp.pin.length()) { ok(); return; }
  apri(perche);
  fPin = ok;
  tastierino();
}

void chiediNumero(const char* titolo, std::function<void(const std::string&)> fatto) {
  apri(titolo);
  fTesto = fatto;
  tastierino();
}
