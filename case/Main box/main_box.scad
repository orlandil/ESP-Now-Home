// =====================================================================================================================
// ESP-NOW Home — SCATOLA PRINCIPALE
// ESP rete + ESP radio + modulo microSD + modulo ventola HW-517 su una millefori, UPS a 2 celle 18650, ventola da 50 mm
// nel coperchio. Si appoggia su un ripiano. Tutte le misure sono in mm.
// =====================================================================================================================
//
// COME SI USA
//   1. Apri questo file con OpenSCAD (openscad.org). F5 = anteprima veloce, F6 = calcolo completo (serve per esportare).
//   2. Finestra → Customizer: a destra compaiono i parametri raggruppati (Cosa disegnare, Misure, Linguette...).
//      ATTENZIONE: i valori cambiati nel Customizer NON vengono scritti in questo file. Restano solo nella sessione
//      di OpenSCAD (o in un "preset", salvato in main_box.json accanto al file). Quando un valore è giusto, scrivilo
//      qui sotto nel file, altrimenti la volta dopo (o chi rigenera i pezzi) riparte dal valore vecchio.
//   3. Scegli "parte" e premi F6, poi File → Export:
//        "scatola"    → esporta in 3MF o STL (si stampa così com'è, fondo sul piatto)
//        "coperchio"  → esporta in 3MF o STL (è già girato a faccia in giù, come va stampato)
//        "stampa"     → scatola e coperchio affiancati in un solo file
//        "dima"       → disegno 2D: esporta in SVG o PDF e stampalo al 100 % (main_box_template.pdf/svg): è la
//                       millefori 1:1 con i fori dove saldare i pettini
//        "assemblato" → tutto montato con le schede colorate in trasparenza: serve solo per controllare
//        "urto"       → controllo del coperchio che si apre (vedi "apertura"): se non disegna niente, non urta
//      Le schede si vedono in tutte le viste tranne "stampa", "dima" e "urto": per esportare solo "scatola" o solo
//      "coperchio" togli prima la spunta a mostra_componenti, se no finiscono nel file.
//   4. Guarda la console (in basso): stampa le misure esterne della scatola e, se qualcosa non sta, un errore rosso
//      "Assertion ... failed" con una frase che dice cosa tocca cosa (vedi "CONTROLLI AUTOMATICI" più sotto).
//
// SISTEMA DI RIFERIMENTO (importante per capire tutte le posizioni)
//   L'origine [0, 0, 0] è l'angolo INTERNO della scatola davanti a sinistra, all'altezza del fondo interno.
//     x = verso destra (verso l'antenna dell'ESP rete)   0 … int_x
//     y = verso il retro (verso la ventola)               0 … int_y
//     z = verso l'alto                                   0 … int_z (bordo superiore delle pareti)
//   Le pareti stanno FUORI da questo spazio: da -parete a 0 e da int_x a int_x + parete (idem in y).
//   Quindi una misura presa con il calibro dalla faccia ESTERNA di una parete = valore del modello + parete (2,4).
//   Il coperchio è disegnato con la sua piastra da z = 0 a z = coperchio_s e il bordo che scende sotto lo zero;
//   montato sta a z = int_z.
//
// DISPOSIZIONE (vista dall'alto, il davanti è in basso)
//
//   ┌──────────────────────────────────┐   dietro (y = int_y)
// ◘SD[modulo SD]      [ ESP rete   ]◀─┼── antenna dell'ESP rete verso destra
//  ◀antenna[ ESP radio ] [HW-517]      │   (le due schede su pettini femmina sulla millefori 90 × 70)
//   │                                  │   ← 15 mm liberi: la cella resta lontana dalle antenne
//   ◘ USB-C [ UPS 18650 ▭▭▭▭▭▭▭▭▭▭ ]  ▯ │   davanti (y = 0); ▯ = interruttore nella parete davanti
//   └──────────────────────────────────┘
//   x = 0 a sinistra                    x = int_x a destra
//   Ventola da 50 mm nel coperchio, dietro a sinistra, che soffia fuori (in alto): l'aria entra dalle feritoie
//   in basso sui fianchi, passa sull'UPS e sulle schede ed esce dal coperchio.
//   Il coperchio ha 2 linguette sul retro (fanno da cerniera) e una vite M3 davanti.
//
// LA MILLEFORI E LA SUA GRIGLIA
//   Le schede sono innestate su pettini saldati nei fori della millefori, quindi la loro posizione si sceglie in
//   "fori" e non in millimetri: foro(i, j) dà il centro del foro, con
//     i = colonna lungo il lato lungo (90 mm), da 0 (lato SD, a sinistra) a millefori_griglia[0] - 1 (= 30)
//     j = fila lungo il lato corto (70 mm), da 0 (davanti, verso l'UPS) a millefori_griglia[1] - 1 (= 25)
//   Si contano solo i fori forati: le piazzole ovali senza foro sui bordi corti NON contano.
//   La griglia è centrata sulla millefori (stesso margine a destra e a sinistra, davanti e dietro).
//   La millefori sta su 4 colonnine stampate nel fondo, sotto i suoi 4 fori di fissaggio (millefori_fori).
//
// MODIFICHE TIPICHE (cosa toccare)
//   - Spostare una scheda sulla millefori:  ESP rete → rete_pin_i, rete_j · radio → radio_j · SD → sd_i, sd_j.
//     Dopo aver spostato una scheda va rigenerata anche la dima.
//   - Il foro del LED nel coperchio non è sul LED:  led_da_usb (lungo la scheda), led_spost (di traverso).
//     Se si sposta l'ESP rete, il foro la segue da solo.
//   - Un foro nella parete non è allineato:  USB-C dell'UPS → usb_ups_z, usb_ups_foro · microSD → sd_* ·
//     interruttore → interr_* · antenna esterna → ant_z.
//   - Il coperchio entra troppo stretto o troppo largo:  tolleranza (gioco tra bordo del coperchio e pareti).
//   - Pareti più spesse o più sottili:  parete, fondo, coperchio_s (la scatola cresce verso l'esterno).
//   - Scatola più grande:  gioco (spazio attorno ai componenti), stacco (tra UPS e millefori), spazio_sopra.
//   - Stampa di prova di un solo particolare: nello slicer stampa solo i primi millimetri (es. il piano del
//     coperchio con il foro del LED) invece di rifare tutto il pezzo.
//
// DOVE SONO LE COSE IN QUESTO FILE
//   1. Parametri (Customizer)          5. Pezzi stampati: scatola(), coperchio(), griglia della ventola
//   2. Misure calcolate e posizioni    6. Rotazione del coperchio: ruota(), spazzata(), coperchio_montato()
//   3. Controlli automatici (assert)   7. Componenti in trasparenza (solo per controllare)
//   4. Forme di base                   8. Dima della millefori · 9. Scelta di cosa disegnare ("parte")
// =====================================================================================================================


// =====================================================================================================================
// 1. PARAMETRI — compaiono nel Customizer (il commento sopra ogni parametro è la sua descrizione)
// =====================================================================================================================

/* [Cosa disegnare] */
// Cosa disegnare: assemblato = tutto montato per controllare; scatola / coperchio = un pezzo da esportare;
// stampa = scatola e coperchio affiancati; dima = millefori 1:1 da stampare su carta; urto = controllo del coperchio
// che si apre di "apertura" gradi (vuoto = non urta)
parte = "assemblato"; // [assemblato, scatola, coperchio, stampa, dima, urto]
// Solo in "assemblato": mostra il coperchio (trasparente)
mostra_coperchio = true;
// Mostra schede, UPS, ventola... (colorati e trasparenti) in tutte le viste tranne "stampa", "dima" e "urto" (per esportare un pezzo da solo: togli la spunta)
mostra_componenti = true;
// Solo in "assemblato": taglia via la metà dietro per vedere dentro
sezione = false;

use <../Logo/logo_enh.scad>   // logo del progetto (logo_enh, logo_enh_simbolo)
use <../Common/antenna_mount.scad>   // foro per l'antenna esterna (antenna_foro)

/* [Misure] */

// ---------------- Misure dei componenti (case/measurements.xlsx e modelli 3D in case/models) ----------------
// Millefori: lungo (x), largo (y), spessore
millefori   = [90, 70, 1.5];
// UPS LX-2BUPS: circuito sopra 2 portabatterie 18650 in parallelo: lungo, largo, altezza totale dal fondo
ups         = [90, 42.5, 30];
// Altezza della faccia sotto del circuito dell'UPS dal fondo interno (modello 3D LX-2BUPS.3mf)
ups_pcb_z   = 21.4;
// Ingombro dei 2 portabatterie sotto il circuito, tenuti fermi dai 4 angolari della "culla" (modello 3D: 2 × 77 × 20,5;
// lunghezza +1,7 mm dopo la prima stampa di prova del 2026-11-29, altro +1 il 2026-12-01)
ups_base    = [79.7, 41];
// Dove cominciano i portabatterie, misurato dalla punta della USB-C dell'UPS (modello 3D: il circuito sporge
// 6,7 mm dal lato USB-C e 4,8 mm dal lato UPS±; la USB-C sporge 1,1 mm dal circuito)
ups_base_da_usb = 7.8;
// ESP rete = YD-ESP32-S3 (VCC-GND): circuito lungo, largo, alto con i componenti; le 2 USB-C su un lato corto
esp_rete    = [56, 28.05, 11];
// Quanto l'antenna stampata del modulo dell'ESP rete sporge oltre il circuito, dal lato opposto alle USB
rete_antenna = 7;
// ESP radio = ESP32 DevKit 30 pin USB-C: lungo, largo, alto; antenna al capo opposto alla USB
esp_radio   = [53.3, 28.5, 5];
// Spazio a sinistra della millefori riservato all'antenna della radio (entra nella larghezza della scatola)
radio_sporge = 8;
// Modulo MOSFET HW-517 che accende la ventola: lungo, largo, alto
hw517       = [34, 18, 11];
// Ventola: lato, lato, spessore
ventola     = [50, 50, 11];
// Interasse dei fori delle viti della ventola
ventola_fori = 40;
// Diametro dei fori della ventola (non usato per i fori nel coperchio, che sono da 3,4 per le viti M3)
ventola_foro_d = 4.3;
// Interruttore di accensione a bilanciere (l'UPS non ha un suo interruttore): va sul + dei 5 V tra l'UPS e la
// millefori, così le celle continuano a caricarsi anche a sistema spento. Sulla parete davanti, a destra dell'UPS.
// Foro nel pannello: largo, alto (montato in verticale; +0,5 dopo la stampa di prova)
interr_foro    = [7.1, 19.5];
// Cornice dell'interruttore che resta fuori dalla parete: larga, alta
interr_cornice = [10, 21];
// Quanto è profondo l'interruttore dietro al pannello (serve a controllare che non tocchi la millefori)
interr_prof    = 20;
// Spessore della parete attorno al foro dell'interruttore (gli scatti a molla tengono solo pannelli sottili)
interr_pannello = 1.6;
// Altezza del centro del foro dell'interruttore dal fondo interno
interr_z       = 18;

// ---------------- Misure da verificare sul pezzo vero ----------------
// Altezza dei pettini femmina su cui si innestano le schede
pettine_h   = 8.5;
// Altezza del centro della USB-C dell'UPS sopra il suo circuito (modello 3D: 24,2 mm dal fondo)
usb_ups_z   = 1.2;
// Apertura nella parete sinistra per la spina USB-C dell'UPS: larga, alta
usb_ups_foro = [13, 8];
// FORO DEL LED NEL COPERCHIO. Posizione del LED RGB dell'ESP rete rispetto al circuito dell'ESP rete come lo vede il
// modello: led_da_usb = dal bordo del circuito lato USB verso l'antenna; led_spost = dalla linea di mezzo della
// scheda verso il retro della scatola (negativo = verso il davanti).
// Se il foro stampato non è sul LED: guarda dentro il foro, misura di quanto è spostato e somma lo spostamento
// qui (verso l'antenna = led_da_usb più grande, verso il retro = led_spost più grande).
// Valori ricavati il 2026-12-12 guardando dal foro del coperchio stampato con 10 / 4: il LED stava 3,5 mm più verso
// l'antenna e 4,3 più verso il retro. (Misurati sulla scheda sono 19 e 5: la differenza viene da come la scheda è
// sistemata nella scatola, quindi qui valgono quelli trovati dal foro.)
led_da_usb  = 13.5;
led_spost   = 8.3;
// Interasse dei 4 fori di fissaggio della millefori (misurato il 2026-11-29), centrati sulla millefori: sotto ognuno
// c'è una colonnina stampata nel fondo
millefori_fori = [85.5, 65.5];
// Griglia della millefori e pettini (2026-11-30): le schede stanno sui fori veri, così scatola e dima coincidono.
// Numero di fori forati (lungo × largo) a passo 2,54, centrati; contati dall'utente il 2026-11-30, piazzole escluse
millefori_griglia = [31, 26];
// Passo dei fori della millefori (0,1 pollici)
passo       = 2.54;
// Distanza tra le due file di pin di una scheda: ESP rete (modello 3D, 2 × 22) e radio (DevKit 2 × 15)
file_pettini = 25.4;
// ESP rete: colonna (i) del primo pin dal lato delle USB (contando da 0); i 22 pin arrivano fino a rete_pin_i + 21.
// Verificato il 2026-12-12: il GND vicino al 5V-in è nel 10° foro forato = colonna 9
rete_pin_i  = 9;
// ESP rete: fila (j) dei pin davanti; l'altra fila è 10 fori più indietro (rete_j + 10)
rete_j      = 14;
// Radio: fila (j) dei pin davanti; l'altra è radio_j + 10. Il primo pin dal lato antenna è sempre sulla colonna 0
radio_j     = 0;
// Radio: distanza dal capo dell'antenna al centro del primo pin (STIMA: da misurare). Decide quanto la millefori sta
// lontana dalla parete sinistra (l'antenna della radio sporge oltre la millefori)
radio_pin1  = 12.5;
// Modulo SD: colonna (i) del pettine da 6 pin (0 = la più vicina alla parete sinistra). Dal 2026-12-12 sulla
// seconda colonna (1): sulla prima la microSD usciva troppo dalla parete
sd_i        = 1;
// Modulo SD: fila (j) del primo dei 6 pin (vanno da sd_j a sd_j + 5)
sd_j        = 18;
// Modulo SD: distanza dal bordo interno del suo circuito alla fila del pettine (STIMA). Insieme a sd_i decide quanto
// la microSD esce dalla parete: se in realtà esce troppo o troppo poco, è questa la misura da correggere
sd_pin_da_bordo = 2.75;

// ---------------- Scatola ----------------
// Spessore delle pareti
parete   = 2.4;
// Spessore del fondo
fondo    = 2.4;
// Spazio tra i componenti e le pareti
gioco    = 3;
// Spazio tra l'UPS e la millefori (tiene la cella lontana dalle antenne)
stacco   = 15;
// Altezza degli angolari (la "culla") che tengono fermi i portabatterie dell'UPS
culla_h  = 8;
// Altezza delle colonnine sotto la millefori
colonna_mf  = 6;
// Spazio libero tra il componente più alto e la ventola
spazio_sopra = 3;
// Altezza del bordo del coperchio che entra nella scatola e la centra
bordo_h  = 6;
// Spessore di quel bordo
bordo_s  = 1.6;
// Gioco tra il bordo del coperchio e le pareti (più grande = coperchio più lasco)
tolleranza = 0.4;
// Spessore della piastra del coperchio
coperchio_s = 2.4;
// Raggio degli spigoli verticali, scatola e coperchio
spigolo_r = 3.5;
// Smusso dello spigolo in basso della scatola e di quello in alto del coperchio
smusso   = 1.2;
// Piedini sotto la scatola: diametro e altezza
piede_d  = 10;
piede_h  = 2;
// Numero di lati dei cerchi (più alto = più tondo, più lento da calcolare)
$fn = 48;

/* [Linguette del coperchio] */
// Due linguette sul lato dietro (quello della ventola) entrano in due finestre della parete: il coperchio si infila
// inclinato, si abbassa davanti e da lì ruota come su una cerniera. Niente perni: giochi larghi per una stampante comune.
// Linguette sì / no
linguette = true;
// Larghezza di ogni linguetta
linguetta_largo = 12;
// Spessore della linguetta (in verticale)
linguetta_s     = 2;
// Gioco per lato tra la linguetta e la sua finestra nella parete
linguetta_gioco = 0.6;
// Distanza del centro della linguetta sotto il bordo superiore della scatola
linguetta_z     = 4;
// Solo per "assemblato" e "urto": coperchio aperto di questi gradi, per controllare il movimento
apertura = 0;
// Vite sul lato opposto alle linguette (davanti, al centro): colonnina a mensola nella parete, M3 × 10 autofilettante
vite_davanti = true;

/* [Modulo microSD] */
// Modulo microSD SPI a 3,3 V (storico) con il suo pettine maschio da 6 saldato nell'angolo dietro a sinistra della millefori,
// con la scheda verso la parete sinistra: sporge oltre la millefori (come la radio) e dalla fessura nella parete
// si spinge/tira la scheda senza aprire la scatola. Misurati dall'utente (2026-11-30): circuito 17 × 18, presa sul
// lato da 17, alta 2 e larga 14 sopra il circuito, circuito spesso 1. Stimati: lunghezza della presa, sporgenza
// della microSD.
// Modulo SD sì / no (toglie anche la fessura nella parete)
sd = true;
// Circuito del modulo: lungo (verso l'interno della scatola), largo (lato con la presa), spessore
sd_mod   = [18, 17, 1];
// Presa della scheda (sopra il circuito, sul lato verso la parete): lunga, larga, alta
sd_presa = [15, 14, 2];
// Quanto la microSD inserita esce dalla presa (STIMA). Era 2; portata a 2,5 il 2026-12-12 perché con il modulo sulla
// prima colonna la scheda usciva dalla parete molto più di quanto calcolato: il valore vero è da misurare
sd_scheda_sporge = 2.5;
// Altezza della plastica del pettine maschio tra millefori e modulo
sd_pettine = 2.5;
// Fessura nella parete per la microSD: larga, alta (la microSD è 11 × 0,8)
sd_fessura = [14, 4.5];

/* [Antenna esterna] */
// Predisposizione per un'antenna esterna dell'ESP rete (connettore IPEX sulla scheda → cavetto → SMA o RP-SMA da
// pannello): foro da 6,5 mm sul fianco destro, accanto all'antenna della scheda, chiuso da una pellicola da 0,4 mm
// che si sfonda solo se serve. Il dado (8 mm) sta dentro, sopra l'antenna stampata e sotto il bordo del coperchio.
// Foro per l'antenna esterna sì / no
antenna_esterna = true;
// Altezza del centro del foro dell'antenna dal fondo interno
ant_z = 27;

// Vite davanti: centro della vite dalla faccia interna della parete davanti
vd_y   = 4;
// Vite davanti: altezza della colonnina sotto il bordo della scatola
vd_h   = 9;

/* [Logo sul coperchio] */
// "inciso": logo scavato nel coperchio (si stampa bene a faccia in giù, come il coperchio è pensato).
// "rilievo": logo in rilievo; a faccia in giù il coperchio poggerebbe solo sul logo: servono i supporti.
logo = "inciso"; // [inciso, rilievo, nessuno]
// Larghezza di simbolo + scritta
logo_largo = 95;
// Profondità (o altezza) del logo: 3 strati da 0,2
logo_prof  = 0.8;
// Centro del logo dal bordo davanti (parte libera: la ventola e il LED sono dietro)
logo_y     = 38;


/* [Hidden] */
// =====================================================================================================================
// 2. MISURE CALCOLATE E POSIZIONI — non si toccano: derivano dai parametri qui sopra
// =====================================================================================================================

// Dimensioni interne della scatola (lo spazio tra le pareti)
//   larghezza = spazio per l'antenna della radio + millefori + antenna dell'ESP rete + gioco ai due lati
int_x = radio_sporge + millefori[0] + rete_antenna + 2 * gioco;
//   profondità = gioco + UPS + stacco + millefori + gioco (dal davanti al retro)
int_y = gioco + ups[1] + stacco + millefori[1] + gioco;
//   altezza del punto più alto delle schede: colonnine + millefori + pettini + la scheda più alta
alto_schede = colonna_mf + millefori[2] + pettine_h + max(esp_rete[2], esp_radio[2], hw517[2]);
//   altezza interna: deve starci l'UPS, oppure le schede con sopra la ventola (si prende la più alta delle due)
int_z = max(ups[2] + spazio_sopra, alto_schede + spazio_sopra + ventola[2]);

// Posizioni: ogni "_pos" è l'angolo davanti-sinistra-in basso del componente, in coordinate interne
// UPS: contro la parete sinistra (a 0,5 mm), perché la spina deve arrivare alla sua USB-C
ups_pos = [0.5, gioco, 0];
// Portabatterie sotto l'UPS: centrati in y sul circuito, spostati in x di ups_base_da_usb
ups_base_pos = [ups_pos[0] + ups_base_da_usb, ups_pos[1] + (ups[1] - ups_base[1]) / 2, 0];
// Griglia dei fori: g0 = centro del primo foro (0, 0) misurato dall'angolo della millefori. È il margine che avanza
// centrando la griglia: (lunghezza della millefori - (n. fori - 1) × passo) / 2
g0 = [(millefori[0] - (millefori_griglia[0] - 1) * passo) / 2, (millefori[1] - (millefori_griglia[1] - 1) * passo) / 2];
// foro(i, j) = centro del foro i, j in coordinate della MILLEFORI (non della scatola: per la scatola si somma mf_pos)
function foro(i, j) = g0 + [i, j] * passo;
// Angolo davanti-sinistra-sotto della millefori nella scatola. In x: la millefori sta in modo che l'antenna della
// radio (primo pin sulla colonna 0) arrivi a "gioco" dalla parete; in y: dopo UPS e stacco; in z: sulle colonnine
mf_pos  = [gioco + max(0, radio_pin1 - g0[0]), gioco + ups[1] + stacco, colonna_mf];
// Faccia sopra della millefori
mf_top  = colonna_mf + millefori[2];
// Radio: 2 × 15 pin dalla colonna 0, antenna a sinistra fuori dalla griglia (niente rame sotto l'antenna).
// I pin sono centrati sulla larghezza della scheda; la scheda sta sopra i pettini (millefori + pettine_h)
radio_pos = mf_pos + [g0[0] - radio_pin1, foro(0, radio_j)[1] - (esp_radio[1] - file_pettini) / 2, millefori[2] + pettine_h];
// HW-517: saldato direttamente sulla millefori, all'estremo destro, alla stessa altezza (in y) della radio
hw_pos    = mf_pos + [millefori[0] - hw517[0] - 1, radio_pos[1] - mf_pos[1] + (esp_radio[1] - hw517[1]) / 2, millefori[2]];
// ESP rete: 2 × 22 pin centrati sul circuito, dalla colonna rete_pin_i; antenna a destra oltre l'ultima colonna.
// In x il circuito comincia (esp_rete[0] - 21 passi) / 2 prima del primo pin (pin centrati sulla lunghezza)
rete_pos  = mf_pos + [foro(rete_pin_i, 0)[0] - (esp_rete[0] - 21 * passo) / 2,
                      foro(0, rete_j)[1] - (esp_rete[1] - file_pettini) / 2, millefori[2] + pettine_h];

// =====================================================================================================================
// 3. CONTROLLI AUTOMATICI — se uno non è rispettato, OpenSCAD si ferma con "Assertion ... failed" e la frase tra
//    virgolette dice cosa non va. Di solito vuol dire che un parametro spinge un pezzo contro un altro.
// =====================================================================================================================
assert(rete_pin_i + 21 <= millefori_griglia[0] - 1, "i pin dell'ESP rete escono dalla griglia");
assert(rete_j + 10 <= millefori_griglia[1] - 1 && radio_j + 10 < rete_j, "file dei pin fuori dalla griglia o sovrapposte");
assert(radio_pos[1] + esp_radio[1] + 3 < rete_pos[1], "radio ed ESP rete troppo vicine");
// Centro del LED dell'ESP rete in pianta (x, y): bordo USB + led_da_usb, mezzo della scheda + led_spost.
// Da qui vengono il foro e il tubetto della guida di luce nel coperchio
led_xy    = [rete_pos[0] + led_da_usb, rete_pos[1] + esp_rete[1] / 2 + led_spost];
// Centro della ventola in pianta: sopra la radio e la zona di riserva (a sinistra), dentro il bordo del coperchio
// (tolleranza + bordo_s dalle pareti); il più indietro possibile ma davanti al tubetto della guida di luce del LED
// dell'ESP rete (d 7), che le stava dentro dopo lo spostamento della millefori (segnalato dall'utente, 2026-12-01)
ventola_c = [ventola[0] / 2 + tolleranza + bordo_s + 0.5,
             min(int_y - ventola[1] / 2 - tolleranza - bordo_s - 0.5, led_xy[1] - 3.5 - 1 - ventola[1] / 2)];
assert(led_xy[0] - 3.5 > ventola_c[0] + ventola[0] / 2 || led_xy[1] - 3.5 > ventola_c[1] + ventola[1] / 2,
       "la guida di luce del LED finisce dentro la ventola");

// Interruttore: in mezzo tra la fine dell'UPS e la parete destra (x del centro)
interr_x = (ups_pos[0] + ups[0] + int_x) / 2;
// Modulo SD: pettine sulla colonna sd_i (pin j = sd_j..sd_j+5), circuito verso la parete sinistra.
// In x: il circuito finisce sd_pin_da_bordo dopo la fila del pettine e si allunga verso la parete (verso x = 0);
// in y: centrato sui 6 pin; in z: sopra la millefori e la plastica del pettine
sd_pos = [mf_pos[0] + foro(sd_i, 0)[0] + sd_pin_da_bordo - sd_mod[0],
          mf_pos[1] + foro(0, sd_j)[1] + 2.5 * passo - sd_mod[1] / 2, mf_top + sd_pettine];
// Altezza del centro della microSD (= centro della fessura nella parete)
sd_scheda_z = sd_pos[2] + sd_mod[2] + sd_presa[2] / 2;
if (sd) {
  // la microSD inserita (sd_pos[0] - sd_scheda_sporge = punta della scheda) deve entrare almeno nella parete...
  assert(sd_pos[0] - sd_scheda_sporge <= 0.5, "la microSD non arriva alla fessura della parete");
  // ...ma non uscire di là
  assert(sd_pos[0] - sd_scheda_sporge > -parete + 0.4, "la microSD esce dalla parete");
  assert(sd_j + 5 <= millefori_griglia[1] - 1, "il pettine del modulo SD esce dalla griglia");
  assert(sd_pos[1] > radio_pos[1] + esp_radio[1] + 5, "il modulo SD è troppo vicino alla radio");
  assert(sd_pos[0] + sd_mod[0] < rete_pos[0] - 3, "il modulo SD tocca l'ESP rete");
}
// Antenna esterna: il foro sta all'altezza (y) del centro dell'ESP rete, cioè accanto alla sua antenna stampata
ant_y = rete_pos[1] + esp_rete[1] / 2;
// il dado (13 mm con la rondella) deve stare tra l'antenna della scheda e il bordo del coperchio
assert(ant_z + 13 / 2 <= int_z - bordo_h - tolleranza, "l'antenna esterna tocca il bordo del coperchio");
assert(ant_z - 13 / 2 >= rete_pos[2] + 1.6 + 1, "l'antenna esterna tocca l'antenna dell'ESP rete");
assert(int_x - (ups_pos[0] + ups[0]) >= interr_cornice[0] + 2, "niente spazio per l'interruttore accanto all'UPS");
assert(interr_prof - interr_pannello < mf_pos[1], "l'interruttore tocca la millefori");
// Posizione (x del centro) delle due linguette del coperchio: al 20 % e all'80 % della larghezza
linguette_x = [int_x * 0.2, int_x * 0.8];
// Asse attorno a cui ruota il coperchio (y, z): lo spigolo interno in cima alla parete dietro, dove il bordo del
// coperchio appoggia quando si solleva il davanti (le linguette tengono giù il retro e, oltre ~25°, si sfilano)
perno = [int_y, int_z];
// Messaggi nella console: misure interne ed esterne
echo(str("Interno: ", int_x, " × ", int_y, " × ", int_z, " mm"));
echo(str("Esterno: ", int_x + 2 * parete, " × ", int_y + 2 * parete, " × ", int_z + fondo + coperchio_s, " mm (senza piedini)"));


// =====================================================================================================================
// 4. FORME DI BASE
// =====================================================================================================================
// Rettangolo 2D x × y con gli angoli arrotondati di raggio r, con l'angolo in basso a sinistra in [0, 0]
module tondo2d(x, y, r) { translate([r, r]) offset(r = r) square([x - 2 * r, y - 2 * r]); }
// Blocco x × y × h con gli spigoli verticali arrotondati (r) e gli spigoli in basso (sb) e in alto (sa) smussati:
// è l'involucro (hull) di tre "fette": quella in basso più piccola di sb, il corpo, quella in alto più piccola di sa
module blocco(x, y, h, r, sb = 0, sa = 0) {
  hull() {
    if (sb > 0) translate([sb, sb, 0]) linear_extrude(0.01) tondo2d(x - 2 * sb, y - 2 * sb, max(r - sb, 0.5));
    translate([0, 0, sb]) linear_extrude(h - sb - sa) tondo2d(x, y, r);
    if (sa > 0) translate([sa, sa, h - 0.01]) linear_extrude(0.01) tondo2d(x - 2 * sa, y - 2 * sa, max(r - sa, 0.5));
  }
}


// =====================================================================================================================
// 5. PEZZI STAMPATI
// =====================================================================================================================
// Colonnina Ø 6,5 alta h con il foro per una vite autofilettante M3 (foro da 2,5, chiuso sul fondo per 0,6 mm)
module colonnina(h, foro = 2.5) {
  difference() {
    cylinder(d = 6.5, h = h);
    translate([0, 0, 0.6]) cylinder(d = foro, h = h);   // per una vite autofilettante M3
  }
}


// Angolare a "L" (lati lunghi "lato", spessore s, alto culla_h) che blocca un angolo dei portabatterie dell'UPS.
// L'angolo interno della L sta nell'origine; mirror() lo gira per gli altri 3 angoli
module angolare(lato = 10, s = 2) {
  translate([-s, -s, 0]) cube([lato + s, s, culla_h]);
  translate([-s, -s, 0]) cube([s, lato + s, culla_h]);
}

// ---------------- SCATOLA (il fondo con le pareti) ----------------
// Si costruisce così: guscio pieno meno l'interno, più gli elementi interni (culla, colonnine, piedini),
// meno tutti i fori (USB-C, interruttore, linguette, SD, antenna, feritoie).
module scatola() {
  difference() {
    union() {
      // guscio: blocco esterno con lo smusso in basso, meno il volume interno (aperto sopra)
      difference() {
        translate([-parete, -parete, -fondo]) blocco(int_x + 2 * parete, int_y + 2 * parete, int_z + fondo, spigolo_r, sb = smusso);
        cube([int_x, int_y, int_z + 1]);
      }
      // culla dell'UPS: 4 angolari attorno ai portabatterie (0,5 mm di gioco per lato)
      for (cx = [0, 1], cy = [0, 1])
        translate([ups_base_pos[0] - 0.5 + cx * (ups_base[0] + 1), ups_base_pos[1] - 0.5 + cy * (ups_base[1] + 1), 0])
          mirror([cx, 0, 0]) mirror([0, cy, 0]) angolare();
      // colonnina della vite davanti: a mensola sulla parete, sotto a 45° (si stampa senza supporti, resta sopra l'UPS).
      // È l'involucro di: cilindro della vite, striscia attaccata alla parete, punto più in basso sulla parete (45°)
      if (vite_davanti) hull() {
        translate([int_x / 2, vd_y, int_z - vd_h]) cylinder(d = 7, h = vd_h);
        translate([int_x / 2 - 3.5, -0.01, int_z - vd_h]) cube([7, 0.01, vd_h]);
        translate([int_x / 2 - 3.5, -0.01, int_z - vd_h - vd_y - 3.5]) cube([7, 0.01, 0.01]);
      }
      // colonnine della millefori: sotto i 4 fori di fissaggio, centrati sulla millefori
      for (x = [-1, 1] * millefori_fori[0] / 2 + [1, 1] * millefori[0] / 2,
           y = [-1, 1] * millefori_fori[1] / 2 + [1, 1] * millefori[1] / 2)
        translate([mf_pos[0] + x, mf_pos[1] + y, 0]) colonnina(colonna_mf);
      // piedini sotto il fondo, a piede_d dagli angoli
      for (x = [piede_d, int_x - piede_d], y = [piede_d, int_y - piede_d])
        translate([x, y, -fondo - piede_h]) cylinder(d = piede_d, h = piede_h + 0.01);
    }
    // foro della vite davanti nella sua colonnina (Ø 2,5 per M3 autofilettante, chiuso in fondo per 1 mm)
    if (vite_davanti) translate([int_x / 2, vd_y, int_z - vd_h + 1]) cylinder(d = 2.5, h = vd_h);
    // USB-C dell'UPS, parete sinistra: centrata sul circuito dell'UPS, all'altezza circuito + 1,6 + usb_ups_z
    translate([-parete * 2, ups_pos[1] + ups[1] / 2 - usb_ups_foro[0] / 2, ups_pcb_z + 1.6 + usb_ups_z - usb_ups_foro[1] / 2])
      cube([parete * 3, usb_ups_foro[0], usb_ups_foro[1]]);
    // interruttore: foro passante e, dall'interno, parete assottigliata a interr_pannello attorno (3 mm per lato
    // per gli scatti a molla)
    translate([interr_x - interr_foro[0] / 2, -parete - 1, interr_z - interr_foro[1] / 2])
      cube([interr_foro[0], parete + 2, interr_foro[1]]);
    translate([interr_x - interr_foro[0] / 2 - 3, -(parete - interr_pannello), interr_z - interr_foro[1] / 2 - 3])
      cube([interr_foro[0] + 6, parete, interr_foro[1] + 6]);
    // spazio per far ruotare il coperchio (vedi spazzata()) e finestre per le linguette nella parete dietro
    if (linguette) spazzata();
    if (linguette) for (x = linguette_x)
      translate([x - linguetta_largo / 2 - linguetta_gioco, int_y - 1, int_z - linguetta_z - linguetta_s / 2 - linguetta_gioco])
        cube([linguetta_largo + 2 * linguetta_gioco, parete + 2, linguetta_s + 2 * linguetta_gioco]);
    // modulo SD: fessura per la microSD nella parete sinistra (centrata sul modulo) e, fuori, un incavo ovale
    // profondo 1,2 mm per l'unghia
    if (sd) {
      translate([-parete - 1, sd_pos[1] + sd_mod[1] / 2 - sd_fessura[0] / 2, sd_scheda_z - sd_fessura[1] / 2])
        cube([parete + 2, sd_fessura[0], sd_fessura[1]]);
      translate([-parete - 0.01, sd_pos[1] + sd_mod[1] / 2, sd_scheda_z]) rotate([0, 90, 0])
        hull() for (y = [-6, 6]) translate([0, y, 0]) cylinder(d = 8, h = 1.2);
    }
    // antenna esterna: foro sfondabile nel fianco destro (asse lungo x, pellicola verso fuori)
    if (antenna_esterna) translate([int_x + parete, ant_y, ant_z]) rotate([0, -90, 0]) antenna_foro(parete);
    // feritoie di aspirazione in basso sui due fianchi (tra UPS e millefori e sotto la millefori): larghe 2,4,
    // alte 12, una ogni 5 mm, da 3 mm dopo l'UPS fino a 10 mm prima del retro
    for (x = [-parete - 1, int_x - 1], i = [0 : floor((stacco + millefori[1] - 10) / 5) - 1])
      let (y = ups_pos[1] + ups[1] + 3 + i * 5)
        if (!(sd && x < 0 && y + 2.4 > sd_pos[1] - 3))   // a sinistra si fermano prima della fessura della SD
          translate([x, y, 2]) cube([parete + 2, 2.4, 12]);
  }
}

// Griglia della ventola (da togliere dal coperchio): un disco di diametro d meno 2 anelli e 3 raggi, cioè restano
// pieni gli anelli (r 8 e 16) e i raggi che tengono il centro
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

// ---------------- COPERCHIO ----------------
// Disegnato "dritto" (faccia esterna in alto) con la piastra da z = 0 a z = coperchio_s; il bordo, le linguette e il
// tubetto del LED scendono sotto lo zero. Per la stampa viene girato (vedi "parte" in fondo al file).
module coperchio() {
  difference() {
    union() {
      // piastra con lo smusso in alto
      translate([-parete, -parete, 0]) blocco(int_x + 2 * parete, int_y + 2 * parete, coperchio_s, spigolo_r, sa = smusso);
      if (logo == "rilievo") translate([0, 0, coperchio_s - 0.01]) linear_extrude(logo_prof + 0.01) translate([int_x / 2, logo_y]) logo_enh(logo_largo);
      // bordo che entra nella scatola e la centra (cornice spessa bordo_s, a "tolleranza" dalle pareti)
      translate([tolleranza, tolleranza, -bordo_h]) difference() {
        cube([int_x - 2 * tolleranza, int_y - 2 * tolleranza, bordo_h]);
        translate([bordo_s, bordo_s, -1]) cube([int_x - 2 * tolleranza - 2 * bordo_s, int_y - 2 * tolleranza - 2 * bordo_s, bordo_h + 2]);
      }
      // linguette: dal bordo dietro verso l'esterno, fino a 0,6 mm dalla faccia esterna della parete
      if (linguette) for (x = linguette_x)
        translate([x - linguetta_largo / 2, int_y - tolleranza - bordo_s, -linguetta_z - linguetta_s / 2])
          cube([linguetta_largo, tolleranza + bordo_s + parete - 0.6, linguetta_s]);
      // tubetto della guida di luce del LED (Ø 7): scende dal coperchio fino a 2 mm sopra le schede
      translate([led_xy[0], led_xy[1], -(int_z - alto_schede - 2)]) cylinder(d = 7, h = int_z - alto_schede - 2);
    }
    // apertura della ventola (griglia) e i 4 fori delle sue viti (Ø 3,4 per M3)
    translate([ventola_c[0], ventola_c[1], coperchio_s / 2]) griglia(ventola[0] - 4);
    for (dx = [-1, 1], dy = [-1, 1])
      translate([ventola_c[0] + dx * ventola_fori / 2, ventola_c[1] + dy * ventola_fori / 2, -1])
        cylinder(d = 3.4, h = coperchio_s + 2);
    if (logo == "inciso") translate([0, 0, coperchio_s - logo_prof]) linear_extrude(logo_prof + 1) translate([int_x / 2, logo_y]) logo_enh(logo_largo);
    // vite davanti: foro passante, svasatura per la testa e intaglio nel bordo attorno alla colonnina
    if (vite_davanti) {
      translate([int_x / 2, vd_y, -1]) cylinder(d = 3.4, h = coperchio_s + 2);
      translate([int_x / 2, vd_y, coperchio_s - 1.2]) cylinder(d1 = 3.4, d2 = 6.6, h = 1.21);
      translate([int_x / 2 - 4.5, -1, -bordo_h - 1]) cube([9, vd_y + 4.5 + 1, bordo_h + 1]);
    }
    // foro della guida di luce Ø 5,2, passante per coperchio e tubetto (ci va un tondino trasparente da 5 mm o un
    // pezzo stampato in trasparente)
    translate([led_xy[0], led_xy[1], -int_z]) cylinder(d = 5.2, h = int_z + coperchio_s + 1);
  }
}


// =====================================================================================================================
// 6. ROTAZIONE DEL COPERCHIO (per non urtare la parete dietro quando si apre)
// =====================================================================================================================
// Ruota i figli di "a" gradi attorno al perno (lo spigolo interno in cima alla parete dietro), in coordinate scatola
module ruota(a) { translate([0, perno[0], perno[1]]) rotate([-a, 0, 0]) translate([0, -perno[0], -perno[1]]) children(); }
// Spazio spazzato dalla parte dietro del coperchio (striscia sopra la parete e linguette) aprendolo fino a 45°,
// a passi di 3°: si toglie dalla scatola, così il coperchio gira senza urtare la cima della parete
module spazzata() {
  pezzi = [[[-parete - 1, int_y - 3, int_z], [int_x + 2 * parete + 2, parete + 3.5, coperchio_s + 0.3]]];
  for (a = [0 : 3 : 42]) {
    hull() for (b = [a, a + 3]) ruota(b) translate(pezzi[0][0]) cube(pezzi[0][1]);
    for (x = linguette_x) hull() for (b = [a, a + 3]) ruota(b)
      translate([x - linguetta_largo / 2 - 0.3, int_y - tolleranza - bordo_s, int_z - linguetta_z - linguetta_s / 2 - 0.3])
        cube([linguetta_largo + 0.6, tolleranza + bordo_s + parete - 0.6 + 0.3, linguetta_s + 0.6]);
  }
}

// Coperchio al suo posto sulla scatola, aperto di "a" gradi attorno alle linguette
module coperchio_montato(a = 0) {
  ruota(a) translate([0, 0, int_z]) coperchio();
}


// =====================================================================================================================
// 7. COMPONENTI (solo per controllare, in trasparenza: non fanno parte dei pezzi stampati)
// =====================================================================================================================
// Ognuno è un parallelepipedo con le misure del componente, nella posizione calcolata sopra.
module componenti() {
  color("black", 0.6) translate(ups_base_pos) cube([ups_base[0], ups_base[1], ups_pcb_z]);              // portabatterie
  color("green", 0.6) translate(ups_pos + [0, 0, ups_pcb_z]) cube([ups[0], ups[1], 1.6]);               // circuito UPS
  color("orange", 0.4) translate(ups_pos + [12, 3, ups_pcb_z + 1.6]) cube([ups[0] - 15, ups[1] - 6, ups[2] - ups_pcb_z - 1.6]);   // componenti UPS
  color("silver") translate([ups_pos[0], ups_pos[1] + ups[1] / 2 - 4.5, ups_pcb_z + 1.6]) cube([7.5, 9, 3.2]);   // USB-C UPS
  color("green", 0.35) translate(mf_pos) cube(millefori);
  color("teal", 0.6) translate(radio_pos) cube(esp_radio);
  color("teal", 0.6) translate(rete_pos) cube(esp_rete);
  color("darkslategray", 0.6) translate(rete_pos + [esp_rete[0], 3, 0]) cube([rete_antenna, esp_rete[1] - 6, 1.6]);   // antenna ESP rete
  color("red", 0.5) translate(hw_pos) cube(hw517);
  color("gray", 0.5) translate([ventola_c[0] - ventola[0] / 2, ventola_c[1] - ventola[1] / 2, int_z - ventola[2]]) cube(ventola);
  color("yellow") translate([led_xy[0], led_xy[1], rete_pos[2] + esp_rete[2]]) sphere(d = 3);            // LED (pallino giallo)
  // modulo SD con la microSD inserita (nera) e il pettine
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


// =====================================================================================================================
// 8. DIMA DELLA MILLEFORI (1:1, vista dal lato dei componenti, il davanti in basso)
// =====================================================================================================================
// Coordinate della millefori: (0, 0) = angolo davanti a sinistra. Pallini = fori della griglia; quadrati = pin dei
// pettini da saldare; rettangoli sottili = ingombro delle schede (le antenne escono dalla griglia: niente rame sotto).
// Le note in fondo alla dima (collegamenti) si cambiano nella lista "note" qui sotto.
// Rettangolo vuoto (solo il contorno, spesso s) con l'angolo in p e dimensioni d
module contorno(p, d, s = 0.3) { translate(p) difference() { square(d); translate([s, s]) square(d - [2 * s, 2 * s]); } }
// Quadratino vuoto sul foro i, j: un pin da saldare
module pin(i, j) { translate(foro(i, j)) difference() { square(1.9, center = true); square(1.2, center = true); } }
// Testo alto h in posizione p
module scritta(p, t, h = 2.2) { translate(p) text(t, size = h, font = "Liberation Sans"); }
module dima() {   // centrata: l'esportazione in PDF mette l'origine al centro del foglio A4
  translate([-millefori[0] / 2, -millefori[1] / 2 + 10]) dima_disegno();
}
module dima_disegno() {
  // m = angolo della millefori nella scatola: si toglie alle posizioni delle schede per averle sulla millefori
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
  // larghezza approssimata di un testo (per lasciargli spazio libero dai pallini)
  function largo(t, h) = len(t) * h * 0.62;
  contorno([0, 0], [millefori[0], millefori[1]]);
  // pallini di tutti i fori, tranne sotto le scritte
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
  // righello di 50 mm per controllare la scala e note sotto la millefori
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


// =====================================================================================================================
// 9. COSA DISEGNARE (in base a "parte")
// =====================================================================================================================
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
  if (mostra_componenti) componenti();
} else if (parte == "coperchio") {
  // girato a faccia in giù, come si stampa (i componenti abbassati di int_z: nel montato il coperchio sta lassù)
  rotate([180, 0, 0]) { coperchio(); if (mostra_componenti) translate([0, 0, -int_z]) componenti(); }
} else if (parte == "urto") {
  // controllo: quello che il coperchio, aperto di "apertura" gradi, compenetra nella scatola (vuoto = nessun urto)
  intersection() { scatola(); coperchio_montato(apertura); }
} else if (parte == "dima") {
  dima();
} else if (parte == "stampa") {
  // scatola sollevata sui piedini e coperchio girato, affiancati a 10 mm
  translate([0, 0, fondo + piede_h]) scatola();
  translate([int_x + 2 * parete + 10, int_y, coperchio_s]) rotate([180, 0, 0]) coperchio();
}
