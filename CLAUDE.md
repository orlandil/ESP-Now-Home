# ESP-NOW Home — project context

🇬🇧 English · 🇮🇹 [Italiano](CLAUDE.it.md)

These are the project's technical notes: every decision, protocol detail and test result, kept up to date as the
work goes on. The Italian `CLAUDE.md` is the reference (it is also read by Claude Code); this is its translation.
Names of boards, files, functions and UI labels stay in Italian, as in the code: **ESP rete** = "network ESP",
the board on the home WiFi; **ESP radio** = the board that speaks only ESP-NOW; *nodo* = node.

A **fully local** home automation system, an alternative to Tuya Smart, **ESP32 hardware only** (a "single-brand"
system). Project language: Italian for code, comments and UI; on GitHub the documentation and the enclosures are in
English by default, with the Italian version alongside (see "Documentation in two languages"). Public repository
https://github.com/orlandil/ESP-Now-Home: **no personal data here** (PIN in use, IP addresses, location, router,
network names): that goes in `CLAUDE.local.md` (only on the PC, ignored by git).

## Decisions taken

### Architecture
```
Nodes ⇄ ESP-NOW ⇄ ESP radio ⇄ UART ⇄ ESP rete ⇄ WiFi ⇄ Browser / HMI / Cameras
                                                          ⇣
                     Remote access: phone (Tailscale) ⇄ Tailscale on Home Assistant (subnet router 192.168.1.0/24)
```
- **ESP radio** (ESP32 / ESP32-C3): ESP-NOW only. It does not join the router → fixed ESP-NOW channel (e.g. 1).
  It is "dumb": it forwards, handles ACKs and retransmissions; the ESP rete takes the decisions.
- **ESP rete** (ESP32-S3 N16R8): device registry, pairing, automations, web page (LittleFS) and WebSocket.
  Connected to the home WiFi.
- **HMI**: the user's ESPHome panels (`hmi_sala`, `hmi_laboratorio`) with an external component (see "HMI").
- **Cameras**: ESP32-S3 with camera (OV2640, OV5640 if detail is needed), PSRAM and microSD (e.g. Seeed XIAO
  ESP32S3 Sense, Freenove ESP32-S3 CAM). On WiFi, NOT ESP-NOW. JPEG snapshot every X s on microSD (day/hour folders,
  old days deleted automatically), burst on event (PIR/contact, e.g. 2 photos/s for 30 s). The ESP rete requests
  photos only when needed (single or in a timelapse-like sequence). Live view = photo refreshed every 1–2 s. Fixed
  USB power.
- **Remote access** (2026-11-28, see "Remote access"): **Home Assistant's Tailscale add-on as subnet router**
  (192.168.1.0/24). No open port on the router, no dynamic DNS. Plan B: the home router's OpenVPN server.

### Protocols
- **ESP-NOW** (nodes ⇄ radio): binary, max 250 bytes, version in the first byte. ACK on every command, retransmission
  after 50 ms up to 3 times, sequence number against duplicates. Heartbeat every 60 s, offline after 3 missed.
  Battery sensors: send + deep sleep, commands queued. Messages: HELLO, PAIR_OK, CMD, STATE, ACK, HEARTBEAT.
- **Encryption**: application-level AES-128 (one key per node + anti-replay counter), NOT ESP-NOW's native
  encryption (limit of 17 encrypted peers). Max 20 peers registered in ESP-NOW: the radio adds/removes them on the fly.
- **UART** (radio ⇄ rete): 921600 baud 8N1. Packet: 0xAA, length, type, payload, CRC16. Every packet acknowledged.
- **WebSocket** (rete ⇄ browser/HMI): JSON, the same for web and HMI. Full snapshot on connection, then only changes.
  E.g. `{"cmd":"set","id":12,"on":true}` · `{"evt":"state","id":7,"temp":21.4,"hum":48}`. PIN access.

### Pairing
1. "Aggiungi dispositivo" (add device) from web/HMI → radio listens for 60 s.
2. A new node (or one reset with RST pressed 5 times, since 2026-12-21) sends a broadcast HELLO: MAC, type, capabilities.
3. Web/HMI show the device found (type, RSSI) → confirm, name, room.
4. The radio sends PAIR_OK with ID and key → encrypted communication from then on.
5. HELLOs outside the 60 s window are ignored.

### Device types (NodeType in protocol.h)
1 relay (also multi-channel, local button, state after a power cut) · 2 temp/humidity (old, only read by the ESP
rete) · 3 PIR (AM312) · 4 reed contact · 5 camera (WiFi) · 6 self-detected sensors · 7 stepper motor · 8 thermostat.
The relay also exists for ESP-01S modules (ESP8266, dedicated firmware `src/esp01s`).
Sensors: send on change and in any case every 5 min; battery voltage with a warning.

### Environment
PlatformIO + Arduino framework (core 3.x through pioarduino), one environment per board in `platformio.ini`, shared
library in `lib/protocol`.

**User manual** (2026-11-28, requested by the user): `docs/manual.md` (wiring with character diagrams, pins, first
start, pairing, automations, OTA). **It is updated together with the code** whenever pins, wiring, procedures or
automation functions change.

**Code guide** (2026-12-11, the user's choice): code comments stay in Italian; for GitHub there is `docs/code.md`
(English, with a glossary of the Italian names) and `docs/code.it.md`: map of files and modules, how a command
travels, the code's rules, how to add commands/nodes/integrations. **It is updated** when files or modules are
added, removed or renamed. Every long function has a comment above it saying what it does (checked on 2026-12-11).

**Documentation in two languages** (2026-11-28; since 2026-11-29, at the user's request, **English by default**): every
document is `X.md` in English with the Italian twin `X.it.md` next to it (README, CLAUDE, docs/manual, docs/code, logo/,
lib/picoc/, case/models/), with the switch to the other language at the top (🇬🇧 · 🇮🇹). **When one changes, the other
is updated too.** Folders and files in case/ are English as well (`Main box/main_box.scad`, `C3 node/`, `Motor node/`,
`S3 camera/`, `Common/`, `models/`, `photos/`, `_print.3mf` files go to git, `_bottom/_lid` stay local). Italian
stays for: code (src/, lib/, PlatformIO environments), comments, Customizer parameters and values in the .scad files.

**Web pages in two languages** (2026-11-28, requested by the user): the ESP rete page and the camera page can be
shown in Italian or English (*Settings → General → Language*, saved in the browser in localStorage "lang"; by default the
browser's language; the ESP rete page passes it to the camera with `&lang=` in the link). The source stays written in
Italian: an `EN` dictionary (key = exact Italian text, `{0}` = values, `"text|context"` for two translations of the
same text), fixed texts translated automatically (`translateStatic`), texts from the code through `T()`, long blocks
written twice with `data-l="it"/"en"`. The firmware always sends its messages in Italian (the same ones go to the
HMI): the page translates them with the regular expressions in `SRV` / `tr()`. **When a page text or an ESP rete
message (notify, msgTo, reqFail, otaAbort...) is added or changed, EN or SRV is updated too.** HMI and serial
console stay in Italian.

### Publication (2026-12-01, the user's choice)
- **MIT license** (LICENSE, copyright "orlandil", not the real name); PicoC stays BSD-3, logo letters from Space
  Grotesk (OFL): noted in the README. GitHub description and topics in English.
- README: demo GIF (`docs/screenshot/demo.gif` / `demo.it.gif`, made by tools/screenshot.py with the simulated ESP rete (redone on 2026-12-09), which applies
  `set` and `thermo`), section "Why not ESPHome + Home Assistant?", ready-made firmware, license.
- Releases with the `.bin` of every board: `<env>.bin` for OTA, `<env>-factory.bin` for the first USB upload at 0x0
  (pioarduino's firmware.factory.bin; for the ESP rete merged with the page's littlefs at 0xc90000), `nodo_esp01s.bin`
  already full. Release builds: `PLATFORMIO_BUILD_FLAGS="-fmacro-prefix-map=$HOME=."`, otherwise the .bin files contain
  the PC's paths (user name). 2.0 = v2.0.0 (2026-12-03), 2.1 = v2.1.0, 2.2 = v2.2.0 (2026-12-08, mesh network; the notes list what is not yet tested on hardware), 2.3 = v2.3.0 (2026-12-22, easier for beginners: install from the browser, automatic updates, rules, orphan nodes), 2.4 = v2.4.0 (2026-12-29, Tuya devices locally with the QR login, printer 0.18), 2.4.1 (same day, group cards), 2.4.2 (same day, print queue and Rename in printer 0.19), 2.4.3 (2026-12-30, panels reconnect without mDNS), 2.4.4 (same day, printer 0.20: the purge after a pause looks for a free spot on the bed), 2.4.5 (2026-12-31, ESP rete: small blocks in PSRAM, no more low-memory warning after restarts), 2.4.6 (same day, ESP rete LED at full brightness), 2.4.7 (same day, warnings: power cut and flat UPS battery on the LED, microSD failure, box temperature, flat sensor batteries, print and update errors on LED/page/panels), 2.4.8 (same day, iPhone notifications on the panels: "Abbina il telefono", BLE ANCS, one panel is the bridge to the ESP rete, the other panels and the page), 2.4.9 (same day, page layouts: one room at a time, calendar, energy; square or large tiles; the phone icon on the page; the panel ready 1 s after the iPhone reconnects instead of 30), 2.4.10 (2027-01-01, Settings → Diagnosi: what the ESP rete knows and the device's own report, CMD_DIAG; sensors searched again when missing and "sensore non risponde" in the history; intended restarts announced to the ESP rete, "riavvio per aggiornamento"), 2.4.11 (2027-01-02, Amazon account: Alexa lists, announcements on the Echos, Echo timers and alarms; weather warnings and air quality; energy cost in euro; panels' Bluetooth from the page; Shelly devices locally; last saved crash in Diagnosi; long diagnostics reports no longer dropped; the radio restarts the ESP rete 3 minutes after an announced restart it did not come back from). The factory image of the ESP rete: `esptool merge-bin --flash-size 16MB --pad-to-size 16MB 0x0 rete-factory.bin 0xc90000 rete-page-littlefs.bin` (address before each file). reed_batt is not included (separate project, very long build).
- Social preview `logo/social-preview.png` (English, phone with the page): GitHub has no API for it, the user uploads
  it in Settings → Social preview. Drafts of the posts (Reddit, HA forum...) in `privato/` (not in git).

### Logo (2026-11-28, chosen by the user)
- Folder `logo/` (description in logo/README.md, generator `logo/genera.py` with Space Grotesk Bold as paths).
  Symbol = "network of nodes shaped like a house" (5 petrol-blue nodes, ESP rete orange in the middle),
  **unchanged**; name "ESP-NOW Home" with the upright WiFi symbol **on the line** (sitting on the baseline, as tall as
  the capitals), symbol **at the start** of the text. Colours: petrol blue #0E7C86 (dark #3FB8C1), orange #F28C28,
  text #14272A.
- Consistent web page: favicon/apple-touch-icon in `data/`, symbol in the header, full logo on the login, neutrals
  leaning to petrol blue, orange = on, petrol blue = main buttons.
- Enclosures picture `case/overview.png` / `overview.it.png` (README): `tools/scatole.py` (2026-12-17, the user's request:
  printer box and ESP-01S relays added) renders every box with OpenSCAD (ortho, same distance = same scale, colour
  scheme "Panoramica" written to ~/.config/OpenSCAD) and lays them out with Playwright. A new box: add it to VISTE and T.
- README screenshots in `docs/screenshot/`, made by `tools/screenshot.py`: Playwright + Chromium with a
  **simulated** ESP rete (fake WebSocket and camera photos, example devices): no real data, no tokens used on the
  real ESP rete. Redo them when the page changes visibly.
- Fixed on 2026-11-28 (found with the screenshots): the camera window stayed black on first opening (setCamLive
  before showModal), browser-blue "Archivio" link, IP split in half, "Movimento"/"adesso" stuck together.

### Details fixed in phase 1 (code in `lib/protocol`)
- Message: `MsgHeader` 9 bytes in clear (authenticated as AAD) | payload | 8-byte GCM tag. HELLO and PAIR_OK in clear,
  everything else **AES-128-GCM** through the PSA Crypto API (pioarduino installs Arduino core 4.0 with mbedtls 4: the
  old `mbedtls/gcm.h` API is no longer public).
- Nonce = direction | type | nodeId | seq | "ENH1". ACKs carry the acknowledged seq in their seq field.
- Sequence counter in NVS in blocks of 1000 (`SeqCounter`): never reused, even after a power cut.
- Reception: seq > last → execute + ACK; seq = last → duplicate (lost ACK), resend only the ACK; seq < last → replay,
  dropped. The node saves the last executed seq in NVS.
- Only one message in flight per direction and node (order is guaranteed). The node sends no heartbeat while a STATE
  is in flight. HEARTBEAT without ACK; CMD and STATE with ACK.
- Phase 1: the radio kept the registry (id, MAC, key, type) in NVS and had a serial console. From phase 2 the
  registry moved to the ESP rete and the radio receives the keys over UART.
- Known limits: PAIR_OK carries the key in clear (mitigated by the 60 s window; ECDH in the future).
- Anti-replay across radio restarts (2026-11-30, tested: relay OK after a radio restart): the radio saves the seq of
  every new STATE in NVS "rxseq" (key "n<id>", record {crc32 of the key, seq}, written from loop(), at most once a minute per node since 2026-12-10) and reloads it at
  U_PEER_SET; a re-paired node (new key) starts from 0; U_PEER_SYNC removes the record. HEARTBEATs are not saved
  (replaying one only marks the node online). Safe because every node's counter is in flash blocks (never goes back).

### Details fixed in phase 2
- UART radio GPIO17 TX / GPIO16 RX ⇄ ESP rete (S3) GPIO18 RX / GPIO17 TX, common GND (pins in `uart_msgs.h`). The
  printed TX/RX pins (UART0) stay free for uploading and logging.
- `UartLink` (`lib/protocol/uart_link.*`): payload = session (2 random bytes per boot) | seq | data; ACK type 0,
  retransmission after 20 ms up to 5 times, one packet in flight, queue of 48 (ESP rete: 250).
- Messages in `uart_msgs.h`. The radio always forwards HELLO, new STATEs, HEARTBEAT and command results (U_RESULT
  with a tag); the pairing window, offline detection and names are handled by the ESP rete.
- ESP rete: registry in NVS (namespace "rete": id, MAC, key, type, channels, confirmed, name, room). At start-up and
  at every U_READY from the radio it sends U_PEER_SET for every node + U_PEER_SYNC, then CMD_GET to the relays.
  Keys generated with WiFi on (hardware RNG). The serial command console moved from the radio to the ESP rete.

### Details fixed in phase 3
- Rete firmware split into `core` (registry, radio, pairing), `web` (WiFi, HTTP, WebSocket), `console` (serial).
  WebSocket messages go through a FreeRTOS queue: the core runs only in the loop() task.
- WiFi: credentials in NVS (namespace "web"). With no saved network, or no connection for 30 s, the "ESP-NOW-Home"
  configuration network turns on (random per-board password, see below; captive portal on 192.168.4.1); from there it retries the
  home WiFi every 2 min if nobody is connected. After connecting, the configuration network stays 2 min, then turns
  off.
- Fixed address http://esp-now-home.local (mDNS). Single page `data/index.html` (LittleFS, no external libraries).
- No confirm()/alert() in the page: the mini-browsers of captive portals block them silently.
- Settings in 4 groups (2026-12-03, approved by the user): Generali (language, theme, home, PIN, log out), Rete (WiFi),
  Collegamenti (Alexa, MQTT, other cameras), Sistema (fan, history, firmware). `setGo(g)`, g = gen/rete/coll/sis; from
  700 px list on the left and group on the right, on the phone list → group → ‹ (the back key too). `renderSum()` writes
  the summary under each name. Notices open their group (`data-act="settings" data-g="..."`). WiFi form only when not
  connected or after "Cambia rete". A new section goes inside one of the groups.
  With the settings open the page sends `{"cmd":"info"}` every 5 s (reply only to that client: wifi, casa, fan, mqtt,
  sd; only if the snapshot has `info:true`); only the information lines are redrawn (`setHtml`), never the form fields.
- Page (2026-11-27): settings up to 860 px wide (640 until 2026-12-03), one section per panel (.sect), side-by-side fields that shrink
  (min-width:0), no visible scrollbar (scrollbar-width:none / ::-webkit-scrollbar). After an otafs the page must be
  reloaded in the browser.
- No "default PIN" warning on the page (removed on 2026-11-26 at the user's request). The PIN used by tools/ota.py:
  ENH_PIN variable, otherwise custom_ota_pin if present, otherwise the default.
- Access: PIN (default 1234, 4-8 digits) → random token saved in the browser (max 16 in NVS); 5 errors = 1 min
  lock-out. Changing the PIN invalidates every token. The WebSocket protocol is described at the top of
  `src/rete/web.cpp`.

### Details fixed in phase 4
- Sensors in `src/sensori` (relays stay in `src/nodi`), board `nologo_esp32c3_super_mini` (serial over native USB).
  Environments: nodo_sensori, nodo_pir, nodo_contatto (USB, always on) and *_batt (deep sleep). Wiring at the top of
  the file: AHT20 SDA 6 / SCL 7, PIR or reed on GPIO3 (only GPIO0-5 wake the C3), battery on GPIO4 with a
  1 MΩ+1 MΩ divider.
- Payloads: TempHumState (T/H), BinaryState (PIR 1 = motion, contact 1 = open), batt_mV (0 = mains powered). T/H: send
  on ±0.3 °C or ±2 % and in any case every 5 min. Battery low below 3.4 V (warning on the page).
- On battery: no heartbeat (the STATE every 5 min is the sign of life, offline after 16 min); sequence counter and
  last values in RTC memory; after the STATE's ACK the node listens for 100 ms. HELLO with CAP_BATTERY → the ESP rete
  sends the radio U_PEER_SET with PEER_SLEEPY: the radio holds commands until the node speaks (up to 3 wake-ups).
- ESP rete registry with `caps` and 7 spare bytes; the phase 2-3 format is converted at start-up.
- Battery reed: in deep sleep the SDK applies pull-up/pull-down opposite to the wake level (with a reed only the
  closing would be seen) → `custom_sdkconfig = CONFIG_ESP_SLEEP_GPIO_ENABLE_INTERNAL_RESISTORS=n`. Since 2026-11-26, at
  the user's request, no external resistors: the firmware keeps the internal pull-up in deep sleep too
  (gpio_pullup_en + gpio_hold_en before sleeping, gpio_hold_dis on wake; ~70 µA with the door closed).
  With an external 1 MΩ: `-DSENSOR_PULLUP=0`. Removing a battery node: removed from the registry at once (it must be
  reset by hand).
- Super Mini on battery: the red power LED draws ~1 mA and must be removed.
- **"Sensors" node (NODE_SENSORS = 6, 2026-11-28)**, replaces nodo_temp (type 2, still understood by the ESP rete):
  `src/sensori/rileva.*` detects at start-up (on battery only at a cold start, list in RTC) every connected sensor:
  I2C (GPIO6/7) AHT10/AHT20 (told apart by the CRC), SHT3x/SHT4x (0x44: serial 0x89 with CRC = SHT4x),
  HTU21D/SHT21/Si7021 (user register), BMP280/BME280/BME680 (register 0xD0), BH1750, SCD40/41 (not on battery);
  GPIO10 DS18B20 or DHT22/DHT11; GPIO1 MAX4466 (output at half supply even with pull-up/pull-down). Simple chips with
  direct I2C + CRC, Bosch/DS18B20/DHT with the Adafruit/Dallas libraries. SensorsState = batt | count |
  Measure{kind, chip, int32}; one measurement per kind, by priority (SHT4x > SHT3x > HTU21D > AHT > BME > ...);
  DS18B20 with another temperature sensor = M_TEMP2 ("probe"). Noise = RMS value in % of full scale (not dB), average
  and peak over the period. Send on change (0.3 °C, 2 %, 0.5 hPa, 10 % light, 50 ppm, 5 noise points) and every
  5 min. ESP rete: rt.meas[], Node.measKinds (from spare, persistent), JSON `meas`, `sensors`, `kinds`; temp/hum also
  as before. Automations: pressione, luce, co2, rumore, rumore_picco, aria, temperatura_sonda (also in PicoC). HMI:
  one slot per measurement (enh:<id>/t|h|press|lux|co2|sound|gas|temp2), compiled by the user with ESPHome on
  2026-11-28: OK. Page tested with the simulated ESP rete; real sensors still to be tested.

### Motor node (NODE_MOTOR = 7, 2026-11-28, tested by the user with 28BYJ-48 + ULN2003: pairing, calibration, use OK; end stops, automatic calibration and approach OK on 2026-11-30)
- `src/nodi/motore.h` (included by src/nodi/main.cpp, which has the hooks hwBegin/hwPoll/execCmd/buildState/
  printState/persistState/buttonShort/consoleCmd for the relay too), environment `nodo_motore` (C3 Super Mini).
  28BYJ-48 + ULN2003: IN1-IN4 on GPIO4,5,6,7 (`MOTOR_PINS`); switches (NO to GND, pull-up) closed GPIO3, open GPIO10.
- Half-step (4096/turn), steps from a one-shot esp_timer (not from the loop), coils off at rest. **Constant
  acceleration** (v = sqrt(200² + 2·500·s), like AccelStepper; the S-curve tried on 2026-11-28 seemed to "hesitate" at
  the ends; with constant acceleration the user finds it smooth: "perfect"), speed 50-1000 (default 600); braking on ■
  computed from the current speed. STATE every 2 s while moving. Position in NVS at every stop; "moving" flag in NVS
  while moving: power cut while moving → uncertain position.
- **End stops chosen from the page** (NVS "ends": 0 none, 1 closed, 3 closed+open; CAL_ENDS): at the ends the motor
  keeps going until the switch (margin 1/5 of the travel, min 400 steps; if it does not arrive → uncertain).
  Approach: chosen speed until 300 steps from the known end, then 200 steps/s. Slow search (250) for CAL_AUTO (closed
  then open, measures the travel; max 50 turns; with only the closed switch it finds only 0 %, button "Trova lo 0 %
  (finecorsa)") and for returning to closed at start-up after a power cut. CAL_REVERSE reverses. Flags
  MF_END_OPEN/MF_AT_CLOSED/MF_AT_OPEN/MF_AUTOCAL: the page shows pressed switches even when not in use.
- CMD_JOG: channel bit 0 = backwards, bit 1 = quarter turns (up to 64 turns per command); repeated presses add up.
- Commands: CMD_MOVE (0-100 %), CMD_STOP (braking of ~40 steps), CMD_JOG (channel = direction, value × 16 steps, no
  limits), CMD_CALIB (CAL_ZERO "closed is here", CAL_MAX "open is here": sets the travel and reverses the direction if
  it is on the other side, CAL_SPEED, CAL_RESET). CMD_SET 1/0 = fully open/close, CMD_TOGGLE = to the other end or
  stop (BOOT button, HMI, Alexa on/off). MotorState: pct, target, moving (0/1 opening/2 closing), flags, pos, travel,
  speed.
- ESP rete: rt.motor, JSON pos/target/moving/calibrated/uncertain/endstop/steps/travel/speed; WebSocket move
  {id,pct}, stop, jog {id,steps}, calib {id,what,value}; radioSync asks motors for their state too. Automations
  muovi(n, pct) (does not resend if already going there, max one send every 5 s), ferma, posizione (NAN),
  in_movimento (also PicoC). Alexa: dimmable light, bri = position ("set the curtain to 30 %"), on/off = open/close.
- Page: card with percentage, state, slider (command on release), ▼ ■ ▲; Modifica → Taratura (±1 turn, ◀◀ ▶▶ = ±1024,
  ◀ ▶ = ±128 steps, "Qui è chiuso", "Qui è aperto", end stops, reverse direction, automatic calibration, speed, reset)
  and a live "Switch" row. HMI: switch slot with text "apre 35 %" (state "on:text", the text after the colon goes
  under the icon, hmi_slots.h), tap = toggle command (other end or stop); "posizione" sensor.

### Thermostat node (NODE_THERMO = 8, 2026-12-01, requested by the user; to be tested on hardware)
- "In practice a relay" with a set point, a selectable hysteresis and a reference sensor chosen among the available
  ones (any node with M_TEMP, also the M_TEMP2 probe). `src/nodi/termostato.h` (hooks like motore.h), environment
  `nodo_termostato` (C3 Super Mini, relay GPIO4 = first of RELAY_PINS, RELAY_ACTIVE).
- **The logic runs on the node** (safe): the ESP rete only feeds it the temperature (CMD_TEMP, tenths of °C as 16 bits
  in channel/value, `cmdValue16()`, TEMP_NONE = sensor missing/offline) at every change and every 60 s (`thermoFeed()`
  in corePoll, TAG_SILENT, only to online thermostats; resent at once after radioSync / a source change). No
  temperature for 5 min → relay off. Heating: on at ≤ set − hyst, off at ≥ set (cooling the other way). At least 1 min
  between two relay changes decided by the temperature; user commands and the safety switch-off apply at once.
- Commands: CMD_SET 1/0 = auto/off, CMD_TOGGLE = auto ↔ off (BOOT button, HMI, Alexa), CMD_SETPOINT (16 bit, -20…90 °C),
  CMD_THERMO with ThermoCfg (TC_MODE off/auto/on, TC_HYST 1-50 tenths, TC_COOL). ThermoState: on, mode, flags
  (TF_COOL, TF_TEMP_OK), temp_c10, set_c10, hyst_c10. Mode/set/hyst/cool in the node's NVS; after a power cut the
  relay stays off until the first temperature.
- ESP rete: Node.thermoSrc (uint16) + thermoKind take 3 of the 4 spare bytes (same saved size); a removed source is
  cleared. JSON `thermo` {src, kind, srcTemp, on, mode, cool, tempOk, temp, set, hyst}; WebSocket `thermo` {id, mode?,
  set?, hyst?, cool?, src?, kind?}. Alexa: light on = mode ≠ off. Automations: accendi/spegni = auto/off, acceso =
  relay on now, `imposta_soglia(n, °C)` (not resent if already set, max once per 5 s), `soglia(n)` (also PicoC).
- Page: card with the source temperature (read live from the source node), Scalda/Non scalda, set point − / + (0.5,
  sent 0.7 s after the last tap), Spento/Auto/Acceso; Modifica → Termostato (sensor, Riscaldamento/Raffrescamento,
  hysteresis 0.2-2 with the "on at / off at" line). HMI: switch slot "on:scalda 20.4°" / "on:20.4° > 21.5°" + sensor
  slot "temperatura" (compiled and uploaded to both panels by the user on 2026-12-01). Tested with the simulated ESP rete
  (tools/screenshot.py has a thermostat).

### ESP-01S relay module (2026-11-28, the user's choice: dedicated firmware, no general port)
- `src/esp01s/` (main.cpp + esp8266.h/.cpp), environment `nodo_esp01s` (platform espressif8266, esp01_1m,
  eagle.flash.1m64.ld; lib/protocol ignored, only protocol.h included with -I). For the "ESP-01S Relay" board:
  relay GPIO0 (RELAY_ACTIVE default LOW, tested), blue LED GPIO2 blinks when not paired, optional button
  (-DBUTTON_PIN=3, then the serial is TX only). One channel, NODE_RELAY, HELLO with CAP_ESP8266 (0x08).
- Same protocol: ESP-NOW with espnow.h (COMBO role, fixed channel), AES-128-GCM with BearSSL (br_gcm, tag shortened
  to 8 = first 8 bytes, as PSA), values in LittleFS files (wear levelling), OTA with Update + ESP.restart().
- Pairing reset without a button: 5 power-ons in a row under 5 s (3 until 2026-12-21; "boots" counter in LittleFS).
- Identity card role "nodo8266": the ESP rete (otaCheckId) requires "nodo8266" for nodes with CAP_ESP8266 and "nodo"
  for the others; node JSON with `esp8266`; tools/ota.py picks the right nodes (ESP01S define). Firmware ~318 KB out
  of ~958 KB. **Tested by the user on 2026-11-28** (no clicks at power-on and pairing reset with 3 quick power-ons: OK, 2026-11-30): upload via CH340 (auto-reset OK; since 2026-12-10 `upload_resetmethod = nodemcu` in the environment: the esp01_1m board does no reset by default and with the user's "ESP PROG" adapter the upload failed with "Timed out waiting for packet header"), pairing and encrypted commands
  OK (BearSSL ⇄ PSA compatible), OTA in 34 s OK (22 s with the window). Relay **active low** (with HIGH it worked
  backwards and flickered at boot: GPIO0 high at boot = relay off, the firmware switched it on). preinit() sets the
  pin to "off" before anything else, setup() restores the previous state.

- **Sensors variant** (2026-12-10, requested by the user: redo the ESPHome thermometers "Termometro Camera_206" and
  "Temperatura Esterna_205", ESP-01S with AHT20/AHT10 on GPIO0/2 wired in opposite ways): environment
  `nodo_esp01s_sensori` = src/esp01s with NODE_TYPE 6 + `src/sensori/rileva.cpp` (ported: `#ifdef ESP8266`). I2C
  on GPIO0/2 tried both ways round (`i2cQualcuno()` on the known addresses); without I2C DS18B20/DHT on GPIO2 then
  GPIO0 (`filoSu()`, `ow.begin(pin)`); no MAX4466/MiCS (`HAS_MIC 0`, the ADC is not on the pins); LED and relay
  unused (no preinit on GPIO0). Reads every 10 s, sends like the C3 (`daInviare()` = shouldSend), SensorsState,
  CMD_GET = STATE at once, repeater, OTA (`otaRxBusy()` added: no readings during an OTA). Identity card "nodo8266"
  type 6: the ESP rete and tools/ota.py are unchanged. `chipName/measValue/measKey/nodeTypeName` moved to
  `lib/protocol/protocol_nomi.cpp` (included by src/esp01s/nomi.cpp). 349 KB out of 958 KB. Builds; **to be
  tested** (first upload with the USB adapter, or to be tried through ESPHome's OTA: `esphome upload <yaml> --file firmware.bin`). Per-device
  temperature correction (ESPHome: −1.09 / −0.98 °C) not done.

### Over-the-air firmware update (OTA)
- From PlatformIO (`tools/ota.py`, custom target): `pio run -e <environment> -t ota`, page `pio run -e rete -t otafs`.
  Nodes: chosen automatically if only one fits, otherwise `--upload-port <id or name>` (or `ENH_ID`). Address and PIN
  in `custom_ota_host` / `custom_ota_pin` ([env] of platformio.ini) or `ENH_HOST` / `ENH_PIN`. From the page:
  Impostazioni → Sistema → Aggiornamento del firmware (.bin file + device, progress bar).
- HTTP on the ESP rete: `POST /ota?dev=rete|fs|radio|<id>` (body = .bin, X-Token or X-Pin), `GET /ota/status`,
  `GET /ota/devices`; WebSocket `{"evt":"ota"}` and command `ota_abort`; console `ota [annulla]`.
- ESP rete and page: written at once with Update (restart after 2 s). Radio and nodes: file in PSRAM (max 2 MB),
  then in acknowledged chunks: radio over UART (U_RADIO_OTA, 240 bytes), nodes through the radio (U_NODE_OTA →
  encrypted MSG_OTA, 228 bytes). OTA packet = op (BEGIN size+MD5 / DATA offset+data / END / ABORT); common receiver
  in `lib/protocol/ota_rx.*`. Since 2026-11-28 the DATA chunks to the nodes use a window (OTA_WIN_NODE = 4 in flight,
  the radio queues them and forwards each as soon as the ACK arrives): a chunk not acknowledged, or refused with
  ACK_ERR_ARG, restarts from the last acknowledged one (rewind). To the radio one chunk at a time (with 8 in flight:
  151 s, the UART loses packets during flash erases). Repeated chunks are harmless; MD5 + image check before
  activating it; after 1 s of silence the device restarts. Tag with bit 0x8000 = OTA. One update at a time. Battery
  node: receives it at the wake-up after its STATE and stays awake (the radio considers it awake for 2 s after each
  OTA ACK). Stalled for 30 s → cancelled.
- Identity card `ENH_FW_ID("role", type, battery)` (protocol.h) in every firmware, printed at start-up: the ESP rete
  refuses a .bin with a different role, node type or power source. Firmware without a card = built before OTA
  existed.
- The first upload of the OTA-capable firmware must be done with the cable. FW_VERSION = 2 (3 since 2026-12-08: mesh network).
- **No further OTA speed-ups** (the user's decision, 2026-11-30: reliability first). Dropped: a higher ESP-NOW rate
  (less range, more lost packets), bigger chunks with ESP-NOW v2 (the ESP-01S/ESP8266 does not support it, message
  format to change, big frames get lost more easily far away), radio writing the flash outside the UART receiver
  (more complex code for ~20 s saved on a rare update). The window of 4 chunks to the nodes (2026-11-28) stays.

### HMI (phase 5)
- The user's choice: the HMI stays **ESPHome** (Guition ESP32-S3-4848S040 panel, 480×480, LVGL, project
  `hmi-sala.yaml` in HA `/config/esphome/`, folder `esphome-modular-lvgl-buttons/` shared with
  `hmi_laboratorio_211.yaml`) and connects to the ESP rete through an external component. It is compiled and updated
  from ESPHome/HA, not from PlatformIO.
- Sources in `hmi/` of this project (copied into HA): `components/espnow_home/` (non-blocking WebSocket client in the
  ESPHome loop, PIN with `"session":false`), `pages/espnow_home.yaml` (shared package: vars enh_host, enh_pin,
  optional enh_relay, enh_room, enh_btn_row/enh_btn_col; needs $mdi_plus in the mdi_icons_80 font),
  `pages/espnow_home_esterno.yaml` (optional: the lock screen's "Est" (outdoor) from an ESP-NOW sensor, var
  enh_outdoor), modified versions of `custom_components/hmi_slots.h` and `buttons/slot_button.yaml` (ESP-NOW Home
  additions inside `#ifdef USE_ESPNOW_HOME`: the lab HMI compiles unchanged).
- Slots: ESP-NOW Home lists before the HA ones, names "ESP · name", ids `enh:<node>/<channel|t|h|b>`. "Aggiungi
  dispositivo" page (Config → Aggiungi) with a keyboard for the name; room = enh_room.
- The panel's relay = **WiFi device** (CAP_WIFI = 0x04): paired like the others, commands over WebSocket
  (`dev_hello/dev_status/dev_cmd/dev_result/dev_state/dev_hb`, described at the top of web.cpp), offline when the
  WebSocket closes; no radio, no PlatformIO OTA. "After a power cut" saved in the ESPHome preferences.
- Included in both HMIs (2026-11-26): living room (panel relay exposed, room Sala, "Aggiungi" at 0,1) and lab (room
  Laboratorio, "Aggiungi" at 0,2 because 0,1 is the thermostat). Relay exposed in both at the user's request; in the
  lab it is also the boiler relay (gestione_termostato.yaml).
- PIN in HA's `secrets.yaml`: `espnow_home_pin` (in quotes). The ESP rete is looked up as `esp-now-home.local` with
  asynchronous mDNS at every reconnection (follows IP changes); an IP written in enh_host works too.
- Local compile test: ESPHome 2026.11.1 in a temporary venv, fake secrets. The user compiles from HA.
  Since 2026-12-05 there is an ESPHome 2026.11.2 venv in `~/.local/share/esphome-venv`: copy of `riferimenti/` + the
  `hmi/` files + the package included in hmi-sala.yaml, compiled in the temporary folder.
  **Not in /tmp** (2026-12-07): /tmp is a 3.6 GB tmpfs in RAM, two ESPHome builds there filled it ("Quota disco
  superata") and caused the compiler crashes; build in `~/.cache/enh-prove/` with `IDF_PY_BUILD_JOBS=4`.

### Doorbell (2026-12-05, requested by the user; first part: HMI)
- The video doorbell of `../Campanello_Smart_13_ESPHome` (S3-CAM N16R8 on the ES8388 audio expansion, working with
  ESPHome + HA's VoIP Stack) is to be brought into this project with C++ firmware. The user's decisions: the phone's
  microphone will go through **Tailscale Serve** (valid HTTPS, required by the browser); alerts on the **open
  page/app and the HMI panels**; ntfy (notifications with the app closed) and a native app set aside (iPhone: no
  background without APNs).
- For now the doorbell is a **camera** (NODE_CAMERA) that also sends `{"cmd":"dev_state","ring":1}`. ESP rete:
  `wifiDevRing()` (presses within 5 s count as one), event `{"evt":"ring","id","name"}` to page and HMI; test without
  hardware with the WebSocket command `{"cmd":"ring","id"}` (PIN needed) or `citofono <id>` from the console.
- HMI: the component's `on_ring(url, name)` trigger; the package (scripts `enh_ring`, `enh_wake`) wakes the screen
  with the brightness of the time of day and opens `camera_page` with `cam_open` (idx 99 → main page on closing;
  without IP/key: the page with "Telecamera del citofono non raggiungibile"). Var `enh_ring` (default true).
  Needs telecamere.yaml and backlight_time.yaml (already in both panels). No chime: the Guition has no speaker.
  **Tested by the user on 2026-12-05 on both panels** (recompiled from HA, test with `{"cmd":"ring","id":5}`): works.
- HMI live-view timeout (2026-12-07, requested by the user: it stayed open too long): interval in the package,
  `enh_ring_timeout` (60 s, opened by the doorbell) / `enh_cam_timeout` (120 s, from the slots), the count restarts
  while audio is on; telecamere.yaml's 5 min cam_timeout stays as the upper limit.
- **HMI with audio** (2026-12-07, requested by the user: prepared, hardware not fitted yet): optional package
  `hmi/pages/espnow_home_audio.yaml` (wiring in the comments) + `speaker`/`microphone` options of the component
  (defines USE_ESPNOW_HOME_SPEAKER / _MIC). MAX98357A + INMP441 on one I2S bus (shared BCLK/LRCLK): **half duplex**
  (the HMI has no AEC: the speaker is stopped while talking, it restarts 300 ms after the microphone stops). Frames
  as the page; speaker with a 100 ms reserve and gain 4 with a limiter; microphone → stream buffer → 320-sample
  frames from loop(). Buttons in the `top_layer` (LVGL pages from different packages are not merged by id), shown
  only with the camera_page opened by the doorbell (cam_from_idx 99); closing the live view stops the audio. Pins:
  from the user's photo (2026-12-07) their panel is the **version without relays** ("V1.2"): on the relay pins there is
  an **NS4168 I2S amplifier already fitted** (U4) with a 2-pin "Speak" connector (P7), plus an IP5306 battery
  charger (BAT connector); no microphone. Speaker defaults BCLK 1, LRCLK 2, DOUT 40 (forum pins, to be confirmed:
  speaker-only first); INMP441 microphone with SCK/WS soldered on the 0 Ω resistors next to the NS4168 and SD on
  GPIO41 (microSD slot, DAT0 per the forums, to be checked with a meter). On this version the hardware file's
  internal_relay_1/2/3 and "Relay 1" switch must be removed (and enh_relay: the "relay" was the amplifier's data
  line). The component now AUTO_LOADs `switch` (without any switch in the config it did not build). Built locally
  (ESPHome 2026.11.2, copy without relays, with audio and without); not tested on the panel.
- **Xiaozhi Ball V2 as an intercom** (2026-12-07, the user's idea: it already has a microphone, an ES8311 speaker and a
  round 240x240 screen): it stays ESPHome with HA's voice assistant; package `hmi/pages/espnow_home_ball.yaml` + sound
  `hmi/sounds/dindon.wav` (the doorbell's own ding-dong, 16 kHz WAV). ESPHome mixer: `enh_media_spk` (assistant) and
  `enh_call_spk` (doorbell) on i2s_audio_speaker; microphone = MicrophoneSource of i2s_mics. Call `enh_call` 0/1
  ringing/2 answered: ding-dong, orange LED, doorbell photo every 10 s (online_image 240x180, the user's choice), tap
  = answer/hang up, finger ≥ 0.4 s = talk (half duplex; microphone unmuted only while talking), timeout 60 s
  unanswered / 180 s without talking, wake word paused. Hooks in the user's file (copy in riferimenti/xiaozhi/, not in
  git: it has IPs and names): announcement_pipeline → enh_media_spk, `speaker.is_playing: i2s_audio_speaker` (with 3
  speakers the id is required), draw_display / start_wake_word / tap_action become dispatchers (the originals with
  the `_assistente` suffix), long press and screen_wake respect the call, enh_ring_page page in the display. Lists
  merge with `!extend` (media_player files), pages do not.
- **Renamed from "campanello" to "citofono"** (2026-12-10, requested by the user: in Italian "campanello" is
  ambiguous local jargon; in English it stays "doorbell"): folder `src/citofono/`, environment `citofono`,
  -DCITOFONO, citofono* functions, role "citofono", mDNS esp-now-home-citofono, configuration network
  "ESP-NOW-Home-Citofono", TN_CITOFONO (same bit), console command `citofono <id>`, texts and docs. The OTA check
  also accepts the old "ENHFW1|campanello|" mark (a string kept in the .bin: the old firmware accepts the new one;
  rolling back works). External names stay: the device "Campanello_Smart" in the registry,
  `../Campanello_Smart_13_ESPHome`, Campanello_Test_Kit. Uploaded to the doorbell (id 8) and the ESP rete the same day.
- **`citofono` firmware** (2026-12-07, the user's choice: inside esp-now-home; the ESPHome project stays
  suspended, untouched): environment `citofono` = `src/camera/` + `src/citofono/citofono.cpp`, -DCITOFONO.
  Role "citofono" (identity card and OTA check: camera and doorbell do not swap firmware), mDNS
  esp-now-home-citofono, configuration network "ESP-NOW-Home-Citofono"; tools/ota.py treats it like the camera
  (with several paired cameras: --upload-port <name>). No IO2 LED (GPIO2 = amplifier, low already in
  citofonoPreinit(), before anything else). ES8388 codec over **software I2C** on 14/47 (the camera driver uses the
  old I2C driver, Wire the new one: together they can stop the start-up), Campanello_Test_Kit's sequence with ADC
  +24 dB and input 2 (0x0A = 0x50); I2S with ESP_I2S 16 kHz 16-bit stereo, MCLK 1 BCLK 3 LRCK 42 DOUT 46 DIN 41.
  K2 (GPIO21, 30 ms debounce) → enhSuonato() (dev_state ring, sent within 30 s if disconnected) + "ding-dong" (E-C
  with harmonics, amplifier on only while it plays). Builds; **not uploaded yet** (the S3-CAM still runs ESPHome:
  first upload from the COM socket with BOOT+RST).
- Uploaded to the S3-CAM on 2026-12-07 (USB the first time, then OTA; paired as "Campanello_Smart", id 8): K2 reaches
  the HMIs (tested by the user). Codec: with the bit-bang at 5 µs the read-back failed (the line rises only through the
  pull-ups), at 10 µs it works. ESP rete page (2026-12-07): `ring` event → `doorbell()`: ding-dong with Web Audio (the
  context is unlocked at every tap: with the automatic login and no tap the browser does not play it), vibration,
  notice, browser tab title for 30 s, camera window in live view with "🔔". Tested with the simulated ESP rete
  (Playwright: no errors, 6 oscillators, live view open); uploaded with otafs.
- **Audio** (2026-12-07): **listening** (user: quality very good, normal delay; ADC +24 dB, page gain 4 + limiter,
  120 Hz high-pass) and **two-way talking** ("Parla" = a tap opens the phone microphone, another closes it; listening
  continues meanwhile). Everything goes **through the ESP rete's WebSocket**, so a page on HTTPS needs only the ESP
  rete's address: binary frames [type, id low, id high, PCM 16-bit LE mono 16 kHz], 2 = microphone (doorbell →
  listeners, 32 ms), 1 = voice (talker → doorbell, 20 ms); JSON `listen`/`talk` {id, on} from the page, `dev_audio`
  {listen, talk} to the doorbell. ESP rete: `audioRelay()` in the AsyncTCP task (no queue; a slow client loses frames,
  max 4 listeners, one talker: "Sta già parlando qualcun altro"), counters in `info` → `audio` (arrivati, inoltrati,
  persi, scartati). Fixed while testing: after a restart without closing the connection (OTA) the ESP rete kept two
  WiFi slots with the same id and the audio went to the stale one: at dev_hello the old slot with the same MAC is
  closed and freed.
- **Doorbell audio engine** (`citofono.cpp`): one task writes the speaker and reads the microphone in blocks, in
  lockstep (chime precomputed in PSRAM, voice from a 0.5 s stream buffer with 0.1 s reserve, max 0.3 s, gain 2;
  amplifier on while something plays + 150 ms). **Echo cancellation = esp-sr AEC** (already linked in the Arduino
  libs): `aec_create_from_config` with **caps = MALLOC_CAP_SPIRAM**, AEC_MODE_FD_LOW_COST, filter 4, NLP aggressive,
  block 512 samples (32 ms). With `aec_create(…VOIP_HIGH_PERF)` the internal RAM ran out: WiFi stuck on "Mi collego"
  and the microSD failed with "allocate_dma_buf: not enough mem" (recovered over USB; auto-reset of the CH343 worked
  this time). Now 14 KB internal, ~199 KB left free, aec_process ~10-13 ms per 32 ms block. The reference is the block
  played `ECO_RITARDO_MS` = 91 ms earlier (measured with `/api/eco`: 32 ms of noise, cross-correlation; clarity
  60-90), the rest is covered by the filter. Protection: 2 crashes in a row within 60 s of a start with the AEC →
  started without AEC (half duplex: microphone muted while the speaker plays), RTC_NOINIT counter. `/api/eco?aec=0|1`
  switches it for tests; `/api/eco` also returns aecUs/aecUsMax/giroUsMax/micPersi. enh.cpp drains the microphone
  buffer each round (taking one block per round it fell behind while voice was arriving).
  **Measured** (PC → ESP rete → doorbell, 440/1000 Hz tones at 5000 × gain 2 while listening): echo without AEC
  1000 Hz 715, 440 Hz 113 (RMS ~630 over a background of 50); with AEC 0-2 (≈ −35 dB, RMS equal to the background), 4 s
  of microphone out of 4. Page tested with Chromium's fake microphone. **To be tested by the user**: a real
  conversation (voices together, NLP during double talk) from the PC with the Chrome flag; from the phone HTTPS is
  needed (Tailscale Serve: the HA add-on accepts only `127.0.0.1` targets for its `services`, so a forwarder inside HA
  would be needed; set aside by the user on 2026-12-07).
- **Call taken in one place** (2026-12-09, requested by the user: the ring reaches everyone, whoever interacts keeps
  it): WebSocket `ring_ack {id, da}` (also `listen`/`talk` on count); the ESP rete keeps the ring time per node
  (`ringAt`, 3 min) and on the first answer sends the others `{"evt":"ring_end","id","name","da"}` (da = the panel's
  registry name for WiFi devices, otherwise what the page sent: iPhone/iPad/Android/PC). Page: pointerdown inside
  camDlg (not × nor the backdrop) = ack; ring_end closes the window if this page did not take it, toast "Ha risposto
  X". C++ panel: first tap on the ring photo takes it (`reteRispondo`, window extended to 3 min), Rispondi too;
  ring_end closes the photo. ESPHome component: `ring_ack()`, trigger `on_ring_end(name, by)`; espnow_home.yaml closes
  the camera_page opened by the ring, the ball hangs up while still ringing. Page tested with the simulated ESP rete; **tested by the user on 2026-12-09 on the real doorbell**: works; the Xiaozhi ball package compiled by the user the same day.
- To do: HTTPS with Tailscale Serve (cameras' photos and live view also come over http: blocked on an HTTPS page),
  history/automations/MQTT, manual chapter.
- Note (2026-12-07): one link failed with "bad_cast.o (.debug_frame) is too large" with the swap almost full; run
  again, it built. A transient memory error, not the code.

### Weather and an HMI without Home Assistant (2026-12-08, requested by the user)
- **Weather** (`src/rete/meteo.*`, the user's choice: Open-Meteo downloaded by the ESP rete): "meteo" task (core 0,
  8 KB) with esp_http_client over HTTPS (`esp_crt_bundle_attach`, the bundle is already in the libraries) to
  api.open-meteo.com with the home location: current temperature_2m/weather_code/is_day, daily weather_code/max/min/
  precipitation_probability_max, 3 days, timezone=auto. Every hour, at once at start-up (it waits for WiFi, valid time
  and location), again when the location changes (meteoAggiorna()); error → retry after 5 min keeping the data. WMO
  codes → Home Assistant conditions (sunny, clear-night, partlycloudy, cloudy, fog, rainy, pouring, snowy-rainy, snowy,
  lightning-rainy, exceptional). **Daily icon** (2026-12-12, reported by the user: "rain" on the panels while every other
  forecast said sun/clouds): Open-Meteo's daily weather_code is the *worst* hour of the day (one hour of freezing fog at
  dawn = code 56 "freezing drizzle" with 0 % and 0 mm), so the ESP rete also asks precipitation_sum and
  cloud_cover_mean: rain/snow/storm only with ≥ 1 mm and ≥ 40 %, otherwise (and for fog) sunny < 25 % clouds,
  partlycloudy < 70 %, cloudy above (`condizioneGiorno()`); the current condition stays the real one. Event `meteo` {ok, ora, errore, attuale{temp,cond,codice}, giorni[{data,cond,codice,
  min,max,pioggia,mm,vento,uv,alba,tramonto,ore}], testo "cond;min;max|…" like the old sensor.hmi_meteo}, also in the snapshot; console `meteo
  [aggiorna]`. Page: strip above the rooms (emoji, now + 3 days, 💧 from 30 %), errors translated in SRV;
  tools/screenshot.py has example data. Request tested from the PC with generic coordinates (749 bytes).
  **Weather detail** (2026-12-12, requested by the user: tap on today/tomorrow opens a detail): the ESP rete also asks
  hourly temperature/weather_code/precipitation_probability/precipitation/cloud_cover/is_day/wind and daily wind max,
  UV max, sunrise/sunset; `ore` = 24 × [temp, cond, prob, mm, wind km/h] per day (index = hour; hourly icon with lower
  thresholds 0.1 mm / 30 %, fog kept), ~2.7 KB in all; response read with a PSRAM allocator, `Meteo` in PSRAM. Page:
  tap on "now" or a day → `#meteoDlg` (day buttons, summary, rain/wind/UV/sunrise/sunset, 12 hours every 2 in a grid of 6 columns (4 on a phone), no scrolling, like the panels; today from
  "Adesso"). C++ panel: `scrMeteo` in ui.cpp, opened by the header weather (today) and by a day of the rest screen
  (the press point is checked against the day boxes in `svegliaDaRiposo`); goes to rest like the home. All on one screen without scrolling (the user's request): day buttons in the header, summary left, rain/wind/UV/sunrise/sunset right, 12 hours every 2 in two rows of 6 (today: "Adesso" then the next ones). Uploaded to
  ESP rete, page and both panels the same day; page tested with the simulated ESP rete (it/en).
- **HMI without Home Assistant**: the user chose a **new C++ firmware in PlatformIO** (LVGL) for the Guition
  4848S040, not ESPHome without api. To do. Today the HMI takes from HA: api (start-up page waiting for it), time,
  slots of the Dispositivi page (sensor.hmi_2xx_slot_stati + entity lists), homeassistant.toggle, outdoor temperature,
  weather (sensor.hmi_meteo), calendar (sensor.hmi_calendario, attributes mese/calendari/eventi).
  **Written** (2026-12-08): environment `hmi` = `src/hmi/` (LVGL 9.2 with lv_conf.h there, TinyTTF Nunito + MDI icons
  in font_data.h made by tools/hmi_font.py). schermo.* (ST7701S over 9-bit bit-bang SPI CS 39/SCK 48/SDA 47, RGB
  esp_lcd 12 MHz with bounce buffer, GT911 on 19/45, backlight GPIO38), rete.* (WiFi + settings in NVS "hmi" written
  only on change, WebSocket client like the ESPHome component, mDNS of the ESP rete, NTP; since 2026-12-30, reported by the user:
  the lab panel stayed "disconnected" until the ESP rete restarted, because it only retried with mDNS: now if mDNS
  does not answer it uses the last address the login worked with, NVS "hmi"/"ipRete"; GET / also gives "motivo" of the
  last disconnection, "scollegamenti" and "acceso" in seconds), foto.* (camera photo every
  2 s, esp_jpeg in a task), ui.* (home with clock, weather, agenda today/tomorrow, room tiles: tap = toggle, long
  press = thermostat/motor detail; rest screen, calendar, photo, settings, WiFi; doorbell opens the photo). OTA:
  `POST /api/ota` with X-Pin (role "hmi"), `pio run -e hmi -t ota --upload-port <IP>` (or ENH_HMI_HOST). Builds;
  screens checked with a PC simulator. **Flashed over USB on 2026-12-08** (CH340, /dev/ttyUSB0; ESPHome flash backed
  up first in riferimenti/backup-hmi/, restorable with esptool write-flash 0): starts, GT911 at 0x5D. First start =
  WiFi screen, then PIN (it connects like a browser, it is not paired as a node). LV_USE_LOG 0: tiny_ttf logs
  "cache not allocated" for every glyph missing from a font before the fallback (harmless, but it floods the serial).
  Orientation (2026-12-09, requested by the user: screen and touch
  together) from Settings → Schermo, 0/90/180/270° clockwise, NVS "hmi"/"rotaz" (default 180 = `SCHERMO_180`, panel
  mounted upside down): `schermoRuota()` = esp_lcd swap_xy + mirror in the copy to the frame buffer (90 = swap + X,
  180 = X + Y, 270 = swap + Y; at 90/270 the copy goes pixel by pixel) and the inverse transform in `tocco()`; screen
  invalidated. The new one is on trial: box in the middle "Tieni questo orientamento", no tap within 12 s = back to
  the previous one. 180° checked by the user; 90/270 uploaded, to be tried. WiFi: disconnect reason on the serial and on screen, a running
  scan stopped before WiFi.begin(). Connected to WiFi and to the ESP rete on 2026-12-08.
  **LVGL memory in PSRAM** (`src/hmi/lv_mem_psram.c`, LV_STDLIB_CUSTOM): with the CLIB malloc LVGL filled the internal
  RAM while scrolling the settings, WiFi dropped and mDNS's ESP_LOG aborted in lock_init (malloc failed). Now ~128 KB
  internal free; `Memoria:` line on the serial every minute.
  Backlight GPIO38 at **100 Hz** like ESPHome (at 5 kHz the driver did not follow: only 100 % worked), curve with a
  visible minimum from 1 %; the rest-brightness slider previews at ≥ 10 % only while held (RELEASED/PRESS_LOST save and
  restore). Version = first 8 hex of the ELF SHA256 (`firmware` in GET /, settings screen): __DATE__ changed only
  when main.cpp was recompiled. OTA over WiFi tested: `pio run -e hmi -t ota --upload-port <IP>` (~30 s).
  OTA screen (otaPct): the RGB panel loses sync whenever the flash is written (the PSRAM framebuffer cannot be read:
  shifted, striped image, seen in the user's video; esp_lcd_rgb_panel_restart() after each write did not help). So the
  .bin is first received **whole in PSRAM** (clean progress screen), then "Installo..." (OTA_INSTALLO), backlight off
  (`schermoSpegni()`), flash written, restart. schermoRiallinea() stays once a second (NVS writes). The ESP rete now
  treats a WiFi device with a known MAC but a different type as new (this panel was registered as the ESPHome relay
  "TEST_RELÈ_HMI_LAB": Aggiungi found nothing); paired by the user on 2026-12-08.
  Panel sensor (`sensore.*`, 2026-12-08, the user's request): AHT10 on GPIO43/44 like the HA panels (offset −2 °C,
  every 30 s); the serial stops when it answers (`-DSENSORE_PANNELLO=0` to keep it); default "Temperatura di casa"
  of the rest screen (ID_PANNELLO 0xFFFF); also in GET / (temp, hum). **The panel is a WiFi device**: dev_hello type
  NODE_SENSORS (paired from the page's Aggiungi, recognised by MAC, access with the PIN), `dev_state {"meas":[{k,c,v}]}`
  → `wifiDevSensors()` (same path as the ESP-NOW STATE: page, history, automations, MQTT), every 0.3 °C / 2 % / 5 min,
  dev_hb 60 s. Rest screen line (2026-12-10, requested by the user: outdoor humidity missing, icons unclear): `MDI_HOME_THERMOMETER` inside / `MDI_SUN_THERMOMETER` outside (added to hmi_font.py; regenerated with MDI 7.4.47 from jsdelivr and the Nunito of riferimenti/, fonttools in a venv), each with `MDI_WATER_PERCENT` humidity when present, 28 px so both fit in 480 px; the settings menus read "Dentro casa" / "Fuori". Rest screen: logo-scuro bottom right (tools/hmi_logo.py → logo_data.h, 200 px ARGB8888). **Emoji** (2026-12-10, requested by the user: the 🎂 of the birthdays was a box): `tools/hmi_emoji.py` → `src/hmi/emoji_data.h` = Noto Emoji black and white (OFL, src/hmi/OFL-NotoEmoji.txt, weight 500, all 1472 emoji, ~770 KB of flash), chain text → MDI icons → emoji → Montserrat; FE0E/FE0F, ZWJ and skin tones zero-width. Uploaded to both C++ panels the same day. **Symbols** (2026-12-10, the user saw "→" as a box in a history event: Nunito has no arrows at all): hmi_font.py takes a 4th argument, DejaVu Sans Bold (/usr/share/fonts/truetype/dejavu, license src/hmi/LICENSE-DejaVu.txt) → `FONT_SIMBOLI` (arrows, maths, technical, circled, geometric, misc symbols, dingbats, supplementary arrows not in Nunito: 1175 glyphs, 162 KB); FONT_TESTO now = what Nunito has of Latin + extensions, Greek, 0x2000-0x22FF (481 glyphs, 48 KB). Chain text → icons → emoji → **symbols** → Montserrat (emoji first: ☀ ✔ unchanged). Uploaded to both C++ panels the same day.
  **Doorbell audio** (`audio.*`, 2026-12-08): "Rispondi" (also without a microphone: listening only; the user's choice) → "Riaggancia" on the photo opened by the ring,
  listen + talk together (no walkie-talkie: esp-sr AEC like the doorbell, block from aec_get_chunksize, ECO_RITARDO_MS
  91 to be measured on the panel). I2S 32-bit stereo 16 kHz, NS4168 BCLK 1 / LRCLK 2 / DOUT 40 (**confirmed on
  2026-12-11** on the user's panel with the speaker: the board had the three 0 Ω links on R25-R27, towards the relays, and the speaker
  was silent; solder bridges on R21-R23 fixed it, R25-R27 left in place since the relay part is not fitted; the
  third note of the test tone crackles a little at 30 %, to be checked), INMP441 with `-DAUDIO_PIN_MIC=41` (not
  fitted: listening only); engine task on core 0 only during a call; WebSocket binary frames like the page; call max
  3 min. Speaker test: `GET /api/suono?bclk&lrclk&dout&vol` with X-Pin (`audioProva()`, three notes and a beep,
  ~2.5 s; pins limited to 1, 2, 40, 41, 42). Doorbell audio on the panel not yet heard.
  **The panel replaces the page** (2026-12-08, the user's request; only writing automations and configuring the
  integrations stay on the page). Phase 1 (`dettaglio.cpp`, `abbina.cpp`, `finestre.cpp`, helpers in `ui_int.h`):
  tap = command as before; **long press = full-page detail** for every device (sensors, contacts, PIRs: tap does
  nothing): commands, measurements, name/room (keyboard window with the rooms as proposals and accented letters),
  power-on state, Alexa/MQTT switches (only when that integration is on), thermostat sensor/mode/hysteresis, motor
  calibration screen (PIN), info, Rimuovi (PIN + second tap within 6 s). The screen is rebuilt only when its
  "signature" changes, otherwise values are updated. "+" in the header next to the cog = Aggiungi dispositivo (PIN,
  `pair` 60 s, list of found devices, name, room, `accept`). PIN asked only for big changes (checked against the
  saved PIN; 5 errors close the window). **Phase 2** (`storico.cpp`, 2026-12-08): charts and events from the ESP rete's microSD, the same files as
  the page through `GET /storico/file` with X-Pin (IP taken from the WebSocket, `reteIp()`), downloaded by a "storico"
  task (core 0, 8 KB, one request at a time, the newest wins) into PSRAM vectors. Detail page: "Grafici" (only with
  measurements or battery) and "Eventi" buttons, only with the microSD ready (`reteSdPronta()`, part of the signature).
  Charts: 24 hours / 7 days (5-min files), 30 days (hourly averages with the min-max band), year (daily averages); one
  chart per measurement drawn once into an RGB565 canvas (436 × 180, ~157 KB of PSRAM each, freed on leaving), columns
  = pixels (average/min/max of the points on the same pixel), gap > 2.5 intervals = broken line, minimum span per
  measurement as on the page; finger = vertical line, dot, value and time. Events (history icon on the home, next to
  the "+", hidden without a microSD; from the detail page = only that device): month with ‹ ›, filter
  Tutti/Avvisi/Rete/Movimento, at most 120 rows (the whole file, max 4000 rows, in PSRAM), new ones (`evt:"evento"`,
  last 50 kept in rete.cpp) are added live to the current month. Both screens go to rest like the detail page. Icon
  `history` added to hmi_font.py (Nunito from riferimenti/, MDI 7.4.47 downloaded). Tested with the simulator (fake
  files instead of the SD, a thread instead of the task) and uploaded to the panel: **tested by the user on 2026-12-08, all OK, no flicker**.
  **Relay tap** (2026-12-08, the user saw an on/off flicker on the C++ panel; the ESPHome panels never had it):
  `Attesa` in ui_int.h, the new state shows at once and is held for 1.5 s whatever arrives, then the real state as
  soon as it matches (at most 4 s); a second tap within 0.4 s = touch bounce, ignored; pressed tiles are darkened
  (`premuto()`, colour filter) instead of turning grey (fixed: tested by the user on 2026-12-08). **Camera live** (2026-12-08, asked 3-5 photos/s): foto.cpp
  follows the camera's MJPEG `:81/stream` (chunked, parsed by hand); if busy (one viewer) photos one after another
  every 250 ms, stream retried every 15 s. The doorbell sends ~8 photos/s; to be checked on the panel.
  **Rest screen** (2026-12-08, the user's requests): touch always active, wakes at the first contact (PRESSED) anywhere
  (a weather day opens its detail, rebuilt only when the weather changes) and `lv_indev_wait_release()` so the same finger
  presses nothing on the home (it had switched a relay). Agenda bottom left beside the logo: today's events not yet
  ended (or tomorrow's), calendar colour bar, max 3 rows.
  **Information of choice above the logo** (2026-12-19, requested by the user; `src/hmi/info.cpp`): NVS "hmi"/"info" =
  "<id>/<what>" (temp, a measurement, stato, stato<channel>, stampa = only while printing, 0/ups), menu in Schermo →
  Schermata di riposo. Weather made compact (pad_row 2): the agenda ended up over the rain line (the user's photo).
  Rest from the screens meant for reading after at least 5 min (`RIPOSO_LETTURA_S`), home with the chosen time, settings never. Uploaded to both panels: tested by the user, OK.
  **Settings on the panel** (`sistema.cpp`, 2026-12-08, phase 3 of "the HMI replaces the page"): Casa read-only, Collegamenti
  (Alexa and MQTT on/off with the PIN, "Collega un Echo" with the countdown / "Basta così", authorised Echos with
  "Dimentica"; MQTT keeps host/port/user/prefix and never sends the password), Ventola (mode + thresholds), "Cambia il
  PIN dell'ESP rete" (current PIN, new twice; on the `auth` "PIN cambiato" the panel saves it and reconnects), ESP rete
  state and microSD. Data from `sistema()` (rete.cpp keeps wifi/casa/fan/mqtt/sd/alexa of snapshot, `info` and events),
  `info` every 5 s with the settings open. Configuring brokers, calendars and other cameras stays on the page.
  Groups like the page (user's request): list with a summary under each name → group → "<": Schermo (brightness, rest
  screen), Generali (Casa, PIN), Rete (panel WiFi, connection to the ESP rete), Collegamenti (Alexa, MQTT), Sistema (fan,
  ESP rete, microSD, this panel). No PIN → opens on Rete; back from the WiFi screen → Rete. The "→" glyph is not in the
  Nunito subset (it showed as a box): use MDI_ARROW_RIGHT_THIN.
- **Sensors chosen by capability** (2026-12-10, bug found by the user: "T/H ESTERNO" was missing from the lab
  panel's sensors): after an ESP rete restart a sensors node has only `kinds` (no temp/meas) until its first STATE
  (ESP-01: up to 5 min), and the panel listed only nodes with a value. Now `Nodo::sa(k)` = value, `meas` or `kinds`
  (old NODE_TEMP_HUM: temp/hum); used for Dentro casa / Fuori and for the thermostat sensor in the detail page.
  Uploaded to both C++ panels the same day.
- Page on a PC (2026-12-08, requested by the user: cards squeezed, a lot of space before the calendar column): from
  1180 px `.grid` = auto-fill minmax(220px), from 1600 px minmax(240px) and main up to 1840 px (rules placed after the
  base .grid rule, otherwise it wins).
- Page theme (2026-12-08, requested by the user): Settings → General → Tema = Automatico/Chiaro/Scuro, localStorage
  "tema", `data-tema` on <html> set by a script in <head> (no flash of the wrong theme), theme-color metas follow.
- **Calendars** (`src/rete/calendario.*`, 2026-12-08; the user's choices: the iCloud calendars "Condiviso" and
  "iCloud" through their **public link**, "Compleanni" (HA local calendar, `.storage/local_calendar.compleanni.ics`)
  by **uploading the .ics to the ESP rete**). Sources (max 6, NVS "cal" key "fonti" JSON, written only when it
  changes): https/webcal link or LittleFS file `/cal<id>.ics` (max 256 KB, kept in PSRAM during otafs: fsTieni/fsLibera
  in web.cpp). Task "calendario" (core 0, 8 KB) every 15 min, at every change and when the month changes: streaming
  iCalendar reader (folded lines, VEVENT/VALARM, DTSTART/DTEND/DURATION, all-day / TZID read as home time / Z, RRULE
  DAILY/WEEKLY/MONTHLY/YEARLY with INTERVAL/COUNT/UNTIL/BYDAY also -1FR/BYMONTHDAY/BYMONTH, EXDATE, RECURRENCE-ID,
  CANCELLED), current month only (max 400 occurrences in PSRAM, 80 output lines). Output like the old
  sensor.hmi_calendario: mese "AAAA-MM", calendari "Name;#col|…", eventi "cal|d0|d1|time|title|place". WS event
  `calendario` (also in the snapshot), commands `calendario {id,nome,colore,url}` (one at a time: WebSocket commands are 400 bytes at most; beyond that it now answers "Comando troppo lungo" instead of dropping it silently) / `calendario_del {id}` / `calendario_aggiorna`, POST
  `/calendario/file?id=`, console `calendario [aggiorna]`. Home of the page (2026-12-08, requested by the user): strip `#agenda` under the weather (today + next 6 days, max 6
  rows), tap → month dialog `#meseDlg` (dots per calendar colour, tap a day = its events); from 860 px the month is always
  beside the list (tap a day = its events in the list, `agSel`), from 1180 px weather + agenda in `<aside id="lato">`
  as a 340 px right column (the user's request); tested with the simulated
  ESP rete and on the real one. Settings page: Settings → Connections → Calendars (the file of a new
  calendar is sent as soon as the event brings its id). Reader tested on the PC with the birthdays file and test
  cases (weekly with EXDATE, moved occurrence, last Friday, multi-day, cancelled): correct. Page tested with the
  simulated ESP rete. **Uploaded to the ESP rete on 2026-12-08** with the user's 3 calendars (links in NVS, never in
the repository): December 10 events, same dates and times as recurring_ical_events (Python); on the PC the same for
every month of 2026-2027 of the 3 files.
- **ESPAsyncWebServer pitfall** (found on 2026-12-08): a `text/plain` body whose first `=` comes before any `{`, `[`
  or `&` is parsed as a form and never reaches the body handler (POST /auto answered "accesso non valido o script troppo
  lungo" for a script with `int x = 0;` before `void automazioni() {`). The page now sends the script as
  `application/octet-stream`; with curl use that type too.
- **ESP-01S relay test** (2026-12-08): TEST_RELÈ_01-S stopped answering and had to be paired again (suspected: relay
  switching → brownout → 3 quick restarts → pairing erased by the quick-boot reset). The user gave it its own power
  supply; a **temporary page automation** switches it on and off every hour and logs "Prova 01-S n.N acceso/spento:
  OK|FALLITO" as avviso events in the SD history (the original script was only the examples). To be checked on
  2026-12-09/10, then the script restored. **Ended on 2026-12-10** (the user's request): 91 OK and 3 FALLITO, all on
  12/08 in the first hour while the ESP rete was restarting; no errors afterwards. Example script restored. If the
  problem comes back: after a quick restart the relay starts off.
- **ArduinoJson 7.4 pitfall** (found on 2026-12-08): `j["x"] = s.field` with `field` a `char[N]` reached through a
  `const` reference is taken as a literal: only the pointer is kept (and length N−1). With local data or data shared
  between tasks → garbage in the JSON (the weather's 3 days made the snapshot invalid UTF-8). Use
  `(const char*)s.field` (copied). nodeJson with `const Node&` is fine only because nodes are global and change in
  the same task.

### Automations and home (phase 6, first part)
- The user's choice: automations **written in C++** (free calculations, e.g. the difference between two sensors), not
  menu rules. User file `src/rete/automazioni.cpp` (function `automazioni()`, 10 times per second, no delay),
  Italian functions documented in `src/rete/auto_api.h`, engine in `src/rete/auto_engine.cpp`. Edit →
  `pio run -e rete -t ota`.
- API: readings by device name (temperatura, umidita, batteria, acceso, aperto, movimento, online, da_quanto; NAN/false
  if missing or offline), commands (accendi/spegni only if needed, max one send every 5 s until confirmed; commuta;
  accendi_per with a timer; avviso with 1 min anti-repeat), time (ora_valida, ora, minuto, giorno_settimana, alle,
  tra), sun (dopo_alba(min), dopo_tramonto(min), buio(min), giorno(min), minuti_alba/tramonto), events quando()
  (= appena(), the user's preferred name)/ogni()/cambiato() with state per code location (__COUNTER__; reset when the
  time becomes valid). Unknown name → warning on the page (once).
- Protection: `enableLoopWDT()` (5 s) + counter of crash/watchdog restarts in RTC_NOINIT: 3 in a row → automations
  disabled (banner on the page, `casa` in the console) until a new firmware is uploaded; reset after 2 min OK.
- **Pause** (2026-12-10, requested by the user: in Generali "Automazioni: attive" looked like a switch that did not
  exist): `autoPausa()`/`autoInPausa()` in auto_engine.cpp, NVS "auto"/"pausa"; stops automazioni() **and** the page
  script (serviceTimers keeps going: running accendi_per() timers finish); on resume quando()/cambiato() start afresh
  (nothing fires for what changed during the pause); notify + avviso event. WebSocket `auto_pausa {on}`, state in
  `script.pausa`. Page: Settings → General → **Automazioni** section (Tutte: on / paused / disabled by crashes; written in the </> editor:
  on / stopped at line N / not running / none; "Apri le automazioni", "Metti in pausa" / "Riprendi"), the same button
  in the </> editor, banner "Automazioni in pausa. Riprendi", Generali summary. The "Automazioni" row in Casa was
  removed. Tested with the simulated ESP rete (it/en).
- Home (`src/rete/casa.*`): location in NVS "casa" (label, lat, lon) chosen from the page (Impostazioni → Generali → Casa: 107
  Italian provinces with the coordinates of their main town, or precise lat/lon); NTP (pool.ntp.org, time.inrim.it)
  with TZ CET-1CEST,M3.5.0,M10.5.0/3; sunrise/sunset with the Almanac for Computers algorithm (zenith 90.833°),
  verified with a city in northern Italy (25/11: 07:25 / 16:41). WebSocket: command `casa`, event `casa` (also in
  the snapshot, with `auto`).
- **Automations from the page (2026-11-27, tested on the ESP rete)**: C interpreted with PicoC v2.3.2 (BSD-3) in
  `lib/picoc` (changes `#ifdef ENH_HOST`: only ctype/math/stdbool/string, instruction limit per run
  `PicocStepBudget`, integer division by zero → error, build -std=gnu11; see lib/picoc/README.md). Layer in
  `lib/picoc/src/platform_enh.c` (same functions as auto_api.h + isnan; optional parameters read from the stack like
  PicoC's printf; quando/ogni/cambiato per line+column; errors in Italian with the line; checkCalls: every name
  followed by "(" must exist even if the line is never executed), C↔C++ bridge `enh_bridge.h` / auto_engine.cpp.
  `src/rete/auto_script.*`: script in LittleFS /automazioni.c (kept across otafs: web.cpp sets it aside and writes
  it back), 10 Hz tick together with automazioni(), runtime error → script stopped + warning. loop() stack 32 KB.
  HTTP `GET /auto`, `POST /auto?azione=verifica|salva` (verifica = a separate dry-run interpreter); event `script`.
  Page: </> button at the top, editor with line numbers, Verifica / Salva e attiva (Ctrl+S) / Annulla, help. PC test
  (picotest): one run ~24 µs, fixed memory ~11 KB after the first load.

### Camera (phase 6, second part) — step 1: the camera alone
- Hardware: ESP32-CAM AI-Thinker (4 MB PSRAM, OV3660, 1-bit microSD to keep the flash GPIO4 free), environment
  `camera` (board esp32cam, min_spiffs.csv partitions for OTA). Indoor. Chosen functions: "almost video" live view,
  periodic snapshots on microSD with a configurable interval, browsable archive (event bursts: later).
- `src/camera/`: camera.h (description), foto.cpp (camera initialised at UXGA to allow any resolution, mutex on the
  photos, archive task: /YYYYMMDD/HH/HHMMSS.jpg aligned to the interval, cleanup by days and below 10 % free),
  http.cpp (esp_http_server: port 80 page/photos/API/archive/OTA with CORS; port 81 /stream MJPEG, one viewer, max
  10 min), main.cpp (WiFi from NVS "cam", configuration network "ESP-NOW-Home-Cam" with its random password like the ESP rete,
  NTP, mDNS esp-now-home-cam.local), pagina.h (test page and WiFi selection).
- Access key camKey (empty = open): set by the ESP rete at pairing (step 2).
- OTA: `pio run -e camera -t ota` → POST /api/ota (checks the ESP32 chip and the "camera" identity card); host in
  custom_cam_host / ENH_CAM_HOST.
- Log on the microSD (2026-12-05, proposed by the user after the "Telecamera Sala" stayed for hours on the
  configuration network): every 2 s the new log lines go to `/log.txt` with date and time (or "+Ns" without the time);
  over 1 MB → `/log-vecchio.txt`. Read with `/api/log?sd=1` (`?sd=vecchio`). At start-up "Motivo dell'avvio" (reset
  reason). WiFi: retry every 2 min with disconnect() before begin(); no home WiFi for 15 min and nobody on the
  configuration network → restart.
- **Backup copy of the settings** (2026-12-05, requested by the user after the lost NVS): WiFi, key, cfg, mov and the
  configuration network password in the `spiffs` partition (unused by the camera), two 4 KB sectors in turn with
  seq + CRC32, written only when something changes (configSave, wifiSalva, start-up). At start-up, if the WiFi is
  missing from the NVS, the NVS is rebuilt from the copy ("ATTENZIONE: impostazioni perse, ripristinate...").
  Not on the microSD: whoever pulls it out would read the WiFi password. cfg/mov restored only if their size has not
  changed. Copy created on the Telecamera Sala; the real restore (NVS erased with esptool) not yet tested (the user
  trusts it).
- **Image adjustments** (2026-12-07, requested by the user: mirroring besides flipping, then "every possible
  adjustment"): Regolazioni section on the camera page, with a preview next to it (every 3 s, only while visible).
  `capovolta` now = vflip only, new `specchiata` = hmirror (before, capovolta = vflip + hmirror, 180°). CamConfig from
  8 to 60 bytes: `cfgCarica()` also reads the old format (CAMCFG_V1, specchiata = capovolta), from NVS and from the
  backup copy. 22 adjustments (enum Reg: brightness, contrast, saturation, sharpness, noise, effect, AWB, AWB gain, WB
  mode, AEC, AEC2/DSP, AE level, manual exposure, AGC, manual gain, gain ceiling, BPC, WPC, gamma, lens, DCW, test
  bars); `regMask` = chosen by the user, the others stay at the driver's values (on the OV3660 the default sharpness
  and gain ceiling are not 0). Per-sensor limits in `camRegLimiti()` (from the esp32-camera drivers: OV3660/OV5640
  brightness/contrast ±3, saturation ±4, AE level ±5, gain 0-64, sharpness and noise yes, gain ceiling no; OV2640 ±2,
  gain 0-30, gain ceiling 2×-128×). Manual exposure/gain applied only with the automatic mode off. API
  `/api/config?reg=<name>&v=<value>`, `reg=predefinite` (regMask = 0 + camera restarted), `specchiata=`;
  `/api/stato` → `reg` {name: [current value from s->status, min, max, chosen]}. Built (camera, camera_s3, citofono)
  and page tested with a simulated camera; to be tested on the real camera.
  Uploaded to the Telecamera Sala on 2026-12-07 (old settings converted: OK). Then (same day, requested by the user)
  settings in a window as on the ESP rete: ⚙ button → Generali / Regolazioni / Movimento (from 700 px list on the left,
  on the phone list → group → ‹, the back key too), summary under each name (renderSum); the page keeps the live view
  and the archive. Zone photo and adjustments preview only while visible.
- **Deleting recordings and log** (2026-12-09, requested by the user; built, page tested with a simulated camera and
  the log filter on the PC; "oggi" tested by the user on the Telecamera Sala on 2026-12-09: OK): camera page → ⚙ → Generali → "Cancella i dati", browser-style
  period (ultima ora = now − 1 h, oggi = since midnight, ultima settimana = now − 7 days, tutto) and two checkboxes
  (photos and bursts, log), confirmed with a second tap. `GET /api/cancella?periodo=ora|oggi|settimana|tutto&foto=&log=`
  (409 without microSD, without time for the relative periods, or while one is running); progress in `/api/stato` →
  `cancella {attiva, file, fatta}`. It runs in the archive task (no race with photos, bursts and log writes), ~80 ms
  per round, without saving photos meanwhile: queue of hour folders (files HHMMSS from the limit on) and burst folders
  (whole, if started from the limit on), folders removed when empty. Log: `/log.txt` and `/log-vecchio.txt` rewritten
  without the lines from the limit on ("+Ns" lines follow the next dated line; those at the end are dropped); "tutto"
  removes them. The ESP rete's events have their own button (see "History on microSD").
- **microSD status** (2026-12-09, requested by the user: like the ESP rete's Storico): camera page → ⚙ → Generali →
  section "microSD" (type, % full with a bar, red from 90 %, used/free, archive days and since when, log KB, the 10 %
  cleanup rule) and "microSD piena al N %" in the Generali summary. `/api/stato` → `sd` + `tipo, giorni, dal, logKb,
  minLibero` (`sdInfoJson()` in foto.cpp, readdir of the root + stat of the logs). **Also in the device info**
  (the user's request: reachable everywhere): the same `sd` object in every `dev_hb` (60 s, the first 3 s after
  connecting) → NodeRt sdStato/sdMb/sdUsataMb/sdGiorni/sdDal/sdLogKb/sdTipo/sdErr → nodeJson `sd {ok, mb, usata,
  giorni, dal, logKb, tipo | errore}` → page "microSD" row in Modifica (`sdTesto`), C++ panel row in the detail
  (`Nodo.sd`). Tested with a simulated camera/ESP rete (it/en) and on the Telecamera Sala via the ESP rete.
- **Cameras' serial monitor** (2026-12-09): after a USB upload the terminal showed only NULs, even after replugging,
  until RST was pressed (probably DTR/RTS set when the monitor opens keep the board in reset; to be confirmed). `monitor_dtr = 0` /
  `monitor_rts = 0` in the camera, camera_s3, citofono, camera_test environments.
- **Fast archive lists** (2026-12-09, requested by the user): Arduino's `openNextFile()` opens every file (fopen +
  fstat) just to list it: ~7 ms per photo, the motion list of a day with ~7000 photos took ~50 s and the HTTP server
  did not answer meanwhile (httpd_accept_conn errors). Now `elenca()`/`contaFoto()` use opendir/readdir on /sdcard
  (d_type for folders): ~0.9 s. On top of that the counts of finished hours and finished bursts (start +
  MOV_RAFFICA_MAX_S, in camera.h) older than 1 min are kept in RAM (last 4 days asked for, mutex with the archive
  task, only with the time valid): ~0.05 s. Forgotten when the microSD is mounted, when a day is cleaned up and
  during/at the end of a deletion (contiGen: a count started before is not stored). Measured on the Telecamera Sala:
  same counts as before.
- **microSD checked** (2026-12-05): sdMonta() = mount + a 512-byte write and read-back test; if it is not ready it
  is retried every 30 s (inserted after start-up). Cause in `/api/stato` sd.errore and on the page: "nessuna scheda
  (o non risponde)" (card_init/0x107), "non formattata FAT32" (mount), "non scrive (rovinata o protetta)", "errori di
  scrittura" (3 failed photos in a row → unmounted). The drivers' messages during the attempt do not go to the log
  (logSdCattura in main.cpp) but are used to tell the cause; one log line only when the cause changes.
- **2026-11-27: final camera = ESP32-S3-CAM N16R8** (16 MB flash, 8 MB PSRAM AP_3v3, OV3660, CH343 on the COM
  socket, auto-reset does not work: BOOT+RST for the first upload). Environment `camera_s3` (-DCAM_BOARD_S3, qio_opi,
  default_16MB, after_reset watchdog). Pins (Freenove ESP32-S3 WROOM CAM layout, confirmed by the user's pinout):
  XCLK 15, SIOD 4, SIOC 5, Y9..Y2 16,17,18,12,10,8,9,11, VSYNC 6, HREF 7, PCLK 13, PWDN/RESET -1; microSD CLK 39 CMD 38
  D0 40. **No flash LED**: the Flash button lights the SK6812 RGB LED on GPIO48 white; "IO2" LED on GPIO2 (both off at
  start-up). WiFi -37 dBm, camera and microSD OK. /api/pin?n=&v= to test the free pins.
- Step 2 (2026-11-27, tested by the user: pairing "Test_Telecamera" room SALA, card, live view, archive, HMI; all OK.
  After a page update it must be reloaded in the browser): NODE_CAMERA = 5 ("telecamera"), WiFi device.
  `src/camera/enh.cpp`: task with WiFiClient, ws://esp-now-home.local/ws (mDNS), dev_hello {mac,type 5,key} every 5 s
  until paired, dev_status → saves the key (camKey = access key for photos/live/archive), dev_hb 60 s, CMD_UNPAIR →
  forgets the key. ESP rete: dev_* commands are accepted without a PIN too; access with the PIN (HMI) or with the
  registry key (generated at random at pairing for WiFi devices too, sent in dev_status); with neither, the device is
  only a candidate. nodeJson: ip (WebSocket remoteIP) and camKey (only to clients with the PIN). Page: card with
  preview (refreshed every 15 s), window with live view (:81/stream), flash, "Archivio e impostazioni" link to the
  camera page with ?k=. HMI: ESP cameras in the slots ("ESP · name", entity enh:<id>/c, URL computed on opening with
  hmi_slots::cam_url_of). Verified: camera connected to the ESP rete and found in the search. IO2 LED on only while
  writing to the microSD.
- **Motion (2026-11-27)**: the user's choice: no PIR or switches, only **comparing snapshots, without AI**
  (`src/camera/movimento.cpp`, in the archive task). Every 500 ms the JPEG is decoded at 1/8 with esp_jpeg (RGB888) →
  40×30 greyscale grid → compared with the background (updated 1/8 for still cells, 1/64 for changed ones), with the
  average brightness change removed; average change > 35 = lighting change (background rebuilt, no alarm). Motion = %
  of changed cells in the zone above the threshold (sensitivity 1-10) for 2 checks in a row. Zone = 8×6 grid (bits)
  drawn on the camera page. Burst in /YYYYMMDD/EV/HHMMSS/NNN.jpg (1-2 photos/s, until `durata` s after the last
  motion, max 5 min), deleted together with its day. Settings in NVS "mov" (MovConfig); API /api/movimento,
  /api/eventi, /api/evento, /api/config?mov&sens&durata&fps&zona. ESP rete: dev_state {"motion":1|0|-1} →
  hasBin/active of the camera, `movimento("name")` works for cameras too, card with Movimento/Nessun movimento.
  Measured: ~110 ms per analysis at 1024×768. tools/ota.py takes the camera's IP and key from the ESP rete
  (/ota/devices with the PIN). To be tested by the user: sensitivity tuning, burst, automation.

### Local Alexa (2026-11-27)
- `src/rete/alexa.*`: the ESP rete emulates a Philips Hue bridge (like Espalexa): SSDP on 239.255.255.250:1900,
  /description.xml and /api/<user>/lights[/<id>[/state]] on port 80 (AsyncWebHandler). Every visible relay channel
  = a "Dimmable light" (Hue id = node id × 10 + channel, uniqueid from the node's MAC), on/off only; commands go
  through the loop task (queue). PUT body as JSON or "web form" (the server puts it in the "body" parameter).
- Protection: off by default (NVS "alexa"); only authorised IPs, added when they make a request during the "Collega
  un Echo" window (5 min, closable with "Basta così"); max 8, "Dimentica" (forget) from the page; the others: 403.
- Node.opts (was spare[0]): OPT_NO_ALEXA hides a relay ("Visibile su Alexa" checkbox in Modifica).
- WebSocket: alexa {on}, alexa_link, alexa_link_stop, alexa_forget {ip}, alexa_dev {id, visible}; event `alexa`.
- Tested from the PC: SSDP, description, light list, on/off (JSON and form), 403 for the unauthorised. **Tested by
  the user with their Echo on 2026-11-27: all OK** (discovery and voice commands).

### MQTT (2026-12-01, requested by the user to attract users; the user has no broker: tested by Claude)
- `src/rete/mqtt.*`, only on the ESP rete (nodes, radio, cameras unchanged). **Off by default**: no connection, no
  work. esp-mqtt from the framework (MQTT 3.1.1 over TCP, no TLS); +110 KB of flash (1.53 of 6.55 MB).
- Settings in NVS "mqtt" (on, host, port, user, pass, prefix "enh", disc); page Impostazioni → Collegamenti → MQTT (password never
  sent back: `hasPass`); WebSocket `mqtt` command/event (also in the snapshot); console `mqtt`.
- Topics: `P/status` (LWT, retained), `P/<id>/state` JSON retained (built in mqtt.cpp, NOT nodeJson: no camKey),
  `P/<id>/avail`, `P/<id>/set/relay<N>|position|cover|mode|setpoint`, `P/bridge/state` every 60 s (chip temp, fan).
  Commands from the client task go to loop() through a queue (like the WebSocket). Publications: queue of PSRAM copies
  + task `mqttTx` with esp_mqtt_client_publish (esp_mqtt_client_enqueue sent ~1 message/s: the client task sends one
  per loop); txMutex around destroy. One device per mqttPoll, while ≤ 16 messages are waiting.
- HA discovery (per component, abbreviated keys, full topics): switch per relay channel, cover (motor), climate
  (thermostat: modes off + heat or cool, set point, action), sensors per MeasKind (persistent measKinds, so entities do
  not vanish after a restart), battery V + low battery, binary_sensor motion/door, RSSI (disabled by default),
  bridge device "ESP-NOW Home" (chip temperature, fan). unique_id = enh_<MAC>_<object>; availability = P/status AND
  P/<id>/avail. Republished when the signature changes (name, room, type, channels, kinds, cool, prefix), on
  `homeassistant/status` = online and at every connection; a removed device clears its configs and retained topics.
- Tested on 2026-12-01 with the real ESP rete and an amqtt broker on the PC: connection, discovery of the 7 devices in
  < 1 s, a simulated WiFi relay commanded via MQTT (ON/OFF/TOGGLE, state back in 30-135 ms), rename, HA restart,
  removal, broker down (page unaffected, "broker non raggiungibile", automatic reconnection). All discovery payloads
  (real ones + those of sensors/battery/contact rebuilt from the code) validated with the schemas and the template
  engine of Home Assistant 2026.11.3: 31/31 OK, no key dropped. Not yet tried with a real Home Assistant.
- Found while testing (pre-existing): removing a WiFi device (HMI relay, camera) needed two presses, because
  wifiDevSendCmd zeroed the id on CMD_UNPAIR and the dev_result was discarded. Now the id is cleared after the result.
- **Per device** (2026-12-08, requested by the user: every configured integration switchable per device):
  OPT_NO_MQTT = 0x02 in Node.opts (nodeSetMqtt, WebSocket `mqtt_dev {id, visible}`, JSON `mqtt`): a hidden device has
  its configs and retained state/avail cleared, MQTT commands for it are ignored. Page: "Visibile su MQTT" in
  Modifica (only with MQTT on); HMI: switch in the detail page.

### Telegram bot (2026-12-08, requested by the user for notifications away from home; tested on 2026-12-08 with the user's bot: link, commands, test message)
- `src/rete/telegram.*`, only on the ESP rete, **off by default**. The ESP rete calls api.telegram.org (HTTPS, crt
  bundle): nothing comes in, no port, no VPN. Task "telegram" (core 0, 10 KB) with **one persistent connection**
  (mbedTLS takes internal RAM): getMe → bot name, setMyCommands, then a loop that sends the queue (sendMessage JSON,
  sendPhoto multipart with the camera's `/foto.jpg?k=`) and asks getUpdates (timeout 2 s, limit 3, only "message");
  queues of PSRAM copies to and from loop(). Errors 401 (wrong token) / 409 (another getUpdates on the same token)
  shown on the page.
- **One HTTPS connection at a time** (`src/rete/tls_turno.*`, found on 2026-12-08: with Telegram connected only ~35 KB
  of internal RAM were left and the iCloud calendars failed with ESP_ERR_HTTP_CONNECT): weather and calendars take
  the turn (`tlsPrendi(30 s)` / `tlsLascia`), Telegram holds it while its connection is open and closes it as soon as
  `tlsQualcunoAspetta()`, then reopens it (notifications delayed ~2 s at most). A new HTTPS client must use it too.
  **mbedTLS in PSRAM** (2026-12-10, reported by the user: calendars "no longer reachable"): the Arduino libraries have
  `CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`; with HA, audio and the rest only ~42 KB of fragmented internal RAM were left and
  after the first round no HTTPS connection succeeded (weather, iCloud and Telegram stuck for 9 hours,
  ESP_ERR_HTTP_CONNECT). `tlsTurnoBegin()` calls `mbedtls_platform_set_calloc_free()` with a PSRAM calloc (internal
  only as a fallback), no library rebuild. `tlsErrore()` gives the reason (DNS, connection, timeout, TLS memory,
  TLS -0x...), translated on the page by `trRete()`; `wifi.heapMax` = largest free internal block.
- Settings in NVS "tg" (on, token, notif, chats); the token never goes back to the page (`hasToken`). Chats: max 4,
  authorised only by "Collega una chat" (5 min window) + `/start`; others get a refusal.
- Notifications (TgNotifica bits, default 31 = doorbell, warnings, errors, battery, start-up; also offline/online,
  motion, doors): from storico.cpp scriviEvento (works without the microSD too) and core.cpp wifiDevRing (photo of the
  doorbell, text if the photo fails). Commands from loop(): /stato, /accendi, /spegni (relay channel "name 2",
  thermostat auto/off), /apri, /chiudi (motor), /foto, /aiuto; names exact or unique substring.
- WebSocket `telegram {on, token?, notif}`, `telegram_link`, `telegram_link_stop`, `telegram_forget {chat}`,
  `telegram_test`; event `telegram` {on, hasToken, notif, bot, errore, chats[{id,nome}], link, inviati, ricevuti,
  persi} (also in the snapshot). Page: Settings → Connections → Telegram (tested with the simulated ESP rete, it/en,
  no JS errors). Manual ch. 15.

### Home Assistant devices in ESP-NOW Home (2026-12-09, requested by the user: the opposite of MQTT; tested by the user the same day with 2 real switches)
- `src/rete/ha.*`, only on the ESP rete, **off by default**. The user's choice: Home Assistant's **WebSocket API**
  (`ws://<host>:8123/api/websocket`, long-lived token), no broker. Task "ha" (core 0, 8 KB) with a blocking lwIP socket
  (SO_RCVTIMEO 100 ms), minimal RFC 6455 client, `auth` → `subscribe_entities` with `entity_ids` (only the chosen
  ones; compressed events a/c/r) → `call_service` (turn_on/turn_off/toggle of the entity's domain), HA `ping` every
  30 s, 75 s of silence = reconnect, retry every 10 s, rejected token: 60 s. Queues of PSRAM copies to/from loop()
  like Telegram; JSON parsed with a PSRAM ArduinoJson allocator. Host: IP, `.local` (MDNS.queryHost) or DNS name.
- **Entity list** for the page: `get_states` (one big message, up to 3 MB in PSRAM; worked with the user's HA) read with an ArduinoJson filter (entity_id, state, friendly_name, unit, device_class), only usable ones
  kept (max 2000, `Voce` in PSRAM), sent only to the requesting client (`ha_elenco`). The response is recognised by its
  `{"id":N,` prefix before parsing.
- **Devices = registry nodes** with `caps = CAP_WIFI | CAP_HA` (0x10, protocol.h), random local MAC 02:48:xx (history
  folder), confirmed at once (`nodeAddVirtual()` in core.cpp), opts OPT_NO_ALEXA | OPT_NO_MQTT (never on MQTT: the
  page and the panel hide the switch, mqtt_dev refused; Alexa can be turned on). So page, panel, automations by name,
  history, Telegram work unchanged. Mapping (NVS "ha" key "ent", blob of `EntSalvata` {node, NodeType, MeasKind,
  unit, entity_id ≤ 79}, max 48) besides on/host/port/token (token never back to the page: hasToken).
  switch/light/input_boolean/fan → NODE_RELAY 1 channel (RelayState through wifiDevState); binary_sensor
  motion/occupancy/presence/moving/vibration → NODE_PIR, others → NODE_CONTACT (`wifiDevBinary`); sensor
  temperature (°F converted)/humidity/pressure (hPa, mbar, kPa, Pa, inHg, mmHg)/illuminance/carbon_dioxide →
  NODE_SENSORS with CHIP_HA ("Home Assistant"); several sensor entities can share a node (`to`), a second temperature
  becomes M_TEMP2.
- core.cpp: sendCmd → `haComando()` for CAP_HA; CMD_GET/CMD_UNPAIR/unsupported answered locally from haPoll
  (`rispostaLocale`, not re-entrant inside sendCmd); call_service result → wifiDevResult, 10 s without answer →
  `wifiDevNoAck`, HA error → notify "X: Home Assistant dice ...". Online while the entity is available (touch every
  60 s); HA unreachable → every HA node offline with `wifiDevGone(i, false)` (no history event per device) + one
  notify. haPoll drops mappings of nodes no longer in the registry (Rimuovi, restore).
- WebSocket `ha {on, host, port, token?}`, `ha_elenco`, `ha_aggiungi {entity, name, room, to}`, `ha_togli {entity}`;
  event `ha` {on, host, port, hasToken, stato spento/collego/collegato/errore, errore, versione, entita, max} (also in
  the snapshot); node JSON `ha: [entity_ids]`, no `powerOn`/`mqtt` for them.
- Page: Settings → Connections → Home Assistant (form, entities in use with Togli, "Aggiungi da Home Assistant" dialog
  with search, max 60 rows shown, "Insieme a" for sensors); card "Online · Home Assistant", Modifica without
  blackout/MQTT, info with the entities. C++ panel: `Nodo.entitaHa`, detail without power-on/MQTT, "Entità" row
  (uploaded on 2026-12-09). tools/screenshot.py simulates it (ha off in the snapshot, ha_elenco/ha_aggiungi/ha_togli).
- Tested: page with the simulated ESP rete (it/en, no errors); the PC's fake HA was unreachable (ufw on the PC,
  no sudo); then the user configured their HA (2026.12.1) and added 2 switches: connected, states online. Manual ch. 15.

### Tuya / Smart Life devices, locally (2026-12-28/29, requested by the user to switch Home Assistant off; tested with 4 real devices and the QR login)
- `src/rete/tuya.*`: Tuya local protocol 3.3 (55AA, AES-ECB, CRC32), 3.4 (55AA, session key, HMAC-SHA256) and 3.5
  (6699, AES-GCM), from tinytuya (MIT); crypto with PSA (mbedtls 4 has no legacy headers). Task "tuya" (core 0):
  one non-blocking TCP 6668 connection per device, heartbeat 10 s, UDP announcements 6666/6667 (key
  md5("yGAdlopoPVldABfn")) to follow IP changes and to list every device seen (`tuyaVisto`). Queues to/from loop().
  NVS "tuya"/"disp" = packed TySalvato (id, local key, ip, ver 33/34/35, switch dp, nodes, up to 6 MisTuya
  {dp, MeasKind, e}: Tuya value × 10^e = MeasKind unit). Each device = relay node and/or sensors node "<name> misure",
  `CAP_WIFI | CAP_TUYA` (0x40, 0x20 is left free), Alexa/MQTT off by default, CHIP_TUYA; OTA and
  version checks skip them. A device accepts ONE local connection: a PC probe or LocalTuya steals it (after an ESP
  reboot the device may hold the stale socket for 1-2 min).
- Keys without a PC (`tuyacloud.cpp`): the Home Assistant QR login (client HA_3y9q4ak7g4ephrvke, schema haauthorize,
  tuya-device-sharing-sdk MIT). User Code → QR token (apigw.iotbing.com) → poll → access/refresh token + endpoint →
  signed requests (rid uuid4, hk = md5hex(rid+refresh), secret = hmac_sha256(rid, hk) hex[:16], params ?encdata= GCM,
  X-sign HMAC) for homes, devices (local_key) and /status (dpId; some entries have none: Smart IR). The ESP draws the QR
  (espressif qrcode → hex rows "qrm" for the page; the panel uses lv_qrcode with the text). Tokens wiped after the
  download; found devices with keys only in PSRAM; `tuya_aggiungi {id,name,room}` without key takes them from there.
  WebSocket `tuya_qr {uc}`, `tuya_qr_ferma`; "cloud" inside the tuya JSON. User Code in NVS "uc".
- Page: Settings → Connections → Tuya (User Code, QR, found list with Aggiungi; file from tools/tuya_chiavi.py still
  accepted). C++ panel: Collegamenti → "Aggiungi dispositivi Tuya" (PIN, keyboard, QR, tap → name, room), `src/hmi/tuya.cpp`.
- Not usable locally: Smart IR (no dps), cameras, battery devices. Energy (add_ele, incremental) not handled yet.

### Order of rooms and devices (2026-12-09, requested by the user: they were in alphabetical order, felt random)
- `src/rete/ordine.*`: NVS "ordine": `disp` (int16 ids in order: > 0 registry, < 0 cameras of other systems) and
  `stanze` (names separated by "\n", max 32). WebSocket `ordine {disp?, stanze?}` (sent separately: commands are
  400 bytes at most), event `ordine` (also in the snapshot). Not in the list = after, alphabetical; "no room" last.
- Page: ⇅ button in each room heading → `#ordDlg` with ▲ ▼ (devices of that room; "Ordine delle stanze" switches to
  the rooms); every move sends the whole device order (rooms in their order, this room with the new one).
  `cmpDisp` / `cmpStanze` in renderRooms. C++ panel: `ordineDisp()` / `ordineStanza()` in rete.cpp, used by
  costruisciLista; also edited from the panel (`src/hmi/ordine.cpp`, Settings → Schermo → Riordina: rooms
  with ▲ ▼, tap = its devices; same `ordine` command, shown at once with `ordineLocale`; cameras of other systems,
  unknown to the panel, stay after the device that preceded them). ESPHome panels: slots chosen by hand, unchanged.
- Tested with the simulated ESP rete (it/en); uploaded to the ESP rete and the C++ panel on 2026-12-09.

### Groups: several devices in a single card (2026-12-20, requested by the user: one HA contactor = 11 cards)
- `src/rete/gruppi.*`: NVS "gruppi" (max 12; per member: id, in view, 23-character label). The nodes stay as they were:
  only the view changes. WebSocket `gruppo` in pieces (400 bytes per command, saved with `fine`), `gruppo_del`, event
  `gruppi` (also in the snapshot). Only relays, sensors, PIRs and contacts.
- Page: ⋯ → "Unisci in una scheda sola…"; it proposes the HA entities with the same first words (at least 2) and room,
  label = the rest of the name. Expanded or not: localStorage "gruppi" (per browser). An alarm is always shown.
- HA binary_sensors: the device_class comes with the subscription → JSON `bin` "allarme" (OK / Allarme) or "stato"
  (Attivo / Non attivo) instead of Aperto / Chiuso; history and Telegram still say aperto / chiuso.
- C++ panel: `gruppo.cpp` (a tile that opens the screen, never a command from the tap on the home), `voci()` in rete.cpp
  = devices and groups in order, used by the home and Riordina. Groups are created only from the page.
- **Consumption from Home Assistant** (same day, seen by the user: a Tuya contactor without W and kWh): `classifica()` in
  ha.cpp dropped the units it did not know. New MeasKinds M_POWER (W × 10), M_ENERGY (Wh), M_CURRENT (mA), M_VOLTAGE
  (V × 10), keys power/energy/current/voltage; automations potenza(), energia(), corrente(), tensione() (PicoC too);
  history, C++ panel, Telegram, MQTT. BIT_BATT = M_COUNT, OB_BATT = 24 (MeasKind at most 15: uint16 masks).
- **Relay confirmation** (same day, requested by the user): OPT_CONFERMA 0x08 in Node.opts, WebSocket `conferma_dev
  {id, on}`, JSON `conferma`; second tap within 4 s on the page (`domanda`) and the C++ panel (`attesaConferma`), not on
  the ESPHome panels nor for automations, Alexa, Telegram, MQTT.
- Same day: "Aggiungi da Home Assistant" with a fixed height (the search field does not move when the list arrives); room
  field with a real `<select>` over the arrow (`.stanza`) instead of the datalist.

### How many devices (2026-12-02, requested by the user: as many as reasonable, so the software is not touched again)
- **60 devices** (`MAX_PEERS`; was 20), **8 WiFi devices** connected together (`MAX_WIFI_DEVS`; was 4), **12 WebSockets**
  (`MAX_WS_CLIENTS`; was 8: lwIP allows 16 TCP connections in all), 16 remembered browsers (`MAX_SESSIONS`; was 8).
  `ESPNOW_PEERS` = 20 stays (ESP-NOW limit: the radio swaps the registered peers).
- Registry in NVS in blocks of 20 ("nodes", "nodes1", "nodes2"): the first is identical to the old registry (no
  conversion), only changed blocks are written (CRC).
- Radio: a common pool of 64 queued messages (max 8 per node) instead of one queue per node (less RAM than before with
  20 nodes); at most 8 nodes with a command in flight (sleepy nodes and OTA excepted). UART send queue of the ESP rete
  250 in PSRAM (two full radioSync()), radio 48. History queue 256, per-node state in PSRAM.
- HMI component: MAX_MESSAGE 64 KB (the snapshot with 60 devices approaches the old 32 KB): needed only beyond ~45
  devices, compiled by the user from ESPHome. The nodes do not need updating. Radio and ESP rete are updated together.
- Radio queue tested on the PC. Uploaded on 2026-12-02 (radio, ESP rete, page): the 7 paired devices kept, relay on the C3
  commanded (27-127 ms), a room change kept across a restart, 8 more WebSockets together with HMIs and camera: none closed, free heap ~123 KB.
  Not testable: 60 real nodes, the registry blocks after the first; HMI component not yet recompiled.

### Mesh network and link quality (2026-12-08, requested by the user; to be tested on hardware)
- The user's choices: one hop at most; **every mains node repeats** (relay, motor, thermostat, USB sensors, ESP-01S),
  switchable per node; path **automatic, can be forced** from the page. Encryption stays end to end.
- `MSG_RELAY` (8) = `RelayHeader` {version, type, mac[6]} + a whole message, forwarded untouched
  (`RELAY_MAX_INNER` 242: `OTA_NODE_CHUNK` is now 220 for every node). Radio → repeater R (or broadcast): mac = target
  node, R sends it unwrapped (only if it comes from R's own radio: no chains). Node → R (or broadcast): mac = radio
  (FF.. = any radio, for unpaired HELLOs), R forwards it to its radio with mac = origin. The target node opens a radio
  broadcast addressed to itself. Nodes accept encrypted frames from any MAC (the key says who sent them).
- Node side `lib/protocol/maglia.h` (header-only, also for the ESP-01S): magliaRx (forwards / unwraps), magliaInvia
  (direct, via the learned repeater, or broadcast), magliaRispondi (ACK by the path the message came from),
  magliaImpara (valid new frame from the radio → path), magliaPairOk (PAIR_OK direct, or `PairOkRelayed` with the
  radio's MAC at the end). STATE: 4 attempts on the usual path, then 4 in broadcast; HELLO alternately direct and
  wrapped; when relayed, a STATE every heartbeat too (heartbeats have no ACK: otherwise a dead repeater would go
  unnoticed). CMD_REPEATER (13) value 0/1 in NVS "ripetitore" (ESP-01S: LittleFS file). Battery: path in RTC, no
  repeating. ESP-01S: peers limited to 16, the oldest is dropped (ESP8266 limit 20).
- Radio: per peer `via1` (repeater index + 1, learned from valid new STATE/HEARTBEAT/ACK), `forcedVia` (UPeerSet.via:
  0 auto, VIA_DIRECT, id); sendCurrent: attempts 1-4 on the path, 5-8 broadcast wrapped (not for sleepy nodes); ACK
  to a STATE by the path it came from; HELLO path table (8, direct preferred if heard within 10 s) for PAIR_OK.
  `U_LINK` (0x09) {id, via, lost} when the path changes (also after U_PEER_SET with the same key, for a restarted ESP
  rete) or when seq gaps (1-20, not the first message after U_PEER_SET) show lost messages. UHello + via, UPeerSet +
  via (old lengths still accepted).
- ESP rete: `Node.route` (was spare[0]: 0 auto, 0xFF direct, registry index + 1), `OPT_NO_REPEAT` 0x04; rt via, fw
  (heartbeat/HELLO; FW_VERSION = 3 = mesh), linkOk/linkTot (U_STATE/HB = ok, U_RESULT OK/NO_ACK, U_LINK lost; halved
  at 64). JSON `mesh` {via, viaName, route (0/-1/id), link %, repeater (only fw ≥ 3 mains radio nodes)}, candidates
  `via` (name). WebSocket `route {id, via}`, `repeater {id, on}`. Removing a repeater: forced routes through it go
  back to automatic.
- Page: Modifica → "Strada verso la radio", "Fa da ripetitore per gli altri", info "Collegamento radio" (diretto /
  tramite X · N % dei messaggi arrivati); "· tramite X" in the found list. Panel: the same in the detail page and in
  Aggiungi. Tested with the simulated ESP rete (Playwright) and the panel PC simulator; everything builds.

### Radio MAC kept and copy of the devices on the microSD (2026-12-08, from the cloud branch, adapted)
- From branch `claude/brave-mendel-cinb1i` the user kept points 2 and 3 (not "Identifica"). **Radio MAC**: the ESP rete
  remembers it (NVS "rete"/"radiomac"); a different radio with radio nodes in the registry gets `U_SET_MAC` (0x19,
  USetMac {mac, seqMin}): it saves it (NVS "radiocfg"/"mac", `linkBegin(mac)` → esp_wifi_set_mac) and restarts.
  Added (missing in the branch): the radio's **sequence numbers**, otherwise nodes reject the new radio as a replay and
  the nonce would repeat: the radio sends `U_RADIO_SEQ` (0x08, its reserved block limit) at start-up and at every new
  block, the ESP rete keeps the maximum (NVS "radioseq") and sends seqMin = max + SEQ_BLOCK, written to "radioseq"/
  "seqres" just before the restart.
- **Registry copy** (in clear, the user's choice): `/storico/config/registro.bin` = RegTesta {"ENHREG1", sizes, time,
  radio MAC, node count, radioSeq, CRC} + Node[MAX_PEERS] (all 60, the 3 NVS blocks), written via .tmp + rename,
  previous copy `registro-prec.bin`, skipped if the CRC (NVS "storico"/"regcrc") is unchanged; triggered by saveNodes
  when a block changed, by radio MAC/seq changes and when the card is mounted; never written by an ESP rete whose
  registry was never saved. Restore: WebSocket `sd_ripristina` → registroSostituisci (all blocks rewritten) + restart;
  page: Settings → System → Storico → "Dispositivi: copia del ... · Ripristina" (two taps). `/storico/file` refuses
  paths containing "config". Not tested on hardware yet.

### Cameras of other systems (2026-12-02, requested by the user: only preview and live view, HA YAML untouched)
- `src/rete/camext.*`: list (max 8, NVS "camext", JSON) of name, room, snapshot URL, live URL (http:// only, checked).
  The ESP rete only keeps the list; **the browser** reads the images, only with the page open. Not paired devices: no
  registry slot, no WiFi slot, no flash, archive, motion, automations, HMI, MQTT.
- WebSocket `extcam` {id 0 = new, name, room, foto, live}, `extcam_del` {id}, event `extcams` (also in the snapshot).
- Page: same card and window as our cameras (`S.ext`, negative ids, `camNode()`), Settings → Connections → Telecamere di altri sistemi.
  Redrawing the page reuses the images already loaded (also for our cameras); one preview at a time per camera, every
  15 s. Live view with no first frame within 10 s → back to snapshots (a busy ESPHome stream accepts and stays silent).
- Tested on 2026-12-02 on the real page with the user's two ESPHome cameras (esp32_camera_web_server, 8081 snapshot, 8080
  stream): previews OK, live view OK on one; on the other the stream never answers (probably taken by another viewer).
  A test page with a fake address cannot read them: Chromium blocks requests towards the home network.

### Remote access (2026-11-28)
- **Final choice: Tailscale on Home Assistant** (tested by the user from the phone on 2026-11-28: works). HA's
  Tailscale add-on: `advertise_routes: [192.168.1.0/24]` (previously empty), `userspace_networking: false`,
  `snat_subnet_routes: true` (the ESPs see the requests coming from HA's IP), `accept_routes: false`; route approved
  in the Tailscale console (Machines → HA → Edit route settings). From the phone: Tailscale on, the ESP rete's IP.
  Limit: without Home Assistant running there is no remote access (then plan B).
- Plan B (turned off on 2026-11-28, turned back on if needed): the home router's OpenVPN server (UDP, split tunnel
  "home network only") + dynamic DNS; details in CLAUDE.local.md. The .ovpn client file gives access to the whole
  LAN: never in the project, never by email.
- Firmware verified: no subnet filtering (applies to Tailscale and OpenVPN clients); the page uses `location.host` for
  the WebSocket and the IP for the cameras. The lock-out after 5 wrong PINs (1 min) already applies to WebSocket and
  HTTP (/ota). No port forwarding to the ESPs: they stay invisible from the internet.
- From outside, .local (mDNS) names do not resolve: use the IPs.
- DHCP reservation of the ESP rete done (2026-11-28); the Echo's is missing. Router OpenVPN turned off on 2026-11-28.

### Reliable restart (`lib/protocol/riavvio.h`, riavvia())
- ESP32-S3 N16R8 (ESP rete, S3 camera): after esp_restart() they sometimes did not come back (random characters on
  the serial, power had to be removed). The RTC watchdog is used, like `esptool --after watchdog-reset` (registers
  written by hand). NOT deep sleep: with CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP the bootloader restarts with
  the old firmware. ESP_RST_WDT does not count as a crash for the automations.
- Since 2026-11-28 also ESP32 (radio) and C3 (nodes, ota_rx, sensors' UNPAIR), as prevention: HAL `wdt_hal` (RWDT,
  WDT_STAGE_ACTION_RESET_RTC, ~13 ms), if it does not fire within 500 ms → ESP.restart(). Tested on the radio (two
  OTAs in a row, the second restarted with the new code: came back, relay controlled through it) and on the C3 motor
  node (OTA, restarted by itself).

### Mutual restart radio ⇄ ESP rete (2026-12-10, requested by the user after the ESP rete did not come back from an OTA)
- `lib/protocol/reset_altra.h` (ResetAltra, header-only): pin in high impedance, 200 ms low pulse on the other
  board's EN/RST if it is silent (no UART packet, not even an ACK: `UartLink::lastRxMs()`, new) for 10 min, then after
  another 30, then every 60 (10 rather than 3, the user's choice: even the longest USB upload, -factory.bin 2-4 min, finishes first); never while `occupata` (OTA). Wires (1 kΩ in series): **radio GPIO33 → ESP rete RST**,
  **ESP rete GPIO14 → radio EN** (`RADIO_RESET_RETE_PIN` / `RETE_RESET_RADIO_PIN` in uart_msgs.h; GPIO33 and GPIO14
  give no pulses at boot, the ESP32's GPIO14 does). Healthy boards are never silent: the ESP rete sends U_PING every
  20 s if the radio is quiet. Radio: once the ESP rete is back it sends `U_RETE_RIAVVIATA` (0x0A, URiavviata {volte,
  minuti}) → the ESP rete writes notify + error event "ESP rete riavviata dalla radio: non rispondeva da N minuti".
  ESP rete: "La radio non risponde da N minuti: la riavvio" (error), "Radio di nuovo raggiungibile (riavvii: N)".
  Texts in SRV. Timing tested on the PC with a fake millis. Without the wires nothing changes. A board left in upload mode for more
  than 10 min is restarted by the other (manual ch. 4). After restarting the radio the ESP rete sends it U_WHO once it
  is heard again (if its U_READY got lost it still receives the registry).
  **Wires tested on 2026-12-10** (soldered by the user, 1 kΩ) with a temporary test command (then removed, the
  user's choice): radio back in 1 s, ESP rete in 2 s (avvio "accensione"), both OK. Wires also in the notes of the
  perfboard template (main_box.scad → main_box_template.pdf/svg, regenerated the same day). The trigger after 10 min of real
  silence has not happened yet (logic tested on the PC).

### History on microSD (2026-11-29, the user's choice: microSD rather than the internal flash)
- `src/rete/storico.*`. Module: **3.3 V SPI microSD** (user's module with pins 3V3 CS MOSI CLK MISO GND) on CS 10,
  MOSI 11, CLK 12, MISO 13, 20 MHz, FAT32. Not the OpenLog (UART, write only: it cannot read back the files for the
  charts). Mount retried every 30 s (card can be swapped live); write error → unmounted, retried later.
- Writes in a separate FreeRTOS task (core 0, priority 1) from a queue of 256 pointers to PSRAM rows: the SD can stall
  for tens of ms and loop() must keep ACKing the radio's UART (20 ms × 5 retries). Full queue → row lost (counter).
- Files (CSV, ";" and decimal comma for Italian Excel): `/storico/eventi/AAAA-MM.csv` (data ora;tipo;id;nome;testo),
  `/storico/dati/<MAC>/AAAA-MM-GG.csv` (every 5 min aligned to the clock: ora;temp;hum;...;batt, only online nodes
  with data), `ore-AAAA-MM.csv` (hourly min/med/max computed in RAM from the 5-min samples; a partial hour is lost at
  a restart), `nome.txt`. Folder per MAC (a reused id does not mix histories). The header line is repeated when the
  columns change and after each restart: readers take it wherever it appears. Columns = measKey() + "batt" (V).
- Events: avvio (reason: for intentional restarts storicoMotivoRiavvio() saves it in NVS "storico"/"motivo" before
  riavvia(), because the RTC watchdog reset reads as power-on and also clears RTC memory; otherwise esp_reset_reason()), avviso (avviso() of the automations), errore ("non risponde" of non-silent commands,
  page automations stopped, automations disabled after crashes), batteria (low), online (only after an offline since
  boot: no burst at every restart), offline, movimento (PIR/camera, start only), aperto/chiuso (contacts, changes
  only, not the first state after boot). Before NTP: up to 16 kept in RAM with millis and written with the
  back-computed time.
- **Deleting events** (2026-12-09, requested by the user together with the camera's deletion; built, page tested with
  the simulated ESP rete, not yet on the real card): events window (↺) → period (Ultima ora / Oggi / Ultima settimana
  / Da sempre) + Cancella with a second tap. WebSocket `storico_cancella {periodo}` → storicoCancellaEventi() →
  OP_CANCELLA in the SD task (no race with new events): month files from the limit on rewritten without the event
  lines from the limit on (header lines stay), a file left without events removed; "tutto" removes them all. Result in
  `sd.cancella {attiva, righe, fatte}` (fatte = count since start-up: the page waits for it to grow, a fast deletion
  may finish before the 1 s poll). Errors with msgTo (no card, no time, already running). Measurements are not
  touched; the C++ panel has no button (it re-reads the file when its events screen opens).
- **Backup of the page automations** (2026-11-30, the user's choice: the original stays in LittleFS, so the
  automations run without the card too; moving the script to the SD was ruled out): every saved version is copied to
  `/storico/script/automazioni-AAAA-MM-GG_HH-MM-SS.c` (OP_SCRIPT in the SD task, text in PSRAM). Triggered after
  "Salva e attiva" (storicoCopiaScript()), at start-up and whenever the card is (re)mounted, only with the time valid;
  skipped if the CRC32 equals the last copy's (NVS "storico": scriptcrc, scriptfile) and that file is still on the
  card (a new card gets a copy); failure → retried. JSON `sd.copiaScript` (date of the last copy); page: Settings → System →
  Storico shows it with "Scarica" (download through /storico/file, no BOM). Versions are never deleted (a few KB each).
- Cleanup every 10 min: below 10 % free, the oldest 5-min day files are deleted (all devices) until 12 %; hourly
  averages and events stay.
- HTTP `GET /storico/file?p=<path under /storico>` (X-Token/X-Pin, path checked, 404 = missing, 503 = no card);
  WebSocket `sd` (also in the snapshot and every 10 min: ok, tipo, schedaMb, mb, liberiMb, dal, dalMese, errore, scritte, persi; the page shows only type, size and % used) and `evento` (live). Console `storico`.
- Page: 📈 button on cards with measurements or battery (only with the SD ready) → charts per measure (single
  series, no legend; 24 h / 7 d from the day files, 30 d from hourly files with min–max band, year = daily
  aggregates of the hourly files; gaps > 2.5 intervals break the line; 1.4 px line drawn smoothed (light 1-2-1 moving average, drawing only: the value under the finger stays the real one, then a monotone cubic curve; 2026-12-10, requested by the user: the line was thick and jagged); minimum axis span per measure; crosshair
  with value and time; at most 4 requests at a time), CSV export generated by the page (Italian: ";" and comma;
  English: "," and point). ↺ button in the header → events by month, filter, CSV, live updates. Settings → System → Storico
  (microSD). Tested with the simulated ESP rete (tools/screenshot.py simulates the SD); real card still to be tested.
- Enclosure (2026-11-30): the user's SD module 17 × 18 × 1 (socket 2 × 14 on top, on the 17 side) soldered with its male header (2.5) in the back-left corner of the perfboard, socket facing the left wall, sticking out past the perfboard; 14 × 4.5 slot in the left wall with a fingernail notch; the left vents stop before it. sd_* parameters in main_box.scad (socket length and card overhang estimated).

### Other functions (2026-11-28)
- **Phone app = PWA** (the "no complications" choice; tested by the user on iPhone on 2026-11-30: OK; 2026-11-30: 📱 button in the page header with the iPhone/Android instructions, the right section opened from the user agent, the IP filled in, hidden when already opened as an app): `data/manifest.json` (name "ESP-NOW Home", short "Casa",
  icons icona-app-192/512) + apple-mobile-web-app-* meta; "Add to Home screen" from the IP address. No service worker
  (needs HTTPS). When it comes back to the foreground after > 20 s the page reopens the WebSocket. Android over HTTP:
  full screen only with chrome://flags → "Insecure origins treated as secure".
- **Enclosure fan** (`src/rete/ventola.*`): GPIO21 → HW-517 MOSFET module, small 5 V or 12 V fan, pin high = on
  (`FAN_ACTIVE_HIGH`, verified by the user on 2026-11-30: "Sempre accesa" and automatic 40/37 OK; the HW-517 works with a steady level, PWM only for speed). S3 internal temperature (`temperatureRead()`, moving average every 2 s).
  Automatic 55/47 °C (on for at least 1 min), always on, off; NVS "fan"; silent sensor → on. Page: Impostazioni → Sistema →
  Ventola. WebSocket `fan`. Board in open air: ~44 °C. The radio (ESP32) has no reliable sensor.
- **Power cut warning** (`src/rete/alimentazione.*`, 2026-12-11, requested by the user: the UPS keeps the box on but
  nobody knew the power was off): two 100 kΩ + 100 kΩ dividers, 5 V going into the UPS (before it: its output stays at
  5 V) → GPIO4, cells' B+ → GPIO5 (optional), ADC1 with analogReadMilliVolts every 250 ms. **Off by default** (NVS
  "alim": on, batt; without wires it would read 0 V): Settings → System → Alimentazione, next to the fan (checkboxes
  "Controlla la corrente", "Misura anche la batteria dell'UPS", input/battery voltage, rough Li-ion %, power cuts since
  power-on). Off below 4.0 V, back above 4.4 V, each for 3 s; at start-up power present = no event. Avviso events (so
  Telegram "Avvisi", notify on the page): "Manca la corrente (dalle HH:MM): la centralina va a batteria", "Corrente
  tornata alle HH:MM (mancava da N minuti)", battery < 3.4 V during a cut "Batteria dell'UPS quasi scarica". WebSocket
  `alim {on, batt}`, event `alim` (snapshot and `info` too). Texts in SRV/EN. **Telegram** now keeps a message that
  failed for network reasons (router off in the same cut) at the head of the queue and retries it after getMe answers
  again, up to 1 hour from its birth (`TG_RIPROVA_MS`; before, it was lost). Wires also in the perfboard template notes
  and manual ch. 4. **Saving during a cut** (2026-12-11, requested by the user): WiFi without router → `WIFI_OFF`, retried every 5 min
  for 30 s, no configuration network; power back → WiFi at once, AP not before 3 min (web.cpp `wifiRisparmio`). WiFi turned off only after 2 min without a connection (`BLACKOUT_ATTESA_MS`, since boot or since the loss), no configuration network during a cut: fixed on 2026-12-13, a restart on battery (otafs) turned the WiFi off 3 s after boot and the ESP rete stayed unreachable for 5 min. Fan:
  in a cut (also "always on") only above 70 °C, off below 62 (`fanJson` blackout/blackoutC). Flat battery: NVS
  sonno (default on) / soglia (3.0-3.6, default 3.3); vBat below it for 30 s → avviso, 3 s later `addormentati()`:
  radio EN held low with RTC hold on GPIO14 (mutual restart wire), fan pin held off, deep sleep with a 60 s timer;
  `alimRisveglio()` first thing in setup(): still no mains → back to sleep, otherwise holds released and event
  "Corrente tornata: centralina riaccesa dopo N minuti..." (RTC_DATA_ATTR sleep time / wake count). Reason of the
  avvio event set with storicoMotivoRiavvio. Not ext0 on GPIO4: 2.5 V from the divider is right at VIH.
  Page (2026-12-13, requested by the user): during a cut a red banner at the top of the home (`bannerBlackout()`: "⚡ Manca la corrente da N min: la centralina va a batteria · batteria dell'UPS ~N % (V)", Dettagli → Sistema), time counted from `da` + the time since the message, redrawn every 30 s. C++ panel (same day): the same red strip as the first item of the home list (`testoBlackout()` / `aggiornaCorrente()` in ui.cpp, tap = settings on Sistema; lista child 0 = strip, 1 = agenda) and on the rest screen a red line in place of the date ("Manca la corrente da N min · UPS N%"); `alimRicevuto` in rete.cpp. Page and panel banners checked by the user on 2026-12-13 with a real power cut: OK.
  **Battery in the header** (2026-12-21, requested by the user): only with `alim.on && batt && pct` (pct comes from 2 V up),
  page `renderBattTop()` after `#connDot` (SVG filled to the %, bolt + green with the power on, orange on battery, red
  ≤ 20 %, tap = Sistema; `header.conbatt` shrinks gaps and buttons below 440/380 px so it fits on phones), C++ panel
  `aggiornaBatteria()` next to the clock, symbol above and % below (LVGL objects, no new glyphs).
  C++ panel: section "Alimentazione" in Settings → Sistema under the fan (`sistemaAlimentazione()`, two switches, state and voltages, "Manca la corrente" in the Sistema summary; `alim` kept by rete.cpp). Page tested with the simulated ESP rete (it/en), panel builds. **Wired by the user on 2026-12-13** (5 V input → GPIO4, UPS battery → GPIO5, 100 k + 100 k dividers): **both readings work**, and the "Manca la corrente" / "Corrente tornata" events were written to the history (checked in eventi/2026-12.csv, 17:40-17:41). The battery wire went to UPS+ by mistake (read 4.86 V on battery power): moved to B+ the same day: 4.11 V / 92 % with mains on, input 4.59 V (manual now warns about it). Not yet tried: Telegram during a cut, the deep sleep on a flat battery.
- **Status LED** (`src/rete/led.*`, 2026-11-28, the user's choice): RGB GPIO48 at full brightness (255/255 since 2026-12-31: tried in steps by the user, the old 24 and 8 could not be seen through the black box). Priority:
  OTA purple fast · power cut with the UPS battery almost flat (the warning was sent): red fast (400 ms, since 2026-12-31) ·
  dangerous temperature (fanLivello 2): red short flashes (1 s) · power cut: orange breathing (4 s; both before the configuration network, the router is often off too) · configuration network blue slow · radio silent: red breathing (1.5 s, full brightness) ·
  microSD that worked no longer works (storicoGuasta): white blinking (1 s) · automations disabled: yellow ·
  high temperature (fanLivello 1): pink breathing (3 s) · pairing: light blue · all OK: green "breath" every 10 s (1 s fade, max 255/255;
  until 2026-12-31 8/255). radioAlive() = UART ACK within the last 45 s; if the radio has
  been silent for 20 s corePoll sends U_PING (0x18, no reply: the radio acknowledges every packet before reading
  it, so the old firmware works too). Tested by the user on 2026-11-28: colours correct; behaviour after an OTA OK (2026-11-30).
- **Warnings at the top of the page** (2026-12-31, the user's list): red (`avvisiGravi`): microSD that worked no longer
  works for 1 min (NVS "storico"/"usata" set at the first mount; button "Non la uso più" = `sd_dimentica`, also
  Telegram on failure and recovery), dangerous temperature (`ventola.h`: FAN_ALTA 70 °C = LED only, FAN_PERICOLO 85 °C =
  Telegram + history + red banner, 3 °C hysteresis). Normal: sensors with a flat battery (`lowBatt`, until it is
  changed), print stopped by an error and update finished with errors (both closable, key in localStorage per
  print/update). Device offline and Home Assistant disconnected stay Telegram only (user's choice). Fixed at the same
  time: after a manual OTA to a NEWER version the saved update result marked the ESP rete "è ripartita con la
  versione di prima" (rileggiEsito compared with ==; now only an older running version is an error).
  Panels (src/hmi/ui.cpp): the red ones join the red blackout strip (testoGravi), the others the health card;
  closable ones go when the card is touched (NVS "avvisi" on the panel: "st<id>", "agg").
- **Heartbeat** (2026-11-28): the ESP rete sends {"evt":"hb","up"} every 5 s; the page blinks the dot at every
  message and, with no messages for 15 s, reopens the WebSocket. The HMI ignores "hb".

### 3D printer over USB (`stampante/`, 2026-12-13, requested by the user after the FYSETC SD-WIFI turned out incompatible with the Ender 3 V3 SE)
- The user's choices: **own firmware** (not ESP3D: its gcode_host has no resend, a fixed 16 s ack timeout that would
  abort on M109/M190, pause still a TODO), **S2 Mini** (ESP32-S2) as USB host to the printer's CH340, G-code files on a
  microSD on the S2 (SPI CLK 7 / MISO 9 / MOSI 11 / CS 12), ESP-NOW Home integration as a WiFi device (phase 3), code in
  Italian. Pause = retract + lift 10 mm **without moving XY**; **speed (M220) always at hand** (the user changes it
  often while printing), flow M221 too; printer parameters (M503 → grouped edit → M500, M501 = cancel, M503 backup on
  the microSD) only when not printing. Design and phases in `stampante/README.md` / `README.it.md`.
- Separate PlatformIO project like reed_batt (`pio run -d stampante`): the Arduino 4.0 core for the S2 lacks the
  `usb_host` lib, so pioarduino **51.03.04** (core 3.0.4) with `core_dir = ~/.platformio-stampante` (installing it in
  ~/.platformio replaced the 4.0 and broke the other builds). USB lib = `lib/esp32-usb-serial` (Luc Lebosse, LGPL-2.1,
  copied from ESP3D; Espressif cdc_acm + vcp_ch34x), task on core 0 (`-DESP_USB_LIB_TASK_CORE=0`), board CDC define
  removed with build_unflags (no USB serial monitor). Reference clone of ESP3D in riferimenti/ESP3D.
- Printer (read from the PC, 2026-12-13): CH340 1a86:7523, 115200, no reset on open, "Marlin V1.1.0 (Apr 22 2025)",
  checksum + `Resend:` work, AUTOREPORT_TEMP, EMERGENCY_PARSER, EEPROM; HOST_ACTION_COMMANDS/PROGRESS off.
- **Phase 1 done and tested on 2026-12-14** (src: usb, stampante, rete, web, pagina.h): first upload with 0+RST, then
  RST by hand; the S2 needs **its own 5 V on VBUS** (from the printer's USB alone it does not start); WiFi + open
  configuration network "Stampante-3D-XXXX", mDNS stampante-3d.local, page with temperatures (chart), speed/flow,
  console, WiFi and firmware upload; M115, autoreport, speed 110 → 100 read back, full M503.
- **Phase 2 written on 2026-12-14** (microSD not wired yet): `scheda.*` (SD on FSPI, mount retried every 30 s, write
  test, root listing with readdir+stat, /parametri), `stampa.*` (file reader, M73/slicer time estimate, pause =
  M400 + M114 + retract 1 mm + Z+10 absolute capped at 250, resume restores Z, G90/G91, M82/M83 and the last F; stop
  = M108 + heaters/fan off + lift + M84; M112 emergency), `stampante.cpp` now **one command in flight** with a queue
  (order: Resend lines, queue, new file lines), file lines numbered with checksum, history of 64, missing "ok" after
  10 s without busy (long commands wait while the printer talks, 60 s silent = error), fatal `Error:` / `start` /
  USB unplug stop the print; M503 captured → page parses it (groups, ranges with an extra confirmation, mesh map),
  saves only changed lines + M500, M501 to cancel, copy in /parametri when changed (NVS "stampa" parcrc). Upload
  multipart POST /api/carica (temp file + rename), GET /api/scarica, NTP for dates. Already tried on the printer:
  queue, M503 capture, M114, speed. Test file `stampante/prove/prova_invio.gcode`; resend test command
  `{"cmd":"prova_checksum"}`. Next: phase 2 tests with the microSD, then phase 3 (ESP-NOW Home: new node type, card
  with speed, history, Telegram, automations).
- **OTA hang** (2026-12-14): three OTAs of 0.2 hung the S2 halfway (no ping, LED frozen, RST needed), also with the
  printer off. Cause: curl sent the .bin as x-www-form-urlencoded and ESPAsyncWebServer parsed it as a form (the
  pitfall already seen on the ESP rete), depending on the bytes of the build. Now the page sets
  `application/octet-stream` (use it with curl too: `curl -H 'Content-Type: application/octet-stream'
  --data-binary @firmware.bin http://<ip>/api/ota`, ~14 s). Also from 0.4: the libraries' task watchdog watched
  nothing, now loop() and idle are watched (15 s → restart); restart with `riavvia()` (lib/protocol, `-I../lib/protocol`);
  OTA refused while printing, USB silent during an OTA; `avvio` (reset reason) and `otaInterrotto` in /api/stato.
- **Phase 2 tested on 2026-12-14** with a 480 MB SDSC card: upload, fake print (613 lines in ~4 s), resend (broken
  checksum → `Resend: 162`, nothing lost), real cube with pause/resume/stop (user: OK), OTA refused while printing.
  **Bed leveling per print** (the user's request): asked in a window when pressing Stampa (it was a checkbox until 2026-12-14; the user prefers the question), `stampa {n, livella}`: "Sì, livella" = `G29`
  after the file's first full `G28` once the bed is hot (after the next `M190`, else before the first extruding line;
  first version sent it right after `G28`: with a slicer that homes cold it leveled cold); none in the file: `G28`
  first; already a `G29`: nothing added;
  "No" = the file's `G29` becomes `M420 S1` (tested). **Fixed in 0.10** (2026-12-17, the user saw plastic coming
  out while the nozzle went to the purge start): the added G29 came after Creality Print's "move to start
  position" + M190, so the purge line ("G1 X-2.1 Y145 Z0.28 E15") started from the last probed point and extruded
  diagonally, and the file's M104 S220 heated the nozzle during the probing. Now while a G29 is pending a file
  M104/M109 above 150 becomes S150 (target kept), and after the G29 `dopoG29()` adds G1 Z5 → G1 X Y → G1 Z (the
  file's position, mx/my/mz) → M109 S<target> (G90/G91/M82 kept). Not yet tried on the printer. Leveling with "Sì" still to be tried.
  **Warm nozzle before homing** (2026-12-14, after a cold blob was pressed onto the bed; the user does not edit the
  slicer, Creality Print does everything): if the file has no `M104/M109 S≥150` before its first `G28`, the S2
  sends `M109 S150` before it (`UGELLO_AZZERA`). Stop during `G28`/`G29`: Marlin finishes them (only M112
  interrupts), heaters go off afterwards; the page says so. The hotend fan keeps running until < 50 °C (Marlin).
- **Enclosure** (2026-12-15, requested by the user with photos: S2 Mini, Deek-Robot 8122 microSD + DS1307 board with a
  right-angle header, breadboard power supply 7-12 V jack, all wired with Dupont jumpers): `case/Printer box/printer_box.scad`,
  72 × 87 × 38. USB-C and jack in the front wall, microSD slot (with fingernail recess) in the left wall; the Deek-Robot
  on 4 posts raised to z 16 (M2.5) so its jumpers pass over the power board; S2 on 2 posts with pins in its holes + a
  pad under the USB-C + a lid finger; power board held by the jack cutout, a pad, a back stop and a side rail; floor
  windows under the 0/RST buttons; lid with 4 M3 × 10 screws, vents over the regulator, engraved logo. Many sizes are
  estimates from the photos (listed at the top of the file); 3MF not exported yet.
- **Uploads checked** (2026-12-15, the user's 10 MB G-code failed with "microSD non pronta"): the microSD
  (old 480 MB SDSC on Dupont jumpers) gets occasional write errors; one failed write also lost the bytes FatFs still
  held for that sector (the first copy had 4 sectors of garbage). Now SPI at 10 MHz, upload with open/write/fsync:
  bytes not yet confirmed by an fsync (every 12 KB) stay in RAM and after an error are rewritten from the last safe
  point (3 attempts, `sdRiprese` in /api/stato); MD5 computed while receiving, then loop() reads the file back
  (`verificaPoll`, 4 KB per round) and deletes it if different; event `controllo {n, ok, errore}`, printing refused
  meanwhile. The 10 MB file: 6 rewrites, verified (same MD5 as the original). FW 0.8.
- **Manual speed** (2026-12-15, the user's rule): a speed set by hand (page, ESP-NOW Home, panel) holds for the
  print in progress (not the next ones: reset by stampaInizia) until the user goes back to 100 %; meanwhile every `M220` of the file (Creality
  Print puts "M220 S100 ;Reset Feedrate" at the start) is sent as `M220 S<manual>`; at 100 % the file's M220 apply.
  `stampanteVelocitaManuale()`. **Pause parked** (2026-12-15, the PETG oozed during a pause and the blob was smeared on the part; the user's idea: wipe on the bed): retract 4 mm, lift 10, park at X −2.2 Y 155 (left edge, behind Creality Print's purge lines); resume = Z 0.3 there, prime, 30 mm strip to Y 185 + wipe to 190, retract 0.8, lift, back above the M114 X/Y, down, unretract; with absolute E `G92 E<M114 E>`. Replaces "without moving XY". **Flow** instead (same day, the user's choice) holds for every print: saved in NVS
  "stampa"/"flusso" (also across restarts), sent at each print start and in place of the file's `M221`, until the
  user goes back to 100 % (`stampanteFlussoManuale()`). FW 0.9.
- **Resume after the S2 alone loses power** (2026-12-15, requested by the user; in 0.9, not tried on the printer):
  every 20 s and at every pause a `Ripresa` record goes to NVS "stampa"/"ripresa" (file, offset, next line number,
  X/Y/Z/E followed from the file as Marlin counts them: float, `strtof`, E summed with M83; temperatures, modes, F,
  manual speed, times); cleared at start/end/stop/error. At boot `FS_RIPRENDE` ("riprende" on the S2 page,
  "stampa" towards ESP-NOW Home): waits for microSD and printer (2 min), `stampanteChiediUltimaRiga()` (a line
  numbered 2000000000: Marlin answers "Last Line: N" + "Resend: N+1"), M110 N0, M400 + M114, then skips exactly to
  the line after N; the position must match (±0.05, else error: printer restarted or nozzle moved). Without the
  line number: search by position (±0.006, E too, then X Y Z only); on the box G-code 4988/5000 right, the misses
  are identical layers (Z-hop point = next layer). Then like a parked pause (reheats if the printer switched off);
  if it was paused it stays paused. Simulation: scratchpad sim_ripresa.py (not kept).
- **Machine limits kept** (2026-12-17, the user's choice after a Y-only cap was proposed and dropped): the file's
  `M201`/`M203` lines are skipped (Creality Print: M201 X5000 Y5000 and M203 X500 Y500 Z30 E100 at the start, which
  overrode what the user saved in the Parameters) and `M501` at each print start; one console note per print. Only
  with the box "Usa questi limiti anche nelle stampe" (top of Parametri; NVS "stampa"/"limiti", default on; WebSocket
  `limiti {on}`, state `limiti`, the user's request: choose between the printer's and the slicer's).
  M204/M205 (per feature, thousands of times) stay the file's, capped by M201. Not yet uploaded (printing).
- **Preheat and bed calibration** (2026-12-17, requested by the user; FW 0.10, built, page tested with a fake
  WebSocket it/en, not yet tried on the printer): `azioni.*`. WebSocket `preriscalda {u, p}` (M104/M140 without
  waiting, 0 = off; buttons PLA 200/60, PETG 240/70, custom values in localStorage "prerisc") and `calibra {p}`
  (bed 60/70/80 or 0 = cold): M140+M104 S150 → M190 → M109 S150 → G28 → G29 → M500 + M420 S1 → heaters off →
  M503 read again; one step at a time when `stampanteLibera()`; `StatoStampante.guasti` (counter of avvisa():
  error, restart, USB, silent) changing = interrupted. `calibra_annulla` = svuota + M108 + heaters off (a running
  G28/G29 finishes). While calibrating: no print, no parameters, no OTA. State JSON `azione {fase calibra/finita/
  annullata/errore, passo, passi, testo, piatto, secondi, errore}`. Not yet in ESP-NOW Home (page/panel).
- **Phase 3 written and uploaded on 2026-12-14** (ESP rete, page, both C++ panels, S2 0.7; paired by the user as a
  WiFi device; the user wants many more prints before calling it done): `NODE_PRINTER = 9`, `CMD_SPEED = 14`
  (10-300 %, 16-bit value), `CMD_PAUSE = 15` (1 pause, 0 resume). S2 `enh.cpp` (copy of the camera's WebSocket
  client): `dev_state {"stampa":{fase,file,pct (tenths),sec,manca,errore,attesa,u,uo,p,po (tenths °C),vel,flu,ok,usb}}`
  at once when phase/file/speed/flow/link change, otherwise every 15 s printing / 60 s idle. ESP rete:
  `PrinterRt` in NodeRt, `wifiDevPrinter()` → history EV_STAMPA (started / finished in D / stopped) and EV_ERRORE
  (print interrupted), not for the first state after a reconnection; Telegram TN_STAMPA 0x100 (in the defaults),
  /stato with phase and time left; nodeJson `stampa`; WebSocket `stampante {id, vel?, pausa?}`; automations
  `stampa_in_corso/percentuale/manca` (also PicoC); MQTT only the model name. Page card (%, bar, file, time left
  and end time, temperatures, speed − / + sent 0.6 s after the last tap, Pausa/Riprendi, link to the S2 page);
  C++ panel tile + detail (MDI printer-3d icons added). Speed changed via the ESP rete and confirmed on the
  printer; the rest still to be tested during real prints.
- **0.18 (2026-12-28)**: "stampa" during the file check is queued (`attesaNome/attesaLivella`, `inAttesa{file,
  livella,pct}` in the state, shown in the Stampa card) and starts when the check ends. Network diary
  (`diario.*`): 40 lines in RTC_NOINIT, copied every 30 s to `/sd/rete.log` (rotates at 256 KB), `/api/diario`; STA
  down + AP off for 5 min → WiFi off/on. `wifi_vivo.h` (all boards): `risponde` is no longer forgotten on a
  reconnection (the printer stayed offline mid-print).
- **0.19 (2026-12-29, the user's request: multi-plate prints)**: print queue (`coda.*`, max 8, NVS "coda"/"file" as
  "name\tlevel" lines). "stampa" (page, or after the check of an "Upload and print") while busy is queued; commands
  "coda", "coda_togli", "avanti"; state `coda:[[name,level]]`. The next one starts ONLY with "Plate clear" (the
  user's choice: never by itself, the bed may not be empty): "avanti" from the page or CMD_PAUSE value 2 from
  ESP-NOW Home. dev_state has `prossimo` (max 60 characters: the ESP rete takes messages up to 400 bytes) and `coda`;
  the ESP rete keeps them in PrinterRt, shows them on the card ("Plate clear: print the next one" button,
  {"cmd":"stampante","avanti":true}), adds them to the "finished" event and to Telegram. Also **Rename** ("rinomina"
  {n, nuovo}: extension put back if missing, not the file being printed or checked, updates the queue). Tested on
  hardware with the printer off: queue, ESP-NOW Home card, rename and back; on 2026-12-30 a real two-plate print
  (pod holder) moved to the second plate with "Plate clear".
- **0.20 (2026-12-30, the user's report: when resuming from a pause the nozzle went down for the purge on the left
  edge over a nearby part, straining the motor and breaking it)**: bed map (`mappa.*`): 5 mm squares from −10 to 240
  mm, 2 bits (0 empty, 1 low filament up to Z 2 mm, 2 tall part), filled in `modello()` by every extruding move
  (G2/G3 as the chord), saved in NVS "stampa"/"mappa" with the resume point (only if changed). On resume
  `mappaSpurgo()` looks for a 35 mm strip (30 extrude + 5 wipe): first the left edge X −2.2 (Y from 155), then on the
  bed. The user's rules: the head body sticks out **30 mm** from the nozzle on every side, so around the whole path
  (where it goes down, the strip, where it ends: in the direction of motion 30 + the strip) no tall parts; under the
  strip ±5 mm no filament at all. The strip drawn goes into the map as low filament (not a height obstacle: just no
  purging on top of it). No safe place, or map lost after an S2 restart → purge in the air above the parking spot,
  without going down. Parking stays X −2.2 Y 155 at the pause height + 10 (above everything printed).

### Device finder (`finder/`, 2026-12-19, requested by the user: giving a camera to someone who does not want the whole system)
- Single executable in **Go** (standard library only; `finder/compila.sh` → dist/, not in git: Windows, Mac Apple
  Silicon/Intel, Linux x64/arm64, ~7 MB). Go 1.27.5 in `~/.cache/enh-go` (not in the system). It opens a page in the
  browser served on 127.0.0.1 (random port, random code in the address, Host check), it/en; it closes with the button or
  3 min after the page. Not signed: Windows and Mac ask for confirmation.
- Search: mDNS `_esp-now-home._tcp` from any port, on Linux from 5353 because ufw drops the other replies (the IP of whoever answers is enough) + scan of port 80 (64 at a time,
  /22 at most), then `GET /enh.json`; older firmware is recognised from its main page.
- Firmware: `lib/protocol/annuncio.h` in rete, camera, citofono, hmi, stampante (0.13): mDNS service + `/enh.json`
  {enh, tipo, nome, mac, versione, chiusa, wifi} **without a key**. The name comes with `dev_status` (`name`), RAM only:
  a rename shows after the next reconnection.
- Tried on 2026-12-19 from the user's PC (Linux) with the old firmware: 6 devices in 7 s. **Not tested on Windows and Mac** (neither the
  program nor the instructions to open it). New firmware uploaded the same day to the ESP rete, Telecamera Sala, Cam_Giardino, doorbell, C++
  panels and printer: all found with their names.
- "Apri" on every camera and the `.local` name in the list (2026-12-19, requested by the user): a paired camera opens the ESP
  rete page at `#cam=<MAC>` (`camDaIndirizzo()` in data/index.html: its window opens by itself), because only that page has the
  key. With the previous page it opens the home. Tested with simulated pages; needs otafs.

### Fixed name and QR label (2026-12-19, the user's choice; camera, doorbell and 3D printer)
- `annuncio.h`: `annuncioNomi()` / `annuncioPoll()` publish `<base>-<4 MAC digits>.local` and the name of choice (NVS
  "cam"/"nome", not in the backup copy) as delegated mDNS names, redone when the IP changes; the base name stays.
  `/api/nome?v=` (409 if taken), field on the WiFi page and in ⚙ → General → Address; `/enh.json` and `/api/stato` →
  `indirizzo`. `/etichetta` (`lib/protocol/etichetta.h`): two QR codes made in the browser (versions 1-4, M).
- 249 QR codes checked with zxing-cpp: all correct. Firmware uploaded over USB to a new ESP32-CAM (it had ESPHome): it
  starts, configuration network visible. First only there, then (same day, requested by the user) on Telecamera Sala and
  Cam_Giardino, then on the doorbell. `.local` names answer, but **not every browser opens them**: Flatpak
  Chromium never does (no mDNS inside), third-party iPhone browsers need the "Local Network" permission.
- **IP shown at the end of the setup** (same day): `lib/protocol/wifi_prova.h` (shared) tries the new WiFi from loop() without
  restarting or turning the configuration network off (it stays 5 min), saves it only if it connects (30 s, or 3 password
  refusals), otherwise goes back to the previous one; `GET /api/wifi/esito` {stato no/corso/ok/errore, errore
  password/assente/altro, ip}, readable without a key from the configuration network (`dallAp()`). The page shows the
  address with Copia, the reason of a failure, "Salva lo stesso" (`forza=1`: old behaviour, for another home). Same
  network + empty password = the saved one. Tried on the new camera from the LAN (wrong password, missing network, OK) and
  in Playwright; **setup from the phone and QR label: tested by the user on 2026-12-19, OK**.
- **3D printer too** (0.14, same day, requested by the user): `stampante-3d-xxxx.local` + name of choice (WebSocket `nome`,
  NVS "rete"/"nome"), `wifi {ssid, pass, forza}` → `reteCambia()`, outcome in the state (`wifi.prova/errore/motivo`), box with
  the IP and Copia for whoever comes from the configuration network, `/etichetta` (no password: that network is open until
  the home WiFi is set, then it uses the home WiFi's password). Refused while printing. Tried on the real S2: wrong
  password, saved one, names. Driver reason 203 can come after the password refusals: a refusal wins over the last reason.

### Factory settings (2026-12-19, requested by the user; cameras, doorbell, printer 0.15)
- `lib/protocol/fabbrica.h`: RST 5 times in a row (each within 5 s of start-up), count in NVS "fabbrica"/"n". Only power-on/RST
  count: brownout, crash and watchdog clear it (5 rather than 3: an ESP-01S once lost its pairing by itself).
- Cameras: faint blink (`flashLampo()`, 0.15 %, the user wanted it very dim) at every counted press and every power-on, 6
  blinks before deleting. `impostazioniAzzera()`: the backup copy first, then ssid/pass/key/nome/cfg/mov; "appass" stays
  (label). Page: ⚙ → General → Restore, `POST /api/fabbrica` (a GET does nothing).
- Printer: `webFabbrica()` clears "enh", "stampa", "rete"; WebSocket `fabbrica`, refused while printing, calibrating or
  during an OTA; with a print to resume (`stampaDaRiprendere()`) the presses do not count.
- Tested on the test camera (RST from the cable: 4 = nothing, 5 = deleted, not back after a restart, same password; and
  from the page). Printer, doorbell and S3: built, printer page simulated; to be tested on the hardware.
- **Unified reset** (2026-12-21, the user's choice: "let's unify", no differences between devices): RST 5 times on
  **every** device; the "BOOT held 5 s" is gone (C3 nodes, sensors, also the battery "RESET + BOOT"; `HOLD_RESET_MS`
  removed from protocol.h; a short BOOT press stays the node's command). Nodes = forget the pairing
  (`fabbricaPressioni()` after the pairing is loaded); battery sensors sleep before the 5 s, the count is cleared at
  the first timer/pin wake-up (`fabbricaDaAzzerare` in RTC, new `fabbricaAzzera()`). ESP-01S: 5 quick power-ons (were
  3), only REASON_DEFAULT_RST/EXT_SYS_RST count (before, the restart after an OTA counted too). C++ panel: clears the
  "hmi" namespace (WiFi, PIN, preferences), no new pairing needed (known by its MAC). Radio: nothing.
  **ESP rete = forgotten PIN** (the user's choice: only physically on the board, no hole in the box, nothing lost):
  RST 5 times → `webSetPin(DEFAULT_PIN)` (tokens cleared) + avviso event "PIN riportato a quello predefinito dalla
  scheda (RST premuto 5 volte)" (SRV). The mutual-restart pulses (≥ 10 min apart) never reach 5.
  Manual ch. 4 (forgotten PIN) and 11 ("Reset" table), Aggiungi texts on page and panel.

### Easier for beginners (2026-12-21, 10 points agreed with the user; all written, built and tested on the PC, **nothing uploaded yet**, to be tried one by one)
- **Install from the browser**: `installa/index.html` (it/en, ESP Web Tools 10 from unpkg) + `tools/installa_sito.py` (one
  ESP Web Tools manifest per board, `.bin` copied into the site: release assets have no CORS) +
  `.github/workflows/installatore.yml` (at every published release: `gh release download`, site, GitHub Pages; once:
  Settings → Pages → Source = GitHub Actions). URL https://orlandil.github.io/ESP-Now-Home/. ESP rete = `rete-app-factory.bin`
  at 0 + `rete-page-littlefs.bin` at 0xC90000 (not the padded 16 MB one), ESP-01S = the full `.bin`. No Improv. Site
  tested in Chromium with fake files; never tried with a board.
- **Releases**: `tools/rilascio.py <version>` builds every environment with the prefix map, checks `ENH_VERSIONE` in
  `lib/protocol/versione.h`, collects `<env>.bin`, `<env>-factory.bin`, `rete-page-littlefs.bin`, `rete-app-factory.bin`,
  merged `rete-factory.bin`, stampante (factory merged by hand: core 3.0.4 makes none) into `rilascio/<version>/`
  (gitignored); stops if a `.bin` contains the PC's home path.
- **Automatic updates** (`src/rete/aggiorna.*`): task "aggiorna" asks api.github.com/repos/orlandil/ESP-Now-Home/releases/latest
  (tls_turno, PSRAM) 2 min after boot and every day; new version → avviso event once (NVS "agg"/"avvisata").
  `aggiorna_tutto`: steps nodes (env by type/battery/ESP8266, skipped if no asset, offline, or NVS "agg"/"n<id>" already =
  version) → WiFi devices (`/enh.json` tipo+chip → camera/camera_s3/citofono with X-Key, hmi with X-Pin, stampante; POST
  /api/ota, then waits for `rilascio` = version) → radio → page (keeps automazioni.c, regole.json, calendar files) →
  ESP rete last (restart). Nodes/radio through `ota.cpp` from loop() (otaCheckId first). A manual OTA clears the stored
  version (`aggiornaDimentica`). WebSocket `aggiorna_controlla/aggiorna_tutto/aggiorna_ferma`, event/snapshot `aggiorna`.
  `/enh.json` now has `rilascio` and `chip` (annuncio.h). Page: Settings → System → **Aggiornamenti** first section, banner
  "È disponibile..." (Più tardi = localStorage "aggVisto"); C++ panel: same section in Sistema (Aggiorna tutto with PIN),
  summary line.
  **Devices left behind** (2026-12-23, bug found by the user: Campanello_Smart off during the update stayed on the
  old version, and with the ESP rete already new "Controlla adesso" said "up to date" and hid the button): NVS "agg"
  `rim` (ids, 0 = radio) + `rimver`. Filled by the summary (error, stopped, offline/no answer = `Passo.rimanda`) and by
  each check, which reads `/enh.json` `rilascio` of the online WiFi devices; emptied by success, "already updated" or a
  manual OTA (`aggiornaDimentica`). JSON `rimasti` = names of those **online now** only (the user's choice,
  2026-12-24: no warning for devices that are off; aggiornaPoll re-sends when one comes online); with the ESP rete current, `aggiorna_tutto` plans only them
  (no page/ESP rete). First boot with it: list derived from the stored `esito` (by name).
- **Rules "Quando… allora…"** (`src/rete/regole.*`, the user chose menus + C code + "Trasforma in codice"):
  `/regole.json` (max 32, 4 actions), GET/POST `/regole`, evaluated in autoPoll after scriptTick (same pause, same reset),
  rising edge + days mask + "solo se" (buio/giorno/fascia), "for N minutes", soglia with hysteresis; `regola_prova`.
  Page: </> → tabs **Regole** / Codice C, `#regDlg` form; **In codice** writes `regola_N()` before `void automazioni()` and
  a call inside it, saves the script, removes the rule (code checked with PicoC built on the PC: correct). Not on the panel
  (writing automations stays on the page).
- **First-start guide** on the page (`guidaDlg`: language, PIN, province, how to add a device) when the PIN is the default,
  no nodes and NVS "web"/"guida" unset; `guida_fatta`.
- **Backup copy** (`src/rete/copia.*`): `GET /copia` JSON with every NVS namespace except net80211/phy/fabbrica/storico/misc/
  otadata + automazioni.c, regole.json, calendar files (base64); `POST /copia` restores in loop (namespaces erased and
  rewritten, radio seq = max + 50 000 000), restart. Page: Settings → System → Copia di sicurezza.
- **QR labels** for the ESP rete (`/etichetta`, `/etichetta.json` from the configuration network or with the token; link in
  Settings → Network → WiFi) and the C++ panel (`src/hmi/configura.*`: `/etichetta`, `/api/stato`).
- **Health warnings** (page banners, panel orange strip): radio link < 70 % or WiFi ≤ −82 dBm, ESP rete low memory
  (`hb.mem` = `memoriaBassaKb()`, below 20 KB for 60 s), ESP rete microSD < 5 % free.
- **Forgotten PIN / unified reset**: see "Unified reset" above. 2026-12-22 (the user's request): the ESP rete LED confirms the presses (white flashes = presses so far, 3 long green = PIN reset), counted at the start of setup().
- **Node loaded over USB = pairing mode** (2026-12-22, the user's request): `lib/protocol/fw_usb.h` compares the ELF SHA-256 (8 bytes, NVS "fwusb") at a cold start; changed and not marked "ota" by ota_rx.cpp → unpair (C3 nodes, sensors; ESP-01S with ESP.getSketchMD5() and LittleFS files fwmd5/daota). First boot of a firmware with the feature: only saved. The ESP rete keeps name/room (known MAC) and, same type, opts/route/thermoSrc/thermoKind/measKinds (pairAccept; before, a re-pair cleared them). **Tested on 2026-12-22 on TEST_TERMOSTATO**: USB reload, RST×5 with the LED flashes, orphan after removal with the board unplugged; all shown up in the search.
- **Orphan node shows up** (2026-12-22, the user's request: a board tested at home and given to someone else must be found at once): `lib/protocol/orfano.h`; a paired mains node (nodi, sensori USB, ESP-01S) whose radio has not answered within 30 s of power-on, or for 11 min (STATE probe after 10 min of silence), also sends HELLO and accepts a PAIR_OK (unpair + new pairing); any valid decrypted frame from its radio stops it. Battery nodes excluded.
- **Panel first start from the phone** (`src/hmi/configura.*`, `telefono.cpp`): AP "ESP-NOW-Home-Pannello-XXXX" with its own
  random password (`apPassword("hmiap")`, kept by the factory reset), captive `/configura` (WiFi, PIN, ESP rete), two QR
  codes on screen (lv_qrcode); on when there is no WiFi/PIN, a wrong PIN or WiFi missing for 2 min, off 2 min after all is
  OK; Settings → Rete → "Configura dal telefono", Sistema → "Etichetta da stampare".

### Robustness review (2026-12-10, requested by the user: RAM, space, bugs under heavy use)
- Reviewed the ESP rete (web, core, tasks, PicoC), the radio, the node receive path, OTA, cameras and the C++ panel.
  No unchecked lengths from the network were found; times use `millis()` differences (safe after 49 days).
- **WebSocket back-pressure** (web.cpp `inviaTesto`): a client with ≥ `WS_CODA_MAX` 12 queued messages (phone
  asleep, slow link) is closed instead of keeping up to 32 messages (~20 KB of internal RAM) each; it reconnects and
  gets the snapshot. Tested with a client that stops reading: closed, internal RAM stable. Doorbell audio: at most
  `AUDIO_CODA_MAX` 6 frames queued per listener (was up to 32 KB).
- **Internal RAM**: `rt[]` (node runtime state, ~12 KB) moved to PSRAM (`NodeRt* rt`, `coreMemoria()` first in
  setup(): PSRAM is not ready for global constructors); PicoC's small allocations (`HeapAllocMem`) and the active script
  text in PSRAM (they were calloc'ed in internal RAM 10 times a second); `/auto` body with ps_malloc. Static RAM
  105 → 93 KB, free internal 52 → ~65 KB. strdup() removed from the scripts' string.h (no free(): it always leaked).
  **Small blocks in PSRAM** (2026-12-31, "memoria interna quasi esaurita" after every restart): the Arduino libraries
  have `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096`, so every block under 4 KB (page pieces, WebSocket messages) went to
  internal RAM while pages and panels reconnected together (4 pages at once: 37 → 7 KB). setup() calls
  `heap_caps_malloc_extmem_enable(256)` before tlsTurnoBegin(): measured 56 KB at rest, 40 KB minimum in the same test,
  largest block steady at 31 KB. Ping task of `wifi_vivo.h` 2560 → 3072 bytes (344-488 bytes left on the ESP rete).
- **Monitoring** (`src/rete/memoria.*`): info `wifi` has heap, heapMin (lowest since power-on), heapMax, psram, stack
  {8 tightest tasks: bytes} (IDLE excluded); page row "Memoria" in Settings → Network → WiFi; console `memoria`; one
  history event per power-on if the internal RAM falls below 16 KB or a task's stack below 512 bytes. Measured under
  load (calendars + HA entity list): the "calendario" task had 1.1 KB of 8 KB left → now 10 KB.
- **Radio NVS wear**: the anti-replay seq of each node is saved at most once a minute (`SEQ_SAVE_MS`), not at every
  STATE (a moving motor sent one every 2 s: thousands of flash writes per hour). After a radio restart the STATEs of
  the last minute could be replayed (old states only, no commands).
- Stress test (console `stress`) no longer recurses when the radio queue is full. Doorbell: `/api/pin` only allows
  45/48 (the other "free" pins are audio and K2).
- Known and accepted: AsyncTCP's `ws.client()` returns a pointer that the library may free meanwhile (library-level
  race, rare); `/storico/file` downloads while the SD task remounts the card could fail.

### iPhone notifications on the panels (2026-12-31, requested by the user)
"Abbina il telefono" (the user's name for it): the panel is a BLE accessory that reads Apple's Notification Center
Service (ANCS, NimBLE-Arduino, `src/hmi/ancs.*`, card in `notifiche.cpp`). WhatsApp Web-style integration was ruled out
(no official API, ban risk). Off by default (NVS "hmi"/"ancs"); switching it restarts the panel because the stack only
starts at boot, before WiFi. Memory is the limit (internal SRAM, PSRAM can't help): with ancs on the LVGL buffers are
16 rows instead of 40 (`schermo.cpp`), `heap_caps_malloc_extmem_enable(256)`, max 1 BLE connection; about 22-28 KB
internal free with the phone connected. Guards (`ancsPartira()`): only real crashes during the BLE start count (panic/INT/task WDT with
"ancsProva" still set; power cuts and wanted restarts do not), off after 2 in a row; if WiFi does not connect 90 s
after boot while the SSID is visible (a router still booting after a power cut is not BLE's fault) the panel restarts
once without BLE ("ancsSalta") and retries once WiFi has been good for 1 minute and the screen is idle, off after 3 in
a row. Restarts use `riavvia()` (riavvio.h): `ESP.restart()` hung a panel. RTC log ring shown by `GET /api/ancs`.
`{"cmd":"notifica_ponte"}` on every login tells the ESP rete which client is the bridge; if it is not
connected, `notifica_azione` goes to everyone and only the panel with the phone runs it. Stress-tested 2026-12-31:
the bridge sends at most one message every 250 ms (a burst filled the pages' queues and the ESP rete closed them,
WS_CODA_MAX), skips the PreExisting notifications the iPhone resends on every connection, and shortens the text so a
command stays under WS_MSG_MAX (400 bytes: long texts with emoji were dropped as "Comando troppo lungo"); BLE
advertising starts after WiFi connects (phone and WiFi connecting together took the minimum to 8 KB, now 11-15 KB).
`GET /api/ancs` also gives failed allocations and when the minimum was seen; `[&riavvia=1]` restarts. Test builds
only: `-DANCS_PROVA=1` (fake crash at BLE start) and `=2` (fake missing WiFi). Calls: Rispondi/Rifiuta while
ringing (cat 1), Riaggancia during the call (cat 12, no "Nascondi" there, user's choice); no call audio (the S3 has no
Classic BT). Bridge: the paired panel forwards to the ESP rete (`notifica`, `notifica_via`, uid 0 = all), the ESP rete
relays to the other panels and pages and sends `notifica_azione` back to the last client that sent a notification.
The user uses the Sala panel as the bridge. BT icon next to the battery percentage (chosen from mockups), screensaver
top right. Tested for real: messages and calls on Laboratorio, Sala and the page.

## Status (2026-12-09)
Done and tested on hardware: protocol and radio, ESP rete (registry, pairing), web page, OTA of every board (also from
the page), HMI on two ESPHome panels, automations (C++ and from the page), home/NTP/sunrise-sunset, S3 camera (live
view, archive, pairing), local Alexa, remote access with Tailscale, battery reed contact, stepper motor node (Super
Mini, first upload over USB on /dev/ttyACM0, calibration from the page), ESP-01S relay (dedicated ESP8266 firmware, OTA
included; hourly switching test 12/08-10: 91 OK, the 3 errors only in the first hour during restarts, with the separate power supply), windowed OTA to the nodes,
status LED, fan, phone app on iPhone, history on microSD (charts and events read back by the C++ panel), doorbell (K2,
listening, talking with the AEC from the PC, call taken in one place), C++ HMI panel (detail, pairing, settings,
charts, events), weather, calendars (the user's 3 calendars), Telegram bot, Home Assistant devices (2 switches). Tests done: stress test of 10000 commands
in 70 s without losses (average latency 6.6 ms); OTA radio ~44 s, C3 node 64 s (1 MB), ESP-01S 22 s (320 KB).
Done but not yet tested on real hardware: sensors node, PIR, thermostat node, phone app on Android, camera motion
detection, MQTT with a real Home Assistant (tested with a test broker and the HA schemas), mesh network, radio MAC kept
and copy of the devices on the microSD (restore), audio of the C++ panel, a real two-way conversation with the doorbell
from the phone (needs HTTPS), deleting camera recordings and log and the ESP rete's events (2026-12-09).

## Open points
**To be tested (by the user, when the hardware is available)**
- Thermostat node: first upload over USB (`nodo_termostato`), pairing, sensor choice, switching with the hysteresis,
  relay off after 5 min without the ESP rete; the new HMI slots (compiled and uploaded: OK).
- Sensors node with real sensors ("Sensori: ..." line on the serial monitor), also `_batt`; PIR.
- Motor node: HMI slot with the position, Alexa "at 30 %", uncertain position after a power cut while moving
  (end stops chosen from the page, automatic calibration and approach: tested by the user, OK, 2026-11-30).
- Fan: thresholds with the box closed (direction and automatic mode tested by the user, OK, 2026-11-30).
- Phone app on Android (iPhone: tested by the user, OK, 2026-11-30). Camera motion: sensitivity, burst, automation.
- Automations: sunset, accendi_per, avviso, crash protection.
- Wiring of the Super Mini battery (manual: + to the 5V pin): confirm with the battery reed.

**To do (software)**
- **Main enclosure** (the user's decisions, 2026-11-28): on a shelf; the user's 70 × 90 × 1.5 mm perfboard with ESP
  rete and radio on female headers (removable), UART/5 V/GND and HW-517 soldered on the board; 18650 Type-C UPS
  inside (already used by the user, no gap on switch-over); no holes for USB, BOOT, RST; light pipe for the ESP rete's
  status LED; lid resting on the box with a rim that centres it, no clips or screws for now. Layout: antennas at
  opposite corners facing out, cells away from the antennas, extractor fan at the top, vents low on the sides, PETG
  (PLA softens around 55 °C). Parametric design `case/Main box/main_box.scad` (OpenSCAD; Customizer: parte,
  mostra_coperchio, mostra_componenti, sezione). Measurements in case/measurements.xlsx, photos in case/photos/
  (PC only). ESP rete = YD-ESP32-S3 (VCC-GND, 63.5 × 28 with the antenna sticking out ~7 mm, 2 USB-C on a short side,
  RGB LED ~10 mm from the USB end); radio = 30-pin DevKit USB-C (53.3 × 28.5, holes 47 × 22). Antennas outside the
  perfboard (no copper underneath). UPS = LX-2BUPS (2 × 18650 in parallel under the board, USB-C on the edge ~24 mm
  from the bottom, UPS+/UPS− output set to 5 V, verified by the user): held by a cradle of 4 corner pieces. 50 mm fan
  in the lid, on the left, just in front of the LED light pipe (it used to sit over it: moved on 2026-12-01, assert). Enclosure ~116 × 138 × 46 mm. Battery holders from the user's 3D model
  (case/models/LX-2BUPS.3mf, 2026-11-28): 77 × 41 mm (cradle lengthened to 78.7 after the first test print, 2026-11-29, and to 79.7 on 2026-12-01; perfboard holes 85.5 × 65.5 apart, measured), 7.8 mm from the tip of the USB-C, board 21.4 mm above the
  bottom. Female headers: 8.5 mm (standard, to be confirmed). Rounded (spigolo_r 3.5) and chamfered (1.2) edges;
  logo engraved 0.6 mm in the lid (parameter logo: inciso/rilievo/nessuno; the lid prints face down, so engraved).
  External antenna (2026-11-29, requested by the user: the ESP rete has the IPEX connector): knock-out 6.5 mm hole (case/Common antenna_foro) in the right wall next to its antenna, z 27 (nut between the board antenna and the lid rim, asserts). The user's rocker switch (2026-11-29: hole 6.6 × 19, widened to 7.1 × 19.5 after the test print on 2026-11-30; bezel 10 × 21, 20 deep) on the front wall right of the UPS,
  vertical, wall thinned to 1.6 mm around it; on the +5 V between UPS+ and the perfboard (cells charge even when off).
  Lid (2026-11-29, requested by the user): 2 tabs 12 × 2 mm on the back (fan) side into slots in the wall (0.6
  clearance), it pivots on the inner edge of the wall; the top of the back wall is carved along the path (module
  spazzata, 0-45°). Check: parte="urto" with apertura=N (empty = no collision; tested 5-45°). On the opposite side
  (front, middle) an M3 × 10 screw in a wall-mounted post with a 45° underside (user's proposal, 2026-11-29; checked:
  no collision with the UPS or when opening). **Boards on the perfboard grid + 1:1 template** (2026-11-30, requested
  by the user): `millefori_griglia` [31, 26] at 2.54 centred (counted by the user), `foro(i, j)`; header rows 25.4 mm apart
  (YD-ESP32-S3 from the STEP model: 2 × 22, pins centred on the PCB; DevKit 2 × 15 assumed the same); radio first pin
  on column 0, `radio_pin1` 12.5 mm from the antenna end (estimate) decides mf_pos[0] (perfboard moved 3.7 mm left,
  box size unchanged, posts follow); ESP rete pins from column `rete_pin_i` 9 to 30, rows `rete_j` 14/24; radio rows
  0/10; SD header column 1, j 18-23 (moved from column 0 on 2026-12-12: the card stuck out of the wall too far; `sd_scheda_sporge` raised to 2.5, still an estimate; asserts); status LED hole from `led_da_usb` 13.5 / `led_spost` 8.3, found on 2026-12-12 by looking through the hole of the lid printed with 10 / 4. parte="dima" → `main_box_template.pdf/svg`
  (centred on A4, dots cleared under the labels, 50 mm ruler, wiring notes). Design **approved by the user on 2026-11-29** (first print = test). Fan moved inside the
  lid's rim (it overlapped it by 1 mm). Print files:
  `openscad -o "case/Main box/main_box_<part>.3mf" -D 'parte="scatola"' -D mostra_componenti=false` (or coperchio). Since 2026-12-18
  (the user's request) every box shows the boards in all views except "stampa" (and dima/urto): to export a single
  part set `mostra_schede` / `mostra_scheda` / `mostra_componenti` = false.
  **Logo size** (2026-12-18, the user's request: hard to see when printed): `logo_largo` and `logo_prof` in every box
  (S3 camera also `simbolo_largo`), reduced to what fits (`logo_max`, printed on the console). **Mirrored lids fixed**
  (same day, reported by the user on the printed sensors box): "coperchio"/"stampa" used mirror([0,0,1]), a reflection,
  so text and openings came out mirrored (C3 node, motor, printer, ESP-01S relay, local ESP32-CAM); now
  rotate([180,0,0]). Never mirror() to turn a part over. The `_print.3mf` files were exported again the same day.
- **MiCS-5524** (CO/VOC gas sensor; it is the "mcs5524" asked for at the start, mistaken for the SCD40/41): **done in
  software on 2026-11-30, the user does not have the sensor yet** (to be tested). Enabled with `-DMICS_PIN=0` (commented
  line in [env:nodo_sensori]; not detectable), CHIP_MICS5524 = 15, reported as **M_GAS** like the BME680 (sensor
  resistance in ohm, higher = cleaner air; BME680 wins if both): page, history, `aria()`, HMI unchanged. Module at 5 V,
  EN to GND, output through a 100k+100k divider to GPIO0 (MICS_DIV 2), Rs = MICS_RL·(MICS_VCC−Vout)/Vout with
  MICS_RL 47 kΩ **to be checked on the real module**; first reading 3 min after power-on; ignored on battery.
- **Logo for 3D drawings** (2026-11-28, requested by the user): `case/Logo/logo_enh.scad` (`use <../Logo/logo_enh.scad>`,
  `logo_enh(width)` symbol + name, `logo_enh_simbolo(width)`, 2D and centred: engraved or raised with linear_extrude;
  at least 45 mm wide) with `case/Logo/logo_text.svg`; for other CAD programs `case/Logo/logo_enh_2d.svg` / `.dxf` (100 mm).
- **case/ folder** (organised by the user on 2026-11-29): one subfolder per design (`Main box/`, then
  `S3 camera/`, nodes...), `Logo/`, `Common/` (reusable parts), `models/` (other authors' STEP models, kept out
  of git), `ESP32-Cam tripod/` (Le_zap tripod for the AI-Thinker, with the user's antenna ear; CC BY, credits in its README; only the originals in Le_zap/ stay out of git),
  `photos/`, measurements.xlsx. Designs use `use <../Logo/...>`. Clean-up on 2026-11-29 (with the user's
  permission): deleted "3D Schede" and "3D Componenti" (zero-filled files: copied from a synced folder without being
  downloaded) and the duplicates of the UPS model in foto/ups. So the ESP-01S and the user's motor model are missing.
- **External antenna** (2026-11-29, requested by the user: provision on every camera): `case/Common/antenna_mount.scad`,
  6.5 mm hole for a panel SMA/RP-SMA (like the user's ear on the AI-Thinker box), external `antenna_orecchia()` or
  `antenna_foro()` + `antenna_rinforzo()` in the wall with a 0.4 mm knock-out skin.
- **ESP32-S3-CAM enclosure** (2026-11-29, `case/S3 camera/s3_camera.scad`, to be printed and tested): the
  board is the same as the ESP rete one (said by the user) → measurements from YD-ESP32-S3.step. Shell open at the
  back (69 × 41.5 × 15.8) + back plate with 4 M3 self-tapping screws in posts beside the board; board clamped between
  ribs and the rim of the back plate (24 mm bridged pocket for microSD and components); square seat for the camera
  module behind the lens hole (45° countersink); `obiettivo = "normale" | "grandangolo"` (AliExpress modules:
  estimated sizes, to be checked); opening for the 2 USB-C; logo on the side, symbol on the front; antenna ear and
  knock-out passage. Collision check with intersection(): none. Same 2-finger
  GoPro-style mount as the Le_zap tripod (base, arm, M5 bolt and nut are reused; mount redrawn, not copied), logo,
  provision for the external antenna (knock-out: the user's board has the WROOM-1 with a **printed antenna**, no IPEX;
  it is for a future -1U board). From the photos (case/photos/cam): no headers soldered, camera module on its flex resting
  on the WROOM shield, module antenna sticking out past the board edge (no thick plastic or metal there), microSD
  underneath near the antenna, 2 USB-C (UART, OTG) + BOOT/RST at the other end.
- **C3 node box** (agreed with the user on 2026-11-29; **USB and battery versions approved by the user the same day**; USB version DRAWN in `case/C3 node/c3_node.scad`, 68 × 38 × 30,
  to be printed and tested; manual ch. 6): on a piece of furniture. 13 × 25 hole perfboard with the C3 **upside down
  underneath** on female headers (rows i = 2 and 8, j = 1..8, USB towards j = 0; removable) and the sockets **on top**
  coming out of the flat lid (0.5 mm proud); 4 M3 × 20 screws in the corners; low vents and outlets in the lid on the
  C3 side; slot underneath for BOOT; 1:1 template `c3_node_template.pdf/svg`; engraved labels and VCC triangle; collision
  check with intersection volume = 0. 3-pin sockets in the order VCC, signal, GND. Originally: inside only the C3
  Super Mini (male headers soldered, no base) on female headers on a perfboard
  (wiring + 4.7 kΩ DS18B20 pull-up). **Sensors outside**, plugged straight into female headers fitted in slots on the
  top face, at the end away from the C3 (the box warms up: temperature sensors must stick out into the air). Sockets:
  3 × I2C 4-pin VCC-GND-SCL-SDA (the order of the user's modules; others with Dupont wires), 1 × 3-pin DS18B20/DHT
  (GPIO10), 1 × 3-pin microphone (GPIO1), 1 × 3-pin PIR/reed (GPIO3). C3 antenna at the opposite end, USB-C on the
  short side. Battery variant: taller bottom part for the base with the battery connector + cell: needs the base's
  measurements and the battery type. **Done** (2026-11-29, `case/C3 node/c3_node_battery.scad`, 41 × 43 × 25):
  flat LiPo under the board (5 mm, said by the user), board on 4 corner ledges; G-V-S pins **exposed** (user's choice:
  sensors on F-F Dupont wires); a bridge over the C3 held by the sides (only 1.7 mm between headers and C3: the Dupont
  plugs of the nearest row must fit, checked); JST plug under the frame; tunnel for the USB-C; 4 M3 × 12 screws. The base is the "ESP32-C3 Expansion Board" (photos in
  case/photos/esp32 mini: coloured G-V-S headers, B+/B− pads). 3D model in case/models (Sketchfab, CC-BY-SA, scale
  1 unit = 5.40 mm): base 22.8 × 37.8 × 1.6, male G-V-S headers at both ends (8.8 mm above the base), C3 crosswise on
  female headers (top at 18.4 mm), USB-C and battery JST on the same long side, 2 mounting holes. Battery type missing.
- **ESP-01S relay boxes** (2026-12-17, requested by the user with photos of their two boards and a ruler; DRAWN,
  `case/ESP-01S relay/esp01s_relay.scad`, Customizer `scheda` = `esp01s` ("ESP-01S Relay" with screw terminals,
  54.5 × 35 × 28) or `lc` (longer board with the STC microcontroller and the 4-pin header, 66 × 38 × 29: it drives
  the relay with serial commands, so nodo_esp01s does not work on it), files `esp01s_relay_<scheda>_print.3mf`):
  **board sizes estimated from the photos (±1 mm), to be checked with a caliper**, table `basette()`. Board on two
  rails under the short edges (solder points free), 3 locating tabs, a lid peg 0.5 mm above the relay; terminals face
  the front wall, slots open at the top (board goes in with the wires screwed in; one slot for the esp01s, whose
  terminals are 0.6 mm apart), lid tongues close them down to the wires, "230 V" / "5 V" engraved on the lid, cable-tie
  loops outside; RST hole on the right (esp01s); 4 M3 × 10, side tabs Ø 4. Checks: `parte="urto"`, asserts for the
  screw posts vs slots and board corners. Manual ch. 5 ("The box").
  **esp01s measured with a caliper by the user** (2026-12-17, `misure_basette.md` with misure_esp01s/lc.png, local):
  PCB 36.5 × 25 × 1.0, terminals 0.5-11 and 13.5-21 (two slots now), relay 0-20 × 8.5-25 h 16, ESP-01S 21-36.5
  across the whole width (y 0-25), z 12.5-17 (no overhang), RST right side y 12
  z 3, mounting hole Ø 4.3 at (30, 21) → a peg from the floor (new table fields: spessore, zoccolo, fori). The
  header under the ESP (2 × 4, front end) is estimated. **`lc` measured too** (same day): PCB 48 × 27.7, terminals 1-16
  and 34.5-44, relay 0.5-15.5 × 9-27.7 h 17, ESP-01S 16-40.5 × 11-25.4 z 13-15, 4-pin header 20.5-30 h 10, no
  mounting holes; PCB thickness, ESP header and STC chip estimated.
- **Motor node box** (user's request 2026-11-29; DRAWN the same day, `case/Motor node/motor_node.scad`,
  73 × 49 × 33, to be approved): C3 on the expansion board with the LiPo underneath (the user has tested several times
  that the board with the battery powers board and motor well: no changes) + ULN2003 (35.1 × 31.5, Ø3 holes at
  30.24 × 26.36, motor connector 8 × 20, 8.75 high, 6.5 mm from the LED edge). **No metal standoffs** (the user has
  none): the module rests on 4 printed feet with pins and lid ribs hold it down. Motor plug through a corner notch
  (cut in the wall + lid: Dupont plugs on the pins reach ~22 mm, the connector 12, so no well). Dupont F-F: GPIO4-7 →
  IN1-4, V/G → +/−; knock-out passage for the limit switches; 4 M3 × 10 screws. Collisions: only the pins in the
  module's holes (intended).
  **Seat for the C3 base** (2026-12-18, requested by the user: nothing held it in place): `alloggio_base()`, 4 corner
  guides (`gioco_base` 0.3, lead-in on top) + 2 pins Ø 1.8 in its 2 holes (`base_fori`: 2.44 mm from the edge opposite
  the USB, 10.04 apart, from the 3D model and checked on the photo, not with a caliper). The pins' support takes 4.3 mm
  from the battery: room 18 × 34 × 5, or 25 × 31 (it may stick out under the JST); `perni_base = false` removes them.
  To be printed.
- **Logo on the ESP32-CAM AI-Thinker box too** (user's request 2026-11-29): it is Le_zap's STL with the user's
  antenna ear (case/ESP32-Cam tripod): import() + engraved logo, local file only.
  **Redrawn in OpenSCAD** (2026-12-15, requested by the user): `case/ESP32-Cam tripod/esp32_cam.scad` (derived
  from le_zap's "ESP32-CAM with tripod", CC BY, license seen by the user on Thingiverse on 2026-12-18), shell with vents + snap-in back with the GoPro fingers + the user's
  antenna ear + engraved symbol; checked section by section against the STLs (same walls, holes, rib and snaps
  within ~0.1 mm); `dita_foro` 7.5 as the original (12.9 on the S3 box). Print file esp32_cam_print.3mf next to it.
  Also the tripod (same day): `treppiede.scad` = 3-leg base, arm (2 + 3 fingers), printed "M5" bolt (pitch 1.25,
  lies flat) and knurled knob with internal thread (a real M5 bolt also fits); curved parts lofted from sections
  measured every 4-10 mm, within a few tenths of the STLs; `treppiede_print.3mf` (all parts, 2 bolts and 2 knobs).
  **Wall mount** (2026-12-18, requested by the user; to be printed): `staffa_muro.scad` + `staffa_muro_print.3mf`:
  60 × 60 plate with 4 countersunk holes (Ø 4 screws, 46 apart) and the base's 3 fingers, plus a short
  "snodo" with two perpendicular axes (the arm's two joints are parallel: without it no left/right on a wall); box,
  arm, bolts and knobs unchanged, 3 bolts and 3 knobs in all. Ranges checked with the solids: pan ±90°, arm ±105°, box
  −90…+88°.
- Other 3D-printed enclosures (nodes, motor, camera): inventory in CLAUDE.local.md, measurements and photos in case/;
  STEP models of the boards in case/models/ (PC only, sources in its README). OpenSCAD → 3MF/STL; the first print of
  every enclosure is a test.
- Possible: fan speed (PWM; the user doubts it is needed, 2026-11-30: low priority), PAIR_OK with ECDH instead of the key in clear.
- **Security** (security review of 2026-11-30, agreed with the user):
  - Replay after a radio restart: **done** on 2026-11-30 (the radio saves the seq itself, see phase 1).
  - Configuration network password: **done** on 2026-11-30 (tested on ESP rete and camera). Not derived from the
    MAC (the AP broadcasts its MAC and the code is public: anyone could compute it): `lib/protocol/ap_pass.h`
    creates a random one (12 characters a-z/2-9 without 0/o/1/l/i, `xxxx-xxxx-xxxx`, esp_random() after WiFi.mode)
    the first time, NVS "appass" in "web" / "cam". Printed on the serial monitor at every start; ESP rete: wifi
    JSON `apSsid`/`apPass` (only to clients with PIN/token), Settings → Network → WiFi with "write it on a label"; camera:
    `/api/stato` (with the key), line at the bottom of its settings.

**To do (the user, home network)**
- DHCP reservation of the Echo in the router (Alexa authorises Echo devices by IP). ESP rete: reserved by the user on
  2026-11-28. Cameras: not needed (the ESP rete reads their IP at every connection).

**To decide when needed**
- Final boards for radio and nodes. How many cameras, indoor/outdoor, snapshot interval.
- microSD on the ESP rete: **done** (2026-11-29, see "History on microSD"). Script backups on the SD: done on 2026-11-30.
- PIN brute force (4 digits, ~33 h for someone already on the WiFi): risk accepted by the user on 2026-11-30, removed
  from the points (do not propose it again; the manual's Security chapter still lists it as a known limit).

**Practical notes**
- Battery reed in a separate project `reed_batt/` (custom_sdkconfig: core_dir ~/.platformio-reed, ~12 GB, first build
  ~1 h; `pio run -d reed_batt -t ota`). 8 GB PC: do not compile anything else in parallel ("internal compiler error";
  after a crash rm -rf reed_batt/.pio/build).
- Hardware tried: ESP32-CAM AI-Thinker with faulty PSRAM (discarded); second ESP32-CAM OK (OV3660, 4 MB PSRAM) but
  weak WiFi; final camera ESP32-S3-CAM N16R8.
- Firefox with DNS over HTTPS does not resolve .local names: use the IP.
- 2026-12-04 ~22:10: the AI-Thinker "Telecamera Sala" lost the whole NVS (WiFi, key,
  settings) and its microSD does not mount (perhaps just not formatted: inserted on 4/12 without checking); same firmware that worked at 21:41. Suspected brownouts while writing
  (offline/online at 22:01-22:02): the user adds a capacitor on the 5 V. To redo: WiFi from its portal, pairing again.
