#!/bin/bash
# Optionen-Fenster (OPTIONEN.EXE, 24.12.2026), QEMU von Diskette. VGA 16 Farben: Symbol auf dem Schreibtisch, RD-Menue ohne
# Softwareverwaltung und USB-Suche (stehen im Fenster), alle sieben Bereiche, Tab-Reihenfolge Liste -> Seite -> Knoepfe.
# CGA: alle Bereiche, nichts laeuft ueber. Treiber fehlt (PCL.DRV): Abbrechen bleibt im Fenster, mit Diskette wird er geholt.
cd "$(dirname "$0")/.."
IMG=obj/optf.img; SER=obj/optf_com1.txt; SOCK=/tmp/qmon_optf.sock; F=0; export QMON=$SOCK LC_ALL=C MTOOLS_SKIP_CHECK=1
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 60 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
waitn() { for i in $(seq 300); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -ac "$1")" -ge "${2:-1}" ] && return 0; sleep 0.3; done; echo "FEHLER: warte vergeblich auf '$1'"; F=1; return 1; }
bild() { python3 - obj/optf_$1.ppm test/ref/optf_$1.png <<'P' || F=1
import sys, os; from PIL import Image, ImageChops
a = Image.open(sys.argv[1]).convert('RGB'); n = sys.argv[1][:-3] + 'png'; a.save(n); a.paste((0, 0, 0), (500, 0, a.width, 20))
if not os.path.exists(sys.argv[2]):
    if os.environ.get('NEUREF') == '1': Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2]); print('NEU    Referenz %s angelegt, bitte ansehen' % sys.argv[2]); sys.exit()
    print('FEHLER keine Referenz %s (Foto: %s)' % (sys.argv[2], n)); sys.exit(1)
b = Image.open(sys.argv[2]).convert('RGB'); b.paste((0, 0, 0), (500, 0, b.width, 20))
g = a.size == b.size and not ImageChops.difference(a, b).getbbox(); print('ok     %s wie Referenz' % n if g else 'FEHLER %s weicht ab' % n); sys.exit(not g)
P
}
start() {   # $1 Grafik, $2 AUTOEXEC-Zeile
  printf '@echo off\r\n%s\r\nA:\\FDAPM.COM POWEROFF\r\n' "$2" > obj/ae_optf.txt
  FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_optf.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  for f in OPTIONEN HWVERW LAUT JOYSTICK RDNET RD2AVERW RDSETUP TASKMAN INSTALL RDUSB PAPIERK SCHONER; do mcopy -o -i $IMG out/$f.EXE ::/RD2/; done
  mdel -i $IMG ::/RD2/PCL.DRV 2>/dev/null
  mcopy -o -i $IMG out/VGA16.DRV out/CGA.DRV out/FARBSYM.DAT out/RDHW.MOD out/RDGERAT.MOD ::/RD2/
  printf "[System]\r\nGrafik=$1\r\n[Hardware]\r\nQuelle=A:\\\\QUELLE\r\n" > obj/optf.ini; mcopy -o -i $IMG obj/optf.ini ::/RD2/RD2.INI
  printf '[Papierk]\r\nDatei=A:\\RD2\\PAPIERK.EXE\r\nSchreibtisch=1\r\n[Optionen]\r\nDatei=A:\\RD2\\OPTIONEN.EXE\r\nSchreibtisch=1\r\n' > obj/optf.lst; mcopy -o -i $IMG obj/optf.lst ::/RD2/PROGRAMM.LST
  mmd -i $IMG ::/T1; printf 'FILES=20\r\nSHELL=A:\\RD2\\RD2.EXE /P A:\\RD2\\SHELL.EXE\r\n' > obj/optf.sys; mcopy -o -i $IMG obj/optf.sys ::/T1/CONFIG.SYS
  [ -n "$3" ] && { mmd -i $IMG ::/QUELLE; mcopy -o -i $IMG out/PCL.DRV ::/QUELLE/; }
  rm -f $SOCK; : > $SER; timeout 200 qemu-system-i386 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
}
ende() { kill $QP 2>/dev/null; wait $QP 2>/dev/null; }
seiten() { for n in 2 3 4 5 6 7; do Q "sendkey down"; waitn "OPTIONEN: Karte $n"; sleep 1; Q "screendump obj/optf_$1$n.ppm"; sleep 0.3; done; }

start VGA16 'A:\RD2\RD2.EXE /NOMAUS A:\RD2\SHELL.EXE'
if waitn "SHELL: bereit"; then sleep 3
  Q "screendump obj/optf_tisch.ppm" "sendkey alt-spc" sleep1 "screendump obj/optf_menue.ppm" "sendkey o"; waitn 'OPTIONEN.EXE'; sleep 4
  Q "screendump obj/optf_v1.ppm" "sendkey tab" sleep0.4 "sendkey tab" sleep0.6 "screendump obj/optf_tab.ppm" "sendkey esc" sleep1
fi
ende; for b in tisch menue v1 tab; do bild $b; done
start VGA16 'A:\RD2\RD2.EXE /NOMAUS A:\RD2\OPTIONEN.EXE T A:\T1\'
waitn "OPTIONEN: Karte 1" && { sleep 2; seiten v; Q "sendkey esc"; }
ende; for n in 2 3 4 5 6 7; do bild v$n; done
start CGA 'A:\RD2\RD2.EXE /NOMAUS A:\RD2\OPTIONEN.EXE T A:\T1\'
waitn "OPTIONEN: Karte 1" && { sleep 2; Q "screendump obj/optf_c1.ppm"; seiten c; Q "sendkey esc"; }
ende; for n in 1 2 3 4 5 6 7; do bild c$n; done
for q in "" 1; do                                 # Treiber fehlt: ohne Quelle nachfragen, mit Quelle holen
  start VGA16 'A:\RD2\RD2.EXE /NOMAUS A:\RD2\OPTIONEN.EXE T4 A:\T1\' $q
  waitn "OPTIONEN: Karte 4" && { sleep 2; Q "sendkey alt-d" sleep0.4 "sendkey down" sleep0.3 "sendkey down" sleep0.4 "sendkey ret"; sleep 3; }
  if [ -z "$q" ]; then Q "screendump obj/optf_frage.ppm" "sendkey esc" sleep1.5 "sendkey esc"; wait $QP; bild frage
    pr "Treiber fehlt, Abbrechen: nichts gespeichert" "! mtype -i $IMG ::/RD2/RD2.INI | grep -q PCL"
  else wait $QP; pr "Treiber von der Quelle geholt und gewaehlt" "mtype -i $IMG ::/RD2/RD2.INI | tr -d '\r' | grep -qx Treiber=PCL && mcopy -n -i $IMG ::/RD2/PCL.DRV - | cmp -s - out/PCL.DRV"; fi
done
[ $F = 0 ] && echo "optionen_fenster: alles ok"; exit $F
