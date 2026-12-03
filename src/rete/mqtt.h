// ESP rete — MQTT (facoltativo, spento di serie): stati e comandi dei dispositivi per Home Assistant, Node-RED,
// openHAB, ioBroker... Con MQTT spento non apre collegamenti e non lavora.
//
// Client: esp-mqtt di Espressif (compreso nel framework), MQTT 3.1.1 su TCP, nel suo task; i comandi ricevuti
// passano al task di loop() da una coda, come quelli del WebSocket. Le pubblicazioni vanno in una coda e le spedisce
// un piccolo task (mqttTx): loop() non aspetta mai la rete.
// Impostazioni in NVS (namespace "mqtt"): on, host, port, user, pass, prefix, disc. Pagina: Impostazioni -> Collegamenti -> MQTT.
// WebSocket: comando {"cmd":"mqtt","on":true,"host":"..","port":1883,"user":"..","pass":"..","prefix":"enh","disc":true}
// ("pass" assente = resta quella salvata), evento {"evt":"mqtt","mqtt":{...}} (anche nello snapshot).
//
// Argomenti (P = prefisso, di serie "enh"; <id> = numero del dispositivo sulla pagina):
//   P/status                 "online" / "offline" (testamento: offline se l'ESP rete sparisce)       conservato
//   P/<id>/state             stato in JSON (solo i campi che il dispositivo ha):                      conservato
//                            {"name","room","type","on":[true,false],"temp","hum","press","lux","co2","sound",
//                             "soundPeak","gas","temp2","batt" (V),"lowBatt","active" (PIR movimento / contatto
//                             aperto / telecamera movimento),"pos","moving" (0 fermo, 1 apre, 2 chiude),
//                             "thermo":{"on","mode","cool","temp","set","hyst"},"rssi"}
//   P/<id>/avail             "online" / "offline"                                                     conservato
//   P/<id>/set/relay<N>      relè, canale N da 1: ON | OFF | TOGGLE (anche 1 / 0 / true / false)
//   P/<id>/set/position      motore: 0-100 (%)
//   P/<id>/set/cover         motore: OPEN | CLOSE | STOP
//   P/<id>/set/mode          termostato: off | auto | on (e heat / cool = auto, come li manda Home Assistant)
//   P/<id>/set/setpoint      termostato: soglia in °C (es. 21.5)
//   P/bridge/state           ESP rete ogni 60 s: {"chipTemp","fan","uptime"}
// Discovery di Home Assistant (facoltativa, di serie accesa): homeassistant/<componente>/enh_<MAC>/<oggetto>/config,
// conservati; i dispositivi compaiono da soli in HA (relè = switch, motore = cover, termostato = climate, sensori,
// PIR/contatti/telecamere = binary_sensor, batteria, segnale). Un dispositivo rimosso dalla pagina sparisce anche da HA.
// Dopo un riavvio di HA ("homeassistant/status" = "online") si ripubblica tutto.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

void mqttBegin();
void mqttPoll();                  // task di loop: comandi ricevuti, pubblicazioni
void mqttNodeChanged(int i);      // da uiNodeChanged (web.cpp)
void mqttNodeRemoved(uint16_t id);
// false + messaggio per l'utente in err se i valori non vanno
bool mqttSet(bool on, const char* host, int port, const char* user, const char* pass, const char* prefix, bool disc,
             const char** err);
void mqttJson(JsonObject o);      // per la pagina (senza la password)
void mqttPrintStatus();           // console
void uiMqtt();                    // in web.cpp
