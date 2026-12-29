#!/bin/bash
# Fernsteuerung (docs/FERN.md): RDFERN.EXE in QEMU, bedient von tools/rdfern.py. RD2 liegt auf einem Festplattenabbild, DOS startet von Diskette.
# Faelle: isa (NE2000.DRV an ne2k_isa), k32 (dasselbe auf dem DOS-freien Kern), pkt (Crynwr-Paketreiber, laedt der Start; Kennwort mit 70 Zeichen), ls (Paketreiber erst aus RD2 heraus, RDNET LS), xt (486, 1 MB, kein XMS, kleinere Datei),
# fremd (andere Gegenstelle eingetragen), aus (An=0, danach von Hand gestartet), leer (Kennwort zu kurz), zaeh (alles, was die Fernsteuerung lahmlegen koennte: falsche Laengen, CON, B:, Neustart mit Zwischenrufer, Alt+F4), wache und wache32 (Waechter startet den haengenden Rechner neu; FreeDOS und DOS-freier Kern). fern.sh [FALL ...]; hoechstens 2 QEMU zugleich.
cd "$(dirname "$0")/.."
. test/gemein.inc; gezaehlt "$@"; braucht qemu-system-i386
F=0; T=obj/fern; mkdir -p $T
platte() {   # $1 Fall: C: mit RD2 und RD2.INI
  local D=$T/$1 C f; C="-i $D/hd.img@@32256"; ZYL=40 bash tools/mkhd.sh $D/hd.img >/dev/null || return 1; mmd $C ::/RD2 ::/FT
  for f in RD2.EXE RDSWAP.BIN SHELL.EXE $(awk '$4=="S" && $1 ~ /\.(MOD|DRV|FNT|LNG|DAT)$/{print $1}' tools/budget.txt) RDFERN.EXE RDEIN.MOD RDTCP.MOD RDTREIB.MOD NE2000.DRV RDNET.EXE RDEDIT.EXE UHR.EXE RDDISK.MOD; do
    [ -f out/$f ] && mcopy -o $C out/$f ::/RD2/; done
  case $1 in wache*) printf '[Frage]\r\nDatei=C:\\RD2\\DISKFRAG.EXE\r\nSchreibtisch=1\r\n' > $D/p.lst; mcopy -o $C $D/p.lst ::/RD2/PROGRAMM.LST; mcopy -o $C out/DISKFRAG.EXE ::/RD2/;; esac   # fragt nach einer Diskette, vom Schreibtisch gestartet
  [ $1 = isa ] && mcopy -o $C out/CWSDPMI.EXE out/RD32.MOD out/FEN32.EXE ::/RD2/   # 32-Bit-Programm, danach DOS-Programm
  { printf '[Hardware]\r\nNetz=PAKET\r\n[Netz]\r\nDHCP=1\r\n'; [ $1 = pkt -o $1 = ls ] || printf 'Adapter=NE2000.DRV\r\nEA=0x300\r\n'; [ $1 = ls ] && printf 'Karte=NE2000\r\nTreiber=A:\\NE2000.COM\r\nPlatz=768\r\nIRQ=3\r\nEA=0x300\r\nPaket=0x60\r\n'; printf '[Fern]\r\nPort=7030\r\n'
    [ $1 = aus ] || printf 'An=1\r\n'; [ $1 = leer ] && printf 'Kennwort=geheim\r\n' || { [ $1 = pkt ] && printf 'Kennwort=geheim-1234%059d\r\n' 0 || printf 'Kennwort=geheim-1234\r\n'; }; [ $1 = fremd ] && printf 'Gegenstelle=10.0.2.99\r\n'; [ $1 = isa ] && printf 'Gegenstelle=10.0.2.2\r\n'; } > $D/rd2.ini
  mcopy -o $C $D/rd2.ini ::/RD2/RD2.INI
}
lauf() {   # $1 Fall  $2 Port
  local D=$T/$1 Q K= CPU=pentium M=16; mkdir -p $D; rm -f $D/com1.txt $D/mon.sock; platte $1 || { echo "FEHLER $1: Platte"; return; }
  { printf '@echo off\nA:\\RDMAUS.COM\n'; [ $1 = isa ] && printf 'C:\\RD2\\CWSDPMI.EXE -p\n'; [ $1 = pkt ] && printf 'A:\\NE2000.COM 0x60 3 0x300\n'; printf 'C:\nC:\\RD2\\RD2.EXE /VGA C:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n'; } > $D/ae.txt
  [ $1 = k32 -o $1 = wache32 ] && K=1;  [ $1 = xt ] && { M=1; CPU=486; }
  [ $1 = wache ] || K=${K:-$KERN32}; KERN32=$K NUR=RD2.EXE FMT=1440 bash tools/mkdisk.sh $D/a.img $D/ae.txt >/dev/null || { echo "FEHLER $1: mkdisk.sh"; return; }
  mcopy -o -i $D/a.img out/RDMAUS.COM test/qemu/pkt/NE2000.COM ::/
  timeout 400 qemu-system-i386 -cpu $CPU -m $M -display none -drive file=$D/a.img,format=raw,if=floppy -drive file=$D/hd.img,format=raw,if=ide -boot a \
    -netdev user,id=n0,hostfwd=tcp:127.0.0.1:$2-:7030 -device ne2k_isa,iobase=0x300,irq=3,netdev=n0 -serial file:$D/com1.txt -monitor unix:$D/mon.sock,server,nowait >/dev/null 2>$D/qemu.log & Q=$!
  python3 test/fern.py $1 $2 $D 2>&1; kill $Q 2>/dev/null; wait $Q 2>/dev/null
  rm -f $D/nachher.*; mcopy -n -o -i $D/hd.img@@32256 ::/RD2/RD2.INI $D/nachher.ini 2>/dev/null; mcopy -n -o -i $D/hd.img@@32256 ::/RD2/RDFERN.KEY $D/nachher.key 2>/dev/null
  dd if=$D/hd.img of=$D/teil.img bs=512 skip=63 status=none; if fsck.fat -n $D/teil.img > $D/fsck.txt 2>&1; then echo "ok     $1: Dateisystem ohne Befund"; else echo "FEHLER $1: Dateisystem ($D/fsck.txt)"; fi; rm -f $D/teil.img
  python3 - $1 $D <<'P'
import sys, os
n, D = sys.argv[1:]; ini = open(D + '/nachher.ini', encoding='cp437').read()
def ok(t, b): print(('ok     ' if b else 'FEHLER ') + n + ': ' + t)
k = D + '/nachher.key'; ok('RD2.INI: Klartext-Kennwort weg, Schluessel nur in RDFERN.KEY', 'geheim' not in ini and 'chluessel' not in ini and (not os.path.exists(k) if n == 'leer' else os.path.getsize(k) == 32))
P
}
FAELLE=${*:-isa k32 pkt ls xt zaeh fremd aus leer wache wache32}; p=${PORT:-25600}
for f in $FAELLE; do while [ "$(jobs -r | wc -l)" -ge ${GLEICH:-2} ]; do sleep 0.3; done; mkdir -p $T/$f; lauf $f $p > $T/$f/log.txt 2>&1 & p=$((p + 1)); done; wait
for f in $FAELLE; do echo "=== $f"; cat $T/$f/log.txt; grep -q "^FEHLER" $T/$f/log.txt && F=1; grep -q "^ok" $T/$f/log.txt || { echo "FEHLER $f: nichts geprueft"; F=1; }; done
[ $F = 0 ] && echo "fern: alles ok"; exit $F
