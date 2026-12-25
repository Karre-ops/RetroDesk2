#!/bin/bash
# RDUSB.SYS bei gestoerten Sticks (16.12.2026). QEMU, Stoerungen ueber blkdebug, DOS-Kern und COMMAND.COM aus dem Repo.
# 1 schreib: ein Schreibbefehl wird abgelehnt, die Wiederholung klappt: Datei unveraendert (nicht die Fehlerdaten geschrieben)
# 2 lesen:   defekter Sektor, den niemand verlangt, im Vorausbereich: Laufwerk bleibt, Schreiben geht weiter
# 3 schutz:  Stick schreibgeschuetzt: Schreiben scheitert, danach ist er noch lesbar
# 4 cache:   Auswerfen schreibt den Cache des Speichers (SYNCHRONIZE CACHE): gemeldet 0, bei Fehler 1, auch wenn eine Suche dazwischen lag
# 5 v86:     Monitor wie EMM386 erst nach RDUSB.SYS geladen (V86.COM): je Controller-Typ lesbar, kein Absturz
# 6 karte:   Datentraeger wechselt ohne neue Suche (Kartenleser; QEMU: block_resize): nichts schreiben, nach der Suche wieder lesbar
# 7 hubs:    Stick hinter vier Hubs an xHCI: ohne HIMEM abgelehnt (DOS laeuft weiter, Interrupttabelle heil), mit HIMEM gelesen
# Aufruf: test/usbfehler.sh   (ca. 3 min)
cd "$(dirname "$0")/.."
KERN=src/disk/fdkern/KERNEL.SYS; UT=RDUSB.SYS; [ -z "$KERN32" ] || { KERN=out/RDKERN.SYS; UT=USB.K32; }   # KERN32=1: DOS-freier Kern mit USB.K32 (docs/KERN32.md)
F=0; T=obj/usbf; mkdir -p $T; export QMON=${QMON:-/tmp/qmon_usbf.sock}
ok() { echo "ok     $1"; }; fehler() { echo "FEHLER $1"; F=1; }
Q() { timeout 30 python3 test/qemu/qmon.py "$@" 2>/dev/null; }
warte() { for i in $(seq 60); do Q text | grep -q "$1" && return 0; kill -0 $QP 2>/dev/null || return 1; sleep 1; done; return 1; }
rm -f $T/stick.img; truncate -s 32M $T/stick.img; mformat -i $T/stick.img -T 65536 -h 16 -s 32 -c 4 -v STOER :: >/dev/null
printf 'HALLO VOM STICK\r\n' > $T/eins.txt
python3 -c "open('$T/gross.bin', 'wb').write(bytes((i * 7 + i // 512) & 255 for i in range(20480)))"
mcopy -i $T/stick.img $T/eins.txt ::/EINS.TXT; mcopy -i $T/stick.img $T/gross.bin ::/GROSS.BIN
# erster freier Sektor hinter GROSS.BIN (Cluster zu 4 Sektoren)
FREI=$(python3 - $T/stick.img <<'PY'
import sys, struct
d = open(sys.argv[1], 'rb').read(); w = lambda o: struct.unpack_from('<H', d, o)[0]
wurzel = w(14) + d[16] * w(22); daten = wurzel + w(17) * 32 // 512
print(daten + (w(d.index(b'GROSS   BIN', wurzel * 512) + 26) - 2) * d[13] + 40)
PY
)
lauf() {   # $5 Monitorbefehl, sobald WARTE erscheint; $HUBS weitere -device, $STICK Port, $VORHER Zeile vor RDUSB.SYS
  # $1 Controller, $2 blkdebug-Regel, $3 Zusatz fuer -drive, $4 AUTOEXEC: Stick am Start dran (BIOS: C:, RDUSB: D:)
  printf "$2" > $T/regel.conf; printf "@echo off\n$4echo ENDE\n" > $T/ae.txt; cp $T/stick.img $T/s.img
  FMT=720 NUR="RD2.EXE" bash tools/mkdisk.sh $T/dos.img $T/ae.txt >/dev/null 2>&1
  printf "$VORHER"'DEVICE=A:\\'$UT'\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F\r\n' > $T/CONFIG.SYS   # /F: "Fehler" statt Rueckfrage
  mcopy -o -i $T/dos.img $T/CONFIG.SYS src/disk/freecom/COMMAND.COM out/$UT obj/USBSCAN.COM obj/USBAUS.COM obj/V86.COM obj/WARTE.COM test/qemu/HIMEMX.EXE ::/; mcopy -o -i $T/dos.img $KERN ::/KERNEL.SYS
  rm -f $QMON
  timeout 100 qemu-system-i386 -m 32 -display none -drive file=$T/dos.img,format=raw,if=floppy -boot a \
    -drive if=none,id=s,file=blkdebug:$T/regel.conf:$T/s.img,format=raw,werror=report,rerror=report$3 \
    -device $1,id=u $HUBS -device usb-storage,bus=u.0,drive=s$STICK -monitor unix:$QMON,server,nowait >$T/qemu.log 2>&1 &
  QP=$!; if [ -n "$5" ]; then warte '^WARTE'; sleep 1; Q "$5"; fi; warte '^ENDE\|V86-GP'; sleep 1; S=$(Q text); kill $QP 2>/dev/null; wait $QP 2>/dev/null
}
zeig() { echo "$S" | grep -v '^ *$' | tail -8; }
STOER="pci-ohci usb-ehci"; [ -z "$KERN32" ] || STOER="${TEIL:-piix3-usb-uhci pci-ohci usb-ehci qemu-xhci}"
for c in $STOER; do
  lauf $c "[inject-error]\nevent = \"write_aio\"\nerrno = \"5\"\nonce = \"on\"\nsector = \"$FREI\"\n" "" 'A:\\USBSCAN.COM\ncopy A:\\COMMAND.COM D:\\CMD.COM\n'
  rm -f $T/z; mcopy -n -i $T/s.img ::/CMD.COM $T/z 2>/dev/null
  cmp -s $T/z src/disk/freecom/COMMAND.COM && ok "$c: Schreiben nach einem abgelehnten Befehl wiederholt, Datei unveraendert" || { fehler "$c: Datei nach wiederholtem Schreiben falsch"; zeig; }
  lauf $c "[inject-error]\nevent = \"read_aio\"\nerrno = \"5\"\nsector = \"$((FREI + 3))\"\n" "" 'A:\\USBSCAN.COM\ncopy /B D:\\GROSS.BIN A:\\G.BIN\necho NACHHER> D:\\NACH.TXT\n'
  rm -f $T/z; mcopy -n -i $T/dos.img ::/G.BIN $T/z 2>/dev/null
  cmp -s $T/z $T/gross.bin && mtype -i $T/s.img ::/NACH.TXT 2>/dev/null | grep -q NACHHER && ok "$c: defekter Sektor im Vorausbereich stoert nicht" || { fehler "$c: defekter Sektor im Vorausbereich"; zeig; }
  lauf $c "" ",readonly=on" 'A:\\USBSCAN.COM\ncopy A:\\COMMAND.COM D:\\CMD.COM\ntype D:\\EINS.TXT\n'
  echo "$S" | grep -q 'HALLO VOM STICK' && cmp -s $T/s.img $T/stick.img && ok "$c: schreibgeschuetzter Stick bleibt lesbar" || { fehler "$c: Schreibschutz"; zeig; }
  lauf $c "" "" 'A:\\USBSCAN.COM\ncopy A:\\COMMAND.COM D:\\CMD.COM\nA:\\USBAUS.COM\n'
  a=$(echo "$S" | grep -o 'Auswerfen: .')
  lauf $c '[inject-error]\nevent = "flush_to_disk"\nerrno = "5"\n' "" 'A:\\USBSCAN.COM\ncopy A:\\COMMAND.COM D:\\CMD.COM\nA:\\USBAUS.COM\n'
  b=$(echo "$S" | grep -o 'Auswerfen: .')
  [ "$a" = "Auswerfen: 0" ] && [ "$b" = "Auswerfen: 1" ] && ok "$c: Auswerfen leert den Schreibcache, Fehler wird gemeldet" || { fehler "$c: Auswerfen ohne/mit Fehler: '$a' '$b'"; zeig; }
  lauf $c '[inject-error]\nevent = "flush_to_disk"\niotype = "flush"\nerrno = "5"\n' "" 'A:\\USBSCAN.COM\ncopy A:\\COMMAND.COM D:\\CMD.COM\nA:\\USBSCAN.COM\nA:\\USBAUS.COM\n'
  b=$(echo "$S" | grep -o 'Auswerfen: .')
  [ "$b" = "Auswerfen: 1" ] && ok "$c: Leeren bei der Suche gescheitert: Auswerfen meldet es" || { fehler "$c: Leeren bei der Suche gescheitert: '$b'"; zeig; }
done
for c in ${TEIL:-piix3-usb-uhci pci-ohci usb-ehci qemu-xhci}; do
  lauf $c "" "" 'A:\\USBSCAN.COM\ntype D:\\EINS.TXT\necho WARTE\nA:\\WARTE.COM\ncopy A:\\COMMAND.COM D:\\CMD.COM\nA:\\USBSCAN.COM\ntype D:\\EINS.TXT\n' "block_resize s 40M"
  if [ -n "$KERN32" ]; then   # USB.K32 meldet den Wechsel, der Kern liest den neuen Datentraeger neu ein und darf darauf schreiben
    rm -f $T/z; mcopy -n -i $T/s.img ::/CMD.COM $T/z 2>/dev/null; dd if=$T/s.img of=$T/s32.img bs=1M count=32 2>/dev/null
    cmp -s $T/z src/disk/freecom/COMMAND.COM && fsck.fat -n $T/s32.img >/dev/null 2>&1 && [ "$(echo "$S" | grep -c 'HALLO VOM STICK')" = 2 ] \
      && ok "$c: Datentraeger gewechselt: ohne neue Suche weiter benutzbar, Dateisystem heil" || { fehler "$c: Datentraegerwechsel"; zeig; }
    continue                                  # kein zweiter V86-Monitor unter dem neuen Kern
  fi
  head -c 33554432 $T/s.img | cmp -s - $T/stick.img && [ "$(stat -c %s $T/s.img)" = 41943040 ] && [ "$(echo "$S" | grep -c 'HALLO VOM STICK')" = 2 ] \
    && ok "$c: Datentraeger gewechselt: nichts geschrieben, nach der Suche lesbar" || { fehler "$c: Datentraegerwechsel"; zeig; }
  lauf $c "" "" 'A:\\V86.COM\nA:\\USBSCAN.COM\ntype D:\\EINS.TXT\n'
  echo "$S" | grep -q 'V86-Monitor geladen' && echo "$S" | grep -q 'HALLO VOM STICK' && ok "$c: V86-Monitor nach RDUSB.SYS geladen, Stick gelesen" || { fehler "$c: V86"; zeig; }
done
HUBS="-device usb-hub,bus=u.0,port=1 -device usb-hub,bus=u.0,port=1.1 -device usb-hub,bus=u.0,port=1.1.1 -device usb-hub,bus=u.0,port=1.1.1.1"; STICK=,port=1.1.1.1.1
lauf qemu-xhci "" "" 'A:\\USBSCAN.COM\n'
[ -n "$KERN32" ] && { echo "$S" | grep -q 'USB-Sticks: 1' && ok "xhci, vier Hubs: Stick gefunden" || { fehler "xhci, vier Hubs"; zeig; }; } || { echo "$S" | grep -q 'USB-Sticks: 0' && echo "$S" | grep -q '^ENDE' && ok "xhci, vier Hubs ohne HIMEM: Stick abgelehnt, DOS laeuft weiter" || { fehler "xhci, vier Hubs ohne HIMEM"; zeig; }; }
VORHER='DEVICE=A:\\HIMEMX.EXE\r\n' lauf qemu-xhci "" "" 'A:\\USBSCAN.COM\ntype C:\\EINS.TXT\ntype D:\\EINS.TXT\n'
echo "$S" | grep -q 'USB-Sticks: 1' && echo "$S" | grep -q 'HALLO VOM STICK' && ok "xhci, vier Hubs mit HIMEM: Stick gelesen" || { fehler "xhci, vier Hubs mit HIMEM"; zeig; }
if [ -z "$KERN32" ]; then   # Tausch gegen einen Stick mit gleicher Kennung waehrend der Suche: DOS muss neu einlesen (test/k32/fall.py)
  mkdir -p $T/tausch; export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$PATH INCLUDE=$WATCOM/h; wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/tausch/USBFALL.OBJ -fe=$T/tausch/USBFALL.EXE test/k32/USBFALL.C \
    && DOSKERN=$KERN python3 test/k32/fall.py $T/tausch tauschn:uhci:0 tauschn:ohci:100 tauschn:ehci:400 tauschn:xhci:250 tauschn:uhcihub:300 || fehler "Tausch gleicher Sticks unter DOS"
fi
[ $F = 0 ] && echo "USBFEHLER: alles ok" || echo "USBFEHLER: FEHLER"
exit $F
