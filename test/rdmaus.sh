#!/bin/bash
# Eigener Maustreiber RDMAUS.COM statt CTMOUSE. Lauf 1: PS/2 (automatisch erkannt), Lauf 2: serielle
# Microsoft-Maus an COM2 (QEMU msmouse, /S2). Je Lauf: Rechtsklick auf Laufwerk A: oeffnet das Kontextmenue,
# Doppelklick oeffnet den Ordner A:\ (RDMAUS: 1 QEMU-Einheit = 1 Pixel waagrecht, 0,5 senkrecht, also 3x der CTMOUSE-Weg aus desk3.sh).
# Zur Ecke oben links in Schritten von 100 (die serielle QEMU-Maus kappt jede Bewegung auf 127).
# Lauf 3 (grafik): Treiberzeiger in DOS-Programmen (ZTEST.COM aus test/dos, Modus 3, 6, 4, 13h, 12h, dann Funktion 10h).
# Lauf 4 (bios): waehrend der Zeiger im Modus 12h ueber das BIOS gezeichnet wird, ist der Interrupt quittiert und IF an (ZMESS.COM).
# Lauf 5 (umstecken): PS/2-Radmaus zurueckgesetzt wie beim Umstecken: Bewegung und Rad gehen weiter.
# Lauf 5b (ohnerad): dasselbe mit einer Maus ohne Rad.
# Lauf 6 (suche): Suche an COM ohne Maus: Einstellungen von COM2 danach wie vorher, benutzte COM3 unberuehrt.
# Aufruf: test/rdmaus.sh [ps2|seriell|grafik|bios|umstecken|ohnerad|suche]   (ohne Angabe alle, je ca. 20-60 s)
cd "$(dirname "$0")/.."
F=0
diffpx() { python3 -c "
from PIL import Image, ImageChops
a=Image.open('$1').convert('L'); b=Image.open('$2').convert('L'); print(sum(1 for v in ImageChops.difference(a,b).tobytes() if v))"; }
lauf() {   # $1 Name, $2 RDMAUS-Schalter, $3 QEMU-Zusatz
  IMG=obj/rdm_$1.img; SER=obj/rdm_$1_com1.txt; SOCK=/tmp/qmon_rdm.sock
  printf '@echo off\nA:\\RDMAUS.COM %s\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' "$2" > obj/ae_rdm.txt
  NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ')" FMT=720 bash tools/mkdisk.sh $IMG obj/ae_rdm.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }   # 360 KB voll (25.11.2026)
  mcopy -o -i $IMG out/RDMAUS.COM ::/ 2>/dev/null || mcopy -o -i $IMG obj/rdm_t.com ::/RDMAUS.COM
  rm -f $SER $SOCK; touch $SER
  timeout 70 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -serial file:$SER $3 -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
  sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_rdm.py
  Q() { timeout 20 python3 obj/qmon_rdm.py "$@" >/dev/null 2>&1; }
  waitn() { for i in $(seq 250); do [ "$(tr -d '\r' < $SER | grep -ac "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; return 1; }
  if waitn "SHELL: bereit" 1; then
    tr -d '\r' < $SER | grep -a "maus\|Maus" | head -2
    sleep 2; Q "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 "mouse_move -100 -100" sleep0.15 sleep0.5 "mouse_move 36 93" sleep0.8 "screendump obj/rdm_$1_vor.ppm" sleep0.3 \
      "mouse_button 2" sleep0.2 "mouse_button 0" sleep1.2 "screendump obj/rdm_$1_pop.ppm" sleep0.3 "sendkey esc" sleep1.0
    n=$(diffpx obj/rdm_$1_vor.ppm obj/rdm_$1_pop.ppm); [ "$n" -gt 3000 ] && echo "ok     $1: Rechtsklick oeffnet das Kontextmenue ($n Pixel)" || { echo "FEHLER $1: kein Kontextmenue ($n Pixel)"; F=1; }
    Q "mouse_button 1" sleep0.1 "mouse_button 0" sleep0.2 "mouse_button 1" sleep0.1 "mouse_button 0" sleep3
    tr -d '\r' < $SER | grep -aq 'SHELL: Ordner A:' && echo "ok     $1: Doppelklick oeffnet A:\\" || { echo "FEHLER $1: kein Doppelklick"; F=1; }
    Q "sendkey alt-f4" sleep1 "sendkey alt-f4" sleep1 "sendkey ret"
  else echo "FEHLER $1: Shell startet nicht"; F=1; fi
  sleep 3; kill $QP 2>/dev/null; wait $QP 2>/dev/null
}
grafik() {   # Treiberzeiger fuer DOS-Programme: ZTEST.COM setzt Modus 3, 6, 4, 13h, 12h und zeigt den Zeiger
  IMG=obj/rdm_grafik.img; SOCK=/tmp/qmon_rdm.sock
  printf '@echo off\nA:\\RDMAUS.COM\nA:\\ZTEST.COM\nA:\\FDAPM.COM POWEROFF\n' > obj/ae_rdmg.txt
  NUR="RD2.EXE" bash tools/mkdisk.sh $IMG obj/ae_rdmg.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  mcopy -o -i $IMG out/RDMAUS.COM ::/; mcopy -o -i $IMG obj/ZTEST.COM ::/
  rm -f $SOCK
  timeout 70 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -serial null -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
  sed "s#/tmp/qmon.sock#$SOCK#" test/qemu/qmon.py > obj/qmon_rdm.py
  Q() { timeout 20 python3 obj/qmon_rdm.py "$@" >/dev/null 2>&1; }
  sleep 14
  for m in 03 06 04 13 12; do
    Q "screendump obj/rdm_g$m.ppm" sleep0.3 "mouse_move 30 0" sleep0.5 "screendump obj/rdm_g${m}b.ppm" sleep0.3 "sendkey spc" sleep1.2
    r=$(python3 -c "
from PIL import Image
def lit(f):
    a=Image.open(f).convert('L'); w,h=a.size; p=a.load(); bg=p[0,h-1]
    pts=[(x,y) for y in range(h) for x in range(w) if p[x,y]!=bg]
    return len(pts), (max(x for x,y in pts) if pts else -1), w   # rechter Rand: der DOS-Textcursor steht links oben
n,x,w=lit('obj/rdm_g$m.ppm'); n2,x2,_=lit('obj/rdm_g${m}b.ppm'); print(n,x,n2,x2,w)")
    set -- $r
    if [ "$1" -ge 30 ] && [ "$1" -le 2000 ] && [ "$4" -gt "$2" ]; then echo "ok     Modus ${m}h: Zeiger sichtbar ($1 Punkte), bewegt sich (x $2 -> $4)"
    else echo "FEHLER Modus ${m}h: $r"; F=1; fi
  done
  Q "screendump obj/rdm_f10a.ppm" sleep0.3 "sendkey spc" sleep1.2 "screendump obj/rdm_f10b.ppm" sleep0.3 "sendkey spc" sleep1
  r=$(python3 -c "
from PIL import Image
def lit(f):
    a=Image.open(f).convert('L'); w,h=a.size; p=a.load(); bg=p[0,h-1]
    return sum(1 for y in range(h) for x in range(w) if p[x,y]!=bg)
print(lit('obj/rdm_f10a.ppm'), lit('obj/rdm_f10b.ppm'))")
  set -- $r
  if [ "$1" = 0 ] && [ "$2" -ge 30 ]; then echo "ok     Funktion 10h: Zeiger im Bereich aus, nach Funktion 1 wieder da ($2 Punkte)"
  else echo "FEHLER Funktion 10h: $r"; F=1; fi
  sleep 2; kill $QP 2>/dev/null; wait $QP 2>/dev/null
}
mess() {   # $1 Lauf, $2 Befehle, $3 Meldung vor den Bewegungen (leer: keine), danach QEMU-Zusatz; Bewegungen: 40 Schritte zu 2, Rad 3 Rasten
  local L=$1 b=$2 m=$3; shift 3; IMG=obj/rdm_$L.img; SER=obj/rdm_$L.txt; SOCK=/tmp/qmon_rdm_$L.sock
  nasm -f bin -o obj/ZMESS.COM test/dos/ZMESS.ASM || exit 1
  printf "@echo off\r\n$b\r\nA:\\\\FDAPM.COM POWEROFF\r\n" > obj/ae_rdmm.txt
  NUR="RD2.EXE" bash tools/mkdisk.sh $IMG obj/ae_rdmm.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  mcopy -o -i $IMG ${RDM:-out/RDMAUS.COM} ::/RDMAUS.COM; mcopy -o -i $IMG obj/ZMESS.COM ::/; rm -f $SER $SOCK; touch $SER
  timeout 60 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER "$@" \
    -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
  if [ -n "$m" ]; then
    for i in $(seq 200); do grep -aq "$m" $SER && break; sleep 0.2; done; sleep 0.4
    local a=(); for i in $(seq 40); do a+=("mouse_move 2 1" sleep0.02); done; QMON=$SOCK timeout 20 python3 test/qemu/qmon.py "${a[@]}" "mouse_move 0 0 -1" sleep0.1 "mouse_move 0 0 -1" sleep0.1 "mouse_move 0 0 -1" >/dev/null 2>&1
  fi
  wait $QP 2>/dev/null; tr -d '\r' < $SER | grep -a "^IF\|^BIOS\|^UM\|^COM[23]" > obj/rdm_${L}_aus.txt
}
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; sed 's/^/       /' $3; F=1; fi; }
bios() {
  mess bios 'A:\\ZMESS.COM T\r\nA:\\RDMAUS.COM\r\nA:\\ZMESS.COM B' "BIOS bereit"; local A=obj/rdm_bios_aus.txt
  set -- $(grep "BIOS n" $A | tr '=,' '  '); echo "       Punkte ueber das BIOS: $3, Interrupts offen am PIC: $5 $6, davon mit gesperrten Interrupts: $8"
  pr "bios: Interrupts nach INT 10h wie vorher" "grep -q '^IF 1' $A" $A
  pr "bios: Zeiger gezeichnet, Maus-Interrupt schon quittiert" "[ '${3:-0}' -gt 500 ] && [ $((${5:-99} & 0x1C | ${6:-99} & 0x10)) = 0 ]" $A
  pr "bios: Uhr und Tastatur kommen beim Zeichnen dran" "[ '${8:-9999}' -lt $((${3:-0} / 5)) ]" $A
}
umstecken() {
  mess umst 'A:\\RDMAUS.COM\r\nA:\\ZMESS.COM U' "UM bereit"; local A=obj/rdm_umst_aus.txt
  pr "umstecken: Rad wieder erkannt" "grep -q '^UM bereit rad=1' $A" $A
  pr "umstecken: Bewegung (80) und 3 Raststufen kommen an" "grep -q '^UM x=80 rad=3' $A" $A
}
ohnerad() {   # dieselbe Maus, aber der Treiber fragt so, dass sie sich ohne Rad meldet (Kennung 0): 3 Bytes je Paket
  local w=${WATCOM:-/opt/ow}/binl64; (cd obj && $w/wasm -q -0 -dOHNERAD=1 -fo=rdmaus0.obj ../src/drv/RDMAUS.ASM && PATH=$w:$PATH WATCOM=${WATCOM:-/opt/ow} wlink option quiet format dos com name RDMAUS0.COM file rdmaus0.obj) || { F=1; return; }
  RDM=obj/RDMAUS0.COM mess ohne 'A:\\RDMAUS.COM\r\nA:\\ZMESS.COM U' "UM bereit"; local A=obj/rdm_ohne_aus.txt
  pr "ohnerad: kein Rad gemeldet" "grep -q '^UM bereit rad=0' $A" $A
  pr "ohnerad: nach dem Umstecken kommt die Bewegung (80) an" "grep -q '^UM x=80 rad=0' $A" $A
}
suche() {
  mess suche 'A:\\ZMESS.COM T1\r\nA:\\ZMESS.COM S\r\nA:\\ZMESS.COM R\r\nA:\\RDMAUS.COM\r\nA:\\ZMESS.COM R' "" -serial null -chardev null,id=s3 -device isa-serial,index=2,chardev=s3
  local A=obj/rdm_suche_aus.txt
  pr "suche: COM2 wie vorher eingestellt" "grep '^COM2 0 27 [0-9]* 12' $A | uniq -c | grep -q ' 2 COM2'" $A
  pr "suche: benutzte COM3 unberuehrt" "[ \$(grep -c '^COM3 1 3 11 12' $A) = 2 ]" $A
}
case "$1" in bios|umstecken|ohnerad|suche) $1;; ps2) lauf ps2 "" "";; seriell) lauf seriell "/S2" "-serial msmouse";; grafik) grafik;;
  *) lauf ps2 "" ""; lauf seriell "/S2" "-serial msmouse"; grafik; bios; umstecken; ohnerad; suche;; esac
[ $F = 0 ] && echo "RDMAUS: alles ok"; exit $F
