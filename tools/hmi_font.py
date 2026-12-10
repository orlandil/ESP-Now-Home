#!/usr/bin/env python3
"""Font del firmware "hmi": Nunito SemiBold (OFL) e Material Design Icons (Apache 2.0), ridotti ai caratteri usati
e scritti in src/hmi/font_data.h (LVGL li disegna con TinyTTF, a qualsiasi grandezza).

Serve fonttools (pip install fonttools). Uso:
  python3 tools/hmi_font.py Nunito-SemiBold.ttf materialdesignicons-webfont.ttf materialdesignicons.css
(i file di MDI: https://github.com/Templarian/MaterialDesign-Webfont, versione 7.4.47).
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
home-thermometer sun-thermometer""".split()

# testo: ASCII, Latin-1 (à è é ì ò ù ° ...) e qualche segno tipografico
TESTO = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D,
        0x2022, 0x2026, 0x20AC, 0x2191, 0x2193, 0x2190, 0x2192, 0x2212, 0x00B7, 0x03A9]

def riduci(path, codepoints):
    f = TTFont(path)
    o = subset.Options(); o.layout_features = ["kern"]; o.hinting = False; o.notdef_outline = True
    s = subset.Subsetter(o); s.populate(unicodes=codepoints); s.subset(f)
    b = io.BytesIO(); f.save(b); return b.getvalue()

def array(nome, dati):
    righe = [", ".join(f"0x{x:02x}" for x in dati[i:i + 20]) for i in range(0, len(dati), 20)]
    return f"static const uint8_t {nome}[{len(dati)}] = {{\n  " + ",\n  ".join(righe) + "\n};\n"

def main():
    nunito, mdi, css = sys.argv[1:4]
    cp = {m.group(1): int(m.group(2), 16) for m in re.finditer(r"\.mdi-([a-z0-9-]+)::before\s*\{\s*content:\s*\"\\([0-9A-Fa-f]+)\"", open(css).read())}
    manca = [n for n in ICONE if n not in cp]
    if manca: sys.exit("icone sconosciute: " + ", ".join(manca))
    testo = riduci(nunito, TESTO)
    icone = riduci(mdi, [cp[n] for n in ICONE])
    out = ["// Generato da tools/hmi_font.py: non modificare a mano.",
           "// Nunito SemiBold: SIL Open Font License 1.1 (src/hmi/OFL.txt). Material Design Icons: Apache License 2.0.",
           "#pragma once", "#include <stdint.h>", ""]
    for n in ICONE:
        c = chr(cp[n]).encode("utf-8")
        out.append(f'#define MDI_{n.upper().replace("-", "_")} "' + "".join(f"\\x{x:02x}" for x in c) + '"')
    out += ["", array("FONT_TESTO", testo), array("FONT_ICONE", icone)]
    open("src/hmi/font_data.h", "w").write("\n".join(out))
    print(f"testo {len(testo)} byte, icone {len(icone)} byte ({len(ICONE)})")

main()
