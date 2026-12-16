#!/bin/bash
# Lautstaerkeregler und Mausrad (09.12.2026). RDMAUS mit PS/2-Radmaus (QEMU meldet sich als IntelliMouse).
# 1. Lautsprecher links neben der Uhr ist gezeichnet; Klick startet LAUT.EXE (Regler unter der Leiste).
# 2. Mausrad zwei Stufen zum Benutzer hin im Regler: 100 % -> 90 %, Esc schliesst; RD2.INI [System] Lautstaerke=90.
# 3. Ordner A:\RD2 (viele Dateien) in der Listenansicht: Mausrad rollt den Inhalt (Bild aendert sich, Rollbalken).
# Aufruf: test/laut.sh   (ca. 60 s)
cd "$(dirname "$0")/.."
F=0; IMG=obj/laut.img; SER=obj/laut_com1.txt; SOCK=/tmp/qmon_laut.sock
diffpx() { python3 -c "
from PIL import Image, ImageChops
a=Image.open('$1').convert('L'); b=Image.open('$2').convert('L')
box=tuple(int(v) for v in '${3:-0,0,640,480}'.split(','))
print(sum(1 for v in ImageChops.difference(a.crop(box),b.crop(box)).tobytes() if v))"; }
printf '@echo off\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_laut.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') LAUT.EXE" FMT=720 bash tools/mkdisk.sh $IMG obj/ae_laut.txt >/dev/null 2>&1
mcopy -o -i $IMG out/RDMAUS.COM ::/
rm -f $SER $SOCK; touch $SER
timeout 120 qemu-system-i386 -m 2 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_laut.py
Q() { timeout 30 python3 obj/qmon_laut.py "$@" >/dev/null 2>&1; }
waitn() { for i in $(seq 300); do [ "$(tr -d '\r' < $SER | grep -ac "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; return 1; }
ecke() { local a=(); for i in $(seq 12); do a+=("mouse_move -100 -100" sleep0.1); done; Q "${a[@]}" sleep0.3; }
if waitn "SHELL: bereit" 1; then
  sleep 2; ecke; sleep 0.5
  Q "mouse_move 300 300" sleep0.5 "screendump obj/laut_0.ppm"
  # Lautsprecher: links neben der Uhr (x = Uhr links - 20 .. -2), Leiste oben
  r=$(python3 -c "
from PIL import Image
a=Image.open('obj/laut_0.ppm').convert('L'); p=a.load(); w,h=a.size
# Uhr: dunkle Punkte rechts in der Leiste
cols=[x for x in range(w-110,w) if any(p[x,y]<128 for y in range(1,13))]
gr=[]   # Gruppen mit Luecken >= 7: Lautsprecher, Uhr
for x in cols:
    if gr and x-gr[-1][-1] < 7: gr[-1].append(x)
    else: gr.append([x])
ux=gr[1][0] if len(gr)>1 else -1
sp=gr[0] if len(gr)>1 else []
print(ux, len(sp), (min(sp)+max(sp))//2 if sp else -1)")
  set -- $r
  [ "$2" -ge 8 ] && echo "ok     Lautsprecher links neben der Uhr ($2 Punkte, Mitte x=$3)" || { echo "FEHLER kein Lautsprecher: $r"; F=1; }
  SX=${3:-570}
  ecke; Q "mouse_move $SX 10" sleep0.5 "screendump obj/laut_1.ppm" "mouse_button 1" sleep0.15 "mouse_button 0" sleep3 "screendump obj/laut_2.ppm"
  n=$(diffpx obj/laut_1.ppm obj/laut_2.ppm $((SX-60)),14,$((SX+60)),160)
  [ "$n" -gt 800 ] && echo "ok     Klick auf den Lautsprecher oeffnet den Regler ($n Pixel)" || { echo "FEHLER kein Regler ($n Pixel)"; F=1; }
  Q "mouse_move 0 60" sleep0.4 "mouse_move 0 0 -1" sleep0.4 "mouse_move 0 0 -1" sleep0.8 "screendump obj/laut_3.ppm"
  n=$(diffpx obj/laut_2.ppm obj/laut_3.ppm $((SX-60)),14,$((SX+60)),160)
  [ "$n" -gt 20 ] && echo "ok     Mausrad bewegt den Regler ($n Pixel)" || { echo "FEHLER Rad im Regler ohne Wirkung ($n Pixel)"; F=1; }
  Q "sendkey esc" sleep1.5 "screendump obj/laut_4.ppm"
  n=$(diffpx obj/laut_1.ppm obj/laut_4.ppm $((SX-60)),14,$((SX+60)),160)
  [ "$n" -lt 400 ] && echo "ok     Esc schliesst den Regler" || { echo "FEHLER Regler bleibt offen ($n Pixel)"; F=1; }
  # Ordner A:\RD2 in der Listenansicht, dann rollen
  ecke; Q "mouse_move 36 93" sleep0.3 "mouse_button 1" sleep0.1 "mouse_button 0" sleep0.2 "mouse_button 1" sleep0.1 "mouse_button 0" sleep3
  Q "sendkey alt-a" sleep0.8 "sendkey l" sleep2 "sendkey ret" sleep3 "mouse_move 0 0" sleep0.5 "screendump obj/laut_5.ppm"
  ecke; Q "mouse_move 300 400" sleep0.5 "screendump obj/laut_5.ppm" "mouse_move 0 0 -1" sleep0.3 "mouse_move 0 0 -1" sleep1.5 "screendump obj/laut_6.ppm"
  n=$(diffpx obj/laut_5.ppm obj/laut_6.ppm 0,20,640,480)
  [ "$n" -gt 1500 ] && echo "ok     Mausrad rollt das Ordnerfenster ($n Pixel)" || { echo "FEHLER Ordner rollt nicht ($n Pixel)"; F=1; }
  Q "mouse_move 0 0 1" sleep0.3 "mouse_move 0 0 1" sleep1.5 "screendump obj/laut_7.ppm"
  n=$(diffpx obj/laut_5.ppm obj/laut_7.ppm 0,20,640,480)
  [ "$n" -lt 300 ] && echo "ok     Mausrad zurueck: wieder oben ($n Pixel)" || { echo "FEHLER zurueckrollen ($n Pixel)"; F=1; }
  Q "sendkey alt-f4" sleep1 "sendkey alt-f4" sleep1 "sendkey alt-f4" sleep1 "sendkey ret"
else echo "FEHLER Shell startet nicht"; F=1; fi
for i in $(seq 40); do kill -0 $QP 2>/dev/null || break; sleep 0.5; done; kill $QP 2>/dev/null; wait $QP 2>/dev/null
mcopy -o -i $IMG ::/RD2/RD2.INI obj/laut_rd2.ini 2>/dev/null
v=$(tr -d '\r' < obj/laut_rd2.ini 2>/dev/null | grep -i '^Lautstaerke=' | cut -d= -f2)
[ "$v" = 90 ] && echo "ok     RD2.INI [System] Lautstaerke=90" || { echo "FEHLER RD2.INI Lautstaerke='$v'"; F=1; }
[ $F = 0 ] && echo "LAUT: alles ok" || echo "LAUT: FEHLER"
exit $F
