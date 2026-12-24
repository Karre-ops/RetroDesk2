#!/bin/bash
# Geraete finden und zuordnen (docs/HARDWARE.md, Treiberschnittstelle, 24.12.2026): RDGERAT.MOD ueber HWVERW.EXE (G, R, I).
# A PCI-Rechner: Bochs-Karte (Treiber da), NE2000 und RTL8139 (keiner), ein Geraet hinter einer PCI-Bruecke, Bericht, dazu ein
#   beschaedigter SB.DRV: wird abgelehnt, der alte bleibt. B ISA-Rechner ohne PCI. C alte Liste ohne Anhang: installieren geht
#   ungeprueft. D beschaedigte Liste: gemeldet, nichts wird installiert. Alle vier laufen gleichzeitig.
cd "$(dirname "$0")/.."
F=0; H=$(awk '$4=="H"{print $1}' tools/budget.txt); N=$'\r\n'; R='A:\RD2\RD2.EXE /NOMAUS A:\RD2\HWVERW.EXE'
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
disk() {   # $1 Lauf, $2 AUTOEXEC-Zeilen; TREIBER.LST und SB.DRV aus obj/ger_$1/
  local I=obj/ger_$1.img; printf '@echo off\r\n%s\r\nA:\\FDAPM.COM POWEROFF\r\n' "$2" > obj/ae_ger_$1.txt
  FMT=1440 bash tools/mkdisk.sh $I obj/ae_ger_$1.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  for f in $H; do mdel -i $I ::/RD2/$f 2>/dev/null; done
  mcopy -o -i $I out/RDHW.MOD out/RDGERAT.MOD out/VGA16.DRV out/EGA.DRV ::/RD2/
  mmd -i $I ::/TREIBER; for f in $H; do [ -f out/$f ] && mcopy -o -i $I out/$f ::/TREIBER/; done
  [ -d obj/ger_$1 ] && mcopy -o -i $I obj/ger_$1/* ::/TREIBER/
  printf '[System]\r\nGrafik=VGA\r\n' > obj/ger_ini.txt; mcopy -o -i $I obj/ger_ini.txt ::/RD2/RD2.INI
}
lauf() {   # $1 Lauf, dann QEMU-Geraete
  local L=$1; shift
  rm -f obj/ger_$L.txt; timeout 100 qemu-system-i386 -m 4 -display none -no-reboot -drive file=obj/ger_$L.img,format=raw,if=floppy,index=0 -boot a \
    "$@" -serial file:obj/ger_$L.txt >/dev/null 2>&1 & local q=$!
  [ $L = B ] && { for i in $(seq 90); do [ "$(grep -ac 'Speicher vollstaendig zurueck' obj/ger_B.txt 2>/dev/null)" = 2 ] && break; sleep 1; done; sleep 2; kill $q 2>/dev/null; }   # isapc schaltet sich nicht selbst ab
  wait $q 2>/dev/null
  tr -d '\r' < obj/ger_$L.txt | grep -a "^HWVERW" > obj/ger_${L}_aus.txt
}
g() { grep -q -- "$2" obj/ger_$1_aus.txt; }
mkdir -p obj/ger_A obj/ger_C obj/ger_D
python3 - <<'P'
import struct
s = bytearray(open('out/SB.DRV', 'rb').read()); s[len(s) // 2] ^= 1; open('obj/ger_A/SB.DRV', 'wb').write(s)
l = open('out/TREIBER.LST', 'rb').read(); n = 10 + 101 * struct.unpack('<H', l[6:8])[0]
open('obj/ger_C/TREIBER.LST', 'wb').write(l[:n])
b = bytearray(l); b[n + 40] ^= 4; open('obj/ger_D/TREIBER.LST', 'wb').write(b)
P
disk A "$R G$N$R RA:\\GER.TXT$N$R ISB.DRV$N$R IADLIB.DRV$N$R INE2000.DRV$N$R ENE2000.DRV$N"; printf 'alter Treiber' > obj/ger_alt.txt; mcopy -o -i obj/ger_A.img obj/ger_alt.txt ::/RD2/SB.DRV
disk B "$R G$N$R RA:\\GER.TXT"; disk C "$R G$N$R ISB.DRV"; disk D "$R G$N$R ISB.DRV"
lauf A -vga std -device ne2k_pci,addr=5 -device rtl8139,addr=6 -device pci-bridge,chassis_nr=1,id=br,addr=7 -device e1000,bus=br,addr=2 &
lauf B -machine isapc -vga std & lauf C -vga std & wait %2 %3; lauf D -vga std; wait
tab() { mtype -i obj/ger_$1.img ::/GER.TXT 2>/dev/null | tr -d '\r' > obj/ger_$1_ber.txt; }; tab A; tab B
pr "A: Liste in Ordnung" "g A 'HWVERW: Liste 0'"
pr "A: Bochs-Karte: BOCHS.DRV, genauer Chip" "g A 'PCI 1234:1111 k=0300 s=1 r=4 BOCHS.DRV'"
pr "A: NE2000 PCI gefunden, NE2000.DRV oder kein Treiber" "g A 'PCI 10EC:8029 k=0200 s=[01] '"
pr "A: RTL8139: kein Treiber" "g A 'PCI 10EC:8139 k=0200 s=0 r=0'"
pr "A: Geraet hinter der PCI-Bruecke gefunden" "g A 'PCI 8086:100E k=0200 s=0' && grep -q 'Ort=01:02.0 Kennung=8086:100E' obj/ger_A_ber.txt"
pr "A: Funktionen 0, 1 und 3 des PIIX3, Bruecken und Laufwerke brauchen keinen Treiber" "g A 'PCI 8086:7000 k=0601 s=3' && g A 'PCI 8086:7010 k=0101 s=3' && g A 'PCI 8086:7113 k=0680 s=3'"
pr "A: Bericht: Kopf, Karte mit EA und IRQ, Treiber mit Stand" "grep -q '^RetroDesk 2 Geraetebericht 1$' obj/ger_A_ber.txt && grep -q '^RD2=2.6 CPU=586 DOS=.* PCI=ja PNP=nein Liste=ok$' obj/ger_A_ber.txt && grep -A1 'Kennung=10EC:8139' obj/ger_A_ber.txt | grep -qE '^EA=[0-9A-F]{4} IRQ=[0-9]+$' && grep -q '^Treiber=BOCHS.DRV Stufe=4 Version=1.0 Stand=Emulator$' obj/ger_A_ber.txt && grep -q '^Treiber=KEINER$' obj/ger_A_ber.txt"
pr "A: beschaedigter SB.DRV abgelehnt (RD_ERR_FORMAT)" "g A 'installiert 9'"
pr "A: der alte SB.DRV bleibt, kein Rest auf der Platte, Klang nicht umgestellt" "[ \"\$(mtype -i obj/ger_A.img ::/RD2/SB.DRV)\" = 'alter Treiber' ] && ! mdir -b -i obj/ger_A.img ::/RD2 | grep -q '\\\$\\\$\\\$' && ! mtype -i obj/ger_A.img ::/RD2/RD2.INI | grep -q '^Sound=SB'"
pr "A: guter Treiber installiert, gleich der Quelle" "g A 'installiert 0' && mtype -i obj/ger_A.img ::/RD2/ADLIB.DRV | cmp -s - out/ADLIB.DRV"
pr "A: Netztreiber installiert und wieder entfernt: Datei weg, Adapter leer (Paketreiber geht wieder)" "[ \$(grep -c 'installiert 0' obj/ger_A_aus.txt) = 2 ] && g A 'entfernt 0' && ! mdir -b -i obj/ger_A.img ::/RD2/NE2000.DRV >/dev/null 2>&1 && mtype -i obj/ger_A.img ::/RD2/RD2.INI | tr -d '\r' | grep -qx 'Adapter='"
pr "B: ISA-Rechner: kein PCI, kein Absturz" "! g B 'HWVERW: PCI' && grep -q 'PCI=nein' obj/ger_B_ber.txt"
pr "C: alte Liste: keine Zuordnung, Grafikkarte laeuft mit VGA, Installieren geht" "g C 'HWVERW: Liste 8' && g C 'PCI 1234:1111 k=0300 s=2' && g C 'installiert 0' && mtype -i obj/ger_C.img ::/RD2/SB.DRV | cmp -s - out/SB.DRV"
pr "D: beschaedigte Liste gemeldet, nichts installiert" "g D 'HWVERW: Liste 9' && g D 'installiert 9' && ! mdir -b -i obj/ger_D.img ::/RD2/SB.DRV >/dev/null 2>&1"
for l in A:6 B:2 C:2 D:2; do pr "${l%:*}: Speicher zurueck" "[ \$(tr -d '\r' < obj/ger_${l%:*}.txt | grep -ac 'Speicher vollstaendig zurueck') = ${l#*:} ]"; done
[ $F = 0 ] && echo "geraete: alle ok"; exit $F
