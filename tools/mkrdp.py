#!/usr/bin/env python3
"""mkrdp.py AUS.RDP ORDNER     RDP-Paket (RetroDesk-Paket) fuer die Softwareverwaltung RD2AVERW bauen.

ORDNER enthaelt INSTALL.INI und alle Dateien der Anwendung (Unterordner erlaubt). Das Paket ist eine normale
ZIP-Datei (Deflate) mit der Endung .RDP; Namen werden gross und muessen DOS-tauglich (8.3) sein.
Symbol: steht in INSTALL.INI Symbol=NAME.RDB und fehlt NAME.RDB, aber NAME.TXT ist da (Textbild wie
tools/mkrdb.py, 32x32, 16 Farben), baut mkrdp das Bild (mit NAME_C.TXT als CGA-Fassung 32x16, wenn vorhanden).
Prueft vorher: Name, Kurzname (1..8 Zeichen A-Z 0-9 _ -), Programm, [Dateien], Startprogramm und Symbol im Paket.
Format: docs/SOFTWAREVERWALTUNG.md"""
import sys, os, re, zipfile, subprocess, tempfile, configparser

def fehler(t):
    sys.exit("mkrdp: " + t)

def dosname(n):
    for teil in n.split("/"):
        s, _, e = teil.partition(".")
        if not re.fullmatch(r"[A-Z0-9_\-!#$%&@~]{1,8}", s) or not re.fullmatch(r"[A-Z0-9_\-]{0,3}", e) or "." in e:
            fehler(f"{n}: kein DOS-Name (8.3)")

def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    aus, ordner = sys.argv[1], sys.argv[2]
    ini_pfad = next((os.path.join(ordner, f) for f in os.listdir(ordner) if f.upper() == "INSTALL.INI"), None)
    if not ini_pfad:
        fehler(f"{ordner}: INSTALL.INI fehlt")
    cp = configparser.ConfigParser(interpolation=None, strict=False)
    cp.optionxform = str.lower
    cp.read_string(open(ini_pfad, encoding="cp437").read())
    def wert(sec, key):
        for s in cp.sections():
            if s.lower() == sec.lower() and cp.has_option(s, key.lower()):
                return cp.get(s, key.lower()).strip()
        return ""
    for k in ("Name", "Kurzname", "Programm"):
        if not wert("Paket", k):
            fehler(f"INSTALL.INI: [Paket] {k}= fehlt")
    if not re.fullmatch(r"[A-Za-z0-9_\-]{1,8}", wert("Paket", "Kurzname")):
        fehler("INSTALL.INI: Kurzname hat 1 bis 8 Zeichen (A-Z, 0-9, _ -)")
    dateien = []
    for i in range(1, 100):
        w = wert("Dateien", str(i))
        if not w:
            break
        dateien.append(w.replace("\\", "/").upper().lstrip("/"))
    if not dateien:
        fehler("INSTALL.INI: [Dateien] 1= fehlt")

    tmp = tempfile.mkdtemp()
    inhalt = {}                                   # Name im Paket -> Datei
    for wurzel, _, fs in os.walk(ordner):
        for f in sorted(fs):
            p = os.path.join(wurzel, f)
            n = os.path.relpath(p, ordner).replace(os.sep, "/").upper()
            inhalt[n] = p
    symbol = wert("Paket", "Symbol").replace("\\", "/").upper()
    if symbol and symbol not in inhalt:
        stamm = symbol.rsplit(".", 1)[0]
        txt = inhalt.get(stamm + ".TXT")
        if not txt:
            fehler(f"Symbol {symbol} fehlt (und {stamm}.TXT auch)")
        rdb = os.path.join(tmp, "SYM.RDB")
        cmd = [sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "mkrdb.py"), rdb, txt]
        if stamm + "_C.TXT" in inhalt:
            cmd += [inhalt[stamm + "_C.TXT"], "--cga"]
        subprocess.run(cmd + ["--bpp", "4"], check=True, stdout=subprocess.DEVNULL)
        inhalt[symbol] = rdb
        for n in (stamm + ".TXT", stamm + "_C.TXT"):   # Textbilder nicht mitpacken
            inhalt.pop(n, None)
    if symbol and open(inhalt[symbol], "rb").read(4) != b"RDB1":
        fehler(f"Symbol {symbol} ist kein RDB-Bild")
    for n in inhalt:
        dosname(n)

    def gehoert(n):
        for d in dateien:
            if d == "*" or n == d or (d.endswith("/") and n.startswith(d)) or n.startswith(d + "/"):
                return True
        return False
    prog = wert("Paket", "Programm").replace("\\", "/").upper().lstrip("/")
    if prog not in inhalt or not gehoert(prog):
        fehler(f"Startprogramm {prog} fehlt im Ordner oder steht nicht unter [Dateien]")
    for d in dateien:
        if d != "*" and not any(n == d.rstrip("/") or n.startswith(d.rstrip("/") + "/") for n in inhalt):
            print(f"mkrdp: Warnung: [Dateien] {d} passt zu nichts im Ordner")

    with zipfile.ZipFile(aus, "w", zipfile.ZIP_DEFLATED) as z:
        for n in sorted(inhalt, key=lambda x: (x != "INSTALL.INI", x)):
            z.write(inhalt[n], n)
    print(f"{aus}: {wert('Paket', 'Name')} {wert('Paket', 'Version')} ({wert('Paket', 'Kurzname').upper()}), "
          f"{len(inhalt)} Dateien, {os.path.getsize(aus)} Bytes")

main()
