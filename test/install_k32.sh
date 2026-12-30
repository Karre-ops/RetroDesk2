#!/bin/bash
# Grafische Installation von einer Startdiskette mit dem DOS-freien Kern auf eine leere FAT16-Platte (29.12.2026): KERNEL.SYS ist dort nur
# der Lader, RDKERN.SYS muss mit auf C:, und der FAT16-Kern aus RD2\K16 darf nicht gewinnen. Danach Start von C: bis zur Oberflaeche.
# FAT32 mit Formatieren: KERN32=1 test/install32.sh. Einrichtung im Textmodus: KERN32=1 test/kette.sh.
cd "$(dirname "$0")/.."
F=0; S=/tmp/qmon_ik32.$$; SER=obj/com1_ik32.txt; export QMON=$S; V=out/verteilung/2_386_144MB; unset KERN32
Q() { timeout 10 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
T() { timeout 10 python3 test/qemu/qmon.py text 2>/dev/null; }
waitscr() { for i in $(seq ${2:-30}); do T | grep -q "$1" && return 0; sleep 1; done; return 1; }
waitser() { for i in $(seq ${3:-60}); do [ "$(tr -d '\r' < $SER | grep -ac "$1")" -ge "${2:-1}" ] && return 0; sleep 1; done; return 1; }
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
. test/gemein.inc; frisch verteilung
cp $V/RD2_386A.IMG obj/ik32_a.img; cp $V/RD2_386B.IMG obj/ik32_b.img
auf() { mcopy -n -o -i "$1" ::/$2 obj/ik32_k.sys 2>/dev/null && cmp -s obj/ik32_k.sys $3; }; FD=src/disk/fdkern/F32/KERNEL.SYS   # die Disketten, wie sie verteilt werden (30.12.2026)
ok "Diskette A: Lader, RDKERN.SYS, FreeDOS als FDKERN.SYS" 'auf obj/ik32_a.img KERNEL.SYS out/RDLADER.SYS && auf obj/ik32_a.img RDKERN.SYS out/RDKERN.SYS && auf obj/ik32_a.img FDKERN.SYS $FD'
md5sum obj/ik32_[ab].img > obj/ik32_md5.txt
HD=obj/ik32_hd.img; P=$HD@@32256; bash tools/mkhd.sh $HD >/dev/null; dd if=test/daten/mbr_rdfdisk.bin of=$HD conv=notrunc 2>/dev/null
rm -f $SER; touch $SER
timeout 400 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=obj/ik32_a.img,format=raw,if=floppy,index=0 \
  -drive file=$HD,format=raw,if=ide,index=0 -boot a -serial file:$SER -monitor unix:$S,server,nowait >/dev/null 2>&1 & QP=$!
ok "Einrichtung erscheint" 'waitscr "Erster Start" 90'; sleep 1; Q "sendkey i"
ok "Installation offen" 'waitser "INSTALL: Start" 1 90'; sleep 6; Q "sendkey ret"
ok "Diskette B verlangt" 'waitser "Diskette B (RD2" 1 200'; Q "change floppy0 obj/ik32_b.img"; sleep 2; Q "sendkey ret"
for i in $(seq 200); do waitser "INSTALL: RDSYS" 1 1 && break; waitser "startf" 1 1 && Q "sendkey ret"; done
ok "RDSYS laeuft" 'waitser "INSTALL: RDSYS" 1 1'
ok "Schlussmeldung" 'waitser "ist installiert" 1 120'
ok "Kopieren ohne Fehler" 'grep -aq "INSTALL: Fehler 0x00000000" $SER'
sleep 2; Q quit; wait $QP 2>/dev/null
hol() { mcopy -n -o -i $P ::/$1 obj/ik32_k.sys 2>/dev/null && cmp -s obj/ik32_k.sys $2; }
ok "C:\\KERNEL.SYS ist der Lader, C:\\RDKERN.SYS der Kern" 'hol KERNEL.SYS out/RDLADER.SYS && hol RDKERN.SYS out/RDKERN.SYS'
ok "C:\\FDKERN.SYS ist der FreeDOS-Kern" 'hol FDKERN.SYS $FD'
ok "Kerntreiber und TREIBER.KLS in RD2\\TREIBER, KERNNEU.EXE in RD2\\PROG" 'm=; for x in ATA.K32 NE2000.K32 EL90X.K32 USB.K32; do hol RD2/TREIBER/$x out/$x || m=1; done; [ -z "$m" ] && hol RD2/TREIBER/TREIBER.KLS out/TREIBER.KLS && hol RD2/PROG/KERNNEU.EXE out/KERNNEU.EXE'
ok "keine TREIBER.LST in RD2\\TREIBER (dort liessen sich sonst keine Treiber entfernen)" '! mdir -b -i $P ::/RD2/TREIBER/TREIBER.LST >/dev/null 2>&1'
ok "nichts auf die Disketten geschrieben" 'md5sum -c --quiet obj/ik32_md5.txt >/dev/null 2>&1'
rm -f $S; mtype -i $P ::/CONFIG.SYS > obj/ik32_cs.sys; printf 'RDKERN=COM1\r\nSET RDLOG=COM1\r\n' >> obj/ik32_cs.sys; mcopy -o -i $P obj/ik32_cs.sys ::/CONFIG.SYS
timeout 100 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$HD,format=raw,if=ide,index=0 -boot c -serial file:$SER.c -monitor unix:$S,server,nowait >/dev/null 2>&1 & QP=$!
ok "startet von C: mit dem DOS-freien Kern bis zur Oberflaeche" 'for i in $(seq 70); do sleep 1; grep -aq "SHELL: bereit" $SER.c && grep -aq "K32: Lader: RDKERN.SYS" $SER.c && break; done; [ $i -lt 70 ]'
Q quit; wait $QP 2>/dev/null
[ $F = 0 ] && echo "install_k32.sh: alles ok" || echo "install_k32.sh: FEHLER"
exit $F
