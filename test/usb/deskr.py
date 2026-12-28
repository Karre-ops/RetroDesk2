#!/usr/bin/env python3
"""USB-Speicher mit unsinnigen Angaben in den Deskriptoren an UHCI, OHCI, EHCI und xHCI, gerufen von test/usbdeskr.sh.
Der Speicher ist ein Programm am anderen Ende von QEMUs usb-redir (usbredir-Protokoll 0.7) und nimmt es genau: groessere Pakete, als das Tempo
erlaubt, beantwortet er mit STALL. Was der Treiber am Controller eintraegt, liest der Test aus den Meldungen von QEMU (-trace) und bei xHCI aus dem Speicher.
Aufruf im Hauptordner: deskr.py ORDNER [Controller[:Fall] ...]    TREIBER: andere USB.K32 oder RDUSB.SYS; KERN32=1 wie sonst. GPL v2 oder spaeter."""
import os, re, select, socket, struct, subprocess, sys, time
T = os.path.abspath(sys.argv[1]); K32 = bool(os.environ.get('KERN32'))
TR = os.environ.get('TREIBER') or ('out/USB.K32' if K32 else 'out/RDUSB.SYS'); TN = 'USB.K32' if K32 else 'RDUSB.SYS'
HC = {'uhci': ('piix3-usb-uhci', 1), 'ohci': ('pci-ohci', 1), 'ehci': ('usb-ehci', 2), 'xhci': ('qemu-xhci', 2), 'xhciss': ('qemu-xhci', 3), 'uhcils': ('piix3-usb-uhci', 0)}
GR = {0: 8, 1: 64, 2: 512, 3: 1024}   # groesstes erlaubtes Bulk-Paket je Tempo (0 LS, 1 FS, 2 HS, 3 SS); 0: LS kennt kein Bulk
schlecht = 0


def ok(was, gut, zusatz=''):
    global schlecht
    print(('ok     ' if gut else 'FEHLER ') + was + (f' ({zusatz})' if zusatz else ''), flush=True); schlecht |= not gut


# Fall: (EP0-Groesse oder None, Bulk ein, Bulk aus, Sonderfall, Speicher benutzbar?)
def faelle(v):
    m = GR[v]
    return {
        'gut': (None, m, m, '', True),
        'null': (0 if v == 1 else None, 0, 0, '', True),
        'gross': (255 if v != 3 else None, 0x7FF, 0x7FF, '', True),
        'grossbulk': (None, 0x7FF, 0x7FF, '', True),
        **({'ep8': (8, m, m, '', True), 'ep16': (16, m, m, '', True)} if v == 2 else {}),   # High Speed kennt an Endpunkt 0 nur 64
        'krumm': (None, m - 12, m - 12, '', True),
        'laenge0': (None, m, m, 'laenge0', False),                               # Deskriptor der Laenge 0 vor den Endpunkten
        'kurzep': (None, m, m, 'kurzep', False),                                 # Endpunkte mit 4 statt 7 Bytes
        'ep0': (None, m, m, 'ep0', False),                                       # Bulk an Endpunkt 0
        'gesamt5': (None, m, m, 'gesamt5', False),                               # Gesamtlaenge kleiner als der Kopf
        'gesamtgross': (None, m, m, 'gesamtgross', True),                        # Gesamtlaenge FFFFh, es kommen nur 32 Bytes
        'abgeschnitten': (None, m, m, 'abgeschnitten', False),                   # es kommt nur der Kopf der Konfiguration
    }


class Speicher:
    """Mass Storage, Bulk-Only, 512-Byte-Sektoren"""
    def __init__(s, tempo, fall, bild):
        s.v = tempo; s.mps0, s.ein, s.aus, s.art, _ = faelle(tempo)[fall]; s.m = GR[tempo]; s.bild = bild
        s.zu = b''; s.csw = None; s.daten = b''; s.fehlt = 0; s.sense = 0; s.zugross = 0; s.befehle = 0

    def geraet(s):
        e0 = {0: 8, 1: 64, 2: 64, 3: 9}[s.v] if s.mps0 is None else s.mps0
        return struct.pack('<BBHBBBBHHHBBBB', 18, 1, 0x300 if s.v == 3 else 0x200, 0, 0, 0, e0, 0x1234, 0x5678, 0x100, 0, 0, 0, 1)

    def konfig(s):
        e = 0 if s.art == 'ep0' else 1; a = 0 if s.art == 'ep0' else 2; k = 4 if s.art == 'kurzep' else 7
        ep = struct.pack('<BBBBHB', k, 5, 0x80 | e, 2, s.ein, 0)[:k] + struct.pack('<BBBBHB', k, 5, a, 2, s.aus, 0)[:k]
        r = struct.pack('<BBBBBBBBB', 9, 4, 0, 0, 2, 8, 6, 0x50, 0) + (b'\0\0\0\0' if s.art == 'laenge0' else b'') + ep
        g = {'gesamt5': 5, 'gesamtgross': 0xFFFF}.get(s.art, 9 + len(r))
        return struct.pack('<BBHBBBBB', 9, 2, g, 1, 1, 0, 0x80, 50) + r

    def steuern(s, rt, rq, wert, n):   # (Status, Daten)
        if rt == 0x80 and rq == 6:
            d = {1: s.geraet(), 2: s.konfig()}.get(wert >> 8)
            if d is None: return 4, b''
            return 0, (d[:9] if s.art == 'abgeschnitten' and wert >> 8 == 2 else d)[:n]
        if rt == 0xA1 and rq == 0xFE: return 0, b'\0'
        if rt == 0x21 and rq == 0xFF: s.zu = b''; s.csw = None; s.daten = b''; s.fehlt = 0; return 0, b''
        return 0, b''

    def befehl(s, c):
        tag, n, fl = struct.unpack_from('<III', c, 4)[0], struct.unpack_from('<I', c, 8)[0], c[12]; b = c[15:31]; d = b''; st = 0; op = b[0]; s.befehle += 1; z = len(s.bild) // 512
        if op == 0x12: d = bytes([0, 0x80, 4, 2, 31, 0, 0, 0]) + b'RD2     UNSINN          1.00'
        elif op == 3: d = bytes([0x70, 0, s.sense, 0, 0, 0, 0, 10, 0, 0, 0, 0, 0x20 if s.sense else 0, 0, 0, 0, 0, 0]); s.sense = 0
        elif op == 0x25: d = struct.pack('>II', z - 1, 512)
        elif op == 0x23: d = struct.pack('>IIBBH', 8, z, 2, 0, 512)
        elif op == 0x1A: d = bytes([3, 0, 0, 0])
        elif op == 0x28: a, k = struct.unpack('>I', b[2:6])[0], struct.unpack('>H', b[7:9])[0]; d = bytes(s.bild[a * 512:(a + k) * 512])
        elif op == 0x2A: s.ziel = struct.unpack('>I', b[2:6])[0] * 512; s.fehlt = n
        elif op not in (0, 0x1B, 0x1E, 0x35): st = 1; s.sense = 5
        s.csw = struct.pack('<IIIB', 0x53425355, tag, n - len(d) if fl & 0x80 else 0, st); s.daten = d[:n]

    def raus(s, d):    # Paket vom Rechner
        if s.v == 1 and s.uhci and len(d) > s.m: s.zugross = max(s.zugross, len(d)); return 4
        if s.fehlt: s.bild[s.ziel:s.ziel + len(d)] = d; s.ziel += len(d); s.fehlt -= len(d); return 0
        if len(d) != 31 or d[:4] != b'USBC': return 4
        s.befehl(d); return 0

    def rein(s, n):    # Paket zum Rechner
        if s.daten: d, s.daten = s.daten[:n], s.daten[n:]; return 0, d
        if s.csw: d, s.csw = s.csw, None; return 0, d[:n]
        return 4, b''


class Redir:
    """Gegenstelle zu QEMUs usb-redir"""
    def __init__(s, sock, sp): s.s = sock; s.p = sp; s.b = b''; s.an = s.da = False
    def send(s, typ, nr, d): s.s.sendall(struct.pack('<IIQ' if typ else '<III', typ, len(d), nr) + d)

    def start(s):
        s.send(0, 0, b'deskr'.ljust(64, b'\0') + struct.pack('<I', 1 << 1 | 7 << 4))          # Geraeteversion, Paketgroessen, lange Nummern und Laengen (xHCI verlangt sie)

    def stecken(s):
        art = [255] * 32; mp = [0] * 32; art[0] = art[16] = 0; mp[0] = mp[16] = 8 if s.p.v == 0 else 512 if s.p.v == 3 else 64
        for e in (17, 2): art[e] = 2; mp[e] = s.p.m
        s.send(4, 0, struct.pack('<I', 1) + bytes(32) + bytes([8]).ljust(32, b'\0') + bytes([6]).ljust(32, b'\0') + bytes([0x50]).ljust(32, b'\0'))
        s.send(5, 0, bytes(art) + bytes(32) + bytes(32) + struct.pack('<32H', *mp))
        s.send(1, 0, struct.pack('<BBBBHHH', s.p.v, 0, 0, 0, 0x1234, 0x5678, 0x100)); s.an = True

    def lies(s):
        d = s.s.recv(65536)
        if not d: return False
        s.b += d
        while len(s.b) >= 16:
            k = 16 if s.da else 12; typ, n, nr = struct.unpack_from('<IIQ' if s.da else '<III', s.b)   # nur der Gruss hat die kurze Nummer
            if len(s.b) < k + n: break
            d = s.b[k:k + n]; s.b = s.b[k + n:]; s.paket(typ, nr, d)
        return True

    def paket(s, typ, nr, d):
        if typ == 0: s.da = True
        elif typ == 6: s.send(8, nr, bytes([0, d[0]]))
        elif typ == 7: s.send(8, nr, bytes([0, 1]))
        elif typ in (9, 10): s.send(11, nr, bytes([0, d[0], 0]))
        elif typ == 21: s.send(101, nr, struct.pack('<BBHIH', 0x81, 1, 0, 0, 0))              # abgebrochen
        elif typ == 100:
            ep, rq, rt, _, w, i, n = struct.unpack_from('<BBBBHHH', d); st, a = s.p.steuern(rt, rq, w, n)
            if ep & 0x80: s.send(100, nr, struct.pack('<BBBBHHH', ep, rq, rt, st, w, i, len(a)) + a)
            else: s.send(100, nr, struct.pack('<BBBBHHH', ep, rq, rt, st, w, i, n if not st else 0))
        elif typ == 101:
            ep, _, n, stream, hoch = struct.unpack_from('<BBHIH', d); n |= hoch << 16
            if ep & 0x80: st, a = s.p.rein(n); s.send(101, nr, struct.pack('<BBHIH', ep, st, len(a) & 0xFFFF, stream, len(a) >> 16) + a)
            else: st = s.p.raus(d[10:]); s.send(101, nr, struct.pack('<BBHIH', ep, st, 0 if st else n & 0xFFFF, stream, 0 if st else n >> 16))


def monitor(f, befehl):
    s = socket.socket(socket.AF_UNIX); s.connect(f); s.settimeout(3); a = b''
    def bis():
        a = b''
        while not a.endswith(b'(qemu) '): a += s.recv(65536)
        return a.decode('latin-1')
    bis(); s.sendall(befehl.encode() + b'\n'); a = bis(); s.close(); return a


def xp(f, adr, n): return [int(x, 16) for z in re.findall(r'^[0-9a-f]+: (.*)$', monitor(f, f'xp /{n}xw 0x{adr:x}').replace('\r', ''), re.M) for x in z.split()]


def lauf(c, fall):
    dev, v = HC[c]; vor = f'{c} {fall}'; gutsoll = faelle(v)[fall][4] and v != 0
    with open(f'{T}/ae.txt', 'w') as h: h.write('@echo off\nctty aux\necho BEREIT\nA:\\KURZ.COM\nA:\\USBSCAN.COM\ntype C:\\EINS.TXT\ncopy C:\\GROSS.BIN A:\\G.BIN\ncopy A:\\G.BIN C:\\NEU.BIN\nA:\\USBSCAN.COM\necho ENDE\n')
    env = dict(os.environ, NUR='RD2.EXE', FMT='1440', SHELLZEILE=f'DEVICE=A:\\{TN}\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F')
    subprocess.run(['bash', 'tools/mkdisk.sh', f'{T}/a.img', f'{T}/ae.txt'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['mcopy', '-o', '-i', f'{T}/a.img', 'src/disk/freecom/COMMAND.COM', 'obj/USBSCAN.COM', f'{T}/KURZ.COM', '::/'], check=True); subprocess.run(['mcopy', '-o', '-i', f'{T}/a.img', TR, '::/' + TN], check=True)
    subprocess.run(['mcopy', '-o', '-i', f'{T}/a.img', 'out/RDKERN.SYS' if K32 else 'src/disk/fdkern/KERNEL.SYS', '::/KERNEL.SYS'], check=True)
    ser, mon, red, spur = f'{T}/com1.txt', f'{T}/m.sock', f'{T}/r.sock', f'{T}/spur.txt'
    for f in (ser, mon, red, spur):
        if os.path.exists(f): os.unlink(f)
    ls = socket.socket(socket.AF_UNIX); ls.bind(red); ls.listen(1); sp = Speicher(v, fall, bytearray(open(f'{T}/stick.img', 'rb').read())); sp.uhci = c == 'uhci'
    q = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={T}/a.img,format=raw,if=floppy', '-boot', 'a', '-serial', f'file:{ser}',
                          '-monitor', f'unix:{mon},server,nowait', '-device', f'{dev},id=u', '-chardev', f'socket,id=r,path={red}', '-device', 'usb-redir,chardev=r,bus=u.0'
                          ] + [x for t in ('usb_uhci_td_load', 'usb_ohci_ed_pkt_flags', 'usb_ehci_qh_fields', 'usb_xhci_oper_write') for x in ('-trace', t)], stdout=subprocess.DEVNULL, stderr=open(spur, 'w'))
    t0 = time.time(); r = None; d = ''; mpx = None; vorher = 0
    try:
        ls.settimeout(10); s, _ = ls.accept(); r = Redir(s, sp); r.start()
        while time.time() - t0 < 100 and q.poll() is None:
            if select.select([s], [], [], 0.1)[0] and not r.lies(): break
            if os.path.exists(ser):
                d = open(ser, 'rb').read().decode('latin-1').replace('\r', '')
                if '\nENDE' in d: break
                if '\nBEREIT' in d and r.da and not r.an:   # erst jetzt anstecken: das BIOS von QEMU haengt sich an manchem davon selbst auf
                    vorher = os.path.getsize(spur); r.stecken()
        if c.startswith('xhci'):   # Kontexte: DCBAA aus Register 30h, Slot 1..; EP0 bei Index 1, EP1 ein 3, EP2 aus 4
            z = re.findall(r'usb_xhci_oper_write off 0x0*30, val 0x([0-9a-f]+)', open(spur, errors='replace').read())
            if z:
                for slot in range(1, 17):
                    k = xp(mon, int(z[-1], 16) + 8 * slot, 2)[0]
                    if k: w = xp(mon, k, 8 * 5); mpx = [w[8 * i + 1] >> 16 for i in (1, 3, 4)]; break
    finally:
        if q.poll() is None: q.kill()
        q.wait(); ls.close()
        if r: r.s.close()
    tr = open(spur, errors='replace').read()[vorher:]; aus = []
    da = 'USB-Sticks: 1' in d and 'HALLO VOM SPEICHER' in d; open(f'{T}/neu.img', 'wb').write(sp.bild)
    x = subprocess.run(['mtype', '-i', f'{T}/neu.img', '::/NEU.BIN'], capture_output=True).stdout; heil = subprocess.run(['fsck.fat', '-n', f'{T}/neu.img'], capture_output=True).returncode == 0
    ok(f'{vor}: Rechner laeuft weiter', '\nENDE' in d and 'ABSTURZ' not in d, '' if '\nENDE' in d else d[-200:].replace('\n', ' | '))
    if gutsoll: ok(f'{vor}: Speicher benutzbar, 20000 Bytes gelesen und geschrieben', da and x == GROSS and heil, f'gefunden {int("USB-Sticks: 1" in d)}, gleich {int(x == GROSS)}, Dateisystem {int(heil)}')
    else: ok(f'{vor}: Speicher abgelehnt, nichts geschrieben', 'USB-Sticks: 0' in d and 'USB-Sticks: 1' not in d and sp.bild == ALT, f'Befehle {sp.befehle}')
    # was am Controller steht: nur erlaubte Werte
    if c in ('uhci', 'uhcils'): w = {(((int(t, 16) >> 21) + 1) & 0x7FF) for t in re.findall(r'usb_uhci_td_load .*token 0x([0-9a-f]+)', tr)}; aus = sorted(x for x in w if x > sp.m); wert = max(w, default=0)
    elif c == 'ohci': w = {int(t) for t in re.findall(r'usb_ohci_ed_pkt_flags .*mps=(\d+)', tr)}; aus = sorted(w - {8, 16, 32, 64}); wert = sorted(w)
    elif c == 'ehci': w = {(int(e), int(m)) for m, e in re.findall(r'usb_ehci_qh_fields .*mplen (\d+), eps \d+, ep (\d+)', tr)}; aus = sorted(x for x in w if x[1] not in ((64,) if x[0] == 0 else (8, 16, 32, 64, 128, 256, 512)) and x[1]); wert = sorted(w)
    else: w = mpx or []; aus = [x for i, x in enumerate(w) if x not in ((8, 16, 32, 64, 512) if i == 0 else (0, 8, 16, 32, 64, 128, 256, 512, 1024)) or v == 2 and (x > 512 if i else x != 64)]; wert = w
    ok(f'{vor}: nur erlaubte Paketgroessen am Controller', not aus and not sp.zugross, f'{wert}' + (f', unerlaubt {aus}' if aus else ''))


open(f'{T}/KURZ.COM', 'wb').write(bytes.fromhex('31c08ec0268b1e6c0483c312f426391e6c0472f8c3'))   # 18 Takte (1 s) warten
GROSS = bytes((i * 7 + i // 512) & 255 for i in range(20000)); f = f'{T}/stick.img'
with open(f, 'wb') as h: h.truncate(8 << 20)
subprocess.run(['mformat', '-i', f, '-T', '16384', '-h', '16', '-s', '32', '-c', '1', '-v', 'UNSINN', '::'], check=True)
open(f'{T}/e', 'wb').write(b'HALLO VOM SPEICHER\r\n'); open(f'{T}/g', 'wb').write(GROSS)
subprocess.run(['mcopy', '-i', f, f'{T}/e', '::/EINS.TXT'], check=True); subprocess.run(['mcopy', '-i', f, f'{T}/g', '::/GROSS.BIN'], check=True); ALT = bytearray(open(f, 'rb').read())
for a in sys.argv[2:] or list(HC):
    c, _, fa = a.partition(':')
    for x in [fa] if fa else ['gut'] if c == 'uhcils' else faelle(HC[c][1]): lauf(c, x)
print('USBDESKR: ' + ('FEHLER' if schlecht else 'alles ok')); sys.exit(schlecht)
