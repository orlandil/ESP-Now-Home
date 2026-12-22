// I dispositivi con una pagina web (telecamere, citofono, stampante 3D, pannelli, ESP rete) si fanno trovare nella
// rete di casa, anche da chi non ha ESP-NOW Home: li cerca il programma in finder/ (PC Windows, Mac, Linux).
//   - mDNS: servizio "_esp-now-home._tcp" sulla porta 80 (TXT tipo=...)
//   - HTTP: GET /enh.json, senza chiave né PIN: solo che cos'è il dispositivo, mai password o chiavi
// Tipi: rete, camera, citofono, stampante, hmi (gli stessi ruoli della carta d'identità del firmware).
#pragma once
#include "versione.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <mdns.h>

// nome dato nell'ESP rete (arriva con dev_status); vuoto = dispositivo usato da solo
inline char annuncioNome[48] = "";

// Indirizzi con il nome (solo chi chiama annuncioNomi(): per ora telecamera e citofono):
//   annuncioUnico    nome di base + ultime 4 cifre del MAC, sempre lo stesso: è quello dell'etichetta
//   annuncioScelto   nome scelto da chi la usa ("giardino" -> http://giardino.local), vuoto = nessuno
// Il nome di base (esp-now-home-cam.local) resta: con due telecamere non si sa però quale risponde.
inline char annuncioUnico[40] = "";
inline char annuncioScelto[32] = "";
inline volatile bool annuncioRifai = false;

// "Giardino di casa" -> "giardino-di-casa": minuscole, cifre e trattini. "" = non utilizzabile
inline String annuncioPulisci(const String& nome) {
  static const char* const ACC[] = {"à", "a", "á", "a", "è", "e", "é", "e", "ì", "i", "ò", "o", "ù", "u",
                                    "À", "a", "È", "e", "É", "e", "Ì", "i", "Ò", "o", "Ù", "u"};
  String s = nome, r;
  for (size_t k = 0; k < sizeof(ACC) / sizeof(*ACC); k += 2) s.replace(ACC[k], ACC[k + 1]);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c >= 'A' && c <= 'Z') c += 32;
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) r += c;
    else if (r.length() && !r.endsWith("-")) r += '-';
    if (r.length() >= sizeof(annuncioScelto) - 1) break;
  }
  while (r.endsWith("-")) r.remove(r.length() - 1);
  return r.startsWith("esp-now-home") ? String() : r;   // nomi del sistema: non si prendono
}

inline void annuncioNomi(const char* base, const String& scelto) {
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  snprintf(annuncioUnico, sizeof(annuncioUnico), "%s-%02x%02x", base, m[4], m[5]);
  strlcpy(annuncioScelto, scelto.c_str(), sizeof(annuncioScelto));
}

// Da loop(): pubblica i due nomi quando arriva l'indirizzo IP, quando cambia e quando si sceglie un altro nome
inline void annuncioPoll() {
  static uint32_t ipFatto = 0;
  static char sceltoFatto[sizeof(annuncioScelto)] = "";
  if (!annuncioUnico[0] || WiFi.status() != WL_CONNECTED) return;
  uint32_t ip = (uint32_t)WiFi.localIP();
  if (!ip || (ip == ipFatto && !annuncioRifai)) return;
  annuncioRifai = false;
  mdns_ip_addr_t a = {};
  a.addr.type = ESP_IPADDR_TYPE_V4;
  a.addr.u_addr.ip4.addr = ip;
  auto metti = [&a](const char* n) {
    if (mdns_hostname_exists(n)) mdns_delegate_hostname_set_address(n, &a);
    else mdns_delegate_hostname_add(n, &a);
  };
  if (sceltoFatto[0] && strcmp(sceltoFatto, annuncioScelto)) mdns_delegate_hostname_remove(sceltoFatto);
  metti(annuncioUnico);
  if (annuncioScelto[0]) metti(annuncioScelto);
  strlcpy(sceltoFatto, annuncioScelto, sizeof(sceltoFatto));
  ipFatto = ip;
}

// Dopo MDNS.begin()
inline void annuncioServizi(const char* tipo) {
  MDNS.addService("http", "tcp", 80);
  MDNS.addService("esp-now-home", "tcp", 80);
  MDNS.addServiceTxt("esp-now-home", "tcp", "tipo", tipo);
}

// Risposta di /enh.json. chiusa = la pagina vuole una chiave (telecamera abbinata all'ESP rete: si apre da lì);
// wifi = collegato alla WiFi di casa (false = raggiunto dalla sua rete di configurazione)
inline String annuncioJson(const char* tipo, const char* versione, bool chiusa) {
  JsonDocument d;
  d["enh"] = 1;   // versione di questo formato
  d["tipo"] = tipo;
  d["nome"] = (const char*)(annuncioNome[0] ? annuncioNome : annuncioScelto);
  if (annuncioUnico[0]) d["indirizzo"] = String(annuncioUnico) + ".local";
  d["mac"] = WiFi.macAddress();
  d["versione"] = versione;
  d["rilascio"] = ENH_VERSIONE;              // versione della release (versione.h): per "Aggiorna tutto"
  d["chip"] = CONFIG_IDF_TARGET;            // "esp32", "esp32s3"...: quale .bin gli va bene
  d["chiusa"] = chiusa;
  d["wifi"] = WiFi.status() == WL_CONNECTED;
  String s;
  serializeJson(d, s);
  return s;
}

#if ESP_ARDUINO_VERSION_MAJOR >= 4
#include <esp_app_desc.h>
// Versione = prime 8 cifre dell'impronta del firmware (__DATE__ cambia solo se si ricompila quel file)
inline const char* annuncioVersione() {
  static char sha[9] = "";
  if (!sha[0]) esp_app_get_elf_sha256(sha, sizeof(sha));
  return sha;
}
#endif
