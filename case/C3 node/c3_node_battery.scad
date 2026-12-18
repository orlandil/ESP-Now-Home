// =====================================================================================================================
// ESP-NOW Home — SCATOLINA DEL NODO C3 A BATTERIA
// Super Mini sulla sua base di espansione ("ESP32-C3 Expansion Board", pettini G-V-S maschi e JST della batteria),
// LiPo piatta sotto la base. Tutte le misure sono in mm.
// Misure dal modello 3D di EdwinSSHz (case/models/esp32-c3_supermini_board_with_expansion_shield.glb, CC-BY-SA 4.0,
// scala 1 unità = 5,40 mm).
// =====================================================================================================================
//
// COM'È FATTA (decisa con l'utente il 2026-11-29)
// - sotto, 5 mm per la batteria; la base appoggia su 4 dentini agli angoli;
// - coperchio a cornice: i due blocchi di pin G-V-S restano A VISTA (si collegano i sensori con cavetti Dupont
//   femmina-femmina), sopra la C3 passa un PONTE sorretto solo dai fianchi: tra pettini e C3 ci sono 1,7 mm e i
//   connettori Dupont della fila vicina ci devono stare, quindi niente pareti lì;
// - la spina JST sporge dal bordo della base (spazio sotto la cornice); la USB-C, sullo stesso lato ma più in alto,
//   si raggiunge da un tunnel nel fianco del ponte;
// - 4 viti M3 × 12 autofilettanti agli angoli. Per BOOT si toglie il coperchio.
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export (3MF o STL):
//     "fondo" (sul piatto così com'è) · "coperchio" (con la cornice sul piatto: il tetto del ponte, ~33 mm, si
//     stampa a ponte) · "stampa" (tutti e due) · "assemblato" (per controllare, con le schede colorate).
//   Le schede si vedono in tutte le viste tranne "stampa": per esportare solo "fondo" o solo "coperchio" togli
//   prima la spunta a mostra_schede, se no finiscono nel file.
//   I valori cambiati nel Customizer non vengono scritti nel file: quelli giusti vanno riportati qui sotto.
//
// SISTEMA DI RIFERIMENTO
//   Origine = angolo della base di espansione (in pianta), z = 0 sul fondo interno.
//   x lungo il lato corto della base (verso la USB-C e la spina JST), y lungo il lato lungo, z in alto.
//   Le misure dei componenti (gvs, c3, usb, jst) sono [angolo min, angolo max] rispetto alla base, come nel
//   modello 3D; le z di usb sono sopra la faccia della base.
//
// MODIFICHE TIPICHE
//   - Batteria più spessa: batteria_h (tutta la scatola si alza).
//   - La USB-C non è allineata con il tunnel: "usb" (posizione della presa sulla base).
//   - La spina JST non ci sta: spina_jst (spazio oltre il bordo della base).
//   - Viti in un altro punto: la lista "viti".
// =====================================================================================================================

/* [Cosa disegnare] */
// Cosa disegnare: assemblato = per controllare; fondo / coperchio = un pezzo da esportare; stampa = tutti e due
parte = "assemblato"; // [assemblato, fondo, coperchio, stampa]
// Mostra base, C3 e batteria colorate in tutte le viste tranne "stampa" (per esportare un pezzo da solo: togli la spunta)
mostra_schede = true;

/* [Misure] */
// Spazio sotto la base per la batteria
batteria_h = 5;
// Base di espansione: larga (x), lunga (y), spessore
base = [22.83, 37.83, 1.62];
// Blocco di pin G-V-S vicino a y = 0: [angolo min, angolo max] in pianta (l'altro blocco è simmetrico)
gvs  = [[2.81, 2.45], [21.34, 8.19]];
// Altezza della punta dei pin G-V-S sopra la base
gvs_h = 8.74;
// Circuito della C3 in pianta: [angolo min, angolo max]
c3   = [[-0.32, 9.88], [22.70, 27.95]];
// Cima della C3 sopra la base
c3_su = 14.16;
// USB-C rispetto alla base: [angolo min x, y, z], [angolo max x, y, z]
usb  = [[16.54, 14.35, 12.09], [24.05, 23.48, 15.34]];
// Connettore JST della batteria in pianta (alto 4,87)
jst  = [[14.81, 13.18], [22.53, 21.2]];
// Spazio per la spina JST oltre il bordo della base
spina_jst = 7.5;
// Spessore delle pareti
parete = 2;
// Spessore del fondo
fondo_s = 2;
// Spessore della cornice del coperchio
cornice_s = 1.6;
// Spessore del tetto del ponte sopra la C3
tetto_s = 2.4;
// Gioco tra la base e le pareti
gioco = 0.4;
// Diametro delle viti (M3 autofilettanti)
vite_d = 3;
// Raggio degli spigoli verticali
r_spigolo = 3;
// Logo inciso sul fianco sì / no
logo = true;
// Larghezza del logo (simbolo + scritta): se è più di quella che ci sta viene ridotta (la console dice il massimo)
logo_largo = 34; // [20:1:100]
// Profondità dell'incisione (pareti e coperchi sono spessi 2): più profonda si vede di più
logo_prof = 0.5; // [0.2:0.1:1.2]
// Numero di lati dei cerchi
$fn = 36;

/* [Hidden] */
use <../Logo/logo_enh.scad>
z_base = batteria_h;                         // faccia sotto della base
z_b    = z_base + base[2];                   // faccia sopra della base
z_corn = z_b + 5.4;                          // sotto della cornice: sopra la spina JST (= cima delle pareti del fondo)
// Angoli dello spazio interno: a sinistra 6,8 mm per le viti, a destra lo spazio per la spina JST
in_min = [-6.8, -gioco];
in_max = [base[0] + spina_jst, base[1] + gioco];
z_tetto = z_b + c3_su + 0.25;                // sotto del tetto (0,25 sopra la C3)
y_ponte = [c3[0][1] - 0.4, c3[1][1] + 0.4];  // il ponte copre la C3 in y, con 0,4 di gioco
// Centri delle 4 viti: 2 a sinistra della base, 2 a destra (oltre il bordo, accanto alla spina JST)
viti = [[-3.4, 3.3], [-3.4, base[1] - 3.3], [base[0] + 4.1, 3.3], [base[0] + 4.1, base[1] - 3.3]];
gvs2 = [[gvs[0][0], base[1] - gvs[1][1]], [gvs[1][0], base[1] - gvs[0][1]]];   // l'altro blocco di pin G-V-S
// Misure esterne in pianta
L_out = in_max[0] - in_min[0] + 2 * parete; W_out = in_max[1] - in_min[1] + 2 * parete;
echo(str("Scatola: ", L_out, " × ", W_out, " × ", z_tetto + tetto_s + fondo_s, " mm"));

// Il logo più largo che ci sta sul fianco sinistro (tra gli spigoli tondi, 0,5 mm dal bordo sopra)
logo_max = floor(min(W_out - 2 * r_spigolo, 5.28 * (z_corn - 1)));
logo_l = min(logo_largo, logo_max);          // larghezza usata davvero
if (logo) echo(str("Logo: largo ", logo_l, " mm, alto ", logo_l / 5.28, " (massimo ", logo_max, "), inciso ", logo_prof));

// Rettangolo 2D con gli angoli arrotondati di raggio r, dall'angolo a all'angolo b
module tondo(a, b, r) { translate(a + [r, r]) offset(r = r) square(b - a - [2 * r, 2 * r]); }
// Parallelepipedo dall'angolo a all'angolo b in pianta, da z0 a z1
module rett(a, b, z0, z1) { translate([a[0], a[1], z0]) cube([b[0] - a[0], b[1] - a[1], z1 - z0]); }

// ---------------- Fondo ----------------
// Guscio fino a z_corn, colonnine delle viti, dentini su cui appoggia la base.
module fondo() {
  difference() {
    union() {
      difference() {
        translate([0, 0, -fondo_s]) linear_extrude(z_corn + fondo_s) tondo(in_min - [parete, parete], in_max + [parete, parete], r_spigolo);
        rett(in_min, in_max, 0, z_corn + 1);
      }
      for (v = viti) translate([v[0], v[1], 0]) cylinder(d = 6.5, h = z_corn);
      // dentini 3 × 1,5 agli angoli della base, alti batteria_h (la batteria sta in mezzo)
      for (x = [0, base[0] - 3], y = [0, base[1] - 1.5]) rett([x, y], [x + 3, y + 1.5], 0, z_base);
    }
    // fori delle viti (vite_d - 0,5 per l'autofilettante), chiusi sotto per 2 mm
    for (v = viti) translate([v[0], v[1], 2]) cylinder(d = vite_d - 0.5, h = z_corn);
    // logo inciso sul fianco sinistro
    if (logo) translate([in_min[0] - parete + logo_prof, (in_min[1] + in_max[1]) / 2, z_corn / 2]) rotate([90, 0, -90])
      linear_extrude(logo_prof + 1) logo_enh(logo_l);
  }
}

// ---------------- Coperchio: cornice + ponte sopra la C3 ----------------
module coperchio() {
  difference() {
    union() {
      // cornice: piastra con un'apertura grande quanto i due blocchi di pin G-V-S (che restano a vista)
      difference() {
        translate([0, 0, z_corn]) linear_extrude(cornice_s) tondo(in_min - [parete, parete], in_max + [parete, parete], r_spigolo);
        rett([gvs[0][0] - 1.6, gvs[0][1] - 1.6], [gvs[1][0] + 2.0, gvs2[1][1] + 1.6], z_corn - 1, z_corn + cornice_s + 1);
      }
      // fianchi del ponte (pieni, a sinistra della C3 e a destra della USB) e tetto
      rett([in_min[0] - parete + 0.01, y_ponte[0]], [c3[0][0] - 0.3, y_ponte[1]], z_corn, z_tetto + tetto_s);
      rett([usb[1][0] + 0.3, y_ponte[0]], [in_max[0] + parete - 0.01, y_ponte[1]], z_corn, z_tetto + tetto_s);
      rett([in_min[0] - parete + 0.01, y_ponte[0]], [in_max[0] + parete - 0.01, y_ponte[1]], z_tetto, z_tetto + tetto_s);
    }
    // incavo nel tetto sopra la USB (più alta della C3)
    rett([usb[0][0] - 0.5, usb[0][1] - 0.5], [usb[1][0] + 0.5, usb[1][1] + 0.5], z_tetto - 1, z_b + usb[1][2] + 0.4);
    // tunnel per la spina USB-C nel fianco destro del ponte (12,5 × 7)
    translate([usb[1][0], (usb[0][1] + usb[1][1]) / 2 - 6.25, z_b + (usb[0][2] + usb[1][2]) / 2 - 3.5]) cube([20, 12.5, 7]);
    // viti: foro passante e svasatura per la testa
    for (v = viti) {
      translate([v[0], v[1], z_corn - 1]) cylinder(d = vite_d + 0.4, h = 5);
      translate([v[0], v[1], z_corn + cornice_s - 1.2]) cylinder(d1 = vite_d + 0.4, d2 = vite_d + 3.6, h = 1.21);
    }
  }
}

// ---------------- Schede (solo per controllare, non si stampano) ----------------
module schede() {
  color("orange", 0.5) translate([0.5, 1.5, 0]) cube([base[0] - 1, base[1] - 3, batteria_h - 0.4]);   // batteria
  color("darkgreen") rett([0, 0], [base[0], base[1]], z_base, z_b);                                    // base
  color("gold") { rett(gvs[0], gvs[1], z_b, z_b + gvs_h); rett(gvs2[0], gvs2[1], z_b, z_b + gvs_h); }   // pin G-V-S
  color("red") rett(jst[0], jst[1], z_b, z_b + 4.87);                                                  // JST
  color("white", 0.7) rett([jst[1][0], jst[0][1] + 1], [jst[1][0] + 6, jst[1][1] - 1], z_b, z_b + 4.5);   // spina JST
  color("black") for (y = [10, 25.2]) rett([1.58, y], [22.68, y + 2.6], z_b, z_b + 8.6);               // pettini della C3
  color("dimgray") rett(c3[0], c3[1], z_b + 11.2, z_b + c3_su);                                        // C3
  color("silver") translate([usb[0][0], usb[0][1], z_b + usb[0][2]]) cube(usb[1] - usb[0]);            // USB-C
  // connettori Dupont sulla fila di pin vicina alla C3, per controllare che ci stiano
  color("black", 0.8) for (x = [4, 7, 10]) translate([x, gvs[1][1] - 0.32 - 1.27, z_b + 2.5]) cube([2.5, 2.54, 14]);
}

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  color("whitesmoke") fondo(); color("lightblue", 0.6) coperchio();
  if (mostra_schede) schede();
} else if (parte == "fondo") {
  // alzato di fondo_s, così il fondo sta sul piatto (z = 0)
  translate([0, 0, fondo_s]) { fondo(); if (mostra_schede) schede(); }
} else if (parte == "coperchio") {
  // abbassato: la cornice sul piatto, il ponte verso l'alto
  translate([0, 0, -z_corn]) { coperchio(); if (mostra_schede) schede(); }
} else if (parte == "stampa") {
  translate([0, 0, fondo_s]) fondo();
  translate([0, W_out + 10, -z_corn]) coperchio();
}
