#!/bin/bash
# Steuerelemente TABELLE, BAUM, LEISTE (RDLISTE.MOD, API 2.6) mit LISTTEST.EXE: Pruefung ueber Nachrichten, Tastatur, Maus, VGA und CGA.
# Bilder obj/listen_*.ppm, Referenzen test/ref/listen_*.png.
cd "$(dirname "$0")/.."
IMG=obj/listen.img; SER=obj/listen_com1.txt; SOCK=/tmp/qmon_listen.sock; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
waitn() { for i in $(seq 200); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c -- "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; return 1; }
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
hat() { tr -d '\r' < $SER | grep -qF -- "$1"; }
geh() {   # Zeiger auf Bildpunkt x y: RDMAUS 1 Punkt je Einheit waagrecht, 0,5 senkrecht
  local x=$1 y=$(($2 * 2)) a=() dx dy
  Q "mouse_move -400 -400" sleep0.15 "mouse_move -400 -400" sleep0.15 "mouse_move -400 -400" sleep0.15 "mouse_move -400 -400" sleep0.3
  while [ $x -gt 0 ] || [ $y -gt 0 ]; do dx=$((x>120?120:x)); dy=$((y>120?120:y)); a+=("mouse_move $dx $dy" sleep0.1); x=$((x-dx)); y=$((y-dy)); done; Q "${a[@]}" sleep0.4; }
klick() { geh $1 $2; Q "mouse_button 1" sleep0.2 "mouse_button 0" sleep0.4; }
printf '@echo off\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\LISTTEST.EXE P\nA:\\RD2\\RD2.EXE /NOMAUS /CGA A:\\RD2\\LISTTEST.EXE P\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_listen.txt
bash tools/mkdisk.sh $IMG obj/ae_listen.txt >/dev/null 2>&1 || exit 1
mcopy -o -i $IMG out/RDMAUS.COM ::/; rm -f $SER $SOCK obj/listen_*.ppm; touch $SER
timeout 200 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
tasten() { Q "sendkey kp_2" sleep0.3 "sendkey kp_3" sleep0.4 "sendkey shift-kp_2" sleep0.3 "sendkey shift-kp_2" sleep0.4 "sendkey spc" sleep0.3 "sendkey tab" sleep0.4 "sendkey kp_2" sleep0.3 "sendkey kp_2" sleep0.3 "sendkey kp_2" sleep0.3 "sendkey kp_6" sleep0.8 "screendump obj/listen_1_$1.ppm"; }
if waitn "LISTTEST: bereit" 1; then sleep 1; tasten vga; Q "sendkey kp_7" sleep0.3 "sendkey kp_4" sleep0.6 "sendkey tab" sleep0.3
  klick 100 80; sleep 0.5; klick 70 80; klick 137 80; sleep 0.5; klick 400 80; klick 540 106; klick 300 160; Q "mouse_button 1" sleep0.1 "mouse_button 0" sleep0.1 "mouse_button 1" sleep0.1 "mouse_button 0" sleep0.5 "screendump obj/listen_2_vga.ppm" "sendkey esc"
  waitn "LISTTEST: bereit" 2 && sleep 1 && tasten cga && Q "sendkey esc"; fi
wait $QP
ok "Pruefung ueber Nachrichten, VGA und CGA" "[ \$(grep -c 'geprueft, Fehler 0x00000000' $SER) = 2 ] && ! hat 'LISTTEST: FEHLER'"
ok "Auswahl mit Umschalt und Leertaste" "hat 'gewaehlt 0x0003' && hat 'gewaehlt 0x0002'"
ok "Baum: auf- und zuklappen" "hat 'LISTTEST: auf 0x00000003' && hat 'LISTTEST: zu 0x00000000'"
ok "Leiste: Knopf, grauer Knopf bleibt still, Textfeld" "hat 'LISTTEST: Knopf vor' && ! hat 'Knopf zurueck' && hat 'LISTTEST: Textfeld'"
ok "Tabelle: Spaltenkopf, Doppelklick" "hat 'LISTTEST: Kopf 0x00000001' && hat 'LISTTEST: geoeffnet'"
ok "Speicher vollstaendig zurueck" "[ \$(grep -c 'Speicher vollstaendig zurueck' $SER) = 2 ]"
for b in 1_vga 2_vga 1_cga; do python3 test/bildvergleich.py obj/listen_$b.ppm test/ref/listen_$b.png || F=1; done
exit $F
