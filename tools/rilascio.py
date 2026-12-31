#!/usr/bin/env python3
# ESP-NOW Home — prepara i file di una release (da caricare su GitHub con gh release create).
#
#   python3 tools/rilascio.py 2.3.0            compila tutto e mette i file in rilascio/2.3.0/
#   python3 tools/rilascio.py 2.3.0 --solo rete,radio   solo alcuni ambienti (prove)
#
# Prima si scrive la versione in lib/protocol/versione.h (ENH_VERSIONE): lo script si ferma se non coincide,
# perché l'ESP rete confronta quella versione con l'ultima release per sapere se c'è qualcosa di nuovo.
# I nomi dei file sono quelli che cercano gli aggiornamenti automatici (src/rete/aggiorna.cpp) e l'installatore
# dal browser (installa/): <ambiente>.bin per l'OTA, <ambiente>-factory.bin per il primo caricamento da 0x0,
# rete-page-littlefs.bin per la pagina, rete-app-factory.bin (senza pagina) per l'installatore. Compila con -fmacro-prefix-map, così nei .bin non finisce il percorso del PC.
# Il reed a batteria (reed_batt/) resta fuori: compilazione lunghissima, si fa a mano.
import argparse
import os
import re
import shutil
import subprocess
import sys

RADICE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PIO = os.path.expanduser("~/.platformio/penv/bin/pio")
if not os.path.exists(PIO):
    PIO = shutil.which("pio") or "pio"

# ambienti di platformio.ini che vanno nella release (non le prove, come camera_test)
AMBIENTI = ["rete", "radio", "hmi", "nodo_rele", "nodo_motore", "nodo_termostato", "nodo_sensori",
            "nodo_sensori_batt", "nodo_pir", "nodo_pir_batt", "nodo_contatto", "nodo_esp01s",
            "nodo_esp01s_sensori", "camera", "camera_s3", "citofono"]
ESP8266 = {"nodo_esp01s", "nodo_esp01s_sensori"}   # un .bin solo, già completo da 0x0
LITTLEFS_RETE = 0xC90000                          # inizio della partizione della pagina (default_16MB.csv)


def esptool():
    e = os.path.expanduser("~/.platformio/penv/bin/esptool")
    return e if os.path.exists(e) else (shutil.which("esptool") or shutil.which("esptool.py") or "esptool")


def esegui(cmd, **kw):
    print("  $", " ".join(cmd), flush=True)
    r = subprocess.run(cmd, cwd=kw.pop("cwd", RADICE), **kw)
    if r.returncode:
        sys.exit(f"Errore ({r.returncode}): {' '.join(cmd)}")


def main():
    ap = argparse.ArgumentParser(description="Prepara i file di una release di ESP-NOW Home")
    ap.add_argument("versione", help="per esempio 2.3.0 (senza la v)")
    ap.add_argument("--solo", help="ambienti separati da virgole (anche 'stampante')")
    a = ap.parse_args()

    testo = open(os.path.join(RADICE, "lib/protocol/versione.h"), encoding="utf-8").read()
    m = re.search(r'#define\s+ENH_VERSIONE\s+"([^"]+)"', testo)
    if not m or m.group(1) != a.versione:
        sys.exit(f"lib/protocol/versione.h dice {m.group(1) if m else '?'}: scrivi \"{a.versione}\" e riprova.")

    elenco = a.solo.split(",") if a.solo else AMBIENTI + ["stampante"]
    dest = os.path.join(RADICE, "rilascio", a.versione)
    os.makedirs(dest, exist_ok=True)
    amb = dict(os.environ, PLATFORMIO_BUILD_FLAGS=f"-fmacro-prefix-map={os.path.expanduser('~')}=.")

    for e in elenco:
        print(f"\n== {e} ==", flush=True)
        if e == "stampante":   # progetto a parte (core 3.0.4 in ~/.platformio-stampante)
            esegui([PIO, "run", "-d", "stampante"], env=amb)
            cart = os.path.join(RADICE, "stampante/.pio/build")
            cart = os.path.join(cart, [d for d in os.listdir(cart) if os.path.isdir(os.path.join(cart, d))][0])   # non project.checksum
        else:
            esegui([PIO, "run", "-e", e], env=amb)
            cart = os.path.join(RADICE, ".pio/build", e)
        shutil.copy(os.path.join(cart, "firmware.bin"), os.path.join(dest, f"{e}.bin"))
        fab = os.path.join(cart, "firmware.factory.bin")
        if e == "stampante":   # il core 3.0.4 non fa il factory: si unisce a mano (S2: bootloader da 0x1000)
            app0 = os.path.expanduser("~/.platformio-stampante/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin")
            esegui([esptool(), "--chip", "esp32s2", "merge-bin", "-o", fab, "0x1000", os.path.join(cart, "bootloader.bin"),
                    "0x8000", os.path.join(cart, "partitions.bin"), "0xe000", app0, "0x10000", os.path.join(cart, "firmware.bin")])
        if e not in ESP8266 and os.path.exists(fab):
            shutil.copy(fab, os.path.join(dest, f"{e}-factory.bin"))
        if e == "rete":   # pagina web + immagine completa (firmware e pagina) per il primo caricamento
            esegui([PIO, "run", "-e", "rete", "-t", "buildfs"], env=amb)
            shutil.copy(os.path.join(cart, "littlefs.bin"), os.path.join(dest, "rete-page-littlefs.bin"))
            # firmware senza la pagina, per l'installatore dal browser (il -factory con la pagina è di 16 MB)
            shutil.copy(fab, os.path.join(dest, "rete-app-factory.bin"))
            esegui([esptool(), "--chip", "esp32s3", "merge-bin", "--flash-size", "16MB", "--pad-to-size", "16MB",
                    "-o", os.path.join(dest, "rete-factory.bin"),
                    "0x0", fab,
                    hex(LITTLEFS_RETE), os.path.join(dest, "rete-page-littlefs.bin")])

    casa = os.path.expanduser("~").encode()   # il percorso del PC contiene il nome dell'utente
    for f in os.listdir(dest):
        if casa in open(os.path.join(dest, f), "rb").read():
            sys.exit(f"{f} contiene il percorso {casa.decode()}: cancella .pio/build e riprova.")
    print(f"\nFile pronti in {os.path.relpath(dest, RADICE)}/:")
    for f in sorted(os.listdir(dest)):
        print(f"  {f:34} {os.path.getsize(os.path.join(dest, f)) // 1024:6} KB")
    print(f"\nPer pubblicare: gh release create v{a.versione} rilascio/{a.versione}/*.bin --title \"{a.versione}\" --notes-file <note>")
    print("Poi l'azione di GitHub \"Installatore\" rifà il sito di installazione dal browser con i file nuovi.")


if __name__ == "__main__":
    main()
