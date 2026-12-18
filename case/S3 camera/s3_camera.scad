// =====================================================================================================================
// ESP-NOW Home — SCATOLA DELLA TELECAMERA ESP32-S3-CAM
// Scheda WROOM N16R8 (la stessa dell'ESP rete + connettore flat della camera) per il treppiede di Le_zap
// (case/ESP32-Cam tripod): stesso attacco a 2 dita stile GoPro, si riusano base, braccio, bullone M5 e dado.
// L'attacco è ridisegnato qui con le misure prese dagli STL (non copiato). Tutte le misure sono in mm.
// =====================================================================================================================
//
// COM'È FATTA
//   Guscio aperto dietro (davanti: foro dell'obiettivo con la sede del modulo camera) + retro avvitato con 2+2 viti
//   autofilettanti M3 × 12 nelle colonnine agli angoli. La scheda sta con i componenti verso il davanti, stretta tra
//   le nervature del guscio e il bordo del retro; il modulo camera (sul suo cavetto flat) si infila nella sede dietro
//   al foro, con un pezzetto di biadesivo spesso o gommapiuma tra lui e la schermatura del modulo WROOM.
//   Misure della scheda dal modello 3D della YD-ESP32-S3 (case/models/YD-ESP32-S3.step).
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export (3MF o STL):
//     "guscio" → si stampa a faccia in giù (davanti sul piatto, senza supporti)
//     "retro"  → già orientato: lato interno sul piatto, dita in alto (la tasca larga 24 mm del lato interno si
//                stampa a ponte: la Ender la fa senza supporti)
//     "stampa" → tutti e due · "assemblato" → per controllare (scheda e camera in trasparenza; "sezione" taglia a metà)
//   Le schede si vedono in tutte le viste tranne "stampa": per esportare solo "guscio" o solo "retro" togli
//   prima la spunta a mostra_scheda, se no finiscono nel file.
//   I valori cambiati nel Customizer non vengono scritti nel file: quelli giusti vanno riportati qui sotto.
//
// SISTEMA DI RIFERIMENTO
//   z = 0 sulla faccia DAVANTI (quella dell'obiettivo), z cresce verso il retro.
//   x lungo la scheda: x = 0 sulla parete interna dal lato dell'antenna, le USB-C a x = L_in; y = 0 sull'asse della
//   scheda (la scatola è simmetrica in y).
//
// MODIFICHE TIPICHE
//   - Obiettivo diverso: "obiettivo" e le misure modulo_normale / modulo_grandangolo (vanno misurate con il calibro).
//   - Il modulo camera è troppo lasco o troppo stretto contro la schermatura: gioco_cam.
//   - La scheda balla: retro_h (spazio dietro al circuito) o pcb_s.
//   - Senza antenna esterna o senza logo: "antenna", "logo".
// =====================================================================================================================

/* [Cosa disegnare] */
// Cosa disegnare: assemblato = per controllare; guscio / retro = un pezzo da esportare; stampa = tutti e due
parte = "assemblato"; // [assemblato, guscio, retro, stampa]
// Mostra scheda e camera colorate in tutte le viste tranne "stampa" (per esportare un pezzo da solo: togli la spunta)
mostra_scheda = true;
// Solo in "assemblato": taglia a metà per vedere dentro
sezione = false;

/* [Obiettivo] */
// "normale": il modulo OV3660 di serie; "grandangolo": il modulo con l'obiettivo grandangolare (AliExpress).
// Le misure dei moduli sono stime: vanno controllate con un calibro.
obiettivo = "normale"; // [normale, grandangolo]
// Modulo normale: [lato del supporto quadrato, altezza dal retro del flat alla faccia del supporto, diametro dell'obiettivo]
modulo_normale     = [8.5, 4.0, 6.5];
// Modulo grandangolo: stesse tre misure
modulo_grandangolo = [14.0, 17.0, 14.0];

/* [Antenna e logo] */
// Orecchia per un'antenna esterna (SMA da pannello) e passaggio sfondabile per il cavetto
antenna = true;
// Logo intero inciso sul fianco e simbolo sul davanti
logo = true;
// Larghezza del logo (simbolo + scritta): se è più di quella che ci sta viene ridotta (la console dice il massimo)
logo_largo = 45; // [20:1:100]
// Profondità dell'incisione (pareti e coperchi sono spessi 2): più profonda si vede di più
logo_prof = 0.5; // [0.2:0.1:1.2]
// Larghezza del simbolo sul davanti (massimo 26)
simbolo_largo = 13; // [8:1:26]

/* [Misure] */
// Circuito della scheda: lungo, largo
pcb      = [57.2, 27.94];
// Spessore del circuito
pcb_s    = 1.1;
// Quanto il modulo con l'antenna sporge oltre il circuito
ant_sporge = 6.3;
// Larghezza della parte che sporge
ant_largo  = 18;
// Schermatura metallica del modulo WROOM: lunga, larga, alta sopra il circuito
schermo  = [17.6, 15.8, 3.1];
// Distanza della schermatura dal bordo del circuito dal lato dell'antenna
schermo_da_bordo = 0.6;
// Centri delle due USB-C rispetto all'asse della scheda (y)
usb_y    = [-5.65, 5.85];
// Quanto le USB-C sporgono oltre il circuito
usb_sporge = 0.6;
// Centro delle USB sopra la faccia del circuito
usb_z    = 1.1;
// Spazio dietro al circuito (microSD e componenti sotto)
retro_h  = 2.6;
// Spessore del biadesivo / gommapiuma tra modulo camera e schermatura
gioco_cam = 0.5;
// Spessore delle pareti
parete   = 2;
// Spessore del davanti
fronte   = 2;
// Spessore del retro
retro_s  = 2.5;
// Diametro delle viti (autofilettanti M3)
vite_d   = 3;
// Raggio degli spigoli
r_spigolo = 3;
// Numero di lati dei cerchi
$fn = 40;

/* [Hidden] */
mod = obiettivo == "grandangolo" ? modulo_grandangolo : modulo_normale;   // il modulo scelto
r_col  = vite_d / 2 + 1.75;                       // raggio delle colonnine
y_col  = pcb[1] / 2 + 0.3 + r_col;                // centro delle colonnine (accanto alla scheda)
mezzo  = y_col + r_col - parete;                  // metà della larghezza interna
L_in   = 0.7 + ant_sporge + pcb[0] + usb_sporge + 0.2;   // lunghezza interna: antenna + circuito + USB, con un po' di gioco
x_pcb  = 0.7 + ant_sporge;                        // inizio del circuito (lato antenna)
x_cam  = x_pcb + schermo_da_bordo + schermo[0] / 2;   // centro dell'obiettivo = centro della schermatura
z_pcb  = fronte + mod[1] + gioco_cam + schermo[2];// faccia del circuito (componenti verso il davanti, z = 0)
z_dietro = z_pcb + pcb_s + retro_h;               // bordo del guscio = faccia interna del retro
z_fuori  = z_dietro + retro_s;                    // faccia esterna del retro
x_col  = [r_col + 0.5, L_in - r_col - 0.5];       // x delle colonnine (ai due capi)
L_out = L_in + 2 * parete; W_out = 2 * (mezzo + parete);
echo(str("Scatola: ", L_out, " × ", W_out, " × ", z_fuori, " mm (più l'attacco)"));

// Il logo più largo che ci sta sul fianco (tra gli spigoli tondi, 1 mm dai bordi)
logo_max = floor(min(L_out - 2 * r_spigolo, 5.28 * (z_dietro - 2)));
logo_l = min(logo_largo, logo_max);          // larghezza usata davvero
if (logo) echo(str("Logo: largo ", logo_l, " mm, alto ", logo_l / 5.28, " (massimo ", logo_max, "), inciso ", logo_prof));

use <../Logo/logo_enh.scad>
use <../Common/antenna_mount.scad>

// Rettangolo 2D da (x0, y0) a (x1, y1) con gli angoli arrotondati di raggio r
module tondo(x0, y0, x1, y1, r) { translate([x0 + r, y0 + r]) offset(r = r) square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]); }

// ---------------- Attacco GoPro (2 dita, come il retro di Le_zap) ----------------
// dita spesse 3 mm a ±1,5..4,5 dall'asse, larghe 15, foro Ø 5 a 12,9 mm dalla piastra, estremità tonda R 7,5
module dita() {
  for (s = [-1, 1]) translate([0, s * 3, 0]) rotate([90, 0, 0]) translate([0, 0, -1.5])
    linear_extrude(3) difference() {
      hull() { translate([-7.5, 0]) square([15, 0.01]); translate([0, 12.9]) circle(r = 7.5); }
      translate([0, 12.9]) circle(d = 5.2);
    }
}

// ---------------- Guscio (il davanti con le pareti) ----------------
module guscio() {
  difference() {
    union() {
      // guscio: pianta arrotondata estrusa fino a z_dietro, meno l'interno (dal davanti in poi)
      difference() {
        linear_extrude(z_dietro) tondo(-parete, -mezzo - parete, L_in + parete, mezzo + parete, r_spigolo);
        translate([0, -mezzo, fronte]) cube([L_in, 2 * mezzo, z_dietro]);
      }
      // colonnine agli angoli, accanto alla scheda
      for (x = x_col, s = [-1, 1]) translate([x, s * y_col, 0]) cylinder(r = r_col, h = z_dietro);
      // nervature che tengono la scheda dal davanti (3 per lato, sui bordi, dove ci sono solo le piazzole dei pin)
      for (x = [x_pcb + 10, x_pcb + pcb[0] / 2, x_pcb + pcb[0] - 12], s = [-1, 1])
        translate([x - 2, s > 0 ? pcb[1] / 2 - 1.2 : -mezzo, 0]) cube([4, mezzo - pcb[1] / 2 + 1.2, z_pcb]);
      // sede del modulo camera: una cornice quadrata (aperta dal lato del flat, verso le USB)
      translate([x_cam, 0, 0]) difference() {
        translate([-(mod[0] / 2 + 1.4), -(mod[0] / 2 + 1.4), 0]) cube([mod[0] + 2.8, mod[0] + 2.8, fronte + mod[1] - 0.5]);
        translate([-(mod[0] / 2 + 0.2), -(mod[0] / 2 + 0.2), fronte]) cube([mod[0] + 0.4, mod[0] + 0.4, mod[1] + 1]);
        translate([0, -(mod[0] / 2 + 0.2), fronte]) cube([mod[0], mod[0] + 0.4, mod[1] + 1]);
      }
      // orecchia dell'antenna esterna sul fianco (vedi Common/antenna_mount.scad)
      if (antenna) translate([8.5, mezzo + parete + 5, 6]) rotate([0, 0, 90]) antenna_orecchia(5, 12);
    }
    // obiettivo: foro e svasatura a 45° verso fuori (si stampa a faccia in giù senza supporti)
    translate([x_cam, 0, -1]) cylinder(d = mod[2] + 0.6, h = fronte + 2);
    translate([x_cam, 0, -0.01]) cylinder(d1 = mod[2] + 0.6 + 2 * fronte, d2 = mod[2] + 0.6, h = fronte);
    // fori delle viti nelle colonnine (vite_d - 0,5 per l'autofilettante)
    for (x = x_col, s = [-1, 1]) translate([x, s * y_col, fronte + 1]) cylinder(d = vite_d - 0.5, h = z_dietro);
    // USB-C: un'apertura per le due spine, aperta verso il retro
    translate([L_in - 1, usb_y[0] - 6, z_pcb - usb_z - 4]) cube([parete + 2, usb_y[1] - usb_y[0] + 12, z_dietro]);
    // passaggio sfondabile per il cavetto dell'antenna (pellicola da 0,4 mm verso fuori)
    if (antenna) translate([12, mezzo - 1, fronte + 1]) cube([3.5, parete + 1 - 0.4, 3.5]);
    // logo: intero inciso sul fianco, il simbolo sul davanti (ruotato lungo la scatola)
    if (logo) {
      translate([L_in / 2, -mezzo - parete + logo_prof, z_dietro / 2]) rotate([90, 0, 0]) linear_extrude(logo_prof + 1) logo_enh(logo_l);
      translate([x_pcb + pcb[0] - 16, 0, -0.01]) multmatrix([[0, -1, 0, 0], [-1, 0, 0, 0], [0, 0, 1, 0]])
        linear_extrude(logo_prof + 0.01) logo_enh_simbolo(simbolo_largo);
    }
  }
}

// ---------------- Retro (coperchio dietro con l'attacco) ----------------
module retro() {
  difference() {
    union() {
      // piastra del retro
      translate([0, 0, z_dietro]) linear_extrude(retro_s) tondo(-parete, -mezzo - parete, L_in + parete, mezzo + parete, r_spigolo);
      // parte che entra nel guscio e stringe la scheda da dietro sui bordi
      translate([0, 0, z_pcb + pcb_s]) difference() {
        translate([0.25, -mezzo + 0.25, 0]) cube([L_in - 0.5, 2 * mezzo - 0.5, retro_h + 0.01]);
        for (x = x_col, s = [-1, 1]) translate([x, s * y_col, -1]) cylinder(r = r_col + 0.3, h = retro_h + 2);   // attorno alle colonnine
        translate([x_pcb + 0.5, -12, -1]) cube([pcb[0] - 1, 24, retro_h + 1]);   // tasca per microSD e componenti
        for (x = [x_pcb + 10, x_pcb + pcb[0] / 2, x_pcb + pcb[0] - 12], s = [-1, 1])   // non tocca le nervature
          translate([x - 2.3, s > 0 ? pcb[1] / 2 + 0.2 : -mezzo - 1, -1]) cube([4.6, mezzo - pcb[1] / 2 + 0.8, retro_h + 2]);
      }
      // attacco a 2 dita al centro del retro
      translate([L_in / 2, 0, z_fuori]) dita();
    }
    // fori passanti delle viti
    for (x = x_col, s = [-1, 1]) translate([x, s * y_col, z_pcb]) cylinder(d = vite_d + 0.4, h = z_fuori);
  }
}

// ---------------- Scheda e camera (solo per controllare, non si stampano) ----------------
module scheda() {
  color("darkgreen", 0.6) translate([x_pcb, -pcb[1] / 2, z_pcb]) cube([pcb[0], pcb[1], pcb_s]);                                   // circuito
  color("silver", 0.7) translate([x_pcb + schermo_da_bordo, -schermo[1] / 2, z_pcb - schermo[2]]) cube([schermo[0], schermo[1], schermo[2]]);   // schermatura
  color("black", 0.5) translate([x_pcb - ant_sporge, -ant_largo / 2, z_pcb - 0.8]) cube([ant_sporge + 1, ant_largo, 0.8]);        // antenna
  for (y = usb_y) color("gray") translate([x_pcb + pcb[0] - 6.2, y - 4.47, z_pcb - usb_z - 2.1]) cube([6.8, 8.94, 4.2]);          // USB-C
  color("orange", 0.8) translate([x_cam - mod[0] / 2, -mod[0] / 2, fronte]) cube([mod[0], mod[0], mod[1]]);                      // modulo camera
  color("black") translate([x_cam, 0, fronte - 1.5]) cylinder(d = mod[2], h = 1.5);                                               // obiettivo
}

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  difference() {
    union() { color("whitesmoke") guscio(); color("lightblue", 0.6) retro(); }
    if (sezione) translate([-50, 0, -50]) cube([200, 100, 100]);
  }
  if (mostra_scheda) scheda();
} else if (parte == "guscio") {
  guscio();
  if (mostra_scheda) scheda();
} else if (parte == "retro") {
  // abbassato così il lato interno (che comincia a z_pcb + pcb_s) sta sul piatto e le dita vanno in alto
  // (fino al 2026-12-12 c'era un mirror() che lo capovolgeva: dita in basso)
  translate([0, 0, -(z_pcb + pcb_s)]) { retro(); if (mostra_scheda) scheda(); }
} else if (parte == "stampa") {
  guscio();
  translate([0, W_out + 12, -(z_pcb + pcb_s)]) retro();
}
