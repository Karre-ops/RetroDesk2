#!/bin/bash
# BEDARF XMS bei 32-Bit-Programmen (28.12.2026): der DPMI-Host nimmt das XMS an sich, sobald das erste 32-Bit-Programm laeuft. SYSTEST X
# prueft davor, waehrend GROSS32 laeuft bzw. lief und nach dem zweiten Start: XG (32 Bit, XMS 6000) passt immer, XZ (32 Bit, XMS 60000)
# nie, X16 (16 Bit, XMS 60000) nie. QEMU 486 mit 16 MB. OHNE=1: ohne DPMI-Host fehlt XMS auch XG.
cd "$(dirname "$0")/.."; F=0; D=obj/bedarfxms; rm -rf $D; mkdir -p $D
IMG=$D/a.img; SER=$D/com1.txt
pruef() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
# BEDARF eines fertigen Programms aendern: Verzeichnis der Ressourcen im RD2-Block, Feld kb_xms
python3 - $D <<'P' || { echo "FEHLER BEDARF setzen"; exit 1; }
import struct, sys
d = sys.argv[1]
def setzen(q, z, kb):
    b = bytearray(open(q, 'rb').read()); assert b[-16:-12] == b'RD2!'
    o = struct.unpack_from('<I', b, len(b) - 12)[0]; nres, oexp, ores = struct.unpack_from('<3H', b, o + 32); n = 0
    for k in range(nres):
        typ, nr, lang, fl, off, l = struct.unpack_from('<4H2I', b, o + ores + 16 * k)
        if typ == 10: struct.pack_into('<H', b, o + off + 10, kb); n += 1
    assert n == 1, q; open(z, 'wb').write(b)
setzen('out/GROSS32.EXE', d + '/XG.EXE', 6000); setzen('out/GROSS32.EXE', d + '/XZ.EXE', 60000)
P
printf 'BEDARF CPU 386 XMS 60000\n' > $D/x16.rc; cp out/LEER.EXE $D/X16.EXE
python3 tools/rdrc.py $D/x16.rc $D/x16.res >/dev/null && python3 tools/rd2link.py $D/X16.EXE X16 --res $D/x16.res >/dev/null || { echo "FEHLER X16"; exit 1; }
H='A:\\RD2\\CWSDPMI.EXE -p -s-\r\n'; [ -z "$OHNE" ] || H=
printf "@echo off\r\n${H}A:\\\\RD2\\\\RD2.EXE /VGA /NOMAUS A:\\\\RD2\\\\SYSTEST.EXE X\r\nA:\\\\FDAPM.COM POWEROFF\r\n" > $D/ae.txt
FMT=1440 bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
mcopy -o -i $IMG out/SYSTEST.EXE out/RD32.MOD out/CWSDPMI.EXE $D/XG.EXE $D/XZ.EXE $D/X16.EXE ::/RD2/ || { echo "FEHLER: Diskette"; exit 1; }
timeout 100 qemu-system-i386 -cpu 486 -m 16 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor none >/dev/null 2>&1 & QP=$!
for i in $(seq 450); do grep -aq 'SYSTEST: Ende' $SER 2>/dev/null && break; kill -0 $QP 2>/dev/null || break; sleep 0.2; done; sleep 2; kill $QP 2>/dev/null; wait $QP 2>/dev/null
tr -d '\r' < $SER > $D/log.txt
w() { grep -a -A12 "RD2.$1.EXE\$" $D/log.txt | awk -v n="$1" '$0 ~ "RD2.X[GZ1]6?.EXE$" { a = ($0 ~ n ".EXE$") } a && /SYSTEST: Bedarf/ { print substr($NF, 3); a = 0 }' | tr '\n' ' '; }
echo "       XG $(w XG)| XZ $(w XZ)| X16 $(w X16)"
if [ -n "$OHNE" ]; then pruef "ohne DPMI-Host: 32-Bit-Programm bleibt abgelehnt" "[ \"$(w XG)\" = '00000010 00000010 00000010 ' ]"; exit $F; fi
pruef "32-Bit-Programm mit XMS 6000: passt vor, nach dem ersten und nach dem zweiten Start" "[ \"$(w XG)\" = '00000000 00000000 00000000 ' ]"
pruef "32-Bit-Programm mit XMS 60000: abgelehnt" "[ \"$(w XZ)\" = '00000010 00000010 00000010 ' ]"
pruef "16-Bit-Programm: nur echtes XMS zaehlt" "[ \"$(w X16)\" = '00000010 00000010 00000010 ' ]"
pruef "GROSS32 lief zweimal durch" "[ \$(grep -ac 'GROSS32: Ende' $D/log.txt) = 2 ]"
[ $F = 0 ] && echo "bedarfxms: alles ok"; exit $F
