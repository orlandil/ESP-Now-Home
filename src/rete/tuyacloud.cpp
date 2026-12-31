// ESP rete — chiavi Tuya prese dal cloud una volta sola, senza computer (vedi tuya.h).
//
// È l'accesso con il QR che usa Home Assistant (client "HA_3y9q4ak7g4ephrvke", schema "haauthorize", libreria
// tuya-device-sharing-sdk, MIT): niente account sviluppatore, basta lo User Code dell'app Smart Life (Io →
// Impostazioni → Account e sicurezza → User Code).
//   1. POST apigw.iotbing.com/v1.0/m/life/home-assistant/qrcode/tokens?clientid&usercode&schema -> result.qrcode
//      il QR da inquadrare con l'app contiene "tuyaSmart--qrLogin?token=<qrcode>"
//   2. GET  .../qrcode/tokens/<qrcode>?clientid&usercode ogni 3 s: dopo la scansione -> access_token, refresh_token,
//      endpoint (server della regione)
//   3. richieste firmate a endpoint: case (/v1.0/m/life/users/homes), dispositivi di ogni casa con la chiave locale
//      (/v1.0/m/life/ha/home/devices {"homeId"}), dp di ogni dispositivo (/v1.0/m/life/devices/<id>/status)
// Firma: rid = uuid4; hk = md5hex(rid + refresh_token); segreto = hmac_sha256(rid, hk) in esadecimale, primi 16
// caratteri (chiave AES-128). Parametri: ?encdata= base64(nonce di 12 caratteri) + base64(AES-GCM(segreto, json)).
// X-sign = hmac_sha256(hk, "X-appKey=..||X-requestId=..||X-time=..||X-token=.." + encdata). La risposta "result" è
// base64(nonce 12 + cifrato + tag) con lo stesso segreto.
// L'accesso non si conserva: finito lo scaricamento i token si cancellano. Restano in RAM solo i dispositivi trovati
// (con la chiave) finché non si aggiungono o si riavvia; alla pagina e al pannello vanno nomi e che cosa si può usare.
#include "tuya.h"
#include "core.h"
#include "tls_turno.h"
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_random.h>
#include <esp_rom_md5.h>
#include <freertos/semphr.h>
#include <sys/time.h>
#include <psa/crypto.h>
#include <qrcode.h>

#define TC_CLIENT    "HA_3y9q4ak7g4ephrvke"
#define TC_BASE      "https://apigw.iotbing.com"
#define TC_ATTESA_S  180          // tempo per inquadrare il QR
#define TC_RISPOSTA  65536        // risposta più lunga accettata (9 dispositivi: ~12 KB)

struct PsAllocC : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsAllocC psAlloc;

enum Fase : uint8_t { TC_NIENTE, TC_CHIEDE, TC_QR, TC_SCARICA, TC_FATTO, TC_ERRORE };
static volatile uint8_t fase = TC_NIENTE;
static volatile uint32_t cambi = 0;            // cresce a ogni cambio: tuyaPoll avvisa pagina e pannello
static volatile bool annulla = false, riparti = false, inCorso = false;
static char userCode[16];
static char qr[128];
static char errore[96];
static volatile uint32_t qrFine = 0;           // millis() in cui il QR scade
static volatile int fatti = 0, totale = 0;
static TyTrovato* trovati = nullptr;           // PSRAM, TY_TROVATI
static volatile int nTrovati = 0;
static char casa[40];
// token dell'accesso (solo durante lo scaricamento)
static char accesso[80], rinnovo[80], endpoint[64];

static void cambia(uint8_t f) { fase = f; __sync_synchronize(); cambi = cambi + 1; }
static void sbaglia(const char* fmt, ...) {
  va_list a;
  va_start(a, fmt);
  vsnprintf(errore, sizeof(errore), fmt, a);
  va_end(a);
  Serial.printf("Tuya cloud: %s\n", errore);
  cambia(TC_ERRORE);
}

// ---------- cifratura ----------
static void hex(const uint8_t* p, size_t n, char* out) {
  static const char H[] = "0123456789abcdef";
  for (size_t i = 0; i < n; i++) { out[2 * i] = H[p[i] >> 4]; out[2 * i + 1] = H[p[i] & 15]; }
  out[2 * n] = 0;
}
static void hmac256(const char* k, const char* msg, size_t n, uint8_t* out) {
  psa_crypto_init();
  psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&a, PSA_KEY_TYPE_HMAC);
  psa_set_key_bits(&a, strlen(k) * 8);
  psa_set_key_algorithm(&a, PSA_ALG_HMAC(PSA_ALG_SHA_256));
  psa_set_key_usage_flags(&a, PSA_KEY_USAGE_SIGN_MESSAGE);
  psa_key_id_t id = 0;
  size_t o = 0;
  if (psa_import_key(&a, (const uint8_t*)k, strlen(k), &id) != PSA_SUCCESS ||
      psa_mac_compute(id, PSA_ALG_HMAC(PSA_ALG_SHA_256), (const uint8_t*)msg, n, out, 32, &o) != PSA_SUCCESS)
    memset(out, 0, 32);
  if (id) psa_destroy_key(id);
}
// AES-128-GCM con chiave di 16 caratteri, iv 12, tag di 16 subito dopo il cifrato
static bool gcm(const char* k, bool cifra, const uint8_t* iv, const uint8_t* in, size_t n, uint8_t* out) {
  psa_crypto_init();
  psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&a, PSA_KEY_TYPE_AES);
  psa_set_key_bits(&a, 128);
  psa_set_key_algorithm(&a, PSA_ALG_GCM);
  psa_set_key_usage_flags(&a, cifra ? PSA_KEY_USAGE_ENCRYPT : PSA_KEY_USAGE_DECRYPT);
  psa_key_id_t id = 0;
  if (psa_import_key(&a, (const uint8_t*)k, 16, &id) != PSA_SUCCESS) return false;
  size_t o = 0;
  psa_status_t s = cifra ? psa_aead_encrypt(id, PSA_ALG_GCM, iv, 12, nullptr, 0, in, n, out, n + 16, &o)
                         : psa_aead_decrypt(id, PSA_ALG_GCM, iv, 12, nullptr, 0, in, n + 16, out, n, &o);
  psa_destroy_key(id);
  return s == PSA_SUCCESS;
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void b64(const uint8_t* p, size_t n, String& out) {
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    out += B64[v >> 18 & 63];
    out += B64[v >> 12 & 63];
    out += i + 1 < n ? B64[v >> 6 & 63] : '=';
    out += i + 2 < n ? B64[v & 63] : '=';
  }
}
static int b64dec(const char* s, uint8_t* out, size_t max) {
  uint32_t v = 0;
  int bit = 0;
  size_t n = 0;
  for (; *s && *s != '='; s++) {
    const char* p = strchr(B64, *s);
    if (!p) return -1;
    v = v << 6 | (p - B64);
    bit += 6;
    if (bit >= 8) {
      bit -= 8;
      if (n >= max) return -1;
      out[n++] = v >> bit & 0xFF;
    }
  }
  return n;
}
static void urlCodifica(const String& s, String& out) {
  for (char c : s) {
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') out += c;
    else { char b[4]; snprintf(b, sizeof(b), "%%%02X", (uint8_t)c); out += b; }
  }
}

// ---------- HTTPS ----------
struct Corpo { char* buf; size_t len; bool troppo; };
static esp_err_t evento(esp_http_client_event_t* e) {
  Corpo* c = (Corpo*)e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && c) {
    if (c->len + e->data_len >= TC_RISPOSTA) c->troppo = true;
    else { memcpy(c->buf + c->len, e->data, e->data_len); c->len += e->data_len; }
  }
  return ESP_OK;
}
// hdr: coppie nome, valore, poi nullptr. Risposta JSON in d. false = errore già scritto
static bool chiama(const char* url, bool post, const char* const* hdr, JsonDocument& d) {
  Corpo c = {(char*)ps_malloc(TC_RISPOSTA), 0, false};
  if (!c.buf) { sbaglia("memoria esaurita"); return false; }
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.method = post ? HTTP_METHOD_POST : HTTP_METHOD_GET;
  cfg.timeout_ms = 15000;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.event_handler = evento;
  cfg.user_data = &c;
  cfg.buffer_size = 1024;
  cfg.buffer_size_tx = 1536;
  bool turno = tlsPrendi(30000);
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  for (int i = 0; h && hdr && hdr[i]; i += 2) esp_http_client_set_header(h, hdr[i], hdr[i + 1]);
  esp_err_t err = h ? esp_http_client_perform(h) : ESP_FAIL;
  int stato = h ? esp_http_client_get_status_code(h) : 0;
  char perche[56] = "";
  if (err != ESP_OK) tlsErrore(h, err, perche, sizeof(perche));
  if (h) esp_http_client_cleanup(h);
  if (turno) tlsLascia();
  bool ok = false;
  if (err != ESP_OK) sbaglia("cloud Tuya non raggiungibile (%s)", perche);
  else if (stato != 200) sbaglia("il cloud Tuya ha risposto %d", stato);
  else if (c.troppo) sbaglia("risposta del cloud troppo lunga");
  else if (deserializeJson(d, c.buf, c.len)) sbaglia("risposta del cloud non leggibile");
  else ok = true;
  free(c.buf);
  return ok;
}

// richiesta firmata (passo 3): il "result" decifrato in out
static bool firmata(const char* percorso, const char* parametri, JsonDocument& out) {
  uint8_t r[16];
  esp_fill_random(r, 16);
  r[6] = (r[6] & 0x0F) | 0x40;
  r[8] = (r[8] & 0x3F) | 0x80;
  char h[33], rid[37];
  hex(r, 16, h);
  snprintf(rid, sizeof(rid), "%.8s-%.4s-%.4s-%.4s-%.12s", h, h + 8, h + 12, h + 16, h + 20);
  // hk = md5hex(rid + refresh_token)
  md5_context_t m;
  esp_rom_md5_init(&m);
  esp_rom_md5_update(&m, rid, strlen(rid));
  esp_rom_md5_update(&m, rinnovo, strlen(rinnovo));
  uint8_t dg[16];
  esp_rom_md5_final(dg, &m);
  char hk[33];
  hex(dg, 16, hk);
  uint8_t mac[32];
  hmac256(rid, hk, 32, mac);
  char segreto[65];
  hex(mac, 32, segreto);
  segreto[16] = 0;
  String q, url = String(endpoint) + percorso;
  if (parametri) {
    static const char AL[] = "ABCDEFGHJKMNPQRSTWXYZabcdefhijkmnprstwxyz2345678";
    uint8_t nonce[12];
    for (int i = 0; i < 12; i++) nonce[i] = AL[esp_random() % (sizeof(AL) - 1)];
    size_t n = strlen(parametri);
    uint8_t* cif = (uint8_t*)malloc(n + 16);
    if (!cif || !gcm(segreto, true, nonce, (const uint8_t*)parametri, n, cif)) { free(cif); sbaglia("cifratura non riuscita"); return false; }
    b64(nonce, 12, q);
    b64(cif, n + 16, q);
    free(cif);
    url += "?encdata=";
    urlCodifica(q, url);
  }
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  char t[16];
  snprintf(t, sizeof(t), "%lld", (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000);
  String ss = String("X-appKey=" TC_CLIENT "||X-requestId=") + rid + "||X-time=" + t + "||X-token=" + accesso + q;
  hmac256(hk, ss.c_str(), ss.length(), mac);
  char firma[65];
  hex(mac, 32, firma);
  const char* hdr[] = {"X-appKey", TC_CLIENT, "X-requestId", rid, "X-time", t, "X-token", accesso, "X-sign", firma, nullptr};
  JsonDocument d(&psAlloc);
  if (!chiama(url.c_str(), false, hdr, d)) return false;
  if (!(d["success"] | false)) { sbaglia("il cloud Tuya dice: %s", (const char*)(d["msg"] | "errore")); return false; }
  if (!d["result"].is<const char*>()) { out.set(d["result"]); return true; }
  const char* res = d["result"];
  size_t nr = strlen(res);
  uint8_t* bin = (uint8_t*)ps_malloc(nr);
  int nb = bin ? b64dec(res, bin, nr) : -1;
  char* chiaro = nb > 28 ? (char*)ps_malloc(nb - 28 + 1) : nullptr;
  bool ok = chiaro && gcm(segreto, false, bin, bin + 12, nb - 28, (uint8_t*)chiaro);
  if (ok) { chiaro[nb - 28] = 0; ok = !deserializeJson(out, chiaro); }
  free(bin);
  free(chiaro);
  if (!ok) sbaglia("risposta del cloud non decifrabile");
  return ok;
}

// ---------- dp del dispositivo -> interruttore e misure (come la pagina con il file di tools/tuya_chiavi.py) ----------
static void mappa(JsonArrayConst dps, TyTrovato& t) {
  static const char* SW[] = {"switch_1", "switch", "switch_led", "switch_led_1"};
  struct M { const char* code; uint8_t k; int8_t e; };
  static const M MIS[] = {{"cur_power", M_POWER, 1}, {"cur_voltage", M_VOLTAGE, 1}, {"temp_value", M_TEMP, 2},
                          {"va_temperature", M_TEMP, 2}, {"temp_current", M_TEMP, 2}, {"humidity_value", M_HUM, 2},
                          {"va_humidity", M_HUM, 2}, {"add_ele", M_ENERGY, 3}};   // add_ele: Wh dall'ultima volta (tuya.cpp li somma)
  for (JsonObjectConst x : dps) {
    if (!x["dpId"].is<int>()) continue;   // il telecomando IR ne ha senza dp
    int dp = x["dpId"];
    const char* code = x["statusCode"] | "";
    const char* tipo = x["valueType"] | "";
    JsonDocument desc;
    deserializeJson(desc, (const char*)(x["valueDesc"] | "{}"));
    int scala = desc["scale"] | 0;
    if (!t.sw && !strcmp(tipo, "Boolean")) {
      for (auto s : SW) if (!strcmp(code, s)) { t.sw = dp; break; }
      continue;
    }
    if (strcmp(tipo, "Integer") || t.nMis >= TY_MIS) continue;
    for (auto& m : MIS)
      if (!strcmp(code, m.code)) { t.mis[t.nMis++] = {(uint8_t)dp, m.k, (int8_t)(m.e - scala)}; break; }
    if (!strcmp(code, "cur_current"))
      t.mis[t.nMis++] = {(uint8_t)dp, M_CURRENT, (int8_t)((!strcmp(desc["unit"] | "", "A") ? 3 : 0) - scala)};
  }
}

// ---------- il lavoro ----------
static void qrScansione() {
  char url[200];
  snprintf(url, sizeof(url), TC_BASE "/v1.0/m/life/home-assistant/qrcode/tokens?clientid=" TC_CLIENT
           "&usercode=%s&schema=haauthorize", userCode);
  JsonDocument d(&psAlloc);
  if (!chiama(url, true, nullptr, d)) return;
  const char* tok = d["result"]["qrcode"] | "";
  if (!(d["success"] | false) || !*tok) {
    sbaglia("User Code non accettato (%s)", (const char*)(d["msg"] | "controlla di averlo scritto giusto"));
    return;
  }
  char token[64];
  strlcpy(token, tok, sizeof(token));
  snprintf(qr, sizeof(qr), "tuyaSmart--qrLogin?token=%s", token);
  qrFine = millis() + TC_ATTESA_S * 1000;
  cambia(TC_QR);
  snprintf(url, sizeof(url), TC_BASE "/v1.0/m/life/home-assistant/qrcode/tokens/%s?clientid=" TC_CLIENT "&usercode=%s",
           token, userCode);
  while (!annulla) {
    if ((int32_t)(millis() - qrFine) > 0) { sbaglia("QR scaduto: nessuno l'ha inquadrato"); return; }
    vTaskDelay(pdMS_TO_TICKS(3000));
    if (annulla) return;
    JsonDocument r(&psAlloc);
    if (!chiama(url, false, nullptr, r)) {
      if (fase == TC_ERRORE) cambia(TC_QR);   // un errore di rete durante l'attesa non ferma tutto
      continue;
    }
    if (!(r["success"] | false)) continue;   // non ancora inquadrato
    JsonObject x = r["result"];
    strlcpy(accesso, x["access_token"] | "", sizeof(accesso));
    strlcpy(rinnovo, x["refresh_token"] | "", sizeof(rinnovo));
    strlcpy(endpoint, x["endpoint"] | "", sizeof(endpoint));
    if (!*accesso || !*endpoint) { sbaglia("accesso non riuscito"); return; }
    Serial.println("Tuya cloud: accesso fatto");
    return;
  }
}

static void scarica() {
  fatti = 0;
  totale = 0;
  cambia(TC_SCARICA);
  JsonDocument case_(&psAlloc);
  if (!firmata("/v1.0/m/life/users/homes", nullptr, case_)) return;
  int n = 0;
  casa[0] = 0;
  for (JsonObject h : case_.as<JsonArray>()) {
    if (annulla) return;
    char p[48];
    snprintf(p, sizeof(p), "{\"homeId\":\"%s\"}", h["ownerId"].as<String>().c_str());
    if (!*casa) strlcpy(casa, h["name"] | "", sizeof(casa));
    JsonDocument dd(&psAlloc);
    if (!firmata("/v1.0/m/life/ha/home/devices", p, dd)) return;
    totale = totale + dd.as<JsonArray>().size();
    cambi = cambi + 1;
    for (JsonObject d : dd.as<JsonArray>()) {
      if (annulla || n >= TY_TROVATI) break;
      TyTrovato& t = trovati[n];
      memset(&t, 0, sizeof(t));
      strlcpy(t.id, d["id"] | "", sizeof(t.id));
      String nome = d["name"] | "";
      nome.trim();
      strlcpy(t.nome, nome.c_str(), sizeof(t.nome));
      strlcpy(t.cat, d["category"] | "", sizeof(t.cat));
      const char* k = d["local_key"] | "";
      if (strlen(k) == 16 && !(d["sub"] | false)) {
        strlcpy(t.chiave, k, sizeof(t.chiave));
        char ps[72];
        snprintf(ps, sizeof(ps), "/v1.0/m/life/devices/%s/status", t.id);
        JsonDocument s(&psAlloc);
        if (firmata(ps, nullptr, s)) mappa(s["dpStatusRelationDTOS"].as<JsonArrayConst>(), t);
        else cambia(TC_SCARICA);   // un dispositivo che non risponde non ferma gli altri
      }
      if (*t.id) n++;
      fatti = fatti + 1;
      cambi = cambi + 1;
    }
  }
  if (annulla) return;
  nTrovati = n;
  Serial.printf("Tuya cloud: %d dispositivi in \"%s\"\n", n, casa);
  cambia(TC_FATTO);
}

static void cloudTask(void*) {
  do {
    riparti = false;
    annulla = false;
    nTrovati = 0;
    errore[0] = qr[0] = 0;
    cambia(TC_CHIEDE);
    accesso[0] = rinnovo[0] = endpoint[0] = 0;
    if (time(nullptr) < 1700000000) sbaglia("l'ora non è ancora sincronizzata: riprova fra un minuto");
    else {
      qrScansione();
      if (!annulla && fase == TC_QR && *accesso) scarica();
    }
    // l'accesso non si conserva
    memset(accesso, 0, sizeof(accesso));
    memset(rinnovo, 0, sizeof(rinnovo));
    qr[0] = 0;
    if (annulla && !riparti) cambia(TC_NIENTE);
  } while (riparti);
  inCorso = false;
  vTaskDelete(nullptr);
}

// ---------- da loop ----------
bool tuyaCloudAvvia(const char* uc, String& err) {
  String u = uc ? uc : "";
  u.trim();
  if (u.isEmpty() || u.length() >= sizeof(userCode)) { err = "Scrivi lo User Code dell'app Smart Life"; return false; }
  for (char c : u) if (!isalnum((unsigned char)c)) { err = "Lo User Code ha solo lettere e numeri"; return false; }
  if (!trovati) trovati = (TyTrovato*)ps_calloc(TY_TROVATI, sizeof(TyTrovato));
  if (!trovati) { err = "Memoria esaurita"; return false; }
  strlcpy(userCode, u.c_str(), sizeof(userCode));
  tuyaSalvaUserCode(userCode);
  if (inCorso) { riparti = true; annulla = true; return true; }
  inCorso = true;
  if (xTaskCreatePinnedToCore(cloudTask, "tuyacloud", 10240, nullptr, 1, nullptr, 0) != pdPASS) {
    inCorso = false;
    err = "Memoria esaurita";
    return false;
  }
  return true;
}

void tuyaCloudFerma() {
  if (inCorso) { annulla = true; riparti = false; }
  else { nTrovati = 0; cambia(TC_NIENTE); }
}

uint32_t tuyaCloudCambi() { return cambi; }

const TyTrovato* tuyaTrovato(const char* id) {
  if (fase != TC_FATTO || !trovati) return nullptr;
  for (int k = 0; k < nTrovati; k++) if (!strcmp(trovati[k].id, id)) return &trovati[k];
  return nullptr;
}

struct QrRighe { JsonArray a; };
static void qrRighe(esp_qrcode_handle_t q, void* u) {
  JsonArray a = ((QrRighe*)u)->a;
  int n = esp_qrcode_get_size(q);
  for (int y = 0; y < n; y++) {
    char r[48] = "";
    for (int x = 0; x < n && x < 184; x += 4) {
      int v = 0;
      for (int b = 0; b < 4; b++) v = v << 1 | (x + b < n && esp_qrcode_get_module(q, x + b, y));
      r[x / 4] = "0123456789abcdef"[v];
      r[x / 4 + 1] = 0;
    }
    a.add(r);
  }
}

void tuyaCloudJson(JsonObject o) {
  static const char* NOMI[] = {"", "chiede", "qr", "scarica", "fatto", "errore"};
  uint8_t f = fase;
  if (f == TC_NIENTE) return;
  JsonObject c = o["cloud"].to<JsonObject>();
  c["fase"] = NOMI[f];
  if (f == TC_QR && *qr) {
    c["qr"] = (const char*)qr;
    int32_t s = ((int32_t)(qrFine - millis())) / 1000;
    c["sec"] = s > 0 ? s : 0;
    // il disegno del QR (righe in esadecimale, 4 moduli per cifra): la pagina non ha una libreria per farlo
    QrRighe u = {c["qrm"].to<JsonArray>()};
    esp_qrcode_config_t qc = {};
    qc.display_func_with_cb = qrRighe;
    qc.max_qrcode_version = 10;
    qc.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
    qc.user_data = &u;
    esp_qrcode_generate(&qc, qr);
  }
  if (f == TC_SCARICA) { c["fatti"] = (int)fatti; c["tot"] = (int)totale; }
  if (f == TC_ERRORE) c["errore"] = (const char*)errore;
  if (f != TC_FATTO) return;
  c["casa"] = (const char*)casa;
  JsonArray a = c["trovati"].to<JsonArray>();
  for (int k = 0; k < nTrovati; k++) {
    const TyTrovato& t = trovati[k];
    JsonObject d = a.add<JsonObject>();
    d["id"] = (const char*)t.id;
    d["name"] = (const char*)t.nome;
    d["cat"] = (const char*)t.cat;
    if (!t.chiave[0]) d["noKey"] = true;
    if (t.sw) d["sw"] = true;
    JsonArray m = d["mis"].to<JsonArray>();
    for (int i = 0; i < t.nMis; i++) m.add(t.mis[i].kind);
    uint32_t ip = 0;
    uint8_t ver = 0;
    if (tuyaVisto(t.id, &ip, &ver)) {
      char b[16];
      inet_ntop(AF_INET, &ip, b, sizeof(b));
      d["ip"] = b;
      if (ver) d["ver"] = String(ver / 10) + "." + String(ver % 10);
    }
  }
}
