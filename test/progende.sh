#!/bin/bash
# Programmende mit laufendem Klang (Mischer, Einzelsample, Musik) und offenem Druckauftrag: das naechste Programm findet
# unversehrten Speicher, Stille und einen freien Drucker (ENDTEST.EXE). Dazu JoyRead neben einem Klang ueber den Zeitgeber
# (Lautsprecher, Covox), Endmeldungen nach RunDos, Abtastraten auf einem langsamen Rechner (DOSBox 8086) und die
# Interruptleitung der Sound Blaster, die nicht zur Einstellung passt. ALT=Ordner: Module von dort (Gegenprobe).
cd "$(dirname "$0")/.."
. test/gemein.inc; braucht dosbox
F=0; T=obj/progende; mkdir -p $T
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
lauf() {  # $1 Name  $2 Befehl  $3 RD2.INI  $4 QEMU-Zusatz  $5 Zahl der "fertig"
  local I=$T/$1.img
  printf '@echo off\r\nA:\\RD2\\RD2.EXE /NOMAUS /CGA A:\\RD2\\ENDTEST.EXE %s\r\nA:\\FDAPM.COM POWEROFF\r\n' $2 > $T/$1.ae
  NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') ENDTEST.EXE SB.DRV RDMIX.MOD RDMUS.MOD COVOX.DRV RDPRN.MOD EPSON9.DRV" FMT=1440 bash tools/mkdisk.sh $I $T/$1.ae >/dev/null 2>&1 || { echo "FEHLER $1: mkdisk.sh"; F=1; return; }
  [ -n "$ALT" ] && mcopy -o -i $I $ALT/RDSND.MOD $ALT/RDMIX.MOD $ALT/RDMUS.MOD $ALT/RDPRN.MOD $ALT/SB.DRV $ALT/COVOX.DRV $ALT/SPEAKER.DRV ::/RD2/
  printf "$3"'[Drucker]\r\nPort=0\r\n' > $T/$1.ini; mcopy -o -i $I $T/$1.ini ::/RD2/RD2.INI; mcopy -o -i $I test/klang/T1.IMF ::/RD2/
  : > $T/$1.com
  timeout ${ZEIT:-60} qemu-system-i386 -m 2 -display none -no-reboot -drive file=$I,format=raw,if=floppy,index=0 -boot a \
    -audiodev none,id=a0 -machine pcspk-audiodev=a0 $4 -serial file:$T/$1.com >/dev/null 2>&1
}
warten() { local n; while [ "$(jobs -r | wc -l)" -ge 2 ]; do sleep 0.3; done; }
SB='[System]\r\nSound=SB\r\nSB=A220 I5 D1 H5\r\n'; QSB="-device sb16,audiodev=a0 -device adlib,audiodev=a0"
warten; lauf mischer M "$SB" "$QSB" & warten; lauf sample P "$SB" "$QSB" & warten; lauf musik U "$SB" "$QSB" &
# RunDos kehrt nur mit XMS oder Festplatte zurueck: hier mit dem eigenen Kern
warten; KERN32=1 lauf irq7 R '[System]\r\nSound=SB\r\nSB=A220 I7 D1 H5\r\n' "$QSB -m 8" & warten; KERN32=1 lauf rundos R "$SB" "$QSB -m 8" &
warten; lauf joyspk J "" "" & warten; lauf joycov J '[System]\r\nSound=COVOX\r\n' "-parallel file:/dev/null" & warten; lauf rate D "" "" & warten; lauf allein A "" "" &
wait
gut() { tr -d '\r' < $T/$1.com > $T/$1.txt; grep -B1 FALSCH $T/$1.txt | sed 's/^/       /'; pr "$2" "grep -q 'ENDTEST: fertig' $T/$1.txt && ! grep -q FALSCH $T/$1.txt && grep -q 'RD2: Speicher vollstaendig zurueck' $T/$1.txt"; }
gut mischer "Programmende mit Mischerkanal und Druckauftrag"
gut sample "Programmende mit Einzelsample"
gut musik "Programmende mit Musik"
gut rundos "RunDos: Enden werden gemeldet, danach klingt es wieder"
gut irq7 "Sound Blaster auf IRQ 5, eingestellt ist IRQ 7: Treiber findet die Leitung"
gut joyspk "JoyRead neben Klang ueber den Lautsprecher"
gut joycov "JoyRead neben Klang ueber Covox"
gut rate "Abtastraten 4000 bis 22050 Hz"
gut allein "TaskAllein haelt andere Programme an, ProfileSave meldet Schreibfehler"
# langsamer Rechner: 8086 mit rund 330 Durchlaeufen je ms (etwa 4,77 MHz)
R=$PWD/$T/dbx; python3 -c "import shutil; shutil.rmtree('$R', True)"; mkdir -p $R/RD2
for f in $(awk '$4=="S" && $1!="RD2SETUP.EXE"{print $1}' tools/budget.txt) ENDTEST.EXE; do [ -f out/$f ] && cp out/$f $R/RD2/; done
[ -n "$ALT" ] && cp $ALT/SPEAKER.DRV $ALT/RDSND.MOD $R/RD2/
printf '[sdl]\nfullscreen=false\n[dosbox]\nmachine=vgaonly\nmemsize=1\n[cpu]\ncore=normal\ncputype=386\ncycles=fixed 330\n[mixer]\nnosound=true\n[speaker]\npcspeaker=true\n' > $R/dbx.conf
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 100 dosbox -conf $R/dbx.conf -c "mount c $R" -c "c:" -c "cd \\RD2" -c "C:\\RD2\\RD2.EXE /NOMAUS /CGA C:\\RD2\\ENDTEST.EXE DF > \\LOG.TXT" -c "exit" >/dev/null 2>&1
tr -d '\r' < $R/RD2/ENDE.TXT > $T/langsam.txt 2>/dev/null; grep -A2 'Rate' $T/langsam.txt | tr '\n' ' ' | sed 's/^/       /'; echo
pr "langsamer Rechner: kein Stillstand, Dauer stimmt oder NOTSUP" "grep -q 'ENDTEST: fertig' $T/langsam.txt && ! grep -q FALSCH $T/langsam.txt"
[ $F = 0 ] && echo "progende: alle ok" || echo "progende: FEHLER"
exit $F
