// WiFi: collegamento alla rete di casa (salvata in NVS) e rete di configurazione.
//
// - Nessuna rete salvata: si accende la rete "Stampante-3D-xxxx" APERTA; dalla pagina
//   (http://192.168.4.1) si sceglie la WiFi di casa. Senza password perché la S2 Mini non ha una
//   seriale per leggerla (la sua USB va alla stampante) e la rete resta accesa solo finché
//   non è configurata.
// - Rete salvata ma irraggiungibile per 1 minuto: si accende la stessa rete di configurazione, con
//   password = quella della WiFi di casa (chi la conosce può rimediare; gli altri no).
//   Intanto si riprova la WiFi di casa ogni 2 minuti; 2 minuti dopo il collegamento si spegne.
// - Cambio di WiFi: si prova senza spegnere la rete di configurazione e si salva solo se va (wifi_prova.h).
// - Indirizzi: http://stampante-3d.local, http://stampante-3d-xxxx.local (quello dell'etichetta) e, se scelto,
//   http://<nome>.local (annuncio.h)
#pragma once
#include <Arduino.h>

#define RETE_NOME_MDNS "stampante-3d"

void reteAvvia();
void retePoll();
bool reteCollegata();
bool reteConfigurazioneAccesa();
String reteSsid();
String reteApSsid();
// Salva la WiFi di casa senza provarla (per un'altra casa) e tenta di collegarsi
void reteImposta(const String &ssid, const String &pass);
// La prova e la salva solo se ci si collega; false = prova già in corso
bool reteCambia(const String &ssid, const String &pass);
void reteNome(const String &nome);   // nome scelto, già ripulito ("" = nessuno)
