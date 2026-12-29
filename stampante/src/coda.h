// Coda di stampa: più vassoi (o più file) uno dopo l'altro, con il piatto liberato a mano fra uno e l'altro.
//
// Un file chiesto mentre la stampante è occupata (dalla pagina, dallo slicer con "Carica e stampa") va in coda.
// Finita una stampa il prossimo NON parte da solo: la stampante non sa se il piatto è vuoto. Si aspetta
// "Piatto libero" (comando "avanti" dalla pagina, CMD_PAUSE 2 da ESP-NOW Home), poi parte con il suo
// riscaldamento e livellamento come una stampa normale. Dopo uno stop o un errore la coda resta: si riparte
// con "Piatto libero" o si tolgono i file. La coda è salvata nella NVS ("coda"/"file") e resta dopo un riavvio.
#pragma once
#include <Arduino.h>

#define CODA_MAX 8

struct VoceCoda { String nome; bool livella; };

String codaAggiungi(const String &nome, bool livella);   // "" = aggiunto, altrimenti il motivo
void codaTogli(int i);
void codaTogliFile(const String &nome);                  // file cancellato dalla microSD
void codaRinomina(const String &da, const String &a);     // file rinominato
int codaQuanti();
const VoceCoda &codaVoce(int i);
String codaAvanti();                                      // piatto libero: parte il primo ("" = partito)
void codaAvvia();
