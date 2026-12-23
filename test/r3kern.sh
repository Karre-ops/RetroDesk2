#!/bin/bash
# RD3D (docs/RD3D.md): Kern RD3D.M32 und Software-Treiber SOFT3D.3DT. 24 Szenen (test/rd3d/SZENEN.C) werden auf dem Entwicklungsrechner
# (gcc mit Speicherpruefung) und in RD2 (QEMU) gezeichnet: jedes Bild muss Byte fuer Byte gleich sein. Dazu die Ersatzwege: Die Software
# tut so, als koennte sie nur, was eine Voodoo 1 kann (3DMaske=1F7): zwei Durchgaenge muessen dasselbe Bild ergeben.
cd "$(dirname "$0")/.."; F=0; T=obj/r3k; S=src/rd3d; export PATH=$PATH:/usr/sbin
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 -c "import shutil,os; shutil.rmtree('$T', True); [os.makedirs('$T/'+d) for d in ('a','v','f','m','g','n')]"
gcc -O1 -g -DR3HOST -fsanitize=address,undefined -fno-strict-aliasing -w -Itest/rd3d -I$S -o $T/host -x c test/rd3d/host.c $S/KERN.C $S/SOFT.C $S/LIB.C $S/MATHE.C -lm || exit 1
ok "Linux: 24 Szenen, keine Speicherfehler" "$T/host $T/a > $T/a.txt 2>&1 && ! grep -q 'runtime error\|ERROR' $T/a.txt && [ \$(ls $T/a | wc -l) = 24 ]"
ok "Linux: Ersatzwege laufen ohne Speicherfehler" "$T/host $T/v 1F7 > $T/v.txt 2>&1 && ! grep -q 'runtime error\|ERROR' $T/v.txt"
vgl() {   # $1 Ordner a  $2 Ordner b  $3 Szenen, die abweichen duerfen
python3 - "$T/$1" "$T/$2" "$3" <<'P'
import sys, os
a, b, w = sys.argv[1:4]; w = w.split(); s = 0
def lies(o, n):
    p = '%s/%02d.ppm' % (o, n)
    return open(p, 'rb').read()[15:] if os.path.exists(p) else open('%s/R%02d.RAW' % (o, n), 'rb').read()
for n in range(24):
    try: g = lies(a, n) == lies(b, n)
    except OSError: g = False
    if not g and str(n) not in w: print('       Szene', n, 'weicht ab'); s = 1
sys.exit(s)
P
}
ok "Voodoo-1-Umfang: gleiches Bild (ausser trilinear, Stencil, DOT3)" "vgl a v '6 17 19'"
lauf() {   # $1 Ordner  $2 Argument  $3 Grafik  $4 INI  $5 CPU  $6 Zeit
  bash tools/mkhd.sh $T/hd.img >/dev/null; printf '@echo off\r\nA:\\RD2\\CWSDPMI.EXE -p\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\R3TEST.EXE %s\r\nA:\\FDAPM.COM POWEROFF\r\n' "$2" > $T/ae.txt
  FMT=1440 NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ')" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1; printf "[System]\r\nGrafik=$3\r\n$4" > $T/RD2.INI
  mcopy -o -i $T/a.img out/CWSDPMI.EXE out/RD32.MOD out/RD3D.M32 out/SOFT3D.3DT out/R3TEST.EXE out/VGA16.DRV out/VESA.DRV $T/RD2.INI ::/RD2/; rm -f $T/$1/com1.txt
  timeout $6 qemu-system-i386 -cpu $5 -m 16 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 -drive file=$T/hd.img,format=raw,if=ide,index=0 -boot a -serial file:$T/$1/com1.txt >/dev/null 2>&1
  for n in $(seq -w 0 23); do mcopy -n -o -i $T/hd.img@@32256 ::/R$n.RAW $T/$1/ 2>/dev/null; done; }
h() { tr -d '\r' < $T/$1/com1.txt | grep -aq "$2"; }
lauf f "" VESA "" pentium 120
ok "RD2, Fenster: alle Szenen gleich wie unter Linux" "vgl a f ''"
ok "Speicher vollstaendig zurueck" "h f 'R3TEST: Ende' && h f 'Speicher vollstaendig zurueck'"
lauf m "" VESA '3DMaske=1F7\r\n' pentium 120
ok "RD2, Ersatzwege wie unter Linux" "vgl v m ''"
lauf n "" VGA16 "" "486,-fpu" 300
ok "ohne 387, 16 Farben: hoechstens kleine Abweichungen" "python3 - $T <<'P'
import sys
T=sys.argv[1]; s=0
for n in range(24):
    try: b=open('%s/n/R%02d.RAW'%(T,n),'rb').read()
    except OSError: print('       Szene',n,'fehlt'); s=1; continue
    a=open('%s/a/%02d.ppm'%(T,n),'rb').read()[15:]; d=sum(1 for x,y in zip(a,b) if abs(x-y)>8)
    if d>600: print('       Szene',n,d,'Werte'); s=1
sys.exit(s)
P"
lauf g "V" VESA "" pentium 200
ok "Vollbild 640x480: laeuft durch, Schreibtisch und Speicher zurueck" "h g 'R3TEST: Ende' && h g 'Speicher vollstaendig zurueck'"
ok "Vollbild: verkleinert dasselbe Bild wie das Fenster" "python3 - $T <<'P'
import sys
from PIL import Image, ImageChops, ImageStat
T=sys.argv[1]; s=0
for n in (3,9,15,21):
    a=Image.open('%s/a/%02d.ppm'%(T,n)).convert('RGB'); b=Image.frombytes('RGB',(640,480),open('%s/g/R%02d.RAW'%(T,n),'rb').read()).resize((320,240),Image.BOX)
    m=sum(ImageStat.Stat(ImageChops.difference(a,b)).mean)/3
    if m>4: print('       Szene',n,round(m,1)); s=1
sys.exit(s)
P"
rm -f $T/*.img
[ $F = 0 ] && echo "RD3D-Kern: alles ok"; exit $F
