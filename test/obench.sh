#!/bin/bash
# Tempo der Oberflaeche mit laufendem Schreibtisch: OBENCH.EXE (28.12.2026). Baut das Abbild obj/obench.img (1,44 MB, VGA 16 Farben) und
# startet es in QEMU. Die QEMU-Werte sagen nur, dass es laeuft; Zeiten gelten auf 86Box oder echten Rechnern mit demselben Abbild.
# Aufruf: obench.sh [Ordner mit den Programmen, Vorgabe out]; NURBILD=1 baut nur das Abbild, GFX= Grafikart (Vorgabe VGA16).
cd "$(dirname "$0")/.."; P=${1:-out}; IMG=obj/obench.img; SER=obj/obench_com1.txt; T=obj/obench.tmp
printf '@echo off\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\OBENCH.EXE\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_obench.txt
OHNERDLOG=1 NUR="KEINE.EXE" FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_obench.txt >/dev/null || exit 1
python3 -c "import shutil; shutil.rmtree('$T', True)"; mkdir -p $T
cp $P/{RD2.EXE,RDGDI.MOD,RDGDIX.MOD,RDUSER.MOD,RDKX.MOD,RDSWAP.BIN,DE.LNG,SHELL.EXE,SHELLX.MOD,FARBSYM.DAT} $P/{HALLO,UHR,RECHNER,NOTIZ,OPTIONEN,TASKMAN,PAPIERK,HILFE,DPRUEF,DKOPIE,CDSPIEL,SCHONER}.EXE $P/${GFX:-VGA16}.DRV out/OBENCH.EXE $T/
cp $P/*.FNT $P/RD*.MOD $P/SPEAKER.DRV $T/ 2>/dev/null
printf "[System]\r\nGrafik=${GFX:-VGA16}\r\nProfil=KOMFORT\r\nMaus=KEINE\r\nSound=SPK\r\nSystemklang=0\r\n[Schoner]\r\nZeit=0\r\n" > $T/RD2.INI
mcopy -o -i $IMG $T/* ::/RD2/ || { echo "FEHLER Abbild voll"; exit 1; }
[ -z "$NURBILD" ] || exit 0
rm -f $SER; timeout 100 qemu-system-i386 -m 16 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy -boot a -serial file:$SER >/dev/null 2>&1
tr -d '\r' < $SER | grep -a "^OBENCH: .* ms$"
grep -aq "OBENCH: LAEUFT NICHT MEHR, fertig" $SER && echo "ok     obench laeuft bis Ende" || { echo "FEHLER obench: nicht bis Ende"; tail -5 $SER; exit 1; }
