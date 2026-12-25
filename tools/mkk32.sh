#!/bin/bash
# Baut den DOS-freien 32-Bit-Kern: out/RDKERN.SYS (docs/KERN32.md). Aufruf im Hauptordner, auch von build.sh.
set -e
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
O=obj/k32; mkdir -p $O out
nasm -f obj -o $O/entry.obj src/k32/ENTRY.ASM
F=$O/entry.obj
for c in KMAIN V86 DPMI KDRV DISK FAT GERPAR DOS XMS; do
    wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isrc/k32 -isdk -fo=$O/$c.obj src/k32/$c.C; F=$F,$O/$c.obj
done
wlink option quiet format raw bin option offset=0xC0110000 name $O/kern.bin file $F option nodefaultlibs,map=$O/kern.map,dosseg > $O/link.txt || { cat $O/link.txt; exit 1; }
grep -v W1014 $O/link.txt || true
nasm -f bin -o out/RDKERN.SYS src/k32/K16.ASM
# Kerntreiber *.K32 (sdk/RD2K32.H)
nasm -f obj -o $O/RDK0.obj src/k32/drv/RDK0.ASM
for c in ATA NE2000 USB; do
    wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$O/drv_$c.obj src/k32/drv/$c.C
    python3 tools/rdkmod.py out/$c.K32 $O/RDK0.obj,$O/drv_$c.obj
done
