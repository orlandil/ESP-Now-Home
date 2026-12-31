#!/usr/bin/env python3
"""Font del firmware "hmi": Nunito SemiBold (OFL), Material Design Icons (Apache 2.0) e i simboli di DejaVu Sans Bold
(licenza Bitstream Vera / pubblico dominio), ridotti ai caratteri usati e scritti in src/hmi/font_data.h (LVGL li
disegna con TinyTTF, a qualsiasi grandezza). I simboli sono l'ultima riserva (dopo le emoji): frecce, matematica,
segni tecnici e geometrici, dingbat che Nunito non ha (i testi dello storico e dei calendari possono contenerne).

Serve fonttools (pip install fonttools). Uso:
  python3 tools/hmi_font.py Nunito-SemiBold.ttf materialdesignicons-webfont.ttf materialdesignicons.css \
      DejaVuSans-Bold.ttf
(i file di MDI: https://github.com/Templarian/MaterialDesign-Webfont, versione 7.4.47; DejaVu: pacchetto
fonts-dejavu-core o https://dejavu-fonts.github.io).
Per un'icona nuova: aggiungila a ICONE e rilancia lo script.
"""
import re, sys, io
from fontTools import subset
from fontTools.ttLib import TTFont

ICONE = """lightbulb lightbulb-outline lightbulb-on power power-plug power-plug-off thermometer water-percent
motion-sensor walk door-open door-closed window-shutter window-shutter-open cctv doorbell-video radiator
radiator-off snowflake fire cog home wifi wifi-off wifi-strength-1 wifi-strength-2 wifi-strength-3
wifi-strength-4 calendar-month view-grid chevron-left chevron-right plus minus check close lock battery-alert
alert-circle gauge weather-sunny weather-night weather-partly-cloudy weather-night-partly-cloudy weather-cloudy
weather-fog weather-rainy weather-pouring weather-snowy-rainy weather-snowy weather-lightning-rainy
weather-cloudy-alert umbrella help-circle refresh stop arrow-up arrow-down molecule-co2 brightness-6
air-filter volume-high server-network backspace-outline keyboard-return eye eye-off account-voice
phone-hangup microphone image-off arrow-right-thin dots-horizontal pencil delete chart-line battery
information-outline chevron-double-left chevron-double-right flash play thermometer-probe tune history
home-thermometer sun-thermometer printer-3d printer-3d-nozzle pause bluetooth""".split()

# testo (Nunito, solo i caratteri che ha): latino con le estensioni (lettere dell'Europa dell'est), greco,
# punteggiatura, apici, valute, lettere e numeri speciali, operatori matematici
TESTO = list(range(0x20, 0x7F)) + list(range(0xA0, 0x250)) + list(range(0x370, 0x400)) + list(range(0x2000, 0x2300))

# simboli (DejaVu Sans Bold) dove Nunito non arriva: frecce, matematica, tecnici, cerchiati, geometrici, simboli
# vari, dingbat, frecce supplementari e varie (le emoji, prima nella catena, vincono dove ci sono)
SIMBOLI = [c for a, b in [(0x2000, 0x206F), (0x2070, 0x209F), (0x20A0, 0x20CF), (0x2100, 0x218F), (0x2190, 0x21FF),
           (0x2200, 0x22FF), (0x2300, 0x23FF), (0x2460, 0x24FF), (0x25A0, 0x25FF), (0x2600, 0x26FF), (0x2700, 0x27BF),
           (0x27F0, 0x27FF), (0x2B00, 0x2BFF)] for c in range(a, b + 1)]

def riduci(path, codepoints):
    """Sottoinsieme del carattere con solo i codici dati (TinyTTF lo legge dalla flash)."""
    f = TTFont(path)
    o = subset.Options(); o.layout_features = ["kern"]; o.hinting = False; o.notdef_outline = True
    s = subset.Subsetter(o); s.populate(unicodes=codepoints); s.subset(f)
    b = io.BytesIO(); f.save(b); return b.getvalue()

def array(nome, dati):
    """Array C con i byte del carattere, 20 per riga."""
    righe = [", ".join(f"0x{x:02x}" for x in dati[i:i + 20]) for i in range(0, len(dati), 20)]
    return f"static const uint8_t {nome}[{len(dati)}] = {{\n  " + ",\n  ".join(righe) + "\n};\n"

def main():
    """Scrive src/hmi/font_data.h: testo (Nunito), icone MDI, simboli (DejaVu)."""
    nunito, mdi, css, dejavu = sys.argv[1:5]
    cp = {m.group(1): int(m.group(2), 16) for m in re.finditer(r"\.mdi-([a-z0-9-]+)::before\s*\{\s*content:\s*\"\\([0-9A-Fa-f]+)\"", open(css).read())}
    manca = [n for n in ICONE if n not in cp]
    if manca: sys.exit("icone sconosciute: " + ", ".join(manca))
    haNunito = set(TTFont(nunito).getBestCmap())
    testo = riduci(nunito, [c for c in TESTO if c in haNunito])
    haDejavu = set(TTFont(dejavu).getBestCmap())
    simboli = riduci(dejavu, [c for c in SIMBOLI if c in haDejavu and c not in haNunito])
    icone = riduci(mdi, [cp[n] for n in ICONE])
    out = ["// Generato da tools/hmi_font.py: non modificare a mano.",
           "// Nunito SemiBold: SIL Open Font License 1.1 (src/hmi/OFL.txt). Material Design Icons: Apache License 2.0.",
           "// Simboli da DejaVu Sans Bold: licenza Bitstream Vera e pubblico dominio (src/hmi/LICENSE-DejaVu.txt).",
           "#pragma once", "#include <stdint.h>", ""]
    for n in ICONE:
        c = chr(cp[n]).encode("utf-8")
        out.append(f'#define MDI_{n.upper().replace("-", "_")} "' + "".join(f"\\x{x:02x}" for x in c) + '"')
    out += ["", array("FONT_TESTO", testo), array("FONT_ICONE", icone), array("FONT_SIMBOLI", simboli)]
    open("src/hmi/font_data.h", "w").write("\n".join(out))
    print(f"testo {len(testo)} byte, icone {len(icone)} byte ({len(ICONE)}), simboli {len(simboli)} byte")

main()
