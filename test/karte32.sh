#!/bin/bash
# T4 (21.12.2026): RD2/32-Fensterprogramm FEN32 (Puffer-Bitmap, BufShow) mit RDFB+BOCHS.DRV in 32 und 16 Bit.
# Bild mit VESA.DRV (256 Farben) als Vergleich: die Puffer-Bitmap (Farbverlauf aus 8-Bit-Nummern) muss in 16/32 Bit
# dieselben Farben zeigen wie mit 256 Farben (bis auf Rundung), nicht Muell. Geprueft wird das Fenster des zweiten Tasks
# (das erste zeigt auch mit VESA.DRV ein schwarzes Feld: alter Fehler, nicht von T4).
cd "$(dirname "$0")/.."
IMG=obj/k32.img; SER=obj/k32_com1.txt; SOCK=/tmp/qmon_k32.sock; F=0
Q="python3 test/qemu/qmon.py"; export QMON=$SOCK
waitn() { for i in $(seq ${3:-150}); do [ "$(tr -d '\r' < $SER | grep -c "$1")" -ge "${2:-1}" ] && return 0; sleep 0.4; done; echo "FEHLER: warte vergeblich auf '$1'"; F=1; return 1; }
for K in vesa k32 k16; do
  printf '@echo off\r\nA:\\RD2\\CWSDPMI.EXE -p\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\FEN32.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' > obj/ae_k32.txt
  FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_k32.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  mcopy -o -i $IMG out/FEN32.EXE out/RD32.MOD out/CWSDPMI.EXE out/VESA.DRV out/RDFB.MOD out/BOCHS.DRV ::/RD2/
  case $K in vesa) printf '[System]\r\nGrafik=VESA\r\n';; k32) printf '[System]\r\nGrafik=KARTE\r\nKarte=BOCHS.DRV\r\nModus=640x480x32\r\n';;
             k16) printf '[System]\r\nGrafik=KARTE\r\nKarte=BOCHS.DRV\r\nModus=640x480x16\r\n';; esac > obj/RD2.INI
  mcopy -o -i $IMG obj/RD2.INI ::/RD2/
  rm -f $SOCK $SER; touch $SER
  timeout 150 qemu-system-i386 -cpu 486 -m 16 -vga std -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
  waitn "FEN32 1: Dialog offen" 1 250 && sleep 2 && $Q "sendkey ret" >/dev/null 2>&1
  waitn "FEN32 2: Takt 0x00000003" 1 250 && sleep 0.5 && $Q "screendump obj/k32_$K.ppm" >/dev/null 2>&1
  waitn "RD2: Speicher vollstaendig zurueck" 1 120 || echo "FEHLER: Speicher ($K)"
  kill $QP 2>/dev/null; wait $QP 2>/dev/null
done
python3 - <<'P' || F=1
from PIL import Image, ImageChops
import os, sys
f = 0
def lade(n):
    im = Image.open(n).convert('RGB'); im.paste((0, 0, 0), (im.size[0] - 120, 0, im.size[0], 22)); return im
if not all(os.path.exists('obj/k32_%s.ppm' % k) for k in ('vesa', 'k32', 'k16')): print('FEHLER Bild fehlt'); sys.exit(1)
V, A, B = lade('obj/k32_vesa.ppm'), lade('obj/k32_k32.ppm'), lade('obj/k32_k16.ppm')
# Rahmen und Flaechen gleich in Lage: Schwarz/Weiss-Muster (hell/dunkel) muss uebereinstimmen
def hell(im): return im.crop((260, 60, 470, 200)).convert('L').point(lambda v: 255 if v > 100 else 0)   # nur das Fenster (Schreibtisch ist in 16/32 Bit echtes Petrol)
for n, X in (('32 Bit', A), ('16 Bit', B)):
    d = ImageChops.difference(hell(V), hell(X)).getbbox()
    print(('FEHLER %s: Bild anders als mit 256 Farben, Bereich %s' % (n, d)) if d else 'ok     %s: Fenster und Puffer-Bitmap wie mit 256 Farben (hell/dunkel)' % n)
    f |= bool(d)
d = ImageChops.difference(A, B).crop((260, 60, 470, 200)).point(lambda v: 255 if v > 8 else 0).getbbox()
print(('FEHLER 16 Bit anders als 32 Bit, Bereich %s' % (d,)) if d else 'ok     16 Bit gleich 32 Bit bis auf Rundung'); f |= bool(d)
n = len(A.crop((265, 120, 457, 184)).getcolors(1 << 16) or [])
print(('ok     Puffer-Bitmap in 32 Bit: %d Farben' % n) if n >= 14 else 'FEHLER Puffer-Bitmap in 32 Bit: nur %d Farben' % n); f |= n < 14
sys.exit(f)
P
[ $F = 0 ] && echo "karte32: alle ok"; exit $F
