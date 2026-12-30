#!/bin/bash
# Baut den DOS-freien 32-Bit-Kern: out/RDKERN.SYS (docs/KERN32.md). Aufruf im Hauptordner, auch von build.sh.
set -e
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
O=obj/k32; mkdir -p $O out
nasm -f obj -o $O/entry.obj src/k32/ENTRY.ASM
F=$O/entry.obj
for c in KMAIN V86 DPMI KDRV AUFTRAG TREIBER GERAET PRUEF BESITZ ZEIT FADEN DISK FAT FS GERPAR DOS XMS; do
    wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isrc/k32 -isdk -fo=$O/$c.obj src/k32/$c.C; F=$F,$O/$c.obj
done
wlink option quiet format raw bin option offset=0xC0110000 name $O/kern.bin file $F option nodefaultlibs,map=$O/kern.map,dosseg > $O/link.txt || { cat $O/link.txt; exit 1; }
grep -v W1014 $O/link.txt || true
nasm -f bin -o out/RDKERN.SYS src/k32/K16.ASM
python3 tools/kernkopf.py out/RDKERN.SYS
# Lader RDLADER.SYS (installiert als KERNEL.SYS): holt RDKERN.SYS, RDKERN.ALT oder FDKERN.SYS vom Startlaufwerk
nasm -f obj -o $O/ladera.obj src/k32/LADER.ASM
wcc -3 -ms -s -os -zq -zl -zls -zp1 -w4 -we -fo=$O/lader.obj src/k32/LADER.C
wlink option quiet format raw bin name out/RDLADER.SYS file $O/ladera.obj,$O/lader.obj library $WATCOM/lib286/dos/clibs.lib option nodefaultlibs,offset=0,dosseg,map=$O/lader.map > $O/link.txt || { cat $O/link.txt; exit 1; }
grep -v "W1014\|W1023" $O/link.txt || true
python3 -c "import re; e = int(re.search(r'Memory size: +([0-9a-f]+)', open('$O/lader.map').read()).group(1), 16); assert e <= 0x6000, 'RDLADER.SYS reicht in den Lesepuffer'"
python3 tools/kernkopf.py out/RDLADER.SYS
# KERNNEU.EXE: neuen Kern aufspielen, der vorige bleibt
wcc -0 -ms -os -s -zq -w4 -we -bt=dos -fo=$O/kernneu.obj src/k32/KERNNEU.C
wlink option quiet system dos name out/KERNNEU.EXE file $O/kernneu.obj
# Kerntreiber *.K32 (sdk/RD2K32.H)
nasm -f obj -o $O/RDK0.obj src/k32/drv/RDK0.ASM; nasm -f obj -dZWEI -o $O/RDK2.obj src/k32/drv/RDK0.ASM   # Kopf RDK1 und RDK2
for c in ATA NE2000 EL90X USB; do
    wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$O/drv_$c.obj src/k32/drv/$c.C
    R=RDK0; [ $c = ATA ] && R=RDK2; python3 tools/rdkmod.py out/$c.K32 $O/$R.obj,$O/drv_$c.obj
done
