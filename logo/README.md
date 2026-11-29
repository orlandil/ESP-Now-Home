# Logo di ESP-NOW Home

🇮🇹 Italiano · 🇬🇧 [English](README.en.md)

La casa è fatta di nodi collegati; il nodo arancio al centro è l'ESP rete. Il simbolo WiFi chiude il nome.

| File | Uso |
|---|---|
| `logo.svg`, `logo-scuro.svg` | simbolo + nome, per sfondi chiari / scuri (README) |
| `logo.png` | come `logo.svg`, 256 px di altezza |
| `simbolo.svg`, `simbolo-scuro.svg` | solo la casa |
| `favicon.svg`, `favicon-32.png` | icona della scheda del browser (copiate in `data/`) |
| `apple-touch-icon.png`, `icona-app-192.png`, `icona-app-512.png`, `icona-app.svg` | icona per la schermata Home del telefono / futura app |
| `anteprima-social.png` | immagine di anteprima del repository su GitHub (1280×640) |

Per i disegni 3D (case stampati): `case/Logo/logo_enh.scad` (OpenSCAD) e `case/Logo/logo_enh_2d.svg` / `.dxf`.

Colori: blu petrolio `#0E7C86` (su scuro `#3FB8C1`), arancio `#F28C28`, testo `#14272A` (su scuro `#E4EEEF`).
Carattere del nome: Space Grotesk Bold (licenza OFL), convertito in tracciati: non serve installarlo.

Per rigenerare tutto (serve Python con `fonttools` e `cairosvg`):
```
python3 logo/genera.py SpaceGrotesk[wght].ttf logo
```
Il file del carattere si scarica da https://github.com/google/fonts/tree/main/ofl/spacegrotesk.
Dopo una modifica: copiare `favicon.svg`, `favicon-32.png` e `apple-touch-icon.png` in `data/` e fare `pio run -e rete -t otafs`.
