#!/bin/bash
# Installation ohne Schreiben auf Disketten: Randfaelle aus der Durchsicht vom 24.12.2026.
# A 360-KB-Diskette 1 (ohne RDFORMAT.EXE), auf der Platte liegt ein alter Merker mit RD2.INI: Die Einrichtung muss trotzdem erscheinen.
# B RD2.EXE /SETUP (wie RD2INST.BAT), Einrichtung mit Esc, HWVERW startet RD2 neu: keine zweite Einrichtung.
# D 1,44-MB-Diskette 1, Merker mit Laenge 0FFFFh (RD2.INI war zu lang fuer den Merker): Die Einrichtung muss noch einmal fragen.
# TEILE="A B C D" waehlt aus; ein Teil bricht nach dem ersten Fehlschlag ab.
# C "I" und danach RDFDISK von Diskette: kein MBR1.BAK auf der Diskette; nach dem Ende von RD2 ist die Kennung bei 0040:00F0 geloescht.
export LC_ALL=C MTOOLS_SKIP_CHECK=1; cd "$(dirname "$0")/.."; F=0; T=obj/merk; mkdir -p $T; export QMON=/tmp/qmon_merk.sock; V=out/verteilung/2_386_144MB
[ -f $V/RD2_386A.IMG ] || bash tools/mkverteil.sh >/dev/null || exit 1
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 10 python3 -I test/qemu/qmon.py "$@" >/dev/null 2>&1; }
txt() { timeout 10 python3 -I test/qemu/qmon.py text 2>/dev/null; }
n() { tr -d '\r' < $S 2>/dev/null | grep -ac "$1"; }
W() { for i in $(seq ${3:-60}); do [ "$(n "$1")" -ge $2 ] && return 0; sleep 1; done; return 1; }
WT() { for i in $(seq ${2:-60}); do txt | grep -q "$1" && return 0; sleep 1; done; return 1; }
start() { S=$T/com_$1.txt; shift; rm -f $QMON; : > $S; timeout 200 qemu-system-i386 -display none -no-reboot -boot a -serial file:$S -monitor unix:$QMON,server,nowait "$@" >/dev/null 2>&1 & P=$!; }
ende() { Q quit; wait $P 2>/dev/null; }
D="format=raw,if=floppy"; TEILE=${TEILE:-A B C D}
dran() { case " $TEILE " in *" $1 "*) return 0;; esac; return 1; }

if dran A; then
cp out/set/RD2_1.IMG $T/a.img
python3 - $T/hd.img <<'PY'
import sys, struct
d = bytearray(40*16*63*512); t = b'[System]\r\nGrafik=VGA\r\nSound=SPEAKER\r\n'
d[512:519] = b'RD2FMT1'; d[512+120:512+122] = struct.pack('<H', len(t)); d[512+122:512+122+len(t)] = t
open(sys.argv[1], 'wb').write(d)
PY
start a -cpu 486 -m 1 -drive file=$T/a.img,$D,index=0 -drive file=$T/hd.img,format=raw,if=ide,index=0
pr "A alter Merker, 360-KB-Diskette: Einrichtung erscheint" "WT 'Erster Start'"; ende
fi

teilb() {
cp $V/RD2_386A.IMG $T/a.img; cp $V/RD2_386B.IMG $T/b.img
printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nSound=SPEAKER\r\n[Hardware]\r\nQuelle=B:\\TREIBER\r\n' > $T/i.ini; mcopy -o -i $T/a.img $T/i.ini ::/RD2/RD2.INI
mtype -i $T/a.img ::/CONFIG.SYS | sed 's#^SHELL=.*#SHELL=A:\\RD2\\RD2.EXE /D /SETUP A:\\RD2\\HWVERW.EXE\r#' > $T/c.cfg; mcopy -o -i $T/a.img $T/c.cfg ::/CONFIG.SYS
start b -cpu pentium -m 16 -vga std -drive file=$T/a.img,$D,index=0 -drive file=$T/b.img,$D,index=1
pr "B /SETUP: Einrichtung beim ersten Start" "WT 'Einrichtung'"; [ $F = 0 ] || return; sleep 1; Q "sendkey esc" sleep1 "sendkey n"
pr "B Hardwareverwaltung offen" "W 'RDHW.MOD 0x' 1"; [ $F = 0 ] || return; sleep 8; Q "sendkey alt-i"; sleep 6; Q "sendkey ret"
pr "B Neustart ohne zweite Einrichtung" "W 'RDHW.MOD 0x' 2 60"
}
if dran B; then teilb; ende; fi

teilc() {
printf '@echo off\nA:\\RD2\\RD2.EXE /NOMAUS /VGA /SETUP A:\\RD2\\RDFDISK.EXE\nPAUSE\n' > $T/ae.txt
NUR="$(awk '$4=="S" && $1!="RDSYS.EXE"{print $1}' tools/budget.txt | tr '\n' ' ') RDDISK.MOD RDFDISK.EXE" FMT=720 SETUP=1 bash tools/mkdisk.sh $T/c.img $T/ae.txt >/dev/null 2>&1 || { echo "FEHLER mkdisk"; exit 1; }
python3 -c "open('$T/hd.img','wb').write(bytes(40*16*63*512))"
start c -m 1 -drive file=$T/c.img,$D,index=0 -drive file=$T/hd.img,format=raw,if=ide,index=0
WT 'Einrichtung'; sleep 1; Q "sendkey i"
pr "C RDFDISK nach I offen" "W 'RDFDISK: Liste bereit' 1 30"; [ $F = 0 ] || { ende; return; }; sleep 3; Q "sendkey alt-a"; W 'RDFDISK: Meldung 25' 1 20; sleep 1.5; Q "sendkey ret"; sleep 2; Q "sendkey ret"
W 'RDFDISK: Liste bereit' 2 30; sleep 2.5; Q "sendkey alt-s"; W 'RDFDISK: Meldung 13' 1 20; sleep 2; Q "sendkey ret"
pr "C Partition geschrieben" "W 'RDFDISK: geschrieben' 1 30"; W 'RDFDISK: Meldung 14' 1 20; sleep 2; Q "sendkey tab" sleep0.4 "sendkey ret"
pr "C RD2 beendet" "W 'Speicher vollstaendig zurueck' 1 30"; sleep 3
Q "pmemsave 0x4f0 2 \"$PWD/$T/bda.bin\""; sleep 1
pr "C Kennung bei 0040:00F0 geloescht" "[ \"\$(xxd -p $T/bda.bin)\" = 0000 ]"; ende
pr "C kein MBR1.BAK, keine RD2.INI auf der Diskette" "! mdir -b -i $T/c.img ::/RD2 | grep -q 'MBR1.BAK\|RD2.INI'"
}
F1=$F; F=0; dran C && teilc; [ $F1 = 0 ] || F=1

if dran D; then
cp $V/RD2_386A.IMG $T/d.img
python3 - $T/hdd.img <<'PY'
import sys
d = bytearray(40*16*63*512); d[512:519] = b'RD2FMT1'; d[512+120:512+122] = b'\xff\xff'
open(sys.argv[1], 'wb').write(d)
PY
start d -cpu pentium -m 16 -drive file=$T/d.img,$D,index=0 -drive file=$T/hdd.img,format=raw,if=ide,index=0
pr "D RD2.INI zu lang fuer den Merker: Einrichtung fragt noch einmal" "WT 'Erster Start'"; ende
fi
[ $F = 0 ] && echo "merker: alles ok"; exit $F
