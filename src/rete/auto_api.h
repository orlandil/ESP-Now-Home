// ESP-NOW Home — funzioni per le automazioni (le scrivi in automazioni.cpp).
//
// automazioni() viene chiamata 10 volte al secondo nel task principale dell'ESP rete: deve essere veloce
// (niente delay!). È C++ normale: variabili (static per ricordare tra una chiamata e l'altra), calcoli, if.
// Dopo una modifica: pio run -e rete -t ota
//
// I dispositivi si indicano con il nome che hanno sulla pagina web ("Luce sala"). Se un nome non esiste
// arriva un avviso sulla pagina; le letture di un dispositivo sconosciuto o offline valgono NAN (numeri)
// o false, quindi le condizioni che le usano sono semplicemente false.
//
// ---------------- Letture ----------------
//   temperatura("Sala")        °C (float, NAN se manca)
//   umidita("Sala")            % (float, NAN se manca)
//   batteria("Porta")          volt (float, NAN se alimentato da USB o mancante)
//   acceso("Luce", ch = 0)     relè acceso
//   spento("Luce", ch = 0)     relè spento (false se lo stato non è noto, come acceso())
//   aperto("Porta")            contatto aperto
//   chiuso("Porta")            contatto chiuso (false se lo stato non è noto, come aperto())
//   movimento("Corridoio")     PIR o telecamera (confronto tra le foto): movimento in corso
//   online("Luce")             il dispositivo risponde
//   da_quanto("Porta")         secondi dall'ultimo cambio di stato del contatto/PIR, -1 se non noto
//
// ---------------- Comandi ----------------
//   accendi("Luce", ch = 0)    mandati solo se servono: chiamarli a ogni giro non intasa la radio
//   spegni("Luce", ch = 0)
//   commuta("Luce", ch = 0)    da usare dentro appena(...), altrimenti commuta 10 volte al secondo
//   accendi_per("Luce", secondi, ch = 0)   accende e spegne dopo il tempo indicato (richiamarla allunga il tempo)
//   avviso("Porta aperta da %d min", m)    messaggio sulla pagina web e sull'HMI (stile printf; uguali: max 1/min)
//   annuncia("Suonano alla porta")         annuncio sugli Echo scelti in Impostazioni → Collegamenti → Alexa
//                                          (se gli annunci sono accesi; stile printf; uguali: max 1/min)
//
// ---------------- Tempo e sole (ora locale italiana, da internet) ----------------
//   ora_valida()               false finché l'ESP rete non ha preso l'ora (tutte le funzioni sotto valgono false)
//   ora(), minuto()            ora attuale
//   giorno_settimana()         1 = lunedì ... 7 = domenica
//   alle(h, m)                 vero durante quel minuto              -> appena(alle(7, 30))
//   tra(h1, m1, h2, m2)        vero tra le due ore (anche a cavallo della mezzanotte: tra(22,0, 6,30))
//   dopo_alba(min = 0)         vero da alba+min fino a mezzanotte     -> appena(dopo_alba(30))
//   dopo_tramonto(min = 0)     vero da tramonto+min fino a mezzanotte -> appena(dopo_tramonto(-15))
//   buio(min = 0)              prima dell'alba o dopo il tramonto; min > 0 allarga il buio (30 = da 30 min
//                              prima del tramonto a 30 min dopo l'alba), min < 0 lo restringe
//   giorno(min = 0)            il contrario di buio(min)
//   minuti_alba(), minuti_tramonto()   minuti dalla mezzanotte (per calcoli), -1 se non disponibili
//
// ---------------- Eventi ----------------
//   quando(condizione)         vero una sola volta, nell'istante in cui la condizione passa da falsa a vera
//                              (appena(...) è lo stesso, nome vecchio)
//   ogni(secondi)              vero una volta ogni N secondi
//   cambiato(valore)           vero quando il valore cambia (es. cambiato(acceso("Luce")))
// Attenzione: appena/ogni/cambiato ricordano lo stato del loro punto nel codice, quindi devono essere
// valutati a ogni giro. Scrivi   if (appena(aperto("Porta")) && buio())   e non   if (buio() && appena(...))
// (con buio() falso, appena() non verrebbe valutato e scatterebbe "in ritardo" quando fa buio).
// Non usarli dentro cicli for o funzioni chiamate da più punti.
#pragma once
#include <math.h>
#include <stdint.h>

// letture
float temperatura(const char* nome);
float umidita(const char* nome);
// nodo "sensori" (sensori riconosciuti da soli): NAN se il nodo non ha quella misura
float pressione(const char* nome);          // hPa
float luce(const char* nome);               // lux
float co2(const char* nome);                // ppm (SCD40/41)
float rumore(const char* nome);             // livello medio 0-100 (MAX4466, non calibrato in dB)
float rumore_picco(const char* nome);       // picco 0-100 nel periodo
float aria(const char* nome);               // BME680 o MiCS-5524: resistenza del gas in kΩ (più alta = aria più pulita)
float temperatura_sonda(const char* nome);  // DS18B20 quando sul nodo c'è anche un altro sensore di temperatura
float potenza(const char* nome);            // W (da Home Assistant)
float energia(const char* nome);            // kWh, il contatore
float corrente(const char* nome);           // A
float tensione(const char* nome);           // V
float batteria(const char* nome);
bool  acceso(const char* nome, int ch = 0);
bool  spento(const char* nome, int ch = 0);
bool  aperto(const char* nome);
bool  chiuso(const char* nome);
bool  movimento(const char* nome);
bool  online(const char* nome);
long  da_quanto(const char* nome);

// motore (nodo passo-passo): posizione 0-100 %
void  muovi(const char* nome, int pct);     // va alla posizione (non rimanda il comando se ci sta già andando)
void  ferma(const char* nome);
float posizione(const char* nome);          // 0-100, NAN se non disponibile
bool  in_movimento(const char* nome);

// stampante 3D
bool  stampa_in_corso(const char* nome);    // sta stampando (anche in pausa)
float stampa_percentuale(const char* nome); // 0-100, NAN se non stampa o non è raggiungibile
float stampa_manca(const char* nome);       // minuti che mancano, NAN se non si sa

// termostato: accendi = automatico, spegni = spento; acceso() dice se il relè sta scaldando (o raffrescando)
void  imposta_soglia(const char* nome, float gradi);   // non rimanda il comando se la soglia è già quella
float soglia(const char* nome);             // °C, NAN se non disponibile

// comandi
void accendi(const char* nome, int ch = 0);
void spegni(const char* nome, int ch = 0);
void commuta(const char* nome, int ch = 0);
void accendi_per(const char* nome, uint32_t secondi, int ch = 0);
void avviso(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void annuncia(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

// tempo e sole
bool ora_valida();
int  ora();
int  minuto();
int  giorno_settimana();
bool alle(int h, int m);
bool tra(int h1, int m1, int h2, int m2);
bool dopo_alba(int min = 0);
bool dopo_tramonto(int min = 0);
bool buio(int min = 0);
bool giorno(int min = 0);
int  minuti_alba();
int  minuti_tramonto();

// eventi (ogni punto del codice ha il suo stato: __COUNTER__ è diverso a ogni uso)
bool auto_edge(int id, bool v);
bool auto_every(int id, uint32_t secondi);
bool auto_changed(int id, float v);
#define quando(c)   auto_edge(__COUNTER__, (c))
#define appena(c)   auto_edge(__COUNTER__, (c))
#define ogni(s)     auto_every(__COUNTER__, (s))
#define cambiato(v) auto_changed(__COUNTER__, (float)(v))

// le tue automazioni (automazioni.cpp)
void automazioni();
