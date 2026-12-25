#!/bin/bash
# Voller Testsatz: alle test/*.sh nacheinander (ohne Messungen und schnell.sh), je hoechstens 6 Minuten (ziehen 10, voll2d 15, boese 12, strom und usbk32 15).
# Ergebnis: obj/voll/<name>.txt je Test, Zusammenfassung obj/voll/ERGEBNIS.txt
# pascal (braucht Turbo Pascal und Free Pascal) laeuft nur mit PASCAL=1: nach Aenderungen an tools/mkpas.py, sdk/RD2PAS.ASM, RDRC /PAS
cd "$(dirname "$0")/.."
mkdir -p obj/voll; [ -n "$1" ] || : > obj/voll/ERGEBNIS.txt   # $1: ab diesem Test weitermachen
# bootlw braucht obj/inst_hd.img aus install.sh, dosshell obj/ifmt_hd.img aus install_fmt.sh: laufen direkt danach; notaus und papierk obj/satz_hd.img aus satz.sh: laeuft vor notaus
LISTE=$(ls test/*.sh | grep -v '/bootlw.sh$\|/dosshell.sh$\|/satz.sh$' | sed 's|test/notaus.sh|test/satz.sh test/notaus.sh|; s|test/install.sh|test/install.sh test/bootlw.sh|; s|test/install_fmt.sh|test/install_fmt.sh test/dosshell.sh|')
for t in $LISTE; do
    n=$(basename $t .sh)
    [ -n "$1" ] && [[ "$n" < "$1" ]] && [ "$n" != bootlw ] && continue
    [ -n "$1" ] && [ "$n" = bootlw ] && [[ "install" < "$1" ]] && continue
    case $n in voll|schnell|bench|bench_modi|kurz) continue;; esac
    [ $n = pascal ] && [ "$PASCAL" != 1 ] && { echo "--      pascal           ausgelassen (PASCAL=1 schaltet ihn ein)" >> obj/voll/ERGEBNIS.txt; continue; }
    for p in /proc/[0-9]*; do case "$(cat $p/comm 2>/dev/null)" in qemu*|dosbox) [ "$(readlink $p/cwd)" = "$PWD" ] && kill ${p#/proc/} 2>/dev/null;; esac; done   # nur eigene (andere Chats teilen die Sandbox)
    a=$(date +%s)
    g=360; [ $n = ziehen ] && g=600; [ $n = voll2d ] && g=900; [ $n = boese ] && g=720; [ $n = usbk32 -o $n = strom ] && g=900   # gemessen 25.12.2026 mit KERN32: boese 210 s, strom 464, usbk32 509, usbfehler 194, usb 209, tsr13, platten und verlust unter 40; ziehen 380 bis 471 s, voll2d 547 s; usbk32: hoechstens zwei QEMU gleichzeitig
    timeout $g bash $t > obj/voll/$n.txt 2>&1 < /dev/null; rc=$?
    f=$(grep -c "^FEHLER" obj/voll/$n.txt); o=$(grep -c "^ok" obj/voll/$n.txt)
    if [ $rc -eq 0 ] && [ $f -eq 0 ]; then e=ok; else e=FEHLER; fi
    printf "%-7s %-16s %3d ok %3d Fehler  rc=%d  %ds\n" $e $n $o $f $rc $(( $(date +%s) - a )) >> obj/voll/ERGEBNIS.txt
done
echo fertig >> obj/voll/ERGEBNIS.txt
