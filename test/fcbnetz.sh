#!/bin/bash
# FCB-Aufrufe auf einem Netzlaufwerk (INT 2Fh AH=11h), hier eine CD ueber RDCD.COM: oeffnen, lesen, suchen, schliessen; schreiben muss scheitern.
# Immer mit beiden Kernen, FreeDOS und RDKERN.SYS (test/k32/FCBNETZ.C). Nur QEMU, einer gleichzeitig.
# Aufruf: test/fcbnetz.sh        KERNSYS=Datei: anderes RDKERN.SYS
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
F=0; T=obj/fcbn; mkdir -p $T
wcl -q -bt=dos -ms -os -w3 -fo=$T/FCBNETZ.OBJ -fe=$T/FCBNETZ.EXE test/k32/FCBNETZ.C > $T/bau.txt || { cat $T/bau.txt; echo "FEHLER FCBNETZ nicht uebersetzt"; exit 1; }
python3 - $T <<'P'
import sys, io, pycdlib
i = pycdlib.PyCdlib(); i.new(interchange_level=1, vol_ident='FCBTEST')
i.add_directory('/ORDNER'); i.add_directory('/TIEF')
for n, d in (('GROSS.BIN', bytes((k * 7 + k // 512) & 255 for k in range(43900))), ('ZWEI.TXT', b'ZWEITE DATEI\r\n'), ('DRITT.TXT', b'3\r\n'), ('TIEF/LANG.BIN', bytes((k * 5 + k // 251) & 255 for k in range(150000))), ('ORDNER/INNEN.TXT', b'INNEN\r\n')): i.add_fp(io.BytesIO(d), len(d), '/' + n + ';1')
i.write(sys.argv[1] + '/t.iso'); i.close()
P
# FreeDOS oeffnet FCB nur zum Lesen und Schreiben, das lehnt RDCD.COM ab. Fuer den Vergleich beim Lesen deshalb zusaetzlich eine Fassung nur fuer den Test,
# die jede Oeffnungsart annimmt; geschrieben wird auch damit nichts
O=$T/cd; mkdir -p $O; sed 's/ || (modus & 3) == 1 || (modus & 3) == 2) return 5;/) return 5;/' src/cd/RDCD.C > $O/RDCD.C; cmp -s $O/RDCD.C src/cd/RDCD.C && { echo "FEHLER RDCD.C: Stelle fuer die Testfassung nicht gefunden"; exit 1; }
wasm -q -0 -ms -fo=$O/cdhdr.obj src/cd/CDHDR.ASM && wcc -2 -ms -s -os -zq -zl -w3 -wcd=303 -bt=dos -isrc/cd -fo=$O/rdcd.obj $O/RDCD.C && wlink option quiet format dos com name $O/RDCD.COM file $O/cdhdr.obj,$O/rdcd.obj library $WATCOM/lib286/dos/clibs.lib option nodefaultlibs,map=$O/rdcd.map || { echo "FEHLER Testfassung von RDCD.COM"; exit 1; }
for n in fd k32 fd_alles k32_alles; do
  k=; c=out/RDCD.COM; case $n in k32*) k=1;; esac; case $n in *_alles) c=$O/RDCD.COM;; esac; : > $T/$n.ser
  printf '@echo off\nctty aux\nA:\\RDCD.COM /L:D\nA:\\FCBNETZ.EXE D:\ntype D:\\ZWEI.TXT\necho ENDE\nA:\\FDAPM.COM POWEROFF\n' > $T/ae.txt
  KERN32=$k SHELLZEILE=$'LASTDRIVE=Z\r\nFCBS=16,0\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F' FMT=1440 NUR=RD2.EXE bash tools/mkdisk.sh $T/$n.img $T/ae.txt >/dev/null 2>&1; mcopy -o -i $T/$n.img $c $T/FCBNETZ.EXE ::/ || exit 1
  [ -z "$k" ] || [ -z "$KERNSYS" ] || mcopy -o -i $T/$n.img $KERNSYS ::/KERNEL.SYS
  timeout 60 qemu-system-i386 -m 8 -display none -no-reboot -drive file=$T/$n.img,format=raw,if=floppy -boot a -drive file=$T/t.iso,format=raw,media=cdrom,if=ide,index=2 -serial file:$T/$n.ser -monitor none >/dev/null 2>&1
  tr -d '\r' < $T/$n.ser | grep -a '^FCB' > $T/$n.txt
done
S=test/k32/fcbnetz.txt
prf() { if diff $2 $3 > $T/diff.txt; then echo "ok     $1"; else echo "FEHLER $1 (< erwartet, > gelesen)"; sed -n 1,20p $T/diff.txt; F=1; fi; }
prf "RDKERN.SYS mit RDCD.COM: $(grep -c . $S) Ergebnisse wie erwartet" $S $T/k32.txt
prf "RDKERN.SYS mit der Testfassung von RDCD.COM ebenso" $S $T/k32_alles.txt
# FreeDOS liefert beim Weitersuchen (12h) auf einem Netzlaufwerk nur den ersten Treffer und haelt hoechstens FCBS= offen; alles andere muss gleich sein
A='^FCB (64 KB|alle|mit Ordnern|verschraenkt [12]|im Ordner|dreissig)'
grep -vE "$A" $S > $T/soll.txt; grep -avE "$A" $T/fd_alles.txt > $T/ist.txt
prf "FreeDOS mit der Testfassung von RDCD.COM: $(grep -c . $T/soll.txt) Ergebnisse gleich" $T/soll.txt $T/ist.txt
if grep -q '^FCB ENDE' $T/fd.txt; then echo "ok     FreeDOS mit RDCD.COM laeuft durch (oeffnet dort keine FCB)"; else echo "FEHLER FreeDOS mit RDCD.COM bricht ab"; F=1; fi
[ $F = 0 ] && echo "FCBNETZ: alles ok"; exit $F
