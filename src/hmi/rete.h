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
#include <cmath>

#include <ArduinoJson.h>
#include "protocol.h"   // tipi dei dispositivi (NODE_RELAY...)

struct Misura { std::string chiave; float v; };  // "temp", "hum", "press", "lux", "co2", "sound", "gas", "temp2"

struct Nodo {
  uint16_t id = 0;
  std::string nome, stanza;
  uint8_t tipo = 0, canali = 1;
  bool online = false, batteria = false, wifi = false, battBassa = false;
  bool haRele = false;
  bool conferma = false;           // relè: chiede conferma prima di accendere o spegnere
  uint8_t mask = 0;                // relè accesi (bit per canale)
  float temp = NAN, umid = NAN;
  std::vector<Misura> misure;
  std::vector<std::string> tipiMisure;   // cosa sa misurare ("temp", "hum"...), anche senza valori (vedi sa())
  // Il nodo misura k? Vale anche subito dopo un riavvio dell'ESP rete, quando dei sensori si sanno solo i tipi
  // ("kinds") finché non arriva la loro prima misura (fino a 5 minuti).
  bool sa(const std::string& k) const {
    if (k == "temp" && !std::isnan(temp)) return true;
    for (auto& m : misure) if (m.chiave == k) return true;
    for (auto& t : tipiMisure) if (t == k) return true;
    return false;
  }
  int pos = -1;                    // motore: 0-100 %, -1 = non nota
  uint8_t muove = 0;               // motore: 0 fermo, 1 apre, 2 chiude
  bool haTermo = false, termoAcceso = false, termoRaffresca = false;
  std::string termoModo;           // "off" "auto" "on"
  float termoTemp = NAN, termoSoglia = NAN;
  bool haBin = false, attivo = false;  // PIR, contatto, movimento della telecamera
  std::string bin;                 // contatto di Home Assistant che non è una porta: "allarme" o "stato" ("" = porta)
  uint16_t batt = 0;               // mV
  std::string ip, camKey;          // dispositivi WiFi / telecamere
  // per la scheda di dettaglio
  std::string mac, powerOn, sensori;  // powerOn: "ultimo" "off" "on"; sensori: "AHT20, BMP280"
  std::string sd;                  // telecamera: stato della microSD già scritto ("" = non noto)
  std::string entitaHa;            // dispositivo di Home Assistant: le sue entità ("" = non lo è)
  bool haTuya = false;             // di Home Assistant, Tuya o Shelly: niente diagnosi
  std::string stato, riavvio;      // "online" "offline" "mai" "attesa"; riavvio annunciato ("aggiornamento"...)
  int rssi = 0;                    // dBm, 0 = non noto
  bool haAlexa = false, alexa = true, mqtt = true, esp8266 = false;   // alexa/mqtt: visibile su quell'integrazione
  uint16_t termoSrc = 0;           // termostato: nodo del sensore (0 = nessuno)
  std::string termoKind;           // "temp" o "temp2"
  float termoIst = NAN;            // isteresi in °C
  bool termoOk = false;            // il termostato riceve la temperatura
  bool calibrato = false, incerto = false, autocal = false, invertito = false, aChiuso = false, aAperto = false;
  int finecorsa = 0, passi = 0, corsa = 0, velocita = 0;   // motore: ends, steps, travel, speed
  // rete a maglia (solo i nodi radio: "mesh" del JSON)
  bool haMaglia = false;
  uint16_t via = 0;                // da dove passa adesso: id del ripetitore, 0 = diretto
  std::string viaNome;
  int strada = 0;                  // scelta: 0 = automatica, -1 = diretta, id del ripetitore
  int link = -1;                   // % dei messaggi arrivati (-1 = ancora troppo pochi)
  int8_t ripete = -1;              // -1 = non può fare da ripetitore, 0/1 = lo fa
  // stampante 3D ("stampa" del JSON)
  bool haStampa = false, stRisponde = false, stUsb = false;
  std::string stFase, stFile, stAttesa, stErrore;   // fase: "niente" "stampa" "vaInPausa" "pausa" "ferma" "finita" "fermata" "errore"
  float stPct = 0;                 // %
  int stManca = -1, stSec = 0, stVel = -1;          // secondi (manca -1 = non si sa), velocità %
  float stU = NAN, stUo = NAN, stP = NAN, stPo = NAN;   // ugello e piatto, attuale e obiettivo
  bool stInCorso() const { return stFase == "stampa" || stFase == "vaInPausa" || stFase == "pausa" || stFase == "ferma"; }
};

// ricerca dei dispositivi nuovi ("Aggiungi dispositivo"): evento "pair" dell'ESP rete
struct Trovato { int n; std::string mac, tipo, gia; int canali, rssi; std::string via; };   // tipo: "rele", "sensori"...; gia = nome se già abbinato; via = ripetitore
struct Ricerca { bool aperta = false; uint32_t fine = 0; std::vector<Trovato> trovati; };   // fine = millis() di chiusura

struct OraMeteo { float temp; std::string cond; int prob; float mm; int vento; };   // prob -1 = non data
// un giorno delle previsioni; mm/uv NAN e vento -1 = non dati; ore[h] = ora h del giorno (vuoto con un'ESP rete vecchia)
struct GiornoMeteo { std::string data, cond; float min, max; int pioggia; float mm, uv; int vento;
                     std::string alba, tramonto; std::vector<OraMeteo> ore; };
struct AllertaMeteo { int livello; std::string tipo; time_t da, a; };   // livello 2 gialla, 3 arancione, 4 rossa
struct Meteo {
  bool ok = false; float temp = NAN; std::string cond; std::vector<GiornoMeteo> giorni;
  std::vector<AllertaMeteo> allerte;   // MeteoAlarm, se accese dalla pagina
  int aqi = -1;                        // qualità dell'aria (indice europeo), -1 = spenta o non data
  std::string pollini;                 // i due più presenti con il livello, "graminacee medio, olivo basso"
};

struct Calendario { std::string nome; uint32_t colore; };
struct Evento { int cal, g0, g1; std::string ora, titolo, luogo; };
struct Calendari { int anno = 0, mese = 0; std::vector<Calendario> cal; std::vector<Evento> eventi; };

struct Impostazioni {
  String ssid, pass;
  String host = "esp-now-home.local";
  String pin;
  int luce = 100, luceRiposo = 30;   // % acceso e a riposo
  int riposoS = 30;                  // secondi senza tocchi prima della schermata di riposo (0 = mai)
  int rotazione = 180;               // orientamento di schermo e tocco: 0, 90, 180, 270 (orario)
  uint16_t esterno = 0;              // nodo con la temperatura esterna (0 = nessuno)
  uint16_t interno = 0xFFFF;         // nodo con la temperatura interna (0 = nessuno, 0xFFFF = sensore del pannello)
  String info;                       // informazione sopra il logo a riposo, "<id>/<cosa>" (info.cpp), "" = niente
};

extern Impostazioni imp;
void impSalva();                     // scrive solo se qualcosa è cambiato

void reteBegin();
void retePoll();
void reteAnnunciaRiavvio(const char* perche);
bool reteAnnuncioFatto();   // annuncio partito (o non c'è a chi mandarlo)   // prima di un riavvio voluto: motivo nella NVS e all'ESP rete

// stato
enum StatoRete : uint8_t { R_NO_WIFI, R_WIFI, R_CERCO, R_PIN_ERRATO, R_COLLEGATO };
StatoRete reteStato();
const char* reteStatoTesto();
const char* reteUltimoMotivo();     // perché si è scollegato l'ultima volta dall'ESP rete ("" = mai)
uint32_t reteScollegamenti();       // quante volte dall'accensione
extern bool alexaAttiva, mqttAttivo;  // integrazioni accese sull'ESP rete
extern uint32_t verNodi, verMeteo, verCal, verStato, verMsg, verSuono, verRisposto;
const std::vector<Nodo>& nodi();
uint16_t reteMemBassa();             // RAM interna dell'ESP rete poca da un minuto: KB liberi (0 = va bene)
// ordine scelto sulla pagina (ordine.h dell'ESP rete): posizione nell'elenco, valore grande = non scelto
int ordineDisp(uint16_t id);
int ordineStanza(const std::string& stanza);
const std::vector<int>& ordineDispLista();               // com'è sull'ESP rete (id < 0 = telecamere di altri sistemi)
const std::vector<std::string>& ordineStanzeLista();
void ordineLocale(const std::vector<int>* disp, const std::vector<std::string>* stanze);  // mostrato subito, prima dell'evento
const Nodo* nodo(uint16_t id);
// gruppi: più dispositivi in una scheda sola (gruppi.h dell'ESP rete)
struct Componente { uint16_t id; bool vista; std::string et; };
struct Gruppo { uint8_t id; std::string nome, stanza; std::vector<Componente> m; };
const std::vector<Gruppo>& gruppi();
// quello che si vede sulla home: dispositivi e gruppi (un gruppo sta al posto del primo dei suoi dispositivi)
struct Voce { std::string nome, stanza; std::vector<uint16_t> ids; const Nodo* n; const Gruppo* g; };   // n o g
std::vector<Voce> voci();            // per stanza e nell'ordine scelto, "senza stanza" in fondo
const Meteo& meteo();
const Calendari& calendari();
const Ricerca& ricercaNodi();
extern uint32_t verRicerca;
extern std::string ultimoMsg;        // dall'ESP rete ("PIN errato", "Luce: non risponde"...)
extern bool ultimoMsgErrore;
extern uint16_t suonatoId;           // citofono che ha suonato (verSuono cresce)
extern std::string suonatoNome;
extern uint16_t rispostoId;          // citofono a cui ha risposto un'altra postazione (verRisposto cresce)
extern std::string rispostoDa;       // chi ("" = non si sa)
// storico (microSD dell'ESP rete): indirizzo per GET /storico/file e gli eventi arrivati dall'accensione
uint32_t reteIp();                   // IPv4 dell'ESP rete (ordine di rete), 0 = non collegato
bool reteSdPronta();                 // la microSD dell'ESP rete è montata
struct EventoStorico { std::string data, tipo, nome, testo; uint16_t id; };   // come una riga di eventi/AAAA-MM.csv
const std::vector<EventoStorico>& eventiNuovi();   // gli ultimi (al più 50), dal più vecchio
extern uint32_t eventiTot;           // quanti ne sono arrivati in tutto (cresce a ogni evento)

// comandi
// liste di Alexa (evento "liste" dell'ESP rete, src/rete/liste.h): spesa, cose da fare e le altre
struct VoceLista {   // id vuoto = appena aggiunta, in arrivo da Amazon
  std::string id, nome;
  bool fatta = false;
  uint8_t attesa = 0;   // 1 = modifica non ancora confermata da Amazon, 2 = la si sta togliendo (barrata)
};
struct ListaAlexa { std::string tipo, nome; std::vector<VoceLista> voci; };
struct ListeAlexa {
  bool collegate = false, scaduta = false;
  std::string sito, errore;
  int fa = -1;                     // secondi dall'ultima lettura (-1 = mai)
  std::vector<ListaAlexa> liste;   // la prima è la spesa
  struct Sveglia { char tipo; std::string eco, nome; int64_t quando; int32_t pausa; };   // tipo T/A/R; pausa>=0: timer fermo (s)
  std::vector<Sveglia> sveglie;    // timer, sveglie e promemoria degli Echo (solo se accesi dalla pagina)
};
extern ListeAlexa listeAlexa;
extern uint32_t verListe;
bool reteListe(const char* cmd, int lista = -1, const char* id = nullptr, const char* testo = nullptr, bool fatta = false);

// diagnosi (Impostazioni > Diagnosi): evento "diag" dell'ESP rete, lo stesso della pagina
struct DiagRapporto {
  uint16_t id = 0;
  std::vector<std::string> rete;   // righe "Nome: valore" di quello che sa l'ESP rete
  std::string stato, disp;         // stato: "niente" "attesa" "ok" "vecchio" "no"; disp = rapporto del dispositivo
  int fa = -1;                     // secondi da quando è arrivato il rapporto (-1 = nessuno)
};
extern DiagRapporto diagUltimo;
extern uint32_t verDiag;             // cresce a ogni "diag" arrivato
bool reteDiag(uint16_t id, bool cercaSensori);
bool reteInvia(JsonDocument& d);     // comando qualsiasi del WebSocket (protocollo in testa a src/rete/web.cpp)
// dati di sistema dell'ESP rete come li manda (snapshot, risposta a "info", eventi): "wifi", "casa", "fan", "alim", "mqtt",
// "sd", "alexa" (oggetti di wifiJson, casaJson, fanJson, alimJson, mqttJson, storicoJson, alexaStatusJson in src/rete)
JsonObjectConst sistema(const char* chiave);
extern uint32_t verSistema;
extern uint32_t verTuya;          // cambia con i dati "tuya" (dispositivi Tuya e accesso al cloud)
extern uint32_t alimRicevuto;       // millis() dell'ultimo "alim" (il suo "da" conta da lì)
extern uint32_t alexaLinkFine;       // millis() di chiusura di "Collega un Echo" (0 = chiuso)
void reteInfo();                     // {"cmd":"info"}: risponde solo a questo pannello (impostazioni aperte)
// cambia il PIN dell'ESP rete (vale per tutti); se riesce il pannello salva il nuovo e si ricollega
bool reteCambiaPin(const std::string& nuovo);
bool reteSet(uint16_t id, uint8_t ch, bool on);
void reteChiamata(uint16_t id);
void reteRispondo(uint16_t id);    // chiamata presa da qui: le altre postazioni chiudono la loro finestra    // risponde al citofono id (ascolta + parla se c'è il microfono); 0 = riaggancia
uint16_t reteChiamataId();
bool reteToggle(uint16_t id);        // motore: all'altro capo o ferma; termostato: automatico <-> spento
bool reteMuovi(uint16_t id, int pct);
bool reteFerma(uint16_t id);
bool reteSoglia(uint16_t id, float c);
bool reteTermoModo(uint16_t id, const char* modo);  // "off" "auto" "on"
bool reteStampaVel(uint16_t id, int pct);           // stampante 3D: velocità 10-300 %
bool reteStampaPausa(uint16_t id, bool pausa);      // stampante 3D: true = pausa, false = riprendi
std::string fotoUrl(const Nodo& n);  // "" se non è una telecamera collegata

// WiFi
void wifiCerca();                    // ricerca delle reti (asincrona)
int wifiRisultati(std::vector<std::pair<String, int>>& reti);  // -1 = ancora in corso
void wifiUsa(const String& ssid, const String& pass);
