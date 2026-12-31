#!/bin/bash
# T3 Treiberfassung 2 (21.12.2026): RDFB.MOD mit Kartentreiber BOCHS.DRV (QEMU std-VGA, Bochs-VBE), 8 Bit.
# Lauf 1 Grafik=VESA (VESA.DRV, 640x480), Lauf 2 Grafik=KARTE Karte=BOCHS.DRV: Bilder 1..4 muessen Punkt fuer Punkt
# gleich sein (Uhr ausgenommen). Lauf 3 und 4: Modus=800x600x8 und 1024x768x8, Groesse des Bilds pruefen.
# T4: Lauf 5 und 6 in 640x480x16 und x32: 32 Bit gegen Vergleichsbilder (NEUREF=1 legt fehlende an), 16 Bit gegen 32 Bit.
# Lauf 7: 1024x768x32, Groesse.
cd "$(dirname "$0")/.."
IMG=obj/karte.img; SER=obj/karte_com1.txt; SOCK=/tmp/qmon_karte.sock; F=0
{ printf '@echo off\r\n'
  for k in VESA K640 K800 K1024 K16 K32 K1024X32; do
    printf 'copy A:\\RD2\\INI%s.TXT A:\\RD2\\RD2.INI > NUL\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\SHELL.EXE\r\nif exist A:\\RD2\\RD2.STA del A:\\RD2\\RD2.STA\r\n' $k
  done
  printf 'A:\\FDAPM.COM POWEROFF\r\n'; } > obj/ae_karte.txt
FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_karte.txt >/dev/null || { echo "FEHLER: mkdisk.sh"; exit 1; }
mcopy -i $IMG out/VESA.DRV out/RDFB.MOD out/BOCHS.DRV out/FARBSYM.DAT ::/RD2/
printf '[System]\r\nGrafik=VESA\r\n' > obj/kini_VESA.txt
for m in 640x480 800x600 1024x768; do printf '[System]\r\nGrafik=KARTE\r\nKarte=BOCHS.DRV\r\nModus=%sx8\r\n' $m > obj/kini_K${m%%x*}.txt; done
for m in K16:640x480x16 K32:640x480x32 K1024X32:1024x768x32; do printf '[System]\r\nGrafik=KARTE\r\nKarte=BOCHS.DRV\r\nModus=%s\r\n' ${m#*:} > obj/kini_${m%%:*}.txt; done
for k in VESA K640 K800 K1024 K16 K32 K1024X32; do mcopy -i $IMG obj/kini_$k.txt ::/RD2/INI$k.TXT; done
rm -f $SER $SOCK obj/karte?_*.ppm
timeout 900 qemu-system-i386 -m 4 -vga std -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_karte.py
Q() { timeout 30 python3 obj/qmon_karte.py "$@"; }
waitn() { for i in $(seq 600); do [ -f $SER ] && [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c "$1" || true)" -ge "$2" ] 2>/dev/null && return 0; sleep 0.2; done; return 1; }
n=0; nr=0
for K in vesa k640 k800 k1024 k16 k32 k1024x32; do
  n=$((n + 1))
  waitn "SHELL: bereit" $n || { echo "FEHLER: Shell kommt nicht ($K)"; F=1; break; }; sleep 3
  Q "screendump obj/karte1_$K.ppm" sleep0.3 "sendkey ret"
  if [ $K = vesa ] || [ $K = k640 ] || [ $K = k16 ] || [ $K = k32 ]; then
    waitn 'SHELL: Ordner A:\\ ' $n || { echo "FEHLER: Ordner A: kommt nicht ($K)"; F=1; break; }; sleep 3
    Q "sendkey ret"; nr=$((nr + 1))
    waitn 'SHELL: Ordner A:\\RD2\\ ' $nr || { echo "FEHLER: Ordner RD2 kommt nicht ($K)"; F=1; break; }; sleep 4
    Q "screendump obj/karte2_$K.ppm" sleep0.3 "sendkey alt-spc" sleep1.5 "screendump obj/karte3_$K.ppm" sleep0.3 "sendkey esc" sleep1.5 \
      "screendump obj/karte4_$K.ppm" sleep0.3
  else
    waitn 'SHELL: Ordner A:\\ ' $n || { echo "FEHLER: Ordner A: kommt nicht ($K)"; F=1; break; }; sleep 3
    Q "screendump obj/karte2_$K.ppm" sleep0.3
  fi
  Q "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"
done
wait $QP 2>/dev/null
python3 - <<'P' || F=1
from PIL import Image, ImageChops
import os, sys
f = 0
def lade(n): return Image.open(n).convert('RGB')
for i in (1, 2, 3, 4):
    a, b = 'obj/karte%d_vesa.ppm' % i, 'obj/karte%d_k640.ppm' % i
    if not (os.path.exists(a) and os.path.exists(b)): print('FEHLER Bild %d fehlt' % i); f = 1; continue
    A, B = lade(a), lade(b)
    if A.size != B.size: print('FEHLER Bild %d: Groesse %s / %s' % (i, A.size, B.size)); f = 1; continue
    w, h = A.size
    for im in (A, B): im.paste((0, 0, 0), (w - 120, 0, w, 22))      # Uhr oben rechts
    d = ImageChops.difference(A, B).getbbox()
    if d: print('FEHLER Bild %d: VESA.DRV und RDFB+BOCHS.DRV verschieden, Bereich %s' % (i, d)); f = 1
    else: print('ok     Bild %d: RDFB+BOCHS.DRV gleich VESA.DRV (%dx%d)' % (i, w, h))
# 16/32 Bit sind echte Farben (Schreibtisch 0,128,128 statt der naechsten der 256): 32 Bit gegen test/ref/karte*_k32.png,
# 16 Bit gegen 32 Bit bis auf die Rundung auf 5/6 Bit je Anteil
for i in (1, 2, 3, 4):
    a, b, r = 'obj/karte%d_k32.ppm' % i, 'obj/karte%d_k16.ppm' % i, 'test/ref/karte%d_k32.png' % i
    if not (os.path.exists(a) and os.path.exists(b)): print('FEHLER Bild %d in 16/32 Bit fehlt' % i); f = 1; continue
    A, B = lade(a), lade(b)
    for im in (A, B): im.paste((0, 0, 0), (A.size[0] - 120, 0, A.size[0], 22))
    if os.environ.get('NEUREF') == '1' and not os.path.exists(r): A.save(r); print('NEU    Referenz %s angelegt, bitte ansehen' % r)
    if not os.path.exists(r): print('FEHLER %s fehlt' % r); f = 1
    else:
        d = ImageChops.difference(A, lade(r)).getbbox()
        if d: print('FEHLER Bild %d 32 Bit: anders als Vergleichsbild, Bereich %s' % (i, d)); f = 1
        else: print('ok     Bild %d 32 Bit gleich Vergleichsbild' % i)
    d = ImageChops.difference(A, B).point(lambda v: 255 if v > 8 else 0).getbbox()
    if d: print('FEHLER Bild %d 16 Bit: anders als 32 Bit (mehr als Rundung), Bereich %s' % (i, d)); f = 1
    else: print('ok     Bild %d 16 Bit gleich 32 Bit bis auf Rundung' % i)
for k, s in (('k800', (800, 600)), ('k1024', (1024, 768)), ('k1024x32', (1024, 768))):
    for i in (1, 2):
        n = 'obj/karte%d_%s.ppm' % (i, k)
        if not os.path.exists(n): print('FEHLER %s fehlt' % n); f = 1; continue
        im = lade(n)
        if im.size != s: print('FEHLER %s: Groesse %s statt %s' % (n, im.size, s)); f = 1
        elif len(im.getcolors(1 << 20)) < 4: print('FEHLER %s: Bild fast leer' % n); f = 1
        else: print('ok     %s: %dx%d, %d Farben' % (n, s[0], s[1], len(im.getcolors(1 << 20))))
sys.exit(f)
P
L=$(tr -d '\r' < $SER)
c=$(echo "$L" | grep -c "RD2: Speicher vollstaendig zurueck")
[ "$c" -ge 7 ] && echo "ok     Speicher vollstaendig zurueck (7 Laeufe)" || { echo "FEHLER Speicher ($c von 7)"; F=1; }
echo "$L" | grep -q "SPEICHERLECK" && { echo "FEHLER Speicherleck"; F=1; }
[ $F = 0 ] && echo "karte: alle ok"; exit $F
