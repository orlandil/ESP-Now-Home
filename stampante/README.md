# 3D printer over USB: an ESP32-S2 print server for Marlin printers (Ender 3 V3 SE)

🇬🇧 English · 🇮🇹 [Italiano](README.it.md)

Part of ESP-NOW Home, in a folder of its own because it uses a different platform (see *Building*).
Code, comments and page texts are in Italian like the rest of the project (*stampante* = printer).

An S2 Mini (ESP32-S2) connected with a USB cable to an Ender 3 V3 SE: G-code files are uploaded from
the browser to its microSD and it sends them to the printer line by line, like OctoPrint does. No more
moving cards around.

In short: a WiFi print server and OctoPrint alternative that runs on a €3 ESP32-S2 Mini instead of a Raspberry Pi.
Line numbers with checksum and resend, pause with the nozzle parked off the part, live speed and flow, preheat, full
bed leveling (G29) on demand, Marlin parameters (M503 / M500) from the page, automatic resume after the ESP32 loses
power, and integration with ESP-NOW Home (card, touch panel, history, Telegram, automations). Tested on a Creality
Ender 3 V3 SE (CH340, Marlin); the USB driver also handles CP210x, FTDI and CDC-ACM boards, so other Marlin printers
(Ender 3 / 5, Prusa-style, SKR boards...) should work but have not been tried.

**Status: in progress.** Phases 1 and 2 have been tested on the printer, phase 3 is written and running;
many more prints are needed before it can be called finished (see *Phases and tests*).

## What we know about the printer (tested from a PC)

- USB = CH340 (1a86:7523), 115200 baud. Opening the port does not reset it.
- Creality firmware based on Marlin ("Marlin V1.1.0", April 2025).
- Line numbers and checksums work: with a wrong checksum it answers
  `Error:checksum mismatch` + `Resend: N` + `ok`.
- Automatic temperatures with `M155 S2`, immediate emergency stop (`M112`, `M108`), power-loss recovery
  on (`M413 S1`), writing to its own SD possible (`M28`, not needed).

## Hardware

**S2 Mini** (LOLIN S2 Mini, ESP32-S2, 4 MB flash, 2 MB PSRAM). Its USB-C is the chip's native USB: it
is the one that goes to the printer. The first firmware upload uses the same port (hold 0, press RST);
after that it is updated over WiFi.

**3.3 V SPI microSD module** (like the ESP rete's: pins 3V3 CS MOSI CLK MISO GND):

```
 microSD module        S2 Mini
 ──────────────        ───────
 3V3  ───────────────  3V3
 GND  ───────────────  GND
 CLK  ───────────────  GPIO7
 MISO ───────────────  GPIO9
 MOSI ───────────────  GPIO11
 CS   ───────────────  GPIO12
```

These are the S2 Mini's default SPI pins; the boot pins (0, 45, 46) and the LED (GPIO15) stay free.

**Power** (tested): the S2 Mini must be powered **separately** with 5 V on the VBUS pin and GND (a USB
supply of at least 1 A). The printer's USB socket alone gives too little: the LED glows dimly and the
board does not start. On this board the VBUS pin is wired straight to the USB-C's VBUS, so the 5 V also
reach the printer's CH340. Never put 5 V on the 3V3 pin.

**Cable**: from the S2 Mini's USB-C to the printer's USB socket (USB-C ↔ USB-C, or an OTG adapter if
the printer has another socket).

**Enclosure** (first version, to be tested): `case/Printer box/printer_box.scad` (OpenSCAD), 72 × 87 × 38 mm, for
the S2 Mini, the Deek-Robot 8122 (microSD) and the breadboard power supply wired with Dupont jumpers. USB-C and the
7-12 V jack in the front wall, microSD slot on the left. Many sizes are estimates from photos: the list of those to
check is at the top of the file.

**LED** (GPIO15): fast blink = no WiFi, slow blink = the printer does not answer, steady = all OK.

## What it does

**Web page** (`http://stampante-3d.local/`, Italian/English like the others):
- state: waiting / heating / printing N % / paused / finished / error; file, elapsed and estimated time;
- nozzle and bed temperatures (current / target), also in a small chart of the last minutes;
- files on the microSD: upload (button or drag and drop), list, **Rename** (the `.gcode` extension is put back by itself), delete, **Print**;
- pressing **Print** opens a window asking **Level the bed before printing?** (chosen for each print, the user's
  request): with **Yes, level**,
  the S2 sends `G29` after the file's first `G28`, as soon as the bed is up to temperature (right after the
  `M190` that follows; if the file does not wait for it, before the first extruding line; with no `G28` in the
  file it sends one first; if the file already has a `G29` none is added); with **No, use the saved one** a `G29` in the file
  becomes `M420 S1` (the mesh saved in the printer). With "Yes" (0.10): during the `G29` the nozzle stays at
  150 °C (a hotter `M104` of the file is postponed, otherwise it oozes on the bed while probing) and after the
  `G29` the S2 puts the nozzle back where the file had left it (up to 5 mm, above the point, down to its Z) and
  heats it with `M109`: before, the purge line started from the last probed point and extruded diagonally across
  the bed;
- before the file's first `G28` the S2 heats the nozzle to 150 °C, unless the file already does: a blob of cold
  plastic on the tip is not pressed onto the bed (nothing to change in the slicer);
- while printing: **Pause**, **Resume**, **Stop**, **Emergency stop**;
- **print queue** (0.19, for projects with several plates): while printing **Print** becomes **Queue**, and an
  "Upload and print" from the slicer is queued too (at most 8 files, saved: it survives a restart). When a print
  ends the next file **does not start by itself** (the printer cannot tell whether the bed is clear): remove the
  part and press **Plate clear: print the next one**, on the page or on the ESP-NOW Home card. The history and
  Telegram say at the end of a print what is waiting. After a stop or an error the queue stays; **Remove** drops a file;
- **machine limits from the Parameters** (0.10, the user's request): with the **Use these limits for prints too**
  box (at the top of the Parameters, ticked by default, saved) maximum speeds and accelerations per axis (`M203`,
  `M201`) are the ones saved in the printer; unticked, the slicer's. When ticked, the file's `M201`/`M203` lines are skipped (Creality Print puts
  `M201 X5000 Y5000` and `M203 X500 Y500 Z30 E100` at the start of every file: without this, a value changed in the
  Parameters would last only until the next print) and at every print start an `M501` puts the saved parameters back
  in use. `M204`/`M205` (acceleration and jerk per line type) stay the file's, always capped by `M201`;
- when not printing (0.10, the user's request): **Preheat** (PLA 200°/60°, PETG 240°/70°, custom values, Turn
  off: `M104`/`M140` without waiting) and **Calibrate the bed** = full leveling as from the printer's menu: bed at
  the chosen temperature (60/70/80 or cold) and nozzle at 150 °C, `G28`, `G29`, `M500` + `M420 S1`, everything off
  and the parameters read again (the new mesh shows in Parameters). The steps start one at a time
  (`azioni.cpp`); state and step on the page; **Cancel** drops the steps not yet started, sends `M108` to leave a
  heat-up and turns the heaters off (a `G28`/`G29` already started is finished by the printer). During the
  calibration no print, parameters or update; an error, a restart or an unplugged USB stop it;
- console: send a command by hand and see the answers;
- settings: WiFi, name, ESP-NOW Home; firmware update from the page.

WiFi: with no network saved, an open configuration network "Stampante-3D-XXXX" turns on (captive page
on 192.168.4.1); if the saved network is unreachable for 60 s it turns on again, then protected with the
home WiFi password.

When you choose the WiFi (0.14) it is tried first: if it works the page shows the printer's **IP address** with a Copy
button, if not it says why and nothing changes. In Settings → *Address* you find the fixed name
(`http://stampante-3d-xxxx.local`), a name of your choice and the **label to print** with two QR codes (joins the
configuration network, opens the printer). Not every browser opens `.local` names: the IP always works.

**Factory settings** (0.15): RST 5 times in a row, about every 2 seconds (the LED blinks at every press, 6 times at the
fifth), or Settings → *Factory settings* → Restore. It deletes WiFi, name, pairing, flow and the choice of limits; the
firmware, the files on the microSD and the parameters saved in the printer stay. Not while printing: with a print to
resume the RST presses do not count.

**Sending the files** (the delicate part):
- every line with a number and checksum (`N123 G1 X10*45`), one at a time, the next only after `ok`;
- `Resend: N` → sending restarts from line N (the last lines stay in memory);
- heating (M109/M190) and long moves: no fixed timeout, as long as the printer sends temperatures or
  `busy:` it is alive; it is declared stuck only after a long silence;
- comments and empty lines removed before sending;
- progress = bytes of the file read; estimated time from the real pace (or from the time written by
  the slicer in the file, if present);
- **pause**: waits for the queued moves, retracts 4 mm of filament, lifts the nozzle 10 mm and parks
  it on the left edge of the bed (X −2.2, Y 155, behind the slicer's purge lines), so what oozes does
  not fall on the part; temperatures stay. **Resume**: finds a free spot on the bed, primes, draws a
  30 mm strip and wipes the tip (the ooze stays there: remove the strip after the print), lifts,
  returns above the exact point (read with `M114`), goes down and continues. The free spot (since
  0.20): while printing the board marks on a map of 5 mm squares where it has laid filament; the
  strip goes where there is nothing underneath and no tall part within 30 mm (how far the head sticks
  out), first on the left edge, then on the bed. If there is no such spot it does not go down: it
  primes in the air. Until 2026-12-15 the
  nozzle stayed above the part and the PETG that oozed during the pause was smeared on it;
- **speed always at hand** (the user changes it often while printing): − / + and 50/80/90/100 % buttons
  always visible (`M220 S<percent>`), the same for the flow (`M221`). If the speed is changed from the
  printer's knob, the page reads it (`M220` without a value, every few seconds). The remaining time
  accounts for the speed: the slicer's time (`M73`, computed at 100 %) is divided by the speed;
  without `M73` it follows the real pace. Note: the printer applies the change after the
  moves already queued (a moment);
- **stop**: stops sending, turns off nozzle and bed, lifts the nozzle, turns off the motors;
- **emergency stop**: `M112` (the printer halts and must be power-cycled).
- If the USB is unplugged during a print: print interrupted, warning. The printer stops by itself (it
  gets no more lines); automatic recovery is not planned.
- **if only the S2 loses power** (2026-12-15, being tested): the printer finishes the moves it has and waits.
  Every 20 s, and at every pause, the S2 saves in its memory (NVS) the point reached in the file, the line number
  and the nozzle position according to the file. When it comes back it asks the printer for the last line
  received: it sends a line with an impossible number, Marlin rejects it and answers "Last Line: N". Then it asks
  where the nozzle is (`M400` + `M114`) and reads the file again from the saved point up to that line. The
  position is the check: if it does not match, the printer restarted or someone moved the nozzle, and the print
  ends with an error. If the printer does not report the last line, the point is searched from the position
  (X Y Z and E counted as Marlin does). Tried on the box G-code at 5000 random points: right in 4988, but on walls
  with identical layers it can mix up two layers, which is why the line number comes first. Once found, it
  resumes as after a pause: retracts, lifts, goes to the edge of the bed, heats up again if the printer had
  switched off, wipes and goes back to the part. If it was paused it stays paused. No printer or microSD within
  2 minutes: error.

**Printer parameters** (only when not printing):
- the page reads them with `M503` and shows them in groups, editable: steps/mm (`M92`), max feedrates
  (`M203`), accelerations (`M201`, `M204`), junction deviation (`M205`), home offset (`M206`), Z probe
  offset (`M851`), nozzle and bed PID (`M301`, `M304`), preheat (`M145`), motor current (`M906`),
  hybrid threshold (`M913`), input shaping (`M593`), filament load/unload (`M603`), power-loss recovery
  (`M413`); the bed leveling mesh (`G29 W`) read-only, as a colour map;
- only the changed values are sent, then **Save to the printer** (`M500`); **Cancel** reloads the saved
  ones (`M501`). Before saving the page lists the changes;
- backup: the text of `M503` is saved on the microSD at every reading (with the date), so it can always
  be restored;
- values outside a sensible range ask for an extra confirmation; during a print the section is locked
  (read-only).

**ESP-NOW Home**: paired like the cameras (WiFi device, new type "3D printer").
- Page and panels: card with state, percentage, remaining time and end time, temperatures, the
  **adjustable speed** (− / +) and **Pause / Resume**; the page card links to the S2's own page.
- History: "print started", "print finished (2 h 13 min)", "print stopped", "error".
- Telegram: the same events, if enabled (new notification type).
- Automations: `stampa_in_corso("name")`, `stampa_percentuale("name")`, `stampa_manca("name")` (minutes) (for example: switch off the
  printer's socket 10 minutes after the end).

## Phases and tests

1. **USB and console.** The S2 Mini recognises the CH340, talks at 115200, the page shows temperatures
   and answers; commands by hand. **Done and tested**: firmware and machine read with M115, automatic
   temperatures, speed changed and read back, full `M503` in the console.
2. **microSD, printing and parameters.** Upload files, print with line numbers and resend,
   pause/resume/stop. *Tests*: a fake file (only comments and `M117`) for sending; a checksum broken on
   purpose for the resend; then a small real print (20 mm cube) with pause and resume halfway; then a
   long one. Parameters: reading `M503`, a harmless change (e.g. PLA preheat) saved and read back.
   **Written** (scheda.cpp, stampa.cpp, the queue in stampante.cpp, page): already tried on the printer
   without a microSD: the command queue, `M503` read (57 lines), `M114`, speed. To test with the
   microSD: `prove/prova_invio.gcode` (only `M117` and `M105`, no moves); for the resend, during that
   print, from the browser console (F12) `ws.send('{"cmd":"prova_checksum"}')`.
   **Tested on 14/12 with the microSD**: mount (SDSC 480 MB), upload and identical read-back, fake print
   (613 lines in ~4 s), resend (checksum broken on line 162 → `Resend: 162`, finished with nothing lost), a
   real cube with pause, resume and stop (by the user: OK), OTA refused while printing, a file's `G29` →
   `M420 S1` with "No". To test: leveling with "Yes", a long print, saving parameters.
3. **ESP-NOW Home.** New device type in the ESP rete, page, C++ panels, history, Telegram,
   automations. **Written and uploaded on 14/12** (ESP rete, page, both C++ panels, S2): paired as a WiFi
   device, the speed changed from the ESP rete and confirmed on the printer. To test during real prints:
   card and panel updating, history events, Telegram, pause/resume from the card and the panel, the
   automation functions.

## Building

The USB host needs ESP-IDF's `usb_host` library, which the Arduino 4.0 core for the S2 does not
include (the S3 one does). So this folder uses pioarduino 51.03.04 (Arduino core 3.0.4) with its
packages in `~/.platformio-stampante` (`core_dir`), like reed_batt: it does not touch the 4.0 used by
the rest of the project.

- First upload with the cable: hold 0, press RST, `pio run -d stampante -t upload`, then press RST by
  hand (over USB esptool cannot restart it).
- After that: firmware update from the page (Impostazioni → Firmware).
- There is no USB serial monitor: the USB is the host towards the printer.
- Libraries: `lib/esp32-usb-serial` (Luc Lebosse, LGPL-2.1; the Espressif components inside are
  Apache-2.0), ArduinoJson, ESPAsyncWebServer, AsyncTCP.

When the 4.x core for the S2 has `usb_host`, it will become a normal environment of the main
`platformio.ini`.

## To decide later

- Camera: one of the ESP-NOW Home cameras pointed at the printer, shown in its card.
