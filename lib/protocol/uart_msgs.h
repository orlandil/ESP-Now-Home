// Messaggi UART tra radio e ESP rete, trasportati da UartLink.
// La radio è "stupida": inoltra all'ESP rete quello che riceve dai nodi ed esegue i comandi
// che l'ESP rete le manda. Registro, chiavi, abbinamento e decisioni stanno nell'ESP rete.
#pragma once
#include <stdint.h>
#include "protocol.h"

// Collegamenti: radio TX -> rete RX, radio RX <- rete TX, GND in comune.
#define RADIO_UART_RX_PIN 16   // ESP32: RX2
#define RADIO_UART_TX_PIN 17   // ESP32: TX2
#define RETE_UART_RX_PIN  18   // ESP32-S3
#define RETE_UART_TX_PIN  17   // ESP32-S3

// Riavvio reciproco (reset_altra.h): se una delle due tace per 10 minuti l'altra le dà un impulso sul pin EN/RST.
//   radio GPIO33 --[1 kΩ]-- RST (EN) dell'ESP rete
//   ESP rete GPIO14 --[1 kΩ]-- EN della radio
// GPIO33 (ESP32) e GPIO14 (S3) restano fermi all'accensione (niente impulsi, non sono pin di avvio). -1 = non usato.
#define RADIO_RESET_RETE_PIN 33
#define RETE_RESET_RADIO_PIN 14

enum UartMsg : uint8_t {
  // 0x00 = ACK del collegamento (uart_link.h)
  // ---- radio -> rete ----
  U_READY     = 0x01,  // URadioReady: radio avviata, l'ESP rete risponde con il registro
  U_HELLO     = 0x02,  // UHello: HELLO di un nodo (sempre inoltrato, la finestra la decide l'ESP rete)
  U_STATE     = 0x03,  // UNodeMsg + payload dello STATE (solo STATE nuovi, non i duplicati)
  U_HEARTBEAT = 0x04,  // UNodeMsg + HeartbeatPayload
  U_RESULT    = 0x05,  // UResult: esito di un U_CMD
  U_STATS     = 0x06,  // URadioStats
  U_RADIO_OTA_RES = 0x07,  // URadioOtaRes: esito di un U_RADIO_OTA
  U_RADIO_SEQ = 0x08,  // uint32_t: limite del blocco di numeri di sequenza riservato dalla radio (all'avvio e a
                       // ogni nuovo blocco). L'ESP rete lo ricorda: una radio sostituita deve ripartire da lì,
                       // altrimenti i nodi scartano i suoi comandi come replay (e il nonce si ripeterebbe)
  U_LINK      = 0x09,  // ULink: strada di un nodo cambiata, o suoi messaggi persi (rete a maglia, qualità)
  U_RETE_RIAVVIATA = 0x0A,  // URiavviata: la radio ha riavviato l'ESP rete (pin EN) perché taceva; mandato appena
                            // l'ESP rete si fa risentire
  // ---- rete -> radio ----
  U_PEER_SET  = 0x10,  // UPeerSet: aggiunge o aggiorna un nodo
  U_PEER_SYNC = 0x11,  // uint16_t id[]: la radio toglie i nodi che non sono nell'elenco
  U_PAIR_OK   = 0x12,  // uint16_t id: la radio manda il PAIR_OK (in chiaro) a quel nodo
  U_CMD       = 0x13,  // UCmd
  U_GET_STATS = 0x14,  // nessun payload: la radio risponde con U_STATS
  U_NODE_OTA  = 0x15,  // UNodeOta + pacchetto OTA: la radio lo manda al nodo come MSG_OTA, esito in U_RESULT
  U_RADIO_OTA = 0x16,  // tag (uint16) + pacchetto OTA per la radio stessa, esito in U_RADIO_OTA_RES
  U_WHO       = 0x17,  // nessun payload: la radio risponde con U_READY (MAC e fw), anche se non si è riavviata
  U_PING      = 0x18,  // nessun payload e nessuna risposta: basta l'ACK del collegamento (la radio è viva)
  U_SET_MAC   = 0x19,  // USetMac: la radio salva il MAC e si riavvia usandolo (tutti zero = torna al suo).
                       // Serve quando si sostituisce la radio: i nodi sono legati al MAC della radio di prima.
  U_RETE_RIAVVIO = 0x1A,  // nessun payload: l'ESP rete sta per riavviarsi da sola; se non si fa risentire entro
                          // 3 minuti la radio la riavvia dal pin EN (dopo un riavvio l'S3 a volte resta bloccata).
                          // Una radio senza questo messaggio lo ignora (e aspetta i soliti 10 minuti).
};

// I tag con il bit alto acceso sono dell'aggiornamento OTA (ota.cpp dell'ESP rete), gli altri dei comandi
#define OTA_TAG_BIT 0x8000
#define OTA_RADIO_CHUNK 240  // byte di firmware per pacchetto U_RADIO_OTA

struct __attribute__((packed)) URiavviata {
  uint8_t  volte;    // impulsi dati prima che rispondesse
  uint16_t minuti;   // minuti di silenzio
};

struct __attribute__((packed)) URadioReady {
  uint8_t  mac[6];
  uint16_t fw;
};

struct __attribute__((packed)) UHello {
  uint8_t      mac[6];
  int8_t       rssi;
  HelloPayload hello;
  uint16_t     via;     // arrivato tramite il ripetitore con questo id (0 = direttamente)
};
#define UHELLO_V1_LEN (sizeof(UHello) - 2)   // radio senza rete a maglia

#define VIA_DIRECT 0xFFFF   // UPeerSet.via: sempre diretto (scelto dall'utente)
struct __attribute__((packed)) ULink {
  uint16_t id;
  uint16_t via;         // strada in uso: id del ripetitore, 0 = diretta
  uint8_t  lost;        // messaggi del nodo mai arrivati (buchi nei numeri di sequenza) da quello prima
};

struct __attribute__((packed)) UNodeMsg {
  uint16_t id;
  int8_t   rssi;
  // segue il payload del messaggio
};

enum ResultStatus : uint8_t {
  RES_OK         = 0,  // ACK ricevuto (ackResult = AckResult del nodo)
  RES_NO_ACK     = 1,  // nessun ACK dopo tutti i tentativi
  RES_QUEUE_FULL = 2,  // coda dei comandi del nodo piena
  RES_UNKNOWN_ID = 3,  // la radio non conosce il nodo
};

struct __attribute__((packed)) UResult {
  uint16_t id;
  uint16_t tag;         // copiato dal U_CMD
  uint8_t  status;      // ResultStatus
  uint8_t  ackResult;   // AckResult
  uint8_t  attempts;
  int8_t   rssi;
  uint32_t latency_us;  // dal primo invio ESP-NOW all'ACK
};

enum PeerFlags : uint8_t {
  PEER_SLEEPY = 0x01,  // nodo a batteria: i comandi aspettano che si svegli (dopo il suo STATE)
};

struct __attribute__((packed)) UPeerSet {
  uint16_t id;
  uint8_t  mac[6];
  uint8_t  key[KEY_LEN];
  uint8_t  type;
  uint8_t  flags;      // PeerFlags
  uint16_t via;        // strada scelta dall'utente: 0 = automatica, VIA_DIRECT = diretta, altrimenti id del ripetitore
};
#define UPEERSET_V1_LEN (sizeof(UPeerSet) - 2)

struct __attribute__((packed)) UCmd {
  uint16_t   id;
  uint16_t   tag;       // scelto dall'ESP rete, torna nel U_RESULT
  CmdPayload cmd;
};

struct __attribute__((packed)) URadioStats {
  uint32_t bad, unknown, authFail, replay, dupState;
  uint32_t uartCrc, uartDropped, uartRetries;
};

struct __attribute__((packed)) UNodeOta {
  uint16_t id;
  uint16_t tag;
  // segue il pacchetto OTA (al massimo MAX_PAYLOAD byte)
};

struct __attribute__((packed)) USetMac {
  uint8_t  mac[6];
  uint32_t seqMin;    // la radio riparte almeno da qui con i numeri di sequenza (U_RADIO_SEQ della precedente)
};

struct __attribute__((packed)) URadioOtaRes {
  uint16_t tag;
  uint8_t  result;  // AckResult
};
