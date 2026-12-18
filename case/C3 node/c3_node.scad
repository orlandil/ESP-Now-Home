// =====================================================================================================================
// ESP-NOW Home — SCATOLINA DEI NODI CON ESP32-C3 SUPER MINI (versione USB, senza base di espansione)
// Per i nodi sensori alimentati dalla USB. Tutte le misure sono in mm.
// =====================================================================================================================
//
// COM'È FATTA (decisa con l'utente il 2026-11-29)
// - una millefori (13 × 25 fori, ~33 × 64 mm, ritagliata da quella dell'utente) appoggiata su 4 colonnine;
// - SOTTO la millefori, a un capo e di traverso, la C3 capovolta su due pettini femmina (si toglie per riprogrammarla
//   o cambiarla): USB-C su un fianco, antenna verso l'altro fianco;
// - SOPRA, all'altro capo, i pettini femmina delle prese, che passano dalle fessure del coperchio e sporgono 0,5 mm:
//   i moduli dei sensori si innestano lì e restano in aria, lontani dalla C3 che scalda;
// - coperchio piatto con 4 viti M3 × 20 autofilettanti (attraverso coperchio, distanziali e millefori, nelle colonnine);
// - feritoie in basso dal lato della C3 e uscite sul coperchio sopra di lei: l'aria calda esce lontano dalle prese.
//
// PRESE (fori della griglia: i lungo la scatola da 0 a 24, j in largo da 0 a 12, foro 0,0 = angolo con la vite):
//   I2C ×3 a 4 pin, colonne i = 12, 15, 18, fori j = 4..7: VCC, GND, SCL, SDA   (GPIO7 SCL, GPIO6 SDA)
//   colonna i = 21, tre prese a 3 pin, ciascuna VCC, SEGNALE, GND:
//     j = 1..3  DS18B20 / DHT (GPIO10, pull-up 4,7 kΩ verso VCC sulla millefori)
//     j = 5..7  microfono MAX4466 (GPIO1)
//     j = 9..11 PIR / reed (GPIO3)
//   Un modulo con i pin in un altro ordine si collega con cavetti Dupont.
// C3: file di pin alle colonne i = 2 e i = 8, fori j = 1..8; la USB-C verso j = 0.
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export:
//     "fondo"      → 3MF/STL, si stampa con il fondo sul piatto
//     "coperchio"  → 3MF/STL, già girato a faccia in giù (scritte e fessure vengono pulite)
//     "stampa"     → fondo e coperchio affiancati
//     "dima"       → disegno 2D della millefori 1:1 con i fori da usare: esporta in SVG/PDF e stampa al 100 %
//     "assemblato" → tutto montato, con le schede colorate: solo per controllare (con "sezione" si taglia a metà)
//   Le schede si vedono in tutte le viste tranne "stampa" e "dima": per esportare solo "fondo" o solo "coperchio" togli
//   prima la spunta a mostra_schede, se no finiscono nel file.
//   I valori cambiati nel Customizer non vengono scritti nel file: quelli giusti vanno riportati qui sotto.
//   La console stampa le misure esterne della scatola.
//   PLA va bene (la C3 scalda poco).
//
// SISTEMA DI RIFERIMENTO
//   Origine = centro del foro 0,0 della millefori (l'angolo con una vite), z = 0 sul fondo interno.
//   x lungo la scatola (verso le prese), y di traverso (verso l'antenna della C3), z in alto.
//   pt(i, j) = centro del foro i, j. La millefori sporge di "margine" oltre il primo e l'ultimo foro.
//   Le altezze (z_...) si calcolano dal basso: pettini della C3 → millefori → pettini delle prese → coperchio.
//
// MODIFICHE TIPICHE
//   - Spostare / aggiungere una presa: la lista "prese" (colonna, primo foro, numero di pin, etichetta).
//     Le fessure del coperchio, le etichette incise e la dima la seguono da sole.
//   - Le prese sporgono troppo o troppo poco dal coperchio: "sporge" (o pett_f se i pettini sono diversi).
//   - La USB-C non è allineata: usb_presa (apertura) e c3_comp (altezza dei componenti, decide l'altezza della USB).
//   - Millefori di un'altra misura: "fori" e "margine"; le viti sono nei 4 fori d'angolo (lista "viti").
// =====================================================================================================================

/* [Cosa disegnare] */
// Cosa disegnare: assemblato = per controllare; fondo / coperchio = un pezzo da esportare; stampa = tutti e due;
// dima = millefori 1:1 da stampare su carta
parte = "assemblato"; // [assemblato, fondo, coperchio, stampa, dima]
// Mostra le schede colorate in tutte le viste tranne "stampa" e "dima" (per esportare un pezzo da solo: togli la spunta)
mostra_schede = true;
// Solo in "assemblato": taglia a metà per vedere dentro
sezione = false;

/* [Misure] */
// Passo dei fori della millefori (0,1 pollici)
passo = 2.54;
// Fori della millefori: lungo (x), largo (y)
fori  = [25, 13];
// Dal bordo della millefori al centro del primo foro
margine = 1.3;
// Spessore della millefori
mf_s  = 1.6;
// Super Mini: larga (lungo la scatola), lunga (di traverso), spessore del circuito
c3    = [18, 22.52, 1.0];
// Altezza dei pettini femmina (sotto per la C3, sopra per le prese)
pett_f = 8.5;
// Altezza della plastica dei pettini maschi saldati sulla C3
pett_m = 2.5;
// Altezza dei componenti della C3 (la USB-C è la più alta)
c3_comp = 3.2;
// Apertura nel fianco per la spina USB-C: larga, alta
usb_presa = [12.5, 7.5];
// Spessore delle pareti
parete = 2;
// Spessore del fondo
fondo_s = 2;
// Spessore del coperchio
coperchio_s = 2;
// Quanto le prese escono dal coperchio
sporge = 0.5;
// Gioco tra la millefori e le pareti (e tra coperchio e pareti)
gioco = 0.4;
// Diametro delle viti (M3 autofilettanti)
vite_d = 3;
// Raggio degli spigoli verticali
r_spigolo = 3;
// Logo inciso sul fianco sì / no
logo = true;
// Larghezza del logo (simbolo + scritta): se è più di quella che ci sta viene ridotta (la console dice il massimo)
logo_largo = 60; // [20:1:100]
// Profondità dell'incisione (pareti e coperchi sono spessi 2): più profonda si vede di più
logo_prof = 0.5; // [0.2:0.1:1.2]
// Numero di lati dei cerchi
$fn = 36;

/* [Hidden] */
use <../Logo/logo_enh.scad>
// Lunghezza e larghezza della griglia, da centro foro a centro foro
L = (fori[0] - 1) * passo; W = (fori[1] - 1) * passo;      // da foro a foro
// Angoli della millefori (min = davanti a sinistra, max = dietro a destra)
mf_min = [-margine, -margine]; mf_max = [L + margine, W + margine];
// Angoli dello spazio interno della scatola (millefori + gioco)
in_min = mf_min - [gioco, gioco]; in_max = mf_max + [gioco, gioco];
// Altezze, dal basso verso l'alto:
z_mf   = pett_f + pett_m + c3[2] + c3_comp + 3.3;          // faccia sotto della millefori (3,3 mm d'aria sotto la USB)
z_mf_su = z_mf + mf_s;                                     // faccia sopra della millefori
z_presa = z_mf_su + pett_f;                                // cima delle prese
z_cop  = z_presa - sporge;                                 // faccia sopra del coperchio
z_muro = z_cop - coperchio_s;                              // cima delle pareti del fondo (= sotto del coperchio)
c3_x = 5 * passo; c3_y = 4.5 * passo;                      // centro della C3 (file a i = 2 e 8, fori j = 1..8)
z_c3   = z_mf - pett_f - pett_m;                           // faccia della C3 verso i pettini
z_usb  = z_c3 - c3[2] - c3_comp / 2;                       // centro della USB-C (la C3 è capovolta)
// Fori delle 4 viti: i 4 fori d'angolo della griglia [i, j]
viti = [[0, 0], [24, 0], [0, 12], [24, 12]];
prese = [   // [colonna i, primo foro j, n. pin, etichetta incisa sul coperchio]
  [12, 4, 4, "I2C"], [15, 4, 4, "I2C"], [18, 4, 4, "I2C"],
  [21, 1, 3, "1W"], [21, 5, 3, "MIC"], [21, 9, 3, "PIR"]];
echo(str("Scatola: ", in_max[0] - in_min[0] + 2 * parete, " × ", in_max[1] - in_min[1] + 2 * parete, " × ", z_cop + fondo_s, " mm"));

// Il logo più largo che ci sta sul fianco dietro (tra gli spigoli tondi, sopra le prese d'aria che arrivano a z 9,5)
logo_max = floor(min(in_max[0] - in_min[0] + 2 * parete - 2 * r_spigolo, 5.28 * (z_muro - 9.5 - 2)));
logo_l = min(logo_largo, logo_max);          // larghezza usata davvero
if (logo) echo(str("Logo: largo ", logo_l, " mm, alto ", logo_l / 5.28, " (massimo ", logo_max, "), inciso ", logo_prof));

// Centro del foro i, j
function pt(i, j) = [i * passo, j * passo];
// Rettangolo 2D con gli angoli arrotondati di raggio r, dall'angolo a all'angolo b
module tondo(a, b, r) { translate(a + [r, r]) offset(r = r) square(b - a - [2 * r, 2 * r]); }

// ---------------- Fondo ----------------
// Guscio con le pareti fino a z_muro, colonnine delle viti (fino alla millefori), meno USB, fessura dei pulsanti,
// prese d'aria e logo.
module fondo() {
  difference() {
    union() {
      // guscio: pianta arrotondata estrusa, meno l'interno
      difference() {
        translate([0, 0, -fondo_s]) linear_extrude(z_muro + fondo_s) tondo(in_min - [parete, parete], in_max + [parete, parete], r_spigolo);
        translate([in_min[0], in_min[1], 0]) cube([in_max[0] - in_min[0], in_max[1] - in_min[1], z_muro + 1]);
      }
      // colonnine sotto i 4 fori d'angolo della millefori
      for (v = viti) translate(concat(pt(v[0], v[1]), 0)) cylinder(d = 6.5, h = z_mf);
    }
    // fori delle viti nelle colonnine (vite_d - 0,5 per l'autofilettante), chiusi sotto per 2 mm
    for (v = viti) translate(concat(pt(v[0], v[1]), 2)) cylinder(d = vite_d - 0.5, h = z_mf);
    // USB-C sul fianco j = 0
    translate([c3_x - usb_presa[0] / 2, in_min[1] - parete - 1, z_usb - usb_presa[1] / 2]) cube([usb_presa[0], parete + 2, usb_presa[1]]);
    // fessura nel fondo sotto i pulsanti BOOT/RST (vicino alla USB): si preme con uno stuzzicadenti
    translate([c3_x - 7, c3_y - c3[1] / 2 + 1, -fondo_s - 1]) cube([14, 4, fondo_s + 2]);
    // prese d'aria in basso: 5 sulla testata (x = 0) e 3 per fianco, dal lato della C3
    for (k = [0 : 4]) translate([in_min[0] - parete - 1, 4 + k * 5, 1.5]) cube([parete + 2, 2, 8]);
    for (y = [in_min[1] - parete - 1, in_max[1] - 1], k = [0 : 2]) translate([5 + k * 5, y, 1.5]) cube([2, parete + 2, 8]);
    // logo inciso sul fianco dietro, al centro sopra le prese d'aria
    if (logo) translate([(in_min[0] + in_max[0]) / 2, in_max[1] + parete - logo_prof, (9.5 + z_muro) / 2]) rotate([90, 0, 180])
      linear_extrude(logo_prof + 1) logo_enh(logo_l);
  }
}

// ---------------- Coperchio ----------------
// Piastra piatta (da z_muro a z_cop) con i distanziali che tengono giù la millefori e un bordino che lo centra;
// fessure per le prese, fori svasati delle viti, uscite d'aria, etichette incise.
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
      // bordino alto 2 mm e spesso 1,2 che entra nel fondo e centra il coperchio
      translate([0, 0, z_muro - 2]) difference() {
        translate([in_min[0] + gioco, in_min[1] + gioco, 0]) cube([in_max[0] - in_min[0] - 2 * gioco, in_max[1] - in_min[1] - 2 * gioco, 2.01]);
        translate([in_min[0] + gioco + 1.2, in_min[1] + gioco + 1.2, -1]) cube([in_max[0] - in_min[0] - 2 * gioco - 2.4, in_max[1] - in_min[1] - 2 * gioco - 2.4, 4]);
      }
    }
    // viti: foro passante (vite_d + 0,4) e svasatura per la testa
    for (v = viti) {
      translate(concat(pt(v[0], v[1]), z_mf)) cylinder(d = vite_d + 0.4, h = 20);
      translate(concat(pt(v[0], v[1]), z_cop - 1.2)) cylinder(d1 = vite_d + 0.4, d2 = vite_d + 3.6, h = 1.21);   // svasatura
    }
    // fessure delle prese (pettine 2,5 × n·2,54 + gioco 0,2 per lato)
    for (p = prese) translate([p[0] * passo - 1.25 - 0.2, p[1] * passo - 1.27 - 0.2, z_muro - 1])
      cube([2.5 + 0.4, p[2] * passo + 0.4, coperchio_s + 2]);
    // uscite dell'aria sopra la C3 (4 fessure 1,8 × 16)
    for (k = [0 : 3]) translate([2.5 + k * 4.5, c3_y - 8, z_muro - 1]) cube([1.8, 16, coperchio_s + 2]);
    // etichette incise 0,5 mm accanto alle prese e triangolino sul VCC (il primo pin)
    for (p = prese) {
      translate([p[0] * passo + 2.2, p[1] * passo + (p[2] - 1) * passo / 2, z_cop - 0.5]) linear_extrude(1)
        rotate(90) text(p[3], size = 2.6, halign = "center", valign = "top", font = "Liberation Sans:style=Bold");
      translate([p[0] * passo, p[1] * passo - 2.4, z_cop - 0.5]) linear_extrude(1) polygon([[-1, -0.9], [1, -0.9], [0, 0.6]]);
    }
  }
}

// ---------------- Schede (solo per controllare, non si stampano) ----------------
module schede() {
  color("green", 0.5) translate([mf_min[0], mf_min[1], z_mf]) cube([mf_max[0] - mf_min[0], mf_max[1] - mf_min[1], mf_s]);   // millefori
  color("black", 0.8) for (i = [2, 8]) translate([i * passo - 1.25, passo - 1.27, z_mf - pett_f]) cube([2.5, 8 * passo, pett_f]);   // pettini C3
  color("dimgray") translate([c3_x - c3[0] / 2, c3_y - c3[1] / 2, z_c3 - c3[2]]) cube(c3);   // C3 capovolta
  color("silver") translate([c3_x - 4.5, c3_y - c3[1] / 2 - 0.6, z_c3 - c3[2] - c3_comp]) cube([9, 7.5, c3_comp]);   // USB-C
  color("black", 0.8) for (p = prese) translate([p[0] * passo - 1.25, p[1] * passo - 1.27, z_mf_su]) cube([2.5, p[2] * passo, pett_f]);   // prese
  // un modulo I2C innestato, per vedere quanto sporge
  color("royalblue", 0.6) translate([12 * passo - 0.8, 4 * passo - 3, z_presa + 2.5]) cube([1.6, 13, 11]);
}

// ---------------- Dima della millefori (1:1, vista dall'alto) ----------------
// Contorno della millefori, pallini = fori, cerchi = viti, quadratini = pin della C3 (sotto), pallini grandi = prese
// (il più grande è il VCC).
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

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  difference() {
    union() { color("whitesmoke") fondo(); color("lightblue", 0.6) coperchio(); }
    if (sezione) translate([-50, c3_y, -50]) cube([200, 100, 100]);
  }
  if (mostra_schede) schede();
} else if (parte == "fondo") {
  // alzato di fondo_s, così il fondo sta sul piatto (z = 0)
  translate([0, 0, fondo_s]) { fondo(); if (mostra_schede) schede(); }
} else if (parte == "coperchio") {
  // capovolto: la faccia esterna sul piatto
  // girato con rotate(), non con mirror(): fino al 2026-12-18 il coperchio usciva speculare (scritte e aperture)
  translate([0, in_min[1] + in_max[1], z_cop]) rotate([180, 0, 0]) { coperchio(); if (mostra_schede) schede(); }
} else if (parte == "stampa") {
  translate([0, 0, fondo_s]) fondo();
  translate([0, in_min[1] + in_max[1] + in_max[1] - in_min[1] + 2 * parete + 10, z_cop]) rotate([180, 0, 0]) coperchio();
} else if (parte == "dima") {
  dima();
}
