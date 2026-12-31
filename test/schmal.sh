#!/bin/bash
# Schmale Systemschrift SYSK.FNT auf 320x200 (MCGA, 256 Farben), QEMU, nur Tastatur. Die uebrigen Tests laufen ohne
# SYSK.FNT (tools/mkdisk.sh, schriften in test/gemein.inc), hier liegt sie ausdruecklich auf der Diskette:
#   1 Schreibtisch   2 Ordner A:\   3 Menue "RD"   4 Info      Bilder obj/schmal*.ppm, Referenzen test/ref/schmal*.png
# Im Info-Bild sind Takt und Speicher ausgeblendet (die Werte prueft test/desk.sh).
# Gegenprobe ohne SYSK.FNT: dieselben Stellen muessen anders aussehen (Ersatz SYS8.FNT), sonst wurde die Schrift nicht geladen.
cd "$(dirname "$0")/.."
. test/gemein.inc; gezaehlt "$@"
IMG=obj/schmal.img; SER=obj/schmal_com1.txt; SOCK=/tmp/qmon_schmal.sock; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
waitn() { for i in $(seq 300); do tr -d '\r' < $SER 2>/dev/null | grep -q -- "$1" && return 0; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1'"; return 1; }
printf '@echo off\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_schmal.txt
printf '[System]\r\nGrafik=MCGA\r\n' > obj/schmal.ini
lauf() {   # $1 Bildname, $2 SYSK
  SYSK=$2 FMT=720 bash tools/mkdisk.sh $IMG obj/ae_schmal.txt || exit 1
  mcopy -o -i $IMG obj/schmal.ini ::/RD2/RD2.INI; mcopy -o -i $IMG out/MCGA.DRV ::/RD2/ || exit 1
  if [ -n "$2" ]; then mdir -b -i $IMG ::/RD2/SYSK.FNT >/dev/null || { echo "FEHLER SYSK.FNT fehlt auf der Diskette"; exit 1; }; fi
  rm -f $SER $SOCK obj/$1[1-4].ppm; touch $SER
  timeout 200 qemu-system-i386 -m 2 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
  waitn "SHELL: bereit" && { sleep 3; Q "screendump obj/${1}1.ppm" sleep0.3 "sendkey ret"; } &&
  waitn 'SHELL: Ordner A:. ' && { sleep 3; Q "screendump obj/${1}2.ppm" sleep0.3 "sendkey alt-spc" sleep1.5 "screendump obj/${1}3.ppm" sleep0.3 "sendkey i" sleep3 "screendump obj/${1}4.ppm" \
    sleep0.3 "sendkey ret" sleep1 "sendkey alt-spc" sleep1 "sendkey b" sleep2 "sendkey alt-e" sleep0.5 "sendkey ret"; waitn "SHELL: Ende" || F=1; } || F=1
  [ $F = 0 ] || kill $QP 2>/dev/null; wait $QP; }
lauf schmal 1; lauf schmalg ""
tr -d '\r' < $SER | grep -E "RD2: (SPEICHER|Fehler|Modul)"
for b in 1 2 3 4; do
  BV_MASKE="schmal4:236,80,424,97;schmal4:236,114,304,169" python3 test/bildvergleich.py obj/schmal$b.ppm test/ref/schmal$b.png || F=1
  if [ -s obj/schmal$b.ppm ] && [ -s obj/schmalg$b.ppm ] && ! cmp -s obj/schmal$b.ppm obj/schmalg$b.ppm; then echo "ok     Bild $b ohne SYSK.FNT anders"; else echo "FEHLER Bild $b mit und ohne SYSK.FNT gleich oder fehlt"; F=1; fi
done
exit $F
