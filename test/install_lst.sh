#!/bin/bash
# Installation von Diskette (RD2.INI der Einrichtung liegt im Speicher), Ziel mit DOS und altem RD2, aber eine Liste laesst sich nicht schreiben.
# lst: PROGRAMM.LST schreibgeschuetzt; ord: PROGRAMM.LST nicht lesbar (Ordner dieses Namens); ini: RD2.INI schreibgeschuetzt.
# riese: PROGRAMM.LST ueber 16 KB, RD2 kann nichts mehr eintragen; das darf die Installation nicht aufhalten.
# Jedes Mal: Frage, einmal wiederholt, dann Nein: "Es fehlen Dateien", CONFIG.SYS unveraendert. gut: ohne Fehler.
# ALTBAU=Ordner mit altem INSTALL.EXE: Gegenprobe. Aufruf: test/install_lst.sh [lst|ord|ini|riese|gut ...]
cd "$(dirname "$0")/.."; F=0; T=obj/instlst; mkdir -p $T; export MTOOLS_SKIP_CHECK=1 QMON=/tmp/qmon_instlst.sock; S=$T/com1.txt; H=$T/hd.img; C=$H@@32256
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 10 python3 -I test/qemu/qmon.py "$@" >/dev/null 2>&1; }
hat() { tr -d '\r' < $S | grep -aq -- "$1"; }
. test/gemein.inc; frisch satz
for i in 1 2 3 4; do cp out/set/RD2_$i.IMG $T/d$i.img; done
[ -z "$ALTBAU" ] || mcopy -o -i $T/d1.img $ALTBAU/INSTALL.EXE ::/RD2/ || exit 1
printf 'x' > $T/x; printf 'FILES=20\r\nSHELL=C:\\COMMAND.COM C:\\ /P\r\n' > $T/config.sys; printf '[Eigenes]\r\nDatei=C:\\EIGEN.EXE\r\n' > $T/alt.lst; printf '[Eigenes]\r\nWert=bleibt\r\n' > $T/alt.ini
for fall in ${@:-lst ord ini riese gut}; do
  bash tools/mkhd.sh $H >/dev/null; mmd -i $C ::/RD2; mcopy -i $C $T/config.sys ::/CONFIG.SYS; mcopy -i $C $T/x ::/IO.SYS; mcopy -i $C $T/alt.ini ::/RD2/RD2.INI
  [ $fall = ord ] && mmd -i $C ::/RD2/PROGRAMM.LST || mcopy -i $C $T/alt.lst ::/RD2/PROGRAMM.LST
  case $fall in lst) mattrib -i $C +r ::/RD2/PROGRAMM.LST; N=PROGRAMM.LST;; ord) N=PROGRAMM.LST;; ini) mattrib -i $C +r ::/RD2/RD2.INI; N=RD2.INI;; esac
  [ $fall = riese ] && { python3 -c "
print('[Eigenes]\r\nDatei=C:\\\\EIGEN.EXE\r\n[Optionen]\r\nDatei=C:\\\\RD2\\\\OPTIONEN.EXE\r\n' + ''.join('[Programm%d]\r\nDatei=C:\\\\SPIELE\\\\P%d.EXE\r\n' % (i, i) for i in range(500)), end='')" > $T/riese.lst; mcopy -o -i $C $T/riese.lst ::/RD2/PROGRAMM.LST; }
  rm -f $QMON $S; : > $S
  timeout 300 qemu-system-i386 -cpu 486 -m 1 -display none -no-reboot -drive file=$T/d1.img,format=raw,if=floppy,index=0 -drive file=$H,format=raw,if=ide,index=0 -boot a -serial file:$S -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & P=$!
  for i in $(seq 90); do timeout 10 python3 -I test/qemu/qmon.py text 2>/dev/null | grep -q "Erster Start" && break; sleep 1; done; sleep 1; Q "sendkey i"
  n=0; auf=0
  for i in $(seq 1200); do
    m=$(tr -d '\r' < $S | wc -l); [ $n -ge $m ] && { sleep 0.25; kill -0 $P 2>/dev/null || break; continue; }
    n=$((n + 1)); z=$(tr -d '\r' < $S | sed -n "${n}p")
    case "$z" in
    "INSTALL: Start") sleep 4; Q "sendkey ret";;
    *"Diskette "[1234]" (RD2"*) d=${z#*Diskette }; Q "change floppy0 $T/d${d:0:1}.img"; sleep 2; Q "sendkey ret";;
    *"Diskette 5 (RD2"*) sleep 1; Q "sendkey esc"; sleep 2; Q "sendkey ret";;
    "INSTALL: Fehler") sleep 1.5; auf=$((auf + 1)); Q "screendump $T/f$fall.ppm"; [ $auf = 1 ] && Q "sendkey ret" || Q "sendkey tab" sleep0.5 "sendkey ret";;
    *"als Shell in CONFIG.SYS"*|*"PATH-Zeilen"*) sleep 1; Q "sendkey ret";;
    *"Es fehlen Dateien"*|*"ist installiert"*) sleep 2; Q "screendump $T/e$fall.ppm"; break;;
    esac
  done
  Q quit; wait $P 2>/dev/null; rm -f $T/cfg $T/ii $T/ll; mcopy -n -o -i $C ::/CONFIG.SYS $T/cfg; mcopy -n -o -i $C ::/RD2/RD2.INI $T/ii; [ $fall = ord ] || mcopy -n -o -i $C ::/RD2/PROGRAMM.LST $T/ll
  if [ $fall = gut ]; then
    pr "gut: ohne Frage installiert, CONFIG.SYS mit RD2" "[ $auf = 0 ] && hat 'ist installiert' && ! hat 'Es fehlen Dateien' && grep -q 'RD2.EXE' $T/cfg"
    pr "gut: PROGRAMM.LST: eigener Eintrag bleibt, Optionen dazu, kein Papierkorb in einer alten Liste" "grep -q '^Datei=C:.EIGEN.EXE' $T/ll && grep -q 'OPTIONEN.EXE' $T/ll && ! grep -q PAPIERK $T/ll"
    pr "gut: RD2.INI: eigener Abschnitt bleibt, neue Werte drin" "grep -q '^Wert=bleibt' $T/ii && grep -q '^Sound=' $T/ii"
  elif [ $fall = riese ]; then
    pr "riese: ohne Frage installiert, CONFIG.SYS mit RD2" "[ $auf = 0 ] && hat 'ist installiert' && ! hat 'Es fehlen Dateien' && grep -q 'RD2.EXE' $T/cfg"
    pr "riese: Liste nicht angefasst, im Protokoll genannt" "[ \$(stat -c %s $T/riese.lst) -gt 16384 ] && cmp -s $T/ll $T/riese.lst && hat 'PROGRAMM.LST ist voll'"
  else
    pr "$fall: $N genannt, einmal wiederholt" "[ $auf = 2 ] && [ \$(tr -d '\r' < $S | grep -a -A1 '^INSTALL: Fehler\$' | grep -c '^$N\$') = 2 ]"
    pr "$fall: 'Es fehlen Dateien', kein 'ist installiert'" "hat 'Es fehlen Dateien' && ! hat 'ist installiert'"
    pr "$fall: CONFIG.SYS unveraendert" "cmp -s $T/cfg $T/config.sys"
    pr "$fall: alter Inhalt heil" "case $fall in lst) cmp -s $T/ll $T/alt.lst;; ini) cmp -s $T/ii $T/alt.ini;; ord) mdir -i $C ::/RD2/PROGRAMM.LST/ >/dev/null 2>&1;; esac"
  fi
done
[ $F = 0 ] && echo "Installation, Listen nicht schreibbar: alles ok" || echo "Installation, Listen nicht schreibbar: FEHLER"; exit $F
