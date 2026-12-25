#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): residente Programme, die INT 13h aus INT 1Ah und INT 8 rufen, waehrend der Kern im Dateisystem oder im BIOS
# steckt (test/k32/TSR13.ASM, TSRPROBE.C). C: einmal ueber ATA.K32, einmal ueber das BIOS; Vergleich der Dateien und fsck.fat am Host.
# KOUT=ORDNER prueft einen anderen RDKERN.SYS samt ATA.K32.
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow} KERN32=1; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
K=${KOUT:-out}; T=$PWD/obj/tsr13; mkdir -p "$T"; F=0
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
nasm -f bin -o $T/TSR13.COM test/k32/TSR13.ASM && wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/TSRPROBE.OBJ -fe=$T/TSRPROBE.EXE test/k32/TSRPROBE.C || exit 1
python3 -c "
import random; r = random.Random(3); open('$T/g1','wb').write(r.randbytes(200000)); open('$T/g2','wb').write(r.randbytes(150000)); open('$T/klein','wb').write(b'A'*512); open('$T/anhang','wb').write(b'a'*1000)"
lauf() {   # $1 ata oder bios
  local D=$T/$1 HD=$T/$1/hd.img P; mkdir -p $D; rm -f "$D/com1.txt"
  python3 - $HD <<'P'
import sys, struct
d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, 6, 15, 63, 40]) + struct.pack('<II', 63, 40257); d[510:512] = b'\x55\xAA'; h = open(sys.argv[1], 'wb'); h.write(d); h.truncate(40320 * 512)
P
  P=$HD@@32256; mformat -i $P -T 40257 -h 16 -s 63 -H 63 -c 2 -v TSR ::; mcopy -i $P $T/klein ::/KLEIN.DAT; mcopy -i $P $T/anhang ::/ANHANG.DAT
  C=$(mshowfat -i $P ::/KLEIN.DAT | grep -o '<[0-9]*' | tr -d '<'); S=$(python3 -c "
import struct; b = open('$HD','rb').read()[32256:32768]; w = lambda x: struct.unpack_from('<H', b, x)[0]; print(63 + w(14) + b[16]*w(22) + w(17)//16 + ($C-2)*b[13])")
  printf '@echo off\nA:\\TSR13.COM\nA:\\TSRPROBE.EXE T %s\nA:\\FDAPM.COM POWEROFF\n' $S > $D/ae.txt
  Z='SHELL=A:\COMMAND.COM A:\ /E:512 /P'; [ $1 = ata ] && Z=$'DEVICE=A:\\ATA.K32\r\n'"$Z"
  SHELLZEILE="$Z" NUR="RD2.EXE" FMT=1440 bash tools/mkdisk.sh $D/boot.img $D/ae.txt >/dev/null || return 1
  mcopy -o -i $D/boot.img $T/TSR13.COM $T/TSRPROBE.EXE $K/ATA.K32 ::/; mcopy -o -i $D/boot.img $K/RDKERN.SYS ::/KERNEL.SYS; mcopy -i $D/boot.img $T/g1 ::/GROSS1.DAT; mcopy -i $D/boot.img $T/g2 ::/GROSS2.DAT
  timeout 100 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$D/boot.img,format=raw,if=floppy,index=0 -drive file=$HD,format=raw,if=ide,index=0 -boot a -serial file:$D/com1.txt >/dev/null 2>&1
  local A; A=$(tr -d '\r' < $D/com1.txt); grep -aE "^(ok|FEHLER|info)" <<< "$A" | sed "s/^\(ok    \|FEHLER\|info  \) /\1 $1: /"
  ok "$1: Programm bis zum Ende, Protokoll des Kerns da, kein Halt, kein Absturz" 'grep -aq "PROBE ENDE" <<< "$A" && grep -aq "^K32: RD2-Kern, Start" <<< "$A" && ! grep -aq "K32: HALT\|K32: ABSTURZ" <<< "$A"'; [ $1 = ata ] && ok "$1: Treiber bedient die Platte" 'grep -aq "laeuft ueber ATA" <<< "$A"'
  G() { mtype -i "$1" "::$2" 2>/dev/null; }
  ok "$1: Kopien am Host gleich" 'G $P /KOPIE.DAT | cmp -s - $T/g2 && G $P /ORDNER/DRITTE.DAT | cmp -s - $T/g2 && G $D/boot.img /ZURUECK.DAT | cmp -s - $T/g2'
  ok "$1: Laengen am Host" '[ "$(G $P /ANHANG.DAT | wc -c) $(G $P /NEU.DAT | wc -c) $(G $P /ORDNER/X.DAT | wc -c)" = "1500 700 900" ]'
  dd if=$HD of=$D/fs.img bs=32256 skip=1 status=none; fsck.fat -n $D/fs.img > $D/fsck 2>&1; R=$?; ok "$1: fsck.fat C:" '[ $R = 0 ]'; [ $R = 0 ] || sed 's/^/info   /' $D/fsck
  fsck.fat -n $D/boot.img > $D/fsck 2>&1; R=$?; ok "$1: fsck.fat Diskette" '[ $R = 0 ]'; rm -f "$D/fs.img"
  [ $F = 0 ]
}
lauf ata > $T/ata.txt 2>&1 & A=$!; lauf bios > $T/bios.txt 2>&1; F=$?; wait $A || F=1; cat $T/ata.txt $T/bios.txt
grep -q "^FEHLER" $T/ata.txt $T/bios.txt && F=1; [ $F = 0 ] && echo "tsr13: alles ok"; exit $F
