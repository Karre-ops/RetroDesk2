#!/bin/bash
# Umkehren mit und ohne Muster auf allen Grafiktreibern gleich (ROPTEST.EXE, 27.12.2026). QEMU, ein Start, je Grafikart ein RD2-Lauf. Rund 40 s.
# SVGA16 fehlt: QEMU nimmt im Modus 102h (16 Farben, VESA) weder Schreibzugriffe noch Punkte ueber das BIOS an. d_box ist dort dasselbe wie bei VGA16.
cd "$(dirname "$0")/.."
F=0; IMG=obj/rop.img; SER=obj/rop.txt; A="VGA CGA EGAM VGA16 EGA EGA4 VGA4 EGA200 EGA320 CGA4 MCGA VESA VESA800"
{ printf '@echo off\r\n'; for a in $A; do printf 'COPY A:\\%s.INI A:\\RD2\\RD2.INI\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\ROPTEST.EXE\r\n' $a; done; printf 'A:\\FDAPM.COM POWEROFF\r\n'; } > obj/ae_rop.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') ROPTEST.EXE" FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_rop.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
for a in $A; do printf '[System]\r\nGrafik=%s\r\n' $a > obj/rop.ini; mcopy -o -i $IMG obj/rop.ini ::/$a.INI; f=$a.DRV; [ $a = VGA ] && f=VGAM.DRV; mcopy -o -i $IMG out/$f ::/RD2/; done
rm -f $SER; timeout 150 qemu-system-i386 -m 4 -vga std -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER >/dev/null 2>&1
tr -d '\r' < $SER | grep -a '^ROPTEST' | python3 -c "
import sys
soll = dict(VGA=3, CGA=1, EGAM=8, VGA16=5, EGA=4, EGA4=9, VGA4=10, EGA200=11, EGA320=7, CGA4=16, MCGA=13, VESA=6, VESA800=14)
l = [z.split() for z in sys.stdin]; e = {}; art = None
for z in l:
    if z[1] == 'Art': art = int(z[2], 16); e[art] = []
    elif z[1] == 'Muster': e[art].append(int(z[3], 16))
f = 0
for n in '$A'.split():
    w = e.get(soll[n]); g = w == [0] * 5; f |= not g
    print('ok    ' if g else 'FEHLER', n + ':', 'kein Lauf' if w is None else 'falsche Punkte ohne Muster und mit 50, 25, 75 % und Schraffur: ' + ' '.join(map(str, w)))
sys.exit(f)" || F=1
[ $F = 0 ] && echo "rop: alle ok"; exit $F
