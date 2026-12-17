#!/bin/bash
# Schreibtisch: "ZIP packen..." und "Hier entpacken" im Menue Datei laufen ueber FileJob (RDPACK.MOD). RDZIP.EXE wird dafuer nicht gebraucht.
cd "$(dirname "$0")/.."
export PATH="$PATH:/usr/sbin"; IMG=obj/szip.img; SER=obj/szip.txt; S=/tmp/qmon_szip.sock; export QMON=$S; F=0
printf '@echo off\nrem RDPACK.MOD RDDATEI.EXE\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_szip.txt
FMT=720 bash tools/mkdisk.sh $IMG obj/ae_szip.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
printf '[System]\r\n' > obj/szip_rd2.ini; mcopy -o -i $IMG obj/szip_rd2.ini ::/RD2/RD2.INI
G=$(mtype -i $IMG ::/AUTOEXEC.BAT | md5sum); rm -f $SER $S; touch $SER
timeout 240 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$S,server,nowait >/dev/null 2>&1 & QP=$!
Q() { timeout 10 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
waitn() { local c; for i in $(seq 200); do c=$(tr -d '\r' < $SER 2>/dev/null | grep -c "$1"); [ "${c:-0}" -ge "${2:-1}" ] && return 0; sleep 0.2; done; return 1; }
ok() { if waitn "$1" ${3:-1}; then echo "ok     $2"; else echo "FEHLER $2"; F=1; Q "screendump obj/szip_haengt.ppm"; fi; }
t() { for k in "$@"; do Q "sendkey $k"; sleep 0.6; done; }
waitn "SHELL: bereit"; sleep 3; t ret; waitn 'SHELL: Ordner A:\\ '; sleep 3
t kp_6 alt-d z; Q "screendump obj/szip_1.ppm"; t ret; ok "SHELL: gepackt" "AUTOEXEC.BAT in AUTOEXEC.ZIP gepackt"; sleep 2
t kp_6 kp_6 alt-d a; sleep 1; Q "screendump obj/szip_2.ppm"; t ret   # Hier entpacken: AUTOEXEC.BAT gibt es schon, Ja
ok "PACK: entpackt A:.AUTOEXEC.BAT" "AUTOEXEC.ZIP hier entpackt, Vorhandenes nach Frage ersetzt"; ok "SHELL: entpackt" "Fenster neu eingelesen"; sleep 2
t alt-spc d; ok "RDLISTE.MOD" "RD > Dateimanager startet RDDATEI.EXE"; sleep 4; Q "screendump obj/szip_3.ppm"; t alt-x; sleep 2
t alt-spc b; sleep 1.5; t ret; wait $QP 2>/dev/null
[ "$G" = "$(mtype -i $IMG ::/AUTOEXEC.BAT | md5sum)" ] && echo "ok     AUTOEXEC.BAT unveraendert" || { echo "FEHLER AUTOEXEC.BAT"; F=1; }
mcopy -n -o -i $IMG ::/AUTOEXEC.ZIP obj/szip.zip && python3 -m zipfile -t obj/szip.zip >/dev/null && echo "ok     AUTOEXEC.ZIP laesst sich mit Python lesen" || { echo "FEHLER AUTOEXEC.ZIP"; F=1; }
exit $F
