#!/bin/bash
# DOS-freier Kern, Sperre im Dateisystem (docs/KERN32.md, A4b2): ein residentes Programm ruft aus INT 8 INT 21h mit Dateien, ohne auf InDOS zu achten, waehrend
# vorn kopiert, umbenannt und geloescht wird (test/k32/TSR21.ASM, TSRFS.C). C: einmal ueber ATA.K32, einmal ueber das BIOS; dann fsck.fat und Vergleich am Host.
# KOUT=ORDNER prueft einen anderen RDKERN.SYS samt ATA.K32.
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow} KERN32=1; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
K=${KOUT:-out}; T=$PWD/obj/tsr21; mkdir -p "$T"; F=0
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
nasm -f bin -o $T/TSR21.COM test/k32/TSR21.ASM && wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/TSRFS.OBJ -fe=$T/TSRFS.EXE test/k32/TSRFS.C || exit 1
python3 -c "import random; open('$T/q','wb').write(random.Random(5).randbytes(90000))"
lauf() {   # $1 ata oder bios
  local D=$T/$1 HD=$T/$1/hd.img P A; mkdir -p $D; rm -f "$D/com1.txt"
  python3 - $HD <<'P'
import sys, struct
d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, 6, 15, 63, 40]) + struct.pack('<II', 63, 40257); d[510:512] = b'\x55\xAA'; h = open(sys.argv[1], 'wb'); h.write(d); h.truncate(40320 * 512)
P
  P=$HD@@32256; mformat -i $P -T 40257 -h 16 -s 63 -H 63 -c 4 -v TSR ::
  printf '@echo off\nA:\\TSR21.COM\nA:\\TSRFS.EXE\nA:\\FDAPM.COM POWEROFF\n' > $D/ae.txt
  Z='SHELL=A:\COMMAND.COM A:\ /E:512 /P'; [ $1 = ata ] && Z=$'DEVICE=A:\\ATA.K32\r\n'"$Z"
  SHELLZEILE="$Z" NUR="RD2.EXE" FMT=1440 bash tools/mkdisk.sh $D/boot.img $D/ae.txt >/dev/null || return 1
  mcopy -o -i $D/boot.img $T/TSR21.COM $T/TSRFS.EXE $K/ATA.K32 ::/; bash tools/kernauf.sh $D/boot.img $K/RDKERN.SYS; mcopy -i $D/boot.img $T/q ::/Q.DAT
  timeout ${ZEIT:-150} qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$D/boot.img,format=raw,if=floppy,index=0 -drive file=$HD,format=raw,if=ide,index=0 -boot a -serial file:$D/com1.txt >/dev/null 2>&1
  A=$(tr -d '\r' < $D/com1.txt); grep -aE "^(ok|FEHLER|info)" <<< "$A" | sed "s/^\(ok    \|FEHLER\|info  \) /\1 $1: /"
  ok "$1: Programm bis zum Ende, kein Halt, kein Absturz" 'grep -aq "PROBE ENDE" <<< "$A" && grep -aq "^K32: RD2-Kern, Start" <<< "$A" && ! grep -aq "K32: HALT\|K32: ABSTURZ" <<< "$A"'
  ok "$1: mitten in Zugriffen wurde abgewiesen" '! grep -aq "PROBE ENDE 0$" <<< "$A"'; [ $1 = ata ] && ok "$1: Treiber bedient die Platte" 'grep -aq "laeuft ueber ATA" <<< "$A"'
  for i in $(seq 0 11); do ok "$1: Kopie $i am Host gleich" 'mtype -i $P ::/ORD/KOPIE$i.DAT 2>/dev/null | cmp -s - $T/q'; done
  ok "$1: 60 umbenannte Dateien, keine uebrig" '[ "$(mdir -b -i $P ::/ORD | grep -c TXT) $(mdir -b -i $P ::/ORD | grep -c TMP)" = "60 0" ]'
  dd if=$HD of=$D/teil.img bs=512 skip=63 status=none; ok "$1: fsck.fat sauber" 'fsck.fat -n $D/teil.img > $D/fsck.txt 2>&1'; grep -v "^fsck\|files,\|Leaving" $D/fsck.txt | head -5 | sed 's/^/info   /'
}
lauf ata > $T/ata.log 2>&1 & lauf bios > $T/bios.log 2>&1; wait; cat $T/ata.log $T/bios.log; grep -q "^FEHLER" $T/ata.log $T/bios.log && F=1; [ $F = 0 ] && echo "tsr21: alles ok"; exit $F
