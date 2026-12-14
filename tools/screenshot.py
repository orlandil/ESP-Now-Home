# Schermate della pagina web per il README, con un ESP rete simulato (dispositivi di esempio, nessun dato reale).
# Uso: python3 tools/screenshot.py . docs/screenshot   (serve: pip install playwright pillow; playwright install chromium)
import sys, os, io, json, time, math, random, copy, datetime as dt
from urllib.parse import urlparse, parse_qs
from PIL import Image, ImageDraw, ImageFilter
from playwright.sync_api import sync_playwright

ROOT, OUT = sys.argv[1], sys.argv[2]; os.makedirs(OUT, exist_ok=True)
DATA = os.path.join(ROOT, "data"); BASE = "http://esp-now-home.local"
NOW = int(time.time())

def ore_finte(cond, lo, hi, prob, vento):
    """24 ore d'esempio per il dettaglio del meteo: [temperatura, condizione, probabilità, mm, vento]."""
    import math
    ore = []
    for h in range(24):
        t = lo + (hi - lo) * max(0.0, math.sin((h - 7) / 16 * math.pi)) if 7 <= h <= 23 else lo + (h % 7) * 0.1
        notte = h < 7 or h >= 17
        c = "clear-night" if notte and cond == "sunny" else cond
        if c == "rainy" and not 10 <= h <= 18: c = "cloudy"
        p = prob if 10 <= h <= 18 else prob // 4
        ore.append([round(t, 1), c, p, 0.8 if c == "rainy" else 0, vento - 6 + (h % 5) * 2])
    return ore

# MAC finto ma plausibile per il dispositivo i
def mac(i): return f"24:6F:28:1A:{i:02X}:{(i*37)%256:02X}"
nodes = [
  dict(id=1, name="Luce soggiorno", room="Soggiorno", type="rele", typeId=1, channels=1, status="online", rssi=-52, ago=12, on=[True], powerOn="ultimo", alexa=True),
  dict(id=2, name="Lampada lettura", room="Soggiorno", type="rele", typeId=1, channels=1, status="online", rssi=-61, ago=40, on=[False], powerOn="spento", alexa=True),
  dict(id=3, name="Clima soggiorno", room="Soggiorno", type="sensori", typeId=6, channels=1, status="online", rssi=-58, ago=95, temp=21.4, hum=48,
       meas=dict(temp=21.4, hum=48, press=1016.3, co2=640, sound=12), sensors=["AHT20", "BMP280", "SCD4x", "MAX4466"]),
  dict(id=4, name="Luci cucina", room="Cucina", type="rele", typeId=1, channels=2, status="online", rssi=-49, ago=8, on=[True, False], powerOn="ultimo", alexa=True),
  dict(id=5, name="Finestra cucina", room="Cucina", type="contatto", typeId=4, channels=1, status="online", rssi=-66, ago=210, active=False, since=5400, battery=True, batt=3810, lowBatt=False),
  dict(id=6, name="Porta ingresso", room="Ingresso", type="contatto", typeId=4, channels=1, status="online", rssi=-55, ago=30, active=True, since=42, battery=True, batt=3700, lowBatt=False),
  dict(id=7, name="Movimento corridoio", room="Ingresso", type="PIR", typeId=3, channels=1, status="online", rssi=-63, ago=15, active=True, since=4),
  dict(id=8, name="Telecamera ingresso", room="Ingresso", type="telecamera", typeId=5, channels=0, status="online", rssi=-50, ago=20, wifi=True, ip="192.168.1.51", camKey="0123456789abcdef0123456789abcdef", active=False, since=600,
       sd=dict(ok=True, mb=30436, usata=884, giorni=5, dal=20261205, logKb=99, tipo="SDHC/SDXC")),
  dict(id=9, name="Meteo giardino", room="Esterno", type="sensori", typeId=6, channels=1, status="online", rssi=-74, ago=160, temp=7.8, hum=81,
       meas=dict(temp=7.8, hum=81, press=1015.9, lux=1240, temp2=11.6), sensors=["SHT4x", "BMP280", "BH1750", "DS18B20"], battery=True, batt=3350, lowBatt=True),
  dict(id=10, name="Luci giardino", room="Esterno", type="rele", typeId=1, channels=1, status="online", rssi=-70, ago=25, on=[False], powerOn="spento", alexa=True),
  dict(id=12, name="Tenda soggiorno", room="Soggiorno", type="motore", typeId=7, channels=1, status="online", rssi=-56, ago=5,
       pos=35, target=80, moving=1, calibrated=True, uncertain=False, endstop=True, ends=3, atClosed=False, atOpen=False, autocal=False, reversed=False, steps=5017, travel=14336, speed=600, alexa=True),
  dict(id=11, name="Abat-jour", room="Studio", type="rele", typeId=1, channels=1, status="offline", alexa=True),
  dict(id=13, name="Termosifone", room="Soggiorno", type="termostato", typeId=8, channels=1, status="online", rssi=-57, ago=20, alexa=True,
       thermo=dict(src=3, kind="temp", srcTemp=21.4, on=True, mode="auto", cool=False, tempOk=True, temp=21.4, set=21.5, hyst=0.5)),
  dict(id=14, name="Stampante 3D", room="Studio", type="stampante 3D", typeId=9, channels=0, status="online", rssi=-54, ago=10, wifi=True, ip="192.168.1.53",
       stampa=dict(fase="stampa", file="supporto_telefono.gcode", pct=37.4, sec=2710, manca=4380, ugello=215.2, ugelloObj=215, piatto=60.1, piattoObj=60,
                   vel=100, flu=100, risponde=True, usb=True)),
]
for n in nodes: n["mac"] = mac(n["id"])
# rete a maglia: i nodi radio a corrente ripetono, le luci del giardino passano dalle luci della cucina
for n in nodes:
    if n.get("wifi"): continue
    n["mesh"] = dict(via=0, route=0, link=100 if n["status"] == "online" else 72)
    if not n.get("battery") and n["typeId"] in (1, 6, 7, 8): n["mesh"]["repeater"] = True
nodes[[n["id"] for n in nodes].index(10)]["mesh"].update(via=4, viaName="Luci cucina", link=96)
snapshot = dict(evt="snapshot", nodes=nodes, info=True,
  pair=dict(open=False, left=0, found=[]),
  wifi=dict(configured=True, ssid="CasaMia", connected=True, ip="192.168.1.50", rssi=-48, host="esp-now-home.local", apSsid="ESP-NOW-Home", apPass="k7mp-xq4r-2tzw",
            mac="24:6F:28:00:00:01", radioMac="24:6F:28:00:00:02", ap=False, uptime=273600, reset="accensione", heap=152000),
  defaultPin=False, ota=dict(active=False),
  casa=dict(label="Bologna", lat=44.494, lon=11.343, timeOk=True, now=NOW, sunrise="07:22", sunset="16:41", auto=True),
  meteo=dict(ok=True, ora=NOW - 1200, attuale=dict(temp=8.4, cond="partlycloudy", codice=2), testo="partlycloudy;3;11|rainy;5;9|sunny;2;12",
             giorni=[dict(data=dt.date.fromtimestamp(NOW + 86400 * k).isoformat(), cond=c, codice=w, min=lo, max=hi, pioggia=p,
                          mm=mm, vento=v, uv=uv, alba="07:3%d" % k, tramonto="16:4%d" % k, ore=ore_finte(c, lo, hi, p, v))
                     for k, (c, w, lo, hi, p, mm, v, uv) in enumerate([("partlycloudy", 2, 3.2, 11.4, 10, 0, 14, 2.1),
                                                                     ("rainy", 61, 5.1, 9.3, 80, 6.4, 28, 0.8), ("sunny", 0, 1.8, 12.0, 0, 0, 9, 2.6)])]),
  calendario=dict(mese=dt.date.fromtimestamp(NOW).strftime("%Y-%m"), calendari="Famiglia;#44739e|Compleanni;#e67e22",
                  eventi="0|3|3|18:00-19:00|Palestra|\n1|10|10||Compleanno di Marta|\n0|21|23||Montagna|Rifugio",
                  fonti=[dict(id=1, nome="Famiglia", colore="#44739e", url="webcal://p00-caldav.icloud.com/published/2/esempio", ok=True, n=2, ora=NOW - 300),
                         dict(id=2, nome="Compleanni", colore="#e67e22", url="", file=True, ok=True, n=1, ora=NOW - 300)]),
  script=dict(attivo=True, salvato=True),
  alexa=dict(on=True, echos=["192.168.1.60"]),
  telegram=dict(on=True, hasToken=True, notif=31, bot="casa_esempio_bot", errore="", chats=[dict(id=123456789, nome="Mario")], link=0, inviati=42, ricevuti=7, persi=0),
  ha=dict(on=False, host="homeassistant.local", port=8123, hasToken=False, stato="spento", entita=0, max=48),
  extcams=[dict(id=1, name="Telecamera giardino", room="Esterno", foto="http://192.168.1.52:8081/", live="http://192.168.1.52:8080/")],
  fan=dict(temp=48.3, on=False, mode="auto", onC=55, offC=47, pin=21),
  alim=dict(on=True, batt=True, pinIn=4, pinBat=5, blackout=1, sonno=True, soglia=3.3, vIn=5.08, corrente=True, da=7260, vBat=4.12, pct=93),
  sd=dict(ok=True, tipo="SDHC/SDXC", schedaMb=31914, mb=31880, liberiMb=31402, dal="2026-06-02", dalMese="2026-05", scritte=148230, persi=0,
          copiaScript=dt.datetime.fromtimestamp(NOW - 86400 * 2).strftime("%Y-%m-%d 18:42:05"),
          cancella=dict(attiva=False, righe=0, fatte=0)))
# entità di un Home Assistant finto (Impostazioni -> Collegamenti -> Home Assistant -> Aggiungi)
ha_voci = [dict(e="light.portico", n="Luce portico", s="off", t="rele"), dict(e="switch.presa_tv", n="Presa TV", s="on", t="rele"),
           dict(e="binary_sensor.porta_garage", n="Porta garage", s="off", t="contatto"),
           dict(e="binary_sensor.movimento_scale", n="Movimento scale", s="off", t="pir"),
           dict(e="sensor.camera_temperatura", n="Camera temperatura", s="19.6", u="°C", t="sensori", k="temp"),
           dict(e="sensor.camera_umidita", n="Camera umidità", s="52", u="%", t="sensori", k="hum")]
pair_open = dict(evt="pair", pair=dict(open=True, left=47, found=[
  dict(n=0, mac="24:6F:28:1A:20:A4", type="sensori", channels=1, rssi=-57),
  dict(n=1, mac="24:6F:28:1A:21:C9", type="rele", channels=4, rssi=-64, via="Luci cucina")]))

SCRIPT = """// Automazioni di casa: girano sull'ESP rete 10 volte al secondo.
// Le funzioni sono descritte nell'aiuto (?).

// Corridoio: con il movimento, se è buio, luce accesa per 3 minuti
if (quando(movimento("Movimento corridoio")) && buio(0))
  accendi_per("Luce soggiorno", 180);

// Porta d'ingresso aperta di notte: avviso sulla pagina
if (quando(aperto("Porta ingresso")) && tra(23, 0, 6, 0))
  avviso("Porta d'ingresso aperta alle %02d:%02d", ora(), minuto());

// Luci del giardino: dal tramonto alle 23:30
if (quando(dopo_tramonto(0))) accendi("Luci giardino");
if (alle(23, 30)) spegni("Luci giardino");

// Fuori fa freddo: avviso una volta sola
if (quando(temperatura("Meteo giardino") < 3))
  avviso("Fuori %.1f gradi: attenzione al ghiaccio", temperatura("Meteo giardino"));
"""

# Foto finta di una stanza (Pillow), servita come immagine delle telecamere
def camera_jpeg():
    w, h = 800, 600
    im = Image.new("RGB", (w, h), (0, 0, 0)); d = ImageDraw.Draw(im)
    for y in range(h):  # parete e pavimento
        c = (196 - y // 12, 188 - y // 12, 176 - y // 12) if y < 400 else (120 - (y - 400) // 8, 98 - (y - 400) // 10, 80 - (y - 400) // 12)
        d.line([(0, y), (w, y)], fill=c)
    d.rectangle([300, 120, 470, 400], fill=(122, 86, 58)); d.rectangle([312, 132, 458, 400], fill=(140, 100, 68))
    d.ellipse([440, 260, 452, 272], fill=(210, 190, 120))
    d.rectangle([560, 150, 720, 290], fill=(170, 200, 220)); d.rectangle([560, 150, 720, 290], outline=(240, 240, 240), width=8)
    d.rectangle([90, 300, 230, 400], fill=(80, 96, 90)); d.rectangle([60, 250, 120, 400], fill=(70, 120, 80))
    im = im.filter(ImageFilter.GaussianBlur(1.2)); d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 260, 34], fill=(0, 0, 0)); d.text((10, 10), time.strftime("%d/%m/%Y  %H:%M:%S"), fill=(255, 255, 255))
    b = io.BytesIO(); im.save(b, "JPEG", quality=85); return b.getvalue()
JPG = camera_jpeg()

# Richieste HTTP della pagina: file da data/, script delle automazioni, file della microSD simulata
def static(route):
    path = route.request.url.split(BASE, 1)[1].split("?")[0]
    if path == "/auto": return route.fulfill(status=200, content_type="text/plain", body=SCRIPT)
    if path == "/calendario/file":     # file .ics di un calendario
        for f in snapshot["calendario"]["fonti"]:
            if f["id"] == int(parse_qs(urlparse(route.request.url).query)["id"][0]): f["file"] = True
        return route.fulfill(status=200, content_type="application/json", body='{"ok":true}')
    if path == "/storico/file":
        body = sd_file(parse_qs(urlparse(route.request.url).query)["p"][0])
        return route.fulfill(status=200 if body is not None else 404, content_type="text/csv", body=body or "")
    f = os.path.join(DATA, "index.html" if path in ("", "/") else path.lstrip("/"))
    if not os.path.isfile(f): return route.fulfill(status=404, body="")
    ct = {"html": "text/html", "svg": "image/svg+xml", "png": "image/png", "json": "application/json"}.get(f.rsplit(".", 1)[-1], "application/octet-stream")
    route.fulfill(status=200, content_type=ct, body=open(f, "rb").read())

# ---- microSD simulata (storico.h): misure ogni 5 minuti, medie orarie, eventi ----
SERIE = {3: ["temp", "hum", "press", "co2", "sound"], 9: ["temp", "hum", "press", "lux", "temp2", "batt"]}
# Valore inventato ma realistico della misura k del nodo nid all'istante t (giorno/notte, rumore ripetibile)
def valore(nid, k, t):
    h = (t / 3600) % 24; g = t / 86400
    giorno = math.sin((h - 9) / 24 * 2 * math.pi)        # massimo nel primo pomeriggio
    r = random.Random(int(t // 300) * 31 + nid * 7 + len(k)).uniform(-1, 1)
    if k == "temp":  return (20.5 + 1.2 * giorno + 0.8 * math.sin(g / 5) if nid == 3 else 8 + 5 * giorno + 4 * math.sin(g / 9)) + 0.15 * r
    if k == "hum":   return (47 - 4 * giorno if nid == 3 else 78 - 15 * giorno) + 1.5 * r
    if k == "press": return 1015 + 6 * math.sin(g / 3) + 0.2 * r
    if k == "co2":   return 520 + (380 if 7 <= h < 9 or 19 <= h < 23 else 60) + 40 * r
    if k == "sound": return max(2, (14 if 7 <= h < 23 else 3) + 4 * r)
    if k == "lux":   return max(0, 9000 * giorno) + 30 * abs(r)
    if k == "temp2": return 11.5 + 0.6 * math.sin(g / 7) + 0.05 * r
    if k == "batt":  return 3.42 - 0.0004 * ((NOW - t) / -3600) + 0.005 * r
DEC = dict(temp=2, temp2=2, batt=2, co2=0)
# Numero come lo scrive l'ESP rete nei CSV (virgola decimale)
def num(k, v): return f"{v:.{DEC.get(k, 1)}f}".replace(".", ",")
# Contenuto di un file della microSD simulata (eventi, misure a 5 minuti, medie orarie, script)
def sd_file(path):
    parts = path.split("/")
    if parts[0] == "script": return SCRIPT
    if parts[0] == "eventi":
        if parts[1] != dt.date.fromtimestamp(NOW).strftime("%Y-%m.csv"): return None
        righe = ["data;tipo;id;nome;testo"]
        ev = [(-86400 * 6 - 3000, "avvio", "", "", "accensione"), (-86400 * 4 - 600, "offline", 11, "Abat-jour", ""),
              (-86400 * 3 - 7200, "batteria", 9, "Meteo giardino", "3,35 V"), (-86400 * 2 - 5000, "aperto", 5, "Finestra cucina", ""),
              (-86400 * 2 - 4100, "chiuso", 5, "Finestra cucina", ""), (-86400 - 900, "avviso", "", "", "Fuori 2.8 gradi: attenzione al ghiaccio"),
              (-7300, "movimento", 7, "Movimento corridoio", ""), (-5400, "aperto", 6, "Porta ingresso", ""), (-5350, "chiuso", 6, "Porta ingresso", ""),
              (-3600, "errore", 11, "Abat-jour", "non risponde"), (-1800, "movimento", 8, "Telecamera ingresso", ""),
              (-600, "movimento", 7, "Movimento corridoio", ""), (-42, "aperto", 6, "Porta ingresso", "")]
        for d, tipo, i, nome, testo in ev:
            if NOW + d < NOW - (dt.datetime.fromtimestamp(NOW).day - 1) * 86400 - 86400: continue
            righe.append(f"{dt.datetime.fromtimestamp(NOW + d):%Y-%m-%d %H:%M:%S};{tipo};{i};{nome};{testo}")
        return "\n".join(righe) + "\n"
    nid = next((n["id"] for n in nodes if n["mac"].replace(":", "") == parts[1]), 0)
    if nid not in SERIE: return None
    cols = SERIE[nid]
    if parts[2].startswith("ore-"):
        y, m = map(int, parts[2][4:11].split("-"))
        t0 = int(dt.datetime(y, m, 1).timestamp()); righe = ["data;ora;" + ";".join(f"{k}_min;{k}_med;{k}_max" for k in cols)]
        for t in range(t0, min(NOW, int(dt.datetime(y + m // 12, m % 12 + 1, 1).timestamp())), 3600):
            if t < NOW - 200 * 86400: continue
            c = []
            for k in cols:
                v = [valore(nid, k, t + s) for s in range(0, 3600, 300)]
                c += [num(k, min(v)), num(k, sum(v) / len(v)), num(k, max(v))]
            righe.append(f"{dt.datetime.fromtimestamp(t):%Y-%m-%d};{dt.datetime.fromtimestamp(t).hour:02d};" + ";".join(c))
        return "\n".join(righe) + "\n"
    giorno = dt.datetime.strptime(parts[2][:10], "%Y-%m-%d"); t0 = int(giorno.timestamp())
    righe = ["ora;" + ";".join(cols)]
    for t in range(t0, min(NOW, t0 + 86400), 300):
        if nid == 9 and NOW - 86400 * 3 < t < NOW - 86400 * 3 + 5400: continue   # buco: sensore fuori portata
        righe.append(f"{dt.datetime.fromtimestamp(t):%H:%M};" + ";".join(num(k, valore(nid, k, t)) for k in cols))
    return "\n".join(righe) + "\n"

# ESP rete simulata sul WebSocket: risponde a auth/set/pair/accept/thermo... e manda gli eventi come quella vera
def ws_handler(ws):
    def on_msg(m):
        c = json.loads(m)
        if c.get("cmd") == "auth":
            ws.send(json.dumps(dict(evt="auth", ok=True, token="demo"))); ws.send(json.dumps(snapshot))
        elif c.get("cmd") == "info":     # dati delle impostazioni, ogni 5 s con la finestra aperta
            ws.send(json.dumps(dict(evt="info", mqtt=snapshot.get("mqtt", {}), **{k: snapshot[k] for k in ("wifi", "casa", "fan", "alim", "sd")})))
        elif c.get("cmd") == "pair":
            ws.send(json.dumps(pair_open))
        elif c.get("cmd") == "set":      # relè: applica e rimanda il nodo (per la GIF del README)
            n = next(x for x in nodes if x["id"] == c["id"]); n["on"][c.get("ch", 0)] = bool(c.get("on"))
            ws.send(json.dumps(dict(evt="node", node=n)))
        elif c.get("cmd") in ("extcam", "extcam_del"):   # telecamere di altri sistemi
            ext = snapshot["extcams"]
            if c["cmd"] == "extcam_del": ext[:] = [x for x in ext if x["id"] != c["id"]]
            else:
                i = c["id"] or max([x["id"] for x in ext] or [0]) + 1
                ext[:] = [x for x in ext if x["id"] != i] + [dict(id=i, name=c["name"], room=c["room"], foto=c["foto"], live=c["live"])]
            ws.send(json.dumps(dict(evt="extcams", extcams=ext)))
        elif c.get("cmd") in ("calendario", "calendario_del"):   # calendari degli HMI, uno per volta
            fonti = snapshot["calendario"]["fonti"]
            if c["cmd"] == "calendario_del": fonti[:] = [x for x in fonti if x["id"] != c["id"]]
            else:
                f = {k: c[k] for k in ("id", "nome", "colore", "url")}
                f["id"] = f["id"] or max([x["id"] for x in fonti] + [0]) + 1
                vecchia = next((x for x in fonti if x["id"] == f["id"]), {})
                if not f["url"]: f["file"] = vecchia.get("file", False)
                fonti[:] = [x for x in fonti if x["id"] != f["id"]] + [dict(vecchia, **f)]
            ws.send(json.dumps(dict(evt="calendario", calendario=snapshot["calendario"])))
        elif c.get("cmd") == "thermo":   # termostato: applica il comando e rimanda il nodo
            n = next(x for x in nodes if x["id"] == c["id"]); t = n["thermo"]
            for k in ("mode", "set", "hyst", "cool", "src", "kind"):
                if k in c: t[k] = c[k]
            t["on"] = t["mode"] == "on" or (t["mode"] == "auto" and t["temp"] < t["set"])
            ws.send(json.dumps(dict(evt="node", node=n)))
        elif c.get("cmd") == "stampante":   # stampante 3D: velocità e pausa
            n = next(x for x in nodes if x["id"] == c["id"]); st = n["stampa"]
            if "vel" in c: st["vel"] = c["vel"]
            if "pausa" in c: st["fase"] = "pausa" if c["pausa"] else "stampa"
            ws.send(json.dumps(dict(evt="node", node=n)))
        elif c.get("cmd") == "storico_cancella":   # eventi dello storico: finta cancellazione, esito con l'evento "sd"
            canc = snapshot["sd"]["cancella"]; canc.update(righe=3, fatte=canc["fatte"] + 1)
            ws.send(json.dumps(dict(evt="sd", sd=snapshot["sd"])))
        elif c.get("cmd") == "ordine":   # ordine di stanze e dispositivi
            o = snapshot.setdefault("ordine", dict(disp=[], stanze=[]))
            for k in ("disp", "stanze"):
                if k in c: o[k] = c[k]
            ws.send(json.dumps(dict(evt="ordine", ordine=o)))
        elif c.get("cmd") == "ha":       # Home Assistant: con il token si "collega" subito
            h = snapshot["ha"]; h.update(on=c["on"], host=c["host"], port=c["port"], hasToken=h["hasToken"] or bool(c.get("token")))
            h.update(stato="collegato" if h["on"] and h["hasToken"] else "spento", versione="2026.12.1")
            ws.send(json.dumps(dict(evt="ha", ha=h)))
        elif c.get("cmd") == "ha_elenco":
            ws.send(json.dumps(dict(evt="ha_elenco", ok=True, voci=ha_voci)))
        elif c.get("cmd") == "ha_aggiungi":
            v = next(x for x in ha_voci if x["e"] == c["entity"])
            if c.get("to"):
                n = next(x for x in nodes if x["id"] == c["to"]); n["ha"].append(v["e"]); n["meas"][v["k"]] = float(v["s"])
            else:
                tid = dict(rele=1, pir=3, contatto=4, sensori=6)[v["t"]]
                n = dict(id=max(x["id"] for x in nodes) + 1, name=c["name"] or v["n"], room=c["room"], type=dict(rele="rele", pir="PIR", contatto="contatto", sensori="sensori")[v["t"]],
                         typeId=tid, channels=1 if tid == 1 else 0, status="online", ago=1, wifi=True, ha=[v["e"]], mac="02:48:00:00:00:%02X" % len(nodes))
                if tid == 1: n.update(on=[v["s"] == "on"], alexa=False)
                elif tid == 6: n.update(meas={v["k"]: float(v["s"])}, sensors=["Home Assistant"])
                else: n.update(active=v["s"] == "on", since=60)
                nodes.append(n)
            snapshot["ha"]["entita"] += 1
            ws.send(json.dumps(dict(evt="node", node=n))); ws.send(json.dumps(dict(evt="msg", error=False, text="Aggiunto")))
            ws.send(json.dumps(dict(evt="ha", ha=snapshot["ha"])))
        elif c.get("cmd") == "ha_togli":
            n = next(x for x in nodes if c["entity"] in x.get("ha", [])); n["ha"].remove(c["entity"])
            if n["ha"]: ws.send(json.dumps(dict(evt="node", node=n)))
            else: nodes.remove(n); ws.send(json.dumps(dict(evt="removed", id=n["id"])))
        elif c.get("cmd") in ("telegram", "telegram_link", "telegram_link_stop", "telegram_forget"):   # bot Telegram
            t = snapshot["telegram"]
            if c["cmd"] == "telegram": t.update(on=c["on"], notif=c.get("notif", t["notif"]), hasToken=t["hasToken"] or bool(c.get("token")))
            elif c["cmd"] == "telegram_forget": t["chats"] = [x for x in t["chats"] if x["id"] != c["chat"]]
            else: t["link"] = 300 if c["cmd"] == "telegram_link" else 0
            ws.send(json.dumps(dict(evt="telegram", telegram=t)))
        elif c.get("cmd") == "alim":     # controllo della corrente acceso / spento
            a = snapshot["alim"]; a.update(on=c["on"], batt=c["batt"], sonno=c.get("sonno", True), soglia=c.get("soglia", 3.3))
            ws.send(json.dumps(dict(evt="alim", alim=a))); ws.send(json.dumps(dict(evt="msg", error=False, text="Alimentazione: impostazioni salvate")))
        elif c.get("cmd") == "auto_pausa":   # automazioni in pausa / riprese
            snapshot["script"]["pausa"] = bool(c.get("on"))
            ws.send(json.dumps(dict(evt="script", script=snapshot["script"])))
    ws.on_message(on_msg)

# Nuova scheda del browser (telefono o PC, tema, lingua) con pagina, telecamere e WebSocket simulati
def new_page(b, scheme, phone, scala=None, lingua=None):
    ctx = b.new_context(color_scheme=scheme, locale="it-IT",
        viewport=dict(width=390, height=844) if phone else dict(width=1280, height=900),
        device_scale_factor=scala or (2 if phone else 1), is_mobile=phone, has_touch=phone)
    if lingua: ctx.add_init_script(f"localStorage.setItem('lang', '{lingua}')")
    p = ctx.new_page()
    p.route(BASE + "/**", static)
    p.route("http://192.168.1.51/**", lambda r: r.fulfill(status=200, content_type="image/jpeg", body=JPG))
    p.route("http://192.168.1.52:8081/**", lambda r: r.fulfill(status=200, content_type="image/jpeg", body=JPG))
    p.route("http://192.168.1.52:8080/**", lambda r: r.fulfill(status=200, content_type="image/jpeg", body=JPG))
    p.route("http://192.168.1.51:81/**", lambda r: r.fulfill(status=200, content_type="image/jpeg", body=JPG))
    p.route_web_socket(BASE.replace("http", "ws") + "/ws", ws_handler)
    return p

# Accesso con il PIN (qualsiasi: la simulata lo accetta), con foto della schermata di accesso se richiesta
def login(p, shot=None):
    p.goto(BASE + "/"); p.wait_for_selector("#login:not(.hidden)")
    if shot: p.wait_for_timeout(300); p.screenshot(path=os.path.join(OUT, shot))
    p.fill("#pinInput", "0000"); p.press("#pinInput", "Enter")
    p.wait_for_selector("#app:not(.hidden)"); p.wait_for_timeout(800)

# Screenshot nella cartella docs/screenshot
def snap(p, name, full=False):
    p.wait_for_timeout(500); p.screenshot(path=os.path.join(OUT, name), full_page=full); print("ok", name)

with sync_playwright() as pw:
    b = pw.chromium.launch()
    for scheme in ("light", "dark"):
        s = "chiaro" if scheme == "light" else "scuro"
        p = new_page(b, scheme, False); login(p)
        snap(p, f"pc-casa-{s}.png")
        if scheme == "light":
            p.click("#addBtn"); p.wait_for_selector("#pairDlg[open]"); snap(p, "pc-aggiungi.png")
            p.keyboard.press("Escape")
            p.click("button.camthumb[data-id=\"8\"]"); p.wait_for_selector("dialog[open]"); snap(p, "pc-telecamera.png")
            p.keyboard.press("Escape")
        else:
            p.click("#autoBtn"); p.wait_for_selector("#autoDlg[open]"); p.wait_for_timeout(500); snap(p, "pc-automazioni-scuro.png")
            p.keyboard.press("Escape")
        p.context.close()
        p = new_page(b, scheme, True); login(p, f"tel-accesso-{s}.png")
        snap(p, f"tel-casa-{s}.png")
        p.click("#setBtn"); p.wait_for_selector("#setDlg[open]"); snap(p, f"tel-impostazioni-{s}.png")
        p.context.close()
    p = new_page(b, "light", False); login(p)
    p.click("#setBtn"); p.wait_for_selector("#setDlg[open]"); snap(p, "pc-impostazioni.png")
    p.keyboard.press("Escape")
    p.click('[data-act="chart"][data-id="3"]'); p.wait_for_selector("#chartDlg .chart svg path"); snap(p, "pc-storico.png")
    p.keyboard.press("Escape")
    p.click("#evBtn"); p.wait_for_selector("#evList .ev"); snap(p, "pc-eventi.png")
    p.context.close()
    # GIF animata del README (telefono, una per lingua): meteo e agenda in cima, un relè acceso e spento,
    # la soglia di un termostato alzata, poi spento e di nuovo automatico
    iniziali = copy.deepcopy(nodes)
    for lingua, nome in (("en", "demo.gif"), ("it", "demo.it.gif")):
        nodes[:] = copy.deepcopy(iniziali)
        p = new_page(b, "light", True, scala=1, lingua=lingua); login(p); fotogrammi = []
        def fot(ms, attesa=600):
            p.wait_for_timeout(attesa)
            fotogrammi.append((Image.open(io.BytesIO(p.screenshot())).convert("RGB"), ms))
        fot(1600)
        p.evaluate("[...document.querySelectorAll('h2')].find(h => h.textContent.includes('Soggiorno')).scrollIntoView(); scrollBy(0, -80)")
        fot(1200)
        p.click('[data-act="switch"][data-id="1"]'); fot(1000)
        p.click('[data-act="switch"][data-id="1"]'); fot(1000)
        for ms in (450, 450, 1350):
            p.click('[data-act="tset"][data-id="13"][data-d="0.5"]'); fot(ms, 250 if ms < 1000 else 1200)
        p.click('[data-act="tmode"][data-id="13"][data-mode="off"]'); fot(1000)
        p.click('[data-act="tmode"][data-id="13"][data-mode="auto"]'); fot(1400)
        imm = [f.convert("P", palette=Image.ADAPTIVE, colors=256) for f, _ in fotogrammi]
        imm[0].save(os.path.join(OUT, nome), save_all=True, append_images=imm[1:], duration=[d for _, d in fotogrammi],
                    loop=0, optimize=True)
        print("ok", nome); p.context.close()
    nodes[:] = iniziali
    b.close()
