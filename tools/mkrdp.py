#!/usr/bin/env python3
"""mkrdp.py AUS.RDP ORDNER     RDP-Paket (RetroDesk-Paket) fuer die Softwareverwaltung RD2AVERW bauen.

ORDNER enthaelt INSTALL.INI und alle Dateien der Anwendung (Unterordner erlaubt). Das Paket ist eine normale
ZIP-Datei (Deflate) mit der Endung .RDP; Namen werden gross und muessen DOS-tauglich (8.3) sein.
Symbol: steht in INSTALL.INI Symbol=NAME.RDB und fehlt NAME.RDB, aber NAME.ICO ist da (Windows-Symbol), wandelt
mkrdp es um (tools/ico2rdb.py). Sonst mit NAME.TXT (Textbild wie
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
    platz = wert("Paket", "Platz")
    if platz and not re.fullmatch(r"\s*\d+([.,]\d+)?\s*([KkMm][Bb]?)?\s*", platz):
        fehler(f"INSTALL.INI: Platz={platz}: Zahl mit KB oder MB, z. B. 850 KB oder 1,5 MB")
    bek = {"cpu": r"8088|8086|V20|186|286|386|486|586|PENTIUM", "fpu": r"[01]", "32bit": r"[01]",
           "grafik": r"CGA|HGC|EGA|VGA|SVGA|VESA", "farben": r"2|4|16|256", "ram": r"\d+", "xms": r"\d+",
           "klang": r"[01]", "netz": r"[01]", "maus": r"[01]"}
    for s_ in cp.sections():
        if s_.lower() == "voraussetzungen":
            for k, v in cp.items(s_):
                if k not in bek:
                    print(f"mkrdp: Warnung: [Voraussetzungen] {k}= unbekannt (bekannt: CPU FPU 32Bit Grafik Farben RAM XMS Klang Netz Maus)")
                elif not re.fullmatch(bek[k], v.strip(), re.I):
                    fehler(f"INSTALL.INI: [Voraussetzungen] {k}={v} passt nicht ({bek[k]})")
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
        ico, txt = inhalt.get(stamm + ".ICO"), inhalt.get(stamm + ".TXT")
        if not ico and not txt:
            fehler(f"Symbol {symbol} fehlt (und {stamm}.ICO und {stamm}.TXT auch)")
        rdb, wkz = os.path.join(tmp, "SYM.RDB"), os.path.dirname(os.path.abspath(__file__))
        if ico:                                   # Windows-Symbol umwandeln
            if subprocess.run([sys.executable, os.path.join(wkz, "ico2rdb.py"), ico, rdb]).returncode:
                fehler(f"Symbol {stamm}.ICO nicht umgewandelt")
        else:
            cmd = [sys.executable, os.path.join(wkz, "mkrdb.py"), rdb, txt]
            if stamm + "_C.TXT" in inhalt:
                cmd += [inhalt[stamm + "_C.TXT"], "--cga"]
            subprocess.run(cmd + ["--bpp", "4"], check=True, stdout=subprocess.DEVNULL)
        inhalt[symbol] = rdb
        for n in (stamm + ".ICO",) if ico else (stamm + ".TXT", stamm + "_C.TXT"):   # Vorlagen nicht mitpacken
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
