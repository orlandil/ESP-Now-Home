// ESP-NOW Home — scatola della telecamera ESP32-S3-CAM (WROOM N16R8, stessa scheda dell'ESP rete + connettore flat)
// per il treppiede di Le_zap (case/ESP32-Cam Trespolo): stesso attacco a 2 dita stile GoPro, si riusano base, braccio,
// bullone M5 e dado. L'attacco è ridisegnato qui con le misure prese dagli STL (non copiato).
//
// Com'è fatta: guscio aperto dietro (davanti: foro dell'obiettivo con la sede del modulo camera) + retro avvitato
// con 2+2 viti autofilettanti M3 × 12 nelle colonnine agli angoli. La scheda sta con i componenti verso il davanti,
// stretta tra le nervature del guscio e il bordo del retro; il modulo camera (sul suo cavetto flat) si infila nella
// sede dietro al foro, con un pezzetto di biadesivo spesso o gommapiuma tra lui e la schermatura del modulo WROOM.
// Misure della scheda dal modello 3D della YD-ESP32-S3 (case/modelli/YD-ESP32-S3.step).
//
// Stampa: guscio a faccia in giù (davanti sul piatto, senza supporti); retro con le dita in alto: il suo lato interno
// ha una tasca larga 24 mm che si stampa a ponte (la Ender la fa senza supporti).
//
// "parte": assemblato (scheda e camera in trasparenza), guscio, retro, stampa.

/* [Cosa disegnare] */
parte = "assemblato"; // [assemblato, guscio, retro, stampa]
mostra_scheda = true;
sezione = false;

/* [Obiettivo] */
// "normale": il modulo OV3660 di serie; "grandangolo": il modulo con l'obiettivo grandangolare (AliExpress).
// Le misure dei moduli sono stime: vanno controllate con un calibro (vedi sotto).
obiettivo = "normale"; // [normale, grandangolo]
// [lato del supporto quadrato, altezza dal retro del flat alla faccia del supporto, diametro dell'obiettivo]
modulo_normale     = [8.5, 4.0, 6.5];
modulo_grandangolo = [8.5, 4.0, 7.5];

/* [Antenna e logo] */
antenna = true;      // orecchia per un'antenna esterna (SMA da pannello) e passaggio sfondabile per il cavetto
logo = true;

/* [Misure] */
pcb      = [57.2, 27.94];   // circuito (lungo, largo)
pcb_s    = 1.1;
ant_sporge = 6.3;            // il modulo con l'antenna sporge oltre il circuito
ant_largo  = 18;
schermo  = [17.6, 15.8, 3.1];// schermatura del modulo: lungo, largo, alta sopra il circuito
schermo_da_bordo = 0.6;      // dal bordo del circuito dal lato dell'antenna
usb_y    = [-5.65, 5.85];    // centri delle due USB-C dall'asse della scheda
usb_sporge = 0.6;
usb_z    = 1.1;              // centro delle USB sopra la faccia del circuito
retro_h  = 2.6;              // spazio dietro al circuito (microSD e componenti sotto)
gioco_cam = 0.5;             // biadesivo / gommapiuma tra modulo camera e schermatura
parete   = 2;
fronte   = 2;                // spessore del davanti
retro_s  = 2.5;
vite_d   = 3;                // autofilettanti M3
r_spigolo = 3;
$fn = 40;

/* [Hidden] */
mod = obiettivo == "grandangolo" ? modulo_grandangolo : modulo_normale;
r_col  = vite_d / 2 + 1.75;                       // colonnina
y_col  = pcb[1] / 2 + 0.3 + r_col;                // centro delle colonnine (accanto alla scheda)
mezzo  = y_col + r_col - parete;                  // metà della larghezza interna
L_in   = 0.7 + ant_sporge + pcb[0] + usb_sporge + 0.2;
x_pcb  = 0.7 + ant_sporge;                        // inizio del circuito (lato antenna)
x_cam  = x_pcb + schermo_da_bordo + schermo[0] / 2;
z_pcb  = fronte + mod[1] + gioco_cam + schermo[2];// faccia del circuito (componenti verso il davanti, z = 0)
z_dietro = z_pcb + pcb_s + retro_h;               // bordo del guscio = faccia interna del retro
z_fuori  = z_dietro + retro_s;
x_col  = [r_col + 0.5, L_in - r_col - 0.5];
L_out = L_in + 2 * parete; W_out = 2 * (mezzo + parete);
echo(str("Scatola: ", L_out, " × ", W_out, " × ", z_fuori, " mm (più l'attacco)"));

use <../Logo/logo_enh.scad>
use <../Comune/attacco_antenna.scad>

module tondo(x0, y0, x1, y1, r) { translate([x0 + r, y0 + r]) offset(r = r) square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]); }

// ---------------- Attacco GoPro (2 dita, come il retro di Le_zap) ----------------
// dita spesse 3 mm a ±1,5..4,5 dall'asse, larghe 15, foro Ø 5 a 11,4 mm dalla piastra, estremità tonda R 7,5
module dita() {
  for (s = [-1, 1]) translate([0, s * 3, 0]) rotate([90, 0, 0]) translate([0, 0, -1.5])
    linear_extrude(3) difference() {
      hull() { translate([-7.5, 0]) square([15, 0.01]); translate([0, 11.4]) circle(r = 7.5); }
      translate([0, 11.4]) circle(d = 5.2);
    }
}

// ---------------- Guscio ----------------
module guscio() {
  difference() {
    union() {
      difference() {
        linear_extrude(z_dietro) tondo(-parete, -mezzo - parete, L_in + parete, mezzo + parete, r_spigolo);
        translate([0, -mezzo, fronte]) cube([L_in, 2 * mezzo, z_dietro]);
      }
      // colonnine agli angoli, accanto alla scheda
      for (x = x_col, s = [-1, 1]) translate([x, s * y_col, 0]) cylinder(r = r_col, h = z_dietro);
      // nervature che tengono la scheda dal davanti (sui bordi, dove ci sono solo le piazzole dei pin)
      for (x = [x_pcb + 10, x_pcb + pcb[0] / 2, x_pcb + pcb[0] - 12], s = [-1, 1])
        translate([x - 2, s > 0 ? pcb[1] / 2 - 1.2 : -mezzo, 0]) cube([4, mezzo - pcb[1] / 2 + 1.2, z_pcb]);
      // sede del modulo camera (aperta dal lato del flat, verso le USB)
      translate([x_cam, 0, 0]) difference() {
        translate([-(mod[0] / 2 + 1.4), -(mod[0] / 2 + 1.4), 0]) cube([mod[0] + 2.8, mod[0] + 2.8, fronte + mod[1] - 0.5]);
        translate([-(mod[0] / 2 + 0.2), -(mod[0] / 2 + 0.2), fronte]) cube([mod[0] + 0.4, mod[0] + 0.4, mod[1] + 1]);
        translate([0, -(mod[0] / 2 + 0.2), fronte]) cube([mod[0], mod[0] + 0.4, mod[1] + 1]);
      }
      if (antenna) translate([8.5, mezzo + parete + 5, 6]) rotate([0, 0, 90]) antenna_orecchia(5, 12);
    }
    // obiettivo: foro e svasatura a 45° verso fuori (si stampa a faccia in giù senza supporti)
    translate([x_cam, 0, -1]) cylinder(d = mod[2] + 0.6, h = fronte + 2);
    translate([x_cam, 0, -0.01]) cylinder(d1 = mod[2] + 0.6 + 2 * fronte, d2 = mod[2] + 0.6, h = fronte);
    // fori delle viti nelle colonnine
    for (x = x_col, s = [-1, 1]) translate([x, s * y_col, fronte + 1]) cylinder(d = vite_d - 0.5, h = z_dietro);
    // USB-C: un'apertura per le due spine, aperta verso il retro
    translate([L_in - 1, usb_y[0] - 6, z_pcb - usb_z - 4]) cube([parete + 2, usb_y[1] - usb_y[0] + 12, z_dietro]);
    // passaggio sfondabile per il cavetto dell'antenna (pellicola da 0,4 mm verso fuori)
    if (antenna) translate([12, mezzo - 1, fronte + 1]) cube([3.5, parete + 1 - 0.4, 3.5]);
    // logo: intero sul fianco, il simbolo sul davanti
    if (logo) {
      translate([L_in / 2, -mezzo - parete + 0.5, z_dietro / 2]) rotate([90, 0, 0]) linear_extrude(1) logo_enh(45);
      translate([x_pcb + pcb[0] - 16, 0, -0.01]) multmatrix([[0, -1, 0, 0], [-1, 0, 0, 0], [0, 0, 1, 0]])
        linear_extrude(0.6) logo_enh_simbolo(13);
    }
  }
}

// ---------------- Retro ----------------
module retro() {
  difference() {
    union() {
      translate([0, 0, z_dietro]) linear_extrude(retro_s) tondo(-parete, -mezzo - parete, L_in + parete, mezzo + parete, r_spigolo);
      // parte che entra nel guscio e stringe la scheda da dietro sui bordi
      translate([0, 0, z_pcb + pcb_s]) difference() {
        translate([0.25, -mezzo + 0.25, 0]) cube([L_in - 0.5, 2 * mezzo - 0.5, retro_h + 0.01]);
        for (x = x_col, s = [-1, 1]) translate([x, s * y_col, -1]) cylinder(r = r_col + 0.3, h = retro_h + 2);
        translate([x_pcb + 0.5, -12, -1]) cube([pcb[0] - 1, 24, retro_h + 1]);   // tasca per microSD e componenti
        for (x = [x_pcb + 10, x_pcb + pcb[0] / 2, x_pcb + pcb[0] - 12], s = [-1, 1])   // non tocca le nervature
          translate([x - 2.3, s > 0 ? pcb[1] / 2 + 0.2 : -mezzo - 1, -1]) cube([4.6, mezzo - pcb[1] / 2 + 0.8, retro_h + 2]);
      }
      translate([L_in / 2, 0, z_fuori]) dita();
    }
    for (x = x_col, s = [-1, 1]) translate([x, s * y_col, z_pcb]) cylinder(d = vite_d + 0.4, h = z_fuori);
  }
}

// ---------------- Scheda e camera, per controllare ----------------
module scheda() {
  color("darkgreen", 0.6) translate([x_pcb, -pcb[1] / 2, z_pcb]) cube([pcb[0], pcb[1], pcb_s]);
  color("silver", 0.7) translate([x_pcb + schermo_da_bordo, -schermo[1] / 2, z_pcb - schermo[2]]) cube([schermo[0], schermo[1], schermo[2]]);
  color("black", 0.5) translate([x_pcb - ant_sporge, -ant_largo / 2, z_pcb - 0.8]) cube([ant_sporge + 1, ant_largo, 0.8]);
  for (y = usb_y) color("gray") translate([x_pcb + pcb[0] - 6.2, y - 4.47, z_pcb - usb_z - 2.1]) cube([6.8, 8.94, 4.2]);
  color("orange", 0.8) translate([x_cam - mod[0] / 2, -mod[0] / 2, fronte]) cube([mod[0], mod[0], mod[1]]);
  color("black") translate([x_cam, 0, fronte - 1.5]) cylinder(d = mod[2], h = 1.5);
}

if (parte == "assemblato") {
  difference() {
    union() { color("whitesmoke") guscio(); color("lightblue", 0.6) retro(); }
    if (sezione) translate([-50, 0, -50]) cube([200, 100, 100]);
  }
  if (mostra_scheda) scheda();
} else if (parte == "guscio") {
  guscio();
} else if (parte == "retro") {
  translate([0, 0, z_fuori]) mirror([0, 0, 1]) retro();      // dita in alto, lato interno sul piatto
} else if (parte == "stampa") {
  guscio();
  translate([0, W_out + 12, 0]) translate([0, 0, z_fuori]) mirror([0, 0, 1]) retro();
}
