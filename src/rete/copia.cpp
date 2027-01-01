// ESP rete — copia di sicurezza in un file (vedi copia.h)
#include "copia.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <esp_heap_caps.h>
#include <time.h>
#include "riavvio.h"
#include "core.h"
#include "storico.h"

#define COPIA_VERSIONE   1
#define COPIA_SEQ_SALTO  50000000UL   // di quanto salgono i numeri di sequenza della radio dopo un ripristino

// Namespace che non vanno nella copia: del sistema (WiFi del driver, taratura della radio), contatori di questa
// scheda (pressioni di RST, CRC delle copie sulla microSD, motivo dell'ultimo riavvio)
static const char* const ESCLUSI[] = {"nvs.net80211", "phy", "fabbrica", "storico", "misc", "otadata", nullptr};

static bool escluso(const char* ns) {
  for (int i = 0; ESCLUSI[i]; i++) if (!strcmp(ns, ESCLUSI[i])) return true;
  return false;
}

// file di LittleFS che fanno parte della copia: le automazioni della pagina (codice e regole) e i calendari caricati come file
static bool fileDaCopiare(const char* nome) {
  if (!strcmp(nome, "automazioni.c") || !strcmp(nome, "regole.json")) return true;
  size_t n = strlen(nome);
  return !strncmp(nome, "cal", 3) && n > 7 && !strcmp(nome + n - 4, ".ics");
}

struct PsAlloc : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsAlloc psAlloc;

// ---- base64 ----
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static String b64(const uint8_t* in, size_t n) {
  String o;
  o.reserve((n + 2) / 3 * 4);
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
    o += B64[v >> 18 & 63];
    o += B64[v >> 12 & 63];
    o += i + 1 < n ? B64[v >> 6 & 63] : '=';
    o += i + 2 < n ? B64[v & 63] : '=';
  }
  return o;
}

// decodifica in un buffer PSRAM (da liberare); nullptr se non è base64
static uint8_t* deb64(const char* s, size_t& n) {
  size_t l = strlen(s);
  uint8_t* o = (uint8_t*)heap_caps_malloc(l / 4 * 3 + 3, MALLOC_CAP_SPIRAM);
  if (!o) return nullptr;
  n = 0;
  uint32_t v = 0;
  int k = 0;
  for (size_t i = 0; i < l; i++) {
    char c = s[i];
    if (c == '=') break;
    const char* p = strchr(B64, c);
    if (!p || !c) { free(o); return nullptr; }
    v = v << 6 | (p - B64);
    if (++k == 4) { o[n++] = v >> 16; o[n++] = v >> 8; o[n++] = v; k = 0; v = 0; }
  }
  if (k == 2) o[n++] = v >> 4;
  else if (k == 3) { o[n++] = v >> 10; o[n++] = v >> 2; }
  return o;
}

static const char* nomeTipo(nvs_type_t t) {
  switch (t) {
    case NVS_TYPE_U8: return "u8";   case NVS_TYPE_I8: return "i8";
    case NVS_TYPE_U16: return "u16"; case NVS_TYPE_I16: return "i16";
    case NVS_TYPE_U32: return "u32"; case NVS_TYPE_I32: return "i32";
    case NVS_TYPE_U64: return "u64"; case NVS_TYPE_I64: return "i64";
    case NVS_TYPE_STR: return "str"; case NVS_TYPE_BLOB: return "blob";
    default: return nullptr;
  }
}

// ============================================================
char* copiaCrea(size_t& len) {
  JsonDocument d(&psAlloc);
  d["enh"] = "copia";
  d["versione"] = COPIA_VERSIONE;
  time_t ora = time(nullptr);
  if (ora > 1700000000) {
    char t[24];
    struct tm tm;
    localtime_r(&ora, &tm);
    strftime(t, sizeof(t), "%Y-%m-%d %H:%M", &tm);
    d["data"] = t;
  }
  JsonArray nv = d["nvs"].to<JsonArray>();
  nvs_iterator_t it = nullptr;
  esp_err_t e = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_ANY, &it);
  while (e == ESP_OK) {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info);
    const char* tipo = nomeTipo(info.type);
    nvs_handle_t h;
    if (tipo && !escluso(info.namespace_name) && nvs_open(info.namespace_name, NVS_READONLY, &h) == ESP_OK) {
      JsonObject o = nv.add<JsonObject>();
      o["ns"] = (const char*)info.namespace_name;
      o["k"] = (const char*)info.key;
      o["t"] = tipo;
      switch (info.type) {
        case NVS_TYPE_U8:  { uint8_t v;  nvs_get_u8(h, info.key, &v);  o["v"] = v; break; }
        case NVS_TYPE_I8:  { int8_t v;   nvs_get_i8(h, info.key, &v);  o["v"] = v; break; }
        case NVS_TYPE_U16: { uint16_t v; nvs_get_u16(h, info.key, &v); o["v"] = v; break; }
        case NVS_TYPE_I16: { int16_t v;  nvs_get_i16(h, info.key, &v); o["v"] = v; break; }
        case NVS_TYPE_U32: { uint32_t v; nvs_get_u32(h, info.key, &v); o["v"] = v; break; }
        case NVS_TYPE_I32: { int32_t v;  nvs_get_i32(h, info.key, &v); o["v"] = v; break; }
        case NVS_TYPE_U64: { uint64_t v; nvs_get_u64(h, info.key, &v); o["v"] = String(v); break; }   // come testo: JSON perde le cifre
        case NVS_TYPE_I64: { int64_t v;  nvs_get_i64(h, info.key, &v); o["v"] = String(v); break; }
        case NVS_TYPE_STR: {
          size_t n = 0;
          nvs_get_str(h, info.key, nullptr, &n);
          char* s = (char*)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
          if (s && nvs_get_str(h, info.key, s, &n) == ESP_OK) o["v"] = s;
          free(s);
          break;
        }
        default: {   // blob
          size_t n = 0;
          nvs_get_blob(h, info.key, nullptr, &n);
          uint8_t* b = (uint8_t*)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
          if (b && nvs_get_blob(h, info.key, b, &n) == ESP_OK) o["v"] = b64(b, n);
          free(b);
        }
      }
      nvs_close(h);
    }
    e = nvs_entry_next(&it);
  }
  nvs_release_iterator(it);

  JsonObject fi = d["file"].to<JsonObject>();
  File dir = LittleFS.open("/");
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    if (f.isDirectory() || !fileDaCopiare(f.name())) continue;
    size_t n = f.size();
    uint8_t* b = (uint8_t*)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
    if (!b) continue;
    n = f.read(b, n);
    fi[String("/") + f.name()] = b64(b, n);
    free(b);
  }

  len = measureJsonPretty(d);
  char* out = (char*)heap_caps_malloc(len + 1, MALLOC_CAP_SPIRAM);
  if (!out) return nullptr;
  serializeJsonPretty(d, out, len + 1);
  return out;
}

// ============================================================
static char* accettata = nullptr;
static size_t accettataLen = 0;
static uint32_t accettataAlle = 0;

bool copiaAccetta(char* buf, size_t len, String& errore) {
  JsonDocument d(&psAlloc);
  if (deserializeJson(d, buf, len) || strcmp(d["enh"] | "", "copia") || !d["nvs"].is<JsonArray>()) {
    errore = "Non è un file di copia di ESP-NOW Home";
    free(buf);
    return false;
  }
  if ((d["versione"] | 0) > COPIA_VERSIONE) {
    errore = "Copia fatta da un firmware più nuovo: aggiorna prima l'ESP rete";
    free(buf);
    return false;
  }
  if (accettata) {
    errore = "Un ripristino è già in corso";
    free(buf);
    return false;
  }
  accettataLen = len;
  accettataAlle = millis();
  accettata = buf;   // letto da copiaPoll() nel task di loop()
  return true;
}

static bool scrivi(nvs_handle_t h, const char* k, const char* t, JsonVariantConst v) {
  if (!strcmp(t, "u8")) return nvs_set_u8(h, k, v.as<uint8_t>()) == ESP_OK;
  if (!strcmp(t, "i8")) return nvs_set_i8(h, k, v.as<int8_t>()) == ESP_OK;
  if (!strcmp(t, "u16")) return nvs_set_u16(h, k, v.as<uint16_t>()) == ESP_OK;
  if (!strcmp(t, "i16")) return nvs_set_i16(h, k, v.as<int16_t>()) == ESP_OK;
  if (!strcmp(t, "u32")) return nvs_set_u32(h, k, v.as<uint32_t>()) == ESP_OK;
  if (!strcmp(t, "i32")) return nvs_set_i32(h, k, v.as<int32_t>()) == ESP_OK;
  if (!strcmp(t, "u64")) return nvs_set_u64(h, k, strtoull(v | "0", nullptr, 10)) == ESP_OK;
  if (!strcmp(t, "i64")) return nvs_set_i64(h, k, strtoll(v | "0", nullptr, 10)) == ESP_OK;
  if (!strcmp(t, "str")) return nvs_set_str(h, k, v | "") == ESP_OK;
  if (!strcmp(t, "blob")) {
    size_t n;
    uint8_t* b = deb64(v | "", n);
    if (!b) return false;
    bool ok = nvs_set_blob(h, k, b, n) == ESP_OK;
    free(b);
    return ok;
  }
  return false;
}

void copiaPoll() {
  if (!accettata || millis() - accettataAlle < 500) return;   // la risposta HTTP parte prima
  JsonDocument d(&psAlloc);
  deserializeJson(d, accettata, accettataLen);
  // numeri di sequenza della radio: il più alto tra quello di adesso e quello della copia, più un bel salto
  uint32_t seqOra = 0;
  nvs_handle_t h;
  if (nvs_open("rete", NVS_READONLY, &h) == ESP_OK) { nvs_get_u32(h, "radioseq", &seqOra); nvs_close(h); }
  uint32_t seqCopia = 0;
  for (JsonObjectConst o : d["nvs"].as<JsonArrayConst>())
    if (!strcmp(o["ns"] | "", "rete") && !strcmp(o["k"] | "", "radioseq")) seqCopia = o["v"] | 0u;

  // ogni namespace della copia si svuota e si riscrive com'era
  String fatti = "|";
  int scritte = 0, errori = 0;
  for (JsonObjectConst o : d["nvs"].as<JsonArrayConst>()) {
    const char* ns = o["ns"] | "";
    if (!*ns || escluso(ns) || strlen(ns) > 15) continue;
    if (nvs_open(ns, NVS_READWRITE, &h) != ESP_OK) { errori++; continue; }
    String chiave = String("|") + ns + "|";
    if (fatti.indexOf(chiave) < 0) { nvs_erase_all(h); fatti += String(ns) + "|"; }
    if (scrivi(h, o["k"] | "", o["t"] | "", o["v"])) scritte++; else errori++;
    nvs_commit(h);
    nvs_close(h);
  }
  if (nvs_open("rete", NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_u32(h, "radioseq", max(seqOra, seqCopia) + COPIA_SEQ_SALTO);
    nvs_commit(h);
    nvs_close(h);
  }
  // file: automazioni e calendari della copia (quelli che non ci sono restano)
  for (JsonPairConst p : d["file"].as<JsonObjectConst>()) {
    const char* nome = p.key().c_str();
    if (nome[0] != '/' || !fileDaCopiare(nome + 1)) continue;
    size_t n;
    uint8_t* b = deb64(p.value() | "", n);
    if (!b) { errori++; continue; }
    File f = LittleFS.open(nome, "w");
    if (f) { f.write(b, n); f.close(); } else errori++;
    free(b);
  }
  free(accettata);
  accettata = nullptr;
  Serial.printf("Copia di sicurezza ripristinata: %d valori, %d errori. Riavvio\n", scritte, errori);
  storicoMotivoRiavvio("ripristino della copia di sicurezza");
  delay(200);
  reteRiavvia();
}
