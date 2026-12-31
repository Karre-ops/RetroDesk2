#!/bin/bash
# Desktop (SHELL.EXE Teil 1) auf CGA und VGA mono (QEMU), nur Tastatur. Bildschirmfotos
# obj/desk{1..6}_*.ppm, Vergleich mit test/ref/desk*_*.png:
#   1 Schreibtisch mit Laufwerk A:   2 Ordner A:\   3 Ordner A:\RD2\ (Symbole, Rollbalken)
#   4 Menue "RD" (Alt+Leertaste)     5 Info          6 Rueckfrage Beenden
cd "$(dirname "$0")/.."
. test/gemein.inc; gezaehlt "$@"
IMG=obj/desk.img; SER=obj/desk_com1.txt; SOCK=/tmp/qmon_desk.sock
cat > obj/ae_desk.txt <<'AE'
@echo off
A:\RD2\RD2.EXE /NOMAUS /CGA A:\RD2\SHELL.EXE
if exist A:\RD2\RD2.STA del A:\RD2\RD2.STA
A:\RD2\RD2.EXE /NOMAUS /VGA A:\RD2\SHELL.EXE
A:\FDAPM.COM POWEROFF
AE
bash tools/mkdisk.sh $IMG obj/ae_desk.txt || exit 1
rm -f $SER $SOCK obj/desk?_*.ppm
timeout 300 qemu-system-i386 -m 1 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_desk.py
Q() { python3 obj/qmon_desk.py "$@"; }
waitn() { for i in $(seq 600); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c "$1" || true)" -ge "$2" ] 2>/dev/null && return 0; sleep 0.2; done; return 1; }
for n in 1 2; do
  K=$([ $n = 1 ] && echo cga || echo vga)
  waitn "SHELL: bereit" $n || { echo "FEHLER: Shell kommt nicht"; break; }; sleep 3
  Q "screendump obj/desk1_$K.ppm" sleep0.3 "sendkey ret"
  waitn 'SHELL: Ordner A:\\ ' $n || { echo "FEHLER: Ordner A: kommt nicht"; break; }; sleep 3
  Q "screendump obj/desk2_$K.ppm" sleep0.3 "sendkey ret"
  waitn 'SHELL: Ordner A:\\RD2\\ ' $n || { echo "FEHLER: Ordner RD2 kommt nicht"; break; }; sleep 4
  Q "sendkey kp_6" sleep0.3 "sendkey kp_2" sleep0.5 "screendump obj/desk3_$K.ppm" sleep0.3 "sendkey alt-spc" sleep1 "screendump obj/desk4_$K.ppm" sleep0.3 "sendkey i"; sleep 2
  Q "screendump obj/desk5_$K.ppm" sleep0.3 "sendkey ret" sleep1 "sendkey alt-spc" sleep0.8 "sendkey b"; sleep 2
  Q "screendump obj/desk6_$K.ppm" sleep0.3 "sendkey alt-e" sleep0.5 "sendkey ret"
  waitn "SHELL: Ende" $n || { echo "FEHLER: Shell endet nicht"; break; }
done
wait $QP
tr -d '\r' < $SER | grep -E "SHELL|RD2: (Speicher|SPEICHER|alle|Fehler|Modul)"
# desk5 (Info): CPU mit Takt und Speicher wechseln mit Rechner, Bau und Kern: im Bild ausgeblendet, dafuer gelesen und auf Sinn geprueft
python3 - <<'PY'
import os, re, sys
sys.path.insert(0, 'test')
from bildtext import lies
def kb(t):
    m = re.fullmatch(r'\s*(\d+) (KB|MB)', t); return int(m[1]) * (1024 if m[2] == 'MB' else 1) if m else -1
for k, h, y0 in (('cga', 8, 43), ('vga', 16, 125)):
    p = 'obj/desk5_%s.ppm' % k
    if not os.path.exists(p): print('FEHLER kein Bild ' + p); continue
    cpu, fpu, ges, frei, unten = [lies(p, 308, y0 + i * h, 28) for i in range(5)]
    g, f, u = kb(ges), kb(frei), kb(unten); t = '%s: CPU "%s", RAM %s, frei %s, unter 640 KB %s' % (k, cpu, ges.strip(), frei.strip(), unten.strip())
    print(('ok     ' if re.fullmatch(r'[A-Z0-9][A-Za-z0-9 +/-]*, ca\. [1-9]\d* MHz', cpu) and 0 < u <= f <= g and u <= 640 else 'FEHLER ') + t)
PY
export BV_MASKE="desk5_vga:304,125,548,141;desk5_vga:304,157,548,205;desk5_cga:304,86,548,101;desk5_cga:304,118,548,165"
for k in cga vga; do for b in 1 2 3 4 5 6; do python3 test/bildvergleich.py obj/desk${b}_$k.ppm test/ref/desk${b}_$k.png; done; done
