// ESP rete — controllo della memoria.
// RAM interna (quella che serve a WiFi, TCP e task: ~50 KB liberi) e stack dei task. Se la RAM interna scende sotto
// MEM_SOGLIA_KB lo scrive una volta negli eventi dello storico (con chi stava usando più stack), così un problema
// raro lascia una traccia. Console: "memoria". Pagina: Impostazioni → Rete → WiFi (riga "Memoria").
#pragma once
#include <ArduinoJson.h>

void memoriaPoll();
void memoriaJson(JsonObject o);   // heap, heapMin, heapMax, psram, stack {task: byte liberi al minimo}
void memoriaStampa();
// RAM interna libera (KB) se è sotto MEM_AVVISO_KB da almeno un minuto, altrimenti 0: va nel battito "hb" (campo
// "mem") e la pagina e i pannelli mostrano un avviso
uint16_t memoriaBassaKb();
