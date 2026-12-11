# ESP-NOW Home — aggiornamento via rete (OTA) da PlatformIO, senza cavo.
#
#   pio run -e rete -t ota                  firmware dell'ESP rete
#   pio run -e rete -t otafs                pagina web (cartella data/)
#   pio run -e radio -t ota                 firmware della radio (passa dall'ESP rete via UART)
#   pio run -e nodo_contatto -t ota         firmware di un nodo (passa dall'ESP rete e dalla radio via ESP-NOW)
#   pio run -e camera -t ota                firmware della telecamera (direttamente, via WiFi: custom_cam_host)
#   pio run -e citofono -t ota            firmware del citofono (come la telecamera)
#   pio run -e hmi -t ota --upload-port <IP del pannello>   firmware del pannello senza Home Assistant
#                                           (oppure ENH_HMI_HOST; PIN = quello dell'ESP rete, salvato nel pannello)
#
# Nodi: se c'è un solo nodo registrato di quel tipo (e con la stessa alimentazione) si sceglie da solo;
# altrimenti si indica l'id o il nome:   pio run -e nodo_contatto -t ota --upload-port 5
#                                  oppure ENH_ID=5 pio run -e nodo_contatto -t ota
# Indirizzo e PIN dell'ESP rete: custom_ota_host / custom_ota_pin in platformio.ini,
# oppure le variabili d'ambiente ENH_HOST / ENH_PIN.
# Il primo caricamento di ogni scheda (firmware con l'OTA) va fatto con il cavo: pio run -e <ambiente> -t upload
Import("env")

import json
import os
import subprocess
import sys
import time
import urllib.error
import urllib.request


def option(name, default):
    """Opzione di platformio.ini (custom_...), o il valore predefinito fuori da PlatformIO."""
    try:
        return env.GetProjectOption(name, default)
    except Exception:
        return default


def settings():
    """Indirizzo e PIN dell'ESP rete: variabili ENH_HOST/ENH_PIN, poi platformio.ini, poi i predefiniti."""
    host = os.environ.get("ENH_HOST") or option("custom_ota_host", "esp-now-home.local")
    pin = os.environ.get("ENH_PIN") or option("custom_ota_pin", "1234")
    return host, str(pin)


def defines():
    """I -D dell'ambiente come dizionario (NODE_TYPE, BATTERY, ESP01S...), per capire che firmware è."""
    d = {}
    for x in env.get("CPPDEFINES", []):
        if isinstance(x, (list, tuple)):
            d[str(x[0])] = str(x[1]) if len(x) > 1 else "1"
        else:
            d[str(x)] = "1"
    return d


class OtaError(Exception):
    pass


def http(method, host, path, pin=None, data=None, timeout=15):
    """Richiesta all'ESP rete; ritorna il JSON della risposta, OtaError con un messaggio in italiano se fallisce."""
    headers = {}
    if pin is not None:
        headers["X-Pin"] = pin
    if data is not None:
        headers["Content-Type"] = "application/octet-stream"
    req = urllib.request.Request("http://%s%s" % (host, path), data=data, method=method, headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return json.loads(r.read().decode("utf-8") or "{}")
    except urllib.error.HTTPError as e:
        try:
            msg = json.loads(e.read().decode("utf-8")).get("msg", "")
        except Exception:
            msg = ""
        if e.code == 401:
            msg = "PIN non valido (custom_ota_pin in platformio.ini o ENH_PIN). " + msg
        elif e.code == 404 and not msg:
            msg = "l'ESP rete non ha ancora il firmware con l'OTA: caricalo una volta con il cavo (pio run -e rete -t upload)"
        raise OtaError(msg or "errore HTTP %d" % e.code)
    except (urllib.error.URLError, OSError) as e:
        raise OtaError("ESP rete non raggiungibile su %s (%s). Se .local non funziona metti l'IP in "
                       "custom_ota_host o in ENH_HOST." % (host, getattr(e, "reason", e)))


def choose_node(host, pin, node_type, battery, esp8266=False):
    """Nodo da aggiornare: quello chiesto (--upload-port / ENH_ID, id o nome) o l'unico adatto al firmware."""
    wanted = os.environ.get("ENH_ID") or env.subst("$UPLOAD_PORT").strip()
    nodes = http("GET", host, "/ota/devices", pin).get("nodes", [])
    nodes = [n for n in nodes if not n.get("wifi")]  # dispositivi WiFi (HMI): si aggiornano da ESPHome
    same = [n for n in nodes if n["typeId"] == node_type and bool(n["battery"]) == battery
            and bool(n.get("esp8266")) == esp8266]
    if wanted:
        for n in nodes:
            if str(n["id"]) == wanted or n["name"].lower() == wanted.lower():
                return n
        raise OtaError("nessun nodo con id o nome \"%s\"" % wanted)
    if len(same) == 1:
        return same[0]
    lines = ["  id %-3d %-24s %s%s, %s" % (n["id"], n["name"], n["type"], " a batteria" if n["battery"] else "",
                                         n["status"]) for n in (same or nodes)]
    if not same:
        raise OtaError("nessun nodo registrato adatto a questo firmware. Nodi registrati:\n" + "\n".join(lines))
    raise OtaError("più nodi adatti: scegli con --upload-port <id> (oppure ENH_ID=<id>)\n" + "\n".join(lines))


def wait_restart(host):
    """Aspetta che l'ESP rete torni raggiungibile dopo l'aggiornamento (al massimo ~35 s)."""
    print("Attendo il riavvio dell'ESP rete...")
    time.sleep(4)
    for _ in range(30):
        try:
            http("GET", host, "/ota/status", timeout=3)
            print("ESP rete di nuovo raggiungibile.")
            return
        except OtaError:
            time.sleep(1)
    print("L'ESP rete non risponde ancora: controlla il monitor seriale.")


def follow(host, battery):
    """Segue l'invio alla radio o al nodo fino alla fine."""
    deadline = time.time() + (25 * 60 if battery else 10 * 60)
    last = ""
    while time.time() < deadline:
        time.sleep(0.5)
        try:
            s = http("GET", host, "/ota/status", timeout=5)
        except OtaError:
            continue
        phase = s.get("phase", "")
        if phase == "attesa":
            line = "In attesa che il sensore si svegli (%d s)..." % s.get("s", 0)
        elif phase == "ricezione":
            line = "Preparazione..."
        elif phase == "invio":
            line = "Invio %3d%%  (%d/%d byte, %d s)" % (s.get("pct", 0), s.get("done", 0), s.get("total", 0), s.get("s", 0))
        elif phase == "verifica":
            line = "Verifica sul dispositivo..."
        else:
            line = ""
        if line and line != last:
            sys.stdout.write("\r" + line.ljust(70))
            sys.stdout.flush()
            last = line
        if not s.get("active") and phase in ("ok", "errore"):
            print()
            if phase == "errore":
                raise OtaError(s.get("msg", "aggiornamento non riuscito"))
            print(s.get("msg", "Aggiornato."))
            return
    raise OtaError("l'aggiornamento non è finito in tempo: controlla 'ota' sulla console dell'ESP rete")


def upload(path, dev, label, host, pin, battery=False):
    """Manda il .bin all'ESP rete; per radio e nodi poi segue l'invio fino alla fine."""
    data = open(path, "rb").read()
    print("%s: %s (%d byte) -> http://%s" % (label, os.path.relpath(path), len(data), host))
    r = http("POST", host, "/ota?dev=%s" % dev, pin, data=data, timeout=180)
    print(r.get("msg", ""))
    if dev in ("rete", "fs"):
        wait_restart(host)
    else:
        follow(host, battery)


def camera_from_rete():
    """Telecamera abbinata: indirizzo e chiave dall'ESP rete (con il PIN). None se non si trova."""
    try:
        host, pin = settings()
        cams = [n for n in http("GET", host, "/ota/devices", pin, timeout=5).get("nodes", [])
                if n.get("typeId") == 5 and n.get("camKey")]
    except Exception:
        return None
    wanted = os.environ.get("ENH_ID") or env.subst("$UPLOAD_PORT").strip()
    if wanted:
        cams = [n for n in cams if str(n["id"]) == wanted or n["name"].lower() == wanted.lower()]
    if len(cams) > 1:
        raise OtaError("più telecamere abbinate: scegli con --upload-port <id o nome>\n" +
                       "\n".join("  id %-3d %s" % (n["id"], n["name"]) for n in cams))
    return cams[0] if cams else None


def ota_camera(path):
    """Aggiorna una telecamera o il citofono direttamente (POST /api/ota con la sua chiave)."""
    host = os.environ.get("ENH_CAM_HOST") or option("custom_cam_host", "esp-now-home-cam.local")
    key = os.environ.get("ENH_CAM_KEY", "")
    if not key:
        cam = camera_from_rete()
        if cam:
            key = cam["camKey"]
            if cam.get("ip") and not os.environ.get("ENH_CAM_HOST"):
                host = cam["ip"]
            print("Telecamera abbinata \"%s\" (id %d): indirizzo e chiave dall'ESP rete" % (cam["name"], cam["id"]))
    data = open(path, "rb").read()
    print("Telecamera: %s (%d byte) -> http://%s" % (os.path.relpath(path), len(data), host))
    headers = {"Content-Type": "application/octet-stream"}
    if key:
        headers["X-Key"] = key
    req = urllib.request.Request("http://%s/api/ota" % host, data=data, method="POST", headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=180) as r:
            print(json.loads(r.read().decode("utf-8") or "{}").get("msg", "Aggiornata"))
    except urllib.error.HTTPError as e:
        raise OtaError(e.read().decode("utf-8", "replace") or "errore HTTP %d" % e.code)
    except (urllib.error.URLError, OSError) as e:
        raise OtaError("telecamera non raggiungibile su %s (%s): metti il suo IP in custom_cam_host o ENH_CAM_HOST"
                       % (host, getattr(e, "reason", e)))


def ota_hmi(path):
    """Aggiorna il pannello C++ direttamente (POST /api/ota con il PIN dell'ESP rete)."""
    host = os.environ.get("ENH_HMI_HOST") or env.subst("$UPLOAD_PORT").strip()
    if not host or host.startswith("/dev/"):
        raise OtaError("indica il pannello: --upload-port <IP> oppure ENH_HMI_HOST=<IP> "
                       "(lo trovi nel pannello: Impostazioni -> WiFi)")
    _, pin = settings()
    data = open(path, "rb").read()
    print("Pannello: %s (%d byte) -> http://%s" % (os.path.relpath(path), len(data), host))
    r = http("POST", host, "/api/ota", pin, data=data, timeout=180)
    print(r.get("msg", "Aggiornato"))


def ota_firmware(target, source, env):
    """Target "ota": sceglie la destinazione dall'ambiente compilato."""
    host, pin = settings()
    name = env.subst("$PIOENV")
    path = env.subst(os.path.join("$BUILD_DIR", "${PROGNAME}.bin"))
    d = defines()
    try:
        if name in ("camera", "camera_s3", "citofono"):
            ota_camera(path)
        elif name == "hmi":
            ota_hmi(path)
        elif name == "rete":
            upload(path, "rete", "ESP rete", host, pin)
        elif name == "radio":
            upload(path, "radio", "Radio", host, pin)
        elif "NODE_TYPE" in d:
            battery = d.get("BATTERY", "0") == "1"
            n = choose_node(host, pin, int(d["NODE_TYPE"]), battery, "ESP01S" in d)
            upload(path, str(n["id"]), "Nodo %d \"%s\"" % (n["id"], n["name"]), host, pin, battery)
        else:
            raise OtaError("l'ambiente %s non si aggiorna via rete" % name)
    except OtaError as e:
        print("\nOTA NON RIUSCITO: %s" % e)
        return 1
    return 0


def ota_filesystem(target, source, env):
    """Target "otafs": prepara l'immagine LittleFS della pagina e la manda all'ESP rete."""
    host, pin = settings()
    print("Preparo l'immagine della pagina (buildfs)...")
    cmd = [env.subst("$PYTHONEXE"), "-m", "platformio", "run", "-e", env.subst("$PIOENV"), "-t", "buildfs",
           "-d", env.subst("$PROJECT_DIR")]
    if subprocess.call(cmd) != 0:
        print("buildfs non riuscito")
        return 1
    image = env.subst(os.path.join("$BUILD_DIR", "${ESP32_FS_IMAGE_NAME}.bin"))
    try:
        upload(image, "fs", "Pagina web", host, pin)
    except OtaError as e:
        print("\nOTA NON RIUSCITO: %s" % e)
        return 1
    return 0


env.AddCustomTarget(
    name="ota",
    dependencies=os.path.join("$BUILD_DIR", "${PROGNAME}.bin"),
    actions=ota_firmware,
    title="Aggiorna via rete (OTA)",
    description="Compila e manda il firmware senza cavo, passando dall'ESP rete",
)

if env.subst("$PIOENV") == "rete":
    env.AddCustomTarget(
        name="otafs",
        dependencies=None,
        actions=ota_filesystem,
        title="Aggiorna la pagina via rete (OTA)",
        description="Prepara l'immagine di data/ e la manda all'ESP rete senza cavo",
    )
