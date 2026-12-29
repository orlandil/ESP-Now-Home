// HMI — "Dispositivi Tuya": come la sezione della pagina web (⚙ → Collegamenti, vedi src/rete/tuya.h). Con lo User
// Code dell'app Smart Life l'ESP rete chiede al cloud Tuya un QR (comando tuya_qr); il pannello lo mostra, lo si
// inquadra con l'app e l'ESP rete scarica dispositivi e chiavi (le chiavi non arrivano qui). Poi un tocco su un
// dispositivo trovato: nome, stanza, aggiunto (tuya_aggiungi). Tutto dai dati "tuya" dell'ESP rete (sistema("tuya")).
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"
#include <algorithm>

static lv_obj_t *scr, *lTesto, *qr, *lLista, *bAzione;
static lv_obj_t* sRiassunto;          // nella sezione di Collegamenti
static std::string qrTesto;
static std::vector<std::string> ids, nomi;   // dispositivi trovati che si possono aggiungere (indice = user data)
static uint32_t qrFine = 0;

static void invia(JsonDocument& d) {
  if (!reteInvia(d)) mostraAvviso("ESP rete non collegata", true);
}
static void manda(const char* cmd) {
  JsonDocument d;
  d["cmd"] = cmd;
  invia(d);
}

static std::string fase() { return sistema("tuya")["cloud"]["fase"] | ""; }
static bool inCorso() {
  std::string f = fase();
  return f == "chiede" || f == "qr" || f == "scarica";
}

static void indietro(lv_event_t*) {
  if (inCorso()) manda("tuya_qr_ferma");
  impRiapri(GRUPPO_COLLEGAMENTI);
}

static void collega() {
  std::string uc = sistema("tuya")["uc"] | "";
  chiediTesto("User Code dell'app Smart Life", uc, 15, [](const std::string& t) {
    if (t.empty()) { mostraAvviso("Scrivi lo User Code dell'app Smart Life", true); return; }
    JsonDocument d;
    d["cmd"] = "tuya_qr";
    d["uc"] = t;
    invia(d);
  });
}
static void azione(lv_event_t*) {
  if (inCorso()) manda("tuya_qr_ferma");
  else collega();
}

static void scegli(lv_event_t* e) {
  size_t k = (size_t)(intptr_t)lv_event_get_user_data(e);
  if (k >= ids.size()) return;
  std::string id = ids[k];
  chiediTesto("Nome del dispositivo", nomi[k].substr(0, 23), 23, [id](const std::string& nome) {
    if (nome.empty()) { mostraAvviso("Il nome non pu\xC3\xB2 essere vuoto", true); return; }
    std::vector<std::string> stanze;
    for (auto& x : nodi())
      if (!x.stanza.empty() && std::find(stanze.begin(), stanze.end(), x.stanza) == stanze.end()) stanze.push_back(x.stanza);
    std::sort(stanze.begin(), stanze.end());
    chiediTesto("Stanza", "", 15, [id, nome](const std::string& stanza) {
      JsonDocument d;
      d["cmd"] = "tuya_aggiungi";
      d["id"] = id;
      d["name"] = nome;
      d["room"] = stanza;
      if (!reteInvia(d)) { mostraAvviso("ESP rete non collegata", true); return; }
      mostraAvviso(("Aggiungo " + nome + "...").c_str(), false);
    }, stanze);
  });
}

static const char* nomeMisura(int k) {
  switch (k) {
    case M_POWER: return "potenza";
    case M_VOLTAGE: return "tensione";
    case M_CURRENT: return "corrente";
    case M_TEMP: return "temperatura";
    case M_HUM: return "umidit\xC3\xA0";
    default: return "misura";
  }
}

static void testoQr() {
  int s = std::max<int32_t>(0, (int32_t)(qrFine - millis()) / 1000);
  char b[220];
  snprintf(b, sizeof(b), "Apri l'app Smart Life, tocca + (o l'icona di scansione) e inquadra il QR. Poi conferma "
                         "l'accesso nell'app. Scade fra %d s.", s);
  lv_label_set_text(lTesto, b);
}

static void disegna() {
  if (!scr) return;
  JsonObjectConst t = sistema("tuya");
  JsonObjectConst c = t["cloud"];
  std::string f = c["fase"] | "";
  lv_obj_clean(lLista);
  ids.clear();
  nomi.clear();
  lv_obj_set_style_text_color(lTesto, lv_color_hex(f == "errore" ? C_ERRORE : C_TENUE), 0);
  lv_label_set_text(lv_obj_get_child(bAzione, 0), inCorso() ? "Annulla"
                                                 : f == "fatto" ? MDI_REFRESH "  Rifai l'accesso" : "Collega l'app Smart Life");
  lv_obj_set_style_bg_color(bAzione, lv_color_hex(inCorso() ? C_SCHEDA2 : C_PETROLIO), 0);
  if (f == "qr") {
    std::string q = c["qr"] | "";
    if (q != qrTesto) { qrTesto = q; lv_qrcode_update(qr, q.c_str(), q.length()); }
    qrFine = millis() + (uint32_t)(c["sec"] | 0) * 1000;
    lv_obj_remove_flag(qr, LV_OBJ_FLAG_HIDDEN);
    testoQr();
    return;
  }
  lv_obj_add_flag(qr, LV_OBJ_FLAG_HIDDEN);
  if (f == "chiede") { lv_label_set_text(lTesto, "Chiedo il QR al cloud Tuya..."); return; }
  if (f == "scarica") {
    char b[80];
    int tot = c["tot"] | 0;
    if (tot) snprintf(b, sizeof(b), "Accesso fatto. Scarico i dispositivi... %d/%d", (int)(c["fatti"] | 0), tot);
    else strlcpy(b, "Accesso fatto. Scarico i dispositivi...", sizeof(b));
    lv_label_set_text(lTesto, b);
    return;
  }
  if (f == "errore") { lv_label_set_text(lTesto, c["errore"] | "errore"); return; }
  if (f != "fatto") {
    lv_label_set_text(lTesto, "Prese, interruttori e teleruttori Tuya si comandano direttamente in rete, senza cloud. "
                              "Per aggiungerli serve una volta sola l'accesso con l'app Smart Life: tieni pronto il tuo "
                              "User Code (nell'app: Io > Impostazioni > Account e sicurezza > User Code).");
    return;
  }
  // elenco dei trovati che non sono già aggiunti
  std::vector<std::string> gia;
  for (JsonObjectConst d : t["disp"].as<JsonArrayConst>()) gia.push_back(d["id"] | "");
  int n = 0;
  for (JsonObjectConst d : c["trovati"].as<JsonArrayConst>()) {
    std::string id = d["id"] | "";
    if (std::find(gia.begin(), gia.end(), id) != gia.end()) continue;
    n++;
    std::string nome = d["name"] | id.c_str();
    bool sw = d["sw"] | false;
    JsonArrayConst mis = d["mis"];
    bool usa = !(d["noKey"] | false) && (sw || mis.size());
    std::string nota;
    if (d["noKey"] | false) nota = "non si comanda in locale";
    else if (!usa) nota = "niente che si possa usare in locale";
    else {
      if (sw) nota = "interruttore";
      for (JsonVariantConst k : mis) nota += std::string(nota.empty() ? "" : " + ") + nomeMisura(k | 0);
      const char* ip = d["ip"] | "";
      nota += *ip ? std::string(" \xC2\xB7 ") + ip : std::string(" \xC2\xB7 non ancora visto in rete");
    }
    lv_obj_t* s = scheda(lLista, C_SCHEDA2);
    lv_obj_set_size(s, lv_pct(100), 76);
    lv_obj_t* a = etichetta(s, nome.c_str(), 20, usa ? C_TESTO : C_TENUE);
    lv_obj_set_width(a, 330);
    lv_label_set_long_mode(a, LV_LABEL_LONG_DOT);
    lv_obj_align(a, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t* b = etichetta(s, nota.c_str(), 16, C_TENUE);
    lv_obj_set_width(b, 420);
    lv_label_set_long_mode(b, LV_LABEL_LONG_DOT);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    if (!usa) continue;
    lv_obj_add_flag(s, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s, lv_color_hex(C_PETROLIO), LV_STATE_PRESSED);
    lv_obj_add_event_cb(s, scegli, LV_EVENT_CLICKED, (void*)(intptr_t)ids.size());
    ids.push_back(id);
    nomi.push_back(nome);
    lv_obj_t* g = etichetta(s, "Aggiungi " MDI_CHEVRON_RIGHT, 18, C_BLU);
    lv_obj_align(g, LV_ALIGN_RIGHT_MID, 0, -10);
  }
  lv_label_set_text(lTesto, n ? "Dispositivi trovati nell'app: tocca quello da aggiungere."
                              : "Tutti i dispositivi dell'app sono gi\xC3\xA0 aggiunti.");
}

static void crea() {
  scr = schermata();
  intestazione(scr, "Dispositivi Tuya", indietro);
  lv_obj_t* c = contenitore(scr);
  lv_obj_set_pos(c, 0, 62);
  lv_obj_set_size(c, SCHERMO_L, SCHERMO_A - 62);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_hor(c, 12, 0);
  lv_obj_set_style_pad_row(c, 12, 0);
  lv_obj_set_style_pad_bottom(c, 20, 0);
  lTesto = etichetta(c, "", 18, C_TENUE);
  lv_obj_set_width(lTesto, lv_pct(100));
  lv_label_set_long_mode(lTesto, LV_LABEL_LONG_WRAP);
  qr = lv_qrcode_create(c);
  lv_qrcode_set_size(qr, 230);
  lv_qrcode_set_dark_color(qr, lv_color_hex(0x000000));
  lv_qrcode_set_light_color(qr, lv_color_hex(0xFFFFFF));
  lv_obj_set_style_border_color(qr, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_border_width(qr, 10, 0);   // margine bianco: senza, l'app non lo legge
  lv_obj_add_flag(qr, LV_OBJ_FLAG_HIDDEN);
  lLista = contenitore(c);
  lv_obj_set_size(lLista, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(lLista, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(lLista, 8, 0);
  bAzione = bottone(c, "", azione, nullptr, 20);
  lv_obj_set_size(bAzione, lv_pct(100), 56);
}

void tuyaApri() {
  chiediPin("PIN per aggiungere dispositivi Tuya", [] {
    if (!scr) crea();
    disegna();
    lv_screen_load(scr);
  });
}

static void riassunto() {
  if (!sRiassunto) return;
  JsonArrayConst a = sistema("tuya")["disp"];
  int on = 0;
  for (JsonObjectConst d : a) if (d["online"] | false) on++;
  char b[80];
  if (!a.size()) strlcpy(b, "Nessun dispositivo Tuya.", sizeof(b));
  else snprintf(b, sizeof(b), "%d dispositivi, %d collegati.", (int)a.size(), on);
  lv_label_set_text(sRiassunto, b);
}

void sistemaTuya(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "Tuya / Smart Life");
  sRiassunto = etichetta(s, "", 18, C_TENUE);
  bottone(s, "Aggiungi dispositivi Tuya", [](lv_event_t*) { tuyaApri(); });
  riassunto();
}

void tuyaPoll() {
  static uint32_t v = 0, sec = 0;
  if (v != verTuya) {
    v = verTuya;
    riassunto();
    if (scr && lv_screen_active() == scr) disegna();
  }
  if (scr && lv_screen_active() == scr && fase() == "qr" && millis() - sec >= 1000) { sec = millis(); testoQr(); }
}
