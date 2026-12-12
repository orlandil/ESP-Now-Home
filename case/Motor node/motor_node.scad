// =====================================================================================================================
// ESP-NOW Home — SCATOLA DEL NODO MOTORE
// ESP32-C3 Super Mini sulla base di espansione con la LiPo sotto (come c3_node_battery) + modulo ULN2003 del 28BYJ-48
// (alimentato dalla base: provato dall'utente, va bene così). Tutte le misure sono in mm.
// Richiesta dell'utente 2026-11-29: "finestra o scasso in alto dal coperchio per inserire il connettore del motore".
// =====================================================================================================================
//
// COM'È FATTA
// - Il modulo ULN2003 appoggia su 4 piedini stampati (3 mm, con un perno nei suoi fori) e lo tengono giù le nervature
//   sotto il coperchio: niente colonnine né viti per il modulo.
// - Connettore del motore vicino alla parete di sinistra: intaglio nella parete + scasso nel coperchio. La spina si
//   prende di lato con le dita, si infila dall'alto e il cavo esce dallo scasso (da lì si vedono anche i 4 LED).
// - La C3 come nella scatolina a batteria: LiPo sotto la base (5 mm), base su 4 dentini, due nervature del coperchio
//   la tengono giù (sul lato lontano dalla USB, dove non ci sono pulsanti); spina JST con il suo spazio; USB-C dal fianco.
// - Collegamenti interni con cavetti Dupont femmina-femmina: GPIO4,5,6,7 → IN1..IN4, V e G della base → + e − del
//   modulo. Passaggio sfondabile per i fili dei finecorsa (GPIO3 chiuso, GPIO10 aperto).
// - Coperchio con 4 viti M3 × 10 autofilettanti.
// Misure: ULN2003 da case/models/ULN2003-driver.step; base della C3 dal modello di EdwinSSHz (CC-BY-SA 4.0).
//
// DISPOSIZIONE (vista dall'alto)
//   x = 0 a sinistra: [connettore motore | modulo ULN2003] [base C3 + LiPo sotto] [spina JST] → USB-C a destra
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export (3MF o STL):
//     "fondo" (sul piatto così com'è) · "coperchio" (già girato a faccia in giù: le nervature vengono in alto) ·
//     "stampa" (tutti e due) · "assemblato" (per controllare, con le schede colorate).
//   I valori cambiati nel Customizer non vengono scritti nel file: quelli giusti vanno riportati qui sotto.
//
// SISTEMA DI RIFERIMENTO
//   Origine = angolo interno davanti a sinistra, z = 0 sul fondo interno. x lungo la scatola, y di traverso, z in alto.
//   La C3 è descritta rispetto all'angolo della sua base (base_o); il connettore del motore rispetto al centro del
//   modulo ULN2003 (uln_c).
//
// MODIFICHE TIPICHE
//   - Il connettore del motore non è nello scasso: "conn" (rispetto al centro del modulo).
//   - La spina con i cavetti Dupont non ci sta in altezza: alto_dupont (alza tutta la scatola).
//   - I perni non entrano nei fori del modulo: uln_fori (interasse) o il diametro del perno (2,5) in fondo().
// =====================================================================================================================

/* [Cosa disegnare] */
// Cosa disegnare: assemblato = per controllare; fondo / coperchio = un pezzo da esportare; stampa = tutti e due
parte = "assemblato"; // [assemblato, fondo, coperchio, stampa]
// Solo in "assemblato": mostra le schede (colorate, non si stampano)
mostra_schede = true;

/* [Misure] */
// Circuito del modulo ULN2003: lungo, largo, spessore
uln = [35.1, 31.5, 1.5];
// Interasse dei 4 fori Ø 3 del modulo (ci entrano i perni dei piedini)
uln_fori = [30.24, 26.36];
// Connettore del motore: [angolo min], [angolo max] rispetto al centro del modulo
conn = [[-11, -13.95], [-3, 6.07]];
// Altezza del connettore del motore sopra la faccia sotto del modulo
conn_h = 8.75;
// Posizione dei LED del modulo (stanno tra il connettore e il bordo); solo come promemoria
led_x = -13.45;
// Altezza dei piedini su cui appoggia il modulo
piedino_h = 3;
// Spazio sotto la base della C3 per la batteria
batteria_h = 5;
// Base di espansione della C3: larga, lunga, spessore
base = [22.83, 37.83, 1.62];
// Circuito della C3 in pianta rispetto alla base: [angolo min], [angolo max]
c3   = [[-0.32, 9.88], [22.70, 27.95]];
// Cima della C3 sopra la base
c3_su = 14.16;
// USB-C rispetto alla base: [angolo min x, y, z], [angolo max x, y, z]
usb  = [[16.54, 14.35, 12.09], [24.05, 23.48, 15.34]];
// Spazio per la spina JST oltre il bordo della base
spina_jst = 7.5;
// Altezza dei cavetti Dupont infilati sui pin, con la piega del filo (decide l'altezza interna)
alto_dupont = 22;
// Spessore delle pareti
parete = 2;
// Spessore del fondo
fondo_s = 2;
// Spessore del coperchio
coperchio_s = 2;
// Gioco tra coperchio e pareti
gioco = 0.4;
// Diametro delle viti (M3 autofilettanti)
vite_d = 3;
// Raggio degli spigoli verticali
r_spigolo = 3;
// Logo inciso sul fianco sì / no
logo = true;
// Numero di lati dei cerchi
$fn = 36;

/* [Hidden] */
use <../Logo/logo_enh.scad>
lato = 3.4;                                   // spazio lungo i fianchi per le colonnine delle viti
// Larghezza interna: il più largo tra modulo e base, più lo spazio per le colonnine
W_in = max(uln[1], base[1]) + 2 * lato + 2 * gioco;
uln_c = [0.3 + uln[0] / 2, W_in / 2];         // centro del modulo (a 0,3 mm dalla parete sinistra)
base_o = [uln_c[0] + uln[0] / 2 + 3, (W_in - base[1]) / 2];   // angolo della base della C3 (3 mm dopo il modulo)
L_in = base_o[0] + base[0] + spina_jst;       // lunghezza interna: fino alla spina JST
z_b = batteria_h + base[2];                   // sopra della base della C3
// Altezza interna: deve starci il più alto tra C3 e modulo, con i cavetti Dupont infilati
H_in = max(z_b + alto_dupont, piedino_h + uln[2] + alto_dupont);
// Centri delle 4 viti: 2 sui fianchi a metà del modulo, 2 negli angoli dalla parte della C3
viti = [[uln_c[0], lato / 2 + 0.6], [uln_c[0], W_in - lato / 2 - 0.6], [L_in - 3.5, 3.5], [L_in - 3.5, W_in - 3.5]];
// Connettore del motore in coordinate della scatola: cx = [x min, x max], cy = [y min, y max]
cx = [uln_c[0] + conn[0][0], uln_c[0] + conn[1][0]]; cy = [uln_c[1] + conn[0][1], uln_c[1] + conn[1][1]];
echo(str("Scatola: ", L_in + 2 * parete, " × ", W_in + 2 * parete, " × ", H_in + fondo_s + coperchio_s, " mm"));

// Rettangolo 2D con gli angoli arrotondati di raggio r, dall'angolo a all'angolo b
module tondo(a, b, r) { translate(a + [r, r]) offset(r = r) square(b - a - [2 * r, 2 * r]); }
// Parallelepipedo dall'angolo a all'angolo b in pianta, da z0 a z1
module rett(a, b, z0, z1) { translate([a[0], a[1], z0]) cube([b[0] - a[0], b[1] - a[1], z1 - z0]); }
// Centri dei 4 fori del modulo ULN2003
function fori_uln() = [for (sx = [-1, 1], sy = [-1, 1]) uln_c + [sx * uln_fori[0] / 2, sy * uln_fori[1] / 2]];

// ---------------- Fondo ----------------
module fondo() {
  difference() {
    union() {
      // guscio: pianta arrotondata estrusa, meno l'interno
      difference() {
        translate([0, 0, -fondo_s]) linear_extrude(H_in + fondo_s) tondo([-parete, -parete], [L_in + parete, W_in + parete], r_spigolo);
        rett([0, 0], [L_in, W_in], 0, H_in + 1);
      }
      // colonnine delle viti del coperchio (stampate con il fondo)
      for (v = viti) translate([v[0], v[1], 0]) cylinder(d = 6.5, h = H_in);
      // piedini del modulo (Ø 6) con il perno (Ø 2,5) nei suoi fori
      for (f = fori_uln()) translate([f[0], f[1], 0]) { cylinder(d = 6, h = piedino_h); cylinder(d = 2.5, h = piedino_h + uln[2] + 1); }
      // dentini agli angoli della base della C3 (la batteria sta in mezzo)
      for (x = [0, base[0] - 3], y = [0, base[1] - 1.5]) rett(base_o + [x, y], base_o + [x + 3, y + 1.5], 0, batteria_h);
    }
    // fori delle viti, profondi 10 mm dalla cima delle colonnine
    for (v = viti) translate([v[0], v[1], H_in - 10]) cylinder(d = vite_d - 0.5, h = 11);
    // intaglio nella parete di sinistra davanti al connettore del motore (dai 4 mm sopra il modulo fino in cima)
    rett([-parete - 1, cy[0] - 1], [1, cy[1] + 1], piedino_h + uln[2] + 4, H_in + 1);
    // USB-C della C3 sul fianco destro (12,5 × 7)
    translate([L_in - 1, base_o[1] + (usb[0][1] + usb[1][1]) / 2 - 6.25, z_b + (usb[0][2] + usb[1][2]) / 2 - 3.5]) cube([parete + 2, 12.5, 7]);
    // passaggio sfondabile per i fili dei finecorsa (pellicola da 0,4 mm verso fuori)
    translate([base_o[0] + 8, -parete + 0.4, H_in - 6]) cube([8, parete, 3.5]);
    // logo inciso 0,5 mm sul fianco dietro
    if (logo) translate([(L_in) / 2, W_in + parete - 0.5, H_in / 2]) rotate([90, 0, 180]) linear_extrude(1) logo_enh(48);
  }
}

// ---------------- Coperchio ----------------
// Disegnato al suo posto (piastra da H_in a H_in + coperchio_s), le nervature scendono verso il basso.
module coperchio() {
  difference() {
    union() {
      translate([0, 0, H_in]) linear_extrude(coperchio_s) tondo([-parete, -parete], [L_in + parete, W_in + parete], r_spigolo);
      // bordino alto 2 e spesso 1,2 che lo centra (interrotto attorno alle colonnine delle viti)
      difference() {
        rett([gioco, gioco], [L_in - gioco, W_in - gioco], H_in - 2, H_in + 0.01);
        rett([gioco + 1.2, gioco + 1.2], [L_in - gioco - 1.2, W_in - gioco - 1.2], H_in - 3, H_in + 1);
        for (v = viti) translate([v[0], v[1], H_in - 3]) cylinder(d = 7, h = 4);
      }
      // nervature che tengono giù il modulo: tubetti sopra 3 dei 4 fori (il quarto è nello scasso), con un incavo
      // per la punta del perno
      for (f = fori_uln()) if (!(f[0] < cx[1] + 2 && f[1] > cy[0] - 2 && f[1] < cy[1] + 2))
        translate([f[0], f[1], piedino_h + uln[2] + 0.1]) difference() { cylinder(d = 5, h = H_in - piedino_h - uln[2]); cylinder(d = 2.8, h = 3); }
      // e la C3 (due pioli sul lato lontano dalla USB)
      for (y = [c3[0][1] + 1, c3[1][1] - 1]) translate([base_o[0] + 1.5, base_o[1] + y, z_b + c3_su + 0.1]) cylinder(d = 3, h = H_in - z_b - c3_su);
    }
    // scasso per la spina del motore (aperto verso la parete di sinistra)
    rett([-parete - 1, cy[0] - 1], [cx[1] + 1, cy[1] + 1], H_in - 3, H_in + coperchio_s + 1);
    // viti: foro passante e svasatura per la testa
    for (v = viti) {
      translate([v[0], v[1], H_in - 1]) cylinder(d = vite_d + 0.4, h = coperchio_s + 2);
      translate([v[0], v[1], H_in + coperchio_s - 1.2]) cylinder(d1 = vite_d + 0.4, d2 = vite_d + 3.6, h = 1.21);
    }
  }
}

// ---------------- Schede (solo per controllare, non si stampano) ----------------
module schede() {
  color("blue", 0.7) translate([uln_c[0] - uln[0] / 2, uln_c[1] - uln[1] / 2, piedino_h]) cube(uln);                       // modulo ULN2003
  color("white") rett([cx[0], cy[0]], [cx[1], cy[1]], piedino_h, piedino_h + conn_h);                                       // connettore
  color("black") rett([cx[0] + 1, cy[0] + 1], [cx[1] - 1, cy[1] - 1], piedino_h + conn_h, piedino_h + conn_h + 8);   // spina
  color("dimgray") rett([uln_c[0] - 2.6, uln_c[1] - 14.2], [uln_c[0] + 7.4, uln_c[1] + 6.2], piedino_h, piedino_h + 9.3); // chip
  color("orange", 0.5) translate([base_o[0] + 0.5, base_o[1] + 1.5, 0]) cube([base[0] - 1, base[1] - 3, batteria_h - 0.4]);  // batteria
  color("darkgreen") translate([base_o[0], base_o[1], batteria_h]) cube(base);                                               // base
  color("gold") for (y = [2.45, base[1] - 8.19]) rett(base_o + [2.81, y], base_o + [21.34, y + 5.74], z_b, z_b + 8.74);     // pin G-V-S
  color("dimgray") rett(base_o + c3[0], base_o + c3[1], z_b + 11.2, z_b + c3_su);                                            // C3
  color("silver") translate([base_o[0] + usb[0][0], base_o[1] + usb[0][1], z_b + usb[0][2]]) cube(usb[1] - usb[0]);         // USB-C
}

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  color("whitesmoke") fondo(); color("lightblue", 0.5) coperchio();
  if (mostra_schede) schede();
} else if (parte == "fondo") {
  // alzato di fondo_s, così il fondo sta sul piatto (z = 0)
  translate([0, 0, fondo_s]) fondo();
} else if (parte == "coperchio") {
  // capovolto: la faccia esterna sul piatto, le nervature in alto
  translate([0, 0, H_in + coperchio_s]) mirror([0, 0, 1]) coperchio();
} else if (parte == "stampa") {
  translate([0, 0, fondo_s]) fondo();
  translate([0, W_in + 2 * parete + 10, H_in + coperchio_s]) mirror([0, 0, 1]) coperchio();
}
