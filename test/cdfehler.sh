#!/bin/bash
# RDCD.COM bei gestoerten Laufwerken und beschaedigten CDs (docs/CDROM.md), nur Emulator, hoechstens ein QEMU gleichzeitig.
# 1 probe:  ATAPI-Teil von RDCD.C und CDDA.H gegen ein nachgebildetes Laufwerk (test/cd/CDPROBE.C): stehende Uhr, Mitternacht, unsinnige
#           Bytezahlen, Ruecksetzen nach Zeitfehler, belegte Anschluesse, fremde Karte an 1E8h
# 2 iso:    beschaedigte Verzeichnisse: DIR und TYPE enden, unversehrte Dateien bleiben lesbar
# 3 wechsel: CD-Wechsel bei offener Datei und laufender Suche: Fehler 34 statt Daten der neuen CD; dieselbe CD wieder eingelegt: weiter.
#           Auch mit CDs, die sich nur in den Unterordnern oder in der Laenge unterscheiden
# 4 kopf:   Geraetekopf: im Zeitgeberinterrupt gerufen, waehrend der Treiber arbeitet: Fehler im Statuswort; am DOS-freien Kern
#           schreibt der Kern dabei nicht auf die Platte am selben Kabel
# 5 anschluss: Laufwerk am dritten Anschluss (1E8h) gefunden
# 6 haenger: Laufwerk antwortet nicht mehr: Fehler statt Stillstand, danach wieder lesbar. Drosselung 1 Byte/s: bei 500 kamen am DOS-freien Kern (kleine Lesebefehle) noch Daten, das Laufwerk war nur langsam (28.12.2026)
# Aufruf: test/cdfehler.sh [probe|iso|wechsel|kopf|anschluss|haenger ...]   (RDCD=Datei: anderer Treiber fuer 2 bis 6)
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
F=0; T=obj/cdf; S=/tmp/qmon_cdf.sock; SER=$T/com1.txt; export QMON=$S; CD=${RDCD:-out/RDCD.COM}
mkdir -p $T /tmp
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 10 python3 test/qemu/qmon.py "$@" 2>/dev/null; }
W() { local i; for i in $(seq ${2:-300}); do grep -aq "$1" $SER 2>/dev/null && return 0; kill -0 $QP 2>/dev/null || break; sleep 0.2; done; grep -aq "$1" $SER && return 0; echo "       vergeblich: $1"; return 1; }
hat() { tr -d '\r' < $SER | grep -aq "$1"; }
wert() { tr -d '\r' < $SER | grep -a "$1" | head -1; }
disk() { printf '@echo off\n%b\nA:\\FDAPM.COM POWEROFF\n' "$1" > $T/ae.txt; FMT=1440 NUR="RD2.EXE" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1; shift; mcopy -o -i $T/a.img "$@" ::/ || { echo "FEHLER Diskette"; exit 1; }; }
start() { rm -f $S $SER; touch $SER; timeout ${ZEIT:-120} qemu-system-i386 -m 8 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$S,server,nowait "$@" >$T/qemu.log 2>&1 & QP=$!; }
bau() { wcc -q -bt=dos -ms -0 -os -s -w3 -i=$T -fo=$T/$1.obj test/cd/$1.C >$T/$1.txt && wlink option quiet system dos name $T/$1.EXE file $T/$1.obj || { cat $T/$1.txt; echo "FEHLER $1 nicht uebersetzt"; exit 1; }; }
probe() {
  echo "=== nachgebildetes Laufwerk"   # immer mit dem FreeDOS-Kern: reine Rechnung ohne echte Ports, unter RDKERN.SYS dauert sie in QEMU 150-mal so lange (Ursache offen)
  local Q1=${CDSRC:-src/cd}
  sed -e 's/^#include <conio.h>/BYTE m_inp(WORD p); void m_outp(WORD p, BYTE w); WORD m_inpw(WORD p); WORD m_takt(void); void m_insw(WORD p, void __far *z, WORD n); void m_outsw(WORD p, void *q, WORD n);/' \
      -e 's/^#pragma intrinsic(inp, outp, inpw, outpw, /#pragma intrinsic(/' -e '/^#pragma aux \(insw_\|outsw_\)/d' -e '/^void \(insw_\|outsw_\)(/d' \
      -e 's/^#define TAKT .*/#define TAKT m_takt()/' -e 's/\binsw_(/m_insw(/g; s/\boutsw_(/m_outsw(/g; s/\binpw(/m_inpw(/g; s/\binp(/m_inp(/g; s/\boutp(/m_outp(/g' \
      -e 's/^void main(void)/void rdcd_main(void)/' -e 's/^extern struct { WORD ax,/struct { WORD ax,/' -e 's/^typedef unsigned char BYTE;.*$//' $Q1/RDCD.C > $T/rdcd.tmp
  { echo 'typedef unsigned char BYTE; typedef unsigned short WORD; typedef unsigned long DWORD;'; cat $T/rdcd.tmp; } > $T/RDCDT.C
  sed -e '/^#pragma aux/d' -e '/^unsigned char cd_in(/d; /^void cd_out(/d; /^unsigned cd_inw(/d' -e 's/^#define CD_TAKT .*/#define CD_TAKT m_takt()/' \
      -e 's/\bcd_inw(/m_inpw(/g; s/\bcd_in(/m_inp(/g; s/\bcd_out(/m_outp(/g' $Q1/CDDA.H > $T/CDDAT.H
  bau CDPROBE
  KERN32= disk "ctty aux\n$(for i in $(seq 13); do printf 'A:\\\\CDPROBE.EXE %d\\n' $i; done)echo ENDE" $T/CDPROBE.EXE
  start; W '^ENDE' 550; Q quit >/dev/null; wait $QP 2>/dev/null
  grep -a '^FALL' $SER | tr -d '\r' | sed 's/^/       /'
  ok "BIOS-Uhr steht: Befehl und Warten auf die CD enden" "hat '^FALL 1: Uhr steht: 2' && hat '^FALL 2: Uhr steht, bereit: 1'"
  ok "Mitternacht: kein vorzeitiger Abbruch" "hat '^FALL 3: Mitternacht: 0 64'"
  ok "Datenanforderung ohne Bytes: Fehler, Laufwerk zurueckgesetzt" "hat '^FALL 4: null Bytes: 2, zurueckgesetzt [1-9]'"
  ok "ungerade Bytezahl: nichts hinter den Puffer geschrieben" "hat '^FALL 5: 5 Bytes: 0 5 05 EE'"
  ok "Laufwerk liefert ohne Ende: Fehler, Puffer eingehalten" "hat '^FALL 6: endlose Daten: 2, dahinter EE'"
  ok "nach Zeitfehler zurueckgesetzt, naechster Befehl geht" "hat '^FALL 7: nach Zeitfehler: 2, zurueckgesetzt [1-9], naechster Befehl 0 64'"
  ok "heiles Laufwerk" "hat '^FALL 8: heil: 0 64 01 40 EE' && hat '^FALL 12: Suche: 1 170 1, Steuerung 08'"
  ok "belegtes zweites Geraet: Festplatte wieder gewaehlt, Interrupt frei (Treiber)" "hat '^FALL 9: .*: 0, gewaehlt A0, Steuerung 08'"
  ok "belegtes zweites Geraet: Festplatte wieder gewaehlt, Interrupt frei (Installation)" "hat '^FALL 10: .*: 0, gewaehlt A0, Steuerung 08'"
  ok "belegter Anschluss bleibt unberuehrt (Installation)" "hat '^FALL 13: .*: 0, gewaehlt B0, Steuerung 08'"
  ok "fremde Karte an 1E8h wird nicht beschrieben" "hat '^FALL 11: .*: 0, beschrieben 0, Befehle bei gleichem Status 0'"
}
abbilder() {   # 1, 2: gleiche Lage, gleicher Name, anderer Inhalt, zu anderer Zeit gebrannt; k: beschaedigt; g: Groesse unsinnig
  [ -s $T/g.iso ] && [ -s $T/l2.iso ] && return
  python3 - $T <<'P'
import sys, io, struct, time, pycdlib
T = sys.argv[1]
def iso(name, vol, dateien):
    i = pycdlib.PyCdlib(); i.new(interchange_level=1, vol_ident=vol); da = set()
    for p, d in dateien.items():
        o = p.split('/')[1:-1]
        for k in range(1, len(o) + 1):
            q = '/' + '/'.join(o[:k])
            if q not in da: i.add_directory(q); da.add(q)
        i.add_fp(io.BytesIO(d), len(d), p + ';1')
    i.write(T + '/' + name); i.close()
for cd in (0, 1): time.sleep(1.1 * cd); iso('%d.iso' % (cd + 1), 'GLEICH', {'/GROSS.BIN': bytes((i * 7 + i // 512 + 85 * cd) & 255 for i in range(300000)), '/ANDERE.TXT': b'x', '/ZWEI.TXT': b'CD %d\r\n' % (cd + 1)})
# o1, o2, l1, l2: Sektoren der Beschreibung und des Hauptverzeichnisses sind gleich (auch die Zeiten), der Inhalt der Dateien nicht
for cd, n in ((0, 'ALPHA'), (1, 'BETAX')): iso('o%d.iso' % (cd + 1), 'ZWILLING', {'/GROSS.BIN': bytes((i * 7 + i // 512 + 85 * cd) & 255 for i in range(300000)), '/ANDERE.TXT': b'x', '/ZWEI.TXT': b'CD %d\r\n' % (cd + 1), '/DATEN/%s/X.TXT' % n: b'x'})
a, b = (bytearray(open(T + '/o%d.iso' % k, 'rb').read()) for k in (1, 2)); w = struct.unpack_from('<I', a, 16 * 2048 + 158)[0]
for k in (16, w): b[k * 2048:(k + 1) * 2048] = a[k * 2048:(k + 1) * 2048]
assert len(a) == len(b); open(T + '/o2.iso', 'wb').write(b); a = bytearray(open(T + '/1.iso', 'rb').read()); b = bytearray(open(T + '/2.iso', 'rb').read()); w = struct.unpack_from('<I', a, 16 * 2048 + 158)[0]
for k in (16, w): b[k * 2048:(k + 1) * 2048] = a[k * 2048:(k + 1) * 2048]
assert len(a) == len(b); open(T + '/l1.iso', 'wb').write(a); open(T + '/l2.iso', 'wb').write(b + bytes(300 * 2048))
iso('k.iso', 'KAPUTT', {'/HEIL.TXT': b'Datei ist heil\r\n', '/LANG/DRIN.TXT': b'im langen Ordner\r\n', '/KURZ/AAA.TXT': b'a\r\n', '/KURZ/BBB.TXT': b'b\r\n', '/KURZ/CCC.TXT': b'c\r\n', '/VOLL/X.TXT': b'x\r\n'})
b = bytearray(open(T + '/k.iso', 'rb').read()); b[80 + 32768:88 + 32768] = struct.pack('<I', 100000) + struct.pack('>I', 100000)
def saetze(s):
    o = s * 2048
    while b[o]: yield o, bytes(b[o + 33:o + 33 + b[o + 32]]), struct.unpack_from('<I', b, o + 2)[0]; o += b[o]
wurzel = struct.unpack_from('<I', b, 16 * 2048 + 158)[0]; lage = {n: (o, l) for o, n, l in saetze(wurzel)}
def setz(o, lba, gr): struct.pack_into('<I', b, o + 2, lba); struct.pack_into('<I', b, o + 10, gr)
# LANG: Verzeichnis nach Sektor 1000 verlegt, angeblich fast 4 GB lang, dahinter Nullen bis 200 MB
o, l = lage[b'LANG']; b.extend(bytes(1001 * 2048 - len(b))); b[1000 * 2048:1001 * 2048] = b[l * 2048:(l + 1) * 2048]
setz(o, 1000, 0xFFFFF000); setz(1000 * 2048, 1000, 0xFFFFF000)
# KURZ: der Satz von BBB.TXT gibt nur 10 Bytes an
o, l = lage[b'KURZ']; [b.__setitem__(p, 10) for p, n, _ in list(saetze(l)) if n.startswith(b'BBB')]
# VOLL: Saetze bis genau ans Sektorende, der letzte (34 Bytes) heisst '
o, l = lage[b'VOLL']; e = (l + 1) * 2048; p = l * 2048 + 68; b[p:e] = bytes(e - p); q = 0
while p < e:
    r = e - p; gr = 36 if q < 4 else 34; x = b"'" if r == 34 else b'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_!#$%&()-@^`{}~'[q % 51:q % 51 + 1]; q += 1
    b[p] = gr; struct.pack_into('<I', b, p + 2, 20); struct.pack_into('<I', b, p + 10, 1); b[p + 18:p + 25] = bytes([126, 1, 1, 0, 0, 0, 0]); b[p + 32] = 1; b[p + 33:p + 34] = x; p += gr
assert p == e
f = open(T + '/k.iso', 'wb'); f.write(b); f.truncate(200 << 20); f.close()
b = bytearray(open(T + '/1.iso', 'rb').read()); b[80 + 32768:88 + 32768] = b'\xff' * 8; open(T + '/g.iso', 'wb').write(b)
P
}
iso() {
  echo "=== beschaedigte CDs"; abbilder
  disk "ctty aux\nA:\\\\RDCD.COM /L:D\ntype D:\\\\HEIL.TXT\ndir D:\\\\LANG\necho NACH-LANG\nif exist D:\\\\LANG\\\\FEHLT.TXT echo spukt\necho NACH-SUCHE\ndir /B D:\\\\KURZ\necho NACH-KURZ\nif exist D:\\\\VOLL\\\\' echo Satz am Sektorende da\ntype D:\\\\HEIL.TXT\necho WARTE\nA:\\\\WARTE.COM\ndir D:\\\\\necho ENDE" $CD obj/WARTE.COM
  start -drive id=cdr,file=$T/k.iso,format=raw,media=cdrom,if=ide,index=2; W '^WARTE' 250; Q "change cdr $T/g.iso raw" >/dev/null; W '^ENDE' 150; Q quit >/dev/null; wait $QP 2>/dev/null
  ok "Verzeichnis angeblich 4 GB lang: DIR endet, Datei darin gefunden" "hat '^NACH-LANG' && hat '^DRIN     TXT'"
  ok "Suche nach einer fehlenden Datei darin endet" "hat '^NACH-SUCHE' && ! hat '^spukt'"
  tr -d '\r' < $SER | sed -n '/^NACH-SUCHE/,/^NACH-KURZ/p' > $T/kurz.txt
  ok "Satz unter 34 Bytes: keine erfundenen Namen" "grep -aq '^NACH-KURZ' $T/kurz.txt && grep -aiq '^AAA.TXT' $T/kurz.txt && [ \$(grep -ac . $T/kurz.txt) -le 4 ]"
  ok "Satz genau am Sektorende wird gefunden" "hat '^Satz am Sektorende da'"
  ok "danach heile Datei lesbar" "[ \$(tr -d '\r' < $SER | grep -ac '^Datei ist heil') = 2 ]"
  ok "unsinnige Groesse der CD: DIR endet" "hat '^ENDE' && hat '^GROSS    BIN'"
}
wechsel() {
  echo "=== CD-Wechsel bei offener Datei"; abbilder; bau CDWECHS; local p
  # o1, o2: Beschreibung und Hauptverzeichnis gleich, nur ein Unterordner heisst anders; l1, l2: bis auf den Inhalt der Dateien gleich, l2 aber laenger
  for p in "1 2" "o1 o2" "l1 l2"; do wechsel2 $p; done
}
wechsel2() {
  local a=$1 b=$2 n=; [ $a = 1 ] || n="$a/$b: "; cp $T/$a.iso $T/1b.iso
  disk "ctty aux\nA:\\\\RDCD.COM /L:D\nA:\\\\CDWECHS.EXE\necho ENDE" $CD $T/CDWECHS.EXE
  start -drive id=cdr,file=$T/$a.iso,format=raw,media=cdrom,if=ide,index=2
  W '^WARTE 1'; Q "change cdr $T/1b.iso raw" >/dev/null; W '^WARTE 2'; Q "change cdr $T/$b.iso raw" >/dev/null; W '^WARTE 3'; Q "change cdr $T/$a.iso raw" >/dev/null; W '^ENDE'; Q quit >/dev/null; wait $QP 2>/dev/null
  tr -d '\r' < $SER | grep -a 'CD\|WARTE' | sed 's/^/       /'
  ok "${n}dieselbe CD wieder eingelegt: weiterlesen und weitersuchen" "hat '^vorher: 5000 Bytes von CD 1' && hat '^gleiche CD: 5000 Bytes von CD 1' && hat '^Suche gleiche CD: 0'"
  ok "${n}andere CD: Fehler statt fremder Daten" "hat '^andere CD: Fehler' && hat '^Suche andere CD: [1-9]'"
  ok "${n}auf der neuen CD neu geoeffnet" "hat '^neu geoeffnet: 5000 Bytes von CD 2'"
  ok "${n}erste CD zurueck: weiterlesen" "hat '^erste CD zurueck: 5000 Bytes von CD 1'"
}
kopf() {
  echo "=== Geraetekopf"; abbilder; bau CDKOPF; bash tools/mkhd.sh $T/hd.img >/dev/null
  local k a; for k in "" 1; do
    KERN32=$k disk "A:\\\\RDCD.COM\nctty aux\nA:\\\\CDKOPF.EXE B\necho ENDE" $CD $T/CDKOPF.EXE; start -drive file=$T/hd.img,format=raw,if=ide,index=0 -drive file=$T/1.iso,format=raw,media=cdrom,if=ide,index=1; W '^ENDE'; Q quit >/dev/null; wait $QP 2>/dev/null
    wert '^CDKOPF B' | sed 's/^/       /'; wert '^abgew' | sed 's/^/       /'
    ok "${k:+DOS-freier Kern: }Aufruf aus dem Zeitgeber: Fehler im Statuswort, laufender Auftrag heil" "hat 'CDKOPF B: gut [1-9][0-9]* schlecht 0 falsch 0' && hat 'abgewiesen ja, andere 0'"
  done
  for a in H M; do
    KERN32=1 SHELLZEILE=$'DEVICE=A:\\ATA.K32\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P' disk "A:\\\\RDCD.COM\nctty aux\nA:\\\\CDKOPF.EXE $a\necho ENDE" $CD $T/CDKOPF.EXE out/ATA.K32
    start -drive file=$T/hd.img,format=raw,if=ide,index=0 -drive file=$T/1.iso,format=raw,media=cdrom,if=ide,index=1 -trace enable=ide_ioport_write -trace enable=ide_atapi_cmd_packet -trace enable=ide_atapi_cmd_reply_end_eot
    W '^ENDE' 450; Q quit >/dev/null; wait $QP 2>/dev/null; wert '^CDKOPF' | sed 's/^/       /'
    python3 - $T/qemu.log <<'P' > $T/stoer.txt
import sys
drin = False; stoer = schr = n = 0
for x in open(sys.argv[1], errors='replace'):
    if 'cmd_packet' in x: drin = x.split('packet:')[1].split()[0] == '28'; n += drin
    elif '_eot' in x: drin = False
    elif '0x1f7' in x and 'val 0xa0' not in x: schr += 1; stoer += drin; drin = False
print('CD-Lesebefehle', n, 'Plattenbefehle', schr, 'davon mitten im CD-Lesen', stoer)
P
    sed 's/^/       /' $T/stoer.txt
    ok "DOS-freier Kern, $a: kein Plattenbefehl mitten im CD-Lesen" "hat 'CDKOPF $a: gut [1-9][0-9]* schlecht 0 falsch 0' && grep -q 'Plattenbefehle [1-9].*Lesen 0\$' $T/stoer.txt"
  done
}
anschluss() {
  echo "=== dritter Anschluss"; abbilder
  disk "ctty aux\nA:\\\\RDCD.COM /L:D\ntype D:\\\\ZWEI.TXT\necho ENDE" $CD
  start -nodefaults -vga std -device isa-ide,iobase=0x1e8,iobase2=0x3ee,irq=11,id=drei -drive id=cdr,file=$T/1.iso,format=raw,media=cdrom,if=none -device ide-cd,drive=cdr,bus=drei.0; W '^ENDE'; Q quit >/dev/null; wait $QP 2>/dev/null
  ok "Laufwerk an 1E8h gefunden und gelesen" "hat '^RDCD: CD-Laufwerk' && hat '^CD 1'"
}
haenger() {
  echo "=== Laufwerk antwortet nicht mehr"; abbilder
  disk "ctty aux\nA:\\\\RDCD.COM /L:D\ntype D:\\\\ZWEI.TXT\necho WARTE1\nA:\\\\WARTE.COM\ncopy /B D:\\\\GROSS.BIN NUL\necho WARTE2\nA:\\\\WARTE.COM\ntype D:\\\\ZWEI.TXT\necho ENDE" $CD obj/WARTE.COM
  ZEIT=240 start -drive id=cdr,file=$T/1.iso,format=raw,media=cdrom,if=ide,index=2; W '^WARTE1'; Q "block_set_io_throttle cdr 1 0 0 0 0 0" >/dev/null
  local a=$(date +%s); W '^WARTE2' 900; a=$(($(date +%s)-a)); Q "block_set_io_throttle cdr 0 0 0 0 0 0" >/dev/null; W '^ENDE' 300; Q quit >/dev/null; wait $QP 2>/dev/null; echo "       $a s"
  ok "Fehler nach hoechstens 60 s, danach wieder lesbar" "[ $a -le 60 ] && [ \$(tr -d '\r' < $SER | grep -ac '^CD 1') = 2 ]"
}
for t in ${*:-probe iso wechsel kopf anschluss haenger}; do $t; done
[ $F = 0 ] && echo "CD-Fehler: alles ok" || echo "CD-Fehler: FEHLER"; exit $F
