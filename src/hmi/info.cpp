// HMI — informazione a scelta della schermata di riposo, sopra il logo (chiesta dall'utente il 2026-12-19).
// La scelta è salvata come "<id>/<cosa>" (imp.info): cosa = "temp" (con l'umidità), una misura ("press", "lux"...),
// "stato" (relè, contatto, PIR, termostato, motore; "stato1" = canale 2...), "stampa" (stampante 3D: si vede solo
// durante una stampa) o "0/ups" (batteria dell'UPS della centralina). "" = niente.
#include "ui_int.h"
#include "rete.h"
#include "font_data.h"
#include <ArduinoJson.h>

static bool sensori(const Nodo& n) { return n.tipo == NODE_SENSORS || n.tipo == NODE_TEMP_HUM; }

// Le voci del menu: una per ogni cosa che i dispositivi sanno dire adesso
std::vector<InfoScelta> infoScelte() {
  std::vector<InfoScelta> v;
  auto agg = [&](const Nodo& n, const std::string& k, const std::string& nome) {
    v.push_back({std::to_string(n.id) + "/" + k, n.nome + ": " + nome});
  };
  for (auto& n : nodi()) if (n.tipo == NODE_PRINTER) agg(n, "stampa", "Stampa in corso");
  for (auto& n : nodi()) {
    if (sensori(n)) {
      bool t = n.sa("temp");
      if (t) agg(n, "temp", n.sa("hum") || !std::isnan(n.umid) ? "Temperatura e umidit\xC3\xA0" : "Temperatura");
      for (auto& m : misureNote()) {
        std::string k = m.chiave;
        if (k == "temp" || (k == "hum" && t) || !n.sa(k)) continue;
        agg(n, k, m.nome);
      }
    } else if (n.tipo == NODE_RELAY && n.canali > 1) {
      for (int c = 0; c < n.canali; c++) agg(n, "stato" + std::to_string(c), "Canale " + std::to_string(c + 1));
    } else if (n.tipo == NODE_RELAY || n.tipo == NODE_CONTACT || n.tipo == NODE_PIR || n.tipo == NODE_THERMO || n.tipo == NODE_MOTOR) {
      agg(n, "stato", "Stato");
    }
  }
  JsonObjectConst a = sistema("alim");
  if ((a["on"] | false) && (a["batt"] | false)) v.push_back({"0/ups", "Batteria dell'UPS"});
  return v;
}

// Tempo che manca alla stampa: "mancano 2 h 13 min", "manca 1 min"
static String mancaStampa(int s) {
  return String(s < 120 && s >= 60 ? "manca " : "mancano ") + durataTesto(s).c_str();
}

// Cosa mostrare adesso: riga grande e riga piccola sotto. false = niente (nessuna scelta, stampante ferma, nodo tolto)
bool infoTesto(const String& scelta, String& grande, String& piccola) {
  int s = scelta.indexOf('/');
  if (s <= 0) return false;
  uint16_t id = scelta.substring(0, s).toInt();
  std::string k = scelta.substring(s + 1).c_str();
  char b[48];
  if (k == "ups") {
    JsonObjectConst a = sistema("alim");
    if (!(a["batt"] | false) || !a["pct"].is<int>()) return false;
    snprintf(b, sizeof(b), MDI_BATTERY " %d %%", a["pct"].as<int>());
    grande = b;
    piccola = "Batteria dell'UPS";
    return true;
  }
  const Nodo* n = nodo(id);
  if (!n) return false;
  if (k == "stampa") {
    if (!n->online || !n->stInCorso()) return false;
    snprintf(b, sizeof(b), MDI_PRINTER_3D " %.0f %%", n->stPct);
    grande = b;
    if (n->stFase == "stampa" && n->stAttesa.empty() && n->stManca >= 0) piccola = mancaStampa(n->stManca);
    else piccola = testoStampa(*n).c_str();   // "In pausa", "Riscalda l'ugello"...
    return true;
  }
  piccola = n->nome.c_str();
  if (!n->online) { grande = "Offline"; return true; }
  if (k.compare(0, 5, "stato") == 0) {
    int c = k.size() > 5 ? atoi(k.c_str() + 5) : 0;
    if (k.size() > 5) piccola += String(" ") + (c + 1);
    bool on = (n->mask >> c) & 1;
    switch (n->tipo) {
      case NODE_RELAY:   grande = on ? MDI_LIGHTBULB_ON " Acceso" : MDI_LIGHTBULB_OUTLINE " Spento"; break;
      case NODE_CONTACT: grande = n->attivo ? MDI_DOOR_OPEN " Aperto" : MDI_DOOR_CLOSED " Chiuso"; break;
      case NODE_PIR:     grande = n->attivo ? MDI_MOTION_SENSOR " Movimento" : MDI_MOTION_SENSOR " Calmo"; break;
      case NODE_THERMO:
        grande = String(n->termoAcceso ? MDI_RADIATOR " " : MDI_RADIATOR_OFF " ") + gradi(n->termoTemp);
        if (n->termoModo != "off") grande += String(" " MDI_ARROW_RIGHT_THIN " ") + gradi(n->termoSoglia);
        break;
      case NODE_MOTOR:
        if (n->pos < 0) snprintf(b, sizeof(b), MDI_WINDOW_SHUTTER " --");
        else snprintf(b, sizeof(b), "%s %d %%", n->pos ? MDI_WINDOW_SHUTTER_OPEN : MDI_WINDOW_SHUTTER, n->pos);
        grande = b;
        break;
      default: return false;
    }
    return true;
  }
  if (k == "temp") {
    grande = String(MDI_THERMOMETER " ") + gradi(tempDi(id));
    float u = umidDi(id);
    if (!isnan(u)) grande += String("  " MDI_WATER_PERCENT) + (int)lroundf(u) + "%";
    return true;
  }
  const char* ic = "";
  for (auto& m : misureNote()) if (k == m.chiave) ic = m.ic;
  grande = String(ic) + " --";
  if (k == "hum" && !isnan(n->umid)) grande = String(ic) + " " + valoreMisura(k, n->umid);
  for (auto& m : n->misure) if (m.chiave == k) grande = String(ic) + " " + valoreMisura(k, m.v);
  return true;
}
