// Predisposizione per un'antenna esterna 2,4 GHz (cavetto IPEX → SMA o RP-SMA da pannello, filetto 1/4"-36):
// foro da 6,5 mm, come nel supporto della ESP32-CAM (case/ESP32-Cam tripod, "Telecamera con supporto antenna").
// Uso, da un disegno in una sottocartella di case/:
//
//   use <../Common/antenna_mount.scad>
//   // 1) orecchia esterna (quando dentro la scatola non c'è posto per il connettore e il dado):
//   //    piastra verticale con il foro, l'asse del foro va lungo y; si attacca a un fianco della scatola
//   antenna_orecchia();
//   // 2) foro nella parete: si aggiunge il rinforzo e si toglie il foro (asse lungo z, parete da z = 0 a z = s)
//   difference() { union() { parete(); antenna_rinforzo(s); } antenna_foro(s); }
//
// Il connettore da pannello ha un dado da 8 mm (chiave) e una rondella: attorno al foro serve una zona piana di
// almeno 12 mm. Spessore utile per il filetto: fino a ~4 mm (con un dado dentro e uno fuori).
//
// COSA SI PUÒ CAMBIARE
//   Le misure qui sotto valgono per TUTTI i disegni che usano questo file (scatola principale, telecamera...):
//   se il connettore non entra, allarga ant_foro qui e riesporta i pezzi che lo usano.
//   Aperto da solo (F5) questo file mostra un'orecchia e un pezzo di parete con il foro, per provarli.
// Tutte le misure sono in mm.

ant_foro   = 6.5;   // diametro del foro: filetto 6,35 + gioco per la stampa
ant_piano  = 13;    // zona piana attorno al foro (dado + rondella)
ant_s      = 2;     // spessore della piastra o della parete nel punto del foro
ant_pelle  = 0.4;   // "sfondabile": pellicola che chiude il foro finché non serve (2 strati da 0,2); 0 = foro aperto

$fn = 48;   // numero di lati dei cerchi

// Orecchia: piastra ant_s × (largo × alto) con il foro, più un braccio che la unisce al fianco.
// Origine: centro del foro; la piastra va da y = 0 a y = ant_s; il fianco della scatola è a x = -distanza.
// Parametri: distanza = dal centro del foro al fianco della scatola; alto = altezza della piastra; pelle = come
// ant_pelle (0 = foro aperto).
module antenna_orecchia(distanza = 5, alto = 12, pelle = 0) {
  difference() {
    union() {
      // piastra con l'estremità arrotondata
      rotate([-90, 0, 0]) hull() {
        cylinder(d = alto, h = ant_s);
        translate([-distanza - 0.5, -alto / 2, 0]) cube([0.01, alto, ant_s]);
      }
      // nervatura che la irrigidisce contro il fianco
      translate([-distanza - 0.5, ant_s, -alto / 2]) cube([distanza - ant_foro / 2 - 0.5, 6, 2]);
    }
    rotate([-90, 0, 0]) translate([0, 0, pelle]) cylinder(d = ant_foro, h = ant_s + 2);
    if (pelle == 0) rotate([-90, 0, 0]) translate([0, 0, -1]) cylinder(d = ant_foro, h = ant_s + 2);
  }
}

// Foro nella parete (da togliere): asse lungo z, parete da z = 0 (fuori) a z = s (dentro).
// Con ant_pelle > 0 resta una pellicola sul lato esterno: si sfonda con un cacciavite o una punta da 6,5.
module antenna_foro(s = ant_s, pelle = ant_pelle) {
  translate([0, 0, pelle]) cylinder(d = ant_foro, h = s + 10);
}

// Rinforzo (da aggiungere) dal lato interno: porta la parete a "s" attorno al foro e fa da appoggio piano al dado.
module antenna_rinforzo(s = ant_s) {
  cylinder(d = ant_piano, h = s);
}

// anteprima aprendo questo file da solo
antenna_orecchia();
translate([25, 0, 0]) difference() { union() { translate([-10, -10, 0]) cube([20, 20, 1.2]); antenna_rinforzo(); } antenna_foro(); }
