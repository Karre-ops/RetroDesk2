#!/usr/bin/env python3
"""rdfern.py - RetroDesk 2 ueber das Netz bedienen, Gegenstueck zu RDFERN.EXE (docs/FERN.md). Nur Standardbibliothek.

  rdfern.py [-r RECHNER[:PORT]] [-k KENNWORTDATEI] [-z SEKUNDEN] BEFEHL ...

Kennwort: -k DATEI (erste Zeile), sonst Umgebung RDFERN_KENNWORT, sonst Datei aus RDFERN_KENNWORTDATEI. Nie auf der Befehlszeile.
Rechner: -r oder Umgebung RDFERN_RECHNER. Port ohne Angabe 7030.

  info | tasks | taskende NR
  text "Hallo"            Zeichen tippen (\\n = Eingabe, \\t = Tab)
  taste alt+tab f10 ...   einzelne Tasten: a, enter, esc, tab, f1, up, strg+s, alt+f4, shift+tab, #1C0D (roher Code)
  halten TASTE MS         Taste gedrueckt halten (Programme, die KeyState lesen)
  maus X Y | klick X Y [links|rechts|mitte] | doppelklick X Y | ziehen X1 Y1 X2 Y2 | rad X Y STUFEN
  liste PFAD | holen FERN [LOKAL] | senden [--schnell] LOKAL FERN | pruefen FERN (Groesse, CRC-32) | loeschen FERN | umbenennen ALT NEU
  ordner PFAD | ordnerweg PFAD
  start [--voll] [--warte SEKUNDEN] PROGRAMM [PARAMETER ...]   bei DOS-Programmen auf das Ende warten, ohne Angabe 600 s
  beenden | neustart-rd2 | neustart-rechner
  wache SEKUNDEN          Waechter: kommt so lange (10 bis 3600) kein Befehl, startet der Rechner neu; 0 = aus
  folge                   Befehle zeilenweise von der Eingabe, eine Verbindung fuer alle; auch: warte SEKUNDEN
  bereit SEKUNDEN         warten, bis sich RD2 anmelden laesst (nach einem Neustart)

Rueckgabe: 0 gut, 1 RD2 meldet Fehler, 2 Aufruf falsch, 3 keine Verbindung oder Zeit abgelaufen, 4 Anmeldung abgelehnt, 5 gesperrt."""
import sys, os, socket, struct, zlib, hashlib, hmac, time, shlex

PORT = 7030
INFO, TASKS, EINGABE, LISTE, HOLEN, SENDEN, DATEN, FERTIG, ABBRUCH, LOESCHEN, ORDNER, ORDNERWEG, UMBENENNEN, PRUEFEN, START, BEENDEN, TASKENDE, NICHTS, WACHE = range(0x10, 0x23)
A_HALLO, A_OK, A_FEHLER, A_DATEN, A_ENDE = range(0x81, 0x86)
FEHLER = {1: "zu wenig Speicher", 2: "ungueltig", 3: "nicht gefunden", 4: "Lese-/Schreibfehler", 5: "kein Datentraeger", 6: "schreibgeschuetzt oder gesperrt", 7: "voll", 8: "nicht vorhanden (Maustreiber? Speicher fuer DOS-Programm?)",
          9: "falsches Format", 10: "braucht neuere API", 11: "Netz", 12: "Zeit abgelaufen", 13: "abgebrochen", 14: "beschaeftigt", 15: "wollte resident bleiben",
          0x101: "Befehl unbekannt oder falsch", 0x102: "Anmeldung abgelehnt", 0x103: "gesperrt", 0x104: "nicht erlaubt", 0x105: "Pruefsumme falsch", 0x106: "Pfad ungueltig"}


class FernFehler(Exception):
    def __init__(self, text, code=1, nr=0): super().__init__(text); self.code = code; self.nr = nr


class Fern:
    def __init__(self, rechner, port, kennwort, zeit=20):
        self.zeit = zeit; self.nr = 0; self.folge = 0; self.puffer = b""
        k = hashlib.sha256(b"RD2-FERN:" + kennwort.encode("cp437", "replace")[:63]).digest()   # RDFERN nimmt hoechstens 63 Zeichen
        try:
            self.s = socket.create_connection((rechner, port), timeout=zeit)
            self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            art, d = self.lesen()
        except (OSError, socket.timeout) as e: raise FernFehler(f"keine Verbindung: {e}", 3)
        if art != A_HALLO or len(d) != 20 or d[0] != 1: raise FernFehler("Gegenstelle ist kein RDFERN 1", 3)
        if d[1]: raise FernFehler(f"gesperrt nach Fehlversuchen, noch {struct.unpack('<H', d[2:4])[0]} s", 5)
        ns, nc = d[4:20], os.urandom(16); mac = lambda b: hmac.new(k, b + ns + nc, hashlib.sha256).digest()
        self.sk = None; self.schicken(0x01, nc + mac(b"C"))
        art, d = self.lesen()                                                # reisst die Verbindung hier ab, ist das Code 3, kein falsches Kennwort
        if art != A_OK: raise FernFehler("Anmeldung abgelehnt (Kennwort)", 4)
        if not hmac.compare_digest(d, mac(b"S")): raise FernFehler("Gegenstelle kennt das Kennwort nicht", 4)
        self.sk = mac(b"K")

    def schicken(self, art, d=b"", mit=True):
        if self.sk and mit:
            d += hmac.new(self.sk, b"B" + struct.pack("<IB", self.nr, art) + d, hashlib.sha256).digest()[:8]; self.nr += 1
        self.folge = (self.folge + 1) & 255
        r = b"RF" + bytes([art, self.folge]) + struct.pack("<H", len(d)) + d
        try: self.s.sendall(r + struct.pack("<I", zlib.crc32(r)))
        except OSError as e: raise FernFehler(f"Verbindung weg: {e}", 3)

    def _n(self, n, zeit):
        self.s.settimeout(zeit)
        while len(self.puffer) < n:
            try: d = self.s.recv(65536)
            except socket.timeout: raise FernFehler("keine Antwort, Zeit abgelaufen", 3)
            except OSError as e: raise FernFehler(f"Verbindung weg: {e}", 3)
            if not d: raise FernFehler("RD2 hat getrennt", 3)
            self.puffer += d
        r, self.puffer = self.puffer[:n], self.puffer[n:]; return r

    def lesen(self, zeit=None):
        zeit = zeit or self.zeit; k = self._n(6, zeit); n = struct.unpack("<H", k[4:])[0]
        if k[:2] != b"RF" or n > 1024: raise FernFehler("Antwort unverstaendlich", 3)
        d = self._n(n + 4, zeit)
        if zlib.crc32(k + d[:n]) != struct.unpack("<I", d[n:])[0]: raise FernFehler("Antwort beschaedigt", 3)
        return k[2], d[:n]

    def antwort(self, zeit=None):
        art, d = self.lesen(zeit)
        if art == A_FEHLER:
            e = struct.unpack("<H", d[:2])[0]; raise FernFehler(f"RD2: {FEHLER.get(e, 'Fehler')} ({e:#x})", 1, e)
        return art, d

    def ruf(self, art, d=b"", zeit=None): self.schicken(art, d); return self.antwort(zeit)[1]

    # ---- Eingaben: Saetze (art, a, b, c) ----
    def eingabe(self, saetze):
        for i in range(0, len(saetze), 64):
            t = saetze[i:i + 64]; ms = sum(x[1] if x[0] == 100 else 60 for x in t)
            self.ruf(EINGABE, b"".join(struct.pack("<4H", *[v & 0xFFFF for v in x]) for x in t), self.zeit + ms / 1000)

    def liste(self, muster):
        self.schicken(LISTE, pfad(muster)); r = []
        while True:
            art, d = self.antwort()
            if art == A_ENDE: return r
            i = 0
            while i < len(d):
                attr, zeit, datum, gr = struct.unpack("<BHHI", d[i:i + 9]); e = d.index(b"\0", i + 9); r.append((d[i + 9:e].decode("cp437"), attr, datum, zeit, gr)); i = e + 1

    def holen(self, fern, ziel):
        self.schicken(HOLEN, pfad(fern)); crc = n = 0; tmp = ziel + ".rdteil"
        try:
            with open(tmp, "wb") as f:
                while True:
                    art, d = self.antwort(max(self.zeit, 30))
                    if art == A_ENDE: break
                    f.write(d); crc = zlib.crc32(d, crc); n += len(d)
            if struct.unpack("<II", d) != (n, crc): raise FernFehler("Pruefsumme der Datei falsch")
            os.replace(tmp, ziel)
        finally:
            if os.path.exists(tmp): os.unlink(tmp)
        return n, crc

    def senden(self, lokal, fern, sha=True):
        with open(lokal, "rb") as f:
            crc = 0; n = 0; h = hashlib.sha256()
            while (d := f.read(65536)): crc = zlib.crc32(d, crc); n += len(d); h.update(d)
            f.seek(0); self.ruf(SENDEN, struct.pack("<II", n, crc) + pfad(fern) + (h.digest() if sha else b""))
            self.s.settimeout(max(self.zeit, 120)); rest = n
            self.s.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 16384)   # wenig im Voraus: sonst wartet FERTIG bei langsamen Rechnern zu lange
            while rest and (d := f.read(1024)):
                self.schicken(DATEN, d, False); rest -= len(d)
                if self.kommt(): break                                   # vorzeitige Antwort ist immer ein Fehler
        if rest:
            try: self.antwort()
            finally:
                try: self.ruf(ABBRUCH)
                except FernFehler: pass
            raise FernFehler("Uebertragung abgebrochen")
        z = struct.unpack("<II", self.ruf(FERTIG, zeit=max(self.zeit, 120)))
        if z != (n, crc): raise FernFehler("Pruefsumme der Datei falsch")
        return n, crc

    def kommt(self):
        import select
        return bool(self.puffer) or bool(select.select([self.s], [], [], 0)[0])

    def zu(self):
        try: self.s.close()
        except OSError: pass


def pfad(p):
    b = p.replace("/", "\\").encode("cp437", "replace")
    if not b or len(b) > 79: raise FernFehler("Pfad leer oder laenger als 79 Zeichen", 2)
    return b + b"\0"


# ---- Tasten: Codes wie INT 16h; Scancodes der deutschen Belegung (RD2 liest Alt+Buchstabe am Scancode) ----
SHIFT, STRG, ALT = 1, 4, 8
SCAN = {c: 0x10 + i for i, c in enumerate("qwertzuiop")}; SCAN.update({c: 0x1E + i for i, c in enumerate("asdfghjkl")}); SCAN.update({c: 0x2C + i for i, c in enumerate("yxcvbnm")})
SCAN.update({c: 2 + i for i, c in enumerate("1234567890")}); SCAN.update({" ": 0x39, ",": 0x33, ".": 0x34, "-": 0x35, "+": 0x1B, "#": 0x2B, "<": 0x56, "ü": 0x1A, "ö": 0x27, "ä": 0x28, "ß": 0x0C})
OBEN = dict(zip('!"$%&/()=?;:_*\'>', "12456789" + "0ß,.-+#<")); OBEN["§"] = "3"
GRAU = {"home": 0x47, "pos1": 0x47, "up": 0x48, "hoch": 0x48, "pgup": 0x49, "bildauf": 0x49, "left": 0x4B, "links": 0x4B, "right": 0x4D, "rechts": 0x4D, "end": 0x4F, "ende": 0x4F, "down": 0x50, "runter": 0x50,
        "pgdn": 0x51, "bildab": 0x51, "ins": 0x52, "einfg": 0x52, "del": 0x53, "entf": 0x53}
STRGGRAU = {0x47: 0x77, 0x48: 0x8D, 0x49: 0x84, 0x4B: 0x73, 0x4D: 0x74, 0x4F: 0x75, 0x50: 0x91, 0x51: 0x76, 0x52: 0x92, 0x53: 0x93}
FEST = {"enter": 0x1C0D, "eingabe": 0x1C0D, "esc": 0x011B, "tab": 0x0F09, "back": 0x0E08, "rueck": 0x0E08, "leer": 0x3920, "space": 0x3920}
UM = {"shift": SHIFT, "umschalt": SHIFT, "strg": STRG, "ctrl": STRG, "alt": ALT}


def zeichen(c):
    """ein getipptes Zeichen -> (Code, Umschalttasten)"""
    if c == "\n": return 0x1C0D, 0
    if c == "\t": return 0x0F09, 0
    b = c.encode("cp437", "replace")[0]; k = c.lower() if len(c.lower()) == 1 else c
    if c in SCAN: return SCAN[c] << 8 | b, 0
    if c in OBEN: return SCAN[OBEN[c]] << 8 | b, SHIFT
    if k in SCAN: return SCAN[k] << 8 | b, SHIFT
    return b, 0                                                           # @ \ [ ] { } | ~ und andere: ohne Scancode, wie Alt+Ziffernblock


def taste(name):
    if name.startswith("#"):
        try: return int(name[1:], 16), 0
        except ValueError: raise FernFehler(f"Taste {name} unbekannt", 2)
    teile = name.split("+") if name not in ("+",) else ["+"]
    if name.endswith("++"): teile = name[:-2].split("+") + ["+"]
    ks = 0
    for t in teile[:-1]:
        if t.lower() not in UM: raise FernFehler(f"Taste {name} unbekannt", 2)
        ks |= UM[t.lower()]
    t = teile[-1]; k = t.lower()
    if k in FEST:
        c = FEST[k]
        if k == "tab": c = 0xA500 if ks & ALT else 0x9400 if ks & STRG else 0x0F00 if ks & SHIFT else c
        elif ks & ALT and k in ("enter", "eingabe"): c = 0x1C00
        elif ks & ALT and k == "esc": c = 0x0100
        elif ks & ALT and k in ("back", "rueck"): c = 0x0E00
        elif ks & STRG and k in ("enter", "eingabe"): c = 0x1C0A
        elif ks & STRG and k in ("back", "rueck"): c = 0x0E7F
        return c, ks
    if k[0] == "f" and k[1:].isdigit() and 1 <= int(k[1:]) <= 12:
        n = int(k[1:]) - 1; st = 3 if ks & ALT else 2 if ks & STRG else 1 if ks & SHIFT else 0
        return ((0x3B, 0x54, 0x5E, 0x68)[st] + n if n < 10 else (0x85, 0x87, 0x89, 0x8B)[st] + n - 10) << 8, ks
    if k in GRAU:
        s = GRAU[k]
        return (s + 0x50 if ks & ALT else STRGGRAU[s] if ks & STRG else s) << 8, ks
    if len(t) == 1:
        c, u = zeichen(t)
        if ks & ALT: return ((c >> 8) + 0x76 if "1" <= t <= "9" or t == "0" else c >> 8) << 8, ks
        if ks & STRG and "a" <= k <= "z": return c & 0xFF00 | ord(k) - 96, ks
        if ks & SHIFT and u == 0 and len(t.upper()) == 1: return c & 0xFF00 | t.upper().encode("cp437", "replace")[0], ks
        return c, ks | u
    raise FernFehler(f"Taste {name} unbekannt", 2)


KNOPF = {"links": 1, "rechts": 2, "mitte": 3, "1": 1, "2": 2, "3": 3}


def datum(d, z): return f"{(d >> 9) + 1980:04}-{d >> 5 & 15:02}-{d & 31:02} {z >> 11:02}:{z >> 5 & 63:02}" if d else " " * 16


def ausfuehren(f, a, aus=print):
    """einen Befehl ausfuehren; a = Liste aus Befehl und Parametern"""
    b, p = a[0].lower(), a[1:]; z = lambda i: int(p[i], 0)
    def genau(*n):
        if len(p) not in n: raise FernFehler(f"{b}: Zahl der Parameter falsch", 2)
    try:
        if b == "info": genau(0); aus(f.ruf(INFO).decode("cp437").rstrip("\n"))
        elif b == "tasks":
            genau(0); d = f.ruf(TASKS)
            while d: t, kb, fl = struct.unpack("<3H", d[:6]); e = d.index(b"\0", 6); aus(f"{t:3} {kb:5} KB  {d[6:e].decode('cp437')}"); d = d[e + 1:]
        elif b == "taskende": genau(1); f.ruf(TASKENDE, struct.pack("<H", z(0)))
        elif b == "text":
            if not p: raise FernFehler("text: was?", 2)
            f.eingabe([(1, *zeichen(c), 0) for c in " ".join(p).replace("\\n", "\n").replace("\\t", "\t")])
        elif b == "taste":
            if not p: raise FernFehler("taste: welche?", 2)
            f.eingabe([x for t in p for x in ((1, *taste(t), 0), (100, 200, 0, 0))])   # Menues und Fenster brauchen nach einer Taste etwas Zeit
        elif b == "halten":
            genau(2); c = {SHIFT: 0x2A, STRG: 0x1D, ALT: 0x38}.get(UM.get(p[0].lower())) or taste(p[0])[0] >> 8
            if not c: raise FernFehler(f"halten: Taste {p[0]} hat keinen Scancode", 2)
            f.eingabe([(2, c, 1, 0), (100, z(1), 0, 0), (2, c, 0, 0)])
        elif b == "maus": genau(2); f.eingabe([(3, z(0), z(1), 0)])
        elif b in ("klick", "doppelklick"):
            genau(2, 3); k = KNOPF.get(p[2] if len(p) > 2 else "links")
            if not k: raise FernFehler("klick: links, rechts oder mitte", 2)
            f.eingabe([(3, z(0), z(1), 0)] + [(4, z(0), z(1), k), (5, z(0), z(1), k)] * (2 if b[0] == "d" else 1))
        elif b == "ziehen":
            genau(4); x, y, u, v = (z(i) for i in range(4)); n = 8
            f.eingabe([(3, x, y, 0), (4, x, y, 1)] + [(3, x + (u - x) * i // n, y + (v - y) * i // n, 0) for i in range(1, n + 1)] + [(100, 100, 0, 0), (5, u, v, 1)])
        elif b == "rad": genau(3); f.eingabe([(3, z(0), z(1), 0), (6, z(0), z(1), z(2))])
        elif b == "liste":
            genau(1); m = p[0]
            if not any(c in m for c in "*?"): m = m.rstrip("\\/") + "\\*.*"
            r = f.liste(m)
            if not r and m != p[0] and len(p[0].rstrip("\\/")) > 2: raise FernFehler("Ordner nicht gefunden")   # jeder Unterordner hat mindestens "."
            for n, at, d, t, g in r: aus(f"{datum(d, t)} {'<ORDNER>' if at & 16 else g:>10} {''.join(c if at & w else '-' for c, w in (('r', 1), ('h', 2), ('s', 4)))} {n}")
        elif b == "holen":
            genau(1, 2); t = time.time(); n, c = f.holen(p[0], p[1] if len(p) > 1 else p[0].replace("\\", "/").split("/")[-1].split(":")[-1]); t = time.time() - t; aus(f"{n} Bytes, CRC {c:08X}, {n / 1024 / max(t, .01):.0f} KB/s")
        elif b == "senden":
            ohne = bool(p) and p[0] == "--schnell"; p = p[ohne:]; genau(2); t = time.time(); n, c = f.senden(p[0], p[1], not ohne); t = time.time() - t; aus(f"{n} Bytes, CRC {c:08X}, {n / 1024 / max(t, .01):.0f} KB/s")
        elif b == "pruefen": genau(1); f.schicken(PRUEFEN, pfad(p[0])); aus("%d Bytes, CRC %08X" % struct.unpack("<II", f.antwort(600)[1]))
        elif b == "loeschen": genau(1); f.ruf(LOESCHEN, pfad(p[0]))
        elif b == "ordner": genau(1); f.ruf(ORDNER, pfad(p[0]))
        elif b == "ordnerweg": genau(1); f.ruf(ORDNERWEG, pfad(p[0]))
        elif b == "umbenennen": genau(2); f.ruf(UMBENENNEN, pfad(p[0]) + pfad(p[1]))
        elif b == "start":
            fl = 0; w = 600.0
            while p and p[0] in ("--voll", "--warte"):
                if p[0] == "--voll": fl = 1; p = p[1:]
                elif len(p) < 2: raise FernFehler("start: --warte SEKUNDEN", 2)
                else: w = float(p[1]); p = p[2:]
            if not p: raise FernFehler("start: welches Programm?", 2)
            arg = " ".join(p[1:]).encode("cp437", "replace")
            if len(arg) > 126: raise FernFehler("start: Parameter laenger als 126 Zeichen", 2)
            t, r = struct.unpack("<II", f.ruf(START, bytes([fl]) + pfad(p[0]) + arg + b"\0", w))   # DOS-Programme halten RD2 an, Antwort erst danach
            aus(f"Task {t}" if t else "RD2 endet, Programm laeuft allein" if fl else f"DOS-Programm beendet, Rueckgabe {r & 0xFF}")
        elif b in ("beenden", "neustart-rd2", "neustart-rechner"): genau(0); f.ruf(BEENDEN, bytes([("beenden", "neustart-rd2", "neustart-rechner").index(b)]))
        elif b == "nichts": genau(0); f.ruf(NICHTS)
        elif b == "wache":
            genau(1)
            if z(0) and not 10 <= z(0) <= 3600: raise FernFehler("wache: 10 bis 3600 Sekunden, 0 = aus", 2)
            f.ruf(WACHE, struct.pack("<H", z(0)))
        else: raise FernFehler(f"Befehl {b} unbekannt", 2)
    except ValueError as e: raise FernFehler(f"{b}: {e}", 2)
    except OSError as e: raise FernFehler(f"{b}: {e}", 1)


def zeilen(fd, ruhe):
    """Zeilen, sobald sie da sind; selbst gepuffert, sonst blieben bei mehreren auf einmal die uebrigen in readline() liegen. ruhe(): 25 s kam nichts"""
    import select
    p = b""
    while True:
        while b"\n" in p: z, _, p = p.partition(b"\n"); yield z.decode("utf-8", "replace")
        while not select.select([fd], [], [], 25)[0]: ruhe()
        d = os.read(fd, 4096)
        if not d:
            if p: yield p.decode("utf-8", "replace")
            return
        p += d


def folge(f, eingabe):
    """Zeilen von der Eingabe; lebt mit Lebenszeichen, wenn lange nichts kommt"""
    schlecht = 0
    for l in zeilen(eingabe.fileno(), lambda: f.ruf(NICHTS)):
        try:
            a = shlex.split(l.replace("\\", "\\\\"), comments=True)
            if not a: continue
            if a[0] == "ende": return schlecht
            if a[0] == "warte":
                bis = time.time() + (float(a[1]) if len(a) > 1 else 0)
                while (r := bis - time.time()) > 0: time.sleep(min(r, 20)); f.ruf(NICHTS)
                continue
            ausfuehren(f, a, lambda t: print(t, flush=True)); print("ok", flush=True)
        except FernFehler as e:
            print(f"FEHLER {e}", flush=True); schlecht = 1
            if e.code == 3: return 3
        except ValueError as e: print(f"FEHLER {l.strip()}: {e}", flush=True); schlecht = 1   # offenes Anfuehrungszeichen, warte abc
    return schlecht


def main(a):
    rechner, kd, zeit = os.environ.get("RDFERN_RECHNER"), os.environ.get("RDFERN_KENNWORTDATEI"), 20.0; kw = os.environ.get("RDFERN_KENNWORT")
    while a and a[0].startswith("-"):
        if a[0] in ("-h", "--help", "--hilfe"): print(__doc__); return 0
        if len(a) < 2 or a[0] not in ("-r", "-k", "-z"): print(__doc__, file=sys.stderr); return 2
        if a[0] == "-r": rechner = a[1]
        elif a[0] == "-k": kd = a[1]; kw = None
        else:
            try: zeit = float(a[1])
            except ValueError: print("rdfern: -z braucht eine Zahl", file=sys.stderr); return 2
        a = a[2:]
    if not a: print(__doc__, file=sys.stderr); return 2
    if not rechner: print("rdfern: kein Rechner (-r oder RDFERN_RECHNER)", file=sys.stderr); return 2
    if kw is None and kd:
        try: kw = open(kd, encoding="utf-8").readline().rstrip("\r\n")
        except OSError as e: print(f"rdfern: Kennwortdatei: {e}", file=sys.stderr); return 2
    if not kw: print("rdfern: kein Kennwort (-k DATEI, RDFERN_KENNWORT)", file=sys.stderr); return 2
    h, _, p = rechner.partition(":")
    try: port = int(p) if p else PORT
    except ValueError: print("rdfern: Port falsch", file=sys.stderr); return 2
    try:
        if a[0] == "bereit":
            bis = time.time() + float(a[1] if len(a) > 1 else 120)
            while True:
                try: Fern(h, port, kw, min(zeit, 10)).zu(); print("bereit"); return 0
                except FernFehler as e:
                    if e.code != 3 or time.time() > bis: raise
                time.sleep(2)
        f = Fern(h, port, kw, zeit)
        try:
            if a[0] == "folge": return folge(f, sys.stdin)
            ausfuehren(f, a)
        finally: f.zu()
        return 0
    except FernFehler as e: print(f"rdfern: {e}", file=sys.stderr); return e.code
    except KeyboardInterrupt: return 130


if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
