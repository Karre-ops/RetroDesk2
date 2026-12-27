#!/bin/bash
# BEDARF 3D BESCHLEUNIGER MIT ... (docs/RD3D.md, A6) in DOSBox-X mit Voodoo, ViRGE, beiden und keiner: was BedarfCheck meldet, welchen Text
# die Hardwareverwaltung zeigt (HWVERW.EXE b<Programm>) und dass man den 3D-Treiber dort waehlen kann. Stehen beide Karten im Rechner,
# zeichnet Vollbild die Voodoo und das Fenster die ViRGE. DBX=Pfad, sonst ausgelassen.
cd "$(dirname "$0")/.."; F=0; T=obj/b3d; DBX=${DBX:-$HOME/emulatoren/dosbox-x-2026.12.01/dosbox-x.sh}
. test/gemein.inc
[ -x "$DBX" ] || ausgelassen "$DBX fehlt"; dosmelden DOSBox-X
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 -c "import shutil,os; shutil.rmtree('$T', True); os.makedirs('$T/p')"
prg() { printf "BEDARF CPU 386 3D BESCHLEUNIGER $2\n" > $T/p/$1.rc; cp out/LEER.EXE $T/p/$1.EXE; python3 tools/rdrc.py $T/p/$1.rc $T/p/$1.res >/dev/null && python3 tools/rd2link.py $T/p/$1.EXE $1 --res $T/p/$1.res >/dev/null; }
prg NUR ""; prg STEN "MIT STENCIL"; prg TEX "MIT ZWEITEXTUREN BUMP NEBEL"; prg FEN "MIT FENSTER"; prg VIEL "MIT STENCIL WUERFEL KANTENGLAETTUNG"
lauf() {   # $1 Name  $2 Maschine  $3 voodoo_card  $4 INI  $5 fehlende Datei  dann Befehlszeilen fuer RD2.EXE
  R=$PWD/$T/$1; M=$2; V=$3; I=$4; W=$5; shift 5; mkdir -p $R/RD2; cp out/RD2.EXE out/*.MOD out/*.LNG out/VGA16.DRV out/S3V.DRV out/VGAM.DRV out/SPEAKER.DRV $(schriften) out/RD3D*.M32 out/*.3DT out/TAFEL3D.EXE out/HWVERW.EXE out/CWSDPMI.EXE $T/p/*.EXE $R/RD2/
  [ -n "$W" ] && rm -f $R/RD2/$W; printf "[System]\r\nProfil=KOMFORT\r\n$I" > $R/RD2/RD2.INI; { printf '@echo off\r\nCWSDPMI.EXE -p\r\n'; for a in "$@"; do printf 'echo == %s >> C:\\LOG.TXT\r\nRD2.EXE /D /NOMAUS %s >> C:\\LOG.TXT\r\n' "$a" "$a"; done; } > $R/RD2/L.BAT
  printf "[dosbox]\nmachine=$M\nvmemsize=4\nmemsize=16\n[cpu]\ncore=normal\ncputype=pentium\ncycles=fixed 100000\n[mixer]\nnosound=true\n[sdl]\noutput=surface\n[voodoo]\nvoodoo_card=$V\n" > $R/c.conf
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL 90 "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf -c "mount c $R" -c c: -c "cd \\RD2" -c "call L.BAT" -c exit > $R/dosbox.txt 2>&1
  tr -d '\r' < $R/LOG.TXT | iconv -f cp437 -t utf8 > $R/log.txt; tr -d '\r' < $R/RD2/RD2.INI > $R/ini.txt; }
f() { awk -v k="== HWVERW.EXE b$2.EXE" '$0==k{a=1;next} /^== /{a=0} a' $T/$1/log.txt; }   # Ausgabe zu einem Programm
B="HWVERW.EXE bNUR.EXE|HWVERW.EXE bSTEN.EXE|HWVERW.EXE bTEX.EXE|HWVERW.EXE bFEN.EXE|HWVERW.EXE bVIEL.EXE"; IFS='|'; set -- $B; unset IFS
S3='Grafik=KARTE\r\nKarte=S3V.DRV\r\nModus=800x600x15\r\n'
lauf v svga_s3trio64 software 'Grafik=VGA16\r\n' '' "$@" "HWVERW.EXE T" "HWVERW.EXE ISOFT3D.3DT" "HWVERW.EXE bNUR.EXE" "HWVERW.EXE IVOODOO.3DT"
pr "Voodoo: Karte, zwei Texturen, Bump-Map und Nebel sind da" "! f v NUR | grep -q 'Grund [1235]' && ! f v TEX | grep -q 'fehlt'"
pr "Voodoo: Stencil fehlt, Name der Karte steht dabei" "f v STEN | grep -q '3D fehlt, Grund 5' && f v STEN | grep -q 'STEN.EXE braucht eine 3D-Grafikkarte' && f v STEN | grep -q '3dfx Voodoo. Diese Karte kann nicht: Stencil\\.'"
pr "Voodoo: 3D im Fenster fehlt" "f v FEN | grep -q 'kann nicht: 3D im Fenster'"
pr "Voodoo: mehrere fehlende Merkmale" "f v VIEL | grep -q 'kann nicht: Stencil, Kantenglättung, Würfeltexturen\\.'"
pr "Verwaltung zeigt Voodoo (von selbst gewaehlt) und Software" "grep -q 'HWVERW: VOODOO.3DT s=0 i=3 ' $T/v/log.txt && grep -q 'HWVERW: SOFT3D.3DT s=0 i=1 ' $T/v/log.txt"
pr "Software gewaehlt: die Karte gilt als abgeschaltet" "f v NUR | grep -q 'Grund 4' && f v NUR | grep -q 'aber abgeschaltet'"
pr "danach wieder die Voodoo gewaehlt" "grep -q '^Treiber3D=VOODOO.3DT\$' $T/v/ini.txt"
lauf k svga_s3trio64 false 'Grafik=VGA16\r\n' '' "$@"
pr "keine Karte: Meldung" "f k NUR | grep -q 'Grund 1' && f k NUR | grep -q 'keine gefunden'"
lauf d svga_s3trio64 software 'Grafik=VGA16\r\n' VOODOO.3DT "$@"
pr "Treiber fehlt im RD2-Ordner: Meldung" "f d NUR | grep -q 'Grund 3' && f d NUR | grep -q 'Der Treiber fehlt'"
lauf a svga_s3trio64 software 'Grafik=VGA16\r\nBeschleunigung=0\r\n' '' "$@"
pr "Beschleunigung=0: abgeschaltet" "f a NUR | grep -q 'Grund 4'"
lauf g svga_s3virge false "$S3" '' "$@"
pr "ViRGE: Karte da, Fenster geht mit 15 Bit, zwei Texturen nicht" "! f g NUR | grep -q 'fehlt' && ! f g FEN | grep -q 'fehlt' && f g TEX | grep -q 'S3 ViRGE. Diese Karte kann nicht: zwei Texturen\\.'"
lauf b svga_s3virge software "$S3" '' "$@" "HWVERW.EXE T" "TAFEL3D.EXE PSL" "TAFEL3D.EXE FPSL"
pr "Voodoo und ViRGE: zusammen gehen zwei Texturen und Fenster" "! f b TEX | grep -q 'fehlt' && ! f b FEN | grep -q 'fehlt'"
pr "Voodoo und ViRGE stehen beide in der Verwaltung" "grep -q 'HWVERW: VOODOO.3DT s=0 i=3 ' $T/b/log.txt && grep -q 'HWVERW: S3V.3DT s=0 i=1 ' $T/b/log.txt"
z() { sed -n "/^== TAFEL3D.EXE $1\$/,/^== /p" $T/b/log.txt; }
pr "beide: Vollbild zeichnet die Voodoo, das Fenster die ViRGE" "z PSL | grep -q '3dfx Voodoo' && z FPSL | grep -q 'S3 ViRGE' && [ \$(grep -c 'TAFEL3D: Chip' $T/b/log.txt) = 2 ]"
[ $F = 0 ] && echo "bedarf3d: alles ok"; exit $F
