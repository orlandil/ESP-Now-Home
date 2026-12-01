<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="logo/logo-scuro.svg">
    <img src="logo/logo.svg" alt="ESP-NOW Home" width="420">
  </picture>
</p>

# ESP-NOW Home

🇬🇧 [English](README.md) · 🇮🇹 Italiano

Sistema domotico **completamente locale**, solo hardware ESP32: un'alternativa a Tuya Smart senza cloud.
Relè, sensori e telecamere si comandano da pagina web, pannello touch e Alexa. Tutto resta in casa: niente
account, niente server esterni, funziona anche senza internet.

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
          │                                         ├────▶│ pannello touch (HMI)│
          │ ESP-NOW                                 │     │ ESPHome             │
          │ (radio diretta, cifrata)                │     └─────────────────────┘
          ▼                                         │
 ┌──────────────────┐   UART (cavo)   ┌─────────────┴────┐  WiFi · Hue locale
 │    ESP radio     │◀───────────────▶│     ESP rete     │◀──────────────────▶ Amazon Echo (Alexa)
 │     (ESP32)      │  921600 baud    │    (ESP32-S3)    │
 │ solo ESP-NOW     │                 │ registro, pagina │  WiFi · HTTP
 └──────────────────┘                 │ automazioni, OTA │◀──────────────────▶ Telecamere
                                      └────────▲─────────┘                    (ESP32-S3-CAM)
                                               │
                                               │ router di casa
                                               │
                              Tailscale (app di Home Assistant)
                                               │
                                               ▼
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
| ESP rete ⇄ telecamere | **WiFi**, WebSocket per abbinamento e movimento, HTTP per foto, diretta (MJPEG) e archivio | Le immagini sono troppo pesanti per ESP-NOW |
| Fuori casa | **Tailscale** (VPN) tramite Home Assistant come subnet router | Nessuna porta aperta sul router: gli ESP restano invisibili da internet |
| Aggiornamenti | **OTA** dalla pagina o da PlatformIO: ESP rete diretta, radio via UART, nodi via ESP-NOW | Nessun cavo dopo il primo caricamento |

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

Le schermate si rifanno con `python3 tools/screenshot.py . docs/screenshot` (ESP rete simulato, nessun dato reale).

## Le schede

- **Nodi ESP-NOW** (ESP32-C3): relè (anche multicanale, tasto locale), PIR, contatto porta, un nodo "sensori" che
  riconosce da solo quelli collegati (AHT10/20, SHT3x/4x, HTU21D, BMP280, BME280/680, BH1750, SCD40/41, DS18B20,
  DHT22, MAX4466) e un nodo **motore passo-passo** (28BYJ-48) per tende e valvole, con taratura dalla pagina e
  finecorsa facoltativi, e un **termostato** (relè con soglia e isteresi, comandato da un qualsiasi sensore di
  temperatura scelto nella pagina). Sensori anche a batteria con deep sleep. Firmware dedicato per i moduli relè economici
  "ESP-01S Relay" (ESP8266). Messaggi cifrati AES-128-GCM con contatore anti-replay.
- **ESP radio** (ESP32): solo ESP-NOW, inoltra all'ESP rete via UART.
- **ESP rete** (ESP32-S3): registro, abbinamento, pagina web (WebSocket, PIN), automazioni in C++ o scritte dalla
  pagina (interprete PicoC), alba/tramonto, Alexa in locale (emulazione Hue), aggiornamenti senza cavo (OTA) di tutte
  le schede, storico di misure ed eventi su microSD (grafici e CSV), ventola della scatola comandata dalla
  temperatura del chip, LED di stato. La pagina si installa sul telefono come app.
- **Telecamere** (ESP32-S3-CAM): diretta, foto periodiche su microSD, archivio, rilevamento del movimento confrontando
  le foto, raffiche.
- **HMI**: componente esterno per ESPHome (cartella `hmi/`).
- **Contenitori** stampabili in 3D (`case/`, OpenSCAD parametrico): scatola principale per ESP rete, radio, ventola e
  UPS 18650; nodo C3 (USB e a batteria), nodo motore, telecamera S3.

<p align="center">
  <img src="case/overview.it.png" alt="I contenitori stampabili in 3D, tutti alla stessa scala" width="800">
</p>

**Come montarlo e usarlo** (collegamenti, primo avvio, automazioni): [manuale utente](docs/manual.it.md)
([English](docs/manual.md)).

**Sicurezza**: tutto locale (niente cloud, nessuna porta aperta, accesso da fuori solo con una VPN); messaggi radio
cifrati con AES-128-GCM, una chiave per nodo e un contatore anti-replay; pagina, HMI e OTA protette dal PIN con
blocco dopo i tentativi sbagliati. Cosa è protetto, i limiti noti e cosa fare: [manuale, capitolo 18](docs/manual.it.md#18-sicurezza).

Tutte le decisioni, i dettagli dei protocolli e lo stato delle fasi sono in [`CLAUDE.it.md`](CLAUDE.it.md).

## Compilare
PlatformIO + framework Arduino (core 3.x tramite pioarduino), un ambiente per scheda in `platformio.ini`
(`radio`, `rete`, `nodo_rele`, `nodo_esp01s`, `nodo_sensori`, `nodo_motore`, `nodo_termostato`, `nodo_pir`, `nodo_contatto`, `camera_s3`, ...). Il sensore porta a
batteria è un progetto a parte in `reed_batt/`.

```
pio run -e rete -t upload      # primo caricamento con il cavo
pio run -e rete -t ota         # poi senza cavo (PIN: variabile ENH_PIN o quello predefinito)
pio run -e rete -t otafs       # pagina web
```

Lingua del progetto: italiano. La pagina web si può vedere anche in inglese (⚙ → Lingua).
