#!/bin/bash
# Liste der Treiber (docs/HARDWARE.md, 21.12.2026): out/TREIBER.LST aus tools/mktlst.py. Jeder Treiber der Treiberdiskette
# (Klasse H in tools/budget.txt) mit Beschreibung steht darin, mit Datei, Eintrag in RD2.INI und Bedingung; die Liste
# liegt auf der Treiberdiskette und in TREIBER\ aller Verteilformen. Laeuft ohne Emulator.
cd "$(dirname "$0")/.."
. test/gemein.inc; frisch verteilung; F=0; V=out/verteilung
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
v = 10 + 101 * n
# Anhang (24.12.2026): Dateien mit Laenge, Pruefsumme, Version und API, dazu die Kennungen
import binascii
sig, fas, nd, ld, ni, li, c, _ = struct.unpack('<4sHHHHHHI', d[v:v + 20])
p('Anhang RDTX, Fassung 1.0, %d Dateien, %d Kennungen, Laenge passt' % (nd, ni), sig == b'RDTX' and fas == 0x100 and (ld, li) == (32, 16) and len(d) == v + 20 + nd * ld + ni * li)
# Kerntreiber: TREIBER.KLS (30.12.2026)
import zlib
k = open('out/TREIBER.KLS', 'rb').read(); ks, kf, kn, kl, zn, zl, _, kc = struct.unpack('<4s6HI', k[:20])
kd = [(k[20 + i * kl:][:13].split(b'\0')[0].decode(), k[33 + i * kl]) for i in range(kn)]
kz = [struct.unpack('<HH4H2I', k[20 + kn * kl + i * zl:][:20]) for i in range(zn)]
p('TREIBER.KLS: Aufbau, CRC-32 stimmt', ks == b'RDTK' and kf == 0x100 and (kl, zl) == (16, 20) and len(k) == 20 + kn * kl + zn * zl and zlib.crc32(k[:16] + bytes(4) + k[20:]) == kc)
p('Kerntreiber: Netz nur auf Wunsch, USB ueber die Klasse, ATA nicht dabei', kd == [('EL90X.K32', 1), ('NE2000.K32', 1), ('USB.K32', 0)] and [z[4:] for z in kz if z[0] == 2] == [(0xFFFF, 0, 0x0C0300, 0xFFFF00)])
p('kein Kerntreiber in den Listen der 16-Bit-Treiber', b'.K32' not in d)
crc = lambda x: binascii.crc_hqx(x, 0xFFFF)
p('Pruefsumme der Liste', crc(d[:v + 14] + b'\0\0' + d[v + 16:]) == c)
da = []
for i in range(nd):
    r = d[v + 20 + i * ld:][:ld]; da.append((r[:13].split(b'\0')[0].decode(),) + struct.unpack('<IHHH', r[14:24]))
lies = lambda x: open('out/' + x, 'rb').read()
p('Laenge und Pruefsumme jeder Datei', all(len(lies(x[0])) == x[1] and crc(lies(x[0])) == x[2] for x in da))
nam = [x[0] for x in da]
p('Version 1.0 und API 2.x bei allen 16-Bit-Treibern', all(x[3] == 0x100 and x[4] >> 8 == 2 for x in da if x[0].endswith('.DRV')))
ke = {}
for i in range(ni):
    r = struct.unpack('<HBBHHHHHH', d[v + 20 + nd * ld + i * li:][:li]); ke.setdefault((r[3], r[4]), []).append((nam[r[0]], r[2]))
p('Kennungen: Trio64 (Hardware), ViRGE (2D und 3D), Bochs, Voodoo', ke.get((0x5333, 0x8811)) == [('S3.DRV', 3)] and sorted(x[0] for x in ke[(0x5333, 0x5631)]) == ['S3V.3DT', 'S3V.DRV'] and ke[(0x1234, 0x1111)][0][0] == 'BOCHS.DRV' and ke[(0x121A, 1)][0][0] == 'VOODOO.3DT')
e = {}
for i in range(n):
    r = d[10 + 101 * i:10 + 101 * (i + 1)]
    z = lambda a, b: r[13 + a:13 + b].split(b'\0')[0].decode('latin-1')
    e[r[:13].split(b'\0')[0].decode()] = (r[13 + 6], r[13 + 7], struct.unpack('<H', r[13 + 8:13 + 10])[0], z(42, 54), z(54, 66), z(66, 78), r[13 + 82], r[13:17], r[13 + 78:13 + 82])
h = [l.split()[0] for l in open('tools/budget.txt', encoding='latin-1') if len(l.split()) > 3 and l.split()[3] == 'H' and l.split()[0].endswith('.DRV')]
p('alle Treiber der Treiberdiskette in der Liste (%d)' % len(h), all(x in e for x in h))
p('alle Dateien der Treiberdiskette im Anhang', all(l.split()[0] in nam for l in open('tools/budget.txt', encoding='latin-1') if len(l.split()) > 3 and l.split()[3] == 'H' and l.split()[0] != 'TREIBER.LST'))
p('Kennung RDHW und kein Zeiger in jedem Satz', all(v[7] == b'RDHW' and v[8] == b'\0\0\0\0' for v in e.values()))
p('VGA16 und EGA als Grundtreiber, sonst keiner', {k for k, v in e.items() if v[2] & 1} == {'VGA16.DRV', 'EGA.DRV'})
p('Bedingungen: VESA braucht VBE, VGA16 VGA, EGA EGA, SB keine', e['VESA.DRV'][6] == 3 and e['VGA16.DRV'][6] == 1 and e['EGA.DRV'][6] == 2 and e['SB.DRV'][6] == 0)
p('BOCHS: Karte=BOCHS.DRV, ab 386', e['BOCHS.DRV'][4:6] == ('Karte', 'BOCHS.DRV') and e['BOCHS.DRV'][2] & 2)
p('VESA, VESA800, VESA1024 nur ab 386 (386-Befehle), SVGA16 und MCGA ueberall', all(e[x][2] & 2 for x in ('VESA.DRV', 'VESA800.DRV', 'VESA1024.DRV')) and not e['SVGA16.DRV'][2] & 2 and not e['MCGA.DRV'][2] & 2)
p('Drucker in [Drucker] Treiber=, von Hand', all(e[x][3:5] == ('Drucker', 'Treiber') and e[x][1] == 3 for x in ('EPSON9.DRV', 'ESCP24.DRV', 'PCL.DRV')))
exit(f)
P
pr "auf der Treiberdiskette (360-KB-Satz)" "mdir -b -i out/set/RD2_4.IMG ::/TREIBER/TREIBER.LST >/dev/null 2>&1"
pr "auf der Treiberdiskette (1,44 MB, B)" "mdir -b -i $V/2_386_144MB/RD2_386B.IMG ::/TREIBER/TREIBER.LST >/dev/null 2>&1"
pr "auf der Treiberdiskette (720 KB, B)" "mdir -b -i $V/5_XT_720KB/RD2_720B.IMG ::/TREIBER/TREIBER.LST >/dev/null 2>&1"
pr "auf der Treiberdiskette gleich out/TREIBER.LST" "mtype -i out/set/RD2_4.IMG ::/TREIBER/TREIBER.LST 2>/dev/null | cmp -s - out/TREIBER.LST"
for n in ATA NE2000 EL90X USB; do pr "$n.K32 und TREIBER.KLS auf Diskette B (1,44 MB)" "mtype -i $V/2_386_144MB/RD2_386B.IMG ::/RD2/$n.K32 | cmp -s - out/$n.K32 && mtype -i $V/2_386_144MB/RD2_386B.IMG ::/RD2/TREIBER.KLS | cmp -s - out/TREIBER.KLS"; done
[ $F = 0 ] && echo "treiberliste: alle ok"; exit $F
