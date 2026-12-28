#!/bin/bash
# Voller Testsatz: alle test/*.sh nacheinander (ohne Messungen und schnell.sh), Zeitgrenzen siehe grenze().
#   voll.sh                    alles
#   voll.sh usb                ab diesem Test weitermachen, haengt an ERGEBNIS.txt an
#   LISTE="a b c" voll.sh      nur diese, in dieser Reihenfolge; was sie voraussetzen, laeuft davor
#   TEIL=1/2 voll.sh           eine von zwei etwa gleich langen Haelften: zwei Arbeitskopien koennen sich den Satz teilen (je Kopie nur ein voll.sh)
# KERN32=1 prueft den DOS-freien Kern; welches DOS wirklich lief, steht in jeder Ergebniszeile (test/huelle).
# Ergebnis: obj/voll/<name>.txt je Test, Zusammenfassung obj/voll/ERGEBNIS.txt. Zustaende: ok, FEHLER (auch ohne eine einzige ok-Zeile),
# -- ausgelassen (Rueckgabe 77: Emulator oder Werkzeug fehlt). Rueckgabe 1, wenn etwas FEHLER ist oder nichts lief.
# pascal (braucht Turbo Pascal und Free Pascal) laeuft nur mit PASCAL=1: nach Aenderungen an tools/mkpas.py, sdk/RD2PAS.ASM, RDRC /PAS
cd "$(dirname "$0")/.."
mkdir -p obj/voll; E=obj/voll/ERGEBNIS.txt
exec 9> obj/voll/sperre; flock -n 9 || { echo "voll.sh laeuft in dieser Kopie schon"; exit 1; }
# Voraussetzung (deren Platte wird benutzt): bootlw braucht install, dosshell install_fmt, notaus und papierk satz
vor() { case $1 in bootlw) echo install;; dosshell) echo install_fmt;; notaus|papierk) echo satz;; esac; }
# Zeitgrenze in Sekunden. Gemessen 25.12.2026 mit KERN32: boese 210, strom 464, usbk32 509, usbfehler 194, usbdeskr (27.12.2026) 240, usb 209, ziehen 380 bis 471, voll2d 547, netzfehler etwa 360, format bis 628
grenze() { case $1 in datenfehler) echo 1800;; strom|usbk32|usbdeskr|voll2d|netzfehler|format) echo 900;; boese) echo 720;; kgrafik) echo 1500;; ziehen|install_lf|install_lst|dpruef|fdisk|cdfehler|kmess|fern) echo 600;; *) echo 360;; esac; }
dauer() { case $1 in datenfehler) echo 900;; strom|usbk32|voll2d|ziehen|netzfehler|install_lf) echo 450;; kgrafik) echo 720;; boese|cdfehler|usb*|dpruef|fdisk|format|install*|satz|kmess|fern) echo 210;; *) echo 70;; esac; }   # grob, nur fuer TEIL
# feste Ports am Host: solche Tests duerfen auch in einer zweiten Kopie nicht gleichzeitig laufen
ports() { case $1 in fern|netz|netzzeit|netzzeit_live|netzfehler|rdirc|rdnet|rddatei|datkopie|ftpbench|ziehen|busmaus|schutz32|floppy|karten) return 0;; esac; return 1; }

if [ -n "$LISTE" ]; then ALLE=$LISTE
else ALLE=; for t in test/*.sh; do n=$(basename $t .sh); case $n in voll|schnell|bench|bench_modi|kurz|xbedarf) ;; *) ALLE="$ALLE $n";; esac; done; fi   # xbedarf.sh ist nur eine Hilfe
SATZ=; nimm() { local v; case " $SATZ " in *" $1 "*) return;; esac; v=$(vor $1); [ -z "$v" ] || nimm $v; SATZ="$SATZ $1"; }
for n in $ALLE; do [ -f test/$n.sh ] || { echo "voll.sh: test/$n.sh gibt es nicht"; exit 1; }; nimm $n; done
# direkt hinter die Voraussetzung: spaetere Tests bauen deren Platte sonst vielleicht um
O=; for n in $SATZ; do [ -n "$(vor $n)" ] && continue; O="$O $n"; for m in $SATZ; do [ "$(vor $m)" = $n ] && O="$O $m"; done; done; SATZ=$O
if [ -n "$TEIL" ]; then   # laengste Gruppe zuerst in den kuerzesten Teil; die Reihenfolge bleibt
  k=${TEIL%/*}; g=${TEIL#*/}; [ "$k" -ge 1 ] && [ "$k" -le "$g" ] || { echo "voll.sh: TEIL=1/2"; exit 1; }
  MEINE=$(for n in $SATZ; do [ -n "$(vor $n)" ] && continue; d=$(dauer $n); G=$n; for m in $SATZ; do [ "$(vor $m)" = $n ] && { d=$((d + $(dauer $m))); G="$G $m"; }; done; echo "$d $G"; done | sort -k1,1nr -k2 \
    | awk -v k=$k -v g=$g '{b = 1; for (i = 2; i <= g; i++) if (s[i] < s[b]) b = i; s[b] += $1; if (b == k) {$1 = ""; print}}')
  O=; for n in $SATZ; do case " $(echo $MEINE) " in *" $n "*) O="$O $n";; esac; done; SATZ=$O
fi
if [ -n "$1" ]; then case " $SATZ " in *" $1 "*) SATZ="$SATZ "; SATZ="$1 ${SATZ#* $1 }";; *) echo "voll.sh: $1 ist nicht dabei"; exit 1;; esac; fi
[ -z "$NUR_ZEIGEN" ] || { echo $SATZ; exit 0; }
[ -n "$1" ] || : > $E

export DOSLISTE=$PWD/obj/voll/dos.tmp PATH=$PWD/test/huelle:$PATH; unset NEUREF TEIL LISTE   # neue Referenzen nie im vollen Lauf; TEIL heisst in usbfehler.sh etwas anderes
A=0; B=0; C=0
for n in $SATZ; do
  [ $n = pascal ] && [ "$PASCAL" != 1 ] && { echo "--      pascal           ausgelassen (PASCAL=1 schaltet ihn ein)" >> $E; C=$((C + 1)); continue; }
  for p in /proc/[0-9]*; do case "$(cat $p/comm 2>/dev/null)" in qemu*|dosbox*|bochs*) [ "$(readlink $p/cwd)" = "$PWD" ] && kill ${p#/proc/} 2>/dev/null;; esac; done   # nur eigene (andere Chats teilen die Sandbox)
  : > $DOSLISTE; exec 8>&-; ports $n && { exec 8> /tmp/rd2_hostports.sperre; flock -w 3600 8; }
  a=$(date +%s); timeout $(grenze $n) bash test/$n.sh > obj/voll/$n.txt 2>&1 < /dev/null 8>&- 9>&-; rc=$?; exec 8>&-
  f=$(grep -c "^FEHLER" obj/voll/$n.txt); o=$(grep -c "^ok" obj/voll/$n.txt); z=
  if [ $rc -eq 77 ] && [ $f -eq 0 ]; then e=--; C=$((C + 1)); z="  $(grep -m1 '^AUSGELASSEN' obj/voll/$n.txt | sed 's/^AUSGELASSEN [^:]*: /ausgelassen: /')"
  elif [ $rc -eq 0 ] && [ $f -eq 0 ] && [ $o -gt 0 ]; then e=ok; A=$((A + 1)); else e=FEHLER; B=$((B + 1)); [ $o -eq 0 ] && z="  keine Pruefung gelaufen"; [ $rc -eq 124 ] && z="  Zeitgrenze"; fi
  D=$(sort -u $DOSLISTE | tr '\n' ' ')
  printf "%-7s %-16s %3d ok %3d Fehler  rc=%d  %ds  DOS: %s%s\n" $e $n $o $f $rc $(( $(date +%s) - a )) "${D:-keines}" "$z" >> $E
done
rm -f $DOSLISTE; echo "fertig: $A ok, $B FEHLER, $C ausgelassen" >> $E; tail -1 $E
[ $B = 0 ] && [ $A -gt 0 ]
