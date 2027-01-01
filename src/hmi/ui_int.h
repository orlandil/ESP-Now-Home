// HMI — parti dell'interfaccia condivise fra ui.cpp (home, riposo, calendario, foto, impostazioni) e le schermate
// negli altri file (dettaglio.cpp: scheda a tutta pagina di un dispositivo). Tutto gira nel task di loop().
#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include <functional>
#include <string>
#include <vector>

// ---- colori (come la pagina web: blu petrolio, arancione = acceso) ----
#define C_SFONDO   0x0F1A1C
#define C_SCHEDA   0x1C2B2E
#define C_SCHEDA2  0x26393D
#define C_TESTO    0xE8F0F0
#define C_TENUE    0x8FA5A8
#define C_BLU      0x3FB8C1
#define C_PETROLIO 0x0E7C86
#define C_ACCESO   0xF28C28
#define C_ERRORE   0xE5534B

extern lv_obj_t* scrHome;

lv_obj_t* etichetta(lv_obj_t* p, const char* t, int px, uint32_t col = C_TESTO);
lv_obj_t* icona(lv_obj_t* p, const char* ic, int px, uint32_t col = C_TESTO);
lv_obj_t* contenitore(lv_obj_t* p);                       // trasparente, senza bordi né scorrimento
lv_obj_t* scheda(lv_obj_t* p, uint32_t col = C_SCHEDA);   // riquadro arrotondato
lv_obj_t* schermata();
lv_obj_t* bottone(lv_obj_t* p, const char* t, lv_event_cb_t cb, void* ud = nullptr, int px = 20);
lv_obj_t* intestazione(lv_obj_t* s, const char* titolo, lv_event_cb_t indietro);  // "<" e titolo; ritorna il titolo
String gradi(float v, int dec = 1);                       // "21.4°" o "--"
std::string testoStampa(const struct Nodo& n);             // stampante 3D: "Stampa in corso", "In pausa", "Pronta"...
std::string durataTesto(int secondi);                      // "2 h 13 min", "45 min", "30 s"
float tempDi(uint16_t id);                                // temperatura di un nodo (0xFFFF = sensore del pannello)
float umidDi(uint16_t id);
struct InfoMisura { const char* chiave; const char* ic; const char* nome; };   // "press", icona, "Pressione"
const std::vector<InfoMisura>& misureNote();               // tutte le misure conosciute (dettaglio.cpp)
String valoreMisura(const std::string& k, float v);       // "1013.2 hPa", "21.4°"
void mostraAvviso(const char* t, bool errore);
void apriFoto(const std::string& url, const std::string& titolo, uint32_t durataMs, uint16_t citofono = 0);
void premuto(lv_obj_t* o);                                // si scurisce mentre lo si preme (senza cambiare colore)

// Relè appena toccato: il nuovo stato si vede subito e resta fermo per 1,5 s qualunque cosa arrivi; poi si mostra
// lo stato vero appena coincide, al più tardi dopo 4 s. Un secondo tocco entro 0,4 s è un rimbalzo del touch.
struct Attesa { int8_t v = -1; uint32_t da = 0, tocco = 0, chiesto = 0; };   // chiesto: domanda "Spegnere?" in corso
bool attesaTocco(Attesa& a);                              // false = rimbalzo: il tocco si ignora
// relè con "Chiedi conferma": il primo tocco (false) fa la domanda per 4 s, il secondo (true) fa partire il comando
bool attesaConferma(Attesa& a, bool serve);
const char* attesaTesto(const Attesa& a, bool acceso);   // "Acceso", "Spento" o la domanda "Spegnere?", "Accendere?"
void attesaVia(Attesa& a, bool on);                       // comando mandato: on si mostra subito
bool attesaStato(Attesa& a, bool reale);                  // stato da mostrare
bool attesaRivedi(const Attesa& a);                       // passato il tempo fermo: va ridisegnato

// ---- finestre sopra lo schermo (dettaglio.cpp) ----
// testo con la tastiera: fatto() riceve il testo confermato; proposte = scelte rapide (es. le stanze esistenti)
void chiediTesto(const char* titolo, const std::string& valore, int maxLen, std::function<void(const std::string&)> fatto,
                 const std::vector<std::string>& proposte = {});
// PIN dell'ESP rete prima delle modifiche importanti (rimuovere, abbinare, taratura...): ok() solo se giusto
void chiediPin(const char* perche, std::function<void()> ok);
// solo cifre, nascoste (nuovo PIN): fatto() riceve quello che è stato scritto
void chiediNumero(const char* titolo, std::function<void(const std::string&)> fatto);

// ---- impostazioni dell'ESP rete sul pannello (sistema.cpp), dentro la schermata Impostazioni di ui.cpp ----
lv_obj_t* sezione(lv_obj_t* p, const char* titolo);      // riquadro con titolo (ui.cpp)
void sistemaCasa(lv_obj_t* c);          // Casa (sola lettura)
void sistemaPin(lv_obj_t* c);           // "Cambia il PIN" dell'ESP rete
void sistemaCollegamenti(lv_obj_t* c);  // Alexa, MQTT
void sistemaVentola(lv_obj_t* c);       // ventola dell'ESP rete
void sistemaAlimentazione(lv_obj_t* c); // avviso di blackout (manca la corrente?)
void sistemaStato(lv_obj_t* c);         // stato dell'ESP rete e della microSD
void sistemaApri();                     // all'apertura delle impostazioni
void sistemaPoll(bool aperte);          // ogni giro di loop()

// ---- liste di Alexa (liste.cpp) ----
void listeRiquadro(lv_obj_t* p);                 // riquadro della spesa nella home (quinta scheda fissa)
void sveglieRiquadro(lv_obj_t* p);               // timer, sveglie e promemoria degli Echo (quarta scheda fissa)
void listeApri(int lista, lv_obj_t* ritorno);    // lista -1 = quella di prima; ritorno = schermata del "<"
void listePoll();

// ---- Impostazioni > Diagnosi (diagnosi.cpp): rapporto di un dispositivo, come nella pagina ----
void sistemaDiagnosi(lv_obj_t* c);      // contenuto del gruppo
void diagnosiApri();                    // gruppo aperto: menu dei dispositivi e, se già scelto, nuova domanda
void diagnosiPoll(bool aperta);

// ---- ordine di stanze e dispositivi (ordine.cpp) ----
void ordineApri();           // dalle impostazioni (gruppo Schermo)
void ordinePoll();
void impRiapri(int gruppo);  // torna alle impostazioni sul gruppo (ui.cpp)
enum { GRUPPO_RETE = 2, GRUPPO_COLLEGAMENTI = 3, GRUPPO_SISTEMA = 4 };   // come G_RETE... di ui.cpp
void uiApriWifi();           // elenco delle reti WiFi (ui.cpp)
void uiVaiHome();

// ---- configurazione dal telefono ed etichetta (telefono.cpp, la parte di rete è configura.cpp) ----
void telefonoApri(bool primaVolta);   // due QR: rete del pannello e pagina; primaVolta = c'è "Configura qui sul pannello"
void etichettaPannelloApri();         // QR che apre l'etichetta da stampare
void telefonoPoll();

// ---- informazione a scelta della schermata di riposo (info.cpp) ----
struct InfoScelta { std::string chiave, nome; };          // "12/press", "Soggiorno: Pressione"
std::vector<InfoScelta> infoScelte();                     // voci del menu delle impostazioni
bool infoTesto(const String& scelta, String& grande, String& piccola);   // false = niente da mostrare adesso

// ---- scheda di dettaglio di un dispositivo (dettaglio.cpp) ----
void dettaglioApri(uint16_t id, lv_obj_t* ritorno = nullptr);   // ritorno = schermata del "<" (nullptr = home)
void dettaglioChiudi();      // torna indietro se era aperta
bool dettaglioAttivo();      // è la schermata visibile
void dettaglioAggiorna();    // i dispositivi sono cambiati
void dettaglioPoll();        // ogni giro di loop()

// ---- gruppo: più dispositivi in una scheda sola (gruppo.cpp) ----
void gruppoApri(uint8_t id);
void gruppoChiudi();         // torna alla home se era aperta
bool gruppoAttivo();
bool gruppoAperto();         // anche con il dettaglio di un suo componente sopra
void gruppoAggiorna();       // i dispositivi o i gruppi sono cambiati
void gruppoPoll();
std::string gruppoTesto(const struct Gruppo& g, bool* allarme, bool* online);   // riga della tessera sulla home
const char* testoBin(const struct Nodo& n, bool* allarme = nullptr);            // PIR e contatti: "Aperto", "OK", "Allarme"...

// ---- "Aggiungi dispositivo" (abbina.cpp) ----
void abbinaApri();           // chiede il PIN, apre la ricerca dell'ESP rete
bool abbinaAttivo();
void abbinaPoll();

// ---- dispositivi Tuya: accesso con il QR dell'app Smart Life e aggiunta (tuya.cpp) ----
void sistemaTuya(lv_obj_t* c);   // sezione in Collegamenti
void tuyaApri();
void tuyaPoll();

// ---- storico della microSD dell'ESP rete (storico.cpp) ----
void graficiApri(uint16_t id);  // grafici delle misure di un dispositivo (24 ore, 7 giorni, 30 giorni, anno)
void eventiApri(uint16_t id);   // eventi del mese (id 0 = di tutti i dispositivi)
bool storicoAttivo();           // una delle due schermate è quella visibile
void storicoChiudi();           // torna alla home (schermata di riposo)
void storicoPoll();
