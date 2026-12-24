#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): Faelle, in denen Daten verloren gehen koennten. test/dos/VERLUST.C laeuft unter QEMU, das Skript tauscht
# dazwischen Disketten; danach vergleicht der Host die Abbilder und fsck.fat prueft jedes Dateisystem.
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow} KERN32=${KERN32:-1}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
T=$PWD/obj/verlust; mkdir -p "$T"; SER=$T/com1.txt; export QMON=$T/qmon.sock; F=0
rm -f "${T:?}/com1.txt" "${T:?}/qmon.sock"
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
wcl -q -bt=dos -ms -os -w3 -fo=$T/VERLUST.OBJ -fe=$T/VERLUST.EXE test/dos/VERLUST.C || exit 1
python3 - $T/hd.img <<'P'
import sys, struct
d = bytearray(512)
for i, (a, n) in enumerate([(63, 40000), (40320, 40000)]): d[446 + i * 16:462 + i * 16] = bytes([0x80 if i == 0 else 0, 1, 1, 0, 6, 15, 63, 40]) + struct.pack('<II', a, n)
d[510:512] = b'\x55\xAA'; h = open(sys.argv[1], 'wb'); h.write(d); h.truncate(81648 * 512)
P
mformat -i $T/hd.img@@32256 -T 40000 -h 16 -s 63 -H 63 -c 2 -v EINS ::; mformat -i $T/hd.img@@20643840 -T 40000 -h 16 -s 63 -H 40320 -c 2 -v ZWEI ::
for i in 1 2 3 4 5; do truncate -s 0 $T/d$i.img; mformat -C -f 1440 -v DISK$i -i $T/d$i.img ::; done
printf 'VIER\r\n' > $T/vier.txt; mcopy -i $T/d4.img $T/vier.txt ::/VIER.TXT; cp $T/d2.img $T/d2.vor; cp $T/d4.img $T/d4.vor
dd if=$T/hd.img of=$T/teil2.vor bs=512 skip=40063 status=none
printf '@echo off\nA:\\VERLUST.EXE\n' > $T/ae.txt
NUR="RD2.EXE" FMT=1440 bash tools/mkdisk.sh $T/boot.img $T/ae.txt >/dev/null || exit 1; mcopy -o -i $T/boot.img $T/VERLUST.EXE ::/
timeout 150 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$T/boot.img,format=raw,if=floppy,index=0 \
  -drive file=$T/hd.img,format=raw,if=ide,index=0 -boot a -serial file:$SER -monitor unix:$QMON,server,nowait >/dev/null 2>&1 &
QP=$!; n=0
Q() { timeout 20 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
D() { Q "change floppy0 $T/$1.img raw $2"; }
for i in $(seq 500); do
  kill -0 $QP 2>/dev/null || break; grep -aq "VERLUST ENDE" $SER 2>/dev/null && break
  z=$(tr -d '\r' < $SER 2>/dev/null | grep -a "^HOST: " | sed -n "$((n+1))p")
  if [ -n "$z" ]; then
    n=$((n+1)); sleep 1.2                         # der Kern fragt die Wechselleitung hoechstens einmal je Sekunde
    case "${z#HOST: }" in
      D2) D d2 read-only;; D3) D d3 read-write;; D3W) Q "eject -f floppy0" sleep1; D d3;; LEER) Q "eject -f floppy0";; KLAPPE) D d5;; *) z=${z#HOST: }; D d${z#D};;
    esac; Q "sendkey spc"
  fi; sleep 0.2
done
sleep 0.5; Q quit; wait $QP 2>/dev/null
tr -d '\r' < $SER | grep -aE "^(ok|FEHLER)"; tr -d '\r' < $SER | grep -aqE "^FEHLER" && F=1
ok "Programm bis zum Ende gelaufen" 'grep -aq "VERLUST ENDE" $SER'
ok "schreibgeschuetzte Diskette unveraendert" 'cmp -s $T/d2.img $T/d2.vor'; ok "falsche Diskette unveraendert" 'cmp -s $T/d4.img $T/d4.vor'
ok "zweite Partition unveraendert" 'dd if=$T/hd.img bs=512 skip=40063 status=none | cmp -s - $T/teil2.vor'
ok "GESCH nicht auf der naechsten Diskette" '! mdir -b -i $T/d3.img ::/ | grep -q GESCH'
dd if=$T/hd.img of=$T/hd1.img bs=512 skip=63 count=40000 status=none
for i in d1 d3 d5 hd1; do fsck.fat -n $T/$i.img > $T/$i.fsck 2>&1; R=$?; ok "fsck.fat $i" '[ $R = 0 ]'; [ $R = 0 ] || sed 's/^/info   /' $T/$i.fsck; done
exit $F
