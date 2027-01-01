// ESP rete — dispositivi Tuya / Smart Life comandati in locale (facoltativo): prese, interruttori, teleruttori.
// Niente cloud e niente Home Assistant: l'ESP rete parla con ogni dispositivo sulla rete di casa (TCP 6668) con il
// protocollo locale Tuya 3.3, 3.4 o 3.5, con la "chiave locale" del dispositivo.
//
// Le chiavi si prendono una volta sola dal cloud Tuya (tuyacloud.cpp): dalla pagina (⚙ → Collegamenti → Tuya) o dal
// pannello si scrive lo User Code dell'app Smart Life, si inquadra il QR con l'app (lo stesso accesso di Home
// Assistant: niente account sviluppatore) e l'ESP rete scarica dispositivi e chiavi. In alternativa
// tools/tuya_chiavi.py le scrive in un file da caricare nella pagina. Cambiano solo se si riabbina il dispositivo
// nell'app. Restano nell'ESP rete (NVS) e non tornano mai alla pagina.
//
// Ogni dispositivo diventa uno o due dispositivi del registro (CAP_WIFI | CAP_TUYA, MAC locale casuale):
//   il suo interruttore (dp switch / switch_1 / switch_led) -> relè a 1 canale
//   le sue misure (potenza, tensione, corrente, temperatura) -> nodo "sensori" "<nome> misure"
// con card sulla pagina e sul pannello, automazioni per nome, storico, Alexa e MQTT (spenti di serie, si accendono
// dalla scheda del dispositivo).
//
// Il task "tuya" (core 0) tiene un collegamento con ogni dispositivo (battito ogni 10 s: i cambi arrivano subito,
// anche quelli fatti dall'app o dal pulsante) e ascolta gli annunci UDP (6666/6667): se il router cambia l'indirizzo
// di un dispositivo, lo ritrova da solo. Passa a loop() stati e risposte con una coda, come ha.cpp.
// WebSocket: tuya_aggiungi {"id","key","name","room","ip","ver","sw","mis":[{"dp","k","e"}]} (k = MeasKind,
// valore Tuya × 10^e = unità di MeasKind; senza "key" si prende tutto dai dispositivi trovati nel cloud),
// tuya_togli {"id"}, tuya_qr {"uc"} (accesso con il QR), tuya_qr_ferma; evento {"evt":"tuya","tuya":{...}} (anche
// nello snapshot, senza le chiavi; "cloud": {"fase":"chiede|qr|scarica|fatto|errore","qr","qrm","sec","fatti","tot",
// "errore","casa","trovati":[{"id","name","cat","sw","mis":[MeasKind],"ip","ver","noKey"}]}).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "protocol.h"

#define TY_MIS      6     // misure per dispositivo
#define TY_TROVATI 32    // dispositivi letti dal cloud

struct __attribute__((packed)) MisTuya { uint8_t dp, kind; int8_t e; };   // valore × 10^e = unità di MeasKind
// dispositivo letto dal cloud (tuyacloud.cpp), con la chiave: resta solo in RAM
struct TyTrovato { char id[26]; char nome[40]; char chiave[17]; char cat[12]; uint8_t sw, nMis; MisTuya mis[TY_MIS]; };

void tuyaBegin();
void tuyaPoll();   // task di loop: stati arrivati, risposte, dispositivi tolti dal registro
// comando per un dispositivo Tuya (core.cpp, sendCmd). false = non collegato o coda piena
bool tuyaComando(int i, uint16_t tag, const CmdPayload& c);
bool tuyaAggiungi(JsonObjectConst d, String& err);
bool tuyaTogli(const char* id, String& err);
void tuyaNodoJson(int i, JsonObject o);   // "tuya": {"id","ver","ip"} del dispositivo
void tuyaJson(JsonObject o);
// visto in rete dai suoi annunci UDP (anche se non è aggiunto)
bool tuyaVisto(const char* id, uint32_t* ip, uint8_t* ver);
void tuyaSalvaUserCode(const char* uc);
void tuyaSalvaEnergia();   // prima di un riavvio voluto: i kWh contati dall'ultimo salvataggio non si perdono
// tuyacloud.cpp
bool tuyaCloudAvvia(const char* userCode, String& err);
void tuyaCloudFerma();
uint32_t tuyaCloudCambi();
const TyTrovato* tuyaTrovato(const char* id);
void tuyaCloudJson(JsonObject o);
// in web.cpp
void uiTuya();
