#!/bin/bash
# Joystick (sdk/JOY.C, JOYSTICK.EXE, docs/JOYSTICK.md). 0) Kern auf dem Entwicklungsrechner gegen nachgebildete Joysticks
# (analog, SideWinder 3D Pro, Precision Pro, Force Feedback Pro). 1) QEMU ohne Gameport -> JoyRead meldet 8 (RD_ERR_NOTSUP),
# haengt nicht; Anzeige mit festen Werten (T3) auf VGA und CGA. 2) DOSBox mit joysticktype=2axis (ohne echten Knueppel:
# Mitte, keine Taste) -> 0, x=y=0, Tasten 0; 300 Messungen ohne Ausfall (Ueberlauf des Zeitgebers); Protokoll.
cd "$(dirname "$0")/.."
F=0; SER=obj/joy_com1.txt; IMG=obj/joy.img; SOCK=/tmp/qmon_joy.sock
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
gcc -std=gnu11 -O1 -I test/joy -o obj/joy_kern test/joy/joy_kern.c -lm && timeout 60 obj/joy_kern > obj/joy_kern.txt; r=$?
grep FEHLER obj/joy_kern.txt; pr "Kern: $(tail -1 obj/joy_kern.txt)" "[ $r = 0 ]"
printf '@echo off\nA:\\RD2\\RD2.EXE /NOMAUS /CGA A:\\RD2\\JOYTEST.EXE\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\JOYSTICK.EXE T3\nA:\\RD2\\RD2.EXE /NOMAUS /CGA A:\\RD2\\JOYSTICK.EXE T3\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_joy.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') JOYTEST.EXE JOYSTICK.EXE" FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_joy.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
rm -f $SER $SOCK obj/joystick_*.ppm
timeout 120 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
Q() { QMON=$SOCK timeout 20 python3 test/qemu/qmon.py "$@"; }
waitn() { for i in $(seq 250); do [ "$(grep -c "$1" $SER 2>/dev/null || true)" -ge "$2" ] 2>/dev/null && return 0; sleep 0.2; done; return 1; }
waitn "JOYSTICK: Werte 2" 1 && { sleep 1; Q "screendump obj/joystick_vga.ppm" sleep0.3 "sendkey esc"; }
waitn "JOYSTICK: Werte 2" 2 && { sleep 1; Q "screendump obj/joystick_cga.ppm" sleep0.3 "sendkey esc"; }
wait $QP
pr "QEMU ohne Gameport: 6x Fehler 8, kein Haenger" "grep -q 'JOYTEST: Ende' $SER && [ \"\$(grep -c 'JOYTEST: [AB] 8 0 0 0' $SER)\" = 6 ]"
pr "JOYSTICK: Ende, Speicher vollstaendig zurueck" "[ \"\$(grep -c 'Speicher vollstaendig zurueck' $SER)\" = 3 ]"
[ -f test/ref/joystick_vga.png ] && { python3 test/bildvergleich.py obj/joystick_vga.ppm test/ref/joystick_vga.png obj/joystick_cga.ppm test/ref/joystick_cga.png || F=1; }
R=$PWD/obj/joydbx; python3 -c "import shutil; shutil.rmtree('$R', True)"; mkdir -p $R/RD2
for f in $(awk '$4=="S" && $1!="RD2SETUP.EXE"{print $1}' tools/budget.txt) JOYTEST.EXE JOYSTICK.EXE; do [ -f out/$f ] && cp out/$f $R/RD2/; done
printf '[sdl]\nfullscreen=false\n[dosbox]\nmachine=vgaonly\nmemsize=1\n[cpu]\ncore=normal\ncputype=386\ncycles=fixed 8000\n[mixer]\nnosound=true\n[speaker]\npcspeaker=false\n[joystick]\njoysticktype=2axis\ntimed=true\n[serial]\nserial1=file file:%s/com1.txt\n' "$R" > $R/dbx.conf
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 120 dosbox -conf $R/dbx.conf -c "mount c $R" -c "c:" -c "cd \\RD2" -c "C:\\RD2\\RD2.EXE /D /NOMAUS /VGA JOYTEST.EXE > \\LOG.TXT" -c "C:\\RD2\\RD2.EXE /D /NOMAUS /VGA JOYSTICK.EXE T > \\LOG2.TXT" -c "exit" >/dev/null 2>&1
pr "DOSBox 2axis: A misst, Mitte 0/0, keine Taste" "grep -q 'JOYTEST: A 0 0 0 0' $R/RD2/JOY.TXT"
pr "DOSBox: 300 Messungen ohne Ausfall" "grep -q 'Fehlmessungen A 000' $R/RD2/JOY.TXT"
pr "Protokoll: analog erkannt, Aufnahme, vollstaendig" "grep -q 'JoyReadEx 0, Art 1, Achsen 3' $R/RD2/JOYSTICK.TXT && [ \"\$(grep -c '^Aufnahme' $R/RD2/JOYSTICK.TXT)\" = 2 ] && tail -1 $R/RD2/JOYSTICK.TXT | grep -q Ende"
[ $F = 0 ] && echo "Joystick: alles ok"; exit $F
