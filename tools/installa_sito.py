#!/usr/bin/env python3
# ESP-NOW Home — costruisce il sito "Installa dal browser" (GitHub Pages) con i file di una release.
#
#   python3 tools/installa_sito.py <cartella con i .bin della release> <cartella del sito> <versione>
#
# Lo usa l'azione .github/workflows/installatore.yml a ogni release; si può provare anche sul PC:
#   python3 tools/installa_sito.py rilascio/2.3.0 /tmp/sito 2.3.0 && python3 -m http.server -d /tmp/sito
# (Web Serial funziona su http://localhost). I .bin vanno copiati nel sito: il browser non può scaricarli dalle
# release di GitHub (mancano le intestazioni CORS). Una scheda senza il suo file nella release non compare.
import json
import os
import shutil
import sys

RADICE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (ambiente, chip per ESP Web Tools, parti [(file, indirizzo)], nome it, nome en, nota it, nota en)
GRUPPI = [
    ("Centralina", "Hub", [
        ("rete", "ESP32-S3", [("rete-app-factory.bin", 0), ("rete-page-littlefs.bin", 0xC90000)],
         "ESP rete", "ESP rete", "ESP32-S3 N16R8: la scheda collegata al WiFi di casa, con la pagina web.",
         "ESP32-S3 N16R8: the board on the home WiFi, with the web page."),
        ("radio", "ESP32", [("radio-factory.bin", 0)], "ESP radio", "ESP radio",
         "ESP32 DevKit: parla con i nodi via ESP-NOW, collegata all'ESP rete con 3 fili.",
         "ESP32 DevKit: talks to the nodes over ESP-NOW, wired to the ESP rete with 3 wires."),
    ]),
    ("Nodi", "Nodes", [
        ("nodo_rele", "ESP32-C3", [("nodo_rele-factory.bin", 0)], "Relè", "Relay", "ESP32-C3 Super Mini con uno o più relè.", "ESP32-C3 Super Mini with one or more relays."),
        ("nodo_sensori", "ESP32-C3", [("nodo_sensori-factory.bin", 0)], "Sensori (USB)", "Sensors (USB)",
         "ESP32-C3: riconosce da solo i sensori collegati (temperatura, umidità, pressione, luce, CO₂...).",
         "ESP32-C3: detects the connected sensors by itself (temperature, humidity, pressure, light, CO₂...)."),
        ("nodo_sensori_batt", "ESP32-C3", [("nodo_sensori_batt-factory.bin", 0)], "Sensori a batteria", "Battery sensors", "Come sopra, a batteria.", "As above, on battery."),
        ("nodo_pir", "ESP32-C3", [("nodo_pir-factory.bin", 0)], "Movimento (PIR, USB)", "Motion (PIR, USB)", "", ""),
        ("nodo_pir_batt", "ESP32-C3", [("nodo_pir_batt-factory.bin", 0)], "Movimento a batteria", "Battery motion", "", ""),
        ("nodo_contatto", "ESP32-C3", [("nodo_contatto-factory.bin", 0)], "Contatto porta/finestra (USB)", "Door/window contact (USB)", "", ""),
        ("nodo_motore", "ESP32-C3", [("nodo_motore-factory.bin", 0)], "Motore (tende, tapparelle)", "Motor (curtains, blinds)", "28BYJ-48 con ULN2003.", "28BYJ-48 with ULN2003."),
        ("nodo_termostato", "ESP32-C3", [("nodo_termostato-factory.bin", 0)], "Termostato", "Thermostat", "Un relè con la soglia di temperatura.", "A relay with a temperature set point."),
        ("nodo_esp01s", "ESP8266", [("nodo_esp01s.bin", 0)], "Relè ESP-01S", "ESP-01S relay", "Modulo «ESP-01S Relay»: serve l'adattatore USB per ESP-01.", "“ESP-01S Relay” module: needs the USB adapter for ESP-01."),
        ("nodo_esp01s_sensori", "ESP8266", [("nodo_esp01s_sensori.bin", 0)], "Sensori ESP-01S", "ESP-01S sensors", "ESP-01S con AHT20/AHT10 o DS18B20.", "ESP-01S with AHT20/AHT10 or DS18B20."),
    ]),
    ("Telecamere, citofono, pannello", "Cameras, doorbell, panel", [
        ("camera_s3", "ESP32-S3", [("camera_s3-factory.bin", 0)], "Telecamera ESP32-S3-CAM", "ESP32-S3-CAM camera", "Con microSD per l'archivio.", "With a microSD for the archive."),
        ("camera", "ESP32", [("camera-factory.bin", 0)], "Telecamera ESP32-CAM (AI-Thinker)", "ESP32-CAM camera (AI-Thinker)", "Serve l'adattatore USB (ESP32-CAM-MB).", "Needs the USB adapter (ESP32-CAM-MB)."),
        ("citofono", "ESP32-S3", [("citofono-factory.bin", 0)], "Citofono", "Doorbell", "ESP32-S3-CAM sulla scheda audio ES8388.", "ESP32-S3-CAM on the ES8388 audio board."),
        ("hmi", "ESP32-S3", [("hmi-factory.bin", 0)], "Pannello a muro", "Wall panel", "Guition ESP32-S3-4848S040 (4\", 480×480).", "Guition ESP32-S3-4848S040 (4\", 480×480)."),
        ("stampante", "ESP32-S2", [("stampante-factory.bin", 0)], "Stampante 3D (USB)", "3D printer (USB)", "S2 Mini collegata alla stampante: prima tieni premuto 0 e premi RST.", "S2 Mini connected to the printer: first hold 0 and press RST."),
    ]),
]


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__ if __doc__ else "uso: installa_sito.py <bin> <sito> <versione>")
    src, out, ver = sys.argv[1:]
    os.makedirs(os.path.join(out, "firmware"), exist_ok=True)
    os.makedirs(os.path.join(out, "manifest"), exist_ok=True)
    for f in ("index.html", "favicon.svg"):
        shutil.copy(os.path.join(RADICE, "installa", f), out)
    open(os.path.join(out, ".nojekyll"), "w").close()
    elenco = {"versione": ver, "gruppi": []}
    for it, en, schede in GRUPPI:
        g = {"it": it, "en": en, "schede": []}
        for env, chip, parti, n_it, n_en, note_it, note_en in schede:
            if not all(os.path.exists(os.path.join(src, f)) for f, _ in parti):
                print(f"  manca {env}: non compare")
                continue
            for f, _ in parti:
                shutil.copy(os.path.join(src, f), os.path.join(out, "firmware", f))
            man = {"name": f"ESP-NOW Home · {n_en}", "version": ver, "new_install_prompt_erase": True,
                   "builds": [{"chipFamily": chip, "parts": [{"path": f"../firmware/{f}", "offset": o} for f, o in parti]}]}
            with open(os.path.join(out, "manifest", f"{env}.json"), "w") as fh:
                json.dump(man, fh, indent=1)
            g["schede"].append({"it": n_it, "en": n_en, "note_it": note_it, "note_en": note_en, "manifest": f"manifest/{env}.json"})
        if g["schede"]:
            elenco["gruppi"].append(g)
    with open(os.path.join(out, "dispositivi.json"), "w") as fh:
        json.dump(elenco, fh, ensure_ascii=False, indent=1)
    print(f"Sito pronto in {out}: {sum(len(g['schede']) for g in elenco['gruppi'])} schede")


if __name__ == "__main__":
    main()
