// ESP-NOW Home — nodo "sensori" (NODE_TYPE 6): riconosce da solo i sensori collegati e li legge.
//
// Bus I2C (SDA = GPIO6, SCL = GPIO7, 3,3 V): più sensori insieme, anche sulla stessa schedina (es. AHT20 + BMP280).
//   AHT10 / AHT20 0x38 · SHT3x 0x44/0x45 · SHT4x 0x44 · HTU21D/SHT21/Si7021 0x40 · BMP280 / BME280 / BME680 0x76/0x77
//   BH1750 0x23/0x5C · SCD40/SCD41 0x62
//   Il chip si riconosce dal registro di identità o dal CRC delle risposte, non solo dall'indirizzo.
// DATA_PIN (GPIO10), un filo con resistenza da 4,7 kΩ verso 3,3 V (molti moduli ce l'hanno già):
//   DS18B20 (anche più sonde: si usa la prima) oppure DHT22 / DHT11.
// MIC_PIN (GPIO1, ingresso analogico): uscita del microfono MAX4466 (VCC 3,3 V). Riconosciuto perché la sua uscita sta
//   a metà alimentazione anche quando il pin prova a tirarla su o giù (un pin libero invece la segue).
// MICS_PIN (facoltativo, solo da USB): sensore di gas MiCS-5524 (CO, alcoli, VOC). Un'uscita analogica non si
//   riconosce da sola: si attiva compilando con -DMICS_PIN=0 (build_flags di nodo_sensori). Modulo a 5 V (il
//   riscaldatore consuma ~30 mA: niente batteria), pin EN a GND (riscaldatore acceso). L'uscita arriva fino a 5 V:
//   sul GPIO va con un partitore di due resistenze da 100 kΩ (uscita → GPIO → GND, MICS_DIV 2): massimo 2,5 V sul pin.
//   Misura = resistenza del sensore (come il gas del BME680: più alta = aria più pulita), calcolata con la resistenza
//   di carico del modulo MICS_RL (quella tra l'uscita e GND: va controllata sul modulo vero). Dopo l'accensione il
//   riscaldatore vuole 3 minuti prima di dare valori sensati (i primi giorni il sensore si assesta ancora).
//
// Se due sensori misurano la stessa cosa si usa il migliore (es. umidità dall'AHT20, pressione dal BMP280).
// Un DS18B20 insieme a un altro sensore di temperatura diventa la "seconda temperatura" (sonda).
// A batteria: SCD4x ignorato (consuma troppo), rumore campionato 200 ms a ogni risveglio.
//
// ESP-01S (ESP8266, src/esp01s con NODE_TYPE 6): ci sono solo GPIO0 e GPIO2 (GPIO1/3 sono la seriale).
//   I2C su GPIO0/GPIO2: si provano tutti e due i versi (SDA 0 / SCL 2, poi SDA 2 / SCL 0), così va bene qualunque
//   modulo già cablato. Se sull'I2C non risponde nessuno: DS18B20 o DHT22/DHT11 su GPIO2, poi su GPIO0 (il modulo
//   "ESP-01S DHT22" lo ha su GPIO2). Niente microfono e MiCS-5524: l'ingresso analogico non è sui piedini.
//   Tutti e due i pin devono essere alti all'accensione (se no l'ESP8266 non parte): le resistenze di pull-up dei
//   moduli I2C e del DS18B20/DHT li tengono già alti.
#pragma once
#include <Arduino.h>
#include "protocol.h"

#ifdef ESP8266
#ifdef MICS_PIN
#error "MiCS-5524: sull'ESP-01S non c'e' un ingresso analogico libero"
#endif
#define HAS_MIC 0
#ifndef SDA_PIN
#define SDA_PIN 0
#endif
#ifndef SCL_PIN
#define SCL_PIN 2
#endif
#ifndef DATA_PIN
#define DATA_PIN 2
#endif
#else
#define HAS_MIC 1
#endif

#ifndef SDA_PIN
#define SDA_PIN 6
#endif
#ifndef SCL_PIN
#define SCL_PIN 7
#endif
#ifndef DATA_PIN
#define DATA_PIN 10
#endif
#ifndef MIC_PIN
#define MIC_PIN 1
#endif
#ifdef MICS_PIN
#ifndef MICS_RL
#define MICS_RL     47000     // ohm: resistenza di carico del modulo (DA CONTROLLARE sul modulo vero)
#endif
#ifndef MICS_VCC
#define MICS_VCC    5000      // mV: alimentazione del modulo
#endif
#ifndef MICS_DIV
#define MICS_DIV    2.0f      // partitore 100 kΩ + 100 kΩ: tensione dell'uscita / tensione sul GPIO
#endif
#define MICS_WARMUP_MS 180000 // riscaldatore: 3 minuti prima della prima misura
#endif

// Avvio a freddo: cerca i sensori (alcuni secondi). Dopo un deep sleep: riprende l'elenco dalla memoria RTC.
void sensorsBegin(bool battery, bool cold);
// Legge tutte le misure. Restituisce quante (0 = nessun sensore o tutte le letture fallite).
uint8_t sensorsRead(Measure* out);
// Da USB: campiona il microfono di continuo (chiamata nel loop). Niente se non c'è il MAX4466.
void sensorsTick();
void sensorsPrintFound();
uint8_t sensorsCount();
int sensorsDiag(char* b, size_t n);
void sensorsRiprova();   // cerca di nuovo tutti i sensori subito (diagnosi, CMD_DIAG value 1)   // righe per la diagnosi: sensori trovati, pronti, pin, tentativi
