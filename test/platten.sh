#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): vier IDE-Platten verschiedener Einteilung. INT 13h AH=08h muss je Platte ihre eigene melden, und Schreiben mit
# CHS 1/0/1 den Sektor Koepfe x Sektoren treffen. Faelle: ata (ATA.K32 fuehrt alle vier), bios, gleich (Platte 3 und 4 nicht unterscheidbar:
# sie bleiben beim BIOS), alt (Treiber mit der kuerzeren KPLATTE ohne leeren). KOUT=ORDNER prueft einen anderen RDKERN.SYS samt ATA.K32.
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow} KERN32=1; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
K=${KOUT:-out}; T=$PWD/obj/platten; mkdir -p "$T"; F=0
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/TSRPROBE.OBJ -fe=$T/TSRPROBE.EXE test/k32/TSRPROBE.C || exit 1
# Treiber nach dem alten Vertrag: dieselbe Quelle, KPLATTE um leeren gekuerzt
mkdir -p $T/sdk; sed '/int (__cdecl \*leeren)(void \*g);  .*Schreibcache der Platte/d' sdk/RD2K32.H > $T/sdk/RD2K32.H; sed 's/ p\.leeren = leeren;//' src/k32/drv/ATA.C > $T/ATA.C
nasm -f obj -o $T/RDK0.obj src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -we -i$T/sdk -fo=$T/ATA.obj $T/ATA.C && python3 tools/rdkmod.py $T/ATA_ALT.K32 $T/RDK0.obj,$T/ATA.obj >/dev/null || exit 1
fall() {   # Name Treiber Zylinder,Koepfe,Sektoren je Platte
  local n=$1 trb=$2 D=$T/$1 i=0 a=() P= S g; shift 2; mkdir -p $D; rm -f "$D/com1.txt"
  for g in "$@"; do IFS=, read -r z k s <<< "$g"
    python3 -c "
import sys; g = '$n' == 'gleich' and $i > 1; h = open('$D/$i.img', 'wb'); h.write((b'' if g else b'PLATTE NR $i').ljust(510, b'\0') + b'\x55\xaa'); h.truncate($z * $k * $s * 512)"
    a+=(-drive file=$D/$i.img,format=raw,if=none,id=p$i -device ide-hd,drive=p$i,bus=ide.$((i/2)),unit=$((i%2)),cyls=$z,heads=$k,secs=$s); P="$P $k $s"; i=$((i+1)); done
  printf '@echo off\nA:\\TSRPROBE.EXE P%s\nA:\\FDAPM.COM POWEROFF\n' "$P" > $D/ae.txt
  S='SHELL=A:\COMMAND.COM A:\ /E:512 /P'; [ -n "$trb" ] && S=$'DEVICE=A:\\ATA.K32\r\n'"$S"
  SHELLZEILE="$S" NUR="RD2.EXE" FMT=720 bash tools/mkdisk.sh $D/boot.img $D/ae.txt >/dev/null || return 1
  mcopy -o -i $D/boot.img $T/TSRPROBE.EXE $K/ATA.K32 ::/; [ -z "$trb" ] || mcopy -o -i $D/boot.img $trb ::/ATA.K32; mcopy -o -i $D/boot.img $K/RDKERN.SYS ::/KERNEL.SYS
  timeout 60 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$D/boot.img,format=raw,if=floppy,index=0 "${a[@]}" -boot a -serial file:$D/com1.txt >/dev/null 2>$D/qemu.log
  S=$(tr -d '\r' < $D/com1.txt); grep -aE "^(ok|FEHLER)" <<< "$S" | sed "s/^\(ok    \|FEHLER\) /\1 $n: /"; grep -aq "^FEHLER" <<< "$S" && F=1
  ok "$n: Programm bis zum Ende, Protokoll des Kerns da, kein Halt, kein Absturz" 'grep -aq "PROBE ENDE" <<< "$S" && grep -aq "^K32: RD2-Kern, Start" <<< "$S" && ! grep -aq "K32: HALT\|K32: ABSTURZ" <<< "$S"'
  case $n in ata|alt) ok "$n: ATA.K32 fuehrt alle vier" '[ "$(grep -ac "^K32: Platte 8[0-3] laeuft ueber ATA" <<< "$S")" = 4 ]';;
    gleich) ok "$n: zwei Platten beim Treiber, zwei beim BIOS" '[ "$(grep -ac "^K32: Platte 8[01] laeuft ueber ATA" <<< "$S")" = 2 ] && [ "$(grep -ac "nicht eindeutig" <<< "$S")" -ge 1 ]';; esac
  i=0; for g in "$@"; do IFS=, read -r z k s <<< "$g"
    ok "$n: Platte $((i+1)): geschrieben auf Sektor $((k*s))" '[ "$(dd if=$D/$i.img bs=512 skip=$((k*s)) count=1 status=none | head -c 7)" = "PLATTE$((i+1))" ] && [ "$(grep -abo "PLATTE[1-4]" $D/$i.img | wc -l)" = 1 ]'; i=$((i+1)); done
  return $F
}
G="100,16,63 200,8,32 300,4,17 400,2,26"
( fall ata $K/ATA.K32 $G; fall gleich $K/ATA.K32 100,16,63 200,8,32 300,4,17 300,4,17 ) > $T/l1.txt 2>&1 & A=$!
( fall bios "" $G; fall alt $T/ATA_ALT.K32 $G ) > $T/l2.txt 2>&1; wait $A; cat $T/l1.txt $T/l2.txt
[ "$(grep -c "PROBE\|bis zum Ende" $T/l1.txt $T/l2.txt | cut -d: -f2 | paste -sd+ | bc)" = 4 ] || F=1; grep -q "^FEHLER" $T/l1.txt $T/l2.txt && F=1; [ $F = 0 ] && echo "platten: alles ok"; exit $F
