// Notifiche dell'iPhone sul pannello, come uno smartwatch: Apple Notification Center Service (ANCS) via Bluetooth LE.
// Il pannello si annuncia come accessorio ("ESP-NOW Home XXXX", con la richiesta del servizio ANCS): sull'iPhone si
// abbina da Impostazioni -> Bluetooth una volta sola (poi si ricollega da solo) e si consente "Condividi notifiche".
// L'iPhone manda ogni notifica nuova, cambiata o tolta (Notification Source); il pannello ne chiede app, titolo e
// testo (Control Point -> Data Source). Azioni: positiva (rispondi a una chiamata) e negativa (rifiuta o cancella).
// Una risposta scritta non c'è: Apple la concede solo all'Apple Watch.
// Acceso da NVS "hmi"/"ancs" (spento di serie). La pila Bluetooth (NimBLE) gira in un suo task: i dati passano da
// una coda e da un mutex, e lista e interfaccia si aggiornano solo in ancsPoll(), dal loop().
#pragma once
#include <Arduino.h>
#include <string>
#include <vector>

struct NotificaIos {
  uint32_t uid;
  uint8_t cat;            // 0 altro, 1 chiamata in arrivo, 2 chiamata persa, 3 segreteria, 4 social (WhatsApp...), 5 calendario, 6 email...
  bool pos, neg;          // azioni possibili (positiva: rispondi; negativa: rifiuta / cancella)
  bool pronta;            // app, titolo e testo arrivati
  std::string app, titolo, testo;   // app = nome leggibile ("WhatsApp") o l'identificativo
  uint32_t quando;        // millis() d'arrivo
  bool remota = false;    // arrivata dall'ESP rete (il telefono è abbinato a un altro pannello, il "ponte")
  bool inviata = false;   // sul ponte: già girata all'ESP rete
  bool vecchia = false;   // c'era già sul telefono quando si è collegato: non si mostra e non si gira
};

bool ancsPartira();                  // si accende a questo avvio? (anche schermo.cpp, prima: buffer più bassi)
void ancsBegin();                    // dopo reteBegin(): se acceso, parte il Bluetooth
void ancsPoll();                     // dal loop()
void ancsStatoARete();               // ESP rete appena raggiunta: ridirle com'è il Bluetooth (dev_bt)
bool ancsAcceso();
void ancsAccendi(bool on);           // salva in NVS; spegnere richiede un riavvio (la pila non si ferma bene)
int ancsLivello();                   // icona: 0 spento, 1 in attesa del telefono, 2 collegato con le notifiche
const char* ancsStato();             // "spento", "in attesa dell'iPhone", "abbinamento...", "collegato"
const char* ancsNome();              // nome Bluetooth del pannello
const std::vector<NotificaIos>& ancsNotifiche();   // dalla più vecchia, solo quelle pronte in cima alla lista
extern uint32_t verAncs;             // cresce a ogni cambio della lista
bool ancsAzione(uint32_t uid, bool positiva);
String ancsRegistro();
void ancsMemoria(uint32_t& fallite, uint32_t& ultimaB, uint32_t& ultimaCaps, uint32_t& minimoAt);   // diagnostica RAM interna               // ultime righe di diagnostica (GET /api/ancs)

// Ponte: il pannello abbinato gira all'ESP rete ogni notifica pronta ({"cmd":"notifica"}) e quelle tolte
// ({"cmd":"notifica_via"}); gli altri pannelli le ricevono (rete.cpp) e i loro tasti tornano al ponte.
void ancsRemota(uint32_t uid, uint8_t cat, bool pos, bool neg, const char* app, const char* titolo, const char* testo);
void ancsRemotaVia(uint32_t uid);    // 0 = tutte (telefono scollegato dal ponte)
void ancsAzioneDaRete(uint32_t uid, bool positiva);
void ancsReteCollegata();            // accesso all'ESP rete riuscito: il ponte si fa riconoscere ({"cmd":"notifica_ponte"})   // tasto premuto altrove: solo sul ponte

void notifichePoll();                // notifiche.cpp: riquadro in cima allo schermo con l'ultima notifica
