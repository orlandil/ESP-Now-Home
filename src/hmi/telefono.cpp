// HMI — schermate con i codici QR (la parte di rete è configura.cpp):
//   "Configura dal telefono": QR della rete di configurazione del pannello e QR della pagina http://192.168.4.1/configura.
//     Al primo avvio è la prima schermata, con "Configura qui sul pannello" per chi preferisce lo schermo. Quando il
//     pannello entra nell'ESP rete torna da sola alla home.
//   "Etichetta del pannello": gli stessi due QR dell'etichetta (rete del pannello, indirizzo del pannello), più
//     "Stampa l'etichetta" = QR che apre /etichetta (con un codice valido 15 minuti) dal telefono o dal computer.
#include <Arduino.h>
#include <WiFi.h>
#include "ui_int.h"
#include "rete.h"
#include "configura.h"
#include "schermo.h"

static lv_obj_t *scr, *titolo, *qr1, *qr2, *cap1, *cap2, *nota, *bQui, *bStampa;
static int modo = -1;              // 0 configura, 1 etichetta del pannello, 2 QR per stamparla
static bool prima = false;
static bool eraCollegato = false;   // già nell'ESP rete all'apertura: si chiude solo dopo una configurazione nuova
static String testo1, testo2;      // contenuto dei QR (si rifanno solo se cambia)

static void apri(int m, bool p);

static void torna(lv_event_t*) {
  if (modo == 2) { apri(1, false); return; }
  configuraForza(false);
  lv_obj_t* s = scr;
  modo = -1;
  if (prima) uiApriWifi();
  else impRiapri(lv_obj_get_user_data(s) ? GRUPPO_SISTEMA : GRUPPO_RETE);
}

static lv_obj_t* creaQr(int x) {
  lv_obj_t* q = lv_qrcode_create(scr);
  lv_qrcode_set_size(q, 196);
  lv_qrcode_set_dark_color(q, lv_color_hex(0x000000));
  lv_qrcode_set_light_color(q, lv_color_hex(0xFFFFFF));
  lv_obj_set_style_border_color(q, lv_color_hex(0xFFFFFF), 0);   // bordo bianco: i telefoni lo leggono meglio
  lv_obj_set_style_border_width(q, 8, 0);
  lv_obj_set_pos(q, x, 64);
  return q;
}

static lv_obj_t* didascalia(int x) {
  lv_obj_t* l = etichetta(scr, "", 16);
  lv_obj_set_width(l, 220);
  lv_obj_set_pos(l, x, 280);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  return l;
}

static void crea() {
  if (scr) return;
  scr = schermata();
  titolo = intestazione(scr, "", torna);
  qr1 = creaQr(16);
  qr2 = creaQr(252);
  cap1 = didascalia(16);
  cap2 = didascalia(252);
  nota = etichetta(scr, "", 16, C_TENUE);
  lv_obj_set_width(nota, SCHERMO_L - 32);
  lv_obj_set_pos(nota, 16, 370);
  lv_label_set_long_mode(nota, LV_LABEL_LONG_WRAP);
  bQui = bottone(scr, "Configura qui sul pannello", [](lv_event_t*) { configuraForza(false); modo = -1; uiApriWifi(); }, nullptr, 18);
  lv_obj_align(bQui, LV_ALIGN_BOTTOM_MID, 0, -10);
  bStampa = bottone(scr, "Stampa l'etichetta", [](lv_event_t*) { apri(2, false); }, nullptr, 18);
  lv_obj_align(bStampa, LV_ALIGN_BOTTOM_MID, 0, -10);
}

static void mettiQr(lv_obj_t* q, String& vecchio, const String& t) {
  if (t == vecchio) return;
  vecchio = t;
  lv_qrcode_update(q, t.c_str(), t.length());
}

static void aggiorna() {
  if (modo == 0) {
    String w = "WIFI:T:WPA;S:" + configuraApSsid() + ";P:" + configuraApPass() + ";;";
    mettiQr(qr1, testo1, w);
    mettiQr(qr2, testo2, "http://192.168.4.1/configura");
    lv_label_set_text(cap1, ("1. Inquadra: il telefono entra nella rete del pannello.\n" + configuraApSsid() + "\n" + configuraApPass()).c_str());
    lv_label_set_text(cap2, "2. Si apre la pagina da sola; se no inquadra questo. Scegli il WiFi di casa e scrivi il PIN.");
    lv_label_set_text(nota, configuraApAttivo() ? "Lo stato si vede sul telefono; quando il pannello entra nell'ESP rete, qui si torna alla home."
                                                : "Accendo la rete del pannello...");
  } else if (modo == 1) {
    String w = "WIFI:T:WPA;S:" + configuraApSsid() + ";P:" + configuraApPass() + ";;";
    String u = "http://" + configuraIndirizzo();
    mettiQr(qr1, testo1, w);
    mettiQr(qr2, testo2, u);
    lv_label_set_text(cap1, ("Rete del pannello: se il WiFi di casa cambia, collegati qui e scegli quello nuovo.\n" + configuraApSsid() + "\n" + configuraApPass()).c_str());
    lv_label_set_text(cap2, ("Dal WiFi di casa: apre il pannello dal telefono o dal computer.\n" + u).c_str());
    lv_label_set_text(nota, "");
  } else {
    bool col = WiFi.status() == WL_CONNECTED;
    static String cod;
    static uint32_t codDal = 0;
    if (!cod.length() || millis() - codDal > 600000) { cod = configuraCodice(); codDal = millis(); }   // il codice vale 15 min
    String u = col ? "http://" + WiFi.localIP().toString() + "/etichetta?k=" + cod : "http://192.168.4.1/etichetta";
    configuraForza(!col);
    mettiQr(qr1, testo1, u);
    lv_label_set_text(cap1, col ? "Inquadra con il telefono (o apri l'indirizzo dal computer) collegato al WiFi di casa: si apre l'etichetta da stampare."
                                : "Il pannello non ha il WiFi: collega il telefono alla sua rete, poi inquadra.");
    lv_label_set_text(cap2, ("Rete del pannello:\n" + configuraApSsid() + "\n" + configuraApPass() + "\n\nIndirizzo:\n" + configuraIndirizzo()).c_str());
    lv_label_set_text(nota, col ? "Si apre l'etichetta con i due QR: stampala e attaccala al pannello, dove non la vede un estraneo." : "L'etichetta ha due QR: uno entra nella rete del pannello (serve se il WiFi di casa cambia), l'altro apre il pannello.");
  }
}

static void apri(int m, bool p) {
  crea();
  modo = m;
  prima = p;
  testo1 = testo2 = "";
  eraCollegato = reteStato() == R_COLLEGATO;
  lv_obj_set_user_data(scr, (void*)(intptr_t)(m == 1));
  lv_label_set_text(titolo, m == 0 ? "Configura dal telefono" : m == 1 ? "Etichetta del pannello" : "Stampa l'etichetta");
  // Stampa: un QR solo, i dati della rete salgono al posto del secondo (sotto finivano sopra la nota)
  if (m != 2) { lv_obj_remove_flag(qr2, LV_OBJ_FLAG_HIDDEN); lv_obj_set_pos(cap2, 252, 280); }
  else { lv_obj_add_flag(qr2, LV_OBJ_FLAG_HIDDEN); lv_obj_set_pos(cap2, 252, 72); }
  if (m == 0) configuraForza(true);
  else if (m == 1) configuraForza(false);
  if (p) lv_obj_remove_flag(bQui, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(bQui, LV_OBJ_FLAG_HIDDEN);
  if (m == 1) lv_obj_remove_flag(bStampa, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(bStampa, LV_OBJ_FLAG_HIDDEN);
  aggiorna();
  lv_screen_load(scr);
}

void telefonoApri(bool primaVolta) { apri(0, primaVolta); }
void etichettaPannelloApri() { apri(1, false); }

void telefonoPoll() {
  if (modo < 0 || lv_screen_active() != scr) return;
  static uint32_t ultimo = 0;
  if (millis() - ultimo < 1000) return;
  ultimo = millis();
  if (reteStato() != R_COLLEGATO) eraCollegato = false;
  if (modo == 0 && !eraCollegato && reteStato() == R_COLLEGATO && imp.ssid.length()) {
    configuraForza(false);
    modo = -1;
    mostraAvviso("Pannello collegato all'ESP rete", false);
    uiVaiHome();
    return;
  }
  aggiorna();
}
