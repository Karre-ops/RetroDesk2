#!/bin/bash
# DOS-freier Kern (docs/KERN32.md, Etappe A4b4): Platten, die das BIOS nicht kennt, Buchstaben, Bloecke zu 1024, 2048 und 4096 Bytes, Buchstaben von USB-Speichern. Nur QEMU.
# mehrplatten.sh [FALL...]; KOUT=ORDNER prueft einen anderen RDKERN.SYS samt *.K32
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
T=obj/mehrplatten; mkdir -p $T
nasm -f obj -dZWEI -o $T/RDK2.obj src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$T/TESTP.obj test/k32/TESTP.C && python3 tools/rdkmod.py $T/TESTP.K32 $T/RDK2.obj,$T/TESTP.obj >/dev/null || exit 1
printf 'mov ax, 0D501h\nint 2Fh\nret\n' > $T/such.asm; nasm -f bin -o $T/SUCH.COM $T/such.asm || exit 1   # USB-Suche
for a in 1 2; do for e in 0 1; do nasm -f bin -dANZ=$a -dERST=$e -o $T/rom$a$e.bin test/k32/VERSTECK.ASM || exit 1; python3 -c "
import sys; b = bytearray(open(sys.argv[1], 'rb').read()); b[-1] = -sum(b) & 255; open(sys.argv[1], 'wb').write(b)" $T/rom$a$e.bin; done; done
python3 test/mehrplatten.py "$@"; R=$?
[ $R = 0 ] && echo "mehrplatten: alles ok" || echo "mehrplatten: Fehler"; exit $R
