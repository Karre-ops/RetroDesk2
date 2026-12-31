#!/bin/bash
# Symbole im Dateimanager (RDSYMB.MOD, FileType, TA_SYMBOL): Dateitypen und RD2-Programme, Rechner mit nur 512 KB.
# Laeufe: 1 VGA s/w, 2 VGA16, 3 EGA, 4 VESA, 5 CGA, 6 ohne RDSYMB.MOD, 7 Diskette ohne Schalter (keine Programmsymbole, Schalter im Menue an).
# Danach Schreibtisch in VGA16: Ordner als Symbole und als Liste (FileIcon).
# Bilder obj/symbole_*.ppm, Referenzen test/ref/symbole_*.png (nur Symbole und Namen: Groessen haengen vom Bau ab).
cd "$(dirname "$0")/.."
IMG=obj/symbole.img; SER=obj/symbole_com1.txt; SOCK=/tmp/qmon_symbole.sock; D=obj/symb; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
waitn() { for i in $(seq 400); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c -- "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; return 1; }
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
mkdir -p $D/TYPEN/UNTER
for f in BRIEF.TXT BILD.BMP PAKET.ZIP MUSIK.IMF HILFE.HLP TREIBER.SYS START.BAT SPIEL.EXE DATEN.DAT; do echo x > $D/TYPEN/$f; done
cp out/{NOTIZ,RECHNER,UHR,RDEDIT,TASKMAN}.EXE $D/TYPEN/
Z=$D/ae.txt; printf '@echo off\nrem SPEICHERN\nA:\\KB512.COM\n' > $Z
ini() { printf "[System]\r\nGrafik=$2\r\n[Dateimanager]\r\nDiskSymbole=$3\r\n" > $D/INI$1.TXT; }
i=0; for m in VGA:1 VGA16:1 EGA:1 VESA:1 CGA:1 VGA:1 VGA:0; do i=$((i + 1)); g=${m%:*}; ini $i $([ $g = VGA ] && echo VGAMONO || echo $g) ${m#*:}
  [ $i = 6 ] && printf 'ren A:\\RD2\\RDSYMB.MOD RDSYMB.WEG\n' >> $Z; [ $i = 7 ] && printf 'ren A:\\RD2\\RDSYMB.WEG RDSYMB.MOD\n' >> $Z
  o=/NOMAUS; [ $g = VGA ] && o="/NOMAUS /VGA"; [ $g = CGA ] && o="/NOMAUS /CGA"
  printf 'copy A:\\INI%s.TXT A:\\RD2\\RD2.INI > NUL\nA:\\RD2\\RD2.EXE %s A:\\RD2\\RDDATEI.EXE T A:\\TYPEN\\\n' $i "$o" >> $Z; done
printf 'A:\\FDAPM.COM POWEROFF\n' >> $Z
FMT=1440 bash tools/mkdisk.sh $IMG $Z >/dev/null || exit 1
nasm -f bin -o obj/KB512.COM test/m512/KB512.ASM && mcopy -o -i $IMG obj/KB512.COM $D/INI?.TXT ::/; mcopy -o -i $IMG out/{FARBSYM.DAT,VGA16.DRV,EGA.DRV,VESA.DRV} ::/RD2/; mcopy -m -s -i $IMG $D/TYPEN ::/ || exit 1
rm -f $SER $SOCK obj/symbole_*.ppm; touch $SER
timeout 400 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
r=0; u=0; for k in vga vga16 ega vesa cga ohne disk; do r=$((r + 1)); waitn "DATEI: bereit" $r || break
  case $k in ohne|disk) sleep 3;; cga) Q sleep2 "sendkey kp_1"; u=$((u + 1)); waitn "DATEI: Symbol .*UHR.EXE" $u;; *) u=$((u + 1)); waitn "DATEI: Symbol .*UHR.EXE" $u;; esac
  sleep 1; Q "screendump obj/symbole_$k.ppm"
  if [ $k = disk ]; then Q "sendkey alt-a" sleep0.8 "sendkey p"; u=$((u + 1)); waitn "DATEI: Symbol .*UHR.EXE" $u; sleep 1; Q "screendump obj/symbole_an.ppm"; fi
  Q "sendkey alt-x"; waitn "Speicher vollstaendig zurueck" $r || break
done
wait $QP; T=$(tr -d '\r' < $SER)
ok "sieben Laeufe bis Ende, Speicher vollstaendig zurueck" "[ \$(echo \"\$T\" | grep -c 'Speicher vollstaendig zurueck') = 7 ]"
ok "je Lauf fuenf Programmsymbole, ohne Modul und ohne Schalter keine" "[ \$(echo \"\$T\" | grep -c 'DATEI: Symbol') = 30 ]"
mcopy -o -i $IMG ::/RD2/RD2.INI $D/nach.ini; ok "Schalter steht in RD2.INI" "grep -q 'DiskSymbole=1' $D/nach.ini"
for k in vga vga16 ega vesa cga ohne disk an; do
  python3 -c "import sys; from PIL import Image; b = Image.open(sys.argv[1]).convert('RGB'); b.crop((0, 0, 330, b.size[1] - (48 if b.size[1] > 200 else 30))).save(sys.argv[1])" obj/symbole_$k.ppm && python3 test/bildvergleich.py obj/symbole_$k.ppm test/ref/symbole_$k.png || F=1; done
# Schreibtisch
printf '@echo off\nrem RDSYMB.MOD\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $Z; ini 8 VGA16 0
FMT=1440 bash tools/mkdisk.sh $IMG $Z >/dev/null || exit 1
mcopy -o -i $IMG out/{FARBSYM.DAT,VGA16.DRV} ::/RD2/; mcopy -o -i $IMG $D/INI8.TXT ::/RD2/RD2.INI; mcopy -m -i $IMG $D/TYPEN/*.* ::/
rm -f $SER $SOCK; touch $SER
timeout 200 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
waitn "SHELL: bereit" 1 && sleep 3 && Q "sendkey ret"
waitn 'SHELL: Ordner A:\\ ' 1 && sleep 5 && Q "screendump obj/symbole_ordner.ppm" "sendkey f10" sleep0.6 "sendkey kp_6" sleep0.8 "sendkey l"
waitn "SHELL: Ansicht 0x00000001" 1 && sleep 4 && Q "screendump obj/symbole_liste.ppm"
Q "sendkey alt-f4" sleep1.5 "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"; wait $QP
ok "Schreibtisch bis Ende, Speicher vollstaendig zurueck" "grep -q 'Speicher vollstaendig zurueck' $SER"
python3 -c "
from PIL import Image
for n, k in ('ordner', (48, 92, 350, 280)), ('liste', (48, 92, 160, 280)): Image.open(f'obj/symbole_{n}.ppm').crop(k).save(f'obj/symbole_{n}.ppm')" || F=1
for k in ordner liste; do python3 test/bildvergleich.py obj/symbole_$k.ppm test/ref/symbole_$k.png || F=1; done
exit $F
