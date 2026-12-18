// =====================================================================================================================
// ESP-NOW Home — TREPPIEDE DELLE TELECAMERE (base, braccio, vite e pomello)
// Ridisegno parametrico dei pezzi del treppiede di Le_zap ("esp32-cam-with-tripod": Base_Flat_v5, Arm_60_Female_Angle_v5,
// Bolt_M5x25_v1, Nut_Printed_short), con le misure prese sezionando gli STL (2026-12-15). Serve per la scatola della
// ESP32-CAM (esp32_cam.scad) e per quella della S3 (../S3 camera/s3_camera.scad): stesso attacco a dita stile GoPro.
// Disegno originale: "ESP32-CAM with tripod" di le_zap (thingiverse.com/thing:5607309), licenza CC BY 4.0; questo ridisegno modificato
// ha la stessa licenza (crediti nel README.md della cartella). Misure in mm.
// =====================================================================================================================
//
// COM'È FATTO
//   Base a 3 gambe (piatta sotto) con 3 dita in alto · braccio con 2 dita da un capo (vanno nella base) e 3 dita
//   dall'altro (ci va la scatola, che ne ha 2), ruotate di 90° tra loro · vite "M5" stampata (passo 1,25, si stampa
//   sdraiata: è spianata sotto) · pomello con il filetto interno. Ogni snodo: la testa esagonale della vite entra nella
//   sede esagonale (sul braccio e sul dito esterno della base), il pomello stringe dall'altra parte.
//   Al posto della vite stampata va bene una vite M5 vera (il filetto del pomello è 4,4 / 5,5 mm: la vite lo ripassa).
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export (3MF o STL). Ogni pezzo è già
//   orientato per la stampa come gli originali; servono 2 viti e 2 pomelli (uno per snodo).
//
// DIFFERENZE DALL'ORIGINALE
//   Le superfici curve (gambe della base, braccio "a clessidra") sono rifatte unendo sezioni misurate ogni 4-10 mm:
//   la forma è la stessa a qualche decimo, i raccordi tra le gambe sono un po' più semplici. Smussi da 0,4 mm sulle
//   dita tolti. La filettatura è un profilo trapezoidale con lo stesso passo e gli stessi diametri.
// =====================================================================================================================

/* [Cosa disegnare] */
parte = "tutti"; // [tutti, base, braccio, vite, pomello]

/* [Dita (attacco GoPro)] */
// Foro delle dita e del perno
foro = 5.3;
// Raggio dell'estremità tonda delle dita
r_dito = 7.5;
// Sede esagonale per la testa della vite (misura tra le facce) e profondità
esagono = 8.5;
esagono_prof = 3.4;

/* [Base] */
// Lunghezza delle gambe dal centro, altezza del mozzo
gamba = 80;
mozzo_h = 15;
// Altezza del foro delle dita sopra il mozzo (dal piano)
base_foro_z = 24.5;

/* [Braccio] */
// Spessore del corpo (in pianta: 2 dita col foro a x = -8,5, 3 dita col foro a x = 51,5 y = 23,5)
braccio_spessore = 15;

/* [Vite e pomello] */
passo = 1.25;
vite_d = 5.4;          // diametro esterno del filetto della vite
vite_nocciolo = 4.2;   // diametro di fondo
vite_l = 25.3;         // lunghezza del gambo (sotto la testa)
vite_testa = [8, 3.3]; // testa esagonale: misura tra le facce, altezza
vite_spianata = 0.9;   // la vite è spianata sotto a questa distanza dall'asse (si stampa sdraiata)
pomello_d = 15;
pomello_h = 15;
pomello_filetto = [4.42, 5.52, 11];  // filetto interno: diametro delle creste, di fondo, altezza
pomello_tacche = 20;   // zigrinatura

$fn = 64;

// ---------------- Pezzi comuni ----------------
// Dito piatto nel piano xy, spessore s (z da 0 a s): estremità tonda in "centro", base sul segmento a-b
module dito(centro, a, b, s) {
  linear_extrude(s) difference() {
    hull() { translate(centro) circle(r = r_dito); polygon([a, b, b + [0.01, 0], a + [0.01, 0]]); }
    translate(centro) circle(d = foro);
  }
}

// Esagono con due vertici sull'asse y (facce parallele all'asse y)
module esagono2d(af) { rotate(90) circle(d = af / cos(30), $fn = 6); }


// ---------------- Base ----------------
// Misure di una gamba lungo la sua lunghezza r: [r, metà larghezza sotto, metà larghezza massima, altezza]
gamba_sez = [
  [7, 8.3, 10.9, 15.0], [10, 7.0, 10.6, 15.0], [12, 6.3, 10.3, 15.0], [16, 5.0, 8.9, 14.95], [20, 4.1, 7.9, 14.8], [25, 3.5, 7.2, 14.5],
  [30, 3.33, 6.85, 14.1], [40, 3.2, 6.5, 13.1], [50, 3.36, 6.15, 11.7], [60, 3.8, 5.9, 9.7], [66, 4.2, 5.9, 8.2],
  [70, 4.54, 5.9, 7.0], [74, 4.9, 5.85, 5.4], [77, 5.23, 5.8, 3.9], [79, 5.45, 5.6, 2.2], [80, 5.5, 5.6, 0.6]];

// Sezione di una gamba: larga "b" sul piano, si allarga fino a "m" a 0,43 dell'altezza, poi si stringe verso l'alto
function sez_gamba(b, m, h) = let(m2 = max(m, b))
  [[-b, 0], [b, 0], [m2, 0.43 * h], [0.9 * m2, 0.71 * h], [0.82 * m2, 0.92 * h], [0.74 * m2, h],
   [-0.74 * m2, h], [-0.82 * m2, 0.92 * h], [-0.9 * m2, 0.71 * h], [-m2, 0.43 * h]];

module sez_gamba3d(s) { translate([0, s[0] * gamba / 80, 0]) rotate([90, 0, 0]) linear_extrude(0.01) polygon(sez_gamba(s[1], s[2], s[3])); }
// la gamba è l'unione degli involucri di ogni coppia di sezioni vicine
module gamba_base() {
  for (i = [0 : len(gamba_sez) - 2]) hull() { sez_gamba3d(gamba_sez[i]); sez_gamba3d(gamba_sez[i + 1]); }
}

module base() {
  difference() {
    union() {
      // mozzo: profilo misurato tra due gambe
      rotate_extrude() polygon([[0, 0], [10.85, 0], [12.7, 3], [14, 8], [12.9, 14], [11.8, mozzo_h], [0, mozzo_h]]);
      for (a = [0, 120, 240]) rotate(a) gamba_base();
      // 3 dita (spessore lungo x), profilo nel piano yz
      for (d = [[-7.5, 2.9], [-1.4, 2.8], [4.6, 2.9]]) translate([d[0], 0, 0]) rotate([90, 0, 90])
        linear_extrude(d[1]) hull() { translate([0, base_foro_z]) circle(r = r_dito); translate([-11.5, mozzo_h - 1]) square([23, 1]); }
      // rinforzo tondo con lo smusso sul dito esterno (attorno alla sede esagonale)
      translate([7.5, 0, base_foro_z]) rotate([0, 90, 0]) cylinder(r1 = r_dito, r2 = r_dito - 2, h = 2);
    }
    translate([-20, 0, base_foro_z]) rotate([0, 90, 0]) cylinder(d = foro, h = 40);
    translate([9.5 - esagono_prof, 0, base_foro_z]) rotate([0, 90, 0]) linear_extrude(esagono_prof + 1) rotate(90) esagono2d(esagono);
  }
}

// ---------------- Braccio ----------------
// Smusso degli spigoli lunghi lungo il braccio (la "clessidra"): [x, smusso]
braccio_smusso = [[4.5, 2.0], [8, 2.6], [12, 3.3], [16, 3.9], [20, 4.4], [25, 4.9], [30, 5.0], [35, 4.8], [40, 4.3],
                  [44, 3.8], [48, 3.1], [52, 2.4], [56, 1.6], [58.5, 1.1], [59, 1.0]];

module sez_braccio(s) { translate([s[0], 0, 0]) rotate([90, 0, 90]) linear_extrude(0.01) polygon(ottagono(braccio_spessore, s[1])); }
function ottagono(l, c) = [[c, 0], [l - c, 0], [l, c], [l, l - c], [l - c, l], [c, l], [0, l - c], [0, c]];

module braccio() {
  L = braccio_spessore;
  testa = [51.5, 23.5];   // asse del foro delle 3 dita
  difference() {
    union() {
      // corpo: sezioni ottagonali (y, z da 0 a 15) con lo smusso che cresce verso il centro
      for (i = [0 : len(braccio_smusso) - 2]) hull() { sez_braccio(braccio_smusso[i]); sez_braccio(braccio_smusso[i + 1]); }
      // punta a V del capo con le 2 dita
      linear_extrude(L) polygon([[0, L / 2], [4.6, 0], [4.6, L]]);
      // 2 dita (vanno nella base): spesse 2,8, piatte in z
      for (z = [3, 9.2]) translate([0, 0, z]) dito([-8.5, L / 2], [3, 0], [3, L], 2.8);
      // 3 dita (ci va la scatola), piatte in z, con l'estremità tonda attorno a "testa" (sotto y = L c'è il corpo smussato)
      for (z = [0, 6.1, 12.2]) translate([0, 0, z])
        linear_extrude(2.8) hull() { translate(testa) circle(r = r_dito); translate([44, L - 5]) square([15, 5]); }
      // rinforzo sopra con lo smusso
      translate([testa[0], testa[1], L]) cylinder(r1 = r_dito, r2 = r_dito - 2, h = 2);
    }
    translate([testa[0], testa[1], -1]) cylinder(d = foro, h = L + 4);
    translate([testa[0], testa[1], L + 2 - esagono_prof]) linear_extrude(esagono_prof + 1) esagono2d(esagono);
  }
}

// ---------------- Filettatura ----------------
// Filetto a profilo trapezoidale lungo h, da r1 (fondo) a r2 (cresta), passo p, partendo da z = 0.
// Polyhedron: per ogni passo angolare 4 punti del profilo. Senza il nocciolo (da aggiungere a parte).
module filetto(r1, r2, p, h, fn = 48) {
  giri = h / p + 1;
  n = ceil(giri * fn);
  prof = [[r1 - 0.05, -0.44 * p], [r2, -0.07 * p], [r2, 0.07 * p], [r1 - 0.05, 0.44 * p]];
  pts = [for (i = [0 : n]) for (q = prof) let(a = 360 * i / fn, z = p * i / fn - p / 2)
         [q[0] * cos(a), q[0] * sin(a), z + q[1]]];
  facce = concat(
    [[0, 1, 2, 3]],
    [for (i = [0 : n - 1]) for (j = [0 : 3]) for (t = [0, 1]) let(a = i * 4 + j, b = i * 4 + (j + 1) % 4)
      t == 0 ? [a, a + 4, b + 4] : [a, b + 4, b]],
    [[n * 4 + 3, n * 4 + 2, n * 4 + 1, n * 4]]);
  intersection() {
    polyhedron(pts, facce);
    translate([0, 0, 0]) cylinder(r = r2 + 1, h = h);
  }
}

// ---------------- Vite ----------------
// Asse lungo x (sdraiata come l'originale), testa da x = 0 a vite_testa[1], spianata sotto (piano a z = 0).
module vite() {
  r2 = vite_d / 2; r1 = vite_nocciolo / 2;
  translate([0, 0, vite_spianata]) difference() {
    union() {
      rotate([0, 90, 0]) rotate(30) cylinder(d = vite_testa[0] / cos(30), h = vite_testa[1], $fn = 6);
      translate([vite_testa[1], 0, 0]) rotate([0, 90, 0]) {
        cylinder(r = r1, h = vite_l);
        intersection() {
          filetto(r1, r2, passo, vite_l);
          cylinder(r1 = r2 + vite_l - 0.6, r2 = r1, h = vite_l);   // smusso in punta
        }
      }
    }
    translate([-1, -10, -20 - vite_spianata]) cube([vite_l + 10, 20, 20]);
  }
}

// ---------------- Pomello ----------------
module pomello() {
  r = pomello_d / 2;
  difference() {
    // corpo zigrinato con gli spigoli smussati
    intersection() {
      difference() {
        cylinder(r = r, h = pomello_h);
        for (i = [0 : pomello_tacche - 1]) rotate(360 * i / pomello_tacche) translate([r + 0.05, 0, -1]) cylinder(r = 0.45, h = pomello_h + 2, $fn = 12);
      }
      union() {
        cylinder(r1 = r - 0.8, r2 = r + 10, h = 10.8);
        translate([0, 0, pomello_h - 10.8]) cylinder(r1 = r + 10, r2 = r - 0.8, h = 10.8);
      }
    }
    // filetto interno
    translate([0, 0, -0.01]) {
      cylinder(d = pomello_filetto[0], h = pomello_filetto[2] + 0.02);
      filetto(pomello_filetto[0] / 2, pomello_filetto[1] / 2, passo, pomello_filetto[2] + 0.02);
      translate([0, 0, -0.5]) cylinder(d1 = pomello_filetto[1] + 1, d2 = pomello_filetto[0], h = 1);
    }
    // sede esagonale sopra (per un dado M5 vero o la testa della vite) e foro passante
    translate([0, 0, pomello_filetto[2]]) linear_extrude(pomello_h) esagono2d(esagono);
    translate([0, 0, pomello_h - 0.8]) linear_extrude(0.81, scale = (esagono + 1.4) / esagono) esagono2d(esagono);
  }
}

// ---------------- Cosa disegnare ----------------
if (parte == "base") base();
else if (parte == "braccio") braccio();
else if (parte == "vite") vite();
else if (parte == "pomello") pomello();
else if (parte == "tutti") {
  base();
  translate([30, 40, 0]) braccio();
  translate([-60, 50, 0]) vite();
  translate([-60, 65, 0]) vite();
  translate([-20, 52, 0]) pomello();
  translate([-20, 70, 0]) pomello();
}
