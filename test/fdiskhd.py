#!/usr/bin/env python3
"""RDFDISK an fertigen Platten mit FAT32, LBA-Typen und erweiterter 0Fh, aufgerufen von test/fdisk.sh. fdiskhd.py [FALL...]
Bedient wird mit Tasten, geprueft werden die Liste im Protokoll und am Host jede Partitionstabelle samt Kette. ALTBAU=Ordner nimmt
RDFDISK.EXE und RDDISK.MOD von dort (Gegenprobe). Mit KERN32=1 auf dem 32-Bit-Kern, sonst auf FreeDOS."""
import os, shutil, struct, subprocess, sys, time
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); ALT = os.environ.get('ALTBAU'); O = H + '/obj/fdiskhd%s/' % ('_alt' if ALT else ''); os.makedirs(O, exist_ok=True); os.makedirs('/tmp', exist_ok=True)
os.environ['PATH'] += ':/usr/sbin'; os.environ['MTOOLS_SKIP_CHECK'] = '1'; Z = 16065; schlecht = 0
def ok(t, g, zusatz=''):
    global schlecht; print(('ok     ' if g else 'FEHLER ') + t + ('' if g else f'  {zusatz}'), flush=True); schlecht += not g
def sh(*a, **k): return subprocess.run(a, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **k)
def chs(l): c, r = divmod(l, Z); h, s = divmod(r, 63); return bytes([254, 255, 255]) if c > 1023 else bytes([h, c >> 2 & 0xC0 | s + 1, c & 255])
def pe(b, i, akt, typ, ab, n, vor=0): o = 446 + 16 * i; b[o:o + 16] = bytes([akt]) + chs(vor + ab) + bytes([typ]) + chs(vor + ab + n - 1) + struct.pack('<II', ab, n)
def sek(f, n, b=None):
    with open(f, 'r+b') as h:
        h.seek(n * 512)
        if b is None: return h.read(512)
        h.write(b)
def mache(f, zyl, pri, ext=None, log=()):
    """pri: (aktiv, Typ, Zylinder ab, bis) je Platz; ext: (Platz, Typ, ab, bis); log: (Typ, ab, bis). FAT wird formatiert, Datei NAME.TXT = Typ und Lage"""
    m = bytearray(512); m[:440] = b'\xCD\x18' + bytes(range(256)) + bytes(182); m[510:] = b'\x55\xAA'; t = []
    with open(f, 'wb') as h: h.truncate(zyl * Z * 512)
    for i, (akt, typ, a, b) in enumerate(pri): s = a * Z or 63; pe(m, i, akt, typ, s, b * Z - s); t.append((typ, s, b * Z - s))
    if ext:
        i, typ, a, b = ext; pe(m, i, 0, typ, a * Z, (b - a) * Z)
        for k, (lt, la, lb) in enumerate(log):
            e = bytearray(512); e[510:] = b'\x55\xAA'; pe(e, 0, 0, lt, 63, (lb - la) * Z - 63, la * Z); t.append((lt, la * Z + 63, (lb - la) * Z - 63))
            if k + 1 < len(log): pe(e, 1, 0, 5, (log[k + 1][1] - a) * Z, (log[k + 1][2] - log[k + 1][1]) * Z, a * Z)
            sek(f, la * Z, e)
    sek(f, 0, m)
    for typ, s, n in t:
        ft = {1: '12', 4: '16', 6: '16', 14: '16', 11: '32', 12: '32'}.get(typ)
        if not ft: continue
        sh('mkfs.fat', '-F', ft, '-h', str(s), '-g', '255/63', '-i', '%08X' % (s * 77 & 0xFFFFFFFF), '--offset', str(s), f, str(n // 2))
        open(O + 'n.txt', 'w').write('%02X ab %d\n' % (typ, s) * 50); sh('mcopy', '-i', f'{f}@@{s * 512}', O + 'n.txt', '::/P%d.TXT' % s)
def lies(f):
    """Tabelle am Host: Liste (Art, aktiv, Typ, erster Sektor absolut, Anzahl), prueft Kennungen, Kette und Ueberschneidung"""
    m = sek(f, 0); r = []; gut = m[510:] == b'\x55\xAA'; gr = os.path.getsize(f) // 512
    for i in range(4):
        a, t = m[446 + 16 * i], m[450 + 16 * i]; s, n = struct.unpack_from('<II', m, 454 + 16 * i)
        if t: r.append(('E' if t in (5, 15) else 'P', a, t, s, n))
        if t in (5, 15):
            q = s; v = 0
            while 1:
                e = sek(f, q); gut &= e[510:] == b'\x55\xAA'; lt = e[450]; ls, ln = struct.unpack_from('<II', e, 454)
                if lt: r.append(('L', e[446], lt, q + ls, ln)); gut &= s < q + ls and q + ls + ln <= s + n
                if e[466] not in (5, 15) or v > 25: break
                q = s + struct.unpack_from('<I', e, 470)[0]; v += 1
    x = sorted((e[3], e[4]) for e in r if e[0] != 'E'); y = sorted((e[3], e[4]) for e in r if e[0] != 'L')
    for l in (x, y): gut &= all(a[0] + a[1] <= b[0] for a, b in zip(l, l[1:])) and all(a[0] + a[1] <= gr for a in l)
    return r, gut
def inhalt(f, e):
    """Datei der Partition noch lesbar?"""
    g = subprocess.run(['mtype', '-i', f'{f}@@{e[3] * 512}', '::/P%d.TXT' % e[3]], capture_output=True); return g.returncode == 0 and g.stdout.replace(b'\r', b'').startswith(b'%02X ab %d\n' % (e[2], e[3]))
class Lauf:
    def __init__(s, n, hds, heim=None):
        """heim: (Laufwerk, Plattenabbild, Sektor): RD2 dorthin kopieren und von dort starten"""
        s.n = n; s.ser = O + n + '.ser'; s.sock = f'/tmp/fdhd_{n}{"a" if ALT else ""}.sock'; img = O + n + '.img'; ae = O + n + '.ae'; lw = heim[0] if heim else 'A'
        open(ae, 'w').write(f'@echo off\n{lw}:\\RD2\\RD2.EXE /NOMAUS /VGA {lw}:\\RD2\\RDFDISK.EXE\nA:\\FDAPM.COM POWEROFF\n')
        l = [x.split()[0] for x in open(H + '/tools/budget.txt', encoding='latin-1') if len(x.split()) > 3 and x.split()[3] == 'S']
        env = dict(os.environ, NUR=' '.join(l + ['RDFDISK.EXE', 'RDDISK.MOD', 'ATA.K32']), FMT='1440')
        if os.environ.get('KERN32'): env['SHELLZEILE'] = 'DEVICE=A:\\RD2\\ATA.K32\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P'
        subprocess.run(['bash', 'tools/mkdisk.sh', img, ae], cwd=H, env=env, check=True, stdout=subprocess.DEVNULL)
        if ALT: sh('mcopy', '-o', '-i', img, ALT + '/RDFDISK.EXE', ALT + '/RDDISK.MOD', '::/RD2/')
        if heim: shutil.rmtree(O + 'RD2', True); sh('mcopy', '-s', '-i', img, '::/RD2', O); sh('mcopy', '-s', '-i', f'{heim[1]}@@{heim[2] * 512}', O + 'RD2', '::/'); shutil.rmtree(O + 'RD2')
        open(s.ser, 'w').close(); s.q = subprocess.Popen(['timeout', '-k', '5', '200', 'qemu-system-i386', '-cpu', 'pentium', '-m', '8', '-display', 'none', '-no-reboot', '-drive', f'file={img},format=raw,if=floppy', *sum((['-drive', f'file={h},format=raw,if=ide,index={i}'] for i, h in enumerate(hds)), []), '-boot', 'a', '-serial', 'file:' + s.ser, '-monitor', f'unix:{s.sock},server,nowait'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s.listen = 0; s.neueliste()
    def t(s): return open(s.ser, encoding='cp437').read().replace('\r', '')
    def warte(s, w, n=1, zeit=60):
        for i in range(zeit * 5):
            if s.t().count(w) >= n: return True
            time.sleep(.2)
        ok(f'{s.n}: "{w}" kommt ({n})', 0, s.t()[-400:]); return False
    def Q(s, *a): subprocess.run(['timeout', '20', 'python3', H + '/test/qemu/qmon.py', *a], env=dict(os.environ, QMON=s.sock), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    def neueliste(s): s.listen += 1; s.warte('RDFDISK: Liste bereit', s.listen, 40); time.sleep(1.5); return s.liste()
    def liste(s):
        v = s.t().split('RDFDISK: Liste bereit')[-2].split('\n'); return [x for x in v if x.endswith(' MB') and x[:2] != 'K3']
    def taste(s, k, *folge):
        """Taste, danach je Meldung (Nummer, 'ja'/'nein'/'ok')"""
        g = {n: s.t().count(f'RDFDISK: Meldung {n}\n') for n, a in folge}; s.Q('sendkey ' + k)
        for n, a in folge:
            g[n] += 1
            if not s.warte(f'RDFDISK: Meldung {n}\n', g[n], 15): return False
            time.sleep(1.5); s.Q(*(['sendkey tab', 'sleep0.3'] if a == 'tab' else []), 'sendkey ret'); time.sleep(.5)
        return True
    def waehle(s, n):
        """Eintrag n waehlen: mit Tab zur Liste, bis sie auf Ende und Pos1 antwortet"""
        for i in range(12):
            z = s.t().count('RDFDISK: Auswahl'); s.Q('sendkey end', 'sleep0.3', 'sendkey home', 'sleep0.3')
            if s.t().count('RDFDISK: Auswahl') > z: break
            s.Q('sendkey tab', 'sleep0.2')
        s.Q(*(['sendkey down', 'sleep0.3'] * n)); x = s.t().split('RDFDISK: Auswahl ')[-1].split('\n')[0]; g = x == str(n) or not n and s.listen == 1
        if not g: ok(f'{s.n}: Eintrag {n} gewaehlt', 0, x)
        return g
    def zahl(s, n): time.sleep(1); s.Q('sendkey end', *['sendkey backspace'] * 6, 'sleep0.2', *['sendkey ' + c for c in str(n)], 'sleep0.3', 'sendkey ret')
    def schreibe(s): s.taste('alt-s', (13, 'ok')); s.warte('RDFDISK: Meldung 14', 1, 30); ok(f'{s.n}: geschrieben', 'RDFDISK: geschrieben' in s.t(), s.t()[-300:]); time.sleep(1); s.Q('sendkey tab', 'sleep0.3', 'sendkey ret'); s.zu()
    def zu(s):
        try: s.q.wait(25)
        except subprocess.TimeoutExpired: s.Q('quit'); s.q.wait()
        for p in (s.sock,):
            if os.path.exists(p): os.remove(p)
def zeig(l): return [' '.join(x.replace('Prim\u00e4r', 'P').replace('Erweitert', 'E').replace('Logisch', 'L').split()[:-2]) for x in l]

def typen():
    """0Ch, 0Eh, erweiterte 0Fh mit FAT32 und FAT16: Buchstaben; ein logisches loeschen und schreiben, der Rest und Platte 2 (ohne Kennung) bleiben"""
    a, b = O + 'typen1.hd', O + 'typen2.hd'; mache(a, 1500, [(0x80, 0xC, 0, 260), (0, 0xE, 260, 300)], (2, 0xF, 300, 1400), [(0xB, 300, 560), (6, 560, 660), (6, 1100, 1160)])
    with open(b, 'wb') as h: h.write(b'FREMDE DATEN OHNE KENNUNG ' * 19 + bytes(18)); h.truncate(200 * Z * 512)
    m = sek(b, 0); c = sek(a, 0)[:440]; v, g = lies(a); assert g and len(v) == 6; l = Lauf('typen', [a, b]); x = zeig(l.liste())
    ok('typen: Liste wie im Kern', x == ['C: P FAT32 aktiv', 'G: P FAT16', 'E', 'D: L FAT32', 'E: L FAT16', 'Frei', 'F: L FAT16', 'Frei'], x)
    l.waehle(4); l.taste('alt-l', (11, 'tab')); x = zeig(l.neueliste()); ok('typen: nach dem Loeschen ruecken die Buchstaben nach', 'E: L FAT16' in x and 'F: P FAT16' in x and len([y for y in x if ' L ' in y]) == 2, x)
    l.schreibe(); n, g = lies(a); ok('typen: genau die Partition weg, Rest gleich', g and n == [e for i, e in enumerate(v) if i != 4], n); ok('typen: Dateien der uebrigen lesbar', all(inhalt(a, e) for e in n if e[0] != 'E')); ok('typen: Startcode bleibt', sek(a, 0)[:440] == c); ok('typen: Platte 2 unveraendert', sek(b, 0) == m)
def aktiv():
    """Buchstaben folgen der aktiven Partition; Umschalten auf eine FAT32-Partition"""
    a = O + 'aktiv1.hd'; mache(a, 900, [(0, 6, 0, 100), (0x80, 6, 100, 200), (0, 0xC, 200, 500)]); v, g = lies(a); l = Lauf('aktiv', [a]); x = zeig(l.liste()); ok('aktiv: C: ist die aktive', x[:3] == ['D: P FAT16', 'C: P FAT16 aktiv', 'E: P FAT32'], x)
    l.waehle(2); l.taste('alt-k'); x = zeig(l.neueliste()); ok('aktiv: danach C: = FAT32', x[:3] == ['D: P FAT16', 'E: P FAT16', 'C: P FAT32 aktiv'], x)
    l.schreibe(); n, g = lies(a); ok('aktiv: nur die Merker geaendert', g and n == [('P', 0x80 if i == 2 else 0) + e[2:] for i, e in enumerate(v)], n)
def schutz():
    """RD2 laeuft von einem logischen FAT32-Laufwerk in einer 0Fh: weder dieses noch die erweiterte loeschbar, auch nicht nach dem Verschieben der Buchstaben"""
    a = O + 'schutz1.hd'; mache(a, 1200, [(0x80, 0xC, 0, 260)], (1, 0xF, 260, 1200), [(0xB, 260, 560), (6, 560, 660)]); m = sek(a, 0); l = Lauf('schutz', [a], ('D', a, 260 * Z + 63)); x = zeig(l.liste()); ok('schutz: Liste', x[:4] == ['C: P FAT32 aktiv', 'E', 'D: L FAT32', 'E: L FAT16'], x)
    l.waehle(2); ok('schutz: logisches Laufwerk von RD2', l.taste('alt-l', (20, 'ok'))); l.neueliste(); l.waehle(1); ok('schutz: seine erweiterte', l.taste('alt-l', (20, 'ok'))); l.neueliste()
    l.waehle(0); l.taste('alt-l', (11, 'tab')); x = zeig(l.neueliste()); ok('schutz: C: weg, RD2 heisst in der Liste nun C:', 'C: L FAT32' in x, x); l.waehle([i for i, y in enumerate(x) if 'L FAT32' in y][0]); ok('schutz: trotzdem geschuetzt', l.taste('alt-l', (20, 'ok'))); l.neueliste()
    l.Q('sendkey esc'); l.warte('Meldung 15', 1, 15); time.sleep(1.5); l.Q('sendkey ret'); l.zu(); ok('schutz: nichts geschrieben', sek(a, 0) == m and 'geschrieben' not in l.t())
def schutzc():
    """RD2 laeuft von C: = zweite, aktive Partition mit FAT32"""
    a = O + 'schutzc1.hd'; mache(a, 700, [(0, 6, 0, 100), (0x80, 0xC, 100, 400)]); l = Lauf('schutzc', [a], ('C', a, 100 * Z)); x = zeig(l.liste()); ok('schutzc: Liste', x[:2] == ['D: P FAT16', 'C: P FAT32 aktiv'], x)
    l.waehle(0); l.taste('alt-k'); l.neueliste(); l.waehle(1); ok('schutzc: geschuetzt, auch wenn sie nicht mehr C: heisst', l.taste('alt-l', (20, 'ok'))); l.neueliste(); l.waehle(0); ok('schutzc: die andere ist frei', l.taste('alt-l', (11, 'tab'))); x = zeig(l.neueliste()); ok('schutzc: nur noch die von RD2', len([y for y in x if ' P ' in y]) == 1, x); l.schreibe(); n, g = lies(a); ok('schutzc: Tabelle', g and len(n) == 1 and n[0][3] == 100 * Z, n)
    ok('schutzc: alter Sektor 0 gesichert', subprocess.run(['mdir', '-i', f'{a}@@{100 * Z * 512}', '::/RD2/MBR1.BAK'], capture_output=True).returncode == 0)
def zweite():
    """Aenderung nur an Platte 2 (Partition loeschen), Platte 1 mit Leereintrag in der Kette bleibt Byte fuer Byte gleich; dann beide Aenderungen zusammen"""
    a, b = O + 'zweite1.hd', O + 'zweite2.hd'; mache(a, 700, [(0x80, 6, 0, 100)], (1, 5, 100, 600), [(6, 100, 200), (0, 200, 300), (6, 300, 400)]); mache(b, 300, [(0x80, 6, 0, 100), (0, 0x83, 100, 200)])
    va = [sek(a, k * Z) for k in (0, 100, 200, 300)]; l = Lauf('zweite', [a, b]); x = zeig(l.liste()); ok('zweite: Platte 1', x[:3] == ['C: P FAT16 aktiv', 'E', 'E: L FAT16'], x); l.taste('alt-2'); x = zeig(l.neueliste()); ok('zweite: Platte 2', x[0] == 'D: P FAT16 aktiv' and 'fremd' in x[1], x)
    l.waehle(0); l.taste('alt-l', (11, 'tab')); l.neueliste(); l.schreibe(); n, g = lies(b); ok('zweite: Loeschung geschrieben, fremde bleibt', g and [e[2] for e in n] == [0x83], n); ok('zweite: Platte 1 unveraendert', va == [sek(a, k * Z) for k in (0, 100, 200, 300)])
def neu():
    """Platz auf einer Platte ueber 8 GB: erweiterte 0Fh mit zwei logischen, FAT32 und FAT16; danach beide wieder loeschen"""
    a = O + 'neu1.hd'; mache(a, 2000, [(0x80, 0xC, 0, 260)]); l = Lauf('neu', [a]); x = zeig(l.liste()); ok('neu: Ausgang', x == ['C: P FAT32 aktiv', 'Frei'], x)
    l.waehle(1); l.taste('alt-a', (25, 'tab')); l.zahl(5000); x = zeig(l.neueliste()); ok('neu: logisches FAT32', x == ['C: P FAT32 aktiv', 'E', 'D: L FAT32', 'Frei'], x)
    l.taste('alt-a', (25, 'ok')); l.zahl(1500); x = zeig(l.neueliste()); ok('neu: logisches FAT16', x == ['C: P FAT32 aktiv', 'E', 'D: L FAT32', 'E: L FAT16', 'Frei'], x)
    l.schreibe(); n, g = lies(a); ok('neu: Tabellen', g and [e[2] for e in n] == [0xC, 0xF, 0xB, 6] or g and [e[2] for e in n] == [0xC, 0xF, 0xB, 0xE], n); ok('neu: Groessen', len(n) == 4 and 4990 < n[2][4] // 2048 < 5012 and 1490 < n[3][4] // 2048 < 1512, n); ok('neu: C: lesbar', inhalt(a, n[0]))
    l = Lauf('neu2', [a]); x = zeig(l.liste()); ok('neu: wieder eingelesen', x == ['C: P FAT32 aktiv', 'E', 'D: L FAT32', 'E: L FAT16', 'Frei'], x); l.waehle(1); l.taste('alt-l', (12, 'tab')); x = zeig(l.neueliste()); ok('neu: erweiterte samt logischen geloescht', x == ['C: P FAT32 aktiv', 'Frei'], x); l.schreibe(); n, g = lies(a); ok('neu: Tabelle danach', g and [e[2] for e in n] == [0xC], n)
def dritte():
    """drei Platten: die primaere der dritten bekommt ihren Buchstaben vor den logischen"""
    f = [O + f'dritte{i}.hd' for i in (1, 2, 3)]; mache(f[0], 300, [(0x80, 6, 0, 100)], (1, 5, 100, 300), [(6, 100, 200)]); mache(f[1], 200, [(0, 6, 0, 100)]); mache(f[2], 200, [(0, 6, 0, 100)]); l = Lauf('dritte', f); x = zeig(l.liste()); ok('dritte: logisches Laufwerk ist F:', x[:3] == ['C: P FAT16 aktiv', 'E', 'F: L FAT16'], x); l.Q('quit'); l.q.wait()
ALLE = [typen, aktiv, schutz, schutzc, zweite, neu, dritte]
for fn in [x for x in ALLE if x.__name__ in sys.argv[1:]] or ALLE: fn()
sys.exit(schlecht != 0)
