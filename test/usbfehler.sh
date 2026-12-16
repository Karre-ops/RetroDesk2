#!/bin/bash
# RDUSB.SYS bei gestoerten Sticks (16.12.2026). QEMU, Stoerungen ueber blkdebug, DOS-Kern und COMMAND.COM aus dem Repo.
# 1 schreib: ein Schreibbefehl wird abgelehnt, die Wiederholung klappt: Datei unveraendert (nicht die Fehlerdaten geschrieben)
# 2 lesen:   defekter Sektor, den niemand verlangt, im Vorausbereich: Laufwerk bleibt, Schreiben geht weiter
# 3 schutz:  Stick schreibgeschuetzt: Schreiben scheitert, danach ist er noch lesbar
# 4 cache:   Auswerfen schreibt den Cache des Speichers (SYNCHRONIZE CACHE): gemeldet 0, bei Fehler 1
# 5 v86:     Monitor wie EMM386 erst nach RDUSB.SYS geladen (V86.COM): je Controller-Typ lesbar, kein Absturz
# 6 karte:   Datentraeger wechselt ohne neue Suche (Kartenleser; QEMU: block_resize): nichts schreiben, nach der Suche wieder lesbar
# 7 hubs:    Stick hinter vier Hubs an xHCI: ohne HIMEM abgelehnt (DOS laeuft weiter, Interrupttabelle heil), mit HIMEM gelesen
# 8 langsam: jeder Zugriff dauert 100 ms: lesen und schreiben ohne Zeitueberschreitung
# 9 haengt:  Stick antwortet laenger als 5 s nicht: Fehler gemeldet, DOS laeuft weiter, nach der Suche wieder lesbar
# Aufruf: test/usbfehler.sh [langsam]   (ca. 10 min, nur 8 und 9: 6 min)
cd "$(dirname "$0")/.."
F=0; T=obj/usbf; mkdir -p $T; export QMON=/tmp/qmon_usbf.sock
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
lauf() {   # $5 Monitorbefehl, sobald WARTE erscheint, $6 ein zweiter bei NOCHMAL; $HUBS weitere -device, $STICK Port, $VORHER Zeile vor RDUSB.SYS
  # $1 Controller, $2 blkdebug-Regel, $3 Zusatz fuer -drive, $4 AUTOEXEC: Stick am Start dran (BIOS: C:, RDUSB: D:)
  printf "$2" > $T/regel.conf; printf "@echo off\n$4echo ENDE\n" > $T/ae.txt; cp $T/stick.img $T/s.img
  FMT=720 NUR="RD2.EXE" bash tools/mkdisk.sh $T/dos.img $T/ae.txt >/dev/null 2>&1
  printf "$VORHER"'DEVICE=A:\\RDUSB.SYS\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F\r\n' > $T/CONFIG.SYS   # /F: "Fehler" statt Rueckfrage
  mcopy -o -i $T/dos.img $T/CONFIG.SYS src/disk/fdkern/KERNEL.SYS src/disk/freecom/COMMAND.COM out/RDUSB.SYS obj/USBSCAN.COM obj/USBAUS.COM obj/V86.COM obj/WARTE.COM test/qemu/HIMEMX.EXE ::/
  rm -f $QMON
  timeout 200 qemu-system-i386 -m 32 -display none -drive file=$T/dos.img,format=raw,if=floppy -boot a \
    -drive if=none,id=s,file=blkdebug:$T/regel.conf:$T/s.img,format=raw,werror=report,rerror=report$3 \
    -device $1,id=u $HUBS -device usb-storage,bus=u.0,drive=s$STICK -monitor unix:$QMON,server,nowait >$T/qemu.log 2>&1 &
  QP=$!; if [ -n "$5" ]; then warte '^WARTE'; sleep 1; Q "$5"; fi; if [ -n "$6" ]; then warte '^NOCHMAL' || warte '^NOCHMAL'; sleep 1; Q "$6"; fi; warte '^ENDE\|V86-GP'; sleep 1; S=$(Q text); kill $QP 2>/dev/null; wait $QP 2>/dev/null
}
zeig() { echo "$S" | grep -v '^ *$' | tail -8; }
for c in piix3-usb-uhci pci-ohci usb-ehci qemu-xhci; do
  lauf $c "" ",throttling.iops-total=10" 'A:\\USBSCAN.COM\ntype D:\\EINS.TXT\ncopy A:\\COMMAND.COM D:\\CMD.COM\ncopy /B D:\\GROSS.BIN A:\\G.BIN\n'
  rm -f $T/z $T/z2; mcopy -n -i $T/s.img ::/CMD.COM $T/z 2>/dev/null; mcopy -n -i $T/dos.img ::/G.BIN $T/z2 2>/dev/null
  echo "$S" | grep -q 'HALLO VOM STICK' && cmp -s $T/z src/disk/freecom/COMMAND.COM && cmp -s $T/z2 $T/gross.bin && ok "$c: langsamer Stick (100 ms je Zugriff): gelesen und geschrieben" || { fehler "$c: langsamer Stick"; zeig; tail -2 $T/qemu.log; }
  lauf $c "" "" 'A:\\USBSCAN.COM\ntype D:\\EINS.TXT\necho WARTE\nA:\\WARTE.COM\ncopy /B D:\\GROSS.BIN A:\\G.BIN\necho NOCHMAL\nA:\\WARTE.COM\nA:\\USBSCAN.COM\ntype D:\\EINS.TXT\n' "block_set_io_throttle s 500 0 0 0 0 0" "block_set_io_throttle s 0 0 0 0 0 0"
  [ "$(echo "$S" | grep -c 'HALLO VOM STICK')" = 2 ] && echo "$S" | grep -q '^ENDE' && cmp -s $T/s.img $T/stick.img && ok "$c: Stick haengt laenger als 5 s: DOS laeuft weiter, nach der Suche lesbar" || { fehler "$c: haengender Stick"; zeig; tail -2 $T/qemu.log; }
done
[ "$1" = langsam ] && { [ $F = 0 ] && echo "USBFEHLER: alles ok" || echo "USBFEHLER: FEHLER"; exit $F; }
for c in pci-ohci usb-ehci; do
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
done
for c in piix3-usb-uhci pci-ohci usb-ehci qemu-xhci; do
  lauf $c "" "" 'A:\\USBSCAN.COM\ntype D:\\EINS.TXT\necho WARTE\nA:\\WARTE.COM\ncopy A:\\COMMAND.COM D:\\CMD.COM\nA:\\USBSCAN.COM\ntype D:\\EINS.TXT\n' "block_resize s 40M"
  head -c 33554432 $T/s.img | cmp -s - $T/stick.img && [ "$(stat -c %s $T/s.img)" = 41943040 ] && [ "$(echo "$S" | grep -c 'HALLO VOM STICK')" = 2 ] \
    && ok "$c: Datentraeger gewechselt: nichts geschrieben, nach der Suche lesbar" || { fehler "$c: Datentraegerwechsel"; zeig; }
  lauf $c "" "" 'A:\\V86.COM\nA:\\USBSCAN.COM\ntype D:\\EINS.TXT\n'
  echo "$S" | grep -q 'V86-Monitor geladen' && echo "$S" | grep -q 'HALLO VOM STICK' && ok "$c: V86-Monitor nach RDUSB.SYS geladen, Stick gelesen" || { fehler "$c: V86"; zeig; }
done
HUBS="-device usb-hub,bus=u.0,port=1 -device usb-hub,bus=u.0,port=1.1 -device usb-hub,bus=u.0,port=1.1.1 -device usb-hub,bus=u.0,port=1.1.1.1"; STICK=,port=1.1.1.1.1
lauf qemu-xhci "" "" 'A:\\USBSCAN.COM\n'
echo "$S" | grep -q 'USB-Sticks: 0' && echo "$S" | grep -q '^ENDE' && ok "xhci, vier Hubs ohne HIMEM: Stick abgelehnt, DOS laeuft weiter" || { fehler "xhci, vier Hubs ohne HIMEM"; zeig; }
VORHER='DEVICE=A:\\HIMEMX.EXE\r\n' lauf qemu-xhci "" "" 'A:\\USBSCAN.COM\ntype C:\\EINS.TXT\ntype D:\\EINS.TXT\n'
echo "$S" | grep -q 'USB-Sticks: 1' && echo "$S" | grep -q 'HALLO VOM STICK' && ok "xhci, vier Hubs mit HIMEM: Stick gelesen" || { fehler "xhci, vier Hubs mit HIMEM"; zeig; }
[ $F = 0 ] && echo "USBFEHLER: alles ok" || echo "USBFEHLER: FEHLER"
exit $F
