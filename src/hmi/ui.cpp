#include <esp_app_desc.h>
#include "ui.h"
#include "ui_int.h"
#include "sensore.h"
#include "audio.h"
#include "logo_data.h"
#include "schermo.h"
#include "rete.h"
#include <Preferences.h>
#include <map>
#include <algorithm>
#include <vector>
#include "foto.h"
#include "font_data.h"
#include "ancs.h"
#include "riavvio.h"
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <map>
#include <algorithm>

#define TESSERA_L  148
#define TESSERA_A  124
#define RIPOSO_LETTURA_S 300   // riposo dalle schermate da leggere: almeno 5 minuti

static const char* const GIORNI[] = {"Domenica", "Luned\xC3\xAC", "Marted\xC3\xAC", "Mercoled\xC3\xAC", "Gioved\xC3\xAC",
                                     "Venerd\xC3\xAC", "Sabato"};
static const char* const GG[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
static const char* const MESI[] = {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio",
                                   "agosto", "settembre", "ottobre", "novembre", "dicembre"};

lv_obj_t* scrHome;
static lv_obj_t *scrRiposo, *scrCal, *scrImp, *scrWifi, *scrFoto, *scrMeteo;
static void apriMeteo(int giorno);   // dettaglio del meteo (sezione Meteo)
static uint32_t coloreAllerta(int livello);   // colore di un'allerta meteo (0 = nessuna: il blu solito)
static lv_obj_t* btnEventi;          // home: eventi della microSD

// ============================================================
// Utilità
// ============================================================
lv_obj_t* etichetta(lv_obj_t* p, const char* t, int px, uint32_t col) {
  lv_obj_t* l = lv_label_create(p);
  lv_label_set_text(l, t);
  lv_obj_set_style_text_font(l, testo(px), 0);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  return l;
}

lv_obj_t* icona(lv_obj_t* p, const char* ic, int px, uint32_t col) {
  lv_obj_t* l = lv_label_create(p);
  lv_label_set_text(l, ic);
  lv_obj_set_style_text_font(l, icone(px), 0);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  return l;
}

lv_obj_t* contenitore(lv_obj_t* p) {
  lv_obj_t* o = lv_obj_create(p);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_set_style_radius(o, 0, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t* scheda(lv_obj_t* p, uint32_t col) {
  lv_obj_t* o = contenitore(p);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(o, lv_color_hex(col), 0);
  lv_obj_set_style_radius(o, 14, 0);
  lv_obj_set_style_pad_all(o, 10, 0);
  return o;
}

void premuto(lv_obj_t* o) {
  lv_obj_set_style_color_filter_dsc(o, &lv_color_filter_shade, LV_STATE_PRESSED);
  lv_obj_set_style_color_filter_opa(o, LV_OPA_30, LV_STATE_PRESSED);
}

#define ATT_DOMANDA 4000   // ms per confermare "Spegnere?"
#define ATT_FERMO    1500
#define ATT_MAX      4000
#define ATT_RIMBALZO 400
bool attesaTocco(Attesa& a) {
  if (a.tocco && millis() - a.tocco < ATT_RIMBALZO) return false;
  a.tocco = millis();
  return true;
}
void attesaVia(Attesa& a, bool on) { a.v = on; a.da = millis(); }
bool attesaConferma(Attesa& a, bool serve) {
  bool via = !serve || a.chiesto;
  a.chiesto = via ? 0 : millis() | 1;
  return via;
}
const char* attesaTesto(const Attesa& a, bool acceso) {
  if (a.chiesto) return acceso ? "Spegnere?" : "Accendere?";
  return acceso ? "Acceso" : "Spento";
}
bool attesaStato(Attesa& a, bool reale) {
  if (a.chiesto && millis() - a.chiesto >= ATT_DOMANDA) a.chiesto = 0;
  if (a.v < 0) return reale;
  uint32_t t = millis() - a.da;
  if (t < ATT_FERMO) return a.v;
  if (reale == (bool)a.v || t >= ATT_MAX) { a.v = -1; return reale; }
  return a.v;
}
bool attesaRivedi(const Attesa& a) { return (a.chiesto && millis() - a.chiesto >= ATT_DOMANDA) || a.v >= 0 && millis() - a.da >= ATT_FERMO; }

lv_obj_t* schermata() {
  lv_obj_t* s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_SFONDO), 0);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  return s;
}

lv_obj_t* bottone(lv_obj_t* p, const char* t, lv_event_cb_t cb, void* ud, int px) {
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
lv_obj_t* intestazione(lv_obj_t* s, const char* titolo, lv_event_cb_t indietro) {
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

String gradi(float v, int dec) {
  if (isnan(v)) return "--";
  char b[16];
  if (dec == 0) v = (float)lroundf(v) + 0.0f;   // -0.2 arrotondato è 0, non "-0"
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

float tempDi(uint16_t id) {
  if (id == ID_PANNELLO) return sensoreTemp();
  const Nodo* n = nodo(id);
  if (!n || !n->online) return NAN;
  if (!isnan(n->temp)) return n->temp;
  for (auto& m : n->misure) if (m.chiave == "temp") return m.v;
  return NAN;
}
float umidDi(uint16_t id) {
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
  // prima quelli di tutto il giorno, poi per ora
  std::stable_sort(v.begin(), v.end(), [](const Evento* a, const Evento* b) { return a->ora < b->ora; });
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
void mostraAvviso(const char* t, bool errore) {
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
static lv_obj_t *battRiga, *battCorpo, *battPolo, *battPieno, *battFulmine, *battPct;   // batteria dell'UPS accanto all'ora
static lv_obj_t *icBt, *rBt, *iBtSw, *iBtStato;
static uint32_t riavvioAt = 0;   // "Abbina il telefono" cambiato: riparte fra poco (dopo l'avviso)   // "Abbina il telefono": blu collegato, grigio in attesa, nascosta se spento
static lv_obj_t *lblOra, *lblData, *icMeteo, *lblMeteo, *icStato, *banner, *lblBanner, *lista, *agenda, *corrente, *lblCorrente, *avvisi, *lblAvvisi;
// att: stato mostrato subito al tocco di un relè (vedi Attesa in ui_int.h)
struct Tessera { uint16_t id; int8_t ch; lv_obj_t *box, *ic, *nome, *stato; Attesa att; uint8_t gruppo = 0; };   // gruppo: id, 0 = dispositivo
static std::vector<Tessera> tessere;
static std::string firma;

static void apriImp(lv_event_t*);
static void apriSistema(lv_event_t*);   // impostazioni aperte sul gruppo Sistema
static void apriCal(lv_event_t*);

static void aggiornaTessera(Tessera& t);

static void tesseraClic(lv_event_t* e) {
  Tessera* t = (Tessera*)lv_event_get_user_data(e);
  if (t->gruppo) { gruppoApri(t->gruppo); return; }
  const Nodo* n = nodo(t->id);
  if (!n || !n->online) return;
  if (n->tipo == NODE_CAMERA) { apriFoto(fotoUrl(*n), n->nome, 120000); return; }
  if (n->tipo == NODE_PRINTER) { dettaglioApri(n->id); return; }   // stampante: tutto nel dettaglio
  if (n->tipo == NODE_MOTOR || n->haTermo) { reteToggle(n->id); return; }
  // sensori, contatti, PIR: il tocco breve non fa nulla (il dettaglio si apre con la pressione lunga)
  if (n->haRele && t->ch >= 0) {
    if (!attesaTocco(t->att)) return;
    bool ora = attesaStato(t->att, (n->mask >> t->ch) & 1);
    if (!attesaConferma(t->att, n->conferma)) { aggiornaTessera(*t); return; }
    if (!reteSet(n->id, t->ch, !ora)) return;
    attesaVia(t->att, !ora);   // si vede subito, senza aspettare la risposta del relè (niente sfarfallio)
    aggiornaTessera(*t);
  }
}
static void tesseraLungo(lv_event_t* e) {
  Tessera* t = (Tessera*)lv_event_get_user_data(e);
  if (t->gruppo) return;   // lo apre il tocco breve
  const Nodo* n = nodo(t->id);
  if (n) dettaglioApri(n->id);
}

std::string durataTesto(int s) {
  char b[24];
  if (s >= 3600) snprintf(b, sizeof(b), "%d h %d min", s / 3600, s % 3600 / 60);
  else if (s >= 60) snprintf(b, sizeof(b), "%d min", s / 60);
  else snprintf(b, sizeof(b), "%d s", s < 0 ? 0 : s);
  return b;
}

std::string testoStampa(const Nodo& n) {
  const std::string& f = n.stFase;
  if (f == "stampa") return n.stAttesa == "M109" ? "Riscalda l'ugello" : n.stAttesa == "M190" ? "Riscalda il piatto"
                          : n.stAttesa == "G28" ? "Homing" : n.stAttesa == "G29" ? "Livellamento" : "Stampa in corso";
  if (f == "vaInPausa") return "Va in pausa...";
  if (f == "pausa") return "In pausa";
  if (f == "ferma") return "Si ferma...";
  if (f == "finita") return "Finita in " + durataTesto(n.stSec);
  if (f == "fermata") return "Fermata";
  if (f == "errore") return "Errore: " + n.stErrore;
  return n.stRisponde ? "Pronta" : n.stUsb ? "La stampante non risponde" : "Spenta o USB staccata";
}

// Icona, testo e colore di una tessera della home secondo il tipo e lo stato del dispositivo (acceso = arancione).
// Il relè usa l'attesa del tocco (Attesa) per non sfarfallare; offline = tessera attenuata.
static void aggiornaTessera(Tessera& t) {
  if (t.gruppo) {   // gruppo: valori in vista, rossa se un componente è in allarme
    for (auto& g : gruppi()) {
      if (g.id != t.gruppo) continue;
      bool al, on;
      std::string s = gruppoTesto(g, &al, &on);
      lv_label_set_text(t.ic, al ? MDI_ALERT_CIRCLE : MDI_VIEW_GRID);
      lv_label_set_text(t.stato, s.c_str());
      lv_obj_set_style_bg_color(t.box, lv_color_hex(al ? C_ERRORE : C_SCHEDA), 0);
      lv_obj_set_style_text_color(t.ic, lv_color_hex(al ? 0xFFFFFF : on ? C_BLU : C_TENUE), 0);
      lv_obj_set_style_text_color(t.stato, lv_color_hex(al ? 0xFFFFFF : C_TENUE), 0);
      lv_obj_set_style_opa(t.box, on ? LV_OPA_COVER : LV_OPA_60, 0);
    }
    return;
  }
  const Nodo* n = nodo(t.id);
  if (!n) return;
  const char* ic = MDI_HELP_CIRCLE;
  String st;
  bool acceso = false;
  char b[48];
  switch (n->tipo) {
    case NODE_RELAY:
      acceso = attesaStato(t.att, (n->mask >> std::max<int>(0, t.ch)) & 1);
      ic = acceso ? MDI_LIGHTBULB_ON : MDI_LIGHTBULB_OUTLINE;
      st = attesaTesto(t.att, acceso);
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
      if (!n->bin.empty()) ic = n->attivo ? MDI_ALERT_CIRCLE : MDI_CHECK;
      st = testoBin(*n);
      break;
    case NODE_PRINTER:
      ic = MDI_PRINTER_3D;
      acceso = n->stInCorso();
      if (!n->haStampa) st = "--";
      else if (n->stFase == "stampa" && n->stAttesa.empty()) { snprintf(b, sizeof(b), "Stampa %.0f %%", n->stPct); st = b; }
      else if (n->stFase == "pausa") { snprintf(b, sizeof(b), "In pausa %.0f %%", n->stPct); st = b; }
      else st = testoStampa(*n).c_str();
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
          st = valoreMisura(m.chiave, m.v);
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
  if (!n->online) t.att.chiesto = 0;
  lv_obj_set_style_bg_color(t.box, lv_color_hex(t.att.chiesto ? C_ERRORE : acceso ? C_ACCESO : C_SCHEDA), 0);
  lv_obj_set_style_text_color(t.ic, lv_color_hex(acceso ? 0xFFFFFF : (n->online ? C_BLU : C_TENUE)), 0);
  lv_obj_set_style_text_color(t.stato, lv_color_hex(acceso ? 0xFFF3E6 : C_TENUE), 0);
  lv_obj_set_style_opa(t.box, n->online ? LV_OPA_COVER : LV_OPA_60, 0);
}

static void costruisciLista() {
  // elenco per stanza, nell'ordine scelto sulla pagina (il resto in ordine alfabetico; "senza stanza" in fondo);
  // i relè a più canali hanno una scheda per canale
  auto v = voci();
  std::string f;
  for (auto& x : v)
    f += (x.g ? "g" + std::to_string(x.g->id) : std::to_string(x.n->id) + "|" + std::to_string(x.n->tipo) + "|" + std::to_string(x.n->canali)) +
         "|" + x.nome + "|" + x.stanza + "\n";
  if (f == firma) {
    for (auto& t : tessere) aggiornaTessera(t);
    return;
  }
  firma = f;
  int32_t sy = lv_obj_get_scroll_y(lista);
  // tutto tranne le schede fisse in cima
  while (lv_obj_get_child_count(lista) > 5) lv_obj_delete(lv_obj_get_child(lista, 5));   // 0 blackout, 1 avvisi, 2 agenda, 3 timer, 4 liste
  tessere.clear();
  tessere.reserve(v.size() * 8);  // i puntatori alle tessere sono nei callback: il vettore non deve spostarle
  std::string stanza = "\x01";
  lv_obj_t* griglia = nullptr;
  for (auto& x : v) {
    const Nodo* n = x.n;   // nullptr = gruppo
    if (x.stanza != stanza) {
      stanza = x.stanza;
      lv_obj_t* h = etichetta(lista, stanza.empty() ? "Altro" : stanza.c_str(), 20, C_TENUE);
      lv_obj_set_style_pad_top(h, 6, 0);
      griglia = contenitore(lista);
      lv_obj_set_width(griglia, lv_pct(100));
      lv_obj_set_height(griglia, LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(griglia, LV_FLEX_FLOW_ROW_WRAP);
      lv_obj_set_style_pad_row(griglia, 8, 0);
      lv_obj_set_style_pad_column(griglia, 8, 0);
    }
    int canali = n && n->tipo == NODE_RELAY && n->canali > 1 ? n->canali : 1;
    for (int c = 0; c < canali; c++) {
      tessere.push_back({(uint16_t)(n ? n->id : 0), (int8_t)(n && n->tipo == NODE_RELAY ? c : -1)});
      Tessera& t = tessere.back();
      if (x.g) t.gruppo = x.g->id;
      t.box = scheda(griglia);
      lv_obj_set_size(t.box, TESSERA_L, TESSERA_A);
      lv_obj_add_flag(t.box, LV_OBJ_FLAG_CLICKABLE);
      premuto(t.box);
      t.ic = icona(t.box, "", 34);
      lv_obj_align(t.ic, LV_ALIGN_TOP_LEFT, 0, 0);
      String nome = x.nome.c_str();
      if (canali > 1) nome += " " + String(c + 1);
      // nome sotto l'icona, al massimo 2 righe (i nomi lunghi finiscono con "...")
      t.nome = etichetta(t.box, nome.c_str(), 16);
      lv_obj_set_size(t.nome, TESSERA_L - 20, 2 * lv_font_get_line_height(testo(16)));
      lv_label_set_long_mode(t.nome, LV_LABEL_LONG_DOT);
      lv_obj_align(t.nome, LV_ALIGN_TOP_LEFT, 0, 38);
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
    lv_obj_t* l = etichetta(lista, reteStato() == R_COLLEGATO ? "Nessun dispositivo." : "In attesa dell'ESP rete...", 20, C_TENUE);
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
  int liv = 0;   // allerta meteo in corso o in arrivo: l'icona prende il suo colore
  for (auto& a : m.allerte) liv = std::max(liv, a.livello);
  lv_obj_set_style_text_color(icMeteo, lv_color_hex(coloreAllerta(liv)), 0);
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

// Blackout (alimentazione dell'ESP rete): testo della striscia rossa, "" se la corrente c'è o non si sa.
// corto = per la schermata di riposo (una riga al posto della data).
static String testoBlackout(bool corto) {
  JsonObjectConst a = sistema("alim");
  if (reteStato() != R_COLLEGATO || a.isNull() || !(a["on"] | false) || !a["corrente"].is<bool>() || a["corrente"].as<bool>()) return "";
  String t = MDI_FLASH " ";
  if (a["da"].is<uint32_t>()) {
    uint32_t sec = a["da"].as<uint32_t>() + (millis() - alimRicevuto) / 1000;
    char d[24];
    if (sec < 90) snprintf(d, sizeof(d), "%u s", (unsigned)sec);
    else if (sec < 5400) snprintf(d, sizeof(d), "%u min", (unsigned)((sec + 30) / 60));
    else snprintf(d, sizeof(d), "%u ore", (unsigned)((sec + 1800) / 3600));
    t += corto ? String("Manca la corrente da ") + d : String("Manca la corrente da ") + d + ": la centralina va a batteria";
  } else t += corto ? "Manca la corrente" : "Manca la corrente: la centralina va a batteria";
  if ((a["batt"] | false) && a["pct"].is<int>()) {
    char b[48];
    if (corto) snprintf(b, sizeof(b), " \xC2\xB7 UPS %d%%", a["pct"].as<int>());
    else snprintf(b, sizeof(b), "\nBatteria dell'UPS ~%d%% (%.2f V)", a["pct"].as<int>(), a["vBat"] | 0.0f);
    String bs = b;
    if (!corto) bs.replace(".", ",");
    t += bs;
  }
  return t;
}

// Batteria dell'UPS accanto all'ora (simbolo sopra, percentuale sotto), come accanto a "Casa" nella pagina: simbolo pieno quanto la carica, fulmine
// mentre la corrente c'è (l'UPS la ricarica), percentuale. Solo se l'ESP rete misura la batteria (pct da 2 V in su).
static void aggiornaBatteria() {
  JsonObjectConst a = sistema("alim");
  bool vede = reteStato() == R_COLLEGATO && !a.isNull() && (a["on"] | false) && (a["batt"] | false) && a["pct"].is<int>();
  static int prima = -2;
  int p = vede ? constrain(a["pct"].as<int>(), 0, 100) : -1;
  int stato = !vede || !a["corrente"].is<bool>() ? 0 : a["corrente"].as<bool>() ? 1 : 2;   // 0 non si sa, 1 carica, 2 scarica
  int firma = p * 4 + stato;
  if (vede) {   // l'ora cambia larghezza: la batteria la segue (prima dell'icona del meteo)
    lv_obj_update_layout(lblOra);
    lv_obj_align_to(battRiga, lblOra, LV_ALIGN_OUT_RIGHT_MID, 10, 2);
  }
  if (firma == prima) return;
  prima = firma;
  if (!vede) { lv_obj_add_flag(battRiga, LV_OBJ_FLAG_HIDDEN); return; }
  uint32_t col = stato == 2 && p <= 20 ? C_ERRORE : stato == 1 ? 0x4CC17D : stato == 2 ? C_ACCESO : C_TENUE;
  lv_obj_set_style_border_color(battCorpo, lv_color_hex(col), 0);
  lv_obj_set_style_bg_color(battPolo, lv_color_hex(col), 0);
  lv_obj_set_style_bg_color(battPieno, lv_color_hex(col), 0);
  lv_obj_set_style_bg_opa(battPieno, stato == 1 ? LV_OPA_40 : LV_OPA_COVER, 0);
  lv_obj_set_width(battPieno, p ? std::max(2, 26 * p / 100) : 0);
  if (stato == 1) lv_obj_remove_flag(battFulmine, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(battFulmine, LV_OBJ_FLAG_HIDDEN);
  char t[8];
  snprintf(t, sizeof(t), "%d%%", p);
  lv_label_set_text(battPct, t);
  lv_obj_set_style_text_color(battPct, lv_color_hex(col), 0);
  lv_obj_remove_flag(battRiga, LV_OBJ_FLAG_HIDDEN);
}

// striscia in cima alla home: riscritta solo quando il testo cambia (ogni secondo dall'uiPoll)
// Avvisi gravi della pagina (avvisiGravi), nella stessa striscia rossa: microSD che non funziona più, temperatura
// pericolosa nella scatola dell'ESP rete
static String testoGravi() {
  String t;
  if (reteStato() != R_COLLEGATO) return t;
  auto riga = [&](const String& r) { if (t.length()) t += "\n"; t += r; };
  if (sistema("sd")["guasta"] | false)
    riga("La microSD dell'ESP rete non funziona pi\u00F9: lo storico non viene salvato. Controlla che sia inserita bene, oppure sostituiscila.");
  JsonObjectConst f = sistema("fan");
  if ((f["livello"] | 0) == 2)
    riga("Temperatura pericolosa nella scatola dell'ESP rete (" + String((int)lroundf(f["temp"] | 0.0f)) + " \u00B0C): controlla la ventola e l'aerazione.");
  return t;
}

static void aggiornaCorrente() {
  static String prima = "-";
  String t = testoBlackout(false), g = testoGravi();
  if (g.length()) t += (t.length() ? "\n" : "") + g;
  if (t == prima) return;
  prima = t;
  if (t.length()) { lv_label_set_text(lblCorrente, t.c_str()); lv_obj_remove_flag(corrente, LV_OBJ_FLAG_HIDDEN); }
  else lv_obj_add_flag(corrente, LV_OBJ_FLAG_HIDDEN);
}

// Avvisi sulla salute del sistema, come la pagina (avvisiSalute): dispositivi troppo lontani (pochi messaggi arrivati
// o WiFi scarso), poca memoria nell'ESP rete, microSD quasi piena, batterie scariche, stampa interrotta, aggiornamento
// con errori. Tocco = dettaglio del dispositivo o Sistema.
#define LINK_SCARSO 70
static uint16_t avvisoNodo = 0;
// Avvisi che si chiudono (stampa interrotta, aggiornamento con errori): visti = toccati una volta, in NVS "avvisi"
static std::map<std::string, std::string> visti;
static std::vector<std::pair<std::string, std::string>> daChiudere;   // quelli mostrati adesso
static bool giaVisto(const std::string& k, const std::string& v) {
  auto it = visti.find(k);
  if (it == visti.end()) {
    Preferences p;
    p.begin("avvisi", true);
    it = visti.emplace(k, p.getString(k.c_str(), "").c_str()).first;
    p.end();
  }
  return it->second == v;
}
static void chiudiVisti() {
  if (daChiudere.empty()) return;
  Preferences p;
  p.begin("avvisi", false);
  for (auto& kv : daChiudere) { visti[kv.first] = kv.second; p.putString(kv.first.c_str(), kv.second.c_str()); }
  p.end();
  daChiudere.clear();
}
static String testoAvvisi(uint16_t& id) {
  String t;
  id = 0;
  int altri = 0;
  for (auto& n : nodi()) {
    if (!n.online) continue;
    char b[260];
    if (n.haMaglia && n.link >= 0 && n.link < LINK_SCARSO)
      snprintf(b, sizeof(b), "\u00AB%s\u00BB riceve solo il %d%% dei messaggi: \u00E8 troppo lontano dalla radio. Avvicinalo, "
                             "oppure metti a met\u00E0 strada un dispositivo alimentato a rete (fa da ripetitore).", n.nome.c_str(), n.link);
    else if (n.wifi && n.entitaHa.empty() && n.rssi && n.rssi <= -82)
      snprintf(b, sizeof(b), "\u00AB%s\u00BB ha il segnale WiFi scarso: avvicinalo al router o metti un ripetitore WiFi.", n.nome.c_str());
    else continue;
    if (!id) { id = n.id; t = b; } else altri++;
  }
  if (altri) t += "\nAltri " + String(altri) + " dispositivi hanno un collegamento scarso.";
  auto riga = [&](const String& r) { if (t.length()) t += "\n"; t += r; };
  daChiudere.clear();
  String scariche;
  uint16_t idScarica = 0;
  int nScariche = 0;
  for (auto& n : nodi()) {
    if (n.battBassa) { scariche += (nScariche++ ? ", \u00AB" : "\u00AB") + String(n.nome.c_str()) + "\u00BB"; idScarica = n.id; }
    if (n.haStampa && n.stFase == "errore") {   // stampa interrotta: finché non si tocca l'avviso
      std::string k = "st" + std::to_string(n.id), v = n.stFile + ":" + n.stErrore;
      if (giaVisto(k, v)) continue;
      daChiudere.push_back({k, v});
      riga("\u00AB" + String(n.nome.c_str()) + "\u00BB: stampa interrotta da un errore" + (n.stErrore.empty() ? String("") : " (" + String(n.stErrore.c_str()) + ")") + ".");
      if (!id) id = n.id;
    }
  }
  if (nScariche) {
    riga("Batteria scarica: " + scariche + ". Cambiala o ricaricala.");
    if (!id && nScariche == 1) id = idScarica;
  }
  JsonObjectConst ag = sistema("aggiorna");
  if (!(ag["attivo"] | false) && ag["passi"].is<JsonArrayConst>()) {   // aggiornamento finito con errori
    std::string err;
    for (JsonObjectConst p : ag["passi"].as<JsonArrayConst>())
      if (!strcmp(p["stato"] | "", "errore")) { if (!err.empty()) err += ", "; err += p["nome"] | ""; }
    std::string v = std::string(ag["ultima"] | "") + ":" + err;
    if (!err.empty() && !giaVisto("agg", v)) {
      daChiudere.push_back({"agg", v});
      riga("Aggiornamento finito con errori: " + String(err.c_str()) + ".");
    }
  }
  if (uint16_t kb = reteMemBassa())
    riga("L'ESP rete ha poca memoria libera (" + String(kb) + " KB): spegni qualche collegamento che non usi "
         "o riavviala togliendo e ridando corrente.");
  JsonObjectConst sd = sistema("sd");
  float mb = sd["mb"] | 0.0f, lib = sd["liberiMb"] | -1.0f;
  if ((sd["ok"] | false) && mb > 0 && lib >= 0 && lib < mb * 0.05f)
    riga("La microSD dell'ESP rete \u00E8 quasi piena (" + String((int)((mb - lib) * 100 / mb)) + "% usato): conviene una scheda pi\u00F9 grande.");
  return t;
}

static void aggiornaAvvisi() {
  static String prima = "-";
  String t = testoAvvisi(avvisoNodo);
  if (t == prima) return;
  prima = t;
  if (t.length()) { lv_label_set_text(lblAvvisi, t.c_str()); lv_obj_remove_flag(avvisi, LV_OBJ_FLAG_HIDDEN); }
  else lv_obj_add_flag(avvisi, LV_OBJ_FLAG_HIDDEN);
}

static void apriAvviso(lv_event_t* e) {
  chiudiVisti();   // toccato = visto: stampa interrotta e aggiornamento con errori spariscono
  if (avvisoNodo && nodo(avvisoNodo)) dettaglioApri(avvisoNodo);
  else apriSistema(e);
}

static void creaHome() {
  scrHome = schermata();
  lblOra = etichetta(scrHome, "--:--", 40);
  lv_obj_set_pos(lblOra, 14, 2);
  lblData = etichetta(scrHome, "", 16, C_TENUE);
  lv_obj_set_pos(lblData, 16, 50);
  battRiga = contenitore(scrHome);   // [corpo][polo] sopra, 93% sotto
  lv_obj_set_size(battRiga, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(battRiga, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(battRiga, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(battRiga, 2, 0);
  lv_obj_add_flag(battRiga, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(battRiga, 10);
  lv_obj_add_event_cb(battRiga, apriSistema, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* simbolo = contenitore(battRiga);
  lv_obj_set_size(simbolo, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(simbolo, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(simbolo, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(simbolo, 0, 0);   // il polo attaccato al corpo
  lv_obj_remove_flag(simbolo, LV_OBJ_FLAG_CLICKABLE);
  battCorpo = contenitore(simbolo);
  lv_obj_set_size(battCorpo, 34, 20);
  lv_obj_add_flag(battCorpo, LV_OBJ_FLAG_OVERFLOW_VISIBLE);   // il fulmine sporge un po'
  lv_obj_set_style_border_width(battCorpo, 2, 0);
  lv_obj_set_style_radius(battCorpo, 3, 0);
  lv_obj_set_style_pad_all(battCorpo, 2, 0);
  battPolo = contenitore(simbolo);
  lv_obj_set_size(battPolo, 3, 8);
  lv_obj_set_style_bg_opa(battPolo, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(battPolo, 1, 0);
  battPieno = contenitore(battCorpo);
  lv_obj_set_size(battPieno, 0, lv_pct(100));
  lv_obj_set_style_radius(battPieno, 1, 0);
  battFulmine = icona(battCorpo, MDI_FLASH, 14, C_TESTO);
  lv_obj_center(battFulmine);
  for (lv_obj_t* o : {battCorpo, battPolo, battPieno}) lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);   // il tocco va a battRiga
  battPct = etichetta(battRiga, "", 16);
  lv_obj_add_flag(battRiga, LV_OBJ_FLAG_HIDDEN);
  icMeteo = icona(scrHome, "", 36, C_BLU);
  lv_obj_align(icMeteo, LV_ALIGN_TOP_RIGHT, -256, 12);
  lblMeteo = etichetta(scrHome, "", 26);
  lv_obj_align(lblMeteo, LV_ALIGN_TOP_RIGHT, -182, 16);
  for (lv_obj_t* o : {icMeteo, lblMeteo}) {   // tocco sul meteo = dettaglio di oggi
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(o, 12);
    lv_obj_add_event_cb(o, [](lv_event_t*) { if (meteo().ok) apriMeteo(0); }, LV_EVENT_CLICKED, nullptr);
  }
  icStato = icona(scrHome, "", 26, C_ERRORE);
  lv_obj_align(icStato, LV_ALIGN_TOP_RIGHT, -296, 18);
  icBt = icona(scrHome, MDI_BLUETOOTH, 16, C_TENUE);   // accanto alla percentuale della batteria (aggiornaBt)
  lv_obj_add_flag(icBt, LV_OBJ_FLAG_HIDDEN);
  lv_obj_t* b = bottone(scrHome, MDI_COG, apriImp, nullptr, 30);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_size(b, 60, 60);
  lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -4, 4);
  // "Aggiungi dispositivo" (chiede il PIN), accanto alle impostazioni come nella pagina web
  b = bottone(scrHome, MDI_PLUS, [](lv_event_t*) { abbinaApri(); }, nullptr, 32);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  lv_obj_set_size(b, 60, 60);
  lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -64, 4);
  // eventi della microSD dell'ESP rete (visibile solo con la scheda pronta)
  btnEventi = bottone(scrHome, MDI_HISTORY, [](lv_event_t*) { eventiApri(0); }, nullptr, 30);
  lv_obj_set_style_bg_opa(btnEventi, LV_OPA_TRANSP, 0);
  lv_obj_set_size(btnEventi, 52, 60);
  lv_obj_align(btnEventi, LV_ALIGN_TOP_RIGHT, -122, 4);
  lv_obj_add_flag(btnEventi, LV_OBJ_FLAG_HIDDEN);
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

  // striscia rossa del blackout in cima (come la pagina web), tocco = impostazioni di Sistema
  corrente = scheda(lista, 0xC62828);
  lv_obj_set_size(corrente, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_add_flag(corrente, LV_OBJ_FLAG_CLICKABLE);
  premuto(corrente);
  lv_obj_add_event_cb(corrente, apriSistema, LV_EVENT_CLICKED, nullptr);
  lblCorrente = etichetta(corrente, "", 22, 0xFFFFFF);
  lv_obj_set_width(lblCorrente, lv_pct(100));
  lv_label_set_long_mode(lblCorrente, LV_LABEL_LONG_WRAP);
  lv_obj_add_flag(corrente, LV_OBJ_FLAG_HIDDEN);

  avvisi = scheda(lista, 0x7A4A00);   // avvisi sulla salute del sistema, arancio scuro
  lv_obj_set_size(avvisi, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_add_flag(avvisi, LV_OBJ_FLAG_CLICKABLE);
  premuto(avvisi);
  lv_obj_add_event_cb(avvisi, apriAvviso, LV_EVENT_CLICKED, nullptr);
  lblAvvisi = etichetta(avvisi, "", 18, 0xFFFFFF);
  lv_obj_set_width(lblAvvisi, lv_pct(100));
  lv_label_set_long_mode(lblAvvisi, LV_LABEL_LONG_WRAP);
  lv_obj_remove_flag(lblAvvisi, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(avvisi, LV_OBJ_FLAG_HIDDEN);

  agenda = scheda(lista);
  lv_obj_set_size(agenda, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(agenda, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(agenda, 4, 0);
  lv_obj_add_flag(agenda, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(agenda, apriCal, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(agenda, LV_OBJ_FLAG_HIDDEN);
  sveglieRiquadro(lista);   // quarta scheda fissa: timer e sveglie degli Echo
  listeRiquadro(lista);     // quinta: la spesa di Alexa

  banner = scheda(scrHome, 0x5A2A26);
  lv_obj_set_size(banner, 464, LV_SIZE_CONTENT);
  lv_obj_align(banner, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_obj_add_flag(banner, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(banner, apriImp, LV_EVENT_CLICKED, nullptr);
  lblBanner = etichetta(banner, "", 20);
}

// ============================================================
// Riposo
// ============================================================
static lv_obj_t *rOra, *rData, *rCorrente, *rTemp, *rMeteo, *rEventi, *rInfo, *rInfoSotto;

static void svegliaDaRiposo(lv_event_t*) {
  if (lv_screen_active() != scrRiposo) return;
  // il dito su uno dei giorni del meteo apre il suo dettaglio, altrove la home
  lv_indev_t* i = lv_indev_active();
  int giorno = -1;
  if (i) {
    lv_point_t p;
    lv_indev_get_point(i, &p);
    for (uint32_t k = 0; k < lv_obj_get_child_count(rMeteo); k++) {
      lv_area_t a;
      lv_obj_get_coords(lv_obj_get_child(rMeteo, k), &a);
      if (p.x >= a.x1 && p.x <= a.x2 && p.y >= a.y1 && p.y <= a.y2) giorno = k;
    }
  }
  if (giorno >= 0 && meteo().ok) apriMeteo(giorno); else lv_screen_load(scrHome);
  // lo stesso dito non deve premere niente nella nuova schermata: LVGL ignora tutto finché non si alza
  if (i) lv_indev_wait_release(i);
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
  String bo = testoBlackout(true);
  if (bo.length()) {
    if (strcmp(lv_label_get_text(rCorrente), bo.c_str())) lv_label_set_text(rCorrente, bo.c_str());
    lv_obj_remove_flag(rCorrente, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(rData, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(rCorrente, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(rData, LV_OBJ_FLAG_HIDDEN);
  }
  // dentro (casa con il termometro) e fuori (sole con il termometro), ognuno con la sua umidità se il sensore ce l'ha
  auto blocco = [](const char* icona, uint16_t id) {
    String t = String(icona) + " " + gradi(tempDi(id));
    float u = umidDi(id);
    if (!isnan(u)) t += "  " MDI_WATER_PERCENT + String((int)lroundf(u)) + "%";
    return t;
  };
  String s;
  if (imp.interno) s += blocco(MDI_HOME_THERMOMETER, imp.interno);
  if (imp.esterno) s += String(s.length() ? "    " : "") + blocco(MDI_SUN_THERMOMETER, imp.esterno);
  lv_label_set_text(rTemp, s.c_str());
  // informazione a scelta sopra il logo (una stampa 3D si vede solo mentre va)
  String ig, ip;
  if (!infoTesto(imp.info, ig, ip)) ig = ip = "";
  if (strcmp(lv_label_get_text(rInfo), ig.c_str())) lv_label_set_text(rInfo, ig.c_str());
  if (strcmp(lv_label_get_text(rInfoSotto), ip.c_str())) lv_label_set_text(rInfoSotto, ip.c_str());
  // meteo: 3 giorni, rifatti solo quando cambiano (rifarli ogni secondo faceva perdere i tocchi che li colpivano)
  static uint32_t vMeteoRip = 0xFFFFFFFF;
  if (vMeteoRip != verMeteo) {
    vMeteoRip = verMeteo;
    lv_obj_clean(rMeteo);
    for (auto& g : meteo().giorni) {
      lv_obj_t* c = contenitore(rMeteo);
      lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);   // il tocco arriva a scrRiposo, che sveglia (e apre questo giorno)
      lv_obj_set_size(c, 130, LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_style_pad_row(c, 2, 0);   // compatto: sotto ci stanno l'agenda e l'informazione a scelta
      lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      etichetta(c, nomeGiorno(g.data).c_str(), 20, C_TENUE);
      icona(c, iconaMeteo(g.cond), 40, C_BLU);
      etichetta(c, (gradi(g.min, 0) + " / " + gradi(g.max, 0)).c_str(), 22);
      if (g.pioggia >= 30) etichetta(c, (String(MDI_UMBRELLA " ") + g.pioggia + " %").c_str(), 18, C_TENUE);
    }
  }
  // prossimi eventi di oggi
  // agenda in basso a sinistra, accanto al logo: eventi di oggi (o di domani se oggi non c'è niente), max 3 righe
  int oggi = oggiNelMese();
  std::vector<const Evento*> ev;
  bool domani = false;
  if (oggi) {
    // di oggi solo quelli non ancora finiti ("18:00-18:30" finito alle 18:30; senza fine vale l'inizio)
    struct tm t;
    char adesso[6] = "00:00";
    if (oraValida(t)) strftime(adesso, sizeof(adesso), "%H:%M", &t);
    for (auto e : eventiDel(oggi)) {
      std::string fine = e->ora.size() >= 11 ? e->ora.substr(6, 5) : e->ora.substr(0, 5);
      if (e->ora.empty() || e->g1 > oggi || fine > adesso) ev.push_back(e);
    }
    if (ev.empty()) { ev = eventiDel(oggi + 1); domani = !ev.empty(); }
  }
  std::string f = domani ? "D" : "";
  for (auto e : ev) f += std::to_string(e->cal) + e->ora + e->titolo + "\n";
  static std::string firmaEv = "-";
  if (f == firmaEv) return;   // rifatta solo quando cambia (vedi il meteo sopra)
  firmaEv = f;
  lv_obj_clean(rEventi);
  int righe = 0;
  if (domani) { etichetta(rEventi, "Domani", 18, C_TENUE); righe++; }
  for (auto e : ev) {
    if (righe++ == 3) break;
    lv_obj_t* r = contenitore(rEventi);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 8, 0);
    lv_obj_t* b = contenitore(r);   // colore del calendario
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(b, 4, 22);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, 2, 0);
    const auto& cal = calendari().cal;
    lv_obj_set_style_bg_color(b, lv_color_hex(e->cal >= 0 && e->cal < (int)cal.size() ? cal[e->cal].colore : C_BLU), 0);
    String t = e->ora.empty() ? String("") : String(e->ora.substr(0, 5).c_str()) + "  ";
    t += e->titolo.c_str();
    lv_obj_t* l = etichetta(r, t.c_str(), 20, C_TESTO);
    lv_obj_set_flex_grow(l, 1);
    lv_obj_set_height(l, lv_font_get_line_height(testo(20)));   // una riga sola, i titoli lunghi finiscono con "..."
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  }
}

#define RIP_ALTO 88   // fascia in fondo: 3 righe di agenda a sinistra, informazione a scelta e logo a destra
static void creaRiposo() {
  scrRiposo = schermata();
  lv_obj_set_style_bg_color(scrRiposo, lv_color_hex(0), 0);
  lv_obj_add_flag(scrRiposo, LV_OBJ_FLAG_CLICKABLE);
  // si sveglia appena il dito tocca (non al rilascio: un tocco breve o che scivola andava perso);
  // svegliaDaRiposo fa ignorare a LVGL quel tocco fino al rilascio, così non preme niente nella home
  lv_obj_add_event_cb(scrRiposo, svegliaDaRiposo, LV_EVENT_PRESSED, nullptr);
  rOra = etichetta(scrRiposo, "--:--", 110, 0xDEB887);
  lv_obj_align(rOra, LV_ALIGN_TOP_MID, 0, 8);
  rData = etichetta(scrRiposo, "", 24, C_TENUE);
  lv_obj_align(rData, LV_ALIGN_TOP_MID, 0, 140);
  rCorrente = etichetta(scrRiposo, "", 24, 0xFF6B5E);   // durante un blackout al posto della data
  lv_obj_align(rCorrente, LV_ALIGN_TOP_MID, 0, 140);
  lv_obj_add_flag(rCorrente, LV_OBJ_FLAG_HIDDEN);
  rTemp = etichetta(scrRiposo, "", 28, 0xDEB887);   // 28: dentro e fuori con le umidità stanno in 480 px
  lv_obj_align(rTemp, LV_ALIGN_TOP_MID, 0, 182);
  rMeteo = contenitore(scrRiposo);
  lv_obj_remove_flag(rMeteo, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(rMeteo, 420, LV_SIZE_CONTENT);
  lv_obj_align(rMeteo, LV_ALIGN_TOP_MID, 0, 228);
  lv_obj_set_flex_flow(rMeteo, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(rMeteo, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  // agenda sotto il meteo, a sinistra del logo (chiesto dall'utente: più spazio per i dettagli)
  rEventi = contenitore(scrRiposo);
  lv_obj_remove_flag(rEventi, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(rEventi, 240, RIP_ALTO);
  lv_obj_align(rEventi, LV_ALIGN_BOTTOM_LEFT, 16, -12);
  lv_obj_set_flex_flow(rEventi, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(rEventi, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(rEventi, 2, 0);
  // logo ESP-NOW Home (versione per sfondi scuri, tools/hmi_logo.py) in basso a destra, un po' attenuato
  lv_obj_t* logo = lv_image_create(scrRiposo);
  lv_image_set_src(logo, &LOGO_SCURO);
  lv_obj_set_style_image_opa(logo, LV_OPA_70, 0);
  lv_obj_remove_flag(logo, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(logo, LV_ALIGN_BOTTOM_RIGHT, -14, -12);
  // informazione a scelta, centrata sul logo
  auto riga = [](int px, uint32_t col, int y) {
    lv_obj_t* l = etichetta(scrRiposo, "", px, col);
    lv_obj_set_size(l, 200, lv_font_get_line_height(testo(px)));
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(l, LV_ALIGN_BOTTOM_RIGHT, -14, y);
    return l;
  };
  rInfoSotto = riga(16, C_TENUE, -52);
  rInfo = riga(24, 0xDEB887, -72);
  rBt = icona(scrRiposo, MDI_BLUETOOTH, 24, C_TENUE);
  lv_obj_align(rBt, LV_ALIGN_TOP_RIGHT, -14, 14);
  lv_obj_add_flag(rBt, LV_OBJ_FLAG_HIDDEN);
}

static void aggiornaBt() {
  if (riavvioAt && (int32_t)(millis() - riavvioAt) >= 0) riavvia();
  static int prima = -1;
  static const char* primoStato = nullptr;
  const char* st = ancsStato();
  if (iBtStato && st != primoStato) {
    primoStato = st;
    String t = ancsAcceso() ? String("Stato: ") + st + ". Sull'iPhone: Impostazioni, Bluetooth, \"" + ancsNome() +
                                  "\", Abbina, poi consenti le notifiche."
                            : String("Spento. Acceso, il pannello mostra le notifiche dell'iPhone (WhatsApp, messaggi, chiamate).");
    lv_label_set_text(iBtStato, t.c_str());
  }
  int l = ancsLivello();
  static uint32_t posAt = 0;
  if (l && icBt && millis() - posAt > 1000) {   // segue la percentuale (cambia larghezza); senza batteria ne prende il posto
    posAt = millis();
    bool batt = !lv_obj_has_flag(battRiga, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(batt ? battRiga : lblOra);
    lv_obj_set_style_text_font(icBt, icone(batt ? 16 : 22), 0);
    if (batt) lv_obj_align_to(icBt, battPct, LV_ALIGN_OUT_RIGHT_MID, 3, 0);
    else lv_obj_align_to(icBt, lblOra, LV_ALIGN_OUT_RIGHT_MID, 10, 0);
  }
  if (l == prima) return;
  prima = l;
  for (lv_obj_t* o : {icBt, rBt}) {
    if (!o) continue;
    if (!l) { lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); continue; }
    lv_obj_set_style_text_color(o, lv_color_hex(l == 2 ? C_BLU : C_TENUE), 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
}

// ============================================================
// Meteo: dettaglio di un giorno (tocco sul meteo della home o su un giorno della schermata di riposo).
// Una sola schermata senza scorrimenti: giorni in alto, riepilogo (icona, massima/minima, pioggia, vento, UV, alba e
// tramonto), poi 12 ore ogni 2 (oggi "Adesso" e le prossime). Dati dall'evento meteo dell'ESP rete.
// ============================================================
static void tornaHome(lv_event_t*);
static lv_obj_t *mGiorni, *mCorpo;
static int meteoSel = 0;

static const char* testoMeteo(const std::string& c) {
  if (c == "sunny" || c == "clear-night") return "Sereno";
  if (c == "partlycloudy") return "Poco nuvoloso";
  if (c == "cloudy") return "Nuvoloso";
  if (c == "fog") return "Nebbia";
  if (c == "rainy") return "Pioggia";
  if (c == "pouring") return "Pioggia forte";
  if (c == "snowy-rainy") return "Pioggia e neve";
  if (c == "snowy") return "Neve";
  if (c == "lightning-rainy") return "Temporale";
  return "Tempo insolito";
}

// "2026-12-12" -> "Sabato 12 dicembre"
static String dataLunga(const std::string& data) {
  struct tm t = {};
  if (sscanf(data.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday) != 3) return "";
  t.tm_year -= 1900; t.tm_mon -= 1; t.tm_hour = 12;
  time_t g = mktime(&t);
  localtime_r(&g, &t);
  return String(GIORNI[t.tm_wday]) + " " + t.tm_mday + " " + MESI[t.tm_mon];
}

static String numero1(float v) {   // "6,4" (una cifra decimale, virgola)
  char b[16];
  snprintf(b, sizeof(b), "%.1f", v);
  for (char* c = b; *c; c++) if (*c == '.') *c = ',';
  return b;
}

// casella di un'ora: ora, icona, temperatura, probabilità di pioggia (da 10 %); larghezza fissa, 6 per riga
static void casellaOra(lv_obj_t* p, const char* ora, const char* ic, float temp, int prob, bool evidenzia) {
  lv_obj_t* c = evidenzia ? scheda(p, C_SCHEDA2) : contenitore(p);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(c, 2, 0);
  lv_obj_set_size(c, 74, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(c, 0, 0);
  etichetta(c, ora, 19, C_TENUE);
  icona(c, ic, 36, C_BLU);
  etichetta(c, gradi(temp, 0).c_str(), 23);
  etichetta(c, prob >= 10 ? (String(MDI_UMBRELLA) + prob + "%").c_str() : "", 16, C_TENUE);
}

// Tutto in una schermata, senza scorrere (chiesto dall'utente): giorni nell'intestazione, a sinistra il riepilogo,
// a destra pioggia/vento/UV/alba/tramonto, sotto 12 ore in due righe da 6 (ogni 2 ore; oggi "Adesso" e poi le
// prossime, fino alla mezzanotte).
static uint32_t coloreAllerta(int livello) { return livello >= 4 ? 0xD63031 : livello == 3 ? 0xE67E22 : livello == 2 ? 0xE0B000 : C_BLU; }
static uint32_t ariaColore(int q) {   // colori dell'indice europeo (Agenzia europea dell'ambiente)
  return q < 20 ? 0x50C8E6 : q < 40 ? 0x3CB48C : q < 60 ? 0xE6C800 : q < 80 ? 0xFF5050 : q < 100 ? 0xC0304A : 0x9B3FA8;
}
static const char* ariaTesto(int q) {
  return q < 20 ? "buona" : q < 40 ? "discreta" : q < 60 ? "moderata" : q < 80 ? "scadente" : q < 100 ? "molto scadente" : "pessima";
}

static void disegnaMeteo() {
  lv_obj_clean(mGiorni);
  lv_obj_clean(mCorpo);
  auto& m = meteo();
  if (!m.ok || m.giorni.empty()) { etichetta(mCorpo, "Previsioni non disponibili", 22, C_TENUE); return; }
  if (meteoSel >= (int)m.giorni.size()) meteoSel = 0;
  for (size_t i = 0; i < m.giorni.size(); i++) {
    lv_obj_t* b = bottone(mGiorni, nomeGiorno(m.giorni[i].data).c_str(), [](lv_event_t* e) {
      meteoSel = (int)(intptr_t)lv_event_get_user_data(e);
      // si ridisegna dopo: cancellare il pulsante dentro il suo stesso evento lo lasciava bianco (memoria già liberata)
      lv_async_call([](void*) { disegnaMeteo(); }, nullptr);
    }, (void*)(intptr_t)i, 20);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_height(b, 44);
    lv_obj_set_style_bg_color(b, lv_color_hex((int)i == meteoSel ? C_ACCESO : C_SCHEDA2), 0);
  }
  const GiornoMeteo& g = m.giorni[meteoSel];
  // in alto: riepilogo a sinistra, voci a destra
  lv_obj_t* su = contenitore(mCorpo);
  lv_obj_set_size(su, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(su, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(su, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* sx = contenitore(su);
  lv_obj_set_size(sx, 226, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(sx, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(sx, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* r = contenitore(sx);
  lv_obj_set_size(r, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(r, 10, 0);
  icona(r, iconaMeteo(g.cond), 68, C_BLU);
  etichetta(r, (gradi(g.max, 0) + " / " + gradi(g.min, 0)).c_str(), 32);
  etichetta(sx, testoMeteo(g.cond), 24);
  lv_obj_t* d = etichetta(sx, dataLunga(g.data).c_str(), 18, C_TENUE);
  lv_obj_set_width(d, 226);
  lv_label_set_long_mode(d, LV_LABEL_LONG_DOT);
  lv_obj_t* dx = contenitore(su);
  lv_obj_set_size(dx, 214, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(dx, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(dx, 0, 0);
  auto voce = [&](const String& t) { etichetta(dx, t.c_str(), 21, C_TENUE); };
  if (g.pioggia >= 0)
    voce(String(MDI_UMBRELLA " ") + g.pioggia + "%" + (!isnan(g.mm) && g.mm > 0 ? " \xC2\xB7 " + numero1(g.mm) + " mm" : ""));
  if (g.vento >= 0) voce(String("\xF0\x9F\x8C\xAC Vento ") + g.vento + " km/h");
  if (!isnan(g.uv)) voce(String("\xF0\x9F\x95\xB6 UV ") + (int)lroundf(g.uv));
  if (g.alba.size()) voce(String("\xF0\x9F\x8C\x85 Alba ") + g.alba.c_str());
  if (g.tramonto.size()) voce(String("\xF0\x9F\x8C\x87 Tramonto ") + g.tramonto.c_str());
  if (meteoSel == 0 && m.aqi >= 0) {   // icona con il colore dell'indice europeo
    lv_obj_t* r2 = contenitore(dx);
    lv_obj_set_size(r2, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r2, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(r2, 6, 0);
    icona(r2, MDI_AIR_FILTER, 22, ariaColore(m.aqi));
    etichetta(r2, (String("Aria ") + ariaTesto(m.aqi)).c_str(), 21, C_TENUE);
  }
  // allerte MeteoAlarm di questo giorno (in corso o che cominciano prima della sua fine)
  struct tm tg = {};
  int a_ = 0, me_ = 0, gi_ = 0;
  time_t fineG = 0, inizioG = 0;
  if (sscanf(g.data.c_str(), "%d-%d-%d", &a_, &me_, &gi_) == 3) {
    tg.tm_year = a_ - 1900; tg.tm_mon = me_ - 1; tg.tm_mday = gi_; tg.tm_isdst = -1;
    inizioG = mktime(&tg);
    tg.tm_mday++;
    tg.tm_isdst = -1;
    fineG = mktime(&tg);
  }
  for (auto& a : m.allerte) {
    if (!fineG || a.da >= fineG || a.a <= inizioG) continue;
    time_t q = a.a;
    struct tm tf;
    localtime_r(&q, &tf);
    char b[96];
    snprintf(b, sizeof(b), MDI_ALERT_CIRCLE " Allerta %s: %s, fino alle %02d:%02d del %d", a.livello >= 4 ? "rossa" : a.livello == 3 ? "arancione" : "gialla",
             a.tipo.c_str(), tf.tm_hour, tf.tm_min, tf.tm_mday);
    lv_obj_t* l = etichetta(mCorpo, b, 20, coloreAllerta(a.livello));
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  }
  // sotto: 12 ore in due righe da 6
  if (g.ore.empty()) return;
  lv_obj_t* gr = contenitore(mCorpo);
  lv_obj_set_size(gr, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(gr, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(gr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(gr, 12, 0);
  lv_obj_set_style_pad_column(gr, 0, 0);   // 6 caselle da 74 = 444 px su 456: senza spazi tra le colonne
  int albaH = g.alba.size() ? atoi(g.alba.c_str()) : 7, tramH = g.tramonto.size() ? atoi(g.tramonto.c_str()) : 17;
  int da = 0, n = 0;
  struct tm t;
  if (meteoSel == 0 && oraValida(t)) {
    da = t.tm_hour + 1;
    casellaOra(gr, "Adesso", iconaMeteo(m.cond), m.temp, -1, true);
    n++;
  }
  for (int h = da; h < (int)g.ore.size() && n < 12; h += 2) {
    const OraMeteo& o = g.ore[h];
    if (o.cond.empty()) continue;
    bool notte = h < albaH || h > tramH;
    const char* ic = notte && o.cond == "partlycloudy" ? MDI_WEATHER_NIGHT_PARTLY_CLOUDY : iconaMeteo(o.cond);
    char b[4];
    snprintf(b, sizeof(b), "%02d", h);
    casellaOra(gr, b, ic, o.temp, o.prob, false);
    n++;
  }
  // l'ultima riga incompleta resta allineata a sinistra: caselle vuote fino a un multiplo di 6
  while (n % 6) { lv_obj_t* v = contenitore(gr); lv_obj_set_size(v, 74, 1); n++; }
}

static void apriMeteo(int giorno) {
  meteoSel = giorno;
  disegnaMeteo();
  lv_screen_load(scrMeteo);
}

static void creaMeteo() {
  scrMeteo = schermata();
  intestazione(scrMeteo, "", tornaHome);   // "<"; al posto del titolo i giorni
  mGiorni = contenitore(scrMeteo);
  lv_obj_set_pos(mGiorni, 64, 6);
  lv_obj_set_size(mGiorni, SCHERMO_L - 74, 44);
  lv_obj_set_flex_flow(mGiorni, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(mGiorni, 8, 0);
  mCorpo = contenitore(scrMeteo);
  lv_obj_set_pos(mCorpo, 0, 60);
  lv_obj_set_size(mCorpo, SCHERMO_L, SCHERMO_A - 60);
  lv_obj_set_flex_flow(mCorpo, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(mCorpo, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_hor(mCorpo, 12, 0);
  lv_obj_set_style_pad_top(mCorpo, 6, 0);
  lv_obj_set_style_pad_row(mCorpo, 14, 0);
}

// ============================================================
// Calendario
// ============================================================
static lv_obj_t *cTitolo, *cGriglia, *cEventi;
static int cGiorno = 0;

static void tornaHome(lv_event_t*) { lv_screen_load(scrHome); }

// "Abbina il telefono" acceso o spento dalla pagina: come dall'interruttore qui (il pannello riparte)
void uiBtDaRete(bool on) {
  if (on == ancsAcceso()) return;
  ancsAccendi(on);
  mostraAvviso(on ? "Bluetooth acceso dalla pagina: il pannello riparte" : "Bluetooth spento dalla pagina: il pannello riparte", false);
  reteAnnunciaRiavvio("cambio di Abbina il telefono");
  riavvioAt = millis() + 2500;
}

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
  if (!c.anno) { lv_label_set_text(cTitolo, "Calendario"); etichetta(cEventi, "Nessun calendario: aggiungili dalla pagina web dell'ESP rete (Impostazioni " MDI_ARROW_RIGHT_THIN " Collegamenti).", 18, C_TENUE); return; }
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
// Foto (telecamere, citofono)
// ============================================================
static lv_obj_t *fImg, *fTitolo, *fStato, *fRisp, *fRispTesto;
static uint32_t fotoFino = 0;
static uint16_t fotoCitofono = 0;  // foto aperta dal citofono che suona: si può rispondere
static bool chiamataPresa = false;   // toccata qui: le altre postazioni l'hanno chiusa
static const uint32_t CHIAMATA_MAX_MS = 180000;

static void aggiornaRisposta() {
  bool in = reteChiamataId() != 0;
  if (!fotoCitofono) { lv_obj_add_flag(fRisp, LV_OBJ_FLAG_HIDDEN); return; }
  lv_obj_remove_flag(fRisp, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_color(fRisp, lv_color_hex(in ? C_ERRORE : 0x2F9E5B), 0);
  lv_label_set_text(fRispTesto, in ? MDI_PHONE_HANGUP "  Riaggancia"
                                   : MDI_ACCOUNT_VOICE "  Rispondi");
}

static void chiudiFoto(lv_event_t* = nullptr);
// primo tocco sulla finestra del citofono: la chiamata è di questo pannello, le altre postazioni la chiudono
static void prendiChiamata() {
  if (!fotoCitofono || chiamataPresa) return;
  chiamataPresa = true;
  reteRispondo(fotoCitofono);
  fotoFino = millis() + CHIAMATA_MAX_MS;
}
static void rispondi(lv_event_t*) {
  if (reteChiamataId()) { chiudiFoto(); return; }   // riaggancia
  prendiChiamata();
  reteChiamata(fotoCitofono);
  fotoFino = millis() + CHIAMATA_MAX_MS;
  aggiornaRisposta();
}
static void tocchiFoto(lv_event_t*) {  // tocco sulla foto: chiude, ma non durante una chiamata (si usa Riaggancia)
  if (fotoCitofono && !chiamataPresa) { prendiChiamata(); return; }   // il primo tocco prende la chiamata
  if (!reteChiamataId()) chiudiFoto();
}

static void chiudiFoto(lv_event_t*) {
  reteChiamata(0);
  fotoCitofono = 0;
  chiamataPresa = false;
  fotoApri("");
  fotoFino = 0;
  lv_image_set_src(fImg, nullptr);
  lv_screen_load(scrHome);
}

void apriFoto(const std::string& url, const std::string& titolo, uint32_t durataMs, uint16_t citofono) {
  dettaglioChiudi();
  fotoCitofono = citofono;
  chiamataPresa = false;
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
static lv_obj_t *iTastiera, *iHost, *iPin, *iWifi, *iInfo, *iLuce, *iLuceRip, *iRiposo, *iRot, *iInt, *iEst, *iInfoR;
static std::vector<uint16_t> idTemp;  // nodi con la temperatura, nell'ordine dei menu
static std::vector<std::string> chiaviInfo;   // scelte di "Sopra il logo", nell'ordine del menu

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

// Nuovo orientamento in prova, come la risoluzione dei monitor: un riquadro al centro (il centro resta il centro
// in ogni verso, anche se il tocco non tornasse) chiede di tenerlo; senza risposta entro 12 s si torna a prima.
static lv_obj_t* rotBox;
static lv_timer_t* rotTimer;
static int rotPrima, rotSec;
static void rotChiudi() {
  if (rotTimer) { lv_timer_delete(rotTimer); rotTimer = nullptr; }
  if (rotBox) { lv_obj_delete(rotBox); rotBox = nullptr; }
}
static void rotTieni(lv_event_t*) {
  rotChiudi();
  impSalva();
}
static void rotScade(lv_timer_t*) {
  if (--rotSec > 0) {
    lv_label_set_text_fmt(lv_obj_get_child(rotBox, 1), "Torna com'era tra %d s", rotSec);
    return;
  }
  rotChiudi();
  imp.rotazione = rotPrima;
  schermoRuota(rotPrima);
  lv_dropdown_set_selected(iRot, rotPrima / 90);
  impSalva();
}
static void rotProva(int rot) {
  if (!rotBox) rotPrima = imp.rotazione;
  rotChiudi();
  imp.rotazione = rot;
  schermoRuota(rot);
  rotSec = 12;
  rotBox = scheda(lv_layer_top(), C_SCHEDA);
  lv_obj_set_size(rotBox, 320, 220);
  lv_obj_center(rotBox);
  lv_obj_set_flex_flow(rotBox, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(rotBox, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_border_width(rotBox, 2, 0);
  lv_obj_set_style_border_color(rotBox, lv_color_hex(C_PETROLIO), 0);
  lv_obj_t* b = bottone(rotBox, "Tieni questo orientamento", rotTieni, nullptr, 22);
  lv_obj_set_size(b, 280, 110);
  lv_label_set_long_mode(lv_obj_get_child(b, 0), LV_LABEL_LONG_WRAP);
  lv_obj_set_width(lv_obj_get_child(b, 0), 250);
  lv_obj_set_style_text_align(lv_obj_get_child(b, 0), LV_TEXT_ALIGN_CENTER, 0);
  etichetta(rotBox, "Torna com'era tra 12 s", 18, C_TENUE);
  rotTimer = lv_timer_create(rotScade, 1000, nullptr);
}

static void salvaSchermo(lv_event_t*) {
  static const int RIP[] = {0, 15, 30, 60, 120, 300};
  imp.luce = lv_slider_get_value(iLuce);
  imp.luceRiposo = lv_slider_get_value(iLuceRip);
  imp.riposoS = RIP[lv_dropdown_get_selected(iRiposo)];
  int rot = lv_dropdown_get_selected(iRot) * 90;
  if (rot != imp.rotazione) rotProva(rot);
  uint32_t a = lv_dropdown_get_selected(iInt), b = lv_dropdown_get_selected(iEst);
  imp.interno = a && a <= idTemp.size() ? idTemp[a - 1] : 0;
  imp.esterno = b && b <= idTemp.size() ? idTemp[b - 1] : 0;
  uint32_t c = lv_dropdown_get_selected(iInfoR);
  imp.info = c && c <= chiaviInfo.size() ? chiaviInfo[c - 1].c_str() : "";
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
  lv_dropdown_set_selected(iRot, imp.rotazione / 90);
  // sensori con la temperatura per la schermata di riposo
  idTemp.clear();
  String opz = "Nessuno";
  if (sensorePresente()) { idTemp.push_back(ID_PANNELLO); opz += "\nQuesto pannello"; }
  for (auto& n : nodi())
    if (n.sa("temp")) {   // anche senza valore: dopo un riavvio dell'ESP rete arriva entro 5 minuti
      idTemp.push_back(n.id);
      opz += String("\n") + n.nome.c_str();
    }
  lv_dropdown_set_options(iInt, opz.c_str());
  lv_dropdown_set_options(iEst, opz.c_str());
  for (size_t i = 0; i < idTemp.size(); i++) {
    if (idTemp[i] == imp.interno) lv_dropdown_set_selected(iInt, i + 1);
    if (idTemp[i] == imp.esterno) lv_dropdown_set_selected(iEst, i + 1);
  }
  // informazione sopra il logo; quella scelta resta nel menu anche se adesso il suo dispositivo non c'è
  chiaviInfo.clear();
  opz = "Niente";
  uint32_t sel = 0;
  auto scelte = infoScelte();
  bool trovata = !imp.info.length();
  for (auto& s : scelte) if (imp.info == s.chiave.c_str()) trovata = true;
  if (!trovata) scelte.push_back({imp.info.c_str(), "Scelta attuale (ora non disponibile)"});
  for (auto& s : scelte) {
    chiaviInfo.push_back(s.chiave);
    opz += String("\n") + s.nome.c_str();
    if (imp.info == s.chiave.c_str()) sel = chiaviInfo.size();
  }
  lv_dropdown_set_options(iInfoR, opz.c_str());
  lv_dropdown_set_selected(iInfoR, sel);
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

// ---- gruppi delle impostazioni, come la pagina web: elenco con un riassunto sotto ogni nome -> gruppo -> "<" ----
enum { G_SCHERMO, G_GENERALI, G_RETE, G_COLLEGAMENTI, G_SISTEMA, G_DIAGNOSI, N_GRUPPI };   // Diagnosi in fondo, staccata
static const char* const GRUPPI[N_GRUPPI] = {"Schermo", "Generali", "Rete", "Collegamenti", "Sistema", "Diagnosi"};
static const char* const ICONE_GR[N_GRUPPI] = {MDI_BRIGHTNESS_6, MDI_HOME, MDI_WIFI, MDI_ACCOUNT_VOICE, MDI_SERVER_NETWORK, MDI_GAUGE};
static lv_obj_t *iLista, *iGr[N_GRUPPI], *iSom[N_GRUPPI], *iTit;
static int iAperto = -1;     // gruppo aperto (-1 = elenco)
static int iRiapri = -1;     // gruppo da riaprire al ritorno (dal WiFi: Rete)

static void aggiornaSommari() {
  char b[120];
  static const char* RIP[] = {"mai", "15 s", "30 s", "1 min", "2 min", "5 min"};
  static const int RIPS[] = {0, 15, 30, 60, 120, 300};
  const char* rip = "30 s";
  for (int i = 0; i < 6; i++) if (RIPS[i] == imp.riposoS) rip = RIP[i];
  snprintf(b, sizeof(b), "Luminosit\xC3\xA0 %d %% \xC2\xB7 riposo dopo %s \xC2\xB7 %d\xC2\xB0", imp.luce, rip, imp.rotazione);
  lv_label_set_text(iSom[G_SCHERMO], b);
  const char* casa = sistema("casa")["label"] | "";
  lv_label_set_text(iSom[G_GENERALI], *casa ? (String("Casa: ") + casa + " \xC2\xB7 PIN").c_str() : "Casa \xC2\xB7 PIN");
  snprintf(b, sizeof(b), "%s \xC2\xB7 %s", WiFi.status() == WL_CONNECTED ? WiFi.SSID().c_str() : "WiFi non collegata", reteStatoTesto());
  lv_label_set_text(iSom[G_RETE], b);
  JsonObjectConst m = sistema("mqtt");
  snprintf(b, sizeof(b), "Alexa %s \xC2\xB7 MQTT %s", (sistema("alexa")["on"] | false) ? "accesa" : "spenta",
           !(m["host"] | "")[0] ? "non configurato" : (m["on"] | false) ? ((m["connected"] | false) ? "collegato" : "non collegato") : "spento");
  lv_label_set_text(iSom[G_COLLEGAMENTI], b);
  JsonObjectConst f = sistema("fan"), sd = sistema("sd"), al = sistema("alim");
  String t = (al["on"] | false) && al["corrente"].is<bool>() && !(al["corrente"] | true) ? String("Manca la corrente \xC2\xB7 ") : String("");
  JsonObjectConst ag = sistema("aggiorna");
  if (ag["attivo"] | false) t += "Aggiornamento in corso \xC2\xB7 ";
  else if (ag["nuova"] | false) t += String("Versione ") + (ag["ultima"] | "") + " disponibile \xC2\xB7 ";
  t += f["temp"].is<float>() ? String("Scheda a ") + String((int)lroundf(f["temp"].as<float>())) + " \xC2\xB0" "C" : String("ESP rete");
  if (sd["ok"] | false) {
    uint32_t mb = sd["mb"] | 0, lib = sd["liberiMb"] | 0;
    t += String(" \xC2\xB7 microSD usata ") + (mb ? (unsigned)((mb - std::min(mb, lib)) * 100 / mb) : 0) + " %";
  } else t += " \xC2\xB7 senza microSD";
  lv_label_set_text(iSom[G_SISTEMA], t.c_str());
  lv_label_set_text(iSom[G_DIAGNOSI], "Interroga un dispositivo per capire cosa non va");
}

static void impGruppo(int g) {
  iAperto = g;
  lv_obj_add_flag(iLista, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < N_GRUPPI; i++) {
    if (i == g) lv_obj_remove_flag(iGr[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(iGr[i], LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_scroll_to_y(iGr[g], 0, LV_ANIM_OFF);
  lv_label_set_text(iTit, GRUPPI[g]);
  if (g == G_DIAGNOSI) diagnosiApri();
}
static void impElenco() {
  iAperto = -1;
  for (int i = 0; i < N_GRUPPI; i++) lv_obj_add_flag(iGr[i], LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(iLista, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(iTit, "Impostazioni");
  aggiornaSommari();
}
static void impGruppoClic(lv_event_t* e) { impGruppo((int)(intptr_t)lv_event_get_user_data(e)); }
static void impIndietro(lv_event_t*) {
  tastieraFine(nullptr);
  if (iAperto >= 0) impElenco();
  else lv_screen_load(scrHome);
}

static void apriSistema(lv_event_t*) { iRiapri = G_SISTEMA; apriImp(nullptr); }

static void apriImp(lv_event_t*) {
  riempiImp();
  aggiornaInfo();
  sistemaApri();
  lv_screen_load(scrImp);
  // senza PIN (primo avvio, dopo il WiFi) si apre già sul gruppo Rete, al collegamento all'ESP rete
  if (!imp.pin.length()) {
    impGruppo(G_RETE);
    lv_obj_update_layout(iGr[G_RETE]);
    lv_obj_scroll_to_view_recursive(iHost, LV_ANIM_OFF);
  } else if (iRiapri >= 0) impGruppo(iRiapri);
  else impElenco();
  iRiapri = -1;
}

void uiApriWifi() { apriWifi(nullptr); }
void uiVaiHome() { lv_screen_load(scrHome); }

void impRiapri(int gruppo) {
  iRiapri = gruppo;
  apriImp(nullptr);
}

lv_obj_t* sezione(lv_obj_t* p, const char* titolo) {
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

static lv_obj_t* pagina(lv_obj_t* scr) {   // contenuto che scorre sotto l'intestazione
  lv_obj_t* c = contenitore(scr);
  lv_obj_set_pos(c, 0, 60);
  lv_obj_set_size(c, SCHERMO_L, SCHERMO_A - 60);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(c, 10, 0);
  lv_obj_set_style_pad_row(c, 10, 0);
  lv_obj_set_style_pad_bottom(c, 16, 0);
  return c;
}

static void creaImp() {
  scrImp = schermata();
  iTit = intestazione(scrImp, "Impostazioni", impIndietro);

  // elenco dei gruppi
  iLista = pagina(scrImp);
  for (int g = 0; g < N_GRUPPI; g++) {
    lv_obj_t* r = scheda(iLista);
    lv_obj_set_size(r, lv_pct(100), 76);
    if (g == G_DIAGNOSI) lv_obj_set_style_margin_top(r, 14, 0);   // staccata: non si usa tutti i giorni
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    premuto(r);
    lv_obj_add_event_cb(r, impGruppoClic, LV_EVENT_CLICKED, (void*)(intptr_t)g);
    lv_obj_t* ic = icona(r, ICONE_GR[g], 32, C_BLU);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, 2, 0);
    lv_obj_t* n = etichetta(r, GRUPPI[g], 22);
    lv_obj_align(n, LV_ALIGN_TOP_LEFT, 52, 2);
    iSom[g] = etichetta(r, "", 16, C_TENUE);
    lv_obj_set_width(iSom[g], SCHERMO_L - 140);
    lv_label_set_long_mode(iSom[g], LV_LABEL_LONG_DOT);
    lv_obj_align(iSom[g], LV_ALIGN_BOTTOM_LEFT, 52, -2);
    lv_obj_t* fr = icona(r, MDI_CHEVRON_RIGHT, 28, C_TENUE);
    lv_obj_align(fr, LV_ALIGN_RIGHT_MID, 0, 0);
  }
  for (int g = 0; g < N_GRUPPI; g++) { iGr[g] = pagina(scrImp); lv_obj_add_flag(iGr[g], LV_OBJ_FLAG_HIDDEN); }

  // Schermo
  lv_obj_t* s = sezione(iGr[G_SCHERMO], "Schermo");
  iLuce = cursore(s, "Luminosit\xC3\xA0", 10);
  iLuceRip = cursore(s, "Luminosit\xC3\xA0 a riposo (0 = spento)", 0);
  iRiposo = menu(s, "Schermata di riposo dopo", "Mai\n15 secondi\n30 secondi\n1 minuto\n2 minuti\n5 minuti");
  iRot = menu(s, "Orientamento (schermo e tocco)", "0\xC2\xB0\n90\xC2\xB0 (girato a destra)\n180\xC2\xB0 (capovolto)\n270\xC2\xB0 (girato a sinistra)");
  s = sezione(iGr[G_SCHERMO], "Schermata di riposo");
  iInt = menu(s, MDI_HOME_THERMOMETER " Dentro casa (temperatura e umidit\xC3\xA0)", "Nessuno");
  iEst = menu(s, MDI_SUN_THERMOMETER " Fuori (temperatura e umidit\xC3\xA0)", "Nessuno");
  iInfoR = menu(s, MDI_INFORMATION_OUTLINE " Sopra il logo (la stampa 3D si vede solo mentre va)", "Niente");
  s = sezione(iGr[G_SCHERMO], "Ordine di stanze e dispositivi");
  lv_obj_t* no = etichetta(s, "Lo stesso ordine della pagina: vale per tutti.", 16, C_TENUE);
  lv_obj_set_width(no, lv_pct(100));
  lv_label_set_long_mode(no, LV_LABEL_LONG_WRAP);
  bottone(s, "Riordina", [](lv_event_t*) { tastieraFine(nullptr); ordineApri(); });

  // Generali
  sistemaCasa(iGr[G_GENERALI]);
  sistemaPin(iGr[G_GENERALI]);

  // Rete
  s = sezione(iGr[G_RETE], "WiFi del pannello");
  iWifi = etichetta(s, "", 18);
  bottone(s, "Cambia rete", apriWifi);
  s = sezione(iGr[G_RETE], "Collegamento all'ESP rete");
  iHost = campo(s, "Indirizzo (nome .local o IP)", false);
  iPin = campo(s, "PIN con cui il pannello entra", true);
  bottone(s, "Salva e collega", salvaRete);
  lv_obj_t* nota = etichetta(s, "Qui il pannello impara il PIN, non lo cambia. Il PIN dell'ESP rete si cambia in Generali.", 16, C_TENUE);
  lv_obj_set_width(nota, lv_pct(100));
  lv_label_set_long_mode(nota, LV_LABEL_LONG_WRAP);
  // Abbina il telefono (ancs.h): notifiche dell'iPhone sul pannello; accendere e spegnere fa ripartire il pannello
  s = sezione(iGr[G_RETE], "Abbina il telefono");
  lv_obj_t* rb = contenitore(s);
  lv_obj_set_size(rb, lv_pct(100), 52);
  lv_obj_set_flex_flow(rb, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(rb, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  etichetta(rb, MDI_BLUETOOTH " Notifiche dell'iPhone", 20);
  iBtSw = lv_switch_create(rb);
  lv_obj_set_size(iBtSw, 64, 34);
  if (ancsAcceso()) lv_obj_add_state(iBtSw, LV_STATE_CHECKED);
  lv_obj_add_event_cb(iBtSw, [](lv_event_t*) {
    ancsAccendi(lv_obj_has_state(iBtSw, LV_STATE_CHECKED));
    mostraAvviso("Il pannello riparte", false);
    reteAnnunciaRiavvio("cambio di Abbina il telefono");
    riavvioAt = millis() + 1500;
  }, LV_EVENT_VALUE_CHANGED, nullptr);
  iBtStato = etichetta(s, "", 16, C_TENUE);
  lv_obj_set_width(iBtStato, lv_pct(100));
  lv_label_set_long_mode(iBtStato, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_pad_bottom(iGr[G_RETE], 220, 0);  // spazio per la tastiera

  // Collegamenti
  sistemaCollegamenti(iGr[G_COLLEGAMENTI]);

  // Sistema
  sistemaVentola(iGr[G_SISTEMA]);
  sistemaAlimentazione(iGr[G_SISTEMA]);
  sistemaStato(iGr[G_SISTEMA]);   // ESP rete e microSD
  s = sezione(iGr[G_SISTEMA], "Questo pannello");
  iInfo = etichetta(s, "", 16, C_TENUE);
  bottone(s, "Etichetta del pannello", [](lv_event_t*) { tastieraFine(nullptr); etichettaPannelloApri(); });

  // Diagnosi
  sistemaDiagnosi(iGr[G_DIAGNOSI]);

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
  iRiapri = G_RETE;   // tornando indietro si riapre il gruppo Rete delle impostazioni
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
  b = lv_list_add_button(wLista, nullptr, "Configura dal telefono");
  lv_obj_set_style_text_font(b, testo(20), 0);
  lv_obj_add_event_cb(b, [](lv_event_t*) { WiFi.scanDelete(); wCerca = false; telefonoApri(false); }, LV_EVENT_CLICKED, nullptr);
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
  creaMeteo();
  creaFoto();
  creaImp();
  creaWifi();
  aggiornaBarra();
  aggiornaStato();
  costruisciLista();
  if (!imp.ssid.length()) telefonoApri(true);   // primo avvio: dal telefono con i QR, oppure qui sul pannello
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
    dettaglioChiudi();
    lv_screen_load(scrOta);
    schermoSveglia();
    schermoLuce(imp.luce);
  }
  if (p == OTA_INSTALLO) {  // ricevuto tutto: si scrive la flash con lo schermo spento
    if (mostrato != p) { mostrato = p;
      lv_obj_set_style_text_font(oPct, testo(26), 0);  // il 48 dei numeri è troppo grande per la scritta
      lv_label_set_text(oPct, "Installo...");
      lv_bar_set_value(oBarra, 100, LV_ANIM_OFF); }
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
    dettaglioAggiorna();
    gruppoAggiorna();
    if (lv_screen_active() == scrRiposo) aggiornaRiposo();
  }
  if (verMeteo != vM) {
    vM = verMeteo; aggiornaMeteoBarra();
    if (lv_screen_active() == scrRiposo) aggiornaRiposo();
    if (lv_screen_active() == scrMeteo) disegnaMeteo();
  }
  if (verCal != vC) {
    vC = verCal;
    aggiornaAgenda();
    if (lv_screen_active() == scrCal) disegnaCalendario();
  }
  static uint32_t vSis = 0;
  if (verSistema != vSis) {   // microSD montata o tolta: pulsanti dello storico
    vSis = verSistema;
    if (reteSdPronta()) lv_obj_remove_flag(btnEventi, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(btnEventi, LV_OBJ_FLAG_HIDDEN);
    dettaglioAggiorna();
  }
  aggiornaBt();
  if (verStato != vS) { vS = verStato; aggiornaStato(); if (lv_screen_active() == scrImp) aggiornaInfo(); }
  if (verMsg != vMsg) { vMsg = verMsg; if (ultimoMsg.size()) mostraAvviso(ultimoMsg.c_str(), ultimoMsgErrore); }
  if (verSuono != vSuono) {  // citofono: si accende e mostra chi c'è alla porta
    vSuono = verSuono;
    schermoSveglia();
    schermoLuce(imp.luce);
    const Nodo* n = nodo(suonatoId);
    if (!reteChiamataId()) apriFoto(n ? fotoUrl(*n) : "", std::string(MDI_DOORBELL_VIDEO " ") + suonatoNome, 60000, suonatoId);
  }
  static uint32_t vRisposto = 0;
  if (verRisposto != vRisposto) {  // ha risposto un'altra postazione: qui la chiamata si chiude
    vRisposto = verRisposto;
    if (lv_screen_active() == scrFoto && fotoCitofono == rispostoId && !chiamataPresa && !reteChiamataId()) {
      chiudiFoto();
      std::string t = rispostoDa.empty() ? "Ha risposto un'altra postazione" : "Ha risposto " + rispostoDa;
      mostraAvviso(t.c_str(), false);
    }
  }
  static uint32_t ultimoAtt = 0;
  if (millis() - ultimoAtt >= 200) {
    ultimoAtt = millis();
    for (auto& t : tessere) if (attesaRivedi(t.att)) aggiornaTessera(t);
  }
  if (millis() - ultimoSec >= 1000) {
    ultimoSec = millis();
    aggiornaBarra();
    aggiornaCorrente();
    aggiornaAvvisi();
    aggiornaBatteria();
    static int giornoPrima = -1;
    struct tm t;
    if (oraValida(t) && t.tm_mday != giornoPrima) { giornoPrima = t.tm_mday; aggiornaAgenda(); }
    if (lv_screen_active() == scrRiposo) aggiornaRiposo();
    if (lv_screen_active() == scrImp) { aggiornaInfo(); if (iAperto < 0) aggiornaSommari(); }
  }
  dettaglioPoll();
  gruppoPoll();
  abbinaPoll();
  tuyaPoll();
  telefonoPoll();
  storicoPoll();
  sistemaPoll(lv_screen_active() == scrImp);
  listePoll();
  diagnosiPoll(lv_screen_active() == scrImp && iAperto == G_DIAGNOSI);
  ordinePoll();
  if (avviso && avvisoFino && (int32_t)(millis() - avvisoFino) > 0) { lv_obj_add_flag(avviso, LV_OBJ_FLAG_HIDDEN); avvisoFino = 0; }
  pollFoto();
  pollWifi();
  // riposo dopo imp.riposoS secondi senza tocchi (mai durante foto, impostazioni e WiFi); dove c'è da leggere
  // (dettaglio, stampa, grafici, eventi, calendario, meteo) almeno RIPOSO_LETTURA_S (chiesto dall'utente il 2026-12-19)
  lv_obj_t* a = lv_screen_active();
  bool lettura = a == scrCal || a == scrMeteo || dettaglioAttivo() || gruppoAttivo() || storicoAttivo();
  uint32_t attesaS = lettura ? std::max(imp.riposoS, RIPOSO_LETTURA_S) : imp.riposoS;
  if (imp.riposoS && (a == scrHome || lettura) && schermoInattivo() > attesaS * 1000) {
    storicoChiudi();
    dettaglioChiudi();
    gruppoChiudi();
    aggiornaRiposo();
    lv_screen_load(scrRiposo);
    schermoLuce(imp.luceRiposo);
  }
}
