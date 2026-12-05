// ESP-NOW Home — firmware della telecamera (ESP32-CAM AI-Thinker con PSRAM e microSD).
//
// Sul WiFi di casa (non ESP-NOW). Senza rete salvata, o senza collegamento per 30 s, accende la rete di
// configurazione "ESP-NOW-Home-Cam" (password casuale della scheda, vedi ap_pass.h; pagina su 192.168.4.1) per scegliere il WiFi.
//
//   foto.cpp   camera (una sola risoluzione, scelta nelle impostazioni), microSD, foto periodiche in
//              /AAAAMMGG/HH/HHMMSS.jpg, pulizia dei giorni vecchi, elenchi dell'archivio
//   http.cpp   porta 80: pagina, /foto.jpg, API (stato, impostazioni, archivio, WiFi, OTA)
//              porta 81: /stream, diretta MJPEG (un solo spettatore alla volta; gli altri usano /foto.jpg)
//   main.cpp   WiFi, rete di configurazione, ora (NTP), avvio
//   enh.cpp    collegamento con l'ESP rete: abbinamento (chiave), segno di vita, comandi, movimento
//   movimento.cpp  rilevamento del movimento confrontando le foto, raffiche in /AAAAMMGG/EV/HHMMSS/NNN.jpg
//
// Accesso: se è impostata una chiave (lo farà l'ESP rete all'abbinamento) ogni richiesta deve portarla,
// come ?k=... o intestazione X-Key. Senza chiave (telecamera nuova) è libera, per la prima prova.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "esp_camera.h"

#define CAM_HOSTNAME "esp-now-home-cam"     // http://esp-now-home-cam.local
#define CAM_AP_SSID  "ESP-NOW-Home-Cam"
#define CAM_TZ       "CET-1CEST,M3.5.0,M10.5.0/3"
// Scheda: AI-Thinker ESP32-CAM (predefinita) oppure ESP32-S3-CAM N16R8 (-DCAM_BOARD_S3, schema Freenove / S3-EYE)
#ifndef CAM_FLASH_PIN
#ifdef CAM_BOARD_S3
#define CAM_FLASH_PIN -1    // la S3-CAM non ha un LED flash: fa da flash il LED RGB (CAM_RGB_PIN) in bianco
#define CAM_LED_PIN    2    // LED "IO2": spento all'avvio, acceso solo mentre salva una foto sulla microSD
#define CAM_RGB_PIN    48   // LED RGB (WS2812/SK6812): dopo un riavvio via software può restare acceso
#else
#define CAM_FLASH_PIN 4
#endif
#endif
#define FLASH_LED CAM_FLASH_PIN
void flashSet(bool on);            // niente se la scheda non ha il flash

struct CamConfig {
  uint16_t intervallo;   // secondi tra due foto salvate (0 = nessun salvataggio continuo)
  uint16_t giorni;       // giorni da tenere sulla microSD (0 = finché c'è spazio)
  uint8_t  risoluzione;  // framesize_t (FRAMESIZE_SVGA, ...)
  uint8_t  qualita;      // JPEG 4-63 (più basso = migliore e più pesante)
  uint8_t  capovolta;    // 1 = immagine ruotata di 180°
};
extern CamConfig cfg;

// Rilevamento del movimento (salvato a parte in NVS "mov"). Zona: griglia MOV_ZC x MOV_ZR, bit riga*MOV_ZC+colonna
#define MOV_ZC 8
#define MOV_ZR 6
#define MOV_ZONA_TUTTA ((1ULL << (MOV_ZC * MOV_ZR)) - 1)
struct MovConfig {
  uint8_t  attivo;       // 1 = rileva il movimento
  uint8_t  sensibilita;  // 1 (poca) .. 10 (tanta)
  uint16_t durata;       // secondi di raffica dopo l'ultimo movimento
  uint8_t  fps;          // foto al secondo nella raffica (1 o 2)
  uint8_t  spare[3];
  uint64_t zona;         // celle controllate (0 = tutte)
};
extern MovConfig mcfg;
extern char camKey[33];  // chiave d'accesso ("" = nessuna)
void configSave();

// ---- main.cpp ----
bool oraValida();
bool wifiCollegato();
bool apAttivo();
void wifiSalva(const char* ssid, const char* pass);  // salva e riavvia
String wifiSsid();
String logText();
size_t logNuovo(uint32_t& cursore, char* out, size_t max, uint32_t& persi);  // per il log su microSD (foto.cpp)
void logSdCattura(bool on);        // messaggi dei driver della microSD trattenuti (vedi main.cpp)
const char* logSdCatturato();
#define LOG_SD      "/log.txt"          // log sulla microSD, con data e ora a ogni riga
#define LOG_SD_OLD  "/log-vecchio.txt"  // oltre LOG_SD_MAX il file diventa questo (si tengono al massimo 2 file)
#define LOG_SD_MAX  (1024UL * 1024)
extern Print& Log;                 // come Serial, ma finisce anche in /api/log                  // ultimi ~4 KB di log (anche dei driver), per /api/log

// ---- foto.cpp ----
bool camBegin();
void camApplyConfig();             // risoluzione, qualità, orientamento
camera_fb_t* camGrab();            // nullptr se non riesce; restituire con camRelease()
void camRelease(camera_fb_t* fb);
void camStatoJson(JsonObject o);   // ok, errore d'avvio, foto non riuscite, sensore
bool sdPronta();
const char* sdErrore();            // perché la microSD non è pronta ("" se lo è)
uint64_t sdTotale();
uint64_t sdUsata();
void archivioBegin();              // task delle foto periodiche
uint32_t fotoSalvate();            // dall'avvio
String ultimaFoto();               // percorso dell'ultima foto salvata
String listaGiorni();              // JSON ["20261126", ...] (dal più recente)
String listaOre(const String& g);  // JSON [{"ora":"20","n":60}, ...]
String listaFoto(const String& g, const String& h);  // JSON ["201500", ...]
bool nomeValido(const String& s, int cifre);
bool scriviFoto(const char* path, camera_fb_t* fb);  // con il LED IO2 acceso durante la scrittura
String listaEventi(const String& g);                // JSON [{"ora":"143022","n":40}, ...] (dal più recente)
String listaEvento(const String& g, const String& e);  // JSON ["000", "001", ...]

// ---- movimento.cpp (chiamate dal task dell'archivio) ----
void movimentoPasso();
void movReset();                   // sfondo da rifare (impostazioni cambiate)
bool movInCorso();
void movStatoJson(JsonObject o);

// ---- http.cpp ----
void httpBegin();

// ---- enh.cpp (collegamento con l'ESP rete) ----
void enhBegin();
bool enhCollegata();
uint16_t enhIdNodo();              // id nel registro di ESP-NOW Home (0 = non abbinata)
void enhMovimento(bool on);        // inviato all'ESP rete appena possibile
