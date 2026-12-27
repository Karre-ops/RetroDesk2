#!/bin/bash
# 3dfx Voodoo Graphics (src/rd3d/VOODOO.C, VOODOO.3DT, docs/RD3D.md) in DOSBox-X (ab 2026.12.01, DBX=Pfad, sonst ausgelassen). Jedes Feld
# der Testtafel und der Retro-PC mit allen Effekten werden mit dem Software-Treiber im Umfang der Voodoo 1 verglichen (3DMaske 1F7, unter
# Linux gezeichnet). Dazu 800x600, 2 MB Bildspeicher, Fenster, abgeschaltet, Monitor abgeben und holen, Absturz mit eingeschalteter Karte.
cd "$(dirname "$0")/.."; F=0; T=obj/voo; S=src/rd3d; DBX=${DBX:-$HOME/emulatoren/dosbox-x-2026.12.01/dosbox-x.sh}
. test/gemein.inc
[ -x "$DBX" ] || ausgelassen "$DBX fehlt"; dosmelden DOSBox-X
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 -c "import shutil,os; shutil.rmtree('$T', True); os.makedirs('$T/l')"
gcc -O2 -DR3HOST -fno-strict-aliasing -w -Itest/rd3d -Iapps/tafel3d -I$S -o $T/thost -x c test/rd3d/thost.c $S/KERN.C $S/SOFT.C $S/LIB.C $S/MATHE.C -lm && $T/thost $T/l out/SYS8.FNT 1F7 || exit 1
lauf() {   # $1 Name  $2 Argumente  $3 voodoo_card  $4 maxmem  $5 INI  $6 Sekunden  $7 Umgebung
  R=$PWD/$T/$1; mkdir -p $R/RD2 $R/b; cp out/RD2.EXE out/*.MOD out/*.LNG out/VGA16.DRV out/S3.DRV out/VGAM.DRV out/SPEAKER.DRV $(schriften) out/RD3D*.M32 out/*.3DT out/TAFEL3D.EXE out/CWSDPMI.EXE $R/RD2/
  printf "[System]\r\nGrafik=${G:-VGA16}\r\nProfil=KOMFORT\r\n$5" > $R/RD2/RD2.INI
  printf "[dosbox]\nmachine=svga_s3trio64\nvmemsize=4\nmemsize=16\n[cpu]\ncore=normal\ncputype=pentium\ncycles=fixed 100000\n[mixer]\nnosound=true\n[sdl]\noutput=surface\n[voodoo]\nvoodoo_card=${3:-software}\nvoodoo_maxmem=${4:-true}\n" > $R/c.conf
  (cd $R/b; env ${7:-A=1} SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL ${6:-90} "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf -c "mount c $R" -c c: -c "cd \\RD2" -c "CWSDPMI.EXE -p" -c "RD2.EXE /D /NOMAUS TAFEL3D.EXE $2 > C:\\LOG.TXT" -c exit > $R/dosbox.txt 2>&1)
  tr -d '\r' < $R/LOG.TXT > $R/log.txt; rm -rf $R/RD2; }
gut() { grep -q "^TAFEL3D: $2" $T/$1/log.txt && grep -q 'TAFEL3D: abgelegt' $T/$1/log.txt && grep -q "Speicher vollstaendig zurueck" $T/$1/log.txt && [ "$(stat -c %s $T/$1/TAFEL.RAW)" = $3 ]; }
lauf t TSL;                     pr "selbst gefunden, Tafel im Chip, Speicher zurueck" "gut t Chip 921600"
lauf e E8SL;                    pr "Retro-PC mit allen Effekten im Chip" "gut e Chip 921600"
lauf g GPSL;                    pr "800x600 mit 4 MB Bildspeicher" "gut g Chip 1440000 && grep -q 'Texturspeicher 0x00400000' $T/g/log.txt"
lauf k GPSL software false;     pr "2 MB Bildspeicher: statt 800x600 wird es 640x480; 2 MB Texturspeicher erkannt" "gut k Chip 921600 && grep -q 'Texturspeicher 0x00200000' $T/k/log.txt"
lauf p E8SLN;                   pr "Monitor abgegeben und wieder geholt: gleiches Bild" "gut p Chip 921600 && cmp $T/e/TAFEL.RAW $T/p/TAFEL.RAW"
lauf f FPSL;                    pr "Fenster: Software" "gut f Software 230400"
lauf s PSL software true 'Treiber3D=SOFT\r\n'; pr "Treiber3D=SOFT: Software" "gut s Software 921600"
lauf o PSL false;               pr "ohne Karte: Software" "gut o Software 921600"
S3='Karte=S3.DRV\r\nModus=800x600x16\r\n'
G=KARTE lauf d E8SL software true "$S3"; pr "Schreibtisch auf dem Trio64 (S3.DRV): gleiches 3D-Bild, danach beschleunigt der Trio64 wieder" "gut d Chip 921600 && cmp $T/e/TAFEL.RAW $T/d/TAFEL.RAW && [ \$(grep -c 'RDFB: Chipteile 0x000000EF' $T/d/log.txt) -ge 2 ]"
lauf x PX software true '' 30 SDL_VIDEO_DUMMY_SAVE_FRAMES=1
G=KARTE lauf y PX software true "$S3" 30 SDL_VIDEO_DUMMY_SAVE_FRAMES=1
python3 - $T <<'P' || F=1
import sys, glob, os
import numpy as np
from PIL import Image
T = sys.argv[1]; bad = 0
def p(ok, t):
    global bad; bad |= not ok; print(('ok     ' if ok else 'FEHLER ') + t)
def raw(n, w=640, h=480): return np.fromfile('%s/%s/TAFEL.RAW' % (T, n), np.uint8).reshape(h, w, 3).astype(float)
def m(a): h, w = a.shape[0] // 4 * 4, a.shape[1] // 4 * 4; return a[:h, :w].reshape(h // 4, 4, w // 4, 4, 3).mean((1, 3))   # 4x4 gemittelt: Streuraster
def ab(a, b): return np.abs(m(a) - m(b)).max(2).mean()
bild = lambda n: np.array(Image.open('%s/l/%s.ppm' % (T, n))).astype(float)
N = 'Einfarbig Farbverlauf Tiefe Textur Durchsichtig Nebel Perspektive Glaettung Mip-Maps Loch-Textur Wiederholen Linien Zwei-Texturen Addieren Glanzlicht x Licht Spiegelung Bump-Map'.split()
c, s = raw('t'), bild('tafel'); f = lambda b, n: b[24 + n // 6 * 114:, 6 + n % 6 * 106:][:76, :96]
for n, name in enumerate(N):
    if name != 'x': d = ab(f(c, n), f(s, n)); p(d < 6 and f(c, n).max() > 60, '%s: Farbabstand %.1f' % (name, d))
d = ab(raw('e')[130:450, 130:], bild('e8')[130:450, 130:]); p(d < 7, 'Retro-PC, alle Effekte: Farbabstand %.1f' % d)
d = ab(raw('k')[20:440], raw('s')[20:440]); p(d < 4, 'Retro-PC, Stufe 1: Chip gegen Software, Farbabstand %.1f' % d)
for k, (w, h), f, t in (('x', (640, 480), (0, 170, 170), ''), ('y', (800, 600), (0, 128, 128), ', Schreibtisch auf dem Trio64')):
    b = sorted(glob.glob('%s/%s/b/*.bmp' % (T, k))); karte = any(Image.open(x).size == (640, 480) and len(Image.open(x).convert('RGB').getcolors(400000)) > 200 for x in b[::3])
    l = np.array(Image.open(b[-1]).convert('RGB')).astype(int); p(karte, 'Absturz%s: vorher zeigte der Monitor die Voodoo' % t)
    p(l.shape == (h, w, 3) and (abs(l - f) < 10).all(2).mean() > 0.5 and (l > 245).all(2).mean() > 0.05, 'Absturz%s: danach steht der Schreibtisch mit der Meldung da' % t)
    for x in b: os.remove(x)
sys.exit(bad)
P
[ $F = 0 ] && echo "voodoo: alles ok"; exit $F
