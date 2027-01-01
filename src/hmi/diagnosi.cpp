// HMI — Impostazioni > Diagnosi, come nella pagina web: si sceglie un dispositivo, l'ESP rete risponde subito con
// quello che sa (evento "diag") e poi, quando arriva, con il rapporto che il dispositivo stesso ha mandato.
// Le righe con parole in maiuscolo (NON TROVATO, OFFLINE, MANCANO...) sono in rosso. "Cerca di nuovo i sensori"
// compare solo se manca un sensore. I dispositivi di Home Assistant e Tuya non ci sono: non rispondono.
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"
#include <algorithm>

static lv_obj_t *dSel, *dCerca, *dRete, *dTitDisp, *dDisp;
static std::vector<uint16_t> dIds;   // dispositivi nell'ordine del menu (il primo, 0, è "Scegli...")
static uint16_t dId = 0;             // dispositivo scelto
static bool dAttesa = false;         // chiesto, ancora niente dall'ESP rete
static uint32_t dArrivato = 0;       // millis() del "diag" mostrato
static uint32_t vNodi = 0xFFFFFFFF, vDiag = 0;

// come diagRighe() della pagina: una parola di almeno 4 lettere tutte maiuscole (anche accentate), tolte le sigle
static bool rigaProblema(const std::string& r) {
  size_t i = 0, n = r.size();
  auto maiuscola = [&](size_t k, size_t* l) {
    unsigned char c = r[k];
    if (c >= 'A' && c <= 'Z') { *l = 1; return true; }
    if (c == 0xC3 && k + 1 < n && (unsigned char)r[k + 1] >= 0x80 && (unsigned char)r[k + 1] <= 0x9A) { *l = 2; return true; }
    return false;
  };
  auto lettera = [&](size_t k) { unsigned char c = r[k]; return isalnum(c) || c >= 0x80; };
  while (i < n) {
    size_t l;
    if (!maiuscola(i, &l) || (i && lettera(i - 1))) { i++; continue; }
    size_t j = i, quante = 0;
    while (j < n && maiuscola(j, &l)) { j += l; quante++; }
    if (quante >= 4 && (j >= n || !lettera(j))) {
      std::string p = r.substr(i, j - i);
      if (p != "PSRAM" && p != "GPIO" && p != "SDIO") return true;
    }
    i = j > i ? j : i + 1;
  }
  return false;
}

static void righe(lv_obj_t* c, const std::vector<std::string>& t) {
  lv_obj_clean(c);
  for (auto& r : t) {
    lv_obj_t* l = etichetta(c, r.c_str(), 16, rigaProblema(r) ? C_ERRORE : C_TESTO);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
}

static std::vector<std::string> spezza(const std::string& t) {
  std::vector<std::string> v;
  size_t a = 0;
  while (a <= t.size()) {
    size_t b = t.find('\n', a);
    if (b == std::string::npos) b = t.size();
    if (b > a) v.push_back(t.substr(a, b - a));
    a = b + 1;
  }
  return v;
}

static void mostra() {
  const DiagRapporto& d = diagUltimo;
  bool nostro = dId && d.id == dId && !dAttesa;
  bool manca = false;
  if (nostro) {
    for (auto& r : d.rete) if (!r.compare(0, 7, "MANCANO")) manca = true;
    for (auto& r : spezza(d.disp))
      if (r.find("Sensor") != std::string::npos && (r.find("NON TROVATO") != std::string::npos ||
          r.find("NESSUNO") != std::string::npos || r.find("NON PRONTO") != std::string::npos)) manca = true;
  }
  if (manca) lv_obj_remove_flag(dCerca, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(dCerca, LV_OBJ_FLAG_HIDDEN);
  if (!dId) {
    righe(dRete, {"Scegli un dispositivo qui sopra."});
    lv_label_set_text(dTitDisp, "Rapporto del dispositivo");
    righe(dDisp, {});
    return;
  }
  if (!nostro) {
    righe(dRete, {"Chiedo all'ESP rete..."});
    lv_label_set_text(dTitDisp, "Rapporto del dispositivo");
    righe(dDisp, {});
    return;
  }
  righe(dRete, d.rete);
  std::string tit = "Rapporto del dispositivo";
  if (!d.disp.empty() && d.fa >= 0) {
    int s = d.fa + (int)((millis() - dArrivato) / 1000);
    char b[32];
    if (s < 90) snprintf(b, sizeof(b), " (%d s fa)", s);
    else if (s < 5400) snprintf(b, sizeof(b), " (%d min fa)", (s + 30) / 60);
    else snprintf(b, sizeof(b), " (%d h fa)", (s + 1800) / 3600);
    tit += b;
  }
  lv_label_set_text(dTitDisp, tit.c_str());
  const Nodo* n = nodo(dId);
  std::vector<std::string> v;
  if (d.stato == "attesa") v.push_back(n && n->batteria ? "Chiesto: risponde al prossimo risveglio (a batteria dorme)."
                                                        : "Chiesto, aspetto la risposta...");
  else if (d.stato == "vecchio") v.push_back("Il firmware di questo dispositivo non sa ancora rispondere: aggiornalo.");
  else if (d.stato == "no") v.push_back("Non ha risposto.");
  else if (d.disp.empty() && !(n && n->online)) v.push_back("Offline: nessun rapporto ricevuto da quando l'ESP rete \xC3\xA8 accesa.");
  size_t note = v.size();   // le frasi sullo stato della domanda, in grigio prima del rapporto
  for (auto& r : spezza(d.disp)) v.push_back(r);
  righe(dDisp, v);
  for (size_t k = 0; k < note; k++) lv_obj_set_style_text_color(lv_obj_get_child(dDisp, k), lv_color_hex(C_TENUE), 0);
}

static void chiedi(bool cerca) {
  if (!dId) { mostra(); return; }
  dAttesa = true;
  mostra();
  if (!reteDiag(dId, cerca)) { dAttesa = false; righe(dRete, {"Non sono collegato all'ESP rete."}); }
}

// menu dei dispositivi come la pagina: prima quelli offline, poi per nome
static void lista() {
  std::vector<const Nodo*> v;
  for (auto& n : nodi()) if (!n.haTuya) v.push_back(&n);
  std::sort(v.begin(), v.end(), [](const Nodo* a, const Nodo* b) {
    if (a->online != b->online) return !a->online;
    return a->nome < b->nome;
  });
  std::string o = "Scegli...";
  dIds.assign(1, 0);
  uint32_t sel = 0;
  for (auto* n : v) {
    o += "\n" + n->nome;
    if (!n->online)
      o += n->stato == "mai" ? " \xC2\xB7 mai visto" : !n->riavvio.empty() ? " \xC2\xB7 riavvio per " + n->riavvio : " \xC2\xB7 offline";
    if (n->id == dId) sel = dIds.size();
    dIds.push_back(n->id);
  }
  lv_dropdown_set_options(dSel, o.c_str());
  lv_dropdown_set_selected(dSel, sel);
  if (dId && !sel) dId = 0;   // rimosso nel frattempo
}

static void scelto(lv_event_t*) {
  uint32_t i = lv_dropdown_get_selected(dSel);
  dId = i < dIds.size() ? dIds[i] : 0;
  chiedi(false);
}

void sistemaDiagnosi(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "Dispositivo");
  dSel = lv_dropdown_create(s);
  lv_obj_set_width(dSel, lv_pct(100));
  lv_obj_set_style_text_font(dSel, testo(20), 0);
  lv_obj_set_style_text_font(lv_dropdown_get_list(dSel), testo(20), 0);
  lv_obj_add_event_cb(dSel, scelto, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_t* r = contenitore(s);
  lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_column(r, 10, 0);
  lv_obj_set_style_pad_row(r, 10, 0);
  bottone(r, MDI_REFRESH " Interroga di nuovo", [](lv_event_t*) { chiedi(false); }, nullptr, 18);
  dCerca = bottone(r, "Cerca di nuovo i sensori", [](lv_event_t*) { chiedi(true); }, nullptr, 18);
  lv_obj_add_flag(dCerca, LV_OBJ_FLAG_HIDDEN);

  s = sezione(c, "Cosa sa l'ESP rete");
  dRete = contenitore(s);
  lv_obj_set_size(dRete, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(dRete, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(dRete, 4, 0);

  s = sezione(c, "Rapporto del dispositivo");
  dTitDisp = lv_obj_get_child(s, 0);
  dDisp = contenitore(s);
  lv_obj_set_size(dDisp, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(dDisp, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(dDisp, 4, 0);
}

void diagnosiApri() {
  vNodi = verNodi;
  lista();
  if (dId) chiedi(false); else mostra();
}

void diagnosiPoll(bool aperta) {
  if (!aperta) return;
  if (vNodi != verNodi && !lv_dropdown_is_open(dSel)) { vNodi = verNodi; lista(); }
  if (vDiag != verDiag) {
    vDiag = verDiag;
    if (dId && diagUltimo.id == dId) { dAttesa = false; dArrivato = millis(); mostra(); }
  }
}
