#include "ota.h"
#include "core.h"
#include <MD5Builder.h>
#include "uart_link.h"  // ULINK_MAX_DATA

#define OTA_TIMEOUT_MS     3000              // conferma di un pezzo non arrivata: si ritrasmette
#define OTA_END_TIMEOUT_MS 8000              // la verifica finale sul dispositivo richiede più tempo
#define OTA_WAKE_TIMEOUT_MS (20UL * 60000)   // nodo a batteria: attesa massima del risveglio
#define OTA_MAX_RETRIES    10
#define OTA_BEGIN_RETRIES  2                 // a batteria ogni tentativo aspetta fino a 3 risvegli

enum Phase : uint8_t { PH_IDLE, PH_RECV, PH_WAIT, PH_SEND, PH_CHECK, PH_OK, PH_ERR };
static const char* const PHASE_NAME[] = {"", "ricezione", "attesa", "invio", "verifica", "ok", "errore"};

static struct {
  volatile Phase phase;
  OtaTarget target;
  int idx;
  uint16_t nodeId;
  char name[NAME_LEN];
  // file da mandare (radio e nodi)
  uint8_t* img;
  size_t size;
  uint8_t md5[16];
  // pezzo in volo
  uint8_t op;
  size_t offset;
  uint16_t chunk, tag;
  uint32_t sentAt, startedAt;
  uint8_t retries;
  // avanzamento e messaggi
  volatile size_t done, total;
  char msg[140];
  volatile bool dirty, notifyPending;
  bool notifyError;
  uint8_t lastPrintPct;
} st;

static uint16_t tagCounter = 0;

static bool active() { return st.phase >= PH_RECV && st.phase <= PH_CHECK; }
bool otaBusy() { return active(); }

static const char* targetName(OtaTarget t) {
  switch (t) {
    case OTA_RETE: return "ESP rete";
    case OTA_FS: return "pagina web";
    case OTA_RADIO: return "radio";
    default: return "nodo";
  }
}

// ============================================================
// Carta d'identità
// ============================================================
static const char PAT[] = "ENHFW1|";

void FwIdScanner::feed(const uint8_t* d, size_t len) {
  for (size_t i = 0; i < len && !found_; i++) {
    uint8_t c = d[i];
    if (n_ < 7) {
      if (c == (uint8_t)PAT[n_]) n_++;
      else n_ = c == 'E' ? 1 : 0;
      if (n_ == 7) m_ = bars_ = 0;
      continue;
    }
    if (c < 0x20 || c > 0x7E || m_ >= sizeof(buf_) - 1) {  // non è la carta d'identità: si riparte
      n_ = c == 'E' ? 1 : 0;
      continue;
    }
    buf_[m_++] = c;
    if (c == '|' && ++bars_ == 4) {
      buf_[m_] = 0;
      if (parse()) found_ = true;
      else n_ = 0;
    }
  }
}

// "ruolo|tipo|batteria|data|"
bool FwIdScanner::parse() {
  char* f[4];
  char* p = buf_;
  for (int k = 0; k < 4; k++) {
    f[k] = p;
    char* bar = strchr(p, '|');
    if (!bar) return false;
    *bar = 0;
    p = bar + 1;
  }
  size_t rl = strlen(f[0]);
  if (!rl || rl >= sizeof(id_.role) || strlen(f[3]) >= sizeof(id_.date)) return false;
  for (int k = 1; k <= 2; k++) {
    if (!*f[k]) return false;
    for (char* q = f[k]; *q; q++) if (*q < '0' || *q > '9') return false;
  }
  strcpy(id_.role, f[0]);
  id_.type = atoi(f[1]);
  id_.batt = atoi(f[2]);
  strcpy(id_.date, f[3]);
  return true;
}

static const char* roleName(const char* role) {
  if (!strcmp(role, "rete")) return "dell'ESP rete";
  if (!strcmp(role, "radio")) return "della radio";
  if (!strcmp(role, "nodo")) return "di un nodo";
  return "sconosciuto";
}

bool otaCheckId(const FwIdScanner& s, OtaTarget t, int nodeIdx, char* err, size_t errLen) {
  if (!s.found()) {
    snprintf(err, errLen, "Il file non è un firmware di ESP-NOW Home aggiornabile via rete "
                          "(firmware.bin compilato con la versione OTA)");
    return false;
  }
  const FwId& id = s.id();
  const char* want = t == OTA_RETE ? "rete" : t == OTA_RADIO ? "radio" : "nodo";
  if (strcmp(id.role, want)) {
    snprintf(err, errLen, "Questo è il firmware %s, non %s", roleName(id.role), roleName(want));
    return false;
  }
  if (t == OTA_NODE) {
    const Node& n = nodes[nodeIdx];
    if (n.caps & CAP_WIFI) {
      snprintf(err, errLen, "%s è un dispositivo WiFi (HMI): si aggiorna da ESPHome", n.name);
      return false;
    }
    if (id.type != n.type) {
      snprintf(err, errLen, "Questo firmware è per un nodo %s, %s è un nodo %s", nodeTypeName(id.type), n.name,
               nodeTypeName(n.type));
      return false;
    }
    bool batt = n.caps & CAP_BATTERY;
    if ((bool)id.batt != batt) {
      snprintf(err, errLen, "Questo firmware è per un sensore %s, %s è %s", id.batt ? "a batteria" : "alimentato da USB",
               n.name, batt ? "a batteria (usa l'ambiente _batt)" : "alimentato da USB (usa l'ambiente senza _batt)");
      return false;
    }
  }
  return true;
}

// ============================================================
// Stato
// ============================================================
static void setPhase(Phase p) {
  st.phase = p;
  st.dirty = true;
}

static void finish(bool ok, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
static void finish(bool ok, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(st.msg, sizeof(st.msg), fmt, ap);
  va_end(ap);
  if (st.img) { free(st.img); st.img = nullptr; }
  setPhase(ok ? PH_OK : PH_ERR);
  st.notifyError = !ok;
  st.notifyPending = true;  // il messaggio parte dal task di loop (otaPoll)
}

void otaRecvBegin(OtaTarget t, int nodeIdx, size_t total) {
  st.target = t;
  st.idx = nodeIdx;
  st.nodeId = t == OTA_NODE ? nodes[nodeIdx].id : 0;
  strlcpy(st.name, t == OTA_NODE ? nodes[nodeIdx].name : targetName(t), sizeof(st.name));
  st.total = total;
  st.done = 0;
  st.msg[0] = 0;
  st.startedAt = millis();
  setPhase(PH_RECV);
}

void otaRecvProgress(size_t got) {
  st.done = got;
  st.dirty = true;
}

void otaRecvFail(const char* msg) { finish(false, "%s", msg); }

void otaSelfDone(const char* msg) {
  st.done = st.total;
  finish(true, "%s", msg);
}

void otaStatusJson(JsonObject o) {
  o["active"] = active();
  if (st.phase == PH_IDLE) return;
  o["phase"] = PHASE_NAME[st.phase];
  o["target"] = st.target == OTA_RETE ? "rete" : st.target == OTA_FS ? "fs" : st.target == OTA_RADIO ? "radio" : "nodo";
  if (st.target == OTA_NODE) o["id"] = st.nodeId;
  o["name"] = st.name;
  o["pct"] = st.total ? (int)((uint64_t)st.done * 100 / st.total) : 0;
  o["done"] = (uint32_t)st.done;
  o["total"] = (uint32_t)st.total;
  o["s"] = (millis() - st.startedAt) / 1000;
  if (st.msg[0]) o["msg"] = st.msg;
}

void otaPrintStatus() {
  if (st.phase == PH_IDLE) { Serial.println("Nessun aggiornamento dall'avvio."); return; }
  Serial.printf("Aggiornamento %s: %s, %u%% (%u/%u byte, %u s)%s%s\n", st.name, PHASE_NAME[st.phase],
                st.total ? (unsigned)((uint64_t)st.done * 100 / st.total) : 0, (unsigned)st.done, (unsigned)st.total,
                (unsigned)((millis() - st.startedAt) / 1000), st.msg[0] ? " - " : "", st.msg);
}

// ============================================================
// Invio a pezzi
// ============================================================
static void sendOp(uint8_t op) {
  uint8_t out[ULINK_MAX_DATA];
  size_t h = st.target == OTA_NODE ? sizeof(UNodeOta) : 2;
  uint8_t* pkt = out + h;
  size_t n = 1;
  pkt[0] = op;
  if (op == OTA_BEGIN) {
    OtaBegin b;
    b.size = st.size;
    memcpy(b.md5, st.md5, 16);
    memcpy(pkt + 1, &b, sizeof(b));
    n += sizeof(b);
  } else if (op == OTA_DATA) {
    size_t max = st.target == OTA_NODE ? OTA_NODE_CHUNK : OTA_RADIO_CHUNK;
    st.chunk = min(max, st.size - st.offset);
    uint32_t off = st.offset;
    memcpy(pkt + 1, &off, 4);
    memcpy(pkt + 5, st.img + st.offset, st.chunk);
    n += 4 + st.chunk;
  }
  st.op = op;
  st.tag = OTA_TAG_BIT | (++tagCounter & 0x7FFF);
  if (st.target == OTA_NODE) {
    UNodeOta u = {st.nodeId, st.tag};
    memcpy(out, &u, sizeof(u));
  } else {
    memcpy(out, &st.tag, 2);
  }
  st.sentAt = millis();
  // coda UART piena: si riprova al giro dopo (vedi otaPoll)
  if (!radioSend(st.target == OTA_NODE ? U_NODE_OTA : U_RADIO_OTA, out, h + n)) st.sentAt -= OTA_TIMEOUT_MS;
}

static void retry() {
  uint8_t max = st.op == OTA_BEGIN ? OTA_BEGIN_RETRIES : OTA_MAX_RETRIES;
  if (++st.retries > max) {
    otaAbort(st.op == OTA_BEGIN && st.phase == PH_WAIT ? "il sensore non si è svegliato" : "il dispositivo non risponde");
    return;
  }
  if (coreVerbose) Serial.printf("OTA: ritrasmetto (op %u, offset %u, tentativo %u)\n", st.op, (unsigned)st.offset, st.retries);
  sendOp(st.op);
}

// Esito del pezzo in volo. delivered = il dispositivo ha risposto (result = AckResult).
static void onAck(bool delivered, uint8_t result) {
  if (!delivered) { retry(); return; }
  if (result != ACK_OK) {
    const char* why = st.op == OTA_BEGIN ? "il dispositivo rifiuta l'aggiornamento (file troppo grande o "
                                           "firmware senza OTA: va caricato una volta con il cavo)"
                    : st.op == OTA_END   ? "verifica fallita sul dispositivo: firmware non integro o per un altro chip"
                                         : "errore di scrittura sul dispositivo";
    otaAbort(why);
    return;
  }
  st.retries = 0;
  switch (st.op) {
    case OTA_BEGIN:
      if (st.phase == PH_WAIT) st.startedAt = millis();  // da qui si contano i secondi dell'invio
      setPhase(PH_SEND);
      st.offset = 0;
      sendOp(OTA_DATA);
      break;
    case OTA_DATA: {
      st.offset += st.chunk;
      st.done = st.offset;
      st.dirty = true;
      uint8_t pct = (uint64_t)st.offset * 100 / st.size;
      if (pct / 10 != st.lastPrintPct / 10) Serial.printf("OTA %s: %u%%\n", st.name, pct);
      st.lastPrintPct = pct;
      if (st.offset >= st.size) {
        setPhase(PH_CHECK);
        sendOp(OTA_END);
      } else {
        sendOp(OTA_DATA);
      }
      break;
    }
    case OTA_END:
      finish(true, "%s aggiornat%s in %u s: si riavvia", st.name, st.target == OTA_RADIO ? "a" : "o",
             (unsigned)((millis() - st.startedAt) / 1000));
      break;
  }
}

void otaStart(OtaTarget t, int nodeIdx, uint8_t* img, size_t size) {
  if (t == OTA_NODE && (nodeIdx < 0 || !nodes[nodeIdx].id)) {
    free(img);
    finish(false, "Dispositivo rimosso");
    return;
  }
  st.img = img;
  st.size = size;
  st.total = size;
  st.done = 0;
  st.offset = 0;
  st.retries = 0;
  st.lastPrintPct = 0;
  st.startedAt = millis();
  MD5Builder md5;
  md5.begin();
  md5.add(img, size);
  md5.calculate();
  md5.getBytes(st.md5);
  bool sleepy = t == OTA_NODE && nodeOnBattery(nodeIdx);
  Serial.printf("OTA %s: %u byte, MD5 %s\n", st.name, (unsigned)size, md5.toString().c_str());
  if (sleepy) {
    snprintf(st.msg, sizeof(st.msg), "In attesa che %s si svegli (al massimo 5 minuti; un contatto o un PIR si "
                                     "sveglia subito se lo fai scattare)", st.name);
    notify(false, "%s", st.msg);
  } else {
    st.msg[0] = 0;
  }
  setPhase(sleepy ? PH_WAIT : PH_SEND);
  sendOp(OTA_BEGIN);
}

void otaAbort(const char* why) {
  if (!active()) return;
  // il dispositivo smette di aspettare i pezzi (la sua conferma si ignora: l'aggiornamento è già chiuso)
  if (st.phase >= PH_WAIT) sendOp(OTA_ABORT);
  finish(false, "Aggiornamento di %s non riuscito: %s", st.name, why);
}

void otaOnResult(const UResult& r) {
  if (!active() || st.phase < PH_WAIT || r.tag != st.tag) return;  // conferme vecchie (ritrasmissioni)
  switch (r.status) {
    case RES_OK: onAck(true, r.ackResult); break;
    case RES_UNKNOWN_ID: otaAbort("la radio non conosce il dispositivo"); break;
    default: onAck(false, 0); break;  // nessun ACK o coda piena: si ritrasmette
  }
}

void otaOnRadioRes(const URadioOtaRes& r) {
  if (!active() || st.target != OTA_RADIO || r.tag != st.tag) return;
  onAck(true, r.result);
}

void otaOnRadioReady() {
  if (!active() || st.phase < PH_WAIT) return;
  if (st.target == OTA_RADIO) { otaAbort("la radio si è riavviata"); return; }
  // la radio ha perso la coda: il pezzo in volo si rimanda subito
  if (st.target == OTA_NODE) sendOp(st.op);
}

void otaPoll() {
  if (active() && st.phase >= PH_WAIT && st.target == OTA_NODE && findById(st.nodeId) < 0) {
    otaAbort("dispositivo rimosso");
  }
  if (active() && st.phase >= PH_WAIT) {
    uint32_t limit = st.phase == PH_WAIT ? OTA_WAKE_TIMEOUT_MS : st.op == OTA_END ? OTA_END_TIMEOUT_MS : OTA_TIMEOUT_MS;
    if (millis() - st.sentAt > limit) onAck(false, 0);
  }
  if (st.notifyPending) {
    st.notifyPending = false;
    notify(st.notifyError, "%s", st.msg);
  }
  static uint32_t lastUi = 0;
  if (st.dirty && (millis() - lastUi >= 300 || !active())) {
    st.dirty = false;
    lastUi = millis();
    uiOta();
  }
}
