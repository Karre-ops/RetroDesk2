#!/bin/bash
# Knapper Speicher unter RD2/32 (Hinweis aus dem Spritzwerkzeugbauer 27.11.2026: Programm mit 4 MB hing statt zu melden).
# GROSS32 (4 MB BSS, malloc bis NULL) mit CWSDPMI -p -s- (wie INSTALL) bei 4, 6 und 16 MB: darf nie haengen.
cd "$(dirname "$0")/.."
IMG=obj/sp32.img; SER=obj/sp32_com1.txt; F=0; S=/tmp/qmon_sp32.sock; export QMON=$S
printf '@echo off\r\nA:\\RD2\\CWSDPMI.EXE -p -s-\r\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\GROSS32.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' > obj/ae_sp32.txt
FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_sp32.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
mcopy -o -i $IMG out/GROSS32.EXE out/RD32.MOD out/CWSDPMI.EXE ::/RD2/
for mb in ${MBS:-4 6 16}; do
  rm -f $SER; touch $SER
  timeout ${ZEIT:-120} qemu-system-i386 -cpu 486 -m $mb -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -serial file:$SER -monitor unix:$S,server,nowait >/dev/null 2>&1 & QP=$!
  for i in $(seq 300); do grep -aq "RD32: kein Speicher\|GROSS32: Ende" $SER 2>/dev/null && break; kill -0 $QP 2>/dev/null || break; sleep 0.3; done
  grep -aq "RD32: kein Speicher" $SER && { sleep 3; timeout 10 python3 test/qemu/qmon.py "sendkey ret" >/dev/null 2>&1; }   # Meldung bestaetigen
  wait $QP; rc=$?
  tr -d '\r' < $SER > obj/sp32_${mb}mb.txt
  echo "=== $mb MB (qemu rc=$rc): $(grep -a 'GROSS32\|RD32: kein\|RD32: Ende\|Speicher' obj/sp32_${mb}mb.txt | tr '\n' '|')"
  if [ $rc = 124 ]; then echo "FEHLER $mb MB: haengt"; tail -5 obj/sp32_${mb}mb.txt; F=1
  elif grep -aq "GROSS32: Ende" obj/sp32_${mb}mb.txt; then echo "ok     $mb MB: laeuft durch, malloc liefert NULL statt zu haengen"
  elif grep -aq "RD32: kein Speicher" obj/sp32_${mb}mb.txt; then echo "ok     $mb MB: Meldung zu wenig Speicher"
  else echo "FEHLER $mb MB: weder Ende noch Meldung"; F=1; fi
done
exit $F
