#!/bin/bash
# Dienste fuer Treiber (RDTREIB.MOD, docs/HARDWARE.md, Treiberschnittstelle, 24.12.2026): TREIBTES.EXE laedt TREIBTST.DRV ueber den
# Lader. 1 DMA-Puffer, 2 geteilter Interrupt (Echtzeituhr), 3 Leitung ohne Besitzer, 4 Wartezeit, 5 PCI, 6 DMA mit Sound Blaster, 7
# vergessener Interrupt. A PCI-Rechner (danach zweiter Start von RD2 mit demselben Test: alles wieder frei). B ISA-Rechner ohne PCI.
cd "$(dirname "$0")/.."
F=0; N=$'\r\n'; pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
NUR="RD2.EXE RDGDI.MOD RDUSER.MOD RDKX.MOD RDCTL.MOD RDSND.MOD SPEAKER.DRV VGAM.DRV SYS16.FNT SYS8.FNT SYS14.FNT DE.LNG RDTREIB.MOD TREIBTST.DRV TREIBTES.EXE"
R='A:\RD2\RD2.EXE /NOMAUS /VGA A:\RD2\TREIBTES.EXE'
lauf() {   # $1 Lauf  $2 Befehle  $3 Zahl der RD2-Starte, dann QEMU-Geraete
  local L=$1 n=$3; printf '@echo off\r\n%s\r\nA:\\FDAPM.COM POWEROFF\r\n' "$2" > obj/ae_td_$L.txt; shift 3
  NUR="$NUR" bash tools/mkdisk.sh obj/td_$L.img obj/ae_td_$L.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; return; }
  rm -f obj/td_$L.txt
  timeout 90 qemu-system-i386 -m 4 -display none -no-reboot -drive file=obj/td_$L.img,format=raw,if=floppy,index=0 -boot a "$@" -serial file:obj/td_$L.txt >/dev/null 2>&1 & local q=$!
  for i in $(seq 85); do kill -0 $q 2>/dev/null || break; [ "$(grep -ac 'Speicher vollstaendig zurueck' obj/td_$L.txt 2>/dev/null)" = $n ] && { sleep 2; kill $q 2>/dev/null; break; }; sleep 1; done
  wait $q 2>/dev/null; tr -d '\r' < obj/td_$L.txt | grep -a "^TREIB" > obj/td_${L}_aus.txt
}
lauf A "$R 1234567$N$R 23" 2 -vga std -device ne2k_pci,addr=8 -device ne2k_pci,addr=9 -audiodev none,id=a0 -device sb16,audiodev=a0
lauf B "$R 12345" 1 -machine isapc -vga std
t() { [ "$(grep -c "Test $2  0x00000000" obj/td_$1_aus.txt)" = $3 ]; }
pr "falsche Art und fehlende Datei abgelehnt" "! grep -q 'angenommen\|fehlender' obj/td_A_aus.txt"
pr "DMA-Puffer: unter 640 KB, keine 64-KB-Grenze darin" "t A 1 1 && t B 1 1"
pr "Interrupt: zwei Treiber auf IRQ 8, belegte abgelehnt, Vektor und Maske zurueck" "t A 2 2 && t B 2 1"
pr "Interrupt ohne Besitzer: nach 1000 Mal gesperrt, neue Anmeldung und spaeterer Behandler gehen, auch wenn der Treiber vor ihm geht" "t A 3 2 && t B 3 1"
pr "Wartezeit: 100 x 1 ms nicht zu kurz" "t A 4 1 && t B 4 1"
pr "PCI: suchen, zweite gleiche Karte, lesen, schreiben; ohne PCI sauber abgelehnt" "t A 5 1 && t B 5 1"
pr "DMA mit Sound Blaster: Block ganz uebertragen, Rest 0" "t A 6 1"
pr "vergessener Interrupt: angemeldet, zweiter Start von RD2 laeuft" "t A 7 1 && [ \$(grep -c 'TREIBTES: Ende' obj/td_A_aus.txt) = 2 ]"
pr "Speicher zurueck" "[ \$(tr -d '\r' < obj/td_A.txt | grep -ac 'Speicher vollstaendig zurueck') = 2 ] && grep -aq 'Speicher vollstaendig zurueck' obj/td_B.txt"
[ $F = 0 ] && echo "treibdienst: alle ok"; exit $F
