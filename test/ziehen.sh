#!/bin/bash
# Ziehen mit der Maus (DragFiles, RDZIEH.MOD, docs/ZIEHEN.md), QEMU mit RDMAUS. Laeufe (ohne Argument alle):
# A Dateimanager allein, 512 KB, 286 nachgestellt mit Ziehen=2 (Umriss): Liste -> Ordner, mehrere markierte, Strg, Umschalt, anderes Laufwerk, Esc,
#   rechte Taste, in sich selbst, gleicher Ordner, Baum als Quelle, Aufklappen und Rollen beim Warten
# B Schreibtisch (Symbol wandert): Ordnerfenster, Dateimanager in beide Richtungen, hineingezogen in Editor, ZIP und Muell
# C FTP: Laufwerk -> Server, Server -> Laufwerk, Server -> Server, aus dem Ordnerfenster auf den Server (test/ftpserver.py)
# D Bilder: Farbe (VGA 16, VESA 256, MCGA, Kartentreiber mit 16 und 32 Bit samt kleinen Symbolen), CGA, nur Zeiger (Ziehen=1); nach dem Abbruch ist der Schirm wie vorher
# Bilder obj/zieh_*.ppm, Referenzen test/ref/zieh_*.png. RDMAUS: 1 Einheit = 1 Punkt waagrecht, 0,5 senkrecht.
cd "$(dirname "$0")/.."
LAEUFE=${*:-A B C D}; D=obj/zieh; F=0
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
waitn() { for i in $(seq 300); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c -- "$1" || true)" -ge "$2" ] && return 0; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; return 1; }
bis() { for i in $(seq 200); do eval "$1" && return 0; sleep 0.3; done; return 1; }   # ohne Meldung von RD2: auf die Bedingung warten
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
geh() {   # Zeiger von links oben nach $1,$2
  local x=$1 y=$(($2 * 2)) a=() dx dy
  for i in 1 2 3 4; do a+=("mouse_move -400 -400" sleep0.12); done; a+=(sleep0.15)
  while [ $x -gt 0 ] || [ $y -gt 0 ]; do dx=$((x>120?120:x)); dy=$((y>120?120:y)); a+=("mouse_move $dx $dy" sleep0.08); x=$((x-dx)); y=$((y-dy)); done; Q "${a[@]}" sleep0.3; }
weg() { local x=$1 y=$(($2 * 2)) a=() dx dy; while [ $x -ne 0 ] || [ $y -ne 0 ]; do dx=$((x>40?40:x<-40?-40:x)); dy=$((y>40?40:y<-40?-40:y)); a+=("mouse_move $dx $dy" sleep0.06); x=$((x-dx)); y=$((y-dy)); done; Q "${a[@]}" sleep0.3; }
klick() { geh $1 $2; Q "mouse_button 1" sleep0.15 "mouse_button 0" sleep0.4; }
nz=0
# sendkey mit Haltezeit sperrt die Tastatur doppelt so lange (QEMU wartet auch nach dem Loslassen)
zieh() {   # $1 $2 von, $3 $4 nach, $5 erwartete Meldung, danach wahlweise: Bildname, Tastenhalten (Strg/Umschalt), Wartezeit am Ziel
  geh $1 $2; Q "mouse_button 1" sleep0.2; weg 12 6; [ -n "$7" ] && Q "sendkey $7 4000"; weg $(($3 - $1 - 12)) $(($4 - $2 - 6)); sleep ${8:-0.3}
  [ -n "$6" ] && Q "screendump obj/zieh_$6.ppm" sleep0.2
  nz=$((nz + 1)); Q ${9:+"sendkey $9" sleep0.6} "mouse_button 0"; waitn "ZIEHEN: \(Ziel\|nichts\)" $nz
  local m=$(tr -d '\r' < $SER | grep "ZIEHEN: \(Ziel\|nichts\)" | sed -n "${nz}p"); ok "Ziehen $nz: $5" "[ '${m% }' = 'ZIEHEN: $5' ]"; [ "${m% }" = "ZIEHEN: $5" ] || echo "       kam: $m"; [ -n "$7" ] && sleep 8; sleep 1.5; }
fertig() { waitn "KOPIE: fertig" $1; sleep 1.5; }
export BV_MASKE="zieh_dm:368,384,425,447;zieh_a:500,445,620,460;auf:436,142,572,154;strg:500,445,620,460;umriss:500,445,620,460;gleich:500,445,620,460;baum:500,445,620,460;rollen:500,445,620,460;ftp:440,290,572,340"   # Dateigroessen, freier Platz, Uhrzeit des neuen Ordners
bild() { python3 test/bildvergleich.py obj/zieh_$1.ppm test/ref/zieh_$1.png || F=1; }
farbbild() { python3 - obj/zieh_$1.ppm test/ref/zieh_$1.png <<'PY' || F=1
import sys, os; from PIL import Image, ImageChops
a = Image.open(sys.argv[1]).convert('RGB'); n = sys.argv[1][:-3] + 'png'; a.save(n)
a = a.crop((0, 40, a.width, a.height * 8 // 10))     # ohne Uhr und freien Platz
if not os.path.exists(sys.argv[2]):
    if os.environ.get('NEUREF') == '1': Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2]); print('NEU    Referenz %s angelegt, bitte ansehen' % sys.argv[2]); sys.exit()
    print('FEHLER keine Referenz %s (Foto: %s)' % (sys.argv[2], n)); sys.exit(1)
b = Image.open(sys.argv[2]).convert('RGB'); b = b.crop((0, 40, b.width, b.height * 8 // 10))
g = a.size == b.size and not ImageChops.difference(a, b).getbbox(); print('ok     %s wie Referenz' % n if g else 'FEHLER %s weicht ab' % n); sys.exit(not g)
PY
}
rdmenu() { klick 20 8; sleep 0.5; klick 40 $1; waitn "A:.RD2.$2" ${3:-1}; sleep 3; }   # Punkt im RD-Menue
runter() { geh $1 $2; Q "mouse_button 1" sleep0.3; weg 0 $3; Q "mouse_button 0" sleep1.5; }                 # Fenster am Titel nach unten
qemu() { rm -f $SER $SOCK; touch $SER; timeout 900 qemu-system-i386 -m 2 -display none -no-reboot -rtc base=2026-10-28T12:00:00,clock=vm -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -serial file:$SER -monitor unix:$SOCK,server,nowait "$@" >/dev/null 2>&1 & QP=$!; echo $QP > obj/zieh.pid; }
rm -rf $D; mkdir -p $D/Q/BILDER $D/Q/TEXTE/TIEF $D/ZIEL $D/VIELE $D/ftp/pub $D/ftp/ein
python3 - $D <<'PY'
import os, sys
d = sys.argv[1]
for n in 'ALT', 'BRIEF', 'CODE', 'DREI', 'EINS', 'FUENF': open(f'{d}/Q/{n}.TXT', 'w').write(f'Inhalt {n}\r\n')
for i in range(40): os.mkdir(f'{d}/VIELE/ORD{i:02d}')
open(f'{d}/VIELE/WEG.TXT', 'w').write('weg\r\n'); open(f'{d}/Q/BILDER/B1.BMP', 'w').write('x')
open(f'{d}/ftp/LIES.TXT', 'w').write('vom Server\r\n')
for w, o, f in os.walk(d, topdown=False):
    for n in o + f: os.utime(os.path.join(w, n), (1790000000, 1790000000))
PY
(cd $D; zip -q -X Q/ARCH.ZIP Q/ALT.TXT)
da() { mtype -i $IMG "::/$1" 2>/dev/null | grep -q "${2:-Inhalt}"; }          # Datei $1 auf der Diskette, mit Inhalt $2
ordda() { mdir -i $IMG "::/$1" >/dev/null 2>&1; }
platte() {   # $1 AUTOEXEC, $2 RD2.INI; Menue=LEISTE: die Klickstellen gelten fuer das Menue in der Leiste (21.12.2026), Ziehen ist davon unabhaengig
  FMT=1440 bash tools/mkdisk.sh $IMG $1 >/dev/null || exit 1
  mcopy -i $IMG out/RDMAUS.COM ::/; mcopy -m -s -i $IMG $D/Q $D/ZIEL $D/VIELE ::/; printf "$2" | sed 's/^\[System\]\r$/[System]\r\nMenue=LEISTE\r/' > $D/RD2.INI; mcopy -o -i $IMG $D/RD2.INI ::/RD2/RD2.INI; nz=0
  python3 - $IMG <<'PY'
import sys
f = open(sys.argv[1], 'r+b')
for i in range(224):
    f.seek(19 * 512 + i * 32); e = f.read(32)
    if e[0] and e[0] != 0xE5 and not e[11] & 8: f.seek(19 * 512 + i * 32 + 22); f.write(bytes.fromhex('a0718a5c'))
PY
}

if [[ " $LAEUFE " == *" A "* ]]; then
IMG=obj/zieh_a.img; SER=obj/zieh_a_com1.txt; SOCK=/tmp/qmon_zieh_a.sock
printf '@echo off\nrem RDKOPIE.MOD\nA:\\KB512.COM\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\RDDATEI.EXE T A:\\Q\\\nA:\\FDAPM.COM POWEROFF\n' > $D/ae_a.txt
platte $D/ae_a.txt '[System]\r\nZiehen=2\r\n'; nasm -f bin -o obj/KB512.COM test/m512/KB512.ASM && mcopy -o -i $IMG obj/KB512.COM ::/; mdel -i $IMG ::/Q/ARCH.ZIP; mformat -C -f 1440 -i obj/zieh_b.img ::; qemu -drive file=obj/zieh_b.img,format=raw,if=floppy,index=1
if waitn "DATEI: bereit" 1; then sleep 1.5
  klick 230 148; Q "sendkey shift-kp_2" sleep0.4
  zieh 230 148 240 132 'Ziel 2 A:\Q\TEXTE\' umriss; fertig 1
  ok "zwei Dateien verschoben" "da Q/TEXTE/ALT.TXT && da Q/TEXTE/BRIEF.TXT && ! da Q/ALT.TXT && ! da Q/BRIEF.TXT"
  zieh 230 148 60 180 'Ziel 1 A:\ZIEL\' strg ctrl; fertig 2; ok "Strg: CODE.TXT kopiert" "da ZIEL/CODE.TXT && da Q/CODE.TXT"
  zieh 230 164 60 196 'Ziel 1 B:\'; fertig 3
  zieh 230 180 60 196 'Ziel 2 B:\' '' shift; fertig 4
  ok "anderes Laufwerk: DREI kopiert, EINS mit Umschalt verschoben" "da Q/DREI.TXT && ! da Q/EINS.TXT && mdir -b -i obj/zieh_b.img ::/ | grep -q DREI && mdir -b -i obj/zieh_b.img ::/ | grep -q EINS"
  zieh 230 148 60 180 'nichts 0' '' '' 0.3 esc                       # Esc
  geh 230 148; Q "mouse_button 1" sleep0.2; weg -170 32; Q "mouse_button 3" sleep1 "mouse_button 0"; nz=$((nz + 1)); waitn "ZIEHEN: nichts 0" 2 && echo "ok     rechte Taste bricht ab"; sleep 1.5
  zieh 230 132 240 134 'nichts 0'                                    # Ordner auf sich selbst
  zieh 230 132 60 132 'nichts 0' gleich                              # Ordner, in dem er schon liegt
  geh 400 300; Q "mouse_button 1" sleep0.2; weg -340 -120; Q "mouse_button 0" sleep1; ok "freie Flaeche zieht nichts" "[ \$(grep -c 'ZIEHEN: [Zn]' $SER) = $nz ]"
  zieh 60 180 60 132 'Ziel 2 A:\Q\' baum; fertig 5; ok "Baum als Quelle: Ordner ZIEL liegt in Q, Liste zeigt weiter A:\\Q\\" "ordda Q/ZIEL/CODE.TXT && ! ordda ZIEL"
  Q "screendump obj/zieh_a1.ppm"
  # Warten auf dem zugeklappten Q klappt es auf, danach weiter auf den Unterordner TEXTE
  geh 230 164; Q "mouse_button 1" sleep0.2; weg 12 6; weg -182 -38; sleep 2; Q "screendump obj/zieh_auf.ppm"; weg 15 32; Q "mouse_button 0"; nz=$((nz + 1)); waitn "ZIEHEN: Ziel 2 A:.Q.TEXTE" 2; fertig 6
  ok "Warten klappt den Baum auf: CODE.TXT in TEXTE" "da Q/TEXTE/CODE.TXT && ! da Q/CODE.TXT"
  # VIELE: 40 Ordner und WEG.TXT, ans Ende, an den oberen Rand ziehen und warten: rollt bis ORD00
  klick 70 212; waitn "DATEI: Ordner A:.VIELE" 1; sleep 1; klick 230 148; Q "sendkey end" sleep1 "screendump obj/zieh_a2.ppm"
  geh 230 420; Q "mouse_button 1" sleep0.2; weg 10 -306; sleep 8; Q "screendump obj/zieh_rollen.ppm"; weg 0 34; Q "mouse_button 0"; nz=$((nz + 1)); fertig 7
  ok "Warten am Rand rollt: WEG.TXT in ORD02" "da VIELE/ORD02/WEG.TXT weg"
  for b in umriss strg gleich baum auf rollen; do bild $b; done
  Q "sendkey alt-x"; waitn "Speicher vollstaendig zurueck" 1 && echo "ok     Speicher zurueck"
fi
[ -n "$HALT" ] || { sleep 1; kill $QP 2>/dev/null; }
fi

if [[ " $LAEUFE " == *" B "* ]]; then
IMG=obj/zieh_s.img; SER=obj/zieh_s_com1.txt; SOCK=/tmp/qmon_zieh_s.sock
printf '@echo off\nrem RDKOPIE.MOD RDEDIT.EXE RDZIP.EXE PAPIERK.EXE RDDATEI.EXE\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $D/ae_s.txt
platte $D/ae_s.txt '[System]\r\nZiehen=3\r\n'
printf '[MUELL]\r\nDatei=A:\\RD2\\PAPIERK.EXE\r\nSchreibtisch=1\r\n' > $D/PROGRAMM.LST; mcopy -o -i $IMG $D/PROGRAMM.LST ::/RD2/; qemu
lauf_b() {
  waitn "SHELL: bereit" 1 || return; sleep 2; Q "sendkey ret"; waitn 'SHELL: Ordner A:.  *[0-9]' 1 || return; sleep 1.5
  klick 100 112; Q "sendkey ret"; waitn 'SHELL: Ordner A:.Q.' 1 || return; sleep 1.5
  zieh 100 164 300 112 'Ziel 2 A:\Q\TEXTE\' symbol; waitn "SHELL: verschoben" 1; sleep 1.5; ok "Ordnerfenster: ALT.TXT nach TEXTE" "da Q/TEXTE/ALT.TXT && ! da Q/ALT.TXT"
  rdmenu 94 RDEDIT.EXE; runter 320 58 220                                       # jetzt: ARCH BRIEF CODE / DREI EINS FUENF
  zieh 200 164 300 330 'Ziel 9' edit; sleep 2; Q "screendump obj/zieh_edit2.ppm"; klick 609 278; sleep 1.5
  rdmenu 151 RDDATEI.EXE; runter 250 49 180
  zieh 300 164 230 344 'Ziel 2 A:\ZIEL\' dm; waitn "SHELL: verschoben" 2; sleep 2; ok "Ordnerfenster -> Dateimanager: CODE.TXT nach ZIEL" "da ZIEL/CODE.TXT && ! da Q/CODE.TXT"
  klick 400 229; zieh 230 440 300 112 'Ziel 1 A:\Q\TEXTE\' dm2 ctrl; waitn "KOPIE: fertig" 3; sleep 1; ok "Dateimanager -> Ordnerfenster mit Strg: RDMAUS.COM nach TEXTE" "ordda Q/TEXTE/RDMAUS.COM && ordda RDMAUS.COM"
  klick 400 229; klick 619 229; sleep 2                                        # jetzt: ARCH BRIEF DREI / EINS FUENF
  klick 100 164; Q "sendkey ret"; waitn "A:.RD2.RDZIP.EXE" 1; sleep 3; klick 60 60
  zieh 200 164 300 330 'Ziel 9' zip; waitn "KOPIE: fertig\|PACK: " 4; sleep 3; Q "sendkey ret" sleep1.5
  mcopy -n -o -i $IMG ::/Q/ARCH.ZIP $D/aus.zip; ok "ZIP: BRIEF.TXT dazugepackt, ALT.TXT noch drin" "unzip -l $D/aus.zip | grep -q BRIEF.TXT && unzip -l $D/aus.zip | grep -q ALT.TXT"
  klick 460 70; sleep 1; klick 200 60
  zieh 100 218 30 112 'Ziel 4' korb; sleep 2; Q "sendkey ret"; bis "! da Q/EINS.TXT"; sleep 2; ok "Muell-Symbol auf dem Schreibtisch: EINS.TXT ist weg" "! da Q/EINS.TXT && da Q/FUENF.TXT"
  rdmenu 208 PAPIERK.EXE; runter 320 88 200; klick 60 60
  zieh 300 164 300 380 'Ziel 9' muell; sleep 2; Q "sendkey ret"; waitn "PAPIERK: hineingezogen" 1; sleep 1; ok "Muell: DREI.TXT ist weg, der Rest nicht" "! da Q/DREI.TXT && da Q/FUENF.TXT && da Q/BRIEF.TXT"
  Q "screendump obj/zieh_muell2.ppm" "sendkey esc"; sleep 2
  Q "sendkey alt-spc" sleep0.8 "sendkey b" sleep1.5 "sendkey alt-e" sleep0.5 "sendkey ret"; waitn "Speicher vollstaendig zurueck" 1 && echo "ok     Speicher zurueck"
}
lauf_b; [ -n "$HALT" ] || { sleep 1; kill $QP 2>/dev/null; }
for b in symbol edit edit2 dm zip korb muell muell2; do bild $b; done
fi

if [[ " $LAEUFE " == *" C "* ]]; then
IMG=obj/zieh_f.img; SER=obj/zieh_f_com1.txt; SOCK=/tmp/qmon_zieh_f.sock
printf '@echo off\nrem RDKOPIE.MOD RDTCP.MOD DATFTP.MOD RDDATEI.EXE\nA:\\NE2000.COM 0x60 3 0x300\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE /VGA A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $D/ae_f.txt
platte $D/ae_f.txt '[System]\r\nZiehen=3\r\n[Netz]\r\nDHCP=1\r\n[FTP]\r\nServer=10.0.2.2\r\nPort=2131\r\nBenutzer=retro\r\nKennwort=geheim\r\n'; mdel -i $IMG ::/Q/ARCH.ZIP; mcopy -o -i $IMG test/qemu/pkt/NE2000.COM ::/
python3 test/ftpserver.py $D/ftp 2131 > obj/zieh_f_host.txt 2>&1 & HP=$!
qemu -netdev user,id=n0 -device ne2k_isa,iobase=0x300,irq=3,netdev=n0
lauf_c() {
  waitn "SHELL: bereit" 1 || return; sleep 2; Q "sendkey ret"; waitn 'SHELL: Ordner A:.  *[0-9]' 1 || return; sleep 1.5
  klick 100 112; Q "sendkey ret"; waitn 'SHELL: Ordner A:.Q.' 1 || return; sleep 1.5
  rdmenu 151 RDDATEI.EXE; runter 250 49 180
  Q "sendkey alt-n" sleep0.8 "sendkey v"; bis "grep -q '< LIST' obj/zieh_f_host.txt" || return; sleep 3
  zieh 230 328 60 360 'Ziel 1 A:\ZIEL\' ftp1; bis "da ZIEL/LIES.TXT Server && [ -f $D/ftp/LIES.TXT ]"; sleep 3; ok "Server -> Laufwerk: LIES.TXT in ZIEL, auf dem Server noch da" "da ZIEL/LIES.TXT Server && [ -f $D/ftp/LIES.TXT ]"
  zieh 60 360 60 392 'Ziel 1 /ein'; bis "[ -f $D/ftp/ein/ZIEL/LIES.TXT ]"; sleep 3; ok "Ordner im Baum -> Server: ZIEL in ein" "[ -f $D/ftp/ein/ZIEL/LIES.TXT ]"
  zieh 230 328 230 312 'Ziel 2 /pub'; bis "[ -f $D/ftp/pub/LIES.TXT ] && [ ! -f $D/ftp/LIES.TXT ]"; sleep 3; ok "auf dem Server: LIES.TXT nach pub verschoben" "[ -f $D/ftp/pub/LIES.TXT ] && [ ! -f $D/ftp/LIES.TXT ]"
  klick 200 60; zieh 100 164 230 312 'Ziel 9 /pub' ftp2; bis "grep -q 'Inhalt ALT' $D/ftp/pub/ALT.TXT && da Q/ALT.TXT"; sleep 3; ok "Ordnerfenster -> Server im Dateimanager: ALT.TXT in pub" "grep -q 'Inhalt ALT' $D/ftp/pub/ALT.TXT && da Q/ALT.TXT"
}
lauf_c; for b in ftp1 ftp2; do bild $b; done
[ -n "$HALT" ] || { sleep 1; kill $QP 2>/dev/null; kill $HP; }; echo $HP > obj/zieh.hp
fi
if [[ " $LAEUFE " == *" D "* ]]; then
for c in "vga16 VGA16 3 230 148" "vesa VESA 3 230 148" "k16 KARTE:640x480x16 3 230 148" "k32 KARTE:640x480x32 3 230 148" "mcga MCGA 3 60 68" "cga CGA 3 230 78" "ega4 EGA4 2 230 130" "zeichen VGA16 1 230 148" "hand VGA 0 230 148"; do set -- $c
IMG=obj/zieh_d.img; SER=obj/zieh_d_com1.txt; SOCK=/tmp/qmon_zieh_d.sock; S=; [ $2 = CGA ] && S=/CGA; [ $2 = VGA ] && S=/VGA; G="Grafik=$2\r\n"; [ -n "$S" ] && G=; case $2 in KARTE:*) G="Grafik=KARTE\r\nKarte=BOCHS.DRV\r\nModus=${2#*:}\r\n";; esac
printf '@echo off\nrem RDKOPIE.MOD\nA:\\RDMAUS.COM\nA:\\RD2\\RD2.EXE '$S' A:\\RD2\\RDDATEI.EXE T A:\\Q\\\nA:\\FDAPM.COM POWEROFF\n' > $D/ae_d.txt
platte $D/ae_d.txt "[System]\r\nZiehen=$3\r\n$G"; mdel -i $IMG ::/Q/ARCH.ZIP; mcopy -o -i $IMG out/{VGA16,VESA,MCGA,CGA,EGA4,BOCHS}.DRV out/RDFB.MOD out/FARBSYM.DAT ::/RD2/; qemu
if waitn "DATEI: bereit" 1; then sleep 2
  klick $4 $5; Q "sendkey shift-kp_2" sleep0.4
  geh $4 $5; Q "mouse_button 1" sleep0.3 "screendump obj/zieh_vor.ppm"; weg 21 -7; weg 30 41; weg -9 -20; Q "screendump obj/zieh_d_$1.ppm" "sendkey esc" sleep1 "mouse_button 0" sleep0.5
  waitn "ZIEHEN: nichts 0" 1; geh $4 $5; Q "screendump obj/zieh_nach.ppm"
  farbbild d_$1; ok "$1: nach dem Abbruch kein Rest auf dem Schirm" "cmp -s obj/zieh_vor.ppm obj/zieh_nach.ppm"
fi
kill $QP 2>/dev/null; wait $QP 2>/dev/null; done
fi

[ $F = 0 ] && echo "Ziehen: alles ok"
exit $F
