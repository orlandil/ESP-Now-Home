// HMI — storico della microSD dell'ESP rete: grafici delle misure di un dispositivo ed eventi del mese.
//
// Gli stessi file che legge la pagina web (src/rete/storico.h), con GET /storico/file?p=... e il PIN (X-Pin):
//   dati/<MAC>/AAAA-MM-GG.csv   ogni 5 minuti (24 ore, 7 giorni)
//   dati/<MAC>/ore-AAAA-MM.csv  medie orarie min/med/max (30 giorni; l'anno = medie del giorno)
//   eventi/AAAA-MM.csv          data ora;tipo;id;nome;testo
// I file si scaricano in un task a parte (l'HTTP blocca; LVGL resta nel loop()) e finiscono in PSRAM. Ogni grafico
// si disegna una volta sola in una tela (canvas) in PSRAM: scorrere la pagina non ridisegna le linee. Il dito sul
// grafico mostra il valore e l'ora del punto sotto di sé, come il puntatore nella pagina.
#include "ui_int.h"
#include "rete.h"
#include "schermo.h"
#include "font_data.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <time.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>
#include <algorithm>

// ---- vettori in PSRAM (i dati di un anno sono centinaia di KB) ----
template <class T> struct Ps {
  using value_type = T;
  Ps() = default;
  template <class U> Ps(const Ps<U>&) {}
  T* allocate(size_t n) { return (T*)heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(T* p, size_t) { heap_caps_free(p); }
};
template <class T, class U> bool operator==(const Ps<T>&, const Ps<U>&) { return true; }
template <class T, class U> bool operator!=(const Ps<T>&, const Ps<U>&) { return false; }

struct Punto { int32_t t; float y, lo, hi; };
struct Serie { char chiave[12]; std::vector<Punto, Ps<Punto>> p; };
struct Ev { char data[20], tipo[12]; uint16_t id; char nome[32], testo[100]; };

#define EV_MAX_FILE   4000           // righe di un mese tenute (le più recenti)
#define EV_MAX_LISTA  120            // righe mostrate (oggetti LVGL)

// ============================================================
// Scaricamento (task "storico")
// ============================================================
enum Tipo : uint8_t { T_DATI, T_ORE, T_EVENTI };
struct Richiesta {
  uint32_t gen = 0;
  Tipo tipo = T_DATI;
  bool perGiorno = false;            // anno: medie orarie -> giornaliere
  std::vector<std::string> file, giorni;   // giorni: data di ogni file da 5 minuti
  std::string pin;
};

static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static Richiesta rich;               // protetta da mtx
static volatile uint32_t genVoluta = 0, genPronta = 0;
static volatile int fileFatti = 0, fileTot = 0;
static std::vector<Serie> risSerie;  // risultati, protetti da mtx; validi se genPronta == genVoluta
static std::vector<Ev, Ps<Ev>> risEv;
static char risErrore[64] = "";

// riceve il corpo della risposta (anche "chunked": lo decodifica HTTPClient::writeToStream) e lo divide in righe
class Righe : public Stream {
 public:
  std::function<void(char*)> riga;
  size_t write(uint8_t c) override {
    if (c == '\n') { buf[n] = 0; if (n && buf[n - 1] == '\r') buf[n - 1] = 0; riga(buf); n = 0; }
    else if (n < sizeof(buf) - 1) buf[n++] = c;
    return 1;
  }
  size_t write(const uint8_t* b, size_t l) override { for (size_t i = 0; i < l; i++) write(b[i]); return l; }
  void fine() { if (n) write('\n'); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
 private:
  char buf[400];
  size_t n = 0;
};

static float numero(const char* s) {
  if (!*s) return NAN;
  char b[24];
  strlcpy(b, s, sizeof(b));
  for (char* p = b; *p; p++) if (*p == ',') *p = '.';
  char* e;
  float v = strtof(b, &e);
  return e == b ? NAN : v;
}

// divide in campi sul ";" (modifica la riga); ritorna quanti
static int campi(char* r, char** f, int max) {
  int n = 0;
  f[n++] = r;
  for (char* p = r; *p && n < max; p++) if (*p == ';') { *p = 0; f[n++] = p + 1; }
  return n;
}

static int32_t tempoLocale(int a, int m, int g, int h, int mi) {
  struct tm t = {};
  t.tm_year = a - 1900; t.tm_mon = m - 1; t.tm_mday = g; t.tm_hour = h; t.tm_min = mi; t.tm_isdst = -1;
  return (int32_t)mktime(&t);
}

static Serie& serieDi(std::vector<Serie>& v, const char* k) {
  for (auto& s : v) if (!strcmp(s.chiave, k)) return s;
  v.emplace_back();
  strlcpy(v.back().chiave, k, sizeof(v.back().chiave));
  return v.back();
}

// un file: 200 = letto, 404 = non c'è (si salta), altro = errore (in err)
static int scarica(const std::string& pin, const std::string& percorso, Righe& out, char* err, size_t errLen) {
  uint32_t ip = reteIp();
  if (!ip || WiFi.status() != WL_CONNECTED) { strlcpy(err, "ESP rete non collegata", errLen); return -1; }
  char url[160];
  snprintf(url, sizeof(url), "http://%s/storico/file?p=%s", IPAddress(ip).toString().c_str(), percorso.c_str());
  HTTPClient h;
  h.setConnectTimeout(3000);
  h.setTimeout(8000);
  if (!h.begin(url)) { strlcpy(err, "indirizzo non valido", errLen); return -1; }
  h.addHeader("X-Pin", pin.c_str());
  int c = h.GET();
  if (c == 200) { h.writeToStream(&out); out.fine(); }
  else if (c == 503) strlcpy(err, "microSD non disponibile", errLen);
  else if (c == 401) strlcpy(err, "PIN non accettato dall'ESP rete", errLen);
  else if (c != 404) snprintf(err, errLen, c < 0 ? "ESP rete non raggiungibile" : "l'ESP rete ha risposto %d", c);
  h.end();
  return c;
}

static void lavora(const Richiesta& r) {
  std::vector<Serie> serie;
  std::vector<Ev, Ps<Ev>> ev;
  char err[64] = "";
  std::vector<std::string> cols;
  std::string giorno;
  Righe out;
  out.riga = [&](char* l) {
    char* f[40];
    if (r.tipo == T_EVENTI) {
      if (!strncmp(l, "data;", 5) || !*l) return;
      int n = campi(l, f, 5);
      if (n < 2) return;
      if (ev.size() >= EV_MAX_FILE) ev.erase(ev.begin(), ev.begin() + 500);
      Ev e = {};
      strlcpy(e.data, f[0], sizeof(e.data));
      strlcpy(e.tipo, f[1], sizeof(e.tipo));
      e.id = n > 2 ? atoi(f[2]) : 0;
      if (n > 3) strlcpy(e.nome, f[3], sizeof(e.nome));
      if (n > 4) strlcpy(e.testo, f[4], sizeof(e.testo));   // il testo può contenere ";": è tutto il resto
      ev.push_back(e);
      return;
    }
    int n = campi(l, f, 40);
    if (!strcmp(f[0], "ora") || !strcmp(f[0], "data")) {   // intestazione (si ripete quando cambiano le colonne)
      cols.assign(f, f + n);
      return;
    }
    if (cols.empty() || n < 2) return;
    if (cols[0] == "ora") {          // da 5 minuti: ora;temp;hum;...
      int a, m, g, h, mi;
      if (sscanf(giorno.c_str(), "%d-%d-%d", &a, &m, &g) != 3 || sscanf(f[0], "%d:%d", &h, &mi) != 2) return;
      int32_t t = tempoLocale(a, m, g, h, mi);
      for (int k = 1; k < n && k < (int)cols.size(); k++) {
        float v = numero(f[k]);
        if (!isnan(v)) serieDi(serie, cols[k].c_str()).p.push_back({t, v, v, v});
      }
    } else {                         // medie orarie: data;ora;temp_min;temp_med;temp_max;...
      int a, m, g;
      if (n < 3 || sscanf(f[0], "%d-%d-%d", &a, &m, &g) != 3) return;
      int32_t t = tempoLocale(a, m, g, atoi(f[1]), 30);   // a metà dell'ora
      for (int k = 2; k + 2 < n && k + 2 < (int)cols.size(); k += 3) {
        const std::string& c = cols[k];
        size_t u = c.rfind("_min");
        if (u == std::string::npos) continue;
        float lo = numero(f[k]), y = numero(f[k + 1]), hi = numero(f[k + 2]);
        if (isnan(y)) continue;
        serieDi(serie, c.substr(0, u).c_str()).p.push_back({t, y, isnan(lo) ? y : lo, isnan(hi) ? y : hi});
      }
    }
  };
  for (size_t i = 0; i < r.file.size(); i++) {
    if (genVoluta != r.gen) return;  // già chiesto altro
    cols.clear();
    giorno = i < r.giorni.size() ? r.giorni[i] : "";
    int c = scarica(r.pin, r.file[i], out, err, sizeof(err));
    fileFatti = i + 1;
    if (c != 200 && c != 404) break;
  }
  if (r.perGiorno) {                 // anno: un punto al giorno (minimo, media delle medie, massimo)
    for (auto& s : serie) {
      std::vector<Punto, Ps<Punto>> g;
      int giornoPrima = -1;
      float somma = 0;
      int quanti = 0;
      for (auto& p : s.p) {
        time_t tt = p.t;
        struct tm t;
        localtime_r(&tt, &t);
        int k = t.tm_year * 400 + t.tm_yday;
        if (k != giornoPrima) {
          if (quanti) g.back().y = somma / quanti;
          giornoPrima = k;
          somma = 0;
          quanti = 0;
          g.push_back({tempoLocale(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, 12, 0), p.y, p.lo, p.hi});
        }
        somma += p.y;
        quanti++;
        g.back().lo = std::min(g.back().lo, p.lo);
        g.back().hi = std::max(g.back().hi, p.hi);
      }
      if (quanti) g.back().y = somma / quanti;
      s.p.swap(g);
    }
  }
  for (auto& s : serie)              // un riavvio può ripetere l'intestazione, non l'ordine: lo garantisco
    std::stable_sort(s.p.begin(), s.p.end(), [](const Punto& a, const Punto& b) { return a.t < b.t; });
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (genVoluta == r.gen) {
    risSerie.swap(serie);
    risEv.swap(ev);
    strlcpy(risErrore, err, sizeof(risErrore));
    genPronta = r.gen;
  }
  xSemaphoreGive(mtx);
}

static void taskStorico(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    while (genPronta != genVoluta) {
      xSemaphoreTake(mtx, portMAX_DELAY);
      Richiesta r = rich;
      xSemaphoreGive(mtx);
      lavora(r);   // se nel frattempo è arrivata un'altra richiesta, il giro dopo fa quella
    }
  }
}

static void chiedi(Richiesta& r) {
  if (!mtx) {
    mtx = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(taskStorico, "storico", 8192, nullptr, 1, &task, 0);
  }
  r.pin = imp.pin.c_str();
  xSemaphoreTake(mtx, portMAX_DELAY);
  r.gen = genVoluta + 1;
  rich = r;
  fileFatti = 0;
  fileTot = r.file.size();
  genVoluta = r.gen;
  xSemaphoreGive(mtx);
  xTaskNotifyGive(task);
}

// ============================================================
// Nomi
// ============================================================
struct InfoSerie { const char* chiave; const char* nome; const char* unita; int dec; float span; };
static const InfoSerie SERIE[] = {
  {"temp", "Temperatura", "\xC2\xB0" "C", 1, 1}, {"hum", "Umidit\xC3\xA0", "%", 0, 5}, {"temp2", "Sonda", "\xC2\xB0" "C", 1, 1},
  {"press", "Pressione", "hPa", 1, 2}, {"lux", "Luce", "lux", 0, 20}, {"co2", "CO2", "ppm", 0, 50},
  {"sound", "Rumore", "/100", 0, 5}, {"soundPeak", "Picco di rumore", "/100", 0, 5}, {"gas", "Aria", "k\xCE\xA9", 0, 5},
  {"power", "Potenza", "W", 0, 20}, {"energy", "Energia", "kWh", 2, 0.1f}, {"current", "Corrente", "A", 2, 0.2f},
  {"voltage", "Tensione", "V", 1, 5}, {"batt", "Batteria", "V", 2, 0.1f},
};
static const char* const GG[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
static const char* const MESI[] = {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio",
                                   "agosto", "settembre", "ottobre", "novembre", "dicembre"};

static const char* testoErrore() { return risErrore[0] ? risErrore : nullptr; }

static void pulsantiScelta(lv_obj_t* r, const char* const* nomi, int n, lv_obj_t** out, lv_event_cb_t cb) {
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r, 6, 0);
  for (int i = 0; i < n; i++) {
    out[i] = bottone(r, nomi[i], cb, (void*)(intptr_t)i, 18);
    lv_obj_set_height(out[i], 46);
    lv_obj_set_flex_grow(out[i], 1);
  }
}
static void evidenzia(lv_obj_t** b, int n, int scelto) {
  for (int i = 0; i < n; i++) lv_obj_set_style_bg_color(b[i], lv_color_hex(i == scelto ? C_ACCESO : C_SCHEDA2), 0);
}

// ============================================================
// Grafici
// ============================================================
#define G_L   (SCHERMO_L - 24 - 20)  // larghezza della tela: schermo - margini del corpo - margini della scheda
#define G_A   180
#define M_SX  48                     // spazio per i valori dell'asse
#define M_DX  8
#define M_SU  8
#define M_GIU 24                     // spazio per le date
#define P_L   (G_L - M_SX - M_DX)    // larghezza del disegno = numero di colonne

struct Colonna { int32_t t0, t1; float y, lo, hi; int n; };
struct Grafico {
  const InfoSerie* info;
  lv_obj_t *area, *tela, *valore, *riga, *punto;
  lv_draw_buf_t* buf;
  float lo, hi;
  std::vector<Colonna, Ps<Colonna>> col;
  int ultima = -1;                   // ultima colonna con dati
};

static lv_obj_t *scrG, *gCorpo, *gNota, *gTitolo, *gRange[4];
static std::vector<Grafico> grafici;
static uint16_t gId = 0;
static int gScelta = 0;              // 0 24 ore, 1 7 giorni, 2 30 giorni, 3 anno
static int32_t gDa, gA, gPasso;
static uint32_t gGen = 0;            // richiesta in corso per i grafici
static lv_obj_t* gRitorno;

// prima gli oggetti (la tela usa il buffer), poi i buffer
static void liberaGrafici() {
  if (gCorpo) lv_obj_clean(gCorpo);
  gNota = nullptr;
  for (auto& g : grafici) if (g.buf) lv_draw_buf_destroy(g.buf);
  grafici.clear();
}

static int yDi(const Grafico& g, float v) { return M_SU + (int)lroundf((g.hi - v) / (g.hi - g.lo) * (G_A - M_SU - M_GIU)); }

static String fmt(float v, int dec) {
  char b[24];
  snprintf(b, sizeof(b), "%.*f", dec, v);
  return b;
}
static String quando(int32_t t) {
  time_t tt = t;
  struct tm m;
  localtime_r(&tt, &m);
  char b[40];
  if (gPasso >= 86400) snprintf(b, sizeof(b), "%s %d %.3s %d", GG[m.tm_wday], m.tm_mday, MESI[m.tm_mon], m.tm_year + 1900);
  else if (gPasso >= 3600) snprintf(b, sizeof(b), "%s %d/%d %02d:00", GG[m.tm_wday], m.tm_mday, m.tm_mon + 1, m.tm_hour);
  else snprintf(b, sizeof(b), "%s %d/%d %02d:%02d", GG[m.tm_wday], m.tm_mday, m.tm_mon + 1, m.tm_hour, m.tm_min);
  return b;
}

static void mostraValore(Grafico& g, int c) {
  if (c < 0 || c >= (int)g.col.size() || !g.col[c].n) { lv_label_set_text(g.valore, ""); return; }
  const Colonna& k = g.col[c];
  String s = fmt(k.y, g.info->dec) + " " + g.info->unita;
  if (gPasso > 300 && k.hi - k.lo >= powf(10, -g.info->dec)) s += " (" + fmt(k.lo, g.info->dec) + " - " + fmt(k.hi, g.info->dec) + ")";
  s += "  \xC2\xB7  " + quando(k.t0 + (k.t1 - k.t0) / 2);
  lv_label_set_text(g.valore, s.c_str());
}

// tacche "tonde" (1, 2, 2.5, 5 × 10^n) che comprendono lo e hi
static std::vector<float> tacche(float lo, float hi, int n, float& passo) {
  float grezzo = (hi - lo) / n, p = powf(10, floorf(log10f(grezzo)));
  passo = 10 * p;
  for (float m : {1.0f, 2.0f, 2.5f, 5.0f, 10.0f}) if (m * p >= grezzo * 0.999f) { passo = m * p; break; }
  std::vector<float> v;
  for (float x = floorf(lo / passo) * passo; x < hi + passo * 0.999f && v.size() < 12; x += passo) v.push_back(x);
  return v;
}

// Tacche dell'asse dei tempi per il periodo scelto: ogni 6 ore (24 ore), ogni giorno (7 giorni), ogni 5 giorni
// (30 giorni), il primo di ogni mese (anno). mktime con tm_isdst = -1 tiene conto dell'ora legale.
static std::vector<int32_t> taccheX() {
  std::vector<int32_t> v;
  time_t tt = gDa;
  struct tm m;
  localtime_r(&tt, &m);
  m.tm_min = 0; m.tm_sec = 0; m.tm_isdst = -1;
  if (gScelta == 0) {
    for (m.tm_hour++;; m.tm_hour++) {
      time_t x = mktime(&m);
      if (x > gA) break;
      localtime_r(&x, &m);
      if (m.tm_hour % 6 == 0) v.push_back(x);
    }
    return v;
  }
  m.tm_hour = 0;
  int k = 0;
  for (m.tm_mday++;; m.tm_mday++, k++) {
    m.tm_hour = 0; m.tm_isdst = -1;
    time_t x = mktime(&m);
    if (x > gA) break;
    localtime_r(&x, &m);
    if (gScelta == 1 || (gScelta == 2 && k % 5 == 0) || (gScelta == 3 && m.tm_mday == 1)) v.push_back(x);
  }
  return v;
}
static String etichettaX(int32_t t) {
  time_t tt = t;
  struct tm m;
  localtime_r(&tt, &m);
  char b[16];
  if (gScelta == 0) snprintf(b, sizeof(b), "%02d:00", m.tm_hour);
  else if (gScelta == 1) snprintf(b, sizeof(b), "%s %d", GG[m.tm_wday], m.tm_mday);
  else if (gScelta == 2) snprintf(b, sizeof(b), "%d/%d", m.tm_mday, m.tm_mon + 1);
  else snprintf(b, sizeof(b), "%.3s", MESI[m.tm_mon]);
  return b;
}

static void disegna(Grafico& g, const Serie& s) {
  // colonne: i punti che cadono sullo stesso pixel si riuniscono (media, minimo, massimo)
  g.col.assign(P_L, Colonna{0, 0, 0, 0, 0, 0});
  float lo = INFINITY, hi = -INFINITY;
  for (auto& p : s.p) {
    if (p.t < gDa || p.t > gA + 3600) continue;
    int c = (int)((int64_t)(p.t - gDa) * (P_L - 1) / std::max<int32_t>(1, gA - gDa));
    c = std::min(std::max(c, 0), P_L - 1);
    Colonna& k = g.col[c];
    if (!k.n) { k.t0 = p.t; k.lo = p.lo; k.hi = p.hi; k.y = 0; }
    k.t1 = p.t;
    k.y += p.y;
    k.lo = std::min(k.lo, p.lo);
    k.hi = std::max(k.hi, p.hi);
    k.n++;
    lo = std::min(lo, p.lo);
    hi = std::max(hi, p.hi);
  }
  g.ultima = -1;
  for (int c = 0; c < P_L; c++) if (g.col[c].n) { g.col[c].y /= g.col[c].n; g.ultima = c; }
  if (hi - lo < g.info->span) { float m = (hi + lo) / 2; lo = m - g.info->span / 2; hi = m + g.info->span / 2; }
  float passo;
  std::vector<float> tk = tacche(lo, hi, 4, passo);
  int dec = 0;
  while (dec < 3 && fabsf(roundf(passo * powf(10, dec)) - passo * powf(10, dec)) > 1e-3f) dec++;
  g.lo = tk.front();
  g.hi = tk.back();
  if (g.hi <= g.lo) g.hi = g.lo + 1;

  lv_canvas_fill_bg(g.tela, lv_color_hex(C_SCHEDA), LV_OPA_COVER);
  // asse: righe orizzontali, valori a sinistra, date in basso
  std::vector<String> testi;
  testi.reserve(tk.size() + 16);
  lv_layer_t layer;
  lv_canvas_init_layer(g.tela, &layer);
  lv_draw_line_dsc_t ld;
  lv_draw_line_dsc_init(&ld);
  ld.color = lv_color_hex(C_SCHEDA2);
  ld.width = 1;
  lv_draw_label_dsc_t td;
  lv_draw_label_dsc_init(&td);
  td.font = testo(13);
  td.color = lv_color_hex(C_TENUE);
  td.text_local = 1;
  for (float v : tk) {
    int y = yDi(g, v);
    ld.p1 = {(lv_value_precise_t)M_SX, (lv_value_precise_t)y};
    ld.p2 = {(lv_value_precise_t)(G_L - M_DX), (lv_value_precise_t)y};
    lv_draw_line(&layer, &ld);
    testi.push_back(fmt(v, dec));
    td.text = testi.back().c_str();
    td.align = LV_TEXT_ALIGN_RIGHT;
    lv_area_t a = {0, y - 8, M_SX - 6, y + 9};
    lv_draw_label(&layer, &td, &a);
  }
  std::vector<int32_t> xt = taccheX();
  int ogni = std::max<int>(1, (xt.size() * 52 + P_L - 1) / P_L);
  for (size_t j = 0; j < xt.size(); j += ogni) {
    int x = M_SX + (int)((int64_t)(xt[j] - gDa) * (P_L - 1) / std::max<int32_t>(1, gA - gDa));
    testi.push_back(etichettaX(xt[j]));
    td.text = testi.back().c_str();
    td.align = LV_TEXT_ALIGN_CENTER;
    lv_area_t a = {x - 30, G_A - 18, x + 30, G_A - 1};
    lv_draw_label(&layer, &td, &a);
  }
  lv_canvas_finish_layer(g.tela, &layer);

  // fascia minimo-massimo (medie orarie e giornaliere): pixel scritti direttamente, colore già mescolato
  if (gPasso > 300) {
    uint16_t fascia = lv_color_to_u16(lv_color_mix(lv_color_hex(C_BLU), lv_color_hex(C_SCHEDA), 70));
    for (int c = 0; c < P_L; c++) {
      const Colonna& k = g.col[c];
      if (!k.n || k.hi <= k.lo) continue;
      int y0 = std::max(M_SU, yDi(g, k.hi)), y1 = std::min(G_A - M_GIU, yDi(g, k.lo));
      for (int y = y0; y <= y1; y++) *(uint16_t*)lv_draw_buf_goto_xy(g.buf, M_SX + c, y) = fascia;
    }
  }
  // linea: un buco di più di 2,5 intervalli (dispositivo spento o offline) la interrompe
  lv_canvas_init_layer(g.tela, &layer);
  ld.color = lv_color_hex(C_BLU);
  ld.width = 2;
  ld.round_start = ld.round_end = 1;
  lv_draw_rect_dsc_t rd;
  lv_draw_rect_dsc_init(&rd);
  rd.bg_color = lv_color_hex(C_BLU);
  rd.radius = LV_RADIUS_CIRCLE;
  int prima = -1;
  bool unita = false;
  for (int c = 0; c <= P_L; c++) {
    if (c < P_L && !g.col[c].n) continue;
    bool buco = prima < 0 || c == P_L || g.col[c].t0 - g.col[prima].t1 > gPasso * 5 / 2;
    if (prima >= 0 && buco && !unita) {   // punto isolato
      int y = yDi(g, g.col[prima].y);
      lv_area_t a = {M_SX + prima - 2, y - 2, M_SX + prima + 2, y + 2};
      lv_draw_rect(&layer, &rd, &a);
    }
    if (c == P_L) break;
    if (prima >= 0 && !buco) {
      ld.p1 = {(lv_value_precise_t)(M_SX + prima), (lv_value_precise_t)yDi(g, g.col[prima].y)};
      ld.p2 = {(lv_value_precise_t)(M_SX + c), (lv_value_precise_t)yDi(g, g.col[c].y)};
      lv_draw_line(&layer, &ld);
    }
    unita = prima >= 0 && !buco;
    prima = c;
  }
  lv_canvas_finish_layer(g.tela, &layer);
  mostraValore(g, g.ultima);
}

// dito sul grafico: colonna con dati più vicina, riga verticale e punto
static void ditoGrafico(lv_event_t* e) {
  Grafico* g = nullptr;
  for (auto& x : grafici) if (x.area == lv_event_get_current_target(e)) g = &x;
  if (!g) return;
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    lv_obj_add_flag(g->riga, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g->punto, LV_OBJ_FLAG_HIDDEN);
    mostraValore(*g, g->ultima);
    return;
  }
  lv_point_t p;
  lv_indev_get_point(lv_indev_active(), &p);
  lv_area_t a;
  lv_obj_get_coords(g->area, &a);
  int x = p.x - a.x1 - M_SX, best = -1, bd = 1 << 30;
  for (int c = 0; c < (int)g->col.size(); c++)
    if (g->col[c].n && abs(c - x) < bd) { bd = abs(c - x); best = c; }
  if (best < 0) return;
  int y = yDi(*g, g->col[best].y);
  lv_obj_set_pos(g->riga, M_SX + best, M_SU);
  lv_obj_set_pos(g->punto, M_SX + best - 6, y - 6);
  lv_obj_remove_flag(g->riga, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(g->punto, LV_OBJ_FLAG_HIDDEN);
  mostraValore(*g, best);
}

// Un grafico per ogni misura che ha punti nel periodo: scheda con nome, valore sotto il dito, tela RGB565 (disegnata
// una volta da disegna()), linea verticale e punto del dito (nascosti finché non si tocca). Sotto mutex: i dati li
// scrive il task "storico".
static void mostraGrafici() {
  liberaGrafici();
  gNota = etichetta(gCorpo, "", 18, C_TENUE);
  lv_obj_set_width(gNota, lv_pct(100));
  lv_label_set_long_mode(gNota, LV_LABEL_LONG_WRAP);
  xSemaphoreTake(mtx, portMAX_DELAY);
  std::vector<const Serie*> v;
  for (auto& i : SERIE)
    for (auto& s : risSerie)
      if (!strcmp(s.chiave, i.chiave) && std::any_of(s.p.begin(), s.p.end(), [](const Punto& p) { return p.t >= gDa; })) v.push_back(&s);
  grafici.reserve(v.size());
  for (auto s : v) {
    Grafico g = {};
    for (auto& i : SERIE) if (!strcmp(i.chiave, s->chiave)) g.info = &i;
    lv_obj_t* k = scheda(gCorpo);
    lv_obj_set_size(k, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(k, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(k, 4, 0);
    etichetta(k, g.info->nome, 18, C_BLU);
    g.valore = etichetta(k, "", 16);
    g.area = contenitore(k);
    lv_obj_set_size(g.area, G_L, G_A);
    lv_obj_add_flag(g.area, LV_OBJ_FLAG_CLICKABLE);
    g.buf = lv_draw_buf_create(G_L, G_A, LV_COLOR_FORMAT_RGB565, 0);
    g.tela = lv_canvas_create(g.area);
    lv_canvas_set_draw_buf(g.tela, g.buf);
    lv_obj_remove_flag(g.tela, LV_OBJ_FLAG_CLICKABLE);
    g.riga = lv_obj_create(g.area);
    lv_obj_remove_style_all(g.riga);
    lv_obj_set_size(g.riga, 1, G_A - M_SU - M_GIU);
    lv_obj_set_style_bg_opa(g.riga, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.riga, lv_color_hex(C_TENUE), 0);
    g.punto = lv_obj_create(g.area);
    lv_obj_remove_style_all(g.punto);
    lv_obj_set_size(g.punto, 12, 12);
    lv_obj_set_style_radius(g.punto, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(g.punto, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.punto, lv_color_hex(C_BLU), 0);
    lv_obj_set_style_border_width(g.punto, 2, 0);
    lv_obj_set_style_border_color(g.punto, lv_color_hex(C_SCHEDA), 0);
    for (lv_obj_t* o : {g.riga, g.punto}) {
      lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
    for (auto c : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST})
      lv_obj_add_event_cb(g.area, ditoGrafico, c, nullptr);
    grafici.push_back(std::move(g));
    disegna(grafici.back(), *s);
  }
  const char* err = testoErrore();
  xSemaphoreGive(mtx);
  if (err) lv_label_set_text_fmt(gNota, "Non riesco a leggere lo storico: %s.", err);
  else if (grafici.empty()) lv_label_set_text(gNota, "Nessun dato in questo periodo. Le misure si salvano ogni 5 minuti.");
  else lv_obj_add_flag(gNota, LV_OBJ_FLAG_HIDDEN);
}

static void caricaGrafici() {
  const Nodo* n = nodo(gId);
  if (!n) return;
  static const int GIORNI[] = {1, 7, 30, 365};
  int giorni = GIORNI[gScelta];
  evidenzia(gRange, 4, gScelta);
  liberaGrafici();
  gNota = etichetta(gCorpo, "Caricamento...", 18, C_TENUE);
  time_t ora = time(nullptr);
  if (ora < 1700000000) { lv_label_set_text(gNota, "L'ora non \xC3\xA8 ancora sincronizzata: riprova fra poco."); return; }
  std::string mac;
  for (char c : n->mac) if (c != ':') mac += toupper((unsigned char)c);
  std::string dir = "dati/" + mac;
  gA = ora;
  gDa = ora - giorni * 86400;
  Richiesta r;
  char b[16];
  struct tm t;
  if (giorni <= 7) {                 // file da 5 minuti, uno al giorno
    r.tipo = T_DATI;
    gPasso = 300;
    for (int d = giorni; d >= 0; d--) {
      time_t x = ora - d * 86400;
      localtime_r(&x, &t);
      strftime(b, sizeof(b), "%Y-%m-%d", &t);
      r.giorni.push_back(b);
      r.file.push_back(dir + "/" + b + ".csv");
    }
  } else {                           // medie orarie, un file al mese
    r.tipo = T_ORE;
    gPasso = 3600;
    time_t x = gDa;
    localtime_r(&x, &t);
    int a = t.tm_year + 1900, m = t.tm_mon + 1;
    localtime_r(&ora, &t);
    int aOra = t.tm_year + 1900, mOra = t.tm_mon + 1;
    for (;;) {
      snprintf(b, sizeof(b), "%04d-%02d", a, m);
      r.file.push_back(dir + "/ore-" + b + ".csv");
      if (a > aOra || (a == aOra && m >= mOra)) break;
      if (++m > 12) { m = 1; a++; }
    }
    if (giorni > 31) { r.perGiorno = true; gPasso = 86400; }
  }
  chiedi(r);
  gGen = genVoluta;
}

static void rangeClic(lv_event_t* e) {
  gScelta = (intptr_t)lv_event_get_user_data(e);
  caricaGrafici();
}

static void graficiIndietro(lv_event_t*) {
  gGen = 0;
  liberaGrafici();
  if (gRitorno && nodo(gId)) lv_screen_load(gRitorno); else lv_screen_load(scrHome);
}

void eventiApri(uint16_t id);

// Apre i grafici del dispositivo id (la schermata si crea la prima volta): titolo, scelta del periodo, pulsante
// degli eventi; il caricamento parte nel task "storico" e i grafici compaiono in storicoPoll().
void graficiApri(uint16_t id) {
  const Nodo* n = nodo(id);
  if (!n) return;
  if (!scrG) {
    scrG = schermata();
    gTitolo = intestazione(scrG, "", graficiIndietro);
    lv_obj_set_width(gTitolo, SCHERMO_L - 140);
    lv_label_set_long_mode(gTitolo, LV_LABEL_LONG_DOT);
    lv_obj_t* b = bottone(scrG, MDI_HISTORY, [](lv_event_t*) { eventiApri(gId); }, nullptr, 30);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
    lv_obj_set_size(b, 60, 56);
    lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -4, 0);
    lv_obj_t* r = contenitore(scrG);
    lv_obj_set_size(r, SCHERMO_L - 24, 46);
    lv_obj_set_pos(r, 12, 60);
    static const char* const NOMI[] = {"24 ore", "7 giorni", "30 giorni", "Anno"};
    pulsantiScelta(r, NOMI, 4, gRange, rangeClic);
    gCorpo = contenitore(scrG);
    lv_obj_set_pos(gCorpo, 0, 114);
    lv_obj_set_size(gCorpo, SCHERMO_L, SCHERMO_A - 114);
    lv_obj_add_flag(gCorpo, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(gCorpo, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(gCorpo, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(gCorpo, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(gCorpo, 12, 0);
    lv_obj_set_style_pad_row(gCorpo, 10, 0);
    lv_obj_set_style_pad_bottom(gCorpo, 20, 0);
  }
  lv_obj_t* a = lv_screen_active();
  if (a != scrG) gRitorno = a;
  gId = id;
  lv_label_set_text(gTitolo, n->nome.c_str());
  caricaGrafici();
  lv_screen_load(scrG);
}

// ============================================================
// Eventi
// ============================================================
struct TipoEv { const char* tipo; const char* nome; uint32_t colore; int gruppo; };   // gruppo: 1 avvisi, 2 rete, 3 movimento
static const TipoEv TIPI[] = {
  {"avvio", "Avvio", C_SCHEDA2, 2}, {"avviso", "Avviso", C_ERRORE, 1}, {"errore", "Errore", C_ERRORE, 1},
  {"batteria", "Batteria", C_ERRORE, 1}, {"online", "Online", C_PETROLIO, 2}, {"offline", "Offline", C_ERRORE, 2},
  {"movimento", "Movimento", C_ACCESO, 3}, {"aperto", "Aperto", C_ACCESO, 3}, {"chiuso", "Chiuso", C_SCHEDA2, 3},
  {"stampa", "Stampa", C_ACCESO, 1},
};
static const TipoEv* tipoEv(const char* t) {
  for (auto& x : TIPI) if (!strcmp(x.tipo, t)) return &x;
  return nullptr;
}

static lv_obj_t *scrE, *eTitolo, *eMese, *ePrec, *eSucc, *eLista, *eNota, *eFiltro[4];
static int eAnno, eMeseN, eFiltroN = 0;
static uint16_t eId = 0;             // 0 = tutti i dispositivi
static uint32_t eGen = 0, eVisti = 0;
static bool eCaricato = false;
static std::vector<Ev, Ps<Ev>> eRighe;   // del mese mostrato, dalla più vecchia
static lv_obj_t* eRitorno;

static bool meseCorrente() {
  time_t o = time(nullptr);
  struct tm t;
  localtime_r(&o, &t);
  return eAnno == t.tm_year + 1900 && eMeseN == t.tm_mon + 1;
}

// Elenco degli eventi del mese, dal più recente, filtrati per dispositivo e gruppo: intestazione per ogni giorno,
// riga con ora, etichetta colorata del tipo e testo. Al massimo EV_MAX_LISTA righe (la nota dice quante ne mancano).
static void disegnaEventi() {
  lv_obj_clean(eLista);
  int quanti = 0, tutti = 0;
  char giorno[12] = "";
  for (auto it = eRighe.rbegin(); it != eRighe.rend(); ++it) {
    const Ev& r = *it;
    const TipoEv* te = tipoEv(r.tipo);
    if (eId && r.id != eId) continue;
    if (eFiltroN && (!te || te->gruppo != eFiltroN)) continue;
    tutti++;
    if (quanti >= EV_MAX_LISTA) continue;
    quanti++;
    if (strncmp(giorno, r.data, 10)) {
      strlcpy(giorno, r.data, 11);
      int a, m, g;
      char b[48] = "";
      if (sscanf(r.data, "%d-%d-%d", &a, &m, &g) == 3) {
        struct tm t = {};
        t.tm_year = a - 1900; t.tm_mon = m - 1; t.tm_mday = g; t.tm_hour = 12; t.tm_isdst = -1;
        mktime(&t);
        static const char* const GIORNI[] = {"Domenica", "Luned\xC3\xAC", "Marted\xC3\xAC", "Mercoled\xC3\xAC", "Gioved\xC3\xAC", "Venerd\xC3\xAC", "Sabato"};
        snprintf(b, sizeof(b), "%s %d %s", GIORNI[t.tm_wday], g, MESI[m - 1]);
      }
      lv_obj_t* d = etichetta(eLista, b, 18, C_BLU);
      lv_obj_set_style_pad_top(d, 6, 0);
    }
    lv_obj_t* riga = contenitore(eLista);
    lv_obj_set_size(riga, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(riga, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(riga, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(riga, 8, 0);
    char ora[6] = "";
    if (strlen(r.data) >= 16) strlcpy(ora, r.data + 11, sizeof(ora));
    lv_obj_t* o = etichetta(riga, ora, 18, C_TENUE);
    lv_obj_set_width(o, 52);
    lv_obj_t* tag = etichetta(riga, te ? te->nome : r.tipo, 15, C_TESTO);
    lv_obj_set_style_bg_opa(tag, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tag, lv_color_hex(te ? te->colore : C_SCHEDA2), 0);
    lv_obj_set_style_radius(tag, 6, 0);
    lv_obj_set_style_pad_hor(tag, 6, 0);
    lv_obj_set_style_pad_ver(tag, 2, 0);
    std::string chi = r.nome[0] ? r.nome : r.id ? "#" + std::to_string(r.id) : "";
    if (r.testo[0]) chi += chi.empty() ? r.testo : std::string(" \xC2\xB7 ") + r.testo;
    lv_obj_t* w = etichetta(riga, chi.c_str(), 18);
    lv_obj_set_flex_grow(w, 1);
    lv_label_set_long_mode(w, LV_LABEL_LONG_WRAP);
  }
  if (!eCaricato) return;
  if (!tutti && testoErrore()) lv_label_set_text_fmt(eNota, "Non riesco a leggere lo storico: %s.", testoErrore());
  else if (!tutti) lv_label_set_text(eNota, "Nessun evento in questo mese.");
  else if (tutti > EV_MAX_LISTA) lv_label_set_text_fmt(eNota, "Mostrati i %d pi\xC3\xB9 recenti su %d (tutti nella pagina web).", EV_MAX_LISTA, tutti);
  else lv_label_set_text(eNota, "");
  if (*lv_label_get_text(eNota)) lv_obj_remove_flag(eNota, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(eNota, LV_OBJ_FLAG_HIDDEN);
}

static void caricaEventi() {
  char b[40];
  snprintf(b, sizeof(b), "%s %d", MESI[eMeseN - 1], eAnno);
  b[0] = toupper((unsigned char)b[0]);
  lv_label_set_text(eMese, b);
  if (meseCorrente()) lv_obj_add_state(eSucc, LV_STATE_DISABLED); else lv_obj_remove_state(eSucc, LV_STATE_DISABLED);
  evidenzia(eFiltro, 4, eFiltroN);
  eRighe.clear();
  eCaricato = false;
  lv_obj_clean(eLista);
  lv_label_set_text(eNota, "Caricamento...");
  lv_obj_remove_flag(eNota, LV_OBJ_FLAG_HIDDEN);
  Richiesta r;
  r.tipo = T_EVENTI;
  snprintf(b, sizeof(b), "eventi/%04d-%02d.csv", eAnno, eMeseN);
  r.file.push_back(b);
  eVisti = eventiTot;               // quelli che arrivano da adesso si aggiungono (se il file non li ha già)
  chiedi(r);
  eGen = genVoluta;
}

static void eventiIndietro(lv_event_t*) {
  eGen = 0;
  eRighe.clear();
  lv_obj_clean(eLista);
  if (eRitorno && (eRitorno == scrHome || eRitorno == scrG || nodo(eId))) lv_screen_load(eRitorno); else lv_screen_load(scrHome);
}

static void meseClic(lv_event_t* e) {
  int d = (intptr_t)lv_event_get_user_data(e);
  if (d > 0 && meseCorrente()) return;
  eMeseN += d;
  if (eMeseN < 1) { eMeseN = 12; eAnno--; }
  if (eMeseN > 12) { eMeseN = 1; eAnno++; }
  caricaEventi();
}

static void filtroClic(lv_event_t* e) {
  eFiltroN = (intptr_t)lv_event_get_user_data(e);
  evidenzia(eFiltro, 4, eFiltroN);
  disegnaEventi();
}

// Apre gli eventi (id = 0: tutti, altrimenti solo quel dispositivo) sul mese corrente e senza filtro; la schermata
// si crea la prima volta. Il file del mese lo legge il task "storico".
void eventiApri(uint16_t id) {
  if (!scrE) {
    scrE = schermata();
    eTitolo = intestazione(scrE, "Eventi", eventiIndietro);
    lv_obj_set_width(eTitolo, SCHERMO_L - 80);
    lv_label_set_long_mode(eTitolo, LV_LABEL_LONG_DOT);
    ePrec = bottone(scrE, MDI_CHEVRON_LEFT, meseClic, (void*)(intptr_t)-1, 28);
    lv_obj_set_size(ePrec, 56, 46);
    lv_obj_set_pos(ePrec, 12, 60);
    eSucc = bottone(scrE, MDI_CHEVRON_RIGHT, meseClic, (void*)(intptr_t)1, 28);
    lv_obj_set_size(eSucc, 56, 46);
    lv_obj_align(eSucc, LV_ALIGN_TOP_RIGHT, -12, 60);
    lv_obj_set_style_bg_opa(eSucc, LV_OPA_40, LV_STATE_DISABLED);
    eMese = etichetta(scrE, "", 22);
    lv_obj_align(eMese, LV_ALIGN_TOP_MID, 0, 70);
    lv_obj_t* r = contenitore(scrE);
    lv_obj_set_size(r, SCHERMO_L - 24, 46);
    lv_obj_set_pos(r, 12, 114);
    static const char* const NOMI[] = {"Tutti", "Avvisi", "Rete", "Movimento"};
    pulsantiScelta(r, NOMI, 4, eFiltro, filtroClic);
    lv_obj_t* c = contenitore(scrE);
    lv_obj_set_pos(c, 0, 168);
    lv_obj_set_size(c, SCHERMO_L, SCHERMO_A - 168);
    lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(c, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(c, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(c, 12, 0);
    lv_obj_set_style_pad_row(c, 6, 0);
    lv_obj_set_style_pad_bottom(c, 20, 0);
    eNota = etichetta(c, "", 18, C_TENUE);
    lv_obj_set_width(eNota, lv_pct(100));
    lv_label_set_long_mode(eNota, LV_LABEL_LONG_WRAP);
    eLista = contenitore(c);
    lv_obj_set_size(eLista, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(eLista, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(eLista, 6, 0);
  }
  lv_obj_t* a = lv_screen_active();
  if (a != scrE) eRitorno = a;
  eId = id;
  const Nodo* n = nodo(id);
  std::string t = "Eventi";
  if (n) t += " \xC2\xB7 " + n->nome;
  lv_label_set_text(eTitolo, t.c_str());
  time_t o = time(nullptr);
  struct tm m;
  localtime_r(&o, &m);
  eAnno = m.tm_year + 1900;
  eMeseN = m.tm_mon + 1;
  eFiltroN = 0;
  caricaEventi();
  lv_screen_load(scrE);
}

// ============================================================
bool storicoAttivo() {
  lv_obj_t* a = lv_screen_active();
  return (scrG && a == scrG) || (scrE && a == scrE);
}

void storicoChiudi() {
  if (!storicoAttivo()) return;
  gGen = eGen = 0;
  liberaGrafici();
  eRighe.clear();
  if (eLista) lv_obj_clean(eLista);
  lv_screen_load(scrHome);
}

// Dal loop dello schermo: mostra i grafici o gli eventi appena il task "storico" li ha letti (con l'avanzamento
// "Caricamento... n di m") e aggiunge dal vivo gli eventi nuovi del mese che si sta guardando.
void storicoPoll() {
  if (!mtx) return;
  lv_obj_t* a = lv_screen_active();
  static int fattiPrima = -1;
  if (gGen && a == scrG) {
    if (genPronta == gGen) { gGen = 0; mostraGrafici(); }
    else if (fileTot > 1 && fileFatti != fattiPrima && gNota) {
      fattiPrima = fileFatti;
      lv_label_set_text_fmt(gNota, "Caricamento... %d di %d", fileFatti, fileTot);
    }
  }
  if (eGen && a == scrE && genPronta == eGen) {
    eGen = 0;
    xSemaphoreTake(mtx, portMAX_DELAY);
    eRighe.swap(risEv);
    xSemaphoreGive(mtx);
    eCaricato = true;
    disegnaEventi();
  }
  // eventi arrivati adesso, nel mese che si sta guardando (se il file letto non li aveva già)
  if (eCaricato && a == scrE && eventiTot != eVisti) {
    const auto& nuovi = eventiNuovi();
    size_t quanti = std::min<size_t>(eventiTot - eVisti, nuovi.size());
    eVisti = eventiTot;
    if (!meseCorrente()) return;
    bool cambiati = false;
    for (size_t i = nuovi.size() - quanti; i < nuovi.size(); i++) {
      const EventoStorico& x = nuovi[i];
      bool gia = false;
      for (size_t k = eRighe.size() > 20 ? eRighe.size() - 20 : 0; k < eRighe.size() && !gia; k++)
        gia = !strcmp(eRighe[k].data, x.data.c_str()) && !strcmp(eRighe[k].tipo, x.tipo.c_str()) && eRighe[k].id == x.id;
      if (gia) continue;
      Ev e = {};
      strlcpy(e.data, x.data.c_str(), sizeof(e.data));
      strlcpy(e.tipo, x.tipo.c_str(), sizeof(e.tipo));
      e.id = x.id;
      strlcpy(e.nome, x.nome.c_str(), sizeof(e.nome));
      strlcpy(e.testo, x.testo.c_str(), sizeof(e.testo));
      eRighe.push_back(e);
      cambiati = true;
    }
    if (cambiati) disegnaEventi();
  }
}
