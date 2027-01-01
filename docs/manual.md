# ESP-NOW Home — User manual

🇬🇧 English · 🇮🇹 [Italiano](manual.it.md)

How to build, wire and use the system. For the technical details (protocols, design choices) see
[`CLAUDE.md`](../CLAUDE.md).

The web page and the camera page can be switched to English: **⚙ → Generali → Lingua → English** (chapter 12). The HMI panel
and the serial console stay in Italian. This manual gives the Italian labels in **bold**, followed by their meaning in
brackets: with the page in English you will see the text in brackets.

**Contents**
1. [How the system is built](#1-how-the-system-is-built)
2. [What you need](#2-what-you-need)
3. [Uploading the firmware](#3-uploading-the-firmware)
4. [ESP radio + ESP rete (the core of the system)](#4-esp-radio--esp-rete-the-core-of-the-system)
5. [Relay node](#5-relay-node)
6. [Sensors node (detects its sensors by itself)](#6-sensors-node-detects-its-sensors-by-itself)
7. [Motion sensor (PIR) and door contact](#7-motion-sensor-pir-and-door-contact)
8. [Motor node (stepper)](#8-motor-node-stepper)
9. [Battery power](#9-battery-power)
10. [Camera](#10-camera)
11. [Adding a device](#11-adding-a-device)
12. [The web page and the phone app](#12-the-web-page-and-the-phone-app)
13. [The HMI panel](#13-the-hmi-panel)
14. [Automations](#14-automations)
15. [Alexa, MQTT, Telegram, Home Assistant, Tuya and Shelly](#15-alexa-mqtt-telegram-home-assistant-tuya-and-shelly)
16. [Access from outside the home](#16-access-from-outside-the-home)
17. [Updating the firmware over the air](#17-updating-the-firmware-over-the-air)
18. [Security](#18-security)
19. [Pin summary](#19-pin-summary)
20. [Common problems](#20-common-problems)

---

## 1. How the system is built

```
  NODES (relays, sensors)       ESP radio            ESP rete              who uses it
 ┌──────────────────┐        ┌───────────┐  cable ┌────────────┐  WiFi   web page / app
 │ ESP32-C3         │ ESP-NOW│  ESP32    │◀──────▶│  ESP32-S3  │◀──────▶ HMI panel
 │ relays, sensors, │◀──────▶│ radio only│  UART  │ registry,  │         Alexa
 │ PIR, contacts    │        └───────────┘        │ page,      │◀──────▶ cameras
 └──────────────────┘                             │ automations│
                                                  └────────────┘
```

- The **nodes** talk only by radio (ESP-NOW, encrypted) to the **ESP radio**: they do not use the home WiFi, they
  answer in a few milliseconds and last a long time on battery.
- The **ESP radio** passes everything to the **ESP rete** ("network ESP") over three wires.
- The **ESP rete** is the only board on the home WiFi: it keeps the device list, runs the automations and serves
  the web page, the panel and Alexa.
- The **cameras** are on WiFi (images are too heavy for ESP-NOW).

Everything works without internet too.

## 2. What you need

| Part | Recommended board | Notes |
|---|---|---|
| ESP rete | ESP32-S3 N16R8 (e.g. YD-ESP32-S3, ESP32-S3 CAM without camera, or DevKitC-1) | 16 MB flash, 8 MB PSRAM |
| ESP radio | classic ESP32 (DevKit / WROOM) | |
| Nodes | ESP32-C3 (Super Mini for sensors, DevKitM-1 for relays) | |
| Cheap relays | "ESP-01S Relay" module (ESP8266) | dedicated firmware, single-channel relay only |
| Cheap sensors | ESP-01S (ESP8266) with an I2C sensor, DS18B20 or DHT | dedicated firmware, sensors detected by themselves |
| Camera | ESP32-S3-CAM N16R8 with OV3660/OV2640 and microSD | |
| Doorbell (optional) | the same ESP32-S3-CAM on its ES8388 audio expansion board (K2 button, speaker, microphone) | |
| Touch panel (optional) | Guition ESP32-S3-4848S040 (480 × 480) | own firmware or ESPHome (chapter 13) |
| History (optional) | 3.3 V SPI microSD module + FAT32 card | chapter 4 |
| Power | 5 V USB for radio + ESP rete (one power supply for both is fine) | |

## 3. Uploading the firmware

**The easy way, from the browser** (nothing to install): open **https://orlandil.github.io/ESP-Now-Home/** with Chrome or Edge on a computer, connect
the board with a USB cable that carries data, press **Install** under the right board and choose the port. It writes
the firmware of the latest release (for the ESP rete also its web page). When asked whether to erase the device,
answer yes for a new board, no to keep WiFi and pairing. If the board is not found, hold **BOOT**, press and release
**RST**, release BOOT and try again. Phones, Firefox and Safari cannot do it (no Web Serial).

**With PlatformIO** (to change the code): you need [PlatformIO](https://platformio.org/) (in VS Code). Each board has its own **environment** in
`platformio.ini`:

| Board | Environment |
|---|---|
| ESP rete | `rete` (+ `otafs` for the web page) |
| ESP radio | `radio` |
| Relay node | `nodo_rele` |
| ESP-01S relay | `nodo_esp01s` |
| ESP-01S sensors | `nodo_esp01s_sensori` |
| Sensors node | `nodo_sensori` (USB powered) · `nodo_sensori_batt` (battery) |
| Motor node | `nodo_motore` |
| Thermostat | `nodo_termostato` |
| PIR | `nodo_pir` · `nodo_pir_batt` |
| Door contact | `nodo_contatto` · on battery: the `reed_batt/` project |
| Camera | `camera_s3` (ESP32-S3-CAM) · `camera` (ESP32-CAM AI-Thinker) |
| Doorbell | `citofono` |
| HMI panel (own firmware) | `hmi` |

**The first time, with the USB cable:**
```
pio run -e rete -t upload          # firmware
pio run -e rete -t uploadfs        # web page (ESP rete only)
```
From the second time on, updates go over the air (chapter 17).

> If the board does not enter upload mode: hold **BOOT**, press and release **RST**, release BOOT.

## 4. ESP radio + ESP rete (the core of the system)

### Wiring the two boards

Three wires, **crossed** (the TX of one goes to the RX of the other):

```
   ESP radio (ESP32)                 ESP rete (ESP32-S3)
  ┌─────────────────┐               ┌─────────────────┐
  │          GPIO17 ├─── TX ──▶ RX ─┤ GPIO18          │
  │          GPIO16 ├─── RX ◀── TX ─┤ GPIO17          │
  │             GND ├───────────────┤ GND             │
  │              5V ├───┐       ┌───┤ 5V              │
  └─────────────────┘   │       │   └─────────────────┘
                        └── 5 V ┘   (one USB power supply for both is fine)
```

The **TX/RX** pins printed on the boards stay free: they are used for uploading and for the serial monitor.

### Mutual restart (recommended)

Two more wires, each with a **1 kΩ resistor** in series (470 Ω to 1 kΩ is fine): if one of the two boards stays
stuck for 10 minutes, the other restarts it through its reset pin. If the ESP rete does not come back after a
planned restart (for example after an update), the radio restarts it after only 3 minutes.

```
   ESP radio (ESP32)                 ESP rete (ESP32-S3)
  ┌─────────────────┐               ┌─────────────────┐
  │          GPIO33 ├──[ 1 kΩ ]─────┤ RST (EN)        │
  │              EN ├─────[ 1 kΩ ]──┤ GPIO14          │
  └─────────────────┘               └─────────────────┘
```

- On the radio (30-pin DevKit) GPIO33 is **D33** and **EN** is the first pin of the same row; on the ESP rete
  (YD-ESP32-S3) **RST** is the third pin of the left row and **GPIO14** is next to the microSD pins.
- If it goes silent again, the next attempt is after 30 minutes, then every hour. Never during an update. The history
  records "ESP rete restarted by the radio..." or "The radio has not answered for N minutes: restarting it" (on
  Telegram too, among the errors).
- Without these wires everything works as before.
- The 10 minutes let even the longest USB upload finish (the full `-factory.bin` image, 2-4 minutes), during which
  the board does not talk to the other. If you leave a board waiting in upload mode for longer, the other restarts
  it: in that case unplug one of the two wires first.

### First start of the ESP rete

1. Power the ESP rete with the USB cable connected to the PC and open the serial monitor (115200): at every start
   it prints the **password of its configuration network**, for example
   `Rete di configurazione (quando serve): "ESP-NOW-Home", password "k7mp-xq4r-2tzw"`. Each board has its own,
   created at random the first time. **Write it on a label on the box.** Since it does not know your WiFi yet, the
   ESP rete turns on its own network **`ESP-NOW-Home`** with that password.
2. Connect with your phone: the configuration page opens by itself (otherwise open `http://192.168.4.1`).
3. Log in with the default PIN **`1234`**, choose your home network, type the password, **Collega** (connect).
4. The ESP rete restarts on the home WiFi. From then on the page is at **`http://esp-now-home.local`**
   (or at the IP address the router gives it: it is worth **reserving** it in the router so it does not change).
5. Change the PIN from **Impostazioni → Generali → PIN di accesso** (Settings → General → access PIN).

**Forgot the PIN?** Open the box and press the **RST** button of the ESP rete **5 times in a row** (about every
2 seconds, waiting each time for the LED flashes): at each counted press the LED gives as many white flashes as the
presses so far, at the fifth 3 long green flashes. The PIN goes back to `1234` and the browsers have to log in again. Nothing else is lost (devices,
automations, settings stay); the history records "PIN riportato a quello predefinito dalla scheda". It only works
with your hands on the board, so nobody can do it from the network.

If the home WiFi is unavailable for more than 30 s, the `ESP-NOW-Home` network turns on again by itself so you can
reconfigure it.

**Welcome guide**: the first time the page opens on the home WiFi (PIN still `1234`, no devices yet) a short guide
asks the language, a new PIN and the province (for sunrise and sunset), then explains how to add the first device.
Every step can be skipped; it does not come back.

**Label**: *Impostazioni → Rete → WiFi → Stampa l'etichetta con i codici QR* (print the label with the QR codes)
opens a page to print and stick on the box: one QR code joins the phone to the configuration network, the other
opens the page.

**Backup copy**: *Impostazioni → Sistema → Copia di sicurezza → Scarica la copia* (download the copy) saves one file
with every device (with its keys), the settings, the connections, the automations and the rules. With a new ESP
rete, or after a fault, **Ripristina da un file…** (restore from a file) puts everything back as it was without
pairing anything again: the ESP rete restarts and the nodes recognise it. The file contains the passwords (WiFi,
Telegram, Home Assistant): keep it to yourself.

### Enclosure fan (optional)

A small fan (5 V or 12 V) driven by the internal temperature of the ESP rete, through an **HW-517** MOSFET module:

```
  ESP rete                  HW-517 module                fan
 ┌─────────┐              ┌───────────────┐
 │ GPIO21  ├──────────────┤ SIG (IN)      │
 │ GND     ├──────────────┤ GND           │
 └─────────┘              │         OUT+  ├──── red   (+)
   fan power supply       │         OUT−  ├──── black (−)
   5 V or 12 V  (+) ──────┤ VIN+          │
                (−) ──────┤ VIN−          │
                          └───────────────┘
```
- **5 V** fan: VIN+ from the board's 5 V.
- **12 V** fan: a separate 12 V supply, with its **−** joined to the GND of the ESP rete.

It is set from **Impostazioni → Sistema → Ventola** (Settings → System → Fan): automatic (by default on above **55 °C**, off below
**47 °C**), always on, or off. There you also see the chip temperature: with the box closed, watch how high it goes
and adjust the thresholds. Try **Sempre accesa** (always on): if the fan stops instead, the module works the other
way round (change `FAN_ACTIVE_HIGH` in `src/rete/ventola.h`).

### Power cut warning (optional)

The UPS in the box keeps the ESP rete and the radio on when the power goes off, but without wires the ESP rete does
not notice. With **two dividers** (four 100 kΩ resistors) it warns when the power goes off and when it comes back,
and measures the UPS battery:

```
  5 V going into the UPS  ──[ 100 kΩ ]──┬── GPIO4  ESP rete
  (the power supply)                    └─[ 100 kΩ ]── GND

  + of the 18650 cells (B+) [ 100 kΩ ]──┬── GPIO5  ESP rete      (optional: battery)
                                        └─[ 100 kΩ ]── GND
```
- Take the 5 V **before** the UPS (from its USB-C input), not from its output: the output stays at 5 V during a
  power cut.
- Take the battery from the **cells' B+** (the + of the battery holder), not from UPS+: if *Alimentazione*
  shows almost 5 V for the battery you are measuring the output, and the flat-battery warning will never come.
- A 100 nF capacitor between each GPIO and GND makes the reading steadier (not required).

It is turned on from **Impostazioni → Sistema → Alimentazione** (Settings → System → Power supply): **off by default**,
because without the wires it would read 0 V and think the power is off. There you see the input voltage, the
battery voltage (with a rough percentage) and how many power cuts there were. With the battery measured, its
symbol and percentage also sit at the top of the page, next to "Casa" and the connection dot, and on the panels with
their own firmware next to the clock: green with a bolt while the power is on (the UPS charges it), orange during a
power cut, red from 20 % down; a tap opens *Sistema*. Without the battery wire nothing is shown.

When the power is off for more than 3 s you get "Manca la corrente (dalle 14:02)" (power cut since 14:02), when it
comes back "Corrente tornata alle 14:35 (mancava da 33 minuti)" (power back at 14:35, off for 33 minutes); with the
battery below 3.4 V during a power cut, "Batteria dell'UPS quasi scarica" (UPS battery almost flat). They go to
the history events and to **Telegram** ("Avvisi", warnings, notification). If the router is off too during the power
cut, the Telegram messages leave as soon as the network is back (up to one hour later).

**Saving energy during a power cut** (automatic with the check turned on):
- **WiFi**: if the router does not answer for 2 minutes, the ESP rete switches its WiFi off and retries every 5 minutes for 30 s; **no
  configuration network** (it would transmit for nothing). When the power is back it retries the router at once and
  waits 3 minutes before turning on the configuration network, the time the router needs to start.
- **Fan**: stopped, even when set to **Sempre accesa** (always on); it starts only above **70 °C** (off below 62 °C).
- **Flat battery** (it needs the battery divider and, to switch the radio off, the GPIO14 → EN wire of the mutual
  restart): with "Con la batteria scarica spegni il sistema finché torna la corrente" (switch the system off with a flat
  battery until the power is back; on by default) and the battery below the threshold (**3.3 V** by default, 3.2 to
  3.5 V) for 30 s you get "Batteria dell'UPS a 3,28 V: la centralina si spegne finché torna la corrente"; then the
  radio is held off and the ESP rete sleeps. Every minute it wakes up for a moment to look at the UPS input: when the
  power is back it starts again by itself, releases the radio and writes "Corrente tornata: centralina riaccesa dopo
  N minuti". The consumption drops from ~1.5 W to a few tens of mA: the autonomy goes from hours to days.
- The real protection of the cells (below ~2.8 V they get damaged) is still the UPS board's or protected cells: the
  software stretches the autonomy but does not reach zero consumption.

### Status LED

The colour LED of the ESP rete (on the board, visible through the enclosure lid) shows how the system is doing:

| LED | Meaning |
|---|---|
| Green, slowly "breathing" every 10 s | All good |
| Light blue, blinking | Pairing window open ("Aggiungi dispositivo", add device) |
| Yellow, slow | Automations disabled after 3 restarts caused by errors (see chapter 14) |
| Red, breathing | The radio does not answer: check the 3 UART wires and the radio's power |
| Red, short flashes | Dangerous temperature in the box (from 85 °C): check the fan and the airflow |
| Orange, slowly breathing | Power cut: the ESP rete runs on battery (with the power check turned on) |
| Red, fast blinking | Power cut and the UPS battery is almost flat: the ESP rete will switch off soon |
| White, blinking | The microSD no longer works: the history is not saved (the page says what to do) |
| Pink, breathing | High temperature in the box (from 70 °C) |
| Blue, slow | No WiFi: the "ESP-NOW-Home" configuration network is on |
| Purple, fast | Firmware update in progress |

### History on microSD (optional)

With a microSD card the ESP rete keeps the **history of the measurements** (every 5 minutes, plus hourly averages) and
of the **events** (warnings, devices going offline and back online, motion, doors opened and closed, low batteries,
restarts). The page shows it as charts and lists, and everything can be exported as CSV.

Use a **3.3 V SPI microSD module** (pins `3V3 CS MOSI CLK MISO GND`), **not the OpenLog**: the OpenLog only writes
what it receives on its serial line and cannot read the files back.

```
  ESP rete (S3)            microSD module (3.3 V)
 ┌─────────┐              ┌──────────┐
 │ 3V3     ├──────────────┤ 3V3      │
 │ GPIO10  ├──────────────┤ CS       │
 │ GPIO11  ├──────────────┤ MOSI     │
 │ GPIO12  ├──────────────┤ CLK      │
 │ GPIO13  ├──────────────┤ MISO     │
 │ GND     ├──────────────┤ GND      │
 └─────────┘              └──────────┘
```
- In the main box the module (17 × 18 mm) is **soldered with its male header** in the back-left corner of the
  perfboard, with the card socket facing the left wall: the module sticks out past the perfboard like the radio, and
  the microSD goes in and out through the **slot in the left wall** (with a notch for a fingernail), without opening
  the box.
- Card formatted **FAT32** (cards up to 32 GB are FAT32 out of the box; larger ones must be reformatted).
- The card can be removed and put back with the system on: the ESP rete tries again every 30 s. **⚙ → Sistema → Storico
  (microSD)** (Settings → System → History) shows whether it is ready and how much space is left; on the serial console:
  `storico`.
- Files (they open on a PC with Excel or LibreOffice: `;` separator, decimal comma):
  `storico/eventi/2026-11.csv` (one per month), `storico/dati/<MAC>/2026-11-29.csv` (every 5 minutes, one per day),
  `storico/dati/<MAC>/ore-2026-11.csv` (hourly min/average/max), `storico/dati/<MAC>/nome.txt` (device name).
  One folder per device, named after its MAC: a device removed and paired again keeps its history.
- **Backup of the page automations**: every version saved with **Salva e attiva** is also copied to
  `storico/script/automazioni-2026-11-30_14-15-00.c` (date and time of the save; old versions stay). The automations
  still live in the ESP rete's own memory and run even without the card: the copy is only a backup, made again when
  the card is put back if the script changed meanwhile. **⚙ → Sistema → Storico (microSD)** shows the date of the last copy
  with **Scarica** (download). To restore a version, open the file and paste its text into the **</>** editor.
- **Copy of the devices**: at every change (device added, renamed, removed...) the list of paired devices, with their
  keys and the radio's MAC, is copied to `storico/config/registro.bin` (the previous copy stays in
  `registro-prec.bin`). If the ESP rete breaks or has to be erased, put the same microSD in the new one and use
  **⚙ → Sistema → Storico (microSD) → Dispositivi → Ripristina** (restore; two taps): all the devices come back without
  pairing them again, and the ESP rete restarts. **Careful**: the copy holds the devices' keys in clear; whoever has
  the card can control them. Keep the microSD like a house key (the page does not let anyone download it).
- With less than 10 % free space the oldest days of 5-minute data are deleted; hourly averages and events stay.
  An 8 GB card holds many years.
- Measurements are saved only once the ESP rete knows the time (NTP); the events of the first seconds after a
  restart are kept and written as soon as the time is known.

### Replacing the radio

Paired nodes talk to the MAC of the radio that paired them. If the radio breaks and you fit another one (loaded with
the `radio` firmware), the ESP rete notices at start-up and gives it the old radio's MAC and sequence numbers: the new
radio restarts by itself and the devices keep working without pairing them again (notice on the page: *New radio: it
now uses the previous radio's MAC*). Radio and ESP rete must be updated together.

### The enclosure

The 3D-printable design is in `case/Main box/main_box.scad` (open it with [OpenSCAD](https://openscad.org); in
the *Customizer* panel you choose what to show or export). Inside: ESP rete and radio on a 90 × 70 mm perfboard
(plugged into female headers, so they can be removed), the HW-517 fan module and an LX-2BUPS UPS with two 18650
cells, which keeps the system running for a few hours during a power cut. The 50 mm fan is in the lid. The lid has two tabs
on the back side: slide them into the slots in the wall holding the lid tilted, then lower the front; to open it,
remove the **front screw** (M3 × 10 self-tapping, in the middle), lift the front (it pivots on the back) and past
about thirty degrees it comes off. The antennas of the two boards stick out of the perfboard, on opposite sides of the enclosure.

**Perfboard template**: print `case/Main box/main_box_template.pdf` at **100 %** (check the 50 mm ruler) and lay it
on the perfboard, component side up, front (UPS) at the bottom. The squares are the header pins to solder: 2 × 15
for the radio, 2 × 22 for the ESP rete (female headers, rows 25.4 mm apart) and 1 × 6 for the microSD module
(its own male header). It is made for a 7 × 9 cm perfboard with **31 × 26 holes**: with a different count, or if the
radio's first pin is not about 12.5 mm from the end with the antenna, the template and the box are redrawn together
(parameters `millefori_griglia` and `radio_pin1` in the .scad).

**Power switch** (on the front wall, on the right): the UPS never switches off by itself, so there is a rocker
switch (hole 7.1 × 19.5 mm, bezel 10 × 21). It goes on the **+5 V wire between the UPS output (UPS+) and the
perfboard**; the − stays connected. That way, with the switch off, the cells keep charging from the USB-C.

**External antenna (optional)**: on the right wall, next to the ESP rete's antenna, there is a 6.5 mm hole closed by a
thin skin. It is for an ESP rete with an IPEX connector for an external antenna: push the skin out with a screwdriver
(or a 6.5 mm drill bit), fit a panel SMA or RP-SMA connector with the nut inside and connect it to the board with an
IPEX pigtail. On boards with both the IPEX connector and the printed antenna, a jumper (0 Ω resistor) may have to be
moved to use the external one: see the board's documentation.

## 5. Relay node

An ESP32-C3 DevKitM-1 board + a relay module (preferably with an optocoupler).

```
   ESP32-C3                      1-channel relay module
  ┌──────────┐                 ┌──────────────────────┐
  │  GPIO4   ├─────────────────┤ IN                   │      ┌── lamp / load
  │  5V      ├─────────────────┤ VCC         COM  ────┼──────┤
  │  GND     ├─────────────────┤ GND         NO   ────┼──────┘  (NO = open at rest)
  └──────────┘                 └──────────────────────┘
       BOOT button (GPIO9): short press = on/off · RST 5 times = forget the pairing
```

- More channels: in `platformio.ini` add to the environment `build_flags = -DNODE_TYPE=1 -DRELAY_PINS=4,5,6,7`.
- Module that switches on with the pin **low**: add `-DRELAY_ACTIVE=LOW`.
- After a power cut the relay goes back to **how it was**, **off** or **on**: chosen in **Modifica** (edit) on the
  page.

> ⚠️ **230 V**: mains wires go only on the relay's COM/NO terminals, inside a closed box.
> If you are not experienced, have an electrician do it.

### Thermostat node

A relay that switches **by itself** on a temperature, like the enclosure fan: for an electric radiator, a boiler
(the "TA" room-thermostat contact), a heating mat, a fan or an air conditioner. Environment `nodo_termostato`
(ESP32-C3 Super Mini), wiring as for the relay node above: relay on **GPIO4** (`-DRELAY_PINS=n` to change it,
`-DRELAY_ACTIVE=LOW` for modules that switch on with a low pin).

The node has no sensor of its own: you choose the **reference sensor** among the ones you already have (any device
with a temperature, also the DS18B20 probe of a sensors node), and the ESP rete sends its temperature to the
thermostat every minute and at every change. The decision is taken **by the node**: if the ESP rete, the radio or the
sensor stop answering, after **5 minutes without a temperature the relay turns off**.

On the page, the thermostat card shows the temperature of the sensor, what the relay is doing (*Scalda*, heating),
the **set point** with **− / +** (steps of 0.5 °C) and three buttons: **Spento** (off), **Auto** (automatic),
**Acceso** (always on). In **⋯ → Termostato**:
- **Sensore di riferimento** (reference sensor).
- **Funzione** (function): **Riscaldamento** (heating: on below the set point) or **Raffrescamento** (cooling: on
  above it).
- **Isteresi** (hysteresis), 0.2 to 2 °C. Heating, set point 20 °C, hysteresis 0.5: it turns on at **19.5 °C** or
  below and turns off when it reaches **20 °C** (cooling: on at 20.5, off at 20). The line below the choices spells
  out the two temperatures.

Between two relay changes decided by the temperature at least **1 minute** passes (boilers and compressors do not
like rapid clicks); your commands (mode, set point) apply at once. Mode, set point, hysteresis and function stay in
the node: after a power cut it starts again as it was, with the relay off until the first temperature arrives.
BOOT button: short press = Auto ↔ Spento. On the HMI and with Alexa it is a switch
(on = automatic, off = off); in automations `accendi`/`spegni` set automatic/off, `acceso` says whether the relay is on
now, `imposta_soglia(n, °C)` and `soglia(n)` change and read the set point (chapter 14).

> ⚠️ For a **boiler**, the relay goes in place of (or in parallel with) the room thermostat contact, the two "TA"
> terminals: a dry contact, no 230 V. Check the boiler's manual.

### ESP-01S relay module (ESP8266)

The cheap "ESP-01S Relay" modules (the relay base board the ESP-01S plugs into) have a dedicated firmware,
environment `nodo_esp01s`. On the page they appear as a normal single-channel relay.

```
   "ESP-01S Relay" base board                 ESP-01S plugged on top
  ┌───────────────────────────────┐          (relay driven by GPIO0)
  │ VCC  5 V ◀── 5 V power supply │
  │ GND      ◀── GND              │          blue LED (GPIO2): blinks until
  │ COM  ──┐                      │          the module is paired
  │ NO   ──┴── lamp / load        │
  └───────────────────────────────┘
```

1. **First upload** with a USB adapter for ESP-01. With the auto-programming ones ("ESP PROG", only an RST button)
   just start the upload; with the ones with a "PROG/UART" switch, set it to PROG before plugging them in; with the
   ones with neither, GPIO0 must be connected to GND while powering it up. Take the ESP-01S off the relay board:
   `pio run -e nodo_esp01s -t upload`. Then put it back on the board.
2. At power-on the blue LED blinks: on the page **Aggiungi dispositivo** (add device) and confirm as for the other
   nodes.
3. Later updates arrive over the air: `pio run -e nodo_esp01s -t ota` or from the page.

- The module **has no buttons**. To make it forget the pairing: **power it on and off 5 times in a row**, staying
  on for less than 5 s each time; at the fifth power-on the LED blinks (chapter 11, "Reset"). It is usually not needed: when you remove
  the device from the page, the module notices by itself.
- The relay switches on with GPIO0 low (tested with the "ESP-01S Relay" board). If yours does the opposite of what
  the page shows: add `-DRELAY_ACTIVE=HIGH` to the environment's `build_flags`.
- A button can be added on GPIO3 (RX) to GND with `-DBUTTON_PIN=3`: short press = toggle.
- Some old boards for the "ESP-01" (not S) drive the relay through a microcontroller with serial commands: this
  firmware does not work with those.
- Mains power only: the ESP-01S cannot sleep on battery.

#### The box

`case/ESP-01S relay/esp01s_relay.scad`, files `esp01s_relay_esp01s_print.3mf` (the "ESP-01S Relay" board with screw
terminals, 54.5 × 35 × 28 mm) and `esp01s_relay_lc_print.3mf` (the longer board with the STC microcontroller,
66 × 38 × 29 mm). In the Customizer, `scheda` picks the board. The board rests on two rails (the solder points stay
free underneath) and a peg under the lid keeps it down: no screws in the board. The terminals face the front wall:
the slots are open at the top, so the board goes in with the wires already screwed in, and the lid has tongues that
close the slots down to the wires. Under each slot, outside, a loop for a cable tie that holds the wires. On the
"ESP-01S Relay" a hole in the right side reaches the RST button with a toothpick. Lid with 4 M3 × 10 self-tapping
screws, side tabs with a Ø 4 hole to fix it.

> ⚠️ **230 V** on the relay terminals: print it in PETG (or ABS/ASA), always close the lid before switching on and
> put the box where nobody touches it (for example inside a junction box).

The board measurements are **estimated from photos**: check them with a caliper before printing (the `basette()`
table at the top of the .scad). The first print is a test.

### Sensors on an ESP-01S (ESP8266)

An ESP-01S with a sensor (for example thermometers made earlier with ESPHome) becomes a **sensors node** like the
one in chapter 6: environment `nodo_esp01s_sensori`. At power-on it looks for what is connected by itself.

```
   ESP-01S                     I2C sensor (AHT10/20, SHT3x/4x, HTU21D, BMP/BME280, BME680, BH1750, SCD40/41)
  ┌──────────────┐            ┌──────────────┐
  │ 3V3 ─────────┼────────────┤ VCC          │
  │ GND ─────────┼────────────┤ GND          │
  │ GPIO0 ───────┼────────────┤ SDA or SCL   │   the order does not matter: the firmware tries both
  │ GPIO2 ───────┼────────────┤ SCL or SDA   │
  └──────────────┘            └──────────────┘
   or a single wire: DS18B20 or DHT22/DHT11 on GPIO2 (or GPIO0), with 4.7 kΩ to 3.3 V
```

- It detects the same sensors as the C3 node, except the MAX4466 microphone and the MiCS-5524: on the ESP-01S the
  analog input does not reach the pins. Several I2C sensors can share the bus.
- With an I2C sensor connected both pins are taken: no DS18B20/DHT as well.
- GPIO0 and GPIO2 must be high at power-on, otherwise the ESP-01S does not start: the pull-up resistors of the
  modules (fitted on almost all of them) are enough.
- The blue LED is not used (GPIO2 is a sensor pin). To see whether it is paired, look at the page or the serial.
- First upload with the USB adapter, as for the relay: `pio run -e nodo_esp01s_sensori -t upload`; then
  `pio run -e nodo_esp01s_sensori -t ota` or from the page. An ESP-01S that runs ESPHome today can be tried without
  the cable through ESPHome's OTA (`esphome upload <its .yaml file> --file .pio/build/nodo_esp01s_sensori/firmware.bin`);
  if that fails, with the adapter.
- Forgetting the pairing: 5 quick power-ons in a row, like the relay. It reads every 10 s and sends like the C3
  node (0.3 °C, 2 %, ... and in any case every 5 min); it is also a repeater of the mesh network.
- The ESP-01S warms the sensor a little if it sits on the module: better keep it a few centimetres away, on wires.

## 6. Sensors node (detects its sensors by itself)

An **ESP32-C3 Super Mini** board, environment `nodo_sensori` (or `nodo_sensori_batt`). At power-on the node
**looks for** the connected sensors **by itself**: you can also connect several together.

| Sensor | Measures | Connected to |
|---|---|---|
| AHT10, AHT20 | temperature, humidity | I2C |
| SHT30/31, SHT40/41/45 | temperature, humidity (more accurate) | I2C |
| HTU21D, SHT21, Si7021 | temperature, humidity | I2C |
| BMP280 | temperature, pressure | I2C |
| BME280 | temperature, humidity, pressure | I2C |
| BME680 | temperature, humidity, pressure, air quality | I2C |
| BH1750 | light (lux) | I2C |
| SCD40, SCD41 | CO₂ (USB power only: too power-hungry for a battery) | I2C |
| DS18B20 | temperature (also as a waterproof probe) | single wire, GPIO10 |
| DHT22, DHT11 | temperature, humidity | single wire, GPIO10 |
| MAX4466 | noise (level 0-100) | analogue, GPIO1 |
| MiCS-5524 | gas: CO, alcohols, VOC (air quality; USB power only, must be enabled, see below) | analogue, GPIO0 |

### I2C sensors (all on the same 4 wires)

```
   ESP32-C3 Super Mini            I2C sensor (e.g. AHT20+BMP280)
  ┌───────────────┐             ┌──────────────┐
  │  3V3          ├─────────────┤ VCC (VIN)    │
  │  GND          ├─────────────┤ GND          │
  │  GPIO6 (SDA)  ├─────────────┤ SDA          │
  │  GPIO7 (SCL)  ├─────────────┤ SCL          │
  └───────────────┘             └──────────────┘
```

Several I2C sensors: **in parallel** on the same wires (VCC to VCC, SDA to SDA, ...):

```
  3V3  ──┬──────────┬──────────┐
  GND  ──┼──┬───────┼──┬───────┼──┐
  SDA  ──┼──┼──┬────┼──┼──┬────┼──┼──┐
  SCL  ──┼──┼──┼──┬─┼──┼──┼──┬─┼──┼──┼──┐
        AHT20      BH1750      SCD40
```

### DS18B20 or DHT22 (single wire)

A **4.7 kΩ** resistor is needed between the data wire and 3.3 V (many modules already have it).
Only **one type** goes on this pin: either DS18B20 or DHT.

```
   ESP32-C3                        DS18B20 (probe)          DHT22
  ┌──────────┐                   ┌──────────────┐        ┌──────────┐
  │  3V3     ├───┬───────────────┤ VCC (red)    │   or   │ VCC (+)  │
  │          │  [4.7 kΩ]         │              │        │          │
  │  GPIO10  ├───┴───────────────┤ DATA (yellow)│        │ DATA     │
  │  GND     ├───────────────────┤ GND (black)  │        │ GND (−)  │
  └──────────┘                   └──────────────┘        └──────────┘
```

If another temperature sensor is already present, the DS18B20 becomes the **probe** (second temperature: e.g.
water, soil, outdoors on a cable).

### MAX4466 microphone (noise)

```
   ESP32-C3                MAX4466
  ┌──────────┐           ┌──────────┐
  │  3V3     ├───────────┤ VCC      │
  │  GND     ├───────────┤ GND      │
  │  GPIO1   ├───────────┤ OUT      │
  └──────────┘           └──────────┘
```
The level goes from 0 (silence) to 100 (full scale): these are not real decibels, but they work for automations
(e.g. "loud noise at night"). The trimmer on the back of the module sets the sensitivity.

### MiCS-5524 gas sensor (optional)

It is the only sensor that is **not detected by itself** (it only has an analogue output): enable it by removing
the `;` from the `-DMICS_PIN=0` line of `[env:nodo_sensori]` in `platformio.ini` and uploading the firmware again.
USB power only: the heater draws about 30 mA.

```
   ESP32-C3 Super Mini                       MiCS-5524
  ┌───────────────┐                        ┌──────────┐
  │  5V           ├────────────────────────┤ 5V (VCC) │
  │  GND          ├──────────────┬─────────┤ GND      │
  │               │              └─────────┤ EN       │  (EN to GND = heater on)
  │  GPIO0        ├──┬── 100 kΩ ───────────┤ A0 (OUT) │
  └───────────────┘  └── 100 kΩ ── GND     └──────────┘
```
The module's output goes up to 5 V: the divider with two 100 kΩ resistors halves it (the GPIO takes 3.3 V at most).
The reading is the **sensor resistance in kΩ**, like the BME680's "air quality": the higher, the cleaner the air; it
drops with CO, alcohol, solvents, smoke. It is not a concentration in ppm: it is for noticing changes (e.g.
`if (aria("cucina") < 50) avviso(...)`, with the threshold chosen by looking at the chart).
- The first reading comes **3 minutes** after power-on (the heater must warm up); in its first days the sensor
  settles and the values drift slowly.
- The calculation uses the module's load resistor, `MICS_RL` (47 kΩ unless set): when you have the module, check
  the one between the A0 output and GND and set it with `-DMICS_RL=...`.
- If there is also a BME680, "air quality" comes from the BME680.

### Checking what it found

Connect the node to the PC and open the serial monitor (`pio device monitor`): at start-up it prints for example
```
Cerco i sensori...
Sensori: AHT20(0x38) BMP280(0x76) DS18B20
21.4 °C (AHT20)  48.0 % (AHT20)  1016.3 hPa (BMP280)  11.6 °C sonda (DS18B20)
```
("Looking for sensors... Sensors: ..."). On the page, in the device's **Modifica** (edit), the **Sensori** (sensors)
row says which chips it is using. Type `stato` (status) in the serial monitor to read them again.

> Sensors are searched **at power-on**: after adding or removing one, press **RESET**. If none is found at power-on
> (loose contact, slow sensor) it tries again by itself: 3 times at once, then after 1, 5 and 15 minutes (on battery
> at the next 3 wake-ups). The panel sensor does the same. If a sensor that was there stops answering, the history
> says so ("sensore non risponde") and ⚙ → **Diagnosi** has the **Cerca di nuovo i sensori** (search the sensors
> again) button, which searches again without a restart.

### The small box (USB version)

The design is in `case/C3 node/c3_node.scad`; the print files are `c3_node_bottom.3mf` and `c3_node_lid.3mf`
(lid face down). The board warms up, so **the sensors stay outside**: they plug into the sockets coming out of the
lid and stand in the air, away from the C3.

1. Cut a **13 × 25 hole** perfboard and print the template `c3_node_template.pdf` at 100 %: drill the 4 corner holes to
   3 mm (the screws).
2. **Underneath** the perfboard solder two 8-pin female headers for the C3 (squares on the template); the C3 plugs in
   upside down, with the USB-C towards the marked edge.
3. **On top** solder the female headers of the sockets (dots; the big dot is VCC, also marked on the lid with a small
   triangle) and wire them to the C3:

| Socket | Pins (from VCC) | C3 |
|---|---|---|
| I2C × 3 | VCC, GND, SCL, SDA | 3V3, GND, GPIO7, GPIO6 (the three sockets in parallel) |
| 1W | VCC, signal, GND | GPIO10, with a 4.7 kΩ resistor between signal and 3V3 |
| MIC | VCC, signal, GND | GPIO1 |
| PIR | VCC, signal, GND | GPIO3 (PIR or reed: firmware `nodo_pir` / `nodo_contatto`) |

4. Close it with 4 **M3 × 20** self-tapping screws (through lid and perfboard into the posts). The BOOT button is
   pressed with a toothpick through the slot under the box.

A module with its pins in a different order is connected to the socket with 4 female-female Dupont wires.

**Battery version** (`case/C3 node/c3_node_battery.scad`, files `c3_node_battery_bottom.3mf` and
`c3_node_battery_lid.3mf`): the Super Mini sits on its expansion board ("ESP32-C3 Expansion Board"), the flat
LiPo under the board (5 mm) with its plug in the JST. The G-V-S pins of the board stay **exposed** on both sides: the
sensors are connected with female-female Dupont wires. A bridge passes over the C3; the USB-C is reached through the
tunnel in the side. 4 M3 × 12 screws in the corners; for the BOOT button the lid comes off.

## 7. Motion sensor (PIR) and door contact

An ESP32-C3 Super Mini board. The signal goes on **GPIO3** (on battery it wakes the board: GPIO0-5 are needed).

```
   PIR (AM312)                          reed contact (door/window)
  ┌──────────┐     ┌──────────┐        ┌──────────┐
  │ VCC      ├─────┤ 3V3      │        │ GPIO3    ├────┐
  │ OUT      ├─────┤ GPIO3    │        │          │   ═╪═  reed (closes near the magnet)
  │ GND      ├─────┤ GND      │        │ GND      ├────┘
  └──────────┘     └──────────┘        └──────────┘
                    ESP32-C3              ESP32-C3
```
- PIR: 1 = motion. Contact: door closed = magnet near = reed closed; door open = **Aperto** (open).
- The reed needs no resistors: the firmware uses the internal one (also in deep sleep).

## 8. Motor node (stepper)

Drives a small **5 V 28BYJ-48** motor with its **ULN2003** driver board: light curtains or blinds, valves,
feeders, a louvre to aim. An ESP32-C3 Super Mini board, environment `nodo_motore`.

```
   ESP32-C3 Super Mini           ULN2003 driver                28BYJ-48
  ┌───────────────┐            ┌─────────────────┐
  │  GPIO4        ├────────────┤ IN1             │          (white 5-wire
  │  GPIO5        ├────────────┤ IN2       motor ├══════════ plug)
  │  GPIO6        ├────────────┤ IN3             │
  │  GPIO7        ├────────────┤ IN4             │
  │  GND          ├─────┬──────┤ −               │
  └───────────────┘     │  ┌───┤ + (5 V)         │
                        │  │   └─────────────────┘
   5 V power supply  (−)┘  └(+)    (also the board's 5V, if the supply can give ~250 mA more)
```
- At rest the coils are off: the motor does not heat up or draw current (the gearbox holds the position).
- Movement with **constant acceleration**: it starts and stops smoothly, also with ■.

**End-stop switches (optional)**: "normally open" microswitches that close when the mechanism presses them.

```
   ESP32-C3                 closed switch (0 %)           open switch (100 %)
  ┌──────────┐
  │  GPIO3   ├──────────────┐
  │  GPIO10  ├──────────────┼──────────────┐
  │  GND     ├────────┐    ═╪═ (COM / NO)  ═╪═ (COM / NO)
  └──────────┘        └─────┴──────────────┘
```
They are enabled from the page (**⋯ → Taratura → Finecorsa**, calibration → end stops), without reprogramming:
- **Nessuno** (none): software calibration (below).
- **Solo sul chiuso** (closed side only): going to 0 % the motor keeps moving slowly until it touches the switch.
  This way it finds its position again by itself, even after a power cut. The **Trova lo 0 % (finecorsa)** button
  (find 0 %) takes it slowly onto the switch; the travel is then calibrated with **Qui è aperto** (open is here).
- **Chiuso e aperto** (closed and open): as above on 100 % too, and **automatic calibration** is available. The
  motor goes **slowly** to the closed switch, then to the open one, and measures the travel by itself.

In normal use with end stops, the motor runs at the chosen speed until shortly before the end, then **approaches**
the switch slowly. In **Modifica** the **Switch** row shows live whether they are pressed (even when not in use):
press them by hand to check the wiring before enabling them.

**Calibration** (once, from the page: **⋯ → Taratura**):
1. With **−1 giro ◀◀ ◀ ▶ ▶▶ +1 giro** (−1 turn … +1 turn) move the motor to where it should be **closed** →
   **Qui è chiuso (0 %)** (closed is here). The buttons can be pressed several times in a row: the steps add up;
   the travel has no limit.
2. Move it to where it should be **open** → **Qui è aperto (100 %)**. If you moved it "backwards", the direction
   is reversed automatically.
3. Choose the **velocità** (speed); above "Veloce" (fast) the 28BYJ-48 may lose steps under load.
4. With both end stops: check with **◀** that the motor goes towards closed (otherwise **Inverti verso**, reverse
   direction), then **Taratura automatica** (automatic calibration).

**Use**: on the device card, the position in %, the slider (the motor starts when you release it) and **▼ ■ ▲**
(close, stop, open). The node's **BOOT** button: short press = go to the other end (or stop if it is moving). With
Alexa (Italian voice commands in this setup): "Alexa, apri / chiudi Tenda", "Alexa, imposta Tenda al 30 %".

If power is lost while the motor is moving, the position becomes **uncertain** (the card says so): with the closed
end stop it fixes itself at power-on (slowly), otherwise repeat the calibration.

### The box

`case/Motor node/motor_node.scad`, files `motor_node_bottom.3mf` and `motor_node_lid.3mf` (lid face down).
Inside: the C3 on its expansion board with the LiPo underneath (at most about 18 × 34 × 5 mm, or 25 × 31 × 5),
set between 4 corner guides and on 2 pins in its holes, and the ULN2003 module, which rests on 4 printed feet
(no standoffs) and is held down by the lid. Wiring with female-female Dupont wires: GPIO4, 5, 6, 7 → IN1, IN2, IN3,
IN4; V and G of the board → + and − of the module. The motor plug goes in through the **notch** at the top left (hold
it from the side through the cut in the wall); the limit switch wires come out of the knock-out passage. Lid with 4
M3 × 10 self-tapping screws.

## 9. Battery power

`*_batt` environments: the node sleeps (deep sleep), wakes up, measures, sends and goes back to sleep.

```
   LiPo / 18650 battery (3.7 V)
      (+) ──┬────────────────────────▶ 5V pin of the Super Mini (regulator input)
            │
          [1 MΩ]
            ├────────────────────────▶ GPIO4  (battery measurement)
          [1 MΩ]    ┌── 100 nF ──┐
            │       │            │
      (−) ──┴───────┴────────────┴───▶ GND
```
- The page shows the voltage; below **3.4 V** it warns that the battery is low.
- **Remove the red power LED** of the Super Mini: on its own it draws ~1 mA (it drains the battery in a few weeks).
- Sensors: one reading per minute, sent if something changed and in any case every 5 minutes. Offline after 16
  minutes of silence.
- **Forgetting the pairing**: press **RESET 5 times in a row**, as on every device (chapter 11, "Reset").

## 10. Camera

ESP32-S3-CAM N16R8, environment `camera_s3`. USB power is enough (the camera and microSD pins are already on the
board). It joins the WiFi like the ESP rete: the first time it turns on the **`ESP-NOW-Home-Cam`** network
to choose the home WiFi, with a password of its own printed on the serial monitor at every start (write it on a
label). Once it is connected, the password is also at the bottom of the camera's settings page.

**Address and QR label**: every camera (and the doorbell) has a fixed name with the last 4 digits of its MAC, for example
`http://esp-now-home-cam-a1b2.local`, which stays the same even if the router changes its IP. In ⚙ → **General** →
*Address* you can add a **name of your choice** (*garden* → `http://garden.local`; it can also be typed together with
the WiFi, the first time) and open the **label** to print: one QR joins the phone to the configuration network, the other
opens the camera. The label can also be made before giving the camera a WiFi: join `ESP-NOW-Home-Cam` and open
`http://192.168.4.1/etichetta`. On Android, `.local` names depend on the version.
Not every browser opens them: the IP address always works. The page where you choose the WiFi **shows it at the end**, with
a button to copy it; if the password is wrong or the network is not found it says so and nothing changes. To prepare a
camera for another home, use **Save anyway**.

**Factory settings** (cameras and doorbell; the same gesture on every device, chapter 11): press **RST 5 times in a row**, about every 2 seconds (unplugging and
plugging the power works too). At every press the camera gives a faint blink, the same as at every power-on; at the fifth
it blinks 6 times, deletes its settings and turns its configuration network on again. Or from its page: ⚙ → **General** →
*Factory settings* → **Restore**. WiFi, name of your choice, pairing, image, periodic photos and motion settings are
deleted; the firmware, the photos on the microSD and the configuration network password stay, so the label is still valid.
If it was paired with the ESP rete, remove it from the page and add it again.

**A camera used on its own** (without the ESP rete, for example given as a present): the [Device finder](../finder/README.md)
program for Windows, Mac and Linux finds it on the home network and opens its page, with no IP address to look up. It also
finds the doorbell, 3D printer, panels and ESP rete. Until it is paired the camera has no key: anyone on the same WiFi can
see it.

Then it is added like the other devices (chapter 11). On the page: preview, **diretta** (live view), flash (white
LED) and **Archivio e impostazioni** (archive and settings: snapshots saved on the microSD, interval, motion
detection with the area to watch, image **Adjustments**). The camera page keeps the live view and the archive; the ⚙
button opens the settings split into **General**, **Adjustments** and **Motion**, as on the ESP rete page. In Adjustments: flipped and mirrored (mounted upside down:
both), brightness, contrast, colours, sharpness, effects, white balance, exposure and gain (automatic or manual) and a
few advanced corrections, with a preview next to them. Which ones are there depends on the sensor (OV3660, OV2640...).
They apply at once and survive a restart; **Default values** goes back to the sensor's own.

**microSD status**, in the camera's information (web page: ⋯ → *Modifica*; HMI panel: long press on the camera) and
on the camera page (⚙ → **General** → *microSD*): card type, how full it is (bar and %), used and
free space, how many days of photos are in the archive and since when, size of the log. When less than 10 % is
free the camera deletes the oldest days by itself (the bar turns red there). The camera sends it to the ESP rete every minute.

**Deleting recordings** (camera page → ⚙ → **General** → *Delete data*), as in web browsers: choose the **time range**
(*last hour*, *today*, *last week*, *all time*) and what to delete (**photos and motion bursts**, **camera log**), then
**Delete** and tap again to confirm. Files are removed from the camera's microSD and cannot be recovered; with many
photos it takes a while (the page shows how many are gone) and meanwhile no new photo is saved. All periods except
*all time* need the camera's clock (NTP).

**In Home Assistant**: add the *MJPEG IP Camera* integration with *MJPEG URL*
`http://<camera IP>:81/stream?k=<key>` and *Still image URL* `http://<camera IP>/foto.jpg?k=<key>` (no user or
password, SSL check off). The key is in the **Archivio e impostazioni** link of the camera window (the text after
`k=`, 32 characters); it changes if the camera is paired again. Reserve the camera's IP in the router. Only one live
view at a time: while Home Assistant shows it, the page falls back to snapshots. With MQTT on, the camera also appears
by itself as a motion sensor.

**Cameras of other systems** (for example ESPHome cameras already used by Home Assistant): *Settings → Connections → Cameras of other
systems → Add camera*, with name, room, snapshot address and, if there is one, live view address. With ESPHome's
`esp32_camera_web_server` they are usually `http://<camera IP>:8081/` (snapshot) and `http://<camera IP>:8080/` (stream).
Nothing changes on the camera. You get the preview and the live view, not the flash, the archive or the motion
detection. At most 8; they do not count among the devices. The images are read by the browser, only while the page is
open. If the live view does not start within 10 seconds (often someone else is watching it), the page goes back to
snapshots. These cameras often have no password: never open their ports on the router.

**Diagnostics**: with the microSD the camera keeps a log of its messages (`/log.txt` on the card, with date and time,
2 MB at most), useful if it has stopped answering: `http://<camera IP>/api/log?sd=1&k=<key>` or by reading the card
on the PC. If it loses the home WiFi for more than 15 minutes it restarts by itself. The settings (WiFi, pairing,
resolution, motion) have a backup copy in the internal memory: if they get corrupted, the camera restores them by
itself at start-up.

**Doorbell** (environment `citofono`: the same camera with the ES8388 audio board and the K2 button): when someone
rings, every open page, every HMI panel and the Telegram chats are told (page: ding-dong, window with the live view;
panels: the doorbell's photo). The **first device that takes the call** keeps it and the others close their window
with "Ha risposto ..." (answered by ...). On the page any tap inside the window takes it (live view, listen, talk,
flash, the image); closing it with × does not, so it keeps ringing elsewhere. On the panel with its own firmware: a
tap on the photo or **Rispondi**; on the ESPHome panels and on the Xiaozhi ball: listening / answering. A call can be
taken up to 3 minutes after the ring.
In the camera window of the page, **Ascolta** (listen) plays the doorbell's microphone and **Parla** (talk) sends your
voice: one tap opens the microphone, another closes it, and you can talk and listen together (the doorbell removes the
echo of its own speaker). Browsers give the microphone only to HTTPS pages: from a PC, Chrome can be told to trust the
ESP rete's address (`chrome://flags` → *Insecure origins treated as secure*); from a phone, listening works, talking
does not yet. The doorbell's board is fixed (pins in chapter 19): it is uploaded like the camera, the first time over
USB from the COM socket (hold BOOT, press RST).

## 11. Adding a device

1. On the page press **+** (**Aggiungi dispositivo**, add device): the search stays open for **60 seconds**.
2. Power the new device (or, if it was already paired, press its **RST** button **5 times in a row**). A node just
   loaded **with the USB cable** shows up by itself, even if it was paired: the ESP rete recognises it and keeps its
   name, room and the choices made on the page (Alexa, MQTT, confirmation, thermostat sensor, route). An update
   over the radio does not make it lose the pairing. A mains-powered node already paired elsewhere (for example tested by whoever prepared it) also shows up by itself if its radio does not answer
   **within 30 seconds** of power-on, and likewise if its radio stays silent for 10 minutes. It stays paired to the old
   radio until another ESP rete accepts it. Not battery nodes: for those press RST 5 times.
3. It appears in the list with its type and signal: press **Aggiungi ›** (add), choose a **name** and a **room**.
4. Done: from now on its messages are encrypted with a key of its own.

Devices switched on outside the 60 seconds are ignored (nobody can add themselves).

**Removing**: **⋯** on the device → **Rimuovi dispositivo** (remove device; tap twice to confirm).
A battery node must then be reset by hand (RST 5 times) before it can be paired again.

**Reset: the same on every device.** Press **RST 5 times in a row**, about every 2 seconds (each press within 5 s
of the previous start). Unplugging and plugging the power 5 times works too: that is the way for the ESP-01S, which
has no buttons. Restarts after an update, a crash or a voltage drop do not count. **Press, wait for the flash, press again**: at
each counted press the device's LED gives as many flashes as the presses so far (blue LED of the C3 Super Mini and
of the ESP-01S relay, RGB LED of the ESP rete, camera flash), at the fifth 3 long flashes. What it does depends on
the device:

| Device | RST 5 times |
|---|---|
| Nodes (relay, motor, thermostat, sensors, PIR, contact, ESP-01S) | forget the pairing: the node sends HELLOs again, ready for **Aggiungi** |
| Cameras, doorbell, 3D printer | factory settings: WiFi, name, pairing, settings (chapter 10) |
| C++ panel | factory settings: WiFi, PIN and preferences; it starts again from the WiFi screen and needs no new pairing |
| ESP rete | **only the PIN** goes back to `1234` (chapter 4): nothing else is lost |
| Radio | nothing: it has no settings of its own |

**Thick walls and several floors (mesh network)**: mains-powered nodes (relay, motor, thermostat, USB sensors, ESP-01S)
also act as **repeaters**. There is nothing to set: if a device cannot reach the radio, the message goes through
another mains node that hears both (one hop at most), for pairing and updates too. Encryption stays between radio and
device: the repeater forwards without being able to read. In **Modifica** (edit; and in the panel's detail page):
- **Collegamento radio** (radio link): *direct* or *through* which node it goes now, and the percentage of messages
  delivered in the last exchanges (below 90 % the link is weak: move the radio closer or put a mains node half-way).
- **Strada verso la radio** (path to the radio): *Automatic* (recommended), *Direct* or *Through* a node you choose. If
  the chosen path does not answer, the message still tries all the others.
- **Fa da ripetitore per gli altri** (acts as a repeater): on by default; switch it off for a node you do not want
  busy with other devices' messages.

It needs the 2026-12 firmware (version 3) on the radio, the ESP rete and all the nodes involved; battery nodes go
through repeaters but do not repeat (they sleep). A node with the old firmware works as before, direct only.

**How many**: up to **60 devices** in all. Of these, at most **8 WiFi devices** (cameras, doorbell, HMI panels) connected
together. At most **12 connections** open at once to the ESP rete (pages, phones, panels, cameras). A node with several
relays or sensors counts as one.

## 12. The web page and the phone app

- Address: **`http://esp-now-home.local`** or the IP of the ESP rete. You log in with the PIN; the browser
  remembers it.
- **Health warnings** at the top of the page, in plain words and with what to do: a device that receives less than
  70 % of its messages (too far from the radio: move it closer, or put a mains-powered node half way, it repeats by
  itself) or with a weak WiFi signal, an ESP rete with little free memory, the ESP rete's microSD almost full. The
  panel with its own firmware shows the same warnings as an orange strip on the home.
- **Confirmation**: for an important relay (for example the main contactor), **⋯** → **Chiedi conferma prima di
  accendere o spegnere** (ask for confirmation before switching on or off): the first tap asks, the command is sent only
  if you tap again within 4 seconds. It applies to the page and to the panels with their own firmware, not to
  automations, Alexa, Telegram and MQTT.
- **Single card**: several devices (relays, sensors, contacts, motion) in one card, for example the many Home
  Assistant entities of a single appliance: **⋯** on one of them → **Unisci in una scheda sola…** (combine into a
  single card). The other entities of the same appliance are already proposed; each has a label, a position and
  **In vista** (in view): the others appear with **Mostra altri** (show more), or by themselves if they raise an
  alarm. Names, automations and history do not change; **⋯** on the card edits it or ungroups it. On the HMI panel
  with its own firmware it is a tile: a tap opens it.
- **Order**: the **⇅** button next to a room's name moves its devices with ▲ ▼; from there, **Ordine delle stanze**
  (order of the rooms) moves the rooms. The ESP rete keeps the order, so the HMI panel with its own firmware shows
  the same one, and on the panel you change it in *Impostazioni → Schermo → Riordina* (arrows = rooms, tap a room =
  its devices); what you have not ordered stays in alphabetical order, at the end ("Senza stanza", no room, always
  last).
- At the top, the **weather**: now and the next 3 days (high, low, chance of rain from 30 %). The forecast comes
  from [Open-Meteo](https://open-meteo.com) (free, no account), downloaded by the ESP rete every hour for the location
  chosen in *Settings → General → Home*: without a location the strip does not show. From the console: `meteo`
  (`meteo aggiorna` to download it at once). The icon of each day is the typical weather: rain or snow only when at
  least 1 mm is expected with a probability of at least 40 %, otherwise sun or clouds from the average cloud cover
  (morning fog does not turn the whole day into fog). **Tap** the weather now or a day for its **detail**: high and
  low, rain (chance and millimetres), wind, UV index, sunrise and sunset, and 12 hours, one every 2 (today from now on).
  In *Impostazioni → Generali → Meteo* two extras, off by default: **air quality and pollen** (European index from
  Open-Meteo: a coloured dot, from green "good" to purple "extremely poor", and dust and pollen in today's detail) and
  yellow, orange and red **weather warnings** for the chosen region (MeteoAlarm), read every 3 hours: the weather icon
  takes the warning's colour and below it shows from when to when it applies.
- **Calendars** (for the Calendar page of the HMI panels): *Settings → Connections → Calendars → Add calendar*, with
  name and colour, then **an iCal link** (iCloud: in the Calendar app, share the calendar and turn on *Public
  Calendar*, then copy the `webcal://…` link; Google: *Calendar settings → Secret address in iCal format*) **or an .ics
  file** (256 KB at most, for example an exported calendar). 6 at most. The ESP rete reads them again every 15 minutes
  (at once with *Refresh now*) and keeps in memory only the month's events (80 at most); under each calendar you see
  how many events it found or the error. Repeating events, exceptions and cancelled events are understood. The flash
  memory is written only when you change the calendars or upload a file; the files stay when the page is updated.
  From the console: `calendario` (`calendario aggiorna`). On the home page, under the weather, a strip shows today's
  events and those of the next days; tap it for the month, with a dot on the days with events (tap a day to see them). On a computer the month is always
  visible beside the events, and on a wide screen weather and calendar move to a column on the right.
- Devices are grouped by **room**; **⋯** on each opens name, room, details (and calibration for motors).
  - **Relay**: tap the switch. **Sensors**: temperature and humidity in large type, the other measurements below.
  - **Motor**: position in %, slider (starts when you release it), **▼ ■ ▲** = close, stop, open.
  - **Thermostat**: temperature of its sensor, set point with **− / +**, **Spento / Auto / Acceso** (off, automatic,
    always on); sensor, function and hysteresis in **⋯** (chapter 5).
  - **Camera**: preview; tap it for the live view and the archive.
- **📈** on a sensor (or battery) card: the **history** of its measurements, as charts over 24 hours, 7 days, 30 days
  or a year (move the finger or the mouse over a chart to read the values; over 30 days and a year the shaded band
  is the minimum–maximum range). **Esporta CSV** (export CSV) downloads the data shown. Only with the microSD
  (chapter 4).
- **↺** at the top (only with the microSD): the **event history**, month by month, with a filter (warnings, online
  and offline, motion and contacts) and the CSV export. New events appear while the window is open. At the bottom,
  as in web browsers, events can be deleted: choose *Ultima ora* (last hour), *Oggi* (today), *Ultima settimana* (last
  week) or *Da sempre* (all time), **Cancella** (delete) and tap again to confirm. Only events are deleted; the
  measurements stay.
- **</>** at the top: the automations. **⚙**: settings, in four groups: **Generali** (General: language, theme,
  home, PIN, log out), **Rete** (Network: WiFi), **Collegamenti** (Connections: Alexa, MQTT, Telegram, Home Assistant, calendars,
  cameras of other systems),
  **Sistema** (System: fan, history, firmware update). To change WiFi: *Rete → Cambia rete* (Network → Change network).
  While the settings are open, their data (temperature, fan, signal, time...) is refreshed every 5 seconds.
- **Language**: *Impostazioni → Generali → Lingua* (Settings → General → Language) → Italiano or English. It applies to the browser where
  you choose it (each one can have its own); by default it follows the browser's language. The messages from the
  ESP rete are translated too. The camera page, opened from "Archive and settings", takes the same language (and has
  its own choice in *Settings*). The HMI panel and the serial console stay in Italian.
- **Theme**: *Impostazioni → Generali → Tema* (Settings → General → Theme) → Automatic (light or dark like the
  device), Light or Dark. Like the language, it applies to the browser where you choose it.
- **Layout**: right below, *Che cosa sta al centro della pagina* (what sits in the middle) → Casa (the rooms, as
  always), **Una stanza alla volta** (one room at a time: the rooms as tabs, on the left or at the top on a phone, with
  the temperature; only the chosen one is shown), **Calendario** (the big month with the events written in the days; the day you tap shows in the agenda
  beside it) or **Energia** (power right now, adding up the devices that measure it, today's and this month's kWh from
  the microSD history, today's consumption hour by hour and what is using power now). The rooms stay below. It applies
  to the browser where you choose it: the kitchen tablet on the calendar, the PC on energy. In the other layouts, if
  some device measures power, a summary sits below the calendar: now, today, the month and the top three consumers.
- **Energia** (same page, shown when some device measures power; it applies to the whole home, not just the
  browser): *Misura di tutta la casa* (measures the whole home) → the device on the main meter (for example the main
  contactor). Then power and kWh are its own and the other devices, which go through it, are shown but not added up;
  without it the devices are added up. A device inside a group takes the group's name. Today's and the month's kWh
  come from the device's **energy counter** when it has one (Tuya plugs and contactors with metering: the ESP rete adds
  up the Wh they send), otherwise they are an estimate from the power saved in the history. The counter starts with this
  version: the all-time total shown by the Tuya app stays in its cloud. Below, untick those you don't want in the summary.
  **Also show the cost in euro** with the price per kWh from the bill (all included): the cost appears next to the kWh.
- **Riquadri** (tiles): Arrotondati (rounded, the default), **Squadrati** (square corners, more devices on screen) or
  **Grandi** (large: one grid without headings, the room written at the top of each tile, large text and buttons, for a
  wall-mounted tablet you touch and read from afar).
  They work with every layout and with the light or dark theme; they too apply to the browser where you choose them.
- The **dot** next to "Casa" (home) is green while the page is connected to the ESP rete and **blinks** at every
  message (at least every 5 seconds). If it stops blinking the connection is lost: the page reconnects by itself.

**As an app on the phone** (icon on the Home screen, opens full screen):
The same instructions, with the right address already filled in, are on the page: **📱** button at the top.
- **iPhone**: open the **IP** address in Safari → *Share* → *Add to Home Screen*.
- **Android**: in Chrome, menu ⋮ → *Add to Home screen*. For full screen, once only:
  `chrome://flags` → *Insecure origins treated as secure* → type `http://<ESP rete IP>` → *Enabled*
  → restart Chrome → menu ⋮ → *Install app*.

Use the **IP** and not `esp-now-home.local`: that way the app also works away from home (chapter 16).

## 13. The HMI panel

Two ways: an **ESPHome** panel (with Home Assistant) gets the `espnow_home` component, described first; or the
Guition panel runs **its own firmware** and needs only the ESP rete ("The panel with its own firmware", below).

ESPHome touch panels (for example a Guition ESP32-S3 480×480 with LVGL) connect to the ESP rete through the
component in [`hmi/`](../hmi): they show the devices in **slots** and can add new ones from the display.

The package is designed for panels built with *esphome-modular-lvgl-buttons* (it needs `hmi_slots.h` and the
`main_config_page` page); in other ESPHome projects the `espnow_home` component can be used on its own.

**Installation** (in Home Assistant, folder `/config/esphome/`):
1. Copy `hmi/components/espnow_home/` among the external components of the panel project, and `hmi/pages/`,
   `hmi/buttons/`, `hmi/custom_components/` to their places.
2. In the panel file include the `pages/espnow_home.yaml` package with the variables:
   ```yaml
   packages:
     espnow_home: !include
       file: pages/espnow_home.yaml
       vars:
         enh_host: esp-now-home.local     # or the IP of the ESP rete
         enh_pin: !secret espnow_home_pin
         enh_room: Sala                   # room of the devices added from this panel
   ```
3. In `secrets.yaml`: `espnow_home_pin: "1234"` (the page PIN, in quotes). Compile and upload from ESPHome.

**Use**:
- Long press on a slot → choose a device: the ESP-NOW Home ones are named **"ESP · name"**.
- **Relay**: tap = on/off. **Sensors**: one slot per measurement (temperature, humidity, pressure, light, CO₂, ...).
- **Motor**: the slot shows the position under the icon ("apre 35 %", opening 35 %); a tap takes it to the other
  end, or stops it if it is moving. There is also a "posizione" (position) sensor slot.
- **Thermostat**: switch slot (on = automatic, off = off) with the temperature under the icon ("scalda 20.4°" while
  heating, otherwise temperature > set point); a "temperatura" sensor slot shows its sensor's temperature.
- **Cameras**: tap = image.
- **Doorbell**: when someone rings, the panel wakes up and shows the doorbell's camera full screen ("Suonano · name");
  it closes with a tap on the image or *Chiudi*, by itself after 60 seconds (`enh_ring_timeout`; a camera opened from
  the slots after 120, `enh_cam_timeout`). For a panel that should not open it: `enh_ring: "false"` among the
  variables.
- **Answering from the panel** (optional, package `pages/espnow_home_audio.yaml`): the doorbell's live view shows
  *Ascolta* (listen) and *Tieni per parlare* (hold to talk); you talk in turns: while the button is held the panel's
  speaker is silent. The panel **without relays** already has the amplifier (NS4168) with a "Speak" connector: a
  4-8 ohm speaker is enough. The microphone (INMP441) must be added with some soldering. Wiring and pins at the top
  of the file; the version with relays has no audio on board.
- **Xiaozhi Ball** (ESPHome voice assistant ball): with `pages/espnow_home_ball.yaml` it becomes an intercom. When
  someone rings it plays the ding-dong and shows the doorbell's photo (every 10 s); tap = answer / hang up, hold =
  talk (in turns). The voice assistant stays. The hooks needed in the ball's file are listed at the top of the
  package.
- **Config → Aggiungi** (add): search for and pair a new device from the panel.
- Optional: `enh_relay` exposes the panel's own relay as an ESP-NOW Home device.

### The panel with its own firmware (without Home Assistant)

The same Guition ESP32-S3-4848S040 panel can run a firmware of this project instead of ESPHome (environment `hmi`,
folder [`src/hmi/`](../src/hmi)): it needs only the ESP rete, not Home Assistant.

**First upload** (with the USB cable; it replaces ESPHome on that panel). Optional but advised, a copy of the old
flash to go back: `esptool.py --port /dev/ttyUSB0 read-flash 0 0x1000000 backup.bin` (put it back with
`write-flash 0 backup.bin`). Then `pio run -e hmi -t upload`. From then on over WiFi:
`pio run -e hmi -t ota --upload-port <panel IP>` (the page PIN saved in the panel is asked). During an update the
panel shows the percentage while it receives the file, then writes "Installo..." and turns the screen off for a few
seconds: it is normal.

**First start**: the panel shows two QR codes. With the phone, the first joins the panel's own network
(`ESP-NOW-Home-Pannello-XXXX`), the second opens its configuration page: choose the home WiFi, type its password
and the **page PIN**, **Salva** (save). The panel connects and goes to its home by itself. Without a phone,
**Configura qui sul pannello** (configure here on the panel) opens the WiFi screen (password with the keyboard),
then the settings ask for the page PIN; the ESP rete is found by itself (`esp-now-home.local`, or type its IP).
The panel's network turns on again by itself when the PIN is wrong or the WiFi is missing for 2 minutes, and
*Impostazioni → Rete → Configura dal telefono* shows the QR codes again. *Impostazioni → Sistema → Questo pannello →
Etichetta del pannello* shows the label's two QR codes (the panel's network, the panel's address); *Stampa
l'etichetta* shows the QR code of the label page to print from the phone.

**Screens**: the panel does almost everything the web page does; only writing automations and configuring the
integrations (MQTT broker, calendars, cameras of other systems) stay on the page.
- **Home**: clock, weather (tap = today's detail, with the other days and the hours), today's and tomorrow's events (tap = the month), then the devices by room. **Tap** = the
  command (relay on/off, thermostat auto/off, curtain to the other end); the new state shows at once. A camera: tap =
  its live view (several photos per second; if someone else is already watching it, photos one after another).
  Sensors, contacts and PIRs do nothing on a tap.
- **Long press** on any device = its **detail page**: commands (relay channels, thermostat set point and mode, curtain
  slider and ▼ ■ ▲), measurements, name and room, "after a power cut", visible on Alexa / MQTT (only when that
  integration is on), thermostat sensor, heating/cooling and hysteresis, curtain calibration (with the PIN),
  path to the radio and "acts as a repeater" (mesh network, chapter 11), information (type, signal, link, battery,
  MAC) and **Rimuovi** (with the PIN, then a second tap to confirm).
- **History** (with the microSD in the ESP rete, chapter 4, "History on microSD"): on the detail page **Grafici** (24 hours,
  7 days, 30 days with the min-max band, year; a finger on the chart shows value and time) and **Eventi** of that
  device; the clock-with-arrow icon at the top of the home opens the events of the whole house, month by month,
  filterable (Avvisi, Rete, Movimento). New ones appear by themselves.
- **+** at the top (next to the cog) = **Aggiungi dispositivo**: with the PIN the ESP rete listens for 60 s, the
  devices found appear with type and signal; tap one, give it a name and a room.
- **Rest**: after the chosen time without touches: big clock, home and outdoor temperature, weather and, bottom left,
  the events of today not yet ended (or of tomorrow), three rows at most. Above the logo you can put **a piece of
  information of your choice**: a sensor, a device's state, the UPS battery or the **3D print** (percentage and time
  left; shown only while printing). From the screens meant for reading (detail, print, charts, events, calendar,
  weather) the rest screen comes after at least 5 minutes; from the settings never. The touch stays active: one touch anywhere wakes it, and that
  touch presses nothing on the home; a touch on one of the weather days wakes it straight onto that day's detail.
- **Settings** (cog), in groups like the page, each with a summary under its name:
  **Schermo** (brightness, rest brightness and delay, orientation 0°/90°/180°/270° of screen and touch together: the new one must be confirmed with the button in the middle within 12 s, otherwise it goes back; temperatures of the rest screen: "Dentro casa" with the house-and-thermometer icon and "Fuori" with the sun-and-thermometer icon, each with its humidity when the sensor has it; "Sopra il logo" = the information above the logo; order of rooms and devices) ·
  **Generali** (home position read-only; **change the ESP rete PIN**: current PIN, new PIN twice: it changes for the page
  and every panel) · **Rete** (the panel's WiFi; address of the ESP rete and the PIN the panel uses to enter: here the
  panel *learns* the PIN, it does not change it) · **Collegamenti** (Alexa and MQTT on/off with the PIN, "Collega un
  Echo", authorised Echos with "Dimentica"; MQTT must first be configured on the page) · **Sistema** (enclosure fan
  mode and thresholds, ESP rete state, microSD, this panel).

**The panel's temperature sensor** (AHT10 on GPIO43/44, as in the Home Assistant panels): read every 30 s, −2 °C of
correction (the panel warms it). It is the home temperature of the rest screen. To have it on the web page, in the
history and in the automations, pair the panel like any device: **Aggiungi dispositivo** on the page, it appears as
"Sensori" (WiFi), confirm with name and room. Note: GPIO43/44 are also the serial port: when the sensor answers the
serial stops after the start-up messages (`-DSENSORE_PANNELLO=0` to keep it while testing).

**Doorbell**: when someone rings the panel wakes up with the doorbell's photo and a **Rispondi** (answer) button,
then **Riaggancia** (hang up); without a microphone you only listen. The panel without relays has the NS4168 amplifier ("Speak" connector, 4-8 ohm
speaker). With an INMP441 microphone (SCK/WS on the amplifier's BCLK/LRCLK, SD on GPIO41, L/R to GND; build with
`-DAUDIO_PIN_MIC=41`) you listen and talk at the same time: the panel
removes the echo of its own speaker. A call lasts 3 minutes at most. On the panel **with relays** pins 1, 2, 40 drive
the relays: do not use the audio there.

**Pair the phone** (iPhone notifications, like a smartwatch): *Settings → Rete → Abbina il telefono* (the panel
restarts; it can also be switched from the web page, *Impostazioni → Collegamenti → Bluetooth dei pannelli*). Then on the iPhone: *Settings → Bluetooth*, tap the name the panel shows ("ESP-NOW Home XXXX"), **Pair**
and allow notifications. Each notification appears at the top of the panel: messages (WhatsApp, SMS…) with
**Cancella** (clear, on the phone too) and **Nascondi** (hide, here only); calls with **Rispondi** / **Rifiuta**
(answer / decline), then **Riaggancia** (hang up). The voice stays on the iPhone: the panel only has Bluetooth Low
Energy, not the headset kind. Only one panel pairs with the phone and acts as the bridge: notifications also reach the
other panels and the web page, and their buttons go back to the phone through the bridge. Pick a bridge close to where
the phone usually is (Bluetooth range, about ten metres). The Bluetooth symbol next to the battery (or top right on
the idle screen) is blue with the phone connected, grey while waiting for it; the same symbol shows on the web page
next to the battery (crossed out when the phone is not connected: tap it to see for how long and how to reconnect). Replying with text is not possible:
Apple allows it only to the Apple Watch. With Bluetooth on the panel draws in shorter strips (more memory left for
WiFi). If after a restart WiFi does not connect although the network is visible, the panel restarts once without
Bluetooth and turns it back on by itself as soon as WiFi is fine; a router that is off or still starting does not count.

## 14. Automations

### Rules (with the menus, no code)

**</>** → **Regole** (rules) → **+ Nuova regola** (new rule). A rule is "**when** something happens, **then** do
something":
- **When**: a device changes state (opens, closes, switches on or off, detects motion, stops answering...), a
  measurement goes above or below a value (temperature, humidity, light, power...), at a set time, or at sunrise or
  sunset (with minutes before or after). For states and measurements you can ask "for at least N minutes in a row"
  (for example: door open for 10 minutes).
- **Which days** and **only if**: it is dark, it is daytime, or between two times.
- **Then** (up to 4 actions): switch on, off or toggle a relay, switch on for N minutes, send a warning (page, panels,
  history, Telegram), move a curtain, set a thermostat.

A rule fires once, at the moment its "when" becomes true. In the list: on/off box, the rule in one sentence, the last
time it fired, **Prova adesso** (try now: runs the actions at once), **Modifica** (edit) and **In codice** (to code:
writes the same rule in C in the code below, as a function `regola_N()`, and removes it from the list; from then on
you change it as code). Rules follow the same pause as the code and are kept in the backup copy and during updates.

### Code (for more complicated cases)

They are written in a simplified C directly from the page (**</>**), then **Verifica** (check) and **Salva e
attiva** (save and enable). They run on the ESP rete 10 times per second. With the microSD, every saved version is
also copied to the card (chapter 4, "History on microSD"). Devices are referred to **by their
name**. The function names are Italian; the table below translates them.

Their state is shown in *Settings → General → Automations*: there (or in the **</>** editor) **Pause** stops all
automations, including those written in `automazioni.cpp`, until you press **Resume** (the pause survives a restart;
the page shows the notice "Automations paused" at the top). An `accendi_per()` already running still switches off on
time.

```c
// Corridor: on motion, if it is dark, light on for 3 minutes
if (quando(movimento("PIR corridoio")) && buio(0))
  accendi_per("Luce corridoio", 180);

// Garden lights: from sunset to 23:30
if (quando(dopo_tramonto(0))) accendi("Luci giardino");
if (alle(23, 30)) spegni("Luci giardino");

// Door open at night: warning on the page
if (quando(aperto("Porta ingresso")) && tra(23, 0, 6, 0))
  avviso("Porta aperta alle %02d:%02d", ora(), minuto());

// Humid bathroom: extractor fan
if (umidita("Clima bagno") > 70) accendi("Aspiratore");
if (umidita("Clima bagno") < 60) spegni("Aspiratore");

// Curtain: half open in the morning, closed at sunset
if (alle(8, 0)) muovi("Tenda soggiorno", 50);
if (quando(dopo_tramonto(0))) muovi("Tenda soggiorno", 0);

// Stale air (SCD40 sensor): warning
if (quando(co2("Clima soggiorno") > 1200)) avviso("Apri le finestre: CO2 alta");
```

| Function | What it does |
|---|---|
| `temperatura(n)` `umidita(n)` `pressione(n)` `luce(n)` `co2(n)` `rumore(n)` `temperatura_sonda(n)` `batteria(n)` | readings: temperature, humidity, pressure, light, CO₂, noise, probe temperature, battery (if the value is missing, `isnan(value)` is true) |
| `acceso(n)` `spento(n)` `aperto(n)` `chiuso(n)` `movimento(n)` `online(n)` | true/false: on, off, open, closed, motion, online |
| `accendi(n)` `spegni(n)` `commuta(n)` `accendi_per(n, secondi)` | commands: switch on, off, toggle, on for N seconds (the channel is an optional second number: `accendi("Luci", 1)`) |
| `muovi(n, pct)` `ferma(n)` `posizione(n)` `in_movimento(n)` | stepper motor: move, stop, position (0-100 %), moving |
| `imposta_soglia(n, gradi)` `soglia(n)` | thermostat: change / read the set point (e.g. 18 °C at night). `accendi`/`spegni` = automatic/off, `acceso` = relay on now |
| `stampa_in_corso(n)` `stampa_percentuale(n)` `stampa_manca(n)` | 3D printer over USB (`stampante/`, in progress): printing (also paused), % done, minutes left |
| `avviso("text", ...)` | message on the page (like `printf`) |
| `ora()` `minuto()` `giorno_settimana()` `alle(h, m)` `tra(h1, m1, h2, m2)` | time: hour, minute, weekday, at h:m, between two times |
| `buio(min)` `giorno(min)` `dopo_alba(min)` `dopo_tramonto(min)` | sun: dark, daylight, after sunrise, after sunset (needs the location in **Impostazioni → Generali → Casa**) |
| `quando(condition)` | true **once**, when the condition becomes true |
| `ogni(secondi)` `cambiato(valore)` | repeat every N seconds / notice changes |

The full list is in the editor's **aiuto** (help). An error shows the line; if an automation crashes the board three
times in a row, the automations disable themselves (warning on the page) until you fix them.

## 15. Alexa, MQTT, Telegram, Home Assistant, Tuya and Shelly

### Alexa

Alexa sees relays, motors and thermostats as **lights** (for a motor, the brightness is the position; a thermostat
turns on = automatic, off = off), without skills and without the cloud.

The ESP rete presents itself to Alexa as a Philips Hue bridge, and a Hue bridge can only describe **lights**: so
Alexa gets only what can be controlled like a light.

| Device | On Alexa | What you can say |
|---|---|---|
| Relay (each channel; also a panel's relay and Home Assistant switches) | yes, light | "turn on / off Living room light" |
| Motor (curtains, shutters, valves) | yes, dimmable light | "open / close Curtain", "set Curtain to 30 %" |
| Thermostat | yes, light | "turn on Thermostat" = automatic, "turn off" = off (not the set point) |
| Sensors (temperature, humidity, pressure, light, CO₂...) | **no** | — |
| PIR, door/window contacts | **no** | — |
| Cameras, doorbell | **no** | — |

To get the sensors on Alexa too: turn on **MQTT** (below), so every device appears in Home Assistant, and bring
them to Alexa from Home Assistant (Nabu Casa or Home Assistant's Alexa skill). Lights, curtains and thermostats can
stay on the Hue emulation, which works without internet.
1. **Impostazioni → Collegamenti → Alexa**: enable it, then **Collega un Echo** (link an Echo; the window stays open 5 minutes).
2. In the Alexa app: *Devices → + → Add Device → Light → Other → Discover devices*.
3. "Alexa, turn on Living room light". A relay is hidden from Alexa in **Modifica → Visibile su Alexa** (visible on
   Alexa).

**Amazon account: lists, announcements, timers and alarms** (optional). In the same section, **Collega le liste di
Alexa** (connect the Alexa lists): you sign in to Amazon once, in your own browser (the password stays with Amazon),
and paste the address of the final page. It is an **unofficial** access, the same Home Assistant uses: if Amazon
changes something it may stop working. The ESP rete uses it slowly, one request at a time, and keeps the access to
itself.
- **Lists** (Shopping, To-do): on the page and on the panels, add, tick and remove items. Until Amazon confirms, the
  item shows the waiting symbol; if it fails, the ESP rete retries by itself.
- **Announcements**: automations make the Echos speak (action *Fai un annuncio sugli Echo*, `annuncia()` in code), on
  all of them or only the chosen ones; **Prova** (test) sends one at once.
- **Timers and alarms**: the Echos' active ones (timers, and alarms and reminders in the next 24 hours) appear on the
  page and on the panels, only when there are some.

### MQTT (Home Assistant, Node-RED, openHAB…)

Optional and **off by default**: while it is off the ESP rete opens no connection. It needs an MQTT **broker** on the
home network (in Home Assistant: the *Mosquitto broker* add-on, then the *MQTT* integration).
1. **Impostazioni → Collegamenti → MQTT**: tick **Usa MQTT** (use MQTT), then write the **Broker** address (e.g. the IP of Home
   Assistant), **Porta** (port, usually 1883), **Utente** and **Password** (user and password of the broker; in Home
   Assistant, a user created for this) → **Salva** (save). The **Stato** (status) line says **collegato** (connected),
   or why it is not.
2. With **Discovery di Home Assistant** ticked, the devices show up in Home Assistant by themselves (*Settings →
   Devices & services → MQTT*), with the name and room of the page: relays = switches, motor = cover (position
   0-100 %), thermostat = climate (off / heating or cooling, set point), sensors, motion and door sensors, battery
   voltage and low battery, signal strength (disabled by default). Renaming or removing a device on the page updates
   Home Assistant too.
   A device can be left out of MQTT with **Modifica → Visibile su MQTT** (visible on MQTT; also from the panel's
   detail page): its entities and retained topics are removed and MQTT commands for it are ignored.
3. Other programs (Node-RED, openHAB, ioBroker…) use the topics directly. Prefix `enh` (can be changed); `<id>` = the
   device number shown in **Modifica** (edit):

| Topic | Content |
|---|---|
| `enh/status` | `online` / `offline` (the ESP rete; `offline` also when it disappears) |
| `enh/<id>/state` | state in JSON, e.g. `{"name":"Lamp","room":"Living room","type":"rele","on":[true],"rssi":-52}`; depending on the device also `temp`, `hum`, `press`, `lux`, `co2`, `batt` (V), `lowBatt`, `active` (motion / contact open), `pos`, `moving`, `thermo` |
| `enh/<id>/avail` | `online` / `offline` (the device) |
| `enh/<id>/set/relay1` | `ON`, `OFF` or `TOGGLE` (`relay2`… for the other channels) |
| `enh/<id>/set/position` | motor: `0`-`100` |
| `enh/<id>/set/cover` | motor: `OPEN`, `CLOSE`, `STOP` |
| `enh/<id>/set/mode` | thermostat: `off`, `auto`, `on` |
| `enh/<id>/set/setpoint` | thermostat: set point in °C, e.g. `21.5` |

The ESP rete stays in charge: page, HMI, automations and Alexa keep working without the broker, and commands that
arrive over MQTT go through the same checks as those from the page. States are *retained*: whoever connects later
finds the last state at once. Plain MQTT over TCP (no TLS), inside the home network like the page.

### Telegram (notifications on the phone, also away from home)

Optional and **off by default**. The ESP rete itself calls Telegram's servers (HTTPS): no port opened on the router,
no VPN, no other computer. Notifications arrive even with the page closed and the phone away from home.
1. On Telegram write to **@BotFather**, send `/newbot`, choose a name and a user name for the bot: BotFather answers
   with a **token** (`123456789:AA…`). Keep it private: whoever has it controls the bot.
2. **Impostazioni → Collegamenti → Telegram**: tick **Usa un bot Telegram** (use a Telegram bot), paste the **token**,
   choose the **notifications** → **Salva** (save). The **Bot** line shows `@name` of the bot when the token works.
3. **Collega una chat** (link a chat; the window stays open 5 minutes), then write `/start` to the bot from the phone
   (or in a group where you added it). At most 4 chats; only linked chats receive notifications and can give
   commands, the others get a refusal. **Togli** (remove) unlinks one; **Manda una prova** sends a test message.

Notifications to choose: doorbell (with the camera's photo), automation warnings (`avviso()`), errors (device not
answering, automations stopped), low battery, ESP rete restarted (e.g. after a power cut); off by default: devices
offline / back online, motion, doors and windows opened / closed.

Commands in the chat (the name can be just a part of it, e.g. `kitchen`):

| Command | What it does |
|---|---|
| `/stato` | how the home is: devices, measurements, offline ones |
| `/accendi name` `/spegni name` | relay on / off (`name 2` for channel 2); thermostat automatic / off |
| `/apri name` `/chiudi name` | motor (curtain) fully open / closed |
| `/foto name` | photo of a camera (without a name if there is only one) |
| `/aiuto` | the list of commands |

A notification leaves within ~2 s. Without internet the home keeps working; the notifications of that time are lost.

### Home Assistant devices in ESP-NOW Home

The opposite of MQTT: lights, switches and sensors that already live in Home Assistant (Zigbee, Tuya, Shelly…)
appear on the page, on the panels, in the automations, in the history and in the Telegram commands like the ESP-NOW
devices. Optional and **off by default**. No broker: the ESP rete connects to Home Assistant's WebSocket API
(`ws://<address>:8123/api/websocket`) and follows only the entities you chose.
1. In Home Assistant: your **profile → Security → Long-lived access tokens → Create token**, and copy it (Home
   Assistant shows it only once).
2. **Impostazioni → Collegamenti → Home Assistant**: tick **Usa i dispositivi di Home Assistant** (use the Home
   Assistant devices), write **Indirizzo** (address: `homeassistant.local` or the IP) and **Porta** (port, 8123),
   paste the **token** → **Salva** (save). The **Stato** (status) line says **collegato** (connected) with the Home
   Assistant version, or why it is not.
3. **Aggiungi da Home Assistant** (add from Home Assistant): the list of usable entities, with a search box. Choose
   one, give it a name and a room → **Aggiungi** (add). A sensor can join an existing Home Assistant sensor device
   (**Dispositivo → Insieme a …**), so temperature and humidity of the same room make one card.

| Home Assistant entity | Becomes |
|---|---|
| `switch`, `light`, `input_boolean`, `fan` | relay with one channel (on, off, toggle) |
| `binary_sensor` motion / occupancy / presence / moving / vibration | motion sensor |
| other `binary_sensor` (door, window, garage…) | door contact (on = open) |
| `sensor` temperature (°C or °F), humidity, pressure, light (lx), CO2, power (W), energy (kWh), current (A), voltage (V) | sensors device (a second temperature becomes the "probe") |

At most 48 entities. **Togli** (remove) in the list stops using an entity (the device goes away with its last
entity); **Rimuovi** (remove) in **Modifica** removes the whole device. These devices never go on MQTT (they would be
doubled in Home Assistant) and not on Alexa unless you tick **Visibile su Alexa**. If Home Assistant is off or
unreachable they show as offline (one notice, not one event per device) and come back by themselves; the ESP-NOW
devices are not affected. Plain WebSocket without TLS, inside the home network.

### Tuya / Smart Life devices, locally

Tuya plugs, switches and contactors (Smart Life or Tuya Smart app) controlled **directly on the network**, without the
cloud and without Home Assistant: the ESP rete talks to each device with the Tuya local protocol (versions 3.3, 3.4
and 3.5). They show up like the other devices ("Online · Tuya"): page, panels, automations, history, Telegram;
Alexa and MQTT are switched on from the device's card (off by default, to avoid duplicates while they are still in
the app or in Home Assistant).

Each device needs its **local key**: the ESP rete downloads it by itself, once, without a computer.
1. In the app: **Me → ⚙ Settings → Account and Security → User Code**.
2. On the page **Settings → Connections → Tuya devices** (or on the panel **Settings → Connections → Add Tuya
   devices**, with the PIN): enter the User Code and tap **Connect the Smart Life app**.
3. A QR code appears (valid for 3 minutes). In the app **+ → Scan**, scan it and confirm (the app says "Home
   Assistant": it is the same login, no developer account). The QR code must be scanned from another screen: if the
   page is open on the phone, use the panel or a computer.
4. The ESP rete downloads the devices and their keys and finds them on the network from their announcements: the list
   appears, **Add** the ones you want (on the panel: tap the device, then name and room).

The cloud login is not kept: once the download is over the ESP rete forgets it, and the keys stay only in the ESP
rete. As an alternative you can get the keys on a computer with `tools/tuya_chiavi.py` (see the top of the file) and
load the file it writes with **Load the devices file…**.

| Tuya device | Becomes |
|---|---|
| switch (`switch_1`, `switch`, `switch_led`) | one-channel relay |
| power, voltage, current, energy (counter: the Wh the device sends, added up), temperature, humidity | sensors device "*name* misure" |

At most 16 devices. The ESP rete keeps a connection open with each one: changes made from the app or the button
arrive at once. If the router changes a device's address, it finds it again by itself from its announcements.
Not usable locally: battery devices (they sleep and only talk to the cloud), cameras and IR remotes. A device accepts
**only one local connection at a time**: if another program uses it (LocalTuya, for example), the ESP rete cannot
connect. The key changes only if you pair the device again in the app: then **Remove** the device, sign in again
with the QR code and add it again.

### Shelly devices, locally

Shelly relays, plugs and meters controlled **directly over the network**, without cloud and without Home Assistant,
both Gen1 (Shelly 1, 1PM, 2.5, Plug S…) and Gen2 and later (Plus, Pro, Mini, Gen3, Gen4). No keys needed: only the
address. *Impostazioni → Collegamenti → Dispositivi Shelly*: **Cerca in rete** (search the network) finds them by
itself (or type the address), then **Aggiungi** (add). If the Shelly has a password, remove it in its own page or in
the Shelly app.

| Shelly | Becomes |
|---|---|
| relays (up to 4) | relay with one channel each |
| power, voltage, current, energy (the Shelly's own meter), temperature | sensor device "*name* misure" |

At most 8. The ESP rete reads each one every 5 seconds: changes made from the app or the button arrive within that
time. As with Tuya, Alexa and MQTT are switched on from the device card. Give the Shelly a fixed address in the
router: if it changes, remove it and add it again.

## 16. Access from outside the home

The ESPs are never exposed directly to the internet: a **VPN** is used. Two separate ways:
- **The home router's own VPN** (many routers have an OpenVPN or WireGuard server): on the phone the router's VPN app
  on → open the **IP** of the ESP rete. It needs nothing else at home, not even Home Assistant.
- **Tailscale** installed on an always-on computer at home (for example as a Home Assistant add-on) in *subnet
  router* mode (it announces the home network, e.g. `192.168.1.0/24`): no port to open on the router. On the phone:
  Tailscale app on → open the **IP** of the ESP rete.

`.local` names do not work from outside.

## 17. Updating the firmware over the air

**Automatic updates** (the easy way): every day the ESP rete asks GitHub whether there is a new release; if there
is, a notice appears at the top of the page and in *Impostazioni → Sistema → Aggiornamenti* (updates), with the
installed version and the new one. **Aggiorna tutto** (update everything) updates one device at a time, with a
list showing how each one went: first the radio nodes (battery ones at their next wake-up), then cameras, doorbell,
panels and the 3D printer, then the radio, the page and the ESP rete last. A device that does not answer, or whose
firmware is not in the release (for example the battery reed), is skipped: if it was only switched off or
unreachable, the ESP rete remembers it and "Aggiorna tutto" stays available (with the list of devices *left behind*)
to update just that one: the notice appears once it is back on, not while it is off. One whose firmware is not in the release must be updated by hand as below. **Ferma** (stop) stops after the device in progress. The panel with its own
firmware has the same section (*Impostazioni → Sistema*), with the PIN. The firmware you load by hand (below) is
not compared with the release: it is updated again at the next "Aggiorna tutto".

- **From the page**: **Impostazioni → Sistema → Aggiornamento del firmware** (firmware update) → choose the device and the
  `.bin` file (it is in `.pio/build/<environment>/firmware.bin`) → **Aggiorna** (update).
- **From PlatformIO**:
  ```
  pio run -e rete -t ota              # ESP rete
  pio run -e rete -t otafs            # web page (then reload it in the browser)
  pio run -e radio -t ota             # ESP radio
  pio run -e nodo_sensori -t ota      # a node (if there is more than one: --upload-port <id or name>)
  pio run -e nodo_esp01s -t ota       # ESP-01S relay (sensors: -e nodo_esp01s_sensori)
  pio run -e camera_s3 -t ota         # camera (doorbell: -e citofono)
  pio run -e hmi -t ota --upload-port <panel IP>   # HMI panel with its own firmware
  ```
  Address and PIN: `custom_ota_host` / `custom_ota_pin` in `platformio.ini`, or the `ENH_HOST` / `ENH_PIN`
  variables.
- The ESP rete refuses a firmware of the wrong kind (e.g. a relay's firmware on a sensor, or an ESP32 node's
  firmware on an ESP-01S module).
- Typical duration: ESP rete ~30 s, radio ~45 s, ESP32-C3 node ~1 minute, ESP-01S relay ~20 s.
- Battery nodes receive the update at their next wake-up and stay awake until it is finished.

## 18. Security

The system works only inside the home: there is no cloud and no account, and nothing is reachable from the internet.

**What is protected**

| Part | Protection |
|---|---|
| Radio (nodes ⇄ ESP radio) | every message after pairing is encrypted and authenticated with **AES-128-GCM**, with a **key of its own for each node**. A neighbour with an ESP32 can neither read the messages nor send fake commands. A **counter** that is never reused, not even after a power cut, rejects recorded messages sent again (*replay*) |
| Repeaters (mesh network) | the node acting as a repeater forwards the message as it is: it does not have the other node's key and can neither read nor change it |
| Pairing | a new device is accepted only during the **60 s** after **Aggiungi dispositivo** (add device), and only after you confirm it on the page or the HMI |
| Web page, app, HMI | access with the **PIN**; the browser then keeps a random token (64 bits from the chip's hardware generator; at most 16 remembered devices). **5 wrong PINs = 1 minute lock-out**, for the page and the OTA alike. Changing the PIN logs out every device that was remembered |
| WiFi devices (HMI relay, cameras) | they can send commands only with the PIN or with the key received at pairing; otherwise they can only show up as "found" during the 60 s search |
| Cameras | photos, live view and archive require the camera's key, set by the ESP rete at pairing |
| Alexa | off by default; when it is on, it answers only the Echo devices linked during the 5-minute **Collega un Echo** window (the others get an error) |
| MQTT | off by default; the broker's password stays in the ESP rete and is never sent back to the page |
| Telegram | off by default; the bot token stays in the ESP rete and is never sent back to the page; only the chats linked during the 5-minute **Collega una chat** window receive notifications and can give commands. Messages go through Telegram's servers |
| Home Assistant devices | off by default; the access token stays in the ESP rete and is never sent back to the page. It gives full access to Home Assistant: the ESP rete uses it only to read the chosen entities and switch them on and off. Revoke it in Home Assistant if the ESP rete is lost |
| Firmware update (OTA) | requires the PIN; the ESP rete refuses a firmware of the wrong kind and checks its MD5 before activating it |
| From outside the home | no port open on the router: only through a VPN (the router's or Tailscale, chapter 16), which is encrypted |

**Known limits**
- **The key travels in clear once**, at pairing (PAIR_OK). Someone listening exactly in those 60 s, within radio
  range, could capture it. Pair devices when nobody suspicious is around; a key exchange (ECDH) is planned.
- **The page uses HTTP, not HTTPS**: inside the home network the PIN, the tokens and the camera key travel in clear.
  Only someone already connected to your WiFi can see them, and the WiFi itself is encrypted (WPA2/WPA3). From
  outside they travel inside the VPN.
- **The PIN is short** (4-8 digits). With 4 digits, someone already on your WiFi can try them all in about 33 hours.
- **Physical access = full control**: with the USB cable you can read the keys and set a new PIN from the serial
  console (this is how a forgotten PIN is recovered). The firmware is not signed and the flash is not encrypted.
- **The copy of the devices on the microSD** (chapter 4) holds their keys in clear: whoever takes the card can
  control them. The page does not let anyone download it, but the card must be kept as safe as the box.
- **Alexa** recognises Echo devices only by their IP address (a limit of the Hue emulation).
- **MQTT** has no TLS: whoever can publish on the broker can command the devices. Protect the broker with a user
  and password (Mosquitto in Home Assistant does it by default).

**What you can do**
- Change the default PIN (`1234`) at once and use **at least 6 digits** (**Impostazioni → Generali → PIN di accesso**).
- Keep the home WiFi with **WPA2 or WPA3** and a good password; put guests on the router's **guest network**.
- **Never open ports** on the router towards the ESPs: for access from outside use only the VPN.
- Reserve the IP of the Echo devices in the router (DHCP reservation), so that no other device takes it.
- Keep the box in a place that is not freely accessible to strangers.
- Never publish the PIN, the `secrets.yaml` of Home Assistant, the `.ovpn` files or the `platformio.ini` with
  `custom_ota_pin`.

## 19. Pin summary

| Board | Pin | Use |
|---|---|---|
| **ESP rete** (ESP32-S3) | GPIO17 → / GPIO18 ← | UART to the radio (TX / RX) |
| | GPIO21 | fan (HW-517 module) |
| | GPIO4 / GPIO5 | power cut warning: 5 V going into the UPS / battery, with a 100 kΩ + 100 kΩ divider (optional) |
| | GPIO48 | status LED (RGB) |
| | GPIO2 | board LED (off) |
| | GPIO10 / 11 / 12 / 13 | microSD: CS / MOSI / CLK / MISO (optional) |
| | GPIO14 | → 1 kΩ → radio EN (mutual restart, optional) |
| **ESP radio** (ESP32) | GPIO17 → / GPIO16 ← | UART to the ESP rete (TX / RX) |
| | GPIO33 | → 1 kΩ → ESP rete RST (mutual restart, optional) |
| **Relay node** (C3 DevKitM-1) | GPIO4 (or `RELAY_PINS`) | relay |
| | GPIO9 (BOOT) | button: short = toggle |
| **ESP-01S relay** (ESP8266) | GPIO0 | relay (on the base board) |
| | GPIO2 | blue LED: blinks when not paired |
| | GPIO3 (optional) | button with `-DBUTTON_PIN=3` |
| **ESP-01S sensors** (ESP8266) | GPIO0 / GPIO2 | I2C (SDA and SCL either way round) or DS18B20 / DHT |
| **Sensors node** (C3 Super Mini) | GPIO6 / GPIO7 | I2C SDA / SCL |
| | GPIO10 | DS18B20 or DHT (with 4.7 kΩ to 3.3 V) |
| | GPIO1 | MAX4466 |
| | GPIO0 (optional) | MiCS-5524 with `-DMICS_PIN=0` (100 kΩ + 100 kΩ divider) |
| | GPIO4 | battery (1 MΩ + 1 MΩ divider) |
| **Motor node** (C3 Super Mini) | GPIO4, 5, 6, 7 | IN1-IN4 of the ULN2003 driver |
| | GPIO3 / GPIO10 (optional) | closed / open end stop, to GND |
| | GPIO9 (BOOT) | short = other end / stop |
| **Thermostat** (C3 Super Mini) | GPIO4 | relay (temperature from a sensor chosen on the page) |
| | GPIO9 (BOOT) | short = automatic / off |
| **PIR / contact** (C3 Super Mini) | GPIO3 | PIR output / reed to GND |
| | GPIO4 | battery (divider) |
| **Doorbell** (ESP32-S3-CAM + ES8388 board) | GPIO21 | K2 button |
| | GPIO14 / GPIO47 | ES8388 codec I2C SDA / SCL |
| | GPIO1 / 3 / 42 / 46 / 41 | I2S MCLK / BCLK / LRCK / to the speaker / from the microphone |
| | GPIO2 | amplifier on |
| **HMI panel** (Guition 4848S040, own firmware) | GPIO38 | backlight |
| | GPIO19 / GPIO45 | touch (GT911) SDA / SCL |
| | GPIO43 / GPIO44 | AHT10 temperature sensor (also the serial port) |
| | GPIO1 / 2 / 40 (41) | audio: NS4168 BCLK / LRCLK / DOUT (INMP441 microphone SD), version without relays only |

## 20. Common problems

| Problem | What to do |
|---|---|
| The dot next to "Casa" is grey or does not blink | connection to the ESP rete lost: wait a few seconds (it reconnects by itself), then reload |
| `esp-now-home.local` does not open | use the IP; in Firefox with "DNS over HTTPS" `.local` names do not work |
| The page does not refresh after an update | reload it (on a phone: close and reopen the app) |
| No ↺ button and no 📈 on the cards | the microSD is not ready: ⚙ → Sistema → Storico (microSD) says why (card missing, not FAT32, wiring) |
| The new device does not appear | search open (60 s)? Is the node already paired? Press RST 5 times and try again |
| A node is "Non raggiungibile" (unreachable) | power, distance from the radio; on battery check the voltage. Too far: a mains node half-way acts as a repeater by itself (chapter 11) |
| The sensors node does not find a sensor | SDA/SCL swapped? 3.3 V power? Press RESET after connecting |
| A device misbehaves and you can't tell why | ⚙ → **Diagnosi** (diagnostics): choose the device. At the top what the ESP rete knows (also when offline: last message, signal, radio path, missing measures, announced restart), below the device's own report (uptime, restart reason, memory, WiFi, sensors and, if the program stopped on an error, where: *Ultimo errore salvato*, last saved error). **Copia** (copy) puts it on the clipboard to send to whoever helps you. The panels have it too: Settings → **Diagnosi**, at the bottom |
| After a restart the S3 does not come back (garbage on the serial) | remove and restore power |
| Forgotten PIN | connect the ESP rete to the PC, serial monitor: `pin 5678` sets a new PIN |
| The status LED breathes red | the radio does not answer: check the UART wires and the radio's power |
| The events show "memoria interna quasi esaurita" (internal memory almost full) or "stack del task ... quasi esaurito" (task stack almost full) | the ESP rete worked at its limit (it is logged once per power-on). ⚙ → Rete → WiFi (Settings → Network → WiFi), row **Memory**, shows the internal RAM free now and the lowest since power-on; on the serial console `memoria` also lists the tasks' stack. If it happens often, report it with these lines |
| The phone disconnects after a while with the screen off | intended: a client that stops receiving (more than 12 messages queued) is closed so it does not fill the memory; when you go back to the page it reconnects by itself |
