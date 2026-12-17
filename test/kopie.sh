#!/bin/bash
# Dateioperationen FileJob (RDKOPIE.MOD): KOPTEST.EXE arbeitet A:\JOBS.TXT auf einer Platte C: ab, ohne Fragen (FJF_STILL = 4, FJF_ALLE = 2).
# Danach vergleicht der Rechner hier die Dateien auf C: und A: (Inhalt, Datum, Attribute, Muell-Liste). 512 KB Hauptspeicher.
cd "$(dirname "$0")/.."
export PATH="$PATH:/usr/sbin"; D=obj/kop; IMG=obj/kop.img; HD=obj/kop_hd.img; SER=obj/kop_com1.txt; F=0
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
rm -rf $D; mkdir -p $D/QUELLE/TIEF/LEER $D/QUELLE/ZWEI $D/aus
python3 - $D <<'PY'
import os, sys
d = sys.argv[1] + '/QUELLE'
for n, g in (('A.TXT', 10), ('GROSS.DAT', 70000), ('NULL.DAT', 0), ('TIEF/UNTEN.TXT', 4096), ('ZWEI/LANGNAME.BAK', 16384), ('ZWEI/B.TXT', 5000)):
    open(f'{d}/{n}', 'wb').write(bytes((i * 7 + len(n)) & 255 for i in range(g)))
open(sys.argv[1] + '/FUELL.DAT', 'wb').write(b'f' * 120000); open(sys.argv[1] + '/ALT.TXT', 'wb').write(b'alt'); open(sys.argv[1] + '/SYS.TXT', 'wb').write(b's')
for w, o, f in os.walk(sys.argv[1], topdown=False):
    for n in o + f: os.utime(os.path.join(w, n), (1700000000, 1700000000))
PY
T40=ABCDEFGH; LANG="$T40\\$T40\\$T40\\$T40\\$T40\\$T40"
# art flags ordner namen ziel                              Nummer: was
cat > $D/jobs.txt <<JOBS
1 4 A:\\ QUELLE C:\\ZIEL\\EBENE
1 4 A:\\ QUELLE C:\\ZIEL\\EBENE
1 6 A:\\ QUELLE C:\\ZIEL\\EBENE
1 4 A:\\ ALT.TXT C:\\ZIEL\\EBENE\\QUELLE
2 4 C:\\ZIEL\\EBENE\\ QUELLE C:\\NEU
2 4 C:\\NEU\\ QUELLE C:\\NEU\\QUELLE\\TIEF
1 4 A:\\ QUELLE C:\\NEU\\ZWEIT
4 4 C:\\NEU\\ QUELLE
4 4 C:\\NEU\\ZWEIT\\ QUELLE
3 4 C:\\ NEU
5 4 C:\\PAPIERK\\ QUELLE
1 12 C:\\NEU\\QUELLE\\ A.TXT,ZWEI C:\\NEU\\QUELLE
8 4 C:\\NEU\\QUELLE\\ A1.TXT
1 4 C:\\NEU\\QUELLE\\ A1.TXT C:\\
2 4 C:\\NEU\\QUELLE\\ A1.TXT A:\\
6 4 C:\\NEU\\QUELLE\\ A.TXT GROSS.DAT
6 4 C:\\NEU\\QUELLE\\ A.TXT ZU.LANG
6 4 C:\\NEU\\QUELLE\\ A.TXT neu.txt
7 4 C:\\NEU\\ x ORDNER
7 4 C:\\NEU\\ x ORDNER
3 4 C:\\ SYS.TXT
4 4 A:\\ ALT.TXT
2 4 C:\\ GROSS1.DAT,GROSS2.DAT A:\\
1 4 C:\\NEU\\ QUELLE C:\\$LANG
4 4 C:\\NEU\\QUELLE\\ GROSS.DAT,NULL.DAT
3 4 C:\\PAPIERK\\ NULL.DAT
1 4 C:\\NEU\\ FEHLT C:\\
8 4 C:\\NEU\\QUELLE\\ ZWEI1
3 4 C:\\NEU\\QUELLE\\ ZWEI1
JOBS
python3 -c "
import sys; s = open(sys.argv[1]).read().replace('\n', '\r\n'); open(sys.argv[1], 'w', newline='').write(s)" $D/jobs.txt
bash tools/mkhd.sh $HD >/dev/null || exit 1; C="-i $HD@@32256"
printf '@echo off\nA:\\KB512.COM\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\KOPTEST.EXE\nA:\\FDAPM.COM POWEROFF\n' > $D/ae.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') KOPTEST.EXE" FMT=720 bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null || exit 1
nasm -f bin -o obj/KB512.COM test/m512/KB512.ASM && mcopy -o -i $IMG obj/KB512.COM ::/
mcopy -m -s -i $IMG $D/QUELLE $D/ALT.TXT ::/ && mcopy -i $IMG $D/jobs.txt ::/JOBS.TXT
python3 - $D <<'PY'
import os, sys
for k in (1, 2): open(f'{sys.argv[1]}/GROSS{k}.DAT', 'wb').write(os.urandom(700000 if k == 2 else 3000))
PY
mcopy -m $C $D/GROSS1.DAT $D/GROSS2.DAT $D/SYS.TXT ::/ && mattrib $C +s ::/SYS.TXT
rm -f $SER; touch $SER
timeout 240 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -drive file=$HD,format=raw,if=ide,index=0 -boot a -serial file:$SER -monitor none >/dev/null 2>&1
tr -d '\r' < $SER | grep '^KOPTEST: [0-9]' | sed 's/KOPTEST: //' > $D/erg.txt
z() { ok "$2" "[ \"\$(sed -n ${1}p $D/erg.txt | cut -d' ' -f2-6)\" = '$3' ]"; [ "$(sed -n ${1}p $D/erg.txt | cut -d' ' -f2-6)" = "$3" ] || echo "       $(sed -n ${1}p $D/erg.txt) erwartet $3"; }
#  rc Fehler fertig flags art
z 1 "Ordner kopieren, Ziel wird angelegt" "1 0 1 4 1"
z 2 "noch einmal, ohne Fragen: alles uebersprungen" "1 0 1 32772 1"
z 3 "noch einmal, alles ersetzen" "1 0 1 6 1"
z 4 "Datei nach C:" "1 0 1 4 1"
z 5 "Ordner auf demselben Laufwerk verschieben" "1 0 1 4 2"
z 6 "Ordner in sich selbst: abgelehnt" "0 101 0 4 2"
z 7 "zweite Fassung kopieren" "1 0 1 4 1"
z 8 "Ordner in den Muell" "1 0 1 4 4"
z 9 "gleichnamiger Ordner in den Muell" "1 0 1 4 4"
z 10 "Ordner NEU endgueltig loeschen" "1 0 1 4 3"
z 11 "Ordner aus dem Muell zurueck, fehlender Ordner NEU entsteht wieder" "1 0 1 4 5"
z 12 "Kopie im selben Ordner unter neuem Namen" "1 0 2 12 1"
z 13 "Attribute setzen" "1 0 1 4 8"
z 14 "geschuetzte, versteckte Datei kopieren" "1 0 1 4 1"
z 15 "geschuetzte, versteckte Datei auf die Diskette verschieben" "1 0 1 4 2"
z 16 "Umbenennen auf vorhandenen Namen: abgelehnt" "0 102 0 4 6"
z 17 "ungueltiger Name: abgelehnt" "0 103 0 4 6"
z 18 "Umbenennen" "1 0 1 4 6"
z 19 "neuer Ordner" "1 0 1 4 7"
z 20 "neuer Ordner, den es gibt: abgelehnt" "0 102 0 4 7"
z 21 "Systemdatei ohne Fragen: bleibt" "0 13 0 4 3"
z 22 "Muell auf Diskette: gleich geloescht" "1 0 1 4 3"
z 23 "Diskette voll: Abbruch nach der ersten Datei" "0 7 1 4 2"
z 24 "Pfad zu lang: abgelehnt" "0 100 0 4 1"
z 25 "zwei Dateien in den Muell" "1 0 2 4 4"
z 26 "eine im Muell endgueltig loeschen" "1 0 1 4 3"
z 27 "Datei gibt es nicht" "0 3 0 4 1"
z 28 "Ordner geschuetzt und versteckt" "1 0 1 4 8"
z 29 "geschuetzten Ordner loeschen" "1 0 1 4 3"
hat() { mdir -a $1 "$2" >/dev/null 2>&1; }
mcopy -m -n -s $C ::/NEU/QUELLE $D/aus/ 2>/dev/null
for n in TIEF/UNTEN.TXT ZWEI/LANGNAME.BAK ZWEI/B.TXT; do ok "Inhalt und Datum nach Muell und zurueck: $n" "cmp -s $D/QUELLE/$n $D/aus/QUELLE/$n && [ \$(stat -c %Y $D/QUELLE/$n) = \$(stat -c %Y $D/aus/QUELLE/$n) ]"; done
ok "leerer Unterordner kam mit" "[ -d $D/aus/QUELLE/TIEF/LEER ]"
ok "umbenannt: NEU.TXT mit dem Inhalt von A.TXT" "cmp -s $D/QUELLE/A.TXT $D/aus/QUELLE/NEU.TXT && ! hat '$C' ::/NEU/QUELLE/A.TXT"
ok "C:\\ZIEL\\EBENE ist leer, ALT.TXT zog mit um" "! hat '$C' ::/ZIEL/EBENE/QUELLE && [ -f $D/aus/QUELLE/ALT.TXT ]"
ok "Kopie behaelt die Attribute" "mattrib $C ::/A1.TXT | grep -q 'A*.*HR\|H.*R'"
ok "verschoben nach A: (Quelle weg)" "hat '-i $IMG' ::/A1.TXT && ! hat '$C' ::/NEU/QUELLE/A1.TXT"
ok "Diskette voll: keine halbe Datei, Quelle bleibt" "hat '-i $IMG' ::/GROSS1.DAT && ! hat '-i $IMG' ::/GROSS2.DAT && mcopy -n $C ::/GROSS2.DAT $D/aus/ && cmp -s $D/GROSS2.DAT $D/aus/GROSS2.DAT"
ok "Systemdatei noch da" "hat '$C' ::/SYS.TXT"
ok "geschuetzter Ordner ZWEI1 weg" "! hat '$C' ::/NEU/QUELLE/ZWEI1"
ok "Pfad zu lang: nichts angelegt" "! hat '$C' ::/$T40/$T40/$T40/$T40/$T40/$T40/QUELLE/TIEF/LEER"
ok "Muell-Liste: genau die zwei Eintraege, die noch da liegen" "[ \"\$(mtype $C ::/PAPIERK/PAPIERK.LST | tr -d '\r')\" = \"\$(printf 'QUELLE1|C:\\\\NEU\\\\ZWEIT\\\\QUELLE\nGROSS.DAT|C:\\\\NEU\\\\QUELLE\\\\GROSS.DAT')\" ]"
mcopy -n $C ::/PAPIERK/GROSS.DAT $D/aus/ 2>/dev/null; ok "Datei im Muell unveraendert" "cmp -s $D/QUELLE/GROSS.DAT $D/aus/GROSS.DAT"
ok "keine Zwischendateien" "! mdir -/ -b $C ::/ | grep -q '\\$\\$'"
ok "Dateisystem C: und A: in Ordnung" "dd if=$HD of=$D/c.fat bs=512 skip=63 2>/dev/null; fsck.fat -n $D/c.fat >/dev/null && fsck.fat -n $IMG >/dev/null"
ok "Speicher nach dem Ende vollstaendig zurueck" "tr -d '\r' < $SER | grep -q 'KOPTEST: Speicher ok' && grep -q 'Speicher vollstaendig zurueck' $SER"
[ $F = 0 ] && echo "Dateioperationen: alles ok"; exit $F
