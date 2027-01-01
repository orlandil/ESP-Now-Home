# ESP-NOW Home — code guide

🇬🇧 English · 🇮🇹 [Italiano](code.it.md)

A map of the source code for developers who want to read, change or extend it. The code itself is written mostly
in Italian: names of files, functions and variables, comments and messages (some older parts, like the protocol and
the radio, use English names). This guide explains in English what each part does and where to look. Every source file starts with a comment that describes it in detail. Design decisions,
protocol details and test results are in [`CLAUDE.md`](../CLAUDE.md); how to wire and use the system is in the
[user manual](manual.md).

## Contents
1. [Reading the Italian code](#1-reading-the-italian-code)
2. [The big picture](#2-the-big-picture)
3. [Repository layout](#3-repository-layout)
4. [Shared library (`lib/protocol`)](#4-shared-library-libprotocol)
5. [ESP radio (`src/radio`)](#5-esp-radio-srcradio)
6. [ESP rete (`src/rete`)](#6-esp-rete-srcrete)
7. [Web page (`data/index.html`)](#7-web-page-dataindexhtml)
8. [Nodes (`src/nodi`, `src/sensori`, `src/esp01s`)](#8-nodes)
9. [Cameras and doorbell (`src/camera`, `src/citofono`)](#9-cameras-and-doorbell)
10. [C++ HMI panel (`src/hmi`)](#10-c-hmi-panel-srchmi)
11. [ESPHome component (`hmi/`)](#11-esphome-component-hmi)
12. [Tools (`tools/`)](#12-tools-tools)
13. [How a command travels](#13-how-a-command-travels)
14. [Rules the code follows](#14-rules-the-code-follows)
15. [Adding things](#15-adding-things)

## 1. Reading the Italian code

The names are plain Italian words. These are the ones you meet everywhere:

| Italian | English | Italian | English |
|---|---|---|---|
| rete | network (the ESP rete board) | nodo, nodi | node(s) |
| radio | radio (the ESP radio board) | registro | registry (paired devices) |
| abbina, abbinamento | pair, pairing | stanza | room |
| acceso / spento | on / off | accendi / spegni | switch on / off |
| comando | command | stato | state |
| misura | measurement | sensore | sensor |
| relè | relay | motore | motor |
| termostato, soglia, isteresi | thermostat, set point, hysteresis | ripetitore, maglia | repeater, mesh |
| telecamera | camera | citofono | doorbell (with intercom) |
| pannello, schermo | panel, screen | tocco | touch |
| pagina | web page | impostazioni | settings |
| storico | history (microSD) | evento | event |
| avviso | warning, notice | errore | error |
| scheda | board, card, microSD card (by context) | casa | home |
| ora, giorno, mese, anno | hour/time, day, month, year | alba / tramonto | sunrise / sunset |
| aggiorna, aggiornamento | update | riavvia, riavvio | restart |
| invia, manda / ricevi | send / receive | coda | queue |
| collega, collegamento | connect, connection | prova | test |
| ventola | fan | alimentazione, corrente | power supply, mains power |
| automazioni | automations | salva / carica | save / load |
| attiva / in pausa | active / paused | trovato | found |

Two conventions: `rt[i]` is the runtime state of the node at index `i` in the registry `nodes[i]`; `ui...()`
functions push a change to the web page and the panels.

## 2. The big picture

```
Nodes ⇄ ESP-NOW ⇄ ESP radio ⇄ UART ⇄ ESP rete ⇄ WiFi ⇄ Browser / HMI panels / Cameras / doorbell
```

- **Nodes** (ESP32-C3, ESP-01S): relays, sensors, motor, thermostat. They speak only ESP-NOW, encrypted
  (AES-128-GCM, one key per node).
- **ESP radio** (ESP32): forwards between ESP-NOW and the UART. It handles ACKs, retransmissions, duplicates and
  the mesh, but takes no decisions. It keeps the keys only in RAM, sent by the ESP rete.
- **ESP rete** (ESP32-S3 N16R8): the centre. It holds the registry, pairing, the web page and WebSocket, the
  automations, the history on microSD, the integrations (Alexa, MQTT, Telegram, Home Assistant), weather and
  calendars, and the OTA of every board.
- **WiFi devices** (cameras, doorbell, panels) talk to the ESP rete over the same WebSocket as the page
  (`dev_*` messages).

## 3. Repository layout

| Path | What it is | PlatformIO environment(s) |
|---|---|---|
| `lib/protocol/` | Shared library: message formats, encryption, ESP-NOW and UART links, OTA receiver | (used by all) |
| `lib/picoc/` | PicoC C interpreter (BSD-3) with the ESP-NOW Home layer, for automations written in the page | `rete` |
| `src/radio/` | ESP radio firmware | `radio` |
| `src/rete/` | ESP rete firmware | `rete` |
| `data/` | Web page (one HTML file), icons, manifest; uploaded to LittleFS | `rete -t otafs` |
| `src/nodi/` | Relay, motor and thermostat nodes | `nodo_rele`, `nodo_motore`, `nodo_termostato` |
| `src/sensori/` | Sensors node (auto-detection), PIR, door contact; USB or battery | `nodo_sensori`, `nodo_pir`, `nodo_contatto`, `*_batt` |
| `src/esp01s/` | ESP-01S (ESP8266) relay and sensors | `nodo_esp01s`, `nodo_esp01s_sensori` |
| `src/camera/` | Camera firmware (also the base of the doorbell) | `camera`, `camera_s3` |
| `src/citofono/` | Doorbell additions: button, audio codec, echo cancellation | `citofono` |
| `src/camera_test/` | Hardware test of an ESP32-CAM board | `camera_test` |
| `src/hmi/` | C++ firmware of the Guition 4848S040 panel (LVGL) | `hmi` |
| `hmi/` | ESPHome external component and packages, for panels that stay on ESPHome | (built by ESPHome) |
| `reed_batt/` | Separate PlatformIO project for the battery door contact (special sdkconfig) | `-d reed_batt` |
| `stampante/` | Separate PlatformIO project: S2 Mini as USB host to the 3D printer (core 3.0.4, own `core_dir`); see stampante/README.md | `-d stampante` |
| `tools/` | OTA uploader, screenshot generator, font/emoji/logo generators for the panel | |
| `finder/` | Computer program (Go: Windows, Mac, Linux) that finds the devices with a web page on the network; see finder/README.md | `finder/compila.sh` |
| `case/` | 3D-printable enclosures (OpenSCAD) | |
| `docs/` | User manual, this guide, screenshots | |

## 4. Shared library (`lib/protocol`)

| File | Contents |
|---|---|
| `protocol.h` / `.cpp` | ESP-NOW message format (`MsgHeader` + payload + 8-byte GCM tag), message types (`MSG_HELLO`, `MSG_CMD`, `MSG_STATE`, `MSG_ACK`, `MSG_HEARTBEAT`, `MSG_OTA`, `MSG_RELAY`), node types, commands (`CMD_*`), payloads (`RelayState`, `SensorsState`, `MotorState`, `ThermoState`...), `protoBuild()` / `protoCheck()` / `protoDecrypt()` with AES-128-GCM through PSA Crypto, the firmware identity card `ENH_FW_ID`. |
| `protocol_nomi.cpp` | Names and units of node types, measurements and sensor chips (also compiled into the ESP8266 firmware). |
| `espnow_link.*` | ESP-NOW on a fixed channel, receive queue, peers added and removed on the fly (ESP-NOW allows 20). |
| `maglia.h` | Mesh, node side: forward or unwrap `MSG_RELAY`, learn the path to the radio, send directly, through a repeater or broadcast. One hop at most. |
| `seq_counter.h` | Sequence counter that never repeats: blocks reserved in NVS, RTC memory for battery nodes. |
| `uart_frame.*` | UART packet: `0xAA, len, type, payload, CRC16`. |
| `uart_link.*` | Reliable UART link: session, seq, ACK, 5 retransmissions, one packet in flight. |
| `uart_msgs.h` | Messages between radio and ESP rete (`U_READY`, `U_HELLO`, `U_STATE`, `U_CMD`, `U_RESULT`, `U_PEER_SET`, `U_NODE_OTA`...), UART pins and mutual-reset pins. |
| `ota_rx.*` | Receives a firmware update in chunks (radio and nodes), checks MD5 and the image, then restarts. |
| `diag_comune.h` | Common lines of the diagnostics report (uptime, restart reason, memory) and `diagSegnaRiavvio()`: the reason of an intended restart, written before `riavvia()`; `diagUltimoErrore()`: task, address and calls of the last crash saved in the coredump partition; `diagPreparaLog()` in `setup()`. |
| `riavvio.h` | `riavvia()`: reliable restart through the RTC watchdog (S3 boards sometimes hang after `esp_restart()`). |
| `reset_altra.h` | Radio and ESP rete restart each other through the EN/RST pin after 10 minutes of silence; 3 minutes if the ESP rete announced the restart (`U_RETE_RIAVVIO`). |
| `ap_pass.h` | Random password of the configuration WiFi network, created once per board. |
| `annuncio.h` | Devices with a web page make themselves findable: mDNS service `_esp-now-home._tcp` and `GET /enh.json` (type, name, MAC, version, release, chip; no key needed). |
| `versione.h` | `ENH_VERSIONE`, the release version ("2.4.11") compared with the latest GitHub release by the automatic updates; `tools/rilascio.py` checks it. |
| `etichetta.h` | Printable `/etichetta` page (label) with two QR codes generated in the browser (`qr()`): cameras, doorbell, printer. |
| `wifi_prova.h` | Tries another WiFi without restarting or turning the configuration network off; it is saved only if it works (cameras, doorbell, printer). |
| `orfano.h` | A paired mains node whose radio does not answer (30 s after power-on, or 10 min of silence, with a STATE as a probe) also sends HELLO and accepts a PAIR_OK from another ESP rete; used by `src/nodi`, `src/sensori` (USB only) and `src/esp01s`. |
| `fw_usb.h` | A node whose firmware changed without arriving over the radio (loaded with the USB cable) forgets its pairing at start-up and shows up in the search; `ota_rx.cpp` marks the firmware that came over the radio. The ESP-01S does the same with the sketch MD5 in `src/esp01s/main.cpp`. |
| `fabbrica.h` | Counts the RST presses (5 in a row), the same reset on every ESP32 device; each firmware decides what it clears: factory settings (cameras, doorbell, printer, C++ panel), the pairing (nodes), only the PIN (ESP rete). The ESP-01S counts its own power-ons in `src/esp01s/main.cpp`. |

## 5. ESP radio (`src/radio`)

One file, `main.cpp`.

- **From the nodes** (`handlePacket`): HELLO, STATE, HEARTBEAT and ACK are checked (decrypted, seq against
  replays and duplicates), acknowledged, and forwarded to the ESP rete over UART.
- **From the ESP rete** (`onUart`):
  - `U_PEER_SET` / `U_PEER_SYNC` load the registry;
  - `U_CMD` and `U_NODE_OTA` are queued per node (`enqueue`) and sent one at a time with retransmissions
    (`serviceTx`, `pumpTx`, `sendCurrent`);
  - `U_PAIR_OK` answers a HELLO.
- **Sleepy nodes**: commands for battery nodes wait until the node speaks (`nodeAwake`).
- **Mesh**: the path per node is learned (`learnPath`). Attempts 1-4 use the usual path, 5-8 a broadcast wrapped
  in `MSG_RELAY`. Path changes and lost messages go to the ESP rete as `U_LINK`.
- **Anti-replay across restarts**: the last seq of each node is saved in NVS at most once a minute (`saveSeqs`).

## 6. ESP rete (`src/rete`)

`main.cpp` starts the modules and calls their `...Poll()` from `loop()`. Long jobs run in their own FreeRTOS tasks
on core 0 and exchange data with `loop()` through queues of PSRAM copies (see [rule 1](#14-rules-the-code-follows)).

| File | What it does |
|---|---|
| `core.*` | Heart of the system. **Registry** of nodes in NVS (`nodes[]`, blocks of 20, `loadNodes`/`saveNodes`), runtime state `rt[]` in PSRAM, **UART with the radio** (`onUart`: HELLO, STATE, HEARTBEAT, RESULT, LINK), **pairing** (`pairOpen`, `onHello`, `pairAccept`), **commands** (`node*()` → `sendCmd` → radio, WiFi device or Home Assistant), online/offline, `radioSync()` after every radio start, **WiFi devices** (`wifiDev*()`), thermostat temperature feed. |
| `web.*` | WiFi (home network, configuration network with captive portal, saving mode during a power cut), mDNS, HTTP server (page, `/ota`, `/auto`, `/regole`, `/copia`, `/etichetta`, `/storico/file`, `/calendario/file`), **WebSocket** `/ws`: authentication (PIN → token), `sendSnapshot`, `handleCmd` (every page/panel command), `handleDevCmd` (`dev_*` from WiFi devices), doorbell audio relay. **The full WebSocket protocol is described at the top of `web.cpp`.** |
| `console.*` | Serial console (115200): the same commands as the page, plus diagnostics. |
| `ota.*` | OTA of radio and nodes: image in PSRAM, chunks with ACK (window of 4 to the nodes), rewind, MD5, identity card check (`otaCheckId`). The ESP rete's own firmware and page are written directly by `web.cpp`. |
| `auto_api.h`, `auto_engine.cpp`, `automazioni.cpp` | Automations written in C++ by the user (`automazioni.cpp`): Italian API (`temperatura("name")`, `accendi`, `quando`, `dopo_tramonto`...), engine, crash protection, pause. |
| `auto_script.*` + `lib/picoc` | Automations written in the page: the same API in C interpreted by PicoC, run 10 times a second in `loop()`. |
| `regole.*` | Rules made with the page's menus ("when… then…", `/regole.json`): evaluated natively with the same API, same pause; the page can turn a rule into C. |
| `aggiorna.*` | Automatic updates: daily check of the latest GitHub release, "update everything" (nodes, WiFi devices, radio, page, ESP rete last) in its own task. |
| `copia.*` | Backup copy: one JSON file with the NVS namespaces and the page's files (`GET`/`POST /copia`), restore and restart. |
| `casa.*` | Home location, NTP time, sunrise and sunset. |
| `storico.*` | History on microSD: measurements every 5 minutes, hourly averages, events, script backups, registry copy; writes in its own task. |
| `alexa.*` | Local Alexa: emulated Philips Hue bridge (SSDP + HTTP), only authorised Echo devices. |
| `mqtt.*` | MQTT with Home Assistant discovery (off by default). |
| `telegram.*` | Telegram bot: notifications and commands (off by default). |
| `ha.*` | Home Assistant entities as devices, through HA's WebSocket API (off by default). |
| `tuya.*`, `tuyacloud.cpp` | Tuya devices locally (protocol 3.3-3.5, TCP 6668, UDP announcements); keys downloaded once from the cloud with the app's QR code. |
| `shelly.*` | Shelly devices locally, over HTTP (Gen1 `/status`, Gen2+ RPC), read every 5 s; mDNS search. The task starts only with the first Shelly. |
| `liste.*` | Amazon account (unofficial access, like Home Assistant): Alexa lists with retries, announcements on the Echos (`echoAnnuncia`, the automations' `annuncia()`), timers and alarms. One request at a time, in the HTTPS turn. |
| `camext.*` | Cameras of other systems: only a list of URLs for the page. |
| `meteo.*` | Weather from Open-Meteo (HTTPS task): now, 3 days and their hours; optional air quality and pollen (Open-Meteo) and MeteoAlarm warnings for the region (read in a stream with a filter: the file is about 800 KB). |
| `calendario.*` | iCalendar reader (links or uploaded `.ics`), current month only, for page and panels. |
| `tls_turno.*` | One HTTPS connection at a time; mbedTLS memory in PSRAM. |
| `gruppi.*` | Groups: several devices shown as a single card (names, labels, which ones are in view). |
| `ordine.*` | User's order of rooms and devices. |
| `ventola.*` | Enclosure fan driven by the chip temperature. |
| `alimentazione.*` | Power-cut warning (UPS input and battery through ADC dividers), deep sleep when the UPS battery is flat. |
| `led.*` | Status RGB LED. |
| `memoria.*` | Internal RAM and task stack monitoring; `memoriaBassaKb()` for the page's health warning. |

## 7. Web page (`data/index.html`)

A single file with no external libraries: HTML, CSS and JavaScript, served from LittleFS.

- **State**: everything the ESP rete sends is kept in the object `S`. `S.nodes` comes from the snapshot, then is
  updated by events.
- **Drawing**: `render...()` functions draw each part (`renderRooms`, `renderPair`, `renderAgenda`, the
  settings groups...).
- **Commands**: `send({cmd: ...})` sends commands over the WebSocket.
- **Languages**: the source is written in Italian. The `EN` dictionary translates fixed texts
  (`translateStatic`) and texts built in code (`T()`); `SRV` / `tr()` translate the firmware's Italian messages
  with regular expressions. Long blocks are written twice with `data-l="it"` / `data-l="en"`.
- **No `alert()` / `confirm()`**: captive-portal browsers block them. Confirmations use a second tap.
- **Testing**: `tools/screenshot.py` runs the page against a simulated ESP rete (example devices, fake cameras and
  microSD). This is the way to test page changes without hardware.

## 8. Nodes

**`src/nodi/main.cpp`** is the common node firmware (C3): pairing, encryption, ACK and retransmission,
heartbeat, mesh, OTA, button and serial console. Each node type plugs in through the same hooks: `hwBegin`,
`hwPoll`, `execCmd`, `buildState`, `persistState`, `buttonShort`, `consoleCmd`.
- The relay hooks are in `main.cpp` itself.
- `motore.h`: stepper motor with constant acceleration from an `esp_timer`, end stops, calibration.
- `termostato.h`: the relay switches on its own from a temperature sent by the ESP rete; it is off after 5 minutes
  without one.

**`src/sensori/`** holds the sensor nodes.
- `main.cpp`: send on change and every 5 minutes; deep sleep on battery.
- `rileva.*`: detects I2C sensors (AHT, SHT, HTU, BMP/BME, BH1750, SCD4x), DS18B20/DHT and the microphone by
  their identity registers or CRC, not only by address.

**`src/esp01s/`** is the same protocol on an ESP8266.
- `esp8266.*` replaces `lib/protocol`: `espnow.h`, BearSSL GCM, LittleFS.
- `main.cpp` is the relay or (with `NODE_TYPE 6`) the sensors node, reusing `src/sensori/rileva.cpp`.

## 9. Cameras and doorbell

`src/camera/` (see `camera.h`):

| File | Contents |
|---|---|
| `foto.cpp` | Camera, microSD, periodic photos, archive, cleanup, image adjustments, deletion of recordings. |
| `movimento.cpp` | Motion detection by comparing photos (40×30 grid against a slowly updated background, no AI). |
| `http.cpp` | Port 80 (page, photos, API, archive, OTA) and port 81 (MJPEG live view). |
| `enh.cpp` | WebSocket link to the ESP rete as a WiFi device (`dev_hello`, `dev_hb`, motion, doorbell ring). |
| `main.cpp` | WiFi, configuration network, NTP, settings backup. |
| `pagina.h` | The camera's own page (archive and settings), in Italian and English. |

`src/citofono/citofono.cpp` turns a camera into the doorbell: button, ES8388 codec over software I2C, I2S audio,
chime, two-way audio over the ESP rete's WebSocket, esp-sr echo cancellation.

## 10. C++ HMI panel (`src/hmi`)

LVGL 9 on the 480×480 Guition panel. All LVGL calls happen in `loop()`. HTTP downloads (photos, history) run in
tasks and hand results over through PSRAM buffers.

| File | Contents |
|---|---|
| `main.cpp` | Start-up, `loop()`, HTTP server (`GET /`, OTA, speaker test). |
| `schermo.*` | ST7701S display (RGB bus + 9-bit SPI init), GT911 touch, backlight, rotation, fonts. |
| `rete.*` | WiFi, settings in NVS, non-blocking WebSocket client to the ESP rete (`wsPoll`), data model (`nodi()`, `sistema()`, weather, calendars). Every group of data has a change counter, so the UI redraws only what changed. |
| `ui.*`, `ui_int.h` | Home (room tiles), rest screen, weather detail, calendar, photo, settings, shared widgets. |
| `dettaglio.cpp` | Full-page detail of a device (long press). |
| `abbina.cpp` | "Add device". |
| `configura.*` | First start without a screen keyboard: the panel's own network with a captive page (`/configura`: WiFi, PIN, ESP rete) and the label page. |
| `telefono.cpp` | QR codes on the screen: configure from the phone, label to print. |
| `ancs.cpp` | "Pair the phone": iPhone notifications over Bluetooth LE (ANCS, NimBLE), actions, bridge to the ESP rete (`notifica`, `notifica_via`, `notifica_azione`), `GET /api/ancs`. |
| `notifiche.cpp` | Notification card at the top of the screen (call and message buttons). |
| `sistema.cpp` | ESP rete settings (integrations, fan, power, PIN). |
| `diagnosi.cpp` | Settings → Diagnosi, as on the page: the ESP rete's "diag" event, problem lines in red, "Cerca di nuovo i sensori" when one is missing. |
| `storico.cpp` | Charts and events from the ESP rete's microSD. |
| `liste.cpp` | Alexa lists (add, tick, remove) and the "Timer e sveglie" box, from the ESP rete's "liste" data. |
| `gruppo.cpp` | Screen of a group (several devices in a single tile). |
| `ordine.cpp` | Ordering of rooms and devices. |
| `energia.cpp` | How the page counts energy: the main-meter device and the devices left out of the summary. |
| `diagnosi.cpp` | Settings → Diagnosi: what the ESP rete knows about a device and the device's own report (CMD_DIAG), the last one kept in memory; asked by itself when a device comes back online. |
| `info.cpp` | Rest screen's information of choice (menu entries and text). |
| `finestre.cpp` | Keyboard and PIN windows. |
| `foto.*` | Camera photos and MJPEG live view (JPEG decoded in a task). |
| `audio.*` | Doorbell audio: speaker on the NS4168, optional microphone with echo cancellation. |
| `sensore.*` | Panel temperature/humidity sensor (AHT10). |
| `font_data.h`, `emoji_data.h`, `logo_data.h` | Generated by the `tools/hmi_*.py` scripts. |

## 11. ESPHome component (`hmi/`)

For panels that stay on ESPHome:
- `components/espnow_home/` is a non-blocking WebSocket client in ESPHome's `loop()`. It exposes devices to the
  panel's slots and can pair the panel's relay as a WiFi device.
- `pages/*.yaml` are the packages: add-device page, outdoor temperature, doorbell, audio, Xiaozhi intercom.

## 12. Tools (`tools/`)

| Script | Use |
|---|---|
| `ota.py` | PlatformIO custom targets `ota` / `otafs`: chooses the destination from the environment and uploads through the ESP rete (radio, nodes) or directly (cameras, panel). |
| `screenshot.py` | Screenshots and the README GIF with Playwright and a simulated ESP rete. |
| `rilascio.py` | Builds every environment of a release and collects the files with the names the automatic updates and the browser installer expect (`rilascio/<version>/`). |
| `installa_sito.py` | Builds the "install from the browser" site (`installa/` + ESP Web Tools manifests + the release's `.bin`); run by `.github/workflows/installatore.yml` at every release, published on GitHub Pages. |
| `scatole.py` | `case/overview.png` / `overview.it.png`: every enclosure at the same scale (OpenSCAD views + Playwright). |
| `hmi_font.py`, `hmi_emoji.py`, `hmi_logo.py` | Generate the panel's fonts, emoji and logo as C arrays. |

## 13. How a command travels

Example: the user taps a relay on the page.

1. The page sends `{"cmd":"set","id":12,"on":true}` on the WebSocket.
2. `web.cpp` receives it in the AsyncTCP task and copies it into `wsQueue`. `webPoll()` in `loop()` calls
   `handleCmd()`, which calls `nodeSet()` in `core.cpp`.
3. `sendCmd()` chooses the path:
   - **radio node**: `U_CMD` over UART;
   - **WiFi device**: `dev_cmd` on its WebSocket;
   - **Home Assistant entity**: `haComando()` → `call_service`.
4. The radio encrypts a `MSG_CMD` and sends it with retransmissions (directly or through a repeater).
5. The node executes it (`execCmd`), answers with an ACK and a new `MSG_STATE`. The radio forwards `U_RESULT` and
   `U_STATE`.
6. `core.cpp` updates `rt[i]` and calls `uiNodeChanged(i)`. Every page and panel receives
   `{"evt":"node",...}` with the device's new state, and so do MQTT, the history and the automations.

## 14. Rules the code follows

1. **One owner per data**: the registry and node states change only in `loop()`. Other tasks (AsyncTCP, MQTT, HA,
   Telegram, SD, weather) talk to `loop()` through queues of copies in PSRAM.
2. **Internal RAM is scarce** (WiFi, TCP and TLS need it). Big or long-lived buffers go in PSRAM
   (`ps_malloc`, `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`).
3. **Never block `loop()`**: the UART to the radio needs ACKs within 20 ms. Network and SD work goes to tasks.
4. **Times use `millis()` differences**, safe across the 49-day wrap.
5. **Flash wear**: NVS is written only when a value changes (CRC or comparison first).
6. **Firmware messages are Italian**; the page translates them (`SRV`). When you add or change a message, add its
   translation in `data/index.html`.
7. **Everything optional is off by default** (Alexa, MQTT, Telegram, Home Assistant, power-cut warning).
8. **Every feature of the page also exists on the C++ panel**, except writing automations.

## 15. Adding things

- **A new command for the page and panel**: handle it in `handleCmd()` (`web.cpp`), document it in the protocol
  comment at the top of `web.cpp`, add the button in `data/index.html` (with EN strings) and in the panel
  (`src/hmi`).
- **A new node type**: add the type and payloads in `protocol.h`, the hooks in a new `src/nodi/<type>.h`, an
  environment in `platformio.ini`, state handling in `core.cpp` and its JSON in `nodeJson()` (`web.cpp`), the card in the page and the tile
  and detail in the panel.
- **A new integration** on the ESP rete:
  - its own `src/rete/<name>.*` with a task and queues;
  - settings in its own NVS namespace, off by default;
  - JSON in the snapshot (`sendSnapshot`) and a section in the page's settings and in the panel's `sistema.cpp`;
  - for HTTPS, take the turn with `tlsPrendi()` / `tlsLascia()`.
- **Test page changes** with `python3 tools/screenshot.py . <output folder>` (simulated ESP rete) before
  uploading with `pio run -e rete -t otafs`.
