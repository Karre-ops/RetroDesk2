#!/bin/bash
# Installation abgebrochen (24.12.2026): Von Diskette 1 ohne XMS, "I", INSTALL mit Esc verlassen. Danach startet RD2 ueber den Rest neu
# (/W:seg). Die Werte der Einrichtung liegen nur im Speicher (INIRAM.H): Die Einrichtung darf nicht noch einmal erscheinen, und auf der
# Diskette darf keine RD2.INI entstehen.
export LC_ALL=C; cd "$(dirname "$0")/.."; F=0; T=obj/abbr; mkdir -p $T; export MTOOLS_SKIP_CHECK=1 QMON=/tmp/qmon_abbr.sock
[ -f out/set/RD2_1.IMG ] || bash tools/mkset.sh >/dev/null || exit 1
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
I=$T/a.img; S=$T/com.txt; rm -f $QMON; : > $S; cp out/set/RD2_1.IMG $I
timeout 300 qemu-system-i386 -cpu 486 -m 1 -display none -no-reboot -drive file=$I,format=raw,if=floppy,index=0 -boot a -serial file:$S -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & P=$!
Q() { timeout 10 python3 -I test/qemu/qmon.py "$@" >/dev/null 2>&1; }
txt() { timeout 10 python3 -I test/qemu/qmon.py text 2>/dev/null; }
n() { tr -d '\r' < $S 2>/dev/null | grep -ac "$1"; }
W() { for i in $(seq ${3:-90}); do [ "$(n "$1")" -ge $2 ] && return 0; sleep 1; done; return 1; }
WT() { for i in $(seq ${2:-90}); do txt | grep -q "$1" && return 0; sleep 1; done; return 1; }
pr "Einrichtung erscheint" "WT 'Erster Start'"; sleep 1; Q "sendkey i"
pr "Installation offen" "W 'INSTALL: Start' 1"; sleep 4; Q "sendkey esc"; sleep 6; Q "screendump $T/1.ppm"
pr "abgebrochen, RD2 laeuft weiter" "[ $(n 'Task beendet: 0x00020000') -ge 1 ]"
Q "sendkey alt-spc" sleep1 "sendkey b" sleep1.5 "sendkey ret"
pr "RD2 beendet" "WT 'Taste: neu starten' 30"; Q "sendkey ret"
pr "Neustart ohne zweite Einrichtung" "W 'SHELL: bereit' 2 40"; sleep 2; Q "screendump $T/2.ppm"
Q quit; wait $P 2>/dev/null
pr "keine RD2.INI auf der Diskette" "! mdir -b -i $I ::/RD2/RD2.INI >/dev/null 2>&1"
mdir -b -s -i out/set/RD2_1.IMG ::/ | sort > $T/vor.txt; mdir -b -s -i $I ::/ | sort > $T/nach.txt
pr "neu ist hoechstens RD2.STA" "[ -z \"\$(comm -13 $T/vor.txt $T/nach.txt | grep -v 'RD2.STA')\" ]"
[ $F = 0 ] && echo "abbruch: alles ok"; exit $F
