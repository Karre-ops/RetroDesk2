#!/bin/bash
# Optionen-Fenster ZENTRALE.EXE (22.12.2026), QEMU mit VGA 16 Farben, von Diskette: Eintraege je Bereich ("T"), Symbol auf dem
# Schreibtisch, RD-Menue ohne Softwareverwaltung und USB-Suche, Bereich Geraete, Drucker oeffnet OPTIONEN auf der Karte Drucker.
# Zweiter Start ohne ZENTRALE.EXE: RD-Menue > Optionen oeffnet OPTIONEN.EXE.
cd "$(dirname "$0")/.."
IMG=obj/zent.img; SER=obj/zent_com1.txt; SOCK=/tmp/qmon_zentrale.sock; F=0; export QMON=$SOCK LC_ALL=C
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 60 python3 test/qemu/qmon.py "$@"; }
waitn() { for i in $(seq 300); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -ac "$1")" -ge "${2:-1}" ] && return 0; sleep 0.3; done; echo "FEHLER: warte vergeblich auf '$1'"; F=1; return 1; }
bild() { python3 - obj/zent_$1.ppm test/ref/zent_$1.png <<'P' || F=1
import sys, os; from PIL import Image, ImageChops
a = Image.open(sys.argv[1]).convert('RGB'); n = sys.argv[1][:-3] + 'png'; a.save(n); a.paste((0, 0, 0), (500, 0, a.width, 20))
if not os.path.exists(sys.argv[2]): print('NEU    %s, keine Referenz' % n); sys.exit()
b = Image.open(sys.argv[2]).convert('RGB'); b.paste((0, 0, 0), (500, 0, b.width, 20))
g = a.size == b.size and not ImageChops.difference(a, b).getbbox(); print('ok     %s wie Referenz' % n if g else 'FEHLER %s weicht ab' % n); sys.exit(not g)
P
}
start() {   # $1 Zeilen vor der Shell
  printf '@echo off\r\n%sA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\SHELL.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' "$1" > obj/ae_zent.txt
  FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_zent.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  for f in OPTIONEN HWVERW LAUT RDNET RD2AVERW RDSETUP TASKMAN INSTALL RDUSB PAPIERK $2; do mcopy -o -i $IMG out/$f.EXE ::/RD2/; done
  mcopy -o -i $IMG out/VGA16.DRV out/FARBSYM.DAT ::/RD2/
  printf '[System]\r\nGrafik=VGA16\r\n' > obj/zent.ini; mcopy -o -i $IMG obj/zent.ini ::/RD2/RD2.INI
  printf '[Papierk]\r\nDatei=A:\\RD2\\PAPIERK.EXE\r\nSchreibtisch=1\r\n[Optionen]\r\nDatei=A:\\RD2\\ZENTRALE.EXE\r\nSchreibtisch=1\r\n' > obj/zent.lst
  [ -n "$2" ] && mcopy -o -i $IMG obj/zent.lst ::/RD2/PROGRAMM.LST
  rm -f $SOCK; : > $SER; timeout 200 qemu-system-i386 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
}
N=$'A:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\ZENTRALE.EXE T\r\n'
start "$N" ZENTRALE
if waitn "SHELL: bereit"; then sleep 3
  Q "screendump obj/zent_tisch.ppm" "sendkey alt-spc" sleep1 "screendump obj/zent_menue.ppm" "sendkey o"; waitn "ZENTRALE: bereit"; sleep 1.5
  Q "sendkey down" sleep0.4 "sendkey down" sleep0.4 "sendkey down" sleep1 "screendump obj/zent_geraete.ppm" "sendkey tab" sleep0.3 "sendkey down" sleep0.5 "sendkey ret"; waitn 'OPTIONEN.EXE'; sleep 4
  Q "screendump obj/zent_drucker.ppm" "sendkey esc" sleep1 "sendkey esc" sleep1.5 "screendump obj/zent_zu.ppm"
fi
kill $QP 2>/dev/null; wait $QP 2>/dev/null
L=$(tr -d '\r' < $SER | grep -a "^ZENTRALE: .* = ")
pr "15 Eintraege in sieben Bereichen" "[ \"\$(echo \"\$L\" | wc -l)\" = 15 ] && [ \"\$(echo \"\$L\" | cut -d'>' -f1 | sort -u | wc -l)\" = 7 ]"
pr "ohne USB-Treiber keine USB-Suche, von Diskette mit Installation, Joystick fehlt ohne Programm" "! echo \"\$L\" | grep -q RDUSB && echo \"\$L\" | grep -q 'INSTALL.EXE' && ! echo \"\$L\" | grep -q JOYSTICK"
for b in tisch menue geraete drucker zu; do bild $b; done
start "" ""
if waitn "SHELL: bereit"; then sleep 3; Q "sendkey alt-spc" sleep1 "screendump obj/zent_menue2.ppm" "sendkey o"; waitn 'OPTIONEN.EXE'; sleep 3; Q "screendump obj/zent_alt.ppm" "sendkey esc" sleep1; fi
kill $QP 2>/dev/null; wait $QP 2>/dev/null
for b in menue2 alt; do bild $b; done
[ $F = 0 ] && echo "zentrale: alles ok"; exit $F
