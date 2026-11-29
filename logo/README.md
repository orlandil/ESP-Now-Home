# ESP-NOW Home logo

🇬🇧 English · 🇮🇹 [Italiano](README.it.md)

The house is made of connected nodes; the orange node in the middle is the ESP rete. The WiFi symbol closes the
name.

| File | Use |
|---|---|
| `logo.svg`, `logo-scuro.svg` | symbol + name, for light / dark backgrounds (README) |
| `logo.png` | same as `logo.svg`, 256 px high |
| `simbolo.svg`, `simbolo-scuro.svg` | the house only |
| `favicon.svg`, `favicon-32.png` | browser tab icon (copied into `data/`) |
| `apple-touch-icon.png`, `icona-app-192.png`, `icona-app-512.png`, `icona-app.svg` | phone Home-screen icon / future app |
| `anteprima-social.png` | repository preview image on GitHub (1280×640) |

For 3D drawings (printed enclosures): `case/Logo/logo_enh.scad` (OpenSCAD) and `case/Logo/logo_enh_2d.svg` / `.dxf`.

Colours: petrol blue `#0E7C86` (on dark `#3FB8C1`), orange `#F28C28`, text `#14272A` (on dark `#E4EEEF`).
Font of the name: Space Grotesk Bold (OFL licence), converted to paths: no need to install it.

To regenerate everything (needs Python with `fonttools` and `cairosvg`):
```
python3 logo/genera.py SpaceGrotesk[wght].ttf logo
```
The font file can be downloaded from https://github.com/google/fonts/tree/main/ofl/spacegrotesk.
After a change: copy `favicon.svg`, `favicon-32.png` and `apple-touch-icon.png` into `data/` and run
`pio run -e rete -t otafs`.
