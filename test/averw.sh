#!/bin/bash
# Softwareverwaltung RD2AVERW (RDP-Pakete, 08.12.2026), QEMU 486 mit Festplatte, RD2 von Diskette (A:\RD2):
# 1. A:\TESTAPP.RDP im Testmodus installieren: Vorgabeziel A:\RD2\RD2APPS\TESTAPP, nur Dateien laut [Dateien]
#    (Ordner DATEN\ mit Unterordner, EXTRA.TXT nicht), INSTALL.INI dabei, RD2AVERW.INI, Symbol in APPS2SYM.DAT.
# 2. Zweites Paket ZWEI mit [Einstellungen] Basis=C:\APPS -> C:\APPS\ZWEI; Liste hat 2 Eintraege.
# 3. Kaputte Pakete: ohne INSTALL.INI, Startprogramm fehlt -> abgelehnt, nichts installiert.
# 4. Shell: Menue RD2-Programme (Alt+R, Eingabe) startet TESTAPP (LEER.EXE meldet sich auf COM1); Symbol aus APPS2SYM.DAT.
# 5. /M TESTAPP C:\SPIELE\TESTAPP: Dateien auf C:, alter Ordner weg, Ordner/Programm in der INI neu.
# 6. /D TESTAPP: Ordner weg, Symbol weg, Liste 1=ZWEI, Abschnitt [TESTAPP] weg; ZWEI erneut installieren = ersetzen.
# 7. Kein Datenverlust: a) Ziel C:\APPS\KAPCRC mit PROBE.TXT ist schon da, Paket beschaedigt -> PROBE.TXT bleibt
#    b) ZWEI durch ein beschaedigtes Paket ersetzen  c) ZWEI ersetzen, Zieldialog mit Esc abbrechen -> alte Fassung unversehrt
#    d) heiles Paket in nicht leeren Ordner -> abgelehnt, Dateien unveraendert  e) vorhandener leerer Ordner ist erlaubt
#    f) Ersetzen in einen Unterordner der alten Fassung -> abgelehnt  g) ZWEI.ALT gibt es schon -> Meldung, nichts geaendert
#    h) Ersetzen in denselben Ordner  i) in einen anderen Ordner -> kein alter Ordner, kein .ALT  j) altes Symbol verschwindet
#    k) l) Ersetzen und Verschieben, waehrend sich RD2AVERW.INI nicht schreiben laesst -> alte Fassung bleibt, wo sie war.
cd "$(dirname "$0")/.."
IMG=obj/averw.img; HD=obj/averw_hd.img; SER=obj/averw_com1.txt; SOCK=/tmp/qmon_averw.sock; F=0
Q="python3 test/qemu/qmon.py"; export QMON=$SOCK; C="-i $HD@@32256"
pruef() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
waitn() { for i in $(seq ${2:-150}); do grep -aq "$1" $SER 2>/dev/null && return 0; sleep 0.4; done; echo "FEHLER: warte vergeblich auf '$1'"; return 1; }
start() {   # $1 = Befehlszeile hinter RD2.EXE
  printf '@echo off\r\nA:\\RD2\\RD2.EXE /NOMAUS %s\r\nA:\\FDAPM.COM POWEROFF\r\n' "$1" > obj/ae_averw.txt; mcopy -o -i $IMG obj/ae_averw.txt ::/AUTOEXEC.BAT
  rm -f $SOCK $SER; touch $SER
  timeout 200 qemu-system-i386 -cpu 486 -m 4 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 \
    -drive file=$HD,format=raw,index=0,media=disk -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 &
  QP=$!
}
ende() { for i in $(seq ${1:-120}); do kill -0 $QP 2>/dev/null || break; sleep 0.5; done; kill $QP 2>/dev/null; wait $QP 2>/dev/null; L=$(tr -d '\r' < $SER); }
lauf() { start "$1"; ende; }
ini() { mtype -i $IMG ::/RD2/RD2AVERW.INI 2>/dev/null | tr -d '\r'; }
printf '@echo off\r\n' > obj/ae_averw.txt
NUR="$(awk '$4=="S"{print $1}' tools/budget.txt | tr '\n' ' ') RD2AVERW.EXE LEER.EXE" FMT=720 bash tools/mkdisk.sh $IMG obj/ae_averw.txt >/dev/null 2>&1 || { echo "FEHLER: mkdisk.sh"; exit 1; }
printf '[System]\r\nGrafik=VGA\r\nSound=SPEAKER\r\nNetz=KEIN\r\n3D=KEINE\r\nMaus=KEINE\r\n' > obj/averw_rd2.ini; mcopy -o -i $IMG obj/averw_rd2.ini ::/RD2/RD2.INI
bash tools/mkhd.sh $HD >/dev/null
# Pakete bauen
P=obj/averw_pak; rm -rf $P; mkdir -p $P/a/DATEN/SUB $P/b $P/c $P/d
cp out/LEER.EXE $P/a/TESTAPP.EXE; printf 'Werte\r\n' > $P/a/DATEN/WERTE.DAT; printf 'Tief\r\n' > $P/a/DATEN/SUB/TIEF.DAT
printf 'nicht mitkopieren\r\n' > $P/a/EXTRA.TXT; printf 'Lies mich\r\n' > $P/a/LIESMICH.TXT
cp apps/averw/beispiel/GRUSS.TXT $P/a/TESTAPP.TXT; cp apps/averw/beispiel/GRUSS_C.TXT $P/a/TESTAPP_C.TXT
printf '[Paket]\r\nName=Testanwendung\r\nKurzname=TESTAPP\r\nVersion=1.0\r\nHersteller=RD2-Test\r\nProgramm=TESTAPP.EXE\r\nSymbol=TESTAPP.RDB\r\nPlatz=40 KB\r\n[Voraussetzungen]\r\nCPU=386\r\nGrafik=VGA\r\nFarben=256\r\nKlang=1\r\n[Dateien]\r\n1=TESTAPP.EXE\r\n2=LIESMICH.TXT\r\n3=DATEN\\\r\n' > $P/a/INSTALL.INI
python3 tools/mkrdp.py obj/TESTAPP.RDP $P/a >/dev/null || F=1
cp out/LEER.EXE $P/b/ZWEI.EXE
printf '[Paket]\r\nName=Zweite Anwendung\r\nKurzname=ZWEI\r\nVersion=2.0\r\nHersteller=RD2-Test\r\nProgramm=ZWEI.EXE\r\n[Dateien]\r\n1=*\r\n' > $P/b/INSTALL.INI
python3 tools/mkrdp.py obj/ZWEI.RDP $P/b >/dev/null || F=1
python3 - $P <<'PY'
import zipfile, sys
p = sys.argv[1]
with zipfile.ZipFile("obj/OHNEINI.RDP", "w", zipfile.ZIP_DEFLATED) as z: z.writestr("X.EXE", b"MZ")
with zipfile.ZipFile("obj/OHNEPRG.RDP", "w", zipfile.ZIP_DEFLATED) as z:
    pass
with zipfile.ZipFile("obj/GROSS.RDP", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("INSTALL.INI", "[Paket]\r\nName=Gross\r\nKurzname=GROSS\r\nProgramm=G.EXE\r\nPlatz=500 MB\r\n[Voraussetzungen]\r\nCPU=286\r\n[Dateien]\r\n1=*\r\n"); z.writestr("G.EXE", "x")
with zipfile.ZipFile("obj/OHNEPRG.RDP", "a", zipfile.ZIP_DEFLATED) as z:
    z.writestr("INSTALL.INI", "[Paket]\r\nName=Kaputt\r\nKurzname=KAPUTT\r\nProgramm=FEHLT.EXE\r\n[Dateien]\r\n1=*\r\n"); z.writestr("DA.TXT", "x")
PY
for r in TESTAPP ZWEI OHNEINI OHNEPRG GROSS; do mcopy -o -i $IMG obj/$r.RDP ::/; done

# ---- 1. installieren (Vorgabeziel) ----
lauf 'A:\RD2\RD2AVERW.EXE T A:\TESTAPP.RDP'
pruef "Platzbedarf aus INSTALL.INI: 40 KB" "echo \"\$L\" | grep -q 'RD2AVERW: Platz 40 KB'"
pruef "Voraussetzungen: Klangkarte fehlt (Lautsprecher), 386 erfuellt (Grafik ohne Schirm nicht pruefbar), trotzdem installiert" "echo \"\$L\" | grep -q 'RD2AVERW: Voraussetzungen fehlen: Klangkarte\$' && echo \"\$L\" | grep -q 'RD2AVERW: Voraussetzungen ab 386, Grafik VGA, 256 Farben, Klangkarte'"
pruef "Protokoll: Paket gelesen, 5 Dateien installiert" "echo \"\$L\" | grep -q 'RD2AVERW: Anwendung TESTAPP' && echo \"\$L\" | grep -q 'RD2AVERW: installiert 0x00000005'"
for f in TESTAPP.EXE LIESMICH.TXT INSTALL.INI DATEN/WERTE.DAT DATEN/SUB/TIEF.DAT; do pruef "installiert: RD2APPS/TESTAPP/$f" "mdir -i $IMG ::/RD2/RD2APPS/TESTAPP/$f >/dev/null 2>&1"; done
pruef "nicht unter [Dateien]: EXTRA.TXT bleibt weg" "! mdir -i $IMG ::/RD2/RD2APPS/TESTAPP/EXTRA.TXT >/dev/null 2>&1"
pruef "Symboldatei TESTAPP.RDB nicht in [Dateien]: nicht im Ordner" "! mdir -i $IMG ::/RD2/RD2APPS/TESTAPP/TESTAPP.RDB >/dev/null 2>&1"
mcopy -o -i $IMG ::/RD2/RD2APPS/TESTAPP/DATEN/SUB/TIEF.DAT obj/averw_tief.dat 2>/dev/null
pruef "Inhalt entpackt (DATEN/SUB/TIEF.DAT)" "cmp -s obj/averw_tief.dat $P/a/DATEN/SUB/TIEF.DAT"
ini > obj/averw_ini1.txt
pruef "RD2AVERW.INI: [Anwendungen] 1=TESTAPP" "grep -q '^1=TESTAPP' obj/averw_ini1.txt"
pruef "RD2AVERW.INI: Name, Version, Hersteller, Ordner, Programm, Symbol" "grep -q '^Name=Testanwendung' obj/averw_ini1.txt && grep -q '^Version=1.0' obj/averw_ini1.txt && grep -q '^Hersteller=RD2-Test' obj/averw_ini1.txt && grep -q '^Ordner=A:.RD2.RD2APPS.TESTAPP\$' obj/averw_ini1.txt && grep -q '^Programm=A:.RD2.RD2APPS.TESTAPP.TESTAPP.EXE' obj/averw_ini1.txt && grep -q '^Symbol=TESTAPP' obj/averw_ini1.txt"
mcopy -o -i $IMG ::/RD2/APPS2SYM.DAT obj/averw_sym1.dat 2>/dev/null
pruef "APPS2SYM.DAT: Eintrag TESTAPP Nr. 1 mit RDB1 (VGA + CGA)" "python3 -c \"
import struct,sys; d=open('obj/averw_sym1.dat','rb').read(); n,nr,l=d[:8],*struct.unpack('<HH',d[8:12])
sys.exit(not(n==b'TESTAPP\\\\0' and nr==1 and d[12:16]==b'RDB1' and len(d)==12+l and d.count(b'RDB1')==2))\""

# ---- 2. zweites Paket, Basis aus RD2AVERW.INI ----
ini > obj/averw_tmp.txt; printf '[Einstellungen]\r\nBasis=C:\\APPS\r\n' >> obj/averw_tmp.txt; sed 's/\r*$/\r/' obj/averw_tmp.txt > obj/averw_tmp2.txt; mcopy -o -i $IMG obj/averw_tmp2.txt ::/RD2/RD2AVERW.INI
lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEI.RDP'
pruef "ZWEI nach C:\\APPS\\ZWEI (Basis aus [Einstellungen])" "mdir $C ::/APPS/ZWEI/ZWEI.EXE >/dev/null 2>&1 && mdir $C ::/APPS/ZWEI/INSTALL.INI >/dev/null 2>&1"
ini > obj/averw_ini2.txt
pruef "Liste: 1=TESTAPP, 2=ZWEI; ZWEI ohne Symbol" "grep -q '^1=TESTAPP' obj/averw_ini2.txt && grep -q '^2=ZWEI' obj/averw_ini2.txt && grep -q '^Symbol=\$' obj/averw_ini2.txt"

pruef "ZWEI ohne Platz=: geschaetzt, keine Voraussetzungen" "echo \"\$L\" | grep -q 'RD2AVERW: Platz geschaetzt [0-9]* KB' && ! echo \"\$L\" | grep -q 'Voraussetzungen fehlen'"
# ---- 3. kaputte Pakete, zu wenig Platz ----
lauf 'A:\RD2\RD2AVERW.EXE T A:\GROSS.RDP'
pruef "500 MB auf C: (Basis C:\\APPS): Warnung zu wenig Platz (Testmodus: trotzdem), 286 erfuellt" "echo \"\$L\" | grep -q 'RD2AVERW: Platz 500 MB' && echo \"\$L\" | grep -q 'RD2AVERW: zu wenig Platz' && ! echo \"\$L\" | grep -q 'Voraussetzungen fehlen' && echo \"\$L\" | grep -q 'installiert 0x'"
lauf 'A:\RD2\RD2AVERW.EXE T /D GROSS'
pruef "GROSS wieder deinstalliert" "! mdir $C ::/APPS/GROSS >/dev/null 2>&1"
lauf 'A:\RD2\RD2AVERW.EXE T A:\OHNEINI.RDP'
pruef "ohne INSTALL.INI: abgelehnt" "echo \"\$L\" | grep -q 'RD2AVERW: Meldung .*INSTALL.INI fehlt' && ! echo \"\$L\" | grep -q 'installiert 0x'"
lauf 'A:\RD2\RD2AVERW.EXE T A:\OHNEPRG.RDP'
pruef "Startprogramm fehlt: abgelehnt, kein Ordner" "echo \"\$L\" | grep -q 'RD2AVERW: Meldung Das Startprogramm FEHLT.EXE' && ! mdir $C ::/APPS/KAPUTT >/dev/null 2>&1"
pruef "kein RD2AVTMP.INI liegen geblieben" "! mdir -i $IMG ::/RD2/RD2AVTMP.INI >/dev/null 2>&1"

# ---- 4. Shell: Menue RD2-Programme ----
start 'SHELL.EXE'
if waitn "SHELL: bereit"; then
  sleep 2; $Q "sendkey alt-r" >/dev/null 2>&1; sleep 1.5; $Q "sendkey ret" >/dev/null 2>&1
  waitn "LEER: Kern-API" 60
  sleep 1; $Q "sendkey alt-spc" >/dev/null 2>&1; sleep 1; $Q "sendkey b" >/dev/null 2>&1; sleep 1; $Q "sendkey alt-e" sleep0.5 "sendkey ret" >/dev/null 2>&1
fi
ende 40; kill $QP 2>/dev/null
pruef "Shell: Menue RD2-Programme startet TESTAPP" "echo \"\$L\" | grep -q 'SHELL: Anwendung' && echo \"\$L\" | grep -q 'LEER: Kern-API'"

# ---- 5. verschieben ----
lauf 'A:\RD2\RD2AVERW.EXE T /M TESTAPP C:\SPIELE\TESTAPP'
pruef "verschoben: Dateien auf C:\\SPIELE\\TESTAPP" "mdir $C ::/SPIELE/TESTAPP/TESTAPP.EXE >/dev/null 2>&1 && mdir $C ::/SPIELE/TESTAPP/DATEN/SUB/TIEF.DAT >/dev/null 2>&1"
pruef "verschoben: alter Ordner weg" "! mdir -i $IMG ::/RD2/RD2APPS/TESTAPP >/dev/null 2>&1"
ini > obj/averw_ini3.txt
pruef "verschoben: Ordner= und Programm= neu" "grep -q '^Ordner=C:.SPIELE.TESTAPP\$' obj/averw_ini3.txt && grep -q '^Programm=C:.SPIELE.TESTAPP.TESTAPP.EXE' obj/averw_ini3.txt"

# ---- 6. deinstallieren, ersetzen ----
lauf 'A:\RD2\RD2AVERW.EXE T /D TESTAPP'
pruef "deinstalliert: Ordner C:\\SPIELE\\TESTAPP weg, C:\\SPIELE bleibt" "! mdir $C ::/SPIELE/TESTAPP >/dev/null 2>&1 && mdir $C ::/SPIELE >/dev/null 2>&1"
ini > obj/averw_ini4.txt
pruef "deinstalliert: Liste 1=ZWEI, kein [TESTAPP], kein 2=" "grep -q '^1=ZWEI' obj/averw_ini4.txt && ! grep -qi 'TESTAPP' obj/averw_ini4.txt && ! grep -q '^2=' obj/averw_ini4.txt"
pruef "deinstalliert: APPS2SYM.DAT ohne TESTAPP" "! mtype -i $IMG ::/RD2/APPS2SYM.DAT 2>/dev/null | grep -aq TESTAPP"
lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEI.RDP'
ini > obj/averw_ini5.txt
pruef "ZWEI erneut: ersetzt (Rueckfrage), weiter genau ein Eintrag" "echo \"\$L\" | grep -q 'ist schon installiert' && grep -q '^1=ZWEI' obj/averw_ini5.txt && ! grep -q '^2=' obj/averw_ini5.txt && [ \$(grep -c '^\[ZWEI\]' obj/averw_ini5.txt) = 1 ] && mdir $C ::/APPS/ZWEI/ZWEI.EXE >/dev/null 2>&1"

# ---- 7. kein Datenverlust bei Fehler oder Abbruch ----
python3 - <<'PY'
import zipfile
def paket(datei, kurz, prg, kaputt):              # ungepackt; kaputt: ein Byte der letzten Datei kippen (CRC stimmt nicht mehr)
    daten = b"MZ" + b"NEUE FASSUNG " * 40
    with zipfile.ZipFile(datei, "w", zipfile.ZIP_STORED) as z:
        z.writestr("INSTALL.INI", f"[Paket]\r\nName={kurz} neu\r\nKurzname={kurz}\r\nVersion=3.0\r\nHersteller=RD2-Test\r\nProgramm={prg}\r\n[Dateien]\r\n1=*\r\n")
        z.writestr("ZUERST.TXT", "wird vor dem Fehler entpackt\r\n"); z.writestr(prg, daten)
    if kaputt:
        b = bytearray(open(datei, "rb").read()); i = b.index(daten); b[i + 100] ^= 0xFF; open(datei, "wb").write(b)
paket("obj/KAPCRC.RDP", "KAPCRC", "K.EXE", True)
paket("obj/VOLL.RDP", "VOLL", "K.EXE", False)
paket("obj/LEER.RDP", "LEER", "K.EXE", False)
paket("obj/ZWEIKAP.RDP", "ZWEI", "ZWEI.EXE", True)
paket("obj/ZWEI3.RDP", "ZWEI", "ZWEI.EXE", False)
paket("obj/TESTAPP3.RDP", "TESTAPP", "TESTAPP.EXE", False)
PY
for r in KAPCRC VOLL LEER ZWEIKAP ZWEI3 TESTAPP3; do mcopy -o -i $IMG obj/$r.RDP ::/; done
gleich() { rm -f obj/averw_vgl.dat; mcopy -o $C "::$1" obj/averw_vgl.dat >/dev/null 2>&1 && cmp -s obj/averw_vgl.dat "$2"; }   # Datei auf C: = Datei hier
zeig() { echo "$L" | iconv -f cp437 -t utf-8 -c | grep -E "Meldung|entpackt|deinstall|abgebrochen" | sed 's/^/       /'; }
printf 'gehoert dem Benutzer\r\n' > obj/averw_probe.txt
gibt() { mdir $C "::$1" >/dev/null 2>&1; }       # Datei oder Ordner auf C: vorhanden
basis() { ini | sed "s/^Basis=.*/Basis=$1/; s/\$/\r/" > obj/averw_tmp.txt; mcopy -o -i $IMG obj/averw_tmp.txt ::/RD2/RD2AVERW.INI; }   # $1: \ doppelt
zwei_neu() {   # Ausgangslage: ZWEI 2.0 installiert, dazu eine eigene Datei des Benutzers im Ordner
  gleich /APPS/ZWEI/ZWEI.EXE out/LEER.EXE && ini | grep -q '^1=ZWEI' || lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEI.RDP'
  mcopy -o $C obj/averw_probe.txt ::/APPS/ZWEI/EIGENE.DAT; gleich /APPS/ZWEI/ZWEI.EXE out/LEER.EXE || { echo "FEHLER Ausgangslage: ZWEI 2.0 nicht installiert"; F=1; }
}
zwei_heil() {   # $1 = Fall
  ini > obj/averw_ini7.txt
  pruef "$1: alte Fassung noch da (ZWEI.EXE, INSTALL.INI unveraendert)" "gleich /APPS/ZWEI/ZWEI.EXE out/LEER.EXE && gleich /APPS/ZWEI/INSTALL.INI $P/b/INSTALL.INI"
  pruef "$1: eigene Datei im Ordner noch da" "gleich /APPS/ZWEI/EIGENE.DAT obj/averw_probe.txt"
  pruef "$1: RD2AVERW.INI unveraendert (1=ZWEI, Version 2.0)" "grep -q '^1=ZWEI' obj/averw_ini7.txt && grep -q '^Version=2.0' obj/averw_ini7.txt && grep -q '^Programm=C:.APPS.ZWEI.ZWEI.EXE' obj/averw_ini7.txt"
  pruef "$1: kein Rest ZWEI.ALT" "! gibt /APPS/ZWEI.ALT"
}
lauf 'A:\RD2\RD2AVERW.EXE T A:\KAPCRC.RDP'
pruef "7 Vorprobe: beschaedigtes Paket scheitert beim Entpacken, neuer Ordner wieder weg" "echo \"\$L\" | grep -aq 'RD2AVERW: entpackt .*ZUERST.TXT' && ! echo \"\$L\" | grep -aq 'installiert 0x' && ! mdir $C ::/APPS/KAPCRC >/dev/null 2>&1"
mmd $C ::/APPS/KAPCRC; mcopy -o $C obj/averw_probe.txt ::/APPS/KAPCRC/PROBE.TXT
lauf 'A:\RD2\RD2AVERW.EXE T A:\KAPCRC.RDP'; zeig
pruef "7a vorhandener Ordner, Installation scheitert: nicht eingetragen" "! echo \"\$L\" | grep -aq 'installiert 0x' && ! ini | grep -q KAPCRC"
pruef "7a vorhandener Ordner, Installation scheitert: PROBE.TXT noch da" "gleich /APPS/KAPCRC/PROBE.TXT obj/averw_probe.txt"
pruef "7a nicht leerer Ordner abgelehnt, nichts entpackt" "echo \"\$L\" | grep -aq 'Meldung Der Ordner C:.APPS.KAPCRC ist nicht leer' && ! mdir $C ::/APPS/KAPCRC/ZUERST.TXT >/dev/null 2>&1"
mmd $C ::/APPS/VOLL ::/APPS/VOLL/SUB; mcopy -o $C obj/averw_probe.txt ::/APPS/VOLL/K.EXE; mcopy -o $C obj/averw_probe.txt ::/APPS/VOLL/SUB/TIEF.TXT
lauf 'A:\RD2\RD2AVERW.EXE T A:\VOLL.RDP'; zeig
pruef "7d heiles Paket in nicht leeren Ordner: abgelehnt, nicht eingetragen" "echo \"\$L\" | grep -aq 'Meldung Der Ordner C:.APPS.VOLL ist nicht leer' && ! ini | grep -q VOLL && ! mdir $C ::/APPS/VOLL/INSTALL.INI >/dev/null 2>&1"
pruef "7d vorhandene Dateien unveraendert (auch gleichnamige und im Unterordner)" "gleich /APPS/VOLL/K.EXE obj/averw_probe.txt && gleich /APPS/VOLL/SUB/TIEF.TXT obj/averw_probe.txt"
mmd $C ::/APPS/LEER
lauf 'A:\RD2\RD2AVERW.EXE T A:\LEER.RDP'
pruef "7e vorhandener leerer Ordner: installiert" "echo \"\$L\" | grep -aq 'installiert 0x' && ini | grep -q '^Ordner=C:.APPS.LEER\$' && mdir $C ::/APPS/LEER/K.EXE >/dev/null 2>&1"
zwei_neu; lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEIKAP.RDP'; zeig
zwei_heil "7b Ersetzen mit beschaedigtem Paket"
zwei_neu; start 'A:\RD2\RD2AVERW.EXE A:\ZWEI3.RDP'   # ohne T: echte Dialoge
if waitn "RD2AVERW: Voraussetzungen"; then
  sleep 3; $Q "screendump obj/averw_7c1.ppm" sleep0.3 "sendkey ret" >/dev/null 2>&1   # "Ersetzen?" Ja
  sleep 4; $Q "screendump obj/averw_7c2.ppm" sleep0.3 "sendkey esc" >/dev/null 2>&1   # Zieldialog: Abbruch
  waitn "RD2AVERW: abgebrochen" 50 || F=1
fi
ende 60; zeig
zwei_heil "7c Ersetzen, Zieldialog abgebrochen"
zwei_neu; basis 'C:\\APPS\\ZWEI'; lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEI3.RDP'; zeig; basis 'C:\\APPS'
pruef "7f Ersetzen in einen Unterordner der alten Fassung: abgelehnt" "echo \"\$L\" | grep -aq 'Meldung Der Ordner C:.APPS.ZWEI.ZWEI ist ' && ! echo \"\$L\" | grep -aq entpackt && ! gibt /APPS/ZWEI/ZWEI"
zwei_heil "7f Unterordner"
zwei_neu; mmd $C ::/APPS/ZWEI.ALT; mcopy -o $C obj/averw_probe.txt ::/APPS/ZWEI.ALT/ALT.TXT   # wie nach einem Stromausfall
lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEI3.RDP'; zeig
pruef "7g ZWEI.ALT gibt es schon: Meldung, nichts entpackt" "echo \"\$L\" | grep -aq 'Meldung C:.APPS.ZWEI.ALT gibt es schon' && ! echo \"\$L\" | grep -aq entpackt"
pruef "7g ZWEI.ALT unveraendert" "gleich /APPS/ZWEI.ALT/ALT.TXT obj/averw_probe.txt"
mdeltree $C ::/APPS/ZWEI.ALT; zwei_heil "7g ZWEI.ALT gibt es schon"
zwei_neu; lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEI3.RDP'; zeig; ini > obj/averw_ini7.txt
pruef "7h Ersetzen in denselben Ordner: neue Fassung 3.0 da, eingetragen, Platz in der Liste bleibt" "gibt /APPS/ZWEI/ZUERST.TXT && gibt /APPS/ZWEI/ZWEI.EXE && ! gleich /APPS/ZWEI/ZWEI.EXE out/LEER.EXE && grep -q '^1=ZWEI' obj/averw_ini7.txt && grep -q '^Version=3.0' obj/averw_ini7.txt && [ \$(grep -c '=ZWEI\$' obj/averw_ini7.txt) = 2 ]"
pruef "7h alte Fassung ganz weg (EIGENE.DAT, ZWEI.ALT)" "! gibt /APPS/ZWEI/EIGENE.DAT && ! gibt /APPS/ZWEI.ALT"
basis 'C:\\NEU'; lauf 'A:\RD2\RD2AVERW.EXE T A:\ZWEI.RDP'; zeig; ini > obj/averw_ini7.txt; basis 'C:\\APPS'
pruef "7i Ersetzen in einen anderen Ordner: C:\\NEU\\ZWEI, eingetragen" "gleich /NEU/ZWEI/ZWEI.EXE out/LEER.EXE && grep -q '^Ordner=C:.NEU.ZWEI\$' obj/averw_ini7.txt && grep -q '^Version=2.0' obj/averw_ini7.txt"
pruef "7i weder alter Ordner noch ZWEI.ALT uebrig" "! gibt /APPS/ZWEI && ! gibt /APPS/ZWEI.ALT && ! gibt /NEU/ZWEI.ALT"
lauf 'A:\RD2\RD2AVERW.EXE T A:\TESTAPP.RDP'
pruef "7j Vorprobe: Symbol TESTAPP eingetragen" "mtype -i $IMG ::/RD2/APPS2SYM.DAT 2>/dev/null | grep -aq TESTAPP"
lauf 'A:\RD2\RD2AVERW.EXE T A:\TESTAPP3.RDP'
pruef "7j ersetzt durch Fassung ohne Symbol: Symbol weg" "echo \"\$L\" | grep -aq 'installiert 0x' && ! mtype -i $IMG ::/RD2/APPS2SYM.DAT 2>/dev/null | grep -aq TESTAPP"

# RD2AVERW.INI laesst sich nicht schreiben (schreibgeschuetzt): nichts Altes darf weg sein
gesperrt() {   # wie lauf, der Kern meldet den Schreibfehler selbst und will eine Taste
  mattrib -i $IMG +r ::/RD2/RD2AVERW.INI; start "$1"; while kill -0 $QP 2>/dev/null; do sleep 2; $Q "sendkey ret" >/dev/null 2>&1; done & ende; wait; mattrib -i $IMG -r ::/RD2/RD2AVERW.INI; zeig; }
zwei_neu; gesperrt 'A:\RD2\RD2AVERW.EXE T A:\ZWEI3.RDP'
pruef "7k Ersetzen, Liste nicht beschreibbar: gemeldet, nicht installiert" "echo \"\$L\" | grep -aq 'Meldung .*RD2AVERW.INI: Schreiben fehlgeschlagen' && ! echo \"\$L\" | grep -aq 'installiert 0x'"
zwei_heil "7k Ersetzen, Liste nicht beschreibbar"
gesperrt 'A:\RD2\RD2AVERW.EXE T /M ZWEI C:\SPIELE\ZWEI'
pruef "7l Verschieben, Liste nicht beschreibbar: gemeldet, neuer Ordner wieder weg" "echo \"\$L\" | grep -aq 'Die Anwendung bleibt' && ! gibt /SPIELE/ZWEI"
zwei_heil "7l Verschieben, Liste nicht beschreibbar"

[ $F = 0 ] && echo "RD2AVERW: alles ok" || echo "RD2AVERW: FEHLER"
exit $F
