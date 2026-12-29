#!/usr/bin/env python3
# Chiavi locali dei dispositivi Tuya / Smart Life, per comandarli dall'ESP rete senza cloud (src/rete/tuya.h).
#
# Accesso con il QR dell'app Smart Life (o Tuya Smart): è lo stesso di Home Assistant, niente account sviluppatore.
# L'app chiederà di autorizzare "Home Assistant": è normale. Poi lo script cerca in rete ogni dispositivo (porta
# 6668) e ne prova la versione del protocollo (3.3, 3.4, 3.5).
#
#   python3 -m venv ~/.cache/tuya && ~/.cache/tuya/bin/pip install tuya-device-sharing-sdk "qrcode[pil]" cryptography
#   ~/.cache/tuya/bin/python tools/tuya_chiavi.py <User Code>
#
# User Code: app → Io → ⚙ Impostazioni → Account e sicurezza → User Code.
# Scrive dispositivi_tuya.json nella cartella corrente: caricalo nella pagina (⚙ → Collegamenti → Dispositivi Tuya).
# Il file contiene le chiavi dei tuoi dispositivi: tienilo per te. Le chiavi cambiano solo se riabbini un dispositivo.
import concurrent.futures as cf
import hashlib, hmac, ipaddress, json, os, socket, struct, subprocess, sys, time, zlib

import qrcode
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from tuya_sharing import LoginControl, Manager

CLIENT_ID, SCHEMA = "HA_3y9q4ak7g4ephrvke", "haauthorize"   # quelli dell'integrazione Tuya di Home Assistant
NOHDR = {3, 4, 5, 9, 10, 16, 18}


# ---------------- protocollo locale minimo (solo per riconoscere i dispositivi) ----------------
def _ecb(k, d, enc, pad=True):
    if enc and pad:
        n = 16 - len(d) % 16
        d += bytes([n]) * n
    c = Cipher(algorithms.AES(k), modes.ECB())
    x = c.encryptor() if enc else c.decryptor()
    o = x.update(d) + x.finalize()
    return o if enc or not o else o[:-o[-1]] if 1 <= o[-1] <= 16 else o


def _gcm_enc(k, iv, aad, d):
    e = Cipher(algorithms.AES(k), modes.GCM(iv)).encryptor()
    e.authenticate_additional_data(aad)
    return e.update(d) + e.finalize(), e.tag


def _gcm_dec(k, iv, aad, c, tag):
    x = Cipher(algorithms.AES(k), modes.GCM(iv, tag)).decryptor()
    x.authenticate_additional_data(aad)
    return x.update(c) + x.finalize()


class Locale:
    def __init__(s, dev_id, ip, key, ver):
        s.id, s.ver, s.real = dev_id, ver, key.encode()
        s.key, s.seq, s.buf = s.real, 1, b""
        s.sock = socket.create_connection((ip, 6668), timeout=3)

    def pack(s, cmd, p):
        vh = ("%.1f" % s.ver).encode() + b"\0" * 12
        if s.ver >= 3.5:
            if cmd not in NOHDR: p = vh + p
            iv = os.urandom(12)
            h = struct.pack(">IHIII", 0x6699, 0, s.seq, cmd, 12 + len(p) + 16)
            c, tag = _gcm_enc(s.key, iv, h[4:], p)
            s.seq += 1
            return h + iv + c + tag + struct.pack(">I", 0x9966)
        if s.ver >= 3.4:
            if cmd not in NOHDR: p = vh + p
            p = _ecb(s.key, p, True)
            h = struct.pack(">IIII", 0x55AA, s.seq, cmd, len(p) + 36)
            s.seq += 1
            return h + p + hmac.new(s.key, h + p, hashlib.sha256).digest() + struct.pack(">I", 0xAA55)
        p = _ecb(s.key, p, True)
        if cmd not in NOHDR: p = vh + p
        h = struct.pack(">IIII", 0x55AA, s.seq, cmd, len(p) + 8)
        s.seq += 1
        return h + p + struct.pack(">II", zlib.crc32(h + p) & 0xFFFFFFFF, 0xAA55)

    def recv(s):
        while True:
            if len(s.buf) >= 20 and s.buf[:4] == b"\0\0\x66\x99":
                _, _, _, cmd, ln = struct.unpack(">IHIII", s.buf[:18])
                if len(s.buf) >= 22 + ln:
                    f, s.buf = s.buf[:22 + ln], s.buf[22 + ln:]
                    p = _gcm_dec(s.key, f[18:30], f[4:18], f[30:18 + ln - 16], f[18 + ln - 16:18 + ln])
                    return cmd, p[4:]
            elif len(s.buf) >= 20 and s.buf[:4] == b"\0\0\x55\xaa":
                _, _, cmd, ln = struct.unpack(">IIII", s.buf[:16])
                if len(s.buf) >= 16 + ln:
                    f, s.buf = s.buf[:16 + ln], s.buf[16 + ln:]
                    tl = 36 if s.ver >= 3.4 else 8
                    return cmd, f[20:16 + ln - tl]
            d = s.sock.recv(4096)
            if not d: raise EOFError
            s.buf += d

    def stato(s):
        if s.ver >= 3.4:
            ln = os.urandom(16)
            s.sock.sendall(s.pack(3, ln))
            cmd, b = s.recv()
            if s.ver == 3.4: b = _ecb(s.real, b, False)
            if cmd != 4 or b[16:48] != hmac.new(s.real, ln, hashlib.sha256).digest(): return None
            s.sock.sendall(s.pack(5, hmac.new(s.real, b[:16], hashlib.sha256).digest()))
            x = bytes(a ^ c for a, c in zip(ln, b[:16]))
            s.key = _ecb(s.real, x, True, False) if s.ver == 3.4 else _gcm_enc(s.real, ln[:12], b"", x)[0]
            s.sock.sendall(s.pack(16, b"{}"))
        else:
            t = str(int(time.time()))
            j = {"gwId": s.id, "devId": s.id, "uid": s.id, "t": t}
            s.sock.sendall(s.pack(10, json.dumps(j, separators=(",", ":")).encode()))
        cmd, b = s.recv()
        if s.ver == 3.4 and b: b = _ecb(s.key, b, False)
        if b[:2] == b"3.": b = b[15:]
        if s.ver < 3.4 and b: b = _ecb(s.key, b, False)
        return json.loads(b) if b[:1] == b"{" else None


def prova(dev, ip, ver):
    try:
        t = Locale(dev["id"], ip, dev["chiave"], ver)
        try: return t.stato()
        finally: t.sock.close()
    except Exception:
        return None


def rete_locale():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 9))
        ip = s.getsockname()[0]
    finally:
        s.close()
    return ipaddress.ip_network(ip + "/24", strict=False)


def porta_aperta(ip):
    try:
        socket.create_connection((str(ip), 6668), timeout=1.5).close()
        return str(ip)
    except OSError:
        return None


# ---------------- accesso con il QR ----------------
def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__ or "uso: tuya_chiavi.py <User Code>")
    uc = sys.argv[1].strip()
    lc = LoginControl()
    r = lc.qr_code(CLIENT_ID, SCHEMA, uc)
    if not r.get("success"):
        sys.exit("User Code non accettato: %s" % r.get("msg", r))
    tok = r["result"]["qrcode"]
    qr = qrcode.QRCode(border=2)
    qr.add_data("tuyaSmart--qrLogin?token=" + tok)
    print("Nell'app: + in alto a destra → Scansiona, inquadra questo QR e conferma.\n")
    qr.print_ascii(invert=True)
    png = os.path.abspath("qr_tuya.png")
    qrcode.make("tuyaSmart--qrLogin?token=" + tok).save(png)
    print("(lo stesso QR è anche in %s)" % png)
    if sys.platform.startswith("linux"): opener = ["xdg-open", png]
    elif sys.platform == "darwin": opener = ["open", png]
    else: opener = None
    if opener: subprocess.Popen(opener, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    elif hasattr(os, "startfile"): os.startfile(png)
    print("Aspetto la conferma (3 minuti)...", flush=True)
    for _ in range(90):
        time.sleep(2)
        ok, info = lc.login_result(tok, CLIENT_ID, uc)
        if ok: break
    else:
        sys.exit("Tempo scaduto: QR non confermato")
    os.remove(png)
    m = Manager(CLIENT_ID, uc, info["terminal_id"], info["endpoint"], info)
    m.update_device_cache()
    out = []
    for d in m.device_map.values():
        out.append({"nome": d.name.strip(), "id": d.id, "chiave": d.local_key, "categoria": d.category,
                    "prodotto": d.product_name, "online": d.online,
                    "dps": {str(k): v for k, v in (getattr(d, "local_strategy", {}) or {}).items()}})
    print("Trovati %d dispositivi. Li cerco in rete..." % len(out), flush=True)
    with cf.ThreadPoolExecutor(64) as ex:
        aperti = [ip for ip in ex.map(porta_aperta, rete_locale().hosts()) if ip]
    liberi = set(aperti)
    for d in out:
        if not d["chiave"] or not d["dps"]: continue
        for ip in sorted(liberi):
            ver = next((v for v in (3.3, 3.4, 3.5) if prova(d, ip, v)), None)
            if ver:
                d["ip"], d["ver"] = ip, int(ver * 10 + 0.5)
                liberi.discard(ip)
                break
    f = os.path.abspath("dispositivi_tuya.json")
    with open(f, "w") as fh: json.dump(out, fh, indent=1, ensure_ascii=False)
    try: os.chmod(f, 0o600)
    except OSError: pass
    print("\nSalvato %s (contiene le chiavi: tienilo per te)\n" % f)
    for d in out:
        dove = "%s, v%.1f" % (d["ip"], d["ver"] / 10) if d.get("ip") else "non trovato in rete" if d["dps"] else "solo cloud"
        print("  %-28s %-12s %s" % (d["nome"][:28], d["categoria"], dove))


if __name__ == "__main__":
    main()
