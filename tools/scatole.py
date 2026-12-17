#!/usr/bin/env python3
"""Rifà case/overview.png e case/overview.it.png: tutte le scatole stampabili alla stessa scala.

Viste con OpenSCAD (ortografiche, stessa distanza = stessa scala), ritagliate e montate in una pagina HTML fotografata
con Playwright + Chromium (come tools/screenshot.py). Uso: python tools/scatole.py
Una scatola nuova: aggiungila a VISTE e ai testi di T (stessa chiave).
"""
import asyncio, json, os, subprocess, tempfile
from PIL import Image, ImageChops
from playwright.async_api import async_playwright

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = tempfile.mkdtemp(prefix="scatole-")
SFONDO = (248, 250, 250)
K = 0.40   # pixel dell'immagine finale per pixel della vista
# chiave: (file .scad, rotazione della camera x, z, parametri -D); px per mm uguali per tutte (distanza / larghezza)
VISTE = {
    "main": ("Main box/main_box.scad", 60, 35, ["apertura=35"]),
    "c3": ("C3 node/c3_node.scad", 60, 35, []),
    "c3b": ("C3 node/c3_node_battery.scad", 60, 35, []),
    "mot": ("Motor node/motor_node.scad", 60, 35, []),
    "s3": ("S3 camera/s3_camera.scad", 120, 35, []),   # da sotto: l'obiettivo è sulla faccia di sotto
    "stamp": ("Printer box/printer_box.scad", 60, 35, []),
    "rele": ("ESP-01S relay/esp01s_relay.scad", 60, 35, ['scheda="esp01s"']),
    "relelc": ("ESP-01S relay/esp01s_relay.scad", 60, 35, ['scheda="lc"']),
}
SCHEMA = {"name": "Panoramica", "index": 1900, "show-in-gui": False, "colors": {
    "background": "#f8fafa", "axes-color": "#181818", "opencsg-face-front": "#b4b4b4",
    "opencsg-face-back": "#f5871f", "cgal-face-front": "#b4b4b4", "cgal-face-back": "#eab700",
    "cgal-face-2d": "#718c00", "cgal-edge-front": "#4d4d4c", "cgal-edge-back": "#4d4d4c",
    "cgal-edge-2d": "#c82829", "crosshair": "#8959a8"}}


def viste():
    cs = os.path.expanduser("~/.config/OpenSCAD/color-schemes/render")
    os.makedirs(cs, exist_ok=True)
    with open(os.path.join(cs, "panoramica.json"), "w") as f:
        json.dump(SCHEMA, f)
    for n, (scad, rx, rz, par) in VISTE.items():
        out = f"{D}/{n}.png"
        cmd = ["openscad", "-o", out, "--imgsize=6000,5000", "--projection=o", "--autocenter",
               f"--camera=0,0,0,{rx},0,{rz},1050", "--colorscheme=Panoramica"]
        for p in par:
            cmd += ["-D", p]
        subprocess.run(cmd + [os.path.join(R, "case", scad)], check=True, capture_output=True)
        im = Image.open(out).convert("RGB")
        bb = ImageChops.difference(im, Image.new("RGB", im.size, SFONDO)).point(lambda v: 255 if v > 6 else 0).getbbox()
        im.crop(bb).save(f"{D}/{n}_c.png")
        print(n, bb)


def img(n):
    w = round(Image.open(f"{D}/{n}_c.png").width * K)
    return f'<img src="file://{D}/{n}_c.png" style="width:{w}px">'


T={'en':dict(t='3D-printable enclosures',s='All at the same scale · parametric OpenSCAD',items=[
  ('main','Main box','ESP rete + radio, 18650 UPS, fan','116 × 138 × 46 mm'),
  ('stamp','3D printer box','S2 Mini + microSD, 7-12 V input','72 × 87 × 38 mm'),
  ('mot','Motor node','C3 + ULN2003 for 28BYJ-48','73 × 49 × 33 mm'),
  ('c3','C3 node (USB)','sockets for external sensors on the lid','68 × 38 × 30 mm'),
  ('c3b','C3 node, battery','flat LiPo under the board','41 × 43 × 25 mm'),
  ('s3','S3 camera','ESP32-S3-CAM, 2-finger mount','69 × 42 × 16 mm'),
  (('rele','relelc'),'ESP-01S relays','two boards, wires in from the front','55 × 35 × 28 · 66 × 38 × 29 mm')]),
 'it':dict(t='Contenitori stampabili in 3D',s='Tutti alla stessa scala · OpenSCAD parametrico',items=[
  ('main','Scatola principale','ESP rete + radio, UPS 18650, ventola','116 × 138 × 46 mm'),
  ('stamp','Scatola della stampante 3D','S2 Mini + microSD, ingresso 7-12 V','72 × 87 × 38 mm'),
  ('mot','Nodo motore','C3 + ULN2003 per 28BYJ-48','73 × 49 × 33 mm'),
  ('c3','Nodo C3 (USB)','prese per i sensori esterni sul coperchio','68 × 38 × 30 mm'),
  ('c3b','Nodo C3 a batteria','LiPo piatta sotto la scheda','41 × 43 × 25 mm'),
  ('s3','Telecamera S3','ESP32-S3-CAM, attacco a 2 dita','69 × 42 × 16 mm'),
  (('rele','relelc'),'Relè ESP-01S','due basette, fili dal davanti','55 × 35 × 28 · 66 × 38 × 29 mm')])}
def pagina(L):
    t=T[L]; righe=[t['items'][:3],t['items'][3:]]
    h='''<html><head><style>body{margin:0;background:#f8fafa;font-family:"DejaVu Sans",sans-serif;color:#14272A;width:2400px}
    header{display:flex;justify-content:space-between;align-items:center;margin:0 70px;padding:50px 0 24px;border-bottom:3px solid #d5e4e5}
    header .t{text-align:right}header h1{margin:0;font-size:56px}header p{margin:6px 0 0;font-size:30px;color:#5b6b6d}
    .riga{display:flex;justify-content:space-around;align-items:flex-end;padding:50px 40px 10px}
    .el{text-align:center}.im{display:flex;gap:40px;align-items:flex-end;justify-content:center}
    h2{color:#0E7C86;font-size:40px;margin:22px 0 8px}.d{font-size:26px;color:#5b6b6d}.m{font-size:28px;font-weight:bold;margin-top:8px}
    </style></head><body><header><img src="file://'''+R+'''/logo/logo.svg" style="height:80px"><div class="t"><h1>'''+t['t']+'</h1><p>'+t['s']+'</p></div></header>'
    for r in righe:
        h+='<div class="riga">'
        for n,ti,de,mi in r:
            ims=''.join(img(x) for x in (n if isinstance(n,tuple) else (n,)))
            h+=f'<div class="el"><div class="im">{ims}</div><h2>{ti}</h2><div class="d">{de}</div><div class="m">{mi}</div></div>'
        h+='</div>'
    return h+'<div style="height:40px"></div></body></html>'


async def main():
    viste()
    async with async_playwright() as p:
        b = await p.chromium.launch(args=["--allow-file-access-from-files"])
        pg = await b.new_page(viewport={"width": 2400, "height": 1000})
        for L, out in (("en", "overview.png"), ("it", "overview.it.png")):
            with open(f"{D}/o_{L}.html", "w") as f:
                f.write(pagina(L))
            await pg.goto(f"file://{D}/o_{L}.html")
            await pg.wait_for_timeout(300)
            await pg.screenshot(path=os.path.join(R, "case", out), full_page=True)
            print("case/" + out)
        await b.close()

asyncio.run(main())
