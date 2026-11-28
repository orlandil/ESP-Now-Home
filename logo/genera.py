# Genera i file del logo ESP-NOW Home: argv[1] = font Space Grotesk variabile, argv[2] = cartella di uscita
import sys, os
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
import cairosvg

font = instantiateVariableFont(TTFont(sys.argv[1]), {"wght": 700})
out = sys.argv[2]; os.makedirs(out, exist_ok=True)
upm = font["head"].unitsPerEm; cap = font["OS/2"].sCapHeight
gs = font.getGlyphSet(); cmap = font.getBestCmap(); hmtx = font["hmtx"]

TEAL, TEAL_D, ORANGE, INK, INK_D = "#0E7C86", "#3FB8C1", "#F28C28", "#14272A", "#E4EEEF"

def simbolo(m, a):
    return f'''<g fill="none" stroke="{m}" stroke-linecap="round" opacity=".45" stroke-width="4.5"><path d="M64 72 L64 20 M64 72 L22 56 M64 72 L106 56 M64 72 L22 106 M64 72 L106 106"/></g>
<path d="M22 106 V56 L64 20 L106 56 V106 Z" fill="none" stroke="{m}" stroke-width="7" stroke-linejoin="round"/>
<g fill="{m}"><circle cx="64" cy="20" r="9"/><circle cx="22" cy="56" r="9"/><circle cx="106" cy="56" r="9"/><circle cx="22" cy="106" r="9"/><circle cx="106" cy="106" r="9"/></g>
<circle cx="64" cy="72" r="14" fill="{a}"/>'''

def wifi(a):  # coordinate 0..24, punto in basso al centro (12,20)
    return f'''<circle cx="12" cy="20" r="2.4" fill="{a}"/><path d="M7.8 15.8 A6 6 0 0 1 16.2 15.8 M4.2 12.2 A11 11 0 0 1 19.8 12.2 M0.7 8.7 A16 16 0 0 1 23.3 8.7" fill="none" stroke="{a}" stroke-width="2.6" stroke-linecap="round"/>'''

def testo(s, size, x0, base):
    sc = size / upm; ls = -0.01 * size; x = x0; parts = []
    for ch in s:
        g = cmap[ord(ch)]; pen = SVGPathPen(gs)
        gs[g].draw(TransformPen(pen, (sc, 0, 0, -sc, x, base)))
        d = pen.getCommands()
        if d: parts.append(d)
        x += hmtx[g][0] * sc + ls
    return " ".join(parts), x - ls

def svg(w, h, body, bg=None, vb=None):
    r = f'<rect width="100%" height="100%" fill="{bg}"/>' if bg else ""
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb or f"0 0 {w} {h}"}" width="{w}" height="{h}">{r}{body}</svg>\n'

def scrivi(nome, txt):
    open(os.path.join(out, nome), "w").write(txt)

# simbolo da solo (margine 4 per i cerchi)
for suf, m in (("", TEAL), ("-scuro", TEAL_D)):
    scrivi(f"simbolo{suf}.svg", svg(128, 128, simbolo(m, ORANGE), vb="0 0 128 128"))

# logo orizzontale: simbolo 128, scritta come nella bozza (icona 58 px, testo 28 px, distanza 14 px)
size = 28 * 128 / 58; gap = 14 * 128 / 58
capH = cap / upm * size; base = 64 + capH / 2
def logo(m, ink):
    d, xe = testo("ESP-NOW Home", size, 128 + gap, base)
    wh = 0.69 * size; s = wh / 20.6          # wifi ritagliato: viewBox y 2.6..23.2 (20.6), x -0.6..24.6
    wx = xe + 0.18 * size + 0.6 * s; wy = base - 23.2 * s
    body = simbolo(m, ORANGE) + f'<path d="{d}" fill="{ink}"/>' + f'<g transform="translate({wx:.2f} {wy:.2f}) scale({s:.4f})">{wifi(ORANGE)}</g>'
    W = wx + 24.6 * s + 4
    return body, W
for suf, m, ink in (("", TEAL, INK), ("-scuro", TEAL_D, INK_D)):
    body, W = logo(m, ink)
    scrivi(f"logo{suf}.svg", svg(round(W), 128, body, vb=f"0 0 {W:.1f} 128"))

# favicon e icona dell'app (casa bianca su riquadro arrotondato blu petrolio)
scrivi("favicon.svg", svg(128, 128, simbolo(TEAL, ORANGE)))
icona = f'<rect width="128" height="128" rx="28" fill="{TEAL}"/><g transform="translate(19.2 19.2) scale(.7)">{simbolo("#FFFFFF", ORANGE)}</g>'
scrivi("icona-app.svg", svg(128, 128, icona))
for n, px in (("icona-app-512.png", 512), ("icona-app-192.png", 192), ("apple-touch-icon.png", 180)):
    cairosvg.svg2png(bytestring=svg(128, 128, icona).encode(), write_to=os.path.join(out, n), output_width=px, output_height=px)
cairosvg.svg2png(bytestring=svg(128, 128, simbolo(TEAL, ORANGE)).encode(), write_to=os.path.join(out, "favicon-32.png"), output_width=32, output_height=32)

# anteprima per i social di GitHub 1280x640: logo centrato su sfondo chiaro
body, W = logo(TEAL, INK)
k = 1000 / W
prev = f'<rect width="1280" height="640" fill="#F5F8F8"/><g transform="translate({(1280-W*k)/2:.1f} {(640-128*k)/2 - 30:.1f}) scale({k:.4f})">{body}</g>'
d2, x2 = testo("Domotica locale su ESP32 · ESP-NOW · niente cloud", 34, 0, 0)
prev += f'<path d="{d2}" fill="#5A6E71" transform="translate({(1280-x2)/2:.1f} {(640+128*k)/2 + 40:.1f})"/>'
scrivi("anteprima-social.svg", svg(1280, 640, prev))
cairosvg.svg2png(bytestring=svg(1280, 640, prev).encode(), write_to=os.path.join(out, "anteprima-social.png"))
cairosvg.svg2png(url=os.path.join(out, "logo.svg"), write_to=os.path.join(out, "logo.png"), output_height=256)
print("ok", round(W, 1))
