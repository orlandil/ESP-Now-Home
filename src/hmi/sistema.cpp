// HMI — impostazioni dell'ESP rete sul pannello, dentro la schermata Impostazioni (ui.cpp):
//   Casa (sola lettura: si cambia dalla pagina web), Collegamenti (Alexa e MQTT accesi/spenti, "Collega un Echo",
//   Echo autorizzati), Ventola (modo e soglie), Alimentazione (avviso di blackout), cambio del PIN dell'ESP rete, stato dell'ESP rete e della microSD.
// La configurazione delle integrazioni (broker MQTT, calendari, telecamere di altri sistemi) resta sulla pagina web.
// I dati arrivano da sistema() (rete.cpp); con le impostazioni aperte si chiede {"cmd":"info"} ogni 5 s.
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"

static lv_obj_t *sCasa, *sAuto;
static lv_obj_t *swAlexa, *sAlexa, *bLink, *lEcho, *swMqtt, *sMqtt;
static lv_obj_t *sFan, *bFan[3], *rSoglie, *ddOn, *ddOff;
static lv_obj_t *swAlim, *swAlimBatt, *swAlimSonno, *ddAlimSoglia, *sAlim;
static const float SOGLIE_SONNO[] = {3.2f, 3.3f, 3.4f, 3.5f};
static lv_obj_t *sRete, *sSd, *sAgg, *bAggTutto, *bAggFerma, *bAggControlla;
static int aggAtteso = -1;   // "Controlla adesso": contatore dei controlli quando si è premuto (-1 = nessuna attesa)
static uint32_t vSis = 0xFFFFFFFF;
static std::string firmaEcho = "-";

static const char* const FAN_MODI[] = {"auto", "on", "off"};
static const char* const FAN_NOMI[] = {"Automatica", "Sempre accesa", "Spenta"};
#define FAN_MIN_ON  35   // primo valore del menu "Accende a"
#define FAN_MIN_OFF 30   // primo valore del menu "Spegne a"

// ---------------- piccoli pezzi ----------------
static lv_obj_t* riga(lv_obj_t* p) {
  lv_obj_t* r = contenitore(p);
  lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(r, 8, 0);
  return r;
}
static lv_obj_t* testoLungo(lv_obj_t* p, int px = 16, uint32_t col = C_TENUE) {
  lv_obj_t* l = etichetta(p, "", px, col);
  lv_obj_set_width(l, lv_pct(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  return l;
}
static lv_obj_t* interruttore(lv_obj_t* p, const char* nome, lv_event_cb_t cb) {
  lv_obj_t* r = riga(p);
  lv_obj_set_height(r, 52);
  etichetta(r, nome, 20);
  lv_obj_t* sw = lv_switch_create(r);
  lv_obj_set_size(sw, 64, 34);
  lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, nullptr);
  return sw;
}
static void imposta(lv_obj_t* sw, bool on) {
  if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
  else lv_obj_remove_state(sw, LV_STATE_CHECKED);
}
static void invia(JsonDocument& d) {
  if (!reteInvia(d)) mostraAvviso("ESP rete non collegata", true);
}
static String durata(uint32_t s) {
  char b[32];
  if (s >= 86400) snprintf(b, sizeof(b), "%u giorni e %u ore", (unsigned)(s / 86400), (unsigned)(s % 86400 / 3600));
  else if (s >= 3600) snprintf(b, sizeof(b), "%u ore e %u minuti", (unsigned)(s / 3600), (unsigned)(s % 3600 / 60));
  else snprintf(b, sizeof(b), "%u minuti", (unsigned)(s / 60));
  return b;
}

// ---------------- Alexa ----------------
static void alexaCambia(lv_event_t*) {
  bool voluto = lv_obj_has_state(swAlexa, LV_STATE_CHECKED);
  imposta(swAlexa, sistema("alexa")["on"] | false);   // resta com'era finché l'ESP rete non conferma
  chiediPin(voluto ? "PIN per accendere Alexa" : "PIN per spegnere Alexa", [voluto]() {
    JsonDocument d;
    d["cmd"] = "alexa";
    d["on"] = voluto;
    invia(d);
  });
}
static void alexaLink(lv_event_t*) {
  JsonDocument d;
  d["cmd"] = alexaLinkFine ? "alexa_link_stop" : "alexa_link";
  if (alexaLinkFine) { invia(d); return; }
  chiediPin("PIN per collegare un Echo", []() {
    JsonDocument d;
    d["cmd"] = "alexa_link";
    invia(d);
  });
}
static void alexaDimentica(lv_event_t* e) {
  lv_obj_t* b = (lv_obj_t*)lv_event_get_target(e);
  std::string ip = (const char*)lv_obj_get_user_data(b);
  chiediPin(("PIN per dimenticare l'Echo " + ip).c_str(), [ip]() {
    JsonDocument d;
    d["cmd"] = "alexa_forget";
    d["ip"] = ip;
    invia(d);
  });
}
static void disegnaEcho(JsonArrayConst echo) {
  std::string f;
  for (JsonVariantConst v : echo) f += std::string(v.as<const char*>() ? v.as<const char*>() : "") + ",";
  if (f == firmaEcho) return;
  firmaEcho = f;
  lv_obj_clean(lEcho);
  static std::vector<std::string> ip;   // testi dei pulsanti "Dimentica" (user_data)
  ip.clear();
  for (JsonVariantConst v : echo) ip.push_back(v.as<const char*>() ? v.as<const char*>() : "");
  if (ip.empty()) { etichetta(lEcho, "Nessun Echo collegato", 16, C_TENUE); return; }
  etichetta(lEcho, "Echo autorizzati", 16, C_TENUE);
  for (auto& x : ip) {
    lv_obj_t* r = riga(lEcho);
    etichetta(r, x.c_str(), 18);
    lv_obj_t* b = bottone(r, "Dimentica", alexaDimentica, nullptr, 16);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_SCHEDA2), 0);
    lv_obj_set_user_data(b, (void*)x.c_str());
  }
}

// ---------------- MQTT ----------------
static void mqttCambia(lv_event_t*) {
  bool voluto = lv_obj_has_state(swMqtt, LV_STATE_CHECKED);
  JsonObjectConst m = sistema("mqtt");
  imposta(swMqtt, m["on"] | false);
  if (!(m["host"] | "")[0]) { mostraAvviso("MQTT si configura dalla pagina web", true); return; }
  chiediPin(voluto ? "PIN per accendere MQTT" : "PIN per spegnere MQTT", [voluto]() {
    JsonObjectConst m = sistema("mqtt");
    JsonDocument d;   // stesse impostazioni di prima; la password non si manda: l'ESP rete tiene la sua
    d["cmd"] = "mqtt";
    d["on"] = voluto;
    d["host"] = m["host"] | "";
    d["port"] = m["port"] | 1883;
    d["user"] = m["user"] | "";
    d["prefix"] = m["prefix"] | "enh";
    d["disc"] = m["disc"] | true;
    invia(d);
  });
}

// ---------------- Ventola ----------------
static void fanManda(const char* modo) {
  JsonDocument d;
  d["cmd"] = "fan";
  d["mode"] = modo;
  d["onC"] = FAN_MIN_ON + (int)lv_dropdown_get_selected(ddOn);
  d["offC"] = FAN_MIN_OFF + (int)lv_dropdown_get_selected(ddOff);
  invia(d);
}
static void fanModo(lv_event_t* e) { fanManda(FAN_MODI[(int)(intptr_t)lv_event_get_user_data(e)]); }
static void fanSoglia(lv_event_t*) { fanManda(sistema("fan")["mode"] | "auto"); }
static lv_obj_t* menuGradi(lv_obj_t* p, const char* nome, int da, int a) {
  lv_obj_t* c = contenitore(p);
  lv_obj_set_size(c, 0, LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(c, 1);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(c, 4, 0);
  etichetta(c, nome, 16, C_TENUE);
  String o;
  for (int g = da; g <= a; g++) o += (o.length() ? "\n" : "") + String(g) + " \xC2\xB0" "C";
  lv_obj_t* d = lv_dropdown_create(c);
  lv_obj_set_width(d, lv_pct(100));
  lv_obj_set_style_text_font(d, testo(20), 0);
  lv_dropdown_set_options(d, o.c_str());
  lv_obj_add_event_cb(d, fanSoglia, LV_EVENT_VALUE_CHANGED, nullptr);
  return d;
}

// ---------------- Alimentazione (avviso di blackout, src/rete/alimentazione.h) ----------------
static void alimManda(lv_event_t*) {
  JsonDocument d;
  d["cmd"] = "alim";
  d["on"] = lv_obj_has_state(swAlim, LV_STATE_CHECKED);
  d["batt"] = lv_obj_has_state(swAlimBatt, LV_STATE_CHECKED);
  d["sonno"] = lv_obj_has_state(swAlimSonno, LV_STATE_CHECKED);
  d["soglia"] = SOGLIE_SONNO[lv_dropdown_get_selected(ddAlimSoglia) % 4];
  JsonObjectConst a = sistema("alim");
  imposta(swAlim, a["on"] | false);        // restano com'erano finché l'ESP rete non conferma
  imposta(swAlimBatt, a["batt"] | false);
  imposta(swAlimSonno, a["sonno"] | true);
  invia(d);
}
static String volt(float v) {
  char b[16];
  snprintf(b, sizeof(b), "%.2f V", v);
  for (char* p = b; *p; p++) if (*p == '.') *p = ',';
  return b;
}
static String perQuanto(uint32_t s) {
  if (s < 90) return String(s) + " s";
  if (s < 5400) return String((s + 30) / 60) + " min";
  return durata(s);
}

// ---------------- PIN ----------------
static void cambiaPin(lv_event_t*) {
  chiediPin("Cambio PIN, 1 di 3: il PIN ATTUALE", []() {
    chiediNumero("Cambio PIN, 2 di 3: il NUOVO PIN (4-8 cifre)", [](const std::string& p1) {
      if (p1.size() < 4 || p1.size() > 8) { mostraAvviso("Il nuovo PIN deve avere da 4 a 8 cifre", true); return; }
      chiediNumero("Cambio PIN, 3 di 3: ripeti il NUOVO PIN", [p1](const std::string& p2) {
        if (p1 != p2) { mostraAvviso("I due PIN non sono uguali", true); return; }
        if (!reteCambiaPin(p1)) mostraAvviso("ESP rete non collegata", true);
        else mostraAvviso("Cambio il PIN: vale anche per la pagina web e gli altri pannelli", false);
      });
    });
  });
}

// ============================================================
void sistemaCasa(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "Casa");
  sCasa = testoLungo(s, 18, C_TESTO);
  etichetta(s, "Posizione e ora si cambiano dalla pagina web.", 16, C_TENUE);
  sAuto = testoLungo(s, 16, C_ERRORE);
}

void sistemaCollegamenti(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "Alexa");
  swAlexa = interruttore(s, "Accesa", alexaCambia);
  sAlexa = testoLungo(s);
  bLink = bottone(s, "Collega un Echo", alexaLink);
  bottone(s, "Liste di Alexa (spesa, cose da fare)", [](lv_event_t*) { listeApri(-1, lv_screen_active()); });
  lEcho = contenitore(s);
  lv_obj_set_size(lEcho, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(lEcho, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(lEcho, 6, 0);
  s = sezione(c, "MQTT");
  swMqtt = interruttore(s, "Acceso", mqttCambia);
  sMqtt = testoLungo(s);
  sistemaTuya(c);
  lv_obj_t* l = testoLungo(c);
  lv_label_set_text(l, "Broker, calendari e telecamere di altri sistemi si configurano dalla pagina web.");
  lv_obj_set_style_pad_hor(l, 10, 0);
}

void sistemaVentola(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "Ventola dell'ESP rete");
  sFan = testoLungo(s, 18, C_TESTO);
  lv_obj_t* r = riga(s);
  for (int i = 0; i < 3; i++) {
    bFan[i] = bottone(r, FAN_NOMI[i], fanModo, (void*)(intptr_t)i, 18);
    lv_obj_set_height(bFan[i], 52);
    lv_obj_set_flex_grow(bFan[i], 1);
  }
  rSoglie = riga(s);
  lv_obj_set_flex_align(rSoglie, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_column(rSoglie, 12, 0);
  ddOn = menuGradi(rSoglie, "Accende a", FAN_MIN_ON, 85);
  ddOff = menuGradi(rSoglie, "Spegne a", FAN_MIN_OFF, 82);
}

void sistemaAlimentazione(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "Alimentazione");
  sAlim = testoLungo(s, 18, C_TESTO);
  swAlim = interruttore(s, "Controlla la corrente", alimManda);
  swAlimBatt = interruttore(s, "Misura anche la batteria dell'UPS", alimManda);
  swAlimSonno = interruttore(s, "Batteria scarica: spegni fino al ritorno", alimManda);
  lv_obj_t* r = riga(s);
  etichetta(r, "Spegni sotto", 20);
  ddAlimSoglia = lv_dropdown_create(r);
  lv_obj_set_width(ddAlimSoglia, 140);
  lv_obj_set_style_text_font(ddAlimSoglia, testo(20), 0);
  lv_dropdown_set_options(ddAlimSoglia, "3,2 V\n3,3 V\n3,4 V\n3,5 V");
  lv_obj_add_event_cb(ddAlimSoglia, alimManda, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_t* l = testoLungo(s);
  lv_label_set_text(l, "Avvisa quando manca la corrente e quando torna, anche su Telegram. Servono due resistenze da "
                       "100 k\xCE\xA9: dal 5 V in ingresso all'UPS al GPIO4 dell'ESP rete, e dal GPIO4 a GND. Per la batteria "
                       "lo stesso partitore dal + delle celle al GPIO5. Durante il blackout, se il router non risponde "
                       "per 2 minuti, il WiFi si spegne e si riprova ogni 5 minuti e la ventola si ferma (salvo sopra 70 \xC2\xB0" "C). Sotto la soglia la radio si spegne "
                       "(filo GPIO14 \xE2\x86\x92 EN) e l'ESP rete dorme: riparte da sola quando torna la corrente.");
}

void sistemaPin(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "PIN dell'ESP rete");
  lv_obj_t* l = testoLungo(s);
  lv_label_set_text(l, "Serve per la pagina web, per questo pannello e per gli altri: cambiandolo qui vale per tutti.");
  bottone(s, "Cambia il PIN", cambiaPin);
}

// Aggiornamenti da GitHub (aggiorna.h dell'ESP rete): come la sezione "Aggiornamenti" della pagina
static void aggManda(const char* cmd) {
  JsonDocument d;
  d["cmd"] = cmd;
  invia(d);
}
static const char* aggIcona(const char* stato) {
  return !strcmp(stato, "fatto") ? "\xE2\x9C\x94" : !strcmp(stato, "errore") ? "\xE2\x9C\x96" : !strcmp(stato, "corso") ? "\xE2\x86\xBB"
       : !strcmp(stato, "saltato") ? "\xE2\x80\x93" : "\xE2\x97\x8B";
}

void sistemaStato(lv_obj_t* c) {
  lv_obj_t* s = sezione(c, "Aggiornamenti");
  sAgg = testoLungo(s, 18, C_TESTO);
  lv_obj_t* r = riga(s);
  bAggControlla = bottone(r, "Controlla adesso", [](lv_event_t*) {
    aggAtteso = sistema("aggiorna")["controlli"] | 0;
    aggManda("aggiorna_controlla");
    mostraAvviso("Chiedo a GitHub...", false);
  });
  bAggTutto = bottone(r, "Aggiorna tutto", [](lv_event_t*) {
    chiediPin("PIN per aggiornare tutto", []() { aggManda("aggiorna_tutto"); });
  });
  bAggFerma = bottone(r, "Ferma", [](lv_event_t*) { aggManda("aggiorna_ferma"); });
  lv_obj_t* l = testoLungo(s);
  lv_label_set_text(l, "L'ESP rete controlla ogni giorno se su GitHub c'\xC3\xA8 una versione nuova. \"Aggiorna tutto\" aggiorna "
                       "un dispositivo alla volta (per ultima l'ESP rete); i nodi a batteria quando si svegliano.");
  s = sezione(c, "ESP rete");
  sRete = testoLungo(s);
  s = sezione(c, "Storico (microSD dell'ESP rete)");
  sSd = testoLungo(s);
}

// ============================================================
static void aggiorna() {
  char b[400];
  // ---- Casa ----
  JsonObjectConst k = sistema("casa");
  String t;
  const char* lab = k["label"] | "";
  if (k["lat"].is<float>()) {
    snprintf(b, sizeof(b), "%s%s(%.4f, %.4f)", lab, *lab ? " " : "", k["lat"].as<float>(), k["lon"].as<float>());
    t = b;
  } else t = "Posizione non impostata";
  if (k["sunrise"].is<const char*>())
    t += String("\nAlba ") + (k["sunrise"] | "") + " \xC2\xB7 tramonto " + (k["sunset"] | "");
  t += (k["timeOk"] | false) ? "\nOra sincronizzata" : "\nOra non ancora sincronizzata";
  lv_label_set_text(sCasa, t.c_str());
  bool autoOk = k["auto"] | true;
  lv_label_set_text(sAuto, autoOk ? "" : "Automazioni disattivate dopo troppi riavvii: si riattivano caricando un firmware nuovo.");
  if (autoOk) lv_obj_add_flag(sAuto, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(sAuto, LV_OBJ_FLAG_HIDDEN);

  // ---- Alexa ----
  JsonObjectConst a = sistema("alexa");
  bool alexa = a["on"] | false;
  imposta(swAlexa, alexa);
  if (alexaLinkFine) {
    uint32_t r = (int32_t)(alexaLinkFine - millis()) > 0 ? (alexaLinkFine - millis()) / 1000 : 0;
    snprintf(b, sizeof(b), "Collegamento aperto ancora %u:%02u: di' \"Alexa, cerca dispositivi\".", (unsigned)(r / 60), (unsigned)(r % 60));
    lv_label_set_text(sAlexa, b);
  } else {
    lv_label_set_text(sAlexa, alexa ? "Gli Echo vedono i rel\xC3\xA8 come luci." : "Spenta: gli Echo non vedono i dispositivi.");
  }
  lv_label_set_text(lv_obj_get_child(bLink, 0), alexaLinkFine ? "Basta cos\xC3\xAC" : "Collega un Echo");
  if (alexa) { lv_obj_remove_flag(bLink, LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(lEcho, LV_OBJ_FLAG_HIDDEN); }
  else { lv_obj_add_flag(bLink, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(lEcho, LV_OBJ_FLAG_HIDDEN); }
  disegnaEcho(a["echos"].as<JsonArrayConst>());

  // ---- MQTT ----
  JsonObjectConst m = sistema("mqtt");
  bool mq = m["on"] | false;
  const char* host = m["host"] | "";
  imposta(swMqtt, mq);
  if (!*host) {
    lv_label_set_text(sMqtt, "Non configurato: si imposta dalla pagina web (Impostazioni " MDI_ARROW_RIGHT_THIN " Collegamenti " MDI_ARROW_RIGHT_THIN " MQTT).");
    lv_obj_add_state(swMqtt, LV_STATE_DISABLED);
  } else {
    lv_obj_remove_state(swMqtt, LV_STATE_DISABLED);
    if (!mq) snprintf(b, sizeof(b), "Spento (broker %s:%d)", host, (int)(m["port"] | 1883));
    else if (m["connected"] | false) snprintf(b, sizeof(b), "Collegato a %s:%d \xC2\xB7 %u messaggi", host, (int)(m["port"] | 1883), (unsigned)(m["sent"] | 0));
    else snprintf(b, sizeof(b), "Non collegato a %s:%d%s%s", host, (int)(m["port"] | 1883), m["error"].is<const char*>() ? ": " : "", m["error"] | "");
    lv_label_set_text(sMqtt, b);
  }

  // ---- Ventola ----
  JsonObjectConst f = sistema("fan");
  const char* modo = f["mode"] | "auto";
  if (f["temp"].is<float>()) snprintf(b, sizeof(b), "Scheda a %.1f \xC2\xB0" "C \xC2\xB7 ventola %s", f["temp"].as<float>(), (f["on"] | false) ? "accesa" : "spenta");
  else snprintf(b, sizeof(b), "Ventola %s", (f["on"] | false) ? "accesa" : "spenta");
  if (f["blackout"] | false) {
    size_t n = strlen(b);
    snprintf(b + n, sizeof(b) - n, "\nBlackout: si accende solo sopra %d \xC2\xB0" "C", (int)(f["blackoutC"] | 70));
  }
  lv_label_set_text(sFan, b);
  for (int i = 0; i < 3; i++)
    lv_obj_set_style_bg_color(bFan[i], lv_color_hex(!strcmp(modo, FAN_MODI[i]) ? C_ACCESO : C_SCHEDA2), 0);
  int on = f["onC"] | 55, off = f["offC"] | 47;
  if (!lv_dropdown_is_open(ddOn)) lv_dropdown_set_selected(ddOn, constrain(on - FAN_MIN_ON, 0, 85 - FAN_MIN_ON));
  if (!lv_dropdown_is_open(ddOff)) lv_dropdown_set_selected(ddOff, constrain(off - FAN_MIN_OFF, 0, 82 - FAN_MIN_OFF));
  if (!strcmp(modo, "auto")) lv_obj_remove_flag(rSoglie, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(rSoglie, LV_OBJ_FLAG_HIDDEN);

  // ---- Alimentazione ----
  JsonObjectConst al = sistema("alim");
  bool alOn = al["on"] | false, alBatt = al["batt"] | false;
  imposta(swAlim, alOn);
  imposta(swAlimBatt, alBatt);
  imposta(swAlimSonno, al["sonno"] | true);
  if (alOn) lv_obj_remove_state(swAlimBatt, LV_STATE_DISABLED); else lv_obj_add_state(swAlimBatt, LV_STATE_DISABLED);
  if (alOn && alBatt) { lv_obj_remove_state(swAlimSonno, LV_STATE_DISABLED); lv_obj_remove_state(ddAlimSoglia, LV_STATE_DISABLED); }
  else { lv_obj_add_state(swAlimSonno, LV_STATE_DISABLED); lv_obj_add_state(ddAlimSoglia, LV_STATE_DISABLED); }
  if (!lv_dropdown_is_open(ddAlimSoglia)) {
    float sg = al["soglia"] | 3.3f;
    int k = 1;
    for (int i = 0; i < 4; i++) if (fabsf(SOGLIE_SONNO[i] - sg) < 0.05f) k = i;
    lv_dropdown_set_selected(ddAlimSoglia, k);
  }
  if (al["on"].isNull()) t = "Non disponibile: aggiorna il firmware dell'ESP rete";
  else if (!alOn) t = "Controllo spento";
  else {
    if (al["corrente"].isNull()) t = "Alimentazione: lettura in corso";
    else if (al["corrente"] | false) t = "Alimentazione presente";
    else t = "Alimentazione SCOLLEGATA: il sistema va a batteria";
    if (al["da"].is<uint32_t>()) t += " da " + perQuanto(al["da"] | 0);
    if (al["vIn"].is<float>()) {
      float v = al["vIn"].as<float>();
      t += "\nIngresso dell'UPS " + volt(v);
      if (v < 0.5f) t += " (nessuna tensione: se la corrente c'\xC3\xA8, controlla il partitore)";
    }
    if (alBatt && al["vBat"].is<float>()) {
      t += "\nBatteria dell'UPS " + volt(al["vBat"].as<float>());
      t += al["pct"].is<int>() ? String(" \xC2\xB7 ~") + (int)(al["pct"] | 0) + " %" : String(" (non collegata?)");
    }
    unsigned bo = al["blackout"] | 0;
    if (bo) t += String("\nInterruzioni da quando l'ESP rete \xC3\xA8 accesa: ") + bo;
  }
  lv_label_set_text(sAlim, t.c_str());
  lv_obj_set_style_text_color(sAlim, lv_color_hex(alOn && al["corrente"].is<bool>() && !(al["corrente"] | true) ? C_ERRORE : C_TESTO), 0);

  // ---- Aggiornamenti ----
  JsonObjectConst ag = sistema("aggiorna");
  if (ag["versione"].is<const char*>()) {
    bool nuova = ag["nuova"] | false, attivo = ag["attivo"] | false;
    // ESP rete già aggiornata ma qualche dispositivo rimasto alla versione di prima: "Aggiorna tutto" aggiorna loro
    String rimasti;
    for (JsonVariantConst r : ag["rimasti"].as<JsonArrayConst>()) rimasti += (rimasti.length() ? ", " : "") + String(r | "");
    if (aggAtteso >= 0 && (int)(ag["controlli"] | 0) != aggAtteso) {   // risposta a "Controlla adesso"
      aggAtteso = -1;
      if (ag["errore"].is<const char*>()) mostraAvviso((String("Controllo non riuscito: ") + (ag["errore"] | "")).c_str(), true);
      else if (nuova) mostraAvviso((String("\xC3\x88 disponibile la versione ") + (ag["ultima"] | "") + ": premi \"Aggiorna tutto\"").c_str(), false);
      else if (rimasti.length()) mostraAvviso((String("Non ancora alla versione ") + (ag["ultima"] | "") + ": " + rimasti + ". Premi \"Aggiorna tutto\"").c_str(), false);
      else mostraAvviso((String("Sei gi\xC3\xA0 aggiornato (versione ") + (ag["versione"] | "") + ")").c_str(), false);
    }
    t = String("Installata ") + (ag["versione"] | "");
    if (ag["ultima"].is<const char*>()) t += String(" \xC2\xB7 ultima su GitHub ") + (ag["ultima"] | "") + (nuova ? " (nuova)" : " (sei aggiornato)");
    if (rimasti.length()) t += String("\nRimasti indietro: ") + rimasti;
    if (ag["errore"].is<const char*>()) t += String("\nErrore: ") + (ag["errore"] | "");
    int k = 0, corr = ag["corrente"] | -1;
    for (JsonObjectConst p : ag["passi"].as<JsonArrayConst>()) {
      t += String("\n") + aggIcona(p["stato"] | "") + " " + (p["nome"] | "");
      if (p["msg"].is<const char*>()) t += String(": ") + (p["msg"] | "");
      if (attivo && k == corr) t += " \xE2\x97\x80";
      k++;
    }
    lv_label_set_text(sAgg, t.c_str());
    if ((nuova || rimasti.length()) && !attivo) lv_obj_remove_flag(bAggTutto, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(bAggTutto, LV_OBJ_FLAG_HIDDEN);
    if (attivo) lv_obj_remove_flag(bAggFerma, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(bAggFerma, LV_OBJ_FLAG_HIDDEN);
    if (attivo) lv_obj_add_state(bAggControlla, LV_STATE_DISABLED); else lv_obj_remove_state(bAggControlla, LV_STATE_DISABLED);
  } else {
    lv_label_set_text(sAgg, "Non disponibile: aggiorna il firmware dell'ESP rete");
    lv_obj_add_flag(bAggTutto, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(bAggFerma, LV_OBJ_FLAG_HIDDEN);
  }

  // ---- ESP rete ----
  JsonObjectConst w = sistema("wifi");
  t = "";
  if (w["connected"] | false) {
    snprintf(b, sizeof(b), "WiFi %s (%d dBm) \xC2\xB7 %s\n", w["ssid"] | "", (int)(w["rssi"] | 0), w["ip"] | "");
    t += b;
  } else if (w["ssid"].is<const char*>()) t += String("WiFi non collegata (") + (w["ssid"] | "") + ")\n";
  if (w["uptime"].is<uint32_t>()) t += "Accesa da " + durata(w["uptime"] | 0) + "\n";
  if (w["reset"].is<const char*>()) t += String("Ultimo avvio: ") + (w["reset"] | "") + "\n";
  if (w["heap"].is<uint32_t>()) { snprintf(b, sizeof(b), "Memoria libera %u KB\n", (unsigned)((w["heap"] | 0) / 1024)); t += b; }
  if (w["mac"].is<const char*>()) t += String("MAC ") + (w["mac"] | "") + "\n";
  if (w["radioMac"].is<const char*>()) t += String("ESP radio ") + (w["radioMac"] | "") + "\n";
  if (w["apSsid"].is<const char*>())
    t += String("Rete di configurazione ") + (w["apSsid"] | "") + ", password " + (w["apPass"] | "") + ((w["ap"] | false) ? " (accesa)" : "");
  lv_label_set_text(sRete, t.length() ? t.c_str() : "In attesa dell'ESP rete...");

  // ---- microSD ----
  JsonObjectConst sd = sistema("sd");
  if (sd["ok"] | false) {
    uint32_t mb = sd["mb"] | 0, lib = sd["liberiMb"] | 0;
    unsigned usata = mb ? (unsigned)((mb - std::min(mb, lib)) * 100 / mb) : 0;
    snprintf(b, sizeof(b), "Scheda %s da %.1f GB \xC2\xB7 usata %u %%", sd["tipo"] | "", (sd["schedaMb"] | mb) / 1000.0f, usata);
    t = b;
    if (sd["dalMese"].is<const char*>()) t += String("\nStorico dal ") + (sd["dalMese"] | "");
    if (sd["copiaScript"].is<const char*>()) t += String("\nUltima copia delle automazioni: ") + (sd["copiaScript"] | "");
    if ((sd["persi"] | 0) > 0) t += String("\nRighe perse: ") + (unsigned)(sd["persi"] | 0);
  } else if (sd["errore"].is<const char*>()) t = String("Non disponibile: ") + (sd["errore"] | "");
  else t = "Nessuna microSD";
  lv_label_set_text(sSd, t.c_str());
}

void sistemaApri() {
  reteInfo();
  aggiorna();
  vSis = verSistema;
}

void sistemaPoll(bool aperte) {
  if (!aperte) return;
  static uint32_t info = 0, sec = 0;
  if (millis() - info >= 5000) { info = millis(); reteInfo(); }
  bool conto = alexaLinkFine && millis() - sec >= 1000;   // conto alla rovescia di "Collega un Echo"
  if (alexaLinkFine && (int32_t)(millis() - alexaLinkFine) > 0) { alexaLinkFine = 0; conto = true; }
  if (vSis != verSistema || conto) {
    vSis = verSistema;
    sec = millis();
    aggiorna();
  }
}
