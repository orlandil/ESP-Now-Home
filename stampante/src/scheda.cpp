// microSD (vedi scheda.h).
#include "scheda.h"
#include <SD.h>
#include <SPI.h>
#include <dirent.h>
#include <sys/stat.h>

#define PUNTO_MONTAGGIO "/sd"
#define RIPROVA_MS      30000UL
#define CONTROLLO_MS    5000UL      // ogni quanto si controlla che la scheda ci sia ancora
#define SD_HZ           10000000    // 20 MHz sui cavetti Dupont dava errori di scrittura

static SPIClass spi(FSPI);
static InfoScheda info;
static bool montata = false;
static unsigned long ultimoTentativo = 0, ultimoControllo = 0;
static volatile uint32_t versione = 1;
static volatile bool daRicalcolare = false;
static const char *guasto = nullptr;     // impostato anche dal task di AsyncTCP

static void ricalcola() {
  uint64_t tot = SD.totalBytes(), usati = SD.usedBytes();
  info.liberiMb = (uint32_t)((tot - usati) / (1024 * 1024));
}

static void monta() {
  ultimoTentativo = millis();
  SD.end();
  if (!SD.begin(SD_PIN_CS, spi, SD_HZ, PUNTO_MONTAGGIO, 5, false)) {
    // dopo un begin() fallito il driver non dice se manca la scheda o il FAT32
    info.errore = "nessuna scheda, o non formattata FAT32";
    info.ok = false;
    return;
  }
  uint8_t t = SD.cardType();
  if (t == CARD_NONE) {
    info.errore = "nessuna scheda (o non risponde)";
    SD.end();
    return;
  }
  info.tipo = t == CARD_SDHC ? "SDHC" : t == CARD_SD ? "SDSC" : t == CARD_MMC ? "MMC" : "?";
  info.mb = (uint32_t)(SD.cardSize() / (1024 * 1024));
  // prova di scrittura: una scheda protetta o rovinata si monta ma non scrive
  File f = SD.open("/.prova", FILE_WRITE);
  bool scrive = f && f.print("ok") == 2;
  if (f) f.close();
  SD.remove("/.prova");
  if (!scrive) {
    info.errore = "non scrive (rovinata o protetta)";
    SD.end();
    return;
  }
  if (!SD.exists("/parametri")) SD.mkdir("/parametri");
  montata = true;
  info.ok = true;
  info.errore = "";
  ricalcola();
  versione++;
}

void schedaAvvia() {
  spi.begin(SD_PIN_CLK, SD_PIN_MISO, SD_PIN_MOSI, SD_PIN_CS);
  monta();
}

void schedaPoll() {
  unsigned long ora = millis();
  if (guasto) {
    info.errore = guasto;
    guasto = nullptr;
    info.ok = false;
    montata = false;
    SD.end();
    ultimoTentativo = ora;
    versione++;
  }
  if (!montata) {
    if (ora - ultimoTentativo >= RIPROVA_MS) monta();
    return;
  }
  // la scheda tolta a caldo: il driver se ne accorge solo provando a leggere
  if (ora - ultimoControllo >= CONTROLLO_MS) {
    ultimoControllo = ora;
    File r = SD.open("/");
    bool c = (bool)r;
    if (r) r.close();
    if (!c) schedaGuasta("scheda tolta o non risponde");
  }
  if (daRicalcolare) {
    daRicalcolare = false;
    ricalcola();
  }
}

const InfoScheda &scheda() { return info; }
fs::FS &schedaFs() { return SD; }
uint32_t schedaVersione() { return versione; }

void schedaCambiata() {
  versione++;
  daRicalcolare = true;
}

void schedaGuasta(const char *perche) { guasto = perche; }

static bool estensioneGcode(const String &n) {
  String l = n;
  l.toLowerCase();
  return l.endsWith(".gcode") || l.endsWith(".gco") || l.endsWith(".g");
}

String schedaNomeValido(const String &nome) {
  String n = nome;
  int b = max(n.lastIndexOf('/'), n.lastIndexOf('\\'));
  if (b >= 0) n = n.substring(b + 1);
  n.trim();
  String r;
  for (size_t i = 0; i < n.length(); i++) {
    char c = n[i];
    if ((uint8_t)c < 32 || strchr("/\\:*?\"<>|", c)) c = '_';
    r += c;
  }
  if (!r.length() || r[0] == '.' || r.length() > 80 || !estensioneGcode(r)) return "";
  return r;
}

// opendir/readdir + stat: openNextFile() di Arduino apre ogni file solo per elencarlo (lento)
int schedaElenco(VoceFile *out, int max) {
  if (!montata) return 0;
  DIR *d = opendir(PUNTO_MONTAGGIO "/");
  if (!d) return 0;
  int n = 0;
  struct dirent *e;
  while ((e = readdir(d)) && n < max) {
    if (e->d_type == DT_DIR || e->d_name[0] == '.') continue;
    String nome(e->d_name);
    if (!estensioneGcode(nome)) continue;
    struct stat s;
    String p = String(PUNTO_MONTAGGIO "/") + nome;
    if (stat(p.c_str(), &s)) continue;
    out[n].nome = nome;
    out[n].byte = s.st_size;
    out[n].data = s.st_mtime > 1600000000 ? s.st_mtime : 0;
    n++;
  }
  closedir(d);
  // dal più recente (senza data: in fondo, per nome)
  for (int i = 1; i < n; i++) {
    VoceFile v = out[i];
    int j = i - 1;
    while (j >= 0 && (out[j].data < v.data || (out[j].data == v.data && out[j].nome > v.nome))) {
      out[j + 1] = out[j];
      j--;
    }
    out[j + 1] = v;
  }
  return n;
}
