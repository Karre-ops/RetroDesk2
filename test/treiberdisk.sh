#!/bin/bash
# H2 (docs/HARDWARE.md, 21.12.2026): Treiber, die nicht im RD2-Ordner liegen. RD2.INI Grafik=VESA, VESA.DRV fehlt in A:\RD2.
# Lauf 1: VESA.DRV liegt in A:\TREIBER -> ModLoad nimmt ihn ohne Frage. Lauf 2: auch dort weg -> RD2 bittet um die Diskette
# "RD2 TREIBER", laedt VESA.DRV von dort und bittet danach wieder um die Startdiskette. Beide Laeufe: Shell in 640x480.
cd "$(dirname "$0")/.."
IMG=obj/tdisk.img; TD=obj/tdisk_treiber.img; SER=obj/tdisk_com1.txt; SOCK=/tmp/qmon_tdisk.sock; F=0
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
printf '@echo off\r\ncopy A:\\RD2\\INIVESA.TXT A:\\RD2\\RD2.INI > NUL\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\SHELL.EXE\r\nif exist A:\\RD2\\RD2.STA del A:\\RD2\\RD2.STA\r\ndel A:\\TREIBER\\VESA.DRV\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\SHELL.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' > obj/ae_tdisk.txt
FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_tdisk.txt >/dev/null || { echo "FEHLER: mkdisk.sh"; exit 1; }
mdel -i $IMG ::/RD2/VESA.DRV 2>/dev/null; mmd -i $IMG ::/TREIBER; mcopy -i $IMG out/VESA.DRV ::/TREIBER/
printf '[System]\r\nGrafik=VESA\r\n' > obj/tdisk_ini.txt; mcopy -i $IMG obj/tdisk_ini.txt ::/RD2/INIVESA.TXT
rm -f $TD; mformat -C -f 1440 -v "RD2 TREIBER" -N 12345678 -i $TD ::; mmd -i $TD ::/TREIBER; mcopy -i $TD out/VESA.DRV ::/TREIBER/
rm -f $SER $SOCK obj/tdisk?.ppm
timeout 400 qemu-system-i386 -m 4 -vga std -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_tdisk.py
Q() { timeout 30 python3 obj/qmon_tdisk.py "$@"; }
waitn() { for i in $(seq 600); do [ -f $SER ] && [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c "$1" || true)" -ge "$2" ] 2>/dev/null && return 0; sleep 0.2; done; return 1; }
waitn "SHELL: bereit" 1 && { sleep 3; Q "screendump obj/tdisk1.ppm" sleep0.3 "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"; } || { echo "FEHLER Lauf 1: Shell kommt nicht"; F=1; }
if waitn "Bitte Diskette RD2 TREIBER" 1; then
  sleep 1; Q "change floppy0 $TD" sleep1.5 "sendkey ret"
  waitn "Bitte Diskette RD2SYSTEM" 1 && { sleep 1; Q "change floppy0 $IMG" sleep1.5 "sendkey ret"; }
fi
waitn "SHELL: bereit" 2 && { sleep 3; Q "screendump obj/tdisk2.ppm" sleep0.3 "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"; } || { echo "FEHLER Lauf 2: Shell kommt nicht"; F=1; }
wait $QP 2>/dev/null
S=$(tr -d '\r' < $SER)
pr "Lauf 1: aus A:\\TREIBER geladen, ohne Frage" "echo \"\$S\" | grep -q 'A:.TREIBER.VESA.DRV' && [ \"\$(echo \"\$S\" | grep -c 'Bitte Diskette RD2 TREIBER')\" = 1 ]"
pr "Lauf 2: fragt nach RD2 TREIBER" "echo \"\$S\" | grep -q 'Bitte Diskette RD2 TREIBER'"
pr "Lauf 2: danach wieder nach RD2SYSTEM" "echo \"\$S\" | grep -q 'Bitte Diskette RD2SYSTEM'"
pr "Speicher vollstaendig zurueck (2 Laeufe)" "[ \"\$(echo \"\$S\" | grep -c 'Speicher vollstaendig zurueck')\" = 2 ]"
python3 - <<'P' || F=1
from PIL import Image
import sys
f = 0
for n in (1, 2):
    try: im = Image.open('obj/tdisk%d.ppm' % n).convert('RGB')
    except Exception as e: print('FEHLER Bild %d: %s' % (n, e)); f = 1; continue
    farben = len(im.getcolors(1 << 16) or [])
    ok = im.size == (640, 480) and farben > 2
    print(('ok    ' if ok else 'FEHLER') + ' Lauf %d: Bild %dx%d, %d Farben (VESA)' % (n, im.size[0], im.size[1], farben)); f |= not ok
sys.exit(f)
P
[ $F = 0 ] && echo "treiberdisk: alle ok"; exit $F
