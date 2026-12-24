#!/bin/bash
# Unterordner im RD2-Ordner (24.12.2026, src/setup/ORDNER.H): Update einer alten flachen Installation aus C:\RD2NEU.
# Alte Fassung in C:\RD2: alles flach, Module und Treiber mit falschem Inhalt (faellt auf, wenn noch eine benutzt wird), dazu eigene
# Dateien. FALL=1: CONFIG.SYS nennt alle Startdateien mit Pfad -> Zeilen angepasst, alte weg, Start von C: ohne Diskette.
# FALL=1 auch: alte RD2.EXE schreibgeschuetzt. FALL=2 auch: in C:\RD2NEU liegt noch ein alter Ordner SYSTEM, die Dateien direkt gehen vor.
# FALL=3: Ziel D:\RD2, C:\CONFIG.SYS meint mit \RD2\ eine andere Installation auf C: und bleibt unveraendert.
# FALL=2: AUTOEXEC.BAT ruft RDMAUS ohne Pfad auf, CONFIG.SYS ist zu gross -> Startdateien bleiben, in der neuen Fassung.
cd "$(dirname "$0")/.."; set -- ; T0=test/ordner.sh
if [ -z "$FALL" ]; then                           # alle Faelle zugleich (je eigener Ordner)
  bash tools/mkftp.sh >/dev/null || { echo "FEHLER mkftp"; exit 1; }
  mkdir -p obj/ord; for f in 1 2 3; do FALL=$f bash $T0 > obj/ord/f$f.txt 2>&1 & done; wait
  cat obj/ord/f?.txt; [ $(cat obj/ord/f?.txt | grep -c "^Fall .: alles ok") = 3 ] && { echo "Unterordner: alles ok"; exit 0; }; exit 1
fi
F=0; W=obj/ord/$FALL; S=/tmp/qmon_ord$FALL.sock; export QMON=$S; fall=$FALL
Q() { timeout 10 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
waitscr() { for i in $(seq ${2:-30}); do timeout 10 python3 test/qemu/qmon.py text 2>/dev/null | grep -q "$1" && return 0; sleep 1; done; return 1; }
waitser() { for i in $(seq ${3:-60}); do tr -d '\r' < $SER | grep -qa "$1" && return 0; sleep 1; done; return 1; }
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
da() { mdir -b -i $HD@@32256 "::/$1" >/dev/null 2>&1; }
gleich() { mtype -i $HD@@32256 "::/$1" 2>/dev/null | cmp -s - "$2"; }
[ -f out/hdd/RD2_HDD.ZIP ] || bash tools/mkftp.sh >/dev/null || { echo "FEHLER mkftp"; exit 1; }
N=$W/neu; A=$W/alt; python3 -c "import shutil,zipfile; shutil.rmtree('$W', True); zipfile.ZipFile('out/hdd/RD2_HDD.ZIP').extractall('$N')"
mkdir -p $A; for f in $N/RD2/*; do [ -f "$f" ] && cp "$f" $A/; done; rm -f $A/RDORDNER.MOD
for f in $A/*.MOD $A/*.DRV $A/*.3DT $A/*.M32 $A/*.FNT $A/*.KBD; do printf 'ALTE FASSUNG' > "$f"; done   # wird so eine noch benutzt, startet RD2 nicht
cp out/SVGA16.DRV $A/SVGA16.DRV; printf 'ALT' > $A/ZENTRALE.EXE; printf 'mein Text' > $A/EIGEN.TXT; cp out/LEER.EXE $A/EIGEN.EXE; printf 'x' > $A/EIGEN.DAT
printf '[System]\r\nGrafik=VGA\r\nMaus=PS2\r\n' > $A/RD2.INI
printf '[Papierk]\r\nDatei=C:\\RD2\\PAPIERK.EXE\r\nSchreibtisch=1\r\n[Rechner]\r\nDatei=c:\\rd2\\rechner.exe\r\nSchreibtisch=1\r\n[Eigen]\r\nDatei=C:\\RD2\\EIGEN.EXE\r\n[Fremd]\r\nDatei=D:\\RD2\\RECHNER.EXE\r\n' > $A/PROGRAMM.LST
SHZ='SHELL=C:\\RD2\\RD2.EXE /NOMAUS /P C:\\RD2\\SHELL.EXE\r\n'
  echo "=== Fall $fall"
  HD=$W/hd.img; SER=$W/com1.txt; C="-i $HD@@32256"; ZYL=130 bash tools/mkhd.sh $HD >/dev/null; dd if=test/daten/mbr_rdfdisk.bin of=$HD conv=notrunc 2>/dev/null
  mmd $C ::/RD2 ::/RD2NEU; mcopy -o $C $A/* ::/RD2/; mcopy -s -o $C $N/RD2/* ::/RD2NEU/
  printf '[System]\r\nGrafik=VGA\r\nMaus=PS2\r\n' > $W/ini.tmp; mcopy $C $W/ini.tmp ::/RD2NEU/RD2.INI
  if [ $fall = 1 ]; then
    printf 'FILES=30\r\nDEVICE=C:\\RD2\\RDUSB.SYS /K\r\nINSTALL=c:\\rd2\\rdkeyb.com C:\\RD2\\DE.KBD\r\nINSTALL=\\RD2\\RDMAUS.COM /P\r\nINSTALL=C:\\RD2\\CWSDPMI.EXE -p -s-\r\n'"$SHZ" > $W/cs.tmp
    printf '@ECHO OFF\r\nREM Ende\r\n' > $W/ae.tmp
  else
    { printf 'FILES=30\r\nINSTALL=C:\\RD2\\RDKEYB.COM DE\r\n'"$SHZ"; for i in $(seq 260); do printf 'REM Zeile %04d mit Text, damit die Datei ueber 12 KB gross wird\r\n' $i; done; } > $W/cs.tmp
    printf '@ECHO OFF\r\nPATH C:\\RD2\r\nRDMAUS /P\r\n' > $W/ae.tmp
  fi
  mcopy $C $W/cs.tmp ::/CONFIG.SYS; mcopy $C $W/ae.tmp ::/AUTOEXEC.BAT; printf 'x' > $W/io.tmp; mcopy $C $W/io.tmp ::/IO.SYS
  [ $fall = 1 ] && mattrib $C +r ::/RD2/RD2.EXE
  [ $fall = 2 ] && { mmd $C ::/RD2NEU/SYSTEM; printf 'URALT' > $W/alt.tmp; mcopy $C $W/alt.tmp ::/RD2NEU/SYSTEM/RDUSER.MOD; }
  D2=; [ $fall = 3 ] && { HD2=$W/hd2.img; ZYL=130 bash tools/mkhd.sh $HD2 >/dev/null; D2="-drive file=$HD2,format=raw,if=ide,index=1"
    printf 'FILES=30\r\nINSTALL=\\RD2\\RDKEYB.COM DE\r\nINSTALL=\\RD2\\RDMAUS.COM /P\r\n'"$SHZ" > $W/cs.tmp; mcopy -o $C $W/cs.tmp ::/CONFIG.SYS; }
  printf '@echo off\r\nC:\\RD2NEU\\RD2.EXE /NOMAUS C:\\RD2NEU\\INSTALL.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' > $W/boot.txt
  NUR="FREIMEM.EXE" bash tools/mkdisk.sh $W/a.img $W/boot.txt >/dev/null 2>&1 || { echo "FEHLER mkdisk"; exit 1; }
  rm -f $S $SER; touch $SER
  timeout 200 qemu-system-i386 -cpu pentium -m 4 -display none -no-reboot -drive file=$W/a.img,format=raw,if=floppy,index=0 -drive file=$HD,format=raw,if=ide,index=0 $D2 -boot a \
    -serial file:$SER -monitor unix:$S,server,nowait >/dev/null 2>&1 & QP=$!
  waitser "INSTALL: Start" 1 90; sleep 3; [ $fall = 3 ] && { Q "sendkey home" "sendkey delete" "sendkey d"; sleep 1; }; Q "sendkey ret"; waitser "INSTALL: Dateien" 1 120; waitser "ist installiert" 1 60; sleep 1; Q "sendkey esc"; sleep 3; Q quit; wait $QP 2>/dev/null
  tr -d '\r' < $SER | grep -a "INSTALL: \(Dateien\|Fehler\|CONFIG\)\|RDORDNER" | sed 's/^/       /'
  ok "Kopieren ohne Fehler" "tr -d '\r' < $SER | grep -qa 'INSTALL: Fehler 0x00000000'"
  if [ $fall = 3 ]; then
    ok "D: gegliedert installiert" "mdir -i $HD2@@32256 ::/RD2/TREIBER/RDMAUS.COM >/dev/null 2>&1 && mdir -i $HD2@@32256 ::/RD2/SYSTEM/RDUSER.MOD >/dev/null 2>&1"
    ok "CONFIG.SYS auf C: unveraendert (\\RD2\\ ohne Laufwerk)" "gleich CONFIG.SYS $W/cs.tmp"
    ok "Installation auf C: unveraendert" "gleich RD2/RDMAUS.COM $A/RDMAUS.COM && gleich RD2/RDUSER.MOD $A/RDUSER.MOD"
    [ $F = 0 ] && echo "Fall $fall: alles ok"; exit $F
  fi
  ok "RD2.EXE erneuert" "gleich RD2/RD2.EXE $N/RD2/RD2.EXE"
  for f in SYSTEM/RDUSER.MOD SYSTEM/SYS8.FNT SYSTEM/RD3D.M32 TREIBER/VGAM.DRV TREIBER/VOODOO.3DT PROG/OPTIONEN.EXE DEMO/TAFEL3D.EXE; do ok "neu: $f" "gleich RD2/$f $N/RD2/${f#*/}"; done
  U=$(mdir -b $C ::/RD2 | sed 's|.*/RD2/||' | grep '\.\(MOD\|DRV\|3DT\|M32\|FNT\|LNG\|HLP\)$' | tr '\n' ' '); ok "keine alten Module und Treiber mehr direkt in RD2${U:+: $U}" "[ -z '$U' ]"
  ok "zusaetzlicher Treiber SVGA16 nach TREIBER gewandert" "gleich RD2/TREIBER/SVGA16.DRV out/SVGA16.DRV"
  ok "eigene Dateien unveraendert" "gleich RD2/EIGEN.TXT $A/EIGEN.TXT && gleich RD2/EIGEN.EXE $A/EIGEN.EXE && gleich RD2/EIGEN.DAT $A/EIGEN.DAT"
  ok "ZENTRALE.EXE weg" "! da RD2/ZENTRALE.EXE"
  mtype $C ::/CONFIG.SYS > $W/cs.neu; mtype $C ::/RD2/PROGRAMM.LST | tr -d '\r' > $W/pl.neu
  ok "PROGRAMM.LST: eigene Programme und Laufwerk D: bleiben, RD2-Programme in PROG" "grep -qi '^Datei=C:.RD2.PROG.RECHNER.EXE' $W/pl.neu && grep -q '^Datei=C:.RD2.PROG.PAPIERK.EXE' $W/pl.neu && grep -q '^Datei=C:.RD2.EIGEN.EXE' $W/pl.neu && grep -q '^Datei=D:.RD2.RECHNER.EXE' $W/pl.neu"
  if [ $fall = 1 ]; then
    printf 'FILES=30\r\nDEVICE=C:\\RD2\\TREIBER\\RDUSB.SYS /K\r\nINSTALL=c:\\rd2\\SYSTEM\\rdkeyb.com C:\\RD2\\SYSTEM\\DE.KBD\r\nINSTALL=\\RD2\\TREIBER\\RDMAUS.COM /P\r\nINSTALL=C:\\RD2\\SYSTEM\\CWSDPMI.EXE -p -s-\r\n'"$SHZ" > $W/soll.tmp
    ok "CONFIG.SYS: genau die Pfade angepasst" "cmp -s $W/soll.tmp $W/cs.neu"; ok "Sicherung CONFIG.RDB" "gleich CONFIG.RDB $W/cs.tmp"
    U=$(mdir -b $C ::/RD2 | sed 's|.*/RD2/||' | grep '^\(RDMAUS.COM\|RDKEYB.COM\|RDCD.COM\|RDUSB.SYS\|CWSDPMI.EXE\|.*KBD\)$' | tr '\n' ' '); ok "alte Startdateien weg${U:+: $U}" "[ -z '$U' ]"
    mdel $C ::/IO.SYS; mcopy -o $C src/disk/fdkern/F32/KERNEL.SYS ::/KERNEL.SYS
    python3 - $HD <<'PY'
import sys
v = open('obj/sys/fat16com.bin', 'rb').read(); f = open(sys.argv[1], 'r+b'); f.seek(32256); p = bytearray(f.read(512))
assert p[0x36:0x3B] == b'FAT16', 'keine FAT16-Partition'
p[0:3] = v[0:3]; p[0x3E:0x200] = v[0x3E:0x200]; p[0x24] = 0x80; f.seek(32256); f.write(p)
PY
    rm -f $S; SER=$W/com1c.txt; rm -f $SER; touch $SER
    timeout 120 qemu-system-i386 -cpu pentium -m 4 -display none -no-reboot -drive file=$HD,format=raw,if=ide,index=0 -boot c -serial file:$SER -monitor unix:$S,server,nowait >/dev/null 2>&1 & QP=$!
    B=0; for i in $(seq 60); do sleep 1; Q "screendump $W/c.ppm"; python3 -c "from PIL import Image; import sys; sys.exit(0 if Image.open('$W/c.ppm').size==(640,480) else 1)" 2>/dev/null && { B=1; break; }; done
    sleep 4; Q "screendump $W/c.ppm"; python3 -c "from PIL import Image; Image.open('$W/c.ppm').save('$W/c.png')"; Q quit; wait $QP 2>/dev/null
    ok "startet ohne Diskette von C: bis zur Oberflaeche" "[ $B = 1 ]"
  else
    ok "CONFIG.SYS unveraendert (zu gross)" "cmp -s $W/cs.tmp $W/cs.neu"
    for f in RDMAUS.COM RDKEYB.COM DE.KBD RDUSB.SYS; do ok "$f bleibt auch direkt in RD2, neue Fassung" "gleich RD2/$f $N/RD2/$f"; done
    ok "AUTOEXEC.BAT unveraendert" "gleich AUTOEXEC.BAT $W/ae.tmp"
  fi
[ $F = 0 ] && echo "Fall $fall: alles ok"; exit $F
