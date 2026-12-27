#!/bin/bash
# 3D der S3 ViRGE und ViRGE/VX (src/rd3d/S3V.C, S3V.3DT, docs/RD3D.md) mit der Testtafel in DOSBox-X (ab 2026.12.01, DBX=Pfad, sonst
# ausgelassen). Der Kern findet die Karte selbst. Jedes Feld, das der Chip zeichnet, wird mit dem Software-Treiber verglichen (unter Linux
# gezeichnet, mit dem Umfang der ViRGE: 3DMaske 97). Dazu 800x600, Fenster, Karten ohne 3D, zu wenig Bildspeicher.
cd "$(dirname "$0")/.."; F=0; T=obj/s3d; S=src/rd3d; DBX=${DBX:-$HOME/emulatoren/dosbox-x-2026.12.01/dosbox-x.sh}
. test/gemein.inc
[ -x "$DBX" ] || ausgelassen "$DBX fehlt"; dosmelden DOSBox-X
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 -c "import shutil,os; shutil.rmtree('$T', True); os.makedirs('$T/l')"
gcc -O2 -DR3HOST -fno-strict-aliasing -w -Itest/rd3d -Iapps/tafel3d -I$S -o $T/thost -x c test/rd3d/thost.c $S/KERN.C $S/SOFT.C $S/LIB.C $S/MATHE.C -lm && $T/thost $T/l out/SYS8.FNT 97 || exit 1
lauf() {   # $1 Name  $2 Argumente  $3 Maschine  $4 Beschleunigung  $5 Modus: Schreibtisch ueber S3V.DRV
  R=$PWD/$T/$1; mkdir -p $R/RD2; cp out/RD2.EXE out/*.MOD out/VGA16.DRV out/VGAM.DRV out/SPEAKER.DRV $(schriften) out/RD3D*.M32 out/*.3DT out/TAFEL3D.EXE out/CWSDPMI.EXE $R/RD2/
  printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nBeschleunigung=%s\r\n' ${4:-1} > $R/RD2/RD2.INI
  [ -n "$5" ] && { cp out/S3V.DRV $R/RD2/; printf '[System]\r\nGrafik=KARTE\r\nKarte=S3V.DRV\r\nModus=%s\r\nProfil=KOMFORT\r\nBeschleunigung=%s\r\n' $5 ${4:-1} > $R/RD2/RD2.INI; }
  printf '[dosbox]\nmachine=%s\nvmemsize=4\nmemsize=16\n[cpu]\ncore=normal\ncputype=pentium\ncycles=fixed 100000\n[mixer]\nnosound=true\n[sdl]\noutput=surface\n[voodoo]\nvoodoo_card=false\n' $3 > $R/c.conf
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL 90 "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf -c "mount c $R" -c c: -c "cd \\RD2" -c "CWSDPMI.EXE -p" -c "RD2.EXE /D /NOMAUS TAFEL3D.EXE $2 > C:\\LOG.TXT" -c exit > $R/dosbox.txt 2>&1
  tr -d '\r' < $R/LOG.TXT > $R/log.txt; rm -rf $R/RD2; }
gut() { grep -q "^TAFEL3D: $2" $T/$1/log.txt && grep -q 'TAFEL3D: abgelegt' $T/$1/log.txt && grep -q "Speicher vollstaendig zurueck" $T/$1/log.txt && [ "$(stat -c %s $T/$1/TAFEL.RAW)" = $3 ]; }
lauf v TSL svga_s3virge;          pr "ViRGE: selbst gefunden, Tafel im Chip, Speicher zurueck" "gut v Chip 921600"
lauf x TSL svga_s3virgevx;        pr "ViRGE/VX: ebenso" "gut x Chip 921600"
lauf p PSL svga_s3virge;          pr "ViRGE: Retro-PC" "gut p Chip 921600"
lauf g GPSL svga_s3virge;         pr "800x600 im Chip" "gut g Chip 1440000"
lauf e E8SL svga_s3virge;         pr "PC mit allen Effekten: was fehlt, bleibt weg" "gut e Chip 921600"
lauf aus PSL svga_s3virge 0;      pr "Beschleunigung=0: Software" "gut aus Software 921600"
lauf trio PSL svga_s3trio64;      pr "Trio64 hat kein 3D: Software" "gut trio Software 921600"
lauf fc FPSL svga_s3virge 1 800x600x15;   pr "Fenster, Schreibtisch 15 Bit: im Chip" "gut fc Chip 230400"
lauf fv FPSL svga_s3virgevx 1 640x480x15; pr "dasselbe auf der ViRGE/VX" "gut fv Chip 230400"
lauf f6 FPSL svga_s3virge 1 800x600x16;   pr "Fenster, Schreibtisch 16 Bit: Software" "gut f6 Software 230400"
python3 - $T <<'P' || F=1
import sys
import numpy as np
from PIL import Image
T = sys.argv[1]; bad = 0
def raw(n, w=640, h=480): return np.fromfile('%s/%s/TAFEL.RAW' % (T, n), np.uint8).reshape(h, w, 3).astype(float)
def m(a): h, w = a.shape[0] // 4 * 4, a.shape[1] // 4 * 4; return a[:h, :w].reshape(h // 4, 4, w // 4, 4, 3).mean((1, 3))
def p(ok, t):
    global bad; bad |= not ok; print(('ok     ' if ok else 'FEHLER ') + t)
N = 'Einfarbig Farbverlauf Tiefe Textur Durchsichtig Nebel Perspektive Glaettung Mip-Maps Loch-Textur Wiederholen Linien x Addieren Glanzlicht x Licht Spiegelung'.split()
s = np.array(Image.open(T + '/l/tafel.ppm')).astype(float); f = lambda b, n: b[24 + n // 6 * 114:, 6 + n % 6 * 106:][:76, :96]
for k, name in (('v', 'ViRGE'), ('x', 'ViRGE/VX')):
    c = raw(k)
    for n, t in enumerate(N):
        if t == 'x': continue
        d = abs(m(f(c, n)) - m(f(s, n))).max(2); g = 26 if t == 'Addieren' else 12
        p(d.mean() < g and f(c, n).std() > 15, '%s %s: Farbabstand %.1f' % (name, t, d.mean()))
a = raw('p')[30:450]; b = np.array(Image.open(T + '/l/pc1.ppm')).astype(float)
c = raw('aus')[30:450]; d = abs(m(a) - m(c)).max(2); p(d.mean() < 5 and a.std() > 20, 'Retro-PC: Chip gegen Software, Farbabstand %.1f' % d.mean())
d = abs(m(raw('fc', 320, 240)[20:220]) - m(raw('f6', 320, 240)[20:220])).max(2); p(d.mean() < 5, 'Fenster: Chip gegen Software, Farbabstand %.1f' % d.mean())
sys.exit(bad)
P
# Vorauswahl: Hardwareverwaltung installiert S3V.DRV und gibt 15 Bit vor, in der bisherigen Aufloesung
R=$PWD/obj/s3d/hw; rm -rf $R; mkdir -p $R/RD2/TREIBER; cp out/RD2.EXE out/*.MOD out/VGA16.DRV out/VGAM.DRV out/SPEAKER.DRV $(schriften) out/HWVERW.EXE $R/RD2/; cp out/S3V.DRV out/TREIBER.LST out/RDFB.MOD $R/RD2/TREIBER/
printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nModus=800x600x16\r\n' > $R/RD2/RD2.INI; sed "s#mount#mount#; s#^machine=.*#machine=svga_s3virge#" $T/f6/c.conf > $R/c.conf
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL 60 "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf -c "mount c $R" -c c: -c "cd \\RD2" -c "RD2.EXE /D /NOMAUS HWVERW.EXE IS3V.DRV QC:\\RD2\\TREIBER > C:\\LOG.TXT" -c exit >/dev/null 2>&1
pr "Hardwareverwaltung gibt 15 Bit vor (800x600x15)" "tr -d '\r' < $R/RD2/RD2.INI | grep -q '^Modus=800x600x15$' && tr -d '\r' < $R/RD2/RD2.INI | grep -q '^Karte=S3V.DRV$'"
[ $F = 0 ] && echo "s3d: alles ok"; exit $F
