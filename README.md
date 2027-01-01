<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="logo/logo-scuro.svg">
    <img src="logo/logo.svg" alt="ESP-NOW Home" width="420">
  </picture>
</p>

# ESP-NOW Home

🇬🇧 English · 🇮🇹 [Italiano](README.it.md)

<p align="center">
  <a href="https://orlandil.github.io/ESP-Now-Home/"><img alt="Install from the browser" src="https://img.shields.io/badge/Install%20from%20the%20browser-Chrome%20%2F%20Edge%20%C2%B7%20USB-2ea44f?style=for-the-badge"></a>
</p>

A **fully local** home automation system built only on ESP32 hardware: a cloud-free alternative to Tuya Smart.
Relays, sensors and cameras are controlled from a web page and a touch panel; lights, curtains and thermostats also
by voice with Alexa. Everything stays at home: no accounts, no external servers, and it keeps working without
internet.

**To get started** there is nothing to build: install it from the browser at
[orlandil.github.io/ESP-Now-Home](https://orlandil.github.io/ESP-Now-Home/) (Chrome or Edge, USB cable), then the ESP
rete keeps every device up to date by itself with the new versions published here.

The project language is Italian: the code comments and the board names stay in Italian. The web page can be shown
in English (⚙ → Generali → Lingua → English); the HMI panel stays in Italian. Two names
come up everywhere: **ESP rete** ("network ESP", the board on the home WiFi) and **ESP radio** (the board that only
speaks ESP-NOW).

<p align="center"><img src="docs/screenshot/demo.gif" alt="The web page on a phone: a relay switched on and off, a thermostat's target raised" width="300"></p>

<p align="center"><a href="https://github.com/orlandil/ESP-Now-Home/blob/video/video_en.mp4"><img src="https://raw.githubusercontent.com/orlandil/ESP-Now-Home/video/video_en.png" alt="A cartoon house and the web page on a phone: the door opens and a notice arrives" width="640"></a><br>▶ <a href="https://github.com/orlandil/ESP-Now-Home/blob/video/video_en.mp4">Watch the video: 49 seconds</a></p>

## Why not ESPHome + Home Assistant?

ESPHome and Home Assistant are excellent, and ESPHome touch panels can join this project too. ESP-NOW Home is a
different trade-off: a small, self-contained system where **the hub is itself an ESP32**.

- **No server to keep running**: no Raspberry Pi, no Docker, no database. Two ESP32 boards in a box on a shelf (with
  a UPS) are the whole hub; the page, the automations, Alexa and the history on microSD all run there.
- **Nodes on ESP-NOW, not on the home WiFi**: they answer in a few milliseconds, battery sensors wake up, send and
  sleep again for months, and everything keeps working when the router is off or being replaced.
- **Encrypted per node**: AES-128-GCM with a key per device and an anti-replay counter that survives power cuts,
  on top of ESP-NOW (whose native encryption is limited to 17 peers).
- **Add a device in a minute**: flash it once (also from the browser), press *Add device* on the page, give it a name. No YAML per device;
  later updates go over the air, also to battery nodes, and new versions arrive with one button on the page.
- **Local Alexa** without skills or cloud (Hue bridge emulation: lights, curtains and thermostats; sensors via
  MQTT), **automations in C** written in the page, cameras with motion detection by image comparison.
- **MQTT** (optional) with **Home Assistant discovery**: the devices show up by themselves in Home Assistant,
  Node-RED or openHAB, with their names and rooms.
- **Telegram bot** (optional): doorbell with the photo, warnings and low battery on the phone even away from home,
  and commands such as `/accendi kitchen` or `/foto`, without opening ports or a VPN.
- **Home Assistant devices** (optional): lights, switches and sensors already in Home Assistant (Zigbee, Tuya,
  Shelly…) show up on the page and the panels and can be used in the automations, through Home Assistant's WebSocket
  API (no broker).
- **Tuya / Smart Life devices, locally** (optional): plugs, switches and contactors already paired in the Smart Life
  app are controlled by the ESP rete over the home network (Tuya local protocol 3.3/3.4/3.5), without the cloud and
  without Home Assistant; their power, voltage and current become measures. The ESP rete downloads the keys once, when
  you scan a QR code with the app from the page or the panel ([manual, chapter
  15](docs/manual.md#tuya--smart-life-devices-locally)).
- **Shelly devices, locally** (optional): Shelly Gen1 and Gen2+ relays, plugs and meters controlled over HTTP on the
  home network, without cloud and without keys: search the network or type the address.
- **Amazon account** (optional, unofficial access as in Home Assistant): the Alexa lists (shopping, to-do) on the page
  and the panels, announcements on the Echos from the automations, the Echos' active timers and alarms.
- **3D printer over USB** (Ender 3 V3 SE, other Marlin printers): a €3 ESP32-S2 Mini plugged into the printer's USB
  port is a small OctoPrint-style print server without a Raspberry Pi. Upload G-code from the browser to its microSD,
  print, pause (the nozzle parks off the part), change speed and flow live, preheat, run a full bed calibration, edit
  the printer's parameters; it resumes by itself if the ESP32 loses power mid-print. It also shows up in ESP-NOW Home
  (card, panel, history, Telegram "print finished", automations). Some functions are still being tested.
  [Details](stampante/README.md).
- **Device finder**: a small program for Windows, Mac and Linux (tested only on Linux so far) that finds cameras, printer and panels on the network
  and opens their page, handy also for someone who only has a camera. [Details](finder/README.md).

If you already run Home Assistant you can keep it: the system does not need it, but with MQTT the devices appear in
it by themselves ([manual, chapter 15](docs/manual.md#mqtt-home-assistant-node-red-openhab)), and it does not get in the way
(remote access works through the home router's VPN, or through Home Assistant's Tailscale add-on).

## How the network is built

```
   NODES (ESP32-C3)                                             WHO USES THEM
 ┌──────────────────┐                                     ┌─────────────────────┐
 │ relays 1-N ch.   │                                     │ web page            │
 │ temp./humidity   │                                     │ (PC, phone)         │
 │ PIR (motion)     │                               ┌────▶│                     │
 │ door contact     │                               │     └─────────────────────┘
 │ (also battery)   │                               │ WiFi · WebSocket
 └────────┬─────────┘                               │     ┌─────────────────────┐
          │                                         ├────▶│ touch panel (HMI)   │  Bluetooth LE (optional)
          │ ESP-NOW                                 │     │ own firmware/ESPHome│◀──────────────── iPhone
          │ (direct radio, encrypted)               │     └─────────────────────┘
          ▼                                         │
 ┌──────────────────┐  UART (cable)   ┌─────────────┴────┐  WiFi · local Hue
 │    ESP radio     │◀───────────────▶│     ESP rete     │◀──────────────────▶ Amazon Echo (Alexa)
 │     (ESP32)      │  921600 baud    │    (ESP32-S3)    │  WiFi · HTTP
 │ ESP-NOW only     │                 │ registry, page   │◀──────────────────▶ Cameras (ESP32-S3-CAM)
 └──────────────────┘                 │ automations, OTA │  WiFi · Tuya local, Shelly over HTTP (optional)
                                      │                  │◀──────────────────▶ Tuya / Smart Life plugs and switches, Shelly
                                      │                  │  WiFi · MQTT, WebSocket API (optional)
                                      │                  │◀──────────────────▶ Home Assistant, Node-RED, openHAB…
                                      │                  │  Internet · HTTPS (optional)
                                      │                  │───────────────────▶ Telegram bot, Amazon account (lists, announcements)
                                      └──▲───────────▲───┘
                              home WiFi  │           │ home WiFi
                                         │ ┌─────────┴───────────┐
                                         │ │ Home Assistant with │
                                         │ │ the Tailscale add-on│
                                         │ │ (or an always-on PC)│
                                         │ └─────────┬───────────┘
                                         │           │
                                      ┌──┴───────────┴───┐
                                      │   home router    │
                                      └──┬────────────┬──┘
              the router's own VPN       │            │
              (OpenVPN, WireGuard…)      │            │
                                         ▼            ▼
                                      phone away from home
```

In short: the **nodes** talk only to the **ESP radio**, which passes everything to the **ESP rete** over a cable.
The ESP rete is the only board on the home WiFi: it keeps the device list, runs the automations and offers the
controls to the web page, the panel and Alexa.

## Connection types

| Link | Connection | Why |
|---|---|---|
| Nodes ⇄ ESP radio | **ESP-NOW** (2.4 GHz WiFi without a router), binary packets ≤ 250 bytes, AES-128-GCM encrypted with an anti-replay counter, acknowledged and retransmitted | No router in between: replies in a few milliseconds, very low power (battery sensors wake up, send and go back to sleep), works even when the home WiFi is down |
| ESP radio ⇄ ESP rete | **UART** (3 wires: TX, RX, GND) at 921600 baud, packets with CRC16 and acknowledgement | ESP-NOW wants a fixed radio channel, while the home WiFi changes it whenever it likes: with two boards each keeps its own |
| ESP rete ⇄ web page and HMI | **WiFi**, HTTP + **WebSocket** with JSON messages (same messages for page and panel), PIN access | Instant updates on every open screen, no app to install |
| ESP rete ⇄ Alexa | **WiFi**, the ESP rete presents itself as a Philips Hue bridge (SSDP + HTTP) | Voice control without skills or the manufacturer's cloud; only authorised Echo devices |
| ESP rete ⇄ MQTT broker (optional) | **WiFi**, MQTT 3.1.1 over TCP: JSON states, simple commands, Home Assistant discovery | Home Assistant, Node-RED, openHAB… see and control the devices; off by default |
| ESP rete ⇄ Home Assistant (optional) | **WiFi**, Home Assistant's WebSocket API with a long-lived token: only the chosen entities, `call_service` for the commands | Devices of other brands already in Home Assistant used like the ESP-NOW ones; off by default |
| ESP rete ⇄ Tuya devices (optional) | **WiFi**, Tuya local protocol 3.3/3.4/3.5 over TCP (AES, one connection per device kept open), UDP announcements to find them; keys downloaded once from the Tuya cloud with the app's QR code | Plugs and switches already in the Smart Life app used without the cloud and without Home Assistant; off until devices are added |
| ESP rete ⇄ Shelly devices (optional) | **WiFi**, HTTP: Gen1 `/status` and `/relay`, Gen2+ RPC (`Shelly.GetStatus`, `Switch.Set`); mDNS search | Shelly without cloud, keys or Home Assistant; nothing until you add some |
| ESP rete ⇄ Amazon account (optional) | **Internet**, HTTPS to the Alexa APIs with your own account's sign-in (unofficial, like Home Assistant), one request at a time | Alexa lists, announcements on the Echos, timers and alarms; off by default |
| ESP rete ⇄ Telegram (optional) | **Internet**, HTTPS to the Telegram Bot API (the ESP rete calls out, nothing comes in) | Notifications and simple commands on the phone, also away from home; off by default |
| iPhone ⇄ HMI panel (optional) | **Bluetooth LE**, Apple Notification Center Service (ANCS): the panel is a paired accessory, like a smartwatch | Phone notifications (WhatsApp, messages, calls with answer / decline / hang up) on the screens: one panel pairs and acts as the bridge, the ESP rete passes them to the other panels and the page; off by default |
| ESP rete ⇄ cameras | **WiFi**, WebSocket for pairing and motion, HTTP for snapshots, live view (MJPEG) and archive | Images are too heavy for ESP-NOW |
| Away from home | Two separate ways, both a **VPN**: the home router's own VPN server (OpenVPN, WireGuard…), or **Tailscale** with Home Assistant (or another always-on computer) as subnet router | The ESPs are never exposed directly to the internet; the router's VPN works even without Home Assistant |
| First upload | **From the browser** (ESP Web Tools, project site on GitHub Pages) or from PlatformIO | Nothing to install on the computer |
| Updates | **Automatic**: the ESP rete checks the GitHub releases every day and updates everything with one button; or **OTA** from the page or from PlatformIO (ESP rete directly, radio over UART, nodes over ESP-NOW) | No cable after the first upload |

## Screenshots

The ESP rete web page, on a PC and on a phone (also as a Home-screen app), in light and dark theme. Devices and
names are examples; the screenshots show the Italian interface (English can be chosen in the settings).

<p align="center">
  <img src="docs/screenshot/pc-casa-chiaro.png" alt="Main page: rooms and devices" width="640">
</p>

<p align="center">
  <img src="docs/screenshot/tel-accesso-scuro.png" alt="PIN login" width="200">
  <img src="docs/screenshot/tel-casa-scuro.png" alt="Main page on a phone, dark theme" width="200">
  <img src="docs/screenshot/tel-impostazioni-chiaro.png" alt="Settings on a phone" width="200">
</p>

| Automations written in C from the page | Adding a device |
|---|---|
| <img src="docs/screenshot/pc-automazioni-scuro.png" alt="Automation editor"> | <img src="docs/screenshot/pc-aggiungi.png" alt="Add device"> |
| **Camera** | **Settings** |
| <img src="docs/screenshot/pc-telecamera.png" alt="Camera"> | <img src="docs/screenshot/pc-impostazioni.png" alt="Settings"> |
| **History of a sensor** | **Event history** |
| <img src="docs/screenshot/pc-storico.png" alt="Charts of a sensor"> | <img src="docs/screenshot/pc-eventi.png" alt="Event history"> |

The screenshots and the animated GIF are regenerated with `python3 tools/screenshot.py . docs/screenshot` (simulated ESP rete, no real
data).

## The boards

- **ESP-NOW nodes** (ESP32-C3): relays (also multi-channel, local button), PIR, door contact, a "sensors" node that
  detects by itself what is connected (AHT10/20, SHT3x/4x, HTU21D, BMP280, BME280/680, BH1750, SCD40/41, DS18B20,
  DHT22, MAX4466) and a **stepper motor** node (28BYJ-48) for curtains and valves, calibrated from the page, with
  optional end-stop switches, and a **thermostat** (a relay with set point and hysteresis, driven by any temperature
  sensor chosen on the page). Sensors can also run on battery with deep sleep. Dedicated firmware for the cheap
  "ESP-01S Relay" modules (ESP8266). Messages encrypted with AES-128-GCM and an anti-replay counter. **Mesh
  network**: mains-powered nodes act as repeaters (one hop, path learned by itself or chosen on the page) for thick
  walls and several floors, with the percentage of messages delivered for each device.
- **ESP radio** (ESP32): ESP-NOW only, forwards to the ESP rete over UART.
- **ESP rete** (ESP32-S3): device registry, pairing, web page (WebSocket, PIN), automations in C++ or written from
  the page (PicoC interpreter), sunrise/sunset, local Alexa (Hue emulation), over-the-air updates (OTA) of every
  board, also automatic from the GitHub releases, history of measurements and events on microSD (charts and CSV), enclosure fan driven by the chip
  temperature, status LED, weather (Open-Meteo) and calendars (iCal links or .ics files) on the home of the page,
  light / dark / automatic theme, a choice of layout (rooms, one room at a time, calendar or energy in the middle) and
  of tiles (rounded, square, large for a wall tablet). The page can be installed on a phone as an app.
  Diagnostics of every device in the settings, also when it is offline.
- **Cameras** (ESP32-S3-CAM): live view, periodic snapshots on microSD, archive, motion detection by comparing
  snapshots, bursts. Cameras of other systems (e.g. ESPHome) can be shown on the page too: preview and live view.
- **Doorbell** (the same ESP32-S3-CAM on its ES8388 audio board): the ring reaches every page, panel and Telegram
  chat with the photo; listen and talk from the page (with echo cancellation), and whoever answers first keeps the
  call while the others close.
- **HMI**: touch panel Guition ESP32-S3-4848S040 with its own firmware (`src/hmi/`, LVGL, no Home Assistant needed):
  rooms and devices, a detail page for every device (rename, settings, calibration, remove), adding devices, settings
  like the page (Alexa and MQTT on/off, fan, PIN), camera live view, weather, calendar, rest screen, the panel's
  temperature sensor as a device, doorbell with audio, iPhone notifications ("Abbina il telefono": messages and calls
  on every panel and on the page). Or an external component for ESPHome panels (`hmi/` folder).
- **Enclosures**, 3D-printable (`case/`, parametric OpenSCAD): main box for ESP rete, radio, fan and 18650 UPS;
  C3 node (USB and battery), motor node, S3 camera, ESP-01S relays (two boards), 3D printer box.

<p align="center">
  <img src="case/overview.png" alt="The 3D-printable enclosures, all at the same scale" width="800">
</p>

**How to build and use it** (wiring, first start, automations): [user manual](docs/manual.md).

**How the code is organised** (the code and its comments are in Italian): [code guide](docs/code.md).

**Security**: fully local (no cloud, no open ports, remote access only through a VPN); radio messages encrypted
with AES-128-GCM, a key per node and an anti-replay counter; page, HMI and OTA protected by a PIN with lock-out. What
is protected, the known limits and what to do: [manual, chapter 18](docs/manual.md#18-security).

All design decisions, protocol details and the status of each phase are in [`CLAUDE.md`](CLAUDE.md).

## Building
PlatformIO + Arduino framework (core 3.x through pioarduino), one environment per board in `platformio.ini`
(`radio`, `rete`, `nodo_rele`, `nodo_esp01s`, `nodo_esp01s_sensori`, `nodo_sensori`, `nodo_motore`, `nodo_termostato`, `nodo_pir`,
`nodo_contatto`, `camera_s3`, `citofono`, `hmi`, ...). The battery door sensor is a separate project in `reed_batt/`; the 3D printer over USB (ESP32-S2 print server for Marlin printers) in `stampante/`.

```
pio run -e rete -t upload      # first upload, with the cable
pio run -e rete -t ota         # then over the air (PIN: ENH_PIN variable or the default one)
pio run -e rete -t otafs       # web page
```

**Install from the browser**: open [orlandil.github.io/ESP-Now-Home](https://orlandil.github.io/ESP-Now-Home/)
with Chrome or Edge, connect the board with a USB cable and press **Install**: nothing to install on the computer.
Afterwards the ESP rete checks GitHub every day and updates every device with one button (*Settings → System →
Updates*).

**Ready-made firmware**: every [release](https://github.com/orlandil/ESP-Now-Home/releases/latest) has the `.bin`
files of each board. The `*-factory.bin` files are complete images for the first upload over USB at address 0x0
(e.g. `esptool.py write_flash 0x0 rete-factory.bin`, or the browser-based
[ESP Web Flasher by Espressif](https://espressif.github.io/esptool-js/)); the others are for over-the-air updates from
the page (*Settings → System → Firmware update*). The user manual is [`docs/manual.md`](docs/manual.md).

## License

[MIT](LICENSE): use it, change it, build on it, also commercially, keeping the copyright notice. Third-party parts
keep their own licenses: the PicoC interpreter in `lib/picoc` is BSD-3-Clause ([its license](lib/picoc/src/LICENSE)),
the libraries downloaded by PlatformIO (ArduinoJson, ESPAsyncWebServer, Adafruit, ...) have theirs, and the logo
lettering is drawn from the Space Grotesk font (SIL Open Font License); the C++ panel embeds the Nunito and Noto Emoji
fonts (SIL Open Font License, `src/hmi/OFL*.txt`), Material Design Icons (Apache 2.0) and the symbols of DejaVu Sans
(Bitstream Vera license, `src/hmi/LICENSE-DejaVu.txt`); the printer firmware uses the USB library
`stampante/lib/esp32-usb-serial` by Luc Lebosse (LGPL-2.1, [its license](stampante/lib/esp32-usb-serial/LICENSE)); the ESP32-CAM box and tripod
are adapted from "ESP32-CAM with tripod" by le_zap (CC BY 4.0, [credits](case/ESP32-Cam%20tripod/README.md)).
