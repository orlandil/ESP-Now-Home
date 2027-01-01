// ESP rete — dispositivi Tuya in locale (vedi tuya.h). Protocollo ricavato da tinytuya (jasonacox/tinytuya, MIT).
//
// Trame:
//   3.3  000055AA seq cmd len | [retcode dal dispositivo] | ["3.3"+12 zeri] AES-ECB(chiave, json) | CRC32 | 0000AA55
//   3.4  000055AA seq cmd len | [retcode] | AES-ECB(chiave di sessione, ["3.4"+12 zeri] json) | HMAC-SHA256 | 0000AA55
//   3.5  00006699 0000 seq cmd len | iv(12) | AES-GCM(chiave di sessione, [retcode] ["3.5"+12 zeri] json) | tag(16) | 00009966
// La versione ("3.x" + 12 zeri) non c'è nei comandi di NO_VERSIONE. In 3.4 e 3.5 la chiave di sessione si negozia a
// ogni collegamento (comandi 3, 4, 5) con la chiave locale: nonce nostro, nonce del dispositivo con l'HMAC del
// nostro, HMAC del suo; chiave = cifratura dei due nonce in XOR (ECB in 3.4, GCM con iv = i primi 12 byte del
// nostro nonce in 3.5).
#include "tuya.h"
#include "core.h"
#include <WiFi.h>
#include <Preferences.h>
#include <esp_random.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <time.h>
#include <psa/crypto.h>

#define TY_MAX         16          // dispositivi Tuya
#define TY_PORTA       6668
#define TY_BATTITO_MS  10000       // il dispositivo chiude un collegamento muto dopo ~30 s
#define TY_SILENZIO_MS 35000
#define TY_RIPROVA_MS  15000
#define TY_RISPOSTA_MS 6000        // comando senza conferma: "non risponde"
#define TY_CONNETTI_MS 5000
#define TY_RX          2048
#define TY_TESTO       768
#define TY_CODA        16

enum : uint32_t { C_NEG_INIZIO = 3, C_NEG_RISPOSTA = 4, C_NEG_FINE = 5, C_COMANDO = 7, C_STATO = 8, C_BATTITO = 9,
                  C_CHIEDI = 10, C_COMANDO_NUOVO = 13, C_CHIEDI_NUOVO = 16 };

// ============================================================
// Dispositivi (salvati in NVS, namespace "tuya", chiave "disp")
// ============================================================
struct __attribute__((packed)) TySalvato {
  char id[26];
  char chiave[17];
  uint32_t ip;
  uint8_t ver;              // 33, 34, 35
  uint8_t sw;               // dp dell'interruttore, 0 = nessuno
  uint16_t nodeR, nodeS;    // relè e misure nel registro (0 = nessuno)
  uint8_t nMis;
  MisTuya mis[TY_MIS];
};
static TySalvato disp[TY_MAX];
static int nDisp = 0;

// stato in loop
struct TyStato {
  bool online, on, conOn;
  uint32_t eWh, eSalvati;   // energia sommata dagli add_ele (Wh) e quanta è già in NVS
  uint32_t eSalvatoAt;
  bool valido[TY_MIS];
  int32_t v[TY_MIS];
  char errore[48];
};
static TyStato st[TY_MAX];

static Preferences prefs;
static SemaphoreHandle_t mtx;
static TaskHandle_t task;
static QueueHandle_t qOut, qIn;
static volatile uint32_t gen = 1;   // cambia con i dispositivi: il task ricomincia
static volatile bool cambiato = false;

// da loop al task
struct Uscita { char id[26]; uint16_t node, tag; uint8_t dp; bool val; };
// dal task a loop
enum InTipo : uint8_t { I_STATO, I_ONLINE, I_OFFLINE, I_RISULTATO, I_IP };
struct Entrata { uint8_t tipo; bool ok, scaduto; uint16_t node, tag; uint32_t ip; uint8_t ver; char id[26]; char testo[TY_TESTO]; };

struct RispLocale { uint16_t node, tag; uint8_t ack; };
static RispLocale rispLocali[8];
static int nRispLocali = 0;

static void mandaInLoop(Entrata* in) {
  if (xQueueSend(qIn, &in, pdMS_TO_TICKS(500)) != pdTRUE) free(in);
}
static Entrata* nuovaEntrata(uint8_t tipo, const char* id) {
  Entrata* in = (Entrata*)ps_calloc(1, sizeof(Entrata));
  if (in) { in->tipo = tipo; strlcpy(in->id, id, sizeof(in->id)); }
  return in;
}

// ============================================================
// Cifratura
// ============================================================
static psa_key_id_t chiavePsa(const uint8_t* k, psa_key_type_t tipo, psa_algorithm_t alg, psa_key_usage_t uso) {
  static bool pronto = false;
  if (!pronto) pronto = psa_crypto_init() == PSA_SUCCESS;
  psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&a, tipo);
  psa_set_key_bits(&a, 128);
  psa_set_key_algorithm(&a, alg);
  psa_set_key_usage_flags(&a, uso);
  psa_key_id_t id = 0;
  if (psa_import_key(&a, k, 16, &id) != PSA_SUCCESS) return 0;
  return id;
}
// AES-128-ECB senza padding, n multiplo di 16 (anche sul posto: si passa da un buffer temporaneo)
static void ecb(const uint8_t* k, const uint8_t* in, uint8_t* out, size_t n, bool cifra) {
  psa_key_id_t id = chiavePsa(k, PSA_KEY_TYPE_AES, PSA_ALG_ECB_NO_PADDING, cifra ? PSA_KEY_USAGE_ENCRYPT : PSA_KEY_USAGE_DECRYPT);
  uint8_t* tmp = (uint8_t*)malloc(n);
  size_t o = 0;
  if (id && tmp && (cifra ? psa_cipher_encrypt(id, PSA_ALG_ECB_NO_PADDING, in, n, tmp, n, &o)
                          : psa_cipher_decrypt(id, PSA_ALG_ECB_NO_PADDING, in, n, tmp, n, &o)) == PSA_SUCCESS && o == n)
    memcpy(out, tmp, n);
  else memset(out, 0, n);
  free(tmp);
  if (id) psa_destroy_key(id);
}
// PKCS#7: restituisce la lunghezza cifrata (multiplo di 16)
static size_t ecbCifra(const uint8_t* k, const uint8_t* in, size_t n, uint8_t* out) {
  size_t tot = (n / 16 + 1) * 16;
  memmove(out, in, n);
  memset(out + n, (int)(tot - n), tot - n);
  ecb(k, out, out, tot, true);
  return tot;
}
static int ecbDecifra(const uint8_t* k, const uint8_t* in, size_t n, uint8_t* out) {
  if (!n || n % 16) return -1;
  ecb(k, in, out, n, false);
  uint8_t p = out[n - 1];
  return p >= 1 && p <= 16 ? (int)(n - p) : (int)n;
}
// AES-128-GCM, iv di 12 byte, tag di 16 subito dopo il testo cifrato (out: n + 16 byte; in decifra: in = cifrato + tag)
static bool gcm(const uint8_t* k, bool cifra, const uint8_t* iv, const uint8_t* aad, size_t nAad, const uint8_t* in,
                size_t n, uint8_t* out) {
  psa_key_id_t id = chiavePsa(k, PSA_KEY_TYPE_AES, PSA_ALG_GCM, cifra ? PSA_KEY_USAGE_ENCRYPT : PSA_KEY_USAGE_DECRYPT);
  if (!id) return false;
  size_t o = 0;
  psa_status_t s = cifra ? psa_aead_encrypt(id, PSA_ALG_GCM, iv, 12, aad, nAad, in, n, out, n + 16, &o)
                         : psa_aead_decrypt(id, PSA_ALG_GCM, iv, 12, aad, nAad, in, n + 16, out, n, &o);
  psa_destroy_key(id);
  return s == PSA_SUCCESS;
}
static void hmac256(const uint8_t* k, const uint8_t* in, size_t n, uint8_t* out) {
  psa_key_id_t id = chiavePsa(k, PSA_KEY_TYPE_HMAC, PSA_ALG_HMAC(PSA_ALG_SHA_256), PSA_KEY_USAGE_SIGN_MESSAGE);
  size_t o = 0;
  if (!id || psa_mac_compute(id, PSA_ALG_HMAC(PSA_ALG_SHA_256), in, n, out, 32, &o) != PSA_SUCCESS) memset(out, 0, 32);
  if (id) psa_destroy_key(id);
}
static uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFF;
  while (n--) {
    c ^= *p++;
    for (int b = 0; b < 8; b++) c = (c >> 1) ^ (0xEDB88320 & (0 - (c & 1)));
  }
  return ~c;
}
static void be32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

// ============================================================
// Task: un collegamento per dispositivo
// ============================================================
enum Fase : uint8_t { F_CHIUSO, F_CONNETTE, F_NEGOZIA, F_PRONTO };
struct Attesa { uint16_t node, tag; uint32_t da; };
struct TyRt {
  int fd = -1;
  Fase fase = F_CHIUSO;
  uint8_t chiave[16];       // locale, poi quella di sessione (3.4, 3.5)
  uint8_t nonce[16];
  uint32_t seq = 1;
  uint32_t da = 0, ultimoRx = 0, ultimoTx = 0, prossimo = 0;
  uint8_t* rx = nullptr;
  size_t nRx = 0;
  bool online = false;
  Attesa attese[4];
  int nAttese = 0;
  // diagnostica (letta da loop per la pagina)
  volatile uint32_t trame = 0, scarti = 0, stati = 0, ultimoCmd = 0;
};
static TySalvato cfg[TY_MAX];   // copia del task
static int nCfg = 0;
static TyRt trt[TY_MAX];
// md5("yGAdlopoPVldABfn"): chiave fissa degli annunci UDP
static const uint8_t chiaveUdp[16] = {0x6c, 0x1e, 0xc8, 0xe2, 0xbb, 0x9b, 0xb5, 0x9a, 0xb5, 0x0b, 0x0d, 0xaf, 0x64, 0x9b, 0x41, 0x0a};
static int udp[2] = {-1, -1};

static bool senzaVersione(uint32_t c) {
  return c == C_CHIEDI || c == C_CHIEDI_NUOVO || c == 18 || c == C_BATTITO || c == C_NEG_INIZIO || c == C_NEG_RISPOSTA ||
         c == C_NEG_FINE || c == 0x40;
}

// Trama pronta da mandare in out (almeno pl + 96 byte); restituisce la lunghezza
static size_t impacchetta(int k, uint32_t cmd, const uint8_t* pl, size_t n, uint8_t* out) {
  const TySalvato& c = cfg[k];
  TyRt& r = trt[k];
  uint8_t vh[15] = {};
  vh[0] = '3'; vh[1] = '.'; vh[2] = '0' + c.ver % 10;
  bool conV = !senzaVersione(cmd);
  uint8_t* tmp = (uint8_t*)alloca(n + 15 + 16);
  size_t m = 0;
  if (c.ver >= 34 && conV) { memcpy(tmp, vh, 15); m = 15; }
  if (c.ver >= 34) { memcpy(tmp + m, pl, n); m += n; }
  if (c.ver >= 35) {
    size_t len = 12 + m + 16;
    be32(out, 0x00006699); out[4] = out[5] = 0; be32(out + 6, r.seq++); be32(out + 10, cmd); be32(out + 14, len);
    uint8_t* iv = out + 18;
    esp_fill_random(iv, 12);
    gcm(r.chiave, true, iv, out + 4, 14, tmp, m, out + 30);
    be32(out + 30 + m + 16, 0x00009966);
    return 30 + m + 16 + 4;
  }
  size_t p = 16;
  if (c.ver >= 34) p += ecbCifra(r.chiave, tmp, m, out + 16);
  else {
    if (conV) { memcpy(out + p, vh, 15); p += 15; }
    p += ecbCifra(r.chiave, pl, n, out + p);
  }
  size_t coda = c.ver >= 34 ? 36 : 8;
  be32(out, 0x000055AA); be32(out + 4, r.seq++); be32(out + 8, cmd); be32(out + 12, p - 16 + coda);
  if (c.ver >= 34) hmac256(r.chiave, out, p, out + p);
  else be32(out + p, crc32(out, p));
  be32(out + p + coda - 4, 0x0000AA55);
  return p + coda;
}

static bool manda(int k, uint32_t cmd, const uint8_t* pl, size_t n) {
  if (trt[k].fd < 0 || n > 600) return false;
  uint8_t out[720];
  size_t l = impacchetta(k, cmd, pl, n, out);
  if (send(trt[k].fd, out, l, 0) != (ssize_t)l) return false;
  trt[k].ultimoTx = millis();
  return true;
}
static bool manda(int k, uint32_t cmd, const char* json) {
  return manda(k, cmd, (const uint8_t*)json, strlen(json));
}

static void chiudi(int k, const char* perche) {
  TyRt& r = trt[k];
  if (r.fd >= 0) close(r.fd);
  r.fd = -1;
  r.fase = F_CHIUSO;
  r.nRx = 0;
  r.prossimo = millis() + TY_RIPROVA_MS;
  for (int a = 0; a < r.nAttese; a++) {
    Entrata* in = nuovaEntrata(I_RISULTATO, cfg[k].id);
    if (in) { in->node = r.attese[a].node; in->tag = r.attese[a].tag; in->scaduto = true; mandaInLoop(in); }
  }
  r.nAttese = 0;
  if (r.online) {
    r.online = false;
    Entrata* in = nuovaEntrata(I_OFFLINE, cfg[k].id);
    if (in) { strlcpy(in->testo, perche, sizeof(in->testo)); mandaInLoop(in); }
  }
}

static void chiediStato(int k) {
  if (cfg[k].ver >= 34) { manda(k, C_CHIEDI_NUOVO, "{}"); return; }
  char j[160];
  snprintf(j, sizeof(j), "{\"gwId\":\"%s\",\"devId\":\"%s\",\"uid\":\"%s\",\"t\":\"%ld\"}", cfg[k].id, cfg[k].id,
           cfg[k].id, (long)time(nullptr));
  manda(k, C_CHIEDI, j);
}

static void pronto(int k) {
  TyRt& r = trt[k];
  r.fase = F_PRONTO;
  if (!r.online) {
    r.online = true;
    Entrata* in = nuovaEntrata(I_ONLINE, cfg[k].id);
    if (in) mandaInLoop(in);
  }
  chiediStato(k);
}

static void connetti(int k) {
  TyRt& r = trt[k];
  r.prossimo = millis() + TY_RIPROVA_MS;
  if (!cfg[k].ip) return;
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) return;
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  int uno = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &uno, sizeof(uno));
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(TY_PORTA);
  a.sin_addr.s_addr = cfg[k].ip;
  if (connect(fd, (sockaddr*)&a, sizeof(a)) < 0 && errno != EINPROGRESS) { close(fd); return; }
  r.fd = fd;
  r.fase = F_CONNETTE;
  r.da = r.ultimoRx = millis();
  r.seq = 1;
  r.nRx = 0;
  memcpy(r.chiave, cfg[k].chiave, 16);
}

static void collegato(int k) {
  TyRt& r = trt[k];
  r.ultimoRx = millis();
  if (cfg[k].ver >= 34) {
    esp_fill_random(r.nonce, 16);
    r.fase = F_NEGOZIA;
    if (!manda(k, C_NEG_INIZIO, r.nonce, 16)) chiudi(k, "invio non riuscito");
  } else pronto(k);
}

// risposta del dispositivo al nostro nonce: controlla il suo HMAC, manda il nostro e calcola la chiave di sessione
static void negoziato(int k, const uint8_t* p, size_t n) {
  TyRt& r = trt[k];
  const uint8_t* reale = (const uint8_t*)cfg[k].chiave;
  uint8_t chiaro[64];
  if (cfg[k].ver == 34) {
    int m = n <= sizeof(chiaro) ? ecbDecifra(reale, p, n, chiaro) : -1;
    if (m < 48) { chiudi(k, "chiave rifiutata"); return; }
    p = chiaro;
  } else if (n < 48) { chiudi(k, "chiave rifiutata"); return; }
  uint8_t h[32];
  hmac256(reale, r.nonce, 16, h);
  if (memcmp(h, p + 16, 32)) { chiudi(k, "chiave sbagliata"); return; }
  uint8_t remoto[16];
  memcpy(remoto, p, 16);
  hmac256(reale, remoto, 16, h);
  if (!manda(k, C_NEG_FINE, h, 32)) { chiudi(k, "invio non riuscito"); return; }
  uint8_t x[16];
  for (int b = 0; b < 16; b++) x[b] = r.nonce[b] ^ remoto[b];
  if (cfg[k].ver == 34) ecb(reale, x, r.chiave, 16, true);
  else {
    uint8_t c[32];
    gcm(reale, true, r.nonce, nullptr, 0, x, 16, c);
    memcpy(r.chiave, c, 16);
  }
  pronto(k);
}

// una trama arrivata (già controllata): JSON di stato a loop, conferme dei comandi
static void trama(int k, uint32_t cmd, uint32_t rc, uint8_t* body, size_t n) {
  TyRt& r = trt[k];
  if (cmd == C_NEG_RISPOSTA && r.fase == F_NEGOZIA) { negoziato(k, body, n); return; }
  if (r.fase != F_PRONTO) return;
  // da qui il corpo è il JSON (con la versione davanti in 3.3, cifrato in 3.3 e 3.4)
  uint8_t* testo = body;
  int m = n;
  if (cfg[k].ver == 34 && n) {
    m = ecbDecifra(r.chiave, body, n, body);
    if (m < 0) return;
  }
  if (m >= 15 && testo[0] == '3' && testo[1] == '.') { testo += 15; m -= 15; }
  if (cfg[k].ver < 34 && m > 0) {
    m = ecbDecifra(r.chiave, testo, m, testo);
    if (m < 0) return;
  }
  if ((cmd == C_COMANDO || cmd == C_COMANDO_NUOVO) && r.nAttese) {
    Entrata* in = nuovaEntrata(I_RISULTATO, cfg[k].id);
    if (in) { in->node = r.attese[0].node; in->tag = r.attese[0].tag; in->ok = rc == 0; mandaInLoop(in); }
    for (int a = 1; a < r.nAttese; a++) r.attese[a - 1] = r.attese[a];
    r.nAttese--;
  }
  if (m > 2 && m < TY_TESTO && testo[0] == '{') {
    r.stati++;
    Entrata* in = nuovaEntrata(I_STATO, cfg[k].id);
    // ok = mandato da sé (cambio o resoconto): solo lì add_ele sono Wh nuovi; nella risposta a "dimmi lo stato" c'è
    // l'ultimo già mandato e sommarlo lo conterebbe due volte
    if (in) { memcpy(in->testo, testo, m); in->testo[m] = 0; in->ok = cmd == C_STATO; mandaInLoop(in); }
  }
}

// trame complete nel buffer di ricezione
static void leggiTrame(int k) {
  TyRt& r = trt[k];
  for (;;) {
    size_t i = 0;
    while (i + 4 <= r.nRx && !(r.rx[i] == 0 && r.rx[i + 1] == 0 && ((r.rx[i + 2] == 0x55 && r.rx[i + 3] == 0xAA) ||
                                                                       (r.rx[i + 2] == 0x66 && r.rx[i + 3] == 0x99)))) i++;
    if (i) { memmove(r.rx, r.rx + i, r.nRx - i); r.nRx -= i; }
    if (r.nRx < 20) return;
    uint8_t* f = r.rx;
    bool g = f[2] == 0x66;
    size_t len = rd32(f + (g ? 14 : 12));
    size_t tot = g ? 18 + len + 4 : 16 + len;
    if (len > TY_RX - 24) { chiudi(k, "trama troppo lunga"); return; }
    if (r.nRx < tot) return;
    uint32_t cmd = rd32(f + (g ? 10 : 8));
    if (g) {
      if (len >= 12 + 16 + 4) {
        size_t nc = len - 12 - 16;
        uint8_t* chiaro = (uint8_t*)malloc(nc);
        // durante la negoziazione la risposta è cifrata con la chiave locale
        const uint8_t* ch = r.fase == F_NEGOZIA ? (const uint8_t*)cfg[k].chiave : r.chiave;
        if (chiaro && gcm(ch, false, f + 18, f + 4, 14, f + 30, nc, chiaro)) {
          r.trame++;
          r.ultimoCmd = cmd;
          trama(k, cmd, rd32(chiaro), chiaro + 4, nc - 4);
        } else r.scarti++;
        free(chiaro);
      }
    } else {
      size_t coda = cfg[k].ver >= 34 ? 36 : 8;
      if (len >= 4 + coda) {
        bool buona;
        if (cfg[k].ver >= 34) {
          uint8_t h[32];
          const uint8_t* ch = r.fase == F_NEGOZIA ? (const uint8_t*)cfg[k].chiave : r.chiave;
          hmac256(ch, f, tot - coda, h);
          buona = !memcmp(h, f + tot - coda, 32);
        } else buona = crc32(f, tot - coda) == rd32(f + tot - coda);
        if (buona) { r.trame++; r.ultimoCmd = cmd; trama(k, cmd, rd32(f + 16), f + 20, tot - 20 - coda); }
        else r.scarti++;
      }
    }
    if (r.fd < 0) return;   // chiuso da trama()
    memmove(r.rx, r.rx + tot, r.nRx - tot);
    r.nRx -= tot;
  }
}

// dispositivi visti in rete (annunci UDP), anche quelli non aggiunti: per l'elenco dei trovati nel cloud
#define TY_VISTI 32
struct Visto { char id[26]; uint32_t ip; uint8_t ver; };
static Visto visti[TY_VISTI];
static int nVisti = 0;
static volatile uint32_t vistiCambi = 0;

static void ricordaVisto(const char* id, uint32_t ip, uint8_t ver) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  int k = 0;
  while (k < nVisti && strcmp(visti[k].id, id)) k++;
  if (k == nVisti) {
    if (nVisti < TY_VISTI) nVisti++;
    else k = TY_VISTI - 1;
    strlcpy(visti[k].id, id, sizeof(visti[k].id));
    visti[k].ip = 0;
  }
  if (visti[k].ip != ip || visti[k].ver != ver) { visti[k].ip = ip; visti[k].ver = ver; vistiCambi = vistiCambi + 1; }
  xSemaphoreGive(mtx);
}

bool tuyaVisto(const char* id, uint32_t* ip, uint8_t* ver) {
  bool ok = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int k = 0; k < nVisti; k++)
    if (!strcmp(visti[k].id, id)) { *ip = visti[k].ip; *ver = visti[k].ver; ok = true; break; }
  xSemaphoreGive(mtx);
  return ok;
}

// annuncio UDP: {"ip","gwId","version",...} in chiaro (6666), AES-ECB o AES-GCM con la chiave fissa (6667)
static void annuncio(uint8_t* d, size_t n) {
  if (n < 24) return;
  uint8_t chiaro[512];
  int m = -1;
  bool g = d[2] == 0x66 && d[3] == 0x99;
  if (rd32(d) == 0x000055AA) {
    size_t len = rd32(d + 12);
    if (16 + len > n || len < 12) return;
    uint8_t* p = d + 20;
    size_t np = len - 4 - 8;
    if (np && p[0] == '{') { m = min(np, sizeof(chiaro) - 1); memcpy(chiaro, p, m); }
    else if (np <= sizeof(chiaro)) m = ecbDecifra(chiaveUdp, p, np, chiaro);
  } else if (g) {
    size_t len = rd32(d + 14);
    if (18 + len + 4 > n || len < 28) return;
    size_t nc = len - 28;
    if (nc > sizeof(chiaro) || !gcm(chiaveUdp, false, d + 18, d + 4, 14, d + 30, nc, chiaro)) return;
    m = nc;
    if (m > 4 && chiaro[0] != '{' && chiaro[4] == '{') { memmove(chiaro, chiaro + 4, m - 4); m -= 4; }
  }
  if (m <= 0 || m >= (int)sizeof(chiaro)) return;
  chiaro[m] = 0;
  JsonDocument j;
  if (deserializeJson(j, (const char*)chiaro)) return;
  const char* id = j["gwId"] | "";
  const char* ip = j["ip"] | "";
  const char* v = j["version"] | "";
  uint32_t a = 0;
  if (!*id || !inet_pton(AF_INET, ip, &a)) return;
  uint8_t ver = (v[0] == '3' && v[1] == '.') ? 30 + (v[2] - '0') : 0;
  ricordaVisto(id, a, ver);
  for (int k = 0; k < nCfg; k++) {
    if (strcmp(cfg[k].id, id)) continue;
    if (cfg[k].ip == a && (!ver || ver == cfg[k].ver)) return;
    if (ver && ver != 33 && ver != 34 && ver != 35) return;   // 3.1 e 3.2 non si usano
    cfg[k].ip = a;
    if (ver) cfg[k].ver = ver;
    chiudi(k, "indirizzo cambiato");
    trt[k].prossimo = millis();
    Entrata* in = nuovaEntrata(I_IP, id);
    if (in) { in->ip = a; in->ver = cfg[k].ver; mandaInLoop(in); }
    return;
  }
}

static int apriUdp(uint16_t porta) {
  int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) return -1;
  int uno = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &uno, sizeof(uno));
  setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &uno, sizeof(uno));
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(porta);
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(fd, (sockaddr*)&a, sizeof(a)) < 0) { close(fd); return -1; }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  return fd;
}

static void ricarica() {
  for (int k = 0; k < nCfg; k++) chiudi(k, "impostazioni cambiate");
  xSemaphoreTake(mtx, portMAX_DELAY);
  memcpy(cfg, disp, sizeof(disp));
  nCfg = nDisp;
  xSemaphoreGive(mtx);
  for (int k = 0; k < TY_MAX; k++) {
    trt[k].prossimo = millis() + k * 300;   // non tutti insieme
    trt[k].online = false;
    if (!trt[k].rx) trt[k].rx = (uint8_t*)ps_malloc(TY_RX);
  }
}

static void comandoDaLoop(const Uscita& u) {
  int k = -1;
  for (int c = 0; c < nCfg; c++) if (!strcmp(cfg[c].id, u.id)) k = c;
  auto rispondi = [&](bool ok, bool scaduto) {
    Entrata* in = nuovaEntrata(I_RISULTATO, u.id);
    if (in) { in->node = u.node; in->tag = u.tag; in->ok = ok; in->scaduto = scaduto; mandaInLoop(in); }
  };
  if (k < 0 || trt[k].fase != F_PRONTO || trt[k].nAttese >= 4) { rispondi(false, true); return; }
  char j[200];
  if (cfg[k].ver >= 34)
    snprintf(j, sizeof(j), "{\"protocol\":5,\"t\":%ld,\"data\":{\"dps\":{\"%u\":%s}}}", (long)time(nullptr), u.dp,
             u.val ? "true" : "false");
  else
    snprintf(j, sizeof(j), "{\"devId\":\"%s\",\"uid\":\"%s\",\"t\":\"%ld\",\"dps\":{\"%u\":%s}}", cfg[k].id, cfg[k].id,
             (long)time(nullptr), u.dp, u.val ? "true" : "false");
  if (!manda(k, cfg[k].ver >= 34 ? C_COMANDO_NUOVO : C_COMANDO, j)) { chiudi(k, "invio non riuscito"); rispondi(false, true); return; }
  trt[k].attese[trt[k].nAttese++] = {u.node, u.tag, millis()};
}

static void tuyaTask(void*) {
  uint32_t g = 0;
  for (;;) {
    if (g != gen) { g = gen; ricarica(); }
    if (WiFi.status() != WL_CONNECTED || !nCfg) {
      for (int k = 0; k < nCfg; k++) if (trt[k].fd >= 0) chiudi(k, "WiFi scollegata");
      Uscita* u;
      while (xQueueReceive(qOut, &u, 0) == pdTRUE) { comandoDaLoop(*u); free(u); }
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
      continue;
    }
    if (udp[0] < 0) udp[0] = apriUdp(6666);
    if (udp[1] < 0) udp[1] = apriUdp(6667);
    uint32_t ora = millis();
    fd_set lett, scr;
    FD_ZERO(&lett);
    FD_ZERO(&scr);
    int mx = -1;
    for (int k = 0; k < nCfg; k++) {
      TyRt& r = trt[k];
      if (r.fd < 0) {
        if ((int32_t)(ora - r.prossimo) >= 0) connetti(k);
        if (r.fd < 0) continue;
      }
      if (r.fase == F_CONNETTE) FD_SET(r.fd, &scr); else FD_SET(r.fd, &lett);
      mx = max(mx, r.fd);
    }
    for (int u : udp) if (u >= 0) { FD_SET(u, &lett); mx = max(mx, u); }
    timeval tv = {0, 100000};
    int s = mx >= 0 ? select(mx + 1, &lett, &scr, nullptr, &tv) : 0;
    if (mx < 0) vTaskDelay(pdMS_TO_TICKS(100));
    ora = millis();
    for (int k = 0; s > 0 && k < nCfg; k++) {
      TyRt& r = trt[k];
      if (r.fd < 0) continue;
      if (r.fase == F_CONNETTE && FD_ISSET(r.fd, &scr)) {
        int err = 0;
        socklen_t l = sizeof(err);
        getsockopt(r.fd, SOL_SOCKET, SO_ERROR, &err, &l);
        if (err) chiudi(k, "non raggiungibile");
        else collegato(k);
      } else if (r.fase != F_CONNETTE && FD_ISSET(r.fd, &lett)) {
        if (!r.rx) { chiudi(k, "memoria esaurita"); continue; }
        int n = recv(r.fd, r.rx + r.nRx, TY_RX - r.nRx, 0);
        if (n <= 0) { if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) chiudi(k, "collegamento chiuso"); continue; }
        r.nRx += n;
        r.ultimoRx = ora;
        leggiTrame(k);
        if (r.fd >= 0 && r.nRx >= TY_RX) chiudi(k, "dati non validi");
      }
    }
    for (int u : udp) {
      if (u < 0 || s <= 0 || !FD_ISSET(u, &lett)) continue;
      uint8_t b[600];
      int n = recv(u, b, sizeof(b), 0);
      if (n > 0) annuncio(b, n);
    }
    // battiti, collegamenti muti, comandi senza risposta
    for (int k = 0; k < nCfg; k++) {
      TyRt& r = trt[k];
      if (r.fd < 0) continue;
      if (r.fase == F_CONNETTE && ora - r.da > TY_CONNETTI_MS) { chiudi(k, "non raggiungibile"); continue; }
      if (r.fase == F_NEGOZIA && ora - r.da > TY_CONNETTI_MS * 2) { chiudi(k, "chiave sbagliata o versione diversa"); continue; }
      if (ora - r.ultimoRx > TY_SILENZIO_MS) { chiudi(k, "non risponde"); continue; }
      if (r.fase == F_PRONTO && ora - r.ultimoTx > TY_BATTITO_MS) {
        char j[100];
        if (cfg[k].ver >= 34) strcpy(j, "{}");
        else snprintf(j, sizeof(j), "{\"gwId\":\"%s\",\"devId\":\"%s\"}", cfg[k].id, cfg[k].id);
        if (!manda(k, C_BATTITO, j)) { chiudi(k, "invio non riuscito"); continue; }
      }
      while (r.nAttese && ora - r.attese[0].da > TY_RISPOSTA_MS) {
        Entrata* in = nuovaEntrata(I_RISULTATO, cfg[k].id);
        if (in) { in->node = r.attese[0].node; in->tag = r.attese[0].tag; in->scaduto = true; mandaInLoop(in); }
        for (int a = 1; a < r.nAttese; a++) r.attese[a - 1] = r.attese[a];
        r.nAttese--;
      }
    }
    Uscita* u;
    while (xQueueReceive(qOut, &u, 0) == pdTRUE) { comandoDaLoop(*u); free(u); }
  }
}

// ============================================================
// loop
// ============================================================
static void salva() {
  if (nDisp) prefs.putBytes("disp", disp, sizeof(TySalvato) * nDisp);
  else prefs.remove("disp");
}
static void ricomincia() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  gen++;
  xSemaphoreGive(mtx);
  xTaskNotifyGive(task);
}
static int dispIdx(const char* id) {
  for (int k = 0; k < nDisp; k++) if (!strcmp(disp[k].id, id)) return k;
  return -1;
}
static int dispDiNodo(uint16_t node) {
  for (int k = 0; k < nDisp; k++) if (node && (disp[k].nodeR == node || disp[k].nodeS == node)) return k;
  return -1;
}

// nodi del dispositivo k dallo stato
static void aggiornaNodi(int k, bool forza = false) {
  int i = findById(disp[k].nodeR);
  if (i >= 0) {
    if (!st[k].online) wifiDevGone(i, false);
    else if (st[k].conOn) {
      RelayState s = {1, (uint8_t)(st[k].on ? 1 : 0), POWER_ON_LAST};
      if (forza || !rt[i].online || !rt[i].hasRelay || rt[i].relay.mask != s.mask) wifiDevState(i, s);
      else wifiDevTouch(i);
    }
  }
  i = findById(disp[k].nodeS);
  if (i >= 0) {
    if (!st[k].online) { wifiDevGone(i, false); return; }
    SensorsState s = {};
    for (int m = 0; m < disp[k].nMis && s.count < MAX_MEASURES; m++)
      if (st[k].valido[m]) s.m[s.count++] = {disp[k].mis[m].kind, CHIP_TUYA, st[k].v[m]};
    if (s.count) wifiDevSensors(i, s);
    else wifiDevTouch(i);
  }
}

static int32_t scala(int32_t v, int8_t e) {
  while (e > 0) { v *= 10; e--; }
  while (e < 0) { v /= 10; e++; }
  return v;
}

static void dimenticaEnergia(uint16_t nodeS) {   // contatore di un dispositivo tolto (l'id può tornare a un altro)
  char chiave[12];
  snprintf(chiave, sizeof(chiave), "e%u", nodeS);
  if (nodeS && prefs.isKey(chiave)) prefs.remove(chiave);
}

static void salvaEnergia(int k, bool subito) {   // al più ogni 5 minuti: un riavvio ne perde poco
  if (st[k].eWh == st[k].eSalvati || (!subito && millis() - st[k].eSalvatoAt < 300000)) return;
  char chiave[12];
  snprintf(chiave, sizeof(chiave), "e%u", disp[k].nodeS);
  prefs.putULong(chiave, st[k].eWh);
  st[k].eSalvati = st[k].eWh;
  st[k].eSalvatoAt = millis();
}

static void nuovoStato(int k, const char* testo, bool spontaneo) {
  JsonDocument d;
  if (deserializeJson(d, testo)) return;
  JsonObjectConst dps = d["dps"].is<JsonObjectConst>() ? d["dps"].as<JsonObjectConst>() : d["data"]["dps"].as<JsonObjectConst>();
  if (dps.isNull()) return;
  for (JsonPairConst p : dps) {
    int dp = atoi(p.key().c_str());
    if (dp && dp == disp[k].sw && p.value().is<bool>()) { st[k].on = p.value().as<bool>(); st[k].conOn = true; }
    for (int m = 0; m < disp[k].nMis; m++)
      if (disp[k].mis[m].dp == dp && p.value().is<int32_t>()) {
        int32_t v = scala(p.value().as<int32_t>(), disp[k].mis[m].e);
        if (disp[k].mis[m].kind == M_ENERGY) {   // contatore: Wh nuovi sommati al totale
          if (spontaneo && v > 0) { st[k].eWh += v; salvaEnergia(k, false); }
          v = st[k].eWh;
        }
        st[k].v[m] = v;
        st[k].valido[m] = true;
      }
  }
  aggiornaNodi(k);
}

void tuyaPoll() {
  Entrata* in;
  while (xQueueReceive(qIn, &in, 0) == pdTRUE) {
    int k = dispIdx(in->id);
    if (k >= 0) switch (in->tipo) {
      case I_STATO: nuovoStato(k, in->testo, in->ok); break;
      case I_ONLINE:
        st[k].online = true;
        st[k].errore[0] = 0;
        cambiato = true;
        break;
      case I_OFFLINE:
        st[k].online = false;
        strlcpy(st[k].errore, in->testo, sizeof(st[k].errore));
        aggiornaNodi(k);
        cambiato = true;
        break;
      case I_IP:
        disp[k].ip = in->ip;
        disp[k].ver = in->ver;
        salva();
        cambiato = true;
        break;
      case I_RISULTATO: {
        int i = findById(in->node);
        if (i < 0) break;
        if (in->ok) wifiDevResult(i, in->tag, ACK_OK);
        else if (in->scaduto) wifiDevNoAck(i, in->tag);
        else wifiDevResult(i, in->tag, ACK_ERR_CMD);
        break;
      }
    }
    free(in);
  }
  for (int k = 0; k < nRispLocali; k++) {
    int i = findById(rispLocali[k].node);
    if (i >= 0) wifiDevResult(i, rispLocali[k].tag, rispLocali[k].ack);
  }
  nRispLocali = 0;
  // dispositivi tolti dal registro (Rimuovi, ripristino): senza nodi il dispositivo Tuya non serve più
  bool tolti = false;
  for (int k = 0; k < nDisp;) {
    uint16_t sPrima = disp[k].nodeS;
    int r = findById(disp[k].nodeR), s = findById(disp[k].nodeS);
    if (r < 0 || !nodeFromTuya(r)) disp[k].nodeR = 0;
    if (s < 0 || !nodeFromTuya(s)) disp[k].nodeS = 0;
    if (disp[k].nodeR || disp[k].nodeS) { k++; continue; }
    Serial.printf("Tuya: %s non è più usato\n", disp[k].id);
    dimenticaEnergia(sPrima);
    for (int m = k; m < nDisp - 1; m++) { disp[m] = disp[m + 1]; st[m] = st[m + 1]; }
    nDisp--;
    tolti = true;
  }
  if (tolti) { salva(); ricomincia(); cambiato = true; }
  // segno di vita
  static uint32_t vivo = 0;
  if (millis() - vivo > 60000) {
    vivo = millis();
    for (int k = 0; k < nDisp; k++) if (st[k].online) aggiornaNodi(k);
  }
  // accesso al cloud e dispositivi visti in rete (per l'elenco dei trovati)
  static uint32_t cloudVisti = 0, vistiVisti = 0, ultimoQr = 0;
  uint32_t cc = tuyaCloudCambi();
  if (cc != cloudVisti) { cloudVisti = cc; cambiato = true; }
  if (vistiCambi != vistiVisti && millis() - ultimoQr > 3000) { vistiVisti = vistiCambi; ultimoQr = millis(); cambiato = true; }
  if (cambiato) { cambiato = false; uiTuya(); }
}

static void rispostaLocale(int i, uint16_t tag, uint8_t ack) {
  if (nRispLocali < (int)(sizeof(rispLocali) / sizeof(*rispLocali))) rispLocali[nRispLocali++] = {nodes[i].id, tag, ack};
}

bool tuyaComando(int i, uint16_t tag, const CmdPayload& c) {
  if (c.code == CMD_UNPAIR) { rispostaLocale(i, tag, ACK_OK); return true; }
  int k = dispDiNodo(nodes[i].id);
  if (k < 0) { rispostaLocale(i, tag, ACK_ERR_CMD); return true; }
  if (!st[k].online) return false;
  if (c.code == CMD_GET) { rispostaLocale(i, tag, ACK_OK); aggiornaNodi(k, true); return true; }
  if (nodes[i].id != disp[k].nodeR || !disp[k].sw || (c.code != CMD_SET && c.code != CMD_TOGGLE)) {
    rispostaLocale(i, tag, ACK_ERR_CMD);
    return true;
  }
  Uscita* u = (Uscita*)ps_calloc(1, sizeof(Uscita));
  if (!u) return false;
  strlcpy(u->id, disp[k].id, sizeof(u->id));
  u->node = nodes[i].id;
  u->tag = tag;
  u->dp = disp[k].sw;
  u->val = c.code == CMD_TOGGLE ? !st[k].on : c.value != 0;
  if (xQueueSend(qOut, &u, 0) != pdTRUE) { free(u); return false; }
  xTaskNotifyGive(task);
  return true;
}

// {"id","key","name","room","ip","ver","sw","mis":[{"dp","k","e"}]}
bool tuyaAggiungi(JsonObjectConst d, String& err) {
  const char* id = d["id"] | "";
  const char* key = d["key"] | "";
  const TyTrovato* tr = *key ? nullptr : tuyaTrovato(id);   // dal cloud: la chiave non passa dalla pagina
  if (tr) key = tr->chiave;
  const char* name = d["name"] | (tr ? tr->nome : "");
  const char* room = d["room"] | "";
  if (!*id || strlen(id) >= sizeof(TySalvato::id)) { err = "Id non valido"; return false; }
  if (!*key) { err = "Dispositivo non più nell'elenco: rifai l'accesso con il QR"; return false; }
  if (strlen(key) != 16) { err = "Chiave locale non valida (16 caratteri)"; return false; }
  if (dispIdx(id) >= 0) { err = "Dispositivo Tuya già aggiunto"; return false; }
  if (nDisp >= TY_MAX) { err = "Troppi dispositivi Tuya (massimo " + String(TY_MAX) + ")"; return false; }
  TySalvato s = {};
  strlcpy(s.id, id, sizeof(s.id));
  strlcpy(s.chiave, key, sizeof(s.chiave));
  const char* ip = d["ip"] | "";
  if (*ip) inet_pton(AF_INET, ip, &s.ip);
  s.ver = d["ver"] | 33;
  uint32_t vip = 0;
  uint8_t vver = 0;
  if (tuyaVisto(id, &vip, &vver)) { if (!s.ip) s.ip = vip; if (vver && !d["ver"].is<int>()) s.ver = vver; }
  if (s.ver != 33 && s.ver != 34 && s.ver != 35) { err = "Versione del protocollo non gestita (3.3, 3.4, 3.5)"; return false; }
  s.sw = d["sw"] | 0;
  if (tr) {
    s.sw = tr->sw;
    s.nMis = tr->nMis;
    memcpy(s.mis, tr->mis, sizeof(s.mis));
  }
  if (!tr) for (JsonObjectConst m : d["mis"].as<JsonArrayConst>()) {
    if (s.nMis >= TY_MIS) break;
    uint8_t kind = m["k"] | 0;
    if (!kind || kind >= M_COUNT) continue;
    s.mis[s.nMis++] = {(uint8_t)(m["dp"] | 0), kind, (int8_t)(m["e"] | 0)};
  }
  if (!s.sw && !s.nMis) { err = "Il dispositivo non ha né interruttore né misure che si possano usare"; return false; }
  if (!*name) name = id;
  int r = -1, m = -1;
  if (s.sw) {
    r = nodeAddVirtual(NODE_RELAY, 1, CAP_WIFI | CAP_TUYA, OPT_NO_ALEXA | OPT_NO_MQTT, name, room);
    if (r < 0) { err = "Registro pieno (massimo " + String(MAX_PEERS) + " dispositivi)"; return false; }
    s.nodeR = nodes[r].id;
  }
  if (s.nMis) {
    // "<nome> misure": se non ci sta si accorcia il nome, non la parola "misure"
    String nm = String(name).substring(0, NAME_LEN - 1);
    if (s.sw) { nm = nm.substring(0, NAME_LEN - 1 - 7); nm.trim(); nm += " misure"; }
    m = nodeAddVirtual(NODE_SENSORS, 0, CAP_WIFI | CAP_TUYA, OPT_NO_ALEXA | OPT_NO_MQTT, nm.c_str(), room);
    if (m < 0) {
      if (r >= 0) nodeRemove(r);
      err = "Registro pieno (massimo " + String(MAX_PEERS) + " dispositivi)";
      return false;
    }
    s.nodeS = nodes[m].id;
  }
  disp[nDisp] = s;
  memset(&st[nDisp], 0, sizeof(TyStato));
  dimenticaEnergia(s.nodeS);
  nDisp++;
  salva();
  ricomincia();
  Serial.printf("Tuya: %s (%s, v%u.%u)\n", name, id, s.ver / 10, s.ver % 10);
  cambiato = true;
  return true;
}

bool tuyaTogli(const char* id, String& err) {
  int k = dispIdx(id ? id : "");
  if (k < 0) { err = "Dispositivo Tuya non trovato"; return false; }
  uint16_t r = disp[k].nodeR, s = disp[k].nodeS;
  dimenticaEnergia(s);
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

static void ipTesto(uint32_t ip, char* b, size_t n) {
  if (!ip) { strlcpy(b, "", n); return; }
  inet_ntop(AF_INET, &ip, b, n);
}

void tuyaNodoJson(int i, JsonObject o) {
  if (!nodeFromTuya(i)) return;
  int k = dispDiNodo(nodes[i].id);
  if (k < 0) return;
  JsonObject t = o["tuya"].to<JsonObject>();
  t["id"] = (const char*)disp[k].id;
  char b[16];
  ipTesto(disp[k].ip, b, sizeof(b));
  t["ip"] = b;
  t["ver"] = String(disp[k].ver / 10) + "." + String(disp[k].ver % 10);
}

void tuyaSalvaEnergia() {
  for (int k = 0; k < nDisp; k++) if (disp[k].nodeS) salvaEnergia(k, true);
}

void tuyaSalvaUserCode(const char* uc) { prefs.putString("uc", uc); }

void tuyaJson(JsonObject o) {
  o["max"] = TY_MAX;
  o["uc"] = prefs.getString("uc", "");
  tuyaCloudJson(o);
  JsonArray a = o["disp"].to<JsonArray>();
  for (int k = 0; k < nDisp; k++) {
    JsonObject d = a.add<JsonObject>();
    d["id"] = (const char*)disp[k].id;
    int i = findById(disp[k].nodeR ? disp[k].nodeR : disp[k].nodeS);
    if (i >= 0) d["name"] = (const char*)nodes[i].name;
    char b[16];
    ipTesto(disp[k].ip, b, sizeof(b));
    d["ip"] = b;
    d["ver"] = String(disp[k].ver / 10) + "." + String(disp[k].ver % 10);
    d["online"] = st[k].online;
    if (k < nCfg) { d["trame"] = trt[k].trame; d["scarti"] = trt[k].scarti; d["stati"] = trt[k].stati; d["cmd"] = trt[k].ultimoCmd; }
    if (!st[k].online && st[k].errore[0]) d["errore"] = (const char*)st[k].errore;
  }
}

void tuyaBegin() {
  mtx = xSemaphoreCreateMutex();
  qOut = xQueueCreate(TY_CODA, sizeof(Uscita*));
  qIn = xQueueCreate(TY_CODA * 4, sizeof(Entrata*));
  prefs.begin("tuya", false);
  size_t n = prefs.getBytesLength("disp");
  if (n && n % sizeof(TySalvato) == 0 && n <= sizeof(disp)) {
    prefs.getBytes("disp", disp, n);
    nDisp = n / sizeof(TySalvato);
  }
  bool aggiunta = false;
  for (int k = 0; k < nDisp; k++) {
    // aggiunti prima del contatore: prese e teleruttori Tuya con potenza (dp 19) e corrente (dp 18) hanno
    // add_ele sul dp 17 (scala 3, kWh: il valore è in Wh)
    bool p19 = false, c18 = false, e = false;
    for (int m = 0; m < disp[k].nMis; m++) {
      const MisTuya& x = disp[k].mis[m];
      if (x.kind == M_POWER && x.dp == 19) p19 = true;
      if (x.kind == M_CURRENT && x.dp == 18) c18 = true;
      if (x.kind == M_ENERGY) e = true;
    }
    if (p19 && c18 && !e && disp[k].nMis < TY_MIS) { disp[k].mis[disp[k].nMis++] = {17, M_ENERGY, 0}; aggiunta = true; }
    char chiave[12];
    snprintf(chiave, sizeof(chiave), "e%u", disp[k].nodeS);
    st[k].eWh = st[k].eSalvati = prefs.getULong(chiave, 0);
  }
  if (aggiunta) prefs.putBytes("disp", disp, sizeof(TySalvato) * nDisp);
  xTaskCreatePinnedToCore(tuyaTask, "tuya", 10240, nullptr, 1, &task, 0);
  if (nDisp) Serial.printf("Tuya: %d dispositivi\n", nDisp);
}
