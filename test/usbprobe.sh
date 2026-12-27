#!/bin/bash
# RDUSB.SYS: Faelle, die ein nachgebildeter Controller nicht liefert (docs/USB.md), nur Emulator, hoechstens einer gleichzeitig.
# 1 probe:  Teile von RDUSB.C ohne Controller (test/usb/USBPROBE.C): stehender Port 61h, unsinnige Paketgroessen, Schnittstelle beim Ruecksetzen
# 2 cpu:    8088, 286: der Treiber meldet sich ab, DOS startet weiter; 386: er laedt; RDCD.COM ebenso, aber ab 286 (DOSBox-X, vom Diskettenabbild gestartet)
# 3 belegt: waehrend der Suche (INT 2Fh AX=D501h) greift der Zeitgeberinterrupt auf das Laufwerk zu: "nicht bereit", der Stapel bleibt heil
# Aufruf: test/usbprobe.sh [probe|cpu|belegt ...]   (RDUSB=Datei: anderer Treiber fuer 2 und 3, USBSRC=Ordner: anderer Quelltext fuer 1)
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
F=0; T=obj/usbp; S=/tmp/qmon_usbp.sock; SER=$T/com1.txt; export QMON=$S; SYS=${RDUSB:-out/RDUSB.SYS}; KERN=src/disk/fdkern/KERNEL.SYS
unset KERN32                                     # RDUSB.SYS laeuft nur unter einem echten DOS
mkdir -p $T /tmp
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 10 python3 test/qemu/qmon.py "$@" 2>/dev/null; }
W() { local i; for i in $(seq ${2:-300}); do grep -aq "$1" $SER 2>/dev/null && return 0; kill -0 $P 2>/dev/null || break; sleep 0.2; done; grep -aq "$1" $SER && return 0; echo "       vergeblich: $1"; return 1; }
hat() { tr -d '\r' < $SER | grep -aq "$1"; }
disk() {   # $1 Zeile vor SHELL=, $2 AUTOEXEC, weitere: Dateien
  printf '@echo off\n%b\n' "$2" > $T/ae.txt; SHELLZEILE="$1"$'SHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F' FMT=1440 NUR="RD2.EXE" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1; shift 2
  mcopy -o -i $T/a.img "$@" src/disk/freecom/COMMAND.COM ::/ && mcopy -o -i $T/a.img $KERN ::/KERNEL.SYS || { echo "FEHLER Diskette"; exit 1; }; }
probe() {
  echo "=== ohne Controller"; local Q1=${USBSRC:-src/usb}
  sed -e '/^BYTE inb(WORD p);/d' -e 's/^#pragma aux inb .*/BYTE m_inb(WORD p);/' $Q1/USB.H > $T/USBT.H; echo '#define inb m_inb' >> $T/USBT.H
  sed -e 's/^#include "USB.H"/#include "USBT.H"/' -e '/^#pragma code_seg/d' -e 's/extern struct { WORD l;/struct { WORD l;/' -e 's/^static int ulauf_(/static int ulauf_(HC *h, WORD n);\nstatic int ulauf_echt(/' \
      -e 's/^static int ctrl(/static int ctrl(DEV *d, BYTE rt, BYTE rq, WORD wv, WORD wi, WORD len);\nstatic int ctrl_echt(/' -e 's/^static int msc_an(DEV \*d)$/static int msc_an_echt(DEV *d)/' $Q1/RDUSB.C > $T/RDUSBT.C
  wcc -3 -ms -s -os -zq -zp1 -zfp -zgp -w1 -bt=dos -i=$T -fo=$T/usbprobe.obj test/usb/USBPROBE.C > $T/bau.txt && wlink option quiet system dos name $T/USBPROBE.EXE file $T/usbprobe.obj >> $T/bau.txt || { cat $T/bau.txt; echo "FEHLER USBPROBE nicht uebersetzt"; exit 1; }
  disk "" "ctty aux\n$(for i in $(seq 7); do printf 'A:\\\\USBPROBE.EXE %d\\n' $i; done)echo ENDE" $T/USBPROBE.EXE
  rm -f $S $SER; touch $SER; timeout 100 qemu-system-i386 -m 8 -display none -drive file=$T/a.img,format=raw,if=floppy -boot a -serial file:$SER -monitor unix:$S,server,nowait >$T/qemu.log 2>&1 & P=$!
  W '^ENDE' 450; Q quit >/dev/null; wait $P 2>/dev/null; grep -a '^FALL' $SER | tr -d '\r' | sed 's/^/       /'
  ok "Port 61h steht: Warten endet" "hat '^FALL 1: Port 61h steht: [1-9][0-9]\{3\} Abfragen'"
  ok "Port 61h kippt alle 15 us: Wartezeit wie bisher" "hat '^FALL 2: Port 61h kippt: 10[0-9][0-9] Abfragen'"
  ok "Paketgroesse 0 am EHCI: ersetzt" "hat '^FALL 3: .*: 1 512 512'"
  ok "Paketgroesse 1024 am UHCI: begrenzt, Lesen endet" "hat '^FALL 4: .*: 1 64 64, gelesen 4096'"
  ok "uebliche Paketgroessen bleiben" "hat '^FALL 5: Full Speed: 1 64 32 16; High Speed: 1 512 512 64'"
  ok "Ruecksetzen an der richtigen Schnittstelle" "hat '^FALL 6: Ruecksetzen an Schnittstelle 2'"
  ok "Steuerpakete ueber 64 Bytes nicht uebernommen" "hat '^FALL 7: Steuerpaket 255: 8'"
}
cpu() {
  echo "=== Prozessor"; command -v dosbox-x >/dev/null || { echo "FEHLER dosbox-x fehlt"; F=1; return; }
  cp $SYS $T/RDUSB.SYS; nasm -f bin -o $T/SCHAU.COM test/usb/SCHAU.ASM; disk $'DEVICE=A:\\RDUSB.SYS\r\n' "ctty aux\nA:\\\\SCHAU.COM\nA:\\\\RDCD.COM\necho ENDE" $T/RDUSB.SYS $T/SCHAU.COM out/RDCD.COM
  local c i; for c in 8086 286 386; do
    printf '[sdl]\nfullscreen=false\n[dosbox]\nmachine=vgaonly\nmemsize=1\n[cpu]\ncore=normal\ncputype=%s\ncycles=fixed 8000\n[mixer]\nnosound=true\n[speaker]\npcspeaker=false\n[serial]\nserial1=file file:%s\n' $c $PWD/$SER > $T/dbx.conf
    rm -f $SER $T/cpu_$c.txt; touch $SER; SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL 60 dosbox-x -fastlaunch -nomenu -nogui -conf $T/dbx.conf -c "boot $T/a.img" > $T/dbx_$c.txt 2>&1 & P=$!
    for i in $(seq 50); do grep -aq '^ENDE' $SER 2>/dev/null && break; kill -0 $P 2>/dev/null || break; sleep 1; done; sleep 1; kill -9 $(pgrep -f "$PWD/$T/dbx.conf\|$T/dbx.conf") 2>/dev/null; wait $P 2>/dev/null
    tr -d '\r' < $SER > $T/cpu_$c.txt 2>/dev/null; ok "$c: DOS startet" "grep -aq '^ENDE' $T/cpu_$c.txt"
    if [ $c = 8086 ]; then i='braucht mindestens einen 286'; else i='kein CD-Laufwerk'; fi; ok "$c: RDCD.COM: $i" "grep -aq '^RDCD.*$i' $T/cpu_$c.txt"
    if [ $c = 386 ]; then ok "386: Treiber geladen" "grep -aq '^RDUSB: USB-Speicher fuer RD2' $T/cpu_$c.txt"
    else ok "$c: Treiber meldet sich ab" "grep -aq '^RDUSB: braucht mindestens einen 386' $T/cpu_$c.txt && ! grep -aq 'USB-Speicher fuer' $T/cpu_$c.txt"; fi
  done
}
belegt() {
  echo "=== Aufruf waehrend der Suche"; cp $SYS $T/RDUSB.SYS
  wcc -0 -ms -s -os -zq -w3 -bt=dos -fo=$T/beleg.obj test/usb/USBBELEG.C > $T/bau.txt && wlink option quiet system dos name $T/USBBELEG.EXE file $T/beleg.obj >> $T/bau.txt || { cat $T/bau.txt; echo "FEHLER USBBELEG nicht uebersetzt"; exit 1; }
  rm -f $T/stick.img; truncate -s 32M $T/stick.img; mformat -i $T/stick.img -T 65536 -h 16 -s 32 -c 4 -v BELEGT :: >/dev/null; printf 'HALLO VOM STICK\r\n' > $T/eins.txt; mcopy -i $T/stick.img $T/eins.txt ::/EINS.TXT
  disk $'DEVICE=A:\\RDUSB.SYS\r\n' "ctty aux\nA:\\\\USBBELEG.EXE\ntype D:\\\\EINS.TXT\necho ENDE" $T/RDUSB.SYS $T/USBBELEG.EXE
  local c; for c in pci-ohci qemu-xhci; do
    rm -f $S $SER; touch $SER; timeout 100 qemu-system-i386 -m 32 -display none -drive file=$T/a.img,format=raw,if=floppy -boot a -device $c,id=u -drive if=none,id=s,file=$T/stick.img,format=raw -device usb-storage,bus=u.0,drive=s \
      -serial file:$SER -monitor unix:$S,server,nowait >$T/qemu.log 2>&1 & P=$!
    W '^ENDE' 300; Q quit >/dev/null; wait $P 2>/dev/null; tr -d '\r' < $SER | grep -a '^Sticks' | sed 's/^/       /'
    ok "$c: Zugriff waehrend der Suche: nicht bereit, danach lesbar" "hat '^Sticks 1, abgewiesen ja, andere 0 0000, Kennung ja 0' && hat '^HALLO VOM STICK'"
  done
}
for t in ${*:-probe cpu belegt}; do $t; done
[ $F = 0 ] && echo "USB-Probe: alles ok" || echo "USB-Probe: FEHLER"; exit $F
