<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="logo/logo-scuro.svg">
    <img src="logo/logo.svg" alt="ESP-NOW Home" width="420">
  </picture>
</p>

# ESP-NOW Home

🇬🇧 [English](README.md) · 🇮🇹 Italiano

<p align="center">
  <a href="https://orlandil.github.io/ESP-Now-Home/"><img alt="Installa dal browser" src="https://img.shields.io/badge/Installa%20dal%20browser-Chrome%20%2F%20Edge%20%C2%B7%20USB-2ea44f?style=for-the-badge"></a>
</p>

Sistema domotico **completamente locale**, solo hardware ESP32: un'alternativa a Tuya Smart senza cloud.
Relè, sensori e telecamere si comandano da pagina web e pannello touch; luci, tende e termostati anche a voce con
Alexa. Tutto resta in casa: niente account, niente server esterni, funziona anche senza internet.

**Per iniziare** non serve compilare niente: si installa dal browser su
[orlandil.github.io/ESP-Now-Home](https://orlandil.github.io/ESP-Now-Home/) (Chrome o Edge, cavo USB), poi l'ESP rete
tiene aggiornati tutti i dispositivi da solo con le nuove versioni pubblicate qui.

<p align="center"><img src="docs/screenshot/demo.it.gif" alt="La pagina web sul telefono: un relè acceso e spento, la soglia di un termostato alzata" width="300"></p>

<p align="center"><a href="https://github.com/orlandil/ESP-Now-Home/blob/video/video_it.mp4"><img src="https://raw.githubusercontent.com/orlandil/ESP-Now-Home/video/video_it.png" alt="La casa a cartone e la pagina web sul telefono: la porta si apre e arriva l'avviso" width="640"></a><br>▶ <a href="https://github.com/orlandil/ESP-Now-Home/blob/video/video_it.mp4">Guarda il video: 49 secondi</a></p>

## Perché non ESPHome + Home Assistant?

ESPHome e Home Assistant sono ottimi, e anche i pannelli touch ESPHome possono far parte di questo progetto. ESP-NOW Home fa una scelta
diversa: un sistema piccolo e autonomo in cui **la centrale è anch'essa un ESP32**.

- **Nessun server da tenere acceso**: niente Raspberry Pi, Docker o database. Due ESP32 in una scatola su una mensola
  (con un UPS) sono tutta la centrale; pagina, automazioni, Alexa e storico su microSD girano lì.
- **Nodi su ESP-NOW, non sul WiFi di casa**: rispondono in pochi millisecondi, i sensori a batteria si svegliano,
  inviano e tornano a dormire per mesi, e tutto funziona anche con il router spento o mentre lo cambi.
- **Cifratura per ogni nodo**: AES-128-GCM con una chiave per dispositivo e un contatore anti-replay che sopravvive ai
  blackout, sopra ESP-NOW (la cui cifratura nativa arriva a 17 dispositivi).
- **Un dispositivo nuovo in un minuto**: lo carichi una volta (anche dal browser), premi *Aggiungi dispositivo* nella pagina, gli dai un
  nome. Niente YAML per ogni dispositivo; gli aggiornamenti dopo vanno senza cavo, anche ai nodi a batteria, e le nuove
  versioni arrivano con un tasto dalla pagina.
- **Alexa in locale** senza skill né cloud (emula un bridge Hue: luci, tende e termostati; i sensori via MQTT),
  **automazioni in C** scritte nella pagina, telecamere con rilevamento del movimento confrontando le immagini.
- **MQTT** (facoltativo) con la **discovery di Home Assistant**: i dispositivi compaiono da soli in Home Assistant,
  Node-RED o openHAB, con i loro nomi e stanze.
- **Bot Telegram** (facoltativo): citofono con la foto, avvisi e batteria scarica sul telefono anche fuori casa, e
  comandi come `/accendi cucina` o `/foto`, senza aprire porte né VPN.
- **Dispositivi di Home Assistant** (facoltativo): luci, interruttori e sensori che stanno già in Home Assistant
  (Zigbee, Tuya, Shelly…) compaiono sulla pagina e sui pannelli e si usano nelle automazioni, con l'API WebSocket di
  Home Assistant (niente broker).
- **Dispositivi Tuya / Smart Life, in locale** (facoltativo): prese, interruttori e teleruttori già abbinati nell'app
  Smart Life si comandano dall'ESP rete sulla rete di casa (protocollo locale Tuya 3.3/3.4/3.5), senza cloud e senza
  Home Assistant; potenza, tensione e corrente diventano misure. Le chiavi le scarica l'ESP rete, una volta,
  inquadrando un QR con l'app, dalla pagina o dal pannello ([manuale, capitolo
  15](docs/manual.it.md#i-dispositivi-tuya--smart-life-in-locale)).
- **Dispositivi Shelly, in locale** (facoltativo): relè, prese e misuratori Shelly Gen1 e Gen2+ comandati in HTTP sulla
  rete di casa, senza cloud e senza chiavi: basta cercarli in rete o scriverne l'indirizzo.
- **Account Amazon** (facoltativo, accesso non ufficiale come in Home Assistant): le liste di Alexa (spesa, cose da
  fare) sulla pagina e sui pannelli, annunci sugli Echo dalle automazioni, timer e sveglie attivi degli Echo.
- **Stampante 3D via USB** (Ender 3 V3 SE, altre stampanti Marlin): una ESP32-S2 Mini da 3 € collegata alla USB della
  stampante fa da piccolo server di stampa come OctoPrint, senza Raspberry Pi. Si caricano i G-code dal browser sulla
  sua microSD, si stampa, si mette in pausa (l'ugello si parcheggia lontano dal pezzo), si cambiano velocità e flusso
  al volo, si preriscalda, si calibra il piatto, si modificano i parametri della stampante; se l'ESP32 si spegne a metà
  stampa riprende da sola. Compare anche in ESP-NOW Home (card, pannello, storico, Telegram "stampa finita",
  automazioni). Alcune funzioni sono ancora in prova. [Dettagli](stampante/README.it.md).
- **Trova dispositivi**: un piccolo programma per Windows, Mac e Linux (finora provato solo su Linux) che trova in rete telecamere, stampante e
  pannelli e ne apre la pagina, utile anche a chi ha solo una telecamera. [Dettagli](finder/README.it.md).

Se usi già Home Assistant puoi tenerlo: il sistema non ne ha bisogno, ma con MQTT i dispositivi ci compaiono da soli
([manuale, capitolo 15](docs/manual.it.md#mqtt-home-assistant-node-red-openhab)), e non lo intralcia (l'accesso da fuori passa
dalla VPN del router di casa, oppure dal componente Tailscale di Home Assistant).

## Come è fatta la rete

```
   NODI (ESP32-C3)                                              CHI LI USA
 ┌──────────────────┐                                     ┌─────────────────────┐
 │ relè 1-N canali  │                                     │ pagina web          │
 │ temperatura/umid.│                                     │ (PC, telefono)      │
 │ PIR (movimento)  │                               ┌────▶│                     │
 │ contatto porta   │                               │     └─────────────────────┘
 │ (anche batteria) │                               │ WiFi · WebSocket
 └────────┬─────────┘                               │     ┌─────────────────────┐
          │                                         ├────▶│ pannello touch (HMI)│  Bluetooth LE (facoltativo)
          │ ESP-NOW                                 │     │ firmware suo/ESPHome│◀──────────────── iPhone
          │ (radio diretta, cifrata)                │     └─────────────────────┘
          ▼                                         │
 ┌──────────────────┐   UART (cavo)   ┌─────────────┴────┐  WiFi · Hue locale
 │    ESP radio     │◀───────────────▶│     ESP rete     │◀──────────────────▶ Amazon Echo (Alexa)
 │     (ESP32)      │  921600 baud    │    (ESP32-S3)    │  WiFi · HTTP
 │ solo ESP-NOW     │                 │ registro, pagina │◀──────────────────▶ Telecamere (ESP32-S3-CAM)
 └──────────────────┘                 │ automazioni, OTA │  WiFi · Tuya in locale, Shelly in HTTP (facoltativi)
                                      │                  │◀──────────────────▶ prese e interruttori Tuya / Smart Life, Shelly
                                      │                  │  WiFi · MQTT, API WebSocket (facoltativo)
                                      │                  │◀──────────────────▶ Home Assistant, Node-RED, openHAB…
                                      │                  │  Internet · HTTPS (facoltativo)
                                      │                  │───────────────────▶ bot Telegram, account Amazon (liste, annunci)
                                      └──▲───────────▲───┘
                           WiFi di casa  │           │ WiFi di casa
                                         │ ┌─────────┴───────────┐
                                         │ │ Home Assistant con  │
                                         │ │ l'app Tailscale (o  │
                                         │ │ un PC sempre acceso)│
                                         │ └─────────┬───────────┘
                                         │           │
                                      ┌──┴───────────┴───┐
                                      │  router di casa  │
                                      └──┬────────────┬──┘
                 la VPN del router       │            │
               (OpenVPN, WireGuard…)     │            │
                                         ▼            ▼
                                      telefono fuori casa
```

In breve: i **nodi** parlano solo con l'**ESP radio**, che passa tutto all'**ESP rete** con un cavo.
L'ESP rete è l'unica scheda collegata al WiFi di casa: tiene l'elenco dei dispositivi, decide le automazioni
e offre i comandi a pagina web, pannello e Alexa.

## Tipi di connessione

| Tratto | Connessione | Perché |
|---|---|---|
| Nodi ⇄ ESP radio | **ESP-NOW** (WiFi 2,4 GHz senza router), pacchetti binari ≤ 250 byte, cifrati AES-128-GCM con contatore anti-replay, conferma e ritrasmissione | Niente router in mezzo: risposta in pochi millisecondi, consumi bassissimi (i sensori a batteria si svegliano, inviano e tornano a dormire), funziona anche se il WiFi di casa è giù |
| ESP radio ⇄ ESP rete | **UART** (3 fili: TX, RX, GND) a 921600 baud, pacchetti con CRC16 e conferma | ESP-NOW vuole un canale radio fisso, il WiFi di casa lo cambia quando vuole: separando le due schede ognuna tiene il suo |
| ESP rete ⇄ pagina web e HMI | **WiFi**, HTTP + **WebSocket** con messaggi JSON (stessi messaggi per pagina e pannello), accesso con PIN | Aggiornamenti istantanei su tutti gli schermi aperti, nessuna app da installare |
| ESP rete ⇄ Alexa | **WiFi**, l'ESP rete si presenta come un bridge Philips Hue (SSDP + HTTP) | Comandi vocali senza skill e senza cloud del produttore; solo gli Echo autorizzati |
| ESP rete ⇄ broker MQTT (facoltativo) | **WiFi**, MQTT 3.1.1 su TCP: stati in JSON, comandi semplici, discovery di Home Assistant | Home Assistant, Node-RED, openHAB… vedono e comandano i dispositivi; spento di serie |
| ESP rete ⇄ Home Assistant (facoltativo) | **WiFi**, API WebSocket di Home Assistant con un token a lunga durata: solo le entità scelte, `call_service` per i comandi | Dispositivi di altre marche già in Home Assistant usati come quelli ESP-NOW; spento di serie |
| ESP rete ⇄ dispositivi Tuya (facoltativo) | **WiFi**, protocollo locale Tuya 3.3/3.4/3.5 su TCP (AES, un collegamento sempre aperto per dispositivo), annunci UDP per trovarli; chiavi scaricate una volta dal cloud Tuya con il QR dell'app | Prese e interruttori già nell'app Smart Life usati senza cloud e senza Home Assistant; niente finché non se ne aggiungono |
| ESP rete ⇄ dispositivi Shelly (facoltativo) | **WiFi**, HTTP: Gen1 `/status` e `/relay`, Gen2+ RPC (`Shelly.GetStatus`, `Switch.Set`); ricerca mDNS | Shelly senza cloud, senza chiavi e senza Home Assistant; niente finché non se ne aggiungono |
| ESP rete ⇄ account Amazon (facoltativo) | **Internet**, HTTPS verso le API di Alexa con l'accesso del proprio account (non ufficiale, come Home Assistant), una richiesta alla volta | Liste di Alexa, annunci sugli Echo, timer e sveglie; spento di serie |
| ESP rete ⇄ Telegram (facoltativo) | **Internet**, HTTPS verso la Bot API di Telegram (è l'ESP rete che chiama, non entra niente) | Notifiche e comandi semplici sul telefono, anche fuori casa; spento di serie |
| iPhone ⇄ pannello HMI (facoltativo) | **Bluetooth LE**, Apple Notification Center Service (ANCS): il pannello è un accessorio abbinato, come uno smartwatch | Le notifiche del telefono (WhatsApp, messaggi, chiamate con rispondi / rifiuta / riaggancia) sugli schermi: un pannello si abbina e fa da ponte, l'ESP rete le passa agli altri pannelli e alla pagina; spento di serie |
| ESP rete ⇄ telecamere | **WiFi**, WebSocket per abbinamento e movimento, HTTP per foto, diretta (MJPEG) e archivio | Le immagini sono troppo pesanti per ESP-NOW |
| Fuori casa | Due strade separate, tutte e due una **VPN**: il server VPN del router di casa (OpenVPN, WireGuard…), oppure **Tailscale** con Home Assistant (o un altro computer sempre acceso) come subnet router | Gli ESP non sono mai esposti direttamente a internet; la VPN del router funziona anche senza Home Assistant |
| Primo caricamento | **Dal browser** (ESP Web Tools, sito del progetto su GitHub Pages) o da PlatformIO | Niente da installare sul computer |
| Aggiornamenti | **Automatici**: l'ESP rete controlla ogni giorno le release su GitHub e aggiorna tutto con un tasto; oppure **OTA** dalla pagina o da PlatformIO (ESP rete diretta, radio via UART, nodi via ESP-NOW) | Nessun cavo dopo il primo caricamento |

## Schermate

La pagina dell'ESP rete, da PC e da telefono (anche come app sulla schermata Home), con tema chiaro e scuro.
Dispositivi e nomi sono di esempio.

<p align="center">
  <img src="docs/screenshot/pc-casa-chiaro.png" alt="Pagina principale: stanze e dispositivi" width="640">
</p>

<p align="center">
  <img src="docs/screenshot/tel-accesso-scuro.png" alt="Accesso con il PIN" width="200">
  <img src="docs/screenshot/tel-casa-scuro.png" alt="Pagina principale sul telefono, tema scuro" width="200">
  <img src="docs/screenshot/tel-impostazioni-chiaro.png" alt="Impostazioni sul telefono" width="200">
</p>

| Automazioni scritte in C dalla pagina | Aggiungere un dispositivo |
|---|---|
| <img src="docs/screenshot/pc-automazioni-scuro.png" alt="Editor delle automazioni"> | <img src="docs/screenshot/pc-aggiungi.png" alt="Aggiungi dispositivo"> |
| **Telecamera** | **Impostazioni** |
| <img src="docs/screenshot/pc-telecamera.png" alt="Telecamera"> | <img src="docs/screenshot/pc-impostazioni.png" alt="Impostazioni"> |
| **Storico di un sensore** | **Storico eventi** |
| <img src="docs/screenshot/pc-storico.png" alt="Grafici di un sensore"> | <img src="docs/screenshot/pc-eventi.png" alt="Storico eventi"> |

Le schermate e la GIF animata si rifanno con `python3 tools/screenshot.py . docs/screenshot` (ESP rete simulato, nessun dato reale).

## Le schede

- **Nodi ESP-NOW** (ESP32-C3): relè (anche multicanale, tasto locale), PIR, contatto porta, un nodo "sensori" che
  riconosce da solo quelli collegati (AHT10/20, SHT3x/4x, HTU21D, BMP280, BME280/680, BH1750, SCD40/41, DS18B20,
  DHT22, MAX4466) e un nodo **motore passo-passo** (28BYJ-48) per tende e valvole, con taratura dalla pagina e
  finecorsa facoltativi, e un **termostato** (relè con soglia e isteresi, comandato da un qualsiasi sensore di
  temperatura scelto nella pagina). Sensori anche a batteria con deep sleep. Firmware dedicato per i moduli relè economici
  "ESP-01S Relay" (ESP8266). Messaggi cifrati AES-128-GCM con contatore anti-replay. **Rete a maglia**: i nodi a
  corrente fanno da ripetitori (un passaggio, strada imparata da sola o scelta nella pagina) per muri spessi e più
  piani, con la percentuale dei messaggi arrivati per ogni dispositivo.
- **ESP radio** (ESP32): solo ESP-NOW, inoltra all'ESP rete via UART.
- **ESP rete** (ESP32-S3): registro, abbinamento, pagina web (WebSocket, PIN), automazioni in C++ o scritte dalla
  pagina (interprete PicoC), alba/tramonto, Alexa in locale (emulazione Hue), aggiornamenti senza cavo (OTA) di tutte
  le schede, anche automatici dalle release su GitHub, storico di misure ed eventi su microSD (grafici e CSV), ventola della scatola comandata dalla
  temperatura del chip, LED di stato, meteo (Open-Meteo) e calendari (link iCal o file .ics) nella home della
  pagina, tema chiaro / scuro / automatico, disposizione a scelta (stanze, una stanza alla volta, calendario o energia
  al centro) e riquadri arrotondati, squadrati o grandi da parete. La pagina si installa sul telefono come app.
  Diagnosi di ogni dispositivo nelle impostazioni, anche quando è offline.
- **Telecamere** (ESP32-S3-CAM): diretta, foto periodiche su microSD, archivio, rilevamento del movimento confrontando
  le foto, raffiche. La pagina può mostrare anche telecamere di altri sistemi (es. ESPHome): anteprima e diretta.
- **Citofono** (la stessa ESP32-S3-CAM sulla sua scheda audio ES8388): lo squillo arriva con la foto a tutte le
  pagine, ai pannelli e alle chat Telegram; dalla pagina si ascolta e si parla (con la cancellazione dell'eco), e chi
  risponde per primo tiene la chiamata mentre le altre postazioni si chiudono.
- **HMI**: pannello touch Guition ESP32-S3-4848S040 con il suo firmware (`src/hmi/`, LVGL, senza Home Assistant):
  stanze e dispositivi, pagina di dettaglio per ogni dispositivo (nome, impostazioni, taratura, rimozione), aggiunta
  dei dispositivi, impostazioni come la pagina (Alexa e MQTT accesi/spenti, ventola, PIN), diretta delle telecamere,
  meteo, calendario, schermata di riposo, il sensore di temperatura del pannello come dispositivo, citofono con
  l'audio, notifiche dell'iPhone ("Abbina il telefono": messaggi e chiamate su tutti i pannelli e sulla pagina). Oppure componente esterno per pannelli ESPHome (cartella `hmi/`).
- **Contenitori** stampabili in 3D (`case/`, OpenSCAD parametrico): scatola principale per ESP rete, radio, ventola e
  UPS 18650; nodo C3 (USB e a batteria), nodo motore, telecamera S3, relè ESP-01S (due basette), scatola della stampante 3D.

<p align="center">
  <img src="case/overview.it.png" alt="I contenitori stampabili in 3D, tutti alla stessa scala" width="800">
</p>

**Come montarlo e usarlo** (collegamenti, primo avvio, automazioni): [manuale utente](docs/manual.it.md)
([English](docs/manual.md)).

**Com'è organizzato il codice**: [guida al codice](docs/code.it.md).

**Sicurezza**: tutto locale (niente cloud, nessuna porta aperta, accesso da fuori solo con una VPN); messaggi radio
cifrati con AES-128-GCM, una chiave per nodo e un contatore anti-replay; pagina, HMI e OTA protette dal PIN con
blocco dopo i tentativi sbagliati. Cosa è protetto, i limiti noti e cosa fare: [manuale, capitolo 18](docs/manual.it.md#18-sicurezza).

Tutte le decisioni, i dettagli dei protocolli e lo stato delle fasi sono in [`CLAUDE.it.md`](CLAUDE.it.md).

## Compilare
PlatformIO + framework Arduino (core 3.x tramite pioarduino), un ambiente per scheda in `platformio.ini`
(`radio`, `rete`, `nodo_rele`, `nodo_esp01s`, `nodo_esp01s_sensori`, `nodo_sensori`, `nodo_motore`, `nodo_termostato`, `nodo_pir`, `nodo_contatto`, `camera_s3`, `citofono`, `hmi`, ...). Il sensore porta a
batteria è un progetto a parte in `reed_batt/`; la stampante 3D via USB (server di stampa ESP32-S2 per stampanti Marlin) in `stampante/`.

```
pio run -e rete -t upload      # primo caricamento con il cavo
pio run -e rete -t ota         # poi senza cavo (PIN: variabile ENH_PIN o quello predefinito)
pio run -e rete -t otafs       # pagina web
```

**Installa dal browser**: apri [orlandil.github.io/ESP-Now-Home](https://orlandil.github.io/ESP-Now-Home/)
con Chrome o Edge, collega la scheda con un cavo USB e premi **Installa**: niente da installare sul computer. Poi
l'ESP rete controlla GitHub ogni giorno e aggiorna tutti i dispositivi con un tasto (*Impostazioni → Sistema →
Aggiornamenti*).

**Firmware già pronti**: ogni [release](https://github.com/orlandil/ESP-Now-Home/releases/latest) ha i file `.bin`
di ogni scheda. I `*-factory.bin` sono immagini complete per il primo caricamento via USB all'indirizzo 0x0 (es.
`esptool.py write_flash 0x0 rete-factory.bin`, oppure dal browser con l'[ESP Web Flasher di
Espressif](https://espressif.github.io/esptool-js/)); gli altri servono per gli aggiornamenti senza cavo dalla pagina
(*Impostazioni → Sistema → Aggiornamento del firmware*). Il manuale è [`docs/manual.it.md`](docs/manual.it.md).

Lingua del progetto: italiano. La pagina web si può vedere anche in inglese (⚙ → Generali → Lingua).

## Licenza

[MIT](LICENSE): puoi usarlo, modificarlo e costruirci sopra, anche per scopi commerciali, mantenendo l'avviso di
copyright. Le parti di altri mantengono la loro licenza: l'interprete PicoC in `lib/picoc` è BSD-3-Clause ([la sua
licenza](lib/picoc/src/LICENSE)), le librerie scaricate da PlatformIO (ArduinoJson, ESPAsyncWebServer, Adafruit, ...)
hanno le loro, e le lettere del logo sono disegnate dal font Space Grotesk (SIL Open Font License); il pannello C++
contiene i font Nunito e Noto Emoji (SIL Open Font License, `src/hmi/OFL*.txt`), le Material Design Icons (Apache 2.0)
e i simboli di DejaVu Sans (licenza Bitstream Vera, `src/hmi/LICENSE-DejaVu.txt`); il firmware della stampante usa la libreria USB
`stampante/lib/esp32-usb-serial` di Luc Lebosse (LGPL-2.1, [la sua licenza](stampante/lib/esp32-usb-serial/LICENSE)); la scatola e il
treppiede della ESP32-CAM sono adattati da "ESP32-CAM with tripod" di le_zap (CC BY 4.0, [crediti](case/ESP32-Cam%20tripod/README.it.md)).
