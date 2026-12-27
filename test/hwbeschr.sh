#!/bin/bash
# H3 (docs/HARDWARE.md, 21.12.2026): Hardwarebeschreibung (HWBESCHR, ModProc 2) der Treiber und ihre Pruefung.
# Lauf A: QEMU std-VGA mit Sound Blaster 16 und AdLib, ohne BLASTER=. Lauf B: dasselbe mit BLASTER=A220 I5 D1 H5.
# Lauf C: Cirrus-Karte ohne Klang: Bochs VBE, AdLib und SB duerfen nichts finden. HWTEST.EXE schreibt alles auf COM1.
cd "$(dirname "$0")/.."
IMG=obj/hwb.img; F=0
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
L="VGA16.DRV EGA.DRV EGA4.DRV VGA4.DRV EGA200.DRV EGA320.DRV SVGA16.DRV EGAM.DRV CGA4.DRV MCGA.DRV VESA.DRV VESA800.DRV VESA1024.DRV BOCHS.DRV ADLIB.DRV SB.DRV COVOX.DRV EPSON9.DRV ESCP24.DRV PCL.DRV RDFB.MOD CGA.DRV"
lauf() {   # $1 Name, $2 Zeile vor RD2 (set BLASTER=...), $3 QEMU-Geraete
  printf '@echo off\r\n%s\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\HWTEST.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' "$2" > obj/ae_hwb.txt
  FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_hwb.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  for d in $L; do mcopy -o -i $IMG out/$d ::/RD2/; done
  printf '[System]\r\nGrafik=VGA\r\n' > obj/hwb_ini.txt; mcopy -o -i $IMG obj/hwb_ini.txt ::/RD2/RD2.INI
  rm -f obj/hwb_$1.txt
  timeout 200 qemu-system-i386 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -audiodev none,id=a0 -machine pcspk-audiodev=a0 $3 -serial file:obj/hwb_$1.txt >/dev/null 2>&1 & local q=$!
  for i in $(seq 100); do kill -0 $q 2>/dev/null || break; grep -aq 'Speicher vollstaendig zurueck' obj/hwb_$1.txt 2>/dev/null && { sleep 1; kill $q 2>/dev/null; break; }; sleep 1; done; wait $q 2>/dev/null   # der ISA-Rechner schaltet sich nicht selbst aus
  tr -d '\r' < obj/hwb_$1.txt | grep -a "^HWTEST" > obj/hwb_$1_aus.txt
}
lauf A "rem" "-vga std -device sb16,audiodev=a0 -device adlib,audiodev=a0"
lauf B "set BLASTER=A220 I5 D1 H5" "-vga std -device sb16,audiodev=a0 -device adlib,audiodev=a0"
lauf C "rem" "-vga cirrus"
lauf D "rem" "-machine isapc -vga std"   # Bochs-Register da, aber kein PCI: die Suche darf 1CEh/1CFh nicht anfassen
g() { grep -q -- "$2" obj/hwb_$1_aus.txt; }
pr "A: Ende erreicht" "g A 'HWTEST: Ende'"
for d in VGA16:Grafik=VGA16 EGA:Grafik=EGA EGA4:Grafik=EGA4 VGA4:Grafik=VGA4 EGA200:Grafik=EGA200 EGA320:Grafik=EGA320 SVGA16:Grafik=SVGA16 EGAM:Grafik=EGAM CGA4:Grafik=CGA4 MCGA:Grafik=MCGA VESA:Grafik=VESA VESA800:Grafik=VESA800 VESA1024:Grafik=VESA1024 BOCHS:Karte=BOCHS.DRV; do
  f=${d%%:*}.DRV
  pr "A: $f beschreibt sich (System/${d#*:}) und findet seine Karte" "g A '$f sig=RDHW b=1 e=1 .* System/${d#*:} ' && g A '$f pruefe=0 '"
done
pr "A: VGA16 und EGA sind Grundtreiber, BOCHS und VESA mit 256 Farben nur ab 386" "g A 'VGA16.DRV .* f=1 ' && g A 'EGA.DRV .* f=1 ' && g A 'BOCHS.DRV .* f=2 ' && g A 'VESA.DRV .* f=2 ' && g A 'VESA800.DRV .* f=2 ' && g A 'VESA1024.DRV .* f=2 ' && g A 'SVGA16.DRV .* f=0 ' && g A 'MCGA.DRV .* f=0 '"
pr "A: BOCHS meldet die Karte" "g A 'BOCHS.DRV pruefe=0 text=Bochs VBE'"
pr "A: AdLib gefunden" "g A 'ADLIB.DRV sig=RDHW b=2 e=1 .* System/Sound=ADLIB ' && g A 'ADLIB.DRV pruefe=0 '"
pr "A: SB ohne BLASTER an 220h (A220 I5 D1)" "g A 'SB.DRV sig=RDHW b=2 e=1 .* System/Sound=SB ' && g A 'SB.DRV pruefe=0 text=A220 I5 D1\$'"
pr "B: SB mit BLASTER=A220 I5 D1 H5" "g B 'SB.DRV pruefe=0 text=A220 I5 D1 H5\$'"
pr "A: Covox und Drucker nur von Hand" "g A 'COVOX.DRV .* b=2 e=3 ' && g A 'COVOX.DRV pruefe=keine' && g A 'EPSON9.DRV .* b=3 e=3 .* Drucker/Treiber=EPSON9 ' && g A 'ESCP24.DRV .* Drucker/Treiber=ESCP24 ' && g A 'PCL.DRV .* Drucker/Treiber=PCL '"
pr "A: RDFB und CGA ohne HWBESCHR" "g A 'RDFB.MOD ohne HWBESCHR' && g A 'CGA.DRV ohne HWBESCHR'"
pr "C: Ende erreicht" "g C 'HWTEST: Ende'"
pr "C: ohne Bochs-Karte, AdLib und SB nichts gefunden" "g C 'BOCHS.DRV pruefe=3 ' && g C 'ADLIB.DRV pruefe=3 ' && g C 'SB.DRV pruefe=3 '"
pr "D: ISA-Rechner: BOCHS.DRV sucht nicht an fremden Ports" "g D 'HWTEST: Ende' && g D 'BOCHS.DRV pruefe=3 ' && g D 'VESA.DRV pruefe=0 '"
pr "Speicher vollstaendig zurueck (4 Laeufe)" "[ \"\$(cat obj/hwb_A.txt obj/hwb_B.txt obj/hwb_C.txt obj/hwb_D.txt | tr -d '\r' | grep -ac 'Speicher vollstaendig zurueck')\" = 4 ]"
[ $F = 0 ] && echo "hwbeschr: alle ok"; exit $F
