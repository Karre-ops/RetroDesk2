#!/bin/bash
# RDUSB.SYS mit langsamen und haengenden Sticks an UHCI, OHCI, EHCI und xHCI (16.12.2026). QEMU, Bremse ueber throttling.
# 1 langsam:   jeder Zugriff dauert 100 ms: lesen und schreiben ohne Zeitueberschreitung
# 2 haengt:    Stick antwortet laenger als 5 s nicht: Fehler gemeldet, DOS laeuft weiter, nach der Suche wieder lesbar
# 3 einstecken: gebremster Stick im Betrieb angesteckt und gegen einen zweiten getauscht. Der Treiber bis 16.12.2026 gab
#              Befehle nach 35 ms auf (Port 61h in QEMU) und liess den Transfer am xHCI stehen: QEMU stuerzte ab
# Die vier Controller laufen gleichzeitig, sonst reichen die 6 Minuten in voll.sh nicht.
# Aufruf: test/usblangsam.sh [Controller ...]   (ca. 3 min)
cd "$(dirname "$0")/.."
KERN=src/disk/fdkern/KERNEL.SYS; UT=RDUSB.SYS; [ -z "$KERN32" ] || { KERN=out/RDKERN.SYS; UT=USB.K32; }   # KERN32=1: DOS-freier Kern mit USB.K32 (docs/KERN32.md)
B=obj/usbl; mkdir -p $B
LISTE=${*:-piix3-usb-uhci pci-ohci usb-ehci qemu-xhci}
# ---- gemeinsame Bilder ----
stick() {   # $1 Bild, $2 Inhalt von EINS.TXT
  rm -f $1; truncate -s 32M $1; mformat -i $1 -T 65536 -h 16 -s 32 -c 4 -v LANGSAM :: >/dev/null
  printf "$2\r\n" > $B/eins.txt; mcopy -i $1 $B/eins.txt ::/EINS.TXT; mcopy -i $1 $B/gross.bin ::/GROSS.BIN
}
python3 -c "open('$B/gross.bin', 'wb').write(bytes((i * 7 + i // 512) & 255 for i in range(20480)))"
stick $B/stick1.img 'HALLO VOM STICK'; stick $B/stick2.img 'ZWEITER STICK'
printf 'DEVICE=A:\\'$UT'\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F\r\n' > $B/CONFIG.SYS   # /F: "Fehler" statt Rueckfrage
disk() {   # $1 Name, $2 AUTOEXEC
  printf "@echo off\n$2echo ENDE\n" > $B/ae.txt
  FMT=720 NUR="RD2.EXE" bash tools/mkdisk.sh $B/$1.img $B/ae.txt >/dev/null 2>&1
  mcopy -o -i $B/$1.img $B/CONFIG.SYS src/disk/freecom/COMMAND.COM out/$UT obj/USBSCAN.COM obj/WARTE.COM ::/ && mcopy -o -i $B/$1.img $KERN ::/KERNEL.SYS || { echo "FEHLER Diskette $1"; exit 1; }
}
# Stick am Start dran: BIOS C:, RDUSB D:; erst im Betrieb angesteckt: RDUSB C:
disk langsam 'A:\\USBSCAN.COM\ntype D:\\EINS.TXT\ncopy A:\\COMMAND.COM D:\\CMD.COM\ncopy /B D:\\GROSS.BIN A:\\G.BIN\n'
disk haengt 'A:\\USBSCAN.COM\ntype D:\\EINS.TXT\necho WARTE1\nA:\\WARTE.COM\ncopy /B D:\\GROSS.BIN A:\\G.BIN\necho WARTE2\nA:\\WARTE.COM\nA:\\USBSCAN.COM\ntype D:\\EINS.TXT\n'
disk stecken 'A:\\USBSCAN.COM\necho WARTE1\nA:\\WARTE.COM\nA:\\USBSCAN.COM\ntype C:\\EINS.TXT\ncopy A:\\COMMAND.COM C:\\CMD.COM\necho WARTE2\nA:\\WARTE.COM\nA:\\USBSCAN.COM\ntype C:\\EINS.TXT\n'

pruefe() {   # $1 Controller
  local c=$1 T=$B/$1 F=0 S QP; mkdir -p $T; export QMON=${QMDIR:-/tmp}/qmon_ul_$1.sock
  ok() { echo "ok     $c: $1"; }
  fehler() { echo "FEHLER $c: $1"; F=1; echo "$S" | grep -v '^ *$' | tail -8; tail -2 $T/qemu.log; }
  Q() { timeout 30 python3 test/qemu/qmon.py "$@" 2>/dev/null; }
  warte() { for i in $(seq 100); do Q text | grep -q "$1" && return 0; kill -0 $QP 2>/dev/null || return 1; sleep 1; done; return 1; }
  start() {   # $1 Diskette, weitere: QEMU-Argumente
    cp $B/$1.img $T/dos.img; cp $B/stick1.img $T/s1.img; cp $B/stick2.img $T/s2.img; rm -f $QMON; shift
    timeout 200 qemu-system-i386 -m 32 -display none -drive file=$T/dos.img,format=raw,if=floppy -boot a -device $c,id=u "$@" -monitor unix:$QMON,server,nowait >$T/qemu.log 2>&1 &
    QP=$!
  }
  ende() { warte '^ENDE'; sleep 1; S=$(Q text); kill $QP 2>/dev/null; wait $QP 2>/dev/null; }
  local L=throttling.iops-total=10

  start langsam -drive if=none,id=s1,file=$T/s1.img,format=raw,$L -device usb-storage,bus=u.0,drive=s1; ende
  rm -f $T/z $T/z2; mcopy -n -i $T/s1.img ::/CMD.COM $T/z 2>/dev/null; mcopy -n -i $T/dos.img ::/G.BIN $T/z2 2>/dev/null
  echo "$S" | grep -q 'HALLO VOM STICK' && cmp -s $T/z src/disk/freecom/COMMAND.COM && cmp -s $T/z2 $B/gross.bin \
    && ok "langsamer Stick (100 ms je Zugriff): gelesen und geschrieben" || fehler "langsamer Stick"

  start haengt -drive if=none,id=s1,file=$T/s1.img,format=raw -device usb-storage,bus=u.0,drive=s1
  warte '^WARTE1'; sleep 1; Q "block_set_io_throttle s1 500 0 0 0 0 0" >/dev/null
  warte '^WARTE2'; sleep 1; Q "block_set_io_throttle s1 0 0 0 0 0 0" >/dev/null; ende
  [ "$(echo "$S" | grep -c 'HALLO VOM STICK')" = 2 ] && echo "$S" | grep -q '^ENDE' && cmp -s $T/s1.img $B/stick1.img \
    && ok "Stick haengt laenger als 5 s: DOS laeuft weiter, nach der Suche lesbar" || fehler "haengender Stick"

  start stecken -drive if=none,id=s1,file=$T/s1.img,format=raw,$L -drive if=none,id=s2,file=$T/s2.img,format=raw,$L
  warte '^WARTE1'; sleep 1; Q "device_add usb-storage,bus=u.0,drive=s1,id=st1" >/dev/null
  warte '^WARTE2'; Q "device_del st1" >/dev/null; sleep 1; Q "device_add usb-storage,bus=u.0,drive=s2,id=st2" >/dev/null; ende
  rm -f $T/z; mcopy -n -i $T/s1.img ::/CMD.COM $T/z 2>/dev/null
  echo "$S" | grep -q 'HALLO VOM STICK' && echo "$S" | grep -q 'ZWEITER STICK' && cmp -s $T/z src/disk/freecom/COMMAND.COM \
    && ok "langsamen Stick angesteckt, beschrieben und getauscht" || fehler "langsamen Stick anstecken und tauschen"
  return $F
}
for c in $LISTE; do while [ "$(jobs -rp | wc -l)" -ge ${GLEICH:-4} ]; do wait -n; done; ( pruefe $c ) > $B/$c.txt 2>&1 & done; wait   # GLEICH: wie viele QEMU gleichzeitig
R=0; for c in $LISTE; do cat $B/$c.txt; [ "$(grep -c '^ok' $B/$c.txt)" = 3 ] || R=1; done
[ $R = 0 ] && echo "USBLANGSAM: alles ok" || echo "USBLANGSAM: FEHLER"
exit $R
