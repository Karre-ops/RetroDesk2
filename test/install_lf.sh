#!/bin/bash
# Installation von Diskette mit kaputtem Sektor (NOTIZ.EXE auf Diskette 2, test/dos/LESEFEHL.ASM) auf eine Platte mit DOS und altem RD2.
# 1 nicht wiederholen: "Es fehlen Dateien", CONFIG.SYS bleibt, alte NOTIZ.EXE bleibt; 2 wiederholen, Sektor wieder lesbar: alles da.
# In beiden Faellen bleiben eigene Abschnitte der RD2.INI. ALTBAU=Ordner mit altem INSTALL.EXE: Gegenprobe.
cd "$(dirname "$0")/.."; F=0; T=obj/instlf; mkdir -p $T; export MTOOLS_SKIP_CHECK=1 QMON=/tmp/qmon_instlf.sock; S=$T/com1.txt; H=$T/hd.img; C=$H@@32256
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 10 python3 -I test/qemu/qmon.py "$@" >/dev/null 2>&1; }
hat() { tr -d '\r' < $S | grep -aq -- "$1"; }
. test/gemein.inc; frisch satz
for i in 1 2 3 4; do cp out/set/RD2_$i.IMG $T/d$i.img; done
[ -z "$ALTBAU" ] || mcopy -o -i $T/d1.img $ALTBAU/INSTALL.EXE ::/RD2/ || exit 1
c=$(mshowfat -i $T/d2.img ::/RD2/NOTIZ.EXE | grep -o '<[0-9]*' | head -1 | tr -d '<')
L=$(python3 -I -c "
b=open('$T/d2.img','rb').read(512); w=lambda o:b[o]+256*b[o+1]
print(w(14)+b[16]*w(22)+w(17)//16+($c-2)*b[13]+3)")
nasm -f bin -dSPT=9 -dTS=$L -dTN=1 -o $T/HOOK.COM test/dos/LESEFEHL.ASM || exit 1
{ printf 'INSTALL=A:\\HOOK.COM\r\n'; mtype -i $T/d1.img ::/CONFIG.SYS; } > $T/c1.cfg; mcopy -o -i $T/d1.img $T/HOOK.COM ::/ || { echo "FEHLER HOOK.COM passt nicht auf Diskette 1"; exit 1; }; mcopy -o -i $T/d1.img $T/c1.cfg ::/CONFIG.SYS
printf 'alte laufende Fassung' > $T/alt; printf 'x' > $T/x; printf 'FILES=20\r\nSHELL=C:\\COMMAND.COM C:\\ /P\r\n' > $T/config.sys
printf '[System]\r\nGrafik=CGA\r\n[Eigenes]\r\nWert=bleibt\r\n' > $T/alt.ini
for fall in ${FALL:-1 2}; do
  bash tools/mkhd.sh $H >/dev/null; mmd -i $C ::/RD2 ::/RD2/PROG; mcopy -i $C $T/alt ::/RD2/PROG/NOTIZ.EXE; mcopy -i $C $T/alt.ini ::/RD2/RD2.INI; mcopy -i $C $T/config.sys ::/CONFIG.SYS; mcopy -i $C $T/x ::/IO.SYS
  rm -f $QMON $S; : > $S
  timeout 300 qemu-system-i386 -cpu 486 -m 1 -display none -no-reboot -drive file=$T/d1.img,format=raw,if=floppy,index=0 -drive file=$H,format=raw,if=ide,index=0 -boot a -serial file:$S -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & P=$!
  sleep 4; Q "sendkey scroll_lock"            # Rollen an: noch alles lesbar
  for i in $(seq 90); do timeout 10 python3 -I test/qemu/qmon.py text 2>/dev/null | grep -q "Erster Start" && break; sleep 1; done; sleep 1; Q "sendkey i"
  n=0; ende=0; auf=0
  for i in $(seq 1200); do
    m=$(tr -d '\r' < $S | wc -l); [ $n -ge $m ] && { sleep 0.25; kill -0 $P 2>/dev/null || break; continue; }
    n=$((n + 1)); z=$(tr -d '\r' < $S | sed -n "${n}p")
    case "$z" in
    "INSTALL: Start") sleep 4; Q "sendkey ret";;
    *"Diskette 2 (RD2"*) Q "change floppy0 $T/d2.img"; Q "sendkey scroll_lock"; sleep 2; Q "sendkey ret";;
    *"Diskette "[34]" (RD2"*) d=${z#*Diskette }; Q "change floppy0 $T/d${d:0:1}.img"; sleep 2; Q "sendkey ret";;
    *"Diskette 5 (RD2"*) sleep 1; Q "sendkey esc"; sleep 2; Q "sendkey ret";;
    "INSTALL: Fehler") sleep 1.5; auf=$((auf + 1)); Q "screendump $T/f$fall.ppm"; [ $fall = 1 ] && Q "sendkey tab" sleep0.5 "sendkey ret" || { [ $auf = 1 ] && Q "sendkey scroll_lock"; Q "sendkey ret"; };;
    *"als Shell in CONFIG.SYS"*|*"PATH-Zeilen"*) sleep 1; Q "sendkey ret";;
    *"Es fehlen Dateien"*|*"ist installiert"*) sleep 2; Q "screendump $T/e$fall.ppm"; ende=1; break;;
    esac
  done
  Q quit; wait $P 2>/dev/null; rm -f $T/cfg $T/nn $T/ii; mcopy -n -o -i $C ::/CONFIG.SYS $T/cfg; mcopy -n -o -i $C ::/RD2/PROG/NOTIZ.EXE $T/nn; mcopy -n -o -i $C ::/RD2/RD2.INI $T/ii
  if [ $fall = 1 ]; then
    pr "Lesefehler, nicht wiederholt: 'Es fehlen Dateien', kein 'ist installiert'" "hat 'Es fehlen Dateien' && ! hat 'ist installiert'"
    pr "CONFIG.SYS unveraendert" "cmp -s $T/cfg $T/config.sys"
    pr "alte NOTIZ.EXE bleibt ganz" "cmp -s $T/nn $T/alt"
  else
    pr "Lesefehler, wiederholt mit lesbarer Diskette: installiert" "hat 'INSTALL: Fehler' && hat 'ist installiert' && ! hat 'Es fehlen Dateien'"
    pr "neue NOTIZ.EXE wie auf der Diskette, CONFIG.SYS mit RD2" "mcopy -n -o -i $T/d2.img ::/RD2/NOTIZ.EXE $T/n2 && cmp -s $T/nn $T/n2 && grep -q 'RD2.EXE' $T/cfg"
  fi
  pr "RD2.INI: eigener Abschnitt bleibt, neue Werte drin" "grep -q '^Wert=bleibt' $T/ii && grep -q '^Sound=' $T/ii"
done
[ $F = 0 ] && echo "Installation mit Lesefehler: alles ok" || echo "Installation mit Lesefehler: FEHLER"; exit $F
