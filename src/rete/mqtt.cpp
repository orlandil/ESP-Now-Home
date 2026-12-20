// ESP rete — MQTT: vedi mqtt.h.
#include "mqtt.h"
#include "core.h"
#include "ventola.h"
#include <WiFi.h>
#include <Preferences.h>
#include <mqtt_client.h>
#include <esp_rom_crc.h>

#define MQ_QUEUE_LEN     8
#define MQ_TOPIC_MAX     96
#define MQ_DATA_MAX      64
#define MQ_TX_LEN        48      // messaggi in attesa del task di invio
#define MQ_TX_BUDGET     16      // con più messaggi in attesa si aspetta prima di pubblicare altro
#define MQ_BRIDGE_MS     60000
#define DISC_PREFIX      "homeassistant"

// oggetti della discovery di un dispositivo (bit di Pub.objs)
enum : uint8_t {
  OB_RELAY = 0,                  // 0-7: canali dei relè
  OB_MEAS = 8,                   // 8 + MeasKind (1..13)
  OB_BATT = 24, OB_LOWBATT, OB_BIN, OB_COVER, OB_CLIMATE, OB_RSSI,
  OB_COUNT
};

static struct {
  bool on = false, disc = true;
  String host, user, pass, prefix = "enh";
  uint16_t port = 1883;
} cfg;

static Preferences mprefs;
static esp_mqtt_client_handle_t client = nullptr;
static volatile bool connected = false, justConnected = false;
static volatile int lastErr = 0;          // 0 nessuno, 1 non raggiungibile, 2 utente/password, 3 rifiutato, 4 perso
static uint32_t sentMsgs = 0, recvCmds = 0;
static char bridgeId[20];                 // enh_<MAC del WiFi>

struct MqMsg { char topic[MQ_TOPIC_MAX]; char data[MQ_DATA_MAX]; };
static QueueHandle_t rxQueue;
// Invio: loop() mette i messaggi (copiati in PSRAM) in txQueue e il task mqttTx li spedisce con
// esp_mqtt_client_publish. esp_mqtt_client_enqueue lascerebbe il lavoro al task del client, che ne spedisce
// uno per giro (circa uno al secondo quando non arriva niente). txMutex: il client non si distrugge durante un invio.
struct TxMsg { char* buf; uint16_t tlen, plen; uint8_t qos; bool retain; };
static QueueHandle_t txQueue;
static SemaphoreHandle_t txMutex;
static uint32_t txDropped = 0;

// cosa è stato pubblicato per ogni posto del registro
struct Pub {
  uint16_t id;
  uint8_t  mac[6];
  uint32_t discSig;    // firma di ciò che decide la discovery (0 = da ripubblicare)
  uint32_t objs;       // oggetti della discovery pubblicati
  uint32_t stateHash;  // 0 = da ripubblicare
  int8_t   avail;      // -1 = da ripubblicare
  bool     check;      // stato forse cambiato: si confronta con l'ultimo pubblicato
};
static Pub pubs[MAX_PEERS];
static uint8_t nextSlot = 0;
static bool bridgeDirty = true;
static uint32_t bridgeAt = 0;

// ---------------- Pubblicazione ----------------
static bool pub(const char* topic, const char* payload, bool retain, int qos = 0) {
  if (!client || !connected) return false;
  TxMsg m;
  m.tlen = strlen(topic);
  m.plen = strlen(payload);
  m.qos = qos;
  m.retain = retain;
  m.buf = (char*)ps_malloc(m.tlen + m.plen + 2);
  if (!m.buf) { txDropped++; return false; }
  memcpy(m.buf, topic, m.tlen + 1);
  memcpy(m.buf + m.tlen + 1, payload, m.plen + 1);
  if (xQueueSend(txQueue, &m, 0) != pdTRUE) { free(m.buf); txDropped++; return false; }
  sentMsgs++;
  return true;
}

static void txTask(void*) {
  TxMsg m;
  for (;;) {
    if (xQueueReceive(txQueue, &m, portMAX_DELAY) != pdTRUE) continue;
    xSemaphoreTake(txMutex, portMAX_DELAY);
    if (client && connected)
      esp_mqtt_client_publish(client, m.buf, m.plen ? m.buf + m.tlen + 1 : "", m.plen, m.qos, m.retain);
    xSemaphoreGive(txMutex);
    free(m.buf);
  }
}

static bool pubJson(const char* topic, JsonDocument& d, bool retain) {
  static char buf[1600];
  size_t n = serializeJson(d, buf, sizeof(buf));
  if (n == 0 || n >= sizeof(buf) - 1) return false;
  return pub(topic, buf, retain);
}

static String base(uint16_t id) { return cfg.prefix + "/" + id; }

static void macHex(const uint8_t m[6], char* out) {
  sprintf(out, "%02x%02x%02x%02x%02x%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}

static const char* typeModel(uint8_t t) {
  switch (t) {
    case NODE_RELAY: return "Relè";
    case NODE_TEMP_HUM: return "Temperatura e umidità";
    case NODE_PIR: return "PIR";
    case NODE_CONTACT: return "Contatto";
    case NODE_CAMERA: return "Telecamera";
    case NODE_SENSORS: return "Sensori";
    case NODE_MOTOR: return "Motore";
    case NODE_THERMO: return "Termostato";
    case NODE_PRINTER: return "Stampante 3D";
    default: return "?";
  }
}

// ---------------- Stato di un dispositivo ----------------
static void stateJson(JsonDocument& d, int i) {
  const Node& n = nodes[i];
  const NodeRt& r = rt[i];
  d["name"] = n.name;
  d["room"] = n.room;
  d["type"] = nodeTypeName(n.type);
  if (r.hasRelay) {
    JsonArray on = d["on"].to<JsonArray>();
    for (int c = 0; c < r.relay.channels; c++) on.add((bool)((r.relay.mask >> c) & 1));
  }
  if (r.hasTH) {
    d["temp"] = r.temp_c100 / 100.0;
    d["hum"] = r.hum_c100 / 100.0;
  }
  for (uint8_t k = 1; k < M_COUNT; k++) {
    if (!(r.measMask & (1 << k))) continue;
    float v = measValue(k, r.meas[k]);
    d[measKey(k)] = measRound(k, v);
  }
  if (r.batt_mV) {
    d["batt"] = roundf(r.batt_mV / 10.0f) / 100;
    d["lowBatt"] = r.batt_mV < LOW_BATT_MV;
  }
  if (r.hasBin) d["active"] = r.active;
  if (r.hasMotor) {
    d["pos"] = r.motor.pct;
    d["moving"] = r.motor.moving;
  }
  if (n.type == NODE_THERMO) {
    JsonObject t = d["thermo"].to<JsonObject>();
    if (r.hasThermo) {
      const ThermoState& s = r.thermo;
      static const char* modes[] = {"off", "auto", "on"};
      t["on"] = (bool)s.on;
      t["mode"] = s.mode <= TM_ON ? modes[s.mode] : "?";
      t["cool"] = (bool)(s.flags & TF_COOL);
      if (s.temp_c10 != TEMP_NONE) t["temp"] = s.temp_c10 / 10.0;
      t["set"] = s.set_c10 / 10.0;
      t["hyst"] = s.hyst_c10 / 10.0;
    }
  }
  if (r.lastSeen && r.rssi) d["rssi"] = r.rssi;   // 0 = non ancora noto
}

// ---------------- Discovery di Home Assistant ----------------
static uint16_t measKindsOf(int i) {
  const Node& n = nodes[i];
  if (n.type == NODE_TEMP_HUM) return (1 << M_TEMP) | (1 << M_HUM);
  if (n.type == NODE_SENSORS) return n.measKinds | rt[i].measMask;
  return 0;
}

static bool thermoCool(int i) { return rt[i].hasThermo && (rt[i].thermo.flags & TF_COOL); }

static uint32_t objsOf(int i) {
  if (!cfg.disc) return 0;
  const Node& n = nodes[i];
  uint32_t o = 1u << OB_RSSI;
  switch (n.type) {
    case NODE_RELAY: for (int c = 0; c < n.channels && c < 8; c++) o |= 1u << (OB_RELAY + c); break;
    case NODE_PIR: case NODE_CONTACT: case NODE_CAMERA: o |= 1u << OB_BIN; break;
    case NODE_MOTOR: o |= 1u << OB_COVER; break;
    case NODE_THERMO: o |= 1u << OB_CLIMATE; break;
  }
  uint16_t mk = measKindsOf(i);
  for (uint8_t k = 1; k < M_COUNT; k++) if (mk & (1 << k)) o |= 1u << (OB_MEAS + k);
  if (nodeOnBattery(i)) o |= (1u << OB_BATT) | (1u << OB_LOWBATT);
  return o;
}

static uint32_t discSigOf(int i) {
  const Node& n = nodes[i];
  struct __attribute__((packed)) {
    uint32_t objs; uint8_t type, channels, cool; char name[NAME_LEN]; char room[ROOM_LEN];
  } s = {};
  s.objs = objsOf(i);
  s.type = n.type;
  s.channels = n.channels;
  s.cool = thermoCool(i);
  memcpy(s.name, n.name, NAME_LEN);
  memcpy(s.room, n.room, ROOM_LEN);
  uint32_t h = esp_rom_crc32_le(0, (const uint8_t*)&s, sizeof(s));
  h = esp_rom_crc32_le(h, (const uint8_t*)cfg.prefix.c_str(), cfg.prefix.length());
  return h ? h : 1;
}

static const char* componentOf(uint8_t ob) {
  if (ob < OB_MEAS) return "switch";
  if (ob < OB_BATT || ob == OB_BATT || ob == OB_RSSI) return "sensor";
  if (ob == OB_LOWBATT || ob == OB_BIN) return "binary_sensor";
  if (ob == OB_COVER) return "cover";
  return "climate";
}

static void objName(uint8_t ob, char* out) {
  if (ob < OB_MEAS) sprintf(out, "relay%u", ob - OB_RELAY + 1);
  else if (ob < OB_BATT) strcpy(out, measKey(ob - OB_MEAS));
  else {
    static const char* nm[] = {"batt", "lowbatt", "bin", "cover", "climate", "rssi"};
    strcpy(out, nm[ob - OB_BATT]);
  }
}

static String configTopic(const uint8_t mac[6], uint8_t ob) {
  char m[13], o[16];
  macHex(mac, m);
  objName(ob, o);
  return String(DISC_PREFIX "/") + componentOf(ob) + "/enh_" + m + "/" + o + "/config";
}

static void publishConfig(int i, uint8_t ob) {
  const Node& n = nodes[i];
  char m[13], o[16], uid[40];
  macHex(n.mac, m);
  objName(ob, o);
  snprintf(uid, sizeof(uid), "enh_%s_%s", m, o);
  String b = base(n.id), st = b + "/state";

  JsonDocument d;
  d["uniq_id"] = uid;
  d["stat_t"] = st;
  JsonArray av = d["avty"].to<JsonArray>();
  av.add<JsonObject>()["t"] = cfg.prefix + "/status";
  av.add<JsonObject>()["t"] = b + "/avail";
  d["avty_mode"] = "all";
  JsonObject dev = d["dev"].to<JsonObject>();
  char did[20];
  snprintf(did, sizeof(did), "enh_%s", m);
  dev["ids"].to<JsonArray>().add(did);
  dev["name"] = n.name;
  dev["mdl"] = typeModel(n.type);
  dev["mf"] = "ESP-NOW Home";
  if (*n.room) dev["sa"] = n.room;
  dev["via_device"] = bridgeId;

  if (ob < OB_MEAS) {                                   // relè
    int c = ob - OB_RELAY;
    if (n.channels > 1) { char nm[16]; snprintf(nm, sizeof(nm), "Canale %d", c + 1); d["name"] = nm; }
    else d["name"] = nullptr;                           // solo il nome del dispositivo
    d["cmd_t"] = b + "/set/relay" + (c + 1);
    d["val_tpl"] = String("{{ 'ON' if value_json.on is defined and value_json.on[") + c + "] else 'OFF' }}";
  } else if (ob < OB_BATT) {                            // misure
    uint8_t k = ob - OB_MEAS;
    d["val_tpl"] = String("{{ value_json.get('") + measKey(k) + "') }}";
    d["stat_cla"] = "measurement";
    switch (k) {
      case M_TEMP:  d["dev_cla"] = "temperature"; d["unit_of_meas"] = "°C"; break;
      case M_TEMP2: d["dev_cla"] = "temperature"; d["unit_of_meas"] = "°C"; d["name"] = "Sonda"; break;
      case M_HUM:   d["dev_cla"] = "humidity"; d["unit_of_meas"] = "%"; break;
      case M_PRESS: d["dev_cla"] = "atmospheric_pressure"; d["unit_of_meas"] = "hPa"; break;
      case M_LUX:   d["dev_cla"] = "illuminance"; d["unit_of_meas"] = "lx"; break;
      case M_CO2:   d["dev_cla"] = "carbon_dioxide"; d["unit_of_meas"] = "ppm"; break;
      case M_SOUND: d["name"] = "Rumore"; d["unit_of_meas"] = "%"; d["ic"] = "mdi:volume-high"; break;
      case M_SOUND_PEAK: d["name"] = "Rumore (picco)"; d["unit_of_meas"] = "%"; d["ic"] = "mdi:volume-vibrate"; break;
      case M_POWER: d["dev_cla"] = "power"; d["unit_of_meas"] = "W"; break;
      case M_ENERGY: d["dev_cla"] = "energy"; d["unit_of_meas"] = "kWh"; d["stat_cla"] = "total_increasing"; break;
      case M_CURRENT: d["dev_cla"] = "current"; d["unit_of_meas"] = "A"; break;
      case M_VOLTAGE: d["dev_cla"] = "voltage"; d["unit_of_meas"] = "V"; break;
      case M_GAS:   d["name"] = "Aria"; d["unit_of_meas"] = "kΩ"; d["ic"] = "mdi:air-filter"; break;
    }
  } else if (ob == OB_BATT) {
    d["dev_cla"] = "voltage"; d["unit_of_meas"] = "V"; d["stat_cla"] = "measurement"; d["ent_cat"] = "diagnostic";
    d["val_tpl"] = "{{ value_json.get('batt') }}";
  } else if (ob == OB_LOWBATT) {
    d["dev_cla"] = "battery"; d["ent_cat"] = "diagnostic";
    d["val_tpl"] = "{{ 'ON' if value_json.lowBatt else 'OFF' }}";
  } else if (ob == OB_BIN) {
    d["dev_cla"] = n.type == NODE_CONTACT ? "door" : "motion";
    d["val_tpl"] = "{{ 'ON' if value_json.active else 'OFF' }}";
  } else if (ob == OB_RSSI) {
    d["dev_cla"] = "signal_strength"; d["unit_of_meas"] = "dBm"; d["stat_cla"] = "measurement";
    d["ent_cat"] = "diagnostic"; d["en"] = false;      // disattivato di serie in HA
    d["val_tpl"] = "{{ value_json.get('rssi') }}";
  } else if (ob == OB_COVER) {
    d["name"] = nullptr;
    d["cmd_t"] = b + "/set/cover";
    d["set_pos_t"] = b + "/set/position";
    d["pos_t"] = st;
    d["pos_tpl"] = "{{ value_json.get('pos', 0) }}";
    d["val_tpl"] = "{% set m = value_json.get('moving', 0) %}{{ 'opening' if m == 1 else 'closing' if m == 2 else "
                   "'closed' if value_json.get('pos', 0) == 0 else 'open' }}";
  } else {                                              // termostato
    bool cool = thermoCool(i);
    const char* hm = cool ? "cool" : "heat";
    d.remove("stat_t");
    d["name"] = nullptr;
    JsonArray modes = d["modes"].to<JsonArray>();
    modes.add("off");
    modes.add(hm);
    d["mode_cmd_t"] = b + "/set/mode";
    d["mode_stat_t"] = st;
    d["mode_stat_tpl"] = String("{{ 'off' if value_json.thermo.get('mode', 'off') == 'off' else '") + hm + "' }}";
    d["temp_cmd_t"] = b + "/set/setpoint";
    d["temp_stat_t"] = st;
    d["temp_stat_tpl"] = "{{ value_json.thermo.get('set') }}";
    d["curr_temp_t"] = st;
    d["curr_temp_tpl"] = "{{ value_json.thermo.get('temp') }}";
    d["act_t"] = st;
    d["act_tpl"] = String("{% set t = value_json.thermo %}{{ 'off' if t.get('mode', 'off') == 'off' else '") +
                   (cool ? "cooling" : "heating") + "' if t.get('on') else 'idle' }}";
    d["min_temp"] = 5;
    d["max_temp"] = 35;
    d["temp_step"] = 0.5;
    d["precision"] = 0.1;
    d["temp_unit"] = "C";
  }
  pubJson(configTopic(n.mac, ob).c_str(), d, true);
}

static void clearConfigs(const uint8_t mac[6], uint32_t objs) {
  for (uint8_t ob = 0; ob < OB_COUNT; ob++)
    if (objs & (1u << ob)) pub(configTopic(mac, ob).c_str(), "", true);
}

// Discovery di Home Assistant per il "dispositivo" ESP-NOW Home stesso: temperatura del chip e ventola (diagnostica).
// Con la discovery spenta si pubblica un config vuoto, che la toglie da HA.
static void publishBridgeConfig() {
  for (int k = 0; k < 2; k++) {
    JsonDocument d;
    char uid[32];
    snprintf(uid, sizeof(uid), "%s_%s", bridgeId, k ? "fan" : "chip");
    d["uniq_id"] = uid;
    d["stat_t"] = cfg.prefix + "/bridge/state";
    d["avty_t"] = cfg.prefix + "/status";
    d["ent_cat"] = "diagnostic";
    if (k == 0) {
      d["name"] = "Temperatura del chip";
      d["dev_cla"] = "temperature"; d["unit_of_meas"] = "°C"; d["stat_cla"] = "measurement";
      d["val_tpl"] = "{{ value_json.get('chipTemp') }}";
    } else {
      d["name"] = "Ventola";
      d["dev_cla"] = "running";
      d["val_tpl"] = "{{ 'ON' if value_json.fan else 'OFF' }}";
    }
    JsonObject dev = d["dev"].to<JsonObject>();
    dev["ids"].to<JsonArray>().add(bridgeId);
    dev["name"] = "ESP-NOW Home";
    dev["mdl"] = "ESP rete";
    dev["mf"] = "ESP-NOW Home";
    dev["cu"] = String("http://") + WiFi.localIP().toString();
    String t = String(DISC_PREFIX "/") + (k ? "binary_sensor/" : "sensor/") + bridgeId + "/" + (k ? "fan" : "chip") + "/config";
    if (cfg.disc) pubJson(t.c_str(), d, true);
    else pub(t.c_str(), "", true);
  }
}

static void publishBridgeState() {
  JsonDocument d;
  float t = fanChipTemp();
  if (!isnan(t)) d["chipTemp"] = roundf(t * 10) / 10;
  d["fan"] = fanOn();
  d["uptime"] = (uint32_t)(esp_timer_get_time() / 1000000);
  pubJson((cfg.prefix + "/bridge/state").c_str(), d, false);
}

// ---------------- Un dispositivo: discovery, stato, disponibilità ----------------
static bool hidden(int i) { return nodes[i].opts & OPT_NO_MQTT; }   // escluso dalla pagina ("Visibile su MQTT")

static void serviceSlot(int i) {
  Pub& p = pubs[i];
  if (!nodes[i].id || hidden(i)) {
    if (p.id && nodes[i].id) {   // appena escluso: via la discovery e i messaggi conservati
      clearConfigs(p.mac, p.objs);
      pub((base(p.id) + "/state").c_str(), "", true);
      pub((base(p.id) + "/avail").c_str(), "", true);
    }
    memset(&p, 0, sizeof(p));
    return;
  }
  if (p.id != nodes[i].id || memcmp(p.mac, nodes[i].mac, 6)) {   // posto occupato da un altro dispositivo
    memset(&p, 0, sizeof(p));
    p.id = nodes[i].id;
    memcpy(p.mac, nodes[i].mac, 6);
    p.avail = -1;
  }
  uint32_t sig = discSigOf(i);
  if (sig != p.discSig) {
    uint32_t objs = objsOf(i);
    clearConfigs(p.mac, p.objs & ~objs);
    for (uint8_t ob = 0; ob < OB_COUNT; ob++) if (objs & (1u << ob)) publishConfig(i, ob);
    p.objs = objs;
    p.discSig = sig;
  }
  JsonDocument d;
  stateJson(d, i);
  static char buf[700];
  size_t n = serializeJson(d, buf, sizeof(buf));
  uint32_t h = esp_rom_crc32_le(0, (const uint8_t*)buf, n);
  if (!h) h = 1;
  if (h != p.stateHash && n < sizeof(buf) - 1 && pub((base(p.id) + "/state").c_str(), buf, true)) p.stateHash = h;
  p.check = false;
  int8_t av = rt[i].online ? 1 : 0;
  if (av != p.avail && pub((base(p.id) + "/avail").c_str(), av ? "online" : "offline", true)) p.avail = av;
}

static void markAll(bool disc) {
  for (auto& p : pubs) {
    if (disc) p.discSig = 0;
    p.stateHash = 0;
    p.avail = -1;
  }
  bridgeDirty = true;
}

// ---------------- Comandi ----------------
static bool isOn(const char* s) { return !strcasecmp(s, "ON") || !strcmp(s, "1") || !strcasecmp(s, "true"); }
static bool isOff(const char* s) { return !strcasecmp(s, "OFF") || !strcmp(s, "0") || !strcasecmp(s, "false"); }

// Messaggio ricevuto dal broker: homeassistant/status online = HA riavviato (si ripubblica tutto), oppure
// <prefisso>/<id>/set/<cosa> = comando (relayN, position, cover, mode, setpoint). Dispositivi nascosti: ignorati.
static void handleRx(MqMsg& m) {
  if (!strcmp(m.topic, DISC_PREFIX "/status")) {
    if (!strcmp(m.data, "online")) markAll(true);   // HA riavviato: ripubblica la discovery
    return;
  }
  size_t pl = cfg.prefix.length();
  if (strncmp(m.topic, cfg.prefix.c_str(), pl) || m.topic[pl] != '/') return;
  const char* p = m.topic + pl + 1;
  char* end;
  long id = strtol(p, &end, 10);
  if (end == p || strncmp(end, "/set/", 5)) return;
  const char* what = end + 5;
  int i = findById(id);
  if (i < 0 || hidden(i)) return;
  recvCmds++;
  const char* v = m.data;
  Serial.printf("[mqtt] %s <- %s\n", m.topic, v);
  if (!strncmp(what, "relay", 5)) {
    int ch = atoi(what + 5) - 1;
    if (ch < 0) return;
    if (!strcasecmp(v, "TOGGLE")) nodeToggle(i, ch);
    else if (isOn(v)) nodeSet(i, ch, true);
    else if (isOff(v)) nodeSet(i, ch, false);
  } else if (!strcmp(what, "position")) {
    nodeMove(i, constrain(atoi(v), 0, 100));
  } else if (!strcmp(what, "cover")) {
    if (!strcasecmp(v, "OPEN")) nodeMove(i, 100);
    else if (!strcasecmp(v, "CLOSE")) nodeMove(i, 0);
    else if (!strcasecmp(v, "STOP")) nodeStop(i);
  } else if (!strcmp(what, "mode")) {
    if (!strcasecmp(v, "off")) nodeThermoMode(i, TM_OFF);
    else if (!strcasecmp(v, "on")) nodeThermoMode(i, TM_ON);
    else if (!strcasecmp(v, "auto") || !strcasecmp(v, "heat") || !strcasecmp(v, "cool")) nodeThermoMode(i, TM_AUTO);
  } else if (!strcmp(what, "setpoint")) {
    nodeSetpoint(i, atof(v));
  }
}

// ---------------- Client ----------------
static void onEvent(void*, esp_event_base_t, int32_t eventId, void* data) {   // task del client MQTT
  auto* e = (esp_mqtt_event_handle_t)data;
  if (e->client != client) return;   // client vecchio, in chiusura dopo un cambio delle impostazioni
  switch ((esp_mqtt_event_id_t)eventId) {
    case MQTT_EVENT_CONNECTED:
      connected = true;
      justConnected = true;
      lastErr = 0;
      break;
    case MQTT_EVENT_DISCONNECTED:
      if (connected) lastErr = 4;
      connected = false;
      break;
    case MQTT_EVENT_ERROR:
      if (e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED)
        lastErr = (e->error_handle->connect_return_code == MQTT_CONNECTION_REFUSE_BAD_USERNAME ||
                   e->error_handle->connect_return_code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED) ? 2 : 3;
      else if (!connected) lastErr = 1;
      break;
    case MQTT_EVENT_DATA: {
      if (e->current_data_offset || e->total_data_len >= MQ_DATA_MAX || e->topic_len >= MQ_TOPIC_MAX) break;
      MqMsg m;
      memcpy(m.topic, e->topic, e->topic_len);
      m.topic[e->topic_len] = 0;
      memcpy(m.data, e->data, e->data_len);
      m.data[e->data_len] = 0;
      xQueueSend(rxQueue, &m, 0);
      break;
    }
    default: break;
  }
}

static void stopClient() {
  if (!client) return;
  if (connected) {   // "offline" subito, invece di aspettare che il broker se ne accorga
    esp_mqtt_client_publish(client, (cfg.prefix + "/status").c_str(), "offline", 0, 1, 1);
    delay(50);
  }
  xSemaphoreTake(txMutex, portMAX_DELAY);
  esp_mqtt_client_handle_t old = client;
  client = nullptr;
  connected = false;
  xSemaphoreGive(txMutex);
  // destroy aspetta che il task del client si fermi: se sta provando a collegarsi può volerci fino al timeout di rete,
  // e loop() ha il watchdog a 5 s. Lo fa un task a parte, che poi si chiude.
  xTaskCreate([](void* h) { esp_mqtt_client_destroy((esp_mqtt_client_handle_t)h); vTaskDelete(nullptr); },
              "mqttStop", 4096, old, 1, nullptr);
}

static String willTopic;
static String clientId;

static void startClient() {
  willTopic = cfg.prefix + "/status";
  esp_mqtt_client_config_t c = {};
  c.broker.address.hostname = cfg.host.c_str();
  c.broker.address.port = cfg.port;
  c.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
  c.credentials.client_id = clientId.c_str();
  if (cfg.user.length()) c.credentials.username = cfg.user.c_str();
  if (cfg.pass.length()) c.credentials.authentication.password = cfg.pass.c_str();
  c.session.last_will.topic = willTopic.c_str();
  c.session.last_will.msg = "offline";
  c.session.last_will.qos = 1;
  c.session.last_will.retain = 1;
  c.session.keepalive = 30;
  c.network.reconnect_timeout_ms = 10000;
  c.network.timeout_ms = 3000;
  c.buffer.size = 2048;
  c.outbox.limit = 48 * 1024;
  client = esp_mqtt_client_init(&c);
  if (!client) { lastErr = 1; return; }
  esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, onEvent, nullptr);
  esp_mqtt_client_start(client);
  Serial.printf("[mqtt] collegamento a %s:%u (prefisso \"%s\")\n", cfg.host.c_str(), cfg.port, cfg.prefix.c_str());
}

void mqttBegin() {
  rxQueue = xQueueCreate(MQ_QUEUE_LEN, sizeof(MqMsg));
  txQueue = xQueueCreate(MQ_TX_LEN, sizeof(TxMsg));
  txMutex = xSemaphoreCreateMutex();
  xTaskCreate(txTask, "mqttTx", 4096, nullptr, 2, nullptr);
  mprefs.begin("mqtt", false);
  cfg.on = mprefs.getBool("on", false);
  cfg.host = mprefs.getString("host", "");
  cfg.port = mprefs.getUShort("port", 1883);
  cfg.user = mprefs.getString("user", "");
  cfg.pass = mprefs.getString("pass", "");
  cfg.prefix = mprefs.getString("prefix", "enh");
  cfg.disc = mprefs.getBool("disc", true);
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char m[13];
  macHex(mac, m);
  snprintf(bridgeId, sizeof(bridgeId), "enh_%s", m);
  clientId = String("esp-now-home-") + (m + 6);
}

// Dal loop: avvia il client quando c'è il WiFi, esegue i comandi arrivati, al collegamento si iscrive e segna tutto
// da ripubblicare; poi pubblica un solo dispositivo per giro (o lo stato del bridge), senza riempire la coda d'uscita.
void mqttPoll() {
  static bool lastShown = false;
  static int lastErrShown = 0;
  if (connected != lastShown || lastErr != lastErrShown) {
    lastShown = connected;
    lastErrShown = lastErr;
    Serial.printf("[mqtt] %s\n", connected ? "collegato" : "scollegato");
    uiMqtt();
  }
  if (!cfg.on || !cfg.host.length()) return;
  if (!client) {
    if (WiFi.status() == WL_CONNECTED) startClient();
    return;
  }
  MqMsg m;
  while (xQueueReceive(rxQueue, &m, 0) == pdTRUE) handleRx(m);
  if (!connected) return;

  if (justConnected) {
    justConnected = false;
    pub(willTopic.c_str(), "online", true, 1);
    String s = cfg.prefix + "/+/set/+";
    esp_mqtt_client_subscribe(client, s.c_str(), 0);
    esp_mqtt_client_subscribe(client, DISC_PREFIX "/status", 0);
    markAll(true);
  }
  // un dispositivo per giro, senza riempire la coda d'uscita
  if (uxQueueMessagesWaiting(txQueue) > MQ_TX_BUDGET) return;
  if (bridgeDirty) {
    bridgeDirty = false;
    publishBridgeConfig();
    publishBridgeState();
    bridgeAt = millis();
    return;
  }
  if (millis() - bridgeAt >= MQ_BRIDGE_MS) {
    bridgeAt = millis();
    publishBridgeState();
  }
  for (int k = 0; k < MAX_PEERS; k++) {
    int i = nextSlot;
    nextSlot = (nextSlot + 1) % MAX_PEERS;
    Pub& p = pubs[i];
    bool dirty = nodes[i].id && !hidden(i) ? (p.id != nodes[i].id || p.check || !p.discSig || !p.stateHash || p.avail < 0 ||
                                p.avail != (rt[i].online ? 1 : 0) || (cfg.disc && p.discSig != discSigOf(i)))
                             : p.id != 0;
    if (dirty) { serviceSlot(i); return; }
  }
}

void mqttNodeChanged(int i) {
  if (i < 0 || i >= MAX_PEERS) return;
  pubs[i].check = true;   // serviceSlot ripubblica solo se il JSON è diverso dall'ultimo
}

void mqttNodeRemoved(uint16_t id) {
  for (auto& p : pubs) {
    if (p.id != id) continue;
    if (connected) {
      clearConfigs(p.mac, p.objs);
      pub((base(id) + "/state").c_str(), "", true);   // toglie i messaggi conservati
      pub((base(id) + "/avail").c_str(), "", true);
    }
    memset(&p, 0, sizeof(p));
  }
}

static bool validPrefix(const char* s) {
  size_t n = strlen(s);
  if (!n || n > 23 || s[0] == '/' || s[n - 1] == '/') return false;
  for (const char* c = s; *c; c++)
    if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-' && *c != '/') return false;
  return true;
}

bool mqttSet(bool on, const char* host, int port, const char* user, const char* pass, const char* prefix, bool disc,
             const char** err) {
  if (!prefix || !*prefix) prefix = "enh";
  if (on && (!host || !*host)) { *err = "MQTT: manca l'indirizzo del broker"; return false; }
  if (port < 1 || port > 65535) { *err = "MQTT: porta non valida"; return false; }
  if (!validPrefix(prefix)) { *err = "MQTT: prefisso non valido (lettere, numeri, _ - /)"; return false; }
  if (host && strlen(host) > 63) { *err = "MQTT: indirizzo del broker troppo lungo"; return false; }
  bool discOff = cfg.disc && !disc && connected;
  if (discOff) {   // discovery spenta: i dispositivi spariscono da Home Assistant
    for (auto& p : pubs) if (p.id && p.objs) { clearConfigs(p.mac, p.objs); p.objs = 0; }
    cfg.disc = false;
    publishBridgeConfig();
    delay(200);
  }
  stopClient();
  cfg.on = on;
  cfg.host = host ? host : "";
  cfg.port = port;
  cfg.user = user ? user : "";
  if (pass) cfg.pass = pass;
  cfg.prefix = prefix;
  cfg.disc = disc;
  mprefs.putBool("on", cfg.on);
  mprefs.putString("host", cfg.host);
  mprefs.putUShort("port", cfg.port);
  mprefs.putString("user", cfg.user);
  mprefs.putString("pass", cfg.pass);
  mprefs.putString("prefix", cfg.prefix);
  mprefs.putBool("disc", cfg.disc);
  for (auto& p : pubs) memset(&p, 0, sizeof(p));
  lastErr = 0;
  uiMqtt();
  return true;
}

void mqttJson(JsonObject o) {
  o["on"] = cfg.on;
  o["host"] = cfg.host;
  o["port"] = cfg.port;
  o["user"] = cfg.user;
  o["hasPass"] = cfg.pass.length() > 0;
  o["prefix"] = cfg.prefix;
  o["disc"] = cfg.disc;
  o["connected"] = (bool)connected;
  static const char* errs[] = {"", "broker non raggiungibile", "utente o password errati", "collegamento rifiutato dal broker",
                               "collegamento perso"};
  if (cfg.on && !connected && lastErr > 0 && lastErr <= 4) o["error"] = errs[lastErr];
  o["sent"] = sentMsgs;
  o["cmds"] = recvCmds;
  if (txDropped) o["dropped"] = txDropped;
}

void mqttPrintStatus() {
  if (!cfg.on) { Serial.println("MQTT: spento"); return; }
  Serial.printf("MQTT: %s:%u, prefisso \"%s\", discovery %s, %s; pubblicati %u, comandi ricevuti %u\n",
                cfg.host.c_str(), cfg.port, cfg.prefix.c_str(), cfg.disc ? "sì" : "no",
                connected ? "collegato" : "NON collegato", sentMsgs, recvCmds);
}
