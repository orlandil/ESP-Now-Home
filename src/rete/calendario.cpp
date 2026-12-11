#include "calendario.h"
#include "casa.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include "tls_turno.h"
#include <freertos/semphr.h>
#include <time.h>
#include <vector>
#include <algorithm>

void uiCalendario();  // in web.cpp

// La flash si scrive solo quando l'utente cambia le fonti o carica un file: i dati letti restano in RAM.
#define CAL_OGNI_MS    (15UL * 60 * 1000)
#define CAL_MAX_OCC    400     // ricorrenze del mese tenute durante la lettura (le righe mandate sono CAL_MAX_RIGHE)
#define CAL_RIGA       1024    // righe più lunghe (DESCRIPTION...) si troncano: servono solo i campi corti
#define CAL_MAX_GIRI   60000   // periodi esaminati al massimo per una regola di ripetizione

struct Fonte {
  uint8_t id;           // 1..255, dà anche il nome del file
  char nome[24];
  char colore[8];       // #rrggbb
  char url[256];        // "" = file caricato
  // stato dell'ultima lettura (solo RAM)
  bool ok;
  int n;                // eventi del mese
  char errore[64];
  time_t ora;
};

static Fonte fonti[CAL_MAX_FONTI];
static int nFonti = 0;
static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static volatile bool nuovo = false;
static String outMese, outCal, outEventi;   // ultima lettura completa (PSRAM: le stringhe grandi vanno lì da sole)
static Preferences prefs;

// ============================================================
// Date: numero del giorno dal 1970-01-01 (algoritmo di H. Hinnant), giorno della settimana lun = 0
// ============================================================
static int32_t giorno(int y, int m, int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}
static void civile(int32_t z, int& y, int& m, int& d) {
  z += 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = (int)yoe + era * 400 + (m <= 2);
}
static int lun0(int32_t g) { return (int)((g % 7 + 7 + 3) % 7); }  // 1970-01-01 era giovedì
static int giorniMese(int y, int m) {
  static const uint8_t g[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : g[m - 1];
}

// Data e ora locali (wall clock di casa); min = -1: giorno intero
struct DT { int32_t g; int min; };

// "20261208", "20261208T093000", "20261208T083000Z"; utc: il valore finisce con Z
static bool leggiDT(const char* v, DT& o, bool& soloData) {
  int y, mo, d, h = 0, mi = 0, s = 0;
  if (sscanf(v, "%4d%2d%2d", &y, &mo, &d) != 3 || mo < 1 || mo > 12 || d < 1 || d > 31) return false;
  soloData = v[8] != 'T';
  if (!soloData && sscanf(v + 9, "%2d%2d%2d", &h, &mi, &s) < 2) return false;
  if (soloData) { o = {giorno(y, mo, d), -1}; return true; }
  if (v[15] == 'Z') {  // UTC → ora di casa
    time_t t = (time_t)giorno(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
    struct tm l;
    localtime_r(&t, &l);
    o = {giorno(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday), l.tm_hour * 60 + l.tm_min};
  } else {
    o = {giorno(y, mo, d), h * 60 + mi};
  }
  return true;
}

// "P1D", "PT1H30M", "P1W": in minuti
static long leggiDurata(const char* v) {
  long tot = 0, n = 0;
  bool neg = *v == '-';
  for (const char* p = v; *p; p++) {
    if (isdigit((unsigned char)*p)) n = n * 10 + (*p - '0');
    else {
      if (*p == 'W') tot += n * 7 * 1440;
      else if (*p == 'D') tot += n * 1440;
      else if (*p == 'H') tot += n * 60;
      else if (*p == 'M') tot += n;
      n = 0;
    }
  }
  return neg ? -tot : tot;
}

// ============================================================
// Lettura di un file iCalendar a pezzi
// ============================================================
struct Occ {
  uint8_t cal;
  uint32_t uid;
  int64_t chiave;       // giorno * 1440 + minuto della ricorrenza originale (per RECURRENCE-ID)
  bool sostituta;       // viene da un VEVENT con RECURRENCE-ID
  int32_t g0, g1;       // primo e ultimo giorno
  int16_t min0, min1;   // -1 = giorno intero
  char tit[104];
  char luogo[104];
};

struct Regola {
  char freq = 0;        // D W M Y, 0 = nessuna
  int intervallo = 1, conta = 0;
  bool haFine = false;
  DT fine{};
  uint8_t giorni[16]; int8_t ord[16]; int nGiorni = 0;   // BYDAY: giorno lun0 e numero (0 = tutti)
  int8_t giorniMese[8]; int nGiorniMese = 0;              // BYMONTHDAY
  uint8_t mesi[12]; int nMesi = 0;                        // BYMONTH
};

static uint32_t hash(const char* s) {  // FNV-1a
  uint32_t h = 2166136261u;
  for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
  return h;
}

// Testo iCalendar: \n \, \; \\ ; "|" e a capo diventano spazi; al massimo 50 caratteri (UTF-8)
static void testo(const char* v, char* out, size_t max) {
  size_t o = 0;
  int car = 0;
  for (const char* p = v; *p && o + 4 < max; p++) {
    char c = *p;
    if (c == '\\' && p[1]) {
      p++;
      c = (*p == 'n' || *p == 'N') ? ' ' : *p;
    }
    if (c == '|' || c == '\r' || c == '\n' || c == '\t') c = ' ';
    if (c == ' ' && (o == 0 || out[o - 1] == ' ')) continue;
    if (((uint8_t)c & 0xC0) != 0x80 && ++car > 50) break;
    out[o++] = c;
  }
  while (o && out[o - 1] == ' ') o--;
  out[o] = 0;
}

class Lettore {
 public:
  Occ* occ;
  int nOcc = 0;
  bool pieno = false;
  int32_t w0, w1;       // finestra: primo e ultimo giorno del mese
  uint8_t cal;
  int eventi = 0;

  void dati(const char* p, size_t n) {
    for (size_t i = 0; i < n; i++) {
      char c = p[i];
      if (c == '\n') { finita(); continue; }
      if (c == '\r') continue;
      if (lr + 1 < sizeof(riga)) riga[lr++] = c;
    }
  }
  void fine() {
    finita();
    if (lp) { attesa[lp] = 0; elabora(attesa); lp = 0; }
  }

 private:
  char riga[CAL_RIGA]; size_t lr = 0;      // riga fisica in arrivo
  char attesa[CAL_RIGA]; size_t lp = 0;    // riga logica (con le continuazioni) in attesa
  int livello = 0;                         // 1 = dentro un VEVENT, >1 = dentro un suo sotto-blocco (VALARM)
  // VEVENT in lettura
  char tit[104], luogo[104];
  uint32_t uid;
  DT inizio, fineDT; bool haInizio, haFine, inizioData;
  long durata; bool haDurata;
  Regola rr;
  std::vector<int64_t> escluse;
  bool haRid, annullato;
  int64_t rid;

  void finita() {
    riga[lr] = 0;
    if (lr && (riga[0] == ' ' || riga[0] == '\t')) {  // continuazione della riga precedente
      size_t k = std::min(lr - 1, sizeof(attesa) - 1 - lp);
      memcpy(attesa + lp, riga + 1, k);
      lp += k;
    } else {
      if (lp) { attesa[lp] = 0; elabora(attesa); }
      memcpy(attesa, riga, lr);
      lp = lr;
    }
    lr = 0;
  }

  void inizia() {
    tit[0] = luogo[0] = 0;
    uid = 0;
    haInizio = haFine = haDurata = haRid = annullato = inizioData = false;
    durata = 0;
    rr = Regola();
    escluse.clear();
  }

  void elabora(char* l) {
    // NOME;PARAMETRI:VALORE (i due punti dentro un parametro tra virgolette non contano)
    char* v = nullptr;
    bool q = false;
    for (char* p = l; *p; p++) {
      if (*p == '"') q = !q;
      else if (*p == ':' && !q) { *p = 0; v = p + 1; break; }
    }
    if (!v) return;
    char* par = strchr(l, ';');
    if (par) *par++ = 0;
    for (char* p = l; *p; p++) *p = toupper((unsigned char)*p);
    if (!strcmp(l, "BEGIN")) {
      if (livello) livello++;
      else if (!strcmp(v, "VEVENT")) { livello = 1; inizia(); }
      return;
    }
    if (!strcmp(l, "END")) {
      if (livello == 1 && !strcmp(v, "VEVENT")) { livello = 0; chiudi(); }
      else if (livello > 1) livello--;
      return;
    }
    if (livello != 1) return;
    bool data;
    if (!strcmp(l, "SUMMARY")) testo(v, tit, sizeof(tit));
    else if (!strcmp(l, "LOCATION")) testo(v, luogo, sizeof(luogo));
    else if (!strcmp(l, "UID")) uid = hash(v);
    else if (!strcmp(l, "STATUS")) annullato = !strcasecmp(v, "CANCELLED");
    else if (!strcmp(l, "DTSTART")) haInizio = leggiDT(v, inizio, inizioData);
    else if (!strcmp(l, "DTEND")) haFine = leggiDT(v, fineDT, data);
    else if (!strcmp(l, "DURATION")) { durata = leggiDurata(v); haDurata = true; }
    else if (!strcmp(l, "RRULE")) regola(v);
    else if (!strcmp(l, "RECURRENCE-ID")) {
      DT d;
      if (leggiDT(v, d, data)) { rid = (int64_t)d.g * 1440 + (d.min < 0 ? 0 : d.min); haRid = true; }
    } else if (!strcmp(l, "EXDATE")) {
      for (char* t = strtok(v, ","); t; t = strtok(nullptr, ",")) {
        DT d;
        if (leggiDT(t, d, data) && escluse.size() < 400) escluse.push_back((int64_t)d.g * 1440 + (d.min < 0 ? 0 : d.min));
      }
    }
  }

  static int giornoSett(const char* s) {
    static const char* const N[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
    for (int i = 0; i < 7; i++) if (!strncmp(s, N[i], 2)) return i;
    return -1;
  }

  void regola(char* v) {
    for (char* t = strtok(v, ";"); t; t = strtok(nullptr, ";")) {
      char* val = strchr(t, '=');
      if (!val) continue;
      *val++ = 0;
      if (!strcmp(t, "FREQ"))
        rr.freq = !strcmp(val, "DAILY") ? 'D' : !strcmp(val, "WEEKLY") ? 'W' : !strcmp(val, "MONTHLY") ? 'M'
                : !strcmp(val, "YEARLY") ? 'Y' : '?';
      else if (!strcmp(t, "INTERVAL")) rr.intervallo = std::max(1, atoi(val));
      else if (!strcmp(t, "COUNT")) rr.conta = atoi(val);
      else if (!strcmp(t, "UNTIL")) { bool d; rr.haFine = leggiDT(val, rr.fine, d); }
      else if (!strcmp(t, "BYDAY")) {
        for (char* p = val; *p && rr.nGiorni < 16;) {
          char* e = strchr(p, ',');
          if (e) *e = 0;
          int n = atoi(p);
          const char* s = p;
          while (*s == '+' || *s == '-' || isdigit((unsigned char)*s)) s++;
          int g = giornoSett(s);
          if (g >= 0) { rr.giorni[rr.nGiorni] = g; rr.ord[rr.nGiorni++] = n; }
          if (!e) break;
          p = e + 1;
        }
      } else if (!strcmp(t, "BYMONTHDAY")) {
        for (char* p = val; *p && rr.nGiorniMese < 8;) {
          char* e = strchr(p, ',');
          rr.giorniMese[rr.nGiorniMese++] = atoi(p);
          if (!e) break;
          p = e + 1;
        }
      } else if (!strcmp(t, "BYMONTH")) {
        for (char* p = val; *p && rr.nMesi < 12;) {
          char* e = strchr(p, ',');
          int m = atoi(p);
          if (m >= 1 && m <= 12) rr.mesi[rr.nMesi++] = m;
          if (!e) break;
          p = e + 1;
        }
      }
    }
  }

  // ricorrenza che parte il giorno g: se tocca il mese la aggiunge
  void aggiungi(int32_t g, long durMin) {
    int32_t g0 = g, g1;
    int16_t m0 = inizio.min, m1 = -1;
    if (inizio.min < 0) {
      g1 = g + std::max(1L, durMin / 1440) - 1;   // fine esclusa
    } else {
      long fineMin = (long)g * 1440 + inizio.min + std::max(0L, durMin);
      g1 = (int32_t)((fineMin - (durMin > 0 ? 1 : 0)) / 1440);
      m1 = (int16_t)(fineMin % 1440);
      if (g1 < g0) g1 = g0;
    }
    if (g1 < w0 || g0 > w1) return;
    int64_t chiave = (int64_t)g * 1440 + (inizio.min < 0 ? 0 : inizio.min);
    for (int64_t e : escluse)
      if (e == chiave || (e % 1440 == 0 && e / 1440 == g)) return;
    if (nOcc >= CAL_MAX_OCC) { pieno = true; return; }
    Occ& o = occ[nOcc++];
    o.cal = cal;
    o.uid = uid;
    o.chiave = haRid ? rid : chiave;
    o.sostituta = haRid;
    o.g0 = g0; o.g1 = g1; o.min0 = m0; o.min1 = (inizio.min < 0 || durMin <= 0) ? -1 : m1;
    strlcpy(o.tit, tit, sizeof(o.tit));
    strlcpy(o.luogo, luogo, sizeof(o.luogo));
    eventi++;
  }

  void chiudi() {
    if (!haInizio || annullato) return;
    long dur;  // minuti
    if (haFine) dur = ((long)fineDT.g - inizio.g) * 1440 + ((fineDT.min < 0 ? 0 : fineDT.min) - (inizio.min < 0 ? 0 : inizio.min));
    else if (haDurata) dur = durata;
    else dur = inizio.min < 0 ? 1440 : 0;
    if (!rr.freq || haRid) { aggiungi(inizio.g, dur); return; }
    if (rr.freq == '?') { aggiungi(inizio.g, dur); return; }
    espandi(dur);
  }

  // nth giorno della settimana g del mese (n > 0 dall'inizio, n < 0 dalla fine); 0 se non c'è
  static int nesimo(int y, int m, int g, int n) {
    int gm = giorniMese(y, m);
    if (n > 0) {
      int d = 1 + (g - lun0(giorno(y, m, 1)) + 7) % 7 + (n - 1) * 7;
      return d <= gm ? d : 0;
    }
    int d = gm - (lun0(giorno(y, m, gm)) - g + 7) % 7 + (n + 1) * 7;
    return d >= 1 ? d : 0;
  }

  // giorni del mese (y, m) che la regola sceglie, in ordine
  void giorniDelMese(int y, int m, int dInizio, std::vector<int>& out) {
    out.clear();
    int gm = giorniMese(y, m);
    if (rr.nGiorni) {
      for (int k = 0; k < rr.nGiorni; k++) {
        if (rr.ord[k]) { int d = nesimo(y, m, rr.giorni[k], rr.ord[k]); if (d) out.push_back(d); }
        else for (int d = 1; d <= gm; d++) if (lun0(giorno(y, m, d)) == rr.giorni[k]) out.push_back(d);
      }
    } else if (rr.nGiorniMese) {
      for (int k = 0; k < rr.nGiorniMese; k++) {
        int d = rr.giorniMese[k] > 0 ? rr.giorniMese[k] : gm + 1 + rr.giorniMese[k];
        if (d >= 1 && d <= gm) out.push_back(d);
      }
    } else if (dInizio <= gm) {
      out.push_back(dInizio);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
  }

  void espandi(long dur) {
    const int32_t g0 = inizio.g;
    int y0, m0, d0;
    civile(g0, y0, m0, d0);
    int32_t fineG = rr.haFine ? rr.fine.g : INT32_MAX;
    long durG = std::max(0L, dur / 1440) + 1;
    int fatte = 0;
    // senza COUNT si salta vicino al mese, così le regole vecchie di anni non costano
    auto salto = [&](long periodo) -> long {
      if (rr.conta) return 0;
      long k = ((long)w0 - durG - g0) / periodo - 1;
      return k > 0 ? k : 0;
    };
    auto prendi = [&](int32_t g) -> bool {  // false = finito
      if (g < g0) return true;
      if (g > fineG || g > w1) return false;
      if (rr.conta && fatte >= rr.conta) return false;
      fatte++;
      aggiungi(g, dur);
      return !pieno;
    };
    std::vector<int> gg;
    if (rr.freq == 'D') {
      for (long k = salto(rr.intervallo), giri = 0; giri < CAL_MAX_GIRI; k++, giri++) {
        int32_t g = g0 + k * rr.intervallo;
        if (rr.nGiorni) {
          bool si = false;
          for (int j = 0; j < rr.nGiorni; j++) si |= rr.giorni[j] == lun0(g);
          if (!si) { if (g > w1 || g > fineG) break; continue; }
        }
        if (!prendi(g)) break;
      }
    } else if (rr.freq == 'W') {
      int32_t sett0 = g0 - lun0(g0);
      uint8_t giorniSett[7]; int n = 0;
      if (rr.nGiorni) { for (int j = 0; j < rr.nGiorni; j++) giorniSett[n++] = rr.giorni[j]; std::sort(giorniSett, giorniSett + n); }
      else giorniSett[n++] = lun0(g0);
      bool fine = false;
      for (long k = salto(7L * rr.intervallo), giri = 0; !fine && giri < CAL_MAX_GIRI; k++, giri++) {
        int32_t base = sett0 + k * 7 * rr.intervallo;
        if (base > w1 || base > fineG) break;
        for (int j = 0; j < n && !fine; j++)
          if (j == 0 || giorniSett[j] != giorniSett[j - 1]) fine = !prendi(base + giorniSett[j]);
      }
    } else {
      bool annuale = rr.freq == 'Y';
      long passo = annuale ? 12L * rr.intervallo : rr.intervallo;  // in mesi
      long k = 0;
      if (!rr.conta) {
        int yw, mw, dw;
        civile(w0 - durG, yw, mw, dw);
        long mesi = (yw - y0) * 12L + (mw - m0);
        k = mesi > 0 ? mesi / passo - 1 : 0;
        if (k < 0) k = 0;
      }
      bool fine = false;
      for (long giri = 0; !fine && giri < CAL_MAX_GIRI; k++, giri++) {
        long mm = (m0 - 1) + k * passo;
        int y = y0 + (int)(mm / 12), m = (int)(mm % 12) + 1;
        if (giorno(y, m, 1) > w1 || giorno(y, m, 1) > fineG) break;
        // annuale: i mesi di BYMONTH, altrimenti quello di DTSTART
        int mesi[12], nm = 0;
        if (annuale && rr.nMesi) { for (int j = 0; j < rr.nMesi; j++) mesi[nm++] = rr.mesi[j]; std::sort(mesi, mesi + nm); }
        else mesi[nm++] = m;
        for (int j = 0; j < nm && !fine; j++) {
          giorniDelMese(y, mesi[j], d0, gg);
          for (int d : gg) if ((fine = !prendi(giorno(y, mesi[j], d)))) break;
        }
      }
    }
  }
};

// ============================================================
// Fonti: lettura
// ============================================================
struct Corpo { Lettore* l; int stato; size_t byte; };

static esp_err_t evento(esp_http_client_event_t* e) {
  Corpo* c = (Corpo*)e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && c && esp_http_client_get_status_code(e->client) == 200) {
    c->l->dati((const char*)e->data, e->data_len);
    c->byte += e->data_len;
  }
  return ESP_OK;
}

// legge una fonte dentro il lettore; false + errore se non ci riesce
static bool leggiFonte(const Fonte& f, Lettore& l, char* errore, size_t max) {
  if (!f.url[0]) {
    char p[20];
    snprintf(p, sizeof(p), "/cal%u.ics", f.id);
    File h = LittleFS.open(p, "r");
    if (!h) { strlcpy(errore, "file .ics non caricato", max); return false; }
    char buf[512];
    for (int n; (n = h.read((uint8_t*)buf, sizeof(buf))) > 0;) l.dati(buf, n);
    h.close();
    l.fine();
    return true;
  }
  String url = f.url;
  if (url.startsWith("webcal://")) url = "https://" + url.substring(9);
  Corpo c = {&l, 0, 0};
  esp_http_client_config_t cfg = {};
  cfg.url = url.c_str();
  cfg.timeout_ms = 20000;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.event_handler = evento;
  cfg.user_data = &c;
  cfg.buffer_size = 2048;
  cfg.max_redirection_count = 5;
  bool turno = tlsPrendi(30000);   // una connessione HTTPS alla volta (tls_turno.h)
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  if (!h) { if (turno) tlsLascia(); strlcpy(errore, "memoria esaurita", max); return false; }
  esp_err_t err = esp_http_client_perform(h);
  int stato = esp_http_client_get_status_code(h);
  char perche[56];
  if (err != ESP_OK) tlsErrore(h, err, perche, sizeof(perche));
  esp_http_client_cleanup(h);
  if (turno) tlsLascia();
  if (err != ESP_OK) { snprintf(errore, max, "non raggiungibile (%s)", perche); return false; }
  if (stato != 200) { snprintf(errore, max, "il server ha risposto %d", stato); return false; }
  l.fine();
  return true;
}

static bool primaRiga(const Occ& a, const Occ& b) {
  if (a.g0 != b.g0) return a.g0 < b.g0;
  if (a.min0 != b.min0) return a.min0 < b.min0;   // giorno intero (-1) prima
  if (a.cal != b.cal) return a.cal < b.cal;
  return strcmp(a.tit, b.tit) < 0;
}

static void leggiTutto() {
  time_t ora = time(nullptr);
  struct tm t;
  localtime_r(&ora, &t);
  int y = t.tm_year + 1900, m = t.tm_mon + 1;
  Fonte f[CAL_MAX_FONTI];
  xSemaphoreTake(mtx, portMAX_DELAY);
  int n = nFonti;
  memcpy(f, fonti, sizeof(f));
  xSemaphoreGive(mtx);

  Occ* occ = (Occ*)ps_calloc(CAL_MAX_OCC, sizeof(Occ));
  Lettore* l = (Lettore*)ps_malloc(sizeof(Lettore));  // ~2 KB di righe: meglio fuori dallo stack del task
  if (!occ || !l) { free(occ); free(l); return; }
  new (l) Lettore();
  l->occ = occ;
  l->w0 = giorno(y, m, 1);
  l->w1 = giorno(y, m, giorniMese(y, m));
  for (int i = 0; i < n; i++) {
    l->cal = i;
    l->eventi = 0;
    f[i].errore[0] = 0;
    f[i].ok = leggiFonte(f[i], *l, f[i].errore, sizeof(f[i].errore));
    if (f[i].ok && l->pieno) strlcpy(f[i].errore, "troppi eventi questo mese: alcuni mancano", sizeof(f[i].errore));
    f[i].n = l->eventi;
    f[i].ora = ora;
    if (!f[i].ok) Serial.printf("Calendario \"%s\": %s\n", f[i].nome, f[i].errore);
    // dentro il lettore restano pezzi dell'ultima riga: si ricomincia pulito per la fonte dopo
    int nOcc = l->nOcc; bool pieno = l->pieno;
    l->~Lettore();
    new (l) Lettore();
    l->occ = occ; l->nOcc = nOcc; l->pieno = pieno;
    l->w0 = giorno(y, m, 1);
    l->w1 = giorno(y, m, giorniMese(y, m));
  }
  // le ricorrenze modificate (RECURRENCE-ID) prendono il posto di quelle originali
  std::vector<Occ*> righe;
  for (int i = 0; i < l->nOcc; i++) {
    Occ& o = occ[i];
    bool tolta = false;
    if (!o.sostituta)
      for (int j = 0; j < l->nOcc && !tolta; j++)
        tolta = occ[j].sostituta && occ[j].cal == o.cal && occ[j].uid == o.uid && occ[j].chiave == o.chiave;
    if (!tolta) righe.push_back(&o);
  }
  std::sort(righe.begin(), righe.end(), [](Occ* a, Occ* b) { return primaRiga(*a, *b); });

  char mese[8];
  snprintf(mese, sizeof(mese), "%04d-%02d", y, m);
  String cal, ev;
  for (int i = 0; i < n; i++) {
    if (i) cal += '|';
    cal += String(f[i].nome) + ';' + f[i].colore;
  }
  int gm = giorniMese(y, m);
  for (size_t i = 0; i < righe.size() && i < CAL_MAX_RIGHE; i++) {
    const Occ& o = *righe[i];
    int d0 = o.g0 < l->w0 ? 1 : o.g0 - l->w0 + 1;
    int d1 = o.g1 > l->w1 ? gm : o.g1 - l->w0 + 1;
    char ora[12] = "";
    if (o.min0 >= 0) {
      if (o.min1 >= 0 && !(o.g1 == o.g0 && o.min1 <= o.min0))
        snprintf(ora, sizeof(ora), "%02d:%02d-%02d:%02d", o.min0 / 60, o.min0 % 60, o.min1 / 60, o.min1 % 60);
      else
        snprintf(ora, sizeof(ora), "%02d:%02d", o.min0 / 60, o.min0 % 60);
    }
    char r[300];
    snprintf(r, sizeof(r), "%u|%d|%d|%s|%s|%s", o.cal, d0, d1, ora, o.tit, o.luogo);
    if (i) ev += '\n';
    ev += r;
  }
  l->~Lettore();
  free(l);
  free(occ);

  xSemaphoreTake(mtx, portMAX_DELAY);
  // le fonti potrebbero essere cambiate mentre si leggeva: lo stato si copia solo per gli id ancora presenti
  for (int i = 0; i < nFonti; i++)
    for (int j = 0; j < n; j++)
      if (fonti[i].id == f[j].id) {
        fonti[i].ok = f[j].ok; fonti[i].n = f[j].n; fonti[i].ora = f[j].ora;
        strlcpy(fonti[i].errore, f[j].errore, sizeof(fonti[i].errore));
      }
  outMese = mese;
  outCal = cal;
  outEventi = ev;
  xSemaphoreGive(mtx);
  nuovo = true;
}

static void calTask(void*) {
  uint32_t ultima = 0;
  bool fatto = false;
  int meseFatto = -1;
  for (;;) {
    bool svegliato = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(30000)) > 0;
    if (!casaOraValida()) continue;
    time_t ora = time(nullptr);
    struct tm t;
    localtime_r(&ora, &t);
    bool rete = WiFi.status() == WL_CONNECTED;
    if (svegliato || !fatto || t.tm_mon != meseFatto || (rete && millis() - ultima >= CAL_OGNI_MS)) {
      leggiTutto();
      ultima = millis();
      fatto = true;
      meseFatto = t.tm_mon;
    }
  }
}

// ============================================================
// Configurazione (NVS "cal", scritta solo quando l'utente cambia le fonti)
// ============================================================
static void carica() {
  String s = prefs.getString("fonti", "");
  JsonDocument d;
  nFonti = 0;
  if (s.length() && !deserializeJson(d, s))
    for (JsonObject o : d.as<JsonArray>()) {
      if (nFonti >= CAL_MAX_FONTI) break;
      Fonte& f = fonti[nFonti++];
      memset(&f, 0, sizeof(f));
      f.id = o["id"] | 0;
      strlcpy(f.nome, o["nome"] | "", sizeof(f.nome));
      strlcpy(f.colore, o["colore"] | "#44739e", sizeof(f.colore));
      strlcpy(f.url, o["url"] | "", sizeof(f.url));
    }
}

static void salva() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < nFonti; i++) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = fonti[i].id;
    o["nome"] = fonti[i].nome;
    o["colore"] = fonti[i].colore;
    if (fonti[i].url[0]) o["url"] = fonti[i].url;
  }
  String s;
  serializeJson(d, s);
  if (prefs.getString("fonti", "") != s) prefs.putString("fonti", s);
}

static bool coloreOk(const char* c) {
  if (strlen(c) != 7 || c[0] != '#') return false;
  for (int i = 1; i < 7; i++) if (!isxdigit((unsigned char)c[i])) return false;
  return true;
}

bool calImposta(JsonArrayConst a, String& errore) {
  if (a.size() > CAL_MAX_FONTI) { errore = "Al massimo " + String(CAL_MAX_FONTI) + " calendari"; return false; }
  Fonte nuove[CAL_MAX_FONTI];
  int n = 0;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (JsonObjectConst o : a) {
    Fonte& f = nuove[n];
    memset(&f, 0, sizeof(f));
    f.id = o["id"] | 0;
    String nome = o["nome"] | "", colore = o["colore"] | "#44739e", url = o["url"] | "";
    nome.trim(); url.trim();
    if (!nome.length()) { errore = "Manca il nome del calendario"; break; }
    if (nome.indexOf('|') >= 0 || nome.indexOf(';') >= 0) { errore = "Il nome non può contenere | o ;"; break; }
    if (!coloreOk(colore.c_str())) { errore = "Colore non valido"; break; }
    if (url.length() && !url.startsWith("https://") && !url.startsWith("webcal://") && !url.startsWith("http://")) {
      errore = "Il link deve iniziare con https:// o webcal://"; break;
    }
    if (url.length() >= sizeof(f.url)) { errore = "Link troppo lungo"; break; }
    strlcpy(f.nome, nome.c_str(), sizeof(f.nome));
    strlcpy(f.colore, colore.c_str(), sizeof(f.colore));
    strlcpy(f.url, url.c_str(), sizeof(f.url));
    if (!f.id) {  // nuova: primo id libero
      for (int id = 1; id < 256 && !f.id; id++) {
        bool usato = false;
        for (int j = 0; j < nFonti; j++) usato |= fonti[j].id == id;
        for (int j = 0; j < n; j++) usato |= nuove[j].id == id;
        if (!usato) f.id = id;
      }
    }
    for (int j = 0; j < nFonti; j++)  // lo stato dell'ultima lettura resta
      if (fonti[j].id == f.id) { f.ok = fonti[j].ok; f.n = fonti[j].n; f.ora = fonti[j].ora; strlcpy(f.errore, fonti[j].errore, sizeof(f.errore)); }
    n++;
  }
  if (errore.length()) { xSemaphoreGive(mtx); return false; }
  // i file delle fonti tolte o diventate link non servono più
  for (int j = 0; j < nFonti; j++) {
    bool resta = false;
    for (int i = 0; i < n; i++) resta |= nuove[i].id == fonti[j].id && !nuove[i].url[0];
    char p[20];
    snprintf(p, sizeof(p), "/cal%u.ics", fonti[j].id);
    if (!resta && LittleFS.exists(p)) LittleFS.remove(p);
  }
  memcpy(fonti, nuove, sizeof(fonti));
  nFonti = n;
  salva();
  xSemaphoreGive(mtx);
  calAggiorna();
  return true;
}

// elenco attuale come JSON, con una fonte cambiata (id trovato), aggiunta (id 0 o nuovo) o tolta (togli)
static void elenco(JsonArray a, JsonObjectConst cambia, uint8_t togli) {
  bool messa = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int i = 0; i < nFonti; i++) {
    if (fonti[i].id == togli) continue;
    if (!cambia.isNull() && (cambia["id"] | 0) == fonti[i].id) { a.add(cambia); messa = true; continue; }
    JsonObject o = a.add<JsonObject>();
    o["id"] = fonti[i].id;
    o["nome"] = fonti[i].nome;
    o["colore"] = fonti[i].colore;
    o["url"] = fonti[i].url;
  }
  xSemaphoreGive(mtx);
  if (!cambia.isNull() && !messa) a.add(cambia);
}

bool calSalva(JsonObjectConst f, String& errore) {
  JsonDocument d;
  elenco(d.to<JsonArray>(), f, 0);
  return calImposta(d.as<JsonArrayConst>(), errore);
}

bool calTogli(uint8_t id) {
  JsonDocument d;
  elenco(d.to<JsonArray>(), JsonObjectConst(), id);
  String e;
  return calImposta(d.as<JsonArrayConst>(), e);
}

bool calSalvaFile(uint8_t id, const uint8_t* dati, size_t len, String& errore) {
  bool c = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int i = 0; i < nFonti; i++) c |= fonti[i].id == id && !fonti[i].url[0];
  xSemaphoreGive(mtx);
  if (!c) { errore = "Calendario sconosciuto (salvalo prima, senza link)"; return false; }
  if (len < 15 || memcmp(dati, "BEGIN:VCALENDAR", 15)) { errore = "Il file non è un calendario .ics"; return false; }
  char p[20];
  snprintf(p, sizeof(p), "/cal%u.ics", id);
  File f = LittleFS.open(p, "w");
  if (!f || f.write(dati, len) != len) { if (f) f.close(); errore = "Scrittura del file non riuscita"; return false; }
  f.close();
  calAggiorna();
  return true;
}

void calFileDaTenere(void (*f)(const char* path)) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int i = 0; i < nFonti; i++)
    if (!fonti[i].url[0]) {
      char p[20];
      snprintf(p, sizeof(p), "/cal%u.ics", fonti[i].id);
      f(p);
    }
  xSemaphoreGive(mtx);
}

// ============================================================
void calBegin() {
  mtx = xSemaphoreCreateMutex();
  prefs.begin("cal", false);
  carica();
  // 10 KB: con 8 KB, misurati il 2026-12-10, restavano 1,1 KB liberi al minimo (HTTPS + lettura degli .ics)
  xTaskCreatePinnedToCore(calTask, "calendario", 10240, nullptr, 1, &task, 0);
}

void calAggiorna() {
  if (task) xTaskNotifyGive(task);
}

void calPoll() {
  if (!nuovo) return;
  nuovo = false;
  uiCalendario();
}

// JSON dei calendari per pagina e pannelli: mese, colori, eventi già pronti e, per ogni fonte, nome, colore,
// link (o file caricato) ed esito dell'ultima lettura.
void calJson(JsonObject o) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  o["mese"] = outMese;
  o["calendari"] = outCal;
  o["eventi"] = outEventi;
  JsonArray a = o["fonti"].to<JsonArray>();
  for (int i = 0; i < nFonti; i++) {
    const Fonte& f = fonti[i];
    JsonObject j = a.add<JsonObject>();
    j["id"] = f.id;
    j["nome"] = (const char*)f.nome;     // con il cast ArduinoJson copia (un char[] const lo terrebbe come puntatore)
    j["colore"] = (const char*)f.colore;
    j["url"] = (const char*)f.url;
    if (!f.url[0]) {
      char p[20];
      snprintf(p, sizeof(p), "/cal%u.ics", f.id);
      j["file"] = LittleFS.exists(p);
    }
    if (f.ora) {
      j["ok"] = f.ok;
      j["n"] = f.n;
      j["ora"] = (uint32_t)f.ora;
    }
    if (f.errore[0]) j["errore"] = (const char*)f.errore;
  }
  xSemaphoreGive(mtx);
}

void calPrint() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (!nFonti) Serial.println("Calendari: nessuno (pagina web -> Impostazioni -> Collegamenti -> Calendari)");
  for (int i = 0; i < nFonti; i++) {
    const Fonte& f = fonti[i];
    Serial.printf("Calendario %u \"%s\" %s: %s", f.id, f.nome, f.colore, f.url[0] ? "link" : "file");
    if (f.ora) Serial.printf(", %d eventi questo mese%s%s", f.n, f.errore[0] ? " - " : "", f.errore);
    Serial.println();
  }
  Serial.printf("Mese %s:\n%s\n", outMese.c_str(), outEventi.c_str());
  xSemaphoreGive(mtx);
}
