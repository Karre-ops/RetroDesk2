#!/usr/bin/env python3
"""Dateisystem und Dateifunktionen des 32-Bit-Kerns, aufgerufen von test/datei32.sh. datei32.py [FALL...]
api: FCB, Geraete, INT 23h. kaputt: beschaedigte Dateisysteme. teile: Partitionen. fehler: Lese- und Schreibfehler. zufall: Befehlsfolgen gegen ein Modell."""
import os, struct, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'k32'))
from fsop import *
schlecht = 0
def ok(t, g, zusatz=''):
    global schlecht; print(('ok     ' if g else 'FEHLER ') + t + ('' if g else f'  {zusatz}'), flush=True); schlecht += not g
def lauf(n, f, plan, zeit=60, hds=None, **k):
    img = O + n + '.img'; boot(img, plan, **k); t, um = start(img, hds or [f], zeit); r = erg(t); ok(f'{n}: laeuft durch', not um and '@ENDE' in t, t[-200:]); return r, t
def e(r, i): return r[i][1] if i in r else None
def z(r, i): return r[i][2] if i in r else []

def api():
    f = O + 'api.hd'; platte(f, 20, 16, 2); img = O + 'api.img'; boot(img, [], exe=O + 'DATEI32.EXE'); t, um = start(img, [f], 90); i = t.find('DATEI32 START'); n = 0
    for x in t[max(i, 0):].split('\n'):
        if x.startswith(('ok ', 'FEHLER')): ok(x[7:], x[0] == 'o'); n += 1
    ok('api: laeuft durch', not um and 'DATEI32 ENDE' in t and n > 40, t[-200:]); rc, s = fsck(f); ok('api: fsck ohne Befund', not rc and 'Reclaimed' not in s, s[-300:])
    x = subprocess.run(['mtype', '-i', f'{f}@@{V}', '::/SPRUNG.DAT'], capture_output=True).stdout; ok('Datei nach Sprung aus INT 23h liegt ohne 0Dh auf der Platte', x == bytes((85 + i) & 255 for i in range(1000)) * 40, len(x))

def kaputt():
    def fall(n, fn, plan, ft=16, mb=20, spc=2, zeit=60):
        f = O + n + '.hd'; platte(f, mb, ft, spc); i = Bild(f); i.b += b'\xA5' * 2048 * 512; fn(i); i.zu(); r, t = lauf(n, f, plan, zeit); g = i.geaendert(); ok(f'{n}: nichts ausserhalb der Partition geschrieben', not g & {'MBR', 'hinten'}, g); return r, g
    def f1(i): i.ent(i.wz, 0, b'WEIT    DAT', 0x20, i.ncl + 100, 5000); i.ent(i.wz, 1, b'EINS    DAT', 0x20, 1, 5000)
    r, g = fall('start', f1, ['O 0 C:\\WEIT.DAT 2', 'W 0 1024 1 0', 'X 0', 'O 0 C:\\EINS.DAT 2', 'W 0 1024 1 0', 'X 0', 'O 0 C:\\EINS.DAT 0', 'R 0 1024 0', 'X 0'])
    ok('Startcluster ausserhalb: Fehler 31, FAT und Daten bleiben', (e(r, 2), e(r, 5), e(r, 8)) == (31, 31, 31) and not g & {'FAT', 'Daten', 'Startsektor'}, (r, g))
    def f2(i): i.ent(i.wz, 0, b'WEIT       ', 0x10, i.ncl + 100, 0); i.ent(i.wz, 1, b'EINS       ', 0x10, 1, 0)
    r, g = fall('ordner', f2, ['Fl C:\\WEIT\\*.* 22', 'C 0 C:\\WEIT\\A 0', 'M C:\\WEIT\\B', 'C 0 C:\\EINS\\A 0']); ok('Ordner ausserhalb: Fehler 31, nichts geschrieben', [e(r, k) for k in (1, 2, 3, 4)] == [31] * 4 and not g, (r, g))
    def f3(i):
        i.ent(i.wz, 0, b'KREIS      ', 0x10, 5, 0); i.setf(5, 6); i.setf(6, 5)
        for c in (5, 6):
            for k in range(32): i.ent(i.cl(c), k, b'D%07dTXT' % (c * 100 + k), 0x20, 0)
    r, g = fall('kreis', f3, ['O 0 C:\\KREIS\\NIX.TXT 0', 'C 0 C:\\KREIS\\NEU.TXT 0', 'F C:\\KREIS\\*.* 22']); ok('Ordner im Kreis: endet, nichts geschrieben', e(r, 1) == 2 and e(r, 2) and not g, (r, g))
    r, g = fall('zugross', lambda i: (struct.pack_into('<H', i.b, V + 19, 0), struct.pack_into('<I', i.b, V + 32, i.nsec + 1500)), ['Q C:', 'C 0 C:\\F 0'] + ['W 0 60000 9 0'] * 360 + ['X 0', 'Q C:'], zeit=90)
    ok('Groesse ueber die Partition hinaus: begrenzt', z(r, 1)[:2] == ['40062', '20031'] and z(r, 364)[:1] == ['0'], (z(r, 1), z(r, 364)))
    r, g = fall('fatklein', lambda i: struct.pack_into('<H', i.b, V + 22, 20), ['Q C:', 'C 0 C:\\F 0'] + ['W 0 60000 9 0'] * 120 + ['X 0', 'Q C:'], zeit=90); ok('FAT kleiner als die Platte: 5118 Cluster', z(r, 1)[:2] == ['10236', '5118'] and z(r, 124)[:1] == ['0'], (z(r, 1), z(r, 124)))
    for n, o, w in (('zuklein', 19, 100), ('res0', 14, 0)): r, g = fall(n, lambda i: struct.pack_into('<H', i.b, V + o, w), ['Q C:', 'C 0 C:\\F 0']); ok(f'{n}: unsinniger Startsektor wird nicht benutzt', e(r, 1) and e(r, 2) == 26 and not g, (r, g))
    def f6(i):
        struct.pack_into('<H', i.b, V + 40, 0x81); i.ent(i.cl(2), 0, b'ALT     DAT', 0x20, 10, 2048)
        for c, n in ((10, 11), (11, 12), (12, 13), (13, 0xFFFFFFF)): i.setf(c, n, (1,)); i.b[i.cl(c):i.cl(c) + 512] = bytes([c]) * 512
    p = ['O 0 C:\\ALT.DAT 0', 'R 0 4000 0', 'X 0', 'C 0 C:\\NEU 0', 'W 0 9000 1 0', 'X 0', 'O 0 C:\\ALT.DAT 0', 'R 0 4000 0', 'X 0', 'Z']
    r, g = fall('aktivefat', f6, p, ft=32, mb=36, spc=1); ok('FAT32, nur die zweite FAT gilt: gelesen und erhalten', z(r, 2) == ['2048', '12279'] == z(r, 8) and e(r, 5) == 0, r)
    def f9(i): i.ent(i.wz, 0, b'KETTE   DAT', 0x20, 5, 900000); i.setf(5, 6); i.setf(6, 5)
    r, g = fall('datkreis', f9, ['D C:\\KETTE.DAT', 'Q C:']); ok('Datei im Kreis geloescht, freier Platz stimmt', e(r, 1) == 0 and z(r, 2)[:1] == ['40062'], r)

def teile():
    def pe(b, o, akt, typ, ab, n): b[o:o + 16] = struct.pack('<BBBBBBBBII', akt, 1, 1, 0, typ, 254, 255, 255, ab, n)
    def bau(f, n, prim, log=()):
        m = bytearray(512); m[510:] = b'\x55\xAA'
        for i, t in enumerate(prim): pe(m, 446 + 16 * i, *t[:4])
        with open(f, 'wb') as h: h.write(m); h.truncate(n * 512)
        for t in list(prim) + list(log):
            if t[4]:
                subprocess.run(['mkfs.fat', '-F', '16', '-s', '2', '-h', str(t[2]), '-g', '16/63', '--offset', str(t[2]), f, str(t[3] // 2)], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                subprocess.run(['mcopy', '-i', f'{f}@@{t[2] * 512}', H + '/test/k32/FSOP.C', '::/' + t[4]], check=True)
    c = 1008; f = O + 'aktiv.hd'; bau(f, 82 * c, [(0, 6, 63, 20 * c - 63, 'ERSTE.TXT'), (0x80, 6, 20 * c, 20 * c, 'ZWEITE.TXT')])
    r, t = lauf('aktiv', f, ['O 0 C:\\ZWEITE.TXT 0', 'O 1 D:\\ERSTE.TXT 0']); ok('C: ist die aktive Partition', (e(r, 1), e(r, 2)) == (0, 0), r)
    f = O + 'ebr.hd'; bau(f, 82 * c, [(0x80, 6, 63, 20 * c - 63, 'ERSTE.TXT'), (0, 5, 20 * c, 60 * c, '')], [(0, 6, 20 * c + 63, 20 * c - 63, 'LOG1.TXT'), (0, 6, 40 * c + 63, 20 * c - 63, 'LOG2.TXT')])
    b = bytearray(512); b[510:] = b'\x55\xAA'; pe(b, 446, 0, 6, 63, 20 * c - 63); pe(b, 462, 0, 5, 20 * c, 20 * c); h = open(f, 'r+b'); h.seek(20 * c * 512); h.write(b); pe(b, 462, 0, 5, 0, 20 * c); h.seek(40 * c * 512); h.write(b); h.close()
    r, t = lauf('ebr', f, ['O 0 D:\\LOG1.TXT 0', 'O 1 E:\\LOG2.TXT 0', 'O 2 F:\\LOG1.TXT 0']); ok('Kette der logischen Laufwerke im Kreis: kein Laufwerk doppelt', (e(r, 1), e(r, 2)) == (0, 0) and e(r, 3), r)

def fehler():
    alt = open(H + '/test/k32/FSOP.C', 'rb').read()
    for art, ev, von in (('fat1lesen', 'read_aio', 65), ('fat1schreiben', 'write_aio', 65), ('datenschreiben', 'write_aio', 300)):
        c = O + art + '.conf'; open(c, 'w').write(f'[inject-error]\nevent = "{ev}"\nerrno = "5"\nsector = "{von}"\n'); f = O + art + '.hd'; platte(f, 20, 16, 2); subprocess.run(['mcopy', '-i', f'{f}@@{V}', H + '/test/k32/FSOP.C', '::/A.TXT'], check=True)
        r, t = lauf(art, f, ['O 0 C:\\A.TXT 0', 'R 0 9000 0', 'X 0', 'C 0 C:\\NEU 0', 'W 0 60000 1 0', 'E 0', 'X 0', 'Z', 'C 0 C:\\ZWEI 0', 'X 0', 'N C:\\ZWEI C:\\DREI', 'Z'], hds=[f'file=blkdebug:{c}:{f},format=raw,if=ide,index=0,werror=report,rerror=report'])
        ok(f'{art}: alte Datei ganz gelesen', e(r, 2) == 0 and z(r, 2)[:1] == [str(min(9000, len(alt)))], r)
        ok(f'{art}: Schreibfehler gemeldet', e(r, 5) or e(r, 6) or e(r, 7), r); rc, s = fsck(f); ok(f'{art}: fsck ohne Befund', not rc, s[-300:])
        ok(f'{art}: alte Datei heil', subprocess.run(['mtype', '-i', f'{f}@@{V}', '::/A.TXT'], capture_output=True).stdout == alt)
        if art == 'datenschreiben': ok('ein defekter Datensektor sperrt das Laufwerk nicht', [e(r, k) for k in (9, 10, 11, 12)] == [0] * 4, r)
    zu()
def zu():
    """Eine Datei verlaengern, ein Datensektor nimmt nichts an; beim Schliessen ist ihr Verzeichnissektor erst nicht zu lesen, beim zweiten Mal schon"""
    f = O + 'zu.hd'; c = O + 'zu.conf'; g = O + 'zu.dat'; platte(f, 20, 16, 2); open(g, 'wb').write(b'A' * 5000); m = f'{f}@@{V}'
    subprocess.run(['mmd', '-i', m, '::/U'], check=True); subprocess.run(['mcopy', '-i', m, g, '::/U/X.DAT'], check=True); open(g, 'wb').write(b'G' * 8000000); subprocess.run(['mcopy', '-i', m, g, '::/GROSS.DAT'], check=True)
    i = Bild(f); u = next(struct.unpack_from('<H', i.b, i.wz + k * 32 + 26)[0] for k in range(16) if i.b[i.wz + k * 32:][:11] == b'U'.ljust(11)); frei = next(k for k in range(2, i.ncl) if not i.b[i.fat + 2 * k] and not i.b[i.fat + 2 * k + 1])
    open(c, 'w').write(f'[set-state]\nevent = "write_aio"\nstate = "1"\nnew_state = "2"\n[inject-error]\nevent = "write_aio"\nerrno = "5"\nsector = "{i.cl(frei + 10) // 512}"\n'
                       + f'[inject-error]\nstate = "2"\nevent = "read_aio"\nerrno = "5"\nsector = "{i.cl(u) // 512}"\nonce = "on"\n' * 20)
    r, t = lauf('zu', f, ['O 0 C:\\U\\X.DAT 2', 'O 1 C:\\GROSS.DAT 0', 'S 0 2 0', 'W 0 4000 1 0', 'W 0 60000 1 0'] + ['R 1 3584 0'] * 2200 + ['X 0', 'X 0', 'Q C 0'], hds=[f'file=blkdebug:{c}:{f},format=raw,if=ide,index=0,werror=report,rerror=report'])
    rc, s = fsck(f); ok('zu: Schreiben und Schliessen melden den Fehler', e(r, 5) and e(r, 2206), (r.get(5), r.get(2206))); ok('zu: kein Cluster verloren', 'Reclaimed' not in s and 'X.DAT' in s, s[-400:])
    ok('zu: der Vermerk "sauber beendet" fehlt', 'Dirty bit is set' in s, s[-400:])
    i = Bild(f); i.b[i.fat + 3] |= 0x80; i.zu()   # mtools weist den Datentraeger ohne Vermerk ab
    ok('zu: der alte Inhalt ist da', subprocess.run(['mtype', '-i', m, '::/U/X.DAT'], capture_output=True).stdout == b'A' * 5000)

def zufall():
    for a in (('12', '1', '1200'), ('16', '2', '1200'), ('32', '3', '1200'), ('12', '4', '1000', 'bios')):
        x = subprocess.run([sys.executable, H + '/test/k32/zufall.py', *a], capture_output=True, text=True); q = [l for l in x.stdout.split('\n') if l.strip()]; ok(q[-1] if q else 'zufall ' + ' '.join(a), x.returncode == 0 and q and q[-1].endswith(', OK'), '\n'.join(q[:-1])[-900:] + x.stderr[-400:])

if __name__ == '__main__':
    F = {'api': api, 'kaputt': kaputt, 'teile': teile, 'fehler': fehler, 'zufall': zufall}
    for k in sys.argv[1:] or F: F[k]()
    sys.exit(1 if schlecht else 0)
