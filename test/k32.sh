#!/bin/bash
# DOS-freier 32-Bit-Kern RDKERN.SYS (docs/KERN32.md), alles in QEMU:
#  ata16, ata32, bios16: COMMAND.COM kopiert, haengt an, benennt um und loescht auf C: (FAT16 mit ATA.K32, FAT32 mit ATA.K32, FAT16 ueber das
#                        BIOS); danach vergleicht der Host jede Datei und fsck.fat prueft das Dateisystem.
#  a20:     A20 ueber den Tastaturcontroller aus- und einschalten (D1h, DDh, DFh, FDh): Kern, Tastatur und Neustart ueber FEh gehen weiter
#  dpmi:    TAKT32.EXE ohne CWSDPMI (DPMI-Host im Kern)      klein: 2 MB Speicher: Meldung statt Absturz
#  Ohne FALL laufen alle Faelle gleichzeitig. Die uebrigen Tests laufen mit KERN32=1 (tools/mkdisk.sh) auf demselben Kern.
cd "$(dirname "$0")/.."
. test/gemein.inc; gezaehlt "$@"
ALLE="ata16 ata32 bios16 dpmi klein a20"
if [ -z "$FALL" ]; then
  for f in $ALLE; do FALL=$f bash test/k32.sh > obj/k32_$f.log 2>&1 & done; wait
  for f in $ALLE; do echo "=== $f"; grep -E "^(ok|FEHLER|info)" obj/k32_$f.log; done
  for f in $ALLE; do grep -q "^ok" obj/k32_$f.log || { echo "FEHLER $f ohne Ergebnis"; exit 1; }; grep -q "^FEHLER" obj/k32_$f.log && exit 1; done; echo "k32: alles ok"; exit 0
fi
export KERN32=1 SYSK=1; K=$FALL; IMG=obj/k32_$K.img; SER=obj/k32_${K}_com1.txt; HD=obj/k32_${K}_hd.img; AE=obj/ae_k32_$K.txt
SYS="$(awk '$4=="S"{print $1}' tools/budget.txt | grep -v "RD2SETUP\|INSTALL" | tr '\n' ' ')"
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; fi; }
starte() { rm -f $SER; timeout ${ZEIT:-100} qemu-system-i386 -cpu pentium -m ${MB:-16} -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 "$@" -boot a -serial file:$SER >/dev/null 2>&1; S=$(tr -d '\r' < $SER); }
heil() { ok "Protokoll des Kerns da, kein Halt, kein Absturz" 'grep -q "^K32: RD2-Kern, Start" <<< "$S" && ! grep -q "K32: HALT\|K32: ABSTURZ" <<< "$S"'; }
case $K in
a20)
  export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h; mkdir -p obj/k32_a20
  wcl -q -bt=dos -ms -os -3 -w3 -fo=obj/k32_a20/USBFALL.OBJ -fe=obj/k32_a20/USBFALL.EXE test/k32/USBFALL.C && python3 test/k32/fall.py obj/k32_a20 a20_1 a20_2 a20_3 a20_4 || echo "FEHLER a20";;
klein)
  echo "@echo off" > $AE; FMT=1440 NUR="$SYS" bash tools/mkdisk.sh $IMG $AE >/dev/null || exit 1; rm -f $IMG.sock
  HUELLE_MB=0 timeout 20 qemu-system-i386 -m 2 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -monitor unix:$IMG.sock,server,nowait >/dev/null 2>&1 &
  for i in $(seq 15); do sleep 1; T=$(QMON=$IMG.sock timeout 5 python3 test/qemu/qmon.py text 2>/dev/null); grep -q "RD2: RDKERN.SYS braucht" <<< "$T" && break; done
  ok "2 MB: Meldung des Kerns auf dem Bildschirm" 'grep -q "RD2: RDKERN.SYS braucht mindestens 3 MB" <<< "$T"'; grep "RD2: RDKERN.SYS braucht" <<< "$T" | sed 's/^/info   /'
  QMON=$IMG.sock timeout 5 python3 test/qemu/qmon.py quit >/dev/null 2>&1; wait;;
dpmi)
  printf '@echo off\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\TAKT32.EXE\nA:\\FDAPM.COM POWEROFF\n' > $AE
  FMT=1440 NUR="$SYS TAKT32.EXE RD32.MOD" bash tools/mkdisk.sh $IMG $AE >/dev/null || exit 1; starte
  ok "32-Bit-Programm ohne DPMI-Host von aussen" 'grep -q "TAKT32: Schleife ok" <<< "$S" && grep -q "TAKT32: Ende" <<< "$S"'
  ok "GS, ES, FS und DS bleiben ueber die Zeitscheiben erhalten" '[ $(grep -c "TAKT32: [GEFD]S falsch.*0x00000000" <<< "$S") = 4 ]'
  ok "Speicher vollstaendig zurueck" 'grep -q "RD2: Speicher vollstaendig zurueck" <<< "$S"'; heil;;
*)
  MBYTE=64; TYP=06; M=; [ $K = ata32 ] && { MBYTE=600; TYP=0C; M=-F; }
  python3 - $HD $MBYTE $TYP <<'PY'
import sys, struct
f, mb, t = sys.argv[1], int(sys.argv[2]), int(sys.argv[3], 16); z = mb * 2048 // 1008; n = z * 1008
d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, t, 15, 63 | ((z - 1) >> 8 & 3) << 6, (z - 1) & 255]) + struct.pack('<II', 63, n - 63); d[510:512] = b'\x55\xAA'
h = open(f, 'wb'); h.write(d); h.truncate(n * 512); h.close()
PY
  N=$(( MBYTE * 2048 / 1008 * 1008 - 63 )); mformat -i $HD@@32256 $M -T $N -h 16 -s 63 -H 63 -v PLATTE ::
  cat > $AE <<'AE2'
@echo off
C:
MD \KOPIE
MD \KOPIE\TIEF
COPY A:\RD2\*.* C:\KOPIE
COPY C:\KOPIE\*.* C:\KOPIE\TIEF
COPY /B A:\RD2\RD2.EXE+A:\RD2\SHELL.EXE+A:\RD2\RDGDI.MOD C:\SUMME.BIN
COPY /B C:\SUMME.BIN+C:\SUMME.BIN C:\ZWEI.BIN
COPY /B C:\ZWEI.BIN+C:\ZWEI.BIN+C:\ZWEI.BIN C:\GROSS.BIN
REN C:\ZWEI.BIN DREI.BIN
DEL C:\KOPIE\*.MOD
RD C:\KOPIE\TIEF
FOR %%F IN (1 2 3 4 5 6 7 8 9) DO ECHO Zeile %%F>> C:\ZEILEN.TXT
A:\FDAPM.COM POWEROFF
AE2
  CF='SHELL=A:\COMMAND.COM A:\ /E:512 /P'; [ $K = bios16 ] || CF=$'DEVICE=A:\\RD2\\ATA.K32\r\n'"$CF"
  SHELLZEILE="$CF" FMT=1440 NUR="$SYS ATA.K32" bash tools/mkdisk.sh $IMG $AE >/dev/null || exit 1; starte -drive file=$HD,format=raw,if=ide,index=0
  heil; G() { mtype -i $HD@@32256 "::$1" 2>/dev/null; }
  [ $K = bios16 ] || { ok "ATA.K32 bedient die Platte" 'grep -q "Platte 80 laeuft ueber ATA" <<< "$S"'; grep -a "ATA" <<< "$S" | sed 's/^/info   /'; }
  F=0; n=0; for f in $SYS; do n=$((n+1)); G /KOPIE/TIEF/$f | cmp -s - out/$f || { F=1; echo "info   $f anders"; }; done; ok "$n Dateien zweimal kopiert, Inhalt gleich" '[ $F = 0 ] && [ $n -gt 5 ]'
  cat out/RD2.EXE out/SHELL.EXE out/RDGDI.MOD > obj/k32_$K.sum
  ok "angehaengte Datei (SUMME.BIN)" 'G /SUMME.BIN | cmp -s - obj/k32_$K.sum'; for i in 1 2 3 4 5 6; do cat obj/k32_$K.sum; done > obj/k32_$K.gross
  ok "grosse Datei ($(stat -c %s obj/k32_$K.gross) Bytes)" 'G /GROSS.BIN | cmp -s - obj/k32_$K.gross'
  D=$(mdir -b -i $HD@@32256 ::/ ::/KOPIE); ok "umbenannt, Module geloescht, voller Ordner bleibt" 'grep -q DREI.BIN <<< "$D" && ! grep -q "ZWEI.BIN\|KOPIE/.*MOD" <<< "$D" && grep -q "TIEF" <<< "$D"'
  ok "neun Mal an eine Textdatei angehaengt" '[ "$(G /ZEILEN.TXT | grep -c "Zeile [1-9]")" = 9 ]'
  dd if=$HD of=$HD.fs bs=32256 skip=1 conv=sparse 2>/dev/null; fsck.fat -n $HD.fs > obj/k32_$K.fsck 2>&1; R=$?; ok "fsck.fat ohne Befund" '[ $R = 0 ]'; [ $R = 0 ] || sed 's/^/info   /' obj/k32_$K.fsck
  rm -f $HD.fs;;
esac
