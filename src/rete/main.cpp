// ESP-NOW Home — firmware "rete".
// core.cpp    registro dei nodi (NVS), collegamento con la radio (UART1: GPIO17 TX, GPIO18 RX), abbinamento
// web.cpp     WiFi con pagina di configurazione, http://esp-now-home.local, WebSocket per pagina web e HMI
// console.cpp comandi dal monitor seriale (115200)
// ota.cpp     aggiornamento del firmware di tutte le schede (via HTTP, UART ed ESP-NOW)
// casa.cpp    posizione, ora (NTP) e alba/tramonto
// alexa.cpp   Alexa in locale (bridge Philips Hue emulato): i relè come luci
// storico.cpp storico su microSD: misure ogni 5 minuti ed eventi (grafici e CSV sulla pagina)
// mqtt.cpp    MQTT facoltativo (Home Assistant con la discovery, Node-RED...)
// ventola.cpp ventolina della scatola (GPIO21, modulo HW-517) secondo la temperatura interna del chip
// alimentazione.cpp manca la corrente? (ingresso dell'UPS su GPIO4, batteria su GPIO5; spento di serie)
// automazioni.cpp  le automazioni dell'utente (funzioni in auto_api.h, motore in auto_engine.cpp)
#include <Arduino.h>
#include "core.h"
#include "web.h"
#include "console.h"
#include "casa.h"
#include "meteo.h"
#include "calendario.h"
#include "auto_script.h"
#include "alexa.h"
#include "ventola.h"
#include "alimentazione.h"
#include "storico.h"
#include "mqtt.h"
#include "telegram.h"
#include "tls_turno.h"
#include "camext.h"
#include "ha.h"
#include "ordine.h"
#include "gruppi.h"
#include "memoria.h"

// L'interprete delle automazioni della pagina (PicoC) è ricorsivo: lo stack di loop() passa da 8 a 32 KB
SET_LOOP_TASK_STACK_SIZE(32 * 1024);
#include "protocol.h"
#include "led.h"

static const char FW_ID[] = ENH_FW_ID("rete", 0, 0);

// La scheda dell'ESP rete (ESP32-S3 N16R8 CAM) ha un LED RGB sul GPIO48 e un LED sul GPIO2: dopo un riavvio via
// software (OTA) l'RGB può restare acceso (anche bianco, sembra il flash). Si spengono all'avvio; poi l'RGB
// mostra lo stato del sistema (led.h).
#define BOARD_RGB_PIN 48
#define BOARD_LED_PIN 2

void setup() {
  alimRisveglio();   // addormentata per la batteria scarica? se la corrente non è tornata, torna subito a dormire
  coreMemoria();   // stato dei nodi in PSRAM: prima di qualunque modulo che lo legga
  rgbLedWrite(BOARD_RGB_PIN, 0, 0, 0);
  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, LOW);
  Serial.begin(115200);
  delay(300);
  Serial.println("\nESP-NOW Home: rete");
  Serial.println(FW_ID);
  tlsTurnoBegin();   // prima di meteo, calendari e Telegram
  alimBegin();
  fanBegin();   // subito: pin della ventola in uno stato definito
  autoBegin();  // controlla subito se l'ultimo riavvio è stato un crash
  casaBegin();
  meteoBegin();
  camextBegin();
  ordineBegin();
  gruppiBegin();
  storicoBegin();  // l'evento "avvio" aspetta l'ora; la scheda la monta il suo task
  webBegin();   // prima: accende il WiFi, che serve anche come fonte di entropia per le chiavi
  coreBegin();
  mqttBegin();
  haBegin();         // dopo coreBegin (registro) e webBegin (WiFi)
  telegramBegin();   // dopo webBegin: serve il MAC del WiFi; si collega quando c'è il WiFi
  scriptBegin();    // dopo webBegin (LittleFS)
  calBegin();       // dopo webBegin (LittleFS)
  enableLoopWDT();  // un'automazione bloccata riavvia la scheda (5 s) invece di fermarla
  Serial.println("Scrivi 'help' per i comandi.");
}

void loop() {
  corePoll();
  webPoll();
  casaPoll();
  meteoPoll();
  calPoll();
  autoPoll();
  scriptPoll();
  alexaPoll();
  mqttPoll();
  telegramPoll();
  haPoll();
  gruppiPoll();
  fanPoll();
  alimPoll();
  storicoPoll();
  ledPoll();
  consolePoll();
  memoriaPoll();
  delay(1);
}
