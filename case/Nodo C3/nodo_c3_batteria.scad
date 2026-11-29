// ESP-NOW Home — scatolina del nodo C3 a batteria: Super Mini sulla sua base di espansione ("ESP32-C3 Expansion
// Board", pettini G-V-S maschi e JST della batteria), LiPo piatta sotto la base.
// Misure dal modello 3D di EdwinSSHz (case/modelli/esp32-c3_supermini_board_with_expansion_shield.glb, CC-BY-SA 4.0,
// scala 1 unità = 5,40 mm).
//
// Com'è fatta (decisa con l'utente il 2026-11-29):
// - sotto, 5 mm per la batteria; la base appoggia su 4 dentini agli angoli;
// - coperchio a cornice: i due blocchi di pin G-V-S restano A VISTA (si collegano i sensori con cavetti Dupont
//   femmina-femmina), sopra la C3 passa un PONTE sorretto solo dai fianchi: tra pettini e C3 ci sono 1,7 mm e i
//   connettori Dupont della fila vicina ci devono stare, quindi niente pareti lì;
// - la spina JST sporge dal bordo della base (spazio sotto la cornice); la USB-C, sullo stesso lato ma più in alto,
//   si raggiunge da un tunnel nel fianco del ponte;
// - 4 viti M3 × 12 autofilettanti agli angoli. Per BOOT si toglie il coperchio.
// Stampa: fondo sul piatto, coperchio con la cornice sul piatto (il tetto del ponte si fa a ponte, ~33 mm).

/* [Cosa disegnare] */
parte = "assemblato"; // [assemblato, fondo, coperchio, stampa]
mostra_schede = true;

/* [Misure] */
batteria_h = 5;          // spazio sotto la base
base = [22.83, 37.83, 1.62];
gvs  = [[2.81, 2.45], [21.34, 8.19]];      // blocco di pin G-V-S vicino a y = 0 (l'altro è simmetrico)
gvs_h = 8.74;                               // punta dei pin sopra la base
c3   = [[-0.32, 9.88], [22.70, 27.95]];     // circuito della C3 (in pianta)
c3_su = 14.16;                              // cima della C3 sopra la base
usb  = [[16.54, 14.35, 12.09], [24.05, 23.48, 15.34]];  // USB-C (rispetto alla base)
jst  = [[14.81, 13.18], [22.53, 21.2]];     // connettore della batteria, alto 4,87
spina_jst = 7.5;                            // spazio per la spina oltre il bordo della base
parete = 2;
fondo_s = 2;
cornice_s = 1.6;
tetto_s = 2.4;
gioco = 0.4;
vite_d = 3;
r_spigolo = 3;
logo = true;
$fn = 36;

/* [Hidden] */
use <../Logo/logo_enh.scad>
z_base = batteria_h;                         // faccia sotto della base
z_b    = z_base + base[2];                   // faccia sopra della base
z_corn = z_b + 5.4;                          // sotto della cornice: sopra la spina JST
in_min = [-6.8, -gioco];
in_max = [base[0] + spina_jst, base[1] + gioco];
z_tetto = z_b + c3_su + 0.25;                // sotto del tetto
y_ponte = [c3[0][1] - 0.4, c3[1][1] + 0.4];
viti = [[-3.4, 3.3], [-3.4, base[1] - 3.3], [base[0] + 4.1, 3.3], [base[0] + 4.1, base[1] - 3.3]];
gvs2 = [[gvs[0][0], base[1] - gvs[1][1]], [gvs[1][0], base[1] - gvs[0][1]]];   // l'altro blocco
L_out = in_max[0] - in_min[0] + 2 * parete; W_out = in_max[1] - in_min[1] + 2 * parete;
echo(str("Scatola: ", L_out, " × ", W_out, " × ", z_tetto + tetto_s + fondo_s, " mm"));

module tondo(a, b, r) { translate(a + [r, r]) offset(r = r) square(b - a - [2 * r, 2 * r]); }
module rett(a, b, z0, z1) { translate([a[0], a[1], z0]) cube([b[0] - a[0], b[1] - a[1], z1 - z0]); }

// ---------------- Fondo ----------------
module fondo() {
  difference() {
    union() {
      difference() {
        translate([0, 0, -fondo_s]) linear_extrude(z_corn + fondo_s) tondo(in_min - [parete, parete], in_max + [parete, parete], r_spigolo);
        rett(in_min, in_max, 0, z_corn + 1);
      }
      for (v = viti) translate([v[0], v[1], 0]) cylinder(d = 6.5, h = z_corn);
      // dentini agli angoli della base (la batteria sta in mezzo)
      for (x = [0, base[0] - 3], y = [0, base[1] - 1.5]) rett([x, y], [x + 3, y + 1.5], 0, z_base);
    }
    for (v = viti) translate([v[0], v[1], 2]) cylinder(d = vite_d - 0.5, h = z_corn);
    if (logo) translate([in_min[0] - parete + 0.5, (in_min[1] + in_max[1]) / 2, z_corn / 2]) rotate([90, 0, -90])
      linear_extrude(1) logo_enh(34);
  }
}

// ---------------- Coperchio: cornice + ponte sopra la C3 ----------------
module coperchio() {
  difference() {
    union() {
      // cornice
      difference() {
        translate([0, 0, z_corn]) linear_extrude(cornice_s) tondo(in_min - [parete, parete], in_max + [parete, parete], r_spigolo);
        rett([gvs[0][0] - 1.6, gvs[0][1] - 1.6], [gvs[1][0] + 2.0, gvs2[1][1] + 1.6], z_corn - 1, z_corn + cornice_s + 1);
      }
      // fianchi del ponte (pieni) e tetto
      rett([in_min[0] - parete + 0.01, y_ponte[0]], [c3[0][0] - 0.3, y_ponte[1]], z_corn, z_tetto + tetto_s);
      rett([usb[1][0] + 0.3, y_ponte[0]], [in_max[0] + parete - 0.01, y_ponte[1]], z_corn, z_tetto + tetto_s);
      rett([in_min[0] - parete + 0.01, y_ponte[0]], [in_max[0] + parete - 0.01, y_ponte[1]], z_tetto, z_tetto + tetto_s);
    }
    // incavo nel tetto sopra la USB (più alta della C3)
    rett([usb[0][0] - 0.5, usb[0][1] - 0.5], [usb[1][0] + 0.5, usb[1][1] + 0.5], z_tetto - 1, z_b + usb[1][2] + 0.4);
    // tunnel per la spina USB-C
    translate([usb[1][0], (usb[0][1] + usb[1][1]) / 2 - 6.25, z_b + (usb[0][2] + usb[1][2]) / 2 - 3.5]) cube([20, 12.5, 7]);
    for (v = viti) {
      translate([v[0], v[1], z_corn - 1]) cylinder(d = vite_d + 0.4, h = 5);
      translate([v[0], v[1], z_corn + cornice_s - 1.2]) cylinder(d1 = vite_d + 0.4, d2 = vite_d + 3.6, h = 1.21);
    }
  }
}

// ---------------- Schede (per controllare) ----------------
module schede() {
  color("orange", 0.5) translate([0.5, 1.5, 0]) cube([base[0] - 1, base[1] - 3, batteria_h - 0.4]);   // batteria
  color("darkgreen") rett([0, 0], [base[0], base[1]], z_base, z_b);
  color("gold") { rett(gvs[0], gvs[1], z_b, z_b + gvs_h); rett(gvs2[0], gvs2[1], z_b, z_b + gvs_h); }
  color("red") rett(jst[0], jst[1], z_b, z_b + 4.87);
  color("white", 0.7) rett([jst[1][0], jst[0][1] + 1], [jst[1][0] + 6, jst[1][1] - 1], z_b, z_b + 4.5);   // spina JST
  color("black") for (y = [10, 25.2]) rett([1.58, y], [22.68, y + 2.6], z_b, z_b + 8.6);
  color("dimgray") rett(c3[0], c3[1], z_b + 11.2, z_b + c3_su);
  color("silver") translate([usb[0][0], usb[0][1], z_b + usb[0][2]]) cube(usb[1] - usb[0]);
  // connettori Dupont sulla fila di pin vicina alla C3, per controllare che ci stiano
  color("black", 0.8) for (x = [4, 7, 10]) translate([x, gvs[1][1] - 0.32 - 1.27, z_b + 2.5]) cube([2.5, 2.54, 14]);
}

if (parte == "assemblato") {
  color("whitesmoke") fondo(); color("lightblue", 0.6) coperchio();
  if (mostra_schede) schede();
} else if (parte == "fondo") {
  translate([0, 0, fondo_s]) fondo();
} else if (parte == "coperchio") {
  translate([0, 0, -z_corn]) coperchio();
} else if (parte == "stampa") {
  translate([0, 0, fondo_s]) fondo();
  translate([0, W_out + 10, -z_corn]) coperchio();
}
