#include "storico.h"
#include "telegram.h"
#include "core.h"
#include "casa.h"
#include <SPI.h>
#include <SD.h>
#include <time.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <rom/crc.h>
#include <vector>
#include "auto_script.h"

#define DIR_BASE        "/storico"
#define CAMPIONE_MIN    5          // una riga di misure ogni 5 minuti
#define MONTA_OGNI_MS   30000      // scheda assente o tolta: si riprova
#define SPAZIO_OGNI_MS  600000     // controllo dello spazio libero
#define LIBERO_MIN_PCT  10         // sotto: si cancellano i giorni più vecchi (file da 5 minuti)
#define LIBERO_OK_PCT   12
#define CODA_LEN        256   // ogni 5 min fino a 3 righe per 60 dispositivi (puntatori: le righe sono in PSRAM)
#define MAX_ATTESA      16         // eventi arrivati prima che l'ora sia valida
#define BIT_BATT        M_COUNT    // colonna della batteria (dopo le MeasKind)
#define N_COL           (M_COUNT + 1)
static_assert(N_COL <= 16, "le colonne sono bit di un uint16_t");
#define DIR_SCRIPT      DIR_BASE "/script"   // copie delle automazioni della pagina
#define REG_PATH        DIR_BASE "/config/registro.bin"        // copia del registro dei dispositivi
#define REG_PREC        DIR_BASE "/config/registro-prec.bin"   // la copia di prima
#define REG_TMP         DIR_BASE "/config/registro.tmp"

// File della copia del registro: testa + Node[MAX_PEERS] (stesso formato della NVS)
struct __attribute__((packed)) RegTesta {
  char     magic[8];        // "ENHREG1"
  uint16_t nodeSize, maxPeers;
  uint32_t quando;          // time_t della copia
  uint8_t  radioMac[6];     // MAC a cui sono legati i nodi (core.h: radioMacGet)
  uint8_t  haMac;
  uint8_t  nodi;            // dispositivi nel registro
  uint32_t radioSeq;        // fin dove sono arrivati i numeri di sequenza della radio
  uint32_t crc;             // CRC32 dei Node
};
static const char REG_MAGIC[8] = "ENHREG1";

// ============================================================
// Task di scrittura
// ============================================================
enum Op : uint8_t { OP_APPEND, OP_SCRIVI, OP_SCRIPT, OP_REGISTRO, OP_CANCELLA };  // OP_CANCELLA: text = limite (time_t)
struct Riga {               // in PSRAM; il task di scrittura la libera
  Op   op;
  bool intest;              // scrive l'intestazione anche se il file esiste già
  char path[64];
  char hdr[360];            // intestazione (scritta sempre in un file nuovo)
  char text[360];
  char* blob;               // OP_SCRIPT / OP_REGISTRO: contenuto del file (PSRAM, lo libera il task)
  size_t blobLen;
  uint32_t crc;
};

static QueueHandle_t coda;
static volatile bool montata = false;
static volatile uint64_t totB = 0, liberoB = 0;
static uint32_t persi = 0, scritte = 0;  // solo statistiche: una corsa tra i due task non fa danni
static char errore[48] = "";      // ultimo problema della scheda
static bool usata = false;        // NVS "usata": una scheda ha funzionato almeno una volta
static bool usataDaSalvare = false;
static uint32_t nonMontataDa = 0; // millis() da cui non funziona (0 = funziona)
#define GUASTA_DOPO_MS 60000
static uint8_t tipoScheda = CARD_NONE;
static uint64_t schedaB = 0;      // capacità della scheda (la partizione FAT può essere un po' più piccola)
static char dal[12] = "";         // giorno più vecchio dei dati da 5 minuti (AAAA-MM-GG)
static char dalMese[8] = "";      // mese più vecchio di medie orarie ed eventi (AAAA-MM)
static volatile bool infoNuove = false;   // spazio ricalcolato: la pagina va aggiornata
static uint32_t provaAt = 0;
static bool primaProva = true;
static char ultimaCopia[24] = "";        // data e ora dell'ultima copia dello script (AAAA-MM-GG HH:MM:SS)
static volatile bool copiaFallita = false;
static char copiaReg[24] = "";           // data e ora della copia del registro sulla scheda ("" = nessuna)
static uint8_t copiaRegNodi = 0;
static volatile bool regFallita = false;
static volatile bool canAttiva = false;  // cancellazione degli eventi in coda o in corso
static volatile uint32_t canFatte = 0;  // cancellazioni finite dall'avvio (la pagina vede quando finisce la sua)
static volatile uint32_t canRighe = 0;   // righe tolte dall'ultima

static void dataTesto(char* out, size_t n, time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  strftime(out, n, "%Y-%m-%d %H:%M:%S", &tm);
}

// Legge la testa della copia del registro: false se manca o non è valida
static bool leggiTestaReg(const char* path, RegTesta& t) {
  File f = SD.open(path, FILE_READ);
  if (!f) return false;
  bool ok = f.read((uint8_t*)&t, sizeof(t)) == sizeof(t) && !memcmp(t.magic, REG_MAGIC, 8) &&
            t.nodeSize == sizeof(Node) && t.maxPeers == MAX_PEERS && f.size() == sizeof(t) + sizeof(Node) * MAX_PEERS;
  f.close();
  return ok;
}

static void ensureDirs(const char* path) {
  char d[64];
  for (const char* p = path + 1; (p = strchr(p, '/')); p++) {
    size_t n = p - path;
    if (n >= sizeof(d)) return;
    memcpy(d, path, n);
    d[n] = 0;
    if (!SD.exists(d)) SD.mkdir(d);
  }
}

// Data dei file da 5 minuti: "AAAA-MM-GG.csv"
static bool fileGiorno(const char* n) {
  return strlen(n) == 14 && isdigit((uint8_t)n[0]) && n[4] == '-' && n[7] == '-' && !strcmp(n + 10, ".csv");
}

static void aggiornaSpazio() {
  totB = SD.totalBytes();
  uint64_t used = SD.usedBytes();
  liberoB = totB > used ? totB - used : 0;
}

// Da quando c'è storico: il file da 5 minuti più vecchio e il mese più vecchio di medie orarie ed eventi
static void calcolaDal() {
  char g[12] = "", m[8] = "";
  auto mese = [&](const char* ym) { if (!m[0] || strncmp(ym, m, 7) < 0) { strncpy(m, ym, 7); m[7] = 0; } };
  File dati = SD.open(DIR_BASE "/dati");
  if (dati) {
    for (File d = dati.openNextFile(); d; d = dati.openNextFile()) {
      if (!d.isDirectory()) continue;
      for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const char* n = f.name();
        if (fileGiorno(n) && (!g[0] || strncmp(n, g, 10) < 0)) { strncpy(g, n, 10); g[10] = 0; }
        else if (!strncmp(n, "ore-", 4) && strlen(n) == 15) mese(n + 4);
      }
    }
  }
  File ev = SD.open(DIR_BASE "/eventi");
  if (ev) for (File f = ev.openNextFile(); f; f = ev.openNextFile()) if (strlen(f.name()) == 11 && isdigit((uint8_t)f.name()[0])) mese(f.name());
  strlcpy(dal, g, sizeof(dal));
  strlcpy(dalMese, m, sizeof(dalMese));
}

// Monta la microSD (SPI 20 MHz), crea /storico, legge spazio, data del primo dato, ultima copia delle automazioni e
// della copia del registro. Errore: resta smontata e si riprova più tardi.
static void monta() {
  provaAt = millis();
  primaProva = false;
  SD.end();
  SPI.begin(SD_CLK_PIN, SD_MISO_PIN, SD_MOSI_PIN, SD_CS_PIN);
  if (!SD.begin(SD_CS_PIN, SPI, 20000000, "/sd", 5, false) || SD.cardType() == CARD_NONE) {
    SD.end();
    strlcpy(errore, "nessuna scheda (o non FAT32)", sizeof(errore));
    return;
  }
  if (!SD.exists(DIR_BASE)) SD.mkdir(DIR_BASE);
  tipoScheda = SD.cardType();
  schedaB = SD.cardSize();
  aggiornaSpazio();
  calcolaDal();
  {
    Preferences p;
    p.begin("storico", true);
    String u = p.getString("scriptfile", "");
    p.end();
    const char* d = strrchr(u.c_str(), '/');
    ultimaCopia[0] = 0;
    if (d && SD.exists(u) && strlen(d + 1) >= strlen("automazioni-") + 19) {
      d += 1 + strlen("automazioni-");
      snprintf(ultimaCopia, sizeof(ultimaCopia), "%.10s %.2s:%.2s:%.2s", d, d + 11, d + 14, d + 17);
    }
  }
  {
    RegTesta t;
    copiaReg[0] = 0;
    if (leggiTestaReg(REG_PATH, t)) { dataTesto(copiaReg, sizeof(copiaReg), t.quando); copiaRegNodi = t.nodi; }
  }
  errore[0] = 0;
  montata = true;
  if (!usata) { usata = true; usataDaSalvare = true; }   // NVS da loop() (storicoPoll), non da questo task
  Serial.printf("microSD pronta: %.1f GB, liberi %.1f GB\n", totB / 1e9, liberoB / 1e9);
}

// Copia dello script: saltata se uguale all'ultima copiata (CRC in NVS) e quel file è ancora sulla scheda
static bool scriviScript(const Riga* r) {
  Preferences p;
  p.begin("storico", false);
  String ultimo = p.getString("scriptfile", "");
  if (p.getULong("scriptcrc", 0) == r->crc && ultimo.length() && SD.exists(ultimo)) { p.end(); return true; }
  ensureDirs(r->path);
  File f = SD.open(r->path, FILE_WRITE);
  bool ok = f && f.write((const uint8_t*)r->blob, r->blobLen) == r->blobLen;
  if (f) f.close();
  if (ok) {
    p.putULong("scriptcrc", r->crc);
    p.putString("scriptfile", r->path);
    // dal nome: /storico/script/automazioni-AAAA-MM-GG_HH-MM-SS.c
    const char* d = strrchr(r->path, '/') + 1 + strlen("automazioni-");
    if (strlen(d) >= 19) {
      char t[24];
      snprintf(t, sizeof(t), "%.10s %.2s:%.2s:%.2s", d, d + 11, d + 14, d + 17);
      strlcpy(ultimaCopia, t, sizeof(ultimaCopia));
      infoNuove = true;
    }
    Serial.printf("Automazioni della pagina copiate sulla microSD: %s\n", r->path);
  }
  p.end();
  return ok;
}

// Copia del registro: saltata se uguale all'ultima (CRC in NVS) e il file c'è ancora. Si scrive in un file
// temporaneo e poi si rinomina, tenendo la copia di prima (registro-prec.bin).
static bool scriviRegistro(const Riga* r) {
  Preferences p;
  p.begin("storico", false);
  if (p.getULong("regcrc", 0) == r->crc && SD.exists(REG_PATH)) { p.end(); return true; }
  ensureDirs(REG_TMP);
  File f = SD.open(REG_TMP, FILE_WRITE);
  bool ok = f && f.write((const uint8_t*)r->blob, r->blobLen) == r->blobLen;
  if (f) f.close();
  if (ok) {
    if (SD.exists(REG_PATH)) {
      if (SD.exists(REG_PREC)) SD.remove(REG_PREC);
      SD.rename(REG_PATH, REG_PREC);
    }
    ok = SD.rename(REG_TMP, REG_PATH);
  }
  if (ok) {
    p.putULong("regcrc", r->crc);
    const RegTesta* t = (const RegTesta*)r->blob;
    dataTesto(copiaReg, sizeof(copiaReg), t->quando);
    copiaRegNodi = t->nodi;
    infoNuove = true;
    Serial.printf("Registro dei dispositivi copiato sulla microSD (%u dispositivi)\n", t->nodi);
  }
  p.end();
  return ok;
}

// Cancellazione degli eventi scritti da `da` in poi (0 = tutti): i file dei mesi interessati si riscrivono senza
// quelle righe (le intestazioni restano), un file rimasto senza eventi si toglie.
static bool cancellaEventi(time_t da) {
  File dir = SD.open(DIR_BASE "/eventi");
  if (!dir) return true;  // niente eventi
  std::vector<String> nomi;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile())
    if (!f.isDirectory() && strlen(f.name()) == 11 && !strcmp(f.name() + 7, ".csv")) nomi.push_back(f.name());
  dir.close();
  uint32_t tolte = 0;
  bool ok = true;
  static char riga[400];
  for (const String& n : nomi) {
    String path = String(DIR_BASE "/eventi/") + n, tmp = path + ".tmp";
    if (da) {
      struct tm t = {};
      t.tm_year = n.substring(0, 4).toInt() - 1900;
      t.tm_mon = n.substring(5, 7).toInt();  // il mese dopo (0-11 + 1): fine del mese del file
      t.tm_mday = 1;
      t.tm_isdst = -1;
      if (mktime(&t) <= da) continue;        // mese tutto prima del limite
    }
    File in = SD.open(path);
    if (!in) continue;
    File out;
    if (da && !(out = SD.open(tmp, FILE_WRITE))) { in.close(); ok = false; continue; }
    uint32_t tenute = 0;
    while (in.available()) {
      size_t k = in.readBytesUntil('\n', riga, sizeof(riga) - 1);
      riga[k] = 0;
      struct tm t = {};
      bool evento = k >= 19 && sscanf(riga, "%4d-%2d-%2d %2d:%2d:%2d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour,
                                      &t.tm_min, &t.tm_sec) == 6;
      bool tieni = !evento;  // le intestazioni restano
      if (evento && da) {
        t.tm_year -= 1900;
        t.tm_mon -= 1;
        t.tm_isdst = -1;
        tieni = mktime(&t) < da;
      }
      if (evento) (tieni ? tenute : tolte)++;
      if (tieni && out) out.printf("%s\n", riga);
    }
    in.close();
    if (out) out.close();
    SD.remove(path);
    if (tenute) SD.rename(tmp, path);
    else if (out) SD.remove(tmp);
  }
  canRighe = tolte;
  Serial.printf("Storico: cancellati %u eventi\n", (unsigned)tolte);
  return ok;
}

static bool scrivi(const Riga* r) {
  if (r->op == OP_CANCELLA) return cancellaEventi((time_t)strtoll(r->text, nullptr, 10));
  if (r->op == OP_SCRIPT) return scriviScript(r);
  if (r->op == OP_REGISTRO) return scriviRegistro(r);
  bool nuovo = !SD.exists(r->path);
  if (nuovo) ensureDirs(r->path);
  File f = SD.open(r->path, r->op == OP_SCRIVI ? FILE_WRITE : FILE_APPEND);
  if (!f) return false;
  bool ok = true;
  if (r->hdr[0] && (nuovo || r->intest || r->op == OP_SCRIVI)) ok = f.print(r->hdr) && f.print("\n");
  if (ok && r->text[0]) ok = f.print(r->text) && f.print("\n");
  f.close();
  return ok;
}

// Poco spazio: via i giorni più vecchi (tutti i dispositivi), le medie orarie e gli eventi restano
static void pulisci() {
  for (int giro = 0; giro < 60 && totB && liberoB * 100 < totB * (giro ? LIBERO_OK_PCT : LIBERO_MIN_PCT); giro++) {
    char vecchio[16] = "";
    File dati = SD.open(DIR_BASE "/dati");
    if (!dati) return;
    for (File d = dati.openNextFile(); d; d = dati.openNextFile()) {
      if (d.isDirectory())
        for (File f = d.openNextFile(); f; f = d.openNextFile())
          if (fileGiorno(f.name()) && (!vecchio[0] || strcmp(f.name(), vecchio) < 0)) strlcpy(vecchio, f.name(), sizeof(vecchio));
    }
    if (!vecchio[0]) return;
    dati.rewindDirectory();
    int tolti = 0;
    for (File d = dati.openNextFile(); d; d = dati.openNextFile()) {
      if (!d.isDirectory()) continue;
      String p = String(DIR_BASE "/dati/") + d.name() + "/" + vecchio;
      if (SD.exists(p) && SD.remove(p)) tolti++;
    }
    Serial.printf("microSD quasi piena: cancellate le misure del %.10s (%d file)\n", vecchio, tolti);
    aggiornaSpazio();
    if (!tolti) return;
  }
}

static void taskScrittura(void*) {
  uint32_t spazioAt = 0;
  for (;;) {
    if (!montata && (primaProva || millis() - provaAt > MONTA_OGNI_MS)) monta();
    Riga* r = nullptr;
    if (xQueueReceive(coda, &r, pdMS_TO_TICKS(1000)) == pdTRUE) {
      if (montata && scrivi(r)) {
        scritte++;
      } else {
        persi++;
        if (r->op == OP_SCRIPT) copiaFallita = true;
        if (r->op == OP_REGISTRO) regFallita = true;
        if (montata) {  // scheda tolta o rovinata: si rimonta più tardi
          montata = false;
          strlcpy(errore, "errore di scrittura (scheda tolta?)", sizeof(errore));
          provaAt = millis();
        }
      }
      if (r->op == OP_CANCELLA) {
        canAttiva = false;
        canFatte++;
        calcolaDal();
        infoNuove = true;   // la pagina riceve lo stato nuovo (evento "sd")
      }
      free(r->blob);
      free(r);
    }
    if (montata && millis() - spazioAt > SPAZIO_OGNI_MS) {
      spazioAt = millis();
      aggiornaSpazio();
      pulisci();
      calcolaDal();
      infoNuove = true;
    }
  }
}

static void accoda(Op op, const char* path, const char* hdr, const char* text, bool intest = false) {
  Riga* r = (Riga*)ps_malloc(sizeof(Riga));
  if (!r) { persi++; return; }
  r->op = op;
  r->intest = intest;
  strlcpy(r->path, path, sizeof(r->path));
  strlcpy(r->hdr, hdr ? hdr : "", sizeof(r->hdr));
  strlcpy(r->text, text ? text : "", sizeof(r->text));
  r->blob = nullptr;
  if (xQueueSend(coda, &r, 0) != pdTRUE) { free(r); persi++; }
}

// ============================================================
// Testi
// ============================================================
static void num(char* out, size_t n, float v, int dec) {
  snprintf(out, n, "%.*f", dec, v);
  for (char* p = out; *p; p++) if (*p == '.') *p = ',';
}

// ";" e a capo non possono stare dentro un campo
static void campo(char* out, size_t n, const char* s) {
  size_t k = 0;
  for (; s && *s && k + 1 < n; s++) out[k++] = *s == ';' ? ',' : (*s == '\n' || *s == '\r') ? ' ' : *s;
  out[k] = 0;
}

static void macDir(char* out, size_t n, const uint8_t* mac) {
  snprintf(out, n, DIR_BASE "/dati/%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static const char* colKey(int k) { return k == BIT_BATT ? "batt" : measKey(k); }
static int colDec(int k) {
  return k == BIT_BATT || k == M_TEMP || k == M_TEMP2 || k == M_ENERGY || k == M_CURRENT ? 2 : k == M_CO2 ? 0 : 1;
}

// Valore della colonna k per il nodo i, NAN se non c'è
static float colVal(int i, int k) {
  if (k == BIT_BATT) return rt[i].batt_mV ? rt[i].batt_mV / 1000.0f : NAN;
  return nodeMeasure(i, k);
}

// ============================================================
// Eventi
// ============================================================
static const char* const TIPI[] = {"avvio", "avviso", "errore", "batteria", "online", "offline", "movimento", "aperto", "chiuso", "stampa"};

static struct Attesa { uint32_t ms; EvTipo tipo; uint16_t id; char nome[NAME_LEN]; char testo[150]; } attesa[MAX_ATTESA];
static int nAttesa = 0;

static void scriviEvento(time_t quando, EvTipo tipo, uint16_t id, const char* nome, const char* testo) {
  struct tm t;
  localtime_r(&quando, &t);
  char data[24], path[40], n[NAME_LEN], tx[150], riga[240];
  strftime(data, sizeof(data), "%Y-%m-%d %H:%M:%S", &t);
  strftime(path, sizeof(path), DIR_BASE "/eventi/%Y-%m.csv", &t);
  campo(n, sizeof(n), nome);
  campo(tx, sizeof(tx), testo);
  char ids[8] = "";
  if (id) snprintf(ids, sizeof(ids), "%u", id);
  snprintf(riga, sizeof(riga), "%s;%s;%s;%s;%s", data, TIPI[tipo], ids, n, tx);
  accoda(OP_APPEND, path, "data;tipo;id;nome;testo", riga);
  uiEvento(data, TIPI[tipo], id, n, tx);
  telegramEvento(TIPI[tipo], id, n, tx);
}

void storicoEvento(EvTipo tipo, int i, const char* testo) {
  uint16_t id = i >= 0 ? nodes[i].id : 0;
  const char* nome = i >= 0 ? nodes[i].name : "";
  if (casaOraValida()) { scriviEvento(time(nullptr), tipo, id, nome, testo); return; }
  if (nAttesa >= MAX_ATTESA) return;   // prima dell'ora: si tengono i primi (di solito l'avvio)
  Attesa& a = attesa[nAttesa++];
  a.ms = millis();
  a.tipo = tipo;
  a.id = id;
  strlcpy(a.nome, nome, sizeof(a.nome));
  strlcpy(a.testo, testo ? testo : "", sizeof(a.testo));
}

// ============================================================
// Misure
// ============================================================
struct Acc { float mn, mx, sum; uint16_t n; };
struct NodoSt {
  uint8_t  mac[6];
  bool     usato;
  uint16_t cols;          // colonne dell'ultima intestazione scritta nel file del giorno
  char     giorno[12];    // file del giorno a cui si riferisce cols
  uint16_t colsOre;       // lo stesso per il file delle medie orarie
  char     meseOre[8];
  Acc      acc[N_COL];    // ora in corso
  bool     nome;          // nome.txt scritto da questo avvio
  char     nomeScritto[NAME_LEN];
};
static NodoSt* st;        // MAX_PEERS posti, in PSRAM

static void statoNodo(int i) {
  NodoSt& s = st[i];
  if (s.usato && !memcmp(s.mac, nodes[i].mac, 6)) return;
  memset(&s, 0, sizeof(s));
  memcpy(s.mac, nodes[i].mac, 6);
  s.usato = true;
}

static uint16_t colonne(int i) {
  uint16_t c = 0;
  for (int k = 1; k < N_COL; k++) if (!isnan(colVal(i, k))) c |= 1 << k;
  return c;
}

// Campione dei 5 minuti: per ogni dispositivo online con misure una riga "ora;valori" nel file del giorno
// (intestazione quando cambiano le colonne o il giorno) e i valori accumulati per le medie orarie.
// nome.txt aggiornato quando cambia il nome, per chi legge la scheda dal PC.
static void campione(const struct tm& t) {
  char giorno[12], ora[8];
  strftime(giorno, sizeof(giorno), "%Y-%m-%d", &t);
  strftime(ora, sizeof(ora), "%H:%M", &t);
  for (int i = 0; i < MAX_PEERS; i++) {
    if (!nodes[i].id || !rt[i].online) continue;
    uint16_t c = colonne(i);
    if (!c) continue;
    statoNodo(i);
    NodoSt& s = st[i];
    char dir[40], path[64], hdr[160] = "ora", riga[220];
    macDir(dir, sizeof(dir), nodes[i].mac);
    if (!s.nome || strcmp(s.nomeScritto, nodes[i].name)) {   // per chi guarda la scheda dal PC
      snprintf(path, sizeof(path), "%s/nome.txt", dir);
      accoda(OP_SCRIVI, path, nodes[i].name, "");
      s.nome = true;
      strlcpy(s.nomeScritto, nodes[i].name, sizeof(s.nomeScritto));
    }
    strlcpy(riga, ora, sizeof(riga));
    for (int k = 1; k < N_COL; k++) {
      if (!(c & (1 << k))) continue;
      float v = colVal(i, k);
      char tv[16];
      num(tv, sizeof(tv), v, colDec(k));
      strlcat(hdr, ";", sizeof(hdr));
      strlcat(hdr, colKey(k), sizeof(hdr));
      strlcat(riga, ";", sizeof(riga));
      strlcat(riga, tv, sizeof(riga));
      Acc& a = s.acc[k];
      if (!a.n) { a.mn = a.mx = v; a.sum = 0; }
      a.mn = min(a.mn, v);
      a.mx = max(a.mx, v);
      a.sum += v;
      a.n++;
    }
    bool intest = c != s.cols || strcmp(giorno, s.giorno);
    s.cols = c;
    strlcpy(s.giorno, giorno, sizeof(s.giorno));
    snprintf(path, sizeof(path), "%s/%s.csv", dir, giorno);
    accoda(OP_APPEND, path, hdr, riga, intest);
  }
}

// Medie dell'ora appena finita (t = un istante di quell'ora)
static void chiudiOra(const struct tm& t) {
  char data[12], mese[8];
  strftime(data, sizeof(data), "%Y-%m-%d", &t);
  strftime(mese, sizeof(mese), "%Y-%m", &t);
  for (int i = 0; i < MAX_PEERS; i++) {
    NodoSt& s = st[i];
    if (!s.usato || !nodes[i].id || memcmp(s.mac, nodes[i].mac, 6)) continue;
    uint16_t c = 0;
    for (int k = 1; k < N_COL; k++) if (s.acc[k].n) c |= 1 << k;
    if (!c) continue;
    char hdr[560] = "data;ora", riga[560];
    snprintf(riga, sizeof(riga), "%s;%02d", data, t.tm_hour);
    for (int k = 1; k < N_COL; k++) {
      if (!(c & (1 << k))) continue;
      const Acc& a = s.acc[k];
      char mn[16], md[16], mx[16], h[48], v[52];
      num(mn, sizeof(mn), a.mn, colDec(k));
      num(md, sizeof(md), a.sum / a.n, colDec(k));
      num(mx, sizeof(mx), a.mx, colDec(k));
      snprintf(h, sizeof(h), ";%s_min;%s_med;%s_max", colKey(k), colKey(k), colKey(k));
      snprintf(v, sizeof(v), ";%s;%s;%s", mn, md, mx);
      strlcat(hdr, h, sizeof(hdr));
      strlcat(riga, v, sizeof(riga));
    }
    bool intest = c != s.colsOre || strcmp(mese, s.meseOre);
    s.colsOre = c;
    strlcpy(s.meseOre, mese, sizeof(s.meseOre));
    char dir[40], path[64];
    macDir(dir, sizeof(dir), nodes[i].mac);
    snprintf(path, sizeof(path), "%s/ore-%s.csv", dir, mese);
    accoda(OP_APPEND, path, hdr, riga, intest);
    memset(s.acc, 0, sizeof(s.acc));
  }
}

// ============================================================
// Copia di sicurezza delle automazioni della pagina
// ============================================================
// Lo script vero resta in LittleFS (la scheda può mancare): qui solo una copia per ogni versione salvata,
// in /storico/script/automazioni-AAAA-MM-GG_HH-MM-SS.c. Si fa dopo ogni "Salva e attiva", all'avvio e quando la
// scheda viene (ri)montata, ma solo se il testo è cambiato dall'ultima copia (o quella copia non c'è più).
static bool copiaDaFare = true;

void storicoCopiaScript() { copiaDaFare = true; }

static void copiaScript() {
  if (!LittleFS.exists(SCRIPT_PATH)) { copiaDaFare = false; return; }
  String s = scriptSource();
  Riga* r = (Riga*)ps_malloc(sizeof(Riga));
  char* b = (char*)ps_malloc(s.length() + 1);
  if (!r || !b) { free(r); free(b); return; }   // si riprova al giro dopo
  memcpy(b, s.c_str(), s.length() + 1);
  memset(r, 0, sizeof(*r));
  r->op = OP_SCRIPT;
  r->blob = b;
  r->blobLen = s.length();
  r->crc = crc32_le(0, (const uint8_t*)b, s.length());
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  strftime(r->path, sizeof(r->path), DIR_SCRIPT "/automazioni-%Y-%m-%d_%H-%M-%S.c", &t);
  if (xQueueSend(coda, &r, 0) != pdTRUE) { free(b); free(r); return; }
  copiaDaFare = false;
}

// ============================================================
// Copia di sicurezza del registro dei dispositivi (nomi, stanze, chiavi, MAC della radio)
// ============================================================
// Con la copia, un ESP rete nuovo (o azzerato) riprende tutti i dispositivi senza riabbinarli: Impostazioni →
// Sistema → Storico → "Ripristina i dispositivi". Si rifà a ogni modifica del registro e quando la scheda viene
// messa. Contiene le chiavi dei nodi in chiaro (scelta dell'utente): la microSD va tenuta come una chiave di casa;
// /storico/file non la serve.
static bool regDaFare = true;

void storicoCopiaRegistro() { regDaFare = true; }

static void copiaRegistro() {
  if (!registroSalvato()) { regDaFare = false; return; }   // ESP rete nuovo: la copia sulla scheda serve a ripristinarlo
  size_t len = sizeof(RegTesta) + sizeof(nodes);
  Riga* r = (Riga*)ps_malloc(sizeof(Riga));
  char* b = (char*)ps_malloc(len);
  if (!r || !b) { free(r); free(b); return; }   // si riprova al giro dopo
  RegTesta t = {};
  memcpy(t.magic, REG_MAGIC, 8);
  t.nodeSize = sizeof(Node);
  t.maxPeers = MAX_PEERS;
  t.quando = time(nullptr);
  t.haMac = radioMacGet(t.radioMac, &t.radioSeq);
  for (int i = 0; i < MAX_PEERS; i++) if (nodes[i].id) t.nodi++;
  t.crc = crc32_le(0, (const uint8_t*)nodes, sizeof(nodes));
  memcpy(b, &t, sizeof(t));
  memcpy(b + sizeof(t), nodes, sizeof(nodes));
  memset(r, 0, sizeof(*r));
  r->op = OP_REGISTRO;
  r->blob = b;
  r->blobLen = len;
  r->crc = crc32_le(crc32_le(t.crc, t.radioMac, 7), (const uint8_t*)&t.radioSeq, 4);   // per non riscrivere una copia uguale
  strlcpy(r->path, REG_PATH, sizeof(r->path));
  if (xQueueSend(coda, &r, 0) != pdTRUE) { free(b); free(r); return; }
  regDaFare = false;
}

bool storicoRipristinaRegistro(String& err) {
  if (!montata) { err = "microSD non disponibile"; return false; }
  RegTesta t;
  if (!leggiTestaReg(REG_PATH, t)) { err = "nessuna copia valida dei dispositivi sulla microSD"; return false; }
  Node* buf = (Node*)ps_malloc(sizeof(nodes));
  if (!buf) { err = "memoria insufficiente"; return false; }
  File f = SD.open(REG_PATH, FILE_READ);
  bool ok = f && f.seek(sizeof(t)) && f.read((uint8_t*)buf, sizeof(nodes)) == sizeof(nodes) &&
            crc32_le(0, (const uint8_t*)buf, sizeof(nodes)) == t.crc;
  if (f) f.close();
  if (!ok) { free(buf); err = "copia dei dispositivi rovinata"; return false; }
  registroSostituisci(buf, t.haMac ? t.radioMac : nullptr, t.radioSeq);
  free(buf);
  char data[24];
  dataTesto(data, sizeof(data), t.quando);
  notify(false, "Dispositivi ripristinati dalla microSD (%u, copia del %s): mi riavvio", t.nodi, data);
  storicoMotivoRiavvio("dispositivi ripristinati dalla microSD");
  return true;
}

// ============================================================
// In NVS: il riavvio con il watchdog RTC (riavvio.h) azzera anche la memoria RTC
void storicoMotivoRiavvio(const char* m) {
  Preferences p;
  p.begin("storico", false);
  p.putString("motivo", m);
  p.end();
}

bool storicoGuasta() { return usata && !montata && nonMontataDa && millis() - nonMontataDa >= GUASTA_DOPO_MS; }

void storicoDimentica() {
  usata = false;
  Preferences p;
  p.begin("storico", false);
  p.putBool("usata", false);
  p.end();
  infoNuove = true;
}

void storicoBegin() {
  {
    Preferences p;
    p.begin("storico", true);
    usata = p.getBool("usata", false);
    p.end();
  }
  nonMontataDa = millis() ? millis() : 1;
  st = (NodoSt*)ps_calloc(MAX_PEERS, sizeof(NodoSt));
  if (!st) st = (NodoSt*)calloc(MAX_PEERS, sizeof(NodoSt));
  coda = xQueueCreate(CODA_LEN, sizeof(Riga*));
  xTaskCreatePinnedToCore(taskScrittura, "storico", 6144, nullptr, 1, nullptr, 0);
  static const char* why[] = {"sconosciuto", "accensione", "pin esterno", "software", "errore (panic)",
                              "watchdog interrupt", "watchdog task", "watchdog", "deep sleep", "calo di tensione", "SDIO"};
  int r = esp_reset_reason();
  Preferences p;
  p.begin("storico", false);
  String voluto = p.getString("motivo", "");
  if (voluto.length()) p.remove("motivo");
  p.end();
  // riavvio voluto, se il chip non dice altro (un crash o un calo di tensione nei 2 s prima del riavvio vincono)
  if (voluto.length() && (r == ESP_RST_POWERON || r == ESP_RST_SW || r == ESP_RST_WDT || r == ESP_RST_UNKNOWN))
    storicoEvento(EV_AVVIO, -1, voluto.c_str());
  else
    storicoEvento(EV_AVVIO, -1, r >= 0 && r < (int)(sizeof(why) / sizeof(*why)) ? why[r] : "altro");
}

void storicoPoll() {
  static uint32_t last = 0;
  static bool eraMontata = false, eraMontataReg = false;
  if (millis() - last < 1000) return;
  last = millis();

  if (montata && !eraMontata) copiaDaFare = true;   // scheda appena messa: forse è nuova
  if (usataDaSalvare) {
    usataDaSalvare = false;
    Preferences p;
    p.begin("storico", false);
    p.putBool("usata", true);
    p.end();
  }
  if (montata) nonMontataDa = 0;
  else if (!nonMontataDa) nonMontataDa = millis() ? millis() : 1;
  static bool eraGuasta = false;
  bool guasta = storicoGuasta();
  if (guasta != eraGuasta) {
    eraGuasta = guasta;
    infoNuove = true;
    if (guasta) notify(true, "microSD dell'ESP rete non funzionante (%s): lo storico non viene salvato", errore[0] ? errore : "non risponde");
    else if (montata) notify(false, "microSD dell'ESP rete di nuovo funzionante");
  }
  if (montata != eraMontata || infoNuove) { eraMontata = montata; infoNuove = false; uiSd(); }
  if (copiaFallita) { copiaFallita = false; copiaDaFare = true; }
  if (!casaOraValida()) return;
  if (copiaDaFare && montata) copiaScript();
  if (montata && !eraMontataReg) regDaFare = true;
  eraMontataReg = montata;
  if (regFallita) { regFallita = false; regDaFare = true; }
  if (regDaFare && montata) copiaRegistro();

  time_t now = time(nullptr);
  for (int k = 0; k < nAttesa; k++) {   // eventi arrivati prima dell'ora
    const Attesa& a = attesa[k];
    scriviEvento(now - (millis() - a.ms) / 1000, a.tipo, a.id, a.nome, a.testo);
  }
  nAttesa = 0;

  struct tm t;
  localtime_r(&now, &t);
  static int oraAcc = -1;                 // ora (0-23) a cui si riferiscono le medie in corso
  static time_t istanteAcc = 0;
  if (oraAcc >= 0 && t.tm_hour != oraAcc) {
    struct tm ta;
    localtime_r(&istanteAcc, &ta);
    chiudiOra(ta);
  }
  if (oraAcc != t.tm_hour) { oraAcc = t.tm_hour; istanteAcc = now; }

  static int ultimoMin = -1;
  if (t.tm_min % CAMPIONE_MIN == 0 && t.tm_min != ultimoMin) campione(t);
  ultimoMin = t.tm_min;
}

bool storicoSdPronta() { return montata; }

bool storicoCancellaEventi(const char* periodo, String& err) {
  if (!montata) { err = "microSD non disponibile"; return false; }
  if (canAttiva) { err = "Cancellazione già in corso"; return false; }
  time_t now = time(nullptr), da = 0;
  if (strcmp(periodo, "tutto")) {
    if (!casaOraValida()) { err = "ora non ancora sincronizzata"; return false; }
    if (!strcmp(periodo, "ora")) da = now - 3600;
    else if (!strcmp(periodo, "settimana")) da = now - 7 * 86400;
    else if (!strcmp(periodo, "oggi")) {
      struct tm t;
      localtime_r(&now, &t);
      t.tm_hour = t.tm_min = t.tm_sec = 0;
      t.tm_isdst = -1;
      da = mktime(&t);
    } else { err = "periodo non valido"; return false; }
  }
  char lim[24];
  snprintf(lim, sizeof(lim), "%lld", (long long)da);
  canAttiva = true;
  infoNuove = true;
  accoda(OP_CANCELLA, "", "", lim);
  return true;
}

void storicoJson(JsonObject o) {
  o["ok"] = (bool)montata;
  o["usata"] = usata;
  if (storicoGuasta()) o["guasta"] = true;
  if (montata) {
    static const char* tipi[] = {"nessuna", "MMC", "SD", "SDHC/SDXC"};
    o["tipo"] = tipoScheda < 4 ? tipi[tipoScheda] : "?";
    o["schedaMb"] = (uint32_t)(schedaB / 1000000);
    o["mb"] = (uint32_t)(totB / 1000000);
    o["liberiMb"] = (uint32_t)(liberoB / 1000000);
    if (dal[0]) o["dal"] = dal;              // dati da 5 minuti
    if (dalMese[0]) o["dalMese"] = dalMese;  // medie orarie ed eventi
    if (ultimaCopia[0]) o["copiaScript"] = ultimaCopia;  // ultima copia delle automazioni della pagina
    if (copiaReg[0]) { o["copiaReg"] = (const char*)copiaReg; o["copiaRegNodi"] = copiaRegNodi; }  // copia del registro
  } else if (errore[0]) {
    o["errore"] = errore;
  }
  o["scritte"] = scritte;
  o["persi"] = persi;
  JsonObject c = o["cancella"].to<JsonObject>();   // cancellazione degli eventi dalla pagina
  c["attiva"] = (bool)canAttiva;
  c["righe"] = (uint32_t)canRighe;
  c["fatte"] = (uint32_t)canFatte;
}

void storicoPrint() {
  if (montata) Serial.printf("microSD %s da %.1f GB: spazio %.2f GB, liberi %.2f GB; storico dal %s (5 minuti dal %s); "
                             "righe scritte %u, perse %u; ultima copia delle automazioni: %s\n", tipoScheda == CARD_SDHC ? "SDHC/SDXC" : tipoScheda == CARD_SD ? "SD" : "MMC",
                             schedaB / 1e9, totB / 1e9, liberoB / 1e9, dalMese[0] ? dalMese : "-", dal[0] ? dal : "-", scritte, persi,
                             ultimaCopia[0] ? ultimaCopia : "nessuna");
  else Serial.printf("microSD: non disponibile (%s); righe perse %u. Collegamenti: CS %d, MOSI %d, CLK %d, MISO %d, 3V3, GND\n",
                     errore[0] ? errore : "in prova", persi, SD_CS_PIN, SD_MOSI_PIN, SD_CLK_PIN, SD_MISO_PIN);
}
