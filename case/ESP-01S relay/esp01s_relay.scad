// =====================================================================================================================
// ESP-NOW Home — SCATOLA DEI MODULI RELÈ ESP-01S
// Due basette diverse con lo stesso ESP-01S innestato sopra, scelte con "scheda" (richiesta dell'utente 2026-12-17):
//   "esp01s" = basetta "ESP-01S Relay" con i morsetti a vite (relè su GPIO0, tasto RST sul lato corto, ESP-01S su
//              uno zoccolo alto sul lato destro; misurata con il calibro): è quella del firmware nodo_esp01s.
//   "lc"     = basetta più lunga con il microcontrollore STC, il pettine a 4 pin e i morsetti grandi (tipo "LC
//              Technology ESP-01 Relay"): comanda il relè con comandi seriali, quindi con il firmware nodo_esp01s
//              NON funziona (vedi il manuale); la scatola va bene lo stesso (per esempio con ESPHome).
// Tutte le misure sono in mm. LE MISURE DELLE BASETTE SONO STIMATE DALLE FOTO CON IL RIGHELLO (± 1 mm): prima di
// stampare controllale con il calibro (tabella "basette" più sotto). La prima stampa è una prova.
// =====================================================================================================================
//
// COM'È FATTA
// - La basetta appoggia su due binari sotto i lati corti (sotto ci stanno le punte delle saldature) e la tengono in posizione
//   3 dentini sui bordi (sinistra, destra, dietro). Il coperchio ha un piolo che scende fin quasi sul relè: la basetta
//   non può alzarsi. Niente viti nella basetta.
// - I morsetti guardano la parete davanti. Davanti ai morsetti c'è una feritoia aperta verso l'alto (una per
//   morsetto, o una sola se sono attaccati), larga quanto i morsetti e alta quanto i fili: la basetta si cala dentro con i fili già avvitati. Il coperchio ha una linguetta
//   che chiude ogni feritoia fino sopra i fili (non resta un buco aperto verso i morsetti).
// - Sotto ogni feritoia, fuori, un occhiello per una fascetta che stringe i fili (così uno strattone non tira i
//   morsetti).
// - Coperchio con 4 viti M3 × 10 autofilettanti negli angoli; alette con foro Ø 4 per fissarla (facoltative).
// - Basetta "esp01s": foro sul lato destro davanti al tasto RST (si preme con uno stuzzicadenti).
//
// ⚠ 230 V: sui morsetti del relè c'è la tensione di rete. Stampa in PETG (o ABS/ASA), usa fili adatti, chiudi
//   sempre il coperchio prima di dare corrente e metti la scatola dove non si tocca (per esempio dentro una scatola
//   di derivazione). Se non sei pratico di impianti elettrici, fallo fare a un elettricista.
//
// COME SI USA
//   Apri con OpenSCAD, Finestra → Customizer, scegli "scheda" e "parte", F6, File → Export (3MF o STL):
//     "fondo" (sul piatto così com'è) · "coperchio" (già girato a faccia in giù) · "stampa" (tutti e due) ·
//     "assemblato" (per controllare, con la basetta colorata) · "urto" (solo le parti che si toccano: deve essere vuoto).
//   La basetta si vede in tutte le viste tranne "stampa" e "urto": per esportare solo "fondo" o solo "coperchio" togli
//   prima la spunta a mostra_scheda, se no finisce nel file.
//   I valori cambiati nel Customizer non vengono scritti nel file: quelli giusti vanno riportati qui sotto.
//
// SISTEMA DI RIFERIMENTO
//   Origine = angolo davanti a sinistra della basetta (davanti = lato dei morsetti), z = 0 sul fondo interno.
//   x lungo la basetta, y verso dietro, z in alto. Le misure dei pezzi sono date rispetto alla basetta.
//
// MODIFICHE TIPICHE
//   - La basetta non entra o balla: le misure in basette() (circuito, relè, ESP-01S, morsetti), poi "gioco_pcb".
//   - Le feritoie non sono davanti ai morsetti: l'x dei morsetti in basette().
//   - Il piolo del coperchio tocca un componente: "piolo" in basette() (posizione sopra il relè).
//   - I fili sono più grossi: "filo_d" (altezza delle feritoie).
// =====================================================================================================================

/* [Cosa disegnare] */
// Quale basetta: esp01s = "ESP-01S Relay" con i morsetti; lc = basetta lunga con il microcontrollore STC
scheda = "esp01s"; // [esp01s, lc]
// Cosa disegnare: assemblato = per controllare; fondo / coperchio = un pezzo da esportare; stampa = tutti e due; urto = collisioni
parte = "assemblato"; // [assemblato, fondo, coperchio, stampa, urto]
// Mostra la basetta colorata in tutte le viste tranne "stampa" e "urto" (per esportare un pezzo da solo: togli la spunta)
mostra_scheda = true;

/* [Misure comuni] */
// Altezza dei binari sotto la basetta (sotto sporgono le punte delle saldature, ~2,5 mm)
sotto = 4;
// Gioco attorno alla basetta
gioco_pcb = 0.6;
// Spazio tra i morsetti e la parete davanti (per la piega dei fili)
spazio_fili = 3;
// Diametro dei fili con l'isolante (1,5 mm² ≈ 3 mm): altezza delle feritoie
filo_d = 3.4;
// Altezza del centro dell'ingresso dei fili sopra la basetta (morsetti a vite da 10 mm)
filo_z = 4;
// Spazio libero sopra il componente più alto
sopra = 2;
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
// Alette con il foro per fissare la scatola
alette = true;
// Logo inciso sul coperchio
logo = true;
// Larghezza del logo (simbolo + scritta): se è più di quella che ci sta viene ridotta (la console dice il massimo)
logo_largo = 46; // [20:1:100]
// Profondità dell'incisione (pareti e coperchi sono spessi 2): più profonda si vede di più
logo_prof = 0.6; // [0.2:0.1:1.2]
// Numero di lati dei cerchi
$fn = 36;

/* [Hidden] */
use <../Logo/logo_enh.scad>

// Misure delle basette, tutte rispetto all'angolo davanti a sinistra del circuito (stimate dalle foto):
//   pcb      = [lungo x, largo y]
//   rele     = [x0, y0, x1, y1, alto sopra il circuito]
//   esp      = [x0, y0, x1, y1, z0, z1] (z sopra il circuito; x1 può andare oltre il circuito: sporge)
//   morsetti = [[x0, x1, numero di poli, scritta sul coperchio], ...] (sul bordo davanti, profondi 7,5, alti 10,
//              sporgono 0,5 davanti)
//   altri    = [[x0, y0, x1, y1, alto], ...] (pettini, chip: solo per controllare le collisioni)
//   margini  = [sinistra, destra, dietro] spazio interno oltre il circuito (per le colonnine delle viti e le sporgenze)
//   piolo    = [x, y] del piolo del coperchio (sopra il relè, lontano dall'ESP-01S)
//   rst      = [y, z sopra il circuito] del tasto RST sul lato destro, oppure [] se non c'è
//   feritoie = [[x0, x1], ...] delle feritoie dei fili nella parete davanti (morsetti vicini = una sola)
//   spessore = spessore del circuito
//   zoccolo  = [x0, y0, x1, y1] del pettine femmina su cui è innestato l'ESP-01S (alto fino alla faccia sotto dell'ESP)
//   fori     = [[x, y, diametro], ...] fori di fissaggio del circuito: dal fondo sale un piolo che ci entra
function basette(s) = s == "lc" ? [
    // MISURATA con il calibro dall'utente il 2026-12-17 (spessore del circuito, zoccolo e chip STC stimati)
    [48, 27.7],                                 // pcb
    [0.5, 9, 15.5, 27.7, 17],                   // relè (SRD-05VDC)
    [16, 11, 40.5, 25.4, 13, 15],               // ESP-01S coricato sullo zoccolo
    [[1, 16, 3, "230 V"], [34.5, 44, 2, "5 V"]],          // morsetti: relè (NC COM NO) e alimentazione 5 V
    [[20.5, 1, 30, 3.5, 10], [20, 4, 30, 9, 2]],          // pettine a 4 pin, chip STC (sotto l'ESP-01S)
    [7, 7, 2.5],                                // margini (le colonnine delle viti non devono toccare gli angoli)
    [8, 20],                                    // piolo
    [],                                         // niente tasto RST
    [[1, 16], [34.5, 44]],                      // feritoie: una per morsetto
    1.6,                                        // spessore del circuito (stimato)
    [16.5, 13.1, 21.5, 23.3],                   // zoccolo 2 × 4 sotto l'estremità sinistra dell'ESP-01S (stimato)
    []                                          // niente fori di fissaggio
  ] : [
    // MISURATA con il calibro dall'utente il 2026-12-17
    [36.5, 25],                                 // pcb
    [0, 8.5, 20, 25, 16],                       // relè
    [21, 0, 36.5, 25, 12.5, 17],                // ESP-01S rialzato sullo zoccolo, lungo tutta la larghezza
    [[0.5, 11, 3, "230 V"], [13.5, 21, 2, "5 V"]],        // morsetti: relè e alimentazione 5 V
    [[31, 9, 37, 15, 5]],                       // tasto RST sul bordo destro (centro a y 12, alto 3)
    [7, 7, 2.5],                                // margini (le colonnine delle viti non devono toccare gli angoli)
    [6, 17],                                    // piolo
    [12, 3],                                    // tasto RST: y, z
    [[0.5, 11], [13.5, 21]],                    // feritoie: una per morsetto (2,5 mm tra i due)
    1.0,                                        // spessore del circuito
    [23.7, 0.8, 33.8, 6.5],                     // zoccolo 2 × 4 sotto l'estremità davanti dell'ESP-01S (stimato dalla foto)
    [[30, 21, 4.3]]                             // foro di fissaggio Ø 4,3
  ];

B = basette(scheda);
pcb = B[0]; rele = B[1]; esp = B[2]; morsetti = B[3]; altri = B[4]; marg = B[5]; piolo = B[6]; rst = B[7]; feritoie = B[8];
pcb_s = B[9]; zoccolo = B[10]; fori = B[11];
z_pcb = sotto;                                  // faccia sotto del circuito
z_su = sotto + pcb_s;                           // faccia sopra del circuito
alto_max = max([rele[4], esp[5], 10, for (a = altri) a[4]]);
// Interno della scatola: da x0 a x1, da y0 a y1, alto H_in
X0 = -marg[0]; X1 = pcb[0] + marg[1];
Y0 = -0.5 - spazio_fili; Y1 = pcb[1] + marg[2];
H_in = z_su + alto_max + sopra;
L_in = X1 - X0; W_in = Y1 - Y0;
// Colonnine delle viti negli angoli (Ø 6,5), centri a 3 dalle pareti (un po’ dentro, così si attaccano)
viti = [for (x = [X0 + 3, X1 - 3], y = [Y0 + 3, Y1 - 3]) [x, y]];
// Feritoie dei fili: [x0, x1] di ogni morsetto, da z_fondo a sopra il filo
z_filo = z_su + filo_z;
fer_z0 = z_filo - filo_d / 2; fer_z1 = z_filo + filo_d / 2;
echo(str("Scatola ", scheda, ": ", L_in + 2 * parete, " × ", W_in + 2 * parete, " × ", H_in + fondo_s + coperchio_s, " mm"));
// Le colonnine delle viti davanti non devono stare davanti alle feritoie
for (m = feritoie) {
  assert(m[0] > X0 + 6.5 - 0.01 && m[1] < X1 - 6.5 + 0.01,
         str("La feritoia del morsetto ", m, " finisce sulla colonnina di una vite: aumenta i margini"));
}

// Le colonnine non devono toccare gli angoli della basetta (raggio 3,25 + gioco)
for (v = viti, c = [[0, 0], [pcb[0], 0], [0, pcb[1]], [pcb[0], pcb[1]]])
  assert(norm(v - c) > 3.25 + gioco_pcb / 2,
         str("La colonnina in ", v, " tocca l'angolo ", c, " della basetta: aumenta i margini"));

// Rettangolo 2D con gli angoli arrotondati di raggio r, dall'angolo a all'angolo b
module tondo(a, b, r) { translate(a + [r, r]) offset(r = r) square(b - a - [2 * r, 2 * r]); }
// Parallelepipedo dall'angolo a all'angolo b in pianta, da z0 a z1
module rett(a, b, z0, z1) { translate([a[0], a[1], z0]) cube([b[0] - a[0], b[1] - a[1], z1 - z0]); }

// ---------------- Fondo ----------------
module fondo() {
  difference() {
    union() {
      // guscio: pianta arrotondata estrusa, meno l'interno
      difference() {
        translate([0, 0, -fondo_s]) linear_extrude(H_in + fondo_s) tondo([X0 - parete, Y0 - parete], [X1 + parete, Y1 + parete], r_spigolo);
        rett([X0, Y0], [X1, Y1], 0, H_in + 1);
      }
      // colonnine delle viti del coperchio
      for (v = viti) translate([v[0], v[1], 0]) cylinder(d = 6.5, h = H_in);
      // due binari sotto i lati corti della basetta: entrano solo 1,2 mm sotto il circuito, dove non ci sono saldature
      for (x = [-gioco_pcb / 2 - 1, pcb[0] - 1.2]) rett([x, 1], [x + 1.2 + gioco_pcb / 2 + 1, pcb[1] - 1], 0, z_pcb);
      // 3 dentini che la tengono in posizione: a sinistra, a destra, dietro (fino a 1 mm sopra il circuito)
      g = gioco_pcb / 2;
      rett([-g - 1.5, pcb[1] / 2 - 3], [-g, pcb[1] / 2 + 3], 0, z_su + 1);
      // (quello a destra lontano dal tasto RST)
      yd = len(rst) == 2 ? rst[0] + 4 : pcb[1] / 2 + 2;
      rett([pcb[0] + g, yd], [pcb[0] + g + 1.5, yd + 6], 0, z_su + 1);
      // pioli nei fori di fissaggio del circuito (0,5 più stretti), fino a 1 mm sopra il circuito
      for (f = fori) translate([f[0], f[1], 0]) cylinder(d = f[2] - 0.5, h = z_su + 1);
      rett([pcb[0] / 2 - 3, pcb[1] + g], [pcb[0] / 2 + 3, pcb[1] + g + 1.5], 0, z_su + 1);
      // occhielli fuori, sotto ogni feritoia, per la fascetta dei fili
      for (m = feritoie) translate([(m[0] + m[1]) / 2 - 3, Y0 - parete - 3.5, -fondo_s])
        difference() { cube([6, 3.5 + 0.01, fer_z0 - 1 + fondo_s]); translate([1.5, 1, -1]) cube([3, 1.6, fer_z0 + fondo_s + 2]); }
      // alette per fissarla, sui lati corti, al livello del fondo
      if (alette) for (s = [0, 1]) {
        xc = s == 0 ? X0 - parete - 5 : X1 + parete + 5;
        translate([xc, (Y0 + Y1) / 2, -fondo_s]) difference() {
          hull() { cylinder(d = 10, h = 2.5); translate([(s == 0 ? 1 : -1) * 6, -5, 0]) cube([0.01, 10, 2.5]); }
          translate([0, 0, -1]) cylinder(d = 4.2, h = 5);
        }
      }
    }
    // fori delle viti, profondi 10 mm dalla cima delle colonnine
    for (v = viti) translate([v[0], v[1], H_in - 10]) cylinder(d = vite_d - 0.5, h = 11);
    // feritoie dei fili nella parete davanti, aperte verso l'alto
    for (m = feritoie) rett([m[0], Y0 - parete - 1], [m[1], Y0 + 1], fer_z0, H_in + 1);
    // foro davanti al tasto RST sul lato destro (Ø 3,5)
    if (len(rst) == 2) translate([X1 - 1, rst[0], z_su + rst[1]]) rotate([0, 90, 0]) cylinder(d = 3.5, h = parete + 2);
    // tre feritoie di aerazione in basso sulla parete dietro
    for (i = [-1, 0, 1]) translate([(X0 + X1) / 2 + i * 6 - 1, Y1 - 1, 1.5]) cube([2, parete + 2, 6]);
  }
}

// Il logo più largo che ci sta sul coperchio (tra gli spigoli tondi, tra le scritte davanti e le viti dietro)
logo_max = floor(min(L_in + 2 * parete - 2 * r_spigolo, 5.28 * (W_in - 2 * 8)));
logo_l = min(logo_largo, logo_max);          // larghezza usata davvero
if (logo) echo(str("Logo: largo ", logo_l, " mm, alto ", logo_l / 5.28, " (massimo ", logo_max, "), inciso ", logo_prof));

// ---------------- Coperchio ----------------
// Disegnato al suo posto (piastra da H_in a H_in + coperchio_s); bordino, linguette e piolo scendono verso il basso.
module coperchio() {
  difference() {
    union() {
      translate([0, 0, H_in]) linear_extrude(coperchio_s) tondo([X0 - parete, Y0 - parete], [X1 + parete, Y1 + parete], r_spigolo);
      // bordino alto 2 e spesso 1,2 che lo centra (interrotto attorno alle colonnine delle viti e alle feritoie)
      difference() {
        rett([X0 + gioco, Y0 + gioco], [X1 - gioco, Y1 - gioco], H_in - 2, H_in + 0.01);
        rett([X0 + gioco + 1.2, Y0 + gioco + 1.2], [X1 - gioco - 1.2, Y1 - gioco - 1.2], H_in - 3, H_in + 1);
        for (v = viti) translate([v[0], v[1], H_in - 3]) cylinder(d = 7, h = 4);
        for (m = feritoie) rett([m[0] - 0.01, Y0 - 1], [m[1] + 0.01, Y0 + 2], H_in - 3, H_in + 1);
      }
      // linguette che chiudono le feritoie dei fili fino a 0,3 mm sopra i fili
      for (m = feritoie) rett([m[0] + gioco / 2, Y0 - parete], [m[1] - gioco / 2, Y0], fer_z1 + 0.3, H_in + 0.01);
      // piolo che tiene giù la basetta: arriva a 0,5 mm dal relè
      translate([piolo[0], piolo[1], z_su + rele[4] + 0.5]) cylinder(d = 5, h = H_in - z_su - rele[4] - 0.5 + 0.01);
    }
    // viti: foro passante e svasatura per la testa
    for (v = viti) {
      translate([v[0], v[1], H_in - 1]) cylinder(d = vite_d + 0.4, h = coperchio_s + 2);
      translate([v[0], v[1], H_in + coperchio_s - 1.2]) cylinder(d1 = vite_d + 0.4, d2 = vite_d + 3.6, h = 1.21);
    }
    // logo inciso sulla faccia di sopra (il coperchio si stampa a faccia in giù)
    if (logo) translate([(X0 + X1) / 2, (Y0 + Y1) / 2, H_in + coperchio_s - logo_prof]) linear_extrude(logo_prof + 1)
      logo_enh(logo_l);
    // sopra ogni morsetto cosa ci va (230 V = rete sul relè, 5 V = alimentazione), vicino alla parete davanti
    for (m = morsetti) translate([(m[0] + m[1]) / 2, Y0 + 2.5, H_in + coperchio_s - 0.6]) linear_extrude(1)
      text(m[3], size = 3, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
  }
}

// ---------------- Basetta (solo per controllare, non si stampa) ----------------
// Il circuito con i suoi fori di fissaggio
module circuito() {
  difference() { rett([0, 0], pcb, z_pcb, z_su); for (f = fori) translate([f[0], f[1], z_pcb - 1]) cylinder(d = f[2], h = pcb_s + 2); }
}
// Le punte delle saldature sotto (nessuna attorno ai fori di fissaggio)
module saldature() {
  difference() {
    rett([1.5, 1.5], [pcb[0] - 1.5, pcb[1] - 1.5], z_pcb - 2.5, z_pcb);
    for (f = fori) translate([f[0], f[1], z_pcb - 3]) cylinder(d = f[2] + 2, h = 4);
  }
}

module scheda_3d() {
  color("royalblue") circuito();                                                                      // circuito
  color("silver") saldature();                                                                        // punte delle saldature
  color("dodgerblue") rett([rele[0], rele[1]], [rele[2], rele[3]], z_su, z_su + rele[4]);             // relè
  color("black") rett([esp[0], esp[1]], [esp[2], esp[3]], z_su + esp[4], z_su + esp[5]);              // ESP-01S
  color("dimgray") rett([zoccolo[0], zoccolo[1]], [zoccolo[2], zoccolo[3]], z_su, z_su + esp[4]);   // zoccolo
  for (m = morsetti) color("mediumseagreen") rett([m[0], -0.5], [m[1], 7], z_su, z_su + 10);          // morsetti
  for (a = altri) color("gold") rett([a[0], a[1]], [a[2], a[3]], z_su, z_su + a[4]);                  // altro
  for (m = morsetti) color("orange") rett([m[0] + 0.8, Y0 - parete - 8], [m[1] - 0.8, -0.5], fer_z0, fer_z1);   // fili
}

// La basetta senza i fili (per il controllo delle collisioni)
module scheda_solida() {
  circuito(); saldature();
  rett([rele[0], rele[1]], [rele[2], rele[3]], z_su, z_su + rele[4]);
  rett([esp[0], esp[1]], [esp[2], esp[3]], z_su + esp[4], z_su + esp[5]);
  rett([zoccolo[0], zoccolo[1]], [zoccolo[2], zoccolo[3]], z_su, z_su + esp[4]);
  for (m = morsetti) rett([m[0], -0.5], [m[1], 7], z_su, z_su + 10);
  for (a = altri) rett([a[0], a[1]], [a[2], a[3]], z_su, z_su + a[4]);
}

// ---------------- Cosa disegnare ----------------
if (parte == "assemblato") {
  color("whitesmoke") fondo(); color("lightblue", 0.5) coperchio();
  if (mostra_scheda) scheda_3d();
} else if (parte == "fondo") {
  translate([0, 0, fondo_s]) { fondo(); if (mostra_scheda) scheda_3d(); }
} else if (parte == "coperchio") {
  // girato con rotate(), non con mirror(): fino al 2026-12-18 il coperchio usciva speculare (scritte e aperture)
  translate([0, Y0 + Y1, H_in + coperchio_s]) rotate([180, 0, 0]) { coperchio(); if (mostra_scheda) scheda_3d(); }
} else if (parte == "stampa") {
  translate([0, 0, fondo_s]) fondo();
  translate([0, Y0 + Y1 + W_in + 2 * parete + 12, H_in + coperchio_s]) rotate([180, 0, 0]) coperchio();
} else if (parte == "urto") {
  // tutto ciò che si compenetra (a parte i fili nelle feritoie): deve uscire vuoto
  intersection() { union() { fondo(); coperchio(); } scheda_solida(); }
  intersection() { fondo(); coperchio(); }
}
