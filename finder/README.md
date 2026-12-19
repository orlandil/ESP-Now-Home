# Device finder

🇬🇧 English · 🇮🇹 [Italiano](README.it.md)

A small program for your computer that finds the ESP-NOW Home devices with a web page on your home network by itself:
cameras, doorbell, 3D printer, panels and the ESP rete. It is mainly for people who have **just a camera or just the
printer**, without the rest of the system: no IP addresses to look up in the router.

## How to use it

> **Tested only on Linux (Ubuntu) so far.** The Windows and Mac versions build, but nobody has tried them yet: if you do,
> please open an issue and tell how it went.

1. Download the file for your system. There is nothing to install.

   | System | File |
   |---|---|
   | Windows 10/11 | `esp-now-home-finder-windows.exe` |
   | Mac with an Apple chip (M1 and later) | `esp-now-home-finder-mac-apple-silicon` |
   | Mac with an Intel processor | `esp-now-home-finder-mac-intel` |
   | Linux (PC) | `esp-now-home-finder-linux-x64` |
   | Linux (64-bit Raspberry Pi) | `esp-now-home-finder-linux-arm64` |

2. Open it: a page with the devices found appears in your browser (usually within about ten seconds).
3. Press **Open** on your device and bookmark its page. Cameras, doorbell and printer also show their fixed name
   (`http://….local`, with the last 4 digits of the MAC). Cameras paired with the ESP rete open in its page, which has
   their key (and asks for the PIN).

The program is not signed, so the system asks for confirmation the first time:
- **Windows**: *More info* → *Run anyway*.
- **Mac**: open Terminal, type `chmod +x ` (with the space), drag the file into the window and press Enter; then
  double-click the file. If the Mac blocks it: *System Settings → Privacy & Security → Open Anyway*. If it asks to find
  devices on the local network, allow it.
- **Linux**: `chmod +x` the file, then open it.

## A new device

A device that does not know your WiFi yet is not on your home network: it creates its own, `ESP-NOW-Home-Cam`,
`ESP-NOW-Home-Citofono` (doorbell) or `Stampante-3D-…` (printer). Connect the computer to that network, open the program
(or press **Search again**) and press **Choose your home WiFi**. Then go back to your own WiFi and search again.

**If you give a camera away**: its network has a random password, printed on the serial monitor at every start and shown
at the bottom of the camera page's settings. With firmware from 2026-12-19 on, the camera prepares a label with QR codes
to print: `http://192.168.4.1/etichetta` from its own network, or ⚙ → General. A camera used on its own, not paired with the ESP
rete, has no key: anyone on the same WiFi can see it.

## Phones and tablets

The program is for computers. From a phone try the name: `http://esp-now-home-cam.local` (camera),
`http://esp-now-home-citofono.local` (doorbell), `http://stampante-3d.local` (printer). It usually works on iPhone and
iPad; on Android it depends on the version.

## How it works

- It asks the network (mDNS) who offers the `_esp-now-home._tcp` service and meanwhile tries port 80 of every address:
  this also finds devices with older firmware.
- Every device answers `GET /enh.json` with its type, name, MAC and version (`lib/protocol/annuncio.h`); never keys or
  passwords.
- The page is served to this computer only. The program sends nothing to the internet and saves nothing. It closes with
  **Quit**, or by itself about 3 minutes after you close the page.
- Networks with more than 1024 addresses are only partly checked (the 254 closest to the computer).
- From a terminal: `-testo` prints the list without opening the browser, `-no-browser` only prints the address.

## Building it

You need [Go](https://go.dev/dl/) 1.24 or later and no other library: `./compila.sh` creates the files for every system
in `dist/`; `go test .` runs the tests.
