#!/bin/bash
# Sanduhr (24.12.2026): erscheint sofort bei CursorBusy, von selbst nach 0,5 s Arbeit und beim Programmstart, geht danach weg.
# QEMU, PS/2-Maus mit RDMAUS. test/sanduhr.sh [VGA|CGA|VGA16]; ohne Angabe alle drei nebeneinander. Pruefung: test/sanduhr_pruef.py
cd "$(dirname "$0")/.."
if [ -z "$1" ]; then
  F=0; P=(); for k in VGA CGA VGA16; do bash "$0" $k > obj/sand_$k.log 2>&1 & P+=($!); done
  for p in ${P[@]}; do wait $p || F=1; done; cat obj/sand_VGA.log obj/sand_CGA.log obj/sand_VGA16.log
  [ $F = 0 ] && echo "sanduhr: alles ok"; exit $F
fi
K=$1; IMG=obj/sand_$K.img; SER=obj/sand_$K.txt; export QMON=/tmp/qmon_sand_$K.sock
printf '@echo off\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE A:\\RD2\\ZEIGTEST.EXE\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_sand_$K.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') ZEIGTEST.EXE" FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_sand_$K.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
mcopy -o -i $IMG out/RDMAUS.COM ::/; [ -f out/$K.DRV ] && mcopy -o -i $IMG out/$K.DRV ::/RD2/
printf '[System]\r\nGrafik=%s\r\n' $K > obj/sand_$K.ini; mcopy -o -i $IMG obj/sand_$K.ini ::/RD2/RD2.INI
rm -f $SER $QMON obj/sand_${K}_*.ppm
timeout 160 qemu-system-i386 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=none,id=f -device floppy,id=fl,drive=f,unit=0 -boot a \
  -serial file:$SER -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & QP=$!
for i in $(seq 200); do grep -q "ZEIGTEST: bereit" $SER 2>/dev/null && break; sleep 0.2; done
Q() { python3 test/qemu/qmon.py "$@" >/dev/null; }; B() { echo "screendump obj/sand_${K}_$1.ppm"; }
sleep 1; Q "mouse_move 36 24" sleep0.4 "mouse_move 9 6" sleep0.5 "sendkey p" sleep0.5 "$(B 0)"
for t in 5 6 7 a b; do Q "sendkey $t" sleep0.25 "$(B ${t}_frueh)" sleep1.4 "$(B ${t}_mitte)" sleep2.2 "$(B ${t}_ende)"; done
for i in $(seq 24); do Q "sendkey c" sleep0.95 "$(B c$i)"; done   # die Sanduhr darf nicht stehen bleiben, wenn RDGDI gerade zeichnete, als sie kommen sollte
Q "sendkey 8" sleep0.15 "$(B 8_frueh)" sleep0.12 "$(B 8_mitte)" sleep1 "$(B 8_ende)"
Q "block_set_io_throttle fl 0 0 0 4 0 0" "sendkey 9" sleep0.7 "$(B 9_frueh)" sleep0.4 "$(B 9_mitte)" "block_set_io_throttle fl 0 0 0 0 0 0" sleep3 "$(B 9_ende)"
kill $QP; wait $QP 2>/dev/null
python3 test/sanduhr_pruef.py $K
