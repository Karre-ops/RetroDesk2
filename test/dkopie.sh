#!/bin/bash
# Diskette kopieren (DKOPIE.EXE T: B: nach B: mit Wechseln): Quelle 360 oder 720 KB mit Dateien, Ziel leer formatiert;
# danach muss das Ziel-Abbild byte-gleich mit der Quelle sein und die Quelle unveraendert.
# Faelle: normal; verwechselt (jede Aufforderung zuerst mit der falschen Diskette beantwortet, DKOPIE muss es merken);
#         ohne (beides mit Disketten ohne Seriennummer und Namen); nochmal (Ziel ist eine alte Kopie der Quelle, gleiche Seriennummer);
#         gleich (Startsektor, FAT und Ordner des Ziels gleichen der Quelle, nur Daten weichen ab: Rueckfrage, hier mit Ja beantwortet).
#         Bei verwechselt/ohne liegt bei dieser Rueckfrage die Quelle im Laufwerk: Eingabe = Vorgabe Nein.
#         xms (mit KERN32=1, der Kern bringt XMS mit): 720 KB in einem Durchgang, je eine Aufforderung.
# FAELLE="normal" waehlt aus. ALTBAU=Ordner nimmt DKOPIE.EXE und RDDISK.MOD von dort.
cd "$(dirname "$0")/.."
IMG=obj/dk.img; SRC=obj/dk_src.img; DST=obj/dk_dst.img; SER=obj/dk_com1.txt; S=/tmp/qmon_dk$$.sock; export QMON=$S; F=0; trap "rm -f $S" EXIT
printf '@echo off\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\DKOPIE.EXE T\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_dk.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') DKOPIE.EXE RDDISK.MOD" bash tools/mkdisk.sh $IMG obj/ae_dk.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
[ -z "$ALTBAU" ] || mcopy -o -i $IMG $ALTBAU/DKOPIE.EXE $ALTBAU/RDDISK.MOD ::/RD2/
python3 -c "import random; random.seed(7); open('obj/dk_daten.bin','wb').write(bytes(random.randrange(256) for _ in range(680000)))"
Q() { timeout 10 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
cnt() { tr -d '\r' < $SER | grep -c "$1"; }
for FALL in ${FAELLE:-normal verwechselt ohne nochmal gleich ${KERN32:+xms}}; do
M=1; [ $FALL = xms ] && M=8; K=720; G=680000; [ $FALL = normal ] && { K=360; G=340000; }   # 720 KB brauchen mindestens zwei Durchgaenge
rm -f $SRC $DST; mformat -C -f $K -v QUELLE -i $SRC ::; mformat -C -f $K -v ZIEL -i $DST ::
[ $FALL = nochmal ] && { mcopy -i $SRC tools/budget.txt ::/ALT.TXT; cp $SRC $DST; mdel -i $SRC ::/ALT.TXT; }
head -c $G obj/dk_daten.bin | mcopy -i $SRC - ::/DATEN.BIN
[ $FALL = gleich ] && { cp $SRC $DST; printf 'anders' | dd of=$DST bs=1 seek=400000 conv=notrunc 2>/dev/null; }
[ $FALL = ohne ] && python3 - $SRC $DST <<'PY'
import sys
for f in sys.argv[1:]: h = open(f, 'r+b'); h.seek(38); h.write(bytes(24))   # Bootsektor ohne Seriennummer und Namen
PY
cp $SRC obj/dk_vorher.img; rm -f $SER $S; touch $SER
timeout 170 qemu-system-i386 -m $M -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -drive file=$SRC,format=raw,if=floppy,index=1 -boot a \
  -serial file:$SER -monitor unix:$S,server,nowait >/dev/null 2>&1 &
QP=$!; q=0; z=0; nq=0; nz=0; g=0
for i in $(seq 700); do
  if [ "$(cnt 'DKOPIE: Quelle einlegen')" -gt $q ]; then q=$((q + 1)); sleep 1; D=$SRC
    case $FALL in verwechselt|ohne) if [ $q -gt 1 ]; then n=$(cnt 'nicht die Quelle'); [ $n -gt $nq ] && nq=$n || D=$DST; fi;; esac
    Q "change floppy1 $D"; sleep 1; Q "sendkey ret"; fi
  if [ "$(cnt 'DKOPIE: Ziel einlegen')" -gt $z ]; then z=$((z + 1)); sleep 1; D=$DST
    case $FALL in verwechselt|ohne) n=$(cnt 'nicht das Ziel'); [ $n -gt $nz ] && nz=$n || D=$SRC;; esac
    Q "change floppy1 $D"; sleep 1; Q "sendkey ret"; fi
  if [ "$(cnt 'DKOPIE: Ziel gleicht der Quelle')" -gt $g ]; then g=$((g + 1)); sleep 1; [ $FALL = gleich ] && Q "sendkey tab" sleep0.4 "sendkey ret" || Q "sendkey ret"; fi
  grep -q "DKOPIE: fertig\|DKOPIE: Fehler\|DKOPIE: kein\|Bootsektor Fehler" $SER && break; sleep 0.25
done
wait $QP 2>/dev/null
tr -d '\r' < $SER | grep "DKOPIE:" | tr '\n' ' ' | cut -c1-400; echo
grep -q "DKOPIE: fertig" $SER && echo "ok     $FALL: fertig nach $q x Quelle, $z x Ziel" || { echo "FEHLER $FALL: nicht fertig"; F=1; }
cmp -s $SRC $DST && echo "ok     $FALL: Ziel byte-gleich mit der Quelle" || { echo "FEHLER $FALL: Ziel weicht ab"; cmp $SRC $DST | head -2; F=1; }
cmp -s $SRC obj/dk_vorher.img && echo "ok     $FALL: Quelle unveraendert" || { echo "FEHLER $FALL: Quelle veraendert"; cmp $SRC obj/dk_vorher.img | head -2; F=1; }
mdir -i $DST ::/DATEN.BIN >/dev/null 2>&1 && echo "ok     $FALL: DATEN.BIN auf dem Ziel" || { echo "FEHLER $FALL: Datei fehlt"; F=1; }
case $FALL in verwechselt|ohne) tr -d '\r' < $SER | awk '/Zylinder/{z=$NF} /je Durchgang/{d=$NF} END{exit !(z != "" && z == d)}' && v=0 || v=1   # alles in einem Durchgang (XMS): die Quelle kommt nur einmal an die Reihe
  [ $nq -ge $v -a $nz -ge $((v + 1)) ] && echo "ok     $FALL: Verwechslung $nq x Quelle, $nz x Ziel bemerkt" || { echo "FEHLER $FALL: Verwechslung nicht bemerkt ($nq, $nz)"; F=1; };; esac
[ $FALL != xms ] || { [ $q = 1 -a $z = 1 ] && echo "ok     xms: ein Durchgang"; } || { echo "FEHLER xms: $q x Quelle, $z x Ziel"; F=1; }
[ $FALL = gleich ] && w=1 || { [ $FALL = verwechselt -o $FALL = ohne ] && w=2 || w=0; }
[ $w = 2 -a $g -ge 1 ] || [ $w = $g ] && echo "ok     $FALL: Rueckfrage \"gleicht der Quelle\" ${g}x" || { echo "FEHLER $FALL: Rueckfrage ${g}x"; F=1; }
done
[ $F = 0 ] && echo "Diskette kopieren: alles ok"; exit $F
