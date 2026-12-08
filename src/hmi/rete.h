// HMI — WiFi, impostazioni e collegamento all'ESP rete.
//
// Il pannello entra nel WebSocket dell'ESP rete (ws://host/ws, protocollo in testa a src/rete/web.cpp) con il PIN,
// senza creare un token ("session":false), come la pagina web: riceve la fotografia iniziale (dispositivi, meteo,
// calendari) e poi solo le variazioni. Socket non bloccante, tutto nel loop(): LVGL si tocca da un solo task.
// Ogni gruppo di dati ha un contatore che cresce quando cambia: l'interfaccia ridisegna solo quello che serve.
#pragma once
#include <Arduino.h>
#include <string>
#include <vector>

#include "protocol.h"   // tipi dei dispositivi (NODE_RELAY...)

struct Misura { std::string chiave; float v; };  // "temp", "hum", "press", "lux", "co2", "sound", "gas", "temp2"

struct Nodo {
  uint16_t id = 0;
  std::string nome, stanza;
  uint8_t tipo = 0, canali = 1;
  bool online = false, batteria = false, wifi = false, battBassa = false;
  bool haRele = false;
  uint8_t mask = 0;                // relè accesi (bit per canale)
  float temp = NAN, umid = NAN;
  std::vector<Misura> misure;
  int pos = -1;                    // motore: 0-100 %, -1 = non nota
  uint8_t muove = 0;               // motore: 0 fermo, 1 apre, 2 chiude
  bool haTermo = false, termoAcceso = false, termoRaffresca = false;
  std::string termoModo;           // "off" "auto" "on"
  float termoTemp = NAN, termoSoglia = NAN;
  bool haBin = false, attivo = false;  // PIR, contatto, movimento della telecamera
  uint16_t batt = 0;               // mV
  std::string ip, camKey;          // dispositivi WiFi / telecamere
};

struct GiornoMeteo { std::string data, cond; float min, max; int pioggia; };
struct Meteo { bool ok = false; float temp = NAN; std::string cond; std::vector<GiornoMeteo> giorni; };

struct Calendario { std::string nome; uint32_t colore; };
struct Evento { int cal, g0, g1; std::string ora, titolo, luogo; };
struct Calendari { int anno = 0, mese = 0; std::vector<Calendario> cal; std::vector<Evento> eventi; };

struct Impostazioni {
  String ssid, pass;
  String host = "esp-now-home.local";
  String pin;
  int luce = 100, luceRiposo = 30;   // % acceso e a riposo
  int riposoS = 30;                  // secondi senza tocchi prima della schermata di riposo (0 = mai)
  uint16_t esterno = 0;              // nodo con la temperatura esterna (0 = nessuno)
  uint16_t interno = 0xFFFF;         // nodo con la temperatura interna (0 = nessuno, 0xFFFF = sensore del pannello)
};

extern Impostazioni imp;
void impSalva();                     // scrive solo se qualcosa è cambiato

void reteBegin();
void retePoll();

// stato
enum StatoRete : uint8_t { R_NO_WIFI, R_WIFI, R_CERCO, R_PIN_ERRATO, R_COLLEGATO };
StatoRete reteStato();
const char* reteStatoTesto();
extern uint32_t verNodi, verMeteo, verCal, verStato, verMsg, verSuono;
const std::vector<Nodo>& nodi();
const Nodo* nodo(uint16_t id);
const Meteo& meteo();
const Calendari& calendari();
extern std::string ultimoMsg;        // dall'ESP rete ("PIN errato", "Luce: non risponde"...)
extern bool ultimoMsgErrore;
extern uint16_t suonatoId;           // campanello che ha suonato (verSuono cresce)
extern std::string suonatoNome;

// comandi
bool reteSet(uint16_t id, uint8_t ch, bool on);
void reteChiamata(uint16_t id);    // risponde al campanello id (ascolta + parla se c'è il microfono); 0 = riaggancia
uint16_t reteChiamataId();
bool reteToggle(uint16_t id);        // motore: all'altro capo o ferma; termostato: automatico <-> spento
bool reteMuovi(uint16_t id, int pct);
bool reteFerma(uint16_t id);
bool reteSoglia(uint16_t id, float c);
bool reteTermoModo(uint16_t id, const char* modo);  // "off" "auto" "on"
std::string fotoUrl(const Nodo& n);  // "" se non è una telecamera collegata

// WiFi
void wifiCerca();                    // ricerca delle reti (asincrona)
int wifiRisultati(std::vector<std::pair<String, int>>& reti);  // -1 = ancora in corso
void wifiUsa(const String& ssid, const String& pass);
