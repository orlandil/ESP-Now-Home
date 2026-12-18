// =====================================================================================================================
// ESP-NOW Home — STAFFA A MURO DELLE TELECAMERE (al posto del treppiede)
// Richiesta dell'utente 2026-12-18: si tengono scatola, viti, pomelli e braccio; al posto della base a 3 gambe una
// placchetta con 4 fori. Misure in mm.
// =====================================================================================================================
//
// COM'È FATTA
// - "placchetta": 60 × 60 con 4 fori svasati per viti Ø 4 e, al centro, le stesse 3 dita della base del treppiede. Il
//   perno è a 24 mm dalla placchetta, così il pomello si gira con le dita.
//   Escursioni controllate con i solidi (muro, viti e pomelli compresi): destra/sinistra ±90°, braccio ±105°,
//   scatola sul braccio da -90° a +88° (questo è il limite dei pezzi originali).
// - "snodo": pezzo corto tra placchetta e braccio, con i due perni girati di 90° tra loro. Serve perché i due snodi del
//   braccio sono paralleli: sul tavolo la telecamera si gira spostando il treppiede, a muro no. Con lo snodo:
//   destra/sinistra sulla placchetta, alto/basso sui due snodi del braccio, e l'immagine resta dritta.
//   Vuole una vite e un pomello in più (3 in tutto). Senza snodo il braccio va dritto nella placchetta, ma si muove in
//   un piano solo (verticale oppure orizzontale, secondo come si gira la placchetta: i fori sono a quadrato).
//
// MONTAGGIO
//   1. Placchetta al muro con 4 viti Ø 4 a testa svasata (tasselli da 6), con le 3 dita una sopra l'altra (perno
//      verticale): la sede esagonale in basso, il pomello in alto.
//   2. Snodo nella placchetta (le sue 2 dita), braccio nello snodo, scatola nel braccio.
//   Il braccio è simmetrico: si può montare anche capovolto, con il capo della scatola verso l'alto o verso il basso.
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export (3MF o STL):
//     "stampa" (placchetta e snodo) · "placchetta" · "snodo" (supporti tra le dita, come il braccio) ·
//     "assemblato" (per controllare: cambia gli angoli) · "urto" (solo le parti che si toccano: deve essere vuoto).
//   Braccio, viti e pomelli sono in treppiede.scad. PETG se la telecamera prende il sole.
// =====================================================================================================================

/* [Cosa disegnare] */
parte = "assemblato"; // [assemblato, placchetta, snodo, stampa, urto]
// Con lo snodo a 90° (spento = braccio dritto nella placchetta)
con_snodo = true;
// Angoli di prova: destra/sinistra, alto/basso del braccio, scatola rispetto al braccio
destra_sinistra = 25; // [-95:5:95]
alto_basso = 30; // [-120:5:120]
scatola = 0; // [-120:5:120]
// Pomello della placchetta sopra (spento = sotto)
pomello_sopra = true;

/* [Placchetta] */
// Lato e spessore
lato = 60;
spessore = 5;
// Distanza tra i fori, diametro del foro e della testa svasata (viti Ø 4)
fori_passo = 46;
foro_vite = 4.5;
testa_vite = 9;
// Altezza del perno sopra la placchetta
perno_h = 24;

/* [Snodo] */
// Distanza tra i due perni
snodo_l = 28;

/* [Dita: come il treppiede] */
foro = 5.3;
r_dito = 7.5;
esagono = 8.5;
esagono_prof = 3.4;

$fn = 64;

use <treppiede.scad>
use <esp32_cam.scad>

assert(perno_h >= 2 * r_dito + 1, "perno troppo basso: il braccio piegato a 90° tocca la placchetta");
assert(snodo_l >= 27, "snodo troppo corto: non resta materiale tra le due coppie di dita");
assert(fori_passo + testa_vite <= lato - 3, "teste delle viti troppo vicine al bordo della placchetta");

// ---------------- Dita ----------------
// 3 dita con il perno nell'origine (asse x), che salgono da z = -h: il blocco sotto è pieno fino a 8 mm dal perno
// (le dita del pezzo che entra hanno raggio 7,5) e scende a tetto sui lati, così si piega anche oltre i 90°. Sede esagonale della vite dal lato x positivo.
module tre_dita(h) {
  difference() {
    union() {
      for (d = [[-7.5, 2.9], [-1.4, 2.8], [4.6, 2.9]]) translate([d[0], 0, 0]) rotate([90, 0, 90])
        linear_extrude(d[1]) hull() { circle(r = r_dito); translate([-r_dito, -h]) square([2 * r_dito, 0.01]); }
      rotate([90, 0, 90]) linear_extrude(15, center = true) polygon([[-r_dito, -h], [r_dito, -h], [r_dito, -8 - r_dito * tan(30)], [0, -8], [-r_dito, -8 - r_dito * tan(30)]]);
      translate([7.49, 0, 0]) rotate([0, 90, 0]) cylinder(r1 = r_dito, r2 = r_dito - 2, h = 2.01);
    }
    rotate([0, 90, 0]) cylinder(d = foro, h = 40, center = true);
    translate([9.5 - esagono_prof, 0, 0]) rotate([0, 90, 0]) linear_extrude(esagono_prof + 1) rotate(90) circle(d = esagono / cos(30), $fn = 6);
  }
}

// ---------------- Placchetta ----------------
// Faccia verso il muro a z = -spessore, faccia davanti a z = 0, perno a z = perno_h (asse x).
module placchetta() {
  difference() {
    union() {
      translate([0, 0, -spessore]) linear_extrude(spessore) offset(r = 5) square(lato - 10, center = true);
      translate([0, 0, perno_h]) tre_dita(perno_h + 0.5);
      // piede svasato che rinforza l'attacco delle dita
      hull() {
        translate([-11.5, -11.5, -0.01]) cube([23, 23, 0.01]);
        translate([-7.5, -7.5, 4]) cube([15, 15, 0.01]);
      }
    }
    for (x = [-1, 1], y = [-1, 1]) translate([x, y, 0] * fori_passo / 2) {
      translate([0, 0, -spessore - 1]) cylinder(d = foro_vite, h = spessore + 2);
      translate([0, 0, -(testa_vite - foro_vite) / 2]) cylinder(d1 = foro_vite, d2 = testa_vite + 0.02, h = (testa_vite - foro_vite) / 2 + 0.01);
    }
  }
}

// ---------------- Snodo ----------------
// Perno delle 2 dita nell'origine (asse x), perno delle 3 dita a z = snodo_l (asse y).
module snodo() {
  difference() {
    union() {
      // 2 dita come quelle del braccio
      for (x = [-4.5, 1.7]) translate([x, 0, 0]) rotate([90, 0, 90])
        linear_extrude(2.8) hull() { circle(r = r_dito); translate([-r_dito, 11.5]) square([2 * r_dito, 1]); }
      // corpo con la punta a V (gira attorno alle dita della placchetta senza toccarle)
      intersection() {
        rotate([90, 0, 0]) linear_extrude(15, center = true) polygon([[-7.5, 8.5], [7.5, 8.5], [7.5, snodo_l - 12.4], [0, snodo_l - 8], [-7.5, snodo_l - 12.4]]);
        rotate([90, 0, 90]) linear_extrude(15, center = true) polygon([[0, 8.5], [7.5, 13.1], [7.5, 40], [-7.5, 40], [-7.5, 13.1]]);
      }
      translate([0, 0, snodo_l]) rotate(90) tre_dita(snodo_l - 13.1);
    }
    rotate([0, 90, 0]) cylinder(d = foro, h = 40, center = true);
  }
}

// ---------------- Pezzi del treppiede messi al loro posto (solo per controllare) ----------------
// Vite e pomello su un perno con asse x; semplificati (senza filetto né zigrinatura)
module stringi() {
  color("orange") {
    translate([6.1, 0, 0]) rotate([0, 90, 0]) cylinder(d = 8 / cos(30), h = 3.3, $fn = 6);
    translate([-19.2, 0, 0]) rotate([0, 90, 0]) cylinder(d = 5, h = 26);
  }
  color("dimgray") translate([-22.6, 0, 0]) rotate([0, 90, 0]) cylinder(d = 15, h = 15);
}
// Braccio con il perno delle 2 dita nell'origine (asse x) e il corpo verso z
module braccio_qui() { rotate([0, -90, 0]) translate([8.5, -7.5, -7.5]) braccio(); }
// Scatola con il perno nell'origine (asse x), dietro della scatola verso -z
module scatola_qui() { translate([0, -13, 9.5]) { guscio(); retro(); } }
// Perno della scatola visto dal perno del braccio: 60 mm lungo il braccio, 16 di lato
module al_capo() { translate([0, 16, 60]) rotate([-90, 0, 0]) children(); }

// Catena dei movimenti: ogni modulo mette i figli nel riferimento giusto
module su_placchetta() { translate([0, 0, perno_h]) rotate([destra_sinistra, 0, 0]) children(); }
module su_snodo() { if (con_snodo) translate([0, 0, snodo_l]) rotate(90) rotate([alto_basso, 0, 0]) children(); else children(); }
module su_braccio() { al_capo() rotate([scatola, 0, 0]) children(); }

module fisso() { placchetta(); translate([0, 0, perno_h]) mirror([pomello_sopra ? 1 : 0, 0, 0]) stringi(); }
module muro() { translate([-200, -200, -spessore - 10]) cube([400, 400, 10]); }

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  // girato come sul muro: muro verticale, perno della placchetta verticale
  rotate([0, 90, 0]) rotate([0, 0, 180]) {
    color("whitesmoke") fisso();
    su_placchetta() {
      if (con_snodo) { color("lightblue") snodo(); translate([0, 0, snodo_l]) rotate(90) stringi(); }
      su_snodo() { color("gold") braccio_qui(); al_capo() rotate([0, 0, 180]) stringi(); su_braccio() color("lightgray") scatola_qui(); }
    }
  }
} else if (parte == "placchetta") {
  translate([0, 0, spessore]) placchetta();
} else if (parte == "snodo") {
  translate([0, 0, 7.5]) rotate([90, 0, 0]) snodo();
} else if (parte == "stampa") {
  translate([0, 0, spessore]) placchetta();
  translate([lato / 2 + 18, 12, 7.5]) rotate([90, 0, 0]) snodo();
} else if (parte == "urto") {
  // quello che si compenetra agli angoli scelti, muro compreso: deve uscire vuoto
  intersection() {
    union() { fisso(); muro(); }
    su_placchetta() {
      if (con_snodo) { snodo(); translate([0, 0, snodo_l]) rotate(90) stringi(); }
      su_snodo() { braccio_qui(); al_capo() rotate([0, 0, 180]) stringi(); su_braccio() scatola_qui(); }
    }
  }
  if (con_snodo) intersection() {
    union() { snodo(); stringi(); translate([0, 0, snodo_l]) rotate(90) stringi(); }
    su_snodo() { braccio_qui(); al_capo() rotate([0, 0, 180]) stringi(); su_braccio() scatola_qui(); }
  }
  intersection() { union() { braccio_qui(); al_capo() rotate([0, 0, 180]) stringi(); } su_braccio() scatola_qui(); }
}
