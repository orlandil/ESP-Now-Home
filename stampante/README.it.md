# Stampante via USB: server di stampa ESP32-S2 per stampanti Marlin (Ender 3 V3 SE)

🇬🇧 [English](README.md) · 🇮🇹 Italiano

Parte di ESP-NOW Home, in una cartella sua perché usa una piattaforma diversa (vedi *Compilare*).

Codice, commenti e testi della pagina in italiano come il resto del progetto.

Una S2 Mini (ESP32-S2) collegata con un cavo USB alla Ender 3 V3 SE: si caricano i file G-code dal
browser sulla sua microSD e lei li manda alla stampante riga per riga, come fa OctoPrint. Niente più
schede da spostare.

In breve: un server di stampa WiFi, alternativa a OctoPrint, che gira su una ESP32-S2 Mini da 3 € invece che su un
Raspberry Pi. Numeri di riga con checksum e resend, pausa con l'ugello parcheggiato lontano dal pezzo, velocità e
flusso al volo, preriscaldamento, livellamento completo del piatto (G29) a richiesta, parametri di Marlin (M503 / M500)
dalla pagina, ripresa automatica se l'ESP32 si spegne, e integrazione con ESP-NOW Home (card, pannello touch,
storico, Telegram, automazioni). Provata su una Creality Ender 3 V3 SE (CH340, Marlin); il driver USB gestisce anche
CP210x, FTDI e CDC-ACM, quindi altre stampanti Marlin (Ender 3 / 5, tipo Prusa, schede SKR...) dovrebbero funzionare
ma non sono state provate.

**Stato: in prova.** Le fasi 1 e 2 sono provate sulla stampante, la fase 3 è scritta e caricata; servono
ancora molte stampe prima di darla per finita (vedi *Fasi e prove*).

## Cosa sappiamo della stampante (provato dal PC il 13/12)

- USB = CH340 (1a86:7523), 115200 baud. Aprire la porta non la riavvia.
- Firmware Creality basato su Marlin ("Marlin V1.1.0", aprile 2025).
- Numeri di riga e checksum funzionano: con un checksum sbagliato risponde
  `Error:checksum mismatch` + `Resend: N` + `ok`.
- Temperature automatiche con `M155 S2`, stop d'emergenza immediato (`M112`, `M108`), ripresa dopo
  blackout attiva (`M413 S1`), scrittura sulla sua SD possibile (`M28`, non serve).

## Hardware

**S2 Mini** (LOLIN S2 Mini, ESP32-S2, 4 MB flash, 2 MB PSRAM). La sua USB-C è la USB nativa del chip:
è quella che va alla stampante. Per caricare il firmware la prima volta si usa la stessa porta (tieni
premuto 0, premi RST); dopo si aggiorna via WiFi.

**Modulo microSD SPI 3,3 V** (come quello della ESP rete: pin 3V3 CS MOSI CLK MISO GND):

```
 modulo microSD        S2 Mini
 ──────────────        ───────
 3V3  ───────────────  3V3
 GND  ───────────────  GND
 CLK  ───────────────  GPIO7
 MISO ───────────────  GPIO9
 MOSI ───────────────  GPIO11
 CS   ───────────────  GPIO12
```

Sono i pin SPI predefiniti della S2 Mini; restano liberi i pin di avvio (0, 45, 46) e il LED (GPIO15).

**Alimentazione** (provata il 14/12): la S2 Mini va alimentata **a parte** con 5 V sul pin VBUS e
GND (alimentatore USB da almeno 1 A). Dalla sola presa USB della stampante arriva poca tensione: il
LED resta fioco e la scheda non parte. Su questa scheda il pin VBUS è collegato direttamente al VBUS
della USB-C, quindi i 5 V arrivano anche al CH340 della stampante. Mai i 5 V sul pin 3V3.

**Cavo**: dalla USB-C della S2 Mini alla porta USB della stampante (USB-C ↔ USB-C, oppure adattatore OTG
se la stampante ha un'altra presa).

**Scatola** (prima versione, da provare): `case/Printer box/printer_box.scad` (OpenSCAD), 72 × 87 × 38 mm, per la
S2 Mini, la Deek-Robot 8122 (microSD) e l'alimentatore da breadboard collegati con i cavetti Dupont. USB-C e jack
7-12 V nella parete davanti, fessura della microSD a sinistra. Molte misure sono stime dalle foto: l'elenco di quelle
da controllare è in cima al file.

**LED** (GPIO15): lampeggio veloce = niente WiFi, lento = la stampante non risponde, fisso = tutto a posto.

## Cosa fa

**Pagina web** (`http://stampante-3d.local/`, italiano/inglese come le altre):
- stato: in attesa / riscalda / stampa N % / in pausa / finita / errore; file, tempo trascorso e stimato;
- temperature di ugello e piatto (attuale / obiettivo), anche in un piccolo grafico degli ultimi minuti;
- file sulla microSD: caricare (pulsante o trascinando), elenco, **Rinomina** (l'estensione `.gcode` si rimette da sola), cancellare, **Stampa**;
- premendo **Stampa** una finestra chiede **Livello il piano prima di stampare?** (scelta a ogni stampa,
  richiesta dell'utente): con **Sì, livella** la S2 manda `G29` dopo il primo `G28` del file, appena il piatto è in temperatura (subito dopo l'`M190`
  che segue; se il file non lo aspetta, prima della prima riga che estrude; senza `G28` nel file lo manda lei
  all'inizio; se il file ha già un `G29` non ne aggiunge); con **No, usa quella salvata** un `G29` del file
  diventa `M420 S1` (la mesh salvata nella stampante). Con "Sì" (0.10): durante il `G29` l'ugello resta a
  150 °C (un `M104` più caldo del file si rimanda a dopo, altrimenti cola sul piano mentre misura) e dopo il
  `G29` la S2 riporta l'ugello dove il file l'aveva messo (su a 5 mm, sopra il punto, giù alla sua Z) e lo scalda
  con `M109`: prima la linea di spurgo partiva dall'ultimo punto misurato ed estrudeva in diagonale sul piano;
- prima del primo `G28` del file la S2 scalda l'ugello a 150 °C, se il file non lo fa già: un grumo di plastica
  fredda sulla punta non viene schiacciato sul piano (niente da cambiare nello slicer);
- durante la stampa: **Pausa**, **Riprendi**, **Ferma**, **Stop d'emergenza**;
- **coda di stampa** (0.19, per i progetti con più vassoi): durante una stampa **Stampa** diventa **In coda**, e anche
  un "Carica e stampa" dallo slicer va in coda (al massimo 8 file, salvata: resta dopo un riavvio). Finita una
  stampa il file dopo **non parte da solo** (la stampante non sa se il piatto è vuoto): si toglie il pezzo e si
  preme **Piatto libero: stampa il prossimo**, dalla pagina o dalla scheda di ESP-NOW Home. Lo storico e Telegram
  dicono a fine stampa che cosa aspetta. Dopo uno stop o un errore la coda resta; **Togli** leva un file;
- **limiti della macchina dai Parametri** (0.10, richiesta dell'utente): con la spunta **Usa questi limiti anche
  nelle stampe** (in cima ai Parametri, accesa di serie, salvata) velocità e accelerazioni massime per asse (`M203`,
  `M201`) sono quelle salvate nella stampante; senza, quelle dello slicer. Con la spunta le righe `M201`/`M203` del file vengono saltate (Creality
  Print mette `M201 X5000 Y5000` e `M203 X500 Y500 Z30 E100` all'inizio di ogni file: senza, un valore cambiato dai
  Parametri varrebbe solo fino alla stampa successiva) e a ogni inizio stampa un `M501` rimette in uso i parametri
  salvati. `M204`/`M205` (accelerazione e jerk per tipo di linea) restano quelli del file, sempre limitati da `M201`;
- fuori dalla stampa (0.10, richiesta dell'utente): **Preriscalda** (PLA 200°/60°, PETG 240°/70°, valori a scelta,
  Spegni: `M104`/`M140` senza aspettare) e **Calibra il piatto** = livellamento completo come dal menu della
  stampante: piatto alla temperatura scelta (60/70/80 o freddo) e ugello a 150 °C, `G28`, `G29`, `M500` +
  `M420 S1`, tutto spento e parametri riletti (la mesh nuova si vede in Parametri). I passi partono uno alla
  volta (`azioni.cpp`); stato e passo sulla pagina; **Annulla** toglie i passi non partiti, `M108` per uscire da
  un riscaldamento e spegne (un `G28`/`G29` già partito la stampante lo finisce). Durante la calibrazione
  niente stampa, parametri né aggiornamento; un errore, un riavvio o la USB staccata la interrompono;
- console: per mandare un comando a mano e vedere le risposte;
- impostazioni: WiFi, nome, ESP-NOW Home; aggiornamento del firmware dalla pagina.

WiFi: senza rete salvata si accende la rete di configurazione aperta "Stampante-3D-XXXX" (pagina su
192.168.4.1); se la rete salvata non si trova per 60 s si riaccende, protetta con la password della WiFi
di casa.

Quando scegli il WiFi (0.14) prima lo prova: se va, la pagina mostra l'**indirizzo IP** della stampante con il tasto
Copia, altrimenti dice perché e non cambia niente. In Impostazioni → *Indirizzo* trovi il nome fisso
(`http://stampante-3d-xxxx.local`), un nome a scelta e l'**etichetta da stampare** con due QR (collega alla rete di
configurazione, apre la stampante). Non tutti i browser aprono i nomi `.local`: l'IP funziona sempre.

**Impostazioni di fabbrica** (0.15): RST 5 volte di fila, una ogni 2 secondi circa (il LED lampeggia a ogni pressione, 6
volte alla quinta), oppure Impostazioni → *Impostazioni di fabbrica* → Ripristina. Cancella WiFi, nome, abbinamento,
flusso e scelta dei limiti; restano firmware, file sulla microSD e parametri salvati nella stampante. Non durante una
stampa: con una stampa da riprendere le pressioni di RST non contano.

**Invio dei file** (la parte delicata):
- ogni riga con numero e checksum (`N123 G1 X10*45`), una alla volta, la successiva solo dopo `ok`;
- `Resend: N` → si rimanda dalla riga N (le ultime righe restano in memoria);
- riscaldamento (M109/M190) e movimenti lunghi: nessun timeout fisso, finché la stampante manda
  temperature o `busy:` è viva; si dichiara bloccata solo dopo un silenzio lungo;
- commenti e righe vuote tolti prima dell'invio;
- avanzamento = byte letti del file; tempo stimato dal ritmo reale (o dal tempo scritto dallo slicer
  nel file, se c'è);
- **pausa**: aspetta che finiscano i movimenti in corso, ritrae 4 mm di filo, alza l'ugello di
  10 mm e lo parcheggia sul bordo sinistro del piatto (X −2,2, Y 155, dietro le linee di spurgo
  dello slicer), così quello che cola non cade sul pezzo; le temperature restano. **Riprendi**:
  cerca sul piatto un posto libero, rimette il filo, tira una striscia di 30 mm e pulisce la punta (la
  colatura resta lì: la striscia si stacca a fine stampa), si rialza, torna sopra il punto esatto
  (letto con `M114`), riscende e continua. Il posto libero (dalla 0.20): durante la stampa la scheda
  segna su una mappa a quadretti di 5 mm dove ha già messo filo; la striscia va dove sotto non c'è
  niente e a meno di 30 mm (quanto sporge la testa) non c'è nessun pezzo alto, prima sul bordo
  sinistro, poi sul piano. Se un posto così non c'è, non scende: spinge il filo in aria. Fino al 2026-12-15 l'ugello restava sopra il pezzo e il PETG colato
  durante la pausa ci veniva spalmato sopra;
- **velocità sempre a portata di mano** (l'utente la cambia spesso durante la stampa): pulsanti − / +
  e 50/80/90/100 % sempre visibili nella pagina (`M220 S<percento>`), e lo stesso per il flusso
  (`M221`). Se la velocità viene cambiata dalla manopola della stampante, la pagina la legge
  (`M220` senza numero, ogni pochi secondi). Il tempo che manca tiene conto della velocità: quello
  scritto dallo slicer (`M73`, calcolato al 100 %) viene diviso per la velocità, senza `M73` segue il
  ritmo reale. Nota: la stampante applica il cambio dopo i movimenti già in coda (un attimo);
- **ferma**: smette di mandare, spegne ugello e piatto, alza l'ugello, spegne i motori;
- **stop d'emergenza**: `M112` (la stampante si blocca, va spenta e riaccesa).
- Se la USB si stacca durante una stampa: stampa interrotta, avviso. La stampante si ferma da sola
  (non riceve più righe); la ripresa automatica non è prevista.
- **se si spegne solo la S2** (2026-12-15, in prova): la stampante finisce i movimenti che ha e aspetta. Ogni
  20 s, e a ogni pausa, la S2 salva nella sua memoria (NVS) il punto del file raggiunto, il numero della riga e
  la posizione dell'ugello secondo il file. Quando si riaccende chiede alla stampante l'ultima riga ricevuta: le
  manda una riga con un numero impossibile, Marlin la rifiuta e risponde "Last Line: N". Poi chiede dov'è
  l'ugello (`M400` + `M114`) e rilegge il file dal punto salvato fino a quella riga. La posizione fa da
  controllo: se non torna, la stampante si è riavviata o qualcuno ha mosso l'ugello, e la stampa finisce in
  errore. Se la stampante non dice l'ultima riga, il punto si cerca dalla posizione (X Y Z ed E contati come
  Marlin). Provato sul G-code della scatola in 5000 punti a caso: giusto in 4988, ma sulle pareti con strati
  identici può confondere due strati; per questo si usa prima il numero di riga. Trovato il punto si riparte
  come dopo una pausa: ritrae, si alza, va sul bordo del piatto, riscalda se la stampante aveva spento,
  striscia e torna sul pezzo. Se era in pausa resta in pausa. Senza stampante o microSD entro 2 minuti:
  errore.

**Parametri della stampante** (richiesta dell'utente; solo quando non stampa):
- la pagina li legge con `M503` e li mostra a gruppi, modificabili: passi/mm (`M92`), velocità massime
  (`M203`), accelerazioni (`M201`, `M204`), junction deviation (`M205`), offset di home (`M206`),
  offset della sonda Z (`M851`), PID di ugello e piatto (`M301`, `M304`), preriscaldamenti (`M145`),
  corrente dei motori (`M906`), hybrid threshold (`M913`), input shaping (`M593`), carico/scarico del
  filamento (`M603`), ripresa dopo blackout (`M413`); la griglia del livellamento (`G29 W`) in sola
  lettura, come mappa colorata;
- si mandano solo i valori cambiati, poi **Salva nella stampante** (`M500`); **Annulla** rilegge quelli
  salvati (`M501`). Prima di salvare la pagina mostra l'elenco delle modifiche;
- copia di sicurezza: il testo di `M503` viene salvato sulla microSD a ogni lettura (con data), così
  si può tornare indietro;
- i valori fuori da un intervallo sensato chiedono una conferma in più; durante una stampa la sezione è
  bloccata (si può solo leggere).

**ESP-NOW Home**: si abbina come le telecamere (dispositivo WiFi, nuovo tipo "stampante 3D").
- Pagina e pannelli: card con stato, percentuale, tempo che manca e ora di fine, temperature, la
  **velocità regolabile** (− / +) e **Pausa / Riprendi**; dalla card della pagina si apre la pagina della S2.
- Storico: "stampa iniziata", "stampa finita (2 h 13 min)", "stampa fermata", "errore".
- Telegram: gli stessi eventi, se attivato (nuovo tipo di notifica).
- Automazioni: `stampa_in_corso("nome")`, `stampa_percentuale("nome")`, `stampa_manca("nome")` (minuti) (per esempio: spegnere la
  presa della stampante 10 minuti dopo la fine).

## Fasi e prove

1. **USB e console.** La S2 Mini riconosce il CH340, parla a 115200, la pagina mostra temperature e
   risposte; comandi a mano. **Fatta e provata il 14/12**: firmware e macchina letti con M115,
   temperature automatiche, velocità cambiata e riletta, `M503` completo in console.
2. **microSD, stampa e parametri.** Caricare file, stampare con numeri di riga e resend, pausa/ripresa/ferma.
   *Prove*: un file finto (solo commenti e `M117`) per l'invio; un checksum rovinato apposta per il
   resend; poi una stampa piccola vera (cubo di 20 mm) con pausa e ripresa a metà; poi una lunga.
   Parametri: lettura di `M503`, una modifica innocua (es. preriscaldamento PLA) salvata e riletta.
   **Scritta il 14/12** (scheda.cpp, stampa.cpp, coda di stampante.cpp, pagina): già provati sulla stampante
   senza microSD la coda dei comandi, `M503` letto (57 righe), `M114`, la velocità. Da provare con la
   microSD: `prove/prova_invio.gcode` (solo `M117` e `M105`, niente movimenti); per il resend, durante
   quella stampa, dalla console del browser (F12) `ws.send('{"cmd":"prova_checksum"}')`.
   **Provate il 14/12 con la microSD**: montaggio (SDSC 480 MB), caricamento e rilettura identica, stampa
   finta (613 righe in ~4 s), resend (checksum rovinato alla riga 162 → `Resend: 162`, finita senza perdite),
   cubo vero con pausa, ripresa e ferma (dall'utente: OK), OTA rifiutato durante la stampa, `G29` del file
   → `M420 S1` con "No". Da provare: livellamento con "Sì", una stampa lunga, i parametri salvati.
3. **ESP-NOW Home.** Nuovo tipo di dispositivo nella ESP rete, pagina, pannelli C++, storico,
   Telegram, automazioni. **Scritta e caricata il 14/12** (ESP rete, pagina, entrambi i pannelli C++, S2):
   abbinata come dispositivo WiFi, velocità cambiata dall'ESP rete e confermata sulla stampante. Da provare
   durante stampe vere: card e pannello che si aggiornano, eventi dello storico, Telegram, pausa/ripresa
   dalla card e dal pannello, le funzioni delle automazioni.

## Compilare

L'host USB serve la libreria `usb_host` di ESP-IDF, che il core Arduino 4.0 per la S2 non contiene
(per la S3 sì). Per questo la cartella usa pioarduino 51.03.04 (core Arduino 3.0.4) con i pacchetti in
`~/.platformio-stampante` (`core_dir`), come reed_batt: così non tocca la 4.0 del resto del progetto.

- Primo caricamento con il cavo: tieni premuto 0, premi RST, `pio run -d stampante -t upload`, poi
  premi RST a mano (via USB esptool non riesce a riavviarla).
- Dopo: aggiornamento del firmware dalla pagina (Impostazioni → Firmware).
- Il monitor seriale USB non c'è: la USB fa da host verso la stampante.
- Librerie: `lib/esp32-usb-serial` (Luc Lebosse, LGPL-2.1; i componenti Espressif dentro sono
  Apache-2.0), ArduinoJson, ESPAsyncWebServer, AsyncTCP.

Quando la 4.x per la S2 avrà `usb_host`, diventerà un ambiente normale del `platformio.ini` principale.

## Da decidere più avanti

- Telecamera: una delle telecamere ESP-NOW Home inquadrata sulla stampante, mostrata nella sua card.
