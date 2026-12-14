// ESP rete — bot Telegram (facoltativo, spento di serie): notifiche sul telefono anche con la pagina chiusa e da
// fuori casa, comandi semplici dalla chat. Nessuna porta aperta e nessun server: è l'ESP rete che chiama
// api.telegram.org (HTTPS, certificati del bundle del framework).
//
// Preparazione: su Telegram si scrive a @BotFather, /newbot, nome e nome utente del bot -> token. Il token va nella
// pagina (Impostazioni -> Collegamenti -> Telegram). Poi "Collega una chat" (5 minuti) e si scrive /start al bot dal
// telefono: quella chat viene autorizzata (al massimo 4, anche gruppi). Le altre chat ricevono solo un rifiuto.
//
// Notifiche (scelte dalla pagina): citofono (con la foto della telecamera), avvisi delle automazioni, errori,
// batteria scarica, avvio dell'ESP rete, dispositivi offline/online, movimento, porte e finestre.
// Comandi: /stato, /accendi <nome>, /spegni <nome>, /apri <nome>, /chiudi <nome>, /foto <nome>, /aiuto.
//
// Il task "telegram" (core 0) tiene una sola connessione aperta: manda quello che c'è in coda e chiede i messaggi
// nuovi (getUpdates con attesa di 2 s), quindi una notifica parte entro ~2 s. I comandi arrivati passano a loop() da
// una coda, come quelli del WebSocket.
// Impostazioni in NVS (namespace "tg"): on, token, notif, chats. Il token non torna mai alla pagina (hasToken).
// WebSocket: telegram {"on","token" (assente = resta),"notif"}, telegram_link, telegram_link_stop,
// telegram_forget {"chat"}, telegram_test; evento {"evt":"telegram","telegram":{...}} (anche nello snapshot).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

enum TgNotifica : uint16_t {
  TN_CITOFONO = 0x01,
  TN_AVVISI     = 0x02,   // avviso() delle automazioni
  TN_ERRORI     = 0x04,   // dispositivo che non risponde, automazioni ferme
  TN_BATTERIA   = 0x08,
  TN_AVVIO      = 0x10,   // l'ESP rete si è riaccesa (per esempio dopo un'interruzione di corrente)
  TN_RETE       = 0x20,   // dispositivi offline / di nuovo online
  TN_MOVIMENTO  = 0x40,   // PIR e telecamere
  TN_PORTE      = 0x80,   // contatti aperti / chiusi
  TN_STAMPA     = 0x100,  // stampante 3D: iniziata, finita, fermata (gli errori vanno con TN_ERRORI)
};
#define TN_PREDEFINITE (TN_CITOFONO | TN_AVVISI | TN_ERRORI | TN_BATTERIA | TN_AVVIO | TN_STAMPA)

void telegramBegin();
void telegramPoll();      // task di loop: comandi ricevuti, chat da collegare, stato per la pagina
// nuovo evento dello storico (storico.cpp): tipo come nel CSV ("avviso", "offline"...)
void telegramEvento(const char* tipo, uint16_t id, const char* nome, const char* testo);
void telegramRing(int i); // hanno suonato al citofono i (core.cpp)
// token nullptr = resta quello salvato; false + messaggio per l'utente in err se non va
bool telegramSet(bool on, const char* token, uint16_t notif, const char** err);
void telegramLink();      // 5 minuti per collegare una chat
void telegramLinkStop();
bool telegramForget(int64_t chat);
void telegramTest();      // messaggio di prova a tutte le chat
void telegramJson(JsonObject o);
void uiTelegram();        // in web.cpp
