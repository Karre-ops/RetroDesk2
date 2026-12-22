#!/bin/bash
# Zeichnen im Vollbild ueber die 2D-Einheit (RDVOLL.MOD, docs/VOLLBILD.md, 22.12.2026) in DOSBox-X: VOLL2D rollt 40 Bilder mit Kacheln,
# Figuren und Balken. Das letzte Bild muss im Chip, in Software und ohne Kartentreiber Punkt fuer Punkt gleich sein, als 16- und als
# 32-Bit-Programm. Karten: Trio64 (alles im Chip), ViRGE (Figuren in Software), 928, Schreibtisch mit VGA16 oder ueber den Kartentreiber.
# MODI="0 4 6" waehlt Modi (0..8: 640, 800, 1024 mit 8, 16, 32 Bit).
cd "$(dirname "$0")/.."; F=0; DBX=${DBX:-dosbox-x}; MODI=${MODI:-0 1 3 4 6}
command -v "$DBX" >/dev/null || { echo "voll2d: ausgelassen, dosbox-x fehlt"; exit 0; }
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
lauf() {   # $1 Name  $2 Befehl  $3 Beschleunigung  $4 Maschine  $5 Karte (- keine)  $6 Schreibtisch  $7 Programm  $8 B = Bild
  R=$PWD/obj/v2d/$1; rm -rf $R; mkdir -p $R/RD2 $R/f
  cp out/RD2.EXE out/*.MOD out/*.DRV out/*.FNT out/VOLL2D.EXE out/VOLL2D32.EXE out/ZEILEN32.EXE out/CWSDPMI.EXE $R/RD2/
  { printf '[System]\r\nGrafik=%s\r\nProfil=KOMFORT\r\nBeschleunigung=%s\r\nModus=800x600x16\r\n' $6 $3; [ $5 = - ] || printf 'Karte=%s\r\n' $5; } > $R/RD2/RD2.INI
  printf '[dosbox]\nmachine=%s\nvmemsize=4\nmemsize=16\n[cpu]\ncore=normal\ncputype=486\ncycles=fixed 30000\n[mixer]\nnosound=true\n[sdl]\noutput=surface\n' $4 > $R/c.conf
  (cd $R/f; [ "$8" = B ] && export SDL_VIDEO_DUMMY_SAVE_FRAMES=1; SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL $([ "$8" = B ] && echo ${ZEIT:-25} || echo 60) "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf -c "mount c $R" -c c: -c "cd \\RD2" \
    -c "CWSDPMI.EXE -p" -c "RD2.EXE /D /NOMAUS $7 $2 > C:\\LOG.TXT" -c exit > $R/dosbox.txt 2>&1) 2>/dev/null
  tr -d '\r' < $R/LOG.TXT > $R/log.txt; [ "$8" = B ] && cp "$(ls $R/f/*.bmp | tail -1)" obj/v2d/$1.bmp; rm -rf $R/f; }
wert() { grep -a "VOLL2D: $2" obj/v2d/$1/log.txt | sed 's/.*0x0*//' | head -1; }
bild() { python3 -c "
import sys, numpy as np; from PIL import Image
a, b = [np.array(Image.open('obj/v2d/%s.bmp' % k).convert('RGB')) for k in ('$1', '$2')]
ok = a.shape == b.shape and a.shape[1] in (640, 800, 1024) and a.std() > 20 and (a == b).all(); print('       ' + ('gleich %s' % (a.shape,) if ok else 'anders: %s %s %s' % (a.shape, b.shape, (a != b).any(axis=2).sum() if a.shape == b.shape else ''))); sys.exit(not ok)"; }
rm -rf obj/v2d; mkdir -p obj/v2d
# 1: Protokoll: Chip, Seiten, Zeit, Speicher
lauf chip TA0 1 svga_s3trio64 S3.DRV VGA16 VOLL2D.EXE; lauf soft TA0 0 svga_s3trio64 S3.DRV VGA16 VOLL2D.EXE; lauf virge TA0 1 svga_s3virge S3V.DRV KARTE VOLL2D.EXE; lauf p32 TA3 1 svga_s3trio64 S3.DRV KARTE VOLL2D32.EXE
for k in chip soft virge p32; do pr "$k: zwei Seiten, Ende, Speicher zurueck" "[ \"\$(wert $k Seiten)\" = 2 ] && grep -aq 'VOLL2D: Ende' obj/v2d/$k/log.txt && grep -aq 'vollstaendig zurueck' obj/v2d/$k/log.txt"; echo "       Chip $(wert $k Chip), 40 Bilder in $((16#$(wert $k 40 || echo 0))) ms"; done
pr "Trio64: Fuellen, Kopieren, Figuren im Chip" "[ \"\$(wert chip Chip)\" = 85 ]"; pr "ViRGE: Fuellen und Kopieren im Chip" "[ \"\$(wert virge Chip)\" = 5 ]"; pr "Beschleunigung=0: Software" "grep -aq 'VOLL2D: Chip 0x00000000' obj/v2d/soft/log.txt"
# 2: Bilder
lauf a0 T0 1 svga_s3trio64 S3.DRV VGA16 VOLL2D.EXE B   # Ablage heil: der Boden wiederholt sich alle 64 Punkte, auch nachdem Figuren unten hinausgelaufen sind
python3 - <<'P' || F=1
import numpy as np, sys; from PIL import Image
a = np.array(Image.open('obj/v2d/a0.bmp').convert('RGB')).astype(int); z = a[60:460] @ [65536, 256, 1]; g = np.median([z[:, x:x + 64] for x in range(0, 640, 64)], axis=0); n = len(np.unique(g))
print('%s Ablage unversehrt (Boden hat %d Farben, 4 erwartet)' % ('ok    ' if n == 4 else 'FEHLER', n)); sys.exit(n != 4)
P
for m in $MODI; do lauf s$m T$m 0 svga_s3trio64 S3.DRV VGA16 VOLL2D.EXE B; lauf c$m T$m 1 svga_s3trio64 S3.DRV VGA16 VOLL2D.EXE B; pr "Trio64 Modus $m: Chip gleich Software" "bild s$m c$m"; done
for m in 0 4; do [ -f obj/v2d/s$m.bmp ] || lauf s$m T$m 0 svga_s3trio64 S3.DRV VGA16 VOLL2D.EXE B; done   # Vergleichsbilder der folgenden Laeufe
lauf v4 T4 1 svga_s3virge S3V.DRV KARTE VOLL2D.EXE B; pr "ViRGE, Schreibtisch ueber den Kartentreiber: gleich" "bild s4 v4"
lauf k0 T0 1 svga_s3trio64 - VGA16 VOLL2D.EXE B; pr "ohne Kartentreiber (VESA-BIOS): gleich" "bild s0 k0"
lauf d4 T4 1 svga_s3trio64 S3.DRV KARTE VOLL2D32.EXE B; pr "RD2/32-Programm: gleich" "bild s4 d4"
lauf n0 T0 1 svga_s386c928 S3.DRV VGA16 VOLL2D.EXE B; pr "928: gleich" "bild s0 n0"
lauf np TA0 1 svga_s386c928 S3.DRV VGA16 VOLL2D.EXE; lauf vp TA0 1 svga_s3vision964 S3.DRV VGA16 VOLL2D.EXE; pr "928 und 964 erkannt, alles im Chip" "grep -aq '86C928' obj/v2d/np/log.txt && grep -aq 'Vision964' obj/v2d/vp/log.txt && [ \"\$(wert np Chip)\$(wert vp Chip)\" = 8585 ]"
lauf w4 T4W 1 svga_s3trio64 S3.DRV VGA16 VOLL2D.EXE B; pr "zwischendurch zum Schreibtisch und zurueck (VGA16): gleich" "bild s4 w4"
lauf x4 T4W 1 svga_s3trio64 S3.DRV KARTE VOLL2D.EXE B; pr "dasselbe mit Schreibtisch ueber den Kartentreiber: gleich" "bild s4 x4"
# 3: RD2/32-Programme, die selbst zeichnen: BIOS ohne linearen Modus (vesa_nolfb), der Kartentreiber schaltet ihn ein
for m in 0 1; do for k in S3.DRV -; do n=$([ $k = - ] && echo b || echo l)$m; lauf $n E${m}L 1 vesa_nolfb $k VGA16 ZEILEN32.EXE B; done
  pr "Bildspeicher linear ueber den Kartentreiber, Modus $m: gleich" "bild l$m b$m"; done
lauf lp T0L 1 vesa_nolfb S3.DRV VGA16 ZEILEN32.EXE; lauf bp T0L 1 vesa_nolfb - VGA16 ZEILEN32.EXE; lauf wp TA4W 1 svga_s3trio64 S3.DRV KARTE VOLL2D.EXE
pr "mit Kartentreiber linear, ohne nicht" "grep -aq 'linear ueber den Kartentreiber' obj/v2d/lp/log.txt && ! grep -aq 'linear ueber' obj/v2d/bp/log.txt"
pr "Wechsel zum Schreibtisch und zurueck gelaufen, Speicher zurueck" "grep -aq 'VOLL2D: gewechselt' obj/v2d/wp/log.txt && for k in lp bp wp; do grep -aq 'vollstaendig zurueck' obj/v2d/\$k/log.txt || exit 1; done"
[ $F = 0 ] && echo "voll2d: alles ok"; exit $F
