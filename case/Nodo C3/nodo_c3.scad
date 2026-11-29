// ESP-NOW Home — scatolina dei nodi con ESP32-C3 Super Mini (versione USB, senza base di espansione)
//
// Com'è fatta (decisa con l'utente il 2026-11-29):
// - una millefori (13 × 25 fori, ~33 × 64 mm, ritagliata da quella dell'utente) appoggiata su 4 colonnine;
// - SOTTO la millefori, a un capo e di traverso, la C3 capovolta su due pettini femmina (si toglie per riprogrammarla
//   o cambiarla): USB-C su un fianco, antenna verso l'altro fianco;
// - SOPRA, all'altro capo, i pettini femmina delle prese, che passano dalle fessure del coperchio e sporgono 0,5 mm:
//   i moduli dei sensori si innestano lì e restano in aria, lontani dalla C3 che scalda;
// - coperchio piatto con 4 viti M3 × 20 autofilettanti (attraverso coperchio, distanziali e millefori, nelle colonnine);
// - feritoie in basso dal lato della C3 e uscite sul coperchio sopra di lei: l'aria calda esce lontano dalle prese.
//
// Prese (fori della griglia: i lungo la scatola da 0 a 24, j in largo da 0 a 12, foro 0,0 = angolo con la vite):
//   I2C ×3 a 4 pin, colonne i = 12, 15, 18, fori j = 4..7: VCC, GND, SCL, SDA   (GPIO7 SCL, GPIO6 SDA)
//   colonna i = 21, tre prese a 3 pin, ciascuna VCC, SEGNALE, GND:
//     j = 1..3  DS18B20 / DHT (GPIO10, pull-up 4,7 kΩ verso VCC sulla millefori)
//     j = 5..7  microfono MAX4466 (GPIO1)
//     j = 9..11 PIR / reed (GPIO3)
//   Un modulo con i pin in un altro ordine si collega con cavetti Dupont.
// C3: file di pin alle colonne i = 2 e i = 8, fori j = 1..8; la USB-C verso j = 0.
// "parte = dima" disegna la millefori 1:1 con i fori da usare: esportala in SVG/PDF e stampala al 100 %.
//
// Stampa: fondo sul piatto; coperchio a faccia in giù (scritte e fessure vengono pulite). PLA va bene (la C3 scalda poco).

/* [Cosa disegnare] */
parte = "assemblato"; // [assemblato, fondo, coperchio, stampa, dima]
mostra_schede = true;
sezione = false;

/* [Misure] */
passo = 2.54;
fori  = [25, 13];          // fori della millefori (lungo, largo)
margine = 1.3;             // dal bordo della millefori al centro del primo foro
mf_s  = 1.6;
c3    = [18, 22.52, 1.0];  // Super Mini: largo (lungo la scatola), lungo (di traverso), spessore
pett_f = 8.5;              // pettini femmina (C3 e prese)
pett_m = 2.5;              // plastica dei pettini maschi saldati sulla C3
c3_comp = 3.2;             // componenti della C3 (la USB-C è la più alta)
usb_presa = [12.5, 7.5];   // apertura per la spina USB-C (largo, alto)
parete = 2;
fondo_s = 2;
coperchio_s = 2;
sporge = 0.5;              // le prese escono dal coperchio di tanto
gioco = 0.4;
vite_d = 3;
r_spigolo = 3;
logo = true;
$fn = 36;

/* [Hidden] */
use <../Logo/logo_enh.scad>
L = (fori[0] - 1) * passo; W = (fori[1] - 1) * passo;      // da foro a foro
mf_min = [-margine, -margine]; mf_max = [L + margine, W + margine];
in_min = mf_min - [gioco, gioco]; in_max = mf_max + [gioco, gioco];
z_mf   = pett_f + pett_m + c3[2] + c3_comp + 3.3;          // faccia sotto della millefori (3,3 mm d'aria sotto la USB)
z_mf_su = z_mf + mf_s;
z_presa = z_mf_su + pett_f;                                // cima delle prese
z_cop  = z_presa - sporge;                                 // faccia sopra del coperchio
z_muro = z_cop - coperchio_s;                              // cima delle pareti del fondo
c3_x = 5 * passo; c3_y = 4.5 * passo;                      // centro della C3 (file a i = 2 e 8, fori j = 1..8)
z_c3   = z_mf - pett_f - pett_m;                           // faccia della C3 verso i pettini
z_usb  = z_c3 - c3[2] - c3_comp / 2;
viti = [[0, 0], [24, 0], [0, 12], [24, 12]];
prese = [   // [colonna i, primo foro j, n. pin, etichetta]
  [12, 4, 4, "I2C"], [15, 4, 4, "I2C"], [18, 4, 4, "I2C"],
  [21, 1, 3, "1W"], [21, 5, 3, "MIC"], [21, 9, 3, "PIR"]];
echo(str("Scatola: ", in_max[0] - in_min[0] + 2 * parete, " × ", in_max[1] - in_min[1] + 2 * parete, " × ", z_cop + fondo_s, " mm"));

function pt(i, j) = [i * passo, j * passo];
module tondo(a, b, r) { translate(a + [r, r]) offset(r = r) square(b - a - [2 * r, 2 * r]); }

// ---------------- Fondo ----------------
module fondo() {
  difference() {
    union() {
      difference() {
        translate([0, 0, -fondo_s]) linear_extrude(z_muro + fondo_s) tondo(in_min - [parete, parete], in_max + [parete, parete], r_spigolo);
        translate([in_min[0], in_min[1], 0]) cube([in_max[0] - in_min[0], in_max[1] - in_min[1], z_muro + 1]);
      }
      for (v = viti) translate(concat(pt(v[0], v[1]), 0)) cylinder(d = 6.5, h = z_mf);
    }
    for (v = viti) translate(concat(pt(v[0], v[1]), 2)) cylinder(d = vite_d - 0.5, h = z_mf);
    // USB-C sul fianco j = 0
    translate([c3_x - usb_presa[0] / 2, in_min[1] - parete - 1, z_usb - usb_presa[1] / 2]) cube([usb_presa[0], parete + 2, usb_presa[1]]);
    // fessura nel fondo sotto i pulsanti BOOT/RST (vicino alla USB): si preme con uno stuzzicadenti
    translate([c3_x - 7, c3_y - c3[1] / 2 + 1, -fondo_s - 1]) cube([14, 4, fondo_s + 2]);
    // prese d'aria in basso sulla testata e sui fianchi dal lato della C3
    for (k = [0 : 4]) translate([in_min[0] - parete - 1, 4 + k * 5, 1.5]) cube([parete + 2, 2, 8]);
    for (y = [in_min[1] - parete - 1, in_max[1] - 1], k = [0 : 2]) translate([5 + k * 5, y, 1.5]) cube([2, parete + 2, 8]);
    // logo sul fianco dal lato dell'antenna
    if (logo) translate([(in_min[0] + in_max[0]) / 2 + 6, in_max[1] + parete - 0.5, (z_muro - fondo_s) / 2]) rotate([90, 0, 180])
      linear_extrude(1) logo_enh(45);
  }
}

// ---------------- Coperchio ----------------
module coperchio() {
  difference() {
    union() {
      translate([0, 0, z_muro]) linear_extrude(coperchio_s) tondo(in_min - [parete, parete], in_max + [parete, parete], r_spigolo);
      // distanziali che tengono giù la millefori
      // (tagliati a filo dell'interno: le viti sono negli angoli della millefori, vicino alle pareti)
      intersection() {
        for (v = viti) translate(concat(pt(v[0], v[1]), z_mf_su)) cylinder(d = 6.5, h = z_muro - z_mf_su + 0.01);
        translate([in_min[0] + gioco, in_min[1] + gioco, 0]) cube([in_max[0] - in_min[0] - 2 * gioco, in_max[1] - in_min[1] - 2 * gioco, 100]);
      }
      // bordino che centra il coperchio nel fondo
      translate([0, 0, z_muro - 2]) difference() {
        translate([in_min[0] + gioco, in_min[1] + gioco, 0]) cube([in_max[0] - in_min[0] - 2 * gioco, in_max[1] - in_min[1] - 2 * gioco, 2.01]);
        translate([in_min[0] + gioco + 1.2, in_min[1] + gioco + 1.2, -1]) cube([in_max[0] - in_min[0] - 2 * gioco - 2.4, in_max[1] - in_min[1] - 2 * gioco - 2.4, 4]);
      }
    }
    for (v = viti) {
      translate(concat(pt(v[0], v[1]), z_mf)) cylinder(d = vite_d + 0.4, h = 20);
      translate(concat(pt(v[0], v[1]), z_cop - 1.2)) cylinder(d1 = vite_d + 0.4, d2 = vite_d + 3.6, h = 1.21);   // svasatura
    }
    // fessure delle prese (pettine 2,5 × n·2,54 + gioco)
    for (p = prese) translate([p[0] * passo - 1.25 - 0.2, p[1] * passo - 1.27 - 0.2, z_muro - 1])
      cube([2.5 + 0.4, p[2] * passo + 0.4, coperchio_s + 2]);
    // uscite dell'aria sopra la C3
    for (k = [0 : 3]) translate([2.5 + k * 4.5, c3_y - 8, z_muro - 1]) cube([1.8, 16, coperchio_s + 2]);
    // etichette incise accanto alle prese e triangolino sul VCC
    for (p = prese) {
      translate([p[0] * passo + 2.2, p[1] * passo + (p[2] - 1) * passo / 2, z_cop - 0.5]) linear_extrude(1)
        rotate(90) text(p[3], size = 2.6, halign = "center", valign = "top", font = "Liberation Sans:style=Bold");
      translate([p[0] * passo, p[1] * passo - 2.4, z_cop - 0.5]) linear_extrude(1) polygon([[-1, -0.9], [1, -0.9], [0, 0.6]]);
    }
  }
}

// ---------------- Schede (per controllare) ----------------
module schede() {
  color("green", 0.5) translate([mf_min[0], mf_min[1], z_mf]) cube([mf_max[0] - mf_min[0], mf_max[1] - mf_min[1], mf_s]);
  color("black", 0.8) for (i = [2, 8]) translate([i * passo - 1.25, passo - 1.27, z_mf - pett_f]) cube([2.5, 8 * passo, pett_f]);
  color("dimgray") translate([c3_x - c3[0] / 2, c3_y - c3[1] / 2, z_c3 - c3[2]]) cube(c3);
  color("silver") translate([c3_x - 4.5, c3_y - c3[1] / 2 - 0.6, z_c3 - c3[2] - c3_comp]) cube([9, 7.5, c3_comp]);
  color("black", 0.8) for (p = prese) translate([p[0] * passo - 1.25, p[1] * passo - 1.27, z_mf_su]) cube([2.5, p[2] * passo, pett_f]);
  // un modulo I2C innestato, per vedere quanto sporge
  color("royalblue", 0.6) translate([12 * passo - 0.8, 4 * passo - 3, z_presa + 2.5]) cube([1.6, 13, 11]);
}

// ---------------- Dima della millefori (1:1) ----------------
module dima() {
  difference() {
    translate(mf_min) square(mf_max - mf_min);
    translate(mf_min + [0.3, 0.3]) square(mf_max - mf_min - [0.6, 0.6]);
  }
  for (i = [0 : fori[0] - 1], j = [0 : fori[1] - 1]) translate(pt(i, j)) circle(d = 0.5, $fn = 8);
  for (v = viti) translate(pt(v[0], v[1])) difference() { circle(d = 3.4); circle(d = 2.8); }
  for (i = [2, 8], j = [1 : 8]) translate(pt(i, j)) difference() { square(1.6, center = true); square(1.1, center = true); }   // C3 (sotto)
  for (p = prese, k = [0 : p[2] - 1]) translate(pt(p[0], p[1] + k)) circle(d = k == 0 ? 1.8 : 1.3, $fn = 16);               // prese (sopra)
  for (p = prese) translate(pt(p[0], p[1]) + [2, -1]) text(p[3], size = 1.6);
  translate(pt(2, 9.6)) text("C3 sotto (USB verso j=0)", size = 1.4);
  translate([mf_min[0], mf_min[1] - 4]) text("foro grande = vite M3  ·  pallino grande = VCC  ·  stampare al 100 %", size = 1.4);
}

if (parte == "assemblato") {
  difference() {
    union() { color("whitesmoke") fondo(); color("lightblue", 0.6) coperchio(); }
    if (sezione) translate([-50, c3_y, -50]) cube([200, 100, 100]);
  }
  if (mostra_schede) schede();
} else if (parte == "fondo") {
  translate([0, 0, fondo_s]) fondo();
} else if (parte == "coperchio") {
  translate([0, 0, z_cop]) mirror([0, 0, 1]) coperchio();
} else if (parte == "stampa") {
  translate([0, 0, fondo_s]) fondo();
  translate([0, in_max[1] - in_min[1] + 2 * parete + 10, z_cop]) mirror([0, 0, 1]) coperchio();
} else if (parte == "dima") {
  dima();
}
