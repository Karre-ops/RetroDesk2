#!/bin/bash
# Dateimanager RDDATEI.EXE: Registerkarten (Strg+T, Strg+W, Strg+Tab, Strg+Eingabe, Alt+Ziffer), je Karte eigener Ordner, Cursor, Sortierung
# und Verlauf, dazu Karten mit dem FTP-Server (test/ftpserver.py). Laeufe vga und cga, Rechner mit 512 KB. Bilder obj/kart_<lauf>_*.ppm.
cd "$(dirname "$0")/.."
LAEUFE=${*:-vga cga}; export PATH="$PATH:/usr/sbin"; D=obj/kart; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
zahl() { tr -d '\r' < $SER | grep -c -- "$1" || true; }
waitn() { for i in $(seq 150); do [ "$(zahl "$1")" -ge "$2" ] && { sleep 0.7; return 0; }; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; Q "screendump obj/kart_${L}_haengt.ppm"; kill $QP; return 1; }
ok() { if eval "$2"; then echo "ok     $L: $1"; else echo "FEHLER $L: $1"; F=1; fi; }
t() { local a=(); for k in "$@"; do a+=("sendkey $k" sleep0.35); done; Q "${a[@]}"; }
nach() { local m=$1 n=$(($(zahl "$1") + 1)); shift; t "$@"; waitn "$m" $n; }
bild() { Q "screendump obj/kart_${L}_$1.ppm"; }
python3 -c "import shutil; shutil.rmtree('$D', True)"; mkdir -p $D/Q/SUB/TIEF $D/ftp/pub
python3 - $D <<'PY'
import os, sys
d = sys.argv[1]
for n, g in (('ALT.TXT', 3000), ('BRIEF.TXT', 1234), ('DATEN.DAT', 500), ('SUB/ZWEI.DOC', 4000), ('SUB/EINS.TXT', 9), ('SUB/TIEF/X.BAS', 7)): open(f'{d}/Q/{n}', 'wb').write(b'x' * g)
open(f'{d}/ftp/pub/server.txt', 'wb').write(b's' * 5000)
open(f'{d}/RD2.INI', 'wb').write(b'[Netz]\r\nDHCP=1\r\n[FTP]\r\nServer=10.0.2.2\r\nPort=2124\r\nBenutzer=retro\r\nKennwort=geheim\r\n')
PY
lauf() {
  waitn "DATEI: bereit" 1 || return 1; sleep 1; bild 0
  nach "DATEI: Karte 2" ctrl-t || return 1; nach 'DATEI: Ordner A:\\Q\\SUB\\$' s ret || return 1; t z; bild 1      # Karte 2 in SUB, Cursor auf ZWEI.DOC
  nach "DATEI: Karte 1" ctrl-tab || return 1; nach "DATEI: Sortierung 2" alt-a g || return 1; t b; bild 2          # Karte 1 nach Groesse, Cursor auf BRIEF.TXT
  nach "DATEI: Karte 2" ctrl-tab || return 1; bild 3
  nach "DATEI: Karte 3" t ctrl-ret || return 1; nach "DATEI: Karte 4" ctrl-t || return 1; t ctrl-t; sleep 0.5; bild 4  # TIEF in Karte 3, noch einmal in 4, keine fuenfte
  nach "DATEI: Karte 1" alt-1 || return 1; bild 5; nach "DATEI: Karte 3" alt-3 || return 1
  nach "DATEI: Karten 3" ctrl-w || return 1; nach 'DATEI: Ordner A:\\Q\\$' backspace || return 1                  # Karte 3 zu, Karte 2 (SUB), hoch
  nach "DATEI: Karten 2" ctrl-w || return 1; nach "DATEI: Karten 1" ctrl-w || return 1; bild 6
  nach "DATEI: Karte 2" ctrl-t || return 1; nach "DATEI: Ordner /$" alt-n v || return 1; nach "DATEI: Ordner /pub" p ret || return 1; t s ctrl-c; bild 7
  nach 'DATEI: Ordner A:\\Q' ctrl-tab || return 1; nach "DATEI: Auftrag fertig" ctrl-v || return 1
  nach "DATEI: Ordner /pub" ctrl-tab || return 1; nach 'DATEI: Ordner A:\\Q' ctrl-tab || return 1                # Verbindung bleibt
  nach "DATEI: Status Verbindung getrennt" alt-n t || return 1; nach "DATEI: Ordner /pub" ctrl-tab || return 1; bild 8    # verbindet von selbst neu
  nach 'DATEI: Ordner A:\\Q' ctrl-w || return 1; bild 9; t alt-x
}
for L in $LAEUFE; do
  IMG=obj/kart_$L.img; SER=obj/kart_$L.txt; SOCK=/tmp/qmon_kart_$L.sock
  printf '@echo off\nrem RDTCP.MOD DATFTP.MOD\nA:\\KB512.COM\nA:\\NE2000.COM 0x60 3 0x300\nA:\\RD2\\RD2.EXE /NOMAUS /%s A:\\RD2\\RDDATEI.EXE T A:\\Q\\\nA:\\FDAPM.COM POWEROFF\n' ${L^^} > $D/ae.txt
  FMT=1440 bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null || exit 1
  mcopy -m -s -i $IMG $D/Q ::/; mcopy -o -i $IMG $D/RD2.INI ::/RD2/RD2.INI; mcopy -o -i $IMG test/qemu/pkt/NE2000.COM ::/
  nasm -f bin -o obj/KB512.COM test/m512/KB512.ASM && mcopy -o -i $IMG obj/KB512.COM ::/
  python3 test/ftpserver.py $D/ftp 2124 > obj/kart_host.txt 2>&1 & HP=$!
  rm -f $SER $SOCK obj/kart_${L}_*.ppm; touch $SER
  timeout 300 qemu-system-i386 -m 1 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait \
    -netdev user,id=n0 -device ne2k_isa,iobase=0x300,irq=3,netdev=n0 >/dev/null 2>&1 & QP=$!
  lauf; e=$?; wait $QP 2>/dev/null; kill $HP 2>/dev/null; wait $HP 2>/dev/null; [ $e = 0 ] || continue
  P=obj/kart_p.txt; tr -d '\r' < $SER > $P
  ok "Ende, Speicher vollstaendig zurueck" "grep -q 'DATEI: Ende' $P && grep -q 'Speicher vollstaendig zurueck' $P"
  ok "Datei vom Server in die andere Karte eingefuegt" "[ \$(mtype -i $IMG ::/Q/SUB/TIEF/SERVER.TXT | wc -c) = 5000 ]"
done
exit $F
