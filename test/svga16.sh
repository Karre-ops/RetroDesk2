#!/bin/bash
# SVGA16.DRV (800x600, VBE-Modus 102h): In QEMU nimmt der Bildspeicher in diesem Modus nichts an; RD2 muss dann einen anderen Treiber nehmen und etwas zeigen.
# In DOSBox (S3) geht der Modus: dort muss SVGA16.DRV benutzt werden. SVGA16=Datei: anderer Treiber. Nur Emulatoren.
cd "$(dirname "$0")/.."; . test/gemein.inc; braucht dosbox
T=obj/svga16; mkdir -p $T/c/RD2; F=0; D=${SVGA16:-out/SVGA16.DRV}; export QMON=/tmp/qmon_svga16.sock; mkdir -p /tmp
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
printf '[System]\r\nGrafik=SVGA16\r\n' > $T/ini
printf '@echo off\r\nA:\\RD2\\RD2.EXE /D /NOMAUS A:\\RD2\\GDITEST.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' > $T/ae.txt
FMT=1440 bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1 || { echo "FEHLER mkdisk.sh"; exit 1; }
mcopy -o -i $T/a.img $D ::/RD2/SVGA16.DRV; mcopy -o -i $T/a.img out/GDITEST.EXE ::/RD2/; mcopy -o -i $T/a.img $T/ini ::/RD2/RD2.INI
for k in std cirrus; do
  : > $T/$k.txt; timeout 90 qemu-system-i386 -m 4 -vga $k -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy -boot a -serial file:$T/$k.txt -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & q=$!
  for i in $(seq 60); do sleep 1; grep -aq "GDITEST: .*fertig\|Hoehe" $T/$k.txt && break; done; sleep 3; timeout 10 python3 -I test/qemu/qmon.py "screendump $T/$k.ppm" >/dev/null 2>&1; sleep 1; kill $q 2>/dev/null; wait $q 2>/dev/null
  h=$(tr -d '\r' < $T/$k.txt | grep -a -m1 "Hoehe" | sed 's/.*0x0*//'); n=$(python3 -c "d=open('$T/$k.ppm','rb').read()[15:]; print(len(d)-d.count(0))" 2>/dev/null)
  pr "QEMU, Karte $k: anderer Treiber statt SVGA16 (Hoehe 0x$h)" "[ -n '$h' ] && [ '$h' != 258 ]"
  pr "QEMU, Karte $k: Bild ist nicht schwarz (${n:-0} Bytes)" "[ ${n:-0} -gt 10000 ]"
done
cp out/RD2.EXE out/*.MOD out/*.DRV out/GDITEST.EXE $T/c/RD2/; cp $D $T/c/RD2/SVGA16.DRV; cp $T/ini $T/c/RD2/RD2.INI; : > $T/c/L1.TXT
printf '[sdl]\nfullscreen=false\n[dosbox]\nmachine=svga_s3\nmemsize=4\n[cpu]\ncore=normal\ncycles=fixed 20000\n[mixer]\nnosound=true\n' > $T/dbx.conf
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 90 dosbox -conf $T/dbx.conf -c "mount c $T/c" -c "c:" -c "cd \\RD2" -c "C:\\RD2\\RD2.EXE /D /NOMAUS GDITEST.EXE > \\L1.TXT" -c exit >/dev/null 2>&1
h=$(tr -d '\r' < $T/c/L1.TXT | grep -a -m1 "Hoehe" | sed 's/.*0x0*//')
pr "DOSBox, S3-Karte: SVGA16.DRV in Betrieb (Hoehe 0x$h)" "[ '$h' = 258 ]"
[ $F = 0 ] && echo "SVGA16: alles ok"; exit $F
