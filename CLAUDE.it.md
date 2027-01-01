# ESP-NOW Home — contesto del progetto

🇬🇧 [English](CLAUDE.md) · 🇮🇹 Italiano

Sistema domotico **completamente locale**, alternativa a Tuya Smart, **solo hardware ESP32** (sistema "monomarca").
Prospetto completo: https://claude.ai/artifact/SaNFa6Yw6xBhHJG6HgFpik (documento Claude Docs, rifatto il 2026-11-28; da aggiornare quando cambia lo stato)
Lingua del progetto: italiano per codice, commenti e interfaccia; su GitHub la documentazione e i case sono in
inglese di serie, con la versione italiana accanto (vedi "Documentazione in due lingue").
Repository pubblico https://github.com/orlandil/ESP-Now-Home: **niente dati personali qui** (PIN usato, indirizzi IP,
posizione, router, nomi di rete): vanno in `CLAUDE.local.md` (solo sul PC, ignorato da git, letto da Claude Code).

## Decisioni prese

### Architettura
```
Nodi ⇄ ESP-NOW ⇄ ESP radio ⇄ UART ⇄ ESP rete ⇄ WiFi ⇄ Browser / HMI / Telecamere
                                                          ⇣
                     Accesso remoto: telefono (Tailscale) ⇄ Tailscale su Home Assistant (subnet router 192.168.1.0/24)
```
- **ESP radio** (ESP32 / ESP32-C3): solo ESP-NOW. Non si collega al router → canale ESP-NOW fisso (es. 1).
  È "stupida": inoltra, gestisce ACK e ritrasmissioni; le decisioni le prende l'ESP rete.
- **ESP rete** (ESP32-S3 N16R8): registro dispositivi, abbinamento, automazioni,
  pagina web (LittleFS) e WebSocket. Collegato al WiFi di casa.
- **HMI**: i pannelli ESPHome dell'utente (`hmi_sala`, `hmi_laboratorio`) con un componente esterno (vedi "HMI").
- **Telecamere**: ESP32-S3 con camera (OV2640, OV5640 se serve dettaglio), PSRAM e microSD
  (es. Seeed XIAO ESP32S3 Sense, Freenove ESP32-S3 CAM). Su WiFi, NON ESP-NOW.
  Foto JPEG ogni X s su microSD (cartelle giorno/ora, cancellazione automatica dei giorni vecchi),
  raffica su evento (PIR/contatto, es. 2 foto/s per 30 s). L'ESP rete richiede le foto solo quando servono
  (singole o in sequenza tipo timelapse). Diretta = foto aggiornata ogni 1–2 s. Alimentazione USB fissa.
- **Accesso remoto** (2026-11-28, vedi "Accesso remoto"): **app Tailscale di Home Assistant come subnet router**
  (192.168.1.0/24). Nessuna porta aperta sul router, niente DNS dinamico. Piano B: server OpenVPN del router di casa.

### Protocolli
- **ESP-NOW** (nodi ⇄ radio): binario, max 250 byte, versione nel primo byte. ACK su ogni comando,
  ritrasmissione dopo 50 ms fino a 3 volte, numero di sequenza anti-duplicati.
  Heartbeat ogni 60 s, offline dopo 3 mancati. Sensori a batteria: invio + deep sleep, comandi in coda.
  Messaggi: HELLO, PAIR_OK, CMD, STATE, ACK, HEARTBEAT.
- **Cifratura**: AES-128 applicativa (chiave per nodo + contatore anti-replay), NON la cifratura nativa
  ESP-NOW (limite 17 peer cifrati). Max 20 peer registrati in ESP-NOW: la radio li aggiunge/rimuove al volo.
- **UART** (radio ⇄ rete): 921600 baud 8N1. Pacchetto: 0xAA, lunghezza, tipo, payload, CRC16. Ogni pacchetto confermato.
- **WebSocket** (rete ⇄ browser/HMI): JSON, identico per web e HMI. Alla connessione snapshot completo, poi solo variazioni.
  Es: `{"cmd":"set","id":12,"on":true}` · `{"evt":"state","id":7,"temp":21.4,"hum":48}`. Accesso con PIN.

### Abbinamento
1. "Aggiungi dispositivo" da web/HMI → radio in ascolto 60 s.
2. Nodo nuovo (o resettato con RST premuto 5 volte, dal 2026-12-21) invia HELLO broadcast: MAC, tipo, capacità.
3. Web/HMI mostrano il dispositivo trovato (tipo, RSSI) → conferma, nome, stanza.
4. Radio invia PAIR_OK con ID e chiave → da lì comunicazione cifrata.
5. HELLO fuori dalla finestra di 60 s ignorati.

### Tipi di dispositivo (NodeType in protocol.h)
1 relè (anche multicanale, tasto locale, stato dopo blackout) · 2 temp/umid (vecchio, solo letto dall'ESP rete) ·
3 PIR (AM312) · 4 contatto reed · 5 telecamera (WiFi) · 6 sensori riconosciuti da soli · 7 motore passo-passo · 8 termostato.
Il relè c'è anche per i moduli ESP-01S (ESP8266, firmware dedicato `src/esp01s`).
Sensori: invio su variazione e comunque ogni 5 min; tensione della batteria con avviso.

### Ambiente
PlatformIO + framework Arduino (core 3.x tramite pioarduino), un ambiente per scheda in `platformio.ini`,
libreria condivisa in `lib/protocol`.

**Manuale utente** (2026-11-28, richiesto dall'utente): `docs/manual.it.md` (collegamenti con schemi a caratteri, pin,
primo avvio, abbinamento, automazioni, OTA). **Va aggiornato insieme al codice** quando cambiano pin, collegamenti,
procedure o funzioni delle automazioni.

**Guida al codice** (2026-12-11, scelta dell'utente): i commenti del codice restano in italiano; per GitHub c'è
`docs/code.md` (inglese, con glossario dei nomi italiani) e `docs/code.it.md`: mappa di file e moduli, viaggio di un
comando, regole del codice, come aggiungere comandi/nodi/collegamenti. **Va aggiornata** quando si aggiungono,
tolgono o rinominano file o moduli. Ogni funzione lunga ha un commento sopra che dice cosa fa (controllo del
2026-12-11).

**Documentazione in due lingue** (2026-11-28; dal 2026-11-29, su richiesta dell'utente, **inglese di serie**): ogni
documento è `X.md` in inglese con il gemello italiano `X.it.md` accanto (README, CLAUDE, docs/manual, docs/code, logo/, lib/picoc/,
case/models/), con il passaggio all'altra lingua in testa (🇬🇧 · 🇮🇹). **Quando se ne cambia uno si aggiorna anche
l'altro.** Anche cartelle e file in case/ sono in inglese (`Main box/main_box.scad`, `C3 node/`, `Motor node/`,
`S3 camera/`, `Common/`, `models/`, `photos/`, file `_print.3mf` da caricare su git, `_bottom/_lid` locali). Restano
italiani: codice (src/, lib/, ambienti PlatformIO), commenti, parametri e valori dei Customizer degli .scad.

**Pagine web in due lingue** (2026-11-28, richiesta dell'utente): la pagina dell'ESP rete e quella della telecamera
si possono vedere in italiano o in inglese (*Impostazioni → Generali → Lingua*, salvata nel browser in localStorage "lang"; di
serie la lingua del browser; la pagina dell'ESP rete la passa alla telecamera con `&lang=` nel link). Il sorgente
resta scritto in italiano: dizionario `EN` (chiave = testo italiano esatto, `{0}` = valori, `"testo|contesto"` per
due traduzioni dello stesso testo), testi fissi tradotti da soli (`translateStatic`), testi del codice con `T()`,
blocchi lunghi doppi con `data-l="it"/"en"`. Il firmware manda gli avvisi sempre in italiano (gli stessi vanno
all'HMI): la pagina li traduce con le espressioni regolari di `SRV` / `tr()`. **Quando si aggiunge o cambia un testo
della pagina o un messaggio dell'ESP rete (notify, msgTo, reqFail, otaAbort...) si aggiorna anche EN o SRV.**
HMI e console seriale restano in italiano.

### Pubblicazione (2026-12-01, scelta dell'utente)
- **Licenza MIT** (LICENSE, copyright "orlandil", non il nome vero); PicoC resta BSD-3, lettere del logo da Space
  Grotesk (OFL): scritto nel README. Descrizione e topic di GitHub in inglese.
- README: GIF dimostrativa (`docs/screenshot/demo.gif` / `demo.it.gif`, fatta da tools/screenshot.py con l'ESP rete simulata (rifatta il 2026-12-09), che applica
  `set` e `thermo`), sezione "Perché non ESPHome + Home Assistant?", firmware già pronti, licenza.
- Release con i `.bin` di ogni scheda: `<ambiente>.bin` per l'OTA, `<ambiente>-factory.bin` per il primo caricamento
  via USB a 0x0 (firmware.factory.bin di pioarduino; per l'ESP rete unito al littlefs della pagina a 0xc90000),
  `nodo_esp01s.bin` già completo. Compilazione per le release: `PLATFORMIO_BUILD_FLAGS="-fmacro-prefix-map=$HOME=."`, altrimenti i .bin
  contengono i percorsi del PC (nome utente). 2.0 = v2.0.0 (2026-12-03), 2.1 = v2.1.0, 2.2 = v2.2.0 (2026-12-08, rete a maglia; le note elencano cosa non è ancora provato sull'hardware), 2.3 = v2.3.0 (2026-12-22, più facile per gli inesperti: installazione dal browser, aggiornamenti automatici, regole, nodi orfani), 2.4 = v2.4.0 (2026-12-29, dispositivi Tuya in locale con l'accesso dal QR, stampante 0.18), 2.4.1 (stesso giorno, schede dei gruppi), 2.4.2 (stesso giorno, coda di stampa e Rinomina nella stampante 0.19), 2.4.3 (2026-12-30, pannelli che si ricollegano senza mDNS), 2.4.4 (stesso giorno, stampante 0.20: lo spurgo dopo una pausa cerca un posto libero sul piatto), 2.4.5 (2026-12-31, ESP rete: blocchi piccoli nella PSRAM, niente più avviso di memoria dopo i riavvii), 2.4.6 (stesso giorno, LED dell'ESP rete a luminosità piena), 2.4.7 (stesso giorno, avvisi: mancanza di corrente e batteria dell'UPS scarica sul LED, microSD guasta, temperatura della scatola, batterie scariche dei sensori, errori di stampa e di aggiornamento su LED, pagina e pannelli), 2.4.8 (stesso giorno, notifiche dell'iPhone sui pannelli: "Abbina il telefono", BLE ANCS, un pannello fa da ponte verso l'ESP rete, gli altri pannelli e la pagina), 2.4.9 (stesso giorno, disposizioni della pagina: una stanza alla volta, calendario, energia; riquadri squadrati o grandi; l'icona del telefono nella pagina; il pannello pronto 1 s dopo che l'iPhone si ricollega invece di 30), 2.4.10 (2027-01-01, Impostazioni → Diagnosi: quello che sa l'ESP rete e il rapporto del dispositivo, CMD_DIAG; sensori cercati di nuovo se mancano e "sensore non risponde" nello storico; riavvii voluti annunciati all'ESP rete, "riavvio per aggiornamento"), 2.4.11 (2027-01-02, account Amazon: liste di Alexa, annunci sugli Echo, timer e sveglie degli Echo; allerte meteo e qualità dell'aria; costo dell'energia in euro; Bluetooth dei pannelli dalla pagina; dispositivi Shelly in locale; ultimo errore salvato nella Diagnosi; rapporti di diagnosi lunghi che non si perdono più; la radio riavvia l'ESP rete 3 minuti dopo un riavvio annunciato da cui non è tornata). Immagine completa dell'ESP rete: `esptool merge-bin --flash-size 16MB --pad-to-size 16MB 0x0 rete-factory.bin 0xc90000 rete-page-littlefs.bin` (indirizzo prima di ogni file). reed_batt non c'è (progetto a parte, compilazione lunghissima).
- Anteprima social `logo/social-preview.png` (inglese, telefono con la pagina): GitHub non ha un'API, la carica
  l'utente da Settings → Social preview. Bozze dei post (Reddit, forum di HA...) in `privato/` (fuori da git).

### Logo (2026-11-28, scelto dall'utente)
- Cartella `logo/` (descrizione in logo/README.it.md, generatore `logo/genera.py` con Space Grotesk Bold in tracciati).
  Simbolo = "rete di nodi a forma di casa" (5 nodi blu petrolio, ESP rete arancio al centro), **invariato**; nome
  "ESP-NOW Home" con il simbolo WiFi dritto **sulla riga** (appoggiato alla linea di base, alto come le maiuscole),
  simbolo **all'inizio** della scritta. Colori: blu petrolio #0E7C86 (scuro #3FB8C1), arancio #F28C28, testo #14272A.
- Pagina web coerente: favicon/apple-touch-icon in `data/`, simbolo nell'intestazione, logo completo nell'accesso,
  neutri tendenti al blu petrolio, arancio = acceso, blu petrolio = pulsanti principali.
- Immagine delle scatole `case/overview.png` / `overview.it.png` (README): `tools/scatole.py` (2026-12-17, richiesta
  dell'utente: aggiunte scatola della stampante e relè ESP-01S) fa le viste di ogni scatola con OpenSCAD (ortografiche,
  stessa distanza = stessa scala, schema di colori "Panoramica" scritto in ~/.config/OpenSCAD) e le impagina con
  Playwright. Una scatola nuova: aggiungila a VISTE e a T.
- Schermate del README in `docs/screenshot/`, fatte da `tools/screenshot.py`: Playwright + Chromium con un ESP rete
  **simulato** (WebSocket e foto della telecamera finti, dispositivi di esempio): niente dati reali, niente token
  consumati sull'ESP rete vero. Da rifare quando la pagina cambia in modo visibile.
- Corretto il 2026-11-28 (trovato con le schermate): la finestra della telecamera alla prima apertura restava nera
  (setCamLive prima di showModal), link "Archivio" blu del browser, IP spezzato a metà, "Movimento"/"adesso" attaccati.

### Dettagli fissati nella fase 1 (codice in `lib/protocol`)
- Messaggio: `MsgHeader` 9 byte in chiaro (autenticato come AAD) | payload | tag GCM 8 byte.
  HELLO e PAIR_OK in chiaro, tutto il resto **AES-128-GCM** tramite API PSA Crypto
  (pioarduino installa il core Arduino 4.0 con mbedtls 4: la vecchia API `mbedtls/gcm.h` non è più pubblica).
- Nonce = direzione | tipo | nodeId | seq | "ENH1". Gli ACK portano nel campo seq il seq confermato.
- Contatore di sequenza in NVS a blocchi da 1000 (`SeqCounter`): mai riusato, anche dopo un blackout.
- Ricezione: seq > ultimo → esegui + ACK; seq = ultimo → duplicato (ACK perso), rimanda solo l'ACK;
  seq < ultimo → replay, scartato. Il nodo salva l'ultimo seq eseguito in NVS.
- Un solo messaggio in volo per direzione e nodo (l'ordine è garantito). Il nodo non manda heartbeat
  mentre uno STATE è in volo. HEARTBEAT senza ACK; CMD e STATE con ACK.
- Fase 1: la radio tiene il registro (id, MAC, chiave, tipo) in NVS e ha una console seriale.
  Dalla fase 2 il registro passa all'ESP rete e la radio riceve le chiavi via UART.
- Limiti noti: il PAIR_OK porta la chiave in chiaro (mitigato dalla finestra di 60 s; in futuro ECDH).
- Anti-replay anche dopo un riavvio della radio (2026-11-30, provato: relè OK dopo un riavvio della radio): la radio
  salva il seq di ogni STATE nuovo in NVS "rxseq" (chiave "n<id>", record {crc32 della chiave, seq}, scritto dal
  loop(), dal 2026-12-10 al massimo una volta al minuto per nodo) e lo riprende al U_PEER_SET; un nodo riabbinato (chiave nuova) riparte da 0; U_PEER_SYNC toglie il record.
  Gli HEARTBEAT non si salvano (ripeterne uno fa solo sembrare online il nodo). Sicuro perché il contatore di ogni
  nodo sta in flash a blocchi (non torna mai indietro).

### Dettagli fissati nella fase 2
- UART radio GPIO17 TX / GPIO16 RX ⇄ ESP rete (S3) GPIO18 RX / GPIO17 TX, GND comune (pin in `uart_msgs.h`).
  I pin stampati TX/RX (UART0) restano liberi per caricamento e log.
- `UartLink` (`lib/protocol/uart_link.*`): payload = sessione (2 byte casuali per avvio) | seq | dati;
  ACK tipo 0, ritrasmissione dopo 20 ms fino a 5 volte, un pacchetto in volo, coda di 48 (ESP rete: 250).
- Messaggi in `uart_msgs.h`. La radio inoltra sempre HELLO, STATE nuovi, HEARTBEAT ed esiti dei comandi (U_RESULT con tag);
  la finestra di abbinamento, l'offline e i nomi li gestisce l'ESP rete.
- ESP rete: registro in NVS (namespace "rete": id, MAC, chiave, tipo, canali, confermato, nome, stanza).
  All'avvio e a ogni U_READY della radio manda U_PEER_SET di tutti i nodi + U_PEER_SYNC, poi CMD_GET ai relè.
  Chiavi generate con WiFi acceso (RNG hardware). La console seriale dei comandi è passata dalla radio all'ESP rete.

### Dettagli fissati nella fase 3
- Firmware rete diviso in `core` (registro, radio, abbinamento), `web` (WiFi, HTTP, WebSocket), `console` (seriale).
  I messaggi WebSocket passano da una coda FreeRTOS: il core gira solo nel task di loop().
- WiFi: credenziali in NVS (namespace "web"). Senza rete salvata o senza collegamento per 30 s si accende la rete di
  configurazione "ESP-NOW-Home" (password casuale della scheda, vedi sotto; portale captive su 192.168.4.1); da lì riprova il WiFi di casa
  ogni 2 min se nessuno è collegato. Dopo il collegamento la rete di configurazione resta 2 min, poi si spegne.
- Indirizzo fisso http://esp-now-home.local (mDNS). Pagina unica `data/index.html` (LittleFS, niente librerie esterne).
- Niente confirm()/alert() nella pagina: i mini-browser dei portali captive li bloccano in silenzio.
- Impostazioni in 4 gruppi (2026-12-03, approvato dall'utente): Generali (lingua, tema, casa, PIN, esci), Rete (WiFi),
  Collegamenti (Alexa, MQTT, altre telecamere), Sistema (ventola, storico, firmware). `setGo(g)`, g = gen/rete/coll/sis;
  da 700 px elenco a sinistra e gruppo a destra, sul telefono elenco → gruppo → ‹ (anche il tasto indietro).
  `renderSum()` scrive il riassunto sotto ogni nome. Gli avvisi aprono il loro gruppo (`data-act="settings"
  data-g="..."`). Modulo del WiFi solo se non collegato o dopo "Cambia rete". Una sezione nuova va in uno dei gruppi.
  Con le impostazioni aperte la pagina manda `{"cmd":"info"}` ogni 5 s (risposta solo a quel client: wifi, casa, fan,
  mqtt, sd; solo se lo snapshot ha `info:true`); si ridisegnano solo le righe informative (`setHtml`), mai i campi.
- Pagina (2026-11-27): impostazioni larghe fino a 860 px (640 fino al 2026-12-03), una sezione per riquadro (.sect), campi affiancati che si
  restringono (min-width:0), nessuna barra di scorrimento visibile (scrollbar-width:none / ::-webkit-scrollbar).
  Dopo un otafs la pagina va ricaricata nel browser.
- Niente avviso "PIN predefinito" sulla pagina (tolto il 2026-11-26 su richiesta dell'utente). Il PIN usato da
  tools/ota.py: variabile ENH_PIN, altrimenti custom_ota_pin se presente, altrimenti il predefinito (vedi CLAUDE.local.md).
- Accesso: PIN (predefinito 1234, 4-8 cifre) → token casuale salvato nel browser (max 16 in NVS); 5 errori = blocco 1 min.
  Cambiare il PIN invalida tutti i token. Il protocollo WebSocket è descritto in testa a `src/rete/web.cpp`.

### Dettagli fissati nella fase 4
- Sensori in `src/sensori` (i relè restano in `src/nodi`), scheda `nologo_esp32c3_super_mini` (seriale su USB nativa).
  Ambienti: nodo_sensori, nodo_pir, nodo_contatto (USB, sempre accesi) e *_batt (deep sleep). Collegamenti in testa al file:
  AHT20 SDA 6 / SCL 7, PIR o reed su GPIO3 (solo GPIO0-5 svegliano il C3), batteria su GPIO4 con partitore 1 MΩ+1 MΩ.
- Payload: TempHumState (T/U), BinaryState (PIR 1 = movimento, contatto 1 = aperto), batt_mV (0 = da rete).
  T/U: invio se ±0,3 °C o ±2 % e comunque ogni 5 min. Batteria scarica sotto 3,4 V (avviso sulla pagina).
- A batteria: niente heartbeat (lo STATE ogni 5 min fa da segno di vita, offline dopo 16 min); contatore di sequenza e
  ultimi valori in memoria RTC; dopo l'ACK dello STATE il nodo ascolta 100 ms. HELLO con CAP_BATTERY → l'ESP rete
  manda alla radio U_PEER_SET con PEER_SLEEPY: la radio tiene i comandi finché il nodo non parla (fino a 3 risvegli).
- Registro dell'ESP rete con `caps` e 7 byte di riserva; il formato delle fasi 2-3 viene convertito all'avvio.
- Reed a batteria: l'SDK in deep sleep mette di suo pull-up/pull-down opposti al livello di risveglio (con un reed si
  vedrebbe solo la chiusura) → `custom_sdkconfig = CONFIG_ESP_SLEEP_GPIO_ENABLE_INTERNAL_RESISTORS=n`. Dal 2026-11-26, su
  richiesta dell'utente, niente resistenze esterne: il firmware tiene il pull-up interno anche in deep sleep
  (gpio_pullup_en + gpio_hold_en prima del sonno, gpio_hold_dis al risveglio; ~70 µA a porta chiusa).
  Con 1 MΩ esterno: `-DSENSOR_PULLUP=0`. Rimozione di un nodo a batteria: tolto subito dal registro (va resettato a mano).
- Super Mini a batteria: il LED rosso di alimentazione consuma ~1 mA, va tolto.
- **Nodo "sensori" (NODE_SENSORS = 6, 2026-11-28)**, sostituisce nodo_temp (tipo 2, che l'ESP rete capisce ancora):
  `src/sensori/rileva.*` riconosce all'avvio (a batteria solo all'avvio a freddo, elenco in RTC) tutti i sensori
  collegati: I2C (GPIO6/7) AHT10/AHT20 (distinti dal CRC), SHT3x/SHT4x (0x44: serial 0x89 con CRC = SHT4x),
  HTU21D/SHT21/Si7021 (registro utente), BMP280/BME280/BME680 (registro 0xD0), BH1750, SCD40/41 (non a batteria);
  GPIO10 DS18B20 o DHT22/DHT11; GPIO1 MAX4466 (uscita a metà alimentazione anche con pull-up/pull-down).
  Chip semplici con I2C diretto + CRC, Bosch/DS18B20/DHT con le librerie Adafruit/Dallas.
  SensorsState = batt | count | Measure{kind, chip, int32}; una misura per tipo con priorità (SHT4x > SHT3x > HTU21D >
  AHT > BME > ...); DS18B20 con un altro sensore di temperatura = M_TEMP2 ("sonda"). Rumore = valore efficace in % del
  fondo scala (non dB), medio e picco nel periodo. Invio su variazione (0,3 °C, 2 %, 0,5 hPa, 10 % luce, 50 ppm,
  5 punti di rumore) e ogni 5 min. ESP rete: rt.meas[], Node.measKinds (da spare, persistente), JSON `meas`, `sensors`,
  `kinds`; temp/hum anche come prima. Automazioni: pressione, luce, co2, rumore, rumore_picco, aria, temperatura_sonda
  (anche in PicoC). HMI: slot per ogni misura (enh:<id>/t|h|press|lux|co2|sound|gas|temp2), compilato dall'utente
  con ESPHome il 2026-11-28: OK. Pagina provata con l'ESP rete simulato; sensori veri da provare.

### Nodo motore (NODE_MOTOR = 7, 2026-11-28, provato dall'utente con 28BYJ-48 + ULN2003: abbinamento, taratura, uso OK; finecorsa, taratura automatica e accostamento OK il 2026-11-30)
- `src/nodi/motore.h` (incluso da src/nodi/main.cpp, che ha gli agganci hwBegin/hwPoll/execCmd/buildState/printState/
  persistState/buttonShort/consoleCmd anche per il relè), ambiente `nodo_motore` (C3 Super Mini).
  28BYJ-48 + ULN2003: IN1-IN4 su GPIO4,5,6,7 (`MOTOR_PINS`); switch (NO verso GND, pull-up) chiuso GPIO3, aperto GPIO10.
- Mezzo passo (4096/giro), passi da esp_timer one-shot (non dal loop), bobine spente da fermo. **Accelerazione costante**
  (v = sqrt(200² + 2·500·s), come AccelStepper; la curva a S provata il 2026-11-28 sembrava "esitare" agli estremi;
  con l'accelerazione costante l'utente lo trova fluido: "perfetto"),
  velocità 50-1000 (predefinita 600); frenata di ■ calcolata dalla velocità attuale. STATE ogni 2 s durante il moto.
  Posizione in NVS a ogni arresto; flag "moving" in NVS durante il moto: blackout in moto → posizione incerta.
- **Finecorsa scelti dalla pagina** (NVS "ends": 0 nessuno, 1 chiuso, 3 chiuso+aperto; CAL_ENDS): agli estremi il
  motore prosegue fino allo switch (margine 1/5 della corsa, min 400 passi; se non arriva → incerta). Accostamento:
  velocità scelta fino a 300 passi dalla fine nota, poi 200 passi/s. Ricerca lenta (250) per CAL_AUTO (chiuso poi
  aperto, misura la corsa; max 50 giri; con il solo switch del chiuso trova solo lo 0 %, pulsante "Trova lo 0 %
  (finecorsa)") e per il ritorno sul chiuso all'avvio dopo un blackout. CAL_REVERSE inverte.
  Flag MF_END_OPEN/MF_AT_CLOSED/MF_AT_OPEN/MF_AUTOCAL: la pagina mostra gli switch premuti anche se non in uso.
- CMD_JOG: canale bit 0 = indietro, bit 1 = quarti di giro (fino a 64 giri per comando); pressioni ripetute si sommano.
- Comandi: CMD_MOVE (0-100 %), CMD_STOP (frenata di ~40 passi), CMD_JOG (canale = verso, valore × 16 passi, senza
  limiti), CMD_CALIB (CAL_ZERO "qui è chiuso", CAL_MAX "qui è aperto": fissa la corsa e inverte il verso se è dall'altra
  parte, CAL_SPEED, CAL_RESET). CMD_SET 1/0 = apri/chiudi del tutto, CMD_TOGGLE = all'altro capo o stop (tasto BOOT,
  HMI, Alexa acceso/spento). MotorState: pct, target, moving (0/1 apre/2 chiude), flags, pos, travel, speed; STATE
  ogni secondo durante il moto.
- ESP rete: rt.motor, JSON pos/target/moving/calibrated/uncertain/endstop/steps/travel/speed; WebSocket move {id,pct},
  stop, jog {id,steps}, calib {id,what,value}; radioSync chiede lo stato anche ai motori. Automazioni muovi(n, pct)
  (non rimanda se ci sta già andando, max un invio ogni 5 s), ferma, posizione (NAN), in_movimento (anche PicoC).
  Alexa: luce dimmerabile, bri = posizione ("imposta la tenda al 30 %"), on/off = apri/chiudi.
- Pagina: scheda con percentuale, stato, cursore (comando al rilascio), ▼ ■ ▲; Modifica → Taratura (±1 giro, ◀◀ ▶▶ =
  ±1024, ◀ ▶ = ±128 passi, "Qui è chiuso", "Qui è aperto", finecorsa, Inverti verso, Taratura automatica, velocità,
  ripristino) e riga "Switch" in diretta. HMI: slot interruttore con testo "apre 35 %" (stato "on:testo", il testo dopo
  i due punti va sotto l'icona, hmi_slots.h), tocco = comando toggle (altro capo o stop); sensore "posizione".

### Nodo termostato (NODE_THERMO = 8, 2026-12-01, chiesto dall'utente; da provare sull'hardware)
- "Di fatto un relè" con soglia, isteresi selezionabile e sensore di riferimento scelto tra quelli disponibili
  (qualsiasi nodo con M_TEMP, anche la sonda M_TEMP2). `src/nodi/termostato.h` (agganci come motore.h), ambiente
  `nodo_termostato` (C3 Super Mini, relè GPIO4 = il primo di RELAY_PINS, RELAY_ACTIVE).
- **La logica gira sul nodo** (sicuro): l'ESP rete gli manda solo la temperatura (CMD_TEMP, decimi di °C a 16 bit in
  channel/value, `cmdValue16()`, TEMP_NONE = sensore assente/offline) a ogni cambio e ogni 60 s (`thermoFeed()` in
  corePoll, TAG_SILENT, solo ai termostati online; rimandata subito dopo radioSync / cambio di sensore). Senza
  temperatura per 5 min → relè spento. Riscalda: acceso a ≤ soglia − isteresi, spento a ≥ soglia (raffresca al
  contrario). Almeno 1 min fra due cambi del relè decisi dalla temperatura; comandi dell'utente e spegnimento di
  sicurezza valgono subito.
- Comandi: CMD_SET 1/0 = automatico/spento, CMD_TOGGLE = automatico ↔ spento (tasto BOOT, HMI, Alexa), CMD_SETPOINT
  (16 bit, -20…90 °C), CMD_THERMO con ThermoCfg (TC_MODE spento/auto/acceso, TC_HYST 1-50 decimi, TC_COOL).
  ThermoState: on, mode, flags (TF_COOL, TF_TEMP_OK), temp_c10, set_c10, hyst_c10. Modo/soglia/isteresi/funzione in
  NVS sul nodo; dopo un blackout il relè resta spento fino alla prima temperatura.
- ESP rete: Node.thermoSrc (uint16) + thermoKind occupano 3 dei 4 byte di riserva (stessa dimensione salvata); un
  sensore rimosso viene tolto. JSON `thermo` {src, kind, srcTemp, on, mode, cool, tempOk, temp, set, hyst}; WebSocket
  `thermo` {id, mode?, set?, hyst?, cool?, src?, kind?}. Alexa: luce accesa = modo ≠ spento. Automazioni:
  accendi/spegni = automatico/spento, acceso = relè acceso adesso, `imposta_soglia(n, °C)` (non rimanda se è già
  quella, al massimo una volta ogni 5 s), `soglia(n)` (anche PicoC).
- Pagina: scheda con la temperatura del sensore (letta dal nodo del sensore, sempre aggiornata), Scalda/Non scalda,
  soglia − / + (0,5, parte 0,7 s dopo l'ultimo tocco), Spento/Auto/Acceso; Modifica → Termostato (sensore,
  Riscaldamento/Raffrescamento, isteresi 0,2-2 con la riga "si accende a / si spegne a"). HMI: slot interruttore
  "on:scalda 20.4°" / "on:20.4° > 21.5°" + slot sensore "temperatura" (compilato e caricato dall'utente sui due
  pannelli il 2026-12-01). Provato con l'ESP rete simulata (tools/screenshot.py ha un termostato).

### Modulo relè ESP-01S (2026-11-28, scelta dell'utente: firmware dedicato, niente porting generale)
- `src/esp01s/` (main.cpp + esp8266.h/.cpp), ambiente `nodo_esp01s` (platform espressif8266, esp01_1m,
  eagle.flash.1m64.ld; lib/protocol ignorata, solo protocol.h incluso con -I). Per la basetta "ESP-01S Relay":
  relè GPIO0 (RELAY_ACTIVE predefinito LOW, provato), LED blu GPIO2 lampeggia se non abbinato, tasto
  facoltativo (-DBUTTON_PIN=3, allora seriale solo TX). Un canale, NODE_RELAY, HELLO con CAP_ESP8266 (0x08).
- Stesso protocollo: ESP-NOW con espnow.h (ruolo COMBO, canale fisso), AES-128-GCM con BearSSL (br_gcm, tag
  accorciato a 8 = primi 8 byte, come PSA), valori in file LittleFS (wear leveling), OTA con Update + ESP.restart().
- Reset dell'abbinamento senza tasto: 5 accensioni di fila sotto i 5 s (3 fino al 2026-12-21; contatore "boots" in LittleFS).
- Carta d'identità ruolo "nodo8266": l'ESP rete (otaCheckId) vuole "nodo8266" per i nodi con CAP_ESP8266 e "nodo"
  per gli altri; JSON dei nodi con `esp8266`; tools/ota.py sceglie i nodi giusti (define ESP01S).
  Firmware ~318 KB su ~958 KB. **Provato dall'utente il 2026-11-28** (niente scatti all'accensione e reset con 3 accensioni rapide: OK, 2026-11-30): caricamento via CH340 (auto-reset OK; dal 2026-12-10 `upload_resetmethod = nodemcu` nell'ambiente: la scheda esp01_1m di serie non fa il reset e con l'adattatore "ESP PROG" dell'utente il caricamento falliva con "Timed out waiting for packet header"),
  abbinamento e comandi cifrati OK (BearSSL ⇄ PSA compatibili), OTA in 34 s OK (22 s con la finestra). Relè **attivo basso** (con HIGH
  andava al contrario e sfarfallava all'avvio: GPIO0 alto al boot = relè spento, il firmware lo accendeva).
  preinit() fissa il pin su "spento" prima di tutto, setup() lo rimette com'era.

- **Variante sensori** (2026-12-10, richiesta dell'utente: rifare i termometri ESPHome "Termometro Camera_206"
  e "Temperatura Esterna_205", ESP-01S con AHT20/AHT10 su GPIO0/2 cablati in versi opposti): ambiente
  `nodo_esp01s_sensori` = src/esp01s con NODE_TYPE 6 + `src/sensori/rileva.cpp` (portato: `#ifdef ESP8266`).
  I2C su GPIO0/2 provato in tutti e due i versi (`i2cQualcuno()` sugli indirizzi noti); senza I2C DS18B20/DHT su
  GPIO2 poi GPIO0 (`filoSu()`, `ow.begin(pin)`); niente MAX4466/MiCS (`HAS_MIC 0`, ADC non sui piedini); LED e
  relè non usati (niente preinit su GPIO0). Lettura ogni 10 s, invio come il C3 (`daInviare()` = shouldSend),
  SensorsState, CMD_GET = STATE subito, ripetitore, OTA (`otaRxBusy()` aggiunto: niente letture durante l'OTA).
  Carta d'identità "nodo8266" tipo 6: l'ESP rete e tools/ota.py non cambiano. `chipName/measValue/measKey/
  nodeTypeName` spostati in `lib/protocol/protocol_nomi.cpp` (incluso da src/esp01s/nomi.cpp). 349 KB su 958 KB.
  Compila; **da provare** (primo caricamento con l'adattatore USB, oppure da provare con l'OTA di ESPHome: `esphome upload <yaml> --file firmware.bin`).
  Correzione della temperatura per dispositivo (ESPHome: −1,09 / −0,98 °C) non fatta.

### Aggiornamento del firmware senza cavo (OTA)
- Da PlatformIO (`tools/ota.py`, custom target): `pio run -e <ambiente> -t ota`, pagina `pio run -e rete -t otafs`.
  Nodi: scelto da solo se ce n'è uno solo adatto, altrimenti `--upload-port <id o nome>` (o `ENH_ID`).
  Indirizzo e PIN in `custom_ota_host` / `custom_ota_pin` ([env] di platformio.ini) o `ENH_HOST` / `ENH_PIN`.
  Dalla pagina: Impostazioni → Sistema → Aggiornamento del firmware (file .bin + dispositivo, barra di avanzamento).
- HTTP sull'ESP rete: `POST /ota?dev=rete|fs|radio|<id>` (corpo = .bin, X-Token o X-Pin), `GET /ota/status`,
  `GET /ota/devices`; WebSocket `{"evt":"ota"}` e comando `ota_abort`; console `ota [annulla]`.
- ESP rete e pagina: scritte subito con Update (riavvio dopo 2 s). Radio e nodi: file in PSRAM (max 2 MB), poi a pezzi
  con conferma: radio via UART (U_RADIO_OTA, 240 byte), nodi via radio (U_NODE_OTA → MSG_OTA cifrato, 228 byte).
  Pacchetto OTA = op (BEGIN dimensione+MD5 / DATA offset+dati / END / ABORT); ricezione comune in `lib/protocol/ota_rx.*`.
  Dal 2026-11-28 i DATA verso i nodi viaggiano a finestra (OTA_WIN_NODE = 4 in volo, la radio li accoda e li inoltra
  appena arriva l'ACK): un pezzo non confermato o rifiutato con ACK_ERR_ARG fa ripartire dall'ultimo confermato
  (rewind). Verso la radio un pezzo alla volta (con 8 in volo: 151 s, l'UART perde pacchetti durante le
  cancellazioni della flash).
  Pezzi ripetuti innocui; MD5 + verifica dell'immagine prima di attivarla; dopo 1 s di silenzio il dispositivo si riavvia.
  Tag con bit 0x8000 = OTA. Un aggiornamento alla volta. Nodo a batteria: lo riceve al risveglio dopo il suo STATE
  e resta sveglio (la radio lo considera sveglio per 2 s dopo ogni ACK OTA). Fermo da 30 s → annullato.
- Carta d'identità `ENH_FW_ID("ruolo", tipo, batteria)` (protocol.h) in ogni firmware, stampata all'avvio: l'ESP rete
  rifiuta un .bin di ruolo, tipo di nodo o alimentazione diversi. Firmware senza carta = compilato prima dell'OTA.
- Il primo caricamento del firmware con l'OTA va fatto con il cavo. FW_VERSION = 2 (3 dal 2026-12-08: rete a maglia).
- **Niente altre accelerazioni dell'OTA** (decisione dell'utente, 2026-11-30: prima l'affidabilità). Scartati: rate
  ESP-NOW più alto (meno portata, più pacchetti persi), pezzi più grandi con ESP-NOW v2 (l'ESP-01S/ESP8266 non lo
  supporta, formato dei messaggi da cambiare, i pacchetti grandi si perdono più facilmente da lontano), radio con la
  scrittura in flash fuori dal ricevitore UART (codice più complicato per ~20 s risparmiati in un aggiornamento raro).
  Resta la finestra di 4 pezzi verso i nodi (2026-11-28).

### HMI (fase 5)
- Scelta dell'utente: l'HMI resta **ESPHome** (pannello Guition ESP32-S3-4848S040, 480×480, LVGL, progetto `hmi-sala.yaml`
  in HA `/config/esphome/`, cartella `esphome-modular-lvgl-buttons/` condivisa con `hmi_laboratorio_211.yaml`) e si collega
  all'ESP rete con un componente esterno. Si compila e si aggiorna da ESPHome/HA, non da PlatformIO.
- Sorgenti in `hmi/` di questo progetto (copiati in HA): `components/espnow_home/` (client WebSocket non bloccante nel loop
  di ESPHome, PIN con `"session":false`), `pages/espnow_home.yaml` (pacchetto condiviso: vars enh_host, enh_pin, enh_relay
  facoltativo, enh_room, enh_btn_row/enh_btn_col; serve $mdi_plus nel font mdi_icons_80),
  `pages/espnow_home_esterno.yaml` (facoltativo: "Est" della schermata di blocco da un sensore ESP-NOW, var enh_outdoor), versioni modificate di `custom_components/hmi_slots.h` e `buttons/slot_button.yaml` (aggiunte ESP-NOW Home
  dentro `#ifdef USE_ESPNOW_HOME`: l'HMI del laboratorio compila uguale). Copia di riferimento originale in `riferimenti/`.
- Slot: elenchi ESP-NOW Home prima di quelli di HA, nomi "ESP · nome", id `enh:<nodo>/<canale|t|h|b>`.
  Pagina "Aggiungi dispositivo" (Config → Aggiungi) con tastiera per il nome; stanza = enh_room.
- Relè del pannello = **dispositivo WiFi** (CAP_WIFI = 0x04): abbinato come gli altri, comandi via WebSocket
  (`dev_hello/dev_status/dev_cmd/dev_result/dev_state/dev_hb`, descritti in testa a web.cpp), offline alla chiusura del
  WebSocket; niente radio, niente OTA di PlatformIO. "Dopo un blackout" salvato nelle preferenze ESPHome.
- Inclusa in entrambi gli HMI (2026-11-26): sala (relè del pannello esposto, stanza Sala, "Aggiungi" in 0,1) e laboratorio
  (stanza Laboratorio, "Aggiungi" in 0,2 perché 0,1 è il Termostato). Relè esposto in entrambi su richiesta
  dell'utente; nel laboratorio è anche il relè della caldaia (gestione_termostato.yaml).
- PIN in `secrets.yaml` di HA: `espnow_home_pin` (tra virgolette). ESP rete cercata come `esp-now-home.local` con mDNS asincrono
  a ogni ricollegamento (segue i cambi di IP); un IP scritto in enh_host funziona lo stesso.
- Prova di compilazione locale: ESPHome 2026.11.1 in un venv temporaneo, secrets finti. L'utente compila da HA.
  Dal 2026-12-05 c'è il venv di ESPHome 2026.11.2 in `~/.local/share/esphome-venv`: copia di `riferimenti/` + file di
  `hmi/` + pacchetto incluso in hmi-sala.yaml, compilata nella cartella temporanea.
  **Non in /tmp** (2026-12-07): /tmp è un tmpfs da 3,6 GB in RAM, due build ESPHome lì l'hanno riempito ("Quota disco
  superata") e causavano i crash del compilatore; compilare in `~/.cache/enh-prove/` con `IDF_PY_BUILD_JOBS=4`.

### Citofono (2026-12-05, richiesto dall'utente; prima parte: HMI)
- Il videocitofono di `../Campanello_Smart_13_ESPHome` (S3-CAM N16R8 sull'espansione audio ES8388, funziona con
  ESPHome + VoIP Stack di HA) va portato in questo progetto con firmware in C++. Decisioni dell'utente: il microfono
  del telefono passerà da **Tailscale Serve** (HTTPS valido, il browser lo richiede); avvisi su **pagina/app aperta e
  pannelli HMI**; ntfy (notifiche ad app chiusa) e app nativa messi da parte (iPhone: niente background senza APNs).
- Per ora il citofono è una **telecamera** (NODE_CAMERA) che manda anche `{"cmd":"dev_state","ring":1}`. ESP rete:
  `wifiDevRing()` (più pressioni entro 5 s = una), evento `{"evt":"ring","id","name"}` a pagina e HMI; prova senza
  hardware con il comando WebSocket `{"cmd":"ring","id"}` (serve il PIN) o `citofono <id>` dalla console.
- HMI: trigger `on_ring(url, name)` del componente; il pacchetto (script `enh_ring`, `enh_wake`) riaccende lo schermo
  con la luminosità della fascia oraria e apre `camera_page` con `cam_open` (idx 99 → alla chiusura pagina principale;
  senza IP/chiave: pagina con "Telecamera del citofono non raggiungibile"). Var `enh_ring` (default true).
  Richiede telecamere.yaml e backlight_time.yaml (già in entrambi i pannelli). Niente suoneria: il Guition non ha
  altoparlante. **Provato dall'utente il 2026-12-05 su entrambi i pannelli** (ricompilati da HA, prova con
  `{"cmd":"ring","id":5}`): funziona.
- HMI, timeout della diretta (2026-12-07, richiesto dall'utente: restava aperta troppo): interval nel pacchetto,
  `enh_ring_timeout` (60 s, diretta aperta dal citofono) / `enh_cam_timeout` (120 s, dagli slot), il conto riparte
  mentre c'è audio; il cam_timeout di 5 min di telecamere.yaml resta come limite massimo.
- **HMI con audio** (2026-12-07, richiesto dall'utente: predisposto, hardware non ancora montato): pacchetto
  facoltativo `hmi/pages/espnow_home_audio.yaml` (collegamenti nei commenti) + opzioni `speaker`/`microphone` del
  componente (define USE_ESPNOW_HOME_SPEAKER / _MIC). MAX98357A + INMP441 su un solo bus I2S (BCLK/LRCLK in comune):
  **a turno** (l'HMI non ha AEC: mentre si parla l'altoparlante è fermo, riparte 300 ms dopo lo stop del
  microfono). Frame come la pagina; altoparlante con 100 ms di riserva e guadagno 4 con limitatore; microfono →
  stream buffer → frame da 320 campioni dal loop(). Pulsanti nel `top_layer` (le pagine LVGL di pacchetti diversi
  non si uniscono per id), visibili solo con la camera_page aperta dal citofono (cam_from_idx 99); chiusa la
  diretta l'audio si ferma. Piedini: dalla foto dell'utente (2026-12-07) il suo pannello è la **versione senza relè** ("V1.2"): sui
  piedini dei relè c'è un **amplificatore I2S NS4168 già montato** (U4) con il connettore "Speak" (P7, 2 poli), più
  il caricabatteria IP5306 (connettore BAT); microfono no. Altoparlante di default BCLK 1, LRCLK 2, DOUT 40 (piedini
  da forum, da confermare: prima solo altoparlante); microfono INMP441 con SCK/WS saldati sulle resistenze da 0 ohm
  accanto all'NS4168 e SD su GPIO41 (slot microSD, DAT0 secondo i forum, da verificare col tester). Su questa
  versione vanno tolti dal file hardware internal_relay_1/2/3 e lo switch "Relay 1" (ed enh_relay: il "relè" era il
  filo dei dati dell'amplificatore). Il componente ora fa AUTO_LOAD di `switch` (senza nessuno switch non compilava).
  Compilato in locale (ESPHome 2026.11.2, copia senza relè, con e senza audio); non provato sul pannello.
- **Xiaozhi Ball V2 come citofono** (2026-12-07, proposto dall'utente: ha già microfono, altoparlante ES8311 e schermo
  rotondo 240x240): resta ESPHome con l'assistente vocale di HA; pacchetto `hmi/pages/espnow_home_ball.yaml` + suono
  `hmi/sounds/dindon.wav` (stesso din-don del citofono, 16 kHz WAV). Mixer ESPHome: `enh_media_spk` (assistente) e
  `enh_call_spk` (citofono) su i2s_audio_speaker; microfono = MicrophoneSource di i2s_mics. Chiamata `enh_call`
  0/1 suonano/2 risposto: din-don, LED arancio, foto del citofono ogni 10 s (online_image 240x180, scelta
  dell'utente), tocco = risponde/chiude, dito ≥ 0,4 s = parla (a turno; microfono smutato solo mentre parla),
  timeout 60 s senza risposta / 180 s senza parlare, parola di attivazione in pausa. Agganci nel file dell'utente
  (copia in riferimenti/xiaozhi/, non in git: ha IP e nomi): announcement_pipeline → enh_media_spk,
  `speaker.is_playing: i2s_audio_speaker` (con 3 altoparlanti l'id è obbligatorio), draw_display / start_wake_word /
  tap_action diventano smistatori (gli originali con suffisso `_assistente`), tocco lungo e screen_wake rispettano la
  chiamata, pagina enh_ring_page nel display. Le liste si uniscono con `!extend` (media_player files), le pagine no.
- **Rinominato da "campanello" a "citofono"** (2026-12-10, richiesta dell'utente: "campanello" è gergo locale
  fraintendibile): cartella `src/citofono/`, ambiente `citofono`, -DCITOFONO, funzioni citofono*, ruolo "citofono",
  mDNS esp-now-home-citofono, rete di configurazione "ESP-NOW-Home-Citofono", TN_CITOFONO (stesso bit), comando
  della console `citofono <id>`, testi e documentazione. Il controllo dell'OTA accetta anche la vecchia sigla
  "ENHFW1|campanello|" (stringa che resta nel .bin: il firmware vecchio accetta il nuovo; si può tornare indietro).
  Restano i nomi esterni: il dispositivo "Campanello_Smart" nel registro, `../Campanello_Smart_13_ESPHome`,
  Campanello_Test_Kit. Caricato sul citofono (id 8) e sull'ESP rete lo stesso giorno.
- **Firmware `citofono`** (2026-12-07, scelta dell'utente: dentro esp-now-home; il progetto ESPHome resta
  sospeso, non toccato): ambiente `citofono` = `src/camera/` + `src/citofono/citofono.cpp`, -DCITOFONO.
  Ruolo "citofono" (carta d'identità e controllo dell'OTA: telecamera e citofono non si scambiano il firmware),
  mDNS esp-now-home-citofono, rete di configurazione "ESP-NOW-Home-Citofono"; tools/ota.py lo tratta come la
  telecamera (con più telecamere abbinate: --upload-port <nome>). Niente LED IO2 (GPIO2 = amplificatore, basso già in
  citofonoPreinit(), prima di tutto). Codec ES8388 con **I2C software** su 14/47 (il driver della camera usa il
  vecchio driver I2C, Wire quello nuovo: insieme possono fermare l'avvio), sequenza di Campanello_Test_Kit con ADC
  +24 dB e ingresso 2 (0x0A = 0x50); I2S con ESP_I2S 16 kHz 16 bit stereo, MCLK 1 BCLK 3 LRCK 42 DOUT 46 DIN 41.
  K2 (GPIO21, antirimbalzo 30 ms) → enhSuonato() (dev_state ring, se scollegata inviato entro 30 s) + "din-don"
  (mi-do con armoniche, amplificatore acceso solo mentre suona). Compila; **non ancora caricato** (la S3-CAM ha ancora
  ESPHome: primo caricamento dalla presa COM con BOOT+RST).
- Caricato sulla S3-CAM il 2026-12-07 (USB la prima volta, poi OTA; abbinato come "Campanello_Smart", id 8): K2 arriva
  agli HMI (provato dall'utente). Codec: con il bit-bang a 5 µs la rilettura non tornava (linea che risale solo con i
  pull-up), a 10 µs sì. Pagina della ESP rete (2026-12-07): evento `ring` → `doorbell()`: din-don con Web Audio (il
  contesto si sblocca a ogni tocco: con l'accesso automatico senza un tocco il browser non suona), vibrazione, avviso,
  titolo della scheda per 30 s, finestra della telecamera in diretta con "🔔". Provato con la ESP rete simulata
  (Playwright: niente errori, 6 oscillatori, diretta aperta); caricato con otafs.
- **Audio** (2026-12-07): **ascolto** (utente: qualità molto buona, ritardo nella norma; ADC +24 dB, guadagno della
  pagina 4 + limitatore, passa-alto 120 Hz) e **conversazione bidirezionale** ("Parla" = un tocco apre il microfono del
  telefono, un altro lo chiude; intanto si continua a sentire). Tutto passa **dal WebSocket dell'ESP rete**, così a una
  pagina in HTTPS basta l'indirizzo dell'ESP rete: frame binari [tipo, id basso, id alto, PCM 16 bit LE mono 16 kHz],
  2 = microfono (citofono → chi ascolta, 32 ms), 1 = voce (chi parla → citofono, 20 ms); JSON `listen`/`talk` {id,
  on} dalla pagina, `dev_audio` {listen, talk} al citofono. ESP rete: `audioRelay()` nel task di AsyncTCP (niente
  coda; un client lento perde pezzi, max 4 in ascolto, uno solo parla: "Sta già parlando qualcun altro"), contatori in
  `info` → `audio` (arrivati, inoltrati, persi, scartati). Corretto durante le prove: dopo un riavvio senza chiudere il
  collegamento (OTA) l'ESP rete teneva due posti WiFi con lo stesso id e l'audio andava in quello vecchio: al
  dev_hello il posto vecchio con lo stesso MAC si chiude e si libera.
- **Motore audio del citofono** (`citofono.cpp`): un solo task scrive l'altoparlante e legge il microfono a
  blocchi, in passo (din-don già calcolato in PSRAM, voce da uno stream buffer da 0,5 s con 0,1 s di riserva, max
  0,3 s, guadagno 2; amplificatore acceso mentre suona qualcosa + 150 ms). **Cancellazione d'eco = AEC di esp-sr** (già
  collegata nelle librerie di Arduino): `aec_create_from_config` con **caps = MALLOC_CAP_SPIRAM**, AEC_MODE_FD_LOW_COST,
  filtro 4, NLP aggressivo, blocco 512 campioni (32 ms). Con `aec_create(…VOIP_HIGH_PERF)` finiva la RAM interna: WiFi
  fermo su "Mi collego" e microSD con "allocate_dma_buf: not enough mem" (recuperato via USB; il reset automatico del
  CH343 stavolta ha funzionato). Ora 14 KB interni, ~199 KB liberi, aec_process ~10-13 ms per blocco da 32 ms. Il
  riferimento è il blocco suonato `ECO_RITARDO_MS` = 91 ms prima (misurato con `/api/eco`: 32 ms di rumore,
  correlazione; chiarezza 60-90), il resto lo copre il filtro. Protezione: 2 crash di fila entro 60 s da un avvio con
  l'AEC → si parte senza AEC (mezzo duplex: microfono muto mentre suona l'altoparlante), contatore RTC_NOINIT.
  `/api/eco?aec=0|1` lo spegne/accende per le prove; `/api/eco` dà anche aecUs/aecUsMax/giroUsMax/micPersi. enh.cpp
  svuota il buffer del microfono a ogni giro (con un blocco per giro restava indietro mentre arrivava la voce).
  **Misurato** (PC → ESP rete → citofono, toni 440/1000 Hz a 5000 × guadagno 2 durante l'ascolto): eco senza AEC
  1000 Hz 715, 440 Hz 113 (RMS ~630 su un fondo di 50); con l'AEC 0-2 (≈ −35 dB, RMS uguale al fondo), 4 s di
  microfono su 4. Pagina provata con il microfono finto di Chromium. **Da provare dall'utente**: una conversazione vera
  (voci insieme, NLP quando parlano tutti e due) dal PC con il flag di Chrome; dal telefono serve l'HTTPS (Tailscale
  Serve: l'add-on di HA accetta per le sue `services` solo destinazioni `127.0.0.1`, servirebbe un inoltro dentro HA;
  messo da parte dall'utente il 2026-12-07).
- **Chiamata presa in un posto solo** (2026-12-09, richiesto dall'utente: lo squillo arriva a tutti, chi interagisce
  la tiene): WebSocket `ring_ack {id, da}` (valgono anche `listen`/`talk` on); l'ESP rete tiene l'ora dello squillo
  per nodo (`ringAt`, 3 min) e alla prima risposta manda agli altri `{"evt":"ring_end","id","name","da"}` (da = nome
  del pannello nel registro per i dispositivi WiFi, altrimenti quello mandato dalla pagina: iPhone/iPad/Android/PC).
  Pagina: pointerdown dentro camDlg (non × né lo sfondo) = ack; ring_end chiude la finestra se non l'ha presa lei,
  avviso "Ha risposto X". Pannello C++: il primo tocco sulla foto del citofono la prende (`reteRispondo`, finestra
  allungata a 3 min), anche Rispondi; ring_end chiude la foto. Componente ESPHome: `ring_ack()`, trigger
  `on_ring_end(name, by)`; espnow_home.yaml chiude la camera_page aperta dal citofono, la pallina riaggancia se sta
  ancora suonando. Pagina provata con l'ESP rete simulata; **provato dall'utente il 2026-12-09 col citofono vero**: funziona; il pacchetto della pallina Xiaozhi compilato dall'utente lo stesso giorno.
- Da fare: HTTPS con Tailscale Serve (anche foto e diretta delle telecamere arrivano in http: bloccate da una pagina
  in HTTPS), storico/automazioni/MQTT, capitolo del manuale.
- Nota (2026-12-07): un link fallito con "bad_cast.o (.debug_frame) is too large" con lo swap quasi pieno; rilanciato
  ha compilato. Errore transitorio di memoria, non del codice.

### Meteo e HMI senza Home Assistant (2026-12-08, chiesto dall'utente)
- **Meteo** (`src/rete/meteo.*`, scelta dell'utente: Open-Meteo scaricato dall'ESP rete): task "meteo" (core 0, 8 KB)
  con esp_http_client in HTTPS (`esp_crt_bundle_attach`, il bundle c'è già nelle librerie) su api.open-meteo.com con
  la posizione della casa: current temperature_2m/weather_code/is_day, daily weather_code/max/min/
  precipitation_probability_max, 3 giorni, timezone=auto. Ogni ora, subito all'avvio (aspetta WiFi, ora valida e
  posizione), di nuovo al cambio di posizione (meteoAggiorna()); errore → riprova dopo 5 min tenendo i dati. Codici WMO
  → condizioni di Home Assistant (sunny, clear-night, partlycloudy, cloudy, fog, rainy, pouring, snowy-rainy, snowy,
  lightning-rainy, exceptional). **Icona dei giorni** (2026-12-12, segnalato dall'utente: "pioggia" sui pannelli mentre
  tutti gli altri meteo davano sole/nuvole): il weather_code giornaliero di Open-Meteo è l'ora *peggiore* del giorno
  (un'ora di nebbia gelata all'alba = codice 56 "pioggerella gelata" con 0 % e 0 mm), quindi l'ESP rete chiede anche
  precipitation_sum e cloud_cover_mean: pioggia/neve/temporale solo con ≥ 1 mm e ≥ 40 %, altrimenti (e per la nebbia)
  sereno sotto il 25 % di nuvole, poco nuvoloso sotto il 70 %, nuvoloso sopra (`condizioneGiorno()`); il tempo
  attuale resta quello vero. Evento `meteo` {ok, ora, errore, attuale{temp,cond,codice}, giorni[{data,cond,codice,
  min,max,pioggia,mm,vento,uv,alba,tramonto,ore}], testo "cond;min;max|…" come il vecchio sensor.hmi_meteo} anche nella fotografia; console `meteo
  [aggiorna]`. Pagina: striscia sopra le stanze (emoji, adesso + 3 giorni, 💧 dal 30 %), errori tradotti in SRV;
  tools/screenshot.py ha dati di esempio. Richiesta provata dal PC con coordinate generiche (749 byte).
  **Dettaglio del meteo** (2026-12-12, chiesto dall'utente: tocco su oggi/domani apre un dettaglio): l'ESP rete chiede
  anche le ore (temperature_2m, weather_code, precipitation_probability, precipitation, cloud_cover, is_day, vento) e
  per i giorni vento massimo, UV massimo, alba/tramonto; `ore` = 24 × [temp, cond, prob, mm, vento km/h] per giorno
  (indice = ora; icona dell'ora con soglie più basse 0,1 mm / 30 %, la nebbia resta), ~2,7 KB in tutto; risposta letta
  con un allocatore in PSRAM, `Meteo` in PSRAM. Pagina: tocco su "adesso" o su un giorno → `#meteoDlg` (pulsanti dei
  giorni, riepilogo, pioggia/vento/UV/alba/tramonto, 12 ore ogni 2 in una griglia da 6 colonne (4 sul telefono), senza scorrere, come i pannelli; oggi da "Adesso"). Pannello C++: `scrMeteo`
  in ui.cpp, aperto dal meteo dell'intestazione (oggi) e da un giorno della schermata di riposo (il punto premuto si
  confronta con i riquadri dei giorni in `svegliaDaRiposo`); va a riposo come la home. Tutto in una schermata senza scorrere (chiesto dall'utente): giorni nell'intestazione, riepilogo a sinistra, pioggia/vento/UV/alba/tramonto a destra, 12 ore ogni 2 in due righe da 6 (oggi "Adesso" e poi le prossime). Caricato su ESP rete, pagina e
  i due pannelli lo stesso giorno; pagina provata con l'ESP rete simulata (it/en).
- **HMI senza Home Assistant**: scelta dell'utente un **firmware C++ nuovo in PlatformIO** (LVGL) per il Guition
  4848S040, non ESPHome senza api. Da fare. Oggi l'HMI prende da HA: api (pagina di avvio che la aspetta), ora,
  slot della pagina Dispositivi (sensor.hmi_2xx_slot_stati + elenchi entità), homeassistant.toggle, temperatura
  esterna, meteo (sensor.hmi_meteo), calendario (sensor.hmi_calendario, attributi mese/calendari/eventi).
  **Scritto** (2026-12-08): ambiente `hmi` = `src/hmi/` (LVGL 9.2 con lv_conf.h lì, TinyTTF Nunito + icone MDI in
  font_data.h fatto da tools/hmi_font.py). schermo.* (ST7701S via SPI 9 bit bit-bang CS 39/SCK 48/SDA 47, RGB
  esp_lcd 12 MHz con bounce buffer, GT911 su 19/45, retroilluminazione GPIO38), rete.* (WiFi + impostazioni in NVS
  "hmi" scritte solo se cambiano, client WebSocket come il componente ESPHome, mDNS dell'ESP rete, NTP; dal 2026-12-30, segnalato dall'utente: il
  pannello del laboratorio restava "scollegato" finché l'ESP rete non si riavviava, perché riprovava solo con mDNS:
  ora se mDNS non risponde usa l'ultimo indirizzo con cui l'accesso è riuscito, NVS "hmi"/"ipRete"; GET / dice
  anche "motivo" dell'ultimo scollegamento, "scollegamenti" e "acceso" in secondi), foto.* (foto
  della telecamera ogni 2 s, esp_jpeg in un task), ui.* (home con ora, meteo, agenda oggi/domani, riquadri per stanza:
  tocco = commuta, pressione lunga = dettaglio termostato/motore; riposo, calendario, foto, impostazioni, WiFi; il
  citofono apre la foto). OTA: `POST /api/ota` con X-Pin (ruolo "hmi"), `pio run -e hmi -t ota --upload-port <IP>`
  (o ENH_HMI_HOST). Compila; schermate controllate con un simulatore sul PC. **Caricato via USB il 2026-12-08** (CH340,
  /dev/ttyUSB0; prima copia della flash ESPHome in riferimenti/backup-hmi/, si rimette con esptool write-flash 0):
  parte, GT911 a 0x5D. Primo avvio = schermata WiFi, poi PIN (si collega come un browser, non si abbina come un nodo).
  LV_USE_LOG 0: tiny_ttf scrive "cache not allocated" per ogni carattere che manca in un font prima del ripiego
  (innocuo, ma riempie la seriale). Orientamento (2026-12-09, richiesto dall'utente: schermo e tocco
  insieme) da Impostazioni → Schermo, 0/90/180/270° orari, NVS "hmi"/"rotaz" (di serie 180 = `SCHERMO_180`, pannello
  montato capovolto): `schermoRuota()` = esp_lcd swap_xy + mirror nella copia verso il frame buffer (90 = swap + X,
  180 = X + Y, 270 = swap + Y; a 90/270 copia pixel per pixel) e in `tocco()` la trasformazione inversa; schermata
  invalidata. Il nuovo verso è in prova: riquadro al centro "Tieni questo orientamento", senza tocco in 12 s torna a
  prima. 180° verificato dall'utente; 90/270 caricati, da provare. WiFi:
  motivo dello scollegamento su seriale e schermo, ricerca in corso fermata prima di WiFi.begin(). Collegato al WiFi e
  all'ESP rete il 2026-12-08. **Memoria di LVGL in PSRAM** (`src/hmi/lv_mem_psram.c`, LV_STDLIB_CUSTOM): con la malloc
  CLIB LVGL riempiva la RAM interna scorrendo le impostazioni, il WiFi cadeva e l'ESP_LOG dell'mDNS faceva abort in
  lock_init (malloc fallita). Ora ~128 KB interni liberi; riga `Memoria:` sulla seriale ogni minuto.
  Retroilluminazione GPIO38 a **100 Hz** come ESPHome (a 5 kHz il driver non seguiva: andava solo il 100 %), curva con
  un minimo visibile da 1 %; il cursore della luce a riposo fa vedere ≥ 10 % solo mentre lo si tiene (RELEASED/
  PRESS_LOST salvano e ripristinano). Versione = primi 8 caratteri dello SHA256 dell'ELF (`firmware` in GET /,
  schermata impostazioni): __DATE__ cambiava solo ricompilando main.cpp. OTA via WiFi provato:
  `pio run -e hmi -t ota --upload-port <IP>` (~30 s). Schermata dell'OTA (otaPct): lo schermo RGB perde il passo ogni
  volta che si scrive la flash (il frame buffer in PSRAM non si legge: immagine spostata, a strisce, visto nel video
  dell'utente; esp_lcd_rgb_panel_restart() dopo ogni scrittura non basta). Quindi il .bin arriva prima **tutto in
  PSRAM** (schermata pulita con la percentuale), poi "Installo..." (OTA_INSTALLO), luce spenta (`schermoSpegni()`),
  scrittura e riavvio. schermoRiallinea() resta ogni secondo (scritture NVS). L'ESP rete ora tratta come nuovo un
  dispositivo WiFi con MAC noto ma tipo diverso (questo pannello era registrato come relè ESPHome "TEST_RELÈ_HMI_LAB":
  Aggiungi non trovava nulla); abbinato dall'utente il 2026-12-08.
  Sensore del pannello (`sensore.*`, 2026-12-08, chiesto dall'utente): AHT10 su GPIO43/44 come negli HMI di HA (offset
  −2 °C, ogni 30 s); se risponde la seriale si ferma (`-DSENSORE_PANNELLO=0` per tenerla); "Temperatura di casa" di
  serie del riposo (ID_PANNELLO 0xFFFF); anche in GET / (temp, hum). **Il pannello è un dispositivo WiFi**: dev_hello
  tipo NODE_SENSORS (si abbina da Aggiungi della pagina, riconosciuto dal MAC, accesso col PIN), `dev_state
  {"meas":[{k,c,v}]}` → `wifiDevSensors()` (stessa strada dello STATE ESP-NOW: pagina, storico, automazioni, MQTT),
  a 0,3 °C / 2 % / 5 min, dev_hb 60 s. Riposo: logo-scuro in basso a destra. Riga del riposo (2026-12-10, richiesta dall'utente: mancava l'umidità esterna, simboli poco chiari): `MDI_HOME_THERMOMETER` dentro / `MDI_SUN_THERMOMETER` fuori (aggiunte a hmi_font.py; rigenerato con MDI 7.4.47 da jsdelivr e il Nunito di riferimenti/, fonttools in un venv), ognuna con l'umidità `MDI_WATER_PERCENT` se c'è, 28 px perché stiano in 480 px; i menu delle impostazioni dicono "Dentro casa" / "Fuori" (tools/hmi_logo.py → logo_data.h, 200 px). **Emoji** (2026-12-10, richiesta dall'utente: il 🎂 dei compleanni era un quadratino): `tools/hmi_emoji.py` → `src/hmi/emoji_data.h` = Noto Emoji in bianco e nero (OFL, src/hmi/OFL-NotoEmoji.txt, grossezza 500, tutte le 1472 emoji, ~770 KB di flash), catena testo → icone MDI → emoji → Montserrat; FE0E/FE0F, ZWJ e tonalità della pelle larghi zero. Caricato sui due pannelli C++ lo stesso giorno. **Simboli** (2026-12-10, l'utente ha visto "→" come quadratino in un evento dello storico: Nunito non ha nessuna freccia): hmi_font.py prende un 4° argomento, DejaVu Sans Bold (/usr/share/fonts/truetype/dejavu, licenza src/hmi/LICENSE-DejaVu.txt) → `FONT_SIMBOLI` (frecce, matematica, tecnici, cerchiati, geometrici, simboli vari, dingbat, frecce supplementari che Nunito non ha: 1175 caratteri, 162 KB); FONT_TESTO ora = quello che Nunito ha di latino + estensioni, greco, 0x2000-0x22FF (481 caratteri, 48 KB). Catena testo → icone → emoji → **simboli** → Montserrat (le emoji prima: ☀ ✔ come prima). Caricato sui due pannelli C++ lo stesso giorno.
  **Audio del citofono** (`audio.*`, 2026-12-08): "Rispondi" (anche senza microfono: solo ascolto; scelta dell'utente) → "Riaggancia" sulla foto aperta dal
  citofono, ascolto + voce insieme (niente walkie-talkie: AEC di esp-sr come il citofono, ECO_RITARDO_MS 91 da
  misurare sul pannello). I2S 32 bit stereo 16 kHz, NS4168 BCLK 1 / LRCLK 2 / DOUT 40 (**confermati il
  2026-12-11** sul pannello dell'utente con l'altoparlante: la scheda aveva le tre resistenze da 0 Ω su R25-R27, verso i relè, e l'altoparlante
  taceva; tre ponti di stagno su R21-R23 lo hanno fatto suonare, R25-R27 lasciate perché la parte dei relè non è
  montata; la terza nota del suono di prova al 30 % gracchia un po', da verificare), INMP441 con
  `-DAUDIO_PIN_MIC=41` (non montato: solo ascolto); task del motore sul core 0 solo durante la chiamata; frame binari
  del WebSocket come la pagina; chiamata max 3 min. Prova dell'altoparlante: `GET /api/suono?bclk&lrclk&dout&vol` con
  X-Pin (`audioProva()`, tre note e un bip, ~2,5 s; pin solo 1, 2, 40, 41, 42). Audio del citofono sul pannello non
  ancora ascoltato.
  **Il pannello sostituisce la pagina** (2026-12-08, richiesta dell'utente; restano sulla pagina solo la scrittura delle
  automazioni e la configurazione delle integrazioni). Fase 1 (`dettaglio.cpp`, `abbina.cpp`, `finestre.cpp`, aiuti
  in `ui_int.h`): tocco = comando come prima; **tocco lungo = dettaglio a tutta pagina** per ogni dispositivo
  (sensori, contatti, PIR: il tocco non fa nulla): comandi, misure, nome/stanza (finestra con tastiera, stanze come
  proposte e lettere accentate), stato dopo un'interruzione di corrente, interruttori Alexa/MQTT (solo con
  l'integrazione accesa), sensore/modo/isteresi del termostato, taratura del motore (PIN), informazioni, Rimuovi (PIN
  + secondo tocco entro 6 s). La schermata si rifà solo quando cambia la sua "firma", altrimenti si aggiornano i
  valori. "+" nell'intestazione accanto all'ingranaggio = Aggiungi dispositivo (PIN, `pair` 60 s, elenco dei trovati,
  nome, stanza, `accept`). PIN chiesto solo per i cambiamenti grossi (confrontato col PIN salvato; 5 errori chiudono la
  finestra). **Fase 2** (`storico.cpp`, 2026-12-08): grafici ed eventi dalla microSD dell'ESP rete, gli stessi file della
  pagina con `GET /storico/file` e X-Pin (IP preso dal WebSocket, `reteIp()`), scaricati da un task "storico" (core 0,
  8 KB, una richiesta alla volta, la più nuova vince) in vettori PSRAM. Dettaglio: pulsanti "Grafici" (solo con misure
  o batteria) ed "Eventi", solo con la microSD pronta (`reteSdPronta()`, nella firma). Grafici: 24 ore / 7 giorni (file
  da 5 min), 30 giorni (medie orarie con la fascia min-max), anno (medie giornaliere); un grafico per misura disegnato
  una volta in una tela RGB565 (436 × 180, ~157 KB PSRAM l'una, liberate all'uscita), colonne = pixel (media/min/max dei
  punti dello stesso pixel), buco > 2,5 intervalli = linea interrotta, ampiezza minima per misura come la pagina; dito
  = riga verticale, punto, valore e ora. Eventi (icona storico nella home, accanto al "+", nascosta senza microSD;
  dal dettaglio = solo quel dispositivo): mese con ‹ ›, filtro Tutti/Avvisi/Rete/Movimento, al massimo 120 righe
  (il file intero, max 4000 righe, in PSRAM), quelli nuovi (`evt:"evento"`, ultimi 50 in rete.cpp) si aggiungono dal
  vivo nel mese corrente. Le schermate vanno a riposo come il dettaglio. Icona `history` aggiunta a hmi_font.py
  (Nunito da riferimenti/, MDI 7.4.47 scaricato). Provato col simulatore (file finti al posto della SD, thread al
  posto del task) e caricato sul pannello: **provato dall'utente il 2026-12-08, tutto OK e niente sfarfallio**.
  **Tocco sui relè** (2026-12-08, l'utente ha visto uno sfarfallio acceso/spento sul pannello C++; sui pannelli
  ESPHome non c'è mai stato): `Attesa` in ui_int.h, il nuovo stato si vede subito e resta fermo 1,5 s qualunque cosa
  arrivi, poi lo stato vero appena coincide (al più 4 s); un secondo tocco entro 0,4 s = rimbalzo del touch, ignorato;
  le schede premute si scuriscono (`premuto()`, filtro colore) invece di diventare grigie (risolto: provato dall'utente il 2026-12-08). **Diretta delle
  telecamere** (2026-12-08, chieste 3-5 foto/s): foto.cpp segue la diretta MJPEG `:81/stream` della telecamera
  (chunked, letta a mano); se è occupata (uno spettatore solo) foto una dopo l'altra ogni 250 ms, diretta riprovata
  ogni 15 s. Il citofono manda ~8 foto/s; da verificare sul pannello.
  **Schermata di riposo** (2026-12-08, richieste dell'utente): tocco sempre attivo, si sveglia al primo contatto (PRESSED)
  in qualsiasi punto (un giorno del meteo apre il suo dettaglio, rifatti solo quando cambia il meteo) e `lv_indev_wait_release()`
  perché lo stesso dito non prema niente nella home (aveva comandato un relè). Agenda in basso a sinistra accanto al
  logo: eventi di oggi non ancora finiti (o di domani), barretta col colore del calendario, max 3 righe.
  **Informazione a scelta sopra il logo** (2026-12-19, richiesta dell'utente; `src/hmi/info.cpp`): NVS "hmi"/"info" =
  "<id>/<cosa>" (temp, una misura, stato, stato<canale>, stampa = solo durante una stampa, 0/ups), menu in Schermo →
  Schermata di riposo. Meteo compattato (pad_row 2): l'agenda finiva sulla riga della pioggia (foto dell'utente).
  Riposo dalle schermate da leggere dopo almeno 5 min (`RIPOSO_LETTURA_S`), home col tempo scelto, impostazioni mai. Caricato sui 2 pannelli: provato dall'utente, OK.
  **Impostazioni sul pannello** (`sistema.cpp`, 2026-12-08, fase 3 di "l'HMI sostituisce la pagina"): Casa in sola
  lettura, Collegamenti (Alexa e MQTT accesi/spenti col PIN, "Collega un Echo" col conto alla rovescia / "Basta così",
  Echo autorizzati con "Dimentica"; MQTT rimanda host/porta/utente/prefisso e mai la password), Ventola (modo + soglie),
  "Cambia il PIN dell'ESP rete" (PIN attuale, nuovo due volte; all'`auth` "PIN cambiato" il pannello lo salva e si
  ricollega), stato dell'ESP rete e della microSD. Dati da `sistema()` (rete.cpp tiene wifi/casa/fan/mqtt/sd/alexa di
  snapshot, `info` ed eventi), `info` ogni 5 s con le impostazioni aperte. Broker, calendari e altre telecamere si
  configurano solo dalla pagina.
  Gruppi come la pagina (richiesta dell'utente): elenco con un riassunto sotto ogni nome → gruppo → "<": Schermo
  (luminosità, riposo), Generali (Casa, PIN), Rete (WiFi del pannello, collegamento all'ESP rete), Collegamenti (Alexa,
  MQTT), Sistema (ventola, ESP rete, microSD, questo pannello). Senza PIN si apre su Rete; dal WiFi si torna a Rete. Il
  carattere "→" non c'è nel Nunito ridotto (usciva un rettangolo): usare MDI_ARROW_RIGHT_THIN.
- **Sensori scelti per capacità** (2026-12-10, bug trovato dall'utente: "T/H ESTERNO" non compariva tra i sensori del
  pannello del laboratorio): dopo un riavvio dell'ESP rete un nodo sensori ha solo `kinds` (niente temp/meas) finché non
  manda il primo STATE (ESP-01: fino a 5 min), e il pannello elencava solo chi aveva un valore. Ora `Nodo::sa(k)` =
  valore, `meas` o `kinds` (vecchio NODE_TEMP_HUM: temp/hum); usato per Dentro casa / Fuori e per il sensore del
  termostato nel dettaglio. Caricato su tutti e due i pannelli C++ lo stesso giorno.
- Pagina sul PC (2026-12-08, chiesto dall'utente: schede schiacciate, molto spazio prima della colonna del calendario):
  da 1180 px `.grid` = auto-fill minmax(220px), da 1600 px minmax(240px) e main fino a 1840 px (regole dopo quella
  base di .grid, altrimenti vince quella).
- Tema della pagina (2026-12-08, chiesto dall'utente): Impostazioni → Generali → Tema = Automatico/Chiaro/Scuro,
  localStorage "tema", `data-tema` su <html> messo da uno script nell'<head> (niente lampo del tema sbagliato), i meta
  theme-color seguono.
- **Calendari** (`src/rete/calendario.*`, 2026-12-08; scelte dell'utente: i calendari iCloud "Condiviso" e "iCloud"
  con il **link pubblico**, "Compleanni" (calendario locale di HA, `.storage/local_calendar.compleanni.ics`)
  **caricando il .ics sull'ESP rete**). Fonti (max 6, NVS "cal" chiave "fonti" JSON, scritta solo se cambia): link
  https/webcal oppure file LittleFS `/cal<id>.ics` (max 256 KB, tenuti durante otafs in PSRAM: fsTieni/fsLibera in
  web.cpp). Task "calendario" (core 0, 8 KB) ogni 15 min, a ogni modifica e al cambio di mese: lettore iCalendar a
  pezzi (righe ripiegate, VEVENT/VALARM, DTSTART/DTEND/DURATION, giorno intero / TZID come ora di casa / Z, RRULE
  DAILY/WEEKLY/MONTHLY/YEARLY con INTERVAL/COUNT/UNTIL/BYDAY anche -1FR/BYMONTHDAY/BYMONTH, EXDATE, RECURRENCE-ID,
  CANCELLED), solo il mese corrente (max 400 ricorrenze in PSRAM, 80 righe in uscita). Uscita come il vecchio
  sensor.hmi_calendario: mese "AAAA-MM", calendari "Nome;#col|…", eventi "cal|g0|g1|ora|titolo|luogo". Evento WS
  `calendario` (anche nella fotografia), comandi `calendario {id,nome,colore,url}` (uno per volta: i comandi WebSocket hanno al massimo 400 byte; oltre, ora risponde "Comando troppo lungo" invece di perderlo in silenzio) / `calendario_del {id}` / `calendario_aggiorna`, POST
  `/calendario/file?id=`, console `calendario [aggiorna]`. Home della pagina (2026-12-08, chiesta dall'utente): striscia `#agenda` sotto il meteo (oggi + 6 giorni, max 6
  righe), tocco → finestra del mese `#meseDlg` (punti col colore del calendario, tocco su un giorno = i suoi eventi); da 860 px
  il mese è sempre accanto alla lista (tocco su un giorno = i suoi eventi nella lista, `agSel`), da 1180 px meteo +
  agenda in `<aside id="lato">`, colonna di 340 px a destra (richiesta dell'utente);
  provata con l'ESP rete simulata e su quella vera. Impostazioni: Impostazioni → Collegamenti → Calendari (il file di
  un calendario nuovo parte appena l'evento porta il suo id). Lettore provato sul PC con il file dei compleanni e
  casi di prova (settimanale con EXDATE, ricorrenza spostata, ultimo venerdì, più giorni, annullato): giusto. Pagina
  provata con l'ESP rete simulato. **Caricato sull'ESP rete il 2026-12-08** con i 3 calendari dell'utente (link in NVS,
mai nel repository): dicembre 10 eventi, uguali a recurring_ical_events (Python) per date e ore; sul PC uguali per
tutti i mesi 2026-2027 dei 3 file.
- **Trappola di ESPAsyncWebServer** (trovata il 2026-12-08): un corpo `text/plain` il cui primo `=` viene prima di
  ogni `{`, `[` o `&` è letto come un modulo e non arriva mai al gestore del corpo (POST /auto rispondeva "accesso non
  valido o script troppo lungo" a uno script con `int x = 0;` prima di `void automazioni() {`). La pagina ora manda lo
  script come `application/octet-stream`; con curl usare lo stesso tipo.
- **Prova del relè ESP-01S** (2026-12-08): TEST_RELÈ_01-S ha smesso di rispondere e si è dovuto riabbinare (sospetto:
  scatto del relè → calo di tensione → 3 riavvii rapidi → abbinamento cancellato dal reset delle accensioni rapide).
  L'utente gli ha dato un alimentatore suo; un'**automazione temporanea della pagina** lo accende e spegne ogni ora e
  scrive "Prova 01-S n.N acceso/spento: OK|FALLITO" come avviso nello storico della microSD (lo script di prima
  conteneva solo gli esempi). **Finita il 2026-12-10** (richiesta dell'utente): 91 OK e 3 FALLITO, tutti l'8/12 nella prima ora mentre si
  riavviava l'ESP rete; poi nessun errore. Rimesso lo script degli esempi. Se tornasse il problema: dopo un riavvio
  rapido il relè parte spento.
- **Trappola di ArduinoJson 7.4** (trovata il 2026-12-08): `j["x"] = s.campo` con `campo` un `char[N]` raggiunto da un
  riferimento `const` viene preso come letterale: si tiene solo il puntatore (e lunghezza N−1). Con dati locali o
  condivisi tra task → spazzatura nel JSON (i 3 giorni del meteo rendevano la fotografia UTF-8 non valida). Usare
  `(const char*)s.campo` (si copia). Il nodeJson con `const Node&` va bene solo perché i nodi sono globali e cambiano
  nello stesso task.

### Automazioni e casa (fase 6, prima parte)
- Scelta dell'utente: automazioni **scritte in C++** (calcoli liberi, es. differenza tra due sensori), non regole a menu.
  File dell'utente `src/rete/automazioni.cpp` (funzione `automazioni()`, 10 volte al secondo, niente delay), funzioni in
  italiano documentate in `src/rete/auto_api.h`, motore in `src/rete/auto_engine.cpp`. Modifica → `pio run -e rete -t ota`.
- API: letture per nome del dispositivo (temperatura, umidita, batteria, acceso, aperto, movimento, online, da_quanto;
  NAN/false se mancante o offline), comandi (accendi/spegni solo se serve, max un invio ogni 5 s finché non conferma;
  commuta; accendi_per con timer; avviso con anti-ripetizione 1 min), tempo (ora_valida, ora, minuto, giorno_settimana,
  alle, tra), sole (dopo_alba(min), dopo_tramonto(min), buio(min), giorno(min), minuti_alba/tramonto), eventi
  quando() (= appena(), nome preferito dall'utente)/ogni()/cambiato() con stato per punto del codice (__COUNTER__; azzerati quando l'ora diventa valida).
  Nome sconosciuto → avviso sulla pagina (una volta).
- Protezione: `enableLoopWDT()` (5 s) + contatore dei riavvii per crash/watchdog in RTC_NOINIT: 3 di fila → automazioni
  disattivate (banner sulla pagina, `casa` in console) finché non si carica un firmware nuovo; azzerato dopo 2 min OK.
- **Pausa** (2026-12-10, chiesta dall'utente: in Generali "Automazioni: attive" sembrava un interruttore che non
  c'era): `autoPausa()`/`autoInPausa()` in auto_engine.cpp, NVS "auto"/"pausa"; ferma automazioni() **e** lo script
  della pagina (serviceTimers continua: gli accendi_per() partiti finiscono); alla ripresa quando()/cambiato() ripartono
  da capo (niente scatti per ciò che è cambiato in pausa); notify + evento avviso. WebSocket `auto_pausa {on}`, stato in
  `script.pausa`. Pagina: Impostazioni → Generali → sezione **Automazioni** (Tutte: attive / in pausa / disattivate per
  crash; scritte nell'editor </>: attive / ferme alla riga N / non attive / nessuna; "Apri le automazioni", "Metti in pausa" /
  "Riprendi"), stesso pulsante nell'editor </>, banner "Automazioni in pausa. Riprendi", riassunto di Generali.
  La riga "Automazioni" in Casa è stata tolta. Provato con l'ESP rete simulata (it/en).
- Casa (`src/rete/casa.*`): posizione in NVS "casa" (label, lat, lon) scelta dalla pagina (Impostazioni → Generali → Casa: 107
  province con le coordinate del capoluogo, o lat/lon precise); NTP (pool.ntp.org, time.inrim.it) con TZ
  CET-1CEST,M3.5.0,M10.5.0/3; alba/tramonto con l'algoritmo dell'Almanac for Computers (zenit 90,833°), verificato con una
  città del nord Italia (25/11: 07:25 / 16:41). WebSocket: comando `casa`, evento `casa` (anche nello snapshot, con `auto`).
- **Automazioni dalla pagina (2026-11-27, provate sull'ESP rete)**: C interpretato con PicoC v2.3.2 (BSD-3) in
  `lib/picoc` (modifiche `#ifdef ENH_HOST`: solo ctype/math/stdbool/string, limite di istruzioni per giro
  `PicocStepBudget`, divisione intera per zero → errore, build -std=gnu11; vedi lib/picoc/README.it.md). Strato in
  `lib/picoc/src/platform_enh.c` (stesse funzioni di auto_api.h + isnan; parametri facoltativi letti dallo stack come la
  printf di PicoC; quando/ogni/cambiato per riga+colonna; errori in italiano con la riga; checkCalls: ogni nome seguito
  da "(" deve esistere anche se la riga non viene eseguita), ponte C↔C++ `enh_bridge.h` / auto_engine.cpp.
  `src/rete/auto_script.*`: script in LittleFS /automazioni.c (conservato durante otafs: web.cpp lo tiene da parte e lo
  riscrive), tick 10 Hz insieme ad automazioni(), errore in esecuzione → script fermato + avviso. Stack di loop() 32 KB.
  HTTP `GET /auto`, `POST /auto?azione=verifica|salva` (verifica = interprete separato a secco); evento `script`.
  Pagina: pulsante </> in alto, editor con numeri di riga, Verifica / Salva e attiva (Ctrl+S) / Annulla, aiuto.
  Prova sul PC (picotest): un giro ~24 µs, memoria fissa ~11 KB dopo il primo caricamento.

### Telecamera (fase 6, seconda parte) — passo 1: telecamera da sola
- Hardware: ESP32-CAM AI-Thinker (PSRAM 4 MB, OV3660, microSD 1 bit per lasciare libero il flash GPIO4), ambiente
  `camera` (board esp32cam, partizioni min_spiffs.csv per l'OTA). Interna. Funzioni scelte: diretta "quasi video",
  foto periodiche su microSD con intervallo configurabile, archivio sfogliabile (raffiche su evento: più avanti).
- `src/camera/`: camera.h (descrizione), foto.cpp (camera inizializzata a UXGA per poter scegliere qualsiasi risoluzione,
  mutex sulle foto, task archivio: /AAAAMMGG/HH/HHMMSS.jpg allineate all'intervallo, pulizia per giorni e sotto il 10%
  libero), http.cpp (esp_http_server: porta 80 pagina/foto/API/archivio/OTA con CORS; porta 81 /stream MJPEG, uno
  spettatore, max 10 min), main.cpp (WiFi da NVS "cam", rete di configurazione "ESP-NOW-Home-Cam" con la sua password casuale come
  l'ESP rete, NTP, mDNS esp-now-home-cam.local), pagina.h (pagina di prova e scelta del WiFi).
- Chiave d'accesso camKey (vuota = libera): la imposterà l'ESP rete all'abbinamento (passo 2).
- OTA: `pio run -e camera -t ota` → POST /api/ota (controlla chip ESP32 e carta d'identità "camera"); host in
  custom_cam_host / ENH_CAM_HOST.
- Log su microSD (2026-12-05, proposto dall'utente dopo che la Telecamera Sala è rimasta ore sulla rete di
  configurazione): ogni 2 s le righe nuove del log in `/log.txt` con data e ora (o "+Ns" senza ora); oltre 1 MB →
  `/log-vecchio.txt`. Lettura: `/api/log?sd=1` (`?sd=vecchio`). All'avvio "Motivo dell'avvio". WiFi: tentativo ogni
  2 min con disconnect() prima di begin(); senza WiFi di casa da 15 min e nessuno sulla rete di configurazione → riavvio.
- **Copia di riserva delle impostazioni** (2026-12-05, chiesta dall'utente dopo la NVS persa): WiFi, chiave, cfg, mov e
  password della rete di configurazione nella partizione `spiffs` (non usata dalla telecamera), due settori da 4 KB a
  turno con seq + CRC32, scritta solo se cambia (configSave, wifiSalva, avvio). All'avvio, se nella NVS manca la WiFi,
  la NVS viene ricostruita dalla copia ("ATTENZIONE: impostazioni perse, ripristinate..."). Non sulla microSD: chi la
  sfila leggerebbe la password WiFi. cfg/mov ripristinati solo se la loro dimensione non è cambiata. Copia creata sulla
  Telecamera Sala; il ripristino vero (NVS cancellata con esptool) non è ancora stato provato (l'utente si fida).
- **Regolazioni dell'immagine** (2026-12-07, chieste dall'utente: lo specchio oltre al ribaltamento, poi "tutte le
  regolazioni possibili"): sezione Regolazioni sulla pagina della telecamera, con anteprima accanto (ogni 3 s, solo se
  visibile). `capovolta` ora = solo vflip, nuovo `specchiata` = hmirror (prima capovolta = vflip + hmirror, 180°).
  CamConfig da 8 a 60 byte: `cfgCarica()` legge anche il formato vecchio (CAMCFG_V1, specchiata = capovolta), da NVS e
  copia di riserva. 22 regolazioni (enum Reg: luminosità, contrasto, saturazione, nitidezza, rumore, effetto, AWB,
  guadagno AWB, modo WB, AEC, AEC2/DSP, livello AE, esposizione a mano, AGC, guadagno a mano, guadagno massimo, BPC,
  WPC, gamma, lente, DCW, barre di prova); `regMask` = scelte dall'utente, le altre restano ai valori del driver (sulla
  OV3660 nitidezza e guadagno massimo predefiniti non sono 0). Limiti per sensore in `camRegLimiti()` (dai driver
  esp32-camera: OV3660/OV5640 luminosità/contrasto ±3, saturazione ±4, livello AE ±5, guadagno 0-64, nitidezza e rumore
  sì, guadagno massimo no; OV2640 ±2, guadagno 0-30, guadagno massimo 2×-128×). Esposizione/guadagno a mano applicati
  solo con l'automatico spento. API `/api/config?reg=<nome>&v=<valore>`, `reg=predefinite` (regMask = 0 + camera
  riavviata), `specchiata=`; `/api/stato` → `reg` {nome: [valore attuale da s->status, min, max, scelta]}. Compilato
  (camera, camera_s3, citofono) e pagina provata con una telecamera simulata; da provare sulla telecamera vera.
  Caricato sulla Telecamera Sala il 2026-12-07 (impostazioni vecchie convertite: OK). Poi (stesso giorno, chiesto
  dall'utente) impostazioni in una finestra come sull'ESP rete: tasto ⚙ → Generali / Regolazioni / Movimento (dai 700 px
  elenco a sinistra, sul telefono elenco → gruppo → ‹, anche il tasto indietro), riassunto sotto ogni nome
  (renderSum); sulla pagina restano diretta e archivio. Foto della zona e anteprima delle regolazioni solo quando si vedono.
- **Cancellazione di registrazioni e log** (2026-12-09, chiesta dall'utente; compilata, pagina provata con una
  telecamera simulata e il filtro del log sul PC; "oggi" provato dall'utente sulla Telecamera Sala il 2026-12-09: OK): pagina della telecamera → ⚙ → Generali
  → "Cancella i dati", periodo come nei browser (ultima ora = adesso − 1 h, oggi = da mezzanotte, ultima settimana =
  adesso − 7 giorni, tutto) e due caselle (foto e raffiche, log), conferma con un secondo tocco.
  `GET /api/cancella?periodo=ora|oggi|settimana|tutto&foto=&log=` (409 senza microSD, senza ora per i periodi
  relativi, o se ce n'è già una); avanzamento in `/api/stato` → `cancella {attiva, file, fatta}`. La fa il task
  dell'archivio (nessuna corsa con foto, raffiche e log), ~80 ms per giro, senza salvare foto intanto: coda di
  cartelle delle ore (file HHMMSS dal limite in poi) e delle raffiche (intere, se iniziate dal limite in poi),
  cartelle tolte quando restano vuote. Log: `/log.txt` e `/log-vecchio.txt` riscritti senza le righe dal limite in poi
  (le righe "+Ns" seguono la prima riga datata dopo di loro; quelle in fondo si tolgono); "tutto" li cancella. Gli
  eventi dell'ESP rete hanno il loro pulsante (vedi "Storico su microSD").
- **Stato della microSD** (2026-12-09, chiesto dall'utente: come lo Storico dell'ESP rete): pagina della telecamera
  → ⚙ → Generali → sezione "microSD" (tipo, % piena con barra, rossa dal 90 %, usati/liberi, giorni in archivio e da
  quando, KB di log, la regola del 10 %) e "microSD piena al N %" nel riassunto di Generali. `/api/stato` → `sd` +
  `tipo, giorni, dal, logKb, minLibero` (`sdInfoJson()` in foto.cpp, readdir della radice + stat dei log). **Anche
  nelle info del dispositivo** (richiesta dell'utente: raggiungibile ovunque): lo stesso oggetto `sd` in ogni
  `dev_hb` (60 s, il primo 3 s dopo il collegamento) → NodeRt sdStato/sdMb/sdUsataMb/sdGiorni/sdDal/sdLogKb/sdTipo/
  sdErr → nodeJson `sd {ok, mb, usata, giorni, dal, logKb, tipo | errore}` → riga "microSD" in Modifica della pagina
  (`sdTesto`) e nel dettaglio del pannello C++ (`Nodo.sd`). Provato con telecamera/ESP rete simulati (it/en) e sulla
  Telecamera Sala attraverso l'ESP rete.
- **Monitor seriale delle telecamere** (2026-12-09): dopo un caricamento via USB il terminale mostrava solo NUL anche
  ricollegando il cavo, finché non si premeva RST (probabilmente DTR/RTS impostati all'apertura del monitor tengono la scheda in
  reset; da confermare). `monitor_dtr = 0` / `monitor_rts = 0` negli ambienti camera, camera_s3, citofono, camera_test.
- **Elenchi dell'archivio veloci** (2026-12-09, chiesto dall'utente): `openNextFile()` di Arduino apre ogni file
  (fopen + fstat) solo per elencarlo: ~7 ms a foto, i movimenti di un giorno con ~7000 foto chiedevano ~50 s e il
  server HTTP intanto non rispondeva (errori httpd_accept_conn). Ora `elenca()`/`contaFoto()` usano opendir/readdir
  su /sdcard (d_type per le cartelle): ~0,9 s. In più i conteggi delle ore finite e delle raffiche finite
  (inizio + MOV_RAFFICA_MAX_S, in camera.h) da almeno 1 min si ricordano in RAM (ultimi 4 giorni chiesti, mutex con
  il task dell'archivio, solo con l'ora valida): ~0,05 s. Dimenticati al montaggio della microSD, alla pulizia di un
  giorno e durante/alla fine di una cancellazione (contiGen: un conteggio iniziato prima non si salva). Misurato sulla
  Telecamera Sala: conteggi identici a prima.
- **microSD controllata** (2026-12-05): sdMonta() = montaggio + prova di scrittura e rilettura di 512 byte; se non è
  pronta si riprova ogni 30 s (infilata dopo l'avvio). Causa in `/api/stato` sd.errore e sulla pagina: "nessuna
  scheda (o non risponde)" (card_init/0x107), "non formattata FAT32" (mount), "non scrive (rovinata o protetta)",
  "errori di scrittura" (3 foto fallite di fila → smontata). I messaggi dei driver durante il tentativo non vanno
  nel log (logSdCattura in main.cpp) ma servono a capire la causa; nel log una riga solo quando la causa cambia.
- **2026-11-27: telecamera definitiva = ESP32-S3-CAM N16R8** (16 MB flash, 8 MB PSRAM AP_3v3, OV3660, CH343 sulla
  presa COM, auto-reset non funziona: BOOT+RST per il primo caricamento). Ambiente `camera_s3` (-DCAM_BOARD_S3,
  qio_opi, default_16MB, after_reset watchdog). Pin (schema Freenove ESP32-S3 WROOM CAM, confermato dal pinout
  dell'utente): XCLK 15, SIOD 4, SIOC 5, Y9..Y2 16,17,18,12,10,8,9,11, VSYNC 6, HREF 7, PCLK 13, PWDN/RESET -1;
  microSD CLK 39 CMD 38 D0 40. **Niente LED flash**: il pulsante Flash accende in bianco il LED RGB SK6812 su GPIO48; LED "IO2" su GPIO2 (spenti all'avvio).
  WiFi -37 dBm, camera e microSD OK (IP in CLAUDE.local.md). /api/pin?n=&v= per provare i pin liberi.
- Passo 2 (2026-11-27, provato dall'utente: abbinamento "Test_Telecamera" stanza SALA, scheda, diretta, archivio,
  HMI; tutto OK. Dopo un aggiornamento della pagina va ricaricata nel browser): NODE_CAMERA = 5 ("telecamera"), dispositivo
  WiFi. `src/camera/enh.cpp`: task con WiFiClient, ws://esp-now-home.local/ws (mDNS), dev_hello {mac,type 5,key} ogni
  5 s finché non abbinata, dev_status → salva la chiave (camKey = chiave d'accesso a foto/diretta/archivio), dev_hb 60 s,
  CMD_UNPAIR → dimentica la chiave. ESP rete: i comandi dev_* sono accettati anche senza PIN; accesso con PIN (HMI) o con
  la chiave del registro (generata a caso all'abbinamento anche per i dispositivi WiFi, inviata in dev_status);
  senza nessuno dei due il dispositivo è solo candidato. nodeJson: ip (remoteIP del WebSocket) e camKey (solo a chi ha il
  PIN). Pagina: scheda con anteprima (aggiornata ogni 15 s), finestra con diretta (:81/stream), flash, link
  "Archivio e impostazioni" alla pagina della telecamera con ?k=. HMI: telecamere ESP negli slot ("ESP · nome",
  entità enh:<id>/c, URL calcolato all'apertura con hmi_slots::cam_url_of). Verificato: telecamera collegata all'ESP
  rete e trovata nella ricerca. LED IO2 acceso solo durante la scrittura sulla microSD.
- **Movimento (2026-11-27)**: scelta dell'utente: niente PIR né finecorsa, solo **confronto tra le foto senza AI**
  (`src/camera/movimento.cpp`, nel task dell'archivio). Ogni 500 ms JPEG decodificata a 1/8 con esp_jpeg (RGB888) →
  griglia 40×30 in grigi → confronto con lo sfondo (aggiornato 1/8 celle ferme, 1/64 cambiate), tolta la variazione
  media di luminosità; variazione media > 35 = cambio di luce (sfondo rifatto, nessun allarme). Movimento = % celle
  cambiate nella zona sopra la soglia (sensibilità 1-10) per 2 controlli di fila. Zona = griglia 8×6 (bit) disegnata
  sulla pagina della telecamera. Raffica in /AAAAMMGG/EV/HHMMSS/NNN.jpg (1-2 foto/s, fino a durata s dopo l'ultimo
  movimento, max 5 min), cancellata con il giorno. Impostazioni in NVS "mov" (MovConfig); API /api/movimento,
  /api/eventi, /api/evento, /api/config?mov&sens&durata&fps&zona. ESP rete: dev_state {"motion":1|0|-1} →
  hasBin/active della telecamera, `movimento("nome")` vale anche per le telecamere, scheda con Movimento/Nessun
  movimento. Misurato: ~110 ms per analisi a 1024×768. tools/ota.py prende IP e chiave della telecamera dall'ESP rete
  (/ota/devices con il PIN). Da provare dall'utente: taratura della sensibilità, raffica, automazione.

### Alexa in locale (2026-11-27)
- `src/rete/alexa.*`: l'ESP rete emula un bridge Philips Hue (come Espalexa): SSDP su 239.255.255.250:1900,
  /description.xml e /api/<utente>/lights[/<id>[/state]] sulla porta 80 (handler AsyncWebHandler). Ogni canale di relè
  visibile = luce "Dimmable light" (id Hue = id nodo × 10 + canale, uniqueid dal MAC del nodo), solo on/off; i comandi
  passano dal task di loop (coda). Corpo PUT JSON o "modulo web" (il server lo mette nel parametro "body").
- Protezione: spenta di serie (NVS "alexa"); solo gli IP autorizzati, aggiunti quando fanno una richiesta durante la
  finestra "Collega un Echo" (5 min, chiudibile con "Basta così"); max 8, "Dimentica" dalla pagina; gli altri: 403.
- Node.opts (era spare[0]): OPT_NO_ALEXA nasconde un relè (casella "Visibile su Alexa" in Modifica).
- WebSocket: alexa {on}, alexa_link, alexa_link_stop, alexa_forget {ip}, alexa_dev {id, visible}; evento `alexa`.
- Provata dal PC: SSDP, description, elenco luci, on/off (JSON e modulo), 403 per i non autorizzati.
  **Provata dall'utente con il suo Echo il 2026-11-27: tutto OK** (ricerca e comandi vocali).

### MQTT (2026-12-01, richiesto dall'utente per attirare utenti; l'utente non ha un broker: provato da Claude)
- `src/rete/mqtt.*`, solo sull'ESP rete (nodi, radio, telecamere invariati). **Spento di serie**: nessun collegamento,
  nessun lavoro. esp-mqtt del framework (MQTT 3.1.1 su TCP, senza TLS); +110 KB di flash (1,53 su 6,55 MB).
- Impostazioni in NVS "mqtt" (on, host, port, user, pass, prefix "enh", disc); pagina Impostazioni → Collegamenti → MQTT (la
  password non torna mai alla pagina: `hasPass`); comando/evento WebSocket `mqtt` (anche nello snapshot); console `mqtt`.
- Argomenti: `P/status` (testamento, conservato), `P/<id>/state` JSON conservato (fatto in mqtt.cpp, NON nodeJson:
  niente camKey), `P/<id>/avail`, `P/<id>/set/relay<N>|position|cover|mode|setpoint`, `P/bridge/state` ogni 60 s
  (temperatura del chip, ventola). I comandi passano dal task del client a loop() con una coda (come il WebSocket).
  Pubblicazioni: coda di copie in PSRAM + task `mqttTx` con esp_mqtt_client_publish (esp_mqtt_client_enqueue ne
  mandava ~1 al secondo: il task del client ne spedisce uno per giro); txMutex attorno a destroy. Un dispositivo per
  mqttPoll, finché in coda ci sono ≤ 16 messaggi.
- Discovery di HA (per componente, chiavi abbreviate, argomenti completi): switch per canale dei relè, cover (motore),
  climate (termostato: modi off + heat o cool, soglia, azione), sensori per MeasKind (measKinds persistente: le entità
  non spariscono dopo un riavvio), tensione + batteria scarica, binary_sensor movimento/porta, RSSI (disattivato di
  serie), dispositivo "ESP-NOW Home" (temperatura del chip, ventola). unique_id = enh_<MAC>_<oggetto>; disponibilità =
  P/status E P/<id>/avail. Ripubblicata quando cambia la firma (nome, stanza, tipo, canali, misure, cool, prefisso), a
  `homeassistant/status` = online e a ogni collegamento; un dispositivo rimosso cancella config e argomenti conservati.
- Provato il 2026-12-01 con l'ESP rete vera e un broker amqtt sul PC: collegamento, discovery dei 7 dispositivi in
  < 1 s, un relè WiFi simulato comandato via MQTT (ON/OFF/TOGGLE, stato di ritorno in 30-135 ms), rinomina, riavvio
  di HA, rimozione, broker spento (pagina normale, "broker non raggiungibile", ricollegamento da solo). Tutti i
  messaggi di discovery (quelli veri + quelli di sensori/batteria/contatto ricostruiti dal codice) validati con gli
  schemi e il motore dei template di Home Assistant 2026.11.3: 31/31 OK, nessuna chiave scartata. Non ancora provato
  con un Home Assistant vero.
- Trovato durante le prove (c'era già): togliere un dispositivo WiFi (relè dell'HMI, telecamera) richiedeva due
  "Rimuovi", perché wifiDevSendCmd azzerava l'id al CMD_UNPAIR e il dev_result veniva scartato. Ora l'id si azzera
  dopo la risposta.

### Bot Telegram (2026-12-08, richiesto dall'utente per le notifiche fuori casa; provato il 2026-12-08 con il bot dell'utente: collegamento, comandi, prova)
- `src/rete/telegram.*`, solo sull'ESP rete, **spento di serie**. È l'ESP rete che chiama api.telegram.org (HTTPS,
  bundle dei certificati): non entra niente, nessuna porta, nessuna VPN. Task "telegram" (core 0, 10 KB) con **una
  sola connessione persistente** (mbedTLS usa RAM interna): getMe → nome del bot, setMyCommands, poi un giro che manda
  la coda (sendMessage JSON, sendPhoto multipart con `/foto.jpg?k=` della telecamera) e chiede getUpdates (attesa 2 s,
  limit 3, solo "message"); code di copie in PSRAM da e verso loop(). Errori 401 (token sbagliato) / 409 (un altro
  getUpdates sullo stesso token) mostrati nella pagina.
- **Una connessione HTTPS alla volta** (`src/rete/tls_turno.*`, trovato il 2026-12-08: con Telegram collegato
  restavano ~35 KB di RAM interna e i calendari iCloud fallivano con ESP_ERR_HTTP_CONNECT): meteo e calendari prendono
  il turno (`tlsPrendi(30 s)` / `tlsLascia`), Telegram lo tiene finché la sua connessione è aperta e la chiude appena
  `tlsQualcunoAspetta()`, poi la riapre (notifiche in ritardo di ~2 s al più). Un nuovo client HTTPS deve usarlo.
  **mbedTLS in PSRAM** (2026-12-10, segnalato dall'utente: calendari "non più raggiungibili"): le librerie Arduino hanno
  `CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`; con HA, audio e il resto restavano ~42 KB interni frammentati e dopo il primo
  giro nessuna connessione HTTPS riusciva più (meteo, iCloud e Telegram fermi per 9 ore, ESP_ERR_HTTP_CONNECT).
  `tlsTurnoBegin()` chiama `mbedtls_platform_set_calloc_free()` con un calloc in PSRAM (interna solo se manca),
  senza ricompilare le librerie. `tlsErrore()` dice il perché (DNS, connessione, timeout, memoria TLS, TLS -0x...),
  tradotto nella pagina da `trRete()`; `wifi.heapMax` = blocco interno libero più grande.
- Impostazioni in NVS "tg" (on, token, notif, chats); il token non torna mai alla pagina (`hasToken`). Chat: max 4,
  autorizzate solo con "Collega una chat" (finestra di 5 min) + `/start`; le altre ricevono un rifiuto.
- Notifiche (bit TgNotifica, di serie 31 = citofono, avvisi, errori, batteria, avvio; poi offline/online, movimento,
  porte): da scriviEvento di storico.cpp (funziona anche senza microSD) e da wifiDevRing di core.cpp (foto del
  citofono, testo se la foto non arriva). Comandi da loop(): /stato, /accendi, /spegni (canale del relè "nome 2",
  termostato auto/spento), /apri, /chiudi (motore), /foto, /aiuto; nomi esatti o parte unica.
- WebSocket `telegram {on, token?, notif}`, `telegram_link`, `telegram_link_stop`, `telegram_forget {chat}`,
  `telegram_test`; evento `telegram` {on, hasToken, notif, bot, errore, chats[{id,nome}], link, inviati, ricevuti,
  persi} (anche nello snapshot). Pagina: Impostazioni → Collegamenti → Telegram (provata con l'ESP rete simulata,
  it/en, senza errori JS). Manuale cap. 15.

### Dispositivi di Home Assistant in ESP-NOW Home (2026-12-09, chiesto dall'utente: il contrario di MQTT; provato dall'utente lo stesso giorno con 2 interruttori veri)
- `src/rete/ha.*`, solo sull'ESP rete, **spento di serie**. Scelta dell'utente: l'**API WebSocket** di Home Assistant
  (`ws://<host>:8123/api/websocket`, token a lunga durata), niente broker. Task "ha" (core 0, 8 KB) con socket lwIP
  bloccante (SO_RCVTIMEO 100 ms), client RFC 6455 minimo, `auth` → `subscribe_entities` con `entity_ids` (solo quelle
  scelte; eventi compressi a/c/r) → `call_service` (turn_on/turn_off/toggle del dominio dell'entità), `ping` di HA
  ogni 30 s, 75 s di silenzio = ricollegamento, nuovo tentativo ogni 10 s, token rifiutato: 60 s. Code di copie in
  PSRAM da/verso loop() come Telegram; JSON letto con un allocatore ArduinoJson in PSRAM. Host: IP, `.local`
  (MDNS.queryHost) o nome DNS.
- **Elenco delle entità** per la pagina: `get_states` (un messaggio grande, fino a 3 MB in PSRAM; funziona con l'HA
  dell'utente) letto con un filtro ArduinoJson (entity_id, state, friendly_name, unità, device_class), tenute
  solo quelle utilizzabili (max 2000, `Voce` in PSRAM), mandato solo al client che lo chiede (`ha_elenco`). La
  risposta si riconosce dal prefisso `{"id":N,` prima di leggerla.
- **Dispositivi = nodi del registro** con `caps = CAP_WIFI | CAP_HA` (0x10, protocol.h), MAC locale casuale 02:48:xx
  (cartella dello storico), confermati subito (`nodeAddVirtual()` in core.cpp), opts OPT_NO_ALEXA | OPT_NO_MQTT (su
  MQTT mai: pagina e pannello nascondono l'interruttore, mqtt_dev rifiutato; Alexa si può accendere). Così pagina,
  pannello, automazioni per nome, storico e Telegram funzionano senza modifiche. Corrispondenze (NVS "ha" chiave
  "ent", blob di `EntSalvata` {nodo, NodeType, MeasKind, unità, entity_id ≤ 79}, max 48) oltre a on/host/port/token
  (il token non torna mai alla pagina: hasToken). switch/light/input_boolean/fan → NODE_RELAY a 1 canale (RelayState
  con wifiDevState); binary_sensor motion/occupancy/presence/moving/vibration → NODE_PIR, gli altri → NODE_CONTACT
  (`wifiDevBinary`); sensor di temperatura (°F convertiti)/umidità/pressione (hPa, mbar, kPa, Pa, inHg, mmHg)/
  illuminance/carbon_dioxide → NODE_SENSORS con CHIP_HA ("Home Assistant"); più entità sensore possono stare nello
  stesso nodo (`to`), una seconda temperatura diventa M_TEMP2.
- core.cpp: sendCmd → `haComando()` per CAP_HA; CMD_GET/CMD_UNPAIR/non previsti con risposta locale da haPoll
  (`rispostaLocale`, non rientrante dentro sendCmd); esito di call_service → wifiDevResult, 10 s senza risposta →
  `wifiDevNoAck`, errore di HA → notify "X: Home Assistant dice ...". Online finché l'entità è disponibile (touch ogni
  60 s); HA non raggiungibile → tutti i nodi HA offline con `wifiDevGone(i, false)` (nessun evento nello storico per
  dispositivo) + un solo avviso. haPoll toglie le corrispondenze dei nodi non più nel registro (Rimuovi, ripristino).
- WebSocket `ha {on, host, port, token?}`, `ha_elenco`, `ha_aggiungi {entity, name, room, to}`, `ha_togli {entity}`;
  evento `ha` {on, host, port, hasToken, stato spento/collego/collegato/errore, errore, versione, entita, max} (anche
  nello snapshot); JSON del nodo `ha: [entity_id]`, senza `powerOn`/`mqtt`.
- Pagina: Impostazioni → Collegamenti → Home Assistant (modulo, entità in uso con Togli, finestra "Aggiungi da Home
  Assistant" con ricerca, al massimo 60 righe mostrate, "Insieme a" per i sensori); card "Online · Home Assistant",
  Modifica senza blackout/MQTT, info con le entità. Pannello C++: `Nodo.entitaHa`, dettaglio senza
  accensione/MQTT, riga "Entità" (caricato il 2026-12-09). tools/screenshot.py lo simula (ha spento nello snapshot,
  ha_elenco/ha_aggiungi/ha_togli).
- Provato: pagina con l'ESP rete simulato (it/en, nessun errore); l'HA finto sul PC non era raggiungibile (ufw sul PC,
  niente sudo); poi l'utente ha configurato il suo HA (2026.12.1) e aggiunto 2 interruttori: collegato, stati online.
  Manuale cap. 15.

### Dispositivi Tuya / Smart Life, in locale (2026-12-28/29, chiesto dall'utente per spegnere Home Assistant; provato con 4 dispositivi veri e l'accesso con il QR)
- `src/rete/tuya.*`: protocollo locale Tuya 3.3 (55AA, AES-ECB, CRC32), 3.4 (55AA, chiave di sessione, HMAC-SHA256)
  e 3.5 (6699, AES-GCM), da tinytuya (MIT); cifratura con PSA (mbedtls 4 non ha gli header vecchi). Task "tuya" (core
  0): un collegamento TCP 6668 non bloccante per dispositivo, battito 10 s, annunci UDP 6666/6667 (chiave
  md5("yGAdlopoPVldABfn")) per seguire i cambi di IP ed elencare ogni dispositivo visto (`tuyaVisto`). Code da/per
  loop(). NVS "tuya"/"disp" = TySalvato impacchettato (id, chiave locale, ip, ver 33/34/35, dp dell'interruttore,
  nodi, fino a 6 MisTuya {dp, MeasKind, e}: valore Tuya × 10^e = unità di MeasKind). Ogni dispositivo = nodo relè e/o
  nodo sensori "<nome> misure", `CAP_WIFI | CAP_TUYA` (0x40, lo 0x20 resta libero), Alexa/MQTT spenti
  di serie, CHIP_TUYA; OTA e controllo versioni li saltano. Un dispositivo accetta UN collegamento locale: una prova
  dal PC o LocalTuya lo rubano (dopo un riavvio dell'ESP il dispositivo può tenere il socket vecchio 1-2 min).
- Chiavi senza PC (`tuyacloud.cpp`): l'accesso con il QR di Home Assistant (client HA_3y9q4ak7g4ephrvke, schema
  haauthorize, tuya-device-sharing-sdk MIT). User Code → token del QR (apigw.iotbing.com) → attesa → access/refresh
  token + endpoint → richieste firmate (rid uuid4, hk = md5hex(rid+refresh), segreto = hmac_sha256(rid, hk) hex[:16],
  parametri ?encdata= GCM, X-sign HMAC) per case, dispositivi (local_key) e /status (dpId; alcune voci non l'hanno:
  Smart IR). Il QR lo disegna l'ESP (qrcode di espressif → righe esadecimali "qrm" per la pagina; il pannello usa
  lv_qrcode con il testo). Token cancellati dopo lo scaricamento; dispositivi trovati con le chiavi solo in PSRAM;
  `tuya_aggiungi {id,name,room}` senza chiave la prende da lì. WebSocket `tuya_qr {uc}`, `tuya_qr_ferma`; "cloud"
  dentro il JSON tuya. User Code in NVS "uc".
- Pagina: Impostazioni → Collegamenti → Tuya (User Code, QR, elenco dei trovati con Aggiungi; il file di
  tools/tuya_chiavi.py si accetta ancora). Pannello C++: Collegamenti → "Aggiungi dispositivi Tuya" (PIN, tastiera, QR,
  tocco → nome, stanza), `src/hmi/tuya.cpp`.
- Non usabili in locale: Smart IR (nessun dp), telecamere, dispositivi a batteria. Energia (add_ele, incrementale)
  non ancora gestita.

### Ordine di stanze e dispositivi (2026-12-09, chiesto dall'utente: erano in ordine alfabetico, sembravano a caso)
- `src/rete/ordine.*`: NVS "ordine": `disp` (id int16 in ordine: > 0 registro, < 0 telecamere di altri sistemi) e
  `stanze` (nomi separati da "\n", max 32). WebSocket `ordine {disp?, stanze?}` (mandati separati: i comandi sono al
  massimo 400 byte), evento `ordine` (anche nello snapshot). Non nell'elenco = dopo, in ordine alfabetico; "senza
  stanza" ultima.
- Pagina: pulsante ⇅ nel titolo di ogni stanza → `#ordDlg` con ▲ ▼ (dispositivi di quella stanza; "Ordine delle
  stanze" passa alle stanze); ogni spostamento manda l'ordine di tutti i dispositivi (stanze nel loro ordine, questa
  con quello nuovo). `cmpDisp` / `cmpStanze` in renderRooms. Pannello C++: `ordineDisp()` / `ordineStanza()` in
  rete.cpp, usati da costruisciLista; si cambia anche dal pannello (`src/hmi/ordine.cpp`, Impostazioni → Schermo →
  Riordina: stanze con ▲ ▼, tocco = i suoi dispositivi; stesso comando `ordine`, mostrato subito con `ordineLocale`;
  le telecamere di altri sistemi, che il pannello non conosce, restano dopo il dispositivo che le precedeva). Pannelli ESPHome: slot scelti a
  mano, invariati.
- Provato con l'ESP rete simulato (it/en); caricato su ESP rete e pannello C++ il 2026-12-09.

### Gruppi: più dispositivi in una scheda sola (2026-12-20, chiesto dall'utente: un teleruttore di HA = 11 schede)
- `src/rete/gruppi.*`: NVS "gruppi" (max 12; per componente: id, in vista, etichetta di 23 caratteri). I nodi restano
  quelli di prima: cambia solo la vista. WebSocket `gruppo` a pezzi (400 byte per comando, si salva con `fine`),
  `gruppo_del`, evento `gruppi` (anche nello snapshot). Solo relè, sensori, PIR e contatti.
- Pagina: ⋯ → "Unisci in una scheda sola…"; propone le entità di HA con le stesse prime parole (almeno 2) e stanza,
  etichetta = il resto del nome. Estesa o no: localStorage "gruppi" (per browser). Un allarme si vede sempre.
- Binary_sensor di HA: la device_class arriva con l'iscrizione → JSON `bin` "allarme" (OK / Allarme) o "stato" (Attivo /
  Non attivo) al posto di Aperto / Chiuso; storico e Telegram dicono ancora aperto / chiuso.
- Pannello C++: `gruppo.cpp` (tessera che apre la schermata, mai un comando dal tocco sulla home), `voci()` in rete.cpp
  = dispositivi e gruppi in ordine, usata da home e Riordina. I gruppi si creano solo dalla pagina.
- **Consumi da Home Assistant** (stesso giorno, visto dall'utente: un teleruttore Tuya senza W e kWh): `classifica()` in
  ha.cpp scartava le unità non conosciute. Nuove MeasKind M_POWER (W × 10), M_ENERGY (Wh), M_CURRENT (mA), M_VOLTAGE
  (V × 10), chiavi power/energy/current/voltage; automazioni potenza(), energia(), corrente(), tensione() (anche PicoC);
  storico, pannello C++, Telegram, MQTT. BIT_BATT = M_COUNT, OB_BATT = 24 (MeasKind al massimo 15: maschere uint16).
- **Conferma dei relè** (stesso giorno, chiesta dall'utente): OPT_CONFERMA 0x08 in Node.opts, WebSocket `conferma_dev
  {id, on}`, JSON `conferma`; secondo tocco entro 4 s su pagina (`domanda`) e pannello C++ (`attesaConferma`), non nei
  pannelli ESPHome né per automazioni, Alexa, Telegram, MQTT.
- Stesso giorno: "Aggiungi da Home Assistant" ad altezza fissa (la ricerca non si sposta all'arrivo dell'elenco); campo
  Stanza con una `<select>` vera sopra la freccia (`.stanza`) al posto del datalist.

### Quanti dispositivi (2026-12-02, richiesto dall'utente: il più possibile, per non toccare più il software)
- **Per dispositivo** (2026-12-08, chiesto dall'utente: ogni integrazione configurata attivabile per dispositivo):
  OPT_NO_MQTT = 0x02 in Node.opts (nodeSetMqtt, WebSocket `mqtt_dev {id, visible}`, JSON `mqtt`): un dispositivo
  nascosto ha configurazioni e stato/avail conservati cancellati, i comandi MQTT per lui sono ignorati. Pagina:
  "Visibile su MQTT" in Modifica (solo con MQTT acceso); HMI: interruttore nella pagina di dettaglio.
- **60 dispositivi** (`MAX_PEERS`; erano 20), **8 dispositivi WiFi** collegati insieme (`MAX_WIFI_DEVS`; erano 4), **12
  WebSocket** (`MAX_WS_CLIENTS`; erano 8: lwIP regge 16 collegamenti TCP in tutto), 16 browser ricordati (`MAX_SESSIONS`;
  erano 8). `ESPNOW_PEERS` = 20 resta (limite di ESP-NOW: la radio scambia le schede registrate).
- Registro in NVS a blocchi di 20 ("nodes", "nodes1", "nodes2"): il primo è identico al vecchio registro (nessuna
  conversione), si scrivono solo i blocchi cambiati (CRC).
- Radio: 64 posti in comune per i messaggi in attesa (max 8 per nodo) invece di una coda per nodo (meno RAM di prima con
  20 nodi); al massimo 8 nodi con un comando in volo (esclusi nodi a batteria e OTA). Coda di invio UART dell'ESP rete
  250 in PSRAM (due radioSync() completi), radio 48. Coda dello storico 256, stato per nodo in PSRAM.
- Componente HMI: MAX_MESSAGE 64 KB (lo snapshot con 60 dispositivi si avvicina ai vecchi 32 KB): serve solo oltre ~45
  dispositivi, lo compila l'utente da ESPHome. I nodi non vanno aggiornati. Radio ed ESP rete si aggiornano insieme.
- Coda della radio provata sul PC. Caricato il 2026-12-02 (radio, ESP rete, pagina): i 7 dispositivi abbinati sono rimasti,
  relè sul C3 comandato (27-127 ms), un cambio di stanza conservato dopo un riavvio, 8 WebSocket in più insieme a HMI e telecamera: nessuno
  chiuso, heap libero ~123 KB. Non provabili: 60 nodi veri, i blocchi del registro dopo il primo; componente HMI non ancora ricompilato.

### Rete a maglia e qualità del collegamento (2026-12-08, richiesta dall'utente; da provare sull'hardware)
- Scelte dell'utente: un passaggio al massimo; **ripetono tutti i nodi a corrente** (relè, motore, termostato, sensori
  da USB, ESP-01S), spegnibile nodo per nodo; strada **automatica e forzabile** dalla pagina. La cifratura resta da
  capo a capo.
- `MSG_RELAY` (8) = `RelayHeader` {version, type, mac[6]} + un messaggio intero, inoltrato senza toccarlo
  (`RELAY_MAX_INNER` 242: `OTA_NODE_CHUNK` ora è 220 per tutti i nodi). Radio → ripetitore R (o broadcast): mac = nodo
  di destinazione, R lo manda senza involucro (solo se arriva dalla sua radio: niente catene). Nodo → R (o broadcast):
  mac = radio (FF.. = una radio qualsiasi, per gli HELLO di chi non è abbinato), R lo inoltra alla sua radio con mac =
  nodo di partenza. Il nodo di destinazione apre da sé un broadcast della radio indirizzato a lui. I nodi accettano i
  messaggi cifrati da qualunque MAC (chi li manda lo dice la chiave).
- Lato nodi `lib/protocol/maglia.h` (solo header, anche per l'ESP-01S): magliaRx (inoltra / apre), magliaInvia
  (diretto, tramite il ripetitore imparato o in broadcast), magliaRispondi (ACK per la strada da cui è arrivato il
  messaggio), magliaImpara (messaggio valido e nuovo dalla radio → strada), magliaPairOk (PAIR_OK diretto, oppure
  `PairOkRelayed` con il MAC della radio in fondo). STATE: 4 tentativi per la strada solita, poi 4 in broadcast; HELLO
  a turno diretto e incartato; passando da un ripetitore, uno STATE anche a ogni heartbeat (gli heartbeat non hanno
  ACK: altrimenti un ripetitore spento non si noterebbe). CMD_REPEATER (13) valore 0/1 in NVS "ripetitore" (ESP-01S:
  file LittleFS). A batteria: strada in RTC, non ripete. ESP-01S: peer limitati a 16, si toglie il più vecchio
  (limite dell'ESP8266: 20).
- Radio: per ogni peer `via1` (indice del ripetitore + 1, imparato da STATE/HEARTBEAT/ACK validi e nuovi), `forcedVia`
  (UPeerSet.via: 0 automatica, VIA_DIRECT, id); sendCurrent: tentativi 1-4 per la strada, 5-8 in broadcast incartati
  (non per i nodi che dormono); ACK allo STATE per la strada da cui è arrivato; tabella delle strade degli HELLO (8,
  diretta preferita se sentita negli ultimi 10 s) per il PAIR_OK. `U_LINK` (0x09) {id, via, lost} quando cambia la
  strada (anche dopo un U_PEER_SET con la stessa chiave, per un ESP rete riavviato) o quando i buchi nei seq (1-20,
  non il primo messaggio dopo U_PEER_SET) dicono messaggi persi. UHello + via, UPeerSet + via (lunghezze vecchie
  ancora accettate).
- ESP rete: `Node.route` (era spare[0]: 0 automatica, 0xFF diretta, posto nel registro + 1), `OPT_NO_REPEAT` 0x04; rt
  via, fw (heartbeat/HELLO; FW_VERSION = 3 = maglia), linkOk/linkTot (U_STATE/HB = arrivato, U_RESULT OK/NO_ACK,
  persi di U_LINK; dimezzati a 64). JSON `mesh` {via, viaName, route (0/-1/id), link %, repeater (solo nodi radio a
  corrente con fw ≥ 3)}, trovati con `via` (nome). WebSocket `route {id, via}`, `repeater {id, on}`. Tolto un
  ripetitore: le strade forzate che passavano da lui tornano automatiche.
- Pagina: Modifica → "Strada verso la radio", "Fa da ripetitore per gli altri", informazioni "Collegamento radio"
  (diretto / tramite X · N % dei messaggi arrivati); "· tramite X" nell'elenco dei trovati. Pannello: lo stesso nella
  pagina di dettaglio e in Aggiungi. Provato con l'ESP rete simulato (Playwright) e il simulatore del pannello sul PC;
  compila tutto.

### MAC della radio conservato e copia dei dispositivi sulla microSD (2026-12-08, dal branch cloud, adattati)
- Dal branch `claude/brave-mendel-cinb1i` l'utente ha tenuto i punti 2 e 3 (non "Identifica"). **MAC della radio**:
  l'ESP rete lo ricorda (NVS "rete"/"radiomac"); una radio diversa con nodi radio nel registro riceve `U_SET_MAC`
  (0x19, USetMac {mac, seqMin}): lo salva (NVS "radiocfg"/"mac", `linkBegin(mac)` → esp_wifi_set_mac) e si riavvia.
  Aggiunto (mancava nel branch): i **numeri di sequenza** della radio, altrimenti i nodi scartano la radio nuova come
  replay e il nonce si ripeterebbe: la radio manda `U_RADIO_SEQ` (0x08, limite del blocco riservato) all'avvio e a
  ogni nuovo blocco, l'ESP rete tiene il massimo (NVS "radioseq") e manda seqMin = massimo + SEQ_BLOCK, scritto in
  "radioseq"/"seqres" subito prima del riavvio.
- **Copia del registro** (in chiaro, scelta dell'utente): `/storico/config/registro.bin` = RegTesta {"ENHREG1",
  dimensioni, ora, MAC della radio, numero di nodi, radioSeq, CRC} + Node[MAX_PEERS] (tutti i 60, i 3 blocchi della
  NVS), scritto con .tmp + rename, copia di prima `registro-prec.bin`, saltata se il CRC (NVS "storico"/"regcrc") non
  cambia; la fanno saveNodes quando un blocco è cambiato, i cambi di MAC/seq della radio e il montaggio della scheda;
  mai da un ESP rete il cui registro non è mai stato salvato. Ripristino: WebSocket `sd_ripristina` →
  registroSostituisci (riscritti tutti i blocchi) + riavvio; pagina: Impostazioni → Sistema → Storico → "Dispositivi:
  copia del ... · Ripristina" (due tocchi). `/storico/file` rifiuta i percorsi con "config". Da provare sull'hardware.

### Telecamere di altri sistemi (2026-12-02, richiesto dall'utente: solo anteprima e diretta, YAML di HA non toccati)
- `src/rete/camext.*`: elenco (max 8, NVS "camext", JSON) di nome, stanza, indirizzo della foto e della diretta (solo
  http://, controllati). L'ESP rete tiene solo l'elenco; le immagini le legge **il browser**, solo con la pagina aperta.
  Non sono dispositivi abbinati: nessun posto nel registro né WiFi, niente flash, archivio, movimento, automazioni, HMI, MQTT.
- WebSocket `extcam` {id 0 = nuova, name, room, foto, live}, `extcam_del` {id}, evento `extcams` (anche nello snapshot).
- Pagina: stessa scheda e stessa finestra delle nostre (`S.ext`, id negativi, `camNode()`), Impostazioni → Collegamenti → Telecamere di
  altri sistemi. Ridisegnare la pagina riusa le immagini già caricate (anche per le nostre); un'anteprima alla volta per
  telecamera, ogni 15 s. Diretta senza il primo fotogramma entro 10 s → si torna alle foto (uno stream ESPHome occupato
  accetta il collegamento e tace).
- Provato il 2026-12-02 sulla pagina vera con le due telecamere ESPHome dell'utente (esp32_camera_web_server, 8081 foto,
  8080 diretta): anteprime OK, diretta OK su una; sull'altra la diretta non risponde mai (forse occupata da un altro
  spettatore). Una pagina di prova con indirizzo finto non può leggerle: Chromium blocca le richieste verso la rete di casa.

### Accesso remoto (2026-11-28)
- **Scelta definitiva: Tailscale su Home Assistant** (provato dall'utente dal telefono il 2026-11-28: funziona).
  App Tailscale di HA: `advertise_routes: [192.168.1.0/24]` (prima era vuoto), `userspace_networking: false`,
  `snat_subnet_routes: true` (gli ESP vedono le richieste arrivare dall'IP di HA), `accept_routes: false`;
  route approvata nella console di Tailscale (Machines → HA → Edit route settings). Dal telefono: Tailscale acceso,
  l'IP dell'ESP rete. Limite: senza Home Assistant acceso niente accesso remoto (allora c'è il piano B).
- Piano B (spento il 2026-11-28, si riaccende se serve): server OpenVPN del router di casa (UDP, split tunnel "solo rete domestica") + DNS dinamico; dettagli in
  CLAUDE.local.md. Il file client .ovpn dà accesso a tutta la LAN: mai nel progetto né per email.
- Firmware verificato: nessun filtro per sottorete (vale per Tailscale e per i client OpenVPN); la pagina usa
  `location.host` per il WebSocket e l'IP per le telecamere. Il blocco dopo 5 PIN sbagliati (1 min) vale già per
  WebSocket e HTTP (/ota). Nessun port forwarding verso gli ESP: restano invisibili da internet.
- Da remoto i nomi .local (mDNS) non si risolvono: usare gli IP (in CLAUDE.local.md).
- Prenotazione DHCP dell'ESP rete fatta (2026-11-28); manca quella dell'Echo. OpenVPN del router spento il 2026-11-28.

### Riavvio affidabile (`lib/protocol/riavvio.h`, riavvia())
- ESP32-S3 N16R8 (ESP rete, telecamera S3): dopo esp_restart() a volte non ripartivano (caratteri a caso sulla seriale,
  serviva togliere corrente). Si usa il watchdog RTC come `esptool --after watchdog-reset` (registri scritti a mano).
  NON il deep sleep: con CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP il bootloader riparte con il firmware vecchio.
  ESP_RST_WDT non conta come crash per le automazioni.
- Dal 2026-11-28 anche ESP32 (radio) e C3 (nodi, ota_rx, UNPAIR dei sensori), per prevenzione: HAL `wdt_hal`
  (RWDT, WDT_STAGE_ACTION_RESET_RTC, ~13 ms), se non scatta entro 500 ms → ESP.restart(). Provato sulla radio
  (due OTA di fila, il secondo riavviato con il codice nuovo: ripartita, relè comandato attraverso di lei) e sul nodo
  motore C3 (OTA ripartito da solo).

### Riavvio reciproco radio ⇄ ESP rete (2026-12-10, chiesto dall'utente dopo che l'ESP rete non è ripartita da un OTA)
- `lib/protocol/reset_altra.h` (ResetAltra, header-only): pin in alta impedenza, impulso basso di 200 ms sull'EN/RST
  dell'altra se tace (nessun pacchetto UART, nemmeno ACK: `UartLink::lastRxMs()`, nuovo) per 10 min, poi dopo altri 30,
  poi ogni 60 (10 e non 3, scelta dell'utente: anche il caricamento USB più lungo, -factory.bin 2-4 min, finisce prima); mai con `occupata` (OTA). Fili (con 1 kΩ in serie): **radio GPIO33 → RST dell'ESP rete**, **ESP rete
  GPIO14 → EN della radio** (`RADIO_RESET_RETE_PIN` / `RETE_RESET_RADIO_PIN` in uart_msgs.h; GPIO33 e GPIO14 non
  danno impulsi all'avvio, GPIO14 dell'ESP32 sì). Silenzio impossibile tra schede sane: l'ESP rete manda U_PING ogni
  20 s se la radio tace. Radio: dopo il ritorno manda `U_RETE_RIAVVIATA` (0x0A, URiavviata {volte, minuti}) →
  l'ESP rete scrive notify + evento errore "ESP rete riavviata dalla radio: non rispondeva da N minuti". ESP rete:
  "La radio non risponde da N minuti: la riavvio" (errore), "Radio di nuovo raggiungibile (riavvii: N)". Testi in SRV.
  Tempi provati sul PC con un millis finto. Senza fili non cambia niente. Una scheda lasciata in modalità caricamento oltre 10 min viene
  riavviata dall'altra (manuale cap. 4). Dopo aver riavviato la radio l'ESP rete le manda U_WHO quando si risente (se il
  suo U_READY si è perso riceve comunque il registro).
  **Fili provati il 2026-12-10** (saldati dall'utente, 1 kΩ) con un comando di prova temporaneo (poi tolto, scelta
  dell'utente): radio ripartita in 1 s, ESP rete in 2 s (avvio "accensione"), entrambe OK. Fili anche tra le note della
  dima della millefori (main_box.scad → main_box_template.pdf/svg, rigenerata lo stesso giorno). Lo scatto dopo 10 min di silenzio vero
  non è ancora capitato (logica provata sul PC).

### Storico su microSD (2026-11-29, scelta dell'utente: microSD invece della flash interna)
- `src/rete/storico.*`. Modulo: **microSD SPI a 3,3 V** (quello dell'utente, piedini 3V3 CS MOSI CLK MISO GND) su
  CS 10, MOSI 11, CLK 12, MISO 13, 20 MHz, FAT32. Non l'OpenLog (UART, solo scrittura: non rilegge i file per i
  grafici). Montaggio riprovato ogni 30 s (la scheda si cambia ad acceso); errore di scrittura → smontata, si riprova.
- Scritture in un task FreeRTOS a parte (core 0, priorità 1) da una coda di 256 puntatori a righe in PSRAM: la SD può
  fermarsi decine di ms e loop() deve continuare a confermare la UART della radio (20 ms × 5 tentativi). Coda piena →
  riga persa (contatore).
- File (CSV, ";" e virgola decimale per Excel in italiano): `/storico/eventi/AAAA-MM.csv` (data ora;tipo;id;nome;testo),
  `/storico/dati/<MAC>/AAAA-MM-GG.csv` (ogni 5 min allineati all'orologio: ora;temp;hum;...;batt, solo nodi online
  con dati), `ore-AAAA-MM.csv` (min/med/max dell'ora calcolati in RAM dai campioni da 5 min; l'ora a metà si perde a
  un riavvio), `nome.txt`. Cartella per MAC (un id riusato non mescola gli storici). L'intestazione si ripete quando
  cambiano le colonne e dopo ogni riavvio: chi legge la prende dove la trova. Colonne = measKey() + "batt" (V).
- Eventi: avvio (motivo: per i riavvii voluti storicoMotivoRiavvio() lo salva in NVS "storico"/"motivo" prima di
  riavvia(), perché il riavvio con il watchdog RTC risulta un'accensione e azzera anche la memoria RTC; altrimenti
  esp_reset_reason()), avviso (avviso() delle automazioni), errore ("non risponde" dei comandi non
  silenziosi, automazioni della pagina ferme, automazioni disattivate dopo i crash), batteria (scarica), online (solo
  dopo un offline da questo avvio: niente raffica a ogni riavvio), offline, movimento (PIR/telecamera, solo l'inizio),
  aperto/chiuso (contatti, solo i cambi, non il primo stato dopo l'avvio). Prima dell'NTP: fino a 16 tenuti in RAM
  con i millis e scritti con l'ora ricalcolata.
- **Cancellazione degli eventi** (2026-12-09, chiesta dall'utente insieme a quella della telecamera; compilata, pagina
  provata con l'ESP rete simulata, non ancora sulla scheda vera): finestra degli eventi (↺) → periodo (Ultima ora /
  Oggi / Ultima settimana / Da sempre) + Cancella con un secondo tocco. WebSocket `storico_cancella {periodo}` →
  storicoCancellaEventi() → OP_CANCELLA nel task della SD (nessuna corsa con gli eventi nuovi): i file dei mesi dal
  limite in poi riscritti senza le righe di eventi dal limite in poi (le intestazioni restano), un file rimasto senza
  eventi si toglie; "tutto" li toglie tutti. Esito in `sd.cancella {attiva, righe, fatte}` (fatte = contatore
  dall'avvio: la pagina aspetta che cresca, una cancellazione veloce può finire prima del giro di 1 s). Errori con
  msgTo (niente scheda, niente ora, già in corso). Le misure non si toccano; il pannello C++ non ha il pulsante (rilegge
  il file quando apre la sua schermata degli eventi).
- **Copia di sicurezza delle automazioni della pagina** (2026-11-30, scelta dell'utente: l'originale resta in
  LittleFS, così le automazioni girano anche senza scheda; spostare lo script sulla SD è stato scartato): ogni versione
  salvata viene copiata in `/storico/script/automazioni-AAAA-MM-GG_HH-MM-SS.c` (OP_SCRIPT nel task della SD, testo in
  PSRAM). Parte dopo "Salva e attiva" (storicoCopiaScript()), all'avvio e quando la scheda viene (ri)montata, solo con
  l'ora valida; saltata se il CRC32 è uguale a quello dell'ultima copia (NVS "storico": scriptcrc, scriptfile) e quel
  file è ancora sulla scheda (una scheda nuova riceve la copia); se fallisce → si riprova. JSON `sd.copiaScript` (data
  dell'ultima copia); pagina: Impostazioni → Sistema → Storico la mostra con "Scarica" (download da /storico/file, senza BOM).
  Le versioni non si cancellano mai (pochi KB l'una).
- Pulizia ogni 10 min: sotto il 10 % libero si cancellano i file da 5 min dei giorni più vecchi (tutti i
  dispositivi) fino al 12 %; medie orarie ed eventi restano.
- HTTP `GET /storico/file?p=<percorso sotto /storico>` (X-Token/X-Pin, percorso controllato, 404 = non c'è,
  503 = niente scheda); WebSocket `sd` (anche nello snapshot e ogni 10 min: ok, tipo, schedaMb, mb, liberiMb, dal, dalMese, errore, scritte, persi; la pagina mostra solo tipo, capacità e % usata) ed `evento` (in
  diretta). Console `storico`.
- Pagina: pulsante 📈 sulle schede con misure o batteria (solo con la SD pronta) → grafici per misura (una serie,
  niente legenda; 24 h / 7 g dai file del giorno, 30 g dai file orari con la fascia min–max, anno = aggregati
  giornalieri dei file orari; un buco > 2,5 intervalli interrompe la linea; linea da 1,4 px disegnata smussata (media mobile leggera 1-2-1 solo nel disegno: sotto il dito resta il valore vero, poi curva cubica monotona; 2026-12-10, chiesto dall'utente: era grossa e spigolosa); ampiezza minima dell'asse per misura;
  cursore con valore e ora; al massimo 4 richieste insieme), CSV generato dalla pagina (italiano: ";" e virgola;
  inglese: "," e punto). Pulsante ↺ in alto → eventi per mese, filtro, CSV, aggiornamento in diretta. Impostazioni → Sistema →
  Storico (microSD). Provato con l'ESP rete simulato (tools/screenshot.py simula la SD); scheda vera da provare.
- Scatola (2026-11-30): modulo SD dell'utente 17 × 18 × 1 (presa 2 × 14 sopra, sul lato da 17) saldato con il pettine maschio (2,5) nell'angolo dietro a sinistra della millefori, presa verso la parete sinistra, sporge oltre la millefori; fessura 14 × 4,5 nel fianco sinistro con incavo per l'unghia; le feritoie di sinistra si fermano prima. Parametri sd_* in main_box.scad (lunghezza della presa e sporgenza della microSD stimate).

### Altre funzioni (2026-11-28)
- **App sul telefono = PWA** (scelta "senza complicazioni"; provata dall'utente su iPhone il 2026-11-30: OK; 2026-11-30: pulsante 📱 in alto nella pagina con le istruzioni per iPhone/Android, aperta la sezione giusta dal browser, IP già scritto, nascosto se è già aperta come app): `data/manifest.json` (nome "ESP-NOW Home", breve "Casa",
  icone icona-app-192/512) + meta apple-mobile-web-app-*; "Aggiungi a schermata Home" dall'indirizzo IP. Niente
  service worker (serve HTTPS). Al ritorno in primo piano dopo > 20 s la pagina rifà il WebSocket. Android in HTTP:
  a tutto schermo solo con chrome://flags → "Insecure origins treated as secure".
- **Ventola della scatola** (`src/rete/ventola.*`): GPIO21 → modulo MOSFET HW-517, ventolina 3 cm 5 V o 12 V, pin alto
  = accesa (`FAN_ACTIVE_HIGH`, verificato dall'utente il 2026-11-30: "Sempre accesa" e automatica 40/37 OK; l'HW-517 va bene con un livello fisso, il PWM serve solo per la velocità). Temperatura interna dell'S3 (`temperatureRead()`, media mobile ogni 2 s).
  Automatica 55/47 °C (almeno 1 min accesa), sempre accesa, spenta; NVS "fan"; sensore muto → accesa. Pagina:
  Impostazioni → Sistema → Ventola. WebSocket `fan`. A scheda all'aria: ~44 °C. La radio (ESP32) non ha un sensore affidabile.

- **Avviso di blackout** (`src/rete/alimentazione.*`, 2026-12-11, chiesto dall'utente: l'UPS tiene accesa la scatola
  ma nessuno sapeva che mancava la corrente): due partitori 100 kΩ + 100 kΩ, 5 V in ingresso all'UPS (prima: la sua
  uscita resta a 5 V) → GPIO4, B+ delle celle → GPIO5 (facoltativo), ADC1 con analogReadMilliVolts ogni 250 ms.
  **Spento di serie** (NVS "alim": on, batt; senza fili leggerebbe 0 V): Impostazioni → Sistema → Alimentazione,
  accanto alla ventola (caselle "Controlla la corrente", "Misura anche la batteria dell'UPS", tensioni di ingresso e
  batteria, % indicativa Li-ion, blackout dall'accensione). Manca sotto 4,0 V, torna sopra 4,4 V, ognuno per 3 s;
  all'avvio con la corrente presente nessun evento. Eventi avviso (quindi Telegram "Avvisi", notify sulla pagina):
  "Manca la corrente (dalle HH:MM): la centralina va a batteria", "Corrente tornata alle HH:MM (mancava da N minuti)",
  batteria < 3,4 V durante il blackout "Batteria dell'UPS quasi scarica". WebSocket `alim {on, batt}`, evento `alim`
  (anche snapshot e `info`). Testi in SRV/EN. **Telegram** ora tiene in testa alla coda un messaggio non partito per la
  rete (router spento nello stesso blackout) e lo riprova quando getMe risponde di nuovo, fino a 1 ora dalla sua
  nascita (`TG_RIPROVA_MS`; prima andava perso). Fili anche nelle note della dima della millefori e nel manuale cap. 4.
  **Risparmio durante il blackout** (2026-12-11, chiesto dall'utente): WiFi senza router → `WIFI_OFF`, riprovato
  ogni 5 min per 30 s, niente rete di configurazione; corrente tornata → WiFi subito, AP non prima di 3 min (web.cpp
  `wifiRisparmio`; WiFi spento solo dopo 2 min senza collegamento, `BLACKOUT_ATTESA_MS`, dall'avvio o da quando si è perso, e niente rete di configurazione durante un blackout: corretto il 2026-12-13, un riavvio a batteria spegneva il WiFi 3 s dopo l'avvio e l'ESP rete restava irraggiungibile per 5 min). Ventola: in blackout (anche "sempre accesa") solo sopra 70 °C, spenta sotto 62 (`fanJson`
  blackout/blackoutC). Batteria scarica: NVS sonno (di serie acceso) / soglia (3,0-3,6, di serie 3,3); vBat sotto per
  30 s → avviso, dopo 3 s `addormentati()`: EN della radio tenuto basso con l'hold RTC su GPIO14 (filo del riavvio
  reciproco), pin della ventola tenuto spento, deep sleep con timer di 60 s; `alimRisveglio()` prima cosa di setup():
  corrente ancora assente → di nuovo a dormire, altrimenti hold liberati ed evento "Corrente tornata: centralina
  riaccesa dopo N minuti..." (RTC_DATA_ATTR ora del sonno / giri). Motivo dell'evento avvio con storicoMotivoRiavvio.
  Niente ext0 su GPIO4: i 2,5 V del partitore sono proprio al VIH.
  Pagina (2026-12-13, richiesto dall'utente): durante un blackout un banner rosso in cima alla casa (`bannerBlackout()`: "⚡ Manca la corrente da N min: la centralina va a batteria · batteria dell'UPS ~N % (V)", Dettagli → Sistema), tempo contato da `da` + il tempo passato dal messaggio, ridisegnato ogni 30 s. Pannello C++ (stesso giorno): la stessa striscia rossa come primo elemento della lista della home (`testoBlackout()` / `aggiornaCorrente()` in ui.cpp, tocco = impostazioni su Sistema; figlio 0 di lista = striscia, 1 = agenda) e sulla schermata di riposo una riga rossa al posto della data ("Manca la corrente da N min · UPS N%"); `alimRicevuto` in rete.cpp. Banner di pagina e pannello visti dall'utente il 2026-12-13 con un vero stacco: OK.
  **Batteria nell'intestazione** (2026-12-21, chiesto dall'utente): solo con `alim.on && batt && pct` (pct arriva da 2 V in
  su), pagina `renderBattTop()` dopo `#connDot` (SVG pieno quanto la %, fulmine + verde con la corrente, arancione a
  batteria, rosso ≤ 20 %, tocco = Sistema; `header.conbatt` stringe spazi e pulsanti sotto 440/380 px per starci sul
  telefono), pannello C++ `aggiornaBatteria()` accanto all'ora, simbolo sopra e % sotto (oggetti LVGL, nessun glifo nuovo).
  Pannello C++: sezione "Alimentazione" in Impostazioni → Sistema sotto la ventola (`sistemaAlimentazione()`, due interruttori, stato e tensioni, "Manca la corrente" nel riassunto di Sistema; `alim` tenuto da rete.cpp). Pagina provata con l'ESP rete simulata (it/en), il pannello compila. **Collegato dall'utente il 2026-12-13** (ingresso 5 V → GPIO4, batteria dell'UPS → GPIO5, partitori 100 k + 100 k): **funzionano entrambe le letture**, e gli eventi "Manca la corrente" / "Corrente tornata" sono arrivati nello storico (controllati in eventi/2026-12.csv, 17:40-17:41). Il filo della batteria era finito per errore su UPS+ (4,86 V a batteria): spostato su B+ lo stesso giorno: 4,11 V / 92 % con la corrente, ingresso 4,59 V (ora il manuale lo avverte). Da provare: Telegram durante un blackout, sonno profondo a batteria scarica.
- **LED di stato** (`src/rete/led.*`, 2026-11-28, scelta dell'utente): RGB GPIO48 a luminosità piena (255/255 dal 2026-12-31: provata a passi dall'utente, i vecchi 24 e 8 non si vedevano dalla scatola nera).
  Priorità: OTA viola veloce · corrente mancante con la batteria dell'UPS quasi scarica (avviso già mandato): rosso veloce (400 ms, dal 2026-12-31) · temperatura pericolosa (fanLivello 2): rosso a lampi brevi (1 s) · corrente mancante: arancione che respira (4 s; tutti e due prima della rete di configurazione, spesso manca anche il router) · rete di configurazione blu lento · radio muta rosso che respira (1,5 s, luminosità piena) · microSD che funzionava e non funziona più (storicoGuasta): bianco che lampeggia (1 s) · automazioni disattivate giallo · temperatura alta (fanLivello 1): rosa che respira (3 s) ·
  abbinamento azzurro · tutto ok "respiro" verde ogni 10 s (1 s di dissolvenza, massimo 255/255; fino al 2026-12-31 8/255). radioAlive() = ACK UART negli ultimi 45 s; se la radio tace
  da 20 s corePoll manda U_PING (0x18, nessuna risposta: la radio conferma ogni pacchetto prima di leggerlo, va bene
  anche il firmware vecchio). Provato dall'utente il 2026-11-28: colori giusti; comportamento dopo un OTA OK (2026-11-30).
- **Avvisi in cima alla pagina** (2026-12-31, elenco dell'utente): rossi (`avvisiGravi`): microSD che funzionava e da
  1 min non funziona più (NVS "storico"/"usata" messo al primo montaggio; pulsante "Non la uso più" = `sd_dimentica`,
  anche Telegram quando si guasta e quando torna), temperatura pericolosa (`ventola.h`: FAN_ALTA 70 °C = solo LED,
  FAN_PERICOLO 85 °C = Telegram + storico + avviso rosso, isteresi 3 °C). Normali: sensori con la batteria scarica
  (`lowBatt`, finché non la si cambia), stampa interrotta da un errore e aggiornamento finito con errori (tutti e due
  si chiudono, chiave in localStorage per stampa/aggiornamento). Dispositivo offline e Home Assistant scollegato
  restano solo su Telegram (scelta dell'utente). Corretto insieme: dopo un OTA a mano a una versione PIÙ NUOVA l'esito
  salvato dell'aggiornamento segnava l'ESP rete "è ripartita con la versione di prima" (rileggiEsito confrontava
  con ==; ora è un errore solo se gira una versione più vecchia).
  Pannelli (src/hmi/ui.cpp): i rossi nella striscia rossa del blackout (testoGravi), gli altri nella scheda della
  salute; quelli da chiudere spariscono quando si tocca la scheda (NVS "avvisi" del pannello: "st<id>", "agg").
- **Battito** (2026-11-28): l'ESP rete manda {"evt":"hb","up"} ogni 5 s; la pagina fa lampeggiare il pallino a ogni
  messaggio e, senza messaggi per 15 s, rifà il WebSocket. L'HMI ignora "hb".

### Stampante 3D via USB (`stampante/`, 2026-12-13, richiesta dall'utente dopo che la FYSETC SD-WIFI si è rivelata incompatibile con la Ender 3 V3 SE)
- Scelte dell'utente: **firmware nostro** (non ESP3D: il suo gcode_host non ha il resend, ha un timeout fisso di 16 s
  sull'ok che interromperebbe M109/M190, la pausa è ancora da fare), **S2 Mini** (ESP32-S2) come host USB verso il
  CH340 della stampante, file G-code su una microSD della S2 (SPI CLK 7 / MISO 9 / MOSI 11 / CS 12), integrazione in
  ESP-NOW Home come dispositivo WiFi (fase 3), codice in italiano. Pausa = ritrazione + ugello su di 10 mm **senza
  muovere XY**; **velocità (M220) sempre a portata di mano** (l'utente la cambia spesso durante la stampa), anche il
  flusso M221; parametri della stampante (M503 → modifica a gruppi → M500, M501 = annulla, copia di M503 sulla
  microSD) solo quando non stampa. Progetto e fasi in `stampante/README.it.md` / `README.md`.
- Progetto PlatformIO a parte come reed_batt (`pio run -d stampante`): il core Arduino 4.0 per la S2 non ha la libreria
  `usb_host`, quindi pioarduino **51.03.04** (core 3.0.4) con `core_dir = ~/.platformio-stampante` (installata in
  ~/.platformio aveva sostituito la 4.0 e rotto le altre compilazioni). Libreria USB = `lib/esp32-usb-serial` (Luc
  Lebosse, LGPL-2.1, copiata da ESP3D; cdc_acm + vcp_ch34x di Espressif), task sul core 0
  (`-DESP_USB_LIB_TASK_CORE=0`), define CDC della scheda tolto con build_unflags (niente monitor seriale USB). Copia di
  ESP3D per consultazione in riferimenti/ESP3D.
- Stampante (letta dal PC, 2026-12-13): CH340 1a86:7523, 115200, aprire la porta non la riavvia, "Marlin V1.1.0 (Apr
  22 2025)", checksum + `Resend:` funzionano, AUTOREPORT_TEMP, EMERGENCY_PARSER, EEPROM; HOST_ACTION_COMMANDS/PROGRESS
  spenti.
- **Fase 1 fatta e provata il 2026-12-14** (src: usb, stampante, rete, web, pagina.h): primo caricamento con 0+RST,
  poi RST a mano; la S2 vuole **5 V suoi sul VBUS** (dalla sola USB della stampante non parte); WiFi + rete di
  configurazione aperta "Stampante-3D-XXXX", mDNS stampante-3d.local, pagina con temperature (grafico),
  velocità/flusso, console, WiFi e caricamento del firmware; M115, temperature automatiche, velocità 110 → 100
  riletta, M503 completo.
- **Fase 2 scritta il 2026-12-14** (microSD non ancora collegata): `scheda.*` (SD su FSPI, montaggio riprovato ogni
  30 s, prova di scrittura, elenco della radice con readdir+stat, /parametri), `stampa.*` (lettura del file, stima
  del tempo da M73/slicer, pausa = M400 + M114 + ritrazione 1 mm + Z+10 assoluta fino a 250, ripresa che rimette Z,
  G90/G91, M82/M83 e l'ultima F; stop = M108 + riscaldatori/ventola spenti + su + M84; M112 d'emergenza),
  `stampante.cpp` ora con **un comando alla volta** e una coda (ordine: righe da rimandare, coda, righe nuove del
  file), righe del file numerate con checksum, storia di 64, "ok" che manca dopo 10 s senza busy (i comandi lunghi
  aspettano finché la stampante parla, 60 s muta = errore), `Error:` gravi / `start` / USB staccata fermano la
  stampa; M503 raccolto → la pagina lo legge (gruppi, intervalli con conferma in più, mappa della griglia), salva
  solo le righe cambiate + M500, M501 per annullare, copia in /parametri quando cambia (NVS "stampa" parcrc).
  Caricamento multipart POST /api/carica (file temporaneo + rinomina), GET /api/scarica, NTP per le date. Già
  provati sulla stampante: coda, cattura di M503, M114, velocità. File di prova `stampante/prove/prova_invio.gcode`;
  comando per provare il resend `{"cmd":"prova_checksum"}`. Prossimi: prove della fase 2 con la microSD, poi fase 3
  (ESP-NOW Home: nuovo tipo di nodo, card con la velocità, storico, Telegram, automazioni).
- **OTA bloccato** (2026-12-14): tre OTA della 0.2 hanno piantato la S2 a metà (niente ping, LED fermo, serviva RST),
  anche con la stampante spenta. Causa: curl mandava il .bin come x-www-form-urlencoded ed ESPAsyncWebServer lo
  prendeva per un modulo (il tranello già visto sull'ESP rete), a seconda dei byte della build. Ora la pagina mette
  `application/octet-stream` (anche con curl: `curl -H 'Content-Type: application/octet-stream'
  --data-binary @firmware.bin http://<ip>/api/ota`, ~14 s). Inoltre dalla 0.4: il watchdog dei task delle librerie
  non sorvegliava niente, ora loop() e idle (15 s → riavvio); riavvio con `riavvia()` (lib/protocol,
  `-I../lib/protocol`); OTA rifiutato durante la stampa, USB zitta durante un OTA; `avvio` (motivo del riavvio) e
  `otaInterrotto` in /api/stato.
- **Fase 2 provata il 2026-12-14** con una SDSC da 480 MB: caricamento, stampa finta (613 righe in ~4 s), resend
  (checksum rovinato → `Resend: 162`, nessuna perdita), cubo vero con pausa/ripresa/ferma (utente: OK), OTA
  rifiutato durante la stampa. **Livellamento a ogni stampa** (richiesta dell'utente): chiesto in una finestra premendo Stampa (fino al 2026-12-14 era una casella; l'utente
  preferisce la domanda), `stampa {n, livella}`: con "Sì, livella" `G29` dopo il primo `G28` completo del file, a piatto caldo (dopo l'`M190`
  seguente, altrimenti prima della prima riga che estrude; la prima versione lo mandava subito dopo il `G28` e con
  uno slicer che azzera a freddo livellava a freddo); senza `G28` nel file lo manda la S2; se c'è già un `G29`: niente; con "No" il `G29` del file diventa `M420 S1` (provato). Da provare con "Sì".
  **Corretto nella 0.10** (2026-12-17, l'utente ha visto uscire plastica mentre l'ugello andava all'inizio dello
  spurgo): il G29 aggiunto arrivava dopo il "move to start position" + M190 di Creality Print, quindi la linea di
  spurgo ("G1 X-2.1 Y145 Z0.28 E15") partiva dall'ultimo punto misurato estrudendo in diagonale, e l'M104 S220 del
  file scaldava l'ugello durante la misura. Ora con un G29 in attesa un M104/M109 del file sopra 150 diventa S150
  (obiettivo tenuto) e dopo il G29 `dopoG29()` aggiunge G1 Z5 → G1 X Y → G1 Z (la posizione del file, mx/my/mz) →
  M109 S<obiettivo> (G90/G91/M82 rispettati). Non ancora provato sulla stampante.
  **Ugello tiepido prima di azzerare** (2026-12-14, dopo un grumo freddo schiacciato sul piano; l'utente non tocca lo
  slicer, Creality Print fa tutto da sé): se il file non ha `M104/M109 S≥150` prima del primo `G28`, la S2 manda
  prima `M109 S150` (`UGELLO_AZZERA`). Ferma durante `G28`/`G29`: Marlin li finisce (li interrompe solo M112), i
  riscaldatori si spengono dopo; la pagina lo dice. La ventola del dissipatore gira finché l'ugello è sopra 50 °C.
- **Scatola** (2026-12-15, chiesta dall'utente con le foto: S2 Mini, scheda Deek-Robot 8122 microSD + DS1307 con
  pettine a 90°, alimentatore da breadboard con jack 7-12 V, tutto collegato con cavetti Dupont): `case/Printer
  box/printer_box.scad`, 72 × 87 × 38. USB-C e jack nella parete davanti, fessura della microSD (con incavo per il dito)
  nella parete sinistra; la Deek-Robot su 4 colonnine rialzata a z 16 (M2.5) così i suoi cavetti passano sopra
  l'alimentatore; S2 su 2 colonnine con i pioli nei suoi fori + tassello sotto la USB-C + dito del coperchio;
  alimentatore tenuto dall'apertura del jack, un tassello, un fermo dietro e una guida di fianco; finestre nel fondo
  sotto i pulsanti 0/RST; coperchio con 4 viti M3 × 10, uscite d'aria sopra il regolatore, logo inciso. Molte misure
  sono stime dalle foto (elenco in cima al file); 3MF non ancora esportati.
- **Caricamenti controllati** (2026-12-15, il G-code di 10 MB dell'utente falliva con "microSD non pronta"): la
  microSD (vecchia SDSC da 480 MB su cavetti Dupont) sbaglia ogni tanto una scrittura; una scrittura fallita perdeva
  anche i byte che FatFs teneva ancora per quel settore (la prima copia aveva 4 settori di dati a caso). Ora SPI a
  10 MHz, caricamento con open/write/fsync: i byte non ancora confermati da un fsync (ogni 12 KB) restano in RAM e
  dopo un errore si riscrivono dall'ultimo punto sicuro (3 tentativi, `sdRiprese` in /api/stato); MD5 calcolato
  durante l'arrivo, poi loop() rilegge il file (`verificaPoll`, 4 KB per giro) e lo cancella se diverso; evento
  `controllo {n, ok, errore}`, stampa rifiutata nel frattempo. Il file di 10 MB: 6 riscritture, controllato (stesso
  MD5 dell'originale). FW 0.8.
- **Velocità manuale** (2026-12-15, regola dell'utente): una velocità impostata a mano (pagina, ESP-NOW Home,
  pannello) vale per la stampa in corso (non per le successive: azzerata da stampaInizia) finché l'utente non torna al 100 %; nel frattempo
  ogni `M220` del file (Creality Print mette "M220 S100 ;Reset Feedrate" all'inizio) parte come `M220 S<manuale>`;
  al 100 % valgono gli M220 del file. `stampanteVelocitaManuale()`. **Pausa parcheggiata** (2026-12-15, il PETG colava in pausa e la goccia finiva spalmata sul pezzo; idea dell'utente: strisciare sul piatto): ritrae 4 mm, alza di 10, parcheggia a X −2,2 Y 155 (bordo sinistro, dietro le linee di spurgo di Creality Print); ripresa = Z 0,3 lì, rimette il filo, striscia di 30 mm fino a Y 185 + pulizia fino a 190, ritrae 0,8, si alza, torna sopra X/Y di M114, scende, rimette il filo; con la E assoluta `G92 E<E di M114>`. Sostituisce "senza muovere XY". Il **flusso** invece (stesso giorno, scelta dell'utente) vale per tutte le stampe:
  salvato in NVS "stampa"/"flusso" (anche dopo un riavvio), mandato a ogni inizio stampa e al posto degli `M221` del
  file, finché l'utente non torna al 100 % (`stampanteFlussoManuale()`). FW 0.9.
- **Ripresa dopo lo spegnimento della sola S2** (2026-12-15, chiesta dall'utente; nella 0.9, non provata sulla
  stampante): ogni 20 s e a ogni pausa un record `Ripresa` va nella NVS "stampa"/"ripresa" (file, offset, numero
  della prossima riga, X/Y/Z/E seguiti sul file come li conta Marlin: float, `strtof`, E sommata con M83;
  temperature, modi, F, velocità a mano, tempi); cancellato a inizio/fine/stop/errore. All'avvio `FS_RIPRENDE`
  ("riprende" sulla pagina della S2, "stampa" verso ESP-NOW Home): aspetta microSD e stampante (2 min),
  `stampanteChiediUltimaRiga()` (una riga col numero 2000000000: Marlin risponde "Last Line: N" + "Resend: N+1"),
  M110 N0, M400 + M114, poi salta esattamente alla riga dopo N; la posizione deve tornare (±0,05, altrimenti
  errore: stampante riavviata o ugello spostato). Senza numero di riga: ricerca dalla posizione (±0,006, anche E,
  poi solo X Y Z); sul G-code della scatola 4988/5000 giusti, gli sbagli sono strati identici (punto dello Z-hop =
  strato dopo). Poi come una pausa parcheggiata (riscalda se la stampante ha spento); se era in pausa resta in
  pausa. Simulazione: sim_ripresa.py nello scratchpad (non tenuta).
- **Limiti della macchina mantenuti** (2026-12-17, scelta dell'utente dopo che un tetto sulla sola Y era stato proposto
  e poi tolto): le righe `M201`/`M203` del file vengono saltate (Creality Print: M201 X5000 Y5000 e M203 X500 Y500 Z30
  E100 all'inizio, che sovrascrivevano quanto salvato dall'utente nei Parametri) e `M501` a ogni inizio stampa; una
  nota in console per stampa. Solo con la spunta "Usa questi limiti anche nelle stampe" (in cima ai Parametri; NVS
  "stampa"/"limiti", predefinita accesa; WebSocket `limiti {on}`, stato `limiti`; richiesta dell'utente: scegliere tra
  quelli della stampante e quelli dello slicer). M204/M205 (per tipo di linea, migliaia di volte) restano quelli del file, limitati da
  M201. Non ancora caricato (stava stampando).
- **Preriscaldamento e calibrazione del piatto** (2026-12-17, richiesta dell'utente; FW 0.10, compilato, pagina
  provata con un WebSocket finto it/en, non ancora provato sulla stampante): `azioni.*`. WebSocket `preriscalda
  {u, p}` (M104/M140 senza aspettare, 0 = spento; pulsanti PLA 200/60, PETG 240/70, valori a scelta in localStorage
  "prerisc") e `calibra {p}` (piatto 60/70/80 o 0 = freddo): M140+M104 S150 → M190 → M109 S150 → G28 → G29 → M500 +
  M420 S1 → spegne → M503 riletto; un passo alla volta quando `stampanteLibera()`; se cambia
  `StatoStampante.guasti` (contatore di avvisa(): errore, riavvio, USB, muta) = interrotta. `calibra_annulla` =
  svuota + M108 + spegne (un G28/G29 partito finisce). Durante la calibrazione: niente stampa, parametri, OTA.
  JSON di stato `azione {fase calibra/finita/annullata/errore, passo, passi, testo, piatto, secondi, errore}`. Non
  ancora in ESP-NOW Home (pagina/pannello).
- **Fase 3 scritta e caricata il 2026-12-14** (ESP rete, pagina, entrambi i pannelli C++, S2 0.7; abbinata
  dall'utente come dispositivo WiFi; l'utente vuole molte altre stampe prima di darla per finita): `NODE_PRINTER = 9`,
  `CMD_SPEED = 14` (10-300 %, valore a 16 bit), `CMD_PAUSE = 15` (1 pausa, 0 riprendi). S2 `enh.cpp` (copia del
  client WebSocket della telecamera): `dev_state {"stampa":{fase,file,pct (decimi),sec,manca,errore,attesa,u,uo,p,po
  (decimi di °C),vel,flu,ok,usb}}` subito quando cambiano fase/file/velocità/flusso/collegamento, altrimenti ogni 15 s
  in stampa / 60 s ferma. ESP rete: `PrinterRt` in NodeRt, `wifiDevPrinter()` → storico EV_STAMPA (iniziata / finita
  in D / fermata) ed EV_ERRORE (stampa interrotta), non per il primo stato dopo una riconnessione; Telegram TN_STAMPA
  0x100 (tra i predefiniti), /stato con fase e tempo che manca; nodeJson `stampa`; WebSocket `stampante {id, vel?,
  pausa?}`; automazioni `stampa_in_corso/percentuale/manca` (anche PicoC); MQTT solo il nome del modello. Card della
  pagina (%, barra, file, tempo che manca e ora di fine, temperature, velocità − / + mandata 0,6 s dopo l'ultimo tocco,
  Pausa/Riprendi, link alla pagina della S2); pannello C++ riquadro + dettaglio (icone MDI printer-3d aggiunte).
  Velocità cambiata dall'ESP rete e confermata sulla stampante; il resto da provare durante stampe vere.
- **0.18 (2026-12-28)**: "stampa" durante il controllo del file si mette in coda (`attesaNome/attesaLivella`,
  `inAttesa{file,livella,pct}` nello stato, mostrato nella card Stampa) e parte a controllo finito. Diario di rete
  (`diario.*`): 40 righe in RTC_NOINIT, copiate ogni 30 s in `/sd/rete.log` (ruota a 256 KB), `/api/diario`; STA giù
  e AP spento per 5 min → WiFi spento e riacceso. `wifi_vivo.h` (tutte le schede): `risponde` non si dimentica più a
  una riconnessione (la stampante restava offline a metà stampa).
- **0.19 (2026-12-29, richiesta dell'utente: stampe a più vassoi)**: coda di stampa (`coda.*`, max 8, NVS "coda"/"file"
  come righe "nome\tlivella"). "stampa" (pagina o dopo il controllo di un "Carica e stampa") a stampante occupata va in
  coda; comandi "coda", "coda_togli", "avanti"; stato `coda:[[nome,livella]]`. Il prossimo parte SOLO con "Piatto
  libero" (scelta dell'utente: mai da solo, il piatto potrebbe non essere vuoto): "avanti" dalla pagina o CMD_PAUSE
  value 2 da ESP-NOW Home. dev_state ha `prossimo` (max 60 caratteri: l'ESP rete prende messaggi fino a 400 byte) e
  `coda`; l'ESP rete li tiene in PrinterRt, li mostra nella scheda (pulsante "Piatto libero: stampa il prossimo",
  {"cmd":"stampante","avanti":true}), li aggiunge all'evento "finita" e a Telegram. Anche **Rinomina** ("rinomina"
  {n, nuovo}: estensione rimessa se manca, non il file in stampa o in controllo, aggiorna la coda). Provate su
  hardware a stampante spenta: coda, scheda ESP-NOW Home, rinomina e ritorno; il 2026-12-30 una stampa vera a due
  vassoi (porta cialde) è passata al secondo con "Piatto libero".
- **0.20 (2026-12-30, segnalazione dell'utente: alla ripresa da una pausa l'ugello è sceso per lo spurgo sul bordo
  sinistro sopra un pezzo vicino, sforzando il motore e rompendolo)**: mappa del piatto (`mappa.*`): quadretti da 5 mm
  da −10 a 240 mm, 2 bit (0 vuoto, 1 filo basso fino a Z 2 mm, 2 pezzo alto), riempita in `modello()` da ogni movimento
  che estrude (G2/G3 come corda), salvata in NVS "stampa"/"mappa" con il punto di ripresa (solo se cambiata). Alla
  ripresa `mappaSpurgo()` cerca una striscia di 35 mm (30 estrudono + 5 puliscono): prima il bordo sinistro X −2,2
  (Y da 155), poi sul piano. Regole dell'utente: il corpo della testa sporge **30 mm** dall'ugello su ogni lato, quindi
  intorno a tutto il percorso (dove scende, la striscia, dove finisce: nella direzione del movimento 30 + la striscia)
  niente pezzi alti; sotto la striscia ±5 mm niente filo, neanche basso. La striscia tirata entra nella mappa come filo
  basso (non è un ingombro in altezza: solo non ci si spurga sopra). Nessun posto sicuro, o mappa persa dopo un
  riavvio della S2 → spurgo in aria sopra il parcheggio, senza scendere. Il parcheggio resta X −2,2 Y 155 all'altezza
  della pausa + 10 (sopra tutto quello stampato).

### Trova dispositivi (`finder/`, 2026-12-19, richiesto dall'utente: dare una telecamera a chi non vuole tutto il sistema)
- Eseguibile unico in **Go** (solo libreria standard; `finder/compila.sh` → dist/, non in git: Windows, Mac Apple
  Silicon/Intel, Linux x64/arm64, ~7 MB). Go 1.27.5 in `~/.cache/enh-go` (non nel sistema). Apre una pagina nel browser
  servita su 127.0.0.1 (porta a caso, codice casuale nell'indirizzo, controllo di Host), it/en; si chiude col tasto o
  3 min dopo la pagina. Non firmato: Windows e Mac chiedono conferma.
- Ricerca: mDNS `_esp-now-home._tcp` da una porta qualsiasi, su Linux dalla 5353 perché ufw scarta le altre risposte (basta l'IP di chi risponde) + scansione della porta 80
  (64 insieme, /22 al massimo), poi `GET /enh.json`; i firmware vecchi si riconoscono dalla pagina principale.
- Firmware: `lib/protocol/annuncio.h` in rete, camera, citofono, hmi, stampante (0.13): servizio mDNS + `/enh.json`
  {enh, tipo, nome, mac, versione, chiusa, wifi} **senza chiave**. Il nome arriva con `dev_status` (`name`), solo in
  RAM: cambiato dopo un nuovo collegamento.
- Provato il 2026-12-19 dal PC dell'utente (Linux) con i firmware vecchi: 6 dispositivi in 7 s. **Non provato su Windows e
  Mac** (né il programma né le istruzioni per aprirlo). Firmware nuovi caricati lo stesso giorno su ESP rete, Telecamera
  Sala, Cam_Giardino, citofono, pannelli C++ e stampante: tutti trovati con il loro nome.
- "Apri" su ogni telecamera e nome `.local` nell'elenco (2026-12-19, chiesto dall'utente): una telecamera abbinata apre la
  pagina dell'ESP rete con `#cam=<MAC>` (`camDaIndirizzo()` in data/index.html: la sua finestra si apre da sola), perché la
  chiave ce l'ha solo quella pagina. Con la pagina precedente si apre la home. Provato con pagine simulate; serve otafs.

### Nome fisso ed etichetta con QR (2026-12-19, scelti dall'utente; telecamera, citofono e stampante 3D)
- `annuncio.h`: `annuncioNomi()` / `annuncioPoll()` pubblicano come nomi mDNS delegati `<base>-<4 cifre MAC>.local` e il
  nome a scelta (NVS "cam"/"nome", non nella copia di riserva), rifatti quando cambia l'IP; il nome di base resta.
  `/api/nome?v=` (409 se già usato), campo nella pagina del WiFi e in ⚙ → Generali → Indirizzo; `/enh.json` e
  `/api/stato` → `indirizzo`. `/etichetta` (`lib/protocol/etichetta.h`): due QR fatti nel browser (versioni 1-4, M).
- Provati 249 QR con zxing-cpp: tutti giusti. Firmware caricato via USB su un'ESP32-CAM nuova (aveva ESPHome):
  parte, rete di configurazione visibile. Prima solo lì, poi (stesso giorno, chiesto dall'utente) su Telecamera Sala e
  Cam_Giardino, poi sul citofono. I nomi `.local` rispondono, ma **non tutti i browser li aprono**: Chromium
  Flatpak mai (niente mDNS all'interno), i browser di terze parti su iPhone vogliono il permesso "Rete locale".
- **IP mostrato a fine configurazione** (stesso giorno): `lib/protocol/wifi_prova.h` (comune) prova il nuovo WiFi da loop() senza
  riavviare né spegnere la rete di configurazione (resta 5 min), lo salva solo se si collega (30 s, o 3 rifiuti della
  password), altrimenti torna a quello di prima; `GET /api/wifi/esito` {stato no/corso/ok/errore, errore
  password/assente/altro, ip}, senza chiave dalla rete di configurazione (`dallAp()`). La pagina mostra l'indirizzo con
  Copia, il motivo se non va, "Salva lo stesso" (`forza=1`: come prima, per un'altra casa). Stessa rete + password
  vuota = quella salvata. Provato sulla telecamera nuova dalla LAN (password sbagliata, rete assente, OK) e con
  Playwright; **configurazione dal telefono ed etichetta con i QR: provate dall'utente il 2026-12-19, OK**.
- **Anche la stampante 3D** (0.14, stesso giorno, chiesto dall'utente): `stampante-3d-xxxx.local` + nome a scelta (WebSocket
  `nome`, NVS "rete"/"nome"), `wifi {ssid, pass, forza}` → `reteCambia()`, esito nello stato (`wifi.prova/errore/motivo`),
  riquadro con IP e Copia per chi arriva dalla rete di configurazione, `/etichetta` (senza password: quella rete è aperta
  finché non c'è il WiFi di casa, poi usa la password di quello). Non durante la stampa. Provato sulla S2 vera: password
  sbagliata, quella salvata, nomi. Dopo i rifiuti della password può arrivare il motivo 203: vince il rifiuto.

### Impostazioni di fabbrica (2026-12-19, chieste dall'utente; telecamere, citofono, stampante 0.15)
- `lib/protocol/fabbrica.h`: RST 5 volte di fila (ognuna entro 5 s dall'avvio), conteggio in NVS "fabbrica"/"n". Contano solo
  accensione/RST: calo di tensione, crash e watchdog azzerano (5 e non 3: un ESP-01S ha perso l'abbinamento da solo).
- Telecamere: lampo debole (`flashLampo()`, 0,15 %, l'utente lo voleva molto fioco) a ogni pressione contata e a ogni
  accensione, 6 lampi prima di cancellare. `impostazioniAzzera()`: prima la copia di riserva, poi ssid/pass/key/nome/cfg/mov;
  resta "appass" (etichetta). Pagina: ⚙ → Generali → Ripristina, `POST /api/fabbrica` (il GET non fa niente).
- Stampante: `webFabbrica()` cancella "enh", "stampa", "rete"; WebSocket `fabbrica`, rifiutato durante stampa, calibrazione,
  OTA; con una stampa da riprendere (`stampaDaRiprendere()`) le pressioni non contano.
- Provato sulla telecamera di prova (RST dal cavo: 4 = niente, 5 = cancellata, non torna al riavvio, stessa password; e
  dalla pagina). Stampante, citofono e S3: compilati, pagina della stampante simulata; da provare sull'hardware.
- **Reset unificato** (2026-12-21, scelta dell'utente: "unifichiamo", nessuna disparità tra dispositivi): RST 5 volte su
  **tutti**; tolto il "BOOT tenuto 5 s" (nodi C3, sensori, anche a batteria "RESET + BOOT"; `HOLD_RESET_MS` tolto da
  protocol.h; BOOT breve resta il comando del nodo). Nodi = dimentica l'abbinamento (`fabbricaPressioni()` dopo il
  caricamento dell'abbinamento); sensori a batteria: dormono prima dei 5 s, il conteggio si azzera al primo risveglio
  da timer/pin (`fabbricaDaAzzerare` in RTC, `fabbricaAzzera()` nuovo). ESP-01S: 5 accensioni rapide (erano 3), contano
  solo REASON_DEFAULT_RST/EXT_SYS_RST (prima anche il riavvio dopo un'OTA). Pannello C++: cancella il namespace "hmi"
  (WiFi, PIN, preferenze), non va riabbinato (riconosciuto dal MAC). Radio: niente.
  **ESP rete = PIN dimenticato** (scelta dell'utente: solo fisicamente sulla scheda, niente foro nella scatola, non si
  perde nulla): RST 5 volte → `webSetPin(DEFAULT_PIN)` (token cancellati) + evento avviso "PIN riportato a quello
  predefinito dalla scheda (RST premuto 5 volte)" (SRV). Gli impulsi del riavvio reciproco (≥ 10 min) non arrivano a 5.
  Manuale cap. 4 (PIN dimenticato) e 11 (tabella "Reset"), testi di Aggiungi su pagina e pannello.

### Più facile per chi non è esperto (2026-12-21, 10 punti concordati con l'utente; tutto scritto, compilato e provato sul PC, **niente caricato**, da provare uno per uno)
- **Installa dal browser**: `installa/index.html` (it/en, ESP Web Tools 10 da unpkg) + `tools/installa_sito.py` (un
  manifest di ESP Web Tools per scheda, `.bin` copiati nel sito: i file delle release non hanno CORS) +
  `.github/workflows/installatore.yml` (a ogni release pubblicata: `gh release download`, sito, GitHub Pages; una volta:
  Settings → Pages → Source = GitHub Actions). Indirizzo https://orlandil.github.io/ESP-Now-Home/. ESP rete =
  `rete-app-factory.bin` a 0 + `rete-page-littlefs.bin` a 0xC90000 (non quello da 16 MB), ESP-01S = il `.bin` completo.
  Niente Improv. Sito provato in Chromium con file finti; mai provato con una scheda.
- **Release**: `tools/rilascio.py <versione>` compila tutti gli ambienti con il prefix map, controlla `ENH_VERSIONE` in
  `lib/protocol/versione.h`, raccoglie `<env>.bin`, `<env>-factory.bin`, `rete-page-littlefs.bin`, `rete-app-factory.bin`,
  `rete-factory.bin` unito, stampante (factory unito a mano: il core 3.0.4 non lo fa) in `rilascio/<versione>/`
  (ignorata da git); si ferma se un `.bin` contiene il percorso della home del PC.
- **Aggiornamenti automatici** (`src/rete/aggiorna.*`): il task "aggiorna" chiede
  api.github.com/repos/orlandil/ESP-Now-Home/releases/latest (tls_turno, PSRAM) 2 min dopo l'avvio e ogni giorno; versione
  nuova → evento avviso una volta (NVS "agg"/"avvisata"). `aggiorna_tutto`: passi nodi (ambiente da tipo/batteria/ESP8266,
  saltati senza file, offline o con NVS "agg"/"n<id>" già = versione) → dispositivi WiFi (`/enh.json` tipo+chip →
  camera/camera_s3/citofono con X-Key, hmi con X-Pin, stampante; POST /api/ota, poi aspetta `rilascio` = versione) → radio
  → pagina (tiene automazioni.c, regole.json, file dei calendari) → ESP rete per ultima (riavvio). Nodi e radio attraverso
  `ota.cpp` dal loop() (prima otaCheckId). Un OTA a mano cancella la versione salvata (`aggiornaDimentica`). WebSocket
  `aggiorna_controlla/aggiorna_tutto/aggiorna_ferma`, evento/snapshot `aggiorna`. `/enh.json` ora ha `rilascio` e `chip`
  (annuncio.h). Pagina: Impostazioni → Sistema → **Aggiornamenti** prima sezione, banner "È disponibile..." (Più tardi =
  localStorage "aggVisto"); pannello C++: stessa sezione in Sistema (Aggiorna tutto con il PIN), riga nel riassunto.
  **Dispositivi rimasti indietro** (2026-12-23, bug trovato dall'utente: Campanello_Smart spento durante
  l'aggiornamento restava alla versione vecchia e, con l'ESP rete già nuova, "Controlla adesso" diceva "aggiornato" e
  nascondeva il pulsante): NVS "agg" `rim` (id, 0 = radio) + `rimver`. Li riempie il riepilogo (errore, fermato,
  spento/non risponde = `Passo.rimanda`) e ogni controllo, che legge `rilascio` in `/enh.json` dei dispositivi WiFi
  accesi; ne escono con la riuscita, "già aggiornato" o un OTA a mano (`aggiornaDimentica`). JSON `rimasti` = nomi solo di quelli **online adesso** (scelta
  dell'utente, 2026-12-24: niente avvisi per i dispositivi spenti; aggiornaPoll lo rimanda quando uno si accende); con
  l'ESP rete alla versione, `aggiorna_tutto` mette in piano solo loro (niente pagina/ESP rete). Primo avvio con questa
  funzione: lista ricavata dall'`esito` salvato (per nome).
- **Regole "Quando… allora…"** (`src/rete/regole.*`, scelta dell'utente: menu + codice C + "Trasforma in codice"):
  `/regole.json` (max 32, 4 azioni), GET/POST `/regole`, valutate in autoPoll dopo scriptTick (stessa pausa, stesso
  azzeramento), fronte di salita + giorni + "solo se" (buio/giorno/fascia), "da N minuti", soglia con isteresi;
  `regola_prova`. Pagina: </> → schede **Regole** / Codice C, finestra `#regDlg`; **In codice** scrive `regola_N()` prima
  di `void automazioni()` e la chiamata dentro, salva lo script, toglie la regola (codice controllato con PicoC compilato
  sul PC: giusto). Non sul pannello (scrivere automazioni resta sulla pagina).
- **Guida al primo avvio** nella pagina (`guidaDlg`: lingua, PIN, provincia, come aggiungere un dispositivo) quando il PIN è
  quello predefinito, non ci sono nodi e NVS "web"/"guida" non c'è; `guida_fatta`.
- **Copia di sicurezza** (`src/rete/copia.*`): `GET /copia` JSON con tutti i namespace NVS tranne net80211/phy/fabbrica/
  storico/misc/otadata + automazioni.c, regole.json, file dei calendari (base64); `POST /copia` ripristina nel loop
  (namespace cancellati e riscritti, seq della radio = massimo + 50 000 000), riavvio. Pagina: Impostazioni → Sistema →
  Copia di sicurezza.
- **Etichette QR** per l'ESP rete (`/etichetta`, `/etichetta.json` dalla rete di configurazione o con il token; link in
  Impostazioni → Rete → WiFi) e il pannello C++ (`src/hmi/configura.*`: `/etichetta`, `/api/stato`).
- **Avvisi sulla salute** (banner della pagina, striscia arancione del pannello): collegamento radio < 70 % o WiFi ≤ −82 dBm,
  poca memoria nell'ESP rete (`hb.mem` = `memoriaBassaKb()`, sotto 20 KB per 60 s), microSD dell'ESP rete < 5 % libera.
- **PIN dimenticato / reset unificato**: vedi "Reset unificato" sopra. 2026-12-22 (richiesta dell'utente): il LED dell'ESP rete conferma le pressioni (lampi bianchi = pressioni fino a lì, 3 verdi lunghi = PIN azzerato), contate all'inizio di setup().
- **Nodo caricato via USB = abbinamento** (2026-12-22, richiesta dell'utente): `lib/protocol/fw_usb.h` confronta lo SHA-256 dell'ELF (8 byte, NVS "fwusb") all'avvio a freddo; cambiato e non segnato "ota" da ota_rx.cpp → unpair (nodi C3, sensori; ESP-01S con ESP.getSketchMD5() e i file LittleFS fwmd5/daota). Primo avvio di un firmware con la funzione: solo salvato. L'ESP rete tiene nome e stanza (MAC noto) e, se dello stesso tipo, opts/route/thermoSrc/thermoKind/measKinds (pairAccept; prima un riabbinamento li azzerava). **Provato il 2026-12-22 su TEST_TERMOSTATO**: ricaricato via USB, RST×5 con i lampi del LED, orfano dopo la rimozione a scheda staccata; si è sempre fatto trovare.
- **Nodo orfano si fa trovare** (2026-12-22, richiesta dell'utente: una schedina provata a casa e consegnata a un altro deve farsi trovare subito): `lib/protocol/orfano.h`; un nodo alimentato abbinato (nodi, sensori da USB, ESP-01S) la cui radio non ha risposto entro 30 s dall'accensione, o da 11 min (STATE di prova dopo 10 min di silenzio), manda anche gli HELLO e accetta un PAIR_OK (unpair + abbinamento nuovo); qualunque messaggio cifrato valido della sua radio lo ferma. Nodi a batteria esclusi.
- **Primo avvio del pannello dal telefono** (`src/hmi/configura.*`, `telefono.cpp`): AP "ESP-NOW-Home-Pannello-XXXX" con la
  sua password casuale (`apPassword("hmiap")`, resta col reset di fabbrica), pagina `/configura` che si apre da sola (WiFi,
  PIN, ESP rete), due codici QR sullo schermo (lv_qrcode); accesa senza WiFi/PIN, con il PIN sbagliato o con il WiFi
  assente da 2 min, spenta 2 min dopo che tutto va; Impostazioni → Rete → "Configura dal telefono", Sistema → "Etichetta da
  stampare".

### Revisione di robustezza (2026-12-10, richiesta dall'utente: RAM, spazio, bug con l'uso intenso)
- Rivisti ESP rete (web, core, task, PicoC), radio, ricezione dei nodi, OTA, telecamere e pannello C++. Nessuna
  lunghezza dalla rete senza controllo; i tempi usano differenze di `millis()` (sicure dopo 49 giorni).
- **Contropressione del WebSocket** (web.cpp `inviaTesto`): un client con ≥ `WS_CODA_MAX` 12 messaggi in coda
  (telefono addormentato, rete lenta) si chiude invece di trattenerne fino a 32 (~20 KB di RAM interna) ciascuno; si
  ricollega e riceve la fotografia. Provato con un client che smette di leggere: chiuso, RAM interna stabile. Audio
  del citofono: al massimo `AUDIO_CODA_MAX` 6 frame in coda per chi ascolta (prima fino a 32 KB).
- **RAM interna**: `rt[]` (stato in tempo reale dei nodi, ~12 KB) nella PSRAM (`NodeRt* rt`, `coreMemoria()` per
  prima in setup(): la PSRAM non è pronta per i costruttori globali); allocazioni piccole di PicoC (`HeapAllocMem`) e
  testo dello script attivo nella PSRAM (erano calloc nella RAM interna 10 volte al secondo); corpo di `/auto` con
  ps_malloc. RAM statica 105 → 93 KB, interna libera 52 → ~65 KB. Tolta strdup() dallo string.h degli script (senza
  free() era sempre memoria persa).
  **Blocchi piccoli nella PSRAM** (2026-12-31, "memoria interna quasi esaurita" dopo ogni riavvio): le librerie Arduino
  hanno `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096`, quindi ogni blocco sotto 4 KB (pezzi di pagina, messaggi WebSocket)
  andava nella RAM interna mentre pagine e pannelli si ricollegavano insieme (4 pagine insieme: 37 → 7 KB). setup()
  chiama `heap_caps_malloc_extmem_enable(256)` prima di tlsTurnoBegin(): misurati 56 KB a riposo, 40 KB al minimo nella
  stessa prova, blocco più grande fermo a 31 KB. Task del ping di `wifi_vivo.h` 2560 → 3072 byte (sull'ESP rete ne
  restavano 344-488).
- **Controllo** (`src/rete/memoria.*`): info `wifi` con heap, heapMin (la più bassa dall'accensione), heapMax, psram,
  stack {gli 8 task più stretti: byte} (IDLE esclusi); riga "Memoria" in Impostazioni → Rete → WiFi; console
  `memoria`; un evento nello storico per accensione se la RAM interna scende sotto 16 KB o lo stack di un task sotto
  512 byte. Misurato sotto carico (calendari + elenco entità di HA): il task "calendario" aveva 1,1 KB liberi su 8 KB
  → ora 10 KB.
- **Usura della NVS della radio**: il seq anti-replay di ogni nodo si salva al massimo una volta al minuto
  (`SEQ_SAVE_MS`), non a ogni STATE (un motore in movimento ne mandava uno ogni 2 s: migliaia di scritture all'ora).
  Dopo un riavvio della radio si potrebbero ripetere gli STATE dell'ultimo minuto (solo stati vecchi, nessun comando).
- La prova di stress (console `stress`) non è più ricorsiva con la coda della radio piena. Citofono: `/api/pin`
  permette solo 45/48 (gli altri pin "liberi" sono audio e K2).
- Noti e accettati: `ws.client()` di AsyncTCP restituisce un puntatore che la libreria può liberare nel frattempo
  (corsa della libreria, rara); un download di `/storico/file` mentre il task della SD rimonta la scheda può fallire.

### Notifiche dell'iPhone sui pannelli (2026-12-31, chiesto dall'utente)
"Abbina il telefono" (nome scelto dall'utente): il pannello è un accessorio BLE che legge l'Apple Notification Center
Service (ANCS, NimBLE-Arduino, `src/hmi/ancs.*`, riquadro in `notifiche.cpp`). Un'integrazione tipo WhatsApp Web è
stata scartata (niente API ufficiale, rischio di blocco). Spento di serie (NVS "hmi"/"ancs"); cambiarlo fa ripartire
il pannello perché la pila parte solo all'avvio, prima del WiFi. Il limite è la memoria (SRAM interna, la PSRAM non
aiuta): col Bluetooth acceso i buffer di LVGL sono di 16 righe invece di 40 (`schermo.cpp`),
`heap_caps_malloc_extmem_enable(256)`, al massimo 1 collegamento BLE; circa 22-28 KB interni liberi col telefono
collegato. Protezioni (`ancsPartira()`): contano solo i blocchi veri durante l'avvio del Bluetooth (panic o
watchdog con "ancsProva" ancora acceso; staccate di corrente e riavvii voluti no), spento dopo 2 di fila; se 90 s dopo
l'avvio il WiFi non si collega con la rete visibile (un router che riparte dopo un blackout non è colpa del Bluetooth)
il pannello riparte una volta senza Bluetooth ("ancsSalta") e riprova col WiFi buono da 1 minuto e lo schermo non
toccato, spento dopo 3 di fila. I riavvii usano `riavvia()` (riavvio.h): `ESP.restart()` aveva bloccato un pannello.
Registro in RTC letto da `GET /api/ancs`. `{"cmd":"notifica_ponte"}` a ogni accesso dice all'ESP rete chi è il ponte; se non è collegato,
`notifica_azione` va a tutti e la esegue solo il pannello col telefono. Provato sotto sforzo il 2026-12-31: il ponte
manda al più un messaggio ogni 250 ms (una raffica riempiva le code delle pagine e l'ESP rete le chiudeva,
WS_CODA_MAX), salta le notifiche PreExisting che l'iPhone rimanda a ogni collegamento e accorcia il testo perché il
comando resti sotto WS_MSG_MAX (400 byte: i testi lunghi con emoji si perdevano come "Comando troppo lungo"); l'annuncio
Bluetooth parte dopo il WiFi (telefono e WiFi che si collegavano insieme portavano il minimo a 8 KB, ora 11-15 KB).
`GET /api/ancs` dà anche le richieste di memoria fallite e quando si è visto il minimo; `[&riavvia=1]` riavvia. Solo
per le prove: `-DANCS_PROVA=1` (blocco finto all'avvio del Bluetooth) e `=2` (WiFi finto assente). Chiamate: Rispondi/Rifiuta
mentre squilla (cat 1), Riaggancia durante la chiamata (cat 12, lì niente "Nascondi", scelta dell'utente); niente voce
(l'S3 non ha il Bluetooth classico). Ponte: il pannello abbinato manda all'ESP rete (`notifica`, `notifica_via`, uid 0
= tutte), l'ESP rete le gira agli altri pannelli e alle pagine e rimanda `notifica_azione` all'ultimo client che ha
mandato una notifica. L'utente usa come ponte il pannello della Sala. Simbolo del Bluetooth accanto alla percentuale
della batteria (scelto da simulazioni), nel riposo in alto a destra. Provato davvero: messaggi e chiamate su
Laboratorio, Sala e pagina.

## Stato (2026-12-09)
Fatto e provato su hardware: protocollo e radio, ESP rete (registro, abbinamento), pagina web, OTA di tutte le schede
(anche dalla pagina), HMI su due pannelli ESPHome, automazioni (C++ e dalla pagina), casa/NTP/alba-tramonto,
telecamera S3 (diretta, archivio, abbinamento), Alexa in locale, accesso remoto con Tailscale, contatto reed a batteria,
nodo motore passo-passo (Super Mini, primo caricamento via USB su /dev/ttyACM0, taratura dalla pagina), relè ESP-01S
(firmware dedicato ESP8266, OTA incluso; prova di commutazione oraria 8-10/12: 91 OK, i 3 errori solo nella prima ora durante i riavvii, con
l'alimentazione separata), OTA a finestra verso i nodi, LED di stato, ventola, app sul telefono su iPhone, storico su microSD (grafici
ed eventi riletti dal pannello C++), citofono (K2, ascolto, parla con l'AEC dal PC, chiamata presa da una sola
postazione), pannello HMI C++ (dettaglio, abbinamento, impostazioni, grafici, eventi), meteo, calendari (i 3 calendari
dell'utente), bot Telegram, dispositivi di Home Assistant (2 interruttori). Prove fatte: stress 10000 comandi in 70 s senza perdite (latenza media 6,6 ms); OTA radio
~44 s, nodo C3 64 s (1 MB), ESP-01S 22 s (320 KB).
Fatto ma non ancora provato con l'hardware vero: nodo sensori, PIR, nodo termostato, app sul telefono su Android,
movimento della telecamera, MQTT con un Home Assistant vero (provato con un broker di prova e gli schemi di HA), rete a
maglia, MAC della radio conservato e copia dei dispositivi sulla microSD (ripristino), audio del pannello C++, una
conversazione vera col citofono dal telefono (serve HTTPS), cancellazione di registrazioni e log della telecamera e degli eventi dell'ESP rete (2026-12-09).

## Punti aperti
**Da provare (l'utente, quando ha l'hardware)**
- Nodo termostato: primo caricamento via USB (`nodo_termostato`), abbinamento, scelta del sensore, scatti con
  l'isteresi, relè spento dopo 5 min senza ESP rete; gli slot nuovi dell'HMI (compilazione e caricamento: OK).
- Nodo sensori con i sensori veri (riga "Sensori: ..." del monitor seriale), anche `_batt`; PIR.
- Nodo motore: slot HMI con la posizione, Alexa "al 30 %", posizione incerta dopo un blackout in movimento
  (finecorsa scelti dalla pagina, taratura automatica e accostamento: provati dall'utente, OK, 2026-11-30).
- Ventola: soglie a scatola chiusa (verso e modo automatico provati dall'utente, OK, 2026-11-30).
- App sul telefono su Android (iPhone: provata dall'utente, OK, 2026-11-30). Movimento della telecamera: sensibilità, raffica, automazione.
- Automazioni: tramonto, accendi_per, avviso, protezione crash.
- Collegamento della batteria della Super Mini (manuale: + al pin 5V): confermare con il reed a batteria.

**Da fare (software)**
- **Scatola principale** (decisioni dell'utente 2026-11-28): su un ripiano; basetta millefori 70 × 90 × 1,5 mm
  (dell'utente) con ESP rete e radio su pettini femmina (estraibili), UART/5 V/GND e HW-517 saldati sulla basetta;
  UPS 18650 Type-C dentro (già usato dall'utente, nessun buco all'intervento); niente fori per USB, BOOT, RST;
  guida di luce per il LED di stato dell'ESP rete; coperchio appoggiato con un bordo che lo centra, senza incastri
  né viti per ora. Proposta: antenne agli angoli opposti verso l'esterno, cella lontana dalle antenne, ventola
  estrattore in alto sul lato dell'ESP rete, feritoie in basso sul lato opposto, PETG (il PLA cede verso 55 °C).
  Disegno parametrico `case/Main box/main_box.scad` (OpenSCAD installato; Customizer: parte, mostra_coperchio,
  mostra_componenti, sezione). Misure in case/measurements.xlsx, foto in case/photos/. ESP rete = YD-ESP32-S3
  (VCC-GND, 63,5 × 28 con l'antenna che sporge ~7 mm, 2 USB-C su un lato corto, LED RGB a ~10 mm dalle USB); radio =
  DevKit 30 pin USB-C (53,3 × 28,5, fori 47 × 22). Antenne fuori dalla millefori (niente rame sotto). UPS = LX-2BUPS
  (2 × 18650 in parallelo sotto il circuito, USB-C sul bordo a ~24 mm dal fondo, uscita UPS+/UPS− impostata a 5 V,
  verificato dall'utente): tenuto da una culla di 4 angolari. Ventola 50 mm nel coperchio, a sinistra, subito davanti alla guida di luce del LED (prima le stava sopra: spostata il 2026-12-01, assert).
  Scatola ~116 × 138 × 46 mm. Portabatterie dal modello 3D dell'utente (case/models/LX-2BUPS.3mf, 2026-11-28):
  77 × 41 mm (culla allungata a 78,7 dopo la prima stampa di prova, 2026-11-29, e a 79,7 il 2026-12-01; fori della millefori a interasse 85,5 × 65,5, misurato), 7,8 mm dalla punta della USB-C, circuito a 21,4 mm dal fondo. Pettini femmina: 8,5 mm (standard, da
  confermare). Spigoli arrotondati (spigolo_r 3,5) e smussati (1,2); logo inciso 0,6 mm sul coperchio (parametro
  logo: inciso/rilievo/nessuno; il coperchio si stampa a faccia in giù, quindi inciso). Antenna esterna (2026-11-29, chiesta dall'utente: l'ESP rete ha il connettore IPEX): foro sfondabile da 6,5 mm (antenna_foro di case/Common) nel fianco destro accanto alla sua antenna, z 27 (dado tra l'antenna della scheda e il bordo del coperchio, con assert). Interruttore a bilanciere
  dell'utente (2026-11-29: foro 6,6 × 19, allargato a 7,1 × 19,5 dopo la stampa di prova il 2026-11-30; cornice 10 × 21, profondo 20) sulla parete davanti a destra dell'UPS, in
  verticale, parete assottigliata a 1,6 mm attorno; sul +5 V tra UPS+ e millefori (le celle si caricano anche da spento).
  Coperchio (2026-11-29, richiesta dell'utente): 2 linguette 12 × 2 mm sul lato dietro (ventola) in finestre della
  parete (gioco 0,6), ruota sullo spigolo interno della parete; la cima della parete dietro è scavata lungo il percorso
  (module spazzata, 0-45°). Controllo: parte="urto" con apertura=N (vuoto = nessun urto; provato 5-45°). Sul lato
  opposto (davanti, al centro) vite M3 × 10 in una colonnina a mensola sotto a 45° (proposta dell'utente, 2026-11-29;
  verificato: nessun urto con UPS e apertura). **Schede sulla griglia della millefori + dima 1:1** (2026-11-30, chiesta
  dall'utente): `millefori_griglia` [31, 26] a 2,54 centrata (contata dall'utente), `foro(i, j)`; file dei pettini a 25,4 mm
  (YD-ESP32-S3 dal modello STEP: 2 × 22, pin centrati sul circuito; DevKit 2 × 15 supposta uguale); primo pin della
  radio sulla colonna 0, `radio_pin1` 12,5 mm dal capo dell'antenna (stima) decide mf_pos[0] (millefori spostata di
  3,7 mm a sinistra, scatola uguale, colonnine al seguito); pin dell'ESP rete dalla colonna `rete_pin_i` 9 alla 30,
  file `rete_j` 14/24; radio file 0/10; pettine della SD colonna 1, j 18-23 (spostato dalla colonna 0 il 2026-12-12: la scheda usciva troppo dalla parete; `sd_scheda_sporge` portato a 2,5, ancora stimato; assert); foro del LED di stato da `led_da_usb` 13,5 / `led_spost` 8,3, trovati il 2026-12-12 guardando dal foro del coperchio stampato con 10 / 4.
  parte="dima" → `main_box_template.pdf/svg` (centrata sull'A4, pallini tolti sotto le scritte, righello da 50 mm, note
  sui collegamenti). Disegno **approvato dall'utente il 2026-11-29** (prima stampa = prova). Ventola
  spostata dentro il bordo del coperchio (prima lo toccava di 1 mm). File da stampare: `openscad -o "case/Main box/main_box_<parte>.3mf" -D 'parte="scatola"' -D mostra_componenti=false` (o coperchio). Dal 2026-12-18
  (richiesta dell'utente) tutte le scatole mostrano le schede in ogni vista tranne "stampa" (e dima/urto): per
  esportare un pezzo da solo serve `mostra_schede` / `mostra_scheda` / `mostra_componenti` = false.
  **Dimensione del logo** (2026-12-18, richiesta dell'utente: stampato si vede poco): `logo_largo` e `logo_prof` in ogni
  scatola (telecamera S3 anche `simbolo_largo`), ridotti a quello che ci sta (`logo_max`, scritto nella console).
  **Coperchi speculari corretti** (stesso giorno, visto dall'utente sulla scatola dei sensori stampata):
  "coperchio"/"stampa" usavano mirror([0,0,1]), che è una riflessione: scritte e aperture uscivano allo specchio (nodo
  C3, motore, stampante, relè ESP-01S, ESP32-CAM locale); ora rotate([180,0,0]). Mai mirror() per girare un pezzo. I
  file `_print.3mf` sono stati riesportati lo stesso giorno.
- **MiCS-5524** (sensore di gas CO/VOC; è il "mcs5524" chiesto all'inizio, scambiato per l'SCD40/41): **fatto nel
  software il 2026-11-30, l'utente non ha ancora il sensore** (da provare). Si attiva con `-DMICS_PIN=0` (riga commentata
  in [env:nodo_sensori]; non si riconosce da solo), CHIP_MICS5524 = 15, inviato come **M_GAS** come il BME680
  (resistenza del sensore in ohm, più alta = aria più pulita; se ci sono tutti e due vince il BME680): pagina, storico,
  `aria()`, HMI invariati. Modulo a 5 V, EN a GND, uscita con partitore 100k+100k su GPIO0 (MICS_DIV 2),
  Rs = MICS_RL·(MICS_VCC−Vout)/Vout con MICS_RL 47 kΩ **da controllare sul modulo vero**; prima misura 3 min dopo
  l'accensione; ignorato a batteria.
- **Logo per i disegni 3D** (2026-11-28, richiesta dell'utente): `case/Logo/logo_enh.scad` (`use <../Logo/logo_enh.scad>`,
  `logo_enh(largo)` simbolo + scritta, `logo_enh_simbolo(largo)`, 2D centrati: inciso o in rilievo con linear_extrude;
  almeno 45 mm di larghezza) con `case/Logo/logo_text.svg`; per altri CAD `case/Logo/logo_enh_2d.svg` / `.dxf` (100 mm).
- **Cartella case/** (ordinata dall'utente il 2026-11-29): una sottocartella per disegno (`Main box/`, poi
  `S3 camera/`, nodi...), `Logo/`, `Common/` (parti riusabili), `models/` (modelli STEP di altri, fuori da git),
  `ESP32-Cam tripod/` (treppiede Le_zap per la AI-Thinker, con l'orecchia per l'antenna dell'utente; CC BY, crediti nel suo README; fuori da git solo gli originali in Le_zap/),
  `photos/`, measurements.xlsx. I disegni usano `use <../Logo/...>`. Riordino del 2026-11-29 (con il permesso
  dell'utente): cancellati "3D Schede" e "3D Componenti" (file pieni di zeri: copiati da una cartella sincronizzata
  senza scaricarli) e i doppioni del modello dell'UPS in foto/ups. Mancano quindi ESP-01S e motore dell'utente.
- **Antenna esterna** (2026-11-29, richiesta dell'utente: predisposizione su tutte le telecamere): `case/Common/antenna_mount.scad`,
  foro 6,5 mm per SMA/RP-SMA da pannello (come l'orecchia dell'utente sulla scatola AI-Thinker), `antenna_orecchia()`
  esterna o `antenna_foro()` + `antenna_rinforzo()` nella parete con pellicola sfondabile da 0,4 mm.
- **Scatola della ESP32-S3-CAM** (2026-11-29, `case/S3 camera/s3_camera.scad`, da stampare e provare): la scheda
  è uguale a quella dell'ESP rete (detto dall'utente) → misure dal modello YD-ESP32-S3.step. Guscio aperto dietro
  (69 × 41,5 × 15,8) + retro con 4 viti M3 autofilettanti in colonnine accanto alla scheda; scheda stretta tra nervature
  e bordo del retro (tasca a ponte da 24 mm per microSD e componenti); sede quadrata del modulo camera dietro al foro
  dell'obiettivo (svasatura 45°); `obiettivo = "normale" | "grandangolo"` (moduli AliExpress: misure stimate, da
  controllare); apertura per le 2 USB-C; logo sul fianco, simbolo davanti; orecchia per l'antenna e passaggio
  sfondabile. Controllo urti con intersection(): nessuno. Stesso attacco a 2 dita stile
  GoPro del treppiede Le_zap (si riusano base, braccio, bullone M5 e dado; attacco ridisegnato, non copiato), logo,
  predisposizione per l'antenna esterna (sfondabile: la scheda dell'utente ha il WROOM-1 con **antenna stampata**,
  niente IPEX; serve per una futura scheda -1U). Dalle foto (case/photos/cam): niente pettini saldati, modulo camera sul
  flat appoggiato sulla schermatura del WROOM, antenna del modulo che sporge oltre il bordo (niente plastica spessa né
  metallo lì), microSD sotto vicino all'antenna, 2 USB-C (UART, OTG) + BOOT/RST all'altro capo.
- **Scatolina dei nodi C3** (decisa con l'utente il 2026-11-29; **USB e batteria approvate dall'utente lo stesso giorno**; versione USB DISEGNATA in `case/C3 node/c3_node.scad`,
  68 × 38 × 30, da stampare e provare; manuale cap. 6): su un mobile. Millefori 13 × 25 fori con la C3 **capovolta sotto**
  su pettini femmina (file i = 2 e 8, j = 1..8, USB verso j = 0; si toglie) e le prese **sopra** che escono dal
  coperchio piatto (sporgono 0,5 mm); 4 viti M3 × 20 negli angoli; feritoie basse e uscite sul coperchio dal lato
  della C3; fessura sotto per BOOT; dima 1:1 `c3_node_template.pdf/svg`; etichette e triangolino del VCC incisi; controllo
  urti con il volume dell'intersezione = 0. Prese a 3 pin nell'ordine VCC, segnale, GND. In origine: dentro
  solo la C3 Super Mini (pettini maschi saldati, senza base) su pettini femmina in una millefori
  (fili + pull-up 4,7 kΩ del DS18B20). **Sensori fuori**, innestati direttamente in pettini femmina incastrati in fessure
  della faccia sopra, all'estremità lontana dalla C3 (la scatola si scalda: i sensori di temperatura devono sporgere
  in aria). Prese: 3 × I2C 4 pin VCC-GND-SCL-SDA (l'ordine dei moduli dell'utente; gli altri con cavetti Dupont),
  1 × 3 pin DS18B20/DHT (GPIO10), 1 × 3 pin microfono (GPIO1), 1 × 3 pin PIR/reed (GPIO3). Antenna della C3
  all'estremità opposta, USB-C sul lato corto. Variante a batteria: parte sotto più alta per la base con il
  connettore della batteria + cella. **Fatta** (2026-11-29, `case/C3 node/c3_node_battery.scad`, 41 × 43 × 25):
  LiPo piatta sotto la base (5 mm, detto dall'utente), base su 4 dentini; pin G-V-S **a vista** (scelta dell'utente:
  sensori con Dupont F-F); sopra la C3 un ponte sorretto dai fianchi (tra pettini e C3 solo 1,7 mm: i Dupont della
  fila vicina ci devono stare, verificato); spina JST sotto la cornice; tunnel per la USB-C; 4 viti M3 × 12. La base è la
  "ESP32-C3 Expansion Board" (foto in case/photos/esp32 mini: pettini G-V-S a colori, piazzole B+/B−). Modello 3D
  in case/models (Sketchfab, CC-BY-SA, scala 1 unità = 5,40 mm): base 22,8 × 37,8 × 1,6, pettini G-V-S maschi ai
  due capi (8,8 mm sopra la base), C3 di traverso su pettini femmina (cima a 18,4 mm), USB-C e JST della batteria
  sullo stesso lato lungo, 2 fori di fissaggio. Manca il tipo di batteria.
- **Scatole dei relè ESP-01S** (2026-12-17, richiesta dell'utente con le foto delle sue due basette e il righello;
  DISEGNATE, `case/ESP-01S relay/esp01s_relay.scad`, Customizer `scheda` = `esp01s` ("ESP-01S Relay" con i morsetti a
  vite, 54,5 × 35 × 28) o `lc` (basetta più lunga con il microcontrollore STC e il pettine a 4 pin, 66 × 38 × 29:
  comanda il relè con comandi seriali, quindi nodo_esp01s non ci funziona), file `esp01s_relay_<scheda>_print.3mf`):
  **misure delle basette stimate dalle foto (± 1 mm), da controllare con il calibro**, tabella `basette()`. Basetta su
  due binari sotto i lati corti (saldature libere), 3 dentini, piolo del coperchio a 0,5 mm dal relè; morsetti verso la
  parete davanti, feritoie aperte in alto (la basetta entra con i fili già avvitati; una sola per esp01s, i cui morsetti
  distano 0,6 mm), linguette del coperchio che le chiudono fino ai fili, "230 V" / "5 V" incisi sul coperchio, occhielli
  per le fascette fuori; foro per il tasto RST a destra (esp01s); 4 M3 × 10, alette Ø 4. Controlli: `parte="urto"`,
  assert su colonnine delle viti contro feritoie e angoli della basetta. Manuale cap. 5 ("La scatola").
  **esp01s misurata con il calibro dall'utente** (2026-12-17, `misure_basette.md` con misure_esp01s/lc.png, solo in
  locale): circuito 36,5 × 25 × 1,0, morsetti 0,5-11 e 13,5-21 (ora due feritoie), relè 0-20 × 8,5-25 alto 16,
  ESP-01S 21-36,5 su tutta la larghezza (y 0-25), z 12,5-17 (non sporge), RST
  sul lato destro y 12 z 3, foro di fissaggio Ø 4,3 in (30, 21) → piolo dal fondo (campi nuovi della tabella:
  spessore, zoccolo, fori). Il pettine sotto l'ESP (2 × 4, all'estremità davanti) è stimato. **Misurata anche la `lc`** (stesso giorno):
  circuito 48 × 27,7, morsetti 1-16 e 34,5-44, relè 0,5-15,5 × 9-27,7 alto 17, ESP-01S 16-40,5 × 11-25,4 z 13-15,
  pettine a 4 pin 20,5-30 alto 10, niente fori di fissaggio; stimati spessore del circuito, zoccolo dell'ESP e chip STC.
- **Scatola del nodo motore** (richiesta dell'utente 2026-11-29; DISEGNATA lo stesso giorno, `case/Motor node/
  motor_node.scad`, 73 × 49 × 33, da approvare): C3 sulla base di espansione con LiPo sotto (l'utente ha provato
  più volte che la base con la batteria alimenta bene scheda e motore: nessuna modifica) + ULN2003 (35,1 × 31,5, fori
  Ø3 a 30,24 × 26,36, connettore del motore 8 × 20 alto 8,75 a 6,5 mm dal bordo dei LED). **Niente distanziali
  metallici** (l'utente non li ha): il modulo appoggia su 4 piedini stampati con perno e lo tengono giù nervature del
  coperchio. Spina del motore da uno scasso ad angolo (intaglio nella parete + coperchio: i Dupont sui pin arrivano a
  ~22 mm, il connettore a 12, quindi niente pozzo). Dupont F-F: GPIO4-7 → IN1-4, V/G → +/−; passaggio sfondabile
  per i finecorsa; 4 viti M3 × 10. Urti: solo i perni nei fori del modulo (voluti).
  **Alloggio della base della C3** (2026-12-18, richiesta dell'utente: niente la teneva in sede): `alloggio_base()`, 4
  angolari (`gioco_base` 0,3, invito in cima) + 2 pernini Ø 1,8 nei suoi 2 fori (`base_fori`: 2,44 mm dal bordo opposto
  alla USB, interasse 10,04, dal modello 3D e controllati sulla foto, non con il calibro). Il sostegno dei pernini toglie
  4,3 mm alla batteria: posto 18 × 34 × 5, oppure 25 × 31 (può sporgere sotto la JST); `perni_base = false` li toglie.
  Da stampare.
- **Logo anche sulla scatolina della ESP32-CAM AI-Thinker** (richiesta dell'utente 2026-11-29): è lo STL di Le_zap con
  l'orecchia dell'antenna dell'utente (case/ESP32-Cam tripod): import() + logo inciso, file solo locale.
  **Ridisegnata in OpenSCAD** (2026-12-15, richiesta dell'utente): `case/ESP32-Cam tripod/esp32_cam.scad` (derivata
  da "ESP32-CAM with tripod" di le_zap, CC BY, licenza vista dall'utente su Thingiverse il 2026-12-18), guscio con prese d'aria + retro a incastro con le dita GoPro +
  orecchia dell'antenna dell'utente + simbolo inciso; confrontata sezione per sezione con gli STL (stesse pareti, fori,
  nervatura e incastri entro ~0,1 mm); `dita_foro` 7,5 come l'originale (12,9 sulla scatola S3). File di stampa
  esp32_cam_print.3mf accanto. Anche il treppiede (stesso giorno): `treppiede.scad` = base a 3 gambe, braccio (2 + 3
  dita), vite "M5" stampata (passo 1,25, sdraiata) e pomello zigrinato col filetto interno (va bene anche una vite M5
  vera); parti curve unite da sezioni misurate ogni 4-10 mm, entro pochi decimi dagli STL; `treppiede_print.3mf`
  (tutti i pezzi, 2 viti e 2 pomelli).
  **Staffa a muro** (2026-12-18, richiesta dell'utente; da stampare): `staffa_muro.scad` + `staffa_muro_print.3mf`:
  placchetta 60 × 60 con 4 fori svasati (viti Ø 4, passo 46) e le 3 dita della base, più uno
  "snodo" corto con i due perni a 90° (i due snodi del braccio sono paralleli: senza, a muro non si gira a
  destra/sinistra); scatola, braccio, viti e pomelli invariati, 3 viti e 3 pomelli in tutto. Escursioni controllate con
  i solidi: destra/sinistra ±90°, braccio ±105°, scatola −90…+88°.
- Altri case stampati in 3D (nodi, motore, telecamera): inventario in CLAUDE.local.md, misure e foto in case/;
  modelli STEP delle schede in case/models/ (solo sul PC, fonti nel README). OpenSCAD → 3MF/STL; la prima stampa
  di ogni case è una prova.
- Possibili: velocità della ventola (PWM; l'utente dubita che serva, 2026-11-30: poco prioritaria), PAIR_OK con ECDH invece della chiave in chiaro.
- **Sicurezza** (revisione di sicurezza del 2026-11-30, concordata con l'utente):
  - Replay dopo un riavvio della radio: **fatto** il 2026-11-30 (la radio salva il seq da sé, vedi fase 1).
  - Password della rete di configurazione: **fatto** il 2026-11-30 (provato su ESP rete e telecamera). Non ricavata
    dal MAC (la rete trasmette il suo MAC e il codice è pubblico: chiunque la calcolerebbe): `lib/protocol/ap_pass.h`
    ne crea una casuale (12 caratteri a-z/2-9 senza 0/o/1/l/i, `xxxx-xxxx-xxxx`, esp_random() dopo WiFi.mode) la
    prima volta, NVS "appass" in "web" / "cam". Scritta sul monitor seriale a ogni avvio; ESP rete: JSON wifi
    `apSsid`/`apPass` (solo ai client con PIN/token), Impostazioni → Rete → WiFi con "scrivila su un'etichetta"; telecamera:
    `/api/stato` (con la chiave), riga in fondo alle impostazioni.

**Da fare (l'utente, rete di casa)**
- Prenotazione DHCP dell'Echo nel router (Alexa autorizza gli Echo per IP). ESP rete: prenotata dall'utente il
  2026-11-28. Telecamere: non serve (l'ESP rete legge il loro IP a ogni collegamento).

**Da decidere quando servirà**
- Schede definitive per radio e nodi. Quante telecamere, interne/esterne, intervallo delle foto.
- microSD sull'ESP rete: **fatto** (2026-11-29, vedi "Storico su microSD"). Copie degli script sulla SD: fatte il 2026-11-30.
- PIN a forza bruta (4 cifre, ~33 h per chi è già sulla WiFi): rischio accettato dall'utente il 2026-11-30, tolto dai
  punti (non riproporlo; nel capitolo Sicurezza del manuale resta tra i limiti noti).

**Note pratiche**
- Reed a batteria in progetto separato `reed_batt/` (custom_sdkconfig: core_dir ~/.platformio-reed, ~12 GB, prima
  compilazione ~1 h; `pio run -d reed_batt -t ota`). PC da 8 GB: non compilare altro in parallelo ("internal compiler
  error"; dopo un blocco rm -rf reed_batt/.pio/build).
- Hardware provato: ESP32-CAM AI-Thinker con PSRAM difettosa (scartata); seconda ESP32-CAM OK (OV3660, 4 MB PSRAM) ma
  WiFi scarso; telecamera definitiva ESP32-S3-CAM N16R8.
- Firefox con DNS su HTTPS non risolve i nomi .local: usare l'IP.
- 2026-12-04 ~22:10: la AI-Thinker "Telecamera Sala" ha perso tutta la NVS (WiFi, chiave,
  impostazioni) e la sua microSD non si monta (forse solo non formattata: inserita il 4/12 senza controllarla); stesso firmware che alle 21:41 funzionava. Sospetti cali di tensione
  durante le scritture (offline/online 22:01-22:02): l'utente aggiunge un condensatore sui 5 V. Da rifare: WiFi dal
  suo portale, nuovo abbinamento.
