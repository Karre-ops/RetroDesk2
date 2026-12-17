#!/bin/bash
# Dateimanager RDDATEI.EXE: Eigenschaften (RDEIGEN.MOD), Anzeigen (F3), Bearbeiten (F4), Suchen (Strg+F), neue Textdatei, Hilfe (F1). QEMU, Rechner mit 1 MB, Testdiskette 1,44 MB.
# Laeufe: vga, cga (deutsch) und en (VGA, englisch). Ohne Argument alle. Bilder obj/dplus_<lauf>_*.ppm, geprueft werden Protokoll und Diskette.
cd "$(dirname "$0")/.."
LAEUFE=${*:-vga cga en}; export PATH="$PATH:/usr/sbin"; D=obj/dplus; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
zahl() { tr -d '\r' < $SER | grep -c -- "$1" || true; }
waitn() { for i in $(seq 150); do [ "$(zahl "$1")" -ge "$2" ] && { sleep 0.7; return 0; }; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; Q "screendump obj/dplus_${L}_haengt.ppm"; kill $QP; return 1; }
ok() { if eval "$2"; then echo "ok     $L: $1"; else echo "FEHLER $L: $1"; F=1; fi; }
t() { local a=(); for k in "$@"; do a+=("sendkey $k" sleep0.35); done; Q "${a[@]}"; }
nach() { local m=$1 n=$(($(zahl "$1") + 1)); shift; t "$@"; waitn "$m" $n; }
python3 -c "import shutil; shutil.rmtree('$D', True)"; mkdir -p $D/Q/SUB/TIEF $D/Q/LEER
python3 - $D <<'PY'
import os, sys
d = sys.argv[1]
def w(n, g): open(f'{d}/Q/{n}', 'wb').write((b'Zeile mit Text\r\n' * (g // 16 + 1))[:g])
w('ALT.TXT', 3000); w('BRIEF.TXT', 1234); w('DATEN.DAT', 500); w('SUB/BRIEF2.DOC', 4000); w('SUB/TIEF/MEINBRIE.TXT', 50); w('SUB/TIEF/X.BAS', 7)
for p, o, f in os.walk(d, topdown=False):
    for n in o + f: os.utime(os.path.join(p, n), (1790000000, 1790000000))
PY
lauf() {
  waitn "DATEI: bereit" 1 || return 1; sleep 1
  nach "EIGEN: Eigenschaften" b alt-ret || return 1; Q "screendump obj/dplus_${L}_1.ppm"
  nach "EIGEN: KOPIE\|KOPIE: fertig" alt-$RO ret || return 1                         # BRIEF.TXT schreibgeschuetzt
  nach "EIGEN: Eigenschaften" s alt-ret || return 1; Q "screendump obj/dplus_${L}_2.ppm"; t esc      # Ordner SUB zaehlen
  nach "EIGEN: Eigenschaften" ctrl-a alt-ret || return 1; Q "screendump obj/dplus_${L}_3.ppm"; nach "DATEI: Eintraege" alt-$VE ret || return 1   # alle: versteckt dazu
  nach "DATEI: Eintraege 0" f5 || return 1                                            # alles versteckt
  nach "DATEI: Eintraege 5" alt-$AN $VZ || return 1                                     # Versteckte zeigen
  nach "EIGEN: Suchen" ctrl-f || return 1; t backspace backspace backspace b r i e; nach "EIGEN: Suche " ret || return 1; Q "screendump obj/dplus_${L}_4.ppm"
  nach 'DATEI: Ordner A:\\Q\\SUB\\TIEF' m ret || return 1; Q "screendump obj/dplus_${L}_5.ppm"
  nach "DATEI: anzeigen" f3 || return 1; sleep 4; t x; sleep 0.5; Q "screendump obj/dplus_${L}_6.ppm"; t esc; sleep 1.5
  nach "DATEI: bearbeiten" f4 || return 1; sleep 4; t x; sleep 0.5; Q "screendump obj/dplus_${L}_7.ppm"; t ctrl-s; sleep 2; t esc; sleep 1.5
  nach "EIGEN: Laufwerk" tab home alt-ret || return 1; Q "screendump obj/dplus_${L}_8.ppm"; t ret tab
  t shift-f10; Q "screendump obj/dplus_${L}_9.ppm"; t $NT; nach "DATEI: Eintraege" l i e s ret || return 1; Q "screendump obj/dplus_${L}_10.ppm"
  nach "HILFE: Start" f1 || return 1; sleep 2; Q "screendump obj/dplus_${L}_11.ppm"; t esc; sleep 2
  t alt-x
}
for L in $LAEUFE; do
  IMG=obj/dplus_$L.img; SER=obj/dplus_$L.txt; SOCK=/tmp/qmon_dplus_$L.sock; G=VGA; RO=s; VE=v; AN=a; VZ=v; NT=t; [ $L = cga ] && G=CGA; [ $L = en ] && { RO=r; VE=h; AN=v; VZ=h; NT=i; }
  printf '@echo off\nrem RDEIGEN.MOD RDKOPIE.MOD RDEDIT.EXE HILFE.EXE RDPRN.MOD\nA:\\RD2\\RD2.EXE /NOMAUS /%s A:\\RD2\\RDDATEI.EXE T A:\\Q\\\nA:\\FDAPM.COM POWEROFF\n' $G > $D/ae.txt
  FMT=1440 bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null || exit 1
  mcopy -m -s -i $IMG $D/Q ::/; mcopy -o -i $IMG out/RD2.HLP ::/RD2/; printf '[System]\r\nSprache=%s\r\n' $([ $L = en ] && echo EN || echo DE) > $D/RD2.INI; mcopy -o -i $IMG $D/RD2.INI ::/RD2/RD2.INI
  rm -f $SER $SOCK obj/dplus_${L}_*.ppm; touch $SER
  timeout 300 qemu-system-i386 -m 1 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
  lauf || { wait $QP; continue; }
  wait $QP; P=obj/dplus_p.txt; tr -d '\r' < $SER | iconv -f cp437 -t utf8 > $P
  ok "Ende, Speicher vollstaendig zurueck" "grep -q 'DATEI: Ende' $P && grep -q 'Speicher vollstaendig zurueck' $P"
  ok "Groesse von BRIEF.TXT" "grep -qE '1.234 (Bytes|bytes)' $P"
  ok "Inhalt von SUB: 3 Dateien, 1 Ordner, 4.057 Bytes" "grep -qE ' 3 (Dateien|files), 1 (Ordner|folders), 4.057 ' $P"
  ok "Auswahl: 6 Dateien, 3 Ordner, 8.791 Bytes" "grep -qE ' 6 (Dateien|files), 3 (Ordner|folders), 8.791 ' $P"
  ok "BRIEF.TXT: schreibgeschuetzt und versteckt, ALT.TXT nur versteckt" "mattrib -i $IMG ::/Q/BRIEF.TXT | grep -q 'A *HR' && mattrib -i $IMG ::/Q/ALT.TXT | grep -q 'A *H ' "
  ok "Suche brie: 3 Treffer" "grep -qE 'EIGEN: Suche 3 (Treffer|matches) in A:.Q' $P"
  ok "neue Textdatei LIES.TXT, leer" "mdir -i $IMG ::/Q/SUB/TIEF/LIES.TXT | grep -qE 'LIES +TXT +0 '"
  ok "Bearbeiten aendert die Datei, Anzeigen nicht" "[ \$(mtype -i $IMG ::/Q/SUB/TIEF/MEINBRIE.TXT | wc -c) = 51 ]"
done
exit $F
