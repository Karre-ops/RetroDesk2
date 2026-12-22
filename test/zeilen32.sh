#!/bin/bash
# ScreenUpdateZeilen (RD2/32, 22.12.2026): mit Bankumschaltung nur geaenderte Zeilen zeigen. DOSBox-X, zwei Modi (640x480 mit 256
# Farben, 800x600 mit 16 Bit: Bankgrenzen mitten in der Zeile). Das Bild muss gleich dem sein, das ScreenUpdate im Ganzen zeigt.
cd "$(dirname "$0")/.."; F=0; DBX=${DBX:-dosbox-x}
command -v "$DBX" >/dev/null || { echo "zeilen32: ausgelassen, dosbox-x fehlt"; exit 0; }
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
lauf() { R=$PWD/obj/zeil/$1; rm -rf $R; mkdir -p $R/RD2 $R/f
  cp out/RD2.EXE out/*.MOD out/VGA16.DRV out/VGAM.DRV out/SPEAKER.DRV out/*.FNT out/ZEILEN32.EXE out/CWSDPMI.EXE $R/RD2/; printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\n' > $R/RD2/RD2.INI
  printf '[dosbox]\nmachine=%s\nvmemsize=4\nmemsize=16\n[cpu]\ncore=normal\ncputype=486\ncycles=fixed 30000\n[mixer]\nnosound=true\n[sdl]\noutput=surface\n' ${2:-svga_s3} > $R/c.conf
  (cd $R/f; [ $1 = T0 ] || export SDL_VIDEO_DUMMY_SAVE_FRAMES=1; SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL 22 "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf -c "mount c $R" -c c: -c "cd \\RD2" \
    -c "CWSDPMI.EXE -p" -c "RD2.EXE /D /NOMAUS ZEILEN32.EXE $1 > C:\\LOG.TXT" -c exit > $R/dosbox.txt 2>&1) 2>/dev/null
  [ $1 = T0 ] || cp "$(ls $R/f/*.bmp | tail -1)" obj/zeil/$1.bmp; rm -rf $R/f; }
for m in 0 1; do for a in A Z E; do lauf $a$m; done
  python3 - $m <<'P' || F=1
import sys, numpy as np
from PIL import Image
m = sys.argv[1]; a, z, e = [np.array(Image.open('obj/zeil/%s%s.bmp' % (k, m)).convert('RGB')) for k in 'AZE']; n = 'Modus %s' % ('800x600x16' if m == '1' else '640x480x8')
def p(ok, t): print(('ok     ' if ok else 'FEHLER ') + n + ': ' + t); return ok
r = p(a.shape[:2] == ((600, 800) if m == '1' else (480, 640)) and a.std() > 30, 'Bild da %s' % (a.shape,))
r &= p((z == e).all(), 'einzelne Zeilen gleich ganzes Bild'); d = (z != a).any(axis=(1, 2)); r &= p(d[95:131].all() and d[0] and d[410] and d[470:].all() and d.sum() == 38 + len(d) - 470, 'nur die verlangten Zeilen geaendert (%d)' % d.sum())
sys.exit(not r)
P
done
lauf T0; tr -d '\r' < obj/zeil/T0/LOG.TXT | grep -a "ZEILEN32: ganz\|16 Zeilen"; pr "16 Zeilen mindestens 10 mal so schnell wie das ganze Bild" "grep -aq 'ZEILEN32: schneller' obj/zeil/T0/LOG.TXT"; pr "Speicher zurueck" "grep -aq 'vollstaendig zurueck' obj/zeil/T0/LOG.TXT"
[ $F = 0 ] && echo "zeilen32: alles ok"; exit $F
