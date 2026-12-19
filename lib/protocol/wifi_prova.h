// Prova di un'altra WiFi senza riavviare né spegnere la rete di configurazione: chi sta configurando resta collegato,
// legge com'è andata e l'indirizzo IP ottenuto. Usata da telecamere, citofono e stampante 3D.
//   wifiProva()      da qualsiasi task: chiede la prova
//   wifiProvaPoll()  da loop(): la esegue. WPE_RIUSCITA: salvare wifiProvaSsid / wifiProvaPass;
//                    WPE_FALLITA: ricollegarsi alla rete di prima (non è cambiato niente)
// Prima della prima prova: WiFi.onEvent(wifiProvaEvento, ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
#pragma once
#include <Arduino.h>
#include <WiFi.h>

#define WIFI_PROVA_MAX_MS     30000
#define WIFI_PROVA_RIPETI_MS  10000

enum WifiProva : uint8_t { WP_NO, WP_CORSO, WP_OK, WP_ERRORE };
enum WifiProvaEsito : uint8_t { WPE_NIENTE, WPE_RIUSCITA, WPE_FALLITA };

inline volatile WifiProva wifiProvaStato = WP_NO;
inline volatile uint8_t wifiProvaFase = 0;       // 0 chiesta, 1 scollegata da quella di prima, 2 in collegamento
inline volatile uint8_t wifiProvaMotivo = 0, wifiProvaRifiuti = 0;   // ultimo motivo del driver, password rifiutate
inline char wifiProvaSsid[33] = "", wifiProvaPass[65] = "";
inline volatile uint32_t wifiProvaDal = 0;

inline const char* wifiProvaStatoNome() {
  static const char* const N[] = {"no", "corso", "ok", "errore"};
  return N[wifiProvaStato];
}

// "password", "assente" (rete non trovata) o "altro"
inline const char* wifiProvaErrore() {
  // un rifiuto della password conta più dell'ultimo motivo (dopo può arrivare "associazione fallita")
  return wifiProvaRifiuti ? "password" : wifiProvaMotivo == WIFI_REASON_NO_AP_FOUND ? "assente" : "altro";
}

// false = ce n'è già una in corso
inline bool wifiProva(const char* s, const char* p) {
  if (wifiProvaStato == WP_CORSO) return false;
  strlcpy(wifiProvaSsid, s, sizeof(wifiProvaSsid));
  strlcpy(wifiProvaPass, p, sizeof(wifiProvaPass));
  wifiProvaMotivo = 0;
  wifiProvaRifiuti = 0;
  wifiProvaFase = 0;
  wifiProvaDal = millis();
  wifiProvaStato = WP_CORSO;
  return true;
}

// Evento del driver (altro task): perché il collegamento in prova non riesce
inline void wifiProvaEvento(arduino_event_id_t, arduino_event_info_t info) {
  uint8_t m = info.wifi_sta_disconnected.reason;
  if (wifiProvaStato != WP_CORSO || wifiProvaFase < 2) return;
  if (m == WIFI_REASON_ASSOC_LEAVE || m == 36) return;   // disconnessione chiesta da noi (36 = STA_LEAVING)
  wifiProvaMotivo = m;
  if (m == WIFI_REASON_AUTH_FAIL || m == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || m == WIFI_REASON_HANDSHAKE_TIMEOUT)
    wifiProvaRifiuti = wifiProvaRifiuti + 1;
}

inline WifiProvaEsito wifiProvaPoll() {
  static uint32_t ripeti = 0;
  if (wifiProvaStato != WP_CORSO) return WPE_NIENTE;
  uint32_t passati = millis() - wifiProvaDal;
  if (wifiProvaFase == 0) {
    if (passati < 300) return WPE_NIENTE;   // la risposta alla pagina fa in tempo a partire
    WiFi.disconnect();
    wifiProvaFase = 1;
    return WPE_NIENTE;
  }
  if (wifiProvaFase == 1) {
    if (passati < 600) return WPE_NIENTE;
    wifiProvaFase = 2;
    WiFi.begin(wifiProvaSsid, wifiProvaPass);
    wifiProvaDal = ripeti = millis();
    return WPE_NIENTE;
  }
  if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == wifiProvaSsid && (uint32_t)WiFi.localIP()) {
    wifiProvaStato = WP_OK;
    return WPE_RIUSCITA;
  }
  if (wifiProvaRifiuti >= 3 || passati > WIFI_PROVA_MAX_MS) {
    WiFi.disconnect();   // fermo: i tentativi cambiano canale e disturbano chi è collegato per configurare
    wifiProvaStato = WP_ERRORE;
    return WPE_FALLITA;
  }
  if (millis() - ripeti > WIFI_PROVA_RIPETI_MS) {
    ripeti = millis();
    WiFi.disconnect();
    delay(100);
    WiFi.begin(wifiProvaSsid, wifiProvaPass);
  }
  return WPE_NIENTE;
}
