#!/bin/bash
# Dateimanager RDDATEI.EXE (Baum + Liste, Laufwerke und FTP), Stufe 1. Drei Laeufe in QEMU:
# A Tastatur, VGA und CGA, Rechner mit nur 512 KB: Auswahl, Ebene hoeher, Ordner mit 620 Dateien, Sortieren, Zurueck, FTP (test/ftpserver.py), Trennen.
# B Schreibtisch mit Maus: Start aus dem Ordnerfenster, Klick im Baum, Spaltenkopf, Trenner ziehen, Doppelklick, Datei ueber die Shell.
# C Flackern: gebremste CPU (-icount), beim Blaettern viele Bilder; die Liste darf in keinem leer sein.
# Ohne Argument alle, sonst z. B. "A C". Bilder obj/dat_*.ppm, Referenzen test/ref/dat_*.png.
cd "$(dirname "$0")/.."
[ -z "$KERN32" ] || export BV_MASKE="dat_6_vga:368,192,426,207;dat_6_vga:190,240,609,320;dat_6_cga:368,152,426,175;dat_6_cga:190,205,609,287;dat_8b_vga:580,304,609,320;dat_8b_vga:12,444,110,460"   # Lader als KERNEL.SYS und zusaetzlich RDKERN.SYS: andere Reihenfolge, eine Zeile mehr
LAEUFE=${*:-A B C}; D=obj/dat; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
waitn() { for i in $(seq 400); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c -- "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; return 1; }
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
hat() { tr -d '\r' < $SER | grep -qF -- "$1"; }
qemu() { rm -f $SER $SOCK; touch $SER; timeout 300 qemu-system-i386 -m 1 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait "$@" >/dev/null 2>&1 & QP=$!; }
rm -rf $D; mkdir -p $D/T1/SUB/TIEF $D/T1/ANDERE $D/VIELE $D/ftp/pub/tief $D/ftp/leer
python3 - $D <<'PY'
import os, sys
d = sys.argv[1]
for i in range(620): open(f'{d}/VIELE/D{i:04d}.DAT', 'wb').write(b'x' * (i % 37))
for n, g in (('HOCH.TXT', 5000), ('BRIEF.DOC', 1234), ('SPIEL.EXE', 70000), ('START.BAT', 20)): open(f'{d}/T1/{n}', 'wb').write(b'a' * g)
open(f'{d}/T1/SUB/TIEF/UNTEN.TXT', 'w').write('x'); open(f'{d}/BRIEF.TXT', 'w').write('Hallo\r\n')
open(f'{d}/ftp/LIESMICH.TXT', 'w').write('hallo\n'); open(f'{d}/ftp/pub/ein sehr langer Dateiname.txt', 'w').write('xy')
open(f'{d}/RD2.INI', 'wb').write(b'[Netz]\r\nDHCP=1\r\n[FTP]\r\nServer=10.0.2.2\r\nPort=2122\r\nBenutzer=retro\r\nKennwort=geheim\r\n')
for w, o, f in os.walk(d, topdown=False):
    for n in o + f: os.utime(os.path.join(w, n), (1790000000, 1790000000))
PY
platte() {   # $1 AUTOEXEC: Testdiskette 1,44 MB mit T1, VIELE, BRIEF.TXT und FTP-Einstellung
  FMT=1440 bash tools/mkdisk.sh $IMG $1 >/dev/null || exit 1
  mcopy -m -s -i $IMG $D/T1 $D/VIELE $D/BRIEF.TXT ::/; mcopy -o -i $IMG $D/RD2.INI ::/RD2/RD2.INI; }
stempel() {   # Datum aller Eintraege im Hauptverzeichnis fest (sonst aendern sich die Bilder mit jedem Bau)
  python3 - $IMG <<'PY'
import sys
f = open(sys.argv[1], 'r+b')
for i in range(224):
    f.seek(19 * 512 + i * 32); e = f.read(32)
    if e[0] and e[0] != 0xE5 and not e[11] & 8: f.seek(19 * 512 + i * 32 + 22); f.write(bytes.fromhex('a0718a5c'))   # 10.04.2026 14:13
PY
}
bild() { python3 -c "
import sys; from PIL import Image, ImageDraw
b = Image.open(sys.argv[1]).convert('RGB'); w, h = b.size; y = 440 if h == 480 else 366
ImageDraw.Draw(b).rectangle((500, y + 4, 620, y + 20), fill='white'); b.save(sys.argv[1])" obj/dat_$1.ppm && python3 test/bildvergleich.py obj/dat_$1.ppm test/ref/dat_$1.png || F=1; }   # freier Platz haengt vom Bau ab

if [[ " $LAEUFE " == *" A "* ]]; then
IMG=obj/dat_a.img; SER=obj/dat_a_com1.txt; SOCK=/tmp/qmon_dat_a.sock; rm -f obj/dat_[1-6]_*.ppm
printf '@echo off\nrem RDTCP.MOD DATFTP.MOD\nA:\\KB512.COM\nA:\\NE2000.COM 0x60 3 0x300\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\RDDATEI.EXE T A:\\T1\\\nA:\\RD2\\RD2.EXE /NOMAUS /CGA A:\\RD2\\RDDATEI.EXE T A:\\T1\\\nA:\\FDAPM.COM POWEROFF\n' > $D/ae_a.txt
platte $D/ae_a.txt; mcopy -o -i $IMG test/qemu/pkt/NE2000.COM ::/; nasm -f bin -o obj/KB512.COM test/m512/KB512.ASM && mcopy -o -i $IMG obj/KB512.COM ::/; stempel
python3 test/ftpserver.py $D/ftp 2122 > obj/dat_a_host.txt 2>&1 & HP=$!
qemu -netdev user,id=n0 -device ne2k_isa,iobase=0x300,irq=3,netdev=n0
for v in 1 2; do K=$([ $v = 1 ] && echo vga || echo cga)
  waitn "DATEI: bereit" $v || break; sleep 1
  Q "sendkey kp_2" sleep0.3 "sendkey kp_2" sleep0.3 "sendkey shift-kp_2" sleep0.6 "screendump obj/dat_1_$K.ppm" "sendkey backspace"
  waitn 'DATEI: Ordner A:\\$' $v || break; sleep 0.5; Q "sendkey v" sleep0.5 "sendkey ret"
  waitn "DATEI: Eintraege 620" $v || break; sleep 0.5; Q "sendkey kp_3" sleep0.5 "sendkey kp_3" sleep0.5 "sendkey kp_2" sleep0.5 "screendump obj/dat_2_$K.ppm"
  Q "sendkey alt-a" sleep0.8 "screendump obj/dat_3_$K.ppm" "sendkey g"; waitn "DATEI: Sortierung 2" $v || break; sleep 0.5; Q "sendkey ctrl-a"; waitn "DATEI: markiert 620" $v; sleep 0.5; Q "screendump obj/dat_4_$K.ppm" "sendkey alt-left"
  waitn 'DATEI: Ordner A:\\$' $((v * 2)) || break; sleep 0.5; Q "sendkey alt-n" sleep0.8 "sendkey v"
  waitn "DATEI: Ordner /$" $((v * 2 - 1)) || break; sleep 0.5; Q "sendkey p" sleep0.4 "sendkey ret"
  waitn "DATEI: Ordner /pub" $v || break; sleep 1; Q "screendump obj/dat_5_$K.ppm" "sendkey backspace"
  waitn "DATEI: Ordner /$" $((v * 2)) || break; sleep 0.5; Q "sendkey alt-n" sleep0.8 "sendkey t"
  waitn "DATEI: Status Verbindung getrennt" $v || break; sleep 1; Q "screendump obj/dat_6_$K.ppm" "sendkey alt-x"
done
wait $QP; kill $HP 2>/dev/null; wait $HP 2>/dev/null
ok "A: beide Laeufe bis Ende, Speicher vollstaendig zurueck" "[ \$(grep -c 'DATEI: Ende' $SER) = 2 ] && [ \$(grep -c 'Speicher vollstaendig zurueck' $SER) = 2 ]"
GR=350; [ -z "$KERN32" ] || GR=440   # der DOS-freie Kern belegt unten weniger; mit 640 KB waeren es 554
ok "A: nur 512 KB: unter $GR KB frei fuer RD2" "[ \$((16#\$(tr -d '\r' < $SER | grep 'RD2: Speicher frei' | tail -1 | sed 's/.*0x//'))) -lt \$((GR * 1024)) ]"
ok "A: 620 Dateien ganz gelesen und geordnet" "hat 'DATEI: erster D0000.DAT' && hat 'DATEI: letzter D0619.DAT'"
ok "A: nach Groesse geordnet (kleinste zuerst, dann Name)" "tr -d '\r' < $SER | grep -B1 'Sortierung 2' | grep -q 'letzter D0591.DAT'"
ok "A: FTP angemeldet, /pub, langer Name" "hat 'DATEI: letzter ein sehr langer Dateiname.txt'"
ok "A: Kennwort steht nicht im Protokoll" "! hat geheim"
ok "A: nach dem Trennen wieder Laufwerk A:" "tr -d '\r' < $SER | grep -A8 'DATFTP: getrennt' | grep -q 'DATEI: Ordner A:'"
for K in vga cga; do for b in 1 2 3 4 5 6; do bild ${b}_$K; done; done
fi

if [[ " $LAEUFE " == *" B "* ]]; then
IMG=obj/dat_b.img; SER=obj/dat_b_com1.txt; SOCK=/tmp/qmon_dat_b.sock; rm -f obj/dat_[78]_*.ppm
printf '@echo off\nrem NOTIZ.EXE RDDATEI.EXE\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $D/ae_b.txt
platte $D/ae_b.txt; mcopy -i $IMG out/RDMAUS.COM ::/; mmd -i $IMG ::/00; mcopy -i $IMG out/RDDATEI.EXE ::/00/; stempel
geh() {   # Zeiger auf Bildpunkt x y: RDMAUS 1 Punkt je Einheit waagrecht, 0,5 senkrecht
  local x=$1 y=$(($2 * 2)) a=() dx dy
  Q "mouse_move -400 -400" sleep0.15 "mouse_move -400 -400" sleep0.15 "mouse_move -400 -400" sleep0.15 "mouse_move -400 -400" sleep0.3
  while [ $x -gt 0 ] || [ $y -gt 0 ]; do dx=$((x>120?120:x)); dy=$((y>120?120:y)); a+=("mouse_move $dx $dy" sleep0.1); x=$((x-dx)); y=$((y-dy)); done; Q "${a[@]}" sleep0.4; }
klick() { geh $1 $2; Q "mouse_button 1" sleep0.15 "mouse_button 0" sleep0.4; }
qemu
lauf_b() {   # Klickstellen im Fenster: Menuezeile im Fenster (21.12.2026) schiebt alles um 20 Punkte nach unten
  waitn "SHELL: bereit" 1 && sleep 2 && Q "sendkey ret"; waitn 'SHELL: Ordner A:\\ ' 1 && sleep 1.5 && Q "sendkey ret"
  waitn 'SHELL: Ordner A:\\00\\ ' 1 && sleep 1.5 && Q "sendkey kp_6" sleep0.4 "sendkey ret"; sleep 6
  Q "screendump obj/dat_7_vga.ppm"
  klick 70 200; sleep 4                           # Baum: A:, 00, RD2, T1, VIELE (Zeile 4)
  Q "screendump obj/dat_7b_vga.ppm"; klick 400 118; sleep 2                          # Kopf "Groesse"
  Q "screendump obj/dat_7c_vga.ppm"; geh 185 320; Q "mouse_button 1" sleep0.3 "mouse_move 30 0" sleep0.2 "mouse_move 30 0" sleep0.4 "mouse_button 0" sleep1 "screendump obj/dat_8_vga.ppm"
  klick 60 136; sleep 3; klick 290 200; Q "sendkey b" sleep0.4 "sendkey ret"; sleep 5   # BRIEF.TXT startet die Shell mit NOTIZ
  Q "screendump obj/dat_8b_vga.ppm" "sendkey esc"; sleep 1.5; Q "sendkey alt-f4"; sleep 2; Q "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"; }
lauf_b; waitn "RD2: alle Programme beendet" 1 || Q "screendump obj/dat_b_haengt.ppm"; pkill -P $QP 2>/dev/null; wait $QP
ok "B: Datei geht an die Shell (RD2_START)" "tr -d '\r' < $SER | grep -A1 'SHELL: Start' | grep -qF 'A:\\BRIEF.TXT'"
ok "B: Speicher vollstaendig zurueck" "hat 'Speicher vollstaendig zurueck'"
for b in 7b 7c 8 8b; do bild ${b}_vga; done
fi

if [[ " $LAEUFE " == *" C "* ]]; then
IMG=obj/dat_c.img; SER=obj/dat_c_com1.txt; SOCK=/tmp/qmon_dat_c.sock; rm -f obj/dat_c_*.ppm
printf '@echo off\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\RDDATEI.EXE T A:\\VIELE\\\nA:\\FDAPM.COM POWEROFF\n' > $D/ae_c.txt; platte $D/ae_c.txt
qemu -icount shift=${BREMSE:-9},sleep=on
if waitn "DATEI: bereit" 1; then sleep 2; QMON=$SOCK python3 - <<'PY' || F=1
import sys, time; sys.path.insert(0, 'test/qemu')
from qmon import mon
from PIL import Image
def bild(): mon('screendump obj/dat_c_x.ppm'); return Image.open('obj/dat_c_x.ppm').convert('1').crop((212, 110, 420, 420))   # Namen und Groessen
def schwarz(b): return sum(1 for v in b.convert('L').tobytes() if not v)
ruhe = schwarz(bild()); alle = []; anders = 0; alt = None
for k in range(12):
    mon('sendkey kp_3')
    for i in range(6):
        b = bild(); alle.append(schwarz(b)); anders += alt is not None and b.tobytes() != alt; alt = b.tobytes()
gut = min(alle) > 0.6 * ruhe and anders >= 15
print(('ok     ' if gut else 'FEHLER ') + 'C: %d Bilder beim Blaettern, %d verschieden, dunkelste Flaeche mindestens %d %% der ruhigen Liste' % (len(alle), anders, 100 * min(alle) // ruhe))
sys.exit(not gut)
PY
sleep 2; Q "sendkey alt-x"; fi   # Pause: die Taste ging sonst nach den Bild-ab verloren
wait $QP
fi
exit $F
