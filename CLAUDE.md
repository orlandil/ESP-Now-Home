# ESP-NOW Home — contesto del progetto

Sistema domotico **completamente locale**, alternativa a Tuya Smart, **solo hardware ESP32** (sistema "monomarca").
Prospetto completo (sempre aggiornato): https://claude.ai/artifact/SaNFa6Yw6xBhHJG6HgFpik
Lingua del progetto: italiano (commenti, UI, documentazione).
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
- **HMI**: stesso display, libreria grafica e stile dei progetti `hmi_sala` dell'utente. Collegato via WiFi (WebSocket).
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
  ESP-NOW (limite 17 peer cifrati). Max 20 peer registrati: la radio li aggiunge/rimuove al volo.
- **UART** (radio ⇄ rete): 921600 baud 8N1. Pacchetto: 0xAA, lunghezza, tipo, payload, CRC16. Ogni pacchetto confermato.
- **WebSocket** (rete ⇄ browser/HMI): JSON, identico per web e HMI. Alla connessione snapshot completo, poi solo variazioni.
  Es: `{"cmd":"set","id":12,"on":true}` · `{"evt":"state","id":7,"temp":21.4,"hum":48}`. Accesso con PIN.

### Abbinamento
1. "Aggiungi dispositivo" da web/HMI → radio in ascolto 60 s.
2. Nodo nuovo (o reset tenendo il tasto 5 s) invia HELLO broadcast: MAC, tipo, capacità.
3. Web/HMI mostrano il dispositivo trovato (tipo, RSSI) → conferma, nome, stanza.
4. Radio invia PAIR_OK con ID e chiave → da lì comunicazione cifrata.
5. HELLO fuori dalla finestra di 60 s ignorati.

### Dispositivi iniziali
Relè 1 canale e multicanale (tasto fisico locale, stato dopo blackout configurabile),
temperatura/umidità (SHT31 o AHT20), PIR (AM312), contatto reed. Sensori: invio su variazione
(es. 0,3 °C) e comunque ogni 5 min; tensione batteria con avviso.

### Ambiente
PlatformIO + framework Arduino (core 3.x tramite pioarduino), un ambiente per scheda in `platformio.ini`,
libreria condivisa in `lib/protocol`.

**Manuale utente** (2026-11-28, richiesto dall'utente): `docs/manuale.md` (collegamenti con schemi a caratteri, pin,
primo avvio, abbinamento, automazioni, OTA). **Va aggiornato insieme al codice** quando cambiano pin, collegamenti,
procedure o funzioni delle automazioni.

### Logo (2026-11-28, scelto dall'utente)
- Cartella `logo/` (descrizione in logo/README.md, generatore `logo/genera.py` con Space Grotesk Bold in tracciati).
  Simbolo = "rete di nodi a forma di casa" (5 nodi blu petrolio, ESP rete arancio al centro), **invariato**; nome
  "ESP-NOW Home" con il simbolo WiFi dritto **sulla riga** (appoggiato alla linea di base, alto come le maiuscole),
  simbolo **all'inizio** della scritta. Colori: blu petrolio #0E7C86 (scuro #3FB8C1), arancio #F28C28, testo #14272A.
- Pagina web coerente: favicon/apple-touch-icon in `data/`, simbolo nell'intestazione, logo completo nell'accesso,
  neutri tendenti al blu petrolio, arancio = acceso, blu petrolio = pulsanti principali.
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
  La radio tiene l'ultimo seq dei nodi solo in RAM: dopo un suo riavvio un replay è possibile.

### Dettagli fissati nella fase 2
- UART radio GPIO17 TX / GPIO16 RX ⇄ ESP rete (S3) GPIO18 RX / GPIO17 TX, GND comune (pin in `uart_msgs.h`).
  I pin stampati TX/RX (UART0) restano liberi per caricamento e log.
- `UartLink` (`lib/protocol/uart_link.*`): payload = sessione (2 byte casuali per avvio) | seq | dati;
  ACK tipo 0, ritrasmissione dopo 20 ms fino a 5 volte, un pacchetto in volo, coda di 48.
- Messaggi in `uart_msgs.h`. La radio inoltra sempre HELLO, STATE nuovi, HEARTBEAT ed esiti dei comandi (U_RESULT con tag);
  la finestra di abbinamento, l'offline e i nomi li gestisce l'ESP rete.
- ESP rete: registro in NVS (namespace "rete": id, MAC, chiave, tipo, canali, confermato, nome, stanza).
  All'avvio e a ogni U_READY della radio manda U_PEER_SET di tutti i nodi + U_PEER_SYNC, poi CMD_GET ai relè.
  Chiavi generate con WiFi acceso (RNG hardware). La console seriale dei comandi è passata dalla radio all'ESP rete.

### Dettagli fissati nella fase 3
- Firmware rete diviso in `core` (registro, radio, abbinamento), `web` (WiFi, HTTP, WebSocket), `console` (seriale).
  I messaggi WebSocket passano da una coda FreeRTOS: il core gira solo nel task di loop().
- WiFi: credenziali in NVS (namespace "web"). Senza rete salvata o senza collegamento per 30 s si accende la rete di
  configurazione "ESP-NOW-Home" (password "espnowhome", portale captive su 192.168.4.1); da lì riprova il WiFi di casa
  ogni 2 min se nessuno è collegato. Dopo il collegamento la rete di configurazione resta 2 min, poi si spegne.
- Indirizzo fisso http://esp-now-home.local (mDNS). Pagina unica `data/index.html` (LittleFS, niente librerie esterne).
- Niente confirm()/alert() nella pagina: i mini-browser dei portali captive li bloccano in silenzio.
- Pagina (2026-11-27): impostazioni larghe fino a 640 px, una sezione per riquadro (.sect), campi affiancati che si
  restringono (min-width:0), nessuna barra di scorrimento visibile (scrollbar-width:none / ::-webkit-scrollbar).
  Dopo un otafs la pagina va ricaricata nel browser.
- Niente avviso "PIN predefinito" sulla pagina (tolto il 2026-11-26 su richiesta dell'utente). Il PIN usato da
  tools/ota.py: variabile ENH_PIN, altrimenti custom_ota_pin se presente, altrimenti il predefinito (vedi CLAUDE.local.md).
- Accesso: PIN (predefinito 1234, 4-8 cifre) → token casuale salvato nel browser (max 8 in NVS); 5 errori = blocco 1 min.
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
  (anche in PicoC). HMI: slot per ogni misura (enh:<id>/t|h|press|lux|co2|sound|gas|temp2), **non ancora compilato
  con ESPHome**. Compilato (USB e batteria), pagina provata con l'ESP rete simulato; sensori veri da provare.

### Aggiornamento del firmware senza cavo (OTA)
- Da PlatformIO (`tools/ota.py`, custom target): `pio run -e <ambiente> -t ota`, pagina `pio run -e rete -t otafs`.
  Nodi: scelto da solo se ce n'è uno solo adatto, altrimenti `--upload-port <id o nome>` (o `ENH_ID`).
  Indirizzo e PIN in `custom_ota_host` / `custom_ota_pin` ([env] di platformio.ini) o `ENH_HOST` / `ENH_PIN`.
  Dalla pagina: Impostazioni → Aggiornamento del firmware (file .bin + dispositivo, barra di avanzamento).
- HTTP sull'ESP rete: `POST /ota?dev=rete|fs|radio|<id>` (corpo = .bin, X-Token o X-Pin), `GET /ota/status`,
  `GET /ota/devices`; WebSocket `{"evt":"ota"}` e comando `ota_abort`; console `ota [annulla]`.
- ESP rete e pagina: scritte subito con Update (riavvio dopo 2 s). Radio e nodi: file in PSRAM (max 2 MB), poi a pezzi
  con conferma: radio via UART (U_RADIO_OTA, 240 byte), nodi via radio (U_NODE_OTA → MSG_OTA cifrato, 228 byte).
  Pacchetto OTA = op (BEGIN dimensione+MD5 / DATA offset+dati / END / ABORT); ricezione comune in `lib/protocol/ota_rx.*`.
  Pezzi ripetuti innocui; MD5 + verifica dell'immagine prima di attivarla; dopo 1 s di silenzio il dispositivo si riavvia.
  Tag con bit 0x8000 = OTA. Un aggiornamento alla volta. Nodo a batteria: lo riceve al risveglio dopo il suo STATE
  e resta sveglio (la radio lo considera sveglio per 2 s dopo ogni ACK OTA). Fermo da 30 s → annullato.
- Carta d'identità `ENH_FW_ID("ruolo", tipo, batteria)` (protocol.h) in ogni firmware, stampata all'avvio: l'ESP rete
  rifiuta un .bin di ruolo, tipo di nodo o alimentazione diversi. Firmware senza carta = compilato prima dell'OTA.
- Il primo caricamento del firmware con l'OTA va fatto con il cavo. FW_VERSION = 2.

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
- Prova di compilazione locale: ESPHome 2026.11.1 in un venv temporaneo, secrets finti.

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
- Casa (`src/rete/casa.*`): posizione in NVS "casa" (label, lat, lon) scelta dalla pagina (Impostazioni → Casa: 107
  province con le coordinate del capoluogo, o lat/lon precise); NTP (pool.ntp.org, time.inrim.it) con TZ
  CET-1CEST,M3.5.0,M10.5.0/3; alba/tramonto con l'algoritmo dell'Almanac for Computers (zenit 90,833°), verificato per
  Modena (25/11: 07:25 / 16:41). WebSocket: comando `casa`, evento `casa` (anche nello snapshot, con `auto`).
- **Automazioni dalla pagina (2026-11-27, provate sull'ESP rete)**: C interpretato con PicoC v2.3.2 (BSD-3) in
  `lib/picoc` (modifiche `#ifdef ENH_HOST`: solo ctype/math/stdbool/string, limite di istruzioni per giro
  `PicocStepBudget`, divisione intera per zero → errore, build -std=gnu11; vedi lib/picoc/README.md). Strato in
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
  spettatore, max 10 min), main.cpp (WiFi da NVS "cam", rete di configurazione "ESP-NOW-Home-Cam"/"espnowhome" come
  l'ESP rete, NTP, mDNS esp-now-home-cam.local), pagina.h (pagina di prova e scelta del WiFi).
- Chiave d'accesso camKey (vuota = libera): la imposterà l'ESP rete all'abbinamento (passo 2).
- OTA: `pio run -e camera -t ota` → POST /api/ota (controlla chip ESP32 e carta d'identità "camera"); host in
  custom_cam_host / ENH_CAM_HOST.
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
- Da fare: telecamere di HA in sola lettura.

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

### Accesso remoto (2026-11-28)
- **Scelta definitiva: Tailscale su Home Assistant** (provato dall'utente dal telefono il 2026-11-28: funziona).
  App Tailscale di HA: `advertise_routes: [192.168.1.0/24]` (prima era vuoto), `userspace_networking: false`,
  `snat_subnet_routes: true` (gli ESP vedono le richieste arrivare dall'IP di HA), `accept_routes: false`;
  route approvata nella console di Tailscale (Machines → HA → Edit route settings). Dal telefono: Tailscale acceso,
  l'IP dell'ESP rete. Limite: senza Home Assistant acceso niente accesso remoto (allora c'è il piano B).
- Piano B: server OpenVPN del router di casa (UDP, split tunnel "solo rete domestica") + DNS dinamico; dettagli in
  CLAUDE.local.md. Il file client .ovpn dà accesso a tutta la LAN: mai nel progetto né per email.
- Firmware verificato: nessun filtro per sottorete (vale per Tailscale e per i client OpenVPN); la pagina usa
  `location.host` per il WebSocket e l'IP per le telecamere. Il blocco dopo 5 PIN sbagliati (1 min) vale già per
  WebSocket e HTTP (/ota). Nessun port forwarding verso gli ESP: restano invisibili da internet.
- Da remoto i nomi .local (mDNS) non si risolvono: usare gli IP (in CLAUDE.local.md).
- Da fare: prenotazione DHCP nel router per ESP rete, telecamera ed Echo; spegnere l'OpenVPN del router se non serve.

## Piano per fasi (stato)
1. [x] **Protocollo e radio** — libreria comune, ESP radio, nodo relè comandato da monitor seriale.
   Provata su hardware il 2026-11-24: abbinamento e comandi OK; stress 10000 comandi in 70 s senza perdite
   (latenza min 4,4 / media 6,6 / max 47 ms); nodo spento → OFFLINE dopo 185 s, riacceso → subito online senza riabbinare.
2. [x] ESP rete — UART, registro, abbinamento. Provata su hardware il 2026-11-24: abbinamento dall'ESP rete, comandi, stress,
   riavvio dell'ESP rete (registro e stato conservati) e della radio (risincronizzata senza riabbinare).
3. [x] Pagina web — WebSocket, stanze, comandi, abbinamento. Provata su hardware il 2026-11-24: configurazione WiFi
   dalla rete ESP-NOW-Home, comandi sincronizzati su più dispositivi, abbinamento/modifica/rimozione, offline, riconnessione
   dopo riavvio, cambio PIN. Nota: Firefox con DNS su HTTPS non risolve .local (eccezione "local" o usare l'IP).
4. [~] Sensori — T/U, PIR, contatto, batteria (codice scritto e compilato, sensori non ancora disponibili).
   Provato il 2026-11-25: radio + rete aggiornate, relè ancora abbinato (registro convertito); `nodo_contatto` da USB con
   un filo GPIO3⇄GND: abbinamento e Chiuso/Aperto sulla pagina OK.
   2026-11-26: `nodo_contatto_batt` (da reed_batt/, deep sleep, pull-up interno, reed tra GPIO3 e GND) OTA e stato
   Aperto/Chiuso OK, automazione porta → "Prova" (quando/aperto/chiuso) OK.
   Da provare: PIR e i sensori del nodo "sensori" (riconoscimento automatico) quando arrivano, versioni `_batt`;
   `board_upload.after_reset = watchdog-reset` nell'ambiente rete (prima dopo il caricamento serviva il tasto reset).
   Il prospetto pubblicato non è ancora aggiornato con la fase 4.
4b. [x] OTA per tutte le schede. Provato il 2026-11-25: `nodo_contatto_batt` aggiornato via OTA in 94 s (~11 KB/s).
   Primo tentativo fermo al 59%: la radio ha perso la UART (riavvio? causa non trovata) e dopo il riavvio teneva i pezzi
   in coda aspettando il risveglio del nodo → ora i pezzi dopo BEGIN partono sempre (`otaFollowUp` nella radio).
   OTA dell'ESP rete OK (28 s). otafs: 2 fallimenti su 3 ("Nessun file ricevuto") → gara tra task sul controllo
   "trasferimento fermo" (millis() letto prima di lastData aggiornato dall'altro core, differenza senza segno enorme):
   corretto con confronto con segno (`upStalled()` in web.cpp): riprovato il 2026-11-25, tutto OK.
   2026-11-27/28: radio via OTA in 43 s (~23 KB/s), relè "Prova" in 93-103 s, poi comandi OK. Dopo il primo OTA del
   relè l'ESP rete risultava riavviata (causa non trovata; al secondo tentativo nessun riavvio). Per capirlo la pagina
   ora mostra in Informazioni "Accesa da" e il motivo dell'ultimo riavvio (wifiJson: uptime, reset, heap); dopo un
   riavvio dell'OTA (watchdog RTC) il motivo risulta "accensione". OTA dalla pagina web (relè) provato dall'utente il 2026-11-28: OK. Possibile accelerazione futura
   (ESP-NOW v2 con pacchetti più grandi o più pezzi in volo).
5. [x] HMI — integrazione nel progetto ESPHome `hmi_sala`. Provata il 2026-11-25: collegamento (mDNS), ricerca e abbinamento
   del relè del pannello dal display, dispositivi ESP negli slot, comandi slot ↔ pagina web sincronizzati, riconnessione.
6. [~] Automazioni (C++), casa (posizione, NTP, alba/tramonto): scritte e compilate il 2026-11-25. ← **SI PARTE DA QUI**
   Provato il 2026-11-26: firmware caricato, NTP sincronizzato, posizione Modena, alba 07:27 / tramonto 16:40.
   Automazione porta aperta/chiusa → relè provata OK. Da provare: tramonto, accendi_per, avviso, protezione crash.
   Telecamera, passo 1 (firmware da sola): provato il 2026-11-26 sulla ESP32-CAM. OTA della camera OK, log remoto
   /api/log, riavvio automatico della camera. La PSRAM della scheda "buona" è intermittente (memory test fallito anche
   collegata al PC) → ripiego senza PSRAM: 640×480, un buffer in DRAM (funziona, salva sulla microSD). WiFi pessimo
   (-83 dBm, 30% di pacchetti persi contro 0% dell'ESP rete): foto e diretta non arrivano. Sospetto: antenna
   (resistenza 0 Ω su u.FL senza antenna esterna). Da provare vicino al router / con antenna esterna. Consigliata
   comunque una ESP32-S3 CAM N16R8.
   Poi: telecamera passo 2 (integrazione), accesso remoto.
   Telecamera passo 1 e 2 completati e provati il 2026-11-27.
   Automazioni modificabili dalla pagina: fatte e provate il 2026-11-27.
   **Per ripartire**: prova e taratura del movimento della telecamera, telecamere di HA in sola
   lettura, prenotazioni DHCP (accesso remoto con Tailscale fatto il 2026-11-28); automazioni dell'utente (tramonto, accendi_per).

## Punti aperti
- **Riavvio delle ESP32-S3 N16R8 (ESP rete, telecamera S3)**: dopo esp_restart() a volte non ripartono (si bloccano con
  caratteri a caso sulla seriale; serve togliere corrente). `lib/protocol/riavvio.h` riavvia(): watchdog RTC come
  esptool watchdog-reset (NON deep sleep: con CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP il bootloader al risveglio
  riparte con il firmware vecchio e ignora l'OTA). ESP rete aggiornata e provata il 2026-11-27. Telecamera S3 aggiornata il
  2026-11-27 (tolta e ridata corrente una volta) e poi riavviata via OTA senza problemi. ESP_RST_WDT non conta come
  crash. ota_rx (nodi C3/radio ESP32) usa ancora ESP.restart().
- microSD sull'ESP rete: possibile (scheda uguale a quella della telecamera o lettore SD esterno) per registro eventi,
  storico sensori, copie degli script. Solo se servirà.
- **Idee dell'utente per dopo**: (1) app iOS/Android con logo e un po' di diagnostica per la pagina (PWA con icona
  "Aggiungi a schermata Home", oppure app WebView; iOS nativa richiede un account sviluppatore Apple);
  (2) Alexa: FATTA in locale (vedi "Alexa in locale").
  (1) **App = PWA (2026-11-28, scelta "senza complicazioni")**: `data/manifest.json` (nome "ESP-NOW Home", breve "Casa",
  icone icona-app-192/512, standalone) + meta apple-mobile-web-app-*; "Aggiungi a schermata Home" dall'indirizzo IP.
  Nessun service worker (serve HTTPS). Al ritorno in primo piano dopo > 20 s la pagina rifà il WebSocket.
  iPhone: Safari → Condividi → Aggiungi alla schermata Home (a tutto schermo anche in HTTP). Android/Chrome in HTTP:
  solo collegamento con la barra del browser; per l'app a tutto schermo chrome://flags → "Insecure origins treated as
  secure" con l'indirizzo dell'ESP rete. Caricata sull'ESP rete, da provare dall'utente sul telefono.
- **Ventola della scatola (FATTA il 2026-11-28, da collegare)**: `src/rete/ventola.*` sull'ESP rete. GPIO21 → modulo
  HW-517 (SIG/IN), GND in comune; ventolina 3 cm da 5 V o 12 V sull'uscita del modulo. Pin alto = accesa
  (`FAN_ACTIVE_HIGH`; verificare con il modulo vero). Sensore interno dell'S3 (`temperatureRead()`, media mobile, ogni
  2 s). Automatica: accesa sopra 55 °C, spenta sotto 47 °C, minimo 1 min accesa; oppure sempre accesa / spenta. NVS "fan".
  Sensore muto in automatico → accesa. Pagina: Impostazioni → Ventola (temperatura del chip, stato, soglie).
  WebSocket `fan` / evento `fan`. Misurato a scheda all'aria: 43,8 °C. Soglie da tarare a scatola chiusa.
  La radio (ESP32 classico) non ha un sensore affidabile: la sua temperatura non viene letta.
- **Nodo attuatore con motore passo-passo** (richiesta dell'utente 2026-11-28, da fare): nuovo tipo di nodo ESP-NOW che
  muove un **28BYJ-48 5 V** (driver ULN2003, 4 fili IN1-IN4 + 5 V a parte). Idee: comandi "vai a posizione %" /
  passi relativi / stop, velocità e corsa (passi per giro ~4096 in mezzo passo) configurabili, azzeramento (finecorsa
  facoltativo o posizione salvata in NVS), bobine spente da fermo (scalda e consuma), stato con posizione e "in
  movimento", automazioni (`muovi("Tenda", 50)`), Alexa come luce dimmerabile (luminosità = posizione %).
  Usi: tende/tapparelle leggere, valvole, mangiatoie, puntamento.
- **Case stampati in 3D per i dispositivi** (2026-11-28): contenitori per nodi, sensori, ESP radio + ESP rete,
  telecamere. Si parte **dopo che l'utente avrà dato l'inventario** di tutto l'hardware che ha in casa (schede, sensori,
  batterie, alimentatori, con le misure). Strada prevista: modelli parametrici OpenSCAD (`sudo apt install openscad`,
  non ancora installato) esportati in 3MF/STL; la prima stampa di ogni case è una prova da correggere.
- (FATTO il 2026-11-27, vedi "Automazioni dalla pagina") **Automazioni modificabili dalla pagina web**: oggi automazioni.cpp si modifica sul PC
  e si carica con `pio run -e rete -t ota`. Il C++ non si compila sull'ESP: strade possibili da valutare insieme —
  (a) editor nella pagina + compilazione su un PC/Raspberry Pi con PlatformIO (o un servizio di build) che poi fa l'OTA;
  (b) interprete di script sull'ESP rete (es. Berry, Lua, mJS/Elk o un C ridotto tipo PicoC) con le stesse funzioni di
  auto_api.h: modifiche immediate senza compilare, ma linguaggio diverso dal C++ e più lento.
- **"Flash" della scheda ESP rete**: la scheda (stessa famiglia della telecamera S3) non ha un flash; quasi certamente era
  il LED RGB SK6812 su GPIO48 rimasto acceso dopo il riavvio via software. Dal 2026-11-27 src/rete/main.cpp spegne
  all'avvio GPIO48 (rgbLedWrite) e il LED su GPIO2. Da verificare al prossimo OTA.
- Reed a batteria isolato: FATTO il 2026-11-26. `reed_batt/platformio.ini` (core_dir ~/.platformio-reed, ~12 GB, sorgenti
  ../src e ../lib, ota.py), comando `pio run -d reed_batt -t ota` (o -t upload / device monitor -d reed_batt);
  nodo_contatto_batt tolto dal platformio.ini principale. Prima compilazione ~1 h (PC da 8 GB: meglio non compilare altro
  in parallelo, altrimenti "internal compiler error"; dopo un blocco, rm -rf reed_batt/.pio/build).
- ESP8266 / ESP-01S come nodi: servirebbe un porting (SDK, ESP-NOW e cifratura diversi; ESP-01S ha 2 GPIO e non si
  sveglia da pin senza modifiche). Eventualmente più avanti, solo come nodi alimentati da rete.
- Modello, risoluzione e libreria grafica del display di `hmi_sala` (serve il codice esistente).
- Telecamere: quante, interne/esterne, intervallo tra le foto. Le due di HA (sala ed esterna, foto su :8081)
  restano come sono (l'utente non vuole caricarle di più): eventualmente solo lette dall'ESP rete.
  ESP32-CAM AI-Thinker dell'utente provata il 2026-11-26 con `camera_test` (src/camera_test, basetta MB):
  **PSRAM difettosa** (memory test: 25, poi 124694 scritture su 131072 fallite). Consigliata una ESP32-S3 CAM N16R8.
  Seconda ESP32-CAM (ESP32-D0WD-V3 rev 3.1, flash 4 MB) provata lo stesso giorno: PSRAM OK 4 MB, camera **OV3660** OK
  (800x600), microSD OK (4 GB FAT32, lettura/scrittura). Scheda completamente funzionante: prima telecamera.
- Scheda esatta per ESP radio e per i nodi.
