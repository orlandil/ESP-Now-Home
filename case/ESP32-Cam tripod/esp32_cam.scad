// =====================================================================================================================
// ESP-NOW Home — SCATOLA DELLA ESP32-CAM AI-THINKER (la "piccola", con l'orecchia per l'antenna)
// Ridisegno parametrico della scatola con prese d'aria di Le_zap ("esp32-cam-with-tripod": esp32-cam_box_vents.stl +
// esp32-cam_back.stl) con l'orecchia per l'antenna esterna aggiunta dall'utente ("Telecamera con supporto antenna").
// Misure prese sezionando gli STL originali (2026-12-15): stesse pareti, fori e incastri; base, braccio, vite e
// pomello del treppiede sono in treppiede.scad. Tutte le misure sono in mm.
// Disegno originale: "ESP32-CAM with tripod" di le_zap (thingiverse.com/thing:5607309), licenza CC BY 4.0; questo ridisegno modificato
// ha la stessa licenza (crediti nel README.md della cartella).
// =====================================================================================================================
//
// COM'È FATTA
//   Guscio aperto dietro: davanti il foro dell'obiettivo e la finestrella del LED del flash; dentro, a 6 mm dal
//   davanti, una nervatura e due blocchetti su cui si appoggia la scheda. Su una testa 3 feritoie + una fessura
//   (aria), sull'altra un'apertura 9 × 3,5, su un fianco una finestra 6,3 × 3,3. Il retro entra a incastro: un
//   tappo con due tacche per lato che scattano su due dentini del guscio, e un cuscinetto che spinge la scheda contro
//   la nervatura. Sotto il retro le 2 dita stile GoPro per il braccio del treppiede.
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export (3MF o STL):
//     "guscio" → a faccia in giù (davanti sul piatto)
//     "retro"  → cuscinetto sul piatto, dita in alto
//     "stampa" → tutti e due · "assemblato" → per controllare ("sezione" taglia a metà)
//   I valori cambiati nel Customizer non vengono scritti nel file: quelli giusti vanno riportati qui sotto.
//
// SISTEMA DI RIFERIMENTO
//   x, y = 0 al centro della scatola (x sul lato corto, y sul lato lungo); z = 0 sul bordo aperto (dove entra il
//   retro), il davanti a z = alto. Feritoie verso y negativa, orecchia sul fianco x positivo.
//
// DIFFERENZE DALL'ORIGINALE
//   Stesse misure a ±0,1 circa (confrontate sezione per sezione con gli STL); spigoli arrotondati con raggio unico (r_spigolo); dentini e tacche dell'incastro
//   semplificati (mezzi cilindri). Il retro è centrato (nell'STL era spostato di 0,25 mm su un fianco).
// =====================================================================================================================

/* [Cosa disegnare] */
parte = "assemblato"; // [assemblato, guscio, retro, stampa]
// Solo in "assemblato": taglia a metà per vedere dentro
sezione = false;

/* [Guscio] */
// Ingombro esterno: [larghezza (x), lunghezza (y), profondità (z, dal bordo aperto al davanti)]
esterno = [32.5, 43, 27];
// Spessore delle pareti sui fianchi lunghi (x), sulle teste (y), del davanti
parete_x = 1.5;
parete_y = 1.5;
fronte   = 2.0;
// Raggio degli spigoli esterni
r_spigolo = 2;
// Prese d'aria sulla testa (3 feritoie + fessura): false = testa piena (come esp32-cam_box.stl)
prese_aria = true;

/* [Fori] */
// Obiettivo: diametro e posizione del centro [x, y]
obiettivo_d   = 8.5;
obiettivo_pos = [0, -10.5];
// Finestrella del LED del flash: [x0, y0, x1, y1]
flash = [-14.15, 7.1, -7.6, 12.25];
// Finestra sul fianco x negativo: [y0, y1, z0, z1]
finestra_fianco = [8.15, 14.45, 5.5, 8.8];
// Apertura sulla testa y positiva: [x0, x1, z0, z1]
apertura_testa = [-4.7, 4.3, 6.1, 9.6];

/* [Appoggio della scheda] */
// La scheda si appoggia a z_appoggio (nervatura e blocchetti fino al davanti)
z_appoggio = 19;
// Nervatura vicino alla testa y positiva: [larghezza x, y0, y1]
nervatura = [26, 15, 19];
// Blocchetti negli angoli verso le feritoie: [larghezza x, profondità y]
blocchetto = [4, 2];
// Scanalature sui fianchi interni, dal bordo fino all'appoggio (y0, y1, profondità): lì la parete è 1 mm
scanalatura = [9.15, 17.15, 0.5];

/* [Retro] */
spessore_retro = 2;
// Tappo che entra nel guscio: gioco per lato in x e in y, altezza
gioco_tappo = [0.15, 0.15];
tappo_h = 3;
// Cuscinetto che spinge la scheda: [x, y, altezza]
cuscinetto = [20, 39, 1.5];
// Incastro: dentini nel guscio e tacche nel tappo, a ±y_incastro, a z_incastro dal bordo
y_incastro = 18.0;
z_incastro = 0.8;
r_incastro = 0.5;   // i dentini sporgono 0,3 dalla parete

/* [Attacco GoPro] */
// Dita spesse 3 a ±1,5..4,5 da x = 0, larghe 15 centrate in y_dita, foro Ø dita_foro_d a dita_foro dalla piastra.
// L'originale ha il foro a 7,5 dalla piastra; sulla scatola S3 è stato allungato a 12,9 (dita più lunghe).
y_dita = 13;
dita_foro = 7.5;
dita_foro_d = 5.0;

/* [Antenna e logo] */
// Orecchia per l'antenna esterna (SMA da pannello, foro 6,5) sul fianco x positivo, com'era nel 3MF dell'utente
antenna = true;
// Orecchia: [y della piastra (faccia esterna), z0, z1, sporgenza dal fianco]
orecchia = [-16, 5, 17, 10];
// Simbolo del logo inciso sul fianco x negativo: larghezza (0 = niente)
logo = 14;
logo_prof = 0.4;

$fn = 64;

use <../Logo/logo_enh.scad>

// ---------------- Misure derivate ----------------
W = esterno[0]; L = esterno[1]; H = esterno[2];
Wi = W - 2 * parete_x; Li = L - 2 * parete_y;   // interno

module pianta(w, l, r) { offset(r = r) square([w - 2 * r, l - 2 * r], center = true); }

// Blocco arrotondato: spigoli verticali di raggio r e spigoli del davanti (in alto) arrotondati
module blocco_tondo(w, l, h, r) {
  hull() {
    linear_extrude(h - r) pianta(w, l, r);
    for (sx = [-1, 1], sy = [-1, 1]) translate([sx * (w / 2 - r), sy * (l / 2 - r), h - r]) sphere(r = r);
  }
}

// ---------------- Guscio ----------------
module guscio() {
  difference() {
    union() {
      difference() {
        blocco_tondo(W, L, H, r_spigolo);
        translate([0, 0, -1]) linear_extrude(H - fronte + 1) square([Wi, Li], center = true);
      }
      // nervatura e blocchetti su cui si appoggia la scheda
      translate([-nervatura[0] / 2, nervatura[1], z_appoggio]) cube([nervatura[0], nervatura[2] - nervatura[1], H - fronte - z_appoggio + 0.01]);
      for (s = [-1, 1]) translate([s > 0 ? Wi / 2 - blocchetto[0] : -Wi / 2, -Li / 2, z_appoggio])
        cube([blocchetto[0], blocchetto[1], H - fronte - z_appoggio + 0.01]);
      // dentini dell'incastro sui fianchi interni
      for (sx = [-1, 1], sy = [-1, 1]) translate([sx * (Wi / 2 + r_incastro - 0.3), sy * y_incastro, z_incastro]) sphere(r = r_incastro, $fn = 24);
    }
    // obiettivo e flash
    translate([obiettivo_pos[0], obiettivo_pos[1], H - fronte - 1]) cylinder(d = obiettivo_d, h = fronte + 2);
    translate([flash[0], flash[1], H - fronte - 1]) cube([flash[2] - flash[0], flash[3] - flash[1], fronte + 2]);
    // scanalature sui fianchi interni (fino all'appoggio)
    for (s = [-1, 1]) translate([s > 0 ? Wi / 2 - 0.01 : -Wi / 2 - scanalatura[2], scanalatura[0], -1])
      cube([scanalatura[2] + 0.01, scanalatura[1] - scanalatura[0], z_appoggio + 1]);
    // finestra sul fianco x negativo
    translate([-W / 2 - 1, finestra_fianco[0], finestra_fianco[2]]) cube([parete_x + 2, finestra_fianco[1] - finestra_fianco[0], finestra_fianco[3] - finestra_fianco[2]]);
    // apertura sulla testa y positiva
    translate([apertura_testa[0], Li / 2 - 1, apertura_testa[2]]) cube([apertura_testa[1] - apertura_testa[0], parete_y + 2, apertura_testa[3] - apertura_testa[2]]);
    // prese d'aria sulla testa y negativa: 3 feritoie verticali e una fessura sopra
    if (prese_aria) {
      for (x = [-7.25, 0.25, 7.75]) translate([x - 1.05, -L / 2 - 1, 4.6]) cube([2.1, parete_y + 2, 10.9]);
      translate([-9.6, -L / 2 - 1, 17.5]) cube([19.95, parete_y + 2, 4.1]);
    }
    // logo inciso sul fianco x negativo, al centro della parte libera
    if (logo > 0) translate([-W / 2 + logo_prof, -6, 14]) rotate([90, 0, -90]) linear_extrude(logo_prof + 1) logo_enh_simbolo(logo);
  }
  if (antenna) orecchia_antenna();
}

// Orecchia dell'antenna: piastra 2 × sporgenza × alta con il foro Ø 6,5 al centro, due nervature sopra e sotto.
module orecchia_antenna() {
  y0 = orecchia[0]; z0 = orecchia[1]; z1 = orecchia[2]; sp = orecchia[3];
  x0 = W / 2 - 0.5;                   // entra mezzo millimetro nella parete
  xc = W / 2 + sp / 2 + 0.5;          // centro del foro
  difference() {
    union() {
      translate([x0, y0, z0]) cube([sp + 0.5, 2, z1 - z0]);
      for (z = [z0, z1 - 2]) translate([x0, y0 + 2, z]) cube([sp - 0.5, 8, 2]);
    }
    translate([xc, y0 - 1, (z0 + z1) / 2]) rotate([-90, 0, 0]) cylinder(d = 6.5, h = 4);
  }
}

// ---------------- Retro ----------------
// Disegnato con la piastra da z = -spessore_retro a 0 (faccia interna a z = 0, come il bordo del guscio),
// il tappo e il cuscinetto verso z positivo, le dita verso z negativo.
module retro() {
  tw = Wi - 2 * gioco_tappo[0]; tl = Li - 2 * gioco_tappo[1];
  difference() {
    union() {
      translate([0, 0, -spessore_retro]) linear_extrude(spessore_retro) pianta(W, L, r_spigolo);
      linear_extrude(tappo_h) square([tw, tl], center = true);
      translate([0, 0, tappo_h]) linear_extrude(cuscinetto[2]) square([cuscinetto[0], cuscinetto[1]], center = true);
      translate([0, 0, -spessore_retro]) mirror([0, 0, 1]) dita();
    }
    // tacche dell'incastro: mezzi cilindri verticali sui fianchi del tappo
    for (sx = [-1, 1], sy = [-1, 1]) translate([sx * (tw / 2 + r_incastro - 0.3), sy * y_incastro, -0.01]) cylinder(r = r_incastro, h = tappo_h + 0.02, $fn = 24);
  }
}

module dita() {
  for (x = [-3, 3]) translate([x, y_dita, 0]) rotate([90, 0, 90]) translate([0, 0, -1.5])
    linear_extrude(3) difference() {
      hull() { translate([-7.5, 0]) square([15, 0.01]); translate([0, dita_foro]) circle(r = 7.5); }
      translate([0, dita_foro]) circle(d = dita_foro_d);
    }
}

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  difference() {
    union() { color("whitesmoke") guscio(); color("lightblue", 0.7) retro(); }
    if (sezione) translate([0, -50, -50]) cube([100, 100, 100]);
  }
} else if (parte == "guscio") {
  translate([0, 0, H]) rotate([180, 0, 0]) guscio();
} else if (parte == "retro") {
  translate([0, 0, tappo_h + cuscinetto[2]]) rotate([180, 0, 0]) retro();
} else if (parte == "stampa") {
  translate([0, 0, H]) rotate([180, 0, 0]) guscio();
  translate([W + 14, 0, tappo_h + cuscinetto[2]]) rotate([180, 0, 0]) retro();
}
