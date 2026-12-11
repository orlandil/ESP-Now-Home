// ESP-NOW Home — scatola principale (ESP rete + ESP radio + ventola + UPS 18650), da appoggiare su un ripiano.
// Misure in mm, prese da case/measurements.xlsx. Si apre con OpenSCAD (openscad.org):
//   F5 = anteprima, F6 = calcolo, poi File → Export → STL o 3MF.
// "parte" sceglie cosa disegnare: "assemblato" (con le schede in trasparenza, per controllare),
// "scatola", "coperchio", "stampa" (scatola e coperchio affiancati, pronti per la stampa),
// "dima" (la millefori 1:1 vista dal lato dei componenti, con i pettini da saldare: esportala in SVG/PDF e stampala
// al 100 %; main_box_template.pdf/svg).
//
// Disposizione (vista dall'alto, il davanti è in basso):
//
//   ┌──────────────────────────────────┐   dietro
// ◘SD[modulo SD]      [ ESP rete   ]◀─┼── antenna dell'ESP rete verso destra
//  ◀antenna[ ESP radio ] [HW-517]      │   (le due schede su pettini femmina sulla millefori 90 × 70)
//   │                                  │   ← 15 mm liberi: la cella resta lontana dalle antenne
//   ◘ USB-C [ UPS 18650 ▭▭▭▭▭▭▭▭▭▭ ]    │   davanti
//   └──────────────────────────────────┘
//   Ventola da 50 mm nel coperchio, dietro a sinistra, che soffia fuori (in alto): l'aria entra dalle feritoie
//   in basso sui fianchi, passa sull'UPS e sulle schede ed esce dal coperchio.
//   Coperchio solo appoggiato: un bordo interno lo centra, niente incastri né viti.

/* [Cosa disegnare] */
// assemblato = tutto montato per controllare; stampa = scatola e coperchio affiancati
parte = "assemblato"; // [assemblato, scatola, coperchio, stampa, dima]
// Solo in "assemblato":
mostra_coperchio = true;
mostra_componenti = true;
// Taglio a metà per vedere dentro (in "assemblato")
sezione = false;

use <../Logo/logo_enh.scad>   // logo del progetto (logo_enh, logo_enh_simbolo)
use <../Common/antenna_mount.scad>   // foro per l'antenna esterna (antenna_foro)

/* [Misure] */

// ---------------- Misure dei componenti (dal file Excel) ----------------
millefori   = [90, 70, 1.5];
ups         = [90, 42.5, 30];   // LX-2BUPS: circuito sopra 2 portabatterie 18650 (in parallelo), altezza totale
ups_pcb_z   = 21.4;             // altezza del circuito dal fondo (modello 3D LX-2BUPS.3mf)
ups_base    = [79.7, 41];       // ingombro dei 2 portabatterie sotto il circuito (modello 3D: 2 × 77 × 20,5;
                                // lunghezza +1,7 mm dopo la prima stampa di prova, 2026-11-29, altro +1 il 2026-12-01)
ups_base_da_usb = 7.8;          // inizio dei portabatterie dalla punta della USB-C (modello 3D: il circuito sporge
                                // 6,7 mm dal lato USB-C e 4,8 mm dal lato UPS±; la USB-C sporge 1,1 mm dal circuito)
esp_rete    = [56, 28.05, 11];  // YD-ESP32-S3 (VCC-GND): circuito; le 2 USB-C su un lato corto
rete_antenna = 7;               // l'antenna del modulo sporge oltre il circuito, dal lato opposto alle USB
esp_radio   = [53.3, 28.5, 5];  // ESP32 DevKit 30 pin, USB-C; antenna al capo opposto alla USB
radio_sporge = 8;               // spazio a sinistra della millefori riservato all'antenna della radio (larghezza scatola)
hw517       = [34, 18, 11];
ventola     = [50, 50, 11];
ventola_fori = 40;              // interasse dei fori della ventola
ventola_foro_d = 4.3;
// Interruttore di accensione a bilanciere (l'UPS non ha un suo interruttore): va sul + dei 5 V tra l'UPS e la
// millefori, così le celle continuano a caricarsi anche a sistema spento. Sulla parete davanti, a destra dell'UPS.
interr_foro    = [7.1, 19.5];   // foro nel pannello (larghezza, altezza): montato in verticale (+0,5 dopo la stampa di prova)
interr_cornice = [10, 21];      // cornice che resta fuori
interr_prof    = 20;            // profondità dietro al pannello
interr_pannello = 1.6;          // parete assottigliata attorno al foro: gli scatti a molla tengono pannelli sottili
interr_z       = 18;            // centro del foro dal fondo interno

// ---------------- Da verificare sulle foto ----------------
pettine_h   = 8.5;              // altezza dei pettini femmina su cui si innestano le schede
usb_ups_z   = 1.2;              // centro della USB-C dell'UPS sopra il suo circuito (modello 3D: 24,2 mm dal fondo)
usb_ups_foro = [13, 8];         // apertura per la spina USB-C (larghezza, altezza)
led_da_usb  = 21;               // LED RGB dell'ESP rete: distanza dal bordo delle USB (dalle foto)
led_spost   = 7;                // e spostamento dal centro, verso il retro della scatola
millefori_fori = [85.5, 65.5];  // interasse dei fori di fissaggio della millefori (misurato, 2026-11-29), centrati
// Griglia della millefori e pettini (2026-11-30): le schede stanno sui fori veri, così scatola e dima coincidono
millefori_griglia = [31, 26];   // fori (lungo × largo) a passo 2,54, centrati: contati dall'utente (2026-11-30)
passo       = 2.54;
file_pettini = 25.4;            // distanza tra le due file di pin: ESP rete (modello 3D, 2 × 22) e radio (DevKit 2 × 15)
rete_pin_i  = 9;                // ESP rete: colonna del primo pin dal lato delle USB (i 22 pin arrivano alla colonna 30)
rete_j      = 14;               // ESP rete: fila davanti dei pin (l'altra è 10 fori più in là)
radio_j     = 0;                // radio: fila davanti dei pin
radio_pin1  = 12.5;             // radio: dal capo dell'antenna al centro del primo pin (STIMA: da misurare)
sd_i        = 0;                // modulo SD: colonna del pettine (la più vicina alla parete sinistra)
sd_j        = 18;               // modulo SD: primo dei 6 pin (fino a sd_j + 5)
sd_pin_da_bordo = 2.75;         // modulo SD: dal bordo interno del circuito alla fila del pettine (stima)

// ---------------- Scatola ----------------
parete   = 2.4;
fondo    = 2.4;
gioco    = 3;      // spazio tra i componenti e le pareti
stacco   = 15;     // tra UPS e millefori (cella lontana dalle antenne)
culla_h  = 8;      // altezza degli angolari che tengono fermi i portabatterie
colonna_mf  = 6;   // altezza delle colonnine sotto la millefori
spazio_sopra = 3;  // tra il punto più alto e la ventola
bordo_h  = 6;      // bordo del coperchio che entra nella scatola
bordo_s  = 1.6;
tolleranza = 0.4;
coperchio_s = 2.4;
spigolo_r = 3.5;  // raggio degli spigoli verticali, scatola e coperchio
smusso   = 1.2;    // smusso dello spigolo in basso della scatola e di quello in alto del coperchio
piede_d  = 10;
piede_h  = 2;
$fn = 48;

/* [Linguette del coperchio] */
// Due linguette sul lato dietro (quello della ventola) entrano in due finestre della parete: il coperchio si infila
// inclinato, si abbassa davanti e da lì ruota come su una cerniera. Niente perni: giochi larghi per una stampante comune.
linguette = true;
linguetta_largo = 12;
linguetta_s     = 2;     // spessore (in verticale)
linguetta_gioco = 0.6;   // gioco per lato nella finestra
linguetta_z     = 4;     // centro della linguetta sotto il bordo della scatola
apertura = 0;            // solo per "assemblato": coperchio aperto di questi gradi, per controllare il movimento
// Vite sul lato opposto alle linguette (davanti, al centro): colonnina a mensola nella parete, M3 × 10 autofilettante
vite_davanti = true;
/* [Modulo microSD] */
// Modulo microSD SPI a 3,3 V (storico) con il suo pettine maschio da 6 saldato nell'angolo dietro a sinistra della millefori,
// con la scheda verso la parete sinistra: sporge oltre la millefori (come la radio) e dalla fessura nella parete
// si spinge/tira la scheda senza aprire la scatola. Misurati dall'utente (2026-11-30): circuito 17 × 18, presa sul
// lato da 17, alta 2 e larga 14 sopra il circuito, circuito spesso 1. Stimati: lunghezza della presa, sporgenza
// della microSD.
sd = true;
sd_mod   = [18, 17, 1];     // circuito del modulo: lungo (verso l'interno), largo (lato con la presa), spessore
sd_presa = [15, 14, 2];     // presa della scheda (sopra il circuito, sul lato verso la parete)
sd_scheda_sporge = 2;       // quanto la microSD inserita esce dalla presa
sd_pettine = 2.5;           // plastica del pettine maschio tra millefori e modulo
sd_fessura = [14, 4.5];     // fessura nella parete (larga, alta): la microSD è 11 × 0,8

/* [Antenna esterna] */
// Predisposizione per un'antenna esterna dell'ESP rete (connettore IPEX sulla scheda → cavetto → SMA o RP-SMA da
// pannello): foro da 6,5 mm sul fianco destro, accanto all'antenna della scheda, chiuso da una pellicola da 0,4 mm
// che si sfonda solo se serve. Il dado (8 mm) sta dentro, sopra l'antenna stampata e sotto il bordo del coperchio.
antenna_esterna = true;
ant_z = 27;              // centro del foro dal fondo interno

vd_y   = 4;              // centro della vite dalla faccia interna della parete davanti
vd_h   = 9;              // altezza della colonnina sotto il bordo della scatola

/* [Logo sul coperchio] */
// "inciso": logo scavato nel coperchio (si stampa bene a faccia in giù, come il coperchio è pensato).
// "rilievo": logo in rilievo; a faccia in giù il coperchio poggerebbe solo sul logo: servono i supporti.
logo = "inciso"; // [inciso, rilievo, nessuno]
logo_largo = 95;   // larghezza di simbolo + scritta
logo_prof  = 0.6;  // profondità (o altezza) del logo: 3 strati da 0,2
logo_y     = 38;   // centro del logo dal bordo davanti (parte libera: la ventola e il LED sono dietro)

/* [Hidden] */

// Interno
int_x = radio_sporge + millefori[0] + rete_antenna + 2 * gioco;
int_y = gioco + ups[1] + stacco + millefori[1] + gioco;
alto_schede = colonna_mf + millefori[2] + pettine_h + max(esp_rete[2], esp_radio[2], hw517[2]);
int_z = max(ups[2] + spazio_sopra, alto_schede + spazio_sopra + ventola[2]);

// Posizioni (angolo in basso a sinistra, coordinate interne)
ups_pos = [0.5, gioco, 0];   // contro la parete sinistra: la spina deve arrivare alla USB-C
ups_base_pos = [ups_pos[0] + ups_base_da_usb, ups_pos[1] + (ups[1] - ups_base[1]) / 2, 0];
// griglia dei fori: g0 = primo foro dall'angolo della millefori; foro(i, j) in coordinate della millefori
g0 = [(millefori[0] - (millefori_griglia[0] - 1) * passo) / 2, (millefori[1] - (millefori_griglia[1] - 1) * passo) / 2];
function foro(i, j) = g0 + [i, j] * passo;
// la millefori sta in modo che l'antenna della radio (primo pin sulla colonna 0) arrivi a "gioco" dalla parete
mf_pos  = [gioco + max(0, radio_pin1 - g0[0]), gioco + ups[1] + stacco, colonna_mf];
mf_top  = colonna_mf + millefori[2];
// radio: 2 × 15 pin dalla colonna 0, antenna a sinistra fuori dalla griglia (niente rame sotto)
radio_pos = mf_pos + [g0[0] - radio_pin1, foro(0, radio_j)[1] - (esp_radio[1] - file_pettini) / 2, millefori[2] + pettine_h];
hw_pos    = mf_pos + [millefori[0] - hw517[0] - 1, radio_pos[1] - mf_pos[1] + (esp_radio[1] - hw517[1]) / 2, millefori[2]];
// ESP rete: 2 × 22 pin centrati sul circuito, dalla colonna rete_pin_i; antenna a destra oltre l'ultima colonna
rete_pos  = mf_pos + [foro(rete_pin_i, 0)[0] - (esp_rete[0] - 21 * passo) / 2,
                      foro(0, rete_j)[1] - (esp_rete[1] - file_pettini) / 2, millefori[2] + pettine_h];
assert(rete_pin_i + 21 <= millefori_griglia[0] - 1, "i pin dell'ESP rete escono dalla griglia");
assert(rete_j + 10 <= millefori_griglia[1] - 1 && radio_j + 10 < rete_j, "file dei pin fuori dalla griglia o sovrapposte");
assert(radio_pos[1] + esp_radio[1] + 3 < rete_pos[1], "radio ed ESP rete troppo vicine");
led_xy    = [rete_pos[0] + led_da_usb, rete_pos[1] + esp_rete[1] / 2 + led_spost];
// ventola sopra la radio e la zona di riserva (a sinistra), dentro il bordo del coperchio (tolleranza + bordo_s dalle
// pareti); il più indietro possibile ma davanti al tubetto della guida di luce del LED dell'ESP rete (d 7), che le
// stava dentro dopo lo spostamento della millefori (segnalato dall'utente, 2026-12-01)
ventola_c = [ventola[0] / 2 + tolleranza + bordo_s + 0.5,
             min(int_y - ventola[1] / 2 - tolleranza - bordo_s - 0.5, led_xy[1] - 3.5 - 1 - ventola[1] / 2)];
assert(led_xy[0] - 3.5 > ventola_c[0] + ventola[0] / 2 || led_xy[1] - 3.5 > ventola_c[1] + ventola[1] / 2,
       "la guida di luce del LED finisce dentro la ventola");

// interruttore: in mezzo tra la fine dell'UPS e la parete destra
interr_x = (ups_pos[0] + ups[0] + int_x) / 2;
// modulo SD: pettine sulla colonna sd_i (pin j = sd_j..sd_j+5), circuito verso la parete sinistra
sd_pos = [mf_pos[0] + foro(sd_i, 0)[0] + sd_pin_da_bordo - sd_mod[0],
          mf_pos[1] + foro(0, sd_j)[1] + 2.5 * passo - sd_mod[1] / 2, mf_top + sd_pettine];
sd_scheda_z = sd_pos[2] + sd_mod[2] + sd_presa[2] / 2;   // centro della microSD
if (sd) {
  assert(sd_pos[0] - sd_scheda_sporge <= 0.5, "la microSD non arriva alla fessura della parete");
  assert(sd_pos[0] - sd_scheda_sporge > -parete + 0.4, "la microSD esce dalla parete");
  assert(sd_j + 5 <= millefori_griglia[1] - 1, "il pettine del modulo SD esce dalla griglia");
  assert(sd_pos[1] > radio_pos[1] + esp_radio[1] + 5, "il modulo SD è troppo vicino alla radio");
  assert(sd_pos[0] + sd_mod[0] < rete_pos[0] - 3, "il modulo SD tocca l'ESP rete");
}
ant_y = rete_pos[1] + esp_rete[1] / 2;                 // all'altezza dell'antenna dell'ESP rete
assert(ant_z + 13 / 2 <= int_z - bordo_h - tolleranza, "l'antenna esterna tocca il bordo del coperchio");
assert(ant_z - 13 / 2 >= rete_pos[2] + 1.6 + 1, "l'antenna esterna tocca l'antenna dell'ESP rete");
assert(int_x - (ups_pos[0] + ups[0]) >= interr_cornice[0] + 2, "niente spazio per l'interruttore accanto all'UPS");
assert(interr_prof - interr_pannello < mf_pos[1], "l'interruttore tocca la millefori");
linguette_x = [int_x * 0.2, int_x * 0.8];
// asse attorno a cui ruota il coperchio: lo spigolo interno in cima alla parete dietro, dove il bordo del coperchio
// appoggia quando si solleva il davanti (le linguette tengono giù il retro e, oltre ~25°, si sfilano)
perno = [int_y, int_z];
echo(str("Interno: ", int_x, " × ", int_y, " × ", int_z, " mm"));
echo(str("Esterno: ", int_x + 2 * parete, " × ", int_y + 2 * parete, " × ", int_z + fondo + coperchio_s, " mm (senza piedini)"));

// ---------------- Forme di base ----------------
// rettangolo con gli angoli arrotondati, a partire da [0, 0]
module tondo2d(x, y, r) { translate([r, r]) offset(r = r) square([x - 2 * r, y - 2 * r]); }
// blocco con gli spigoli verticali arrotondati e gli spigoli in basso (sb) e in alto (sa) smussati
module blocco(x, y, h, r, sb = 0, sa = 0) {
  hull() {
    if (sb > 0) translate([sb, sb, 0]) linear_extrude(0.01) tondo2d(x - 2 * sb, y - 2 * sb, max(r - sb, 0.5));
    translate([0, 0, sb]) linear_extrude(h - sb - sa) tondo2d(x, y, r);
    if (sa > 0) translate([sa, sa, h - 0.01]) linear_extrude(0.01) tondo2d(x - 2 * sa, y - 2 * sa, max(r - sa, 0.5));
  }
}

// ---------------- Pezzi ----------------
module colonnina(h, foro = 2.5) {
  difference() {
    cylinder(d = 6.5, h = h);
    translate([0, 0, 0.6]) cylinder(d = foro, h = h);   // per una vite autofilettante M3
  }
}


module angolare(lato = 10, s = 2) {
  translate([-s, -s, 0]) cube([lato + s, s, culla_h]);
  translate([-s, -s, 0]) cube([s, lato + s, culla_h]);
}

module scatola() {
  difference() {
    union() {
      // guscio
      difference() {
        translate([-parete, -parete, -fondo]) blocco(int_x + 2 * parete, int_y + 2 * parete, int_z + fondo, spigolo_r, sb = smusso);
        cube([int_x, int_y, int_z + 1]);
      }
      // culla dell'UPS: 4 angolari attorno ai portabatterie (0,5 mm di gioco)
      for (cx = [0, 1], cy = [0, 1])
        translate([ups_base_pos[0] - 0.5 + cx * (ups_base[0] + 1), ups_base_pos[1] - 0.5 + cy * (ups_base[1] + 1), 0])
          mirror([cx, 0, 0]) mirror([0, cy, 0]) angolare();
      // colonnina della vite davanti: a mensola sulla parete, sotto a 45° (si stampa senza supporti, resta sopra l'UPS)
      if (vite_davanti) hull() {
        translate([int_x / 2, vd_y, int_z - vd_h]) cylinder(d = 7, h = vd_h);
        translate([int_x / 2 - 3.5, -0.01, int_z - vd_h]) cube([7, 0.01, vd_h]);
        translate([int_x / 2 - 3.5, -0.01, int_z - vd_h - vd_y - 3.5]) cube([7, 0.01, 0.01]);
      }
      // colonnine della millefori
      for (x = [-1, 1] * millefori_fori[0] / 2 + [1, 1] * millefori[0] / 2,
           y = [-1, 1] * millefori_fori[1] / 2 + [1, 1] * millefori[1] / 2)
        translate([mf_pos[0] + x, mf_pos[1] + y, 0]) colonnina(colonna_mf);
      // piedini
      for (x = [piede_d, int_x - piede_d], y = [piede_d, int_y - piede_d])
        translate([x, y, -fondo - piede_h]) cylinder(d = piede_d, h = piede_h + 0.01);
    }
    if (vite_davanti) translate([int_x / 2, vd_y, int_z - vd_h + 1]) cylinder(d = 2.5, h = vd_h);
    // USB-C dell'UPS, parete sinistra
    translate([-parete * 2, ups_pos[1] + ups[1] / 2 - usb_ups_foro[0] / 2, ups_pcb_z + 1.6 + usb_ups_z - usb_ups_foro[1] / 2])
      cube([parete * 3, usb_ups_foro[0], usb_ups_foro[1]]);
    // interruttore: foro e, dall'interno, parete assottigliata attorno (3 mm per lato per gli scatti)
    translate([interr_x - interr_foro[0] / 2, -parete - 1, interr_z - interr_foro[1] / 2])
      cube([interr_foro[0], parete + 2, interr_foro[1]]);
    translate([interr_x - interr_foro[0] / 2 - 3, -(parete - interr_pannello), interr_z - interr_foro[1] / 2 - 3])
      cube([interr_foro[0] + 6, parete, interr_foro[1] + 6]);
    // finestre per le linguette del coperchio, parete dietro, e spazio per farlo ruotare
    if (linguette) spazzata();
    if (linguette) for (x = linguette_x)
      translate([x - linguetta_largo / 2 - linguetta_gioco, int_y - 1, int_z - linguetta_z - linguetta_s / 2 - linguetta_gioco])
        cube([linguetta_largo + 2 * linguetta_gioco, parete + 2, linguetta_s + 2 * linguetta_gioco]);
    // modulo SD: fessura per la microSD nella parete sinistra e, fuori, un incavo per l'unghia
    if (sd) {
      translate([-parete - 1, sd_pos[1] + sd_mod[1] / 2 - sd_fessura[0] / 2, sd_scheda_z - sd_fessura[1] / 2])
        cube([parete + 2, sd_fessura[0], sd_fessura[1]]);
      translate([-parete - 0.01, sd_pos[1] + sd_mod[1] / 2, sd_scheda_z]) rotate([0, 90, 0])
        hull() for (y = [-6, 6]) translate([0, y, 0]) cylinder(d = 8, h = 1.2);
    }
    // antenna esterna: foro sfondabile nel fianco destro (asse lungo x, pellicola verso fuori)
    if (antenna_esterna) translate([int_x + parete, ant_y, ant_z]) rotate([0, -90, 0]) antenna_foro(parete);
    // feritoie di aspirazione in basso sui due fianchi (tra UPS e millefori e sotto la millefori)
    for (x = [-parete - 1, int_x - 1], i = [0 : floor((stacco + millefori[1] - 10) / 5) - 1])
      let (y = ups_pos[1] + ups[1] + 3 + i * 5)
        if (!(sd && x < 0 && y + 2.4 > sd_pos[1] - 3))   // a sinistra si fermano prima della fessura della SD
          translate([x, y, 2]) cube([parete + 2, 2.4, 12]);
  }
}

module griglia(d) {
  difference() {
    cylinder(d = d, h = coperchio_s * 3, center = true);
    for (r = [8, 16]) difference() {      // anelli
      cylinder(d = 2 * r + 2, h = coperchio_s * 4, center = true);
      cylinder(d = 2 * r - 2, h = coperchio_s * 5, center = true);
    }
    for (a = [0, 60, 120]) rotate([0, 0, a]) cube([d + 2, 2, coperchio_s * 4], center = true);   // raggi
  }
}

module coperchio() {
  difference() {
    union() {
      translate([-parete, -parete, 0]) blocco(int_x + 2 * parete, int_y + 2 * parete, coperchio_s, spigolo_r, sa = smusso);
      if (logo == "rilievo") translate([0, 0, coperchio_s - 0.01]) linear_extrude(logo_prof + 0.01) translate([int_x / 2, logo_y]) logo_enh(logo_largo);
      // bordo che entra nella scatola e la centra
      translate([tolleranza, tolleranza, -bordo_h]) difference() {
        cube([int_x - 2 * tolleranza, int_y - 2 * tolleranza, bordo_h]);
        translate([bordo_s, bordo_s, -1]) cube([int_x - 2 * tolleranza - 2 * bordo_s, int_y - 2 * tolleranza - 2 * bordo_s, bordo_h + 2]);
      }
      // linguette: dal bordo dietro verso l'esterno, fino a 0,6 mm dalla faccia esterna della parete
      if (linguette) for (x = linguette_x)
        translate([x - linguetta_largo / 2, int_y - tolleranza - bordo_s, -linguetta_z - linguetta_s / 2])
          cube([linguetta_largo, tolleranza + bordo_s + parete - 0.6, linguetta_s]);
      // tubetto della guida di luce del LED
      translate([led_xy[0], led_xy[1], -(int_z - alto_schede - 2)]) cylinder(d = 7, h = int_z - alto_schede - 2);
    }
    // apertura della ventola e fori delle viti
    translate([ventola_c[0], ventola_c[1], coperchio_s / 2]) griglia(ventola[0] - 4);
    for (dx = [-1, 1], dy = [-1, 1])
      translate([ventola_c[0] + dx * ventola_fori / 2, ventola_c[1] + dy * ventola_fori / 2, -1])
        cylinder(d = 3.4, h = coperchio_s + 2);
    if (logo == "inciso") translate([0, 0, coperchio_s - logo_prof]) linear_extrude(logo_prof + 1) translate([int_x / 2, logo_y]) logo_enh(logo_largo);
    // vite davanti: foro svasato e intaglio nel bordo attorno alla colonnina
    if (vite_davanti) {
      translate([int_x / 2, vd_y, -1]) cylinder(d = 3.4, h = coperchio_s + 2);
      translate([int_x / 2, vd_y, coperchio_s - 1.2]) cylinder(d1 = 3.4, d2 = 6.6, h = 1.21);
      translate([int_x / 2 - 4.5, -1, -bordo_h - 1]) cube([9, vd_y + 4.5 + 1, bordo_h + 1]);
    }
    // foro della guida di luce (ci va un tondino trasparente da 5 mm o un pezzo stampato in trasparente)
    translate([led_xy[0], led_xy[1], -int_z]) cylinder(d = 5.2, h = int_z + coperchio_s + 1);
  }
}

// ruota attorno alle linguette (coordinate della scatola)
module ruota(a) { translate([0, perno[0], perno[1]]) rotate([-a, 0, 0]) translate([0, -perno[0], -perno[1]]) children(); }
// spazio spazzato dalla parte dietro del coperchio (striscia sopra la parete e linguette) aprendolo fino a 45°:
// si toglie dalla scatola, così il coperchio gira senza urtare la cima della parete
module spazzata() {
  pezzi = [[[-parete - 1, int_y - 3, int_z], [int_x + 2 * parete + 2, parete + 3.5, coperchio_s + 0.3]]];
  for (a = [0 : 3 : 42]) {
    hull() for (b = [a, a + 3]) ruota(b) translate(pezzi[0][0]) cube(pezzi[0][1]);
    for (x = linguette_x) hull() for (b = [a, a + 3]) ruota(b)
      translate([x - linguetta_largo / 2 - 0.3, int_y - tolleranza - bordo_s, int_z - linguetta_z - linguetta_s / 2 - 0.3])
        cube([linguetta_largo + 0.6, tolleranza + bordo_s + parete - 0.6 + 0.3, linguetta_s + 0.6]);
  }
}

// coperchio al suo posto, aperto di "a" gradi attorno alle linguette
module coperchio_montato(a = 0) {
  ruota(a) translate([0, 0, int_z]) coperchio();
}

// ---------------- Componenti (solo per controllare, in trasparenza) ----------------
module componenti() {
  color("black", 0.6) translate(ups_base_pos) cube([ups_base[0], ups_base[1], ups_pcb_z]);
  color("green", 0.6) translate(ups_pos + [0, 0, ups_pcb_z]) cube([ups[0], ups[1], 1.6]);
  color("orange", 0.4) translate(ups_pos + [12, 3, ups_pcb_z + 1.6]) cube([ups[0] - 15, ups[1] - 6, ups[2] - ups_pcb_z - 1.6]);
  color("silver") translate([ups_pos[0], ups_pos[1] + ups[1] / 2 - 4.5, ups_pcb_z + 1.6]) cube([7.5, 9, 3.2]);
  color("green", 0.35) translate(mf_pos) cube(millefori);
  color("teal", 0.6) translate(radio_pos) cube(esp_radio);
  color("teal", 0.6) translate(rete_pos) cube(esp_rete);
  color("darkslategray", 0.6) translate(rete_pos + [esp_rete[0], 3, 0]) cube([rete_antenna, esp_rete[1] - 6, 1.6]);
  color("red", 0.5) translate(hw_pos) cube(hw517);
  color("gray", 0.5) translate([ventola_c[0] - ventola[0] / 2, ventola_c[1] - ventola[1] / 2, int_z - ventola[2]]) cube(ventola);
  color("yellow") translate([led_xy[0], led_xy[1], rete_pos[2] + esp_rete[2]]) sphere(d = 3);
  // modulo SD con la microSD inserita
  if (sd) {
    color("purple", 0.7) translate(sd_pos) cube(sd_mod);
    color("silver") translate(sd_pos + [0, (sd_mod[1] - sd_presa[1]) / 2, sd_mod[2]]) cube(sd_presa);
    color("black") translate([-1, sd_pos[1] + sd_mod[1] / 2 - 5.5, sd_scheda_z - 0.4]) cube([sd_presa[0], 11, 0.8]);
    color("black") translate(sd_pos + [sd_mod[0] - sd_pin_da_bordo - 1.25, (sd_mod[1] - 6 * passo) / 2, -sd_pettine]) cube([2.5, 6 * passo, sd_pettine]);
  }
  // antenna esterna: connettore SMA da pannello con il dado dentro, e l'antenna fuori
  if (antenna_esterna) translate([int_x, ant_y, ant_z]) rotate([0, 90, 0]) {
    color("gold") translate([0, 0, -10]) cylinder(d = 6.3, h = 10 + parete + 7);
    color("gold") translate([0, 0, -3]) cylinder(d = 9.2, h = 3, $fn = 6);
    color("black") translate([0, 0, parete + 7]) cylinder(d = 10, h = 30);
  }
  // interruttore: cornice fuori, corpo dentro
  color("black") translate([interr_x - interr_cornice[0] / 2, -parete - 2, interr_z - interr_cornice[1] / 2]) cube([interr_cornice[0], 2, interr_cornice[1]]);
  color("dimgray", 0.7) translate([interr_x - interr_foro[0] / 2, -parete, interr_z - interr_foro[1] / 2]) cube([interr_foro[0], interr_prof, interr_foro[1]]);
}

// ---------------- Dima della millefori (1:1, vista dal lato dei componenti, il davanti in basso) ----------------
// Coordinate della millefori: (0, 0) = angolo davanti a sinistra. Pallini = fori della griglia; quadrati = pin dei
// pettini da saldare; rettangoli sottili = ingombro delle schede (le antenne escono dalla griglia: niente rame sotto).
module contorno(p, d, s = 0.3) { translate(p) difference() { square(d); translate([s, s]) square(d - [2 * s, 2 * s]); } }
module pin(i, j) { translate(foro(i, j)) difference() { square(1.9, center = true); square(1.2, center = true); } }
module scritta(p, t, h = 2.2) { translate(p) text(t, size = h, font = "Liberation Sans"); }
module dima() {   // centrata: l'esportazione in PDF mette l'origine al centro del foglio A4
  translate([-millefori[0] / 2, -millefori[1] / 2 + 10]) dima_disegno();
}
module dima_disegno() {
  m = [mf_pos[0], mf_pos[1]];
  // scritte sulla millefori: [posizione, testo, altezza]; sotto ognuna i pallini dei fori non si disegnano
  scritte = [
    [foro(2, radio_j + 4.3), "ESP radio (DevKit 30 pin)", 2.2],
    [foro(2, radio_j + 2.3), "<- antenna fuori dalla millefori", 1.6],
    [foro(rete_pin_i + 3, rete_j + 5.6), "ESP rete (YD-ESP32-S3)", 2.2],
    [foro(rete_pin_i + 3, rete_j + 3.6), "USB qui  ·  antenna ->", 1.6],
    [[hw_pos[0] - m[0] + 2, hw_pos[1] - m[1] + hw517[1] / 2 - 1], "HW-517 ventola", 1.8],
    if (sd) [[foro(sd_i, 0)[0] - 1.5, sd_pos[1] - m[1] - 3.4], "<- microSD", 1.8],
  ];
  function largo(t, h) = len(t) * h * 0.62;
  contorno([0, 0], [millefori[0], millefori[1]]);
  difference() {
    for (i = [0 : millefori_griglia[0] - 1], j = [0 : millefori_griglia[1] - 1]) translate(foro(i, j)) circle(d = 0.6, $fn = 8);
    for (t = scritte) translate(t[0] - [1, 1]) square([largo(t[1], t[2]) + 2, t[2] + 2]);
  }
  for (t = scritte) scritta(t[0], t[1], t[2]);
  for (x = [-1, 1], y = [-1, 1])                                   // fori di fissaggio
    translate([millefori[0] / 2 + x * millefori_fori[0] / 2, millefori[1] / 2 + y * millefori_fori[1] / 2])
      difference() { circle(d = 4); circle(d = 3.2); }
  for (i = [0 : 14], j = [radio_j, radio_j + 10]) pin(i, j);                       // radio: 2 × 15
  contorno([radio_pos[0], radio_pos[1]] - m, [esp_radio[0], esp_radio[1]], 0.2);
  for (i = [rete_pin_i : rete_pin_i + 21], j = [rete_j, rete_j + 10]) pin(i, j);   // ESP rete: 2 × 22
  contorno([rete_pos[0], rete_pos[1]] - m, [esp_rete[0], esp_rete[1]], 0.2);
  if (sd) {                                                                         // modulo SD: 1 × 6
    for (j = [sd_j : sd_j + 5]) pin(sd_i, j);
    contorno([sd_pos[0], sd_pos[1]] - m, [sd_mod[0], sd_mod[1]], 0.2);
  }
  contorno([hw_pos[0], hw_pos[1]] - m, [hw517[0], hw517[1]], 0.2);
  // righello per controllare la scala e note sotto la millefori
  translate([0, -6]) { square([50, 0.3]); for (k = [0 : 5]) translate([k * 10, 0]) square([0.3, k % 5 ? 1.5 : 2.5]); }
  scritta([53, -6.2], "50 mm: controlla la scala (stampa al 100 %)", 1.6);
  note = [
    "ESP-NOW Home · millefori della scatola principale · 1:1 dal lato dei componenti · davanti (UPS) in basso",
    "quadrati = pin dei pettini da saldare · cerchi grandi = fori di fissaggio · rettangoli = ingombro delle schede",
    "radio GPIO17 TX -> rete GPIO18 RX · radio GPIO16 RX <- rete GPIO17 TX · GND in comune · 5 V a VIN / 5V",
    "riavvio reciproco, 1 kOhm in serie: radio GPIO33 (D33) -> RST rete · rete GPIO14 -> EN radio",
    "avviso di blackout (facolt.), partitori 100k+100k: 5 V entrata UPS -> GPIO4 rete · B+ celle -> GPIO5 rete",
    "microSD: CS 10 · MOSI 11 · CLK 12 · MISO 13 · 3V3 · GND (ESP rete) · ventola: GPIO21 -> SIG dell'HW-517",
    str("Griglia ", millefori_griglia[0], " × ", millefori_griglia[1], " fori · da controllare: file dei pettini della radio a 25,4 mm, primo pin a ",
        radio_pin1, " mm dall'antenna (stima)"),
  ];
  for (k = [0 : len(note) - 1]) scritta([0, -10.5 - k * 2.6], note[k], 1.6);
}

if (parte == "assemblato") {
  difference() {
    union() {
      color("whitesmoke") scatola();
      if (mostra_coperchio) color("lightblue", 0.4) coperchio_montato(apertura);
    }
    if (sezione) translate([-50, int_y / 2, -50]) cube([500, 500, 500]);
  }
  if (mostra_componenti) componenti();
} else if (parte == "scatola") {
  scatola();
} else if (parte == "coperchio") {
  rotate([180, 0, 0]) coperchio();
} else if (parte == "urto") {
  // controllo: quello che il coperchio, aperto di "apertura" gradi, compenetra nella scatola (vuoto = nessun urto)
  intersection() { scatola(); coperchio_montato(apertura); }
} else if (parte == "dima") {
  dima();
} else if (parte == "stampa") {
  translate([0, 0, fondo + piede_h]) scatola();
  translate([int_x + 2 * parete + 10, int_y, coperchio_s]) rotate([180, 0, 0]) coperchio();
}
