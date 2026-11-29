# 3D models of the boards

🇬🇧 English · 🇮🇹 [Italiano](README.it.md)

Models by other authors, kept here as a reference for designing the enclosures. **They are not in the repository**
(the STEP files are large and some have no clear licence): `.gitignore` excludes them, and this list says where to
download them again.

| File | Board | Source | Licence | Notes |
|---|---|---|---|---|
| `YD-ESP32-S3.step` | ESP rete (VCC-GND YD-ESP32-S3) | [shkuznetsov/YD-ESP32-S3](https://github.com/shkuznetsov/YD-ESP32-S3) (model by David Scambell, GrabCAD) | MIT | ~63 × 28 mm, the antenna sticks out of the PCB |
| `ESP32-DevKit-V1-30pin.step` | ESP radio (30-pin DevKit) | [Jonny999999/kicad-library-jonny](https://github.com/Jonny999999/kicad-library-jonny) | MIT | Only a simplified block: use the hand-taken measurements |
| `28BYJ-48.step` | Stepper motor | [FreeCAD/FreeCAD-library](https://github.com/FreeCAD/FreeCAD-library) | see the repository | |
| `ULN2003-driver.step` | Motor driver | [escornabot/3dmodel](https://github.com/escornabot/3dmodel) | MIT | |
| `LX-2BUPS.step` | 2 × 18650 UPS | GrabCAD, "lx-2bups-18650-12v" (downloaded by the user) | see GrabCAD | 12 V version: same board, different output |
| `LX-2BUPS.3mf` | 2 × 18650 UPS | the same model saved by the user as 3MF | see GrabCAD | Used for the battery holder measurements |
| `esp32-c3_supermini_board_with_expansion_shield.glb` (+ glTF .zip, .usdz) | ESP32-C3 Super Mini + expansion board | [Sketchfab, EdwinSSHz](https://sketchfab.com/3d-models/esp32-c3-supermini-board-with-expansion-shield-18d97caeaaaf4d3eb7e2fae433d4762e) | CC-BY-SA 4.0 | Arbitrary scale: 1 unit = 5.40 mm (pin pitch 0.47 = 2.54 mm). Base 22.8 × 37.8 × 1.6, Super Mini 23 × 18, 18.4 high overall, battery JST on the USB-C side |

Missing: ESP32-S3 CAM (same as the YD-ESP32-S3 + camera connector), ESP-01S relay board, HW-517 (the measurements in the Excel file are used).

OpenSCAD cannot read STEP files: to see them together with the enclosure they must be converted to STL (for example
with FreeCAD: open the .step, select the part, File → Export → .stl) and imported with `import("file.stl");`.
