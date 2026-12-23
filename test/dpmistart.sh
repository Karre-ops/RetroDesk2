#!/bin/bash
# RD2 zehnmal hintereinander im selben DOS starten, jedes Mal mit einem 32-Bit-Programm (23.12.2026). Bis dahin brach RD2 das Abmelden bei
# CWSDPMI zu frueh ab, der Host behielt seine Seitentabellen, und ab dem sechsten Start fand er keinen DOS-Speicher mehr.
cd "$(dirname "$0")/.."; F=0; T=obj/dps; mkdir -p $T; export PATH=$PATH:/usr/sbin
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
for s in "-p -s-" "-p"; do
  { printf '@echo off\r\nA:\\RD2\\CWSDPMI.EXE %s\r\n' "$s"; for i in 1 2 3 4 5 6 7 8 9 10; do printf 'A:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\CD32.EXE\r\n'; done; printf 'A:\\FDAPM.COM POWEROFF\r\n'; } > $T/ae.txt
  FMT=1440 NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ')" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1; printf '[System]\r\nGrafik=VGA\r\n' > $T/RD2.INI
  mcopy -o -i $T/a.img out/CWSDPMI.EXE out/RD32.MOD out/CD32.EXE $T/RD2.INI ::/RD2/; rm -f $T/com1.txt
  timeout 150 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 -boot a -serial file:$T/com1.txt >/dev/null 2>&1
  z() { tr -d '\r' < $T/com1.txt | grep -a "$1"; }
  ok "CWSDPMI $s: zehn Starts, jedes Mal Speicher vollstaendig zurueck" "[ \$(z 'Speicher vollstaendig zurueck' | wc -l) = 10 ]"
  ok "CWSDPMI $s: beim Start immer gleich viel Speicher frei" "[ \$(z '^RD2: Speicher frei' | sort -u | wc -l) = 1 ]"
done
rm -f $T/a.img; [ $F = 0 ] && echo "dpmistart: alles ok"; exit $F
