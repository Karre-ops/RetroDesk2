#!/bin/bash
# Dateimanager RDDATEI.EXE, Stufe 2: Dateiaktionen ueber Tasten und Menue, Rechner mit 512 KB, VGA, QEMU mit test/ftpserver.py.
# Laufwerk: F7, F2, Strg+C/X/V mit Ordnern, Entf. Server: laden, senden, verschieben, Ersetzen-Frage, umbenennen, loeschen, Esc.
# Geprueft werden Protokoll (COM1), Inhalt der Diskette und des Servers danach.
# B: Festplatte mit Schreibtisch: Ordner in den Muell und zurueck (PAPIERK.EXE), alle drei Programme lesen von selbst neu,
#    Fortschrittsfenster mit Knopf Abbruch (gebremste Platte). Ohne Argument beide Laeufe, sonst "A" oder "B".
cd "$(dirname "$0")/.."
LAEUFE=${*:-A B}; export PATH="$PATH:/usr/sbin"; D=obj/dkop; IMG=obj/dkop.img; SER=obj/dkop_com1.txt; SOCK=/tmp/qmon_dkop.sock; F=0; S=$D/ftp
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
zahl() { tr -d '\r' < $SER | grep -c -- "$1" || true; }
waitn() { for i in $(seq 150); do [ "$(zahl "$1")" -ge "$2" ] && { sleep 0.5; return 0; }; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; Q "screendump obj/dkop_haengt.ppm"; kill $QP; return 1; }
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
t() { local a=(); for k in "$@"; do a+=("sendkey $k" sleep0.35); done; Q "${a[@]}"; }
nach() { local n=$(($(zahl "$1") + 1)); shift_=$1; shift; t "$@"; waitn "$shift_" $n; }   # nach MUSTER TASTEN...: Tasten, dann auf eine neue Zeile warten
if [[ " $LAEUFE " == *" A "* ]]; then
rm -rf $D obj/dkop_*.ppm; mkdir -p $D/Q/BILDER/TIEF $D/ZIEL $S/ordner/unter $S/pub $S/rest $S/langsam
python3 - $D <<'PY'
import os, sys, random
d = sys.argv[1]; r = random.Random(3)
def w(n, g): open(f'{d}/{n}', 'wb').write(bytes(r.randrange(256) for _ in range(g)))
w('Q/ALT.TXT', 300); w('Q/GROSS.DAT', 60000); w('Q/WEG.TXT', 10); w('Q/LEER.TXT', 0); w('Q/BILDER/EINS.BMP', 5000); w('Q/BILDER/TIEF/ZWEI.TXT', 4096)
w('ftp/ordner/a.txt', 12345); w('ftp/ordner/unter/b.txt', 1); w('ftp/ordner/unter/leer.txt', 0)
w('ftp/pub/ein sehr langer Name.txt', 700); w('ftp/pub/ein sehr lange Datei zwei.txt', 800); w('ftp/langsam/langsam.bin', 90000)
open(f'{d}/RD2.INI', 'wb').write(b'[Netz]\r\nDHCP=1\r\n[FTP]\r\nServer=10.0.2.2\r\nPort=2123\r\nBenutzer=retro\r\nKennwort=geheim\r\n')
PY
cp -r $S $D/ftp0
printf '@echo off\nrem RDTCP.MOD DATFTP.MOD RDKOPIE.MOD\nA:\\KB512.COM\nA:\\NE2000.COM 0x60 3 0x300\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\RDDATEI.EXE T A:\\Q\\\nA:\\FDAPM.COM POWEROFF\n' > $D/ae.txt
FMT=1440 bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null || exit 1
mcopy -m -s -i $IMG $D/Q $D/ZIEL ::/; mcopy -o -i $IMG $D/RD2.INI ::/RD2/RD2.INI; mcopy -o -i $IMG test/qemu/pkt/NE2000.COM ::/
nasm -f bin -o obj/KB512.COM test/m512/KB512.ASM && mcopy -o -i $IMG obj/KB512.COM ::/
python3 test/ftpserver.py $S 2123 > obj/dkop_host.txt 2>&1 & HP=$!
rm -f $SER $SOCK; touch $SER
timeout 400 qemu-system-i386 -m 1 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait \
  -netdev user,id=n0 -device ne2k_isa,iobase=0x300,irq=3,netdev=n0 >/dev/null 2>&1 & QP=$!
E="DATEI: Eintraege"; K="KOPIE: "; A="DATEI: Auftrag fertig"
lauf() {
  waitn "DATEI: bereit" 1 || return 1; sleep 1
  nach "$E" f7 n e u ret || return 1                                  # Ordner NEU, Cursor steht darauf
  nach "$E" f2 end backspace m ret || return 1                        # -> NEM
  t ctrl-a ctrl-c; nach "$E" backspace || return 1; nach "$E" z ret || return 1
  nach "$E" ctrl-v || return 1; Q "screendump obj/dkop_1.ppm"          # alles nach ZIEL
  t w delete; Q "screendump obj/dkop_2.ppm"; nach "$E" ret || return 1 # WEG.TXT (Diskette: endgueltig)
  t n ctrl-x; nach "$E" b ret || return 1; nach "$E" ctrl-v || return 1 # NEM nach BILDER verschieben
  nach "$E" backspace || return 1
  nach "DATEI: Ordner /$" alt-n v || return 1
  t o ctrl-c; nach "DATEI: Ordner A:" alt-left || return 1; nach "$E" ctrl-v || return 1     # Ordner vom Server laden
  nach "DATEI: Ordner /$" alt-right || return 1; nach "DATEI: Ordner /pub" p ret || return 1
  t ctrl-a ctrl-x; nach "DATEI: Ordner /$" alt-left || return 1; nach "DATEI: Ordner A:" alt-left || return 1
  nach "$E" ctrl-v || return 1; Q "screendump obj/dkop_3.ppm"          # zwei lange Namen verschieben, beide gekuerzt
  t ctrl-a ctrl-c; nach "DATEI: Ordner /$" alt-right || return 1; nach "DATEI: Ordner /rest" r ret || return 1
  nach "$E" ctrl-v || return 1; nach "DATEI: Frage" ctrl-v || return 1; Q "screendump obj/dkop_4.ppm"; nach "$E" alt-a || return 1   # senden, noch einmal mit "Alle"
  nach "$E" g f2 end backspace x ret || return 1; nach "$E" f7 d i r ret || return 1        # GROSS.DAT -> GROSS.DAx, Ordner dir
  t g ctrl-x; nach "DATEI: Ordner /rest/dir" d ret || return 1; nach "$E" ctrl-v || return 1 # auf dem Server verschieben
  nach "DATEI: Ordner /rest$" backspace || return 1; t b delete; Q "screendump obj/dkop_5.ppm"; nach "$E" ret || return 1   # BILDER samt Inhalt loeschen
  nach "DATEI: Ordner /$" backspace || return 1; nach "DATEI: Ordner /langsam" l ret || return 1
  t l ctrl-c; nach "DATEI: Ordner /$" backspace || return 1; nach "DATEI: Ordner A:" alt-n t || return 1
  nach "DATEI: Ordner /$" alt-n v || return 1; nach "DATEI: Ordner A:" alt-left || return 1
  t ctrl-v; sleep 2.5; Q "screendump obj/dkop_6.ppm"; nach "$A" esc || return 1; Q "screendump obj/dkop_7.ppm"      # Laden abbrechen
  t alt-x
}
lauf; wait $QP; kill $HP 2>/dev/null; wait $HP 2>/dev/null
mkdir -p $D/da; mcopy -s -n -i $IMG ::/Q ::/ZIEL $D/da/ 2>/dev/null; Z=$D/da/ZIEL
gl() { cmp -s "$1" "$2"; }
ok "bis zum Ende, Speicher vollstaendig zurueck" "[ $(zahl 'DATEI: Ende') = 1 ] && [ $(zahl 'Speicher vollstaendig zurueck') = 1 ]"
ok "neuer Ordner, umbenannt, Quelle unveraendert" "[ -d $D/da/Q/NEM ] && [ ! -e $D/da/Q/NEU ] && gl $D/Q/GROSS.DAT $D/da/Q/GROSS.DAT && gl $D/Q/WEG.TXT $D/da/Q/WEG.TXT"
ok "kopiert mit Unterordnern" "gl $D/Q/ALT.TXT $Z/ALT.TXT && gl $D/Q/GROSS.DAT $Z/GROSS.DAT && gl $D/Q/BILDER/TIEF/ZWEI.TXT $Z/BILDER/TIEF/ZWEI.TXT && [ -e $Z/LEER.TXT ]"
ok "geloescht (Entf), Ordner verschoben (Strg+X)" "[ ! -e $Z/WEG.TXT ] && [ -d $Z/BILDER/NEM ] && [ ! -e $Z/NEM ]"
ok "Ordner vom Server geladen" "gl $D/ftp0/ordner/a.txt $Z/ORDNER/A.TXT && gl $D/ftp0/ordner/unter/b.txt $Z/ORDNER/UNTER/B.TXT && [ -e $Z/ORDNER/UNTER/LEER.TXT ] && [ -d $S/ordner/unter ]"
ok "lange Namen: zwei Dateien, keine ueberschrieben" "[ \$(cat $Z/EINSEHR*.TXT | wc -c) = 1500 ]"
ok "verschoben: auf dem Server weg, Ordner bleibt" "[ -d $S/pub ] && [ -z \"\$(ls $S/pub)\" ]"
ok "gesendet mit Unterordnern" "gl $D/Q/ALT.TXT $S/rest/ALT.TXT && gl $D/ftp0/ordner/a.txt $S/rest/ORDNER/A.TXT && gl $D/ftp0/ordner/unter/b.txt $S/rest/ORDNER/UNTER/B.TXT && [ -e $S/rest/LEER.TXT ]"
ok "Server: umbenannt, neuer Ordner, dorthin verschoben" "gl $D/Q/GROSS.DAT $S/rest/dir/GROSS.DAx && [ ! -e $S/rest/GROSS.DAT ] && [ ! -e $S/rest/GROSS.DAx ]"
ok "Server: Ordner samt Inhalt geloescht" "[ ! -e $S/rest/BILDER ]"
ok "Esc: nichts Halbes auf der Diskette" "[ ! -e $Z/LANGSAM.BIN ] && [ -z \"\$(ls $Z | grep -F '\$\$\$')\" ] && [ $(zahl 'Auftrag fertig Abgebrochen') = 1 ]"
ok "Dateisystem in Ordnung" "fsck.fat -n $IMG >/dev/null"
fi

if [[ " $LAEUFE " == *" B "* ]]; then
D=obj/dkopb; IMG=obj/dkopb.img; HD=obj/dkopb_hd.img; SER=obj/dkopb_com1.txt; rm -rf $D; mkdir -p $D/ORD/TIEF $D/VIEL $D/AB
for i in 1 2 3 4 5 6 7 8; do head -c 300000 /dev/zero > $D/VIEL/D$i.DAT; done; echo eins > $D/ORD/EINS.TXT; echo zwei > $D/ORD/TIEF/ZWEI.TXT
bash tools/mkhd.sh $HD >/dev/null || exit 1; C="-i $HD@@32256"
mcopy -s $C $D/ORD $D/VIEL $D/AB ::/; mcopy $C out/RDDATEI.EXE out/PAPIERK.EXE ::/
printf '@echo off\nrem RDDATEI.EXE PAPIERK.EXE\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $D/ae.txt
FMT=1440 bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null || exit 1
rm -f $SER $SOCK; touch $SER
timeout 200 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -drive file=$HD,format=raw,if=ide,index=0,bps=${BREMSE:-400000} -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
lauf_b() {
  waitn "SHELL: bereit" 1 || return 1; sleep 2
  nach 'SHELL: Ordner C:' kp_2 ret || return 1; sleep 1
  t r ret; sleep 5; t tab kp_2 kp_2 ret; sleep 3; t tab                # Dateimanager aus dem Ordnerfenster, im Baum auf C:
  t o delete; nach "KOPIE: fertig 1" ret || return 1; sleep 2           # ORD in den Muell
  t v ctrl-c a ret; sleep 2; t ctrl-v; waitn "KOPIE: Fenster" 1 || return 1; sleep 1; Q "screendump obj/dkop_b1.ppm"
  nach "KOPIE: Ende mit Fehler 13" ret || return 1; sleep 2             # Knopf Abbruch
  t backspace; sleep 2; t p p ret; waitn "PAPIERK: Eintraege" 1 || return 1; sleep 2; Q "screendump obj/dkop_b2.ppm"
  nach "PAPIERK: zurueck" ret || return 1; sleep 2; t esc; sleep 2; Q "screendump obj/dkop_b3.ppm"   # ORD steht von selbst wieder in der Liste
  t tab kp_2; sleep 3; t delete; nach "KOPIE: fertig 1" ret || return 1; sleep 2; Q "screendump obj/dkop_b4.ppm"   # im Baum: Ordner AB
  t alt-x; sleep 1; t alt-f4; sleep 1; Q "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"
}
lauf_b; [ -n "$HALT" ] && { echo $QP > obj/dkop_pid; exit 0; }; wait $QP
rm -rf $D/da; mkdir -p $D/da; mcopy -s -n $C "::/*" $D/da/ 2>/dev/null
ok "B: Speicher vollstaendig zurueck" "[ $(zahl 'Speicher vollstaendig zurueck') = 1 ]"
ok "B: Ordner aus dem Muell wieder da" "cmp -s $D/ORD/TIEF/ZWEI.TXT $D/da/ORD/TIEF/ZWEI.TXT && cmp -s $D/ORD/EINS.TXT $D/da/ORD/EINS.TXT"
ok "B: abgebrochene Kopie: nur ganze Dateien" "[ \$(ls $D/da/PAPIERK/AB/VIEL | wc -l) -lt 8 ] && [ -z \"\$(find $D/da/PAPIERK/AB/VIEL -type f ! -size 300000c)\" ]"
ok "B: im Baum geloescht, liegt im Muell" "[ ! -e $D/da/AB ] && [ -d $D/da/PAPIERK/AB/VIEL ]"
ok "B: Ordnerfenster des Schreibtischs liest neu" "[ $(zahl 'SHELL: Ordner C:') -ge 5 ]"
ok "B: Quelle unversehrt" "[ \$(cat $D/da/VIEL/* | wc -c) = 2400000 ]"
fi
exit $F
