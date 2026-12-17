#!/bin/bash
# Dateimanager und RDPACK.MOD: packen, zu einem Archiv mit 300 Eintraegen hinzufuegen, entpacken, vorhandene Dateien, kaputtes Archiv, Abbruch mit Esc.
# Laeufe vga, cga (deutsch) und en. Ohne Argument alle. QEMU mit 1 MB, Diskette 1,44 MB. Bilder obj/dzip_<lauf>_*.ppm; die Archive prueft Python.
cd "$(dirname "$0")/.."
LAEUFE=${*:-vga cga en}; export PATH="$PATH:/usr/sbin"; D=obj/dzip; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
zahl() { tr -d '\r' < $SER | grep -c -- "$1" || true; }
waitn() { for i in $(seq 250); do [ "$(zahl "$1")" -ge "$2" ] && { sleep 0.7; return 0; }; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; Q "screendump obj/dzip_${L}_haengt.ppm"; kill $QP; return 1; }
ok() { if eval "$2"; then echo "ok     $L: $1"; else echo "FEHLER $L: $1"; F=1; fi; }
t() { local a=(); for k in "$@"; do a+=("sendkey $k" sleep0.35); done; Q "${a[@]}"; }
nach() { local m=$1 n=$(($(zahl "$1") + 1)); shift; t "$@"; waitn "$m" $n; }
python3 -c "import shutil; shutil.rmtree('$D', True)"; mkdir -p $D/Q/SUB/TIEF $D/Q/DA
python3 - $D <<'PY'
import os, sys, zipfile, random
d = sys.argv[1]; random.seed(3); q = d + '/Q/'
def w(n, b): open(q + n, 'wb').write(b)
w('ALT.TXT', b'Zeile mit Text\r\n' * 200); w('SUB/BRIEF.DOC', b'Hallo\r\n' * 500); w('SUB/TIEF/X.BAS', b'10 PRINT\r\n'); w('SUB/LEER.DAT', b'')
w('GROSS.BIN', bytes(random.getrandbits(8) for _ in range(300000)))
for n in ('EINS.TXT', 'ZWEI.TXT'): w('DA/' + n, b'alt')
with zipfile.ZipFile(q + 'DA.ZIP', 'w', zipfile.ZIP_DEFLATED) as z:
    for n in ('EINS.TXT', 'ZWEI.TXT'): z.writestr(zipfile.ZipInfo(n, (2020, 5, 6, 7, 8, 10)), b'neu ' * 100)
with zipfile.ZipFile(q + 'VIELE.ZIP', 'w', zipfile.ZIP_DEFLATED) as z:
    for i in range(300): e = zipfile.ZipInfo('v/Langer Name %03d.text' % i); e.extra = b'\x99\x99\x02\x00ab'; z.writestr(e, b'%03d' % i)
w('KAPUTT.ZIP', open(q + 'DA.ZIP', 'rb').read().replace(b'neu ', b'nEu '))
b = bytearray(open(q + 'DA.ZIP', 'rb').read()); i = b.index(b'PK\x01\x02'); b[i + 16] ^= 1; w('KAPUTT.ZIP', bytes(b))
PY
lauf() {   # Reihenfolge der Liste: DA SUB | ALT.TXT DA.ZIP GROSS.BIN KAPUTT.ZIP VIELE.ZIP
  waitn "DATEI: bereit" 1 || return 1; sleep 1
  t s alt-$ME; Q "screendump obj/dzip_${L}_1.ppm"; t $PK; Q "screendump obj/dzip_${L}_2.ppm"; nach "DATEI: Eintraege 8" ret || return 1            # SUB -> SUB.ZIP
  Q "screendump obj/dzip_${L}_3.ppm"
  nach "DATEI: Eintraege" alt-$ME $EP ret || return 1; Q "screendump obj/dzip_${L}_4.ppm"                                          # SUB.ZIP -> SUB\SUB
  t a alt-$ME $PK backspace backspace backspace backspace backspace backspace backspace v i e l e ret; Q "screendump obj/dzip_${L}_5.ppm"
  nach "DATEI: Eintraege" ret || return 1                                                                                          # ALT.TXT zu VIELE.ZIP
  t home down down down alt-$ME $EP ret; Q "screendump obj/dzip_${L}_6.ppm"; nach "PACK: fertig" tab tab ret ret || return 1         # DA.ZIP: EINS nein, ZWEI ja
  nach "PACK: Fehler" k alt-$ME $EP ret || return 1; Q "screendump obj/dzip_${L}_7.ppm"; nach "PACK: fertig" ret || return 1       # KAPUTT.ZIP
  t g alt-$ME $PK ret; nach "PACK: Ende mit Fehler 13" esc || return 1; Q "screendump obj/dzip_${L}_8.ppm"                          # Abbruch
  t alt-x
}
for L in $LAEUFE; do
  IMG=obj/dzip_$L.img; SER=obj/dzip_$L.txt; SOCK=/tmp/qmon_dzip_$L.sock; G=VGA; ME=d; PK=p; EP=n;
  [ $L = cga ] && G=CGA; [ $L = en ] && { ME=f; PK=k; EP=t; }
  printf '@echo off\nrem RDKOPIE.MOD\nA:\\RD2\\RD2.EXE /NOMAUS /%s A:\\RD2\\RDDATEI.EXE T A:\\Q\\\nA:\\FDAPM.COM POWEROFF\n' $G > $D/ae.txt
  FMT=1440 bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null || exit 1
  mcopy -m -s -i $IMG $D/Q ::/; printf '[System]\r\nSprache=%s\r\n' $([ $L = en ] && echo EN || echo DE) > $D/RD2.INI; mcopy -o -i $IMG $D/RD2.INI ::/RD2/RD2.INI
  rm -f $SER $SOCK obj/dzip_${L}_*.ppm; touch $SER
  timeout 400 qemu-system-i386 -m 1 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
  lauf || { wait $QP; continue; }
  wait $QP; P=obj/dzip_p.txt; tr -d '\r' < $SER | iconv -f cp437 -t utf8 > $P
  ok "Ende, Speicher vollstaendig zurueck" "grep -q 'DATEI: Ende' $P && grep -q 'Speicher vollstaendig zurueck' $P"
  python3 -c "import shutil; shutil.rmtree('$D/aus', True)"; mkdir -p $D/aus; mcopy -m -s -n -i $IMG ::/Q $D/aus/
  python3 - $D $L <<'PY' || F=1
import os, sys, zipfile, time
d, l = sys.argv[1:3]; q = d + '/Q/'; a = d + '/aus/Q/'; f = 0
def lies(p): return open(p, 'rb').read() if os.path.exists(p) else None
def pr(t, b):
    global f; f |= not b; print(('ok    ' if b else 'FEHLER'), l + ': ' + t)
try:
    z = zipfile.ZipFile(a + 'SUB.ZIP'); pr('SUB.ZIP: Ordner mit 3 Dateien, Inhalt gleich', z.testzip() is None and sorted(z.namelist()) == ['SUB/BRIEF.DOC', 'SUB/LEER.DAT', 'SUB/TIEF/X.BAS'] and all(z.read(n) == lies(q + n) for n in z.namelist()))
except Exception as e: pr('SUB.ZIP %r' % e, 0)
pr('SUB.ZIP entpackt nach SUB\\SUB', all(lies(a + 'SUB/' + n) == lies(q + n) for n in ('SUB/BRIEF.DOC', 'SUB/LEER.DAT', 'SUB/TIEF/X.BAS')))
try:
    z = zipfile.ZipFile(a + 'VIELE.ZIP'); i = z.infolist()
    pr('VIELE.ZIP: 301 Eintraege, lange Namen und Zusatzfelder erhalten', z.testzip() is None and len(i) == 301 and i[299].filename == 'v/Langer Name 299.text' and i[299].extra == b'\x99\x99\x02\x00ab' and z.read('ALT.TXT') == lies(q + 'ALT.TXT'))
except Exception as e: pr('VIELE.ZIP %r' % e, 0)
pr('DA.ZIP: EINS.TXT behalten, ZWEI.TXT ersetzt', lies(a + 'DA/EINS.TXT') == b'alt' and lies(a + 'DA/ZWEI.TXT') == b'neu ' * 100)
pr('ZWEI.TXT mit Datum aus dem Archiv', time.localtime(os.path.getmtime(a + 'DA/ZWEI.TXT'))[:5] == (2020, 5, 6, 7, 8))
pr('KAPUTT.ZIP: EINS.TXT nicht angelegt, ZWEI.TXT da', not os.path.exists(a + 'KAPUTT/EINS.TXT') and lies(a + 'KAPUTT/ZWEI.TXT') == b'neu ' * 100)
pr('Abbruch: kein GROSS.ZIP, keine Zwischendateien', not os.path.exists(a + 'GROSS.ZIP') and not [n for p, o, g in os.walk(a) for n in g if '.$' in n])
sys.exit(f)
PY
done
exit $F
