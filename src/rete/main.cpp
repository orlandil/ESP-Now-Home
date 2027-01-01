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
#include "diag_comune.h"
#include <Arduino.h>
#include "core.h"
#include "web.h"
#include "console.h"
#include "casa.h"
#include "meteo.h"
#include "calendario.h"
#include "liste.h"
#include "auto_script.h"
#include "alexa.h"
#include "ventola.h"
#include "alimentazione.h"
#include "storico.h"
#include "mqtt.h"
#include "telegram.h"
#include "tls_turno.h"
#include <esp_heap_caps.h>
#include "camext.h"
#include "ha.h"
#include "tuya.h"
#include "shelly.h"
#include "ordine.h"
#include "energia.h"
#include "diagnosi.h"
#include "gruppi.h"
#include "memoria.h"
#include "copia.h"
#include "aggiorna.h"
#include "regole.h"

// L'interprete delle automazioni della pagina (PicoC) è ricorsivo: lo stack di loop() passa da 8 a 32 KB
SET_LOOP_TASK_STACK_SIZE(32 * 1024);
#include "protocol.h"
#include "led.h"
#include "fabbrica.h"

static const char FW_ID[] = ENH_FW_ID("rete", 0, 0);

// La scheda dell'ESP rete (ESP32-S3 N16R8 CAM) ha un LED RGB sul GPIO48 e un LED sul GPIO2: dopo un riavvio via
// software (OTA) l'RGB può restare acceso (anche bianco, sembra il flash). Si spengono all'avvio; poi l'RGB
// mostra lo stato del sistema (led.h).
#define BOARD_RGB_PIN 48
#define BOARD_LED_PIN 2

void setup() {
  diagPreparaLog();   // vedi diag_comune.h
  alimRisveglio();   // addormentata per la batteria scarica? se la corrente non è tornata, torna subito a dormire
  coreMemoria();   // stato dei nodi in PSRAM: prima di qualunque modulo che lo legga
  rgbLedWrite(BOARD_RGB_PIN, 0, 0, 0);
  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, LOW);
  // PIN dimenticato: RST premuto 5 volte di fila sulla scheda (fabbrica.h) riporta il PIN a quello predefinito.
  // Si conta subito, prima di accendere il resto (un RST premuto presto deve valere lo stesso). Il LED lo conferma:
  // a ogni pressione contata tanti lampi bianchi quante le pressioni fino a lì; alla quinta 3 lampi verdi lunghi.
  bool pinDaAzzerare = fabbricaPressioni();
  if (pinDaAzzerare) {
    for (int i = 0; i < 3; i++) { rgbLedWrite(BOARD_RGB_PIN, 0, 60, 0); delay(400); rgbLedWrite(BOARD_RGB_PIN, 0, 0, 0); delay(250); }
  } else if (fabbricaAperta) {
    for (int i = 0; i < fabbricaContate; i++) { rgbLedWrite(BOARD_RGB_PIN, 40, 40, 40); delay(90); rgbLedWrite(BOARD_RGB_PIN, 0, 0, 0); delay(160); }
  }
  Serial.begin(115200);
  delay(300);
  Serial.println("\nESP-NOW Home: rete");
  Serial.println(FW_ID);
  // RAM interna: le librerie Arduino mettono nella PSRAM solo i blocchi sopra i 4 KB, e i pezzi delle pagine e dei
  // messaggi WebSocket sono quasi tutti più piccoli. Quattro pagine aperte insieme (come dopo un riavvio, quando tutto
  // si ricollega) portavano la RAM interna da 37 a 7 KB liberi. Da qui in poi va nella PSRAM tutto sopra i 256 byte;
  // le code e gli stack di FreeRTOS, i buffer DMA e IRAM chiedono la memoria interna da soli e restano lì.
  heap_caps_malloc_extmem_enable(256);
  tlsTurnoBegin();   // prima di meteo, calendari e Telegram
  alimBegin();
  fanBegin();   // subito: pin della ventola in uno stato definito
  autoBegin();  // controlla subito se l'ultimo riavvio è stato un crash
  casaBegin();
  meteoBegin();
  camextBegin();
  ordineBegin();
  energiaBegin();
  gruppiBegin();
  storicoBegin();  // l'evento "avvio" aspetta l'ora; la scheda la monta il suo task
  webBegin();   // prima: accende il WiFi, che serve anche come fonte di entropia per le chiavi
  // PIN dimenticato (contato all'inizio di setup): non si perde nient'altro, serve essere davanti alla scheda
  if (pinDaAzzerare) {
    webSetPin(DEFAULT_PIN);
    Serial.println("RST premuto 5 volte: PIN riportato a " DEFAULT_PIN);
    storicoEvento(EV_AVVISO, -1, "PIN riportato a quello predefinito dalla scheda (RST premuto 5 volte)");
  } else if (fabbricaAperta) {
    Serial.println("RST: per riportare il PIN a quello predefinito premilo 5 volte di fila");
  }
  coreBegin();
  mqttBegin();
  haBegin();         // dopo coreBegin (registro) e webBegin (WiFi)
  tuyaBegin();
  shellyBegin();
  telegramBegin();   // dopo webBegin: serve il MAC del WiFi; si collega quando c'è il WiFi
  scriptBegin();    // dopo webBegin (LittleFS)
  regoleBegin();    // regole "Quando... allora..." della pagina
  aggiornaBegin();  // dopo webBegin e coreBegin
  calBegin();       // dopo webBegin (LittleFS)
  listeBegin();
  enableLoopWDT();  // un'automazione bloccata riavvia la scheda (5 s) invece di fermarla
  Serial.println("Scrivi 'help' per i comandi.");
}

void loop() {
  fabbricaPoll();
  copiaPoll();
  aggiornaPoll();
  corePoll();
  diagPoll();
  webPoll();
  casaPoll();
  meteoPoll();
  calPoll();
  listePoll();
  autoPoll();
  scriptPoll();
  alexaPoll();
  mqttPoll();
  telegramPoll();
  haPoll();
  tuyaPoll();
  shellyPoll();
  gruppiPoll();
  fanPoll();
  alimPoll();
  storicoPoll();
  ledPoll();
  consolePoll();
  memoriaPoll();
  delay(1);
}
