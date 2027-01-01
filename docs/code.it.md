# ESP-NOW Home — guida al codice

🇬🇧 [English](code.md) · 🇮🇹 Italiano

Una mappa del codice sorgente per chi vuole leggerlo, modificarlo o ampliarlo. Ogni file sorgente comincia con un
commento che lo descrive nei dettagli; qui c'è il quadro d'insieme: cosa fa ogni parte e dove guardare. Le decisioni
di progetto, i dettagli dei protocolli e le prove fatte sono in [`CLAUDE.it.md`](../CLAUDE.it.md); come collegare e
usare il sistema è nel [manuale](manual.it.md).

## Indice
1. [Nomi nel codice](#1-nomi-nel-codice)
2. [Il quadro d'insieme](#2-il-quadro-dinsieme)
3. [Cartelle del progetto](#3-cartelle-del-progetto)
4. [Libreria comune (`lib/protocol`)](#4-libreria-comune-libprotocol)
5. [ESP radio (`src/radio`)](#5-esp-radio-srcradio)
6. [ESP rete (`src/rete`)](#6-esp-rete-srcrete)
7. [Pagina web (`data/index.html`)](#7-pagina-web-dataindexhtml)
8. [Nodi (`src/nodi`, `src/sensori`, `src/esp01s`)](#8-nodi)
9. [Telecamere e citofono (`src/camera`, `src/citofono`)](#9-telecamere-e-citofono)
10. [Pannello HMI C++ (`src/hmi`)](#10-pannello-hmi-c-srchmi)
11. [Componente ESPHome (`hmi/`)](#11-componente-esphome-hmi)
12. [Strumenti (`tools/`)](#12-strumenti-tools)
13. [Il viaggio di un comando](#13-il-viaggio-di-un-comando)
14. [Regole che il codice segue](#14-regole-che-il-codice-segue)
15. [Aggiungere qualcosa](#15-aggiungere-qualcosa)

## 1. Nomi nel codice

Nomi, commenti e messaggi sono in italiano; alcune parti più vecchie (il protocollo, la radio) usano nomi inglesi
(`nodes`, `sendCmd`, `onHello`). Due convenzioni: `rt[i]` è lo stato in tempo reale del nodo che sta in `nodes[i]`
nel registro; le funzioni `ui...()` mandano un cambiamento alla pagina e ai pannelli.

## 2. Il quadro d'insieme

```
Nodi ⇄ ESP-NOW ⇄ ESP radio ⇄ UART ⇄ ESP rete ⇄ WiFi ⇄ Browser / pannelli HMI / telecamere / citofono
```

- **Nodi** (ESP32-C3, ESP-01S): relè, sensori, motore, termostato. Parlano solo ESP-NOW, cifrato (AES-128-GCM,
  una chiave per nodo).
- **ESP radio** (ESP32): inoltra tra ESP-NOW e UART. Gestisce ACK, ritrasmissioni, duplicati e rete a maglia, ma
  non decide niente. Tiene le chiavi solo in RAM, mandate dall'ESP rete.
- **ESP rete** (ESP32-S3 N16R8): il centro. Contiene il registro, l'abbinamento, la pagina web e il WebSocket, le
  automazioni, lo storico su microSD, i collegamenti (Alexa, MQTT, Telegram, Home Assistant), meteo e calendari, e
  l'OTA di tutte le schede.
- **Dispositivi WiFi** (telecamere, citofono, pannelli): parlano con l'ESP rete sullo stesso WebSocket della pagina
  (messaggi `dev_*`).

## 3. Cartelle del progetto

| Percorso | Cos'è | Ambienti PlatformIO |
|---|---|---|
| `lib/protocol/` | Libreria comune: formato dei messaggi, cifratura, collegamenti ESP-NOW e UART, ricezione dell'OTA | (usata da tutti) |
| `lib/picoc/` | Interprete C PicoC (BSD-3) con lo strato di ESP-NOW Home, per le automazioni scritte nella pagina | `rete` |
| `src/radio/` | Firmware dell'ESP radio | `radio` |
| `src/rete/` | Firmware dell'ESP rete | `rete` |
| `data/` | Pagina web (un solo file HTML), icone, manifest; va in LittleFS | `rete -t otafs` |
| `src/nodi/` | Nodi relè, motore e termostato | `nodo_rele`, `nodo_motore`, `nodo_termostato` |
| `src/sensori/` | Nodo sensori (riconoscimento automatico), PIR, contatto; USB o batteria | `nodo_sensori`, `nodo_pir`, `nodo_contatto`, `*_batt` |
| `src/esp01s/` | Relè e sensori su ESP-01S (ESP8266) | `nodo_esp01s`, `nodo_esp01s_sensori` |
| `src/camera/` | Firmware della telecamera (base anche del citofono) | `camera`, `camera_s3` |
| `src/citofono/` | Aggiunte del citofono: pulsante, codec audio, cancellazione d'eco | `citofono` |
| `src/camera_test/` | Prova dell'hardware di una ESP32-CAM | `camera_test` |
| `src/hmi/` | Firmware C++ del pannello Guition 4848S040 (LVGL) | `hmi` |
| `hmi/` | Componente esterno e pacchetti ESPHome, per i pannelli che restano su ESPHome | (compilato da ESPHome) |
| `reed_batt/` | Progetto PlatformIO a parte per il contatto a batteria (sdkconfig speciale) | `-d reed_batt` |
| `stampante/` | Progetto PlatformIO a parte: S2 Mini host USB verso la stampante 3D (core 3.0.4, `core_dir` suo); vedi stampante/README.it.md | `-d stampante` |
| `tools/` | OTA, schermate, generatori di caratteri, emoji e logo del pannello | |
| `finder/` | Programma per PC (Go: Windows, Mac, Linux) che trova in rete i dispositivi con una pagina web; vedi finder/README.it.md | `finder/compila.sh` |
| `case/` | Scatole da stampare in 3D (OpenSCAD) | |
| `docs/` | Manuale, questa guida, schermate | |

## 4. Libreria comune (`lib/protocol`)

| File | Contenuto |
|---|---|
| `protocol.h` / `.cpp` | Formato dei messaggi ESP-NOW (`MsgHeader` + payload + tag GCM da 8 byte), tipi di messaggio (`MSG_HELLO`, `MSG_CMD`, `MSG_STATE`, `MSG_ACK`, `MSG_HEARTBEAT`, `MSG_OTA`, `MSG_RELAY`), tipi di nodo, comandi (`CMD_*`), payload (`RelayState`, `SensorsState`, `MotorState`, `ThermoState`...), `protoBuild()` / `protoCheck()` / `protoDecrypt()` con AES-128-GCM tramite PSA Crypto, carta d'identità del firmware `ENH_FW_ID`. |
| `protocol_nomi.cpp` | Nomi e unità dei tipi di nodo, delle misure e dei chip (compilato anche nel firmware ESP8266). |
| `espnow_link.*` | ESP-NOW su canale fisso, coda di ricezione, peer aggiunti e tolti al volo (ESP-NOW ne permette 20). |
| `maglia.h` | Rete a maglia, parte dei nodi: inoltra o apre `MSG_RELAY`, impara la strada verso la radio, manda diretto, tramite un ripetitore o in broadcast. Un salto al massimo. |
| `seq_counter.h` | Contatore di sequenza che non si ripete mai: blocchi riservati in NVS, memoria RTC per i nodi a batteria. |
| `uart_frame.*` | Pacchetto UART: `0xAA, lunghezza, tipo, payload, CRC16`. |
| `uart_link.*` | Collegamento UART affidabile: sessione, seq, ACK, 5 ritrasmissioni, un pacchetto in volo. |
| `uart_msgs.h` | Messaggi tra radio ed ESP rete (`U_READY`, `U_HELLO`, `U_STATE`, `U_CMD`, `U_RESULT`, `U_PEER_SET`, `U_NODE_OTA`...), pin della UART e del riavvio reciproco. |
| `ota_rx.*` | Riceve un aggiornamento del firmware a pezzi (radio e nodi), controlla MD5 e immagine, poi riavvia. |
| `diag_comune.h` | Righe comuni del rapporto di diagnosi (acceso da, motivo del riavvio, memoria) e `diagSegnaRiavvio()`: il motivo di un riavvio voluto, scritto prima di `riavvia()`; `diagUltimoErrore()`: task, indirizzo e chiamate dell'ultimo crash salvato nella partizione coredump; `diagPreparaLog()` in `setup()`. |
| `riavvio.h` | `riavvia()`: riavvio affidabile con il watchdog RTC (le S3 a volte si bloccano dopo `esp_restart()`). |
| `reset_altra.h` | Radio ed ESP rete si riavviano a vicenda dal pin EN/RST dopo 10 minuti di silenzio; 3 minuti se l'ESP rete aveva annunciato il riavvio (`U_RETE_RIAVVIO`). |
| `ap_pass.h` | Password casuale della rete di configurazione, creata una volta per scheda. |
| `annuncio.h` | I dispositivi con una pagina web si fanno trovare: servizio mDNS `_esp-now-home._tcp` e `GET /enh.json` (tipo, nome, MAC, versione, rilascio, chip; senza chiave). |
| `versione.h` | `ENH_VERSIONE`, la versione pubblicata ("2.4.11") che gli aggiornamenti automatici confrontano con l'ultima release su GitHub; `tools/rilascio.py` la controlla. |
| `etichetta.h` | Pagina `/etichetta` da stampare, con i due QR generati nel browser (`qr()`): telecamere, citofono, stampante. |
| `wifi_prova.h` | Prova un'altra WiFi senza riavviare né spegnere la rete di configurazione; si salva solo se va (telecamere, citofono, stampante). |
| `orfano.h` | Un nodo alimentato e abbinato la cui radio non risponde (30 s dopo l'accensione, oppure 10 min di silenzio, con uno STATE come sonda) manda anche gli HELLO e accetta il PAIR_OK di un'altra ESP rete; usato da `src/nodi`, `src/sensori` (solo da USB) e `src/esp01s`. |
| `fw_usb.h` | Un nodo il cui firmware è cambiato senza arrivare via radio (caricato con il cavo USB) dimentica l'abbinamento all'avvio e si fa trovare dalla ricerca; `ota_rx.cpp` segna il firmware arrivato via radio. L'ESP-01S fa lo stesso con l'MD5 del firmware in `src/esp01s/main.cpp`. |
| `fabbrica.h` | Conta le pressioni di RST (5 di fila), lo stesso reset su tutti i dispositivi ESP32; cosa azzerare lo decide il firmware: impostazioni di fabbrica (telecamere, citofono, stampante, pannello C++), l'abbinamento (nodi), solo il PIN (ESP rete). L'ESP-01S conta le sue accensioni in `src/esp01s/main.cpp`. |

## 5. ESP radio (`src/radio`)

Un solo file, `main.cpp`.

- **Dai nodi** (`handlePacket`): HELLO, STATE, HEARTBEAT e ACK vengono controllati (decifrati, seq contro replay e
  duplicati), confermati e inoltrati all'ESP rete sulla UART.
- **Dall'ESP rete** (`onUart`):
  - `U_PEER_SET` / `U_PEER_SYNC` caricano il registro;
  - `U_CMD` e `U_NODE_OTA` vanno in coda per nodo (`enqueue`) e partono uno alla volta con le ritrasmissioni
    (`serviceTx`, `pumpTx`, `sendCurrent`);
  - `U_PAIR_OK` risponde a un HELLO.
- **Nodi che dormono**: i comandi per i nodi a batteria aspettano che il nodo si faccia sentire (`nodeAwake`).
- **Rete a maglia**: la strada di ogni nodo si impara (`learnPath`). I tentativi 1-4 usano la strada solita, i
  5-8 un broadcast dentro `MSG_RELAY`. Cambi di strada e messaggi persi vanno all'ESP rete come `U_LINK`.
- **Anti-replay dopo un riavvio**: l'ultimo seq di ogni nodo si salva in NVS al massimo una volta al minuto
  (`saveSeqs`).

## 6. ESP rete (`src/rete`)

`main.cpp` avvia i moduli e chiama i loro `...Poll()` da `loop()`. I lavori lunghi girano in task FreeRTOS propri
sul core 0 e si scambiano i dati con `loop()` tramite code di copie in PSRAM (vedi la [regola 1](#14-regole-che-il-codice-segue)).

| File | Cosa fa |
|---|---|
| `core.*` | Il cuore del sistema. **Registro** dei nodi in NVS (`nodes[]`, blocchi da 20, `loadNodes`/`saveNodes`), stato in tempo reale `rt[]` in PSRAM, **UART con la radio** (`onUart`: HELLO, STATE, HEARTBEAT, RESULT, LINK), **abbinamento** (`pairOpen`, `onHello`, `pairAccept`), **comandi** (`node*()` → `sendCmd` → radio, dispositivo WiFi o Home Assistant), online/offline, `radioSync()` a ogni avvio della radio, **dispositivi WiFi** (`wifiDev*()`), temperatura ai termostati. |
| `web.*` | WiFi (rete di casa, rete di configurazione con portale, risparmio durante il blackout), mDNS, server HTTP (pagina, `/ota`, `/auto`, `/regole`, `/copia`, `/etichetta`, `/storico/file`, `/calendario/file`), **WebSocket** `/ws`: accesso (PIN → token), `sendSnapshot`, `handleCmd` (tutti i comandi di pagina e pannelli), `handleDevCmd` (`dev_*` dei dispositivi WiFi), audio del citofono. **Il protocollo WebSocket completo è descritto in testa a `web.cpp`.** |
| `console.*` | Console seriale (115200): gli stessi comandi della pagina, più la diagnostica. |
| `ota.*` | OTA di radio e nodi: immagine in PSRAM, pezzi con conferma (finestra di 4 verso i nodi), ripresa, MD5, controllo della carta d'identità (`otaCheckId`). Firmware e pagina dell'ESP rete li scrive direttamente `web.cpp`. |
| `auto_api.h`, `auto_engine.cpp`, `automazioni.cpp` | Automazioni scritte in C++ dall'utente (`automazioni.cpp`): funzioni in italiano (`temperatura("nome")`, `accendi`, `quando`, `dopo_tramonto`...), motore, protezione dai crash, pausa. |
| `auto_script.*` + `lib/picoc` | Automazioni scritte nella pagina: le stesse funzioni in C interpretato da PicoC, 10 volte al secondo in `loop()`. |
| `regole.*` | Regole fatte con i menu della pagina ("quando… allora…", `/regole.json`): valutate direttamente con le stesse funzioni, stessa pausa; la pagina sa trasformare una regola in C. |
| `aggiorna.*` | Aggiornamenti automatici: controllo giornaliero dell'ultima release su GitHub, "aggiorna tutto" (nodi, dispositivi WiFi, radio, pagina, per ultima l'ESP rete) in un task suo. |
| `copia.*` | Copia di sicurezza: un file JSON con i namespace NVS e i file della pagina (`GET`/`POST /copia`), ripristino e riavvio. |
| `casa.*` | Posizione della casa, ora NTP, alba e tramonto. |
| `storico.*` | Storico su microSD: misure ogni 5 minuti, medie orarie, eventi, copie degli script, copia del registro; scrive in un task suo. |
| `alexa.*` | Alexa in locale: bridge Philips Hue emulato (SSDP + HTTP), solo gli Echo autorizzati. |
| `mqtt.*` | MQTT con la discovery di Home Assistant (spento di serie). |
| `telegram.*` | Bot Telegram: notifiche e comandi (spento di serie). |
| `ha.*` | Entità di Home Assistant come dispositivi, tramite l'API WebSocket di HA (spento di serie). |
| `tuya.*`, `tuyacloud.cpp` | Dispositivi Tuya in locale (protocollo 3.3-3.5, TCP 6668, annunci UDP); chiavi scaricate una volta dal cloud con il QR dell'app. |
| `shelly.*` | Dispositivi Shelly in locale, in HTTP (Gen1 `/status`, Gen2+ RPC), letti ogni 5 s; ricerca mDNS. Il task parte solo con il primo Shelly. |
| `liste.*` | Account Amazon (accesso non ufficiale, come Home Assistant): liste di Alexa con nuovi tentativi, annunci sugli Echo (`echoAnnuncia`, `annuncia()` delle automazioni), timer e sveglie. Una richiesta alla volta, nel turno HTTPS. |
| `camext.*` | Telecamere di altri sistemi: solo un elenco di indirizzi per la pagina. |
| `meteo.*` | Meteo da Open-Meteo (task HTTPS): adesso, 3 giorni e le loro ore; facoltativi qualità dell'aria e pollini (Open-Meteo) e allerte MeteoAlarm della regione (letto a pezzi con un filtro: il file è di circa 800 KB). |
| `calendario.*` | Lettore iCalendar (link o `.ics` caricati), solo il mese corrente, per pagina e pannelli. |
| `tls_turno.*` | Una connessione HTTPS alla volta; memoria di mbedTLS in PSRAM. |
| `gruppi.*` | Gruppi: più dispositivi mostrati come una scheda sola (nomi, etichette, quali in vista). |
| `ordine.*` | Ordine di stanze e dispositivi scelto dall'utente. |
| `ventola.*` | Ventola della scatola comandata dalla temperatura del chip. |
| `alimentazione.*` | Avviso di blackout (ingresso e batteria dell'UPS con partitori sull'ADC), deep sleep a batteria scarica. |
| `led.*` | LED RGB di stato. |
| `memoria.*` | Controllo di RAM interna e stack dei task; `memoriaBassaKb()` per l'avviso sulla salute della pagina. |

## 7. Pagina web (`data/index.html`)

Un solo file senza librerie esterne: HTML, CSS e JavaScript, servito da LittleFS.

- **Stato**: tutto quello che manda l'ESP rete sta nell'oggetto `S`. `S.nodes` arriva dallo snapshot e poi si
  aggiorna con gli eventi.
- **Disegno**: le funzioni `render...()` disegnano ogni parte (`renderRooms`, `renderPair`, `renderAgenda`, i
  gruppi delle impostazioni...).
- **Comandi**: `send({cmd: ...})` manda i comandi sul WebSocket.
- **Lingue**: il sorgente è scritto in italiano. Il dizionario `EN` traduce i testi fissi (`translateStatic`) e
  quelli costruiti dal codice (`T()`); `SRV` / `tr()` traducono con espressioni regolari i messaggi italiani del
  firmware. I blocchi lunghi sono scritti due volte con `data-l="it"` / `data-l="en"`.
- **Niente `alert()` / `confirm()`**: i browser dei portali captive li bloccano. Le conferme si fanno con un
  secondo tocco.
- **Prove**: `tools/screenshot.py` fa girare la pagina contro un'ESP rete simulata (dispositivi di esempio,
  telecamere e microSD finte). È il modo di provare le modifiche alla pagina senza hardware.

## 8. Nodi

**`src/nodi/main.cpp`** è il firmware comune dei nodi (C3): abbinamento, cifratura, ACK e ritrasmissioni,
heartbeat, rete a maglia, OTA, tasto e console seriale. Ogni tipo di nodo si aggancia con le stesse funzioni:
`hwBegin`, `hwPoll`, `execCmd`, `buildState`, `persistState`, `buttonShort`, `consoleCmd`.
- Gli agganci del relè stanno in `main.cpp` stesso.
- `motore.h`: motore passo-passo con accelerazione costante da un `esp_timer`, finecorsa, taratura.
- `termostato.h`: il relè si accende e si spegne da solo in base a una temperatura che manda l'ESP rete; si spegne
  dopo 5 minuti senza temperatura.

**`src/sensori/`** contiene i nodi sensore.
- `main.cpp`: invio a ogni cambio e ogni 5 minuti; deep sleep a batteria.
- `rileva.*`: riconosce i sensori I2C (AHT, SHT, HTU, BMP/BME, BH1750, SCD4x), DS18B20/DHT e il microfono dai
  registri di identità o dal CRC, non solo dall'indirizzo.

**`src/esp01s/`** è lo stesso protocollo su un ESP8266.
- `esp8266.*` sostituisce `lib/protocol`: `espnow.h`, GCM di BearSSL, LittleFS.
- `main.cpp` è il relè o (con `NODE_TYPE 6`) il nodo sensori, che riusa `src/sensori/rileva.cpp`.

## 9. Telecamere e citofono

`src/camera/` (vedi `camera.h`):

| File | Contenuto |
|---|---|
| `foto.cpp` | Camera, microSD, foto periodiche, archivio, pulizia, regolazioni dell'immagine, cancellazione delle registrazioni. |
| `movimento.cpp` | Movimento confrontando le foto (griglia 40×30 contro uno sfondo aggiornato piano, niente IA). |
| `http.cpp` | Porta 80 (pagina, foto, API, archivio, OTA) e porta 81 (diretta MJPEG). |
| `enh.cpp` | Collegamento WebSocket all'ESP rete come dispositivo WiFi (`dev_hello`, `dev_hb`, movimento, citofono). |
| `main.cpp` | WiFi, rete di configurazione, NTP, copia di riserva delle impostazioni. |
| `pagina.h` | La pagina della telecamera (archivio e impostazioni), in italiano e inglese. |

`src/citofono/citofono.cpp` trasforma una telecamera nel citofono: pulsante, codec ES8388 su I2C software, audio
I2S, suoneria, audio nei due sensi sul WebSocket dell'ESP rete, cancellazione d'eco di esp-sr.

## 10. Pannello HMI C++ (`src/hmi`)

LVGL 9 sul pannello Guition 480×480. Tutte le chiamate a LVGL stanno in `loop()`. I download HTTP (foto, storico)
girano in task e passano i risultati in buffer in PSRAM.

| File | Contenuto |
|---|---|
| `main.cpp` | Avvio, `loop()`, server HTTP (`GET /`, OTA, prova dell'altoparlante). |
| `schermo.*` | Schermo ST7701S (bus RGB + avvio su SPI a 9 bit), tocco GT911, retroilluminazione, rotazione, caratteri. |
| `rete.*` | WiFi, impostazioni in NVS, client WebSocket non bloccante verso l'ESP rete (`wsPoll`), dati (`nodi()`, `sistema()`, meteo, calendari). Ogni gruppo di dati ha un contatore dei cambi, così l'interfaccia ridisegna solo quello che è cambiato. |
| `ui.*`, `ui_int.h` | Home (tessere per stanza), riposo, dettaglio del meteo, calendario, foto, impostazioni, oggetti comuni. |
| `dettaglio.cpp` | Dettaglio a tutta pagina di un dispositivo (pressione lunga). |
| `abbina.cpp` | "Aggiungi dispositivo". |
| `configura.*` | Primo avvio senza tastiera sullo schermo: rete del pannello con una pagina che si apre da sola (`/configura`: WiFi, PIN, ESP rete) e la pagina dell'etichetta. |
| `telefono.cpp` | Codici QR sullo schermo: configura dal telefono, etichetta da stampare. |
| `ancs.cpp` | "Abbina il telefono": notifiche dell'iPhone via Bluetooth LE (ANCS, NimBLE), azioni, ponte verso l'ESP rete (`notifica`, `notifica_via`, `notifica_azione`), `GET /api/ancs`. |
| `notifiche.cpp` | Riquadro della notifica in cima allo schermo (tasti di chiamata e messaggio). |
| `sistema.cpp` | Impostazioni dell'ESP rete (collegamenti, ventola, alimentazione, PIN). |
| `diagnosi.cpp` | Impostazioni → Diagnosi, come nella pagina: evento "diag" dell'ESP rete, righe dei problemi in rosso, "Cerca di nuovo i sensori" se ne manca uno. |
| `storico.cpp` | Grafici ed eventi dalla microSD dell'ESP rete. |
| `liste.cpp` | Liste di Alexa (aggiungi, spunta, togli) e riquadro "Timer e sveglie", dai dati "liste" dell'ESP rete. |
| `gruppo.cpp` | Schermata di un gruppo (più dispositivi in una tessera sola). |
| `ordine.cpp` | Ordine di stanze e dispositivi. |
| `energia.cpp` | Come la pagina conta l'energia: il dispositivo sul contatore generale e quelli fuori dal riassunto. |
| `diagnosi.cpp` | Impostazioni → Diagnosi: quello che sa l'ESP rete di un dispositivo e il suo rapporto (CMD_DIAG), l'ultimo tenuto in memoria; chiesto da solo quando un dispositivo torna online. |
| `info.cpp` | Informazione a scelta della schermata di riposo (voci del menu e testo). |
| `finestre.cpp` | Finestre della tastiera e del PIN. |
| `foto.*` | Foto e diretta MJPEG delle telecamere (JPEG decodificato in un task). |
| `audio.*` | Audio del citofono: altoparlante sull'NS4168, microfono facoltativo con cancellazione d'eco. |
| `sensore.*` | Sensore di temperatura e umidità del pannello (AHT10). |
| `font_data.h`, `emoji_data.h`, `logo_data.h` | Generati dagli script `tools/hmi_*.py`. |

## 11. Componente ESPHome (`hmi/`)

Per i pannelli che restano su ESPHome:
- `components/espnow_home/` è un client WebSocket non bloccante nel `loop()` di ESPHome. Mette i dispositivi
  negli slot del pannello e può abbinare il relè del pannello come dispositivo WiFi.
- `pages/*.yaml` sono i pacchetti: pagina "Aggiungi", temperatura esterna, citofono, audio, citofono Xiaozhi.

## 12. Strumenti (`tools/`)

| Script | Uso |
|---|---|
| `ota.py` | Target `ota` / `otafs` di PlatformIO: sceglie la destinazione dall'ambiente e carica tramite l'ESP rete (radio, nodi) o direttamente (telecamere, pannello). |
| `screenshot.py` | Schermate e GIF del README con Playwright e un'ESP rete simulata. |
| `rilascio.py` | Compila tutti gli ambienti di una release e raccoglie i file con i nomi che cercano gli aggiornamenti automatici e l'installatore dal browser (`rilascio/<versione>/`). |
| `installa_sito.py` | Costruisce il sito "installa dal browser" (`installa/` + manifest di ESP Web Tools + i `.bin` della release); lo lancia `.github/workflows/installatore.yml` a ogni release, pubblicato su GitHub Pages. |
| `scatole.py` | `case/overview.png` / `overview.it.png`: tutte le scatole alla stessa scala (viste OpenSCAD + Playwright). |
| `hmi_font.py`, `hmi_emoji.py`, `hmi_logo.py` | Generano caratteri, emoji e logo del pannello come array C. |

## 13. Il viaggio di un comando

Esempio: dalla pagina si tocca un relè.

1. La pagina manda `{"cmd":"set","id":12,"on":true}` sul WebSocket.
2. `web.cpp` lo riceve nel task di AsyncTCP e lo copia in `wsQueue`. `webPoll()` in `loop()` chiama `handleCmd()`,
   che chiama `nodeSet()` in `core.cpp`.
3. `sendCmd()` sceglie la strada:
   - **nodo radio**: `U_CMD` sulla UART;
   - **dispositivo WiFi**: `dev_cmd` sul suo WebSocket;
   - **entità di Home Assistant**: `haComando()` → `call_service`.
4. La radio cifra un `MSG_CMD` e lo manda con le ritrasmissioni (diretto o tramite un ripetitore).
5. Il nodo lo esegue (`execCmd`), risponde con un ACK e un nuovo `MSG_STATE`. La radio inoltra `U_RESULT` e
   `U_STATE`.
6. `core.cpp` aggiorna `rt[i]` e chiama `uiNodeChanged(i)`. Ogni pagina e pannello riceve `{"evt":"node",...}`
   con il nuovo stato del dispositivo; lo stesso vale per MQTT, lo storico e le automazioni.

## 14. Regole che il codice segue

1. **Un solo padrone per ogni dato**: registro e stati dei nodi cambiano solo in `loop()`. Gli altri task
   (AsyncTCP, MQTT, HA, Telegram, SD, meteo) parlano con `loop()` tramite code di copie in PSRAM.
2. **La RAM interna è poca** (la usano WiFi, TCP e TLS). I buffer grandi o che durano vanno in PSRAM
   (`ps_malloc`, `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`).
3. **Mai bloccare `loop()`**: la UART con la radio vuole gli ACK entro 20 ms. Rete e SD lavorano nei task.
4. **I tempi si confrontano con differenze di `millis()`**, che restano giuste anche quando il contatore riparte
   da zero dopo 49 giorni.
5. **Usura della flash**: la NVS si scrive solo quando un valore cambia (prima si confronta o si calcola il CRC).
6. **I messaggi del firmware sono in italiano**; la pagina li traduce (`SRV`). Quando aggiungi o cambi un
   messaggio, aggiungi la traduzione in `data/index.html`.
7. **Tutto ciò che è facoltativo è spento di serie** (Alexa, MQTT, Telegram, Home Assistant, avviso di blackout).
8. **Ogni funzione della pagina c'è anche sul pannello C++**, tranne scrivere le automazioni.

## 15. Aggiungere qualcosa

- **Un nuovo comando per pagina e pannello**: gestiscilo in `handleCmd()` (`web.cpp`), descrivilo nel commento del
  protocollo in testa a `web.cpp`, aggiungi il pulsante in `data/index.html` (con i testi EN) e nel pannello
  (`src/hmi`).
- **Un nuovo tipo di nodo**: tipo e payload in `protocol.h`, agganci in un nuovo `src/nodi/<tipo>.h`, un ambiente
  in `platformio.ini`, gestione dello stato in `core.cpp` e il suo JSON in `nodeJson()` (`web.cpp`), la scheda nella pagina, tessera e dettaglio
  nel pannello.
- **Un nuovo collegamento** sull'ESP rete:
  - un suo `src/rete/<nome>.*` con task e code;
  - impostazioni in un suo namespace NVS, spento di serie;
  - JSON nello snapshot (`sendSnapshot`) e una sezione nelle impostazioni della pagina e in `sistema.cpp` del
    pannello;
  - per l'HTTPS, prendi il turno con `tlsPrendi()` / `tlsLascia()`.
- **Prova le modifiche alla pagina** con `python3 tools/screenshot.py . <cartella>` (ESP rete simulata) prima di
  caricarla con `pio run -e rete -t otafs`.
