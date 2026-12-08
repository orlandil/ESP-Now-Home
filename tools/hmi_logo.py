#!/usr/bin/env python3
"""Logo per lo schermo di riposo dell'HMI: logo/logo-scuro.svg (versione per sfondi scuri) disegnato da Chromium
(Playwright, come tools/screenshot.py) alla larghezza voluta, con lo sfondo trasparente, e scritto in
src/hmi/logo_data.h come immagine LVGL ARGB8888.

    python tools/hmi_logo.py [larghezza in px, di serie 200]
"""
import io, pathlib, sys
from PIL import Image
from playwright.sync_api import sync_playwright

QUI = pathlib.Path(__file__).resolve().parent.parent
L = int(sys.argv[1]) if len(sys.argv) > 1 else 200
svg = (QUI / "logo/logo-scuro.svg").read_text()
vb = [float(x) for x in svg.split('viewBox="')[1].split('"')[0].split()]
A = round(L * vb[3] / vb[2])
html = f'<html><body style="margin:0;background:transparent"><div style="width:{L}px;height:{A}px">{svg}</div>' \
       f'<style>svg{{width:{L}px;height:{A}px;display:block}}</style></body></html>'
with sync_playwright() as pw:
    b = pw.chromium.launch()
    p = b.new_page(viewport={"width": L, "height": A}, device_scale_factor=1)
    p.set_content(html)
    png = p.screenshot(omit_background=True, clip={"x": 0, "y": 0, "width": L, "height": A})
    b.close()
im = Image.open(io.BytesIO(png)).convert("RGBA")
dati = bytearray()
for r, g, bl, a in im.getdata():
    dati += bytes((bl, g, r, a))  # ARGB8888 di LVGL in memoria: B, G, R, A
righe = ",\n".join("  " + ",".join(str(x) for x in dati[i:i + 32]) for i in range(0, len(dati), 32))
(QUI / "src/hmi/logo_data.h").write_text(f"""// Generato da tools/hmi_logo.py da logo/logo-scuro.svg: non modificare a mano.
#pragma once
#include "lvgl.h"

static const uint8_t LOGO_PX[] = {{
{righe}
}};
static const lv_image_dsc_t LOGO_SCURO = {{
  .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_ARGB8888, .flags = 0, .w = {L}, .h = {A}, .stride = {L * 4}}},
  .data_size = sizeof(LOGO_PX),
  .data = LOGO_PX,
}};
""")
print(f"src/hmi/logo_data.h: {L} x {A}, {len(dati)} byte")
