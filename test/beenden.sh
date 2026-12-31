#!/bin/bash
# RD > Beenden (30.12.2026): Herunterfahren, Neu starten, Zur Eingabeaufforderung, Abbruch; mit FreeDOS und mit KERN32=1.
#  neu:   Neu starten, der Rechner startet neu und der Schreibtisch kommt wieder       aus:  Herunterfahren ueber APM, QEMU geht aus
#  text:  ohne APM steht der Hinweis da, Eingabe startet neu                            dos:  Abbruch laesst RD2 laufen, dann Eingabeaufforderung
#  offen: mit offenem Programm steht der Hinweis im Fenster (Bild obj/ende_offen.ppm), Neustart beendet es
#  Ohne FALL laufen alle Faelle nacheinander zu zweit.
cd "$(dirname "$0")/.."; [ -n "$1" ] && FALL=$1; K=${KERN32:+k}
ALLE="neu aus text dos offen"
if [ -z "$FALL" ]; then
  F=0; for p in "neu aus" "text dos" "offen"; do for f in $p; do FALL=$f bash test/beenden.sh > obj/ende$K$f.log 2>&1 & done; wait; done
  for f in $ALLE; do echo "=== $f"; cat obj/ende$K$f.log; grep -q '^ok' obj/ende$K$f.log || { echo "FEHLER $f ohne Ergebnis"; F=1; }; grep -q '^FEHLER' obj/ende$K$f.log && F=1; done
  [ $F = 0 ] && echo "beenden: alles ok"; exit $F
fi
N=ende$K$FALL; IMG=obj/$N.img; SER=obj/$N.com1; export QMON=/tmp/qmon_$N.sock; V=; [ $FALL = text ] && V='A:\\OHNEAPM.COM\r\n'
printf "@echo off\r\n${V}A:\\\\RD2\\\\RD2.EXE /VGA A:\\\\RD2\\\\SHELL.EXE\r\nECHO DOSDA > COM1\r\n" > obj/ae_$N.txt
FMT=1440 NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') UHR.EXE" bash tools/mkdisk.sh $IMG obj/ae_$N.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
[ $FALL = text ] && { nasm -f bin -o obj/$N.com test/ende/OHNEAPM.ASM && mcopy -o -i $IMG obj/$N.com ::/OHNEAPM.COM; }
rm -f $SER $QMON; touch $SER
timeout 200 qemu-system-i386 -m 16 -display none -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$QMON,server,nowait >/dev/null 2>&1 &
QP=$!
Q() { timeout 20 python3 test/qemu/qmon.py "$@" 2>/dev/null; }
waitn() { for i in $(seq ${3:-300}); do [ "$(tr -d '\r' < $SER | grep -ac "$1")" -ge "$2" ] && return 0; sleep 0.2; done; return 1; }
ok() { if [ $1 = 0 ]; then echo "ok     $FALL: $2"; else echo "FEHLER $FALL: $2"; fi; }
menue() { Q "sendkey alt-spc" sleep1 "sendkey b" sleep1.5 "screendump obj/$N.ppm" sleep0.3 >/dev/null; }
waitn "SHELL: bereit" 1; ok $? "Schreibtisch da"; sleep 3
case $FALL in
neu)   menue; Q "sendkey alt-n" sleep0.5 "sendkey ret" >/dev/null
       waitn "RDENDE: Neustart" 1; ok $? "Neustart angefordert"; waitn "SHELL: bereit" 2; ok $? "Rechner startet neu, Schreibtisch wieder da";;
aus)   menue; Q "sendkey ret" >/dev/null; waitn "RDENDE: Aus" 1; ok $? "Herunterfahren ist vorgewaehlt"
       for i in $(seq 75); do kill -0 $QP 2>/dev/null || break; sleep 0.2; done; ! kill -0 $QP 2>/dev/null; ok $? "Rechner ist aus";;
text)  menue; Q "sendkey ret" >/dev/null; waitn "RDENDE: Aus" 1; ok $? "Herunterfahren angefordert"; sleep 4
       Q text | grep -q "nen den Computer jetzt ausschalten"; ok $? "Hinweis im Textmodus"
       Q "sendkey spc" sleep2 >/dev/null; [ $(grep -ac "SHELL: bereit" $SER) = 1 ]; ok $? "andere Taste startet nicht neu"
       Q "sendkey ret" >/dev/null; waitn "SHELL: bereit" 2; ok $? "Eingabe startet neu";;
dos)   menue; Q "sendkey esc" sleep2 >/dev/null; ! grep -aq "SHELL: Ende" $SER; ok $? "Abbruch: RD2 laeuft weiter"
       menue; Q "sendkey alt-e" sleep0.5 "sendkey ret" >/dev/null; waitn "Speicher vollstaendig zurueck" 1; ok $? "Speicher vollstaendig zurueck"
       waitn "DOSDA" 1 50; ok $? "Eingabeaufforderung"; ! grep -aq "RDENDE" $SER; ok $? "kein Neustart, kein Ausschalten";;
offen) Q "sendkey alt-spc" sleep1 "sendkey u" sleep4 "sendkey alt-tab" sleep1 "sendkey alt-spc" sleep1 "sendkey b" sleep1.5 "screendump obj/$N.ppm" sleep0.3 "sendkey alt-n" sleep0.5 "sendkey ret" >/dev/null
       waitn "RDENDE: Neustart" 1; ok $? "Neustart mit offenem Programm"; waitn "SHELL: bereit" 2; ok $? "Schreibtisch wieder da";;
esac
! tr -d '\r' < $SER | grep -aq "K32: HALT\|K32: ABSTURZ\|CANARY\|Heap defekt"; ok $? "kein Absturz"
kill $QP 2>/dev/null; wait $QP 2>/dev/null; exit 0
