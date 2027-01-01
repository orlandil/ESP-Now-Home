// ESP rete — nucleo: registro dei nodi, collegamento con la radio, abbinamento, comandi.
// Lo usano allo stesso modo la console seriale (console.cpp) e la pagina web / HMI (web.cpp).
// Tutto gira nel task di loop(): web.cpp passa qui i messaggi WebSocket tramite una coda.
#pragma once
#include <Arduino.h>
#include "protocol.h"
#include "uart_msgs.h"

#define NAME_LEN   24
#define ROOM_LEN   16
#define OFFLINE_MS ((uint32_t)OFFLINE_AFTER_MISSED * HEARTBEAT_MS + 5000)
#define MAX_CANDS  8

// ---------------- Registro (salvato in NVS) ----------------
// misura arrotondata come si mostra (JSON di pagina, pannelli e MQTT)
inline float measRound(uint8_t k, float v) {
  float m = k == M_CO2 ? 1 : k == M_TEMP || k == M_TEMP2 || k == M_ENERGY || k == M_CURRENT ? 100 : 10;
  return roundf(v * m) / m;
}

struct Node {
  uint16_t id;           // 0 = posto libero
  uint8_t  mac[6];
  uint8_t  key[KEY_LEN];
  uint8_t  type;         // NodeType
  uint8_t  channels;
  uint8_t  confirmed;    // 1 = il nodo ha risposto dopo il PAIR_OK
  char     name[NAME_LEN];
  char     room[ROOM_LEN];
  uint8_t  caps;         // Caps dall'HELLO (CAP_BATTERY = dorme, comandi in coda)
  uint8_t  opts;         // NodeOpts (scelte dell'utente)
  uint16_t measKinds;    // nodo "sensori": bit k = misura MeasKind k vista (per HMI e pagina prima del primo STATE)
  uint16_t thermoSrc;    // termostato: id del nodo con il sensore di temperatura (0 = nessuno)
  uint8_t  thermoKind;   // termostato: M_TEMP o M_TEMP2 (sonda)
  uint8_t  route;        // rete a maglia, strada scelta dall'utente: 0 = automatica, ROUTE_DIRECT = diretta,
                         // altrimenti posto del ripetitore nel registro + 1 (era spare[0]: 0 = automatica)
};
#define ROUTE_DIRECT 0xFF

enum NodeOpts : uint8_t {
  OPT_NO_ALEXA = 0x01,   // relè nascosto ad Alexa
  OPT_NO_MQTT  = 0x02,   // dispositivo non pubblicato su MQTT (sparisce anche dalla discovery di Home Assistant)
  OPT_CONFERMA = 0x08,   // relè: pagina e pannelli chiedono conferma (secondo tocco); automazioni, Alexa... no
  OPT_NO_REPEAT = 0x04,  // nodo che non fa da ripetitore della rete a maglia (CMD_REPEATER 0)
};

// ---------------- Stampante 3D (NODE_PRINTER, progetto stampante/) ----------------
enum PrinterFase : uint8_t { PF_NIENTE, PF_STAMPA, PF_VA_IN_PAUSA, PF_PAUSA, PF_FERMA, PF_FINITA, PF_FERMATA, PF_ERRORE };
#define PR_NONE INT16_MIN   // temperatura non nota
struct PrinterRt {
  uint8_t  fase;           // PrinterFase
  uint16_t pct;            // decimi di %
  int32_t  manca;          // secondi che mancano, -1 = non si sa
  uint32_t sec;            // secondi di stampa (senza le pause); a stampa finita = durata
  int16_t  u, uo, p, po;   // ugello e piatto, attuale e obiettivo, decimi di °C (PR_NONE = non nota)
  int16_t  vel, flu;       // % (-1 = non letta)
  bool     ok, usb;        // la stampante risponde; il cavo USB è collegato
  char     file[64];
  char     attesa[8];      // comando lungo in corso ("M109", "G29"...)
  char     errore[80];     // perché si è fermata (PF_ERRORE)
  char     prossimo[64];   // primo file della coda di stampa ("" = coda vuota): parte con "Piatto libero"
  uint8_t  inCoda;         // file in coda
};
const char* printerFaseNome(uint8_t f);   // "stampa", "pausa"... come la pagina della stampante
uint8_t printerFaseDa(const char* nome);
inline bool printerInCorso(uint8_t f) { return f >= PF_STAMPA && f <= PF_FERMA; }

// ---------------- Stato in RAM ----------------
struct NodeRt {
  uint32_t   lastSeen;   // millis dell'ultimo contatto (0 = mai dall'avvio)
  int8_t     rssi;
  bool       online;
  bool       hasRelay;
  RelayState relay;
  bool       hasTH;      // temperatura/umidità
  int16_t    temp_c100;
  uint16_t   hum_c100;
  bool       hasMotor;   // nodo motore
  MotorState motor;
  bool       hasThermo;  // termostato
  ThermoState thermo;
  int16_t    thermoSent; // ultima temperatura mandata al termostato (decimi di °C)
  uint32_t   thermoSentAt; // millis dell'invio (0 = da mandare subito)
  uint16_t   measMask;   // nodo "sensori": bit k = misura k presente in meas[k]
  int32_t    meas[M_COUNT];
  uint8_t    measChip[M_COUNT];
  uint16_t   measManca;
  uint32_t   riavvioAt;  // millis dell'annuncio di un riavvio voluto (0 = nessuno): non è un "offline" qualsiasi
  char       riavvioPerche[24];
  bool       riavvioNonTornato;   // già scritto nello storico che dopo il riavvio annunciato non è tornato  // misure già viste (nodes[].measKinds) che mancano dall'ultimo STATE: avvisato nello storico
  bool       hasBin;     // PIR (1 = movimento) / contatto (1 = aperto)
  bool       active;
  uint32_t   changedAt;  // millis dell'ultimo cambio di active
  uint16_t   batt_mV;    // 0 = da rete / sconosciuta
  bool       lowBattWarned;
  uint16_t   removeTag;  // UNPAIR in corso
  uint32_t   ip;         // dispositivi WiFi: indirizzo (ordine di rete, 0 = non noto)
  bool       wentOffline; // è andato offline da questo avvio (per l'evento "online" nello storico)
  uint16_t   via;        // rete a maglia: id del ripetitore da cui passa adesso (0 = diretto; dalla radio, U_LINK)
  uint16_t   fw;         // FW_VERSION dall'heartbeat o dall'HELLO (0 = non ancora visto da questo avvio)
  uint16_t   linkOk, linkTot;   // messaggi arrivati / da arrivare nei due versi (gli ultimi ~64)
  // telecamere: microSD dal dev_hb (sdStato 0 = non nota, 1 = pronta, 2 = non pronta con sdErr)
  uint8_t    sdStato;
  uint32_t   sdMb, sdUsataMb, sdDal, sdLogKb;   // sdDal = primo giorno dell'archivio AAAAMMGG (0 = vuoto)
  uint16_t   sdGiorni;
  char       sdTipo[12], sdErr[40];
  bool       hasPrinter; // stampante 3D: stato dal dev_state "stampa"
  PrinterRt  printer;
};

struct Candidate { uint8_t mac[6]; HelloPayload hello; int8_t rssi; int known; /* indice nel registro o -1 */
                   uint16_t via; /* sentito tramite il ripetitore con questo id (0 = diretto) */ };

extern Node nodes[MAX_PEERS];
extern NodeRt* rt;   // MAX_PEERS elementi, in PSRAM (coreMemoria(), prima di tutto il resto in setup())
void coreMemoria();
extern Candidate cands[MAX_CANDS];
extern int nCands;
extern bool coreVerbose;

void coreBegin();
void corePoll();
// Riavvio voluto dell'ESP rete: prima lo annuncia alla radio (U_RETE_RIAVVIO), che la riavvia dal pin EN se non
// torna entro 3 minuti. Dal loop lo fa subito; da un altro task lo chiede al loop (e dopo 3 s riavvia comunque).
[[noreturn]] void reteRiavvia();

int findById(uint16_t id);
const char* nodeStatus(int i);          // "online", "offline", "attesa", "mai"
// Misura di un sensore (MeasKind) nell'unità mostrata, NAN se non c'è (anche per i vecchi nodi T/U, tipo 2)
float nodeMeasure(int i, uint8_t kind);
inline bool nodeOnBattery(int i) { return nodes[i].caps & CAP_BATTERY; }
inline bool nodeOnWifi(int i) { return nodes[i].caps & CAP_WIFI; }
inline bool nodeFromHa(int i) { return nodes[i].caps & CAP_HA; }   // entità di Home Assistant (ha.h)
inline bool nodeFromTuya(int i) { return nodes[i].caps & CAP_TUYA; }   // dispositivo Tuya in locale (tuya.h)
inline bool nodeFromShelly(int i) { return nodes[i].caps & CAP_SHELLY; }   // dispositivo Shelly in locale (shelly.h)
// di un altro sistema, letto e comandato dall'ESP rete (niente firmware nostro: niente OTA né diagnosi)
inline bool nodeEsterno(int i) { return nodes[i].caps & (CAP_HA | CAP_TUYA | CAP_SHELLY); }

// Comandi (false + messaggio sulla seriale/interfaccia se non partono)
bool nodeSet(int i, uint8_t ch, bool on);
bool nodeToggle(int i, uint8_t ch);
bool nodeGet(int i);
bool nodeSendCmd(int i, uint8_t code, uint8_t ch, uint8_t val, uint16_t tag);   // comando qualsiasi (diagnosi.cpp)
uint32_t offlineDopoMs(int i);
void nodeRiavvio(int i, const char* perche);   // il dispositivo sta per riavviarsi (aggiornamento...): annunciato
const char* nodeRiavvioPerche(int i);          // motivo, se il riavvio annunciato è recente (3 min); altrimenti nullptr   // dopo quanto senza messaggi è offline
bool nodePowerOn(int i, uint8_t mode);  // PowerOn
// motore (NODE_MOTOR)
bool nodeMove(int i, uint8_t pct);      // 0-100 %
bool nodeStop(int i);
bool nodeJog(int i, int steps);         // passi (anche negativi), senza limiti: per la taratura
bool nodeCalib(int i, uint8_t what, uint8_t value = 0);  // MotorCalib
// termostato (NODE_THERMO)
bool nodeThermoMode(int i, uint8_t mode);      // ThermoMode
bool nodeSetpoint(int i, float c);             // soglia in °C
bool nodeHyst(int i, float c);                 // isteresi in °C (0,1-5)
bool nodeThermoCool(int i, bool cool);         // false = riscalda, true = raffresca
bool nodeThermoSource(int i, uint16_t srcId, uint8_t kind);  // sensore di riferimento (0 = nessuno)
float thermoSourceTemp(int i);                 // temperatura del sensore scelto, NAN se non disponibile
// stampante 3D (NODE_PRINTER)
bool nodePrinterSpeed(int i, int pct);         // velocità di stampa 10-300 %
bool nodePrinterPause(int i, bool pausa);      // true = pausa, false = riprendi
bool nodePrinterAvanti(int i);                 // piatto libero: parte il primo file della coda (CMD_PAUSE 2)
bool nodeRemove(int i);
void nodeEdit(int i, const char* name, const char* room);
void nodeSetAlexa(int i, bool visible);
void nodeSetMqtt(int i, bool visible);
void nodeSetConferma(int i, bool on);   // relè: pagina e pannelli chiedono conferma prima di comandarlo
// Rete a maglia
bool nodeCanRepeat(int i);               // nodo radio a corrente con il firmware che ripete (FW_VERSION >= 3)
bool nodeRepeats(int i);                 // fa da ripetitore (scelta dell'utente)
bool nodeSetRepeater(int i, bool on);
uint16_t nodeRoute(int i);               // strada scelta: 0 = automatica, VIA_DIRECT = diretta, altrimenti id del ripetitore
bool nodeSetRoute(int i, uint16_t via);
int nodeLinkPct(int i);                  // % dei messaggi arrivati, -1 = ancora troppo pochi

// Abbinamento
void pairOpen();
void pairClose();
uint32_t pairSecondsLeft();             // 0 = finestra chiusa
bool pairAccept(int k, const char* name, const char* room);
// MAC a cui sono legati i nodi (quello della prima radio) e fin dove sono arrivati i numeri di sequenza della radio;
// la copia del registro sulla microSD li conserva
bool radioMacGet(uint8_t mac[6], uint32_t* seq = nullptr);
void radioMacRemember(const uint8_t mac[6]);
void radioSeqRemember(uint32_t seq);
// Sostituisce tutto il registro (ripristino dalla microSD, storico.h); poi va riavviato l'ESP rete
void registroSostituisci(const Node* src, const uint8_t* radioMacPrec, uint32_t radioSeq);
bool registroSalvato();                 // false = ESP rete nuovo: la copia sulla microSD non si tocca

// MAC della radio ("" finché non si è presentata con U_READY)
const char* radioMac();
// La radio ha confermato un pacchetto UART negli ultimi 45 s (corePoll la interroga con U_PING se tace)
bool radioAlive();

// Messaggio verso la radio (usato da ota.cpp). false = coda UART piena
bool radioSend(uint8_t type, const void* data, uint8_t len);

// Diagnostica
void radioSync();
void radioPrintStats();                 // stampa i contatori e chiede quelli della radio
bool stressStart(int i, uint32_t n);
void stressStop();

// ---------------- Dispositivi WiFi (CAP_WIFI) ----------------
// Collegati al WebSocket come la pagina (es. il relè interno dell'HMI): si abbinano e si comandano
// come i nodi, ma i comandi passano dal WebSocket invece che dalla radio. Chiamate da web.cpp:
int  wifiDevHello(const uint8_t mac[6], uint8_t type, uint8_t channels);  // indice nel registro, -1 = non abbinato
void wifiDevCandidate(const uint8_t mac[6], uint8_t type, uint8_t channels);  // solo candidato all'abbinamento
int  nodeByMac(const uint8_t mac[6]);
void wifiDevSetIp(int i, uint32_t ip);
void wifiDevState(int i, const RelayState& s);
void wifiDevSensors(int i, const SensorsState& s);   // NODE_SENSORS via WiFi
void wifiDevPrinter(int i, const PrinterRt& p);   // stampante 3D: stato nuovo (eventi nello storico ai cambi di fase)
void wifiDevMotion(int i, int motion);  // telecamera: 1 movimento, 0 fermo, -1 rilevamento spento
bool wifiDevRing(int i);                // citofono (telecamera con pulsante): false se ignorato (troppo vicino al precedente)
void wifiDevAlive(int i, int8_t rssi);
void wifiDevTouch(int i);               // segno di vita, senza mandare il dispositivo all'interfaccia
void wifiDevBinary(int i, bool active); // PIR (movimento) / contatto (aperto) via WiFi
void wifiDevResult(int i, uint16_t tag, uint8_t ackResult);
void wifiDevNoAck(int i, uint16_t tag); // comando senza risposta (come un nodo radio che non risponde)
void wifiDevGone(int i, bool evento = true);   // offline; evento = false: niente evento nello storico
// Dispositivo senza abbinamento (entità di Home Assistant): posto nel registro, id, MAC locale casuale.
// Indice nel registro, -1 = registro pieno
int  nodeAddVirtual(uint8_t type, uint8_t channels, uint8_t caps, uint8_t opts, const char* name, const char* room);
// Implementate in web.cpp:
bool wifiDevSendCmd(uint16_t id, uint16_t tag, const CmdPayload& c);  // false = dispositivo non collegato
void wifiDevPaired(const uint8_t mac[6], uint16_t id);

// ---------------- Notifiche verso l'interfaccia (implementate in web.cpp) ----------------
void uiNodeChanged(int i);
void uiRing(int i);                      // hanno suonato al citofono i: {"evt":"ring"} a pagina e HMI
void uiNodeRemoved(uint16_t id);
void uiPairChanged();
void uiMessage(bool error, const char* text);
void uiWifiChanged();                    // stato del WiFi / MAC della radio cambiati
void uiAutoChanged();                    // stato delle automazioni della pagina cambiato
void uiSd();                             // microSD montata / tolta (storico.h)
void uiEvento(const char* data, const char* tipo, uint16_t id, const char* nome, const char* testo);  // nuovo evento dello storico

// Automazioni (auto_engine.cpp)
void autoBegin();
void autoPoll();
bool autoEnabled();
bool autoInPausa();                      // messe in pausa dall'utente (tutte: C++ e pagina)
void autoPausa(bool on);                 // salvata in NVS "auto"/"pausa"

// Messaggio per l'utente: va sulla seriale e sulla pagina web
void notify(bool error, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
