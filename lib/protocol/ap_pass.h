// Password della rete di configurazione (ESP rete, telecamera): casuale, creata la prima volta e salvata in NVS.
// Non è ricavata dal MAC: il MAC lo trasmette la rete stessa e il codice è pubblico, chiunque potrebbe calcolarla.
// Si legge sul monitor seriale (a ogni avvio) e nella pagina dopo il PIN o la chiave: va scritta su un'etichetta.
// Va chiamata dopo WiFi.mode(): con la radio accesa esp_random() è un generatore hardware vero.
#pragma once
#include <Arduino.h>
#include <Preferences.h>

inline String apPassword(const char* ns) {
  static String cache;
  if (cache.length()) return cache;
  Preferences p;
  p.begin(ns, false);
  cache = p.getString("appass", "");
  if (cache.length() < 8) {
    // 12 caratteri senza quelli che si confondono (0/o, 1/l/i), a gruppi di 4: facile da scrivere sul telefono
    static const char ALF[] = "abcdefghjkmnpqrstuvwxyz23456789";
    char s[15];
    int n = 0;
    for (int k = 0; k < 12; k++) {
      if (k && k % 4 == 0) s[n++] = '-';
      s[n++] = ALF[esp_random() % (sizeof(ALF) - 1)];
    }
    s[n] = 0;
    cache = s;
    p.putString("appass", cache);
  }
  p.end();
  return cache;
}
