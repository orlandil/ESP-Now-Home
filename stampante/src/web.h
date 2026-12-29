// Pagina web, WebSocket e aggiornamento del firmware.
//
// HTTP:  GET /              la pagina
//        GET /api/stato     lo stato in JSON (come l'evento "stato")
//        POST /api/ota      il .bin nel corpo: controllato e installato, poi riavvio
//        POST /api/carica   un file G-code (multipart) sulla microSD; sostituisce quello con lo stesso nome
//        GET /api/scarica?p=nome.gcode | parametri/<copia>.txt
// WebSocket /ws, messaggi JSON:
//   dalla pagina:  {"cmd":"gcode","g":"M105"}  {"cmd":"vel","v":110}  {"cmd":"flusso","v":95}
//                  {"cmd":"stampa","n":"cubo.gcode"}  {"cmd":"pausa"}  {"cmd":"riprendi"}  {"cmd":"ferma"}
//                  {"cmd":"emergenza"}  {"cmd":"elimina","n":"..."}  {"cmd":"file"}
//                  {"cmd":"parametri"} (legge M503)  {"cmd":"parametri_salva","g":["M92 X80 ...",...]} (poi M500)
//                  {"cmd":"prova_checksum"} (la prossima riga del file con il checksum sbagliato: prova del Resend)
//                  {"cmd":"parametri_annulla"} (M501)  {"cmd":"wifi","ssid":"...","pass":"..."}  {"cmd":"scan"}
//                  {"cmd":"fabbrica"} (impostazioni di fabbrica e riavvio)
//   alla pagina:   {"evt":"stato",...,"stampa":{fase,file,letti,tot,secondi,manca,...},"sd":{...}} ogni secondo
//                  {"evt":"console","righe":[[n,">","M105"],...]}  {"evt":"file","file":[[nome,byte,data],...]}
//                  {"evt":"parametri","testo":"<risposta di M503>","copia":"/parametri/..."}
//                  {"evt":"reti","reti":[["nome",rssi,protetta],...]}, {"evt":"msg","testo":"..."}
#pragma once
#include <Arduino.h>

// Marca che il firmware cerca in un .bin prima di installarlo: resta nel file perché è usata.
#define FW_MARCA "STAMPANTE-USB-FW1"
#define FW_VERSIONE "0.18"
const char *webMotivoAvvio();

void webAvvia();
void webPoll();
bool webFabbrica();     // cancella le impostazioni della S2 (non la microSD né i parametri della stampante); poi serve un riavvio
bool webOtaInCorso();   // sta arrivando un aggiornamento: non parlare con la stampante
