// ESP rete — console seriale (115200): stessi comandi della pagina web, più la diagnostica.
#include "console.h"
#include "core.h"
#include "web.h"
#include "espnow_link.h"  // macStr()
#include "ota.h"
#include "casa.h"
#include "meteo.h"
#include "calendario.h"
#include "mqtt.h"
#include "storico.h"
#include "memoria.h"

// Elenco dei comandi della console seriale ("help" o "?").
static void cmdHelp() {
  Serial.println(
      "Comandi:\n"
      "  lista                         nodi registrati\n"
      "  abbina                        apre la finestra di abbinamento (60 s)\n"
      "  accetta <n> [nome] [stanza]   abbina il dispositivo trovato n (nomi senza spazi)\n"
      "  nome <id> <nome>              rinomina un nodo\n"
      "  stanza <id> <stanza>          cambia stanza\n"
      "  on|off|toggle <id> [ch]       comanda un rele' (ch predefinito 0)\n"
      "  stato <id>                    chiede lo stato al nodo\n"
      "  blackout <id> off|on|ultimo   stato dei rele' dopo un blackout\n"
      "  rimuovi <id>                  disabbina il nodo e lo cancella\n"
      "  citofono <id>               prova: come se suonassero al citofono (telecamera)\n"
      "  stress <id> <n>               n toggle consecutivi con statistiche\n"
      "  stop                          interrompe la prova\n"
      "  stat                          contatori di errore (ESP rete e radio)\n"
      "  sync                          rimanda il registro alla radio\n"
      "  wifi                          stato del WiFi e indirizzo della pagina\n"
      "  wifi cancella                 dimentica la rete WiFi e riapre la configurazione\n"
      "  pin <nuovo>                   cambia il PIN della pagina web (4-8 cifre)\n"
      "  ota [annulla]                 stato dell'aggiornamento del firmware / lo interrompe\n"
      "  casa                          ora, posizione, alba e tramonto, stato delle automazioni\n"
      "  storico                       stato della microSD dello storico\n"
      "  memoria                       RAM interna, PSRAM e stack dei task\n"
      "  mqtt                          stato del collegamento MQTT\n"
      "  meteo [aggiorna]              previsioni del tempo (Open-Meteo)\n"
      "  calendario [aggiorna]         calendari per gli HMI\n"
      "  log                           log dettagliato on/off");
}

static void printRelay(int i) {
  const RelayState& r = rt[i].relay;
  Serial.print("    stato:");
  for (int c = 0; c < r.channels; c++) Serial.printf(" ch%d=%s", c, (r.mask >> c) & 1 ? "ON" : "off");
  static const char* po[] = {"off", "on", "ultimo"};
  Serial.printf("  (dopo blackout: %s)\n", r.powerOn <= 2 ? po[r.powerOn] : "?");
}

static void cmdList() {
  int n = 0;
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!nodes[i].id) continue;
    n++;
    Serial.printf("  id %-3u %-16s %-12s %s  %-9s %s", nodes[i].id, nodes[i].name,
                  nodes[i].room[0] ? nodes[i].room : "-", macStr(nodes[i].mac),
                  nodeTypeName(nodes[i].type), nodeStatus(i));
    if (rt[i].lastSeen) Serial.printf("  RSSI %d  %u s fa", rt[i].rssi, (millis() - rt[i].lastSeen) / 1000);
    Serial.println();
    if (rt[i].hasRelay) printRelay(i);
    if (rt[i].hasTH) Serial.printf("    %.2f °C  %.1f %%\n", rt[i].temp_c100 / 100.0, rt[i].hum_c100 / 100.0);
    if (rt[i].hasBin)
      Serial.printf("    %s da %u s\n",
                    nodes[i].type == NODE_PIR ? (rt[i].active ? "movimento" : "nessun movimento")
                                              : (rt[i].active ? "aperto" : "chiuso"),
                    (millis() - rt[i].changedAt) / 1000);
    if (rt[i].batt_mV) Serial.printf("    batteria %.2f V%s\n", rt[i].batt_mV / 1000.0, rt[i].batt_mV < LOW_BATT_MV ? " SCARICA" : "");
  }
  if (!n) Serial.println("  nessun nodo registrato: usa 'abbina'");
}

static int nodeArg(const char* s) {
  int i = s ? findById(atoi(s)) : -1;
  if (i < 0) Serial.println("id sconosciuto (vedi 'lista')");
  return i;
}

// Esegue una riga della console: comando e fino a tre argomenti separati da spazi.
static void handleLine(char* line) {
  char* cmd = strtok(line, " \t");
  if (!cmd) return;
  char* a1 = strtok(nullptr, " \t");
  char* a2 = strtok(nullptr, " \t");
  char* a3 = strtok(nullptr, " \t");

  if (!strcmp(cmd, "help") || !strcmp(cmd, "?")) cmdHelp();
  else if (!strcmp(cmd, "lista")) cmdList();
  else if (!strcmp(cmd, "abbina")) pairOpen();
  else if (!strcmp(cmd, "accetta")) pairAccept(a1 ? atoi(a1) : -1, a2, a3);
  else if (!strcmp(cmd, "nome") || !strcmp(cmd, "stanza")) {
    int i = nodeArg(a1);
    if (i < 0) return;
    if (!a2) { Serial.printf("uso: %s <id> <testo senza spazi>\n", cmd); return; }
    if (cmd[0] == 'n') nodeEdit(i, a2, nullptr);
    else nodeEdit(i, nullptr, a2);
    Serial.println("salvato");
  }
  else if (!strcmp(cmd, "on") || !strcmp(cmd, "off") || !strcmp(cmd, "toggle")) {
    int i = nodeArg(a1);
    if (i < 0) return;
    uint8_t ch = a2 ? atoi(a2) : 0;
    if (!strcmp(cmd, "toggle")) nodeToggle(i, ch);
    else nodeSet(i, ch, !strcmp(cmd, "on"));
  }
  else if (!strcmp(cmd, "stato")) {
    int i = nodeArg(a1);
    if (i >= 0) nodeGet(i);
  }
  else if (!strcmp(cmd, "blackout")) {
    int i = nodeArg(a1);
    if (i < 0) return;
    int v = !a2 ? -1 : !strcmp(a2, "off") ? POWER_ON_OFF : !strcmp(a2, "on") ? POWER_ON_ON
                     : !strcmp(a2, "ultimo") ? POWER_ON_LAST : -1;
    if (v < 0) Serial.println("uso: blackout <id> off|on|ultimo");
    else nodePowerOn(i, v);
  }
  else if (!strcmp(cmd, "citofono")) {
    int i = nodeArg(a1);
    if (i >= 0 && !wifiDevRing(i)) Serial.println("non e' una telecamera (o ha appena suonato)");
  }
  else if (!strcmp(cmd, "rimuovi")) {
    int i = nodeArg(a1);
    if (i >= 0) nodeRemove(i);
  }
  else if (!strcmp(cmd, "stress")) {
    int i = nodeArg(a1);
    if (i < 0) return;
    if (!stressStart(i, a2 ? strtoul(a2, nullptr, 10) : 1000)) Serial.println("prova gia' in corso ('stop')");
  }
  else if (!strcmp(cmd, "stop")) stressStop();
  else if (!strcmp(cmd, "stat")) radioPrintStats();
  else if (!strcmp(cmd, "sync")) { radioSync(); Serial.println("registro inviato alla radio"); }
  else if (!strcmp(cmd, "wifi")) {
    if (a1 && !strcmp(a1, "cancella")) webForgetWifi();
    else webPrintStatus();
  }
  else if (!strcmp(cmd, "pin")) {
    if (!a1 || !webSetPin(a1)) Serial.println("uso: pin <da 4 a 8 cifre>");
    else Serial.println("PIN cambiato");
  }
  else if (!strcmp(cmd, "storico")) storicoPrint();
  else if (!strcmp(cmd, "memoria")) memoriaStampa();
  else if (!strcmp(cmd, "calendario")) {
    if (a1 && !strcmp(a1, "aggiorna")) { calAggiorna(); Serial.println("Calendario: rileggo le fonti"); }
    else calPrint();
  }
  else if (!strcmp(cmd, "meteo")) {
    if (a1 && !strcmp(a1, "aggiorna")) { meteoAggiorna(); Serial.println("Meteo: scarico le previsioni"); }
    else meteoPrint();
  }
  else if (!strcmp(cmd, "mqtt")) mqttPrintStatus();
  else if (!strcmp(cmd, "casa")) {
    casaPrint();
    Serial.printf("Automazioni: %s\n", !autoEnabled() ? "DISATTIVATE (crash ripetuti)" : autoInPausa() ? "in pausa" : "attive");
  }
  else if (!strcmp(cmd, "ota")) {
    if (a1 && !strcmp(a1, "annulla")) otaAbort("annullato dalla console");
    else otaPrintStatus();
  }
  else if (!strcmp(cmd, "log")) { coreVerbose = !coreVerbose; Serial.printf("log dettagliato %s\n", coreVerbose ? "ON" : "off"); }
  else Serial.println("comando sconosciuto ('help')");
  (void)a3;
}

void consolePoll() {
  static char line[96];
  static size_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (n) { line[n] = 0; Serial.printf("> %s\n", line); handleLine(line); n = 0; }
    } else if (n < sizeof(line) - 1) {
      line[n++] = c;
    }
  }
}
