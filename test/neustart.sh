#!/bin/bash
# Selbstneustart aus der Hardwareverwaltung (Befund Pentium, 23.12.2026: schwarzer Schirm mit Cursor). Der Kern rief beim Ende Export 1 von RDHW.MOD
# (Treibersuche, vier Parameter) als Abschluss auf. HWVERW per Tastatur: Treiber installieren (Alt+I), Rueckfrage, RD2 muss von selbst neu starten.
# test/hwverw.sh findet das nicht: im Testbetrieb kehrt neustart() vorher zurueck.
cd "$(dirname "$0")/.."; F=0; T=obj/neust; mkdir -p $T; export MTOOLS_SKIP_CHECK=1 QMON=/tmp/qmon_neust.sock; V=out/verteilung/2_386_144MB
[ -f $V/RD2_386A.IMG ] || bash tools/mkverteil.sh >/dev/null || exit 1
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
I=$T/a.img; J=$T/b.img; S=$T/com.txt; rm -f $QMON; : > $S; cp $V/RD2_386A.IMG $I; cp $V/RD2_386B.IMG $J
printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nSound=SPEAKER\r\n[Hardware]\r\nQuelle=B:\\TREIBER\r\n' > $T/i.ini; mcopy -o -i $I $T/i.ini ::/RD2/RD2.INI
mtype -i $I ::/CONFIG.SYS | sed 's#^SHELL=.*#SHELL=A:\\RD2\\RD2.EXE /D /P A:\\RD2\\HWVERW.EXE\r#' > $T/c.cfg; mcopy -o -i $I $T/c.cfg ::/CONFIG.SYS
timeout 200 qemu-system-i386 -cpu pentium -m 16 -vga std -display none -no-reboot -drive file=$I,format=raw,if=floppy,index=0 -drive file=$J,format=raw,if=floppy,index=1 -boot a -serial file:$S -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & P=$!
Q() { timeout 10 python3 -I test/qemu/qmon.py "$@" >/dev/null 2>&1; }
n() { tr -d '\r' < $S 2>/dev/null | grep -ac "$1"; }
W() { for i in $(seq ${3:-90}); do [ "$(n "$1")" -ge $2 ] && return 0; sleep 0.5; done; return 1; }
pr "Hardwareverwaltung offen" "W 'RDHW.MOD 0x' 1"; sleep 8; Q "screendump $T/1.ppm"
Q "sendkey alt-i"; sleep 6; Q "screendump $T/2.ppm"; Q "sendkey ret"
pr "RD2 beendet sich sauber" "W 'Speicher vollstaendig zurueck' 1"
pr "und startet von selbst neu" "W 'RetroDesk 2 Kern' 2"; pr "Hardwareverwaltung wieder da" "W 'RDHW.MOD 0x' 2"; sleep 4; Q "screendump $T/3.ppm"
Q quit; wait $P 2>/dev/null; rm -f $I $J
[ $F = 0 ] && echo "neustart: alles ok"; exit $F
