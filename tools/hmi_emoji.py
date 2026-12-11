#!/usr/bin/env python3
"""Emoji del firmware "hmi": Noto Emoji in bianco e nero (SIL OFL 1.1), scritto in src/hmi/emoji_data.h. LVGL lo usa
con TinyTTF come riserva dei testi: un 🎂 nel titolo di un evento del calendario o nel nome di un dispositivo si vede
del colore del testo invece del quadratino.

Serve fonttools (pip install fonttools). Uso:
  python3 tools/hmi_emoji.py "NotoEmoji[wght].ttf"
(https://github.com/google/fonts/tree/main/ofl/notoemoji). Tiene tutte le emoji del font, alla grossezza 500.
I selettori (U+FE0F), il ZWJ (U+200D) e le tonalità della pelle (U+1F3FB-1F3FF) diventano larghi zero: una sequenza
come 👍🏽 si vede come 👍, una famiglia come le persone una accanto all'altra.
"""
import sys, io
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables._g_l_y_f import Glyph
from fontTools.varLib import instancer
from fontTools import subset

def main():
    """Scrive src/hmi/emoji_data.h con le emoji di Noto Emoji (bianco e nero, peso 500)."""
    f = TTFont(sys.argv[1])
    if "fvar" in f: f = instancer.instantiateVariableFont(f, {"wght": 500})
    cmap = f.getBestCmap()
    cps = [c for c in cmap if c > 0x2000]          # cifre, #, *, ©, ® restano quelli del testo
    o = subset.Options(); o.layout_features = []; o.hinting = False; o.notdef_outline = False
    s = subset.Subsetter(o); s.populate(unicodes=cps); s.subset(f)
    cmap = f.getBestCmap()
    for c in [0xFE0E, 0xFE0F, 0x200D] + list(range(0x1F3FB, 0x1F400)):
        if c in cmap:
            n = cmap[c]; f["glyf"][n] = Glyph(); f["hmtx"][n] = (0, 0)
    b = io.BytesIO(); f.save(b); d = b.getvalue()
    righe = [", ".join(f"0x{x:02x}" for x in d[i:i + 20]) for i in range(0, len(d), 20)]
    open("src/hmi/emoji_data.h", "w").write(
        "// Generato da tools/hmi_emoji.py: non modificare a mano.\n"
        "// Noto Emoji: SIL Open Font License 1.1 (src/hmi/OFL-NotoEmoji.txt).\n#pragma once\n#include <stdint.h>\n\n"
        f"static const uint8_t FONT_EMOJI[{len(d)}] = {{\n  " + ",\n  ".join(righe) + "\n};\n")
    print(f"emoji {len(d)} byte ({len(cps)} caratteri)")

main()
