#!/bin/bash
# T4 (21.12.2026): Mauszeiger, Fenster ziehen und Rollen mit RDFB+BOCHS.DRV in 16 und 32 Bit (QEMU std-VGA, RDMAUS).
# Je Lauf: Ordner A:\RD2 offen; Zeiger hin und wieder weg -> Bild wie vorher; Fenster mit der Maus wegziehen und
# zurueck -> Bild wie vorher; Bild mit Zeiger muss sich unterscheiden (Zeiger sichtbar).
cd "$(dirname "$0")/.."
IMG=obj/kmaus.img; SER=obj/kmaus_com1.txt; SOCK=/tmp/qmon_kmaus.sock; F=0
{ printf '@echo off\r\nA:\\RDMAUS.COM\r\n'
  for k in K16 K32; do printf 'copy A:\\RD2\\INI%s.TXT A:\\RD2\\RD2.INI > NUL\r\nA:\\RD2\\RD2.EXE A:\\RD2\\SHELL.EXE\r\nif exist A:\\RD2\\RD2.STA del A:\\RD2\\RD2.STA\r\n' $k; done
  printf 'A:\\FDAPM.COM POWEROFF\r\n'; } > obj/ae_kmaus.txt
FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_kmaus.txt >/dev/null || { echo "FEHLER: mkdisk.sh"; exit 1; }
mcopy -i $IMG out/RDMAUS.COM ::/; mcopy -i $IMG out/RDFB.MOD out/BOCHS.DRV out/FARBSYM.DAT ::/RD2/
for m in K16:640x480x16 K32:640x480x32; do printf '[System]\r\nGrafik=KARTE\r\nKarte=BOCHS.DRV\r\nModus=%s\r\n' ${m#*:} > obj/kmini_${m%%:*}.txt; mcopy -i $IMG obj/kmini_${m%%:*}.txt ::/RD2/INI${m%%:*}.TXT; done
rm -f $SER $SOCK obj/kmaus?_*.ppm
timeout 400 qemu-system-i386 -m 4 -vga std -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_kmaus.py
Q() { timeout 60 python3 obj/qmon_kmaus.py "$@"; }
waitn() { for i in $(seq 600); do [ -f $SER ] && [ "$(tr -d '\r' < $SER | grep -c "$1" || true)" -ge "$2" ] 2>/dev/null && return 0; sleep 0.2; done; return 1; }
geh() { local x=$1 y=$(($2 * 2)) a=() dx dy   # Zeiger von links oben nach $1,$2 (wie test/ziehen.sh)
  for i in 1 2 3 4; do a+=("mouse_move -400 -400" sleep0.12); done; a+=(sleep0.15)
  while [ $x -gt 0 ] || [ $y -gt 0 ]; do dx=$((x>120?120:x)); dy=$((y>120?120:y)); a+=("mouse_move $dx $dy" sleep0.08); x=$((x-dx)); y=$((y-dy)); done; Q "${a[@]}" sleep0.5; }
weg() { local x=$1 y=$(($2 * 2)) a=() dx dy; while [ $x -ne 0 ] || [ $y -ne 0 ]; do dx=$((x>40?40:x<-40?-40:x)); dy=$((y>40?40:y<-40?-40:y)); a+=("mouse_move $dx $dy" sleep0.06); x=$((x-dx)); y=$((y-dy)); done; Q "${a[@]}" sleep0.5; }
n=0
for K in k16 k32; do
  n=$((n + 1))
  waitn "SHELL: bereit" $n || { echo "FEHLER: Shell kommt nicht ($K)"; F=1; break; }; sleep 3
  Q "sendkey ret"; waitn 'SHELL: Ordner A:\\ ' $n || { echo "FEHLER: Ordner A: ($K)"; F=1; break; }; sleep 2
  Q "sendkey ret"; waitn 'SHELL: Ordner A:\\RD2\\ ' $n || { echo "FEHLER: Ordner RD2 ($K)"; F=1; break; }; sleep 4
  # Zeiger links oben (Ecke), dann nach 200,150 und zurueck in die Ecke
  geh 0 0; Q "screendump obj/kmaus1_$K.ppm" sleep0.3; weg 200 150; Q "screendump obj/kmaus2_$K.ppm" sleep0.3
  geh 0 0; Q "screendump obj/kmaus3_$K.ppm" sleep0.3
  # Titelzeile des Ordnerfensters (200,60) greifen, um 150,100 ziehen; Bild; zurueck ziehen; Zeiger in die Ecke
  geh 200 60; Q "mouse_button 1" sleep0.2; weg 150 100; Q "mouse_button 0" sleep1.5; geh 0 0; Q "screendump obj/kmaus4_$K.ppm" sleep0.3
  geh 350 160; Q "mouse_button 1" sleep0.2; weg -150 -100; Q "mouse_button 0" sleep1.5; geh 0 0; Q "screendump obj/kmaus5_$K.ppm" sleep0.3
  # Rollen: Bild ab, Bild auf
  Q "sendkey pgdn" sleep1.5 "screendump obj/kmaus6_$K.ppm" sleep0.3 "sendkey pgup" sleep1.5 "screendump obj/kmaus7_$K.ppm" sleep0.3
  Q "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"
done
wait $QP 2>/dev/null
python3 - <<'P' || F=1
from PIL import Image, ImageChops
import os, sys
f = 0
def lade(n):
    im = Image.open(n).convert('RGB'); im.paste((0, 0, 0), (im.size[0] - 120, 0, im.size[0], 22)); return im
def gleich(a, b, was):
    global f
    if not (os.path.exists(a) and os.path.exists(b)): print('FEHLER %s: Bild fehlt' % was); f = 1; return
    d = ImageChops.difference(lade(a), lade(b)).getbbox()
    if d: print('FEHLER %s: Bereich %s' % (was, d)); f = 1
    else: print('ok     %s' % was)
for k in ('k16', 'k32'):
    p = 'obj/kmaus%d_' + k + '.ppm'
    gleich(p % 1, p % 3, '%s Zeiger hin und zurueck: keine Reste' % k)
    if os.path.exists(p % 2) and ImageChops.difference(lade(p % 1), lade(p % 2)).getbbox(): print('ok     %s Zeiger sichtbar' % k)
    else: print('FEHLER %s Zeiger nicht sichtbar' % k); f = 1
    t = lade(p % 3).getpixel((200, 60)); v = lade(p % 4) if os.path.exists(p % 4) else None   # Titelzeile vorher an 200,60, nachher an 350,160
    if v and v.getpixel((350, 160)) == t and v.getpixel((200, 60)) != t: print('ok     %s Fenster an der Titelzeile gezogen' % k)
    else: print('FEHLER %s Fenster nicht gezogen' % k); f = 1
    gleich(p % 3, p % 5, '%s Fenster weg und zurueck: Bild wie vorher' % k)
    gleich(p % 3, p % 7, '%s Rollen ab und auf: Bild wie vorher' % k)
sys.exit(f)
P
L=$(tr -d '\r' < $SER)
c=$(echo "$L" | grep -c "RD2: Speicher vollstaendig zurueck")
[ "$c" -ge 2 ] && echo "ok     Speicher vollstaendig zurueck (2 Laeufe)" || { echo "FEHLER Speicher ($c von 2)"; F=1; }
[ $F = 0 ] && echo "karte_maus: alle ok"; exit $F
