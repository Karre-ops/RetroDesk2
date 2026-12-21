#!/bin/bash
# Liste der Treiber (docs/HARDWARE.md, 21.12.2026): out/TREIBER.LST aus tools/mktlst.py. Jeder Treiber der Treiberdiskette
# (Klasse H in tools/budget.txt) mit Beschreibung steht darin, mit Datei, Eintrag in RD2.INI und Bedingung; die Liste
# liegt auf der Treiberdiskette und in TREIBER\ aller Verteilformen. Laeuft ohne Emulator.
cd "$(dirname "$0")/.."
F=0; V=out/verteilung
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 - <<'P' || F=1
import struct
d = open('out/TREIBER.LST', 'rb').read()
f = 0
def p(t, ok):
    global f
    print(('ok     ' if ok else 'FEHLER ') + t); f |= not ok
p('Kopf RDTL, Fassung 1.0, Satz 101 Bytes', d[:4] == b'RDTL' and struct.unpack('<HHH', d[4:10])[0] == 0x100 and struct.unpack('<H', d[8:10])[0] == 101)
n = struct.unpack('<H', d[6:8])[0]
p('Laenge passt zur Anzahl (%d)' % n, len(d) == 10 + 101 * n)
e = {}
for i in range(n):
    r = d[10 + 101 * i:10 + 101 * (i + 1)]
    z = lambda a, b: r[13 + a:13 + b].split(b'\0')[0].decode('latin-1')
    e[r[:13].split(b'\0')[0].decode()] = (r[13 + 6], r[13 + 7], struct.unpack('<H', r[13 + 8:13 + 10])[0], z(42, 54), z(54, 66), z(66, 78), r[13 + 82], r[13:17], r[13 + 78:13 + 82])
h = [l.split()[0] for l in open('tools/budget.txt', encoding='latin-1') if len(l.split()) > 3 and l.split()[3] == 'H' and l.split()[0].endswith('.DRV')]
p('alle Treiber der Treiberdiskette in der Liste (%d)' % len(h), all(x in e for x in h))
p('Kennung RDHW und kein Zeiger in jedem Satz', all(v[7] == b'RDHW' and v[8] == b'\0\0\0\0' for v in e.values()))
p('VGA16 und EGA als Grundtreiber, sonst keiner', {k for k, v in e.items() if v[2] & 1} == {'VGA16.DRV', 'EGA.DRV'})
p('Bedingungen: VESA braucht VBE, VGA16 VGA, EGA EGA, SB keine', e['VESA.DRV'][6] == 3 and e['VGA16.DRV'][6] == 1 and e['EGA.DRV'][6] == 2 and e['SB.DRV'][6] == 0)
p('BOCHS: Karte=BOCHS.DRV, ab 386', e['BOCHS.DRV'][4:6] == ('Karte', 'BOCHS.DRV') and e['BOCHS.DRV'][2] & 2)
p('Drucker in [Drucker] Treiber=, von Hand', all(e[x][3:5] == ('Drucker', 'Treiber') and e[x][1] == 3 for x in ('EPSON9.DRV', 'ESCP24.DRV', 'PCL.DRV')))
exit(f)
P
pr "auf der Treiberdiskette (360-KB-Satz)" "mdir -b -i out/set/RD2_6.IMG ::/TREIBER/TREIBER.LST >/dev/null 2>&1"
pr "auf der Treiberdiskette (1,44 MB, D)" "mdir -b -i $V/2_386_144MB/RD2_386D.IMG ::/TREIBER/TREIBER.LST >/dev/null 2>&1"
pr "auf der Treiberdiskette (720 KB, E)" "mdir -b -i $V/5_XT_720KB/RD2_720E.IMG ::/TREIBER/TREIBER.LST >/dev/null 2>&1"
pr "auf der Treiberdiskette gleich out/TREIBER.LST" "mtype -i out/set/RD2_6.IMG ::/TREIBER/TREIBER.LST 2>/dev/null | cmp -s - out/TREIBER.LST"
[ $F = 0 ] && echo "treiberliste: alle ok"; exit $F
