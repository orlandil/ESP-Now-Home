// ESP-NOW Home — scatola principale (ESP rete + ESP radio + ventola + UPS 18650), da appoggiare su un ripiano.
// Misure in mm, prese da case/misure_da_compilare.xlsx. Si apre con OpenSCAD (openscad.org):
//   F5 = anteprima, F6 = calcolo, poi File → Export → STL o 3MF.
// "parte" sceglie cosa disegnare: "assemblato" (con le schede in trasparenza, per controllare),
// "scatola", "coperchio", "stampa" (scatola e coperchio affiancati, pronti per la stampa).
//
// Disposizione (vista dall'alto, il davanti è in basso):
//
//   ┌──────────────────────────────────┐   dietro
//   │ [riserva SD/RTC]  [ ESP rete   ]◀─┼── antenna dell'ESP rete verso destra
//  ◀antenna[ ESP radio ] [HW-517]      │   (le due schede su pettini femmina sulla millefori 90 × 70)
//   │                                  │   ← 15 mm liberi: la cella resta lontana dalle antenne
//   ◘ USB-C [ UPS 18650 ▭▭▭▭▭▭▭▭▭▭ ]    │   davanti
//   └──────────────────────────────────┘
//   Ventola da 50 mm nel coperchio, dietro a sinistra, che soffia fuori (in alto): l'aria entra dalle feritoie
//   in basso sui fianchi, passa sull'UPS e sulle schede ed esce dal coperchio.
//   Coperchio solo appoggiato: un bordo interno lo centra, niente incastri né viti.

/* [Cosa disegnare] */
// assemblato = tutto montato per controllare; stampa = scatola e coperchio affiancati
parte = "assemblato"; // [assemblato, scatola, coperchio, stampa]
// Solo in "assemblato":
mostra_coperchio = true;
mostra_componenti = true;
// Taglio a metà per vedere dentro (in "assemblato")
sezione = false;

/* [Misure] */

// ---------------- Misure dei componenti (dal file Excel) ----------------
millefori   = [90, 70, 1.5];
ups         = [90, 42.5, 30];   // LX-2BUPS: circuito sopra 2 portabatterie 18650 (in parallelo), altezza totale
ups_pcb_z   = 21;               // altezza del circuito dal fondo (= altezza dei portabatterie)
ups_base    = [80, 41];         // ingombro dei portabatterie sotto il circuito (dalle foto: a filo dal lato UPS±,
                                // il circuito sporge di ~10 mm dal lato della USB-C)
esp_rete    = [56, 28.05, 11];  // YD-ESP32-S3 (VCC-GND): circuito; le 2 USB-C su un lato corto
rete_antenna = 7;               // l'antenna del modulo sporge oltre il circuito, dal lato opposto alle USB
esp_radio   = [53.3, 28.5, 5];  // ESP32 DevKit 30 pin, USB-C; antenna al capo opposto alla USB
radio_sporge = 8;               // la radio sporge oltre la millefori dal lato dell'antenna (niente rame sotto)
hw517       = [34, 18, 11];
ventola     = [50, 50, 11];
ventola_fori = 40;              // interasse dei fori della ventola
ventola_foro_d = 4.3;

// ---------------- Da verificare sulle foto ----------------
pettine_h   = 8.5;              // altezza dei pettini femmina su cui si innestano le schede
usb_ups_z   = 1.6;              // centro della USB-C dell'UPS sopra il suo circuito (è sul bordo, a filo)
usb_ups_foro = [13, 8];         // apertura per la spina USB-C (larghezza, altezza)
led_da_usb  = 10;               // LED RGB dell'ESP rete: distanza dal bordo delle USB (dalle foto)
led_spost   = 4;                // e spostamento dal centro, verso il retro della scatola
millefori_fori_inset = 3.5;     // distanza dei fori di fissaggio della millefori dai bordi (fori da fare: Ø 3)

// ---------------- Scatola ----------------
parete   = 2.4;
fondo    = 2.4;
gioco    = 3;      // spazio tra i componenti e le pareti
stacco   = 15;     // tra UPS e millefori (cella lontana dalle antenne)
culla_h  = 8;      // altezza degli angolari che tengono fermi i portabatterie
colonna_mf  = 6;   // altezza delle colonnine sotto la millefori
spazio_sopra = 3;  // tra il punto più alto e la ventola
bordo_h  = 6;      // bordo del coperchio che entra nella scatola
bordo_s  = 1.6;
tolleranza = 0.4;
coperchio_s = 2.4;
piede_d  = 10;
piede_h  = 2;
$fn = 48;

/* [Hidden] */

// Interno
int_x = radio_sporge + millefori[0] + rete_antenna + 2 * gioco;
int_y = gioco + ups[1] + stacco + millefori[1] + gioco;
alto_schede = colonna_mf + millefori[2] + pettine_h + max(esp_rete[2], esp_radio[2], hw517[2]);
int_z = max(ups[2] + spazio_sopra, alto_schede + spazio_sopra + ventola[2]);

// Posizioni (angolo in basso a sinistra, coordinate interne)
ups_pos = [0.5, gioco, 0];   // contro la parete sinistra: la spina deve arrivare alla USB-C
ups_base_pos = [ups_pos[0] + ups[0] - ups_base[0], ups_pos[1] + (ups[1] - ups_base[1]) / 2, 0];
mf_pos  = [gioco + radio_sporge, gioco + ups[1] + stacco, colonna_mf];
mf_top  = colonna_mf + millefori[2];
radio_pos = mf_pos + [-radio_sporge, 3, millefori[2] + pettine_h];                      // antenna a sinistra, fuori dalla millefori
hw_pos    = mf_pos + [millefori[0] - hw517[0] - 1, 3 + (esp_radio[1] - hw517[1]) / 2, millefori[2]];
rete_pos  = mf_pos + [millefori[0] - esp_rete[0], millefori[1] - esp_rete[1] - 3, millefori[2] + pettine_h]; // antenna a destra, fuori dalla millefori
led_xy    = [rete_pos[0] + led_da_usb, rete_pos[1] + esp_rete[1] / 2 + led_spost];
// ventola sopra la radio e la zona di riserva (a sinistra): lascia libero il LED dell'ESP rete per la guida di luce
ventola_c = [ventola[0] / 2 + 1, int_y - ventola[1] / 2 - 1];

echo(str("Interno: ", int_x, " × ", int_y, " × ", int_z, " mm"));
echo(str("Esterno: ", int_x + 2 * parete, " × ", int_y + 2 * parete, " × ", int_z + fondo + coperchio_s, " mm (senza piedini)"));

// ---------------- Pezzi ----------------
module colonnina(h, foro = 2.5) {
  difference() {
    cylinder(d = 6.5, h = h);
    translate([0, 0, 0.6]) cylinder(d = foro, h = h);   // per una vite autofilettante M3
  }
}


module angolare(lato = 10, s = 2) {
  translate([-s, -s, 0]) cube([lato + s, s, culla_h]);
  translate([-s, -s, 0]) cube([s, lato + s, culla_h]);
}

module scatola() {
  difference() {
    union() {
      // guscio
      difference() {
        translate([-parete, -parete, -fondo]) cube([int_x + 2 * parete, int_y + 2 * parete, int_z + fondo]);
        cube([int_x, int_y, int_z + 1]);
      }
      // culla dell'UPS: 4 angolari attorno ai portabatterie (0,5 mm di gioco)
      for (cx = [0, 1], cy = [0, 1])
        translate([ups_base_pos[0] - 0.5 + cx * (ups_base[0] + 1), ups_base_pos[1] - 0.5 + cy * (ups_base[1] + 1), 0])
          mirror([cx, 0, 0]) mirror([0, cy, 0]) angolare();
      // colonnine della millefori
      for (x = [millefori_fori_inset, millefori[0] - millefori_fori_inset],
           y = [millefori_fori_inset, millefori[1] - millefori_fori_inset])
        translate([mf_pos[0] + x, mf_pos[1] + y, 0]) colonnina(colonna_mf);
      // piedini
      for (x = [piede_d, int_x - piede_d], y = [piede_d, int_y - piede_d])
        translate([x, y, -fondo - piede_h]) cylinder(d = piede_d, h = piede_h + 0.01);
    }
    // USB-C dell'UPS, parete sinistra
    translate([-parete * 2, ups_pos[1] + ups[1] / 2 - usb_ups_foro[0] / 2, ups_pcb_z + 1.6 + usb_ups_z - usb_ups_foro[1] / 2])
      cube([parete * 3, usb_ups_foro[0], usb_ups_foro[1]]);
    // feritoie di aspirazione in basso sui due fianchi (tra UPS e millefori e sotto la millefori)
    for (x = [-parete - 1, int_x - 1], i = [0 : floor((stacco + millefori[1] - 10) / 5) - 1])
      translate([x, ups_pos[1] + ups[1] + 3 + i * 5, 2]) cube([parete + 2, 2.4, 12]);
  }
}

module griglia(d) {
  difference() {
    cylinder(d = d, h = coperchio_s * 3, center = true);
    for (r = [8, 16]) difference() {      // anelli
      cylinder(d = 2 * r + 2, h = coperchio_s * 4, center = true);
      cylinder(d = 2 * r - 2, h = coperchio_s * 5, center = true);
    }
    for (a = [0, 60, 120]) rotate([0, 0, a]) cube([d + 2, 2, coperchio_s * 4], center = true);   // raggi
  }
}

module coperchio() {
  difference() {
    union() {
      translate([-parete, -parete, 0]) cube([int_x + 2 * parete, int_y + 2 * parete, coperchio_s]);
      // bordo che entra nella scatola e la centra
      translate([tolleranza, tolleranza, -bordo_h]) difference() {
        cube([int_x - 2 * tolleranza, int_y - 2 * tolleranza, bordo_h]);
        translate([bordo_s, bordo_s, -1]) cube([int_x - 2 * tolleranza - 2 * bordo_s, int_y - 2 * tolleranza - 2 * bordo_s, bordo_h + 2]);
      }
      // tubetto della guida di luce del LED
      translate([led_xy[0], led_xy[1], -(int_z - alto_schede - 2)]) cylinder(d = 7, h = int_z - alto_schede - 2);
    }
    // apertura della ventola e fori delle viti
    translate([ventola_c[0], ventola_c[1], coperchio_s / 2]) griglia(ventola[0] - 4);
    for (dx = [-1, 1], dy = [-1, 1])
      translate([ventola_c[0] + dx * ventola_fori / 2, ventola_c[1] + dy * ventola_fori / 2, -1])
        cylinder(d = 3.4, h = coperchio_s + 2);
    // foro della guida di luce (ci va un tondino trasparente da 5 mm o un pezzo stampato in trasparente)
    translate([led_xy[0], led_xy[1], -int_z]) cylinder(d = 5.2, h = int_z + coperchio_s + 1);
  }
}

// ---------------- Componenti (solo per controllare, in trasparenza) ----------------
module componenti() {
  color("black", 0.6) translate(ups_base_pos) cube([ups_base[0], ups_base[1], ups_pcb_z]);
  color("green", 0.6) translate(ups_pos + [0, 0, ups_pcb_z]) cube([ups[0], ups[1], 1.6]);
  color("orange", 0.4) translate(ups_pos + [12, 3, ups_pcb_z + 1.6]) cube([ups[0] - 15, ups[1] - 6, ups[2] - ups_pcb_z - 1.6]);
  color("silver") translate([ups_pos[0], ups_pos[1] + ups[1] / 2 - 4.5, ups_pcb_z + 1.6]) cube([7.5, 9, 3.2]);
  color("green", 0.35) translate(mf_pos) cube(millefori);
  color("teal", 0.6) translate(radio_pos) cube(esp_radio);
  color("teal", 0.6) translate(rete_pos) cube(esp_rete);
  color("darkslategray", 0.6) translate(rete_pos + [esp_rete[0], 3, 0]) cube([rete_antenna, esp_rete[1] - 6, 1.6]);
  color("red", 0.5) translate(hw_pos) cube(hw517);
  color("gray", 0.5) translate([ventola_c[0] - ventola[0] / 2, ventola_c[1] - ventola[1] / 2, int_z - ventola[2]]) cube(ventola);
  color("yellow") translate([led_xy[0], led_xy[1], rete_pos[2] + esp_rete[2]]) sphere(d = 3);
}

if (parte == "assemblato") {
  difference() {
    union() {
      color("whitesmoke") scatola();
      if (mostra_coperchio) color("lightblue", 0.4) translate([0, 0, int_z]) coperchio();
    }
    if (sezione) translate([-50, int_y / 2, -50]) cube([500, 500, 500]);
  }
  if (mostra_componenti) componenti();
} else if (parte == "scatola") {
  scatola();
} else if (parte == "coperchio") {
  rotate([180, 0, 0]) coperchio();
} else if (parte == "stampa") {
  translate([0, 0, fondo + piede_h]) scatola();
  translate([int_x + 2 * parete + 10, int_y, coperchio_s]) rotate([180, 0, 0]) coperchio();
}
