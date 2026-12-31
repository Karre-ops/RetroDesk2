#!/bin/bash
# Fenster (Checkliste Punkt 2, VGA, PS/2-Maus mit RDMAUS): Ordner A:\ oeffnen, an der Ecke rechts unten
# groesser ziehen, mit dem Feld rechts im Titel minimieren, mit Alt+Tab zurueckholen, noch einmal minimieren
# und mit Alt+F6 (jedes BIOS) zurueckholen. 26.10.: Felder rechts _ Viereck X; Viereck maximiert, Doppelklick auf den
# Titel stellt die alte Groesse her; minimiert wird unten links geparkt, Klick darauf holt es zurueck. QEMU-Einheit = 3 Pixel waagrecht, 1,5 senkrecht; Wege ab (0,0).
# Bilder obj/fen_{gross,min,tab}.ppm.
cd "$(dirname "$0")/.."
IMG=obj/fen.img; SER=obj/fen_com1.txt; SOCK=/tmp/qmon_fen.sock
printf '@echo off\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_fen.txt
FMT=720 bash tools/mkdisk.sh $IMG obj/ae_fen.txt >/dev/null || exit 1
mcopy -i $IMG out/RDMAUS.COM ::/
rm -f $SER $SOCK obj/fen_*.ppm; touch $SER
timeout 400 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_fen.py
Q() { python3 obj/qmon_fen.py "$@"; }
waitn() { for i in $(seq 400); do [ "$(tr -d '\r' < $SER | grep -c "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1'"; return 1; }
null() { Q "mouse_move -400 -400" sleep0.2 "mouse_move -400 -400" sleep0.2 "mouse_move -400 -400" sleep0.2 "mouse_move -400 -400" sleep0.4; }   # RDMAUS: 0,5 Pixel je Einheit senkrecht, daher 4 Schritte
geh() {   # RDMAUS: 3 Mickeys je CTMOUSE-Einheit; in Schritten bis 150, grosse Spruenge kommen in QEMU nicht ganz an
  local x=$(($1*3)) y=$(($2*3)) a=() dx dy
  while [ $x -gt 0 ] || [ $y -gt 0 ]; do dx=$((x>150?150:x)); dy=$((y>150?150:y)); a+=("mouse_move $dx $dy" sleep0.1); x=$((x-dx)); y=$((y-dy)); done
  null; Q "${a[@]}" sleep0.5; }
ok=1
waitn "SHELL: bereit" 1 && sleep 3 && Q "sendkey ret"
waitn 'SHELL: Ordner A:\\ ' 1 && sleep 2 && Q "screendump obj/fen_auf.ppm"
if [ -n "$NUR_AUF" ]; then geh ${ECKE:-121 185}; Q "mouse_button 1" sleep0.4 "mouse_move 30 30" sleep0.4 "screendump obj/fen_zeig.ppm" "mouse_button 0"; sleep 2; Q "sendkey alt-f4" sleep1 "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"; wait $QP; exit 0; fi
geh ${ECKE:-121 185}; Q "mouse_button 1" sleep0.4 "mouse_move 30 30" sleep0.3 "mouse_move 30 30" sleep0.3 "mouse_move 30 30" sleep0.5 "mouse_button 0"
waitn "SHELL: Groesse" 2 && sleep 2 && Q "screendump obj/fen_gross.ppm"
geh ${MAXI:-143 41}; Q "mouse_button 1" sleep0.2 "mouse_button 0"
waitn "SHELL: Groesse" 3 && sleep 2 && Q "screendump obj/fen_max.ppm"
geh ${TITEL:-110 19}; Q "mouse_button 1" sleep0.12 "mouse_button 0" sleep0.12 "mouse_button 1" sleep0.12 "mouse_button 0"
waitn "SHELL: Groesse" 4 && sleep 2
geh ${MINI:-137 41}; Q "mouse_button 1" sleep0.2 "mouse_button 0"
waitn "SHELL: Groesse 0x00000000" 1 && sleep 2 && Q "screendump obj/fen_min.ppm"
Q "sendkey alt-tab"
waitn "SHELL: aktiv" 1 && sleep 2 && Q "screendump obj/fen_tab.ppm"
geh ${MINI:-137 41}; Q "mouse_button 1" sleep0.2 "mouse_button 0"
waitn "SHELL: Groesse 0x00000000" 2 && sleep 1.5
geh ${PARK:-17 313}; Q "mouse_button 1" sleep0.2 "mouse_button 0"
waitn "SHELL: aktiv" 2 && sleep 1.5
geh ${MINI:-137 41}; Q "mouse_button 1" sleep0.2 "mouse_button 0"
waitn "SHELL: Groesse 0x00000000" 3 && sleep 1.5 && Q "sendkey alt-f6"
waitn "SHELL: aktiv" 3 && sleep 1.5
Q "sendkey alt-f4" sleep1.5 "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"
waitn "SHELL: Ende" 1 || ok=0
wait $QP
L=$(tr -d '\r' < $SER)
echo "$L" | grep -E "SHELL: (Groesse|aktiv|Ende)|RD2: (alle|Speicher voll|Fehler)"
chk() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; ok=0; fi; }
G=$(echo "$L" | grep "SHELL: Groesse" | sed -n 2p | awk '{print $NF}')   # vorher Client etwa 302 x 215; die erste Meldung kommt mit der Menuezeile (21.12.2026)
chk "Groesse geaendert ($G), breiter und hoeher" "[ -n \"$G\" ] && [ \$(( ($G & 0xFFFF) > 340 && ($G >> 16) > 225 )) = 1 ]"
M=$(echo "$L" | grep "SHELL: Groesse" | sed -n 3p | awk '{print $NF}'); Z=$(echo "$L" | grep "SHELL: Groesse" | sed -n 4p | awk '{print $NF}')
chk "maximiert ($M), fast ganzer Schirm"     "[ -n \"$M\" ] && [ \$(( ($M & 0xFFFF) > 600 && ($M >> 16) > 380 )) = 1 ]"
chk "Doppelklick auf den Titel: alte Groesse ($Z)" "[ \"$Z\" = \"$G\" ]"
chk "minimiert (M_SIZE SIZE_MIN), dreimal"  "[ \$(echo \"\$L\" | grep -c 'SHELL: Groesse 0x00000000') -ge 3 ]"
chk "Alt+Tab, Klick auf den Parkplatz, Alt+F6 holen es zurueck" "[ \$(echo \"\$L\" | grep -c 'SHELL: aktiv') -ge 3 ]"
chk "Speicher vollstaendig zurueck"         "echo \"\$L\" | grep -q 'Speicher vollstaendig zurueck'"
for b in gross max min tab; do python3 test/bildvergleich.py obj/fen_$b.ppm test/ref/fen_$b.png || ok=0; done
[ $ok = 1 ] && echo "Fenster: alles ok" || { echo "Fenster: FEHLER"; exit 1; }
