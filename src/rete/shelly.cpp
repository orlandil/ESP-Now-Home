// ESP rete — dispositivi Shelly in locale (vedi shelly.h)
#include "shelly.h"
#include "core.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <lwip/sockets.h>

#define SH_MAX        8         // dispositivi Shelly
#define SH_CANALI     4         // relè per dispositivo
#define SH_LEGGI_MS   5000      // ogni quanto si legge ciascuno
#define SH_ATTESA_MS  3000      // risposta HTTP
#define SH_FALLITE    3         // letture non riuscite di fila prima di "offline"
#define SH_TROVATI    16
#define SH_CODA       8

struct __attribute__((packed)) ShSalvato {
  char mac[13];             // dello Shelly, maiuscolo senza ":" (lo ritrova se cambia indirizzo)
  uint32_t ip;
  uint8_t gen;              // 1, 2, 3, 4
  uint8_t canali;           // relè, 0 = nessuno (solo misure)
  uint16_t misure;          // bit (1 << MeasKind) delle misure che ha
  uint16_t nodeR, nodeS;    // relè e misure nel registro (0 = nessuno)
  char modello[20];
  uint16_t porta;           // 0 = 80
};
static ShSalvato disp[SH_MAX];
static int nDisp = 0;

// letto dal task, passato al loop sotto mtx
struct ShLetto {
  bool nuovo, ok;
  uint8_t mask;             // relè accesi
  uint16_t validi;          // bit (1 << MeasKind)
  int32_t v[M_COUNT];
  char errore[40];
};
struct ShStato { bool online; uint8_t fallite; uint8_t mask; bool conMask; char errore[40]; };
static ShLetto letto[SH_MAX];
static ShStato st[SH_MAX];

enum { SH_COMANDO, SH_PROVA };
struct Uscita {
  uint8_t tipo;
  char mac[13];
  uint32_t ip;
  uint16_t porta;
  uint8_t canale, azione;   // azione: 0 spegni, 1 accendi, 2 inverti
  uint16_t node, tag;
  uint32_t client;
  char nome[NAME_LEN], stanza[ROOM_LEN];
};
// risultato di un comando o di una prova (task -> loop)
struct Entrata {
  uint8_t tipo;
  bool ok;
  uint16_t node, tag;
  uint32_t client;
  ShSalvato s;              // SH_PROVA: il dispositivo trovato
  char nome[NAME_LEN], stanza[ROOM_LEN], errore[60];
};
struct Trovato { uint32_t ip; char nome[32]; uint8_t gen; };
static Trovato trovati[SH_TROVATI];
static int nTrovati = 0;
static volatile bool cerca = false, cercando = false;

static Preferences prefs;
static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static QueueHandle_t qOut, qIn;
static volatile bool cambiato = false;
static ShSalvato cfg[SH_MAX];   // copia del task
static volatile int nCfg = 0;
static volatile uint32_t gen = 1, genTask = 0;

// ============================================================
// HTTP (task)
// ============================================================
static String ipTesto(uint32_t ip) {
  char b[16];
  inet_ntop(AF_INET, &ip, b, sizeof(b));
  return b;
}

// GET http://ip[:porta]/percorso; codice HTTP (<= 0 = errore di rete), corpo in `corpo`
static int leggi(uint32_t ip, uint16_t porta, const char* percorso, String& corpo) {
  WiFiClient c;
  HTTPClient h;
  h.setTimeout(SH_ATTESA_MS);
  h.setConnectTimeout(SH_ATTESA_MS);
  if (!h.begin(c, "http://" + ipTesto(ip) + (porta && porta != 80 ? ":" + String(porta) : "") + percorso)) return -1;
  int r = h.GET();
  if (r > 0) corpo = h.getString();
  h.end();
  return r;
}

static void errHttp(int r, char* e, size_t n) {
  if (r == 401) strlcpy(e, "protetto da password: toglila nello Shelly", n);
  else if (r <= 0) strlcpy(e, "non raggiungibile", n);
  else snprintf(e, n, "risposta HTTP %d", r);
}

static void aggiungiMisura(ShLetto& l, uint8_t kind, int32_t v) {
  if (l.validi & (1u << kind)) l.v[kind] += v;
  else { l.v[kind] = v; l.validi |= 1u << kind; }
}

// stato: relè e misure. Gen2+: switch:N (output, apower, voltage, current, aenergy.total Wh, temperature.tC) e
// pm1:N / em1:N (solo misure); Gen1: relays[N].ison, meters[N].power/total (Wh·min), emeters[N], temperature
static bool leggiStato(const ShSalvato& s, ShLetto& l, uint8_t* canali = nullptr, char* modello = nullptr) {
  String t;
  int r = leggi(s.ip, s.porta, s.gen >= 2 ? "/rpc/Shelly.GetStatus" : "/status", t);
  l = {};
  if (r != 200) { errHttp(r, l.errore, sizeof(l.errore)); return false; }
  JsonDocument f;   // solo quello che serve: lo stato intero di un Pro arriva a qualche KB
  if (s.gen >= 2) {
    for (const char* p : {"switch", "pm1", "em1"})
      for (int c = 0; c < SH_CANALI; c++) {
        JsonObject o = f[String(p) + ":" + c].to<JsonObject>();
        o["output"] = true; o["apower"] = true; o["act_power"] = true; o["voltage"] = true; o["current"] = true;
        o["aenergy"]["total"] = true; o["temperature"]["tC"] = true;
      }
  } else {
    f["relays"][0]["ison"] = true;
    JsonObject m = f["meters"].add<JsonObject>(); m["power"] = true; m["total"] = true;
    JsonObject e = f["emeters"].add<JsonObject>(); e["power"] = true; e["voltage"] = true; e["current"] = true; e["total"] = true;
    f["temperature"] = true; f["voltage"] = true;
  }
  JsonDocument d;
  if (deserializeJson(d, t, DeserializationOption::Filter(f))) { strlcpy(l.errore, "risposta non valida", sizeof(l.errore)); return false; }
  uint8_t n = 0;
  auto misure = [&](JsonObjectConst o) {
    for (const char* k : {"apower", "act_power", "power"})   // Gen2 relè, Gen2 misuratori, Gen1
      if (o[k].is<float>()) { aggiungiMisura(l, M_POWER, lroundf((o[k] | 0.0f) * 10)); break; }
    float v = o["voltage"] | NAN;
    if (!isnan(v) && !(l.validi & (1u << M_VOLTAGE))) aggiungiMisura(l, M_VOLTAGE, lroundf(v * 10));   // una sola
    float a = o["current"] | NAN;
    if (!isnan(a)) aggiungiMisura(l, M_CURRENT, lroundf(a * 1000));
    float tc = o["temperature"]["tC"] | NAN;
    if (!isnan(tc) && !(l.validi & (1u << M_TEMP))) aggiungiMisura(l, M_TEMP, lroundf(tc * 100));
  };
  if (s.gen >= 2) {
    for (int c = 0; c < SH_CANALI; c++) {
      JsonObjectConst o = d["switch:" + String(c)];
      if (!o.isNull()) {
        n = c + 1;
        if (o["output"] | false) l.mask |= 1 << c;
        misure(o);
        float e = o["aenergy"]["total"] | NAN;
        if (!isnan(e)) aggiungiMisura(l, M_ENERGY, lroundf(e));
      }
      for (const char* p : {"pm1:", "em1:"}) {
        JsonObjectConst m = d[p + String(c)];
        if (m.isNull()) continue;
        misure(m);
        float e = m["aenergy"]["total"] | NAN;
        if (!isnan(e)) aggiungiMisura(l, M_ENERGY, lroundf(e));
      }
    }
  } else {
    JsonArrayConst rel = d["relays"];
    for (size_t c = 0; c < rel.size() && c < SH_CANALI; c++) { n = c + 1; if (rel[c]["ison"] | false) l.mask |= 1 << c; }
    for (JsonObjectConst m : d["meters"].as<JsonArrayConst>()) {
      misure(m);
      if (m["total"].is<float>()) aggiungiMisura(l, M_ENERGY, lroundf((m["total"] | 0.0f) / 60));   // Wh·min -> Wh
    }
    for (JsonObjectConst m : d["emeters"].as<JsonArrayConst>()) {
      misure(m);
      if (m["total"].is<float>()) aggiungiMisura(l, M_ENERGY, lroundf(m["total"] | 0.0f));
    }
    float tc = d["temperature"] | NAN;
    if (!isnan(tc)) aggiungiMisura(l, M_TEMP, lroundf(tc * 100));
    float v = d["voltage"] | NAN;
    if (!isnan(v) && !(l.validi & (1u << M_VOLTAGE))) aggiungiMisura(l, M_VOLTAGE, lroundf(v * 10));
  }
  if (canali) *canali = n;
  (void)modello;
  l.ok = true;
  return true;
}

// /shelly: generazione, MAC, modello; poi uno stato per sapere relè e misure
static bool prova(uint32_t ip, uint16_t porta, ShSalvato& s, char* err, size_t nErr) {
  String t;
  int r = leggi(ip, porta, "/shelly", t);
  if (r != 200) { errHttp(r, err, nErr); if (r <= 0) strlcpy(err, "Nessuno Shelly a quell'indirizzo", nErr); return false; }
  JsonDocument d;
  if (deserializeJson(d, t) || !d["mac"].is<const char*>()) { strlcpy(err, "A quell'indirizzo non risponde uno Shelly", nErr); return false; }
  s = {};
  s.ip = ip;
  s.porta = porta;
  s.gen = d["gen"] | 1;
  String mac = d["mac"].as<String>();
  mac.replace(":", "");
  mac.toUpperCase();
  strlcpy(s.mac, mac.c_str(), sizeof(s.mac));
  strlcpy(s.modello, d["app"] | d["type"] | d["model"] | "", sizeof(s.modello));
  if ((d["auth_en"] | false) || (d["auth"] | false)) { strlcpy(err, "Lo Shelly è protetto da password: toglila nella sua pagina o nell'app", nErr); return false; }
  ShLetto l;
  uint8_t n = 0;
  if (!leggiStato(s, l, &n)) { strlcpy(err, l.errore, nErr); return false; }
  s.canali = n;
  s.misure = l.validi;
  if (!s.canali && !s.misure) { strlcpy(err, "Lo Shelly non ha né relè né misure che si possano usare", nErr); return false; }
  return true;
}

static void mandaInLoop(Entrata* e) {
  if (xQueueSend(qIn, &e, pdMS_TO_TICKS(100)) != pdTRUE) free(e);
  else cambiato = true;
}

static void cercaInRete() {
  Trovato t[SH_TROVATI];
  int n = 0;
  auto aggiungi = [&](IPAddress ip, const String& nome, uint8_t g) {
    if (!ip || n >= SH_TROVATI) return;
    for (int k = 0; k < n; k++) if (t[k].ip == (uint32_t)ip) return;
    t[n].ip = (uint32_t)ip;
    strlcpy(t[n].nome, nome.c_str(), sizeof(t[n].nome));
    t[n].gen = g;
    n++;
  };
  int q = MDNS.queryService("shelly", "tcp");
  for (int k = 0; k < q; k++) {
    String g = MDNS.txt(k, "gen");
    aggiungi(MDNS.address(k), MDNS.hostname(k), g.length() ? g.toInt() : 2);
  }
  q = MDNS.queryService("http", "tcp");
  for (int k = 0; k < q; k++) {
    String h = MDNS.hostname(k);
    String hl = h;
    hl.toLowerCase();
    if (hl.startsWith("shelly")) aggiungi(MDNS.address(k), h, 0);
  }
  xSemaphoreTake(mtx, portMAX_DELAY);
  memcpy(trovati, t, sizeof(Trovato) * n);
  nTrovati = n;
  xSemaphoreGive(mtx);
}

static void shellyTask(void*) {
  uint32_t ultima[SH_MAX] = {};
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
    if (!WiFi.isConnected()) continue;
    if (genTask != gen) {   // dispositivi cambiati
      xSemaphoreTake(mtx, portMAX_DELAY);
      memcpy(cfg, disp, sizeof(cfg));
      nCfg = nDisp;
      genTask = gen;
      xSemaphoreGive(mtx);
      memset(ultima, 0, sizeof(ultima));
    }
    Uscita* u;
    while (xQueueReceive(qOut, &u, 0) == pdTRUE) {
      Entrata* e = (Entrata*)ps_calloc(1, sizeof(Entrata));
      if (!e) { free(u); continue; }
      e->tipo = u->tipo;
      e->node = u->node;
      e->tag = u->tag;
      e->client = u->client;
      if (u->tipo == SH_PROVA) {
        strlcpy(e->nome, u->nome, sizeof(e->nome));
        strlcpy(e->stanza, u->stanza, sizeof(e->stanza));
        e->ok = prova(u->ip, u->porta, e->s, e->errore, sizeof(e->errore));
      } else {
        int k = -1;
        for (int j = 0; j < nCfg; j++) if (!strcmp(cfg[j].mac, u->mac)) k = j;
        if (k >= 0) {
          char p[64];
          static const char* az[] = {"off", "on", "toggle"};
          if (cfg[k].gen >= 2) {
            if (u->azione == 2) snprintf(p, sizeof(p), "/rpc/Switch.Toggle?id=%u", u->canale);
            else snprintf(p, sizeof(p), "/rpc/Switch.Set?id=%u&on=%s", u->canale, u->azione ? "true" : "false");
          } else snprintf(p, sizeof(p), "/relay/%u?turn=%s", u->canale, az[u->azione]);
          String t;
          int r = leggi(cfg[k].ip, cfg[k].porta, p, t);
          e->ok = r == 200;
          if (!e->ok) errHttp(r, e->errore, sizeof(e->errore));
          ultima[k] = 0;   // stato nuovo subito
        }
      }
      free(u);
      mandaInLoop(e);
    }
    if (cerca) {
      cerca = false;
      cercaInRete();
      cercando = false;
      cambiato = true;
    }
    for (int k = 0; k < nCfg; k++) {
      if (ultima[k] && millis() - ultima[k] < SH_LEGGI_MS) continue;
      ultima[k] = millis() | 1;
      ShLetto l;
      leggiStato(cfg[k], l);
      l.nuovo = true;
      xSemaphoreTake(mtx, portMAX_DELAY);
      if (genTask == gen) letto[k] = l;
      xSemaphoreGive(mtx);
      vTaskDelay(pdMS_TO_TICKS(200));   // uno alla volta, senza fretta
      if (uxQueueMessagesWaiting(qOut)) break;   // un comando ha la precedenza
    }
  }
}

// ============================================================
// loop
// ============================================================
static void salva() {
  if (nDisp) prefs.putBytes("disp", disp, sizeof(ShSalvato) * nDisp);
  else prefs.remove("disp");
}
// il task (8 KB di pila in RAM interna, che è poca) parte solo quando serve: primo Shelly, prova o ricerca
static void shellyTask(void*);
static bool avvia() {
  if (task) return true;
  if (xTaskCreatePinnedToCore(shellyTask, "shelly", 8192, nullptr, 1, &task, 0) == pdPASS) return true;
  task = nullptr;
  return false;
}

static void ricomincia() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  gen++;
  memset(letto, 0, sizeof(letto));
  xSemaphoreGive(mtx);
  if (task) xTaskNotifyGive(task);
}
static int dispIdx(const char* mac) {
  for (int k = 0; k < nDisp; k++) if (!strcmp(disp[k].mac, mac)) return k;
  return -1;
}
static int dispDiNodo(uint16_t node) {
  for (int k = 0; k < nDisp; k++) if (node && (disp[k].nodeR == node || disp[k].nodeS == node)) return k;
  return -1;
}

static void aggiornaNodi(int k, const ShLetto* l, bool forza = false) {
  int i = findById(disp[k].nodeR);
  if (i >= 0) {
    if (!st[k].online) wifiDevGone(i, false);
    else if (st[k].conMask) {
      RelayState s = {disp[k].canali, st[k].mask, POWER_ON_LAST};
      if (forza || !rt[i].online || !rt[i].hasRelay || rt[i].relay.mask != s.mask) wifiDevState(i, s);
      else wifiDevTouch(i);
    }
  }
  i = findById(disp[k].nodeS);
  if (i >= 0) {
    if (!st[k].online) { wifiDevGone(i, false); return; }
    if (!l) { wifiDevTouch(i); return; }
    SensorsState s = {};
    for (uint8_t m = 1; m < M_COUNT && s.count < MAX_MEASURES; m++)
      if (l->validi & (1u << m)) s.m[s.count++] = {m, CHIP_SHELLY, l->v[m]};
    if (s.count) wifiDevSensors(i, s);
    else wifiDevTouch(i);
  }
}

static void aggiungiFatto(const Entrata& e) {
  if (dispIdx(e.s.mac) >= 0) { uiShellyEsito(e.client, true, "Shelly già aggiunto"); return; }
  if (nDisp >= SH_MAX) { uiShellyEsito(e.client, true, "Troppi dispositivi Shelly"); return; }
  ShSalvato s = e.s;
  const char* name = e.nome[0] ? e.nome : s.modello[0] ? s.modello : "Shelly";
  int r = -1, m = -1;
  if (s.canali) {
    r = nodeAddVirtual(NODE_RELAY, s.canali, CAP_WIFI | CAP_SHELLY, OPT_NO_ALEXA | OPT_NO_MQTT, name, e.stanza);
    if (r < 0) { uiShellyEsito(e.client, true, "Registro pieno"); return; }
    s.nodeR = nodes[r].id;
  }
  if (s.misure) {
    String nm = String(name).substring(0, NAME_LEN - 1);
    if (s.canali) { nm = nm.substring(0, NAME_LEN - 1 - 7); nm.trim(); nm += " misure"; }
    m = nodeAddVirtual(NODE_SENSORS, 0, CAP_WIFI | CAP_SHELLY, OPT_NO_ALEXA | OPT_NO_MQTT, nm.c_str(), e.stanza);
    if (m < 0) {
      if (r >= 0) nodeRemove(r);
      uiShellyEsito(e.client, true, "Registro pieno");
      return;
    }
    s.nodeS = nodes[m].id;
  }
  disp[nDisp] = s;
  memset(&st[nDisp], 0, sizeof(ShStato));
  nDisp++;
  salva();
  ricomincia();
  Serial.printf("Shelly: %s (%s, Gen%u, %u relè)\n", name, s.modello, s.gen, s.canali);
  uiShellyEsito(e.client, false, "Aggiunto");
  cambiato = true;
}

void shellyPoll() {
  Entrata* e;
  while (xQueueReceive(qIn, &e, 0) == pdTRUE) {
    if (e->tipo == SH_PROVA) {
      if (e->ok) aggiungiFatto(*e);
      else uiShellyEsito(e->client, true, e->errore);
    } else {
      int i = findById(e->node);
      if (i >= 0) {
        if (e->ok) wifiDevResult(i, e->tag, ACK_OK);
        else wifiDevNoAck(i, e->tag);
      }
    }
    free(e);
  }
  // stati letti dal task
  for (int k = 0; k < nDisp; k++) {
    ShLetto l;
    xSemaphoreTake(mtx, portMAX_DELAY);
    l = letto[k];
    letto[k].nuovo = false;
    xSemaphoreGive(mtx);
    if (!l.nuovo) continue;
    if (l.ok) {
      bool eraOff = !st[k].online;
      st[k].online = true;
      st[k].fallite = 0;
      st[k].errore[0] = 0;
      st[k].mask = l.mask;
      st[k].conMask = true;
      aggiornaNodi(k, &l, eraOff);
      if (eraOff) cambiato = true;
    } else if (++st[k].fallite >= SH_FALLITE && st[k].online) {
      st[k].online = false;
      strlcpy(st[k].errore, l.errore, sizeof(st[k].errore));
      aggiornaNodi(k, nullptr);
      cambiato = true;
    } else if (!st[k].online && strcmp(st[k].errore, l.errore)) {
      strlcpy(st[k].errore, l.errore, sizeof(st[k].errore));
      cambiato = true;
    }
  }
  // dispositivi tolti dal registro (Rimuovi, ripristino)
  bool tolti = false;
  for (int k = 0; k < nDisp;) {
    int r = findById(disp[k].nodeR), s = findById(disp[k].nodeS);
    if (r < 0 || !nodeFromShelly(r)) disp[k].nodeR = 0;
    if (s < 0 || !nodeFromShelly(s)) disp[k].nodeS = 0;
    if (disp[k].nodeR || disp[k].nodeS) { k++; continue; }
    Serial.printf("Shelly: %s non è più usato\n", disp[k].mac);
    for (int m = k; m < nDisp - 1; m++) { disp[m] = disp[m + 1]; st[m] = st[m + 1]; }
    nDisp--;
    tolti = true;
  }
  if (tolti) { salva(); ricomincia(); cambiato = true; }
  if (cambiato) { cambiato = false; uiShelly(); }
}

bool shellyComando(int i, uint16_t tag, const CmdPayload& c) {
  int k = dispDiNodo(nodes[i].id);
  auto locale = [&](uint8_t ack) { wifiDevResult(i, tag, ack); return true; };
  if (c.code == CMD_UNPAIR) return locale(ACK_OK);
  if (k < 0) return locale(ACK_ERR_CMD);
  if (!st[k].online || !task) return false;
  if (c.code == CMD_GET) { aggiornaNodi(k, nullptr, true); return locale(ACK_OK); }
  if (nodes[i].id != disp[k].nodeR || (c.code != CMD_SET && c.code != CMD_TOGGLE) || c.channel >= disp[k].canali)
    return locale(ACK_ERR_CMD);
  Uscita* u = (Uscita*)ps_calloc(1, sizeof(Uscita));
  if (!u) return false;
  u->tipo = SH_COMANDO;
  strlcpy(u->mac, disp[k].mac, sizeof(u->mac));
  u->node = nodes[i].id;
  u->tag = tag;
  u->canale = c.channel;
  u->azione = c.code == CMD_TOGGLE ? 2 : c.value ? 1 : 0;
  if (xQueueSend(qOut, &u, 0) != pdTRUE) { free(u); return false; }
  xTaskNotifyGive(task);
  return true;
}

void shellyAggiungi(uint32_t client, JsonObjectConst d) {
  String ip = d["ip"] | "";   // anche "ip:porta"
  uint16_t porta = 0;
  int due = ip.indexOf(':');
  if (due > 0) { porta = ip.substring(due + 1).toInt(); ip = ip.substring(0, due); }
  uint32_t a = 0;
  if (!ip.length() || inet_pton(AF_INET, ip.c_str(), &a) != 1 || !a) { uiShellyEsito(client, true, "Indirizzo non valido (per esempio 192.168.1.50)"); return; }
  if (nDisp >= SH_MAX) { uiShellyEsito(client, true, "Troppi dispositivi Shelly"); return; }
  if (!avvia()) { uiShellyEsito(client, true, "Memoria esaurita"); return; }
  Uscita* u = (Uscita*)ps_calloc(1, sizeof(Uscita));
  if (!u) { uiShellyEsito(client, true, "Memoria esaurita"); return; }
  u->tipo = SH_PROVA;
  u->ip = a;
  u->porta = porta;
  u->client = client;
  strlcpy(u->nome, d["name"] | "", sizeof(u->nome));
  strlcpy(u->stanza, d["room"] | "", sizeof(u->stanza));
  if (xQueueSend(qOut, &u, 0) != pdTRUE) { free(u); uiShellyEsito(client, true, "Occupato, riprova"); return; }
  xTaskNotifyGive(task);
  uiShellyEsito(client, false, "Provo lo Shelly…");
}

bool shellyTogli(const char* mac, String& err) {
  int k = dispIdx(mac ? mac : "");
  if (k < 0) { err = "Shelly non trovato"; return false; }
  uint16_t r = disp[k].nodeR, s = disp[k].nodeS;
  for (int m = k; m < nDisp - 1; m++) { disp[m] = disp[m + 1]; st[m] = st[m + 1]; }
  nDisp--;
  salva();
  ricomincia();
  int i = findById(r);
  if (i >= 0) nodeRemove(i);
  i = findById(s);
  if (i >= 0) nodeRemove(i);
  cambiato = true;
  return true;
}

void shellyCerca() {
  if (cercando || !avvia()) return;
  cercando = cerca = true;
  xTaskNotifyGive(task);
  uiShelly();
}

void shellyNodoJson(int i, JsonObject o) {
  if (!nodeFromShelly(i)) return;
  int k = dispDiNodo(nodes[i].id);
  if (k < 0) return;
  JsonObject t = o["shelly"].to<JsonObject>();
  t["mac"] = (const char*)disp[k].mac;
  t["ip"] = ipTesto(disp[k].ip) + (disp[k].porta && disp[k].porta != 80 ? ":" + String(disp[k].porta) : "");
  t["gen"] = disp[k].gen;
  t["modello"] = (const char*)disp[k].modello;
}

void shellyJson(JsonObject o) {
  o["max"] = SH_MAX;
  JsonArray a = o["disp"].to<JsonArray>();
  for (int k = 0; k < nDisp; k++) {
    JsonObject d = a.add<JsonObject>();
    d["mac"] = (const char*)disp[k].mac;
    int i = findById(disp[k].nodeR ? disp[k].nodeR : disp[k].nodeS);
    if (i >= 0) d["name"] = (const char*)nodes[i].name;
    d["ip"] = ipTesto(disp[k].ip) + (disp[k].porta && disp[k].porta != 80 ? ":" + String(disp[k].porta) : "");
    d["gen"] = disp[k].gen;
    d["modello"] = (const char*)disp[k].modello;
    d["canali"] = disp[k].canali;
    d["online"] = st[k].online;
    if (!st[k].online && st[k].errore[0]) d["errore"] = (const char*)st[k].errore;
  }
  o["cerca"] = (bool)cercando;
  JsonArray t = o["trovati"].to<JsonArray>();
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int k = 0; k < nTrovati; k++) {
    bool gia = false;
    for (int j = 0; j < nDisp; j++) if (disp[j].ip == trovati[k].ip) gia = true;
    if (gia) continue;
    JsonObject x = t.add<JsonObject>();
    x["ip"] = ipTesto(trovati[k].ip);
    x["nome"] = (const char*)trovati[k].nome;
    if (trovati[k].gen) x["gen"] = trovati[k].gen;
  }
  xSemaphoreGive(mtx);
}

void shellyBegin() {
  mtx = xSemaphoreCreateMutex();
  qOut = xQueueCreate(SH_CODA, sizeof(Uscita*));
  qIn = xQueueCreate(SH_CODA, sizeof(Entrata*));
  prefs.begin("shelly", false);
  size_t n = prefs.getBytesLength("disp");
  if (n && n % sizeof(ShSalvato) == 0 && n <= sizeof(disp)) {
    prefs.getBytes("disp", disp, n);
    nDisp = n / sizeof(ShSalvato);
  }
  if (nDisp) avvia();
  if (nDisp) Serial.printf("Shelly: %d dispositivi\n", nDisp);
}
