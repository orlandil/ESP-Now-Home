// ESP rete — liste di Alexa (spesa, cose da fare e quelle create da te), lette e modificate come fa l'app Alexa,
// senza Home Assistant.
//
// Amazon non ha più un accesso ufficiale alle liste (estate 2024): si fa come l'app Alexa per iPhone, lo stesso modo di
// Home Assistant (librerie aioamazondevices e pyalexatodo, Apache 2.0). Può smettere di funzionare se Amazon cambia.
//   1. Collega: l'ESP rete prepara l'indirizzo di accesso (amazon.com, PKCE S256, client "device:" + hex(seriale +
//      "#A2IVLV5VM2W81")). Si apre nel browser e si entra come sempre (la password non passa dall'ESP rete); alla fine
//      Amazon mostra "pagina non trovata" su www.amazon.com/ap/maplanding?...openid.oa2.authorization_code=...: la pagina
//      prende il codice dall'indirizzo incollato e lo manda (liste_codice).
//   2. POST api.amazon.com/auth/register -> refresh_token (NVS "liste", con il seriale). Amazon vede un dispositivo in
//      più ("ESP-NOW Home"): togliendolo da Il mio account -> Dispositivi le liste si scollegano.
//   3. Cookie del sito: POST api.amazon.com/auth/token (requested_token_type=auth_cookies), rifatti ogni 12 ore o dopo
//      un 401/403; il sito del conto (amazon.it...) da alexa.amazon.com/api/welcome; cookie "csrf" da
//      alexa.amazon.<sito>/api/language, rimandato come intestazione "csrf".
//   4. POST www.amazon.<sito>/alexashoppinglists/api/v2/lists/fetch (le liste), .../lists/<id>/items/fetch (le voci);
//      aggiungi POST .../items, spunta PUT .../items/<id>?version=N, togli DELETE .../items/<id>?version=N.
// Amazon risponde spesso 503 (anti-robot): si riprova dopo 2 e 5 s. Tutto in un task a bassa priorità, con il turno
// HTTPS (tls_turno.h), una lettura ogni 10 minuti e una pausa fra le richieste: le liste non cambiano in fretta.
// Le modifiche dalla pagina e dai pannelli si vedono subito e vanno ad Amazon in coda; restano in attesa finché una
// lettura non mostra il risultato su Amazon, altrimenti si ritentano (dopo 20 e 40 s, rileggendo prima per non fare
// doppioni). Dopo 3 tentativi tornano come su Amazon, con un avviso.
//
// WebSocket: evento {"evt":"liste","liste":{...}} (anche nella fotografia iniziale, vedi listeJson); comandi
// liste_collega, liste_codice {codice}, liste_scollega, liste_aggiorna, liste_aggiungi {l, n}, liste_spunta {l, id, f},
// liste_togli {l, id} (l = posizione della lista in "liste", 0 = la prima).
//
// Con lo stesso accesso, due cose in più, ognuna accesa a parte (spente di serie: liste_opzioni {ann, sv, echi}):
//   annunci: annuncia("testo") nelle automazioni e nelle regole fa parlare gli Echo scelti (nessuno scelto = tutti):
//     POST alexa.amazon.<sito>/api/behaviors/preview con una sequenza "AlexaAnnouncement", come le routine dell'app;
//     servono il customerId (api/users/me, NVS "cli") e gli Echo (api/devices-v2/device, riletti ogni 6 ore).
//     Prova dalla pagina: liste_annuncio {x}.
//   sveglie: timer, sveglie e promemoria degli Echo (api/notifications, una lettura al minuto) per pagina e pannelli:
//     timer tutti, sveglie e promemoria delle prossime 24 ore.
// In listeJson: annunci{on, errore, fa}, sveglie{on, v[{t: T/A/R, e: Echo, n: etichetta, q: epoch s | p: s in pausa}]},
// echo[{s: seriale, n: nome, off, a: scelto}].
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define LISTE_MAX      8     // liste tenute
#define LISTE_MAX_VOCI 150   // voci in tutto

void listeBegin();
void listePoll();                 // dal loop: avvisa pagina e pannelli, scrive nello storico
void listeJson(JsonObject o);     // collegate, sito, fase ("collega" con url, "registra"), errore, fa (s),
                                  // liste[{tipo ("SHOP", "TODO", "CUSTOM"), nome, voci[{id, n, f, a}]}]
                                  // a: 1 = modifica non ancora confermata da Amazon, 2 = da togliere (barrata)
bool listeComando(const char* cmd, JsonObjectConst d, String& risposta);   // false = errore in risposta
// Annuncio sugli Echo scelti (automazioni: annuncia()); false = annunci spenti, liste non collegate o coda piena.
bool echoAnnuncia(const char* testo);
