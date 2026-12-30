// Mappa del piatto (vedi mappa.h).
#include "mappa.h"
#include <Preferences.h>

#define MAPPA_PASSO   5.0f
#define MAPPA_ORIGINE -10.0f
#define MAPPA_N       50          // 50 × 5 mm = da -10 a 240 mm
#define MAPPA_BASSO   2.0f        // fino a qui (Z del filo) è "basso": l'ugello ci passa accanto
#define MARGINE_UGELLO 5.0f       // intorno alla striscia: niente filo, neanche basso
// Intorno alla striscia niente pezzi alti: il corpo della testa sporge 30 mm dall'ugello su ogni lato; il
// rettangolo copre tutto il percorso (dove scende, la striscia, dove finisce)
// (in coordinate del piatto: X- = sinistra, X+ = destra, Y- = davanti, verso chi guarda, Y+ = dietro)
#define TESTA_SINISTRA 30.0f
#define TESTA_DESTRA   30.0f
#define TESTA_DAVANTI  30.0f
#define TESTA_DIETRO   30.0f
#define PIATTO_MIN    0.0f        // zona dove si può tirare una striscia (Ender 3 V3 SE, 220 × 220)
#define PIATTO_MAX    220.0f
#define BORDO_X       -2.2f       // bordo sinistro fuori dal piano di stampa (dove lo slicer tira la sua linea)

static uint8_t q[MAPPA_N * MAPPA_N / 4];   // 2 bit per quadretto
static bool nota = false;                  // false = non si sa cosa c'è sul piatto
static bool cambiata = false;

static int cella(float v) { return (int)floorf((v - MAPPA_ORIGINE) / MAPPA_PASSO); }

static uint8_t leggi(int cx, int cy) {
  if (cx < 0 || cy < 0 || cx >= MAPPA_N || cy >= MAPPA_N) return 0;   // fuori dal piatto non si stampa
  int i = cy * MAPPA_N + cx;
  return (q[i >> 2] >> ((i & 3) * 2)) & 3;
}

static void alza(int cx, int cy, uint8_t v) {
  if (cx < 0 || cy < 0 || cx >= MAPPA_N || cy >= MAPPA_N) return;
  if (leggi(cx, cy) >= v) return;
  int i = cy * MAPPA_N + cx;
  int sh = (i & 3) * 2;
  q[i >> 2] = (q[i >> 2] & ~(3 << sh)) | (v << sh);
  cambiata = true;
}

void mappaAzzera() {
  memset(q, 0, sizeof(q));
  nota = true;
  cambiata = true;
}

void mappaSegna(float ax, float ay, float bx, float by, float z) {
  if (isnan(ax) || isnan(ay) || isnan(bx) || isnan(by)) return;
  uint8_t v = !isnan(z) && z <= MAPPA_BASSO ? 1 : 2;
  float dx = bx - ax, dy = by - ay;
  float l = sqrtf(dx * dx + dy * dy);
  int passi = (int)(l / (MAPPA_PASSO / 2)) + 1;
  for (int k = 0; k <= passi; k++) {
    float t = (float)k / passi;
    alza(cella(ax + dx * t), cella(ay + dy * t), v);
  }
}

// Nel rettangolo intorno alla striscia (margini: sinistra, destra, davanti, dietro) nessun quadretto supera "massimo"?
static bool libero(float x0, float y0, float x1, float y1, float ms, float md, float mv, float mt, uint8_t massimo) {
  int ax = cella(min(x0, x1) - ms), bx = cella(max(x0, x1) + md);
  int ay = cella(min(y0, y1) - mv), by = cella(max(y0, y1) + mt);
  for (int cy = ay; cy <= by; cy++)
    for (int cx = ax; cx <= bx; cx++)
      if (leggi(cx, cy) > massimo) return false;
  return true;
}

static bool va(float x0, float y0, float x1, float y1) {
  const float u = MARGINE_UGELLO;
  return libero(x0, y0, x1, y1, u, u, u, u, 0) &&
         libero(x0, y0, x1, y1, TESTA_SINISTRA, TESTA_DESTRA, TESTA_DAVANTI, TESTA_DIETRO, 1);
}

bool mappaSpurgo(float &x0, float &y0, float &x1, float &y1) {
  if (!nota) return false;
  const float L = MAPPA_STRISCIA, a = PIATTO_MIN + 5, b = PIATTO_MAX - 5;
  // 1) il bordo sinistro, fuori dal piano: prima vicino al parcheggio (Y 155), poi più avanti
  for (float y = 155; y + L <= b; y += 5)
    if (va(BORDO_X, y, BORDO_X, y + L)) { x0 = x1 = BORDO_X; y0 = y; y1 = y + L; return true; }
  for (float y = 150; y >= a; y -= 5)
    if (va(BORDO_X, y, BORDO_X, y + L)) { x0 = x1 = BORDO_X; y0 = y; y1 = y + L; return true; }
  // 2) un posto libero sul piano, da sinistra
  for (float x = a; x <= b; x += 10) {
    for (float y = a; y + L <= b; y += 5)
      if (va(x, y, x, y + L)) { x0 = x1 = x; y0 = y; y1 = y + L; return true; }
  }
  for (float y = a; y <= b; y += 10) {
    for (float x = a; x + L <= b; x += 5)
      if (va(x, y, x + L, y)) { x0 = x; x1 = x + L; y0 = y1 = y; return true; }
  }
  return false;
}

void mappaSalva() {
  if (!nota || !cambiata) return;
  Preferences n;
  n.begin("stampa", false);
  n.putBytes("mappa", q, sizeof(q));
  n.end();
  cambiata = false;
}

bool mappaCarica() {
  Preferences n;
  nota = false;
  if (n.begin("stampa", true)) {
    nota = n.getBytesLength("mappa") == sizeof(q) && n.getBytes("mappa", q, sizeof(q)) == sizeof(q);
    n.end();
  }
  cambiata = false;
  return nota;
}

void mappaDimentica() {
  Preferences n;
  n.begin("stampa", false);
  n.remove("mappa");
  n.end();
}
