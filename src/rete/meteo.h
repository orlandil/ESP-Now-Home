// ESP rete — previsioni del tempo da Open-Meteo (https://open-meteo.com: gratis, senza account né chiave).
//
// Con il WiFi di casa, l'ora valida e la posizione della casa (Impostazioni → Generali → Casa) un task a parte
// scarica in HTTPS (certificati già nelle librerie) il tempo attuale e i prossimi 3 giorni: ogni ora, subito
// all'avvio e quando cambia la posizione; se non riesce riprova dopo 5 minuti, tenendo gli ultimi dati.
// Le condizioni hanno i nomi di Home Assistant (sunny, partlycloudy, rainy...): i pannelli HMI usano le stesse icone.
// Per ogni giorno anche pioggia in mm, vento massimo, UV, alba e tramonto e le 24 ore (temperatura, condizione,
// probabilità e mm di pioggia, vento): il dettaglio che si apre toccando un giorno sulla pagina e sui pannelli.
// Evento WebSocket "meteo" (anche nella fotografia iniziale), comando console "meteo [aggiorna]".
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

void meteoBegin();
void meteoPoll();              // dal loop: avvisa pagina e HMI quando arrivano dati nuovi
void meteoAggiorna();          // scarica adesso (es. posizione cambiata)
bool meteoPronto();            // ci sono dati (anche vecchi)
void meteoJson(JsonObject o);  // ok, ora, errore, attuale{temp,cond,codice}, giorni[{data,cond,min,max,pioggia,mm,vento,uv,
                               // alba,tramonto,ore[[temp,cond,prob,mm,vento] x 24]}], testo
void meteoPrint();             // per la console
bool meteoOpzioni(JsonObjectConst d);   // {aria, allerte, regione}: aria e pollini, allerte MeteoAlarm (spenti di serie)
// In meteoJson anche: opz{aria, allerte, regione}, aria{aqi, pm25, pm10, pollini[[nome, granuli/m³]]},
// allerte[{l: 2 gialla 3 arancione 4 rossa, t: tipo, da, a: epoch}], allerteErr
