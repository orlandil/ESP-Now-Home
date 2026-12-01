<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="logo/logo-scuro.svg">
    <img src="logo/logo.svg" alt="ESP-NOW Home" width="420">
  </picture>
</p>

# ESP-NOW Home

🇬🇧 English · 🇮🇹 [Italiano](README.it.md)

A **fully local** home automation system built only on ESP32 hardware: a cloud-free alternative to Tuya Smart.
Relays, sensors and cameras are controlled from a web page, a touch panel and Alexa. Everything stays at home: no
accounts, no external servers, and it keeps working without internet.

The project language is Italian: the code comments and the board names stay in Italian. The web page can be shown
in English (⚙ → Lingua → English); the HMI panel stays in Italian. Two names
come up everywhere: **ESP rete** ("network ESP", the board on the home WiFi) and **ESP radio** (the board that only
speaks ESP-NOW).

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
          │                                         ├────▶│ touch panel (HMI)   │
          │ ESP-NOW                                 │     │ ESPHome             │
          │ (direct radio, encrypted)               │     └─────────────────────┘
          ▼                                         │
 ┌──────────────────┐  UART (cable)   ┌─────────────┴────┐  WiFi · local Hue
 │    ESP radio     │◀───────────────▶│     ESP rete     │◀──────────────────▶ Amazon Echo (Alexa)
 │     (ESP32)      │  921600 baud    │    (ESP32-S3)    │
 │ ESP-NOW only     │                 │ registry, page   │  WiFi · HTTP
 └──────────────────┘                 │ automations, OTA │◀──────────────────▶ Cameras
                                      └────────▲─────────┘                    (ESP32-S3-CAM)
                                               │
                                               │ home router
                                               │
                              Tailscale (Home Assistant add-on)
                                               │
                                               ▼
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
| ESP rete ⇄ cameras | **WiFi**, WebSocket for pairing and motion, HTTP for snapshots, live view (MJPEG) and archive | Images are too heavy for ESP-NOW |
| Away from home | **Tailscale** (VPN) with Home Assistant as subnet router | No port open on the router: the ESPs stay invisible from the internet |
| Updates | **OTA** from the page or from PlatformIO: ESP rete directly, radio over UART, nodes over ESP-NOW | No cable after the first upload |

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

The screenshots are regenerated with `python3 tools/screenshot.py . docs/screenshot` (simulated ESP rete, no real
data).

## The boards

- **ESP-NOW nodes** (ESP32-C3): relays (also multi-channel, local button), PIR, door contact, a "sensors" node that
  detects by itself what is connected (AHT10/20, SHT3x/4x, HTU21D, BMP280, BME280/680, BH1750, SCD40/41, DS18B20,
  DHT22, MAX4466) and a **stepper motor** node (28BYJ-48) for curtains and valves, calibrated from the page, with
  optional end-stop switches, and a **thermostat** (a relay with set point and hysteresis, driven by any temperature
  sensor chosen on the page). Sensors can also run on battery with deep sleep. Dedicated firmware for the cheap
  "ESP-01S Relay" modules (ESP8266). Messages encrypted with AES-128-GCM and an anti-replay counter.
- **ESP radio** (ESP32): ESP-NOW only, forwards to the ESP rete over UART.
- **ESP rete** (ESP32-S3): device registry, pairing, web page (WebSocket, PIN), automations in C++ or written from
  the page (PicoC interpreter), sunrise/sunset, local Alexa (Hue emulation), over-the-air updates (OTA) of every
  board, history of measurements and events on microSD (charts and CSV), enclosure fan driven by the chip
  temperature, status LED. The page can be installed on a phone as an app.
- **Cameras** (ESP32-S3-CAM): live view, periodic snapshots on microSD, archive, motion detection by comparing
  snapshots, bursts.
- **HMI**: external component for ESPHome (`hmi/` folder).
- **Enclosures**, 3D-printable (`case/`, parametric OpenSCAD): main box for ESP rete, radio, fan and 18650 UPS;
  C3 node (USB and battery), motor node, S3 camera.

<p align="center">
  <img src="case/overview.png" alt="The 3D-printable enclosures, all at the same scale" width="800">
</p>

**How to build and use it** (wiring, first start, automations): [user manual](docs/manual.md).

**Security**: fully local (no cloud, no open ports, remote access only through a VPN); radio messages encrypted
with AES-128-GCM, a key per node and an anti-replay counter; page, HMI and OTA protected by a PIN with lock-out. What
is protected, the known limits and what to do: [manual, chapter 18](docs/manual.md#18-security).

All design decisions, protocol details and the status of each phase are in [`CLAUDE.md`](CLAUDE.md).

## Building
PlatformIO + Arduino framework (core 3.x through pioarduino), one environment per board in `platformio.ini`
(`radio`, `rete`, `nodo_rele`, `nodo_esp01s`, `nodo_sensori`, `nodo_motore`, `nodo_termostato`, `nodo_pir`,
`nodo_contatto`, `camera_s3`, ...). The battery door sensor is a separate project in `reed_batt/`.

```
pio run -e rete -t upload      # first upload, with the cable
pio run -e rete -t ota         # then over the air (PIN: ENH_PIN variable or the default one)
pio run -e rete -t otafs       # web page
```
