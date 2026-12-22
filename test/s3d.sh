#!/bin/bash
# 3D der S3 ViRGE (sdk/RD3DS3.C, docs/S3.md Stufe S6, 22.12.2026): WUERFEL in DOSBox-X mit CWSDPMI.
# Braucht DOSBox-X ab 2026.12.01 (aeltere zeichnen keine 3D-Dreiecke); DBX=Pfad, Vorgabe ~/emulatoren/dosbox-x-2026.12.01.
# Fehlt es, wird der Test ausgelassen. Geprueft: Chip in 640x480 und 800x600, Selbsttests (Tiefe, Mischen, Nebel), Software bei
# zu wenig Bildspeicher (1024x768), 32 Bit, Fenster, Beschleunigung=0 und Trio64; Bild vom Chip aehnlich wie in Software.
cd "$(dirname "$0")/.."; F=0; DBX=${DBX:-$HOME/emulatoren/dosbox-x-2026.12.01/dosbox-x.sh}
[ -x "$DBX" ] || { echo "s3d: ausgelassen, $DBX fehlt"; exit 0; }
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
lauf() {   # $1 Name  $2 Befehlszeile  $3 Beschleunigung  $4 Maschine  $5 = B: Bilder ablegen, laeuft bis zum Abbruch  $6 Modus: Schreibtisch ueber S3V.DRV
  R=$PWD/obj/s3d/$1; rm -rf $R; mkdir -p $R/RD2 $R/f
  cp out/RD2.EXE out/*.MOD out/VGA16.DRV out/VGAM.DRV out/SPEAKER.DRV out/*.FNT out/WUERFEL.EXE out/CWSDPMI.EXE $R/RD2/
  printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nBeschleunigung=%s\r\n' $3 > $R/RD2/RD2.INI
  [ -n "$6" ] && { cp out/S3V.DRV $R/RD2/; printf '[System]\r\nGrafik=KARTE\r\nKarte=S3V.DRV\r\nModus=%s\r\nProfil=KOMFORT\r\nBeschleunigung=%s\r\n' $6 $3 > $R/RD2/RD2.INI; }
  printf '[dosbox]\nmachine=%s\nvmemsize=4\nmemsize=16\n[cpu]\ncore=normal\ncputype=486\ncycles=fixed 60000\n[mixer]\nnosound=true\n[sdl]\noutput=surface\n' $4 > $R/c.conf
  (cd $R/f; [ "$5" = B ] && export SDL_VIDEO_DUMMY_SAVE_FRAMES=1; SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL $([ "$5" = B ] && echo ${ZEIT:-20} || echo 60) "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf \
    -c "mount c $R" -c c: -c "cd \\RD2" -c "CWSDPMI.EXE -p" -c "RD2.EXE /D /NOMAUS WUERFEL.EXE $2 > C:\\LOG.TXT" -c exit > $R/dosbox.txt 2>&1) 2>/dev/null
  tr -d '\r' < $R/LOG.TXT > $R/log.txt; [ "$5" = B ] && { cp "$(ls $R/f/*.bmp | tail -1)" obj/s3d/$1.bmp; }; rm -rf $R/f
}
gut() { grep -q 'Speicher vollstaendig zurueck' obj/s3d/$1/log.txt && grep -q "WUERFEL: Treiber $2" obj/s3d/$1/log.txt && grep -q 'Z-Test ok' obj/s3d/$1/log.txt && grep -q 'Nebel ok' obj/s3d/$1/log.txt && grep -q "$3 ok" obj/s3d/$1/log.txt && ! grep -q 'WUERFEL:.*FEHLER' obj/s3d/$1/log.txt; }
C="S3 ViRGE"; S=Software; M="Alpha gemischt"; A="Alpha-Raster"
lauf l LA 1 svga_s3virge;     pr "640x480 im Chip, Selbsttests, Speicher zurueck" "gut l '$C' '$M'"
lauf h HA 1 svga_s3virge;     pr "800x600 im Chip" "gut h '$C' '$M'"
lauf vx LA 1 svga_s3virgevx;  pr "ViRGE/VX: 640x480 im Chip" "gut vx '$C' '$M'"
lauf x XA 1 svga_s3virge;     pr "1024x768: 4 MB reichen nicht, Software" "gut x $S $A"
lauf t TA 1 svga_s3virge;     pr "32 Bit: Software" "gut t $S $A"
lauf f FA 1 svga_s3virge;     pr "im Fenster: Software" "gut f $S $A"
lauf aus LA 0 svga_s3virge;   pr "Beschleunigung=0: Software" "gut aus $S $A"
lauf trio LA 1 svga_s3trio64; pr "Trio64 hat kein 3D: Software" "gut trio $S $A"
lauf bc LS 1 svga_s3virge B; lauf bs LS 0 svga_s3virge B
python3 - <<'P' || F=1
import numpy as np, sys
from PIL import Image
a, b = [np.array(Image.open('obj/s3d/%s.bmp' % k).convert('RGB')).astype(int)[:476] for k in ('bc', 'bs')]
ob = (abs(a - a[2, 2]).max(2) > 12); os_ = (abs(b - b[2, 2]).max(2) > 12); rand = (ob != os_).sum(); d = abs(a - b).max(2)[ob & os_]
ok = a.shape == b.shape and ob.sum() > 20000 and rand < 1500 and d.mean() < 30
print('%s Bild vom Chip aehnlich wie Software (Umriss %d Punkte anders, Farbabstand im Mittel %.1f)' % ('ok    ' if ok else 'FEHLER', rand, d.mean())); sys.exit(not ok)
P
# 3D im Fenster (Schreibtisch in 15 Bit, S3V.DRV): im Chip; in 16 Bit und mit Beschleunigung=0 in Software
lauf fc FA 1 svga_s3virge A 800x600x15;  pr "Fenster, Schreibtisch 15 Bit: im Chip" "gut fc '$C' '$M'"
lauf fv FA 1 svga_s3virgevx A 640x480x15; pr "dasselbe auf der ViRGE/VX" "gut fv '$C' '$M'"
lauf f6 FA 1 svga_s3virge A 800x600x16;  pr "Fenster, Schreibtisch 16 Bit: Software" "gut f6 $S $A"
lauf f0 FA 0 svga_s3virge A 800x600x15;  pr "Fenster, Beschleunigung=0: Software" "gut f0 $S $A"
lauf e FS 1 svga_s3virge B 800x600x15; lauf es FS 0 svga_s3virge B 800x600x15; ZEIT=40 lauf z FSZ 1 svga_s3virge B 800x600x15
python3 - <<'P' || F=1
import numpy as np, sys
from PIL import Image
L = lambda k: np.array(Image.open('obj/s3d/%s.bmp' % k).convert('RGB')).astype(int); e, s, z = L('e'), L('es'), L('z'); F = lambda a, x, y: a[y:y + 192, x:x + 256]; bad = 0
def p(ok, t):
    global bad; bad |= not ok; print(('ok     ' if ok else 'FEHLER ') + t)
w = F(e, 41, 60); d = abs(w - F(s, 41, 60)).max(2); p(w.std() > 15 and d.mean() < 25, 'Fenster: Chip aehnlich wie Software (Abstand %.1f)' % d.mean())
p((F(z, 41, 60) == w).all(), 'verschoben, verdeckt, Vollbild dazwischen: Bild danach gleich')
p((F(z, 421, 320) == w).all(), 'zweites 3D-Programm gleichzeitig: Bild gleich')
sys.exit(bad)
P
# Vorauswahl: Hardwareverwaltung installiert S3V.DRV und gibt 15 Bit vor, in der bisherigen Aufloesung
R=$PWD/obj/s3d/hw; rm -rf $R; mkdir -p $R/RD2/TREIBER; cp out/RD2.EXE out/*.MOD out/VGA16.DRV out/VGAM.DRV out/SPEAKER.DRV out/*.FNT out/HWVERW.EXE $R/RD2/; cp out/S3V.DRV out/TREIBER.LST out/RDFB.MOD $R/RD2/TREIBER/
printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nModus=800x600x16\r\n' > $R/RD2/RD2.INI; sed "s#mount#mount#; s#^machine=.*#machine=svga_s3virge#" obj/s3d/f6/c.conf > $R/c.conf
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL 60 "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf -c "mount c $R" -c c: -c "cd \\RD2" -c "RD2.EXE /D /NOMAUS HWVERW.EXE IS3V.DRV QC:\\RD2\\TREIBER > C:\\LOG.TXT" -c exit >/dev/null 2>&1
pr "Hardwareverwaltung gibt 15 Bit vor (800x600x15)" "tr -d '\r' < $R/RD2/RD2.INI | grep -q '^Modus=800x600x15$' && tr -d '\r' < $R/RD2/RD2.INI | grep -q '^Karte=S3V.DRV$'"
[ $F = 0 ] && echo "s3d: alles ok"; exit $F
