#include "diagnosi.h"
#include "diag_comune.h"
#include "core.h"
#include "web.h"
#include "versione.h"
#include <time.h>
#include <WiFi.h>
#include <esp_system.h>

// in PSRAM: un rapporto per posto del registro, allocato solo quando arriva
struct Diag {
  char*    testo;      // ultimo rapporto del dispositivo (nullptr = mai)
  time_t   quando;     // ora dell'arrivo (0 = ora non nota)
  uint32_t arrivato;   // millis dell'arrivo
  uint16_t tag;        // CMD_DIAG in corso (0 = nessuno)
  uint8_t  stato;      // DS_*
  uint32_t chiedi;     // millis a cui chiederlo da solo (0 = no)
};
enum : uint8_t { DS_NIENTE = 0, DS_ATTESA, DS_OK, DS_VECCHIO, DS_NO };
static Diag* dg = nullptr;
static uint16_t tagDiag = 0xC000;

static bool pronto() {
  if (!dg) dg = (Diag*)heap_caps_calloc(MAX_PEERS, sizeof(Diag), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return dg != nullptr;
}

bool diagTag(uint16_t tag) { return tag >= 0xC000 && tag < 0xC000 + 0x1000; }

void diagChiedi(int i, bool cercaSensori) {
  if (!pronto() || !nodes[i].id || nodeEsterno(i)) return;
  tagDiag = 0xC000 + ((tagDiag - 0xC000 + 1) & 0x0FFF);
  dg[i].tag = tagDiag;
  dg[i].stato = DS_ATTESA;
  dg[i].chiedi = 0;
  nodeSendCmd(i, CMD_DIAG, 0, cercaSensori ? 1 : 0, tagDiag);
}

void diagEsito(int i, bool risposto, uint8_t ack) {
  if (!pronto()) return;
  dg[i].tag = 0;
  if (risposto && ack == ACK_OK) return;   // il rapporto arriva subito dopo
  dg[i].stato = risposto ? DS_VECCHIO : DS_NO;
  uiDiag(i);
}

void diagRicevuto(int i, const char* testo, size_t n) {
  if (!pronto()) return;
  n = min(n, (size_t)1000);
  char* t = (char*)heap_caps_realloc(dg[i].testo, n + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!t) return;
  memcpy(t, testo, n);
  t[n] = 0;
  dg[i].testo = t;
  time_t ora = time(nullptr);
  dg[i].quando = ora > 1700000000 ? ora : 0;
  dg[i].arrivato = millis();
  dg[i].stato = DS_OK;
  dg[i].tag = 0;
  Serial.printf("[nodo %u %s] diagnosi:\n%s\n", nodes[i].id, nodes[i].name, t);
  uiDiag(i);
}

void diagTornato(int i) {
  if (pronto()) dg[i].chiedi = millis() + 5000 + (i % 8) * 700;   // poco dopo, non tutti insieme
}

void diagPoll() {
  static uint32_t ultimo = 0;
  if (!dg || millis() - ultimo < 500) return;
  ultimo = millis();
  for (int i = 0; i < MAX_PEERS; i++)
    if (dg[i].chiedi && (int32_t)(millis() - dg[i].chiedi) >= 0) {
      dg[i].chiedi = 0;
      if (nodes[i].id && rt[i].online) diagChiedi(i);
      return;   // uno alla volta
    }
}

static String durata(uint32_t s) {
  char b[32];
  if (s < 90) snprintf(b, sizeof(b), "%u s", s);
  else if (s < 5400) snprintf(b, sizeof(b), "%u min", (s + 30) / 60);
  else if (s < 172800) snprintf(b, sizeof(b), "%u h %u min", s / 3600, (s % 3600) / 60);
  else snprintf(b, sizeof(b), "%u giorni", s / 86400);
  return b;
}

static void riga(JsonArray a, const char* nome, const String& v) { a.add(String(nome) + ": " + v); }

void diagJson(int i, JsonObject o) {
  const Node& n = nodes[i];
  const NodeRt& r = rt[i];
  o["id"] = n.id;
  JsonArray a = o["rete"].to<JsonArray>();
  riga(a, "Tipo", String(nodeTypeName(n.type)) + (nodeFromHa(i) ? " (Home Assistant)" : nodeFromTuya(i) ? " (Tuya)" : nodeFromShelly(i) ? " (Shelly)" :
                  nodeOnWifi(i) ? " (WiFi)" : " (ESP-NOW)") + (nodeOnBattery(i) ? ", a batteria" : ""));
  String st = r.online ? "online" : "OFFLINE";
  if (r.lastSeen) st += ", ultimo messaggio " + durata((millis() - r.lastSeen) / 1000) + " fa";
  else st += ", mai visto da quando l'ESP rete è accesa (" + durata(millis() / 1000) + ")";
  riga(a, "Stato", st);
  if (r.riavvioAt && (!r.online || nodeRiavvioPerche(i)))
    riga(a, r.riavvioNonTornato ? "NON TORNATO dopo il riavvio annunciato" : "Riavvio annunciato",
         String("per ") + r.riavvioPerche + ", " + durata((millis() - r.riavvioAt) / 1000) + " fa");
  else if (!r.online && r.lastSeen && nodeOnWifi(i) && !nodeEsterno(i) && millis() - r.lastSeen < offlineDopoMs(i))
    riga(a, "Offline perché", "si è chiuso il collegamento WiFi con l'ESP rete");
  else if (!r.online && r.lastSeen) riga(a, "Considerato offline dopo", durata(offlineDopoMs(i) / 1000) + " senza messaggi");
  if (r.rssi) riga(a, "Segnale all'ultimo messaggio", String(r.rssi) + " dBm");
  if (!nodeOnWifi(i)) {
    int k = r.via ? findById(r.via) : -1;
    riga(a, "Strada radio", r.via ? String("tramite ") + (k >= 0 ? nodes[k].name : "?") : String("diretta"));
    int p = nodeLinkPct(i);
    if (p >= 0) riga(a, "Messaggi arrivati", String(p) + " % degli ultimi " + String(r.linkTot));
  } else if (r.ip) {
    IPAddress ip(r.ip);
    riga(a, "Indirizzo", ip.toString());
  }
  if (r.fw) riga(a, "Firmware", String(r.fw));
  if (r.batt_mV) riga(a, "Batteria", String(r.batt_mV / 1000.0f, 2) + " V" + (r.lowBattWarned ? " (scarica)" : ""));
  if (n.type == NODE_SENSORS && !nodeEsterno(i)) {
    String viste, ora, manca;
    for (uint8_t k = 1; k < M_COUNT; k++) {
      if (n.measKinds & (1 << k)) viste += String(viste.length() ? ", " : "") + measKey(k);
      if (r.measMask & (1 << k)) ora += String(ora.length() ? ", " : "") + measKey(k) + " (" + chipName(r.measChip[k]) + ")";
      if ((n.measKinds & ~r.measMask) & (1 << k)) manca += String(manca.length() ? ", " : "") + measKey(k);
    }
    riga(a, "Misure viste", viste.length() ? viste : "nessuna");
    riga(a, "Ultimo invio", ora.length() ? ora : "nessuna misura");
    if (manca.length() && r.lastSeen) riga(a, "MANCANO", manca);
  }
  riga(a, "ESP rete accesa da", durata(millis() / 1000) + ", versione " ENH_VERSIONE);
  static char err[320];   // ultimo errore del programma dell'ESP rete, se salvato (diag_comune.h)
  if (diagUltimoErrore(err, sizeof(err), true)) {
    String e = err;
    e.trim();
    e.replace("Ultimo errore salvato: ", "");
    e.replace("\n", " \xC2\xB7 ");
    riga(a, "ESP rete, ultimo errore salvato", e);
  }
  riga(a, "WiFi dell'ESP rete", WiFi.isConnected() ? "\"" + WiFi.SSID() + "\", " + String(WiFi.RSSI()) + " dBm, canale " + String(WiFi.channel()) : String("NON COLLEGATA"));
  if (!dg) { o["stato"] = "niente"; return; }
  const Diag& d = dg[i];
  static const char* nomi[] = {"niente", "attesa", "ok", "vecchio", "no"};
  o["stato"] = nomi[d.stato];
  if (d.testo) {
    o["disp"] = d.testo;
    o["fa"] = (millis() - d.arrivato) / 1000;
    if (d.quando) o["quando"] = (long long)d.quando;
  }
}
