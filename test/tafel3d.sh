#!/bin/bash
# 3D-Testtafel und Demo (apps/tafel3d, docs/RD3D.md) mit dem Software-Treiber: Tafel und Retro-PC mit allen Effekten in RD2 (QEMU) muessen
# aussehen wie unter Linux gezeichnet; dazu Fenster, 320x200 und das Beispiel WUERFEL. Den Umfang prueft r3kern.sh.
cd "$(dirname "$0")/.."; F=0; T=obj/taf; S=src/rd3d; export PATH=$PATH:/usr/sbin
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 -c "import shutil,os; shutil.rmtree('$T', True); os.makedirs('$T/l'); os.makedirs('$T/v')"
gcc -O2 -g -DR3HOST -fsanitize=address,undefined -fno-strict-aliasing -w -Itest/rd3d -Iapps/tafel3d -I$S -o $T/thost -x c test/rd3d/thost.c $S/KERN.C $S/SOFT.C $S/LIB.C $S/MATHE.C -lm || exit 1
ok "Linux: alle Bilder ohne Speicherfehler" "$T/thost $T/l out/SYS8.FNT > $T/l.txt 2>&1 && ! grep -q 'runtime error\|ERROR' $T/l.txt && [ \$(ls $T/l | wc -l) = 11 ]"
ok "Linux: ebenso mit dem Umfang einer Voodoo 1" "$T/thost $T/v out/SYS8.FNT 1F7 > $T/v.txt 2>&1 && ! grep -q 'runtime error\|ERROR' $T/v.txt"
mkdir -p $T/p; gcc -O2 -DR3HOST -DR3POOL -fno-strict-aliasing -w -Itest/rd3d -Iapps/tafel3d -I$S -o $T/phost -x c test/rd3d/thost.c $S/KERN.C $S/SOFT.C $S/LIB.C $S/MATHE.C -lm || exit 1
ok "Linux: mit der Speicherverwaltung des Kerns (hoechstens 32 Bloecke) dieselben Bilder, auch mit 200 Texturen" "$T/phost $T/p out/SYS8.FNT > $T/p.txt 2>&1 && ! grep -q ERROR $T/p.txt && diff -r $T/l $T/p && cmp $T/p/e8.ppm $T/p/e8b.ppm"
for e in e2 e3 e4 e5; do ok "Voodoo-1-Umfang: PC mit Effekt ${e#e} gleich (Ersatzwege)" "python3 - $T $e <<'P'
import sys
from PIL import Image, ImageChops
T,e=sys.argv[1:]; d=ImageChops.difference(Image.open(f'{T}/l/{e}.ppm'),Image.open(f'{T}/v/{e}.ppm')); sys.exit(max(x[1] for x in d.getextrema())>6)
P"; done
lauf() {   # $1 com1-Datei, dann je Lauf "Argumente Name"; W = WUERFEL
  local c=$1 a; shift; { printf '@echo off\r\nA:\\RD2\\CWSDPMI.EXE -p\r\n'; for a in "$@"; do if [ $a = W ]; then printf 'A:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\WUERFEL.EXE T\r\n'; else printf 'A:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\TAFEL3D.EXE %s\r\nREN C:\\TAFEL.RAW %s.RAW\r\n' ${a%:*} ${a#*:}; fi; done; printf 'A:\\FDAPM.COM POWEROFF\r\n'; } > $T/ae.txt
  FMT=1440 NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ')" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1; printf '[System]\r\nGrafik=VESA\r\n' > $T/RD2.INI
  mcopy -o -i $T/a.img out/CWSDPMI.EXE out/RD32.MOD out/RD3D.M32 out/SOFT3D.3DT out/RD3DE.M32 out/SOFT3DE.3DT out/TAFEL3D.EXE out/WUERFEL.EXE out/VESA.DRV $T/RD2.INI ::/RD2/
  timeout 240 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 -drive file=$T/hd.img,format=raw,if=ide,index=0 -boot a -serial file:$T/$c >/dev/null 2>&1; }
bash tools/mkhd.sh $T/hd.img >/dev/null; lauf com1.txt TSL:T E8SL:E; lauf com2.txt FPSL:F KPSL:K E8KZ:X W
mcopy -n -o -i $T/hd.img@@32256 "::/?.RAW" $T/ 2>/dev/null
gross() { [ "$(stat -c %s $T/$1.RAW 2>/dev/null)" = $2 ]; }
ok "RD2: Tafel 640x480 gezeichnet" "gross T 921600"
ok "RD2: PC mit allen Effekten gleich wie unter Linux (ohne Schrift)" "python3 - $T <<'P'
import sys
from PIL import Image, ImageChops
T=sys.argv[1]; b=(130,130,640,450); d=ImageChops.difference(Image.open(T+'/l/e8.ppm').crop(b),Image.frombytes('RGB',(640,480),open(T+'/E.RAW','rb').read()).crop(b)); n=sum(1 for q in zip(*[iter(d.tobytes())]*3) if max(q)>8); print('       Punkte mit Unterschied:',n); sys.exit(n>200)
P"
ok "RD2: im Fenster 320x240 und Vollbild 320x200 steht der PC im Bild" "gross F 230400 && gross K 192000 && python3 - $T <<'P'
import sys
from PIL import Image
T=sys.argv[1]
for n,h in (('F',240),('K',200)):
    b=Image.frombytes('RGB',(320,h),open(T+'/'+n+'.RAW','rb').read()).crop((60,30,240,h-30)); k=sum(1 for q in zip(*[iter(b.tobytes())]*3) if max(q)>100)
    print('       helle Punkte',n,k)
    if k<4000: sys.exit(1)
P"
z() { tr -d '\r' < $T/$1 | grep -ac "$2"; }
ok "Stufe 2 zaehlt Bilder je Sekunde" "[ \$(z com2.txt 'Zehntelbilder je s') = 1 ]"
ok "WUERFEL laeuft, jedes Mal Speicher vollstaendig zurueck" "[ \$(z com2.txt 'WUERFEL: Ende') = 1 ] && [ \$(z com1.txt 'Speicher vollstaendig zurueck') = 2 ] && [ \$(z com2.txt 'Speicher vollstaendig zurueck') = 4 ]"
rm -f $T/*.img
[ $F = 0 ] && echo "tafel3d: alles ok"; exit $F
