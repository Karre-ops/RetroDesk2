#!/bin/bash
# USB-Speicher am DOS-freien Kern: RDKERN.SYS mit USB.K32 (docs/KERN32.md, docs/USB.md), nur in QEMU, hoechstens zwei gleichzeitig.
# 1 uhci, ohci, ehci, xhci: test/k32/USBTEST.C, die Speicher werden im Betrieb angesteckt und abgezogen (UHCI und xHCI: DEVICE=RDUSB.SYS laedt USB.K32).
#   FAT12/16/32 mit, ohne und mit logischer Partition, Tausch und Abziehen mit offenen Dateien und mitten im Schreiben, Schreibschutz, zwei
#   Speicher, Auswerfen (D503h). Danach vergleicht der Host jede Datei, und fsck.fat prueft jedes Dateisystem.
# 2 usb:      test/usb.sh (Hubs, /L:, A20 aus, RD2-Oberflaeche: suchen und auswerfen)
# 3 fehler:   test/usbfehler.sh (abgelehnte Befehle, defekte Sektoren, Schreibcache, Kartenwechsel) an allen vier Controllern
# 4 langsam:  test/usblangsam.sh (langsame und haengende Speicher) an allen vier Controllern
# 5 fall:     test/k32/fall.py: zwei Sticks mit gleicher Kennung, Tausch waehrend der Suche, gescheitertes Leeren, Abziehen bei pausenlosen
#             Zugriffen und mitten in einer Uebertragung, Programmende waehrend der Treiber wartet (auch DPMI), Zeitueberschreitung, Puffer aus dem Schutzmodus.
#             Tausch: Zahl = ms nach Beginn der Suche; mit bekanntem Stick dauert sie nur noch wenige Takte, die spaeten Zeiten
#             treffen deshalb den Zugriff danach. nachbar: ein dritter gleicher Stick bleibt am selben Controller stecken; kopie: bitgleicher Stick
# Aufruf: test/usbk32.sh [uhci|ohci|ehci|xhci|usb|fehler|langsam|fall ...]
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow} KERN32=1; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
B=$PWD/obj/usbk32; mkdir -p "$B"
SPEICHER="A:80640:p:63:06: B:65536:s:0:0: L:48384:l:126:06: C:80000:p:2048:0C:-F D:80000:s:0:0:-F K:8064:p:63:01: R:32768:s:0:0: M:80640:p:63:06:"
bilder() {   # einmal fuer alle Controller (Art: p Partition, l logische Partition, s ohne Einteilung)
  local z nr n art a typ opt
  python3 - $B $SPEICHER <<'P'
import sys, struct
def tab(typ, a, n): d = bytearray(512); d[446:462] = bytes([0, 1, 1, 0, typ, 15, 63, 40]) + struct.pack('<II', a, n); d[510:512] = b'\x55\xAA'; return d
for z in sys.argv[2:]:
    nr, n, art, a, typ, _ = z.split(':'); n, a = int(n), int(a); f = open(f'{sys.argv[1]}/{nr}.img', 'wb'); f.truncate(n * 512)
    if art == 'p': f.write(tab(int(typ, 16), a, n - a))
    if art == 'l': f.write(tab(5, 63, n - 63)); f.seek(63 * 512); f.write(tab(int(typ, 16), a - 63, n - a))
    f.close()
p = bytes((i * 7 + (i >> 8)) & 255 for i in range(8192)); g = (p * 37)[:300000]
for n, d in (('gross', g), ('klein', p[:777]), ('offen', p), ('auswurf', p[:5000])): open(sys.argv[1] + '/' + n, 'wb').write(d)
P
  for z in $SPEICHER; do IFS=: read -r nr n art a typ opt <<< "$z"
    mformat -i $B/$nr.img@@$((a*512)) $opt $([ -n "$opt" ] && echo "-c 1") -T $((n-a)) -h 16 -s 63 -H $a -v STICK$nr :: || return 1
    printf 'STICK %s' $nr > $B/hallo.txt; mcopy -i $B/$nr.img@@$((a*512)) $B/hallo.txt ::/HALLO.TXT || return 1
  done
  wcl -q -bt=dos -ms -os -w3 -fo=$B/USBTEST.OBJ -fe=$B/USBTEST.EXE test/k32/USBTEST.C || return 1
}
treiber() {   # $1 Controller: ein Durchgang mit USBTEST
  local c=$1 T=$B/$1 F=0 H U n=0 i z QP S SER nr sek art a typ opt R; mkdir -p "$T"; export QMON=$T/qmon.sock; SER=$T/com1.txt; rm -f "${T:?}/com1.txt" "${T:?}/qmon.sock"
  ok() { if eval "$2"; then echo "ok     $c: $1"; else echo "FEHLER $c: $1"; F=1; fi; }
  Q() { timeout 20 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
  case $c in uhci) H=piix3-usb-uhci; U=RDUSB.SYS;; ohci) H=pci-ohci; U=USB.K32;; ehci) H=usb-ehci; U=USB.K32;; xhci) H=qemu-xhci; U=RDUSB.SYS;; esac
  for z in $SPEICHER; do cp $B/${z%%:*}.img $T/; done
  printf '@echo off\nA:\\USBTEST.EXE\n' > $T/ae.txt
  SHELLZEILE="DEVICE=A:\\$U /U:2 /L:F"$'\r\n''SHELL=A:\COMMAND.COM A:\ /E:512 /P' NUR="RD2.EXE" FMT=720 bash tools/mkdisk.sh $T/boot.img $T/ae.txt >/dev/null || { echo "FEHLER $c: Diskette"; return 1; }
  mcopy -o -i $T/boot.img $B/USBTEST.EXE out/USB.K32 out/RDUSB.SYS ::/ || { echo "FEHLER $c: Diskette voll"; return 1; }
  timeout 200 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$T/boot.img,format=raw,if=floppy,index=0 -boot a \
    -device $H,id=u -serial file:$SER -monitor unix:$QMON,server,nowait >$T/qemu.log 2>&1 &
  QP=$!
  while kill -0 $QP 2>/dev/null && ! grep -aq "USB ENDE" $SER 2>/dev/null; do
    z=$(tr -d '\r' < $SER 2>/dev/null | grep -a "^HOST: [A-Z]* .$" | sed -n "$((n+1))p")
    if [ -n "$z" ]; then n=$((n+1)); z=${z#HOST: }; i=${z#* }
      case $z in
        AN*) Q "drive_add 0 if=none,id=d$n,format=raw,file=$T/$i.img$([ $i = R ] && echo ,readonly=on)" "device_add usb-storage,bus=u.0,drive=d$n,id=s$i" "sendkey spc";;
        WEG*) Q "device_del s$i" "sendkey spc";; MITTEN*) sleep 1; Q "device_del s$i" sleep1 "sendkey spc";;
      esac
    fi; sleep 0.1
  done
  sleep 0.3; kill $QP 2>/dev/null; wait $QP 2>/dev/null; S=$(tr -d '\r' < $SER)
  grep -aE "^(ok|FEHLER)" <<< "$S" | sed "s/^ok     /&$c: /; s/^FEHLER /&$c: /"; grep -aqE "^FEHLER" <<< "$S" && F=1
  ok "Programm bis zum Ende gelaufen, Protokoll des Kerns da, kein Halt" 'grep -aq "USB ENDE" <<< "$S" && grep -aq "^K32: RD2-Kern, Start" <<< "$S" && ! grep -aq "K32: ABSTURZ" <<< "$S" && ! grep -aq "K32: HALT" <<< "$S"'; [ $F = 0 ] || tail -4 <<< "$S" | sed 's/^/info   /'
  ok "DEVICE=$U laedt USB.K32 mit Parametern" 'grep -aq "^K32: Treiber USB.K32, .* /U:2 /L:F" <<< "$S"'
  for z in $SPEICHER; do IFS=: read -r nr sek art a typ opt <<< "$z"
    [ $nr = R ] && { ok "Speicher R (schreibgeschuetzt) unveraendert" 'cmp -s $T/R.img $B/R.img'; continue; }
    dd if=$T/$nr.img of=$T/fs.img bs=512 skip=$a conv=sparse status=none; truncate -s $(((sek-a)*512)) $T/fs.img
    ok "Speicher $nr: alter Inhalt" '[ "$(mtype -i $T/fs.img ::/HALLO.TXT)" = "STICK $nr" ]'
    fsck.fat -n $T/fs.img > $T/fsck$nr.txt 2>&1; R=$?
    [ $nr = M ] && { [ $R = 0 ] || sed "s/^/info   $c: M nach dem Abziehen: /" $T/fsck$nr.txt | sed -n 2,4p; continue; }   # mitten im Schreiben abgezogen: verlorene Cluster sind moeglich
    ok "Speicher $nr: fsck.fat ohne Befund" '[ $R = 0 ]'; [ $R = 0 ] || sed 's/^/info   /' $T/fsck$nr.txt
    ok "Speicher $nr: Dateien am Host gleich" 'mtype -i $T/fs.img ::/GROSS.BIN | cmp -s - $B/gross && mtype -i $T/fs.img ::/ORDNER/KLEIN.BIN | cmp -s - $B/klein'
    [ $nr = A ] && ok "Speicher A: offene Datei ueber neue Suche, Kopie von G:, Auswerfen schreibt die offene Datei" 'mtype -i $T/fs.img ::/OFFEN.BIN | cmp -s - $B/offen && mtype -i $T/fs.img ::/VONG.BIN | cmp -s - $B/gross && mtype -i $T/fs.img ::/AUSWURF.BIN | cmp -s - $B/auswurf'
  done
  return $F
}
teil() {
  case $1 in
    usb) SOCK=$B/usb.sock bash test/usb.sh;;
    fehler) QMON=$B/fehler.sock bash test/usbfehler.sh;;
    fall) mkdir -p $B/fall && wcl -q -bt=dos -ms -os -3 -w3 -fo=$B/fall/USBFALL.OBJ -fe=$B/fall/USBFALL.EXE test/k32/USBFALL.C && python3 test/k32/fall.py $B/fall $FAELLE;;
    langsam) GLEICH=1 QMDIR=$B bash test/usblangsam.sh;;
    *) treiber $1;;
  esac > $B/$1.txt 2>&1 < /dev/null; echo "rc $?" >> $B/$1.txt
}
FAELLE="cache:ehci cache:uhci klon:uhci:200 klon:ohci:200 klon:ehci:200 klon:xhci:200 tausch:uhci:300 tausch:ohci:400 tausch:ehci:300 tausch:ehci:700 tausch:xhci:400 tauscho:xhci:500
  tausch:uhci:0 tausch:uhci:50 tausch:ohci:0 tausch:ohci:50 tausch:ehci:0 tausch:xhci:0 tausch:xhci:100 tausch:xhci:250 tausch:uhcihub:0 tausch:uhcihub:300 tausch:xhcihub:300 tausch:ich9hub:300
  tauscho:uhcihub:20 tauscho:xhcihub:20 tauscho:ich9hub:40 nachbar:uhci:20 nachbar:ohci:20 nachbar:ehci:20 nachbar:xhci:20 kopie:uhci:30 kopie:ohci:60 kopie:ehci:200 kopie:xhci:100 kopie:uhcihub:100 kopie:ich9hub:30
  offen:uhci offen:ohci offen:ehci offen:xhci offen:uhcihub offen:xhcihub offen:ich9hub frage:ehci frage:uhci mitten:uhci mitten:ohci mitten:ehci mitten:xhci mitten:uhcihub mitten:xhcihub mitten:ich9hub bfrage ende:ehci ende:xhci ende:uhci zeit:uhci puffer seite"
LISTE=${*:-langsam usb fehler fall uhci ohci ehci xhci}   # langsam dauert am laengsten, deshalb zuerst
case " $LISTE " in *hci*) bilder || { echo "FEHLER Vorbereitung"; exit 1; };; esac
for t in $LISTE; do while [ "$(jobs -rp | wc -l)" -ge 2 ]; do wait -n; done; teil $t & done; wait
R=0; for t in $LISTE; do echo "=== $t"; grep -E "^(ok|FEHLER|info)" $B/$t.txt; grep -q "^rc 0$" $B/$t.txt && grep -q "^ok" $B/$t.txt && ! grep -q "^FEHLER" $B/$t.txt || { echo "FEHLER Teil $t"; R=1; }; done
[ $R = 0 ] && echo "usbk32: alles ok"; exit $R
