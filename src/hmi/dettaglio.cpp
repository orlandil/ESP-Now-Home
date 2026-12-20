// HMI — scheda di dettaglio di un dispositivo, a tutta pagina (pressione lunga sulla tessera della home).
//
// In alto il comando (relè, termostato, motore...) o le misure, poi le impostazioni (nome, stanza, dopo
// un'interruzione, Alexa, termostato), le informazioni e "Rimuovi". Le modifiche importanti (rimuovere, taratura
// del motore) chiedono il PIN. Si costruisce all'apertura e si ricostruisce solo se cambia la sua struttura
// (tipo, canali, misure presenti...): gli altri cambi aggiornano solo i valori, così non si perde lo scorrimento.
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"
#include <algorithm>
#include <map>

static lv_obj_t *scr, *corpo, *scrTar, *tarCorpo;
static uint16_t did = 0;
static std::string firma;

// widget che cambiano valore
static lv_obj_t *wSotto, *wVal, *wStato, *wSet, *wSlider, *wInfo, *wMisure, *wBinIc, *wBin, *wAlexa, *wMqtt, *wConf, *wTermoInfo;
static lv_obj_t *wStrada, *wRipete;
static std::vector<int> strade;      // rete a maglia: valore di "route" per ogni voce del menu (0, -1, id)
static lv_obj_t *wModi[3], *wPw[3], *wCool[2], *wSrc, *wIst, *wRimuovi;
static lv_obj_t *wCanale[8], *wCanaleIc[8], *wCanaleSt[8], *wCanaleNome[8];
static Attesa canAtt[8];             // stato mostrato subito al tocco, come le tessere della home
static lv_obj_t *tStato, *tAuto, *tFine, *tVel;
static lv_obj_t *wStBar, *wStFile, *wStTempo, *wStTemp, *wStPausa;   // stampante 3D
static int velVoluta = -1;           // stampante: velocità scelta con - / + (si manda 0,8 s dopo l'ultimo tocco)
static uint32_t velQuando = 0;
static std::vector<std::pair<uint16_t, std::string>> sorgenti;  // termostato: (nodo, "temp"|"temp2") nel menu
static float sogliaVoluta = NAN;
static uint32_t sogliaQuando = 0, rimuoviFino = 0;

static const char* const MODI[] = {"off", "auto", "on"};
static const char* const PW[] = {"ultimo", "off", "on"};
static const float ISTERESI[] = {0.2f, 0.3f, 0.5f, 1.0f, 1.5f, 2.0f};
static const int VELOCITA[] = {20, 40, 60, 80, 100};  // come la pagina: valore × 10 = passi al secondo

static const Nodo* nd() { return nodo(did); }

static const char* tipoNome(const Nodo& n) {
  switch (n.tipo) {
    case NODE_RELAY: return n.canali > 1 ? "Rel\xC3\xA8 a pi\xC3\xB9 canali" : "Rel\xC3\xA8";
    case NODE_TEMP_HUM: return "Temperatura e umidit\xC3\xA0";
    case NODE_PIR: return "Sensore di movimento";
    case NODE_CONTACT: return "Contatto porta/finestra";
    case NODE_CAMERA: return "Telecamera";
    case NODE_SENSORS: return "Sensori";
    case NODE_MOTOR: return "Motore passo-passo";
    case NODE_THERMO: return "Termostato";
    case NODE_PRINTER: return "Stampante 3D";
  }
  return "Dispositivo";
}

// ---- misure: icona, nome, testo del valore ----
static const std::vector<InfoMisura> MISURE = {
  {"temp", MDI_THERMOMETER, "Temperatura"}, {"hum", MDI_WATER_PERCENT, "Umidit\xC3\xA0"},
  {"temp2", MDI_THERMOMETER_PROBE, "Sonda"}, {"press", MDI_GAUGE, "Pressione"}, {"lux", MDI_BRIGHTNESS_6, "Luce"},
  {"co2", MDI_MOLECULE_CO2, "CO2"}, {"sound", MDI_VOLUME_HIGH, "Rumore"}, {"gas", MDI_AIR_FILTER, "Aria"},
  {"power", MDI_FLASH, "Potenza"}, {"energy", MDI_GAUGE, "Energia"}, {"current", MDI_POWER_PLUG, "Corrente"},
  {"voltage", MDI_POWER, "Tensione"},
};
const std::vector<InfoMisura>& misureNote() { return MISURE; }
String valoreMisura(const std::string& k, float v) {
  char b[24];
  if (k == "temp" || k == "temp2") return gradi(v);
  if (k == "hum") snprintf(b, sizeof(b), "%d %%", (int)lroundf(v));
  else if (k == "press") snprintf(b, sizeof(b), "%.1f hPa", v);
  else if (k == "lux") snprintf(b, sizeof(b), v < 10 ? "%.1f lux" : "%.0f lux", v);
  else if (k == "co2") snprintf(b, sizeof(b), "%.0f ppm", v);
  else if (k == "sound") snprintf(b, sizeof(b), "%.0f / 100", v);
  else if (k == "gas") snprintf(b, sizeof(b), "%.0f k\xCE\xA9", v);
  else if (k == "power") snprintf(b, sizeof(b), v < 10 ? "%.1f W" : "%.0f W", v);
  else if (k == "energy") snprintf(b, sizeof(b), "%.2f kWh", v);
  else if (k == "current") snprintf(b, sizeof(b), "%.2f A", v);
  else if (k == "voltage") snprintf(b, sizeof(b), "%.0f V", v);
  else snprintf(b, sizeof(b), "%.1f", v);
  return b;
}
static const InfoMisura* infoMisura(const std::string& k) {
  for (auto& m : MISURE) if (k == m.chiave) return &m;
  return nullptr;
}

// ============================================================
// Mattoni dell'impaginazione
// ============================================================
static lv_obj_t* riquadro(const char* titolo) {
  lv_obj_t* s = scheda(corpo);
  lv_obj_set_size(s, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(s, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(s, 14, 0);
  lv_obj_set_style_pad_row(s, 10, 0);
  if (titolo) etichetta(s, titolo, 18, C_BLU);
  return s;
}
static lv_obj_t* riga(lv_obj_t* p) {
  lv_obj_t* r = contenitore(p);
  lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(r, 8, 0);
  return r;
}
// pulsanti uno accanto all'altro che si dividono la larghezza (scelta fra più valori)
static lv_obj_t* scelta(lv_obj_t* p, const char* const* nomi, int n, lv_obj_t** out, lv_event_cb_t cb, int alto = 52) {
  lv_obj_t* r = riga(p);
  for (int i = 0; i < n; i++) {
    out[i] = bottone(r, nomi[i], cb, (void*)(intptr_t)i, 18);
    lv_obj_set_height(out[i], alto);
    lv_obj_set_flex_grow(out[i], 1);
  }
  return r;
}
static void evidenzia(lv_obj_t** b, int n, int scelto) {
  for (int i = 0; i < n; i++) lv_obj_set_style_bg_color(b[i], lv_color_hex(i == scelto ? C_ACCESO : C_SCHEDA2), 0);
}
// riga "nome ... valore >" che si tocca per cambiare il valore
static lv_obj_t* voce(lv_obj_t* p, const char* nome, const char* valore, lv_event_cb_t cb) {
  lv_obj_t* r = riga(p);
  lv_obj_set_height(r, 48);
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_SCHEDA2), LV_STATE_PRESSED);
  lv_obj_set_style_radius(r, 8, 0);
  lv_obj_add_event_cb(r, cb, LV_EVENT_CLICKED, nullptr);
  etichetta(r, nome, 18, C_TENUE);
  lv_obj_t* v = etichetta(r, valore, 18);
  lv_obj_set_flex_grow(v, 1);
  lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
  lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
  icona(r, MDI_CHEVRON_RIGHT, 24, C_TENUE);
  return v;
}
static lv_obj_t* menuTendina(lv_obj_t* p, const char* nome, const char* opz, lv_event_cb_t cb) {
  etichetta(p, nome, 16, C_TENUE);
  lv_obj_t* d = lv_dropdown_create(p);
  lv_obj_set_width(d, lv_pct(100));
  lv_dropdown_set_options(d, opz);
  lv_obj_set_style_text_font(d, testo(20), 0);
  lv_obj_set_style_text_font(lv_dropdown_get_list(d), testo(20), 0);
  lv_obj_add_event_cb(d, cb, LV_EVENT_VALUE_CHANGED, nullptr);
  return d;
}
static lv_obj_t* interruttore(lv_obj_t* p, const char* nome, lv_event_cb_t cb) {
  lv_obj_t* r = riga(p);
  lv_obj_set_height(r, 52);
  etichetta(r, nome, 18, C_TENUE);
  lv_obj_t* sw = lv_switch_create(r);
  lv_obj_set_size(sw, 64, 34);
  lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, nullptr);
  return sw;
}
static void kv(lv_obj_t* p, const char* k, const String& v) {
  lv_obj_t* r = riga(p);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* a = etichetta(r, k, 16, C_TENUE);
  lv_obj_set_width(a, 120);
  lv_obj_t* b = etichetta(r, v.c_str(), 16);
  lv_obj_set_flex_grow(b, 1);
  lv_label_set_long_mode(b, LV_LABEL_LONG_WRAP);
}

// ============================================================
// Comandi
// ============================================================
static void invia(const char* cmd, std::function<void(JsonDocument&)> riempi) {
  JsonDocument d;
  d["cmd"] = cmd;
  d["id"] = did;
  riempi(d);
  if (!reteInvia(d)) mostraAvviso("ESP rete non collegata", true);
}

static void aggiornaValori();
static void canaleClic(lv_event_t* e) {
  const Nodo* n = nd();
  int ch = (int)(intptr_t)lv_event_get_user_data(e);
  if (!n || !n->online) return;
  if (!attesaTocco(canAtt[ch])) return;
  bool ora = attesaStato(canAtt[ch], (n->mask >> ch) & 1);
  if (!attesaConferma(canAtt[ch], n->conferma)) { aggiornaValori(); return; }
  if (!reteSet(did, ch, !ora)) return;
  attesaVia(canAtt[ch], !ora);
  aggiornaValori();
}
static void sogliaPiuMeno(lv_event_t* e) {
  const Nodo* n = nd();
  if (!n) return;
  float base = isnan(sogliaVoluta) ? n->termoSoglia : sogliaVoluta;
  if (isnan(base)) base = 20;
  sogliaVoluta = constrain(base + (lv_event_get_user_data(e) ? 0.5f : -0.5f), -20.0f, 90.0f);
  sogliaQuando = millis();
  lv_label_set_text(wSet, gradi(sogliaVoluta).c_str());
}
static void velPiuMeno(lv_event_t* e) {
  const Nodo* n = nd();
  if (!n || n->stVel < 0) return;
  int base = velVoluta >= 0 ? velVoluta : n->stVel;
  velVoluta = constrain(base + (lv_event_get_user_data(e) ? 10 : -10), 10, 300);
  velQuando = millis();
  lv_label_set_text(wSet, (std::to_string(velVoluta) + " %").c_str());
}
static void pausaClic(lv_event_t*) {
  const Nodo* n = nd();
  if (n && (n->stFase == "stampa" || n->stFase == "pausa")) reteStampaPausa(did, n->stFase == "stampa");
}
static void modoClic(lv_event_t* e) { reteTermoModo(did, MODI[(int)(intptr_t)lv_event_get_user_data(e)]); }
static void sliderRilascio(lv_event_t*) { reteMuovi(did, lv_slider_get_value(wSlider)); }
static void motoreTasto(lv_event_t* e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  if (k == 1) reteFerma(did);
  else reteMuovi(did, k == 0 ? 0 : 100);
}
static void guarda(lv_event_t*) {
  const Nodo* n = nd();
  if (n) apriFoto(fotoUrl(*n), n->nome, 120000);
}

static void nomeClic(lv_event_t*) {
  const Nodo* n = nd();
  if (!n) return;
  chiediTesto("Nome", n->nome, 23, [](const std::string& v) {
    if (v.empty()) { mostraAvviso("Il nome non pu\xC3\xB2 essere vuoto", true); return; }
    invia("edit", [&](JsonDocument& d) { d["name"] = v; });
  });
}
static void stanzaClic(lv_event_t*) {
  const Nodo* n = nd();
  if (!n) return;
  std::vector<std::string> stanze;
  for (auto& x : nodi())
    if (!x.stanza.empty() && std::find(stanze.begin(), stanze.end(), x.stanza) == stanze.end()) stanze.push_back(x.stanza);
  std::sort(stanze.begin(), stanze.end());
  chiediTesto("Stanza", n->stanza, 15, [](const std::string& v) {
    invia("edit", [&](JsonDocument& d) { d["room"] = v; });
  }, stanze);
}
static void pwClic(lv_event_t* e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  invia("blackout", [&](JsonDocument& d) { d["mode"] = PW[k]; });
}
static void alexaClic(lv_event_t*) {
  bool v = lv_obj_has_state(wAlexa, LV_STATE_CHECKED);
  invia("alexa_dev", [&](JsonDocument& d) { d["visible"] = v; });
}
static void confClic(lv_event_t*) {
  bool v = lv_obj_has_state(wConf, LV_STATE_CHECKED);
  invia("conferma_dev", [&](JsonDocument& d) { d["on"] = v; });
}
static void mqttClic(lv_event_t*) {
  bool v = lv_obj_has_state(wMqtt, LV_STATE_CHECKED);
  invia("mqtt_dev", [&](JsonDocument& d) { d["visible"] = v; });
}
static void stradaScelta(lv_event_t*) {
  uint32_t i = lv_dropdown_get_selected(wStrada);
  if (i >= strade.size()) return;
  int v = strade[i];
  invia("route", [&](JsonDocument& d) { d["via"] = v; });
}
static void ripeteClic(lv_event_t*) {
  bool v = lv_obj_has_state(wRipete, LV_STATE_CHECKED);
  invia("repeater", [&](JsonDocument& d) { d["on"] = v; });
}
static void srcScelta(lv_event_t*) {
  uint32_t i = lv_dropdown_get_selected(wSrc);
  if (i >= sorgenti.size()) return;
  invia("thermo", [&](JsonDocument& d) {
    d["src"] = sorgenti[i].first;
    d["kind"] = sorgenti[i].second;
  });
}
static void coolClic(lv_event_t* e) {
  bool c = lv_event_get_user_data(e);
  invia("thermo", [&](JsonDocument& d) { d["cool"] = c; });
}
static void istScelta(lv_event_t*) {
  float v = ISTERESI[std::min<uint32_t>(lv_dropdown_get_selected(wIst), 5)];
  invia("thermo", [&](JsonDocument& d) { d["hyst"] = v; });
}
static void rimuoviClic(lv_event_t*) {
  if (rimuoviFino) {  // secondo tocco: si rimuove
    rimuoviFino = 0;
    invia("remove", [](JsonDocument&) {});
    dettaglioChiudi();
    return;
  }
  chiediPin("PIN per rimuovere il dispositivo", [] {
    rimuoviFino = millis() + 6000;
    lv_label_set_text(lv_obj_get_child(wRimuovi, 0), "Tocca di nuovo: andr\xC3\xA0 riabbinato");
  });
}

// ============================================================
// Taratura del motore (schermata a parte, dopo il PIN)
// ============================================================
static void tarIndietro(lv_event_t*) { lv_screen_load(scr); }
static void jog(lv_event_t* e) {
  int passi = (int)(intptr_t)lv_event_get_user_data(e);
  invia("jog", [&](JsonDocument& d) { d["steps"] = passi; });
}
static void calib(lv_event_t* e) {
  const char* w = (const char*)lv_event_get_user_data(e);
  invia("calib", [&](JsonDocument& d) { d["what"] = w; });
}
static void fineScelta(lv_event_t*) {
  static const int V[] = {0, 1, 3};
  int v = V[std::min<uint32_t>(lv_dropdown_get_selected(tFine), 2)];
  invia("calib", [&](JsonDocument& d) { d["what"] = "ends"; d["value"] = v; });
}
static void velScelta(lv_event_t*) {
  int v = VELOCITA[std::min<uint32_t>(lv_dropdown_get_selected(tVel), 4)];
  invia("calib", [&](JsonDocument& d) { d["what"] = "speed"; d["value"] = v; });
}

static void aggiornaTaratura() {
  const Nodo* n = nd();
  if (!scrTar || !n || n->tipo != NODE_MOTOR) return;
  char b[160];
  snprintf(b, sizeof(b), "%s \xC2\xB7 passo %d di %d%s\nFinecorsa: chiuso %s, aperto %s%s", n->pos < 0 ? "Posizione ignota" : (String(n->pos) + " %").c_str(),
           n->passi, n->corsa, n->invertito ? " \xC2\xB7 verso invertito" : "", n->aChiuso ? "PREMUTO" : "libero",
           n->aAperto ? "PREMUTO" : "libero", n->finecorsa ? "" : " (non in uso)");
  lv_label_set_text(tStato, b);
  bool puo = (n->finecorsa & 1) && !n->muove;
  if (puo) lv_obj_remove_state(tAuto, LV_STATE_DISABLED); else lv_obj_add_state(tAuto, LV_STATE_DISABLED);
  lv_label_set_text(lv_obj_get_child(tAuto, 0), n->finecorsa == 3 ? "Taratura automatica" : "Trova lo 0 % (finecorsa)");
}

// Schermata di taratura del motore: frecce per muoverlo (1/32, 1/4 di giro, ±1 giro), "Qui è chiuso/aperto",
// finecorsa, taratura automatica, verso, velocità e ripristino. I valori si aggiornano in aggiornaTaratura().
static void apriTaratura() {
  const Nodo* n = nd();
  if (!n) return;
  if (!scrTar) scrTar = schermata();
  lv_obj_clean(scrTar);
  intestazione(scrTar, "Taratura", tarIndietro);
  tarCorpo = contenitore(scrTar);
  lv_obj_set_pos(tarCorpo, 0, 60);
  lv_obj_set_size(tarCorpo, SCHERMO_L, SCHERMO_A - 60);
  lv_obj_add_flag(tarCorpo, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(tarCorpo, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(tarCorpo, 12, 0);
  lv_obj_set_style_pad_row(tarCorpo, 10, 0);
  lv_obj_set_style_pad_bottom(tarCorpo, 20, 0);
  lv_obj_t* c = scheda(tarCorpo);
  lv_obj_set_size(c, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(c, 14, 0);
  lv_obj_set_style_pad_row(c, 10, 0);
  tStato = etichetta(c, "", 18);
  etichetta(c, "1. Porta il motore dove deve stare chiuso e premi \"Qui \xC3\xA8 chiuso\".\n"
               "2. Portalo dove deve stare aperto e premi \"Qui \xC3\xA8 aperto\".", 16, C_TENUE);
  lv_obj_set_width(lv_obj_get_child(c, -1), lv_pct(100));
  lv_label_set_long_mode(lv_obj_get_child(c, -1), LV_LABEL_LONG_WRAP);
  static const char* const J[] = {"-1 giro", MDI_CHEVRON_DOUBLE_LEFT, MDI_CHEVRON_LEFT, MDI_CHEVRON_RIGHT, MDI_CHEVRON_DOUBLE_RIGHT, "+1 giro"};
  static const int P[] = {-4096, -1024, -128, 128, 1024, 4096};
  lv_obj_t* r = riga(c);
  for (int i = 0; i < 6; i++) {
    lv_obj_t* b = bottone(r, J[i], jog, (void*)(intptr_t)P[i], i == 0 || i == 5 ? 16 : 26);
    lv_obj_set_height(b, 56);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_pad_hor(b, 2, 0);
  }
  lv_obj_t* note = etichetta(c, "Le frecce muovono di 1/32 e 1/4 di giro; i tocchi si sommano.", 14, C_TENUE);
  lv_obj_set_width(note, lv_pct(100));
  lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
  r = riga(c);
  lv_obj_t* b = bottone(r, "Qui \xC3\xA8 chiuso", calib, (void*)"zero", 18);
  lv_obj_set_flex_grow(b, 1);
  lv_obj_set_height(b, 52);
  b = bottone(r, "Qui \xC3\xA8 aperto", calib, (void*)"max", 18);
  lv_obj_set_flex_grow(b, 1);
  lv_obj_set_height(b, 52);

  c = scheda(tarCorpo);
  lv_obj_set_size(c, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(c, 14, 0);
  lv_obj_set_style_pad_row(c, 10, 0);
  tFine = menuTendina(c, "Finecorsa", "Nessuno: taratura a software\nSolo sul chiuso (GPIO3)\nChiuso (GPIO3) e aperto (GPIO10)", fineScelta);
  lv_dropdown_set_selected(tFine, n->finecorsa == 3 || n->finecorsa == 2 ? 2 : n->finecorsa == 1 ? 1 : 0);
  tAuto = bottone(c, "Taratura automatica", calib, (void*)"auto", 18);
  lv_obj_set_size(tAuto, lv_pct(100), 52);
  lv_obj_set_style_bg_opa(tAuto, LV_OPA_40, LV_STATE_DISABLED);
  b = bottone(c, "Inverti verso", calib, (void*)"reverse", 18);
  lv_obj_set_size(b, lv_pct(100), 52);
  tVel = menuTendina(c, "Velocit\xC3\xA0", "Lenta\nMedia\nNormale\nVeloce\nMassima", velScelta);
  int v = 0;
  for (int i = 0; i < 5; i++) if (abs(VELOCITA[i] * 10 - n->velocita) < abs(VELOCITA[v] * 10 - n->velocita)) v = i;
  lv_dropdown_set_selected(tVel, v);
  b = bottone(c, "Ripristina la taratura di fabbrica", calib, (void*)"reset", 18);
  lv_obj_set_size(b, lv_pct(100), 52);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_ERRORE), 0);
  aggiornaTaratura();
  lv_screen_load(scrTar);
}
static void taraturaClic(lv_event_t*) { chiediPin("PIN per la taratura del motore", apriTaratura); }

// ============================================================
// Costruzione della scheda
// ============================================================
static std::string firmaDi(const Nodo& n) {
  std::string f = std::to_string(n.id) + "|" + std::to_string(n.tipo) + "|" + std::to_string(n.canali) + "|" +
                  std::to_string(n.haAlexa && alexaAttiva) + std::to_string(mqttAttivo) + "|" + std::to_string(n.haRele) + "|" + std::to_string(n.haTermo) + "|" + n.entitaHa + "|";
  for (auto& m : n.misure) f += m.chiave + ",";
  if (n.haTermo)  // il menu dei sensori dipende dai nodi con la temperatura
    for (auto& x : nodi()) if (!isnan(x.temp) || x.misure.size()) f += std::to_string(x.id) + x.nome + ",";
  f += "|" + std::to_string(n.haMaglia) + std::to_string(n.ripete >= 0) + std::to_string(reteSdPronta()) + std::to_string(n.batt > 0);
  if (n.haMaglia)  // il menu delle strade dipende dai nodi che possono ripetere
    for (auto& x : nodi()) if (x.ripete >= 0 && x.id != n.id) f += std::to_string(x.id) + x.nome + std::to_string(x.ripete) + ",";
  return f;
}

// Riquadro dei comandi in cima al dettaglio, secondo il tipo: canali del relè, termostato (temperatura, soglia,
// modo), motore (posizione, cursore, ▼ ■ ▲), PIR/contatto, telecamera, misure. Qui si creano solo gli oggetti;
// i valori li scrive aggiornaValori().
static void comando(const Nodo& n) {
  if (n.tipo == NODE_RELAY || (n.haRele && !n.haTermo)) {
    lv_obj_t* s = riquadro(nullptr);
    int canali = std::min<int>(std::max<int>(1, n.canali), 8);
    for (int c = 0; c < canali; c++) {
      lv_obj_t* r = scheda(s, C_SCHEDA2);
      lv_obj_set_size(r, lv_pct(100), 72);
      lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
      premuto(r);
      lv_obj_add_event_cb(r, canaleClic, LV_EVENT_CLICKED, (void*)(intptr_t)c);
      wCanaleIc[c] = icona(r, MDI_LIGHTBULB_OUTLINE, 40);
      lv_obj_align(wCanaleIc[c], LV_ALIGN_LEFT_MID, 4, 0);
      char b[24];
      snprintf(b, sizeof(b), "Canale %d", c + 1);
      wCanaleNome[c] = canali > 1 ? etichetta(r, b, 18, C_TENUE) : nullptr;  // un canale solo: basta lo stato
      if (wCanaleNome[c]) lv_obj_align(wCanaleNome[c], LV_ALIGN_TOP_LEFT, 60, 2);
      wCanaleSt[c] = etichetta(r, "", 24);
      lv_obj_align(wCanaleSt[c], canali > 1 ? LV_ALIGN_BOTTOM_LEFT : LV_ALIGN_LEFT_MID, 60, 0);
      wCanale[c] = r;
    }
    return;
  }
  if (n.haTermo) {
    lv_obj_t* s = riquadro(nullptr);
    lv_obj_t* r = riga(s);
    wVal = etichetta(r, "", 44);
    wStato = etichetta(r, "", 20, C_TENUE);
    etichetta(s, "Soglia", 16, C_TENUE);
    r = riga(s);
    lv_obj_t* m = bottone(r, MDI_MINUS, sogliaPiuMeno, (void*)0, 32);
    lv_obj_set_size(m, 96, 64);
    wSet = etichetta(r, "", 40);
    lv_obj_t* p = bottone(r, MDI_PLUS, sogliaPiuMeno, (void*)1, 32);
    lv_obj_set_size(p, 96, 64);
    static const char* const NOMI[] = {"Spento", "Auto", "Acceso"};
    scelta(s, NOMI, 3, wModi, modoClic);
    return;
  }
  if (n.tipo == NODE_PRINTER) {
    // stampante 3D: avanzamento, file, tempo, temperature, velocità - / +, pausa. File, parametri e console stanno
    // nella pagina della stampante (indirizzo nelle informazioni)
    lv_obj_t* s = riquadro(nullptr);
    lv_obj_t* r = riga(s);
    wVal = etichetta(r, "", 44);
    wStato = etichetta(r, "", 20, C_TENUE);
    wStBar = lv_bar_create(s);
    lv_obj_set_size(wStBar, lv_pct(100), 14);
    lv_bar_set_range(wStBar, 0, 1000);
    lv_obj_set_style_bg_color(wStBar, lv_color_hex(C_SCHEDA2), 0);
    lv_obj_set_style_bg_color(wStBar, lv_color_hex(C_ACCESO), LV_PART_INDICATOR);
    wStFile = etichetta(s, "", 18);
    lv_label_set_long_mode(wStFile, LV_LABEL_LONG_DOT);
    lv_obj_set_width(wStFile, lv_pct(100));
    wStTempo = etichetta(s, "", 18, C_TENUE);
    wStTemp = etichetta(s, "", 18, C_TENUE);
    etichetta(s, "Velocit\xC3\xA0", 16, C_TENUE);
    r = riga(s);
    lv_obj_t* m = bottone(r, MDI_MINUS, velPiuMeno, (void*)0, 32);
    lv_obj_set_size(m, 96, 64);
    wSet = etichetta(r, "", 40);
    lv_obj_t* p = bottone(r, MDI_PLUS, velPiuMeno, (void*)1, 32);
    lv_obj_set_size(p, 96, 64);
    wStPausa = bottone(s, MDI_PAUSE "  Pausa", pausaClic, nullptr, 22);
    lv_obj_set_size(wStPausa, lv_pct(100), 60);
    return;
  }
  if (n.tipo == NODE_MOTOR) {
    lv_obj_t* s = riquadro(nullptr);
    lv_obj_t* r = riga(s);
    wVal = etichetta(r, "", 44);
    wStato = etichetta(r, "", 20, C_TENUE);
    wSlider = lv_slider_create(s);
    lv_obj_set_size(wSlider, lv_pct(92), 26);
    lv_obj_set_style_margin_ver(wSlider, 14, 0);
    lv_obj_set_style_align(wSlider, LV_ALIGN_CENTER, 0);
    lv_slider_set_range(wSlider, 0, 100);
    lv_obj_add_event_cb(wSlider, sliderRilascio, LV_EVENT_RELEASED, nullptr);
    static const char* const IC[] = {MDI_ARROW_DOWN, MDI_STOP, MDI_ARROW_UP};
    lv_obj_t* b[3];
    scelta(s, IC, 3, b, motoreTasto, 60);
    for (auto x : b) lv_obj_set_style_text_font(lv_obj_get_child(x, 0), icone(32), 0);
    return;
  }
  if (n.tipo == NODE_PIR || n.tipo == NODE_CONTACT) {
    lv_obj_t* s = riquadro(nullptr);
    lv_obj_t* r = riga(s);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 16, 0);
    wBinIc = icona(r, "", 64, C_BLU);
    wBin = etichetta(r, "", 30);
  }
  if (n.tipo == NODE_CAMERA) {
    lv_obj_t* s = riquadro(nullptr);
    wStato = etichetta(s, "", 20, C_TENUE);
    lv_obj_t* b = bottone(s, MDI_PLAY "  Guarda", guarda, nullptr, 22);
    lv_obj_set_size(b, lv_pct(100), 60);
  }
  if (!n.misure.empty() || !isnan(n.temp)) {
    lv_obj_t* s = riquadro(nullptr);
    wMisure = contenitore(s);
    lv_obj_set_size(wMisure, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wMisure, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(wMisure, 8, 0);
    lv_obj_set_style_pad_column(wMisure, 8, 0);
  }
}

static void aggiornaMisure(const Nodo& n) {
  if (!wMisure) return;
  lv_obj_clean(wMisure);
  std::vector<std::pair<std::string, float>> v;
  for (auto& m : n.misure) if (infoMisura(m.chiave)) v.push_back({m.chiave, m.v});
  if (v.empty()) {  // vecchi nodi temperatura/umidità
    if (!isnan(n.temp)) v.push_back({"temp", n.temp});
    if (!isnan(n.umid)) v.push_back({"hum", n.umid});
  }
  for (auto& m : v) {
    const InfoMisura* im = infoMisura(m.first);
    lv_obj_t* t = scheda(wMisure, C_SCHEDA2);
    lv_obj_set_size(t, 205, 84);
    lv_obj_t* ic = icona(t, im->ic, 30, C_BLU);
    lv_obj_align(ic, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t* a = etichetta(t, im->nome, 16, C_TENUE);
    lv_obj_align(a, LV_ALIGN_TOP_LEFT, 38, 4);
    lv_obj_t* b = etichetta(t, n.online ? valoreMisura(m.first, m.second).c_str() : "--", 26);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  }
}

static void impostazioni(const Nodo& n) {
  lv_obj_t* s = riquadro("Impostazioni");
  lv_obj_set_style_pad_row(s, 4, 0);
  voce(s, "Nome", n.nome.c_str(), nomeClic);
  voce(s, "Stanza", n.stanza.empty() ? "--" : n.stanza.c_str(), stanzaClic);
  if (n.tipo == NODE_RELAY && n.entitaHa.empty()) {   // Home Assistant: non c'è
    etichetta(s, "Dopo un'interruzione di corrente", 16, C_TENUE);
    static const char* const NOMI[] = {"Com'era", "Spento", "Acceso"};
    scelta(s, NOMI, 3, wPw, pwClic, 48);
  }
  if (n.tipo == NODE_RELAY) wConf = interruttore(s, "Chiedi conferma al tocco", confClic);
  // integrazioni accese sull'ESP rete: il dispositivo ci compare o no
  if (n.haAlexa && alexaAttiva) wAlexa = interruttore(s, "Visibile su Alexa", alexaClic);
  if (mqttAttivo && n.entitaHa.empty()) wMqtt = interruttore(s, "Visibile su MQTT", mqttClic);
  if (n.haTermo) {
    sorgenti.clear();
    std::string opz = "Nessuno";
    sorgenti.push_back({0, "temp"});
    for (auto& x : nodi()) {
      if (x.id == n.id) continue;
      bool t = x.sa("temp"), t2 = x.sa("temp2");   // anche senza valore (subito dopo un riavvio dell'ESP rete)
      if (t) { opz += "\n" + x.nome; sorgenti.push_back({x.id, "temp"}); }
      if (t2) { opz += "\n" + x.nome + " (sonda)"; sorgenti.push_back({x.id, "temp2"}); }
    }
    wSrc = menuTendina(s, "Sensore di riferimento", opz.c_str(), srcScelta);
    etichetta(s, "Funzione", 16, C_TENUE);
    static const char* const C[] = {"Riscaldamento", "Raffrescamento"};
    scelta(s, C, 2, wCool, coolClic, 48);
    std::string ist;
    for (float v : ISTERESI) ist += (ist.empty() ? "" : "\n") + std::string(gradi(v).c_str());
    wIst = menuTendina(s, "Isteresi", ist.c_str(), istScelta);
    wTermoInfo = etichetta(s, "", 16, C_TENUE);
    lv_obj_set_width(wTermoInfo, lv_pct(100));
    lv_label_set_long_mode(wTermoInfo, LV_LABEL_LONG_WRAP);
  }
  if (n.tipo == NODE_MOTOR) voce(s, "Taratura, finecorsa, velocit\xC3\xA0", "", taraturaClic);
  if (n.haMaglia) {   // rete a maglia: da dove passa per arrivare alla radio, e se fa da ripetitore per gli altri
    strade = {0, -1};
    std::string opz = "Automatica (consigliata)\nDiretta, senza ripetitore";
    std::vector<const Nodo*> rip;
    for (auto& x : nodi()) if (x.ripete >= 0 && x.id != n.id) rip.push_back(&x);
    std::sort(rip.begin(), rip.end(), [](const Nodo* a, const Nodo* b) { return a->nome < b->nome; });
    for (auto x : rip) {
      opz += "\nTramite " + x->nome + (x->ripete ? "" : " (non ripete)");
      strade.push_back(x->id);
    }
    wStrada = menuTendina(s, "Strada verso la radio", opz.c_str(), stradaScelta);
    if (n.ripete >= 0) wRipete = interruttore(s, "Fa da ripetitore", ripeteClic);
  }
}

// Riquadro "Informazioni" (tipo, stato e segnale, entità di HA, sensori, microSD, batteria, collegamento radio,
// posizione del motore, ID, MAC): rifatto a ogni aggiornamento, è piccolo.
static void aggiornaInfo(const Nodo& n) {
  lv_obj_clean(wInfo);
  etichetta(wInfo, "Informazioni", 18, C_BLU);
  kv(wInfo, "Tipo", tipoNome(n));
  String st = n.online ? "Online" : "Offline";
  if (n.rssi) st += " (" + String(n.rssi) + " dBm)";
  if (!n.entitaHa.empty()) st += " \xC2\xB7 Home Assistant";
  else if (n.wifi) st += n.ip.empty() ? " \xC2\xB7 WiFi" : " \xC2\xB7 WiFi " + String(n.ip.c_str());
  kv(wInfo, "Stato", st);
  if (!n.entitaHa.empty()) kv(wInfo, "Entit\xC3\xA0", n.entitaHa.c_str());
  if (!n.sensori.empty()) kv(wInfo, "Sensori", n.sensori.c_str());
  if (!n.sd.empty()) kv(wInfo, "microSD", n.sd.c_str());
  if (n.batt) {
    char b[32];
    snprintf(b, sizeof(b), "%.2f V%s", n.batt / 1000.0f, n.battBassa ? " (scarica)" : "");
    kv(wInfo, "Batteria", b);
  }
  if (n.haMaglia) {
    String c = n.via ? "tramite " + String(n.viaNome.empty() ? "?" : n.viaNome.c_str()) : String("diretto");
    if (n.link >= 0) c += " \xC2\xB7 " + String(n.link) + " % dei messaggi arrivati";
    kv(wInfo, "Collegamento", c);
  }
  if (n.tipo == NODE_MOTOR && n.pos >= 0) {
    char b[64];
    snprintf(b, sizeof(b), "%d %% (passo %d di %d)", n.pos, n.passi, n.corsa);
    kv(wInfo, "Posizione", b);
  }
  kv(wInfo, "ID", String(n.id));
  if (!n.mac.empty()) kv(wInfo, "MAC", n.mac.c_str());
}

// Costruisce tutta la schermata di dettaglio del dispositivo aperto (intestazione, comandi, grafici/eventi,
// impostazioni, informazioni, Rimuovi). Si rifà solo quando cambia la "firma" del nodo, tenendo lo scorrimento.
static void costruisci() {
  const Nodo* n = nd();
  if (!n) return;
  int32_t sy = corpo ? lv_obj_get_scroll_y(corpo) : 0;
  lv_obj_clean(scr);
  wSotto = wVal = wStato = wSet = wSlider = wMisure = wBinIc = wBin = wAlexa = wMqtt = wConf = wTermoInfo = wSrc = wIst = nullptr;
  wStrada = wRipete = nullptr;
  wStBar = wStFile = wStTempo = wStTemp = wStPausa = nullptr;
  memset(wModi, 0, sizeof(wModi));
  memset(wPw, 0, sizeof(wPw));
  memset(wCool, 0, sizeof(wCool));
  memset(wCanale, 0, sizeof(wCanale));
  for (auto& a : canAtt) a = Attesa();
  firma = firmaDi(*n);

  lv_obj_t* t = intestazione(scr, n->nome.c_str(), [](lv_event_t*) { dettaglioChiudi(); });
  lv_obj_set_width(t, SCHERMO_L - 80);
  lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
  lv_obj_align(t, LV_ALIGN_TOP_LEFT, 64, 4);
  wSotto = etichetta(scr, "", 16, C_TENUE);
  lv_obj_align(wSotto, LV_ALIGN_TOP_LEFT, 64, 34);

  corpo = contenitore(scr);
  lv_obj_set_pos(corpo, 0, 62);
  lv_obj_set_size(corpo, SCHERMO_L, SCHERMO_A - 62);
  lv_obj_add_flag(corpo, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(corpo, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_flex_flow(corpo, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(corpo, 12, 0);
  lv_obj_set_style_pad_row(corpo, 10, 0);
  lv_obj_set_style_pad_bottom(corpo, 20, 0);

  comando(*n);
  if (reteSdPronta()) {   // storico sulla microSD dell'ESP rete
    lv_obj_t* r = riga(corpo);
    bool misure = !n->misure.empty() || !isnan(n->temp) || n->batt;
    if (misure) {
      lv_obj_t* b = bottone(r, MDI_CHART_LINE "  Grafici", [](lv_event_t*) { graficiApri(did); }, nullptr, 20);
      lv_obj_set_height(b, 56);
      lv_obj_set_flex_grow(b, 1);
    }
    lv_obj_t* b = bottone(r, MDI_HISTORY "  Eventi", [](lv_event_t*) { eventiApri(did); }, nullptr, 20);
    lv_obj_set_height(b, 56);
    lv_obj_set_flex_grow(b, 1);
  }
  impostazioni(*n);
  wInfo = riquadro(nullptr);
  lv_obj_set_style_pad_row(wInfo, 6, 0);
  wRimuovi = bottone(corpo, MDI_DELETE "  Rimuovi dispositivo", rimuoviClic, nullptr, 20);
  lv_obj_set_size(wRimuovi, lv_pct(100), 56);
  lv_obj_set_style_bg_color(wRimuovi, lv_color_hex(C_ERRORE), 0);
  rimuoviFino = 0;
  lv_obj_update_layout(corpo);
  lv_obj_scroll_to_y(corpo, sy, LV_ANIM_OFF);
}

// Scrive i valori attuali negli oggetti creati da costruisci(), senza ricrearli: stati dei canali (con l'attesa
// del tocco), termostato, motore, contatto/PIR, telecamera, interruttori, strada radio, misure e informazioni.
// Menu a tendina aperti e cursore premuto non si toccano.
static void aggiornaValori() {
  const Nodo* n = nd();
  if (!n) return;
  char b[64];
  String sotto = n->stanza.empty() ? String("Senza stanza") : String(n->stanza.c_str());
  sotto += n->online ? " \xC2\xB7 online" : " \xC2\xB7 offline";
  lv_label_set_text(wSotto, sotto.c_str());
  for (int c = 0; c < 8 && wCanale[c]; c++) {
    bool on = attesaStato(canAtt[c], (n->mask >> c) & 1);
    lv_obj_set_style_bg_color(wCanale[c], lv_color_hex(n->online && canAtt[c].chiesto ? C_ERRORE : on && n->online ? C_ACCESO : C_SCHEDA2), 0);
    lv_label_set_text(wCanaleIc[c], on ? MDI_LIGHTBULB_ON : MDI_LIGHTBULB_OUTLINE);
    lv_label_set_text(wCanaleSt[c], !n->online ? "Offline" : attesaTesto(canAtt[c], on));
    if (wCanaleNome[c]) lv_obj_set_style_text_color(wCanaleNome[c], lv_color_hex(on && n->online ? 0xFFF3E6 : C_TENUE), 0);
  }
  if (n->haTermo) {
    lv_label_set_text(wVal, gradi(n->termoTemp).c_str());
    lv_label_set_text(wStato, !n->online ? "Offline" : !n->termoOk ? "Manca la temperatura" : n->termoAcceso ? (n->termoRaffresca ? "Raffresca" : "Scalda")
                                          : (n->termoRaffresca ? "Non raffresca" : "Non scalda"));
    if (isnan(sogliaVoluta)) lv_label_set_text(wSet, gradi(n->termoSoglia).c_str());
    evidenzia(wModi, 3, n->termoModo == "off" ? 0 : n->termoModo == "auto" ? 1 : 2);
    evidenzia(wCool, 2, n->termoRaffresca ? 1 : 0);
    int s = 0;
    for (size_t i = 0; i < sorgenti.size(); i++)
      if (sorgenti[i].first == n->termoSrc && (!n->termoSrc || sorgenti[i].second == n->termoKind)) s = i;
    if (!lv_dropdown_is_open(wSrc)) lv_dropdown_set_selected(wSrc, s);
    int k = 2;
    for (int i = 0; i < 6; i++) if (fabsf(ISTERESI[i] - n->termoIst) < 0.05f) k = i;
    if (!lv_dropdown_is_open(wIst)) lv_dropdown_set_selected(wIst, k);
    if (!isnan(n->termoSoglia) && !isnan(n->termoIst)) {
      float on = n->termoRaffresca ? n->termoSoglia + n->termoIst : n->termoSoglia - n->termoIst;
      snprintf(b, sizeof(b), "Si accende a %s e si spegne a %s.", gradi(on).c_str(), gradi(n->termoSoglia).c_str());
      lv_label_set_text(wTermoInfo, b);
    }
  } else if (n->tipo == NODE_PRINTER && wStBar) {
    bool inCorso = n->stInCorso();
    if (inCorso || n->stFase == "finita") snprintf(b, sizeof(b), "%.1f %%", n->stPct);
    else b[0] = 0;
    for (char* c = b; *c; c++) if (*c == '.') *c = ',';
    lv_label_set_text(wVal, b);
    lv_label_set_text(wStato, !n->online ? "Offline" : !n->haStampa ? "In attesa dello stato" : testoStampa(*n).c_str());
    lv_obj_set_style_text_color(wStato, lv_color_hex(inCorso && n->online ? C_ACCESO : C_TENUE), 0);
    lv_bar_set_value(wStBar, (int32_t)(n->stPct * 10), LV_ANIM_OFF);
    lv_label_set_text(wStFile, n->stFase == "niente" ? "" : n->stFile.c_str());
    std::string tempo;
    if (inCorso && n->stManca >= 0) {
      time_t fine = time(nullptr) + n->stManca;
      struct tm t;
      localtime_r(&fine, &t);
      char h[8];
      strftime(h, sizeof(h), "%H:%M", &t);
      tempo = "Manca " + durataTesto(n->stManca) + " \xC2\xB7 fine verso le " + h;
    } else if (inCorso) tempo = "Trascorso " + durataTesto(n->stSec);
    lv_label_set_text(wStTempo, tempo.c_str());
    auto t = [](float v, float o) {
      if (isnan(v)) return std::string("--");
      char x[24];
      if (!isnan(o) && o > 0) snprintf(x, sizeof(x), "%.0f/%.0f\xC2\xB0", v, o);
      else snprintf(x, sizeof(x), "%.0f\xC2\xB0", v);
      return std::string(x);
    };
    lv_label_set_text(wStTemp, ("Ugello " + t(n->stU, n->stUo) + " \xC2\xB7 piatto " + t(n->stP, n->stPo)).c_str());
    if (velVoluta < 0) lv_label_set_text(wSet, n->stVel >= 0 ? (std::to_string(n->stVel) + " %").c_str() : "--");
    bool pausa = n->stFase == "pausa";
    lv_label_set_text(lv_obj_get_child(wStPausa, 0), pausa ? MDI_PLAY "  Riprendi" : MDI_PAUSE "  Pausa");
    if ((n->stFase == "stampa" || pausa) && n->online) lv_obj_remove_state(wStPausa, LV_STATE_DISABLED);
    else lv_obj_add_state(wStPausa, LV_STATE_DISABLED);
  } else if (n->tipo == NODE_MOTOR) {
    if (n->pos < 0) lv_label_set_text(wVal, "--");
    else { snprintf(b, sizeof(b), "%d %%", n->pos); lv_label_set_text(wVal, b); }
    lv_label_set_text(wStato, !n->online ? "Offline" : n->muove == 1 ? "Apre..." : n->muove == 2 ? "Chiude..." : n->pos < 0 || n->incerto ? "Posizione ignota"
                                          : !n->calibrato ? "Da tarare" : n->pos == 0 ? "Chiuso" : "Aperto");
    if (!lv_obj_has_state(wSlider, LV_STATE_PRESSED) && n->pos >= 0) lv_slider_set_value(wSlider, n->pos, LV_ANIM_OFF);
    aggiornaTaratura();
  }
  if (wBin) {
    bool pir = n->tipo == NODE_PIR;
    lv_label_set_text(wBinIc, pir ? MDI_MOTION_SENSOR : !n->bin.empty() ? (n->attivo ? MDI_ALERT_CIRCLE : MDI_CHECK) : n->attivo ? MDI_DOOR_OPEN : MDI_DOOR_CLOSED);
    lv_obj_set_style_text_color(wBinIc, lv_color_hex(n->attivo ? C_ACCESO : C_BLU), 0);
    lv_label_set_text(wBin, !n->online ? "Offline" : testoBin(*n));
  }
  if (n->tipo == NODE_CAMERA && wStato)
    lv_label_set_text(wStato, !n->online ? "Offline" : !n->haBin ? "Rilevamento del movimento spento" : n->attivo ? "Movimento adesso" : "Nessun movimento");
  if (wPw[0]) evidenzia(wPw, 3, n->powerOn == "off" ? 1 : n->powerOn == "on" ? 2 : 0);
  if (wAlexa) { if (n->alexa) lv_obj_add_state(wAlexa, LV_STATE_CHECKED); else lv_obj_remove_state(wAlexa, LV_STATE_CHECKED); }
  if (wConf) { if (n->conferma) lv_obj_add_state(wConf, LV_STATE_CHECKED); else lv_obj_remove_state(wConf, LV_STATE_CHECKED); }
  if (wMqtt) { if (n->mqtt) lv_obj_add_state(wMqtt, LV_STATE_CHECKED); else lv_obj_remove_state(wMqtt, LV_STATE_CHECKED); }
  if (wRipete) { if (n->ripete == 1) lv_obj_add_state(wRipete, LV_STATE_CHECKED); else lv_obj_remove_state(wRipete, LV_STATE_CHECKED); }
  if (wStrada && !lv_dropdown_is_open(wStrada)) {
    size_t k = 0;
    for (size_t i = 0; i < strade.size(); i++) if (strade[i] == n->strada) k = i;
    lv_dropdown_set_selected(wStrada, k);
  }
  aggiornaMisure(*n);
  aggiornaInfo(*n);
}

// ============================================================
static lv_obj_t* ritorno = nullptr;   // dove porta il "<" (gruppo), nullptr = home

void dettaglioApri(uint16_t id, lv_obj_t* rit) {
  if (!nodo(id)) return;
  if (!scr) scr = schermata();
  did = id;
  ritorno = rit;
  sogliaVoluta = NAN;
  velVoluta = -1;
  corpo = nullptr;
  costruisci();
  aggiornaValori();
  lv_screen_load(scr);
}

void dettaglioChiudi() {
  if (!did) return;
  did = 0;
  rimuoviFino = 0;
  lv_obj_t* a = lv_screen_active();
  if (a == scr || (scrTar && a == scrTar)) lv_screen_load(ritorno && gruppoAperto() ? ritorno : scrHome);
}

bool dettaglioAttivo() {
  lv_obj_t* a = lv_screen_active();
  return did && (a == scr || (scrTar && a == scrTar));
}

void dettaglioAggiorna() {
  if (!did) return;
  const Nodo* n = nd();
  if (!n) { mostraAvviso("Dispositivo rimosso", false); dettaglioChiudi(); return; }
  if (firmaDi(*n) != firma) costruisci();
  aggiornaValori();
}

void dettaglioPoll() {
  // soglia del termostato: si manda 0,8 s dopo l'ultimo tocco su - / +
  if (!isnan(sogliaVoluta) && millis() - sogliaQuando > 800) {
    if (did) reteSoglia(did, sogliaVoluta);
    sogliaVoluta = NAN;
  }
  // velocità della stampante: come la soglia
  if (velVoluta >= 0 && millis() - velQuando > 800) {
    if (did) reteStampaVel(did, velVoluta);
    velVoluta = -1;
  }
  static uint32_t ultimoAtt = 0;
  if (millis() - ultimoAtt >= 200) {   // finito il tempo fermo dopo un tocco: si guarda lo stato vero
    ultimoAtt = millis();
    for (int c = 0; c < 8; c++)
      if (attesaRivedi(canAtt[c]) && dettaglioAttivo()) { aggiornaValori(); break; }
  }
  if (rimuoviFino && (int32_t)(millis() - rimuoviFino) > 0) {
    rimuoviFino = 0;
    if (wRimuovi && did) lv_label_set_text(lv_obj_get_child(wRimuovi, 0), MDI_DELETE "  Rimuovi dispositivo");
  }
}
