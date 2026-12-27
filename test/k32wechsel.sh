#!/bin/bash
# DOS-freier Kern (docs/KERN32.md), Schnittstelle 1.1: Wechsellaufwerk eines Kerntreibers, luft(), INT 2Fh, DEVICE=RDUSB.SYS. Der Testtreiber
# test/k32/TESTW.C tauscht seine Datentraeger auf Befehl von test/k32/WECHSEL.C; danach prueft der Host Inhalt und Dateisystem jedes Abbilds.
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow} KERN32=${KERN32:-1}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
T=$PWD/obj/k32wechsel; mkdir -p "$T" obj/k32; SER=$T/com1.txt; F=0; rm -f "${T:?}/com1.txt"
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
nasm -f obj -o $T/RDK0.obj src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$T/TESTW.obj test/k32/TESTW.C || exit 1
python3 tools/rdkmod.py $T/TESTW.K32 $T/RDK0.obj,$T/TESTW.obj >/dev/null || exit 1
wcl -q -bt=dos -ms -os -w3 -fo=$T/WECHSEL.OBJ -fe=$T/WECHSEL.EXE test/k32/WECHSEL.C || exit 1
# Datentraeger: Nr Sektoren Art Anfang Typ (Art: p Partition, b ebenso, aber mit einer Kopie des BPB im ersten Sektor, l logische Partition, s ohne Einteilung, - leer)
LISTE="0:40320:p:63:06: 1:2880:s:0:0: 2:80000:p:2048:0C:-F 3:32768:s:0:0: 4:8064:p:63:01: 5:80000:s:0:0:-F 6:48384:l:126:06: 7:4096:-:0:0: 8:40320:p:63:06: 9:20160:b:63:04:"
python3 - $T $LISTE <<'P'
import sys, struct
T = sys.argv[1]; h = open(T + '/medien.img', 'wb'); h.truncate((2048 + 81920 * 10) * 512); gr = [0] * 128
def tab(typ, a, n): d = bytearray(512); d[446:462] = bytes([0, 1, 1, 0, typ, 15, 63, 40]) + struct.pack('<II', a, n); d[510:512] = b'\x55\xAA'; return d
for z in sys.argv[2:]:
    nr, n, art, a, typ, _ = z.split(':'); nr, n, a = int(nr), int(n), int(a); gr[nr] = n
    f = open(f'{T}/m{nr}.img', 'wb'); f.truncate(n * 512)
    if art in 'pb': f.write(tab(int(typ, 16), a, n - a))
    if art == 'l': f.write(tab(5, 63, n - 63)); f.seek(63 * 512); f.write(tab(int(typ, 16), a - 63, n - a))
    f.close()
h.seek(512); h.write(struct.pack('<128I', *gr)); h.close()
P
for z in $LISTE; do IFS=: read -r nr n art a typ opt <<< "$z"; [ $art = - ] && continue
  mformat -i $T/m$nr.img@@$((a*512)) $opt $([ -n "$opt" ] && echo "-c 1") -T $((n-a)) -h 16 -s 63 -H $a -v MEDIUM$nr :: || exit 1
  printf 'MEDIUM %s' $nr > $T/hallo.txt; mcopy -i $T/m$nr.img@@$((a*512)) $T/hallo.txt ::/HALLO.TXT || exit 1
  [ $art = b ] && dd if=$T/m$nr.img of=$T/m$nr.img bs=1 skip=$((a*512)) count=62 conv=notrunc status=none
done; cp $T/m8.img $T/m8.vor
for nr in 0 1 2 3 4 5 6 7 8 9; do dd if=$T/m$nr.img of=$T/medien.img bs=512 seek=$((2048+nr*81920)) conv=notrunc,sparse status=none; done
printf '@echo off\nA:\\WECHSEL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $T/ae.txt
SHELLZEILE=$'DEVICE=A:\\RDUSB.SYS\r\nDEVICE=A:\\U\\TESTW.K32 /L:F FEHLER\r\nDEVICE=A:\\U\\RDUSB.SYS /U:1 /L:F\r\nDEVICE=A:\\U\\USB.K32 /L:G\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P' \
  NUR="RD2.EXE" FMT=1440 bash tools/mkdisk.sh $T/boot.img $T/ae.txt >/dev/null || exit 1
mmd -i $T/boot.img ::/U; mcopy -i $T/boot.img $T/WECHSEL.EXE ::/; mcopy -i $T/boot.img $T/TESTW.K32 ::/U/; mcopy -i $T/boot.img $T/TESTW.K32 ::/U/USB.K32; mcopy -i $T/boot.img $T/TESTW.K32 ::/U/ZWEI.K32
timeout ${ZEIT:-150} qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$T/boot.img,format=raw,if=floppy,index=0 \
  -drive file=$T/medien.img,format=raw,if=ide,index=2 -boot a -serial file:$SER >/dev/null 2>&1
S=$(tr -d '\r' < $SER)
grep -aE "^(ok|FEHLER)" <<< "$S"; grep -aqE "^FEHLER" <<< "$S" && F=1
ok "RDUSB.SYS ohne USB.K32: Meldung, Start geht weiter" 'grep -aq "K32: A:.USB.K32: Fehler 2" <<< "$S"'
ok "RDUSB.SYS laedt USB.K32 daneben mit Parametern, nur einmal" '[ "$(grep -ac "^K32: Treiber USB.K32 /U:1 /L:F" <<< "$S")" = 1 ] && ! grep -aq "Treiber USB.K32 /L:G" <<< "$S"'
ok "gescheiterter Start: Laufwerk und INT 2Fh wieder frei" 'grep -aq "TESTW.K32 meldet Fehler 7" <<< "$S" && [ "$(grep -ac "^K32: F: Testlaufwerk" <<< "$S")" = 2 ]'
ok "Programm bis zum Ende gelaufen" 'grep -aq "DPMI ENDE" <<< "$S"'; ok "Protokoll des Kerns da, kein Halt, kein Absturz" 'grep -aq "^K32: RD2-Kern, Start" <<< "$S" && ! grep -aq "K32: ABSTURZ" <<< "$S" && ! grep -aq "K32: HALT" <<< "$S"'
python3 -c "
b=open('$T/WECHSEL.OBJ','rb'); p=bytes((i*7+(i>>8))&255 for i in range(8192)); open('$T/gross','wb').write((p*37)[:300000]); open('$T/klein','wb').write(p[:777])"
for z in $LISTE; do IFS=: read -r nr n art a typ opt <<< "$z"
  dd if=$T/medien.img of=$T/n$nr.img bs=512 skip=$((2048+nr*81920)) count=$n conv=sparse status=none; truncate -s $((n*512)) $T/n$nr.img; [ $art = - ] && { ok "Medium $nr unveraendert" 'cmp -s $T/n$nr.img $T/m$nr.img'; continue; }
  dd if=$T/n$nr.img of=$T/fs.img bs=512 skip=$a conv=sparse status=none; truncate -s $(((n-a)*512)) $T/fs.img
  fsck.fat -n $T/fs.img > $T/fsck$nr.txt 2>&1; R=$?; ok "Medium $nr: fsck.fat ohne Befund ($(fsck.fat -vn $T/fs.img 2>/dev/null | grep -o '[0-9]* bits/entry\|FATs, [0-9]* bit' | head -1))" '[ $R = 0 ]'; [ $R = 0 ] || sed 's/^/info   /' $T/fsck$nr.txt
  [ $nr = 8 ] || ok "Medium $nr: Dateien am Host gleich" 'mtype -i $T/fs.img ::/GROSS.BIN | cmp -s - $T/gross && mtype -i $T/fs.img ::/KLEIN.BIN | cmp -s - $T/klein'
done
ok "Medium 8 (falscher Datentraeger, Schreibschutz) unveraendert" 'cmp -s $T/n8.img $T/m8.vor'
[ $F = 0 ] && echo "k32wechsel: alles ok"; exit $F
