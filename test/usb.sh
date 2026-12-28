#!/bin/bash
# USB-Sticks mit RDUSB.SYS und RDUSB.EXE (09.12.2026). QEMU, Sticks werden erst nach dem Start eingesteckt (Hot-Plug).
# 1. DOS-Ebene, je Controller UHCI, OHCI, EHCI, xHCI: ohne Stick suchen (0), Stick 1 (MBR, FAT16) anstecken,
#    suchen (1), Datei lesen, Dateien und Ordner schreiben; Stick 1 abziehen, Stick 2 (ohne Partitionen) anstecken,
#    suchen, lesen. Danach mit mtools: geschriebene Dateien auf Stick 1 gleich dem Original.
# 2. Hubs: Stick hinter einem USB-Hub an UHCI, OHCI, xHCI und an EHCI mit UHCI-Begleitern (ICH9).
#    FAT32-Stick: mit dem FAT32-Kern lesbar, mit dem FAT16-Kern "nicht bereit" (RDUSB.SYS lehnt ab).
# 3. RD2-Oberflaeche: Stick anstecken, RD-Menue "USB-Speicher suchen" (Klick auf RD, H) startet RDUSB.EXE, Rueckfrage
#    (USB-Tastatur) bestaetigen, 1 Stick gefunden, die Shell zeigt ein Laufwerk mehr; Laufwerksmenue
#    "USB-Speicher auswerfen" nimmt es wieder weg. Menue erneut: zeigt, sucht nicht neu.
# 2c. /L:G: Laufwerke wandern nach dem CONFIG.SYS auf G:, D: wird frei (fuer MSCDEX).
# Aufruf: test/usb.sh [nur1|nur3]   (ca. 4 min)
cd "$(dirname "$0")/.."
KERN=src/disk/fdkern/KERNEL.SYS; UT=RDUSB.SYS; [ -z "$KERN32" ] || { KERN=out/RDKERN.SYS; UT=USB.K32; }; KD=${KERN##*/}   # KERN32=1: DOS-freier Kern mit USB.K32 (docs/KERN32.md)
F=0; T=obj/usb; mkdir -p $T
ok() { echo "ok     $1"; }; fehler() { echo "FEHLER $1"; F=1; }
# ---- Sticks: 1 = 64 MB mit MBR (FAT16 ab Sektor 2048), 2 = 32 MB ohne Partitionen ----
python3 - $T/stick1.img <<'PY'
import sys, struct
n = 64 * 2048; f = open(sys.argv[1], 'wb'); f.truncate(n * 512)
mbr = bytearray(512); mbr[446:462] = bytes([0x80, 0, 0, 0, 0x06, 0, 0, 0]) + struct.pack('<II', 2048, n - 2048); mbr[510:512] = b'\x55\xaa'
f.seek(0); f.write(mbr)
PY
mformat -i $T/stick1.img@@1M -T $((64 * 2048 - 2048)) -h 16 -s 32 -v USBSTICK :: >/dev/null
printf 'HALLO VOM STICK\r\n' > $T/hallo.txt; mcopy -o -i $T/stick1.img@@1M $T/hallo.txt ::/HALLO.TXT
rm -f $T/stick2.img; truncate -s 32M $T/stick2.img
mformat -i $T/stick2.img -T 65536 -h 16 -s 32 -v ZWEI :: >/dev/null
printf 'ZWEITER STICK\r\n' > $T/zwei.txt; mcopy -o -i $T/stick2.img $T/zwei.txt ::/ZWEI.TXT

SOCK=${SOCK:-/tmp/qmon_usb.sock}; export QMON=$SOCK
Q() { timeout 30 python3 test/qemu/qmon.py "$@" 2>/dev/null; }
schirm() { Q text | grep -v '^ *$'; }
warte() { for i in $(seq 90); do schirm | grep -q "$1" && return 0; sleep 1; done; return 1; }
qende() { for i in $(seq 40); do kill -0 $QP 2>/dev/null || break; sleep 0.5; done; kill $QP 2>/dev/null; wait $QP 2>/dev/null; }
dosdisk() {   # $1 Bild, $2 AUTOEXEC
  NUR="RD2.EXE" bash tools/mkdisk.sh $1 $2 >/dev/null 2>&1
  printf 'DEVICE=A:\\'$UT'\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P\r\n' > $T/CONFIG.SYS
  bash tools/kernauf.sh $1 $KERN; mcopy -o -i $1 src/disk/freecom/COMMAND.COM ::/   # fester Stand aus dem Repo: boot.img kann einen FAT32-Kern und englische Texte haben
  mcopy -o -i $1 $T/CONFIG.SYS out/$UT obj/USBSCAN.COM obj/WARTE.COM obj/A20AUS.COM ::/
}

# ---- 1. Hot-Plug, Lesen, Schreiben je Controller ----
if [ "$1" != nur3 ]; then
printf '@echo off\necho WARTE1\nA:\\USBSCAN.COM\nA:\\WARTE.COM\nA:\\USBSCAN.COM\ntype C:\\HALLO.TXT\ncopy A:\\COMMAND.COM C:\\CMD.COM >NUL\nmd C:\\ORDNER\ncopy A:\\'$KD' C:\\ORDNER\\K.SYS >NUL\necho WARTE2\nA:\\WARTE.COM\nA:\\USBSCAN.COM\ntype C:\\ZWEI.TXT\necho ENDE\n' > $T/ae1.txt
dosdisk $T/dos.img $T/ae1.txt
for c in uhci ohci ehci xhci; do
  case $c in uhci) H=piix3-usb-uhci;; ohci) H=pci-ohci;; ehci) H=usb-ehci;; xhci) H=qemu-xhci;; esac
  cp $T/stick1.img $T/s1_$c.img; cp $T/stick2.img $T/s2_$c.img; rm -f $SOCK
  timeout 200 qemu-system-i386 -m 32 -display none -drive file=$T/dos.img,format=raw,if=floppy,snapshot=on -boot a \
    -drive if=none,id=s1,file=$T/s1_$c.img,format=raw -drive if=none,id=s2,file=$T/s2_$c.img,format=raw \
    -device $H,id=u -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
  if warte WARTE1; then
    sleep 2; Q "device_add usb-storage,bus=u.0,drive=s1,id=st1" >/dev/null
    warte WARTE2; Q "device_del st1" >/dev/null; sleep 1; Q "device_add usb-storage,bus=u.0,drive=s2,id=st2" >/dev/null
    warte ENDE; sleep 1
  fi
  S=$(schirm); kill $QP 2>/dev/null; wait $QP 2>/dev/null
  n=$(echo "$S" | grep -c 'USB-Sticks: ')
  echo "$S" | grep -A1 'WARTE1' | grep -q 'USB-Sticks: 0' && echo "$S" | grep -q 'HALLO VOM STICK' && echo "$S" | grep -q 'ZWEITER STICK' && [ "$n" = 3 ] \
    && ok "$c: ohne Stick 0, anstecken + suchen: Stick 1 gelesen, tauschen + suchen: Stick 2 (ohne Partitionen) gelesen" \
    || { fehler "$c: Hot-Plug"; echo "$S" | tail -12; }
  mcopy -o -i $T/s1_$c.img@@1M ::/CMD.COM $T/cmd.com 2>/dev/null; mcopy -o -i $T/s1_$c.img@@1M ::/ORDNER/K.SYS $T/k.sys 2>/dev/null
  cmp -s $T/cmd.com src/disk/freecom/COMMAND.COM && cmp -s $T/k.sys $KERN && ok "$c: geschriebene Dateien (Wurzel, Unterordner) stimmen" || fehler "$c: Schreiben"
  rm -f $T/cmd.com $T/k.sys
done

# ---- 2. Hubs (Stick beim Start schon da, DOS-Ebene) ----
printf '@echo off\nA:\\USBSCAN.COM\ntype D:\\HALLO.TXT\necho ENDE\n' > $T/ae2.txt
dosdisk $T/dos2.img $T/ae2.txt
for c in uhcihub ohcihub xhcihub ich9hub; do
  case $c in
    uhcihub) U="-device piix3-usb-uhci,id=u -device usb-hub,bus=u.0,port=1 -device usb-storage,bus=u.0,port=1.2,drive=s";;
    ohcihub) U="-device pci-ohci,id=u -device usb-hub,bus=u.0,port=1 -device usb-storage,bus=u.0,port=1.2,drive=s";;
    xhcihub) U="-device qemu-xhci,id=u -device usb-hub,bus=u.0,port=1 -device usb-storage,bus=u.0,port=1.2,drive=s";;
    ich9hub) U="-device ich9-usb-ehci1,id=u -device ich9-usb-uhci1,masterbus=u.0,firstport=0 -device ich9-usb-uhci2,masterbus=u.0,firstport=2 -device ich9-usb-uhci3,masterbus=u.0,firstport=4 -device usb-hub,bus=u.0,port=2 -device usb-storage,bus=u.0,port=2.3,drive=s";;
  esac
  rm -f $SOCK
  timeout 120 qemu-system-i386 -m 32 -display none -drive file=$T/dos2.img,format=raw,if=floppy,snapshot=on -boot a \
    -drive if=none,id=s,file=$T/stick1.img,format=raw,snapshot=on $U -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
  warte ENDE; S=$(schirm); kill $QP 2>/dev/null; wait $QP 2>/dev/null
  echo "$S" | grep -q 'USB-Sticks: 1' && echo "$S" | grep -q 'HALLO VOM STICK' && ok "$c: Stick hinter dem Hub gelesen" || { fehler "$c"; echo "$S" | tail -6; }
done
# ---- 2a. A20 aus (unter RD2 auf Michas Rechner: OHCI las nur FFFFFFFF): der Treiber schaltet A20 selbst ein ----
printf '@echo off\nA:\\A20AUS.COM\nA:\\USBSCAN.COM\ntype D:\\HALLO.TXT\necho ENDE\n' > $T/ae3.txt
dosdisk $T/dos3.img $T/ae3.txt
A20="ohci ehci xhci"; FK="32 16"; F32K=src/disk/fdkern/F32/KERNEL.SYS
[ -z "$KERN32" ] || { FK=32; F32K=$KERN; }   # der neue Kern haelt A20 selbst offen (Port 92h nur vorgespielt) und kann FAT32 immer
for c in $A20; do
  case $c in ohci) H=pci-ohci;; ehci) H=usb-ehci;; xhci) H=qemu-xhci;; esac
  rm -f $SOCK
  timeout 120 qemu-system-i386 -m 32 -display none -drive file=$T/dos3.img,format=raw,if=floppy,snapshot=on -boot a \
    -drive if=none,id=s,file=$T/stick1.img,format=raw,snapshot=on -device $H,id=u -device usb-storage,bus=u.0,drive=s -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
  warte ENDE; S=$(schirm); kill $QP 2>/dev/null; wait $QP 2>/dev/null
  echo "$S" | grep -q 'USB-Sticks: 1' && echo "$S" | grep -q 'HALLO VOM STICK' && ok "$c: Stick mit abgeschaltetem A20 gelesen" || { fehler "$c mit A20 aus"; echo "$S" | tail -6; }
done
# ---- 2c. /L:G: Laufwerksbuchstaben verschieben (D: frei fuer das CD-Laufwerk, Micha 09.12.2026) ----
printf '@echo off\ndir D:\\\nA:\\USBSCAN.COM\ntype G:\\HALLO.TXT\necho ENDE\n' > $T/ae5.txt
dosdisk $T/dos5.img $T/ae5.txt
printf 'LASTDRIVE=Z\r\nDEVICE=A:\\'$UT' /L:G\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P\r\n' > $T/CONFIG.SYS; mcopy -o -i $T/dos5.img $T/CONFIG.SYS ::/
rm -f $SOCK
timeout 120 qemu-system-i386 -m 32 -display none -drive file=$T/dos5.img,format=raw,if=floppy,snapshot=on -boot a \
  -drive if=none,id=s,file=$T/stick1.img,format=raw,snapshot=on -device pci-ohci,id=u -device usb-storage,bus=u.0,drive=s -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
warte ENDE; S=$(schirm); kill $QP 2>/dev/null; wait $QP 2>/dev/null
echo "$S" | grep -q 'ltiges Laufwerk D' && echo "$S" | grep -q 'HALLO VOM STICK' && ok "/L:G: Stick als G: gelesen, D: frei" || { fehler "/L:G"; echo "$S" | tail -6; }
# ---- 2b. FAT32-Stick: mit dem FAT32-Kern lesbar, mit dem FAT16-Kern abgelehnt (DOS wuerde Unsinn lesen) ----
rm -f $T/f32.img; truncate -s 100M $T/f32.img; mformat -i $T/f32.img -F -T 204800 -h 16 -s 32 -v F32 :: >/dev/null
printf 'FAT32 GELESEN\r\n' > $T/f32.txt; mcopy -o -i $T/f32.img $T/f32.txt ::/F.TXT
printf '@echo off\nA:\\USBSCAN.COM\ntype C:\\F.TXT\necho ENDE\n' > $T/ae4.txt
dosdisk $T/dos4.img $T/ae4.txt
sed 's/C:/D:/' $T/ae4.txt > $T/ae4k.txt; dosdisk $T/dos4k.img $T/ae4k.txt; bash tools/kernauf.sh $T/dos4k.img $F32K   # FAT32-Kern: das BIOS bindet den Stick selbst als C: ein
for k in $FK; do
  [ $k = 32 ] && D=$T/dos4k.img || D=$T/dos4.img; rm -f $SOCK
  timeout 120 qemu-system-i386 -m 32 -display none -drive file=$D,format=raw,if=floppy,snapshot=on -boot a \
    -drive if=none,id=s,file=$T/f32.img,format=raw,snapshot=on -device pci-ohci,id=u -device usb-storage,bus=u.0,drive=s -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
  if [ $k = 32 ]; then warte ENDE; S=$(schirm)
    echo "$S" | grep -q 'FAT32 GELESEN' && ok "FAT32-Stick mit FAT32-Kern gelesen" || { fehler "FAT32 mit FAT32-Kern"; echo "$S" | tail -6; }
  else warte 'nicht bereit'; S=$(schirm)
    echo "$S" | grep -q 'USB-Sticks: 1' && echo "$S" | grep -q 'nicht bereit' && ok "FAT32-Stick mit FAT16-Kern: erkannt, aber nicht bereit (kein Unsinn)" || { fehler "FAT32 mit FAT16-Kern"; echo "$S" | tail -6; }
  fi
  kill $QP 2>/dev/null; wait $QP 2>/dev/null
done
fi

# ---- 3. RD2-Oberflaeche: Menue "USB-Sticks suchen", Laufwerksmenue "USB-Stick auswerfen" ----
if [ "$1" != nur1 ]; then
IMG=$T/rd2.img; SER=$T/rd2_com1.txt
printf '@echo off\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $T/ae3.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') RDUSB.EXE" FMT=720 bash tools/mkdisk.sh $IMG $T/ae3.txt >/dev/null 2>&1
printf 'DEVICE=A:\\RD2\\'$UT'\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P\r\nSET RDLOG=COM1\r\n' > $T/CONFIG.SYS
[ -z "$KERN32" ] || printf 'RDKERN=COM1\r\n' >> $T/CONFIG.SYS   # Kernprotokoll in $SER
mcopy -o -i $IMG $T/CONFIG.SYS out/RDMAUS.COM ::/; mcopy -o -i $IMG out/$UT ::/RD2/
rm -f $SER $SOCK; touch $SER
timeout 150 qemu-system-i386 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy -boot a \
  -drive if=none,id=s1,file=$T/stick1.img,format=raw,snapshot=on -device piix3-usb-uhci,id=u \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
QP=$!
waitn() { for i in $(seq ${3:-300}); do [ "$(tr -d '\r' < $SER | grep -ac "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; return 1; }
ecke() { local a=(); for i in $(seq 12); do a+=("mouse_move -100 -100" sleep0.1); done; Q "${a[@]}" sleep0.3 >/dev/null; }
diffpx() { python3 -c "
from PIL import Image, ImageChops
a=Image.open('$1').convert('L'); b=Image.open('$2').convert('L')
print(sum(1 for v in ImageChops.difference(a.crop((0,60,70,200)),b.crop((0,60,70,200))).tobytes() if v))"; }   # Laufwerksspalte unter A:
if waitn "SHELL: bereit" 1; then
  sleep 2; Q "mouse_move 300 300" sleep0.5 "screendump $T/rd2_0.ppm" >/dev/null
  Q "device_add usb-storage,bus=u.0,drive=s1,id=st1" >/dev/null; sleep 1
  ecke; Q "mouse_move 10 6" sleep0.4 "mouse_button 1" sleep0.15 "mouse_button 0" sleep1 "sendkey h" sleep3 "screendump $T/rd2_1.ppm" "sendkey ret" >/dev/null   # RD-Menue (links oben)
  if waitn "USB-Speicher gefunden" 1 150; then
    L=$(tr -d '\r' < $SER | grep -a "gefunden" | tail -1)
    echo "$L" | grep -q "^1 USB-Speicher gefunden. Controller: 1 UHCI" && ok "RD-Menue USB-Speicher suchen: $L" || fehler "Suche: $L"
    waitn "SHELL: USB neu" 1 50 && ok "Shell liest die Laufwerke neu" || fehler "Shell bekommt RD2_USB nicht"
    sleep 1; Q "screendump $T/rd2_2.ppm" "sendkey esc" sleep1.5 "screendump $T/rd2_3.ppm" >/dev/null
    n=$(diffpx $T/rd2_0.ppm $T/rd2_3.ppm)
    [ "$n" -gt 100 ] && ok "Schreibtisch: neues Laufwerkssymbol unter A: ($n Pixel)" || fehler "Schreibtisch: kein neues Laufwerk ($n Pixel)"
    # Menue noch einmal: RDUSB.EXE zeigt den verbundenen Speicher und sucht nicht neu (Micha 09.12.2026)
    ecke; Q "mouse_move 10 6" sleep0.4 "mouse_button 1" sleep0.15 "mouse_button 0" sleep1 "sendkey h" sleep3 >/dev/null
    waitn "USB-Speicher verbunden" 1 60 && [ "$(tr -d '\r' < $SER | grep -ac 'USB-Speicher gefunden')" = 1 ] && ok "Menue erneut: verbunden, keine neue Suche" || fehler "Menue erneut sucht neu"
    Q "sendkey esc" sleep1.5 >/dev/null
    # neues Laufwerk (Mitte der geaenderten Zeilen; RDMAUS: senkrecht 2 Mickeys je Punkt): Rechtsklick, "auswerfen" (a)
    y=$(python3 -c "
from PIL import Image
a=Image.open('$T/rd2_3.ppm').convert('L'); b=Image.open('$T/rd2_0.ppm').convert('L'); p=a.load(); q=b.load()
z=[y for y in range(90,300) if sum(1 for x in range(10,60) if abs(p[x,y]-q[x,y])>40)>2]
print((z[0]+z[-1])//2 if z else 100)")
    ecke; Q "mouse_move 36 $((y * 2))" sleep0.4 "mouse_button 2" sleep0.15 "mouse_button 0" sleep1.5 "screendump $T/rd2_4.ppm" "sendkey a" sleep3 >/dev/null
    if waitn "kann jetzt abgezogen werden" 1 60; then ok "Laufwerksmenue: $(tr -d '\r' < $SER | grep -a 'abgezogen' | tail -1)"
      Q "sendkey ret" sleep2 "mouse_move 300 300" sleep0.5 "screendump $T/rd2_5.ppm" >/dev/null
      waitn "SHELL: USB neu" 2 50; n=$(diffpx $T/rd2_0.ppm $T/rd2_5.ppm)
      [ "$n" -lt 100 ] && ok "nach dem Auswerfen: Laufwerk wieder weg ($n Pixel)" || fehler "nach dem Auswerfen noch da ($n Pixel)"
    else fehler "Auswerfen ueber das Laufwerksmenue (Bild $T/rd2_4.ppm)"; fi
  else fehler "RDUSB.EXE meldet keine Suche (Bild $T/rd2_1.ppm)"; fi
  Q "sendkey alt-f4" sleep1 "sendkey ret" >/dev/null
else fehler "Shell startet nicht"; fi
qende
fi
[ $F = 0 ] && echo "USB: alles ok" || echo "USB: FEHLER"
exit $F
