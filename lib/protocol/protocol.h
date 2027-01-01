// Protocollo comune ESP-NOW Home (fase 1).
// Formato di ogni messaggio ESP-NOW:
//   MsgHeader (9 byte, in chiaro, autenticato) | payload | tag GCM (8 byte, solo messaggi cifrati)
// HELLO e PAIR_OK viaggiano in chiaro; tutti gli altri sono cifrati AES-128-GCM con la chiave del nodo.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define PROTO_VERSION        1
#define FW_VERSION           3      // 2 = aggiornabile via OTA, 3 = rete a maglia (ripetitore, percorso via un altro nodo)
#define ESPNOW_CHANNEL       1      // canale fisso, lontano da quello del WiFi di casa
#define ESPNOW_MAX_LEN       250
#define PAIR_WINDOW_MS       60000
#define ACK_TIMEOUT_MS       50
#define MAX_RETRIES          3      // ritrasmissioni dopo il primo invio (4 tentativi in tutto)
#define HEARTBEAT_MS         60000
#define OFFLINE_AFTER_MISSED 3
#define MAX_PEERS            60     // dispositivi nel registro (ESP rete e radio); multiplo di 20: vedi saveNodes() in core.cpp
#define ESPNOW_PEERS         20     // limite di ESP-NOW: schede registrate insieme, la radio le scambia al volo
#define KEY_LEN              16
#define TAG_LEN              8
#define SEQ_BLOCK            1000   // il contatore si salva in NVS ogni SEQ_BLOCK messaggi
#define SENSOR_REPORT_MS     300000 // i sensori inviano comunque ogni 5 min (a batteria fa da heartbeat)
#define SENSOR_LISTEN_MS     100    // a batteria: ascolto dopo l'ACK dello STATE, per i comandi in coda
#define LOW_BATT_MV          3400   // sotto questa tensione: avviso batteria scarica

// Tipi di messaggio ESP-NOW
enum MsgType : uint8_t {
  MSG_HELLO     = 1,  // nodo -> radio, broadcast, in chiaro: tipo, canali, capacità, fw
  MSG_PAIR_OK   = 2,  // radio -> nodo, in chiaro: ID assegnato, chiave
  MSG_CMD       = 3,  // radio -> nodo: comando (richiede ACK)
  MSG_STATE     = 4,  // nodo -> radio: stato o lettura sensore (richiede ACK)
  MSG_ACK       = 5,  // entrambe: seq = numero di sequenza confermato
  MSG_HEARTBEAT = 6,  // nodo -> radio: presenza (senza ACK)
  MSG_OTA       = 7,  // radio -> nodo: un pezzo di aggiornamento del firmware (richiede ACK), vedi OtaOp
  MSG_RELAY     = 8,  // involucro della rete a maglia: RelayHeader + un messaggio intero, inoltrato così com'è
};

// ---------------- Rete a maglia (un salto al massimo) ----------------
// I nodi a corrente fanno da ripetitori (si può spegnere nodo per nodo con CMD_REPEATER). Il ripetitore non apre
// il messaggio che porta: cifratura e anti-replay restano tra radio e nodo, come senza ripetitore.
//   radio -> ripetitore R (o broadcast): mac = nodo di destinazione. R lo manda al nodo così com'è, senza involucro
//                                        (solo se arriva dalla radio a cui R è abbinato: niente catene di ripetitori).
//                                        Il nodo di destinazione che sente il broadcast lo apre da sé.
//   nodo -> ripetitore R (o broadcast):  mac = radio (FF:FF:FF:FF:FF:FF = una radio qualsiasi, per gli HELLO di chi
//                                        non è abbinato). R lo inoltra alla sua radio con mac = nodo di partenza.
// Il percorso lo imparano tutti e due dai messaggi validi: la radio risponde per la strada da cui il nodo le ha
// parlato, il nodo per quella da cui gli ha parlato la radio. Se la strada solita non risponde (tutti i tentativi),
// si riprova in broadcast: arriva per qualunque ripetitore (e direttamente, se la radio è a portata).
struct __attribute__((packed)) RelayHeader {
  uint8_t version;    // PROTO_VERSION
  uint8_t type;       // MSG_RELAY
  uint8_t mac[6];
};
#define RELAY_MAX_INNER (ESPNOW_MAX_LEN - sizeof(RelayHeader))   // 242 byte

// Tipi di dispositivo (stessi valori di NODE_TYPE in platformio.ini)
enum NodeType : uint8_t {
  NODE_RELAY     = 1,
  NODE_TEMP_HUM  = 2,
  NODE_PIR       = 3,
  NODE_CONTACT   = 4,
  NODE_CAMERA    = 5,  // telecamera (dispositivo WiFi, non ESP-NOW)
  NODE_SENSORS   = 6,  // sensori riconosciuti da soli (SensorsState: elenco di misure)
  NODE_MOTOR     = 7,  // motore passo-passo (28BYJ-48 + ULN2003): tende, valvole... (MotorState)
  NODE_THERMO    = 8,  // termostato: relè con soglia e isteresi; la temperatura gliela manda l'ESP rete (ThermoState)
  NODE_PRINTER   = 9,  // stampante 3D via USB (dispositivo WiFi, progetto stampante/): stato in dev_state "stampa"
};

// Direzione del messaggio: entra nel nonce, così radio e nodo non riusano mai lo stesso nonce
enum Direction : uint8_t { DIR_TO_NODE = 0, DIR_FROM_NODE = 1 };

struct __attribute__((packed)) MsgHeader {
  uint8_t  version;   // PROTO_VERSION
  uint8_t  type;      // MsgType
  uint16_t nodeId;    // 0 = non ancora abbinato
  uint32_t seq;       // numero di sequenza / contatore anti-replay (per ACK: seq confermato)
  uint8_t  len;       // lunghezza del payload in chiaro
};
static_assert(sizeof(MsgHeader) == 9, "MsgHeader deve essere di 9 byte");

#define MAX_PAYLOAD (ESPNOW_MAX_LEN - sizeof(MsgHeader) - TAG_LEN)

// ---------------- Payload ----------------
// CAP_WIFI: dispositivo collegato al WebSocket dell'ESP rete invece che alla radio (es. il relè dell'HMI)
// CAP_ESP8266: nodo ESP8266 (modulo relè ESP-01S, src/esp01s): l'OTA accetta solo firmware "nodo8266"
// CAP_HA: entità di Home Assistant (insieme a CAP_WIFI) letta e comandata dall'ESP rete (src/rete/ha.*)
// CAP_TUYA: dispositivo Tuya (insieme a CAP_WIFI) comandato in locale dall'ESP rete (src/rete/tuya.*)
// CAP_SHELLY: dispositivo Shelly (insieme a CAP_WIFI) letto e comandato in HTTP dall'ESP rete (src/rete/shelly.*)
enum Caps : uint8_t { CAP_BATTERY = 0x01, CAP_BUTTON = 0x02, CAP_WIFI = 0x04, CAP_ESP8266 = 0x08, CAP_HA = 0x10,
                      CAP_TUYA = 0x40, CAP_SHELLY = 0x80 };

struct __attribute__((packed)) HelloPayload {
  uint8_t  nodeType;  // NodeType
  uint8_t  channels;  // canali (relè multicanale), 1 per i sensori
  uint8_t  caps;      // Caps
  uint16_t fw;        // FW_VERSION
};

struct __attribute__((packed)) PairOkPayload {
  uint16_t nodeId;
  uint8_t  key[KEY_LEN];
};
// PAIR_OK arrivato tramite un ripetitore: il mittente non è la radio, che quindi mette il suo MAC in fondo
struct __attribute__((packed)) PairOkRelayed {
  PairOkPayload p;
  uint8_t radioMac[6];
};

enum CmdCode : uint8_t {
  CMD_SET      = 1,  // channel, value 0/1
  CMD_TOGGLE   = 2,  // channel
  CMD_GET      = 3,  // chiede uno STATE
  CMD_POWER_ON = 4,  // value = PowerOn
  CMD_UNPAIR   = 5,  // il nodo dimentica l'abbinamento
  // motore (NODE_MOTOR). Anche CMD_SET (1 = apri del tutto, 0 = chiudi) e CMD_TOGGLE (fermo: va all'altro capo;
  // in movimento: si ferma) funzionano, così tasto, HMI e Alexa lo trattano come un interruttore.
  CMD_MOVE     = 6,  // value = posizione 0-100 %
  CMD_STOP     = 7,
  CMD_JOG      = 8,  // channel bit 0: 1 = indietro; bit 1: value in quarti di giro (1024 passi) invece che passi / 16
                     // (fino a 64 giri per comando, senza limiti di corsa: per la taratura)
  CMD_CALIB    = 9,  // channel: MotorCalib; value = velocità per CAL_SPEED
  // termostato (NODE_THERMO). CMD_SET 1/0 = automatico / spento, CMD_TOGGLE = passa dall'uno all'altro
  // (tasto, HMI, Alexa). Valori a 16 bit: (channel << 8) | value, vedi cmdValue16()
  CMD_TEMP     = 10, // temperatura del sensore scelto in decimi di °C (TEMP_NONE = sensore non disponibile)
  CMD_SETPOINT = 11, // soglia in decimi di °C
  CMD_THERMO   = 12, // channel: ThermoCfg
  CMD_REPEATER = 13, // value 1/0: il nodo fa da ripetitore della rete a maglia (predefinito 1, salvato dal nodo)
  // stampante 3D (NODE_PRINTER)
  CMD_SPEED    = 14, // value = velocità di stampa in % (M220), 10-300
  CMD_PAUSE    = 15, // value 1 = pausa, 0 = riprendi, 2 = piatto libero (stampante: parte il primo file della coda)
  // tutti: diagnosi. Il nodo risponde con un ACK e poi uno STATE che comincia con DIAG_MAGIC seguito da un testo
  // (righe "nome: valore" separate da \n, al massimo DIAG_MAX_TEXT byte); i dispositivi WiFi con {"cmd":"dev_diag",
  // "testo":"..."}. Chi non lo conosce risponde ACK_ERR_CMD: l'ESP rete dice che va aggiornato.
  // value 1: prima del rapporto cerca di nuovo i sensori (pulsante "Cerca di nuovo i sensori" della diagnosi)
  CMD_DIAG     = 16,
};
#define DIAG_MAGIC "DIAG"
#define DIAG_MAX_TEXT 180   // ci sta anche l'involucro della rete a maglia
enum ThermoCfg : uint8_t {
  TC_MODE = 0,       // value = ThermoMode
  TC_HYST = 1,       // value = isteresi in decimi di °C (1-50)
  TC_COOL = 2,       // value 0 = riscalda (acceso sotto la soglia), 1 = raffresca (acceso sopra)
};
enum MotorCalib : uint8_t {
  CAL_ZERO  = 0,     // la posizione attuale è 0 % (chiuso)
  CAL_MAX   = 1,     // la posizione attuale è 100 % (aperto): fissa la corsa (se è dall'altra parte inverte il verso)
  CAL_SPEED = 2,     // value = velocità in passi/s / 10 (5-100)
  CAL_RESET = 3,     // taratura di fabbrica (corsa = 1 giro, niente finecorsa)
  CAL_ENDS  = 4,     // value = finecorsa fisici usati: bit 0 = sul chiuso (0 %), bit 1 = sull'aperto (100 %)
  CAL_AUTO  = 5,     // taratura automatica: con i due finecorsa chiuso -> aperto (zero e corsa); con il solo
                     // finecorsa del chiuso trova solo lo 0 %
  CAL_REVERSE = 6,   // inverte il verso di rotazione
};

struct __attribute__((packed)) CmdPayload {
  uint8_t code;     // CmdCode
  uint8_t channel;
  uint8_t value;
};
inline int16_t cmdValue16(const CmdPayload& c) { return (int16_t)((c.channel << 8) | c.value); }
#define TEMP_NONE INT16_MIN   // CMD_TEMP / ThermoState: nessuna temperatura

enum AckResult : uint8_t { ACK_OK = 0, ACK_ERR_CMD = 1, ACK_ERR_ARG = 2, ACK_ERR_OTA = 3 };

struct __attribute__((packed)) AckPayload {
  uint8_t result;   // AckResult
};

// Stato dei relè dopo un blackout
enum PowerOn : uint8_t { POWER_ON_OFF = 0, POWER_ON_ON = 1, POWER_ON_LAST = 2 };

struct __attribute__((packed)) RelayState {
  uint8_t channels;
  uint8_t mask;     // bit n = canale n acceso
  uint8_t powerOn;  // PowerOn
};

struct __attribute__((packed)) TempHumState {
  int16_t  temp_c100;  // °C × 100
  uint16_t hum_c100;   // %UR × 100
  uint16_t batt_mV;    // 0 = alimentato da rete
};

// ---------------- Nodo "sensori" (NODE_SENSORS): sensori riconosciuti all'avvio ----------------
// Lo STATE è un elenco di misure; ogni misura dice anche da quale chip viene. Una misura per tipo
// (il nodo sceglie il sensore migliore se due misurano la stessa cosa, es. AHT20 + BMP280).
enum MeasKind : uint8_t {
  M_TEMP = 1,       // °C × 100
  M_HUM,            // %UR × 100
  M_PRESS,          // Pa (hPa × 100)
  M_LUX,            // lux × 10
  M_CO2,            // ppm
  M_SOUND,          // rumore: livello medio, % del fondo scala × 10 (non calibrato in dB)
  M_SOUND_PEAK,     // rumore: picco nel periodo, % × 10
  M_GAS,            // BME680 o MiCS-5524: resistenza del sensore di gas in ohm (più alta = aria più pulita)
  M_TEMP2,          // seconda temperatura (sonda DS18B20 quando c'è già un altro sensore di temperatura)
  M_POWER,          // potenza, W × 10 (queste quattro solo da Home Assistant e Tuya, src/rete/ha.*, tuya.*)
  M_ENERGY,         // energia, Wh
  M_CURRENT,        // corrente, mA
  M_VOLTAGE,        // tensione, V × 10
  M_COUNT           // al massimo 16: le maschere delle misure sono uint16_t
};
enum SensorChip : uint8_t {
  CHIP_NONE = 0, CHIP_AHT10, CHIP_AHT20, CHIP_BMP280, CHIP_BME280, CHIP_BME680, CHIP_SHT3X, CHIP_SHT4X,
  CHIP_HTU21D, CHIP_BH1750, CHIP_SCD4X, CHIP_DS18B20, CHIP_DHT22, CHIP_DHT11, CHIP_MAX4466, CHIP_MICS5524,
  CHIP_HA,   // misura che viene da Home Assistant (src/rete/ha.*)
  CHIP_TUYA, // misura di un dispositivo Tuya (src/rete/tuya.*)
  CHIP_SHELLY, // misura di un dispositivo Shelly (src/rete/shelly.*)
  CHIP_COUNT
};
struct __attribute__((packed)) Measure {
  uint8_t kind;     // MeasKind
  uint8_t chip;     // SensorChip
  int32_t value;    // nell'unità di MeasKind
};
#define MAX_MEASURES (M_COUNT - 1)
struct __attribute__((packed)) SensorsState {
  uint16_t batt_mV;    // 0 = alimentato da rete
  uint8_t  count;
  Measure  m[MAX_MEASURES];  // se ne inviano solo `count`
};
#define SENSORS_STATE_LEN(n) (3 + (n) * sizeof(Measure))
const char* measKey(uint8_t kind);    // nome nel JSON: "temp", "hum", "press", ...
float measValue(uint8_t kind, int32_t v);   // nell'unità mostrata: °C, %, hPa, lux, ppm, %, %, kΩ, °C, W, kWh, A, V
const char* chipName(uint8_t chip);   // "AHT20", "BMP280", ...

// ---------------- Nodo motore (NODE_MOTOR) ----------------
enum MotorFlags : uint8_t {
  MF_CALIBRATED = 0x01,   // corsa tarata dall'utente
  MF_UNCERTAIN  = 0x02,   // spento durante un movimento: la posizione potrebbe essere sbagliata (ritaràre o finecorsa)
  MF_ENDSTOP    = 0x04,   // finecorsa sul chiuso (0 %) in uso
  MF_REVERSED   = 0x08,   // verso invertito
  MF_END_OPEN   = 0x10,   // finecorsa sull'aperto (100 %) in uso
  MF_AT_CLOSED  = 0x20,   // switch del chiuso premuto adesso (anche se non in uso: per provare i collegamenti)
  MF_AT_OPEN    = 0x40,   // switch dell'aperto premuto adesso
  MF_AUTOCAL    = 0x80,   // taratura automatica in corso
};
struct __attribute__((packed)) MotorState {
  uint8_t  pct;       // posizione attuale 0-100 %
  uint8_t  target;    // dove sta andando
  uint8_t  moving;    // 0 fermo, 1 verso il 100 %, 2 verso lo 0 %
  uint8_t  flags;     // MotorFlags
  int32_t  pos;       // passi (mezzo passo) dallo 0 %
  int32_t  travel;    // passi tra 0 % e 100 %
  uint16_t speed;     // passi al secondo
};

// ---------------- Termostato (NODE_THERMO) ----------------
// Riscalda: il relè si accende a soglia − isteresi e si spegne quando arriva alla soglia (raffresca: al contrario).
// Senza temperatura per 5 minuti (ESP rete o sensore spenti) il relè si spegne.
enum ThermoMode : uint8_t { TM_OFF = 0, TM_AUTO = 1, TM_ON = 2 };   // spento, automatico, sempre acceso
enum ThermoFlags : uint8_t {
  TF_COOL    = 0x01,   // raffresca
  TF_TEMP_OK = 0x02,   // temperatura ricevuta da poco
};
struct __attribute__((packed)) ThermoState {
  uint8_t on;          // relè acceso adesso
  uint8_t mode;        // ThermoMode
  uint8_t flags;       // ThermoFlags
  int16_t temp_c10;    // ultima temperatura ricevuta (TEMP_NONE = nessuna)
  int16_t set_c10;     // soglia
  uint8_t hyst_c10;    // isteresi
};

// PIR (1 = movimento) e contatto (1 = aperto)
struct __attribute__((packed)) BinaryState {
  uint8_t  active;
  uint16_t batt_mV;    // 0 = alimentato da rete
};

struct __attribute__((packed)) HeartbeatPayload {
  uint32_t uptime_s;
  uint16_t batt_mV;
  uint16_t fw;
};

// ---------------- Aggiornamento del firmware (OTA) ----------------
// Pacchetto OTA (payload di MSG_OTA verso i nodi, e di U_RADIO_OTA verso la radio):
//   op (OtaOp) | per OTA_BEGIN: OtaBegin | per OTA_DATA: offset (uint32) + dati
// L'ESP rete manda un pezzo alla volta e aspetta la conferma: l'ordine è garantito.
enum OtaOp : uint8_t { OTA_BEGIN = 1, OTA_DATA = 2, OTA_END = 3, OTA_ABORT = 4 };

struct __attribute__((packed)) OtaBegin {
  uint32_t size;      // byte del file .bin
  uint8_t  md5[16];   // controllato alla fine, prima di attivare il nuovo firmware
};

#define OTA_DATA_HDR   5                              // op + offset
#define OTA_NODE_CHUNK (MAX_PAYLOAD - OTA_DATA_HDR - sizeof(RelayHeader))   // 220 byte: c'è posto per l'involucro
#define OTA_IDLE_MS    30000                          // senza pezzi nuovi per 30 s l'aggiornamento si annulla

// Carta d'identità del firmware: l'ESP rete la cerca nel file .bin prima di un aggiornamento,
// così non si può mandare il firmware sbagliato (radio su un nodo, contatto su un relè, ...).
// Formato: "ENHFW1|ruolo|tipo|batteria|data di compilazione|"
#define ENH_STR2(x) #x
#define ENH_STR(x)  ENH_STR2(x)
#define ENH_FW_ID(role, type, batt) "ENHFW1|" role "|" ENH_STR(type) "|" ENH_STR(batt) "|" __DATE__ " " __TIME__ "|"

// ---------------- Funzioni ----------------
inline bool protoIsEncrypted(uint8_t type) { return type != MSG_HELLO && type != MSG_PAIR_OK; }

// Costruisce un messaggio in `out` (almeno ESPNOW_MAX_LEN byte). Per i tipi cifrati serve `key`.
// Restituisce la lunghezza totale, 0 se il payload è troppo lungo o manca la chiave.
size_t protoBuild(uint8_t* out, uint8_t type, uint16_t nodeId, uint32_t seq,
                  const void* payload, uint8_t len, const uint8_t* key, uint8_t dir);

// Controlla versione e lunghezza. Restituisce l'intestazione o nullptr se il pacchetto non è valido.
const MsgHeader* protoCheck(const uint8_t* buf, size_t len);

// Verifica il tag e decifra il payload sul posto. false = chiave sbagliata o messaggio alterato.
bool protoDecrypt(uint8_t* buf, size_t len, const uint8_t* key, uint8_t dir);

inline uint8_t* protoPayload(uint8_t* buf) { return buf + sizeof(MsgHeader); }

const char* msgTypeName(uint8_t type);
const char* nodeTypeName(uint8_t type);
