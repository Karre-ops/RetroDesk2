#!/bin/bash
# Plaetze fuer Module (29.12.2026): Auf dem Pentium waren mit S3, Netz, Klang, Mischer und Fernsteuerung alle 16 dauernd belegt, RD > Info meldete
# "Fehler bei SHELLX.MOD (Code 7)". Der Kern holt Plaetze jetzt nach Bedarf aus dem freien
# Speicher. MODVIEL laedt 30 Kopien von TESTMOD, ruft alle, gibt sie frei, zweimal; dann noch einmal bei vollem Speicher.
cd "$(dirname "$0")/.."; IMG=obj/modplatz.img; SER=obj/modplatz_com1.txt; F=0
pruef() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
printf '@echo off\r\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\MODVIEL.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' > obj/ae_modplatz.txt
FMT=1440 NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') MODVIEL.EXE" bash tools/mkdisk.sh $IMG obj/ae_modplatz.txt >/dev/null 2>&1 || { echo "FEHLER mkdisk.sh"; exit 1; }
for i in $(seq -w 30); do mcopy -o -i $IMG out/TESTMOD.MOD ::/RD2/M$i.MOD || exit 1; done
rm -f $SER; timeout 120 qemu-system-i386 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER >/dev/null 2>&1
L=$(tr -d '\r' < $SER); wert() { echo $((16#$(echo "$L" | grep -a "$1 0x" | tail -1 | sed 's/.*0x//; s/[^0-9A-F].*//;s/^$/0/'))); }
G=$(wert "MODVIEL: geladen"); N=$(wert "MODVIEL: noch einmal")
echo "       zusaetzlich geladen: $G"
pruef "30 Module neben denen des Systems (vorher 9)" "[ $G = 30 ] && [ $(wert 'MODVIEL: Fehler') = 0 ]"
V=$(wert "MODVIEL: Speicher voll"); echo "       bei vollem Speicher: $V"
pruef "Speicher voll: alle geladen oder sauber abgelehnt (Code 1)" "echo \"\$L\" | grep -q 'MODVIEL: Speicher voll' && { [ $V = 30 ] || [ $(wert 'MODVIEL: Fehler dabei') = 1 ]; }"
pruef "alle rechnen richtig" "echo \"\$L\" | grep -q 'falsche Ergebnisse 0x00000000'"
pruef "nach dem Freigeben passen wieder gleich viele" "[ $G = $N ]"
pruef "Speicher vollstaendig zurueck" "echo \"\$L\" | grep -q 'RD2: Speicher vollstaendig zurueck'"
[ $F = 0 ] && echo "modplatz: alles ok" || echo "modplatz: FEHLER"; exit $F
