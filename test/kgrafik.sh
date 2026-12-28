#!/bin/bash
# Grafiktests auf dem DOS-freien Kern (docs/KERN32.md): s3.sh, s3d.sh und voodoo.sh laufen sonst im DOS von DOSBox. Hier startet DOSBox-X
# (ab 2026.12.01, DBX=Pfad, sonst ausgelassen) mit boot von einer Diskette mit Lader (als KERNEL.SYS) und RDKERN.SYS, RD2 liegt auf einem Plattenabbild C:.
# Dieselben Skripte pruefen dasselbe (KSTART, test/kstart.inc), dazu je Lauf: richtiger Kern, kein Halt, kein Absturz, Rechner schaltet sich aus.
# Aufruf: bash test/kgrafik.sh [trio|virge|s3d|voodoo|gegen|voll2d ...]   (ohne Angabe alle ausser voll2d; hoechstens zwei Emulatoren gleichzeitig)
#   trio, virge  S3TEST auf Trio64 und ViRGE, Bilder mit Chip gleich Software; MODI="640x480x8 ..." waehlt die Modi
#   s3d, voodoo  TAFEL3D auf der ViRGE und der Voodoo      voll2d  Zeichnen im Vollbild, etwa 17 min (dort MODI="0 4", nicht zusammen mit trio)
#   gegen        Gegenprobe: ohne Treiber, mit falsch zeichnendem Treiber, mit abstuerzendem und haengendem Programm muss s3.sh rot werden
# KERN=dos nimmt zum Vergleich FreeDOS (3D mit CWSDPMI). Ausgaben: obj/kgrafik/rd2 oder dos, *.txt.
cd "$(dirname "$0")/.."; . test/gemein.inc; gezaehlt "$@"
export KSTART=${KERN:-rd2} DBX=${DBX:-$HOME/emulatoren/dosbox-x-2026.12.01/dosbox-x.sh} EMU=dosbox-x; unset KGIFT KZEIT
case $KSTART in rd2|dos) ;; *) echo "FEHLER KERN=rd2 oder KERN=dos"; exit 1;; esac
[ -x "$DBX" ] || ausgelassen "$DBX fehlt"; bash tools/bootimg.sh >/dev/null || exit 1
D=obj/kgrafik/$KSTART; mkdir -p $D; F=0; M=${MODI:-640x480x8 640x480x16 1024x768x8}
gegen() {   # jeder Fall: s3.sh mit KGIFT muss Rueckgabe 1 haben und die erwartete Zeile als FEHLER zeigen, nur so ist es der gemeinte Fehler
  local G=$PWD/$D/gift n=0
  export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
  python3 -c "import shutil; shutil.rmtree('$D/gift', True)"; mkdir -p $G/ohne $G/falsch $G/absturz $G/haengt
  : > $G/ohne/S3.DRV
  sed 's/outpw(BREITE, w - 1); outpw(MULTI, h - 1);/outpw(BREITE, w - 1); outpw(MULTI, h > 90 ? h - 2 : h - 1);/' src/drv/S3.C > $G/S3.C   # letzte Zeile hoher Flaechen fehlt; kleine stimmen, sonst faengt es schon der Selbsttest von RDFB ab
  cmp -s $G/S3.C src/drv/S3.C && { echo "FEHLER gegen: S3.C sieht anders aus als erwartet"; return 1; }
  wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -i=src/drv -3 -fo=$G/S3.obj $G/S3.C && wlink option quiet format dos name $G/falsch/S3.DRV file obj/rd2mod.obj,$G/S3.obj library out/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,stack=16 disable 1172 >/dev/null || { echo "FEHLER gegen: Treiber nicht gebaut"; return 1; }   # wie modul in build.sh
  [ ! -f $G/falsch/S3.DRV.exe ] || mv $G/falsch/S3.DRV.exe $G/falsch/S3.DRV; python3 tools/rd2link.py $G/falsch/S3.DRV "S3 falsch" --type D --flags 0 >/dev/null || { echo "FEHLER gegen: Treiber nicht gebaut"; return 1; }
  printf '\x0f\x0b' > $G/absturz/RD2.EXE   # ungueltiger Befehl, laeuft als COM
  cp out/HAENGT.EXE $G/haengt/S3TEST.EXE
  # absturz: FreeDOS bricht das Programm ab und macht weiter, dort zeigt es nur das fehlende Protokoll
  while IFS='|' read -r f z e; do
    KGIFT=$G/$f KZEIT=$z KSTART=$KSTART MACH=svga_s3trio64 KABL=gegen_$f bash test/s3.sh 640x480x8 < /dev/null > $D/gegen_$f.txt 2>&1
    if [ $? = 1 ] && grep -q "^FEHLER.*$e" $D/gegen_$f.txt; then echo "ok     gegen $f: rot, $(grep -c '^FEHLER' $D/gegen_$f.txt) Fehler, darunter: $(grep -m1 "^FEHLER.*$e" $D/gegen_$f.txt | cut -c8-)"
    else echo "FEHLER gegen $f: nicht wie erwartet ($e)"; sed 's/^/       /' $D/gegen_$f.txt; fi
  done <<< "ohne|100|Chip aus (0) und an (1)
falsch|100|Bild 1 mit Chip gleich Software
$([ $KSTART = rd2 ] && echo 'absturz|100|640x480x8_1.*RDKERN' || echo 'absturz|100|640x480x8: beide Laeufe bis Ende')
haengt|40|640x480x8_1.*Zeitgrenze"
}
teil() {   # ein Teil, Ausgabe nach $D/NAME.txt, letzte Zeile: Dauer und Rueckgabe
  local a=$SECONDS rc
  case $1 in
    trio) MACH=svga_s3trio64 bash test/s3.sh $M;; virge) MACH=svga_s3virge bash test/s3.sh $M;;
    s3d|voodoo|voll2d) bash test/$1.sh;; gegen) gegen;; *) echo "FEHLER $1 gibt es nicht"; false;; esac > $D/$1.txt 2>&1 < /dev/null
  rc=$?; grep -q '^FEHLER' $D/$1.txt && rc=1; echo "$1: Rueckgabe $rc, $((SECONDS - a)) s" >> $D/$1.txt
}
T="${*:-s3d voodoo trio virge gegen}"; for t in $T; do python3 -c "import os; p = '$D/$t.txt'; os.path.exists(p) and os.remove(p)"; done
for t in $T; do while [ "$(jobs -rp | wc -l)" -ge 2 ]; do wait -n; done; teil $t & done; wait
for t in $T; do echo "=== $t"; cat $D/$t.txt; tail -1 $D/$t.txt | grep -q "^$t: Rueckgabe 0," || { echo "FEHLER $t nicht bestanden"; F=1; }; done
[ $F = 0 ] && echo "kgrafik ($KSTART): alles ok, $SECONDS s"; exit $F
