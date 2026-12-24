#!/bin/bash
# Programme auf einer gegliederten Platte (24.12.2026, src/setup/ORDNER.H): C:\RD2 mit SYSTEM, TREIBER, PROG, DEMO, Aufruf immer ueber
# C:\RD2\NAME (Kern sucht in den Unterordnern). Hardwareverwaltung legt neue Treiber nach TREIBER und Module nach SYSTEM, Optionen
# stellt die Tastatur um (CONFIG.SYS mit echtem Pfad), Hilfe, 3D-Beispiel mit CWSDPMI. Laeufe zugleich.
cd "$(dirname "$0")/.."; F=0; W=obj/ordp; export QMON=/tmp/qmon_ordp.sock
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 - $W <<'P'
import sys, os, shutil, re
w = sys.argv[1]; shutil.rmtree(w, True); r = w + '/RD2'
t = open('src/setup/ORDNER.H').read(); n = ['', 'SYSTEM', 'TREIBER', 'PROG', 'DEMO']
def liste(k): b = t[t.index('od_%s[5]' % k):]; return [x.split() for x in re.findall(r'"([^"]*)"', b[b.index('{', b.index('=')):b.index('};')].split('/*')[0] + re.sub(r'/\*.*?\*/', '', b[b.index('{'):b.index('};')], flags=re.S))[-5:]]
nam, end = liste('t'), liste('e')
for d in n: os.makedirs(r + '/' + d)
for l in open('tools/budget.txt', encoding='latin-1'):
    p = l.split()
    if len(p) < 4 or p[0][0] in '#@' or p[3] not in 'SPNZ' or not os.path.exists('out/' + p[0]) or p[0].endswith(('.LIB', '.OBJ')): continue
    o = next((i for i in range(5) if p[0] in nam[i]), None)
    if o is None: o = next((i for i in range(1, 5) if '.' + p[0].split('.')[-1] in end[i]), 0)
    shutil.copy('out/' + p[0], r + '/' + n[o])
P
H=$(awk '$4=="H"{print $1}' tools/budget.txt)
bild() {   # $1 Lauf, $2 Zeilen
  mkdir -p $W/$1; printf '@echo off\r\n%s\r\nA:\\FDAPM.COM POWEROFF\r\n' "$2" > $W/$1/ae.txt
  FMT=1440 NUR="FREIMEM.EXE" bash tools/mkdisk.sh $W/$1/a.img $W/$1/ae.txt >/dev/null 2>&1 || echo "FEHLER mkdisk $1"
  mmd -i $W/$1/a.img ::/TREIBER; for f in $H; do [ -f out/$f ] && mcopy -o -i $W/$1/a.img out/$f ::/TREIBER/; done
  bash tools/mkhd.sh $W/$1/hd.img >/dev/null; printf '[System]\r\nGrafik=%s\r\nTastatur=PC10\r\n' "${3:-VGA}" > $W/$1/ini
  mcopy -s -i $W/$1/hd.img@@32256 $W/RD2 ::/; mcopy -i $W/$1/hd.img@@32256 $W/$1/ini ::/RD2/RD2.INI; mmd -i $W/$1/hd.img@@32256 ::/T1
  printf 'SHELL=C:\\RD2\\RD2.EXE /P C:\\RD2\\SHELL.EXE\r\nINSTALL=C:\\RD2\\SYSTEM\\RDKEYB.COM DE\r\n' > $W/$1/cs; mcopy -i $W/$1/hd.img@@32256 $W/$1/cs ::/T1/CONFIG.SYS; }
R='C:\RD2\RD2.EXE /NOMAUS C:\RD2'; Z=$'\r\n'
bild hw "$R\\HWVERW.EXE T$Z$R\\HWVERW.EXE ISB.DRV$Z$R\\HWVERW.EXE IBOCHS.DRV$Z$R\\HWVERW.EXE EADLIB.DRV$Z$R\\HWVERW.EXE ESB.DRV"
bild hw2 "$R\\HWVERW.EXE EADLIB.DRV$Z$R\\RDSHELL.EXE T C:\\T1\\BEF.TXT"
mcopy -i $W/hw2/hd.img@@32256 out/ADLIB.DRV out/TREIBER.LST ::/RD2/TREIBER/; printf 'C:\\RD2\\RDKEYB.COM US\r\n' > $W/hw2/bef; mcopy -i $W/hw2/hd.img@@32256 $W/hw2/bef ::/T1/BEF.TXT
bild opt "C:\\RD2\\SYSTEM\\RDKEYB.COM DE$Z$R\\OPTIONEN.EXE T3 C:\\T1\\"
bild d3 "C:\\RD2\\SYSTEM\\CWSDPMI.EXE -p$Z$R\\WUERFEL.EXE T$Z$R\\HILFE.EXE T RD2.HLP" VGA16
qemu() { timeout 100 qemu-system-i386 -display none -no-reboot -drive file=$W/$1/a.img,format=raw,if=floppy,index=0 -drive file=$W/$1/hd.img,format=raw,if=ide,index=0 -boot a -serial file:$W/$1/com1 "${@:2}" >/dev/null 2>&1; }
rm -f $QMON
qemu hw -m 4 -vga std -audiodev none,id=a0 -device sb16,audiodev=a0 & P1=$!
qemu hw2 -m 4 -monitor unix:$QMON.4,server,nowait & P4=$!
qemu opt -m 4 -monitor unix:$QMON,server,nowait & P2=$!
qemu d3 -m 16 -cpu pentium -monitor unix:$QMON.3,server,nowait & P3=$!
wart() { for i in $(seq 80); do grep -qa "$2" $W/$1/com1 2>/dev/null && return 0; sleep 1; done; return 1; }
wart opt "OPTIONEN: bereit"; sleep 2; python3 test/qemu/qmon.py "sendkey ret" >/dev/null 2>&1
quit() { python3 -c "
import socket; s = socket.socket(socket.AF_UNIX); s.connect('$QMON.$1'); s.recv(999); s.send(b'quit\n')"; }
wart d3 "HILFE: bereit"; sleep 1; quit 3; wart hw2 "RDSHELL: RunDos"; quit 4
wait $P1 $P2 $P3 $P4; for l in hw hw2 opt d3; do tr -d '\r' < $W/$l/com1 > $W/$l/aus; done
da() { mdir -b -i $W/$1/hd.img@@32256 "::/RD2/$2" >/dev/null 2>&1; }
ok "HWVERW: Treiber im Unterordner als installiert erkannt" "grep -qa 'VGA16.DRV s=0 i=1' $W/hw/aus"
ok "HWVERW: SB.DRV und BOCHS.DRV nach TREIBER, RDFB.MOD nach SYSTEM" "da hw TREIBER/SB.DRV && da hw TREIBER/BOCHS.DRV && da hw SYSTEM/RDFB.MOD"
ok "HWVERW: nichts davon direkt in RD2" "! da hw SB.DRV && ! da hw BOCHS.DRV && ! da hw RDFB.MOD"
ok "HWVERW: neuer Treiber laeuft" "grep -qa 'BOCHS.DRV 0x' $W/hw/aus"
ok "HWVERW: gewaehlter SB bleibt" "grep -qa 'entfernt 14' $W/hw/aus"
ok "HWVERW: Entfernen laesst die Treiberquelle (TREIBER.LST daneben) in Ruhe" "da hw2 TREIBER/ADLIB.DRV && grep -qa 'entfernt' $W/hw2/aus"
ok "DOS-Fenster findet C:\\RD2\\RDKEYB.COM in SYSTEM" "grep -qai 'RunDos C:.RD2.SYSTEM.RDKEYB.COM US' $W/hw2/aus"
mtype -i $W/opt/hd.img@@32256 ::/T1/CONFIG.SYS | tr -d '\r' > $W/opt/cs.neu
ok "Optionen: RDKEYB-Zeile mit echtem Pfad" "grep -q '^INSTALL=C:.RD2.SYSTEM.RDKEYB.COM C:.RD2.SYSTEM.PC10.KBD$' $W/opt/cs.neu"
ok "3D-Beispiel aus DEMO findet Kern und Treiber" "grep -qa '^Software$' $W/d3/aus && grep -qa 'RD32: Ende 0x00000000' $W/d3/aus"
ok "Hilfe findet RD2.HLP" "grep -qa 'HILFE: bereit' $W/d3/aus && ! grep -qa 'Datei fehlt' $W/d3/aus"
[ $F = 0 ] && echo "Programme mit Unterordnern: alles ok"; exit $F
