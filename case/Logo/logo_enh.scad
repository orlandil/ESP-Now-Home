// Logo di ESP-NOW Home per i disegni 3D (OpenSCAD). Uso, da un disegno in una sottocartella di case/:
//
//   use <../Logo/logo_enh.scad>
//   logo_enh(60);                              // 2D: simbolo + scritta, largo 60 mm, centrato nell'origine
//   logo_enh_simbolo(20);                      // 2D: solo la casetta, larga 20 mm, centrata
//   linear_extrude(0.6) logo_enh(60);          // in rilievo, alto 0,6 mm
//   difference() { piastra(); translate([x, y, s - 0.6]) linear_extrude(1) logo_enh(60); }   // inciso
//
// Proporzioni: logo completo 676,2 × 128 (larghezza / altezza = 5,28), simbolo 128 × 128.
// Larghezza consigliata: almeno 45 mm con l'ugello da 0,4 (sotto i tratti sottili spariscono); il solo simbolo da 12 mm.
// Serve logo_text.svg accanto a questo file. Per altri programmi CAD: logo_enh_2d.svg / .dxf (stesso disegno).
// Rifatto da logo/logo.svg: se il logo cambia, rigenerare logo_text.svg e controllare le coordinate qui sotto.
//
// Come è costruito: le coordinate sono quelle del file logo/logo.svg (676,2 × 128); logo_enh() e
// logo_enh_simbolo() le scalano alla larghezza chiesta e le centrano. Il simbolo (casa di 5 nodi con il nodo
// centrale) e il WiFi sono fatti con cerchi e "tratti" (involucro di due cerchi); la scritta "ESP-NOW Home"
// viene importata da logo_text.svg. Il logo è 2D: per averlo in 3D si usa linear_extrude().
// Aperto da solo (F5) questo file mostra il logo completo e il simbolo.

$fn = 48;

// logo completo, largo "largo" mm, centrato nell'origine
module logo_enh(largo = 60) {
  k = largo / 676.2;
  scale([k, k]) translate([-338.1, -64]) logo_2d();
}

// solo il simbolo (la casa di nodi), largo "largo" mm, centrato nell'origine
module logo_enh_simbolo(largo = 20) {
  k = largo / 128;
  scale([k, k]) translate([-64, -64]) simbolo_2d();
}

// ---------------- Logo (coordinate di logo/logo.svg: 676,2 × 128, y verso l'alto) ----------------
// OpenSCAD non importa i tratti degli SVG: il simbolo e il WiFi sono ridisegnati qui, la scritta (tracciati pieni)
// arriva da logo_text.svg.
// Tratto da a a b, spesso w, con le estremità tonde
module tratto(a, b, w) { hull() { translate(a) circle(d = w, $fn = 24); translate(b) circle(d = w, $fn = 24); } }
// La casa di nodi: 5 lati della casa (tratti da 7), 5 raggi dal centro (4,5), 5 nodi (r 9), nodo centrale (r 14)
module simbolo_2d() {
  function f(p) = [p[0], 128 - p[1]];   // l'SVG ha y verso il basso: qui si gira
  casa = [[22, 106], [22, 56], [64, 20], [106, 56], [106, 106]];
  for (k = [0 : 4]) tratto(f(casa[k]), f(casa[(k + 1) % 5]), 7);
  for (q = [[64, 20], [22, 56], [106, 56], [22, 106], [106, 106]]) {
    tratto(f([64, 72]), f(q), 4.5);
    translate(f(q)) circle(r = 9, $fn = 36);
  }
  translate(f([64, 72])) circle(r = 14, $fn = 48);
}
// Logo completo: simbolo, scritta (da logo_text.svg) e simbolo WiFi sulla riga
module logo_2d() {
  simbolo_2d();
  import("logo_text.svg");
  // simbolo WiFi: punto e tre archi di ±45° attorno a (12, 20), nel gruppo scalato del logo (y verso il basso)
  translate([621.30, 128 - 37.61]) scale([2.0698, -2.0698]) {
    translate([12, 20]) circle(r = 2.4, $fn = 24);
    for (r = [6, 11, 16]) {
      intersection() {
        translate([12, 20]) difference() { circle(r = r + 1.3, $fn = 64); circle(r = r - 1.3, $fn = 64); }
        polygon([[12, 20], [12 - 30, 20 - 30], [12 + 30, 20 - 30]]);
      }
      for (sx = [-1, 1]) translate([12 + sx * r * sin(45), 20 - r * cos(45)]) circle(d = 2.6, $fn = 16);
    }
  }
}

// anteprima aprendo questo file da solo
logo_enh(80);
translate([0, -25]) logo_enh_simbolo(20);
