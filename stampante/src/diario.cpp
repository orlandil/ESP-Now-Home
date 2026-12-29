// Diario della rete (vedi diario.h).
#include "diario.h"
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <esp_attr.h>
#include "scheda.h"

#define D_RIGHE 40
#define D_LUNGA 72
#define D_MAGIC 0x44524931u
#define D_FILE "/sd/rete.log"
#define D_VECCHIO "/sd/rete.old.log"
#define D_MAX_FILE (256 * 1024)

struct RigaDiario {
  uint32_t n;       // numero progressivo (0 = vuota)
  uint32_t sec;     // secondi da quando è accesa
  int64_t epoca;    // ora di casa, 0 = non ancora nota
  char t[D_LUNGA];
};
struct Diario {
  uint32_t magic, prossima, scritta;   // scritta = ultima riga già sul file
  RigaDiario r[D_RIGHE];
};
RTC_NOINIT_ATTR static Diario D;
static portMUX_TYPE dMux = portMUX_INITIALIZER_UNLOCKED;
static unsigned long ultimoFile = 0;

static void formatta(const RigaDiario &r, char *out, size_t n) {
  char quando[24] = "";
  if (r.epoca > 1700000000) {
    time_t e = (time_t)r.epoca;
    struct tm tm;
    localtime_r(&e, &tm);
    strftime(quando, sizeof(quando), "%Y-%m-%d %H:%M:%S ", &tm);
  }
  snprintf(out, n, "%s[%lu s] %s", quando, (unsigned long)r.sec, r.t);
}

void diario(const char *fmt, ...) {
  char t[D_LUNGA];
  va_list a;
  va_start(a, fmt);
  vsnprintf(t, sizeof(t), fmt, a);
  va_end(a);
  time_t e = time(nullptr);
  portENTER_CRITICAL(&dMux);
  uint32_t n = ++D.prossima;
  RigaDiario &r = D.r[n % D_RIGHE];
  r.n = n;
  r.sec = millis() / 1000;
  r.epoca = e;
  memcpy(r.t, t, sizeof(r.t));
  portEXIT_CRITICAL(&dMux);
}

void diarioAvvia(const char *motivoAvvio) {
  if (D.magic != D_MAGIC || D.scritta > D.prossima) {
    memset(&D, 0, sizeof(D));
    D.magic = D_MAGIC;
  }
  diario("--- accesa: %s", motivoAvvio);
}

// Le righe nuove in coda al file (righe perse se ne sono arrivate più di D_RIGHE in 30 s: si scrive quante)
static void suFile() {
  if (!scheda().ok) return;
  uint32_t fino = D.prossima;
  if (D.scritta == fino) return;
  struct stat st;
  if (stat(D_FILE, &st) == 0 && st.st_size > D_MAX_FILE) {
    remove(D_VECCHIO);
    rename(D_FILE, D_VECCHIO);
  }
  FILE *f = fopen(D_FILE, "a");
  if (!f) return;
  uint32_t da = D.scritta + 1;
  if (fino - D.scritta > D_RIGHE) {
    fprintf(f, "(%lu righe perse)\n", (unsigned long)(fino - D.scritta - D_RIGHE));
    da = fino - D_RIGHE + 1;
  }
  char riga[D_LUNGA + 48];
  for (uint32_t n = da; n <= fino; n++) {
    RigaDiario r;
    portENTER_CRITICAL(&dMux);
    r = D.r[n % D_RIGHE];
    portEXIT_CRITICAL(&dMux);
    if (r.n != n) continue;
    formatta(r, riga, sizeof(riga));
    fprintf(f, "%s\n", riga);
  }
  fclose(f);
  D.scritta = fino;
}

void diarioPoll() {
  if (millis() - ultimoFile < 30000) return;
  ultimoFile = millis();
  suFile();
}

String diarioTesto() {
  String s;
  char riga[D_LUNGA + 48];
  uint32_t fino = D.prossima, da = fino > D_RIGHE ? fino - D_RIGHE + 1 : 1;
  for (uint32_t n = da; n <= fino; n++) {
    RigaDiario r;
    portENTER_CRITICAL(&dMux);
    r = D.r[n % D_RIGHE];
    portEXIT_CRITICAL(&dMux);
    if (r.n != n) continue;
    formatta(r, riga, sizeof(riga));
    s += riga;
    s += '\n';
  }
  return s;
}
