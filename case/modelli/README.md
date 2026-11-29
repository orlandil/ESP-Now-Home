# Modelli 3D delle schede

🇮🇹 Italiano · 🇬🇧 [English](README.en.md)

Modelli di altri autori, tenuti qui come riferimento per disegnare i case. **Non sono nel repository** (i file
STEP sono grandi e alcuni non hanno una licenza chiara): `.gitignore` li esclude, questo elenco dice da dove
riscaricarli.

| File | Scheda | Fonte | Licenza | Note |
|---|---|---|---|---|
| `YD-ESP32-S3.step` | ESP rete (VCC-GND YD-ESP32-S3) | [shkuznetsov/YD-ESP32-S3](https://github.com/shkuznetsov/YD-ESP32-S3) (modello di David Scambell, GrabCAD) | MIT | ~63 × 28 mm, l'antenna sporge dal circuito |
| `ESP32-DevKit-V1-30pin.step` | ESP radio (DevKit 30 pin) | [Jonny999999/kicad-library-jonny](https://github.com/Jonny999999/kicad-library-jonny) | MIT | Solo un blocco semplificato: usare le misure prese a mano |
| `28BYJ-48.step` | Motore passo-passo | [FreeCAD/FreeCAD-library](https://github.com/FreeCAD/FreeCAD-library) | vedi il repository | |
| `ULN2003-driver.step` | Driver del motore | [escornabot/3dmodel](https://github.com/escornabot/3dmodel) | MIT | |
| `LX-2BUPS.step` | UPS 2 × 18650 | GrabCAD, "lx-2bups-18650-12v" (scaricato dall'utente) | vedi GrabCAD | Versione 12 V: stesso circuito, uscita diversa |
| `LX-2BUPS.3mf` | UPS 2 × 18650 | lo stesso modello salvato dall'utente in 3MF | vedi GrabCAD | Usato per le misure dei portabatterie |
| `esp32-c3_supermini_board_with_expansion_shield.glb` (+ .zip glTF, .usdz) | ESP32-C3 Super Mini + base di espansione | [Sketchfab, EdwinSSHz](https://sketchfab.com/3d-models/esp32-c3-supermini-board-with-expansion-shield-18d97caeaaaf4d3eb7e2fae433d4762e) | CC-BY-SA 4.0 | Scala arbitraria: 1 unità = 5,40 mm (passo dei pin 0,47 = 2,54 mm). Base 22,8 × 37,8 × 1,6, Super Mini 23 × 18, alto 18,4 in tutto, JST batteria dal lato della USB-C |

Mancano: ESP32-S3 CAM (uguale alla YD-ESP32-S3 + connettore della camera), basetta relè ESP-01S, HW-517 (si usano le misure del file Excel).

OpenSCAD non legge i file STEP: per vederli insieme alla scatola vanno convertiti in STL (per esempio con FreeCAD:
apri il .step, seleziona il pezzo, File → Esporta → .stl) e importati con `import("file.stl");`.
