// =====================================================================================================================
// ESP-NOW Home — SCATOLA DELLA STAMPANTE VIA USB (S2 Mini + microSD Deek-Robot 8122 + alimentatore da breadboard)
// Vedi stampante/README.md. Tutte le misure sono in mm.
// =====================================================================================================================
//
// COM'È FATTA (prima versione, 2026-12-15, dalle foto dell'utente con il righello: le misure segnate "stima" vanno
// controllate sulle schede prima di stampare)
// - tre schede sul fondo, collegate tra loro con i cavetti Dupont che restano liberi dentro la scatola:
//     S2 Mini (WEMOS)          davanti a sinistra, USB-C nella parete davanti (cavo verso la stampante);
//     alimentatore 7-12 V      davanti a destra, presa jack nella parete davanti (stesso lato della USB);
//     Deek-Robot 8122          dietro a sinistra, RIALZATA su 4 colonnine: la fessura della microSD è nella parete
//                              sinistra e i suoi cavetti (pettine a 90°) passano sopra l'alimentatore;
// - la S2 appoggia su due colonnine con i pioli nei suoi fori (lato antenna) e su un tassello sotto la USB-C; un dito
//   del coperchio le impedisce di sollevarsi;
// - l'alimentatore appoggia su un tassello, il jack entra nella sua apertura (che lo tiene davanti) e un fermo dietro
//   lo tiene quando si infila la spina;
// - la Deek-Robot è avvitata su 4 colonnine (viti M2.5 autofilettanti; con viti M3 metti vite_deek = 3);
// - finestre nel fondo sotto i pulsanti 0 e RST della S2 (stanno sotto la scheda, accanto alla USB-C): si premono
//   con uno stuzzicadenti senza aprire;
// - coperchio piatto con 4 viti M3 × 10 autofilettanti negli angoli, uscite d'aria sopra l'alimentatore (il
//   regolatore da 5 V scalda) e logo inciso.
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "parte", F6, File → Export:
//     "fondo"      → 3MF/STL, si stampa con il fondo sul piatto
//     "coperchio"  → 3MF/STL, già girato a faccia in giù
//     "stampa"     → fondo e coperchio affiancati
//     "assemblato" → tutto montato, con le schede e i cavetti colorati: solo per controllare (con "sezione" si taglia)
//   Le schede si vedono in tutte le viste tranne "stampa": per esportare solo "fondo" o solo "coperchio" togli
//   prima la spunta a mostra_schede, se no finiscono nel file.
//   I valori cambiati nel Customizer non vengono scritti nel file: quelli giusti vanno riportati qui sotto.
//   La console stampa le misure esterne della scatola. PETG o PLA (dentro si sta sui 40 °C al massimo).
//
// SISTEMA DI RIFERIMENTO
//   Origine = angolo interno davanti a sinistra, z = 0 sul fondo interno. x verso destra, y verso il retro, z in alto.
//   La parete davanti è a y < 0, quella sinistra a x < 0.
//
// MISURE DA CONTROLLARE (stime dalle foto)
//   s2_fori / s2_foro_d (fori della S2), s2[2] (spessore), deek (lato della Deek-Robot), deek_fori, sd_da_dietro
//   (dove esce la scheda), alim e alim_jack (alimentatore), alim_sporge (quanto il jack esce oltre il circuito).
//   Se i pioli della S2 non entrano: s2_pioli = false (restano le colonnine piatte).
//
// MODIFICHE TIPICHE
//   - La USB-C non è allineata: s2_z (altezza della S2) o usb_presa (apertura per la spina).
//   - La microSD non è davanti alla fessura: sd_da_dietro; troppo in alto / in basso: deek_z.
//   - Il jack non entra: alim_jack (+ gioco) o alim_z.
//   - Serve più spazio per i cavetti: altezza.
// =====================================================================================================================

/* [Cosa disegnare] */
// Cosa disegnare: assemblato = per controllare; fondo / coperchio = un pezzo da esportare; stampa = tutti e due
parte = "assemblato"; // [assemblato, fondo, coperchio, stampa]
// Mostra le schede e i cavetti colorati in tutte le viste tranne "stampa" (per esportare un pezzo da solo: togli la spunta)
mostra_schede = true;
// Solo in "assemblato": mostra il coperchio
mostra_coperchio = true;
// Solo in "assemblato": taglia davanti alla microSD per vedere dentro
sezione = false;

/* [S2 Mini] */
// Circuito: largo (x), lungo (y, dalla USB all'antenna), spessore (stima)
s2 = [25.6, 34.3, 1.0];
// Angolo davanti a sinistra del circuito (la USB-C è sul lato davanti)
s2_pos = [8.5, 0.5];
// Altezza della faccia sotto del circuito (sotto ci sono la USB-C e le punte dei pin)
s2_z = 6.5;
// Presa USB-C sotto il circuito: larga, profonda, alta
s2_usb = [8.94, 7.35, 3.26];
// Apertura nella parete per la spina USB-C: larga, alta
usb_presa = [12.5, 7.5];
// Centro dei fori della S2 (lato antenna): dal fianco, dal bordo dietro (stima)
s2_fori = [2.2, 2.8];
// Diametro dei fori della S2 (stima)
s2_foro_d = 2.2;
// Pioli nei fori della S2 (false = colonnine piatte)
s2_pioli = true;
// Finestre nel fondo sotto i pulsanti 0 e RST
s2_pulsanti = true;

/* [Deek-Robot 8122 (microSD)] */
// Circuito: largo (x), lungo (y), spessore (lato: stima)
deek = [37.5, 37.5, 1.6];
// Angolo davanti a sinistra (il lato della microSD è quello verso la parete sinistra)
deek_pos = [0.5, 37];
// Altezza della faccia sotto del circuito (rialzata: i suoi cavetti passano sopra l'alimentatore)
deek_z = 16;
// Centro dei 4 fori dal bordo (stima)
deek_fori = 3.0;
// Viti della Deek-Robot (autofilettanti): 2.5 = M2.5
vite_deek = 2.5;
// Centro della microSD dal bordo dietro della scheda (stima)
sd_da_dietro = 11.4;
// Fessura per la microSD nella parete sinistra: larga, alta
sd_fessura = [13, 3.5];
// Altezza del portapila (il componente più alto)
deek_comp = 5.6;

/* [Alimentatore da breadboard] */
// Striscia del circuito: larga (x), lunga (y, dal jack alla mini-USB), spessore (stima)
alim = [11, 52, 1.6];
// Bordo sinistro della striscia
alim_x = 48;
// Altezza della faccia sotto del circuito
alim_z = 4;
// Jack: largo, lungo, alto (stima)
alim_jack = [9, 14, 11];
// Quanto il jack sporge oltre il circuito (stima)
alim_sporge = 9.5;
// Quanto il jack entra nella parete
jack_dentro = 0.6;
// Alette con i pin OUT1 / OUT2 (verso sinistra, ai due capi): sporgenza, larghezza
alim_alette = [12, 5.5];

/* [Scatola] */
// Altezza interna (dal fondo al coperchio): i cavetti Dupont sulla S2 arrivano a ~24 mm, poi si piegano
altezza = 34;
// Spessore delle pareti
parete = 2;
// Spessore del fondo
fondo_s = 2;
// Spessore del coperchio
coperchio_s = 2;
// Gioco tra il bordino del coperchio e le pareti
gioco = 0.4;
// Viti del coperchio (M3 autofilettanti)
vite_d = 3;
// Raggio degli spigoli verticali
r_spigolo = 3;
// Logo inciso sul coperchio
logo = true;
// Larghezza del logo (simbolo + scritta): se è più di quella che ci sta viene ridotta (la console dice il massimo)
logo_largo = 44; // [20:1:100]
// Profondità dell'incisione (pareti e coperchi sono spessi 2): più profonda si vede di più
logo_prof = 0.6; // [0.2:0.1:1.2]
// Scritte incise accanto alle aperture
scritte = true;
// Numero di lati dei cerchi
$fn = 36;

/* [Hidden] */
use <../Logo/logo_enh.scad>
// Alimentatore: il jack entra di jack_dentro nella parete davanti, il circuito comincia alim_sporge più indietro
alim_y0 = -jack_dentro + alim_sporge;                   // bordo davanti del circuito
alim_cx = alim_x + alim[0] / 2;                         // centro della striscia (e del jack)
// Spazio interno: a destra 9 mm per la colonnina della vite; dietro la Deek-Robot (o il fermo dell'alimentatore) + 8,5
IN_X = alim_x + alim[0] + 9;
IN_Y = max(deek_pos[1] + deek[1] + 8.5, alim_y0 + alim[1] + 2.3 + 8.5);
z_cop = altezza + coperchio_s;                          // faccia sopra del coperchio
// S2
s2_cx = s2_pos[0] + s2[0] / 2;
z_usb = s2_z - s2_usb[2] / 2;                           // centro della USB-C (sotto il circuito)
s2_buchi = [for (sx = [s2_fori[0], s2[0] - s2_fori[0]]) [s2_pos[0] + sx, s2_pos[1] + s2[1] - s2_fori[1]]];
// Deek-Robot
deek_buchi = [for (a = [deek_fori, deek[0] - deek_fori], b = [deek_fori, deek[1] - deek_fori]) [deek_pos[0] + a, deek_pos[1] + b]];
sd_y = deek_pos[1] + deek[1] - sd_da_dietro;           // centro della microSD
sd_z = deek_z + deek[2] + 1.0;                          // la scheda sta ~1 mm sopra il circuito
// Viti del coperchio: negli angoli
viti = [[3.6, 3.6], [IN_X - 3.6, 3.6], [3.6, IN_Y - 3.6], [IN_X - 3.6, IN_Y - 3.6]];   // un po' dentro le pareti (se le toccassero di striscio il solido non sarebbe valido)
echo(str("Scatola: ", IN_X + 2 * parete, " × ", IN_Y + 2 * parete, " × ", altezza + fondo_s + coperchio_s, " mm"));

// Il logo più largo che ci sta sul coperchio (tra gli spigoli tondi, davanti alle viti dietro)
logo_max = floor(min(IN_X + 2 * parete - 2 * r_spigolo, 5.28 * 2 * (18 - 8)));
logo_l = min(logo_largo, logo_max);          // larghezza usata davvero
if (logo) echo(str("Logo: largo ", logo_l, " mm, alto ", logo_l / 5.28, " (massimo ", logo_max, "), inciso ", logo_prof));

// Rettangolo 2D con gli angoli arrotondati di raggio r, dall'angolo a all'angolo b
module tondo(a, b, r) { translate(a + [r, r]) offset(r = r) square(b - a - [2 * r, 2 * r]); }
// Rettangolo 2D centrato con gli angoli arrotondati
module tondo_c(d, r) { offset(r = r) square(d - [2 * r, 2 * r], center = true); }
// Apertura in una parete davanti (asse y), centrata in x e z
module foro_y(cx, cz, d, r) { translate([cx, -parete - 1, cz]) rotate([-90, 0, 0]) linear_extrude(parete + 1.5) tondo_c(d, r); }
// Apertura nella parete sinistra (asse x), centrata in y e z
module foro_x(cy, cz, d, r) { translate([-parete - 1, cy, cz]) rotate([0, 90, 0]) linear_extrude(parete + 1.5) rotate(90) tondo_c(d, r); }
// Scritta incisa 0,5 mm sulla parete davanti, centrata in x, con la base a quota z
module scritta_y(t, cx, z) { translate([cx, -parete + 0.5, z]) rotate([90, 0, 0]) linear_extrude(1) text(t, size = 3.5, halign = "center", font = "Liberation Sans:style=Bold"); }
// Scritta incisa 0,5 mm sulla parete sinistra, centrata in y, con la base a quota z (si legge da fuori)
module scritta_x(t, cy, z) { translate([-parete + 0.5, cy, z]) rotate([90, 0, -90]) linear_extrude(1) text(t, size = 3.5, halign = "center", font = "Liberation Sans:style=Bold"); }

// ---------------- Fondo ----------------
module fondo() {
  difference() {
    union() {
      // guscio: pianta arrotondata estrusa, meno l'interno
      difference() {
        translate([0, 0, -fondo_s]) linear_extrude(altezza + fondo_s) tondo([-parete, -parete], [IN_X + parete, IN_Y + parete], r_spigolo);
        cube([IN_X, IN_Y, altezza + 1]);
      }
      // colonnine delle viti del coperchio, negli angoli
      for (v = viti) translate(concat(v, 0)) cylinder(d = 8, h = altezza);
      // S2: due colonnine sotto i fori (lato antenna), con i pioli
      for (b = s2_buchi) translate(concat(b, 0)) {
        cylinder(d = 4.5, h = s2_z);
        if (s2_pioli) cylinder(d = s2_foro_d - 0.4, h = s2_z + s2[2] + 1);
      }
      // S2: tassello sotto la presa USB-C (la presa appoggia lì, la spina entra sopra)
      translate([s2_cx - s2_usb[0] / 2, s2_pos[1] + 0.5, 0]) cube([s2_usb[0], 4, s2_z - s2_usb[2]]);
      // Deek-Robot: 4 colonnine
      for (b = deek_buchi) translate(concat(b, 0)) cylinder(d = 6, h = deek_z);
      // Alimentatore: tassello a metà, fermo dietro, guida a destra (a sinistra ci sono le alette)
      translate([alim_x, alim_y0 + alim[1] / 2 - 6, 0]) cube([alim[0], 12, alim_z]);
      translate([alim_x, alim_y0 + alim[1] + 0.3, 0]) cube([alim[0], 2, alim_z + alim[2] + 1.5]);
      translate([alim_x + alim[0] + 0.3, alim_y0 + 12, 0]) cube([1.5, alim[1] - 24, alim_z + alim[2] + 1.5]);
    }
    // apertura per la spina USB-C della S2
    foro_y(s2_cx, z_usb, usb_presa, 1.5);
    // apertura del jack: il corpo del jack ci entra (gioco 0,3 per lato)
    translate([alim_cx - alim_jack[0] / 2 - 0.3, -parete - 1, alim_z + alim[2] - 0.1]) cube([alim_jack[0] + 0.6, parete + 1.01, alim_jack[2] + 0.4]);
    // fessura della microSD e incavo per il dito
    foro_x(sd_y, sd_z, sd_fessura, 1);
    translate([-parete - 0.01, sd_y, sd_z]) rotate([0, 90, 0]) cylinder(d = 14, h = 1);
    // fori delle viti: coperchio (M3, profondi 10) e Deek-Robot (profondi 8); diametro - 0,5 per l'autofilettante
    for (v = viti) translate(concat(v, altezza - 10)) cylinder(d = vite_d - 0.5, h = 11);
    for (b = deek_buchi) translate(concat(b, deek_z - 8)) cylinder(d = vite_deek - 0.5, h = 9);
    // finestre sotto i pulsanti 0 e RST della S2, ai due lati della USB-C
    if (s2_pulsanti) for (x = [[s2_pos[0] + 1, s2_cx - s2_usb[0] / 2 - 1], [s2_cx + s2_usb[0] / 2 + 1, s2_pos[0] + s2[0] - 1]])
      translate([x[0], s2_pos[1] + 0.5, -fondo_s - 1]) cube([x[1] - x[0], 7, fondo_s + 1.01]);
    // prese d'aria in basso nella parete destra, accanto all'alimentatore
    for (k = [0 : 5]) translate([IN_X - 1, alim_y0 + 8 + k * 6, 3]) cube([parete + 2, 2, 10]);
    // scritte
    if (scritte) {
      scritta_y("USB", s2_cx, z_usb + usb_presa[1] / 2 + 2.5);
      scritta_y("7-12V", alim_cx, alim_z + alim[2] + alim_jack[2] + 2);
      scritta_x("microSD", sd_y, sd_z + 4);
    }
  }
}

// ---------------- Coperchio ----------------
// Piastra piatta con il bordino che lo centra, il dito che tiene giù la S2, viti svasate, uscite d'aria, logo.
module coperchio() {
  difference() {
    union() {
      translate([0, 0, altezza]) linear_extrude(coperchio_s) tondo([-parete, -parete], [IN_X + parete, IN_Y + parete], r_spigolo);
      // bordino alto 2 mm e spesso 1,2 che entra nel fondo e centra il coperchio (interrotto alle colonnine)
      translate([0, 0, altezza - 2]) difference() {
        translate([gioco, gioco, 0]) cube([IN_X - 2 * gioco, IN_Y - 2 * gioco, 2.01]);
        translate([gioco + 1.2, gioco + 1.2, -1]) cube([IN_X - 2 * gioco - 2.4, IN_Y - 2 * gioco - 2.4, 4]);
        for (v = viti) translate(concat(v, -1)) cylinder(d = 8 + 2 * gioco, h = 4);
      }
      // dito sopra la S2, lato antenna (fra i due fori, oltre i pettini): si ferma 0,3 mm sopra il circuito
      translate([s2_cx, s2_pos[1] + s2[1] - 2.5, s2_z + s2[2] + 0.3]) cylinder(d = 4, h = altezza - s2_z - s2[2] - 0.29);
    }
    // viti: foro passante (vite_d + 0,4) e svasatura per la testa
    for (v = viti) {
      translate(concat(v, altezza - 1)) cylinder(d = vite_d + 0.4, h = coperchio_s + 2);
      translate(concat(v, z_cop - 1.2)) cylinder(d1 = vite_d + 0.4, d2 = vite_d + 3.6, h = 1.21);
    }
    // uscite d'aria sopra l'alimentatore (4 fessure 1,6 × 30)
    for (k = [0 : 3]) translate([alim_x + 1.5 + k * 2.6, alim_y0 + 8, altezza - 1]) cube([1.6, 30, coperchio_s + 2]);
    // logo inciso, al centro dietro le uscite d'aria
    if (logo) translate([IN_X / 2, IN_Y - 18, z_cop - logo_prof]) linear_extrude(logo_prof + 1) logo_enh(logo_l);
  }
}

// ---------------- Schede (solo per controllare, non si stampano) ----------------
// Cavetto Dupont femmina innestato su un pin, verso l'alto: corpo 2,54 × 2,54 × 14 e un tratto di filo
module dupont_su(p, z) { color("black") translate([p[0] - 1.27, p[1] - 1.27, z]) cube([2.54, 2.54, 14]); color("orange") translate([p[0] - 0.6, p[1] - 0.6, z + 14]) cube([1.2, 1.2, 6]); }
module schede() {
  // S2 Mini: circuito, presa USB-C sotto, pettini doppi sopra (8 pin per fila, a 6,5 mm dal lato antenna) con i cavetti
  color("indigo") translate([s2_pos[0], s2_pos[1], s2_z]) cube(s2);
  color("silver") translate([s2_cx - s2_usb[0] / 2, s2_pos[1] - 0.5, s2_z - s2_usb[2]]) cube(s2_usb);
  for (fx = [1.27, 3.81, s2[0] - 3.81, s2[0] - 1.27], k = [0 : 7]) {
    p = [s2_pos[0] + fx, s2_pos[1] + s2[1] - 6.5 - 1.27 - k * 2.54];
    color("dimgray") translate([p[0] - 1.27, p[1] - 1.27, s2_z + s2[2]]) cube([2.54, 2.54, 2.5]);
    if (fx == 1.27 || fx == s2[0] - 1.27) if (k < 4) dupont_su(p, s2_z + s2[2] + 2.5);
  }
  // Deek-Robot: circuito, presa microSD (con la scheda che sporge 2,5 mm), portapila, pettine a 90° e cavetti verso destra
  color("royalblue") translate([deek_pos[0], deek_pos[1], deek_z]) cube(deek);
  color("silver") translate([deek_pos[0] + 0.3, sd_y - 7.5, deek_z + deek[2]]) cube([15, 15, 1.8]);
  color("white") translate([deek_pos[0] - 2.5, sd_y - 5.5, sd_z - 0.4]) cube([10, 11, 0.8]);
  color("saddlebrown") translate([deek_pos[0] + 24, deek_pos[1] + 8, deek_z + deek[2]]) cylinder(d = 14, h = deek_comp);
  hy = deek_pos[1] + deek[1] / 2;   // pettine a metà del lato destro
  color("black") translate([deek_pos[0] + deek[0] - 2.5, hy - 10.2, deek_z + deek[2]]) cube([2.5, 20.4, 2.5]);
  color("black") translate([deek_pos[0] + deek[0] + 3, hy - 10.2, deek_z + deek[2]]) cube([14, 20.4, 2.54]);
  color("orange") translate([deek_pos[0] + deek[0] + 17, hy - 9, deek_z + deek[2] + 0.7]) cube([6, 18, 1.2]);
  // Alimentatore: striscia, alette con i pin OUT, jack, mini-USB dietro, cavetti su OUT2 (lato jack)
  color("navy") translate([alim_x, alim_y0, alim_z]) {
    cube(alim);
    translate([-alim_alette[0], 0, 0]) cube([alim_alette[0], alim_alette[1], alim[2]]);
    translate([-alim_alette[0], alim[1] - alim_alette[1], 0]) cube([alim_alette[0], alim_alette[1], alim[2]]);
  }
  color("black") translate([alim_cx - alim_jack[0] / 2, -jack_dentro, alim_z + alim[2]]) cube(alim_jack);
  color("silver") translate([alim_cx - 3.8, alim_y0 + alim[1] - 9, alim_z + alim[2]]) cube([7.6, 9.2, 4]);
  for (k = [0 : 2]) dupont_su([alim_x - alim_alette[0] + 1.6, alim_y0 + 1.6 + k * 2.54], alim_z + alim[2] + 2.5);
  color("dimgray") for (j = [0 : 1], k = [0 : 2]) translate([alim_x - alim_alette[0] + 0.3 + j * 2.54, alim_y0 + alim[1] - alim_alette[1] + 0.3 + k * 2.54 * 0.6, alim_z + alim[2]]) cube([2, 1.5, 8.5]);
}

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  difference() {
    union() { color("whitesmoke") fondo(); if (mostra_coperchio) color("lightblue", 0.6) coperchio(); }
    if (sezione) translate([-50, -50, -50]) cube([200, sd_y + 50, 100]);
  }
  if (mostra_schede) schede();
} else if (parte == "fondo") {
  translate([0, 0, fondo_s]) { fondo(); if (mostra_schede) schede(); }
} else if (parte == "coperchio") {
  // girato con rotate(), non con mirror(): fino al 2026-12-18 il coperchio usciva speculare (scritte e aperture)
  translate([0, IN_Y, z_cop]) rotate([180, 0, 0]) { coperchio(); if (mostra_schede) schede(); }
} else if (parte == "stampa") {
  translate([0, 0, fondo_s]) fondo();
  translate([0, IN_Y + IN_Y + 2 * parete + 10, z_cop]) rotate([180, 0, 0]) coperchio();
}
