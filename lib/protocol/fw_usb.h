// Firmware caricato via USB = il nodo si rimette in abbinamento da solo.
// Caricare un firmware con il cavo non cancella la NVS: il nodo teneva il vecchio abbinamento e la ricerca della
// pagina non lo trovava (bisognava premere RST 5 volte). All'avvio si confronta l'impronta del firmware (SHA-256
// dell'ELF, primi 8 byte) con quella salvata: se è cambiata e non è arrivata con l'aggiornamento via radio
// (ota_rx.cpp segna "ota" prima di riavviare), il firmware l'ha caricato qualcuno con il cavo → si dimentica
// l'abbinamento. L'ESP rete lo riconosce dal MAC: nella ricerca compare "già registrato" e tiene nome e stanza.
// La prima volta (impronta mai salvata, firmware di prima) non si fa niente. (ESP-01S: lo stesso in src/esp01s.)
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <esp_app_desc.h>

// Da chiamare una volta all'avvio (non ai risvegli dal deep sleep): true = caricato via USB, dimenticare l'abbinamento
inline bool fwCaricatoViaUsb() {
  const uint8_t* sha = esp_app_get_description()->app_elf_sha256;
  Preferences p;
  if (!p.begin("fwusb", false)) return false;
  uint8_t vecchia[8];
  bool cera = p.getBytes("sha", vecchia, 8) == 8;
  bool daOta = p.getBool("ota", false);
  bool cambiato = !cera || memcmp(vecchia, sha, 8);
  if (cambiato) p.putBytes("sha", sha, 8);
  if (daOta) p.remove("ota");
  p.end();
  return cera && cambiato && !daOta;
}

// ota_rx.cpp, prima di riavviare con il firmware nuovo arrivato via radio
inline void fwArrivatoDaOta() {
  Preferences p;
  if (p.begin("fwusb", false)) {
    p.putBool("ota", true);
    p.end();
  }
}
