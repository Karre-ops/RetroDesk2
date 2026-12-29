#!/bin/bash
# Keine Datei geht verloren: Lesefehler (kaputter Sektor, test/dos/LESEFEHL.ASM) beim Kopieren, Verschieben, Packen, in RDSETUP, im
# DOS-Fenster, in den Optionen; gleiche Datei unter A: und B:, sicheres Speichern, Geraetenamen im Archiv, Reste beendeter Programme
# (Symbole, Schriften), grosse Flaechen, weite Linien, RD2 beenden waehrend einer Kopie; im Editor und Notizblock: gekuerzt geladene
# Datei, Ausschneiden ohne Ablage, "Ersetzen?" nur mit Tasten, F10 und Alt-Tasten.
# Aufruf: datenfehler.sh [Fall ...], ohne Angabe alle. ALTBAU=Ordner: Programme und Module von dort (Gegenprobe mit altem Stand).
cd "$(dirname "$0")/.."; F=0; T=obj/dfehl; mkdir -p $T; export MTOOLS_SKIP_CHECK=1 QMON=/tmp/qmon_dfehl$$.sock
I=$T/a.img; H=$T/hd.img; S=$T/com1.txt; C="$H@@32256"
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; tr -d '\r' < $S | grep -a "FT \|Diskette" | tail -20 | sed 's/^/       /'; fi; }
hat() { tr -d '\r' < $S | grep -aq -- "$1"; }
Q() { timeout 20 python3 -I test/qemu/qmon.py "$@" >/dev/null 2>&1; }
W() { for i in $(seq ${3:-150}); do [ "$(tr -d '\r' < $S 2>/dev/null | grep -ac -- "$1")" -ge "${2:-1}" ] && return 0; sleep 0.4; done; echo "       vergeblich gewartet: $1"; return 1; }
gr() { mdir -i "$1" "::/$2" 2>/dev/null | awk '/^[A-Z0-9_$]+ .*[0-9]+ +[0-9-]+ /{print $0; exit}' | sed 's/^.\{12\} *\([0-9]*\) .*/\1/'; }
inhalt() { mcopy -n -o -i "$1" "::/$2" $T/ist 2>/dev/null || { : > $T/ist; return 1; }; }
# disk PROGRAMME ZEILE... : Startdiskette 1,44 MB und Festplatte; Zeilen hinter A:\RD2\RD2.EXE /NOMAUS
disk() {
  local p="$1" z; shift; rm -f $I $H $S; : > $S
  { printf '@echo off\n'; [ -z "$HAKEN" ] || printf 'A:\\HOOK.COM\n'; for z in "$@"; do printf 'A:\\RD2\\RD2.EXE /NOMAUS %s\n' "$z"; done; printf 'A:\\FDAPM.COM POWEROFF\n'; } > $T/ae.txt
  p="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') RDPACK.MOD $p"
  NUR="$p" FMT=${FMT:-1440} bash tools/mkdisk.sh $I $T/ae.txt >/dev/null || exit 1
  printf '[System]\r\nGrafik=%s\r\nSound=SPEAKER\r\nMaus=KEINE\r\nNetz=KEIN\r\n' ${GRAFIK:-VGA} > $T/i.ini; mcopy -o -i $I $T/i.ini ::/RD2/RD2.INI
  [ -z "$ALTBAU" ] || for z in $p; do [ $z != FEHLTEST.EXE ] && [ -f $ALTBAU/$z ] && mcopy -o -i $I $ALTBAU/$z ::/RD2/; done
  bash tools/mkhd.sh $H >/dev/null
}
kaputt() { local c; c=$(mshowfat -i $I "::/$1" | grep -o '<[0-9-]*>' | tr -d '<>' | awk -F- -v n=$2 '{e = NF > 1 ? $2 : $1; for (i = $1; i <= e; i++) if (n-- == 0) {print i; exit}}'); [ -n "$c" ] || { echo "FEHLER kaputt: $1 hat keinen Sektor $2"; exit 1; }; nasm -f bin -dTS=$((33 + c - 2)) -dTN=1 -o $T/HOOK.COM test/dos/LESEFEHL.ASM && mcopy -o -i $I $T/HOOK.COM ::/; }   # Sektor $2 der Datei; die Clusterkette kann Luecken haben (ALTBAU ersetzt Dateien davor)
qem() { rm -f $QMON; timeout $1 qemu-system-i386 -m ${M:-8} -vga std -display none -no-reboot -drive file=$I,format=raw,if=floppy,index=0 -drive file=$H,format=raw,if=ide,index=0 -boot a -serial file:$S -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & P=$!; }
paket() { mmd -i $I ::/PAKET; seq 9000 | head -c 40000 > $T/DATEN.DAT; mcopy -i $I $T/DATEN.DAT ::/PAKET/; printf 'alte gute Fassung' > $T/alt; }

f_kopie() {
  HAKEN=1 disk "FEHLTEST.EXE" "A:\\RD2\\FEHLTEST.EXE K" "A:\\RD2\\FEHLTEST.EXE L" "A:\\RD2\\FEHLTEST.EXE Z"
  paket; kaputt PAKET/DATEN.DAT 30; mcopy -i $C $T/alt ::/DATEN.DAT; mmd -i $C ::/ZIEL
  qem 120; wait $P
  pr "Kopieren mit Lesefehler: gemeldet, vorhandene Datei bleibt" "hat 'FT kopieren 0' && hat 'FT Ziel 17 '"
  pr "Verschieben mit Lesefehler: Quelle bleibt, keine halbe Kopie" "hat 'FT verschieben 0' && hat 'FT Quelle, Ziel 40000 999999'"
  pr "Packen mit Lesefehler: gemeldet, kein gekuerzter Eintrag" "hat 'FT packen 0' && ! mdir -i $C ::/P.ZIP >/dev/null 2>&1"
}
f_rest() {
  disk "FEHLTEST.EXE NOTIZ.EXE UHR.EXE RECHNER.EXE TASKMAN.EXE RDEDIT.EXE HILFE.EXE OPTIONEN.EXE LAUT.EXE RDZIP.EXE PAPIERK.EXE JOYSTICK.EXE DKOPIE.EXE RDSHELL.EXE HWVERW.EXE RDSETUP.EXE RDDATEI.EXE" "A:\\RD2\\FEHLTEST.EXE E" "A:\\RD2\\FEHLTEST.EXE G" "A:\\RD2\\FEHLTEST.EXE N" "A:\\RD2\\FEHLTEST.EXE I" ${KERN32:+"A:\\RD2\\FEHLTEST.EXE V"}
  python3 -I -c "
import zipfile
z=zipfile.ZipFile('$T/G.ZIP','w')
for n in ('GUT.TXT','AUX.C','NUL.TXT','PRN/X.TXT','ENDE.TXT'): z.writestr(n,n)
z.close()"; mcopy -o -i $I $T/G.ZIP ::/GERAET.ZIP; printf 'Das einzige Original\r\n' > $T/ALT.TXT; mcopy -i $I $T/ALT.TXT ::/; mmd -i $C ::/AUS
  qem 200   # beim Laufwerkswechsel A:/B: fragt der Kern nach der Diskette: bestaetigen, ohne zu wechseln
  [ -z "$KERN32" ] || { W "FT Bloecke vorher" 1 400; while kill -0 $P 2>/dev/null; do sleep 2; Q "sendkey ret"; done; }; wait $P
  pr "sicheres Speichern: Datei .\$\$\$ selbst und eine fremde daneben bleiben" "hat 'FT SaveSafe TEST.* 0 7' && hat 'FT SaveSafe BRIEF.TXT 0 3' && hat 'FT fremde Datei 5 '"
  pr "FileRead: am Dateiende LastError 0" "hat 'FT Dateiende, LastError 0 0'"
  pr "Geraetenamen im Archiv: als _AUX.C, _NUL.TXT, _PRN ausgepackt" "mdir -b -i $C ::/AUS/_AUX.C ::/AUS/_NUL.TXT ::/AUS/_PRN/X.TXT ::/AUS/GUT.TXT ::/AUS/ENDE.TXT >/dev/null 2>&1"
  pr "Schriften beendeter Programme werden frei" "hat 'FT Schriften 8 '"
  pr "Symbolvorrat beendeter Programme greift nicht in fremde Bloecke" "hat 'FT Bloecke vorher, nachher 90 90'"
  [ -z "$KERN32" ] || pr "Verschieben A: nach B: (dieselbe Diskette): Original bleibt" "hat 'FT auf sich selbst 0' && hat 'FT Original 22 '"
}
f_bild() {
  ZYL=130 GRAFIK=VESA1024 disk "FEHLTEST.EXE VESA1024.DRV" "A:\\RD2\\FEHLTEST.EXE F" "A:\\RD2\\FEHLTEST.EXE Q"
  python3 -I -c "open('$T/g.dat','wb').write(bytes(12000000))"; mcopy -i $C $T/g.dat ::/GROSS.DAT; mmd -i $C ::/ZIEL; rm $T/g.dat
  qem 200; W "FT beendet" 1 400; wait $P
  pr "Fuellen bei 1024x768 ohne Luecken" "hat 'FT Fuellen: Punkte, leer 2944 0'"
  pr "Linie von -30000 bis 30000 und hohes Vieleck" "hat 'FT Linie: Punkte 42 ' && hat 'FT Vieleck innen, aussen 1 0'"
  pr "RD2 beenden waehrend einer Kopie: Kopie bricht ab, RD2 endet" "hat 'FT ExitRD' && hat 'FT beendet 0'"
}
f_setup() {
  HAKEN=1 disk "RDSETUP.EXE LEER.EXE" "A:\\RD2\\RDSETUP.EXE A:\\PAKET\\SETUP.INF"
  paket; mcopy -i $I out/LEER.EXE ::/PAKET/; kaputt PAKET/DATEN.DAT 30; mmd -i $C ::/PAK; mcopy -i $C $T/alt ::/PAK/DATEN.DAT
  printf '[Paket]\r\nName=Testpaket\r\nZiel=C:\\PAK\r\nProgramm=LEER.EXE\r\n[Dateien]\r\n1=LEER.EXE\r\n2=DATEN.DAT\r\n' > $T/s.inf; mcopy -i $I $T/s.inf ::/PAKET/SETUP.INF
  qem 90; W "RDSETUP: Paket"; sleep 3; for i in 1 2 3 4 5 6 7 8; do Q "sendkey ret"; sleep 2; done; Q "sendkey esc" sleep1 "sendkey esc"; sleep 2; Q quit; wait $P
  inhalt $C PAK/DATEN.DAT; pr "RDSETUP mit Lesefehler: nicht als installiert gemeldet, alte Datei ganz" "! hat 'RDSETUP: installiert' && cmp -s $T/ist $T/alt"
}
f_shell() {
  HAKEN=1 disk "RDSHELL.EXE" "A:\\RD2\\RDSHELL.EXE T A:\\SK.TXT"
  paket; kaputt PAKET/DATEN.DAT 5; mcopy -i $C $T/alt ::/DATEN.DAT; seq 3000 > $T/GANZ.TXT; mcopy -i $I $T/GANZ.TXT ::/PAKET/
  printf '%s\r\n' 'copy a:\paket\daten.dat c:\daten.dat' 'copy a:\paket\ganz.txt c:\langername.text' 'type a:\paket\daten.dat' 'echo fertig' > $T/sk.txt; mcopy -i $I $T/sk.txt ::/SK.TXT
  qem 120; wait $P
  inhalt $C DATEN.DAT; pr "DOS-Fenster COPY mit Lesefehler: gemeldet, vorhandene Datei bleibt" "[ \$(tr -d '\r' < $S | grep -ac 'RDSHELL: | Lese- oder Schreibfehler') -ge 1 ] && cmp -s $T/ist $T/alt"
  pr "DOS-Fenster TYPE meldet den Lesefehler" "[ \$(tr -d '\r' < $S | grep -ac 'RDSHELL: | Lese- oder Schreibfehler') = 2 ]"
  inhalt $C LANGERNA.TEX; pr "DOS-Fenster kuerzt Namen wie DOS (8.3)" "cmp -s $T/ist $T/GANZ.TXT"
}
f_optionen() {   # $1: Haken 1/0
  for h in 1 0; do
    [ $h = 1 ] && export HAKEN=1 || unset HAKEN
    disk "OPTIONEN.EXE" "/VGA A:\\RD2\\OPTIONEN.EXE T7 A:\\T1\\"
    { printf 'FILES=30\r\nDEVICE=A:\\HIMEM.SYS\r\n'; for i in $(seq 40); do printf 'REM Zeile %d\r\n' $i; done; printf 'SHELL=A:\\COMMAND.COM /P\r\n'; } > $T/CONFIG.SYS
    mmd -i $I ::/T1; printf x > $T/x.com; mcopy -i $I $T/CONFIG.SYS ::/T1/; mcopy -i $I $T/x.com ::/T1/COMMAND.COM; [ $h = 0 ] || kaputt T1/CONFIG.SYS 0
    qem 90; W "OPTIONEN: bereit"; sleep 3; Q "sendkey ctrl" sleep0.4 "sendkey alt-s" sleep0.6 "sendkey ret"; sleep 5; Q "sendkey ret" sleep1 "sendkey esc" sleep1 "sendkey esc"; sleep 2; Q quit; wait $P
    inhalt $I T1/CONFIG.SYS
    if [ $h = 1 ]; then pr "Optionen, CONFIG.SYS unlesbar: bleibt unveraendert, kein Erfolg gemeldet" "cmp -s $T/ist $T/CONFIG.SYS && ! hat 'OPTIONEN: gespeichert, Fehler 0x0*$'"
    else pr "Optionen, neue SHELL-Zeile mit Leerzeichen hinter /P, alte Zeilen bleiben" "tr -d '\r' < $T/ist | grep -q '^SHELL=.*RD2.EXE /P .*SHELL.EXE' && grep -q 'Zeile 40' $T/ist"; fi
  done; unset HAKEN
}
tipp() { local s=$1 i c; for ((i = 0; i < ${#s}; i++)); do c=${s:i:1}; [ "$c" = . ] && c=dot; Q "sendkey $c"; done; }
f_editor() {
  disk "RDEDIT.EXE NOTIZ.EXE" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\GROSS.TXT" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\CTRLZ.TXT"
  python3 -I -c "
open('$T/GROSS.TXT','w',newline='').write(''.join('Zeile %d: Text zum Fuellen\r\n'%i for i in range(1,8501)))
open('$T/CTRLZ.TXT','w',newline='').write('vorn\r\n\x1ahinten\r\nEnde')"; mcopy -i $C $T/GROSS.TXT $T/CTRLZ.TXT ::/
  M=16 qem 240; W "RDEDIT: bereit"; sleep 3   # 1: gekuerzt geladen, Datei > Speichern unter, gleicher Name, nur mit Tasten
  Q "sendkey alt-d"; sleep 1.5; Q "screendump $T/e1.ppm" "sendkey u"; sleep 3; Q "screendump $T/e2.ppm" "sendkey ret"; sleep 3; Q "screendump $T/e3.ppm" "sendkey ret"; sleep 6; Q "sendkey ret"; sleep 3; Q "sendkey alt-f4"; W "RDEDIT: bereit" 2 40 >/dev/null || { Q "sendkey esc" sleep1.5 "sendkey esc"; W "RDEDIT: bereit" 2; }; sleep 3
  # 2: Text hinter Strg+Z
  W "RDEDIT: bereit" 2; sleep 3; Q "sendkey x"; sleep 0.5; Q "sendkey ctrl-s"; W "RDEDIT: gespeichert" 1 20; Q "screendump $T/e4.ppm"; sleep 1; Q "sendkey alt-f4"; sleep 4
  kill -0 $P 2>/dev/null && { Q "sendkey esc"; sleep 3; Q quit; }; wait $P
  inhalt $C GROSS.TXT; pr "Editor: Alt+D und Menue mit Tasten, gekuerzter Text ersetzt die Datei nicht" "hat 'RDEDIT: gekuerzt, nicht ersetzt' && cmp -s $T/ist $T/GROSS.TXT"
  inhalt $C CTRLZ.TXT; pr "Editor: Text hinter Strg+Z bleibt beim Speichern" "[ \"\$(od -An -c $T/ist | tr -d ' \n')\" = 'xvorn\r\n032hinten\r\nEnde' ]"
}
f_aus() {        # alles markieren, ausschneiden (zu gross fuer die Ablage), ein Zeichen tippen waere Ersetzen: gleich speichern
  disk "RDEDIT.EXE" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\LANG.TXT"
  python3 -I -c "open('$T/LANG.TXT','w',newline='').write(''.join('Zeile %05d: wichtiger Text, der bleiben soll\r\n'%i for i in range(2100)))"; mcopy -i $C $T/LANG.TXT ::/
  M=16 qem 120; W "RDEDIT: bereit"; sleep 3; Q "sendkey ctrl-a"; sleep 2; Q "sendkey ctrl-x"; sleep 6; Q "screendump $T/e5.ppm" "sendkey ctrl-s"; W "RDEDIT: gespeichert" 1 40; sleep 1; Q quit; wait $P
  inhalt $C LANG.TXT; pr "Editor: Strg+X ohne Platz in der Ablage loescht nichts" "hat 'RDEDIT: gespeichert' && cmp -s $T/ist $T/LANG.TXT"
}
f_ersetzen() {   # vorhandener Name, "Ersetzen?" mit Eingabe: frueher Ruecksprungstapel zu klein, Programm oder RD2 weg
  for p in RDEDIT NOTIZ; do
    FMT=1440 disk "$p.EXE" "/VGA A:\\RD2\\$p.EXE T"; mcopy -i $I $T/alt ::/BRIEF.TXT; mcopy -i $I $T/alt ::/RD2/BRIEF.TXT
    M=4 qem 90; W "$p: bereit"; sleep 3; tipp hi; sleep 0.5; [ $p = RDEDIT ] && Q "sendkey ctrl-s" || { Q "sendkey alt-d"; sleep 1.5; Q "sendkey u"; }; sleep 4
    Q "sendkey end"; for i in $(seq 24); do Q "sendkey backspace"; done; tipp brief.txt; Q "sendkey ret"; sleep 4; Q "screendump $T/$p.ppm" "sendkey ret"
    W "$p: gespeichert" 1 40; sleep 1; Q "sendkey alt-f4"; sleep 3; Q quit; wait $P
    pr "$p: Speichern unter vorhandenem Namen, Ersetzen? mit Eingabe" "hat '$p: gespeichert' && ! hat 'Modul nicht ladbar' && { [ \"\$(mtype -i $I ::/BRIEF.TXT)\" = hi ] || [ \"\$(mtype -i $I ::/RD2/BRIEF.TXT)\" = hi ]; }"
  done
}
f_zip() {        # Archiv > Neu auf ein vorhandenes, nur mit Tasten
  disk "RDZIP.EXE" "/VGA A:\\RD2\\RDZIP.EXE"; mcopy -i $I $T/alt ::/NEU.ZIP; mcopy -i $I $T/alt ::/RD2/NEU.ZIP
  M=4 qem 90; W "Oberflaeche\|RDZIP\|bereit" 1 30 >/dev/null; sleep 12; Q "sendkey ctrl-n"; sleep 4; Q "screendump $T/z1.ppm" "sendkey ret"; sleep 4; Q "screendump $T/z2.ppm" "sendkey ret"; sleep 4
  Q "screendump $T/z3.ppm" "sendkey alt-f4"; W "Speicher vollstaendig" 1 20; Q quit; wait $P
  pr "RDZIP: neues Archiv unter vorhandenem Namen, Ersetzen? mit Eingabe, RD2 laeuft weiter" "hat 'Speicher vollstaendig' && ! hat 'Modul nicht ladbar' && { [ \"\$(gr $I NEU.ZIP)\" = 0 ] || [ \"\$(gr $I RD2/NEU.ZIP)\" = 0 ]; }"
}
f_ini() {        # RD2SETUP /AUTO mit grosser RD2.INI
  SETUP=1 disk "RD2SETUP.EXE" "LEER"; printf '@echo off\nA:\\RD2\\RD2SETUP.EXE /AUTO > A:\\OUT.TXT\nif errorlevel 1 echo FEHLERCODE >> A:\\OUT.TXT\nA:\\FDAPM.COM POWEROFF\n' > $T/ae.txt
  [ -z "$ALTBAU" ] || mcopy -o -i $I $ALTBAU/RD2SETUP.EXE ::/RD2/
  mcopy -o -i $I $T/ae.txt ::/AUTOEXEC.BAT
  { printf '[System]\r\nGrafik=CGA\r\nSound=SPEAKER\r\nMaus=KEINE\r\nNetz=KEIN\r\n[Lang]\r\n'; for i in $(seq 400); do printf 'Wert%03d=abcdefgh\r\n' $i; done; } > $T/gross.ini; mcopy -o -i $I $T/gross.ini ::/RD2/RD2.INI
  qem 60; wait $P; mtype -i $I ::/OUT.TXT | tr -d '\r' > $T/out.txt; inhalt $I RD2/RD2.INI
  pr "RD2SETUP /AUTO, RD2.INI mit $(stat -c %s $T/gross.ini) Bytes: geschrieben, nichts verloren, oder Fehler gemeldet" "if cmp -s $T/ist $T/gross.ini; then grep -q FEHLERCODE $T/out.txt; else [ \$(tr -d '\r' < $T/ist | grep -c '^Wert.*=abcdefgh') = 400 ] && grep -q gespeichert $T/out.txt && ! grep -q FEHLERCODE $T/out.txt; fi"
}
f_dosart() {     # DOS-Programm laesst die Belegungsart "zuletzt passend" stehen
  disk "DOSTEST.EXE" "/VGA A:\\RD2\\DOSTEST.EXE A:\\BA.COM C:\\F.TXT"
  printf '\xb8\x01\x58\xbb\x02\x00\xcd\x21\xb8\x2a\x4c\xcd\x21' > $T/BA.COM; mcopy -i $I $T/BA.COM ::/
  qem 60; wait $P; pr "DOS-Programm mit Belegungsart 5801h: RD2 kommt zurueck" "hat 'Speicher vollstaendig'"
}
f_notiz() {      # zu grosse Datei im Notizblock: gekuerzt geladen, ersetzt das Original nicht
  disk "NOTIZ.EXE" "/VGA A:\\RD2\\NOTIZ.EXE T C:\\GROSS.TXT"
  python3 -I -c "open('$T/GROSS.TXT','w',newline='').write(''.join('Zeile %05d: wichtiger Text, der bleiben soll\r\n'%i for i in range(1500)))"; mcopy -i $C $T/GROSS.TXT ::/
  M=16 qem 90; W "NOTIZ: bereit"; sleep 4; Q "screendump $T/n0.ppm" "sendkey ret"; sleep 2; Q "sendkey end"; tipp x; sleep 1; Q "sendkey alt-d"; sleep 1.5; Q "sendkey u"; sleep 4; Q "screendump $T/n1.ppm" "sendkey ret"; sleep 4; Q "screendump $T/n2.ppm" "sendkey ret"; sleep 5; Q "screendump $T/n3.ppm" quit; wait $P
  inhalt $C GROSS.TXT; pr "Notizblock: gekuerzt geladene Datei bleibt beim Speichern ganz" "cmp -s $T/ist $T/GROSS.TXT"
}
f_schreiben() {  # Editor: Datei heisst selbst .$$$, fremde .$$$ daneben, Einfuegen laesst nichts weg; RD2.INI aus RD2.$$0
  disk "RDEDIT.EXE" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\X.\$\$\$" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\BRIEF.TXT" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\EIN.TXT" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\BREIT.TXT"
  python3 -I -c "
w=lambda n,s: open('$T/'+n,'w',newline='').write(s)
w('w1','selbst'); w('w2','brief'); w('w3','fremd'); w('w4','eins\r\nzwei\r\nabcdef\r\nEnde'); w('w5','0123456789'*25+'\r\nEnde')"
  mcopy -i $C $T/w1 '::/X.$$$'; mcopy -i $C $T/w2 ::/BRIEF.TXT; mcopy -i $C $T/w3 '::/BRIEF.$$$'; mcopy -i $C $T/w4 ::/EIN.TXT; mcopy -i $C $T/w5 ::/BREIT.TXT
  M=8 qem 200
  for i in 1 2; do W "RDEDIT: bereit" $i; sleep 3; Q "sendkey x"; sleep 0.4; Q "sendkey ctrl-s"; W "RDEDIT: gespeichert" $i 20; sleep 1; Q "sendkey alt-f4"; done
  # zwei Zeilen kopieren, mitten in "abcdef" einfuegen
  W "RDEDIT: bereit" 3; sleep 3; Q "sendkey shift-down" sleep0.3 "sendkey shift-down" sleep0.3 "sendkey ctrl-c" sleep0.5 "sendkey home" sleep0.2 "sendkey right" sleep0.2 "sendkey right" sleep0.2 "sendkey right" sleep0.3 "sendkey ctrl-v" sleep1 "sendkey ctrl-s"
  W "RDEDIT: gespeichert" 3 20; Q "screendump $T/s3.ppm"; sleep 1; Q "sendkey alt-f4"
  # fuenf Zeichen in eine volle Zeile einfuegen: der Rest kommt darunter, nichts geht verloren
  W "RDEDIT: bereit" 4; sleep 3; Q "sendkey shift-right" sleep0.2 "sendkey shift-right" sleep0.2 "sendkey shift-right" sleep0.3 "sendkey ctrl-c" sleep0.5 "sendkey right" sleep0.3 "sendkey ctrl-v" sleep1 "sendkey ctrl-s"
  W "RDEDIT: gespeichert" 4 20; Q "screendump $T/s4.ppm"; sleep 1; Q "sendkey alt-f4"; sleep 4; Q quit; wait $P
  inhalt $C 'X.$$$'; pr "Editor: Datei mit Endung .\$\$\$ bleibt beim Speichern erhalten" "[ \"\$(cat $T/ist)\" = xselbst ]"
  inhalt $C BRIEF.TXT; pr "Editor: gespeichert, fremde BRIEF.\$\$\$ bleibt" "[ \"\$(cat $T/ist)\" = xbrief ] && inhalt $C 'BRIEF.\$\$\$' && [ \"\$(cat $T/ist)\" = fremd ]"
  inhalt $C EIN.TXT; pr "Editor: zwei Zeilen mitten in eine Zeile eingefuegt" "[ \"\$(tr -d '\r' < $T/ist | tr '\n' '|')\" = 'eins|zwei|abceins|zwei|def|Ende' ]"
  inhalt $C BREIT.TXT; pr "Editor: Einfuegen in eine volle Zeile verliert nichts" "python3 -I -c \"
import re; t=open('$T/ist').read().replace('\r','').replace('\n',''); a='0123456789'*25; raise SystemExit(not (t.endswith('Ende') and len(t) >= len(a)+4+0 and re.sub('[^0-9]','',t).count('0123456789') >= 24 and t.replace('Ende','').endswith(a[4:])))\""
}
f_retten() {     # Ausfall mitten im sicheren Speichern: nur RD2.$$0 und RD2.$$$ da
  disk "LEER.EXE" "A:\\RD2\\LEER.EXE"; mtype -i $I ::/RD2/RD2.INI > $T/r.ini; printf '[Eigenes]\r\nWert=bleibt\r\n' >> $T/r.ini; mdel -i $I ::/RD2/RD2.INI; mcopy -i $I $T/r.ini '::/RD2/RD2.$$0'; printf halb > $T/halb; mcopy -i $I $T/halb '::/RD2/RD2.$$$'
  qem 60; wait $P; inhalt $I RD2/RD2.INI; pr "RD2.INI kommt aus RD2.\$\$0 zurueck, RD2.\$\$\$ weg" "cmp -s $T/ist $T/r.ini && ! mdir -b -i $I '::/RD2/RD2.\$\$\$' >/dev/null 2>&1"
}
f_copy() {       # DOS-Fenster: auf sich selbst (nur eine Meldung), ins Geraet, Platte voll
  disk "RDSHELL.EXE" "A:\\RD2\\RDSHELL.EXE T A:\\SK.TXT"
  seq 3000 > $T/GANZ.TXT; printf 'alte gute Fassung' > $T/alt; mcopy -i $I $T/GANZ.TXT ::/; mcopy -i $C $T/alt ::/VOLL.TXT; dd if=/dev/zero of=$T/fuell bs=1024 count=20000 2>/dev/null; mcopy -i $C $T/fuell ::/FUELL.DAT 2>/dev/null; python3 -I -c "
import subprocess
n=int(''.join(c for c in subprocess.run(['mdir','-i','$C','::/'],capture_output=True,text=True).stdout.splitlines()[-2].split('bytes')[0] if c.isdigit())); open('$T/fuell','wb').write(bytes(max(0,n-6000)))"; mcopy -i $C $T/fuell ::/FUELL.DAT
  printf '%s\r\n' 'copy a:\ganz.txt a:\ganz.txt' 'copy a:\ganz.txt prn' 'copy a:\ganz.txt c:\voll.txt' 'echo fertig' > $T/sk.txt; mcopy -i $I $T/sk.txt ::/SK.TXT
  rm -f $QMON $T/lpt.txt; timeout 120 qemu-system-i386 -m 8 -vga std -display none -no-reboot -drive file=$I,format=raw,if=floppy,index=0 -drive file=$H,format=raw,if=ide,index=0 -boot a -serial file:$S -parallel file:$T/lpt.txt >/dev/null 2>&1; tr -d '\r' < $S | grep -a 'RDSHELL: |' > $T/sh.txt
  inhalt $I GANZ.TXT; pr "COPY auf sich selbst: Datei bleibt, keine Meldung 'nicht gefunden'" "cmp -s $T/ist $T/GANZ.TXT && ! grep -q 'nicht gefunden' $T/sh.txt"
  pr "COPY nach PRN druckt" "cmp -s $T/lpt.txt $T/GANZ.TXT"
  inhalt $C VOLL.TXT; pr "COPY auf volle Platte: gemeldet, vorhandene Datei bleibt, kein Rest" "grep -qi 'voll' $T/sh.txt && cmp -s $T/ist $T/alt && ! mdir -b -i $C '::/VOLL.\$\$\$' >/dev/null 2>&1"
}
f_platzmangel() {   # Dateiauftraege (Dateimanager, RDKOPIE), Ziel hat nur 6000 Bytes frei: vorhandene Dateien und die Quelle bleiben, keine Reste
  disk "FEHLTEST.EXE" "A:\\RD2\\FEHLTEST.EXE K" "A:\\RD2\\FEHLTEST.EXE L" "A:\\RD2\\FEHLTEST.EXE Z"
  paket; mcopy -i $C $T/alt ::/DATEN.DAT; mmd -i $C ::/ZIEL; python3 -I -c "
import zipfile,random; random.seed(2); open('$T/DATEN.DAT','wb').write(random.randbytes(40000))
z=zipfile.ZipFile('$T/P.ZIP','w'); z.writestr('ALT.TXT','alt'); z.close()"; mcopy -o -i $I $T/DATEN.DAT ::/PAKET/; mcopy -i $C $T/P.ZIP ::/
  python3 -I -c "
import subprocess
n=int(''.join(c for c in subprocess.run(['mdir','-i','$C','::/'],capture_output=True,text=True).stdout.splitlines()[-2].split('bytes')[0] if c.isdigit())); open('$T/fuell','wb').write(bytes(n-6000))"; mcopy -i $C $T/fuell ::/FUELL.DAT
  mdir -b -i $C -/ ::/ > $T/vorher.txt; qem 120; wait $P; mdir -b -i $C -/ ::/ > $T/nachher.txt
  inhalt $C DATEN.DAT; pr "Kopieren auf volle Platte beim Ersetzen: gemeldet, vorhandene Datei bleibt" "hat 'FT kopieren 0' && cmp -s $T/ist $T/alt"
  inhalt $I PAKET/DATEN.DAT; pr "Verschieben auf volle Platte: gemeldet, Quelle ganz" "hat 'FT verschieben 0' && cmp -s $T/ist $T/DATEN.DAT"
  inhalt $C P.ZIP; pr "Packen auf volle Platte: gemeldet, vorhandenes Archiv unveraendert" "hat 'FT packen 0' && cmp -s $T/ist $T/P.ZIP"
  pr "keine halben Dateien und Reste auf der Platte" "[ -s $T/vorher.txt ] && cmp -s $T/vorher.txt $T/nachher.txt"
}
f_muell() {      # Papierkorb bei voller Platte
  disk "FEHLTEST.EXE" "/VGA A:\\RD2\\FEHLTEST.EXE P"; printf 'x' > $T/x; mcopy -i $C $T/x ::/WEG.TXT
  python3 -I -c "
import subprocess
n=int(''.join(c for c in subprocess.run(['mdir','-i','$C','::/'],capture_output=True,text=True).stdout.splitlines()[-2].split('bytes')[0] if c.isdigit())); open('$T/fuell','wb').write(bytes(n))"; mcopy -i $C $T/fuell ::/FUELL.DAT
  qem 60; W "FT Datei"; sleep 4; Q "screendump $T/m1.ppm" "sendkey tab" sleep0.4 "sendkey ret"; W "FT Ende" 1 30; wait $P
  pr "Muell bei voller Platte: still ein Fehler, Datei bleibt; nach Rueckfrage geloescht" "hat 'FT muell still 0' && [ \"\$(tr -d '\r' < $S | grep -a 'FT Datei' | tr '\n' ,)\" = 'FT Datei 1 0,FT Datei 999999 0,' ]"
}
f_meldung() {    # MsgBox zweier Programme, Programm endet mit offenem Dialog
  GRAFIK=VGA disk "FEHLTEST.EXE" "/VGA A:\\RD2\\FEHLTEST.EXE B" "/VGA A:\\RD2\\FEHLTEST.EXE D"
  qem 150; W "FT Kind"; sleep 1; Q "screendump $T/b1.ppm"; sleep 5; Q "screendump $T/b2.ppm" "sendkey ret"; W "FT zu"; sleep 2; Q "screendump $T/b3.ppm"; sleep 1; Q "sendkey ret"
  W "FT Bild" 1 200; sleep 2; Q "screendump $T/b4.ppm"; sleep 5; Q "screendump $T/b5.ppm" "sendkey ret"; W "FT zu" 2; sleep 2; Q "screendump $T/b6.ppm"; W "FT Ende" 2 60; Q quit; wait $P
  pr "zwei Meldungen zugleich: jede behaelt ihren Text" "! cmp -s $T/b1.ppm $T/b2.ppm && python3 -I test/dfehl_text.py $T/b1.ppm $T/b3.ppm"
  pr "Programm mit offenem Dialog beendet: Hintergrund danach richtig" "! cmp -s $T/b4.ppm $T/b5.ppm && cmp -s $T/b4.ppm $T/b6.ppm"
}
f_ausfall() {    # Rechner geht aus, waehrend eine Datei in ein vorhandenes Archiv kommt: das alte bleibt lesbar
  ZYL=130 disk "FEHLTEST.EXE" "A:\\RD2\\FEHLTEST.EXE A"
  python3 -I -c "
import zipfile,random; random.seed(1); open('$T/g.dat','wb').write(random.randbytes(9000000))
z=zipfile.ZipFile('$T/ALT.ZIP','w')
for i in range(40): z.writestr('DATEI%02d.TXT'%i,'Inhalt %d'%i)
z.close()"; mcopy -i $C $T/g.dat ::/GROSS.DAT; mcopy -i $C $T/ALT.ZIP ::/; rm $T/g.dat
  qem 90; W "RDPACK.MOD"; sleep ${NACH:-5}; pr "Packen laeuft noch" "! hat 'FT dazu'"; Q quit; wait $P
  inhalt $C ALT.ZIP; pr "Ausfall beim Hinzufuegen: altes Archiv ganz" "python3 -I -c \"import zipfile; z=zipfile.ZipFile('$T/ist'); raise SystemExit(z.testzip() is not None or len(z.namelist()) != 40)\" 2>/dev/null"
}
f_modul() {      # Modul nicht ladbar (andere Diskette): Meldung, mit der richtigen geht es weiter. Der eigene Kern hat immer XMS, dort kommt das Modul nie von der Diskette: FreeDOS
  M=1; KERN32= disk "RDEDIT.EXE" "/VGA A:\\RD2\\RDEDIT.EXE T"; mformat -C -f 1440 -i $T/leer.img ::
  sed -i '/HIMEM/d' $T/ae.txt; qem 120; W "RDEDIT: bereit"; sleep 3; Q "change floppy0 $T/leer.img"; sleep 1; Q "sendkey ctrl-o"; W "Bitte Diskette" 1 30; Q "sendkey esc"; W "nicht ladbar" 1 30; sleep 1; Q "screendump $T/mo1.ppm" "change floppy0 $I raw"; sleep 1; Q "sendkey ret"; sleep 4; Q "screendump $T/mo2.ppm" "sendkey esc"; sleep 2; Q "sendkey alt-f4"; W "Speicher vollstaendig" 1 40; Q quit; wait $P; unset M
  pr "Modul nicht ladbar: Meldung, nach Diskettenwechsel weiter, kein Abbruch" "hat 'Modul nicht ladbar' && hat 'Speicher vollstaendig' && ! hat 'beendet (Kill)'"
}
f_unlesbar() {   # Editor bekommt einen Ordner statt einer Datei: Meldung, nicht als leere neue Datei (Speichern gesperrt)
  disk "RDEDIT.EXE" "/VGA A:\\RD2\\RDEDIT.EXE T C:\\ORDNER"; mmd -i $C ::/ORDNER
  qem 90; sleep 25; Q "screendump $T/u1.ppm"; Q "sendkey ret"; sleep 2; Q "screendump $T/u2.ppm" "sendkey x" "sendkey ctrl-s"; sleep 3; Q "screendump $T/u3.ppm"; Q quit; wait $P
  pr "Editor: nicht zu oeffnende Datei gilt nicht als leere neue" "hat 'RDEDIT: geladen, nur lesen'"
}
f_schutz() {     # RD2.INI auf schreibgeschuetzter Diskette: Hinweis, RD2 laeuft weiter
  disk "OPTIONEN.EXE" "/VGA A:\\RD2\\OPTIONEN.EXE T7 A:\\T1\\"; mmd -i $I ::/T1; printf 'FILES=30\r\n' > $T/CONFIG.SYS; mcopy -i $I $T/CONFIG.SYS ::/T1/
  rm -f $QMON; timeout 90 qemu-system-i386 -m 8 -vga std -display none -no-reboot -drive file=$I,format=raw,if=floppy,index=0,readonly=on -drive file=$H,format=raw,if=ide,index=0 -boot a -serial file:$S -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & P=$!
  W "OPTIONEN: bereit"; sleep 3; Q "sendkey spc" sleep0.5 "sendkey alt-s" sleep0.6 "sendkey ret"; sleep 6; Q "screendump $T/s1.ppm"; Q quit; wait $P
  pr "RD2.INI schreibgeschuetzt: Hinweis" "hat 'RD2.INI nicht gespeichert'"
}
f_setupfehler() {  # RD2SETUP im Textmodus ueber eine vorhandene Fassung, Lesefehler in RDCTL.MOD: die alte Datei bleibt
  rm -f $I $H $S; : > $S; printf '@echo off\r\nA:\\HOOK.COM\r\nA:\\RD2\\RD2SETUP.EXE\r\nA:\\FDAPM.COM POWEROFF\r\n' | tr -d '\r' > $T/ae.txt
  FMT=1440 NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ')" SETUP=1 bash tools/mkdisk.sh $I $T/ae.txt >/dev/null || exit 1
  [ -z "$ALTBAU" ] || for z in $(mdir -b -i $I ::/RD2/ | sed 's#.*/##'); do [ -f $ALTBAU/$z ] && mcopy -o -i $I $ALTBAU/$z ::/RD2/; done
  kaputt RD2/RDCTL.MOD 6; bash tools/mkhd.sh $H; mmd -i $C ::/RD2 ::/RD2/SYSTEM; printf 'alte gute Fassung' > $T/alt; mcopy -i $C $T/alt ::/RD2/SYSTEM/RDCTL.MOD
  qem 400; for i in $(seq 60); do timeout 9 python3 -I test/qemu/qmon.py text 2>/dev/null | grep -q Einrichtung && break; sleep 1; done
  printf "" > $T/scr0.txt; Q "sendkey t" sleep1 "sendkey ret"; g=; for i in $(seq 40); do sleep 3; timeout 9 python3 -I test/qemu/qmon.py text > $T/scr.txt 2>/dev/null; if grep -q "noch einmal, Esc" $T/scr.txt; then Q "sendkey esc"; elif grep -q "einlegen: Enter\|CONFIG.SYS angelegt" $T/scr.txt; then break; elif [ -z "$g" ] && grep -q "(F)ail" $T/scr.txt; then g=1; Q "sendkey f"; fi; done; Q quit; wait $P
  inhalt $C RD2/SYSTEM/RDCTL.MOD; pr "RD2SETUP mit Lesefehler: vorhandene Datei bleibt" "cmp -s $T/ist $T/alt"
}
[ $# -gt 0 ] || set -- kopie rest bild setup shell optionen editor aus ersetzen zip ini dosart notiz schreiben retten copy platzmangel muell meldung ausfall modul unlesbar schutz setupfehler
for f in "$@"; do f_$f; done
[ $F = 0 ] && echo "datenfehler: alles ok" || echo "datenfehler: FEHLER"; exit $F
