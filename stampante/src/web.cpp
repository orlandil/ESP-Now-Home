// Pagina web, WebSocket e aggiornamento del firmware (vedi web.h).
// I messaggi della pagina arrivano nel task di AsyncTCP: passano a loop() attraverso una coda,
// così la USB e lo stato della stampante si toccano solo da loop().
#include "web.h"
#include <WiFi.h>
#include <Update.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <SD.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <MD5Builder.h>
#include <Preferences.h>
#include "rete.h"
#include "stampante.h"
#include "stampa.h"
#include "azioni.h"
#include "scheda.h"
#include "enh.h"
#include "pagina.h"
#include <esp_system.h>
#include "riavvio.h"
#include "diario.h"
#include "annuncio.h"
#include "etichetta.h"
#include "wifi_prova.h"
#include "coda.h"

#define CMD_MAX     1500    // la lista dei parametri cambiati può essere lunga
#define FILE_MAX    100     // file mostrati nell'elenco
#define TMP_CARICO  "/.carico.tmp"

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
static QueueHandle_t codaCmd;     // testi JSON dalla pagina (char[CMD_MAX])
static QueueHandle_t codaNuovi;   // id dei client appena collegati: ricevono la console
static uint32_t consoleInviata = 0;
static unsigned long ultimoStato = 0, ultimaConsole = 0, riavviaAlle = 0;
static bool scansione = false;
static uint32_t fileInviati = 0;      // versione della scheda dell'ultimo elenco mandato
static String ultimiParametri, ultimaCopia;

// ---- caricamento di un file sulla microSD (uno alla volta, nel task di AsyncTCP) ----
// Con open/write/fsync (restituiscono gli errori; File::flush() di Arduino no). Una scheda vecchia o i cavetti
// lunghi a volte sbagliano una scrittura, e dopo un errore si perde anche quello che FatFs teneva ancora in
// memoria (l'inizio del settore in corso): per questo i byte non ancora confermati da un fsync restano in
// `pend` e, dopo un errore, si riscrivono tutti dall'ultimo punto sicuro. Alla fine loop() rilegge il file
// e lo confronta con l'MD5 calcolato durante l'arrivo (verificaPoll): un file rovinato viene cancellato.
#define CARICO_PATH   "/sd" TMP_CARICO
#define PEND_SYNC     (12 * 1024)    // ogni quanto si fa fsync
#define PEND_MAX      (20 * 1024)    // PEND_SYNC + il pezzo più grande che arriva da AsyncTCP

static int caricoFd = -1;
static AsyncWebServerRequest *caricoDi = nullptr;
static String caricoNome, caricoErrore;
static uint8_t *pend = nullptr;
static size_t pendLen = 0, salvato = 0, caricoTot = 0;
static MD5Builder caricoMd5;
static uint32_t caricoRiprese = 0;   // scritture riuscite al secondo tentativo (da quando è accesa)

// controllo del file appena caricato, fatto da loop() a pezzi
static volatile bool verificaPronta = false;
// Stampa chiesta mentre il file è ancora in controllo (dalla pagina, o da uno slicer con "Carica e stampa"):
// loop() la fa partire appena il controllo finisce bene (attesaPoll)
static char attesaNome[96];
static volatile bool attesaChiesta = false;
static bool attesaLivella = false, attesaSlicer = false;
static String controllatoNome;   // ultimo controllo finito (da verificaPoll, in loop())
static bool controllatoOk = false;
static String verificaNome, verificaMd5;
static size_t verificaTot = 0;
static volatile size_t verificaLetti = 0;   // per la percentuale del controllo nella pagina

static void caricoChiudi() {
  if (caricoFd >= 0) close(caricoFd);
  caricoFd = -1;
  free(pend);
  pend = nullptr;
}

static void caricoAnnulla() {
  caricoChiudi();
  SD.remove(TMP_CARICO);
  caricoDi = nullptr;
}

static bool scriviTutto(const uint8_t *p, size_t n) {
  while (n) {
    ssize_t w = write(caricoFd, p, n);
    if (w <= 0) return false;
    p += w;
    n -= w;
  }
  return true;
}

// dopo un errore: riapre il file e riscrive tutto quello che non era ancora sicuro
static bool caricoRiprendi() {
  for (int prova = 0; prova < 3; prova++) {
    if (caricoFd >= 0) close(caricoFd);
    delay(200);
    caricoFd = open(CARICO_PATH, O_WRONLY);
    if (caricoFd >= 0 && lseek(caricoFd, salvato, SEEK_SET) == (off_t)salvato && scriviTutto(pend, pendLen) &&
        fsync(caricoFd) == 0) {
      salvato += pendLen;
      pendLen = 0;
      caricoRiprese++;
      return true;
    }
  }
  return false;
}

static void caricoCorpo(AsyncWebServerRequest *req, const String &nomeFile, size_t index, uint8_t *data,
                        size_t len, bool final) {
  if (index == 0) {
    caricoErrore = "";
    if (caricoDi) {
      caricoErrore = "Sto già ricevendo un altro file";
      return;
    }
    if (!scheda().ok) {
      caricoErrore = "microSD non pronta";
      return;
    }
    caricoNome = schedaNomeValido(nomeFile);
    if (!caricoNome.length()) {
      caricoErrore = "Solo file .gcode, .gco o .g";
      return;
    }
    if (req->contentLength() / (1024 * 1024) + 1 >= scheda().liberiMb) {
      caricoErrore = "Spazio insufficiente sulla microSD";
      return;
    }
    if (stampaInCorso() && stampaStato().file == caricoNome) {
      caricoErrore = "È il file in stampa";
      return;
    }
    if (verificaPronta) {
      caricoErrore = "Sto ancora controllando il file di prima";
      return;
    }
    pend = (uint8_t *)ps_malloc(PEND_MAX);
    if (!pend) pend = (uint8_t *)malloc(PEND_MAX);
    caricoFd = pend ? open(CARICO_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    if (caricoFd < 0) {
      caricoErrore = pend ? "Non riesco a scrivere sulla microSD" : "Memoria insufficiente";
      caricoChiudi();
      return;
    }
    pendLen = salvato = caricoTot = 0;
    caricoMd5.begin();
    caricoDi = req;
    req->onDisconnect([req]() {   // trasferimento interrotto: via il file a metà
      if (caricoDi == req) caricoAnnulla();
    });
  }
  if (caricoDi != req || caricoErrore.length()) return;
  if (len) {
    if (pendLen + len > PEND_MAX) {   // non succede: AsyncTCP passa pezzi di pochi KB
      caricoErrore = "Pezzo troppo grande";
      caricoAnnulla();
      return;
    }
    memcpy(pend + pendLen, data, len);
    pendLen += len;
    caricoTot += len;
    caricoMd5.add(data, len);
    bool ok = scriviTutto(data, len);
    if (ok && pendLen >= PEND_SYNC) {
      ok = fsync(caricoFd) == 0;
      if (ok) {
        salvato += pendLen;
        pendLen = 0;
      }
    }
    if (!ok && !caricoRiprendi()) {
      caricoErrore = "Errore di scrittura sulla microSD (a " + String(salvato / 1024) + " KB)";
      caricoAnnulla();
      schedaGuasta("errore di scrittura");
      return;
    }
  }
  if (final) {
    bool ok = ftruncate(caricoFd, caricoTot) == 0 && fsync(caricoFd) == 0;
    if (!ok) ok = caricoRiprendi() && ftruncate(caricoFd, caricoTot) == 0 && fsync(caricoFd) == 0;
    caricoChiudi();
    if (!ok) {
      caricoErrore = "Errore di scrittura sulla microSD (a " + String(salvato / 1024) + " KB)";
      SD.remove(TMP_CARICO);
      caricoDi = nullptr;
      return;
    }
    caricoMd5.calculate();
    String dest = "/" + caricoNome;
    errno = 0;
    if (SD.exists(dest) && !SD.remove(dest)) caricoErrore = String("Non riesco a sostituire il file vecchio: ") + strerror(errno);
    else if (!SD.rename(TMP_CARICO, dest)) caricoErrore = String("Non riesco a rinominare il file: ") + strerror(errno);
    if (caricoErrore.length()) SD.remove(TMP_CARICO);
    else {
      verificaNome = caricoNome;
      verificaMd5 = caricoMd5.toString();
      verificaTot = caricoTot;
      verificaPronta = true;
    }
    caricoDi = nullptr;
    schedaCambiata();
  }
}

static void caricoFine(AsyncWebServerRequest *req) {
  if (caricoErrore.length()) req->send(400, "text/plain; charset=utf-8", caricoErrore);
  else if (caricoDi == req) req->send(400, "text/plain; charset=utf-8", "Trasferimento interrotto");
  else req->send(200, "text/plain; charset=utf-8", "Caricato");
}

// Slicer (Creality Print, OrcaSlicer, PrusaSlicer, Cura...) con il tipo di host "OctoPrint": risponde come
// OctoPrint solo a quello che serve per mandare un file. POST /api/files/local, modulo con "file" e, per "Carica e
// stampa", print=true. La chiave (X-Api-Key) non si controlla. Tutto il resto si fa dalla pagina.
static void octoFine(AsyncWebServerRequest *req) {
  if (caricoErrore.length()) return req->send(400, "text/plain; charset=utf-8", caricoErrore);
  if (caricoDi == req) return req->send(400, "text/plain; charset=utf-8", "Trasferimento interrotto");
  const AsyncWebParameter *pr = req->getParam("print", true);
  if (pr && pr->value() == "true") {
    strlcpy(attesaNome, caricoNome.c_str(), sizeof(attesaNome));
    attesaLivella = false;   // dallo slicer non si può chiedere se livellare: mesh salvata
    attesaSlicer = true;
    attesaChiesta = true;
  }
  JsonDocument d;
  d["done"] = true;
  JsonObject f = d["files"]["local"].to<JsonObject>();
  f["name"] = caricoNome;
  f["origin"] = "local";
  String out;
  serializeJson(d, out);
  req->send(201, "application/json", out);
}

bool webVerificaInCorso(const String &nome) { return verificaPronta && verificaNome == nome; }

static void mandaControllo(const String &nome, bool ok, const String &testo);
static void messaggio(uint32_t id, const String &testo);

// loop(): rilegge il file appena caricato a pezzi di 4 KB e lo confronta con l'MD5 dell'arrivo
static void verificaPoll() {
  static int fd = -1;
  static size_t letti = 0;
  static MD5Builder md5;
  static uint8_t buf[4096];
  if (!verificaPronta) return;
  String p = "/sd/" + verificaNome;
  if (fd < 0) {
    fd = open(p.c_str(), O_RDONLY);
    letti = 0;
    verificaLetti = 0;
    md5.begin();
    if (fd < 0) {
      verificaPronta = false;
      mandaControllo(verificaNome, false, "non riesco a rileggerlo");
      return;
    }
  }
  ssize_t n = read(fd, buf, sizeof(buf));
  if (n > 0) {
    md5.add(buf, n);
    letti += n;
    verificaLetti = letti;
    return;
  }
  close(fd);
  fd = -1;
  md5.calculate();
  bool ok = n == 0 && letti == verificaTot && md5.toString() == verificaMd5;
  if (!ok) {
    SD.remove("/" + verificaNome);
    schedaCambiata();
  }
  verificaPronta = false;
  mandaControllo(verificaNome, ok, ok ? "" : n < 0 ? "errore di lettura" : "rovinato sulla microSD");
  controllatoNome = verificaNome;
  controllatoOk = ok;
}

static void attesaPoll() {
  if (!attesaChiesta || verificaPronta) return;
  attesaChiesta = false;
  String n = attesaNome;
  String da = attesaSlicer ? "Dallo slicer: " : "";
  if (n != controllatoNome || !controllatoOk) return;   // rovinato: l'ha già detto mandaControllo
  if (stampaInCorso()) {   // sta già stampando un altro vassoio: in coda
    String e = codaAggiungi(n, attesaLivella);
    messaggio(0, e.length() ? da + n + " non va in coda: " + e : da + n + " in coda: parte dopo questa stampa, con Piatto libero");
    return;
  }
  String e = azioneInCorso() ? String("Sta calibrando il piatto") : stampaInizia(n, attesaLivella);
  messaggio(0, e.length() ? da + n + " non parte: " + e : da + "controllo finito, stampo " + n);
}

// ---- aggiornamento del firmware ----
// Il .bin va mandato come application/octet-stream (la pagina lo fa): senza tipo, o come modulo, la libreria
// prende il corpo per un modulo se c'è un "=" all'inizio e prova a tenerlo tutto in RAM (la scheda si pianta).
// Mentre arriva un aggiornamento loop() non parla con la stampante (vedi webOtaInCorso()).
// In memoria RTC (sopravvive al riavvio del watchdog) resta a che punto era: se la scheda si blocca a metà,
// dopo il riavvio lo stato dice quanti byte erano arrivati.
#define OTA_TRACCIA 0x4F544121u
RTC_NOINIT_ATTR static uint32_t otaTraccia, otaTracciaByte, otaTracciaTot;
static uint32_t otaPrimaByte = 0, otaPrimaTot = 0;   // letti all'avvio: aggiornamento interrotto
static volatile bool otaAttivo = false;
static volatile unsigned long otaUltimo = 0;
static bool otaOk = false;
static String otaErrore;
static size_t otaMarca = 0;   // quanti caratteri della marca sono stati trovati di fila

static void otaCorpo(AsyncWebServerRequest *req, uint8_t *data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    otaOk = false;
    otaErrore = "";
    otaMarca = 0;
    if (stampaInCorso()) {
      otaErrore = "Sta stampando: aggiorna alla fine della stampa";
      return;
    }
    if (azioneInCorso()) {
      otaErrore = "Sta calibrando il piatto: aggiorna alla fine";
      return;
    }
    if (!len || data[0] != 0xE9) {
      otaErrore = "Non è un firmware ESP32";
      return;
    }
    if (!Update.begin(total)) {
      otaErrore = "File troppo grande per questa scheda";
      return;
    }
    otaAttivo = true;
    enhAnnunciaRiavvio("aggiornamento");   // prima di scrivere: se non torna, l'ESP rete sa che stava aggiornando
    otaTraccia = OTA_TRACCIA;
    otaTracciaTot = total;
  }
  if (otaErrore.length()) return;
  otaUltimo = millis();
  otaTracciaByte = index + len;
  const size_t lm = strlen(FW_MARCA);
  for (size_t i = 0; i < len && otaMarca < lm; i++) {
    if (data[i] == FW_MARCA[otaMarca]) otaMarca++;
    else otaMarca = data[i] == FW_MARCA[0] ? 1 : 0;
  }
  if (Update.write(data, len) != len) {
    otaErrore = "Errore di scrittura nella flash";
    Update.abort();
    return;
  }
  if (index + len == total) {
    if (otaMarca < lm) {
      otaErrore = "Non è un firmware di Stampante USB";
      Update.abort();
    } else if (!Update.end(true)) {
      otaErrore = "Aggiornamento non riuscito";
    } else {
      otaOk = true;
    }
    otaAttivo = false;
    otaTraccia = 0;
  }
  if (otaErrore.length()) {
    otaAttivo = false;
    otaTraccia = 0;
  }
}

static void otaFine(AsyncWebServerRequest *req) {
  if (otaOk) {
    req->send(200, "text/plain; charset=utf-8", "Aggiornato");
    riavviaAlle = millis() + 1000;
  } else {
    req->send(400, "text/plain; charset=utf-8", otaErrore.length() ? otaErrore : "Trasferimento interrotto");
    if (Update.isRunning()) Update.abort();
    otaAttivo = false;
    otaTraccia = 0;
  }
}

bool webOtaInCorso() { return otaAttivo; }

const char *webMotivoAvvio() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "accensione";
    case ESP_RST_EXT: return "pulsante RST";
    case ESP_RST_SW: return "riavvio dal firmware";
    case ESP_RST_PANIC: return "errore del firmware";
    case ESP_RST_INT_WDT: return "watchdog (interrupt)";
    case ESP_RST_TASK_WDT: return "watchdog (blocco)";
    case ESP_RST_WDT: return "watchdog RTC (anche il riavvio dopo un aggiornamento)";
    case ESP_RST_BROWNOUT: return "calo di tensione";
    case ESP_RST_DEEPSLEEP: return "risveglio";
    default: return "sconosciuto";
  }
}

// ---- stato in JSON ----
static void numero(JsonDocument &d, const char *k, float v) {
  if (isnan(v)) d[k] = nullptr;
  else d[k] = roundf(v * 10) / 10;
}

static String jsonStato() {
  const StatoStampante &s = stampante();
  JsonDocument d;
  d["evt"] = "stato";
  d["usb"] = s.usb;
  d["risponde"] = s.risponde;
  d["firmware"] = s.firmware;
  d["macchina"] = s.macchina;
  numero(d, "ugello", s.ugello);
  numero(d, "ugelloObj", s.ugelloObj);
  numero(d, "piatto", s.piatto);
  numero(d, "piattoObj", s.piattoObj);
  if (s.velocita >= 0) d["velocita"] = s.velocita;
  if (s.flusso >= 0) d["flusso"] = s.flusso;
  d["limiti"] = stampaLimitiStampante();
  numero(d, "z", s.z);
  if (s.attesa.length()) d["attesa"] = s.attesa;
  d["rimandate"] = s.rimandate;
  d["okPersi"] = s.okPersi;
  d["sdRiprese"] = caricoRiprese;
  const StatoStampa &p = stampaStato();
  JsonObject j = d["stampa"].to<JsonObject>();
  j["fase"] = stampaFaseNome(p.fase);
  if (p.fase != FS_NIENTE) {
    j["file"] = p.file;
    j["letti"] = p.byteLetti;
    j["tot"] = p.byteTot;
    j["righe"] = p.righe;
    j["livella"] = p.livella;
    j["g29File"] = p.g29NelFile;
    j["secondi"] = p.secondi;
    if (p.manca >= 0) j["manca"] = p.manca;
    if (p.stimaSlicer > 0) j["stima"] = p.stimaSlicer;
    if (p.inizio) j["inizio"] = (uint32_t)p.inizio;
    if (p.errore.length()) j["errore"] = p.errore;
  }
  if (codaQuanti()) {    // coda di stampa: [[nome, livella], ...]
    JsonArray c = d["coda"].to<JsonArray>();
    for (int i = 0; i < codaQuanti(); i++) {
      JsonArray v = c.add<JsonArray>();
      v.add(codaVoce(i).nome);
      v.add(codaVoce(i).livella);
    }
  }
  if (attesaChiesta) {   // stampa chiesta, parte quando il controllo del file finisce
    JsonObject w = d["inAttesa"].to<JsonObject>();
    w["file"] = (const char *)attesaNome;
    w["livella"] = attesaLivella;
    if (verificaPronta && verificaTot) w["pct"] = (int)(verificaLetti * 100 / verificaTot);
  }
  const StatoAzione &a = azione();
  if (a.fase.length()) {
    JsonObject z = d["azione"].to<JsonObject>();
    z["fase"] = a.fase;
    z["passo"] = a.passo;
    z["passi"] = a.passi;
    z["testo"] = a.testo;
    z["piatto"] = a.piatto;
    z["secondi"] = a.attiva ? (millis() - a.inizio) / 1000 : a.durata;
    if (a.errore.length()) z["errore"] = a.errore;
  }
  const InfoScheda &sd = scheda();
  JsonObject k = d["sd"].to<JsonObject>();
  k["ok"] = sd.ok;
  if (sd.ok) {
    k["mb"] = sd.mb;
    k["liberi"] = sd.liberiMb;
    k["tipo"] = sd.tipo;
  } else {
    k["errore"] = sd.errore;
  }
  JsonObject w = d["wifi"].to<JsonObject>();
  w["ssid"] = reteSsid();
  w["ripristini"] = reteRipristini();
  w["collegata"] = reteCollegata();
  if (reteCollegata()) {
    w["ip"] = WiFi.localIP().toString();
    w["rssi"] = WiFi.RSSI();
  }
  if (reteConfigurazioneAccesa()) w["ap"] = reteApSsid();
  if (wifiProvaStato != WP_NO) {
    w["prova"] = wifiProvaStatoNome();
    if (wifiProvaStato == WP_ERRORE) {
      w["errore"] = wifiProvaErrore();
      w["motivo"] = wifiProvaMotivo;   // codice del driver (wifi_err_reason_t)
    }
  }
  d["indirizzo"] = String(annuncioUnico) + ".local";   // per l'etichetta e per la pagina
  d["nome"] = (const char *)annuncioScelto;
  d["apSsid"] = reteApSsid();
  d["versione"] = FW_VERSIONE;
  d["id"] = FW_MARCA;
  d["memoria"] = ESP.getFreeHeap();
  d["avvio"] = webMotivoAvvio();
  JsonObject e = d["enh"].to<JsonObject>();   // ESP-NOW Home: collegata all'ESP rete, id nel registro (0 = non abbinata)
  e["collegata"] = enhCollegata();
  e["id"] = enhId();
  if (otaPrimaTot) {
    JsonObject o = d["otaInterrotto"].to<JsonObject>();
    o["byte"] = otaPrimaByte;
    o["di"] = otaPrimaTot;
  }
  String out;
  serializeJson(d, out);
  return out;
}

// Righe della console dopo "dopo", a un client (id) o a tutti (id = 0)
static uint32_t mandaConsole(uint32_t dopo, uint32_t id) {
  static RigaConsole righe[40];
  uint32_t ultima = dopo;
  for (;;) {
    int n = consoleDopo(ultima, righe, 40);
    if (!n) break;
    JsonDocument d;
    d["evt"] = "console";
    JsonArray a = d["righe"].to<JsonArray>();
    for (int i = 0; i < n; i++) {
      JsonArray r = a.add<JsonArray>();
      r.add(righe[i].n);
      r.add(String(righe[i].verso));
      r.add(righe[i].testo);
      ultima = righe[i].n;
    }
    String out;
    serializeJson(d, out);
    if (id) ws.text(id, out);
    else ws.textAll(out);
  }
  return ultima;
}

static void messaggio(uint32_t id, const String &testo) {
  JsonDocument d;
  d["evt"] = "msg";
  d["testo"] = testo;
  String out;
  serializeJson(d, out);
  ws.text(id, out);
}

// esito del controllo di un file appena caricato, a tutti
static void mandaControllo(const String &nome, bool ok, const String &testo) {
  JsonDocument d;
  d["evt"] = "controllo";
  d["n"] = nome;
  d["ok"] = ok;
  if (!ok) d["errore"] = testo;
  String out;
  serializeJson(d, out);
  ws.textAll(out);
}

// Elenco dei file, a un client (id) o a tutti (id = 0)
static void mandaFile(uint32_t id) {
  static VoceFile v[FILE_MAX];
  int n = schedaElenco(v, FILE_MAX);
  JsonDocument d;
  d["evt"] = "file";
  JsonArray a = d["file"].to<JsonArray>();
  for (int i = 0; i < n; i++) {
    JsonArray r = a.add<JsonArray>();
    r.add(v[i].nome);
    r.add(v[i].byte);
    r.add((uint32_t)v[i].data);
  }
  String out;
  serializeJson(d, out);
  if (id) ws.text(id, out);
  else ws.textAll(out);
}

// I parametri letti con M503: alla pagina, e una copia sulla microSD se sono cambiati dall'ultima
static uint32_t impronta(const String &t) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < t.length(); i++) h = (h ^ (uint8_t)t[i]) * 16777619u;
  return h;
}

static void copiaParametri(const String &testo) {
  if (!scheda().ok || testo.length() < 20) return;
  Preferences pr;
  pr.begin("stampa", false);
  uint32_t h = impronta(testo);
  String ultimo = pr.getString("parfile", "");
  if (pr.getUInt("parcrc", 0) == h && ultimo.length() && SD.exists(ultimo)) {
    ultimaCopia = ultimo;
    pr.end();
    return;
  }
  char nome[48];
  time_t t = time(nullptr);
  if (t > 1600000000) {
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(nome, sizeof(nome), "/parametri/%Y-%m-%d_%H-%M-%S.txt", &tm);
  } else {
    snprintf(nome, sizeof(nome), "/parametri/senza-data-%lu.txt", (unsigned long)(esp_random() % 1000000));
  }
  File f = SD.open(nome, FILE_WRITE);
  if (f) {
    bool ok = f.print(testo) == testo.length();
    f.close();
    if (ok) {
      pr.putUInt("parcrc", h);
      pr.putString("parfile", nome);
      ultimaCopia = nome;
    } else {
      schedaGuasta("errore di scrittura");
    }
  }
  pr.end();
}

static void mandaParametri(uint32_t id) {
  JsonDocument d;
  d["evt"] = "parametri";
  d["testo"] = ultimiParametri;
  if (ultimaCopia.length()) d["copia"] = ultimaCopia;
  String out;
  serializeJson(d, out);
  if (id) ws.text(id, out);
  else ws.textAll(out);
}

// I parametri che la pagina può cambiare (e salvare con M500)
static bool parametroModificabile(const String &g) {
  static const char *ammessi[] = {"M92", "M203", "M201", "M204", "M205", "M206", "M851", "M301",
                                  "M304", "M145", "M906", "M913", "M593", "M603", "M413"};
  int sp = g.indexOf(' ');
  String c = sp < 0 ? g : g.substring(0, sp);
  for (const char *a : ammessi)
    if (c == a) return sp > 0;
  return false;
}

// WiFi e nome ("rete"), abbinamento ("enh"), flusso, limiti e copia dei parametri ("stampa"): vedi web.h
bool webFabbrica() {
  bool ok = true;
  for (const char *ns : {"enh", "stampa", "rete"}) {
    Preferences p;
    if (!p.begin(ns, false) || !p.clear()) ok = false;
    p.end();
  }
  return ok;
}

// Un comando dalla pagina, eseguito in loop()
static void eseguiComando(uint32_t id, const char *testo) {
  JsonDocument d;
  if (deserializeJson(d, testo)) return;
  String cmd = d["cmd"] | "";
  if (cmd == "gcode") {
    String g = d["g"] | "";
    if (!stampanteComando(g)) messaggio(id, "Stampante non collegata");
  } else if (cmd == "vel") {
    if (!stampanteVelocita(d["v"] | 100)) messaggio(id, "Stampante non collegata");
  } else if (cmd == "flusso") {
    if (!stampanteFlusso(d["v"] | 100)) messaggio(id, "Stampante non collegata");
  } else if (cmd == "stampa") {
    if (azioneInCorso()) { messaggio(id, "Sta calibrando il piatto"); return; }
    if (webVerificaInCorso(d["n"] | "")) {   // parte appena il controllo finisce
      strlcpy(attesaNome, (d["n"] | ""), sizeof(attesaNome));
      attesaLivella = d["livella"] | false;
      attesaSlicer = false;
      attesaChiesta = true;
      messaggio(id, "Sto ancora controllando il file: la stampa parte appena ho finito");
      return;
    }
    if (stampaInCorso()) {   // un altro vassoio: in coda, parte dopo con "Piatto libero"
      String e = codaAggiungi(d["n"] | "", d["livella"] | false);
      messaggio(0, e.length() ? e : String(d["n"] | "") + " in coda: parte dopo questa stampa, con Piatto libero");
      return;
    }
    String e = stampaInizia(d["n"] | "", d["livella"] | false);
    if (e.length()) messaggio(id, e);
  } else if (cmd == "coda") {          // {"n","livella"}: in coda anche a stampante ferma
    String e = codaAggiungi(d["n"] | "", d["livella"] | false);
    if (e.length()) messaggio(id, e);
  } else if (cmd == "coda_togli") {    // {"i"}
    codaTogli(d["i"] | -1);
  } else if (cmd == "avanti") {        // piatto libero: parte il primo della coda
    String e = codaAvanti();
    if (e.length()) messaggio(id, e);
  } else if (cmd == "pausa") {
    String e = stampaPausa();
    if (e.length()) messaggio(id, e);
  } else if (cmd == "riprendi") {
    String e = stampaRiprendi();
    if (e.length()) messaggio(id, e);
  } else if (cmd == "ferma") {
    String e = stampaFerma();
    if (e.length()) messaggio(id, e);
  } else if (cmd == "limiti") {
    stampaImpostaLimiti(d["on"] | true);
  } else if (cmd == "preriscalda") {
    String e = azionePreriscalda(d["u"] | 0, d["p"] | 0);
    if (e.length()) messaggio(id, e);
  } else if (cmd == "calibra") {
    String e = azioneCalibra(d["p"] | 60);
    if (e.length()) messaggio(id, e);
  } else if (cmd == "calibra_annulla") {
    String e = azioneAnnulla();
    if (e.length()) messaggio(id, e);
  } else if (cmd == "prova_checksum") {   // solo per provare il Resend (console del browser)
    stampanteRovinaChecksum();
  } else if (cmd == "emergenza") {
    stampaEmergenza();
  } else if (cmd == "elimina") {
    String n = schedaNomeValido(d["n"] | "");
    if (!n.length()) { messaggio(id, "Nome del file non valido"); return; }
    if (!scheda().ok) { messaggio(id, "microSD non pronta"); return; }
    if (stampaInCorso() && stampaStato().file == n) {
      messaggio(id, "È il file in stampa");
      return;
    }
    errno = 0;
    if (SD.remove("/" + n)) { schedaCambiata(); codaTogliFile(n); }
    else messaggio(id, String("Non riesco a cancellarlo: ") + (SD.exists("/" + n) ? strerror(errno) : "non c'è (nome diverso sulla microSD?)"));
  } else if (cmd == "rinomina") {     // {"n","nuovo"}: l'estensione si rimette se manca
    String n = schedaNomeValido(d["n"] | "");
    String nuovo = String(d["nuovo"] | "");
    nuovo.trim();
    String l = nuovo;
    l.toLowerCase();
    if (nuovo.length() && !l.endsWith(".gcode") && !l.endsWith(".gco") && !l.endsWith(".g")) nuovo += ".gcode";
    String v = schedaNomeValido(nuovo);
    if (!n.length()) { messaggio(id, "Nome del file non valido"); return; }
    if (!v.length()) { messaggio(id, "Nome nuovo non valido (al massimo 80 caratteri, non deve iniziare con un punto)"); return; }
    if (v == n) return;
    if (!scheda().ok) { messaggio(id, "microSD non pronta"); return; }
    if (stampaInCorso() && stampaStato().file == n) { messaggio(id, "È il file in stampa"); return; }
    if (webVerificaInCorso(n)) { messaggio(id, "Sto ancora controllando il file"); return; }
    if (SD.exists("/" + v)) { messaggio(id, "C'è già un file con quel nome"); return; }
    if (!SD.rename("/" + n, "/" + v)) { messaggio(id, "Non riesco a rinominarlo"); return; }
    codaRinomina(n, v);
    schedaCambiata();
  } else if (cmd == "file") {
    mandaFile(id);
  } else if (cmd == "parametri") {
    if (!stampanteLeggiParametri()) messaggio(id, "Stampante non collegata");
  } else if (cmd == "parametri_salva" || cmd == "parametri_annulla") {
    if (stampaInCorso()) {
      messaggio(id, "Durante la stampa i parametri non si cambiano");
      return;
    }
    if (azioneInCorso()) {
      messaggio(id, "Sta calibrando il piatto");
      return;
    }
    if (!stampante().risponde) {
      messaggio(id, "La stampante non risponde");
      return;
    }
    if (cmd == "parametri_salva") {
      JsonArray a = d["g"];
      for (JsonVariant v : a) {
        String g = v | "";
        g.trim();
        if (!parametroModificabile(g)) {
          messaggio(id, "Parametro non ammesso: " + g);
          return;
        }
      }
      for (JsonVariant v : a) stampanteComando(v | "");
      stampanteComando("M500");
    } else {
      stampanteComando("M501");
    }
    stampanteLeggiParametri();
  } else if (cmd == "wifi") {
    String s = d["ssid"] | "";
    if (!s.length()) return;
    String pw = d["pass"] | "";
    if (s.length() > 32 || pw.length() > 64) { messaggio(id, "Nome o password troppo lunghi"); return; }
    if (stampaInCorso()) { messaggio(id, "Non durante la stampa"); return; }
    if (d["forza"] | false) { reteImposta(s, pw); messaggio(id, "WiFi salvata"); return; }
    if (reteCambia(s, pw)) messaggio(id, "Mi collego a " + s);
  } else if (cmd == "nome") {   // http://<nome>.local
    String v = d["v"] | "", n = annuncioPulisci(v);
    if (v.length() && (!n.length() || n.startsWith(RETE_NOME_MDNS))) {   // i nomi fissi ci sono già
      messaggio(id, "Nome non utilizzabile");
      return;
    }
    if (stampaInCorso()) { messaggio(id, "Non durante la stampa"); return; }   // la ricerca ferma loop() per 1,5 s
    if (n.length() && n != annuncioScelto && reteCollegata() && (uint32_t)MDNS.queryHost(n.c_str(), 1500)) {
      messaggio(id, "Nome già usato da un altro dispositivo");
      return;
    }
    reteNome(n);
    messaggio(id, "Nome salvato");
  } else if (cmd == "fabbrica") {
    if (stampaInCorso()) { messaggio(id, "Non durante la stampa"); return; }
    if (azioneInCorso()) { messaggio(id, "Sta calibrando il piatto"); return; }
    if (otaAttivo) { messaggio(id, "Aggiornamento in corso"); return; }
    messaggio(id, "Impostazioni di fabbrica: riavvio");
    delay(700);   // il messaggio parte prima
    if (webFabbrica()) riavvia();
    messaggio(id, "Cancellazione non riuscita");
  } else if (cmd == "scan") {
    if (!scansione) {
      WiFi.scanNetworks(true);
      scansione = true;
    }
  }
}

static void eventoWs(AsyncWebSocket *s, AsyncWebSocketClient *c, AwsEventType tipo, void *arg,
                     uint8_t *data, size_t len) {
  if (tipo == WS_EVT_CONNECT) {
    uint32_t id = c->id();
    xQueueSend(codaNuovi, &id, 0);
  } else if (tipo == WS_EVT_DATA) {
    AwsFrameInfo *info = (AwsFrameInfo *)arg;
    if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) return;
    if (len + 5 > CMD_MAX) return;
    static char buf[CMD_MAX];   // solo il task di AsyncTCP passa di qui
    uint32_t id = c->id();   // i primi 4 byte: chi l'ha mandato
    memcpy(buf, &id, 4);
    memcpy(buf + 4, data, len);
    buf[4 + len] = 0;
    xQueueSend(codaCmd, buf, 0);
  }
}

void webAvvia() {
  if (otaTraccia == OTA_TRACCIA) {   // la scheda si è riavviata mentre arrivava un aggiornamento
    otaPrimaByte = otaTracciaByte;
    otaPrimaTot = otaTracciaTot;
  }
  otaTraccia = 0;
  codaCmd = xQueueCreate(8, CMD_MAX);
  codaNuovi = xQueueCreate(8, sizeof(uint32_t));
  ws.onEvent(eventoWs);
  server.addHandler(&ws);
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "text/html; charset=utf-8",
                                                   (const uint8_t *)PAGINA, strlen(PAGINA));
    res->addHeader("Cache-Control", "no-cache");
    r->send(res);
  });
  server.on("/etichetta", HTTP_GET, [](AsyncWebServerRequest *r) {
    r->send(200, "text/html; charset=utf-8", PAGINA_ETICHETTA);
  });
  server.on("/enh.json", HTTP_GET, [](AsyncWebServerRequest *r) {   // per il programma che cerca i dispositivi
    r->send(200, "application/json", annuncioJson("stampante", FW_VERSIONE, false));
  });
  server.on("/api/stato", HTTP_GET, [](AsyncWebServerRequest *r) {
    r->send(200, "application/json", jsonStato());
  });
  server.on("/api/ota", HTTP_POST, otaFine, nullptr, otaCorpo);
  server.on("/api/carica", HTTP_POST, caricoFine, caricoCorpo);
  // slicer con il tipo di host OctoPrint: "Test" e invio del file (vedi octoFine)
  server.on("/api/diario", HTTP_GET, [](AsyncWebServerRequest *r) {
    r->send(200, "text/plain; charset=utf-8", diarioTesto());
  });
  server.on("/api/version", HTTP_GET, [](AsyncWebServerRequest *r) {
    r->send(200, "application/json", "{\"api\":\"0.1\",\"server\":\"1.10.0\",\"text\":\"OctoPrint 1.10.0\"}");
  });
  server.on("/api/files/local", HTTP_POST, octoFine, caricoCorpo);
  // GET /api/scarica?p=nome.gcode  oppure  ?p=parametri/2026-12-14_10-00-00.txt
  server.on("/api/scarica", HTTP_GET, [](AsyncWebServerRequest *r) {
    String p = r->hasParam("p") ? r->getParam("p")->value() : "";
    if (!scheda().ok) return r->send(503, "text/plain; charset=utf-8", "microSD non pronta");
    if (!p.length() || p.indexOf("..") >= 0 || p[0] == '.' || p[0] == '/')
      return r->send(400, "text/plain; charset=utf-8", "Percorso non valido");
    p = "/" + p;
    if (!SD.exists(p)) return r->send(404, "text/plain; charset=utf-8", "Non trovato");
    r->send(SD, p, "application/octet-stream", true);
  });
  // captive portal: qualsiasi altro indirizzo porta alla pagina
  server.onNotFound([](AsyncWebServerRequest *r) {
    if (reteConfigurazioneAccesa()) r->redirect("http://" + WiFi.softAPIP().toString() + "/");
    else r->send(404, "text/plain", "Non trovato");
  });
  server.begin();
}

void webPoll() {
  unsigned long ora = millis();
  static char buf[CMD_MAX];
  while (xQueueReceive(codaCmd, buf, 0) == pdTRUE) {
    uint32_t id;
    memcpy(&id, buf, 4);
    eseguiComando(id, buf + 4);
  }
  uint32_t nuovo;
  while (xQueueReceive(codaNuovi, &nuovo, 0) == pdTRUE) {
    ws.text(nuovo, jsonStato());
    mandaFile(nuovo);
    if (ultimiParametri.length()) mandaParametri(nuovo);
    uint32_t ultima = consoleUltima();
    mandaConsole(ultima > 100 ? ultima - 100 : 0, nuovo);
  }
  String par;
  if (stampanteParametriPronti(par)) {
    ultimiParametri = par;
    copiaParametri(par);
    mandaParametri(0);
  }
  verificaPoll();
  attesaPoll();
  if (schedaVersione() != fileInviati) {
    fileInviati = schedaVersione();
    if (ws.count()) mandaFile(0);
  }
  if (ora - ultimaConsole >= 200) {
    ultimaConsole = ora;
    if (consoleUltima() != consoleInviata) consoleInviata = mandaConsole(consoleInviata, 0);
  }
  if (ora - ultimoStato >= 1000) {
    ultimoStato = ora;
    if (ws.count()) ws.textAll(jsonStato());
    ws.cleanupClients();
  }
  if (scansione) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      JsonDocument d;
      d["evt"] = "reti";
      JsonArray a = d["reti"].to<JsonArray>();
      for (int i = 0; i < n && i < 30; i++) {
        JsonArray r = a.add<JsonArray>();
        r.add(WiFi.SSID(i));
        r.add(WiFi.RSSI(i));
        r.add(WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
      }
      String out;
      serializeJson(d, out);
      ws.textAll(out);
      WiFi.scanDelete();
      scansione = false;
    } else if (n == WIFI_SCAN_FAILED) {
      scansione = false;
    }
  }
  if (otaAttivo && ora - otaUltimo > 30000) otaAttivo = false;   // trasferimento morto: torna a parlare
  if (riavviaAlle && (long)(ora - riavviaAlle) >= 0) riavvia();
}
