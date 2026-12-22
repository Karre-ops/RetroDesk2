#!/bin/bash
# H4 (docs/HARDWARE.md, 21.12.2026): Hardwareverwaltung HWVERW.EXE mit RDHW.MOD im Testbetrieb (Befehlszeile).
# Startdiskette: im RD2-Ordner nur System- und Programmdateien, alle Treiber der Treiberdiskette in A:\TREIBER mit
# TREIBER.LST. Lauf A (std-VGA, SB16, AdLib): erkennen, SB installieren, Bochs-Karte installieren, Modi zeigen, Modus
# 640x480x16 setzen, gewaehlten SB nicht entfernen, nicht installierten AdLib "entfernen", fehlende Quelle.
# Lauf B (Cirrus, ohne Klang): SB und Bochs nicht gefunden. Danach RD2.INI und Dateien auf der Diskette pruefen.
cd "$(dirname "$0")/.."
IMG=obj/hwv.img; F=0
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
H=$(awk '$4=="H"{print $1}' tools/budget.txt)
disk() {   # $1 AUTOEXEC-Zeilen
  printf '@echo off\r\n%s\r\nA:\\FDAPM.COM POWEROFF\r\n' "$1" > obj/ae_hwv.txt
  FMT=1440 bash tools/mkdisk.sh $IMG obj/ae_hwv.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
  for f in $H; do mdel -i $IMG ::/RD2/$f 2>/dev/null; done
  for f in RDHW.MOD VGA16.DRV EGA.DRV; do mcopy -o -i $IMG out/$f ::/RD2/; done
  mmd -i $IMG ::/TREIBER; for f in $H; do [ -f out/$f ] && mcopy -o -i $IMG out/$f ::/TREIBER/; done
  printf '[System]\r\nGrafik=VGA\r\nProfil=AUTO\r\n' > obj/hwv_ini.txt; mcopy -o -i $IMG obj/hwv_ini.txt ::/RD2/RD2.INI
}
lauf() {   # $1 Name, $2 QEMU-Geraete
  rm -f obj/hwv_$1.txt
  timeout 300 qemu-system-i386 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
    -audiodev none,id=a0 -machine pcspk-audiodev=a0 $2 -serial file:obj/hwv_$1.txt >/dev/null 2>&1
  tr -d '\r' < obj/hwv_$1.txt | grep -a "^HWVERW" > obj/hwv_$1_aus.txt
}
R='A:\RD2\RD2.EXE /NOMAUS A:\RD2\HWVERW.EXE'
N=$'\r\n'
disk "$R T$N$R ISB.DRV$N$R IBOCHS.DRV$N$R MBOCHS.DRV$N$R SBOCHS.DRV 640x480x16$N$R ESB.DRV$N$R EADLIB.DRV$N$R T QA:\\NIX"
lauf A "-vga std -device sb16,audiodev=a0 -device adlib,audiodev=a0"
mtype -i $IMG ::/RD2/RD2.INI 2>/dev/null | tr -d '\r' > obj/hwv_ini_A.txt
mdir -b -i $IMG ::/RD2 2>/dev/null | tr a-z A-Z > obj/hwv_dir_A.txt
g() { grep -q -- "$2" obj/hwv_$1_aus.txt; }
pr "A: VGA16 gefunden und installiert (Grundtreiber)" "g A 'VGA16.DRV s=0 i=1 '"
pr "A: VESA und Bochs gefunden, nicht installiert" "g A 'VESA.DRV s=0 i=0 ' && g A 'BOCHS.DRV s=0 i=0 text=Bochs VBE'"
pr "A: SB gefunden (A220 I5 D1), AdLib gefunden" "g A 'SB.DRV s=0 i=0 text=A220 I5 D1' && g A 'ADLIB.DRV s=0 i=0 '"
pr "A: Covox und Drucker nicht geprueft (von Hand)" "g A 'COVOX.DRV s=2 ' && g A 'EPSON9.DRV s=2 ' && g A 'PCL.DRV s=2 '"
pr "A: SB installiert" "[ \"\$(grep -c 'installiert 0' obj/hwv_A_aus.txt)\" = 2 ]"
pr "A: Bochs installiert, RD2 wuerde neu starten" "g A 'HWVERW: Neustart'"
pr "A: Modi des Kartentreibers (640x480x16 dabei)" "g A 'Modus da 640x480x16' && g A 'Modus da 1024x768x32'"
pr "A: Modus 640x480x16 gesetzt" "g A 'HWVERW: Modus 640x480x16'"
pr "A: gewaehlter SB bleibt (RD_ERR_BUSY)" "g A 'entfernt 14'"
pr "A: nicht installierter AdLib: nichts zu tun" "g A 'entfernt 0'"
pr "A: fehlende Quelle gemeldet" "g A 'HWVERW: keine Liste'"
pr "A: RD2.INI Sound=SB, SB=A220 I5 D1" "grep -q '^Sound=SB$' obj/hwv_ini_A.txt && grep -q '^SB=A220 I5 D1$' obj/hwv_ini_A.txt"
pr "A: RD2.INI Grafik=KARTE, Karte=BOCHS.DRV, Modus=640x480x16, Profil=KOMFORT" "grep -q '^Grafik=KARTE$' obj/hwv_ini_A.txt && grep -q '^Karte=BOCHS.DRV$' obj/hwv_ini_A.txt && grep -q '^Modus=640x480x16$' obj/hwv_ini_A.txt && grep -q '^Profil=KOMFORT$' obj/hwv_ini_A.txt"
pr "A: alte Grafik gemerkt (GrafikAlt=VGA, ProfilAlt=AUTO)" "grep -q '^GrafikAlt=VGA$' obj/hwv_ini_A.txt && grep -q '^ProfilAlt=AUTO$' obj/hwv_ini_A.txt"
pr "A: Quelle gemerkt ([Hardware] Quelle=A:\\TREIBER)" "grep -q '^Quelle=A:.TREIBER$' obj/hwv_ini_A.txt"
pr "A: SB.DRV, BOCHS.DRV und RDFB.MOD im RD2-Ordner, AdLib nicht" "grep -q 'SB.DRV' obj/hwv_dir_A.txt && grep -q 'BOCHS.DRV' obj/hwv_dir_A.txt && grep -q 'RDFB.MOD' obj/hwv_dir_A.txt && ! grep -q 'ADLIB.DRV' obj/hwv_dir_A.txt"
pr "A: nach dem Wechsel laeuft RD2 ueber den Kartentreiber" "tr -d '\r' < obj/hwv_A.txt | grep -aq 'BOCHS.DRV 0x'"
pr "A: Grundtreiber: CGA und Lautsprecher da, VGA s/w gewaehlt, Hercules nicht da" "g A 'CGA.DRV s=0 i=1 ' && g A 'SPEAKER.DRV s=0 i=3 ' && g A 'VGAM.DRV s=0 i=3 ' && g A 'HGC.DRV s=1 i=1 '"
disk "$R T$N$R IVGAM.DRV$N$R ISPEAKER.DRV$N$R EHGC.DRV$N$R TX QA:\\NIX"
lauf B "-vga cirrus"
pr "B: VGA16 und VESA auch auf der Cirrus-Karte gefunden" "g B 'VGA16.DRV s=0 ' && g B 'VESA.DRV s=0 '"
pr "S3V.DRV ebenso nicht" "g A 'S3V.DRV s=1 ' && grep -q 'S3V.DRV s=1 ' obj/hwv_B_aus.txt"
pr "S3.DRV findet weder auf std-VGA noch auf Cirrus eine Karte" "g A 'S3.DRV s=1 ' && grep -q 'S3.DRV s=1 ' obj/hwv_B_aus.txt"
pr "B: ohne Klang und Bochs-Karte nichts davon gefunden" "g B 'SB.DRV s=1 ' && g B 'ADLIB.DRV s=1 ' && g B 'BOCHS.DRV s=1 '"
pr "Speicher vollstaendig zurueck (A 8 Laeufe, B 5)" "[ \"\$(tr -d '\r' < obj/hwv_A.txt | grep -ac 'Speicher vollstaendig zurueck')\" = 8 ] && [ \"\$(tr -d '\r' < obj/hwv_B.txt | grep -ac 'Speicher vollstaendig zurueck')\" = 5 ]"
pr "B: Grundtreiber waehlen (VGA s/w, Lautsprecher), entfernen geht nicht" "[ \"\$(grep -c 'installiert 0' obj/hwv_B_aus.txt)\" = 2 ] && g B 'entfernt 14' && mtype -i \$IMG ::/RD2/RD2.INI | tr -d '\r' | grep -q '^Sound=SPEAKER\$'"
[ $F = 0 ] && echo "hwverw: alle ok"; exit $F
