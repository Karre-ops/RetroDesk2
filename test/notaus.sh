#!/bin/bash
# Notausgang (31.10.2026, Karsten): Umschalttaste beim Start von RD2 als Shell -> COMMAND.COM statt RD2, EXIT startet RD2.
# Braucht obj/satz_hd.img aus test/satz.sh, setzt das aktuelle RD2.EXE und FreeCOM als C:\COMMAND.COM ein.
cd "$(dirname "$0")/.."
F=0; S=/tmp/qmon_nta.sock; export QMON=$S
Q() { timeout 10 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
T() { timeout 10 python3 test/qemu/qmon.py text 2>/dev/null; }
gfx() { for i in $(seq ${1:-60}); do sleep 1; Q "screendump obj/nta.ppm"; python3 -c "from PIL import Image; import sys; sys.exit(0 if Image.open('obj/nta.ppm').size==(640,480) else 1)" 2>/dev/null && return 0; done; return 1; }
[ -f obj/satz_hd.img ] || { echo "FEHLER obj/satz_hd.img fehlt (erst test/satz.sh)"; exit 1; }
HD=obj/nta_hd.img; cp obj/satz_hd.img $HD; P=$HD@@32256
mcopy -o -i $P out/RD2.EXE ::/RD2/RD2.EXE
mcopy -i test/qemu/boot.img ::/FREEDOS/BIN/COMMAND.COM /tmp/nta_cmd.com && mcopy -o -i $P /tmp/nta_cmd.com ::/COMMAND.COM
M=1; [ -z "$KERN32" ] || { M=8; mcopy -o -i $P out/RDKERN.SYS ::/KERNEL.SYS; }   # KERN32=1: DOS-freier Kern statt FreeDOS
rm -f $S
timeout 140 qemu-system-i386 -m $M -display none -no-reboot -drive file=$HD,format=raw,if=ide,index=0 -boot c \
  -monitor unix:$S,server,nowait >/dev/null 2>&1 &
QP=$!
if [ -n "$KERN32" ]; then   # keine Wartezeile wie bei FreeDOS: ab dem Laden immer wieder druecken
( for i in $(seq 200); do T | grep -q "Booting from Hard" && break; sleep 0.05; done; for i in $(seq 20); do Q "sendkey shift 600"; sleep 0.5; done ) & SP=$!
else
( for i in $(seq 100); do T | grep -q "Press F8" && break; sleep 0.1; done; Q "sendkey shift 15000"; sleep 16 ) & SP=$!   # erst wenn die Tastatur bereit ist; vorher geht der Druck verloren (18.12.2026)
fi
ok=0; for i in $(seq 40); do sleep 1; T | grep -q "EXIT startet RetroDesk 2 wieder" && { ok=1; break; }; done
[ $ok = 1 ] && echo "ok     Umschalt beim Start: Hinweis EXIT statt Oberflaeche" || { echo "FEHLER kein Notausgang"; T | grep -v "^ *$" | tail -4; F=1; }
kill $SP 2>/dev/null; sleep 4; T | grep -v "^ *$" | tail -3 > obj/nta_prompt.txt
grep -q 'C:\\.*>' obj/nta_prompt.txt && echo "ok     DOS-Eingabe (COMMAND.COM) da" || { echo "FEHLER keine DOS-Eingabe"; cat obj/nta_prompt.txt; F=1; }
Q "sendkey e" "sendkey x" "sendkey i" "sendkey t" "sendkey ret"
gfx 60 && echo "ok     EXIT: RD2 startet" || { echo "FEHLER RD2 nach EXIT"; F=1; }
Q quit; wait $QP 2>/dev/null
[ $F = 0 ] && echo "Notausgang: alles ok"; exit $F
