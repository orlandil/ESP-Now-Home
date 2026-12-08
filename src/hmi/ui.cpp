#include <esp_app_desc.h>
#include "ui.h"
#include "sensore.h"
#include "audio.h"
#include "logo_data.h"
#include "schermo.h"
#include "rete.h"
#include "foto.h"
#include "font_data.h"
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <map>
#include <algorithm>

// ---- colori (come la pagina web: blu petrolio, arancione = acceso) ----
#define C_SFONDO   0x0F1A1C
#define C_SCHEDA   0x1C2B2E
#define C_SCHEDA2  0x26393D
#define C_TESTO    0xE8F0F0
#define C_TENUE    0x8FA5A8
#define C_BLU      0x3FB8C1
#define C_PETROLIO 0x0E7C86
#define C_ACCESO   0xF28C28
#define C_ERRORE   0xE5534B

#define TESSERA_L  148
#define TESSERA_A  104

static const char* const GIORNI[] = {"Domenica", "Luned\xC3\xAC", "Marted\xC3\xAC", "Mercoled\xC3\xAC", "Gioved\xC3\xAC",
                                     "Venerd\xC3\xAC", "Sabato"};
static const char* const GG[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
static const char* const MESI[] = {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio",
                                   "agosto", "settembre", "ottobre", "novembre", "dicembre"};

static lv_obj_t *scrHome, *scrRiposo, *scrCal, *scrImp, *scrWifi, *scrFoto;

// ============================================================
// Utilità
// ============================================================
static lv_obj_t* etichetta(lv_obj_t* p, const char* t, int px, uint32_t col = C_TESTO) {
  lv_obj_t* l = lv_label_create(p);
  lv_label_set_text(l, t);
  lv_obj_set_style_text_font(l, testo(px), 0);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  return l;
}

static lv_obj_t* icona(lv_obj_t* p, const char* ic, int px, uint32_t col = C_TESTO) {
  lv_obj_t* l = lv_label_create(p);
  lv_label_set_text(l, ic);
  lv_obj_set_style_text_font(l, icone(px), 0);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  return l;
}

static lv_obj_t* contenitore(lv_obj_t* p) {
  lv_obj_t* o = lv_obj_create(p);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_set_style_radius(o, 0, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

static lv_obj_t* scheda(lv_obj_t* p, uint32_t col = C_SCHEDA) {
  lv_obj_t* o = contenitore(p);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(o, lv_color_hex(col), 0);
  lv_obj_set_style_radius(o, 14, 0);
  lv_obj_set_style_pad_all(o, 10, 0);
  return o;
}

static lv_obj_t* schermata() {
  lv_obj_t* s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_SFONDO), 0);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  return s;
}

static lv_obj_t* bottone(lv_obj_t* p, const char* t, lv_event_cb_t cb, void* ud = nullptr, int px = 20) {
  lv_obj_t* b = lv_button_create(p);
  lv_obj_set_style_radius(b, 12, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_PETROLIO), 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_t* l = etichetta(b, t, px);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}

// intestazione con "indietro" e titolo; torna = schermata da caricare
static lv_obj_t* intestazione(lv_obj_t* s, const char* titolo, lv_event_cb_t indietro) {
  lv_obj_t* b = bottone(s, MDI_CHEVRON_LEFT, indietro, nullptr, 34);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_size(b, 60, 56);
  lv_obj_set_pos(b, 0, 0);
  lv_obj_t* t = etichetta(s, titolo, 26);
  lv_obj_align(t, LV_ALIGN_TOP_LEFT, 64, 12);
  return t;
}

static bool oraValida(struct tm& t) {
  time_t o = time(nullptr);
  localtime_r(&o, &t);
  return t.tm_year > 120;
}

static String gradi(float v, int dec = 1) {
  if (isnan(v)) return "--";
  char b[16];
  snprintf(b, sizeof(b), "%.*f\xC2\xB0", dec, v);
  return b;
}

static const char* iconaMeteo(const std::string& c) {
  if (c == "sunny") return MDI_WEATHER_SUNNY;
  if (c == "clear-night") return MDI_WEATHER_NIGHT;
  if (c == "partlycloudy") return MDI_WEATHER_PARTLY_CLOUDY;
  if (c == "cloudy") return MDI_WEATHER_CLOUDY;
  if (c == "fog") return MDI_WEATHER_FOG;
  if (c == "rainy") return MDI_WEATHER_RAINY;
  if (c == "pouring") return MDI_WEATHER_POURING;
  if (c == "snowy-rainy") return MDI_WEATHER_SNOWY_RAINY;
  if (c == "snowy") return MDI_WEATHER_SNOWY;
  if (c == "lightning-rainy") return MDI_WEATHER_LIGHTNING_RAINY;
  return MDI_WEATHER_CLOUDY_ALERT;
}

// "2026-12-09" -> "Oggi", "Domani", "Gio"
static String nomeGiorno(const std::string& data) {
  struct tm t = {}, oggi;
  if (sscanf(data.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday) != 3) return "";
  t.tm_year -= 1900;
  t.tm_mon -= 1;
  t.tm_hour = 12;
  time_t g = mktime(&t);
  if (oraValida(oggi)) {
    oggi.tm_hour = 12; oggi.tm_min = oggi.tm_sec = 0;
    long d = lround(difftime(g, mktime(&oggi)) / 86400);
    if (d == 0) return "Oggi";
    if (d == 1) return "Domani";
  }
  localtime_r(&g, &t);
  return GG[t.tm_wday];
}

static float tempDi(uint16_t id) {
  if (id == ID_PANNELLO) return sensoreTemp();
  const Nodo* n = nodo(id);
  if (!n || !n->online) return NAN;
  if (!isnan(n->temp)) return n->temp;
  for (auto& m : n->misure) if (m.chiave == "temp") return m.v;
  return NAN;
}
static float umidDi(uint16_t id) {
  if (id == ID_PANNELLO) return sensoreUmid();
  const Nodo* n = nodo(id);
  if (!n || !n->online) return NAN;
  if (!isnan(n->umid)) return n->umid;
  for (auto& m : n->misure) if (m.chiave == "hum") return m.v;
  return NAN;
}

// eventi del giorno d (del mese dei calendari)
static std::vector<const Evento*> eventiDel(int d) {
  std::vector<const Evento*> v;
  for (auto& e : calendari().eventi) if (e.g0 <= d && e.g1 >= d) v.push_back(&e);
  return v;
}
static uint32_t coloreCal(int i) {
  auto& c = calendari().cal;
  return i >= 0 && i < (int)c.size() ? c[i].colore : C_BLU;
}
static int oggiNelMese() {  // giorno di oggi se i calendari sono del mese corrente, altrimenti 0
  struct tm t;
  auto& c = calendari();
  if (!oraValida(t) || c.anno != t.tm_year + 1900 || c.mese != t.tm_mon + 1) return 0;
  return t.tm_mday;
}

// ============================================================
// Avvisi in basso (messaggi dell'ESP rete)
// ============================================================
static lv_obj_t* avviso;
static uint32_t avvisoFino = 0;
static void mostraAvviso(const char* t, bool errore) {
  if (!avviso) {
    avviso = scheda(lv_layer_top(), C_SCHEDA2);
    lv_obj_set_width(avviso, 440);
    lv_obj_set_height(avviso, LV_SIZE_CONTENT);
    lv_obj_align(avviso, LV_ALIGN_BOTTOM_MID, 0, -16);
    etichetta(avviso, "", 20);
    lv_obj_set_width(lv_obj_get_child(avviso, 0), 420);
    lv_label_set_long_mode(lv_obj_get_child(avviso, 0), LV_LABEL_LONG_WRAP);
  }
  lv_obj_t* l = lv_obj_get_child(avviso, 0);
  lv_label_set_text(l, t);
  lv_obj_set_style_text_color(l, lv_color_hex(errore ? 0xFFB4AE : C_TESTO), 0);
  lv_obj_remove_flag(avviso, LV_OBJ_FLAG_HIDDEN);
  avvisoFino = millis() + 3500;
}

// ============================================================
// Home: barra, eventi, dispositivi
// ============================================================
static lv_obj_t *lblOra, *lblData, *icMeteo, *lblMeteo, *icStato, *banner, *lblBanner, *lista, *agenda;
struct Tessera { uint16_t id; int8_t ch; lv_obj_t *box, *ic, *nome, *stato; };
static std::vector<Tessera> tessere;
static std::string firma;

static void apriImp(lv_event_t*);
static void apriCal(lv_event_t*);
static void apriDettaglio(uint16_t id);
static void apriFoto(const std::string& url, const std::string& titolo, uint32_t durataMs, uint16_t campanello = 0);

static void tesseraClic(lv_event_t* e) {
  Tessera* t = (Tessera*)lv_event_get_user_data(e);
  const Nodo* n = nodo(t->id);
  if (!n || !n->online) return;
  if (n->tipo == NODE_CAMERA) { apriFoto(fotoUrl(*n), n->nome, 120000); return; }
  if (n->tipo == NODE_MOTOR || n->haTermo) { reteToggle(n->id); return; }
  if (n->haRele && t->ch >= 0) reteSet(n->id, t->ch, !((n->mask >> t->ch) & 1));
}
static void tesseraLungo(lv_event_t* e) {
  Tessera* t = (Tessera*)lv_event_get_user_data(e);
  const Nodo* n = nodo(t->id);
  if (n && (n->tipo == NODE_MOTOR || n->haTermo)) apriDettaglio(n->id);
}

static void aggiornaTessera(Tessera& t) {
  const Nodo* n = nodo(t.id);
  if (!n) return;
  const char* ic = MDI_HELP_CIRCLE;
  String st;
  bool acceso = false;
  char b[48];
  switch (n->tipo) {
    case NODE_RELAY:
      acceso = (n->mask >> std::max<int>(0, t.ch)) & 1;
      ic = acceso ? MDI_LIGHTBULB_ON : MDI_LIGHTBULB_OUTLINE;
      st = acceso ? "Acceso" : "Spento";
      break;
    case NODE_THERMO:
      acceso = n->termoModo != "off";
      ic = n->termoRaffresca ? MDI_SNOWFLAKE : (n->termoAcceso ? MDI_RADIATOR : MDI_RADIATOR_OFF);
      if (!acceso) st = "Spento \xC2\xB7 " + gradi(n->termoTemp);
      else st = gradi(n->termoTemp) + " " MDI_ARROW_RIGHT_THIN " " + gradi(n->termoSoglia);
      break;
    case NODE_MOTOR:
      acceso = n->pos > 0 || n->muove == 1;
      ic = acceso ? MDI_WINDOW_SHUTTER_OPEN : MDI_WINDOW_SHUTTER;
      if (n->muove) st = n->muove == 1 ? "Apre..." : "Chiude...";
      else if (n->pos < 0) st = "Posizione ignota";
      else if (n->pos == 0) st = "Chiuso";
      else { snprintf(b, sizeof(b), "Aperto %d %%", n->pos); st = b; }
      break;
    case NODE_PIR:
      ic = MDI_MOTION_SENSOR;
      acceso = n->attivo;
      st = n->attivo ? "Movimento" : "Calmo";
      break;
    case NODE_CONTACT:
      ic = n->attivo ? MDI_DOOR_OPEN : MDI_DOOR_CLOSED;
      acceso = n->attivo;
      st = n->attivo ? "Aperto" : "Chiuso";
      break;
    case NODE_CAMERA:
      ic = MDI_CCTV;
      st = n->haBin && n->attivo ? "Movimento" : "Tocca per vedere";
      break;
    default: {  // sensori
      ic = MDI_THERMOMETER;
      float tt = tempDi(n->id), u = umidDi(n->id);
      if (!isnan(tt)) st = gradi(tt);
      if (!isnan(u)) st += (st.length() ? "  " : "") + String((int)lroundf(u)) + " %";
      if (!st.length()) {
        for (auto& m : n->misure) {
          snprintf(b, sizeof(b), "%s %.0f", m.chiave.c_str(), m.v);
          st = b;
          break;
        }
      }
      if (!st.length()) st = "--";
    }
  }
  if (!n->online) { st = "Offline"; acceso = false; }
  if (n->battBassa) st += " " MDI_BATTERY_ALERT;
  lv_label_set_text(t.ic, ic);
  lv_label_set_text(t.stato, st.c_str());
  lv_obj_set_style_bg_color(t.box, lv_color_hex(acceso ? C_ACCESO : C_SCHEDA), 0);
  lv_obj_set_style_text_color(t.ic, lv_color_hex(acceso ? 0xFFFFFF : (n->online ? C_BLU : C_TENUE)), 0);
  lv_obj_set_style_text_color(t.stato, lv_color_hex(acceso ? 0xFFF3E6 : C_TENUE), 0);
  lv_obj_set_style_opa(t.box, n->online ? LV_OPA_COVER : LV_OPA_60, 0);
}

static void costruisciLista() {
  // elenco ordinato per stanza e nome; i relè a più canali hanno una scheda per canale
  std::vector<const Nodo*> v;
  for (auto& n : nodi()) v.push_back(&n);
  std::sort(v.begin(), v.end(), [](const Nodo* a, const Nodo* b) {
    if (a->stanza.empty() != b->stanza.empty()) return b->stanza.empty();
    if (a->stanza != b->stanza) return a->stanza < b->stanza;
    return a->nome < b->nome;
  });
  std::string f;
  for (auto n : v) f += std::to_string(n->id) + "|" + n->nome + "|" + n->stanza + "|" + std::to_string(n->tipo) + "|" + std::to_string(n->canali) + "\n";
  if (f == firma) {
    for (auto& t : tessere) aggiornaTessera(t);
    return;
  }
  firma = f;
  int32_t sy = lv_obj_get_scroll_y(lista);
  // tutto tranne la scheda degli eventi (la prima)
  while (lv_obj_get_child_count(lista) > 1) lv_obj_delete(lv_obj_get_child(lista, 1));
  tessere.clear();
  tessere.reserve(v.size() * 8);  // i puntatori alle tessere sono nei callback: il vettore non deve spostarle
  std::string stanza = "\x01";
  lv_obj_t* griglia = nullptr;
  for (auto n : v) {
    if (n->stanza != stanza) {
      stanza = n->stanza;
      lv_obj_t* h = etichetta(lista, stanza.empty() ? "Altro" : stanza.c_str(), 20, C_TENUE);
      lv_obj_set_style_pad_top(h, 6, 0);
      griglia = contenitore(lista);
      lv_obj_set_width(griglia, lv_pct(100));
      lv_obj_set_height(griglia, LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(griglia, LV_FLEX_FLOW_ROW_WRAP);
      lv_obj_set_style_pad_row(griglia, 8, 0);
      lv_obj_set_style_pad_column(griglia, 8, 0);
    }
    int canali = n->tipo == NODE_RELAY && n->canali > 1 ? n->canali : 1;
    for (int c = 0; c < canali; c++) {
      tessere.push_back({n->id, (int8_t)(n->tipo == NODE_RELAY ? c : -1)});
      Tessera& t = tessere.back();
      t.box = scheda(griglia);
      lv_obj_set_size(t.box, TESSERA_L, TESSERA_A);
      lv_obj_add_flag(t.box, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_set_style_bg_color(t.box, lv_color_hex(C_SCHEDA2), LV_STATE_PRESSED);
      t.ic = icona(t.box, "", 34);
      lv_obj_align(t.ic, LV_ALIGN_TOP_LEFT, 0, 0);
      String nome = n->nome.c_str();
      if (canali > 1) nome += " " + String(c + 1);
      t.nome = etichetta(t.box, nome.c_str(), 18);
      lv_obj_set_width(t.nome, TESSERA_L - 20);
      lv_label_set_long_mode(t.nome, LV_LABEL_LONG_DOT);
      lv_obj_align(t.nome, LV_ALIGN_BOTTOM_LEFT, 0, -20);
      t.stato = etichetta(t.box, "", 16, C_TENUE);
      lv_obj_set_width(t.stato, TESSERA_L - 20);
      lv_label_set_long_mode(t.stato, LV_LABEL_LONG_DOT);
      lv_obj_align(t.stato, LV_ALIGN_BOTTOM_LEFT, 0, 0);
      lv_obj_add_event_cb(t.box, tesseraClic, LV_EVENT_SHORT_CLICKED, &t);
      lv_obj_add_event_cb(t.box, tesseraLungo, LV_EVENT_LONG_PRESSED, &t);
      aggiornaTessera(t);
    }
  }
  if (v.empty()) {
    lv_obj_t* l = etichetta(lista, reteStato() == R_COLLEGATO ? "Nessun dispositivo: aggiungili dalla pagina web dell'ESP rete."
                                                              : "In attesa dell'ESP rete...", 20, C_TENUE);
    lv_obj_set_width(l, 440);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
  lv_obj_update_layout(lista);
  lv_obj_scroll_to_y(lista, sy, LV_ANIM_OFF);
}

// scheda degli eventi: oggi e domani (al massimo 4 righe)
static void aggiornaAgenda() {
  lv_obj_clean(agenda);
  int oggi = oggiNelMese();
  auto& c = calendari();
  if (!oggi || c.cal.empty()) { lv_obj_add_flag(agenda, LV_OBJ_FLAG_HIDDEN); return; }
  lv_obj_remove_flag(agenda, LV_OBJ_FLAG_HIDDEN);
  int righe = 0;
  for (int d = oggi; d <= oggi + 1 && righe < 4; d++) {
    auto ev = eventiDel(d);
    if (d == oggi + 1 && ev.empty()) break;
    lv_obj_t* h = etichetta(agenda, d == oggi ? MDI_CALENDAR_MONTH " Oggi" : "Domani", 18, C_TENUE);
    (void)h;
    if (ev.empty()) { etichetta(agenda, "Niente in programma", 18); righe++; }
    for (auto e : ev) {
      if (righe >= 4) break;
      lv_obj_t* r = contenitore(agenda);
      lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
      lv_obj_set_style_pad_column(r, 8, 0);
      lv_obj_t* p = contenitore(r);
      lv_obj_set_size(p, 6, 20);
      lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
      lv_obj_set_style_radius(p, 3, 0);
      lv_obj_set_style_bg_color(p, lv_color_hex(coloreCal(e->cal)), 0);
      String t = e->ora.empty() ? String("") : (String(e->ora.substr(0, 5).c_str()) + "  ");
      t += e->titolo.c_str();
      lv_obj_t* l = etichetta(r, t.c_str(), 18);
      lv_obj_set_width(l, 400);
      lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
      righe++;
    }
  }
}

static void aggiornaBarra() {
  struct tm t;
  if (oraValida(t)) {
    char b[48];
    strftime(b, sizeof(b), "%H:%M", &t);
    lv_label_set_text(lblOra, b);
    snprintf(b, sizeof(b), "%s %d %s", GIORNI[t.tm_wday], t.tm_mday, MESI[t.tm_mon]);
    lv_label_set_text(lblData, b);
  } else {
    lv_label_set_text(lblOra, "--:--");
    lv_label_set_text(lblData, "");
  }
}

static void aggiornaMeteoBarra() {
  auto& m = meteo();
  lv_label_set_text(icMeteo, m.ok ? iconaMeteo(m.cond) : "");
  lv_label_set_text(lblMeteo, m.ok ? gradi(m.temp).c_str() : "");
}

static void aggiornaStato() {
  StatoRete s = reteStato();
  lv_label_set_text(icStato, s == R_COLLEGATO ? "" : s == R_NO_WIFI ? MDI_WIFI_OFF : MDI_SERVER_NETWORK);
  if (s == R_COLLEGATO) lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
  else {
    lv_label_set_text(lblBanner, reteStatoTesto());
    lv_obj_remove_flag(banner, LV_OBJ_FLAG_HIDDEN);
  }
}

static void creaHome() {
  scrHome = schermata();
  lblOra = etichetta(scrHome, "--:--", 40);
  lv_obj_set_pos(lblOra, 14, 2);
  lblData = etichetta(scrHome, "", 16, C_TENUE);
  lv_obj_set_pos(lblData, 16, 50);
  icMeteo = icona(scrHome, "", 36, C_BLU);
  lv_obj_align(icMeteo, LV_ALIGN_TOP_RIGHT, -150, 12);
  lblMeteo = etichetta(scrHome, "", 26);
  lv_obj_align(lblMeteo, LV_ALIGN_TOP_RIGHT, -76, 16);
  icStato = icona(scrHome, "", 26, C_ERRORE);
  lv_obj_align(icStato, LV_ALIGN_TOP_RIGHT, -190, 18);
  lv_obj_t* b = bottone(scrHome, MDI_COG, apriImp, nullptr, 30);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_size(b, 60, 60);
  lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -4, 4);
  // tocco sull'ora o sulla data: calendario
  lv_obj_add_flag(lblOra, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(lblOra, apriCal, LV_EVENT_CLICKED, nullptr);

  lista = contenitore(scrHome);
  lv_obj_set_pos(lista, 0, 76);
  lv_obj_set_size(lista, SCHERMO_L, SCHERMO_A - 76);
  lv_obj_add_flag(lista, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(lista, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(lista, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_style_pad_hor(lista, 8, 0);
  lv_obj_set_style_pad_bottom(lista, 16, 0);
  lv_obj_set_style_pad_row(lista, 8, 0);
  lv_obj_set_flex_flow(lista, LV_FLEX_FLOW_COLUMN);

  agenda = scheda(lista);
  lv_obj_set_size(agenda, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(agenda, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(agenda, 4, 0);
  lv_obj_add_flag(agenda, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(agenda, apriCal, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(agenda, LV_OBJ_FLAG_HIDDEN);

  banner = scheda(scrHome, 0x5A2A26);
  lv_obj_set_size(banner, 464, LV_SIZE_CONTENT);
  lv_obj_align(banner, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_obj_add_flag(banner, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(banner, apriImp, LV_EVENT_CLICKED, nullptr);
  lblBanner = etichetta(banner, "", 20);
}

// ============================================================
// Dettaglio di termostato e motore (finestra sopra la home)
// ============================================================
static lv_obj_t* dlg;
static uint16_t dlgId;
static lv_obj_t *dlgVal, *dlgSet, *dlgSlider;
static lv_obj_t* dlgModi[3];
static float sogliaVoluta = NAN;
static uint32_t sogliaQuando = 0;
static const char* const MODI[] = {"off", "auto", "on"};

static void chiudiDettaglio(lv_event_t* = nullptr) {
  if (dlg) lv_obj_delete(dlg);
  dlg = nullptr;
  dlgId = 0;
}

static void aggiornaDettaglio() {
  const Nodo* n = nodo(dlgId);
  if (!dlg) return;
  if (!n) { chiudiDettaglio(); return; }
  char b[40];
  if (n->haTermo) {
    lv_label_set_text(dlgVal, (gradi(n->termoTemp) + (n->termoAcceso ? (n->termoRaffresca ? "  raffresca" : "  scalda") : "")).c_str());
    if (isnan(sogliaVoluta)) lv_label_set_text(dlgSet, gradi(n->termoSoglia).c_str());
    for (int i = 0; i < 3; i++)
      lv_obj_set_style_bg_color(dlgModi[i], lv_color_hex(n->termoModo == MODI[i] ? C_ACCESO : C_SCHEDA2), 0);
  } else {
    if (n->muove) snprintf(b, sizeof(b), "%s", n->muove == 1 ? "Apre..." : "Chiude...");
    else if (n->pos < 0) snprintf(b, sizeof(b), "Posizione ignota");
    else snprintf(b, sizeof(b), "%d %%", n->pos);
    lv_label_set_text(dlgVal, b);
    if (!lv_obj_has_state(dlgSlider, LV_STATE_PRESSED) && n->pos >= 0) lv_slider_set_value(dlgSlider, n->pos, LV_ANIM_OFF);
  }
}

static void sogliaPiuMeno(lv_event_t* e) {
  const Nodo* n = nodo(dlgId);
  if (!n) return;
  float base = isnan(sogliaVoluta) ? n->termoSoglia : sogliaVoluta;
  if (isnan(base)) base = 20;
  sogliaVoluta = constrain(base + (lv_event_get_user_data(e) ? 0.5f : -0.5f), -20.0f, 90.0f);
  sogliaQuando = millis();
  lv_label_set_text(dlgSet, gradi(sogliaVoluta).c_str());
}
static void modoClic(lv_event_t* e) { reteTermoModo(dlgId, MODI[(int)(intptr_t)lv_event_get_user_data(e)]); }
static void sliderRilascio(lv_event_t*) { reteMuovi(dlgId, lv_slider_get_value(dlgSlider)); }
static void motoreTasto(lv_event_t* e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  if (k == 1) reteFerma(dlgId);
  else reteMuovi(dlgId, k == 0 ? 0 : 100);
}

static void apriDettaglio(uint16_t id) {
  const Nodo* n = nodo(id);
  if (!n) return;
  chiudiDettaglio();
  dlgId = id;
  sogliaVoluta = NAN;
  dlg = contenitore(lv_layer_top());
  lv_obj_set_size(dlg, SCHERMO_L, SCHERMO_A);
  lv_obj_set_style_bg_opa(dlg, LV_OPA_70, 0);
  lv_obj_set_style_bg_color(dlg, lv_color_hex(0), 0);
  lv_obj_add_flag(dlg, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(dlg, chiudiDettaglio, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* c = scheda(dlg);
  lv_obj_set_size(c, 420, 300);
  lv_obj_center(c);
  lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);  // il tocco dentro non chiude
  lv_obj_t* t = etichetta(c, n->nome.c_str(), 24);
  lv_obj_align(t, LV_ALIGN_TOP_LEFT, 4, 0);
  lv_obj_t* x = bottone(c, MDI_CLOSE, chiudiDettaglio, nullptr, 26);
  lv_obj_set_style_bg_opa(x, LV_OPA_TRANSP, 0);
  lv_obj_set_size(x, 48, 44);
  lv_obj_align(x, LV_ALIGN_TOP_RIGHT, 6, -8);
  dlgVal = etichetta(c, "", 30, C_BLU);
  lv_obj_align(dlgVal, LV_ALIGN_TOP_LEFT, 4, 44);
  if (n->haTermo) {
    lv_obj_t* m = bottone(c, MDI_MINUS, sogliaPiuMeno, (void*)0, 32);
    lv_obj_set_size(m, 80, 64);
    lv_obj_align(m, LV_ALIGN_LEFT_MID, 10, 16);
    dlgSet = etichetta(c, "", 44);
    lv_obj_align(dlgSet, LV_ALIGN_CENTER, 0, 16);
    lv_obj_t* p = bottone(c, MDI_PLUS, sogliaPiuMeno, (void*)1, 32);
    lv_obj_set_size(p, 80, 64);
    lv_obj_align(p, LV_ALIGN_RIGHT_MID, -10, 16);
    static const char* const NOMI[] = {"Spento", "Auto", "Acceso"};
    for (int i = 0; i < 3; i++) {
      dlgModi[i] = bottone(c, NOMI[i], modoClic, (void*)(intptr_t)i, 20);
      lv_obj_set_size(dlgModi[i], 120, 50);
      lv_obj_align(dlgModi[i], LV_ALIGN_BOTTOM_LEFT, 4 + i * 132, 0);
    }
  } else {
    dlgSlider = lv_slider_create(c);
    lv_obj_set_size(dlgSlider, 360, 24);
    lv_obj_align(dlgSlider, LV_ALIGN_CENTER, 0, 10);
    lv_slider_set_range(dlgSlider, 0, 100);
    lv_obj_add_event_cb(dlgSlider, sliderRilascio, LV_EVENT_RELEASED, nullptr);
    static const char* IC[] = {MDI_ARROW_DOWN, MDI_STOP, MDI_ARROW_UP};
    for (int i = 0; i < 3; i++) {
      lv_obj_t* b = bottone(c, IC[i], motoreTasto, (void*)(intptr_t)i, 32);
      lv_obj_set_size(b, 120, 60);
      lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 4 + i * 132, 0);
    }
  }
  aggiornaDettaglio();
}

// ============================================================
// Riposo
// ============================================================
static lv_obj_t *rOra, *rData, *rTemp, *rMeteo, *rEventi;

static void svegliaDaRiposo(lv_event_t*) {
  lv_screen_load(scrHome);
  schermoLuce(imp.luce);
}

static void aggiornaRiposo() {
  struct tm t;
  if (oraValida(t)) {
    char b[48];
    strftime(b, sizeof(b), "%H:%M", &t);
    lv_label_set_text(rOra, b);
    snprintf(b, sizeof(b), "%s %d %s", GIORNI[t.tm_wday], t.tm_mday, MESI[t.tm_mon]);
    lv_label_set_text(rData, b);
  }
  String s;
  if (imp.interno) {
    s += MDI_HOME " " + gradi(tempDi(imp.interno));
    float u = umidDi(imp.interno);
    if (!isnan(u)) s += "  " + String((int)lroundf(u)) + "%";
  }
  if (imp.esterno) s += String(s.length() ? "      " : "") + MDI_THERMOMETER " " + gradi(tempDi(imp.esterno));
  lv_label_set_text(rTemp, s.c_str());
  // meteo: 3 giorni
  lv_obj_clean(rMeteo);
  for (auto& g : meteo().giorni) {
    lv_obj_t* c = contenitore(rMeteo);
    lv_obj_set_size(c, 130, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    etichetta(c, nomeGiorno(g.data).c_str(), 20, C_TENUE);
    icona(c, iconaMeteo(g.cond), 48, C_BLU);
    etichetta(c, (gradi(g.min, 0) + " / " + gradi(g.max, 0)).c_str(), 22);
    if (g.pioggia >= 30) etichetta(c, (String(MDI_UMBRELLA " ") + g.pioggia + " %").c_str(), 18, C_TENUE);
  }
  // prossimi eventi di oggi
  String ev;
  int oggi = oggiNelMese();
  if (oggi) {
    int k = 0;
    for (auto e : eventiDel(oggi)) {
      if (k++ == 3) break;
      if (ev.length()) ev += "\n";
      ev += (e->ora.empty() ? String("") : String(e->ora.substr(0, 5).c_str()) + "  ") + e->titolo.c_str();
    }
  }
  lv_label_set_text(rEventi, ev.c_str());
}

static void creaRiposo() {
  scrRiposo = schermata();
  lv_obj_set_style_bg_color(scrRiposo, lv_color_hex(0), 0);
  lv_obj_add_flag(scrRiposo, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(scrRiposo, svegliaDaRiposo, LV_EVENT_CLICKED, nullptr);
  rOra = etichetta(scrRiposo, "--:--", 110, 0xDEB887);
  lv_obj_align(rOra, LV_ALIGN_TOP_MID, 0, 8);
  rData = etichetta(scrRiposo, "", 24, C_TENUE);
  lv_obj_align(rData, LV_ALIGN_TOP_MID, 0, 140);
  rTemp = etichetta(scrRiposo, "", 30, 0xDEB887);
  lv_obj_align(rTemp, LV_ALIGN_TOP_MID, 0, 182);
  rMeteo = contenitore(scrRiposo);
  lv_obj_set_size(rMeteo, 420, LV_SIZE_CONTENT);
  lv_obj_align(rMeteo, LV_ALIGN_TOP_MID, 0, 232);
  lv_obj_set_flex_flow(rMeteo, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(rMeteo, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  rEventi = etichetta(scrRiposo, "", 20, C_TENUE);
  lv_obj_set_width(rEventi, 440);
  lv_label_set_long_mode(rEventi, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(rEventi, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(rEventi, LV_ALIGN_BOTTOM_MID, 0, -58);   // sopra il logo
  // logo ESP-NOW Home (versione per sfondi scuri, tools/hmi_logo.py) in basso a destra, un po' attenuato
  lv_obj_t* logo = lv_image_create(scrRiposo);
  lv_image_set_src(logo, &LOGO_SCURO);
  lv_obj_set_style_image_opa(logo, LV_OPA_70, 0);
  lv_obj_remove_flag(logo, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(logo, LV_ALIGN_BOTTOM_RIGHT, -14, -12);
}

// ============================================================
// Calendario
// ============================================================
static lv_obj_t *cTitolo, *cGriglia, *cEventi;
static int cGiorno = 0;

static void tornaHome(lv_event_t*) { lv_screen_load(scrHome); }

static void disegnaEventiGiorno() {
  lv_obj_clean(cEventi);
  if (!cGiorno) return;
  auto ev = eventiDel(cGiorno);
  if (ev.empty()) etichetta(cEventi, "Nessun evento", 18, C_TENUE);
  for (auto e : ev) {
    lv_obj_t* r = contenitore(cEventi);
    lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(r, 8, 0);
    lv_obj_t* p = contenitore(r);
    lv_obj_set_size(p, 6, 22);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(p, 3, 0);
    lv_obj_set_style_bg_color(p, lv_color_hex(coloreCal(e->cal)), 0);
    String t = e->ora.empty() ? String("Tutto il giorno  ") : String(e->ora.c_str()) + "  ";
    t += e->titolo.c_str();
    if (!e->luogo.empty()) t += String(" \xC2\xB7 ") + e->luogo.c_str();
    lv_obj_t* l = etichetta(r, t.c_str(), 18);
    lv_obj_set_width(l, 420);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
}

static void giornoClic(lv_event_t* e) {
  cGiorno = (int)(intptr_t)lv_event_get_user_data(e);
  uint32_t n = lv_obj_get_child_count(cGriglia);
  for (uint32_t i = 0; i < n; i++) {
    lv_obj_t* c = lv_obj_get_child(cGriglia, i);
    lv_obj_set_style_border_width(c, (intptr_t)lv_obj_get_user_data(c) == cGiorno ? 2 : 0, 0);
  }
  disegnaEventiGiorno();
}

static void disegnaCalendario() {
  auto& c = calendari();
  lv_obj_clean(cGriglia);
  lv_obj_clean(cEventi);
  if (!c.anno) { lv_label_set_text(cTitolo, "Calendario"); etichetta(cEventi, "Nessun calendario: aggiungili dalla pagina web dell'ESP rete (Impostazioni \xE2\x86\x92 Collegamenti).", 18, C_TENUE); return; }
  char b[40];
  snprintf(b, sizeof(b), "%s %d", MESI[c.mese - 1], c.anno);
  b[0] = toupper(b[0]);
  lv_label_set_text(cTitolo, b);
  struct tm t = {};
  t.tm_year = c.anno - 1900; t.tm_mon = c.mese - 1; t.tm_mday = 1; t.tm_hour = 12;
  mktime(&t);
  int primo = (t.tm_wday + 6) % 7;  // lunedì = 0
  static const int GM[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int giorni = GM[c.mese - 1] + (c.mese == 2 && ((c.anno % 4 == 0 && c.anno % 100) || c.anno % 400 == 0));
  int oggi = oggiNelMese();
  if (!cGiorno) cGiorno = oggi ? oggi : 1;
  for (int d = 1; d <= giorni; d++) {
    int k = primo + d - 1;
    lv_obj_t* cella = scheda(cGriglia, d == oggi ? C_PETROLIO : C_SCHEDA);
    lv_obj_set_style_pad_all(cella, 2, 0);
    lv_obj_set_style_radius(cella, 8, 0);
    lv_obj_set_style_border_color(cella, lv_color_hex(C_ACCESO), 0);
    lv_obj_set_style_border_width(cella, d == cGiorno ? 2 : 0, 0);
    lv_obj_set_size(cella, 62, 40);
    lv_obj_set_pos(cella, (k % 7) * 64, (k / 7) * 42);
    lv_obj_set_user_data(cella, (void*)(intptr_t)d);
    lv_obj_add_flag(cella, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(cella, giornoClic, LV_EVENT_CLICKED, (void*)(intptr_t)d);
    lv_obj_t* n = etichetta(cella, String(d).c_str(), 18);
    lv_obj_align(n, LV_ALIGN_TOP_MID, 0, 0);
    // fino a 4 pallini, uno per evento (colore del calendario)
    auto ev = eventiDel(d);
    for (size_t i = 0; i < ev.size() && i < 4; i++) {
      lv_obj_t* p = contenitore(cella);
      lv_obj_set_size(p, 7, 7);
      lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
      lv_obj_set_style_radius(p, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_bg_color(p, lv_color_hex(coloreCal(ev[i]->cal)), 0);
      lv_obj_align(p, LV_ALIGN_BOTTOM_MID, (int)(i * 10) - (int)(std::min<size_t>(ev.size(), 4) - 1) * 5, -1);
    }
  }
  disegnaEventiGiorno();
}

static void apriCal(lv_event_t*) {
  cGiorno = 0;
  disegnaCalendario();
  lv_screen_load(scrCal);
}

static void creaCal() {
  scrCal = schermata();
  cTitolo = intestazione(scrCal, "Calendario", tornaHome);
  static const char* const S[] = {"Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"};
  for (int i = 0; i < 7; i++) {
    lv_obj_t* l = etichetta(scrCal, S[i], 16, C_TENUE);
    lv_obj_set_width(l, 62);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(l, 16 + i * 64, 58);
  }
  cGriglia = contenitore(scrCal);
  lv_obj_set_pos(cGriglia, 16, 82);
  lv_obj_set_size(cGriglia, 448, 6 * 42);
  cEventi = contenitore(scrCal);
  lv_obj_set_pos(cEventi, 16, 82 + 6 * 42 + 4);
  lv_obj_set_size(cEventi, 448, SCHERMO_A - (82 + 6 * 42 + 4));
  lv_obj_add_flag(cEventi, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(cEventi, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(cEventi, 6, 0);
}

// ============================================================
// Foto (telecamere, campanello)
// ============================================================
static lv_obj_t *fImg, *fTitolo, *fStato, *fRisp, *fRispTesto;
static uint32_t fotoFino = 0;
static uint16_t fotoCampanello = 0;  // foto aperta dal campanello che suona: si può rispondere
static const uint32_t CHIAMATA_MAX_MS = 180000;

static void aggiornaRisposta() {
  bool in = reteChiamataId() != 0;
  if (!fotoCampanello) { lv_obj_add_flag(fRisp, LV_OBJ_FLAG_HIDDEN); return; }
  lv_obj_remove_flag(fRisp, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_color(fRisp, lv_color_hex(in ? C_ERRORE : 0x2F9E5B), 0);
  lv_label_set_text(fRispTesto, in ? MDI_PHONE_HANGUP "  Riaggancia"
                                   : audioHaMic() ? MDI_ACCOUNT_VOICE "  Rispondi" : MDI_VOLUME_HIGH "  Ascolta");
}

static void chiudiFoto(lv_event_t* = nullptr);
static void rispondi(lv_event_t*) {
  if (reteChiamataId()) { chiudiFoto(); return; }   // riaggancia
  reteChiamata(fotoCampanello);
  fotoFino = millis() + CHIAMATA_MAX_MS;
  aggiornaRisposta();
}
static void tocchiFoto(lv_event_t*) {  // tocco sulla foto: chiude, ma non durante una chiamata (si usa Riaggancia)
  if (!reteChiamataId()) chiudiFoto();
}

static void chiudiFoto(lv_event_t*) {
  reteChiamata(0);
  fotoCampanello = 0;
  fotoApri("");
  fotoFino = 0;
  lv_image_set_src(fImg, nullptr);
  lv_screen_load(scrHome);
}

static void apriFoto(const std::string& url, const std::string& titolo, uint32_t durataMs, uint16_t campanello) {
  chiudiDettaglio();
  fotoCampanello = campanello;
  aggiornaRisposta();
  lv_image_set_src(fImg, nullptr);
  lv_label_set_text(fTitolo, titolo.c_str());
  lv_label_set_text(fStato, url.empty() ? "Telecamera non raggiungibile" : "carico la foto...");
  fotoApri(url);
  fotoFino = millis() + durataMs;
  lv_screen_load(scrFoto);
}

static void creaFoto() {
  scrFoto = schermata();
  lv_obj_set_style_bg_color(scrFoto, lv_color_hex(0), 0);
  lv_obj_add_flag(scrFoto, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(scrFoto, tocchiFoto, LV_EVENT_CLICKED, nullptr);
  fImg = lv_image_create(scrFoto);
  lv_obj_center(fImg);
  lv_obj_remove_flag(fImg, LV_OBJ_FLAG_CLICKABLE);
  fTitolo = etichetta(scrFoto, "", 24);
  lv_obj_set_style_bg_opa(fTitolo, LV_OPA_50, 0);
  lv_obj_set_style_bg_color(fTitolo, lv_color_hex(0), 0);
  lv_obj_set_style_pad_all(fTitolo, 6, 0);
  lv_obj_align(fTitolo, LV_ALIGN_TOP_LEFT, 8, 8);
  fStato = etichetta(scrFoto, "", 18, C_TENUE);
  lv_obj_align(fStato, LV_ALIGN_BOTTOM_MID, 0, -10);
  fRisp = bottone(scrFoto, "", rispondi, nullptr, 26);
  lv_obj_set_size(fRisp, 280, 70);
  lv_obj_set_style_radius(fRisp, 35, 0);
  lv_obj_align(fRisp, LV_ALIGN_BOTTOM_MID, 0, -44);
  fRispTesto = lv_obj_get_child(fRisp, 0);
  lv_obj_add_flag(fRisp, LV_OBJ_FLAG_HIDDEN);
}

static void pollFoto() {
  if (lv_screen_active() != scrFoto) return;
  const lv_image_dsc_t* d = fotoNuova();
  if (d) {
    lv_image_set_src(fImg, d);
    // si adatta allo schermo (larghezza 480), senza ingrandire oltre il doppio
    uint32_t sc = std::min<uint32_t>(512, 256UL * SCHERMO_L / d->header.w);
    lv_image_set_scale(fImg, sc);
    lv_obj_center(fImg);
  }
  lv_label_set_text(fStato, fotoErrore());
  if (fotoFino && (int32_t)(millis() - fotoFino) > 0) chiudiFoto();
}

// ============================================================
// Impostazioni
// ============================================================
static lv_obj_t *iTastiera, *iHost, *iPin, *iWifi, *iInfo, *iLuce, *iLuceRip, *iRiposo, *iInt, *iEst;
static std::vector<uint16_t> idTemp;  // nodi con la temperatura, nell'ordine dei menu

static void apriWifi(lv_event_t*);

static void taFuoco(lv_event_t* e) {
  lv_obj_t* ta = (lv_obj_t*)lv_event_get_target(e);
  lv_keyboard_set_textarea(iTastiera, ta);
  lv_keyboard_set_mode(iTastiera, ta == iPin ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_remove_flag(iTastiera, LV_OBJ_FLAG_HIDDEN);
  lv_obj_scroll_to_view_recursive(ta, LV_ANIM_ON);
}
static void tastieraFine(lv_event_t*) {
  lv_obj_add_flag(iTastiera, LV_OBJ_FLAG_HIDDEN);
  lv_obj_t* ta = lv_keyboard_get_textarea(iTastiera);
  if (ta) lv_obj_remove_state(ta, LV_STATE_FOCUSED);
}

static void salvaRete(lv_event_t*) {
  imp.host = lv_textarea_get_text(iHost);
  imp.host.trim();
  if (!imp.host.length()) imp.host = "esp-now-home.local";
  imp.pin = lv_textarea_get_text(iPin);
  impSalva();
  tastieraFine(nullptr);
  mostraAvviso("Salvato: mi collego all'ESP rete", false);
}

static void salvaSchermo(lv_event_t*) {
  static const int RIP[] = {0, 15, 30, 60, 120, 300};
  imp.luce = lv_slider_get_value(iLuce);
  imp.luceRiposo = lv_slider_get_value(iLuceRip);
  imp.riposoS = RIP[lv_dropdown_get_selected(iRiposo)];
  uint32_t a = lv_dropdown_get_selected(iInt), b = lv_dropdown_get_selected(iEst);
  imp.interno = a && a <= idTemp.size() ? idTemp[a - 1] : 0;
  imp.esterno = b && b <= idTemp.size() ? idTemp[b - 1] : 0;
  impSalva();
  schermoLuce(imp.luce);
}

static void luceAnteprima(lv_event_t* e) {  // mentre si trascina si vede subito
  lv_obj_t* s = (lv_obj_t*)lv_event_get_target(e);
  int v = lv_slider_get_value(s);
  // la luce a riposo si vede solo finché si tiene il dito, e mai sotto il 10 %: con 0 lo schermo diventava nero
  schermoLuce(s == iLuceRip ? std::max(v, 10) : v);
}

static void riempiImp() {
  lv_textarea_set_text(iHost, imp.host.c_str());
  lv_textarea_set_text(iPin, imp.pin.c_str());
  lv_slider_set_value(iLuce, imp.luce, LV_ANIM_OFF);
  lv_slider_set_value(iLuceRip, imp.luceRiposo, LV_ANIM_OFF);
  static const int RIP[] = {0, 15, 30, 60, 120, 300};
  for (int i = 0; i < 6; i++) if (RIP[i] == imp.riposoS) lv_dropdown_set_selected(iRiposo, i);
  // sensori con la temperatura per la schermata di riposo
  idTemp.clear();
  String opz = "Nessuno";
  if (sensorePresente()) { idTemp.push_back(ID_PANNELLO); opz += "\nQuesto pannello"; }
  for (auto& n : nodi())
    if (!isnan(n.temp) || std::any_of(n.misure.begin(), n.misure.end(), [](const Misura& m) { return m.chiave == "temp"; })) {
      idTemp.push_back(n.id);
      opz += String("\n") + n.nome.c_str();
    }
  lv_dropdown_set_options(iInt, opz.c_str());
  lv_dropdown_set_options(iEst, opz.c_str());
  for (size_t i = 0; i < idTemp.size(); i++) {
    if (idTemp[i] == imp.interno) lv_dropdown_set_selected(iInt, i + 1);
    if (idTemp[i] == imp.esterno) lv_dropdown_set_selected(iEst, i + 1);
  }
}

static void aggiornaInfo() {
  char b[300];
  if (WiFi.status() == WL_CONNECTED)
    snprintf(b, sizeof(b), "Rete: %s (%d dBm)\nIndirizzo: %s\nESP rete: %s", WiFi.SSID().c_str(), WiFi.RSSI(),
             WiFi.localIP().toString().c_str(), reteStatoTesto());
  else snprintf(b, sizeof(b), "%s", reteStatoTesto());
  lv_label_set_text(iWifi, b);
  char sha[9];
  esp_app_get_elf_sha256(sha, sizeof(sha));
  snprintf(b, sizeof(b), "MAC %s\nFirmware %s\nMemoria libera: %u KB interna, %u KB PSRAM", WiFi.macAddress().c_str(),
           sha, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
  if (sensorePresente()) {
    size_t l = strlen(b);
    if (isnan(sensoreTemp())) snprintf(b + l, sizeof(b) - l, "\nSensore del pannello: in attesa della lettura");
    else snprintf(b + l, sizeof(b) - l, "\nSensore del pannello: %.1f \xC2\xB0" "C, %.0f %%", sensoreTemp(), sensoreUmid());
  }
  lv_label_set_text(iInfo, b);
}

static void apriImp(lv_event_t*) {
  riempiImp();
  aggiornaInfo();
  lv_screen_load(scrImp);
  // senza PIN (primo avvio, dopo il WiFi) si apre già sulla sezione ESP rete, in fondo; altrimenti dall'inizio
  lv_obj_t* c = lv_obj_get_parent(lv_obj_get_parent(iPin));
  if (!imp.pin.length()) { lv_obj_update_layout(c); lv_obj_scroll_to_view_recursive(iHost, LV_ANIM_OFF); }
  else lv_obj_scroll_to_y(c, 0, LV_ANIM_OFF);
}

static lv_obj_t* sezione(lv_obj_t* p, const char* titolo) {
  lv_obj_t* s = scheda(p);
  lv_obj_set_size(s, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(s, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(s, 8, 0);
  etichetta(s, titolo, 20, C_BLU);
  return s;
}

static lv_obj_t* campo(lv_obj_t* p, const char* nome, bool pin) {
  etichetta(p, nome, 16, C_TENUE);
  lv_obj_t* ta = lv_textarea_create(p);
  lv_textarea_set_one_line(ta, true);
  lv_obj_set_width(ta, lv_pct(100));
  lv_obj_set_style_text_font(ta, testo(20), 0);
  if (pin) { lv_textarea_set_password_mode(ta, true); lv_textarea_set_accepted_chars(ta, "0123456789"); lv_textarea_set_max_length(ta, 8); }
  lv_obj_add_event_cb(ta, taFuoco, LV_EVENT_FOCUSED, nullptr);
  return ta;
}

static lv_obj_t* cursore(lv_obj_t* p, const char* nome, int min) {
  etichetta(p, nome, 16, C_TENUE);
  lv_obj_t* s = lv_slider_create(p);
  lv_obj_set_width(s, lv_pct(94));
  lv_slider_set_range(s, min, 100);
  lv_obj_add_event_cb(s, luceAnteprima, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(s, salvaSchermo, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(s, salvaSchermo, LV_EVENT_PRESS_LOST, nullptr);  // dito scivolato via: salva e torna alla luce normale
  return s;
}

static lv_obj_t* menu(lv_obj_t* p, const char* nome, const char* opz) {
  etichetta(p, nome, 16, C_TENUE);
  lv_obj_t* d = lv_dropdown_create(p);
  lv_obj_set_width(d, lv_pct(100));
  lv_dropdown_set_options(d, opz);
  lv_obj_set_style_text_font(d, testo(20), 0);
  lv_obj_add_event_cb(d, salvaSchermo, LV_EVENT_VALUE_CHANGED, nullptr);
  return d;
}

static void creaImp() {
  scrImp = schermata();
  intestazione(scrImp, "Impostazioni", tornaHome);
  lv_obj_t* c = contenitore(scrImp);
  lv_obj_set_pos(c, 0, 60);
  lv_obj_set_size(c, SCHERMO_L, SCHERMO_A - 60);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(c, 10, 0);
  lv_obj_set_style_pad_row(c, 10, 0);
  lv_obj_set_style_pad_bottom(c, 220, 0);  // spazio per la tastiera

  lv_obj_t* s = sezione(c, "Schermo");
  iLuce = cursore(s, "Luminosit\xC3\xA0", 10);
  iLuceRip = cursore(s, "Luminosit\xC3\xA0 a riposo (0 = spento)", 0);
  iRiposo = menu(s, "Schermata di riposo dopo", "Mai\n15 secondi\n30 secondi\n1 minuto\n2 minuti\n5 minuti");

  s = sezione(c, "Schermata di riposo");
  iInt = menu(s, "Temperatura di casa", "Nessuno");
  iEst = menu(s, "Temperatura esterna", "Nessuno");

  s = sezione(c, "WiFi");
  iWifi = etichetta(s, "", 18);
  bottone(s, "Cambia rete", apriWifi);

  s = sezione(c, "ESP rete");
  iHost = campo(s, "Indirizzo (nome .local o IP)", false);
  iPin = campo(s, "PIN della pagina web", true);
  bottone(s, "Salva e collega", salvaRete);

  s = sezione(c, "Informazioni");
  iInfo = etichetta(s, "", 16, C_TENUE);

  iTastiera = lv_keyboard_create(scrImp);
  lv_obj_set_size(iTastiera, SCHERMO_L, 210);
  lv_obj_add_flag(iTastiera, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(iTastiera, tastieraFine, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(iTastiera, tastieraFine, LV_EVENT_CANCEL, nullptr);
}

// ---- WiFi: elenco delle reti, poi la password ----
static lv_obj_t *wLista, *wPass, *wTastiera, *wTitolo;
static String wSsid;
static std::vector<String> wReti;   // nomi delle reti nell'ordine della lista
static bool wCerca = false;

static void wifiTorna(lv_event_t*) {
  WiFi.scanDelete();
  wCerca = false;
  apriImp(nullptr);
}

static void wifiConnetti(lv_event_t*) {
  wifiUsa(wSsid, lv_textarea_get_text(wPass));
  mostraAvviso(("Mi collego a " + wSsid).c_str(), false);
  apriImp(nullptr);
}

static void wifiScelta(lv_event_t* e) {
  size_t i = (size_t)(intptr_t)lv_event_get_user_data(e);
  if (i >= wReti.size()) return;
  wSsid = wReti[i];
  lv_label_set_text(wTitolo, wSsid.c_str());
  lv_obj_add_flag(wLista, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(wPass, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(wTastiera, LV_OBJ_FLAG_HIDDEN);
  lv_textarea_set_text(wPass, wSsid == imp.ssid ? imp.pass.c_str() : "");
}

static void wifiRicerca() {
  lv_obj_clean(wLista);
  lv_list_add_text(wLista, "Cerco le reti...");
  wifiCerca();
  wCerca = true;
}

static void apriWifi(lv_event_t*) {
  lv_label_set_text(wTitolo, "Rete WiFi");
  lv_obj_remove_flag(wLista, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(wPass, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(wTastiera, LV_OBJ_FLAG_HIDDEN);
  wifiRicerca();
  lv_screen_load(scrWifi);
}

static void pollWifi() {
  if (!wCerca) return;
  std::vector<std::pair<String, int>> reti;
  int n = wifiRisultati(reti);
  if (n < 0) return;
  wCerca = false;
  lv_obj_clean(wLista);
  if (!n) lv_list_add_text(wLista, "Nessuna rete trovata");
  wReti.clear();
  for (auto& r : reti) {
    wReti.push_back(r.first);
    const char* ic = r.second > -55 ? MDI_WIFI_STRENGTH_4 : r.second > -65 ? MDI_WIFI_STRENGTH_3 : r.second > -75 ? MDI_WIFI_STRENGTH_2 : MDI_WIFI_STRENGTH_1;
    lv_obj_t* b = lv_list_add_button(wLista, nullptr, r.first.c_str());
    lv_obj_t* i = icona(b, ic, 24, C_BLU);
    lv_obj_move_to_index(i, 0);
    lv_obj_set_style_text_font(b, testo(20), 0);
    lv_obj_add_event_cb(b, wifiScelta, LV_EVENT_CLICKED, (void*)(intptr_t)(wReti.size() - 1));
  }
  lv_obj_t* b = lv_list_add_button(wLista, nullptr, "Cerca di nuovo");
  lv_obj_set_style_text_font(b, testo(20), 0);
  lv_obj_add_event_cb(b, [](lv_event_t*) { wifiRicerca(); }, LV_EVENT_CLICKED, nullptr);
}

static void creaWifi() {
  scrWifi = schermata();
  wTitolo = intestazione(scrWifi, "Rete WiFi", wifiTorna);
  wLista = lv_list_create(scrWifi);
  lv_obj_set_pos(wLista, 10, 60);
  lv_obj_set_size(wLista, SCHERMO_L - 20, SCHERMO_A - 70);
  lv_obj_set_style_bg_color(wLista, lv_color_hex(C_SCHEDA), 0);
  lv_obj_set_style_border_width(wLista, 0, 0);
  wPass = lv_textarea_create(scrWifi);
  lv_textarea_set_one_line(wPass, true);
  lv_textarea_set_password_mode(wPass, true);
  lv_textarea_set_placeholder_text(wPass, "Password");
  lv_obj_set_style_text_font(wPass, testo(22), 0);
  lv_obj_set_size(wPass, SCHERMO_L - 20, LV_SIZE_CONTENT);
  lv_obj_set_pos(wPass, 10, 70);
  wTastiera = lv_keyboard_create(scrWifi);
  lv_obj_set_size(wTastiera, SCHERMO_L, 260);
  lv_keyboard_set_textarea(wTastiera, wPass);
  lv_obj_add_event_cb(wTastiera, wifiConnetti, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(wTastiera, [](lv_event_t*) { apriWifi(nullptr); }, LV_EVENT_CANCEL, nullptr);
}

// ============================================================
void uiBegin() {
  lv_display_t* d = lv_display_get_default();
  lv_theme_t* th = lv_theme_default_init(d, lv_color_hex(C_PETROLIO), lv_color_hex(C_ACCESO), true, testo(20));
  lv_display_set_theme(d, th);
  creaHome();
  creaRiposo();
  creaCal();
  creaFoto();
  creaImp();
  creaWifi();
  aggiornaBarra();
  aggiornaStato();
  costruisciLista();
  if (!imp.ssid.length()) apriWifi(nullptr);
  else if (!imp.pin.length()) apriImp(nullptr);
  else lv_screen_load(scrHome);
  schermoLuce(imp.luce);
}

// ---- aggiornamento del firmware ----
volatile int otaPct = -1;
static lv_obj_t *scrOta, *oPct, *oBarra;

static void creaOta() {
  scrOta = schermata();
  lv_obj_set_style_bg_color(scrOta, lv_color_hex(0x000000), 0);
  lv_obj_t* ic = icona(scrOta, MDI_REFRESH, 64, C_PETROLIO);
  lv_obj_align(ic, LV_ALIGN_CENTER, 0, -110);
  lv_obj_t* t = etichetta(scrOta, "Aggiornamento del firmware", 26);
  lv_obj_align(t, LV_ALIGN_CENTER, 0, -40);
  oPct = etichetta(scrOta, "0 %", 48);
  lv_obj_align(oPct, LV_ALIGN_CENTER, 0, 20);
  oBarra = lv_bar_create(scrOta);
  lv_obj_set_size(oBarra, 360, 14);
  lv_obj_align(oBarra, LV_ALIGN_CENTER, 0, 80);
  lv_obj_set_style_bg_color(oBarra, lv_color_hex(0x24373A), 0);
  lv_obj_set_style_bg_color(oBarra, lv_color_hex(C_PETROLIO), LV_PART_INDICATOR);
  lv_bar_set_range(oBarra, 0, 100);
  lv_obj_t* n = etichetta(scrOta, "Non spegnere il pannello: al termine si riavvia da solo", 18, C_TENUE);
  lv_obj_align(n, LV_ALIGN_CENTER, 0, 130);
}

// true = aggiornamento in corso: il resto della UI si ferma
static bool pollOta() {
  static int mostrato = -1;
  int p = otaPct;
  if (p == -2) {  // fallito: si torna alla home
    otaPct = -1;
    mostrato = -1;
    lv_screen_load(scrHome);
    mostraAvviso("Aggiornamento non riuscito", true);
    return false;
  }
  if (p < 0) return false;
  if (!scrOta) creaOta();
  if (lv_screen_active() != scrOta) {
    chiudiDettaglio();
    lv_screen_load(scrOta);
    schermoSveglia();
    schermoLuce(imp.luce);
  }
  if (p == OTA_INSTALLO) {  // ricevuto tutto: si scrive la flash con lo schermo spento
    if (mostrato != p) { mostrato = p; lv_label_set_text(oPct, "Installo..."); lv_bar_set_value(oBarra, 100, LV_ANIM_OFF); }
  } else if (p / 5 != mostrato / 5 || mostrato < 0) {
    mostrato = p;
    char b[8];
    snprintf(b, sizeof(b), "%d %%", p);
    lv_label_set_text(oPct, b);
    lv_bar_set_value(oBarra, p, LV_ANIM_OFF);
  }
  return true;
}

void uiPoll() {
  if (pollOta()) return;
  static uint32_t vN = 0, vM = 0, vC = 0, vS = 0, vMsg = 0, vSuono = 0, ultimoSec = 0;
  if (verNodi != vN) {
    vN = verNodi;
    costruisciLista();
    aggiornaDettaglio();
    if (lv_screen_active() == scrRiposo) aggiornaRiposo();
  }
  if (verMeteo != vM) { vM = verMeteo; aggiornaMeteoBarra(); if (lv_screen_active() == scrRiposo) aggiornaRiposo(); }
  if (verCal != vC) {
    vC = verCal;
    aggiornaAgenda();
    if (lv_screen_active() == scrCal) disegnaCalendario();
  }
  if (verStato != vS) { vS = verStato; aggiornaStato(); if (lv_screen_active() == scrImp) aggiornaInfo(); }
  if (verMsg != vMsg) { vMsg = verMsg; if (ultimoMsg.size()) mostraAvviso(ultimoMsg.c_str(), ultimoMsgErrore); }
  if (verSuono != vSuono) {  // campanello: si accende e mostra chi c'è alla porta
    vSuono = verSuono;
    schermoSveglia();
    schermoLuce(imp.luce);
    const Nodo* n = nodo(suonatoId);
    if (!reteChiamataId()) apriFoto(n ? fotoUrl(*n) : "", std::string(MDI_DOORBELL_VIDEO " ") + suonatoNome, 60000, suonatoId);
  }
  if (millis() - ultimoSec >= 1000) {
    ultimoSec = millis();
    aggiornaBarra();
    static int giornoPrima = -1;
    struct tm t;
    if (oraValida(t) && t.tm_mday != giornoPrima) { giornoPrima = t.tm_mday; aggiornaAgenda(); }
    if (lv_screen_active() == scrRiposo) aggiornaRiposo();
    if (lv_screen_active() == scrImp) aggiornaInfo();
  }
  // soglia del termostato: si manda 0,8 s dopo l'ultimo tocco su - / +
  if (!isnan(sogliaVoluta) && millis() - sogliaQuando > 800) {
    if (dlgId) reteSoglia(dlgId, sogliaVoluta);
    sogliaVoluta = NAN;
  }
  if (avviso && avvisoFino && (int32_t)(millis() - avvisoFino) > 0) { lv_obj_add_flag(avviso, LV_OBJ_FLAG_HIDDEN); avvisoFino = 0; }
  pollFoto();
  pollWifi();
  // riposo dopo imp.riposoS secondi senza tocchi (non durante foto, impostazioni e WiFi)
  lv_obj_t* a = lv_screen_active();
  if (imp.riposoS && (a == scrHome || a == scrCal) && schermoInattivo() > (uint32_t)imp.riposoS * 1000) {
    chiudiDettaglio();
    aggiornaRiposo();
    lv_screen_load(scrRiposo);
    schermoLuce(imp.luceRiposo);
  }
}
