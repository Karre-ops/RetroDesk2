#!/bin/bash
# RD2 bauen: SDK (RD2START.OBJ, RD2LIB.OBJ), Kern RD2.EXE, Programme; Ergebnis in rd2/out, Budgetpruefung.
set -e
cd "$(dirname "$0")"
export WATCOM=${WATCOM:-/opt/ow} PATH=/opt/ow/binl64:/opt/ow/binl:$PATH INCLUDE=/opt/ow/h
export WCC=-zld WCC386=-zld WASM=-zld   # keine Pfade des Baurechners in .OBJ und .LIB (die Bibliotheken werden ausgeliefert)
O=out; mkdir -p $O obj
python3 tools/apicheck.py >/dev/null
python3 tools/mkapi.py >/dev/null
W="wasm -q -0"
$W -fo=obj/rd2start.obj sdk/RD2START.ASM
$W -fo=obj/rd2mod.obj   sdk/RD2MOD.ASM
rm -f obj/lib_*.obj $O/RD2.LIB
for a in sdk/lib/F*.ASM; do b=$(basename $a .ASM); case $b in F12F|F13[0-8]|F15[5689]) continue;; esac; $W -fo=obj/lib_$b.obj $a; done   # F12F/F130/F131 (JoyRead/JoyCalibrate/JoyReadEx): Joystick in C (JOY.C), F132 bis F138 (Cd*): CD.C
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_WAV.obj sdk/WAV.C   # Hilfen in C (laufen im Programm)
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_JOY.obj sdk/JOY.C   # Joystick (Gameport 201h, PIT)
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_VOLL.obj sdk/VOLL.C   # Vollbild: Modus, Palette (API 2.3)
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_VESA16.obj sdk/VESA16.C   # VESA fuer 16 Bit: ScreenModeVesa, ScreenPut (24.11.2026)
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_VOLL2D.obj sdk/VOLL2D.C   # ScreenOpen, ScreenClose (22.12.2026)
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_CD.obj sdk/CD.C   # CD-Musik, Auswerfen (22.12.2026)
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_EIN.obj sdk/EINGABE.C   # InputSend, DiskAsk (28.12.2026)
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/lib_ENDE.obj sdk/ENDE.C   # SysReset, SysAus (30.12.2026)
python3 tools/objkurz.py obj/lib_*.obj obj/rd2start.obj
wlib -q -n -p=16 $O/RD2.LIB obj/lib_*.obj   # Seitengroesse 16 statt 512: Bibliothek ca. 4x kleiner (SDK-Diskette, 20.11.2026)
$W -fo=obj/notsup.obj   src/kern/NOTSUP.ASM
$W -fpi87 -fo=obj/kasm.obj src/kern/KASM.ASM
$W -fo=obj/swap.obj src/kern/SWAP.ASM
$W -fo=obj/rdswap.obj src/kern/RDSWAP.ASM
wlink option quiet format raw bin name $O/RDSWAP.BIN file obj/rdswap.obj option offset=0 2>&1 | grep -v "W1014\|W1023" || true
python3 -c "import sys; d=open('$O/RDSWAP.BIN','rb').read(); assert not any(d[:400]) and len(d)<=2240, 'RDSWAP: Code ueber CODEMAX'; open('$O/RDSWAP.BIN','wb').write(d[400:])"   # leeren Datenbereich abschneiden, Kern laedt nach S_DATA
(cd obj && wasm -q -0 -fo=rdkeyb.obj ../src/drv/RDKEYB.ASM && wlink option quiet format dos com name ../$O/RDKEYB.COM file rdkeyb.obj) && python3 tools/mkkbd.py $O   # Tastatur DE/US, Belegungen DE/US/PC10.KBD
nasm -w-reloc-rel-word -f bin -o $O/RDLOG.COM src/log/RDLOG.ASM || exit 1   # Protokoll auf der Platte (docs/PROTOKOLL.md)
(cd obj && wasm -q -0 -fo=rdmaus.obj ../src/drv/RDMAUS.ASM && wlink option quiet format dos com name ../$O/RDMAUS.COM file rdmaus.obj)   # Maus: Bus, InPort, PS/2, seriell
rm -f $O/RDCD.COM; mkdir -p obj/cd && wasm -q -0 -ms -fo=obj/cd/cdhdr.obj src/cd/CDHDR.ASM && wcc -2 -ms -s -os -zq -zl -w4 -bt=dos -fo=obj/cd/rdcd.obj src/cd/RDCD.C \
  && wlink option quiet format dos com name $O/RDCD.COM file obj/cd/cdhdr.obj,obj/cd/rdcd.obj library $WATCOM/lib286/dos/clibs.lib option nodefaultlibs,map=obj/cd/rdcd.map || exit 1   # CD-ROM-Treiber (docs/CDROM.md, 22.12.2026)
rm -f $O/RDUSB.SYS; mkdir -p obj/usb && wasm -q -3p -fo=obj/usb/usbhdr.obj src/usb/USBHDR.ASM && wcc -3 -ms -s -os -zq -zl -zp1 -zfp -zgp -w4 -bt=dos -fo=obj/usb/rdusb.obj src/usb/RDUSB.C \
  && wlink option quiet format raw bin name $O/RDUSB.SYS file obj/usb/usbhdr.obj,obj/usb/rdusb.obj library $WATCOM/lib286/dos/clibs.lib option nodefaultlibs,offset=0,map=obj/usb/rdusb.map 2>&1 | grep -v "W1014\|W1023" || true; [ -f $O/RDUSB.SYS ] || { echo "RDUSB.SYS: Fehler"; exit 1; }   # USB-Sticks: DOS-Blocktreiber ab 386 (09.12.2026)
nasm -f bin -o obj/ZTEST.COM test/dos/ZTEST.ASM   # Testprogramm fuer test/rdmaus.sh
nasm -f bin -o obj/USBSCAN.COM test/dos/USBSCAN.ASM && nasm -f bin -o obj/WARTE.COM test/dos/WARTE.ASM && nasm -f bin -o obj/USBLOG.COM test/dos/USBLOG.ASM && nasm -f bin -o obj/A20AUS.COM test/dos/A20AUS.ASM && nasm -f bin -o obj/USBAUS.COM test/dos/USBAUS.ASM && nasm -f bin -o obj/V86.COM test/dos/V86.ASM   # fuer test/usb.sh und test/usbfehler.sh; USBSCAN/USBLOG auch zur Fehlersuche auf echter Hardware
nasm -f bin -o obj/OBEN.COM test/dos/OBEN.ASM     # Testprogramm fuer test/rundos.sh: beschreibt den Speicher bis A000h
nasm -f bin -o obj/DOSCHK.COM test/dos/DOSCHK.ASM   # Testprogramm fuer test/dosstart.sh: Dateiplaetze, Tastaturpuffer, freies XMS
nasm -f bin -o obj/FREMDMS.COM test/dos/FREMDMS.ASM   # fremder Maustreiber (Attrappe) fuer test/install*.sh
# Kern: Small, SS != DS (API-Aufrufe kommen mit dem Stack des Programms)
for c in RD MEM TASK FILE MOD RUNDOS; do wcc -0 -ms -zu -os -ol -s -zq -w4 -bt=dos -i=sdk -fo=obj/k_$c.obj src/kern/$c.C; done
wlink option quiet system dos name $O/RD2.EXE file obj/k_RD.obj,obj/k_MEM.obj,obj/k_TASK.obj,obj/k_FILE.obj,obj/k_MOD.obj,obj/k_RUNDOS.obj,obj/kasm.obj,obj/swap.obj,obj/notsup.obj option map=obj/rd.map >/dev/null
# Programme: Medium, ohne Watcom-Startcode
app() {   # $1 Quelle  $2 EXE  $3 Anzeigename
  wcc -0 -mm $APPFLAGS -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/$2.obj $1
  local st=obj/rd2start.obj; if [ -n "$APPSTACK" ]; then st=obj/rd2start_$APPSTACK.obj; $W -dSTK=$APPSTACK -fo=$st sdk/RD2START.ASM; fi   # eigene Stackgroesse (stacktop richtig)
  wlink option quiet format dos name $O/$2 file $st,obj/$2.obj$APPOBJ library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,map=obj/$2.map >/dev/null
  if [ -f "${1%.C}.RC" ]; then python3 tools/rdrc.py "${1%.C}.RC" obj/$2.res >/dev/null || exit 1; python3 tools/rd2link.py $O/$2 "$3" --res obj/$2.res >/dev/null; else python3 tools/rd2link.py $O/$2 "$3" >/dev/null; fi
}
cp apps/test/RESTEST.RDB $O/   # fuer BmpLoadFile im RESTEST
for l in DE EN; do python3 tools/rdrc.py --lng src/lng/$l.RC $O/$l.LNG >/dev/null || exit 1; done   # Systemtexte
# Module: Medium, -zu (laufen mit dem Stack des Aufrufers)
modul() {   # $1 Quelle  $2 Datei  $3 Anzeigename  $4 Flags  [$5 Typ M/D  $6 Compiler-Optionen]
  wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk $6 -fo=obj/$2.obj $1
  local lib=clibm.lib; case " $6 " in *" -mc "*) lib=clibc.lib;; *" -ms "*) lib=clibs.lib;; esac   # kurze Aufrufe brauchen die passende Laufzeit (sonst Absturz bei 32-Bit-Multiplikation)
  wlink option quiet format dos name $O/$2 file obj/rd2mod.obj,obj/$2.obj$MODOBJ library $O/RD2.LIB,$WATCOM/lib286/dos/$lib option nodefaultlibs,stack=16,map=obj/$2.map disable 1172 >/dev/null
  mv $O/$2.exe $O/$2 2>/dev/null || true
  python3 tools/rd2link.py $O/$2 "$3" --type ${5:-M} --flags $4 >/dev/null
}
app apps/leer/LEER.C LEER.EXE "Leer"
modul apps/test/TESTMOD.C TESTMOD.MOD "Testmodul" 0x0080
modul apps/test/TESTMOD.C TESTMOD2.MOD "Testmodul2" 0x0080
modul src/gdi/RDGDI.C RDGDI.MOD "RDGDI" 0 M -i=gdi
modul src/kern/RDKX.C RDKX.MOD "Kern Zusatz" 0x0080 M
modul src/kern/RDINFO.C RDINFO.MOD "SysInfo" 0x0080 M   # SysInfo, BedarfCheck (verwerfbar, 20.11.2026)
modul src/kern/RDEIN.C RDEIN.MOD "Eingabe" 0x0080 M   # InputSend (28.12.2026)
modul src/kern/RDENDE.C RDENDE.MOD "Ende" 0x0080 M   # SysReset, SysAus (30.12.2026)
modul src/kern/RDAUSL.C RDAUSL.MOD "Auslagern" 0 M "-r -oa -ol"
modul src/user/RDUSER.C RDUSER.MOD "RDUSER" 0 M "-i=gdi -ml -r -oa -ol"
modul src/gdi/RDGDIX.C RDGDIX.MOD "RDGDI Zusatz" 0x0080 M -i=gdi
modul src/ctl/RDCTL.C RDCTL.MOD "Steuerelemente" 0x0080 M "-ml -r"
modul src/ctl/RDCTLX.C RDCTLX.MOD "Dateidialog" 0x0080 M "-ml -r -oa -ol"
modul src/ctl/RDLISTE.C RDLISTE.MOD "Listen" 0x0080 M "-mc -r"   # TABELLE, BAUM, LEISTE (API 2.6)
python3 tools/mksymb.py src/ctl/SYMBOLE.TXT obj/SYMBOLE.H || exit 1
modul src/ctl/RDSYMB.C RDSYMB.MOD "Symbole" 0x0080 M "-ms -r -i=obj"   # kleine Symbole der Listen: Dateitypen, Programme (API 2.6)
modul src/ctl/RDKOPIE.C RDKOPIE.MOD "Dateien" 0x0080 M "-ms -r"   # FileJob: kopieren, verschieben, loeschen, Muell (API 2.6)
modul src/ctl/RDZIEH.C RDZIEH.MOD "Ziehen" 0x0080 M "-ms -r"   # DragFiles: Dateien mit der Maus ziehen (API 2.6)
modul src/ctl/RDEIGEN.C RDEIGEN.MOD "Eigenschaften" 0x0080 M "-mc -r"   # FileJob: Eigenschaften, Suchen (API 2.6)
for z in INFLATE DEFLATE CRC; do wcc -0 -mc -zu -os -s -zq -w4 -bt=dos -zl -r -i=sdk -fo=obj/zm_$z.obj apps/zip/$z.C || exit 1; done   # ZIP-Kern fuer das Modul
MODOBJ=",obj/zm_INFLATE.obj,obj/zm_DEFLATE.obj,obj/zm_CRC.obj" modul src/ctl/RDPACK.C RDPACK.MOD "ZIP" 0x0080 M "-mc -r -i=apps/zip"   # FileJob: ZIP packen, entpacken, pruefen (API 2.6)
modul src/disk/RDDISK.C RDDISK.MOD "Laufwerke" 0x0080 M -i=disk
modul src/gdi/RDVOLL.C RDVOLL.MOD "Vollbild 2D" 0 M   # Zeichnen im Vollbild ueber den Kartentreiber (22.12.2026)
modul src/hw/RDHW.C RDHW.MOD "Hardware" 0x0080 M   # Hardwareverwaltung: TREIBER.LST, Erkennen, Installieren (H4, 21.12.2026)
modul src/setup/RDORDNER.C RDORDNER.MOD "Ordner" 0x0080 M   # vorhandene flache Installation in die Unterordner bringen, laedt INSTALL (24.12.2026)
modul src/hw/RDGERAT.C RDGERAT.MOD "Geraete" 0x0080 M   # PCI-Geraete, Zuordnung ueber TREIBER.LST, Pruefsumme, Geraetebericht (24.12.2026)
modul src/drv/GFX1.C CGA.DRV "CGA" 0 D -dCGA
modul src/drv/GFX1.C HGC.DRV "Hercules" 0 D "-dHGC -oa"   # -oa: haelt HGC.DRV unter 6144 Bytes (6 KB auf der Systemdiskette)
modul src/drv/VGA16.C VGA16.DRV "VGA 16 Farben" 0 D -dVGA16
modul src/drv/VGA16.C EGA.DRV "EGA 16 Farben" 0 D -dEGA
modul src/drv/VGA16.C EGA320.DRV "EGA 320x200 16 Farben" 0 D -dEGA320
modul src/drv/VESA.C VESA.DRV "VESA 256 Farben" 0 D -3
python3 tools/mkfarbsym.py $O/FARBSYM.DAT SHELL:1:src/shell/farbe/FLOPPY.TXT SHELL:2:src/shell/farbe/HDISK.TXT SHELL:8:src/shell/farbe/CDROM.TXT SHELL:3:src/shell/farbe/ORDNER.TXT SHELL:4:src/shell/farbe/PROG.TXT SHELL:5:src/shell/farbe/DOK.TXT RDEDIT:1:src/shell/farbe/prog/RDEDIT.TXT NOTIZ:1:src/shell/farbe/prog/NOTIZ.TXT RECHNER:1:src/shell/farbe/prog/RECHNER.TXT UHR:1:src/shell/farbe/prog/UHR.TXT RDZIP:1:src/shell/farbe/prog/RDZIP.TXT RDDATEI:1:src/shell/farbe/prog/RDDATEI.TXT RDIRC:1:src/shell/farbe/prog/RDIRC.TXT RDNET:1:src/shell/farbe/prog/RDNET.TXT RDSHELL:1:src/shell/farbe/prog/RDSHELL.TXT TASKMAN:1:src/shell/farbe/prog/TASKMAN.TXT DPRUEF:1:src/shell/farbe/prog/DPRUEF.TXT DKOPIE:1:src/shell/farbe/prog/DKOPIE.TXT HILFE:1:src/shell/farbe/prog/HILFE.TXT  OPTIONEN:1:apps/optionen/farbe/OPTIONEN.TXT OPTIONEN:2:apps/optionen/farbe/ANZEIGE.TXT OPTIONEN:3:apps/optionen/farbe/KLANG.TXT OPTIONEN:4:apps/optionen/farbe/EINGABE.TXT OPTIONEN:5:apps/optionen/farbe/DRUCKER.TXT OPTIONEN:6:apps/optionen/farbe/NETZ.TXT OPTIONEN:7:apps/optionen/farbe/PROGRAMM.TXT OPTIONEN:8:apps/optionen/farbe/SYSTEM.TXT RDBILD:1:src/shell/farbe/prog/RDBILD.TXT RDQR:1:src/shell/farbe/prog/RDQR.TXT RDTRON:1:src/shell/farbe/prog/RDTRON.TXT RD2AVERW:1:src/shell/farbe/prog/RD2AVERW.TXT >/dev/null || exit 1   # farbige Symbole (Diskette 2)
modul src/drv/GFX1.C VGAM.DRV "VGA mono" 0 D "-dVGAM -oa"   # -oa: 11 Bytes, haelt VGAM.DRV bei 4 KB (ein Cluster auf der Systemdiskette)
modul src/drv/GFX1.C EGAM.DRV "EGA mono" 0 D "-dEGAM -oa"
modul src/drv/VGA16.C EGA4.DRV "EGA 4 Farben" 0 D -dEGA4
modul src/drv/VGA16.C VGA4.DRV "VGA 4 Farben" 0 D -dVGA4
modul src/drv/VGA16.C EGA200.DRV "EGA 640x200 16 Farben" 0 D -dEGA200
modul src/drv/VGA16.C SVGA16.DRV "VESA 800x600 16 Farben" 0 D -dSVGA16
modul src/drv/VESA.C MCGA.DRV "MCGA 256 Farben" 0 D -dMCGA
modul src/drv/VESA.C VESA800.DRV "VESA 800x600 256" 0 D "-3 -dV800"
modul src/drv/VESA.C VESA1024.DRV "VESA 1024x768 256" 0 D "-3 -dV1024"
modul src/drv/VESA.C RDFB.MOD "Kartentreiber Software" 0 D "-3 -dRDFB"   # Treiberfassung 2: Software-Weg fuer Kartentreiber (21.12.2026)
modul src/drv/S3.C S3.DRV "S3 805-Trio" 0 D -3   # Kartentreiber S3 805 bis Trio (docs/S3.md), Fassung 2, 22.12.2026
modul src/drv/S3V.C S3V.DRV "S3 ViRGE" 0 D -3   # Kartentreiber S3 ViRGE, Trio3D
modul src/drv/BOCHS.C BOCHS.DRV "Bochs VBE" 0 D -3   # Kartentreiber Bochs-VBE (QEMU), Fassung 2
modul src/drv/CGA4.C CGA4.DRV "CGA 4 Farben" 0 D
modul src/snd/RDSND.C RDSND.MOD "Klang" 0 M
modul src/snd/RDMUS.C RDMUS.MOD "Musik" 0 M
modul src/snd/RDMIX.C RDMIX.MOD "Mischer" 0 M
modul src/snd/RDAWE.C RDAWE.MOD "AWE" 0x0080 M   # FM auf AWE32/64 (verwerfbar, 28.12.2026)
modul src/drv/SND.C SPEAKER.DRV "PC-Lautsprecher" 0 D -dSPK
modul src/drv/SND.C ADLIB.DRV "AdLib" 0 D -dADL
modul src/drv/SND.C SB.DRV "Sound Blaster" 0 D -dSB
modul src/drv/SND.C COVOX.DRV "Covox" 0 D -dCOVOX
# Drucken: RDPRN.MOD (Dialog, Baender, LPT/Datei) laedt RDKX bei PrnOpen; Treiber EPSON9.DRV
modul src/prn/RDPRN.C RDPRN.MOD "Drucken" 0 M "-ml -r"
modul src/drv/PRN.C EPSON9.DRV "Epson 9-Nadel" 0 D -dEPSON9
modul src/drv/ESCP24.C ESCP24.DRV "ESC/P 24-Nadel" 0 D   # 24 Nadeln, ESC/P2 (PLAN_API 7)
modul src/drv/PCL.C PCL.DRV "HP PCL" 0 D   # LaserJet, DeskJet (PLAN_API 7)
# Netz: RDTCP.MOD (TCP/IP) mit Empfangsroutine src/net/PKT.ASM
$W -fo=obj/pkt.obj src/net/PKT.ASM
modul src/hw/RDTREIB.C RDTREIB.MOD "Treiberdienste" 0 M   # DMA, Interrupts, Zeit, PCI fuer Treiber der neuen Schnittstelle (24.12.2026)
modul src/drv/NE2000.C NE2000.DRV "NE2000" 0 D
modul src/drv/EL90X.C EL90X.DRV "3C905B" 0 D   # 3Com 3C905B-TX (28.12.2026)
modul src/drv/KNETZ.C KNETZ.DRV "KNETZ" 0 D   # Netz ueber einen Treiber des DOS-freien Kerns (docs/KERN32.md)
modul apps/test/TREIBTST.C TREIBTST.DRV "Testtreiber" 0 D
wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/RDTCP.MOD.obj src/net/RDTCP.C
wlink option quiet format dos name $O/RDTCP.MOD file obj/rd2mod.obj,obj/RDTCP.MOD.obj,obj/pkt.obj library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,stack=16,map=obj/RDTCP.MOD.map disable 1172 >/dev/null
mv $O/RDTCP.MOD.exe $O/RDTCP.MOD 2>/dev/null || true
python3 tools/rd2link.py $O/RDTCP.MOD "TCP/IP" --type M --flags 0 >/dev/null
for t in MODTEST FILETEST HAENGT STRESS GDITEST GFXWAHL TEXTTEST INPTEST RESTEST WINTEST JOYTEST MENUTEST ZEIGTEST DLGTEST LISTTEST DISKFRAG DOPPFMT SYSTEST VOLLTEST TAKTTEST VOLLMAUS KOPTEST HWTEST ROPTEST S3TEST TREIBTES FEHLTEST MODVIEL; do app apps/test/$t.C $t.EXE "$t"; done
modul src/shell/SHELLX.C SHELLX.MOD "Shell-Zusatz" 0x0080 M "-ml -r -oa -ol"   # Info, Laufwerksinfo, Eigenschaften, Suchen (verwerfbar)
APPSTACK=4096 app src/shell/SHELL.C SHELL.EXE "Shell"   # Stack 4 KB (17.12.: beim Laufwerksdialog (RDEIGEN.MOD) blieben von 3,5 KB nur 294 Bytes, COM1 "SHELL: Stapel frei")
app apps/hilfe/HILFE.C HILFE.EXE "Hilfe"   # F1: HelpShow -> RDKX -> RDPRN.MOD Nr. 6 -> HILFE.EXE
iconv -f UTF-8 -t CP437 docs/RD2_HLP.txt > $O/RD2.HLP
app apps/laut/LAUT.C LAUT.EXE "Lautstaerke"   # Regler in der Menueleiste (09.12.2026)
app apps/uhr/UHR.C UHR.EXE "Uhr"   # voller Stapel: GetDC laedt Treiber und Module auf dem Stapel des Programms
app apps/notiz/NOTIZ.C NOTIZ.EXE "Notizblock"
app apps/net/RDNET.C RDNET.EXE "Netzwerk"
app apps/net/NETPRUEF.C NETPRUEF.EXE "Netzkarte pruefen"   # Diagnose unmittelbar am Netztreiber (28.12.2026)
APPFLAGS="-i=apps/datei" app apps/datei/RDDATEI.C RDDATEI.EXE "Dateimanager"   # Baum + Liste, Laufwerke und FTP
modul apps/datei/DATFTP.C DATFTP.MOD "Dateimanager FTP" 0 M "-i=apps/datei -ml -r"
app apps/net/RDIRC.C RDIRC.EXE "IRC"
for z in INFLATE DEFLATE CRC; do wcc -0 -mm -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/zk_$z.obj apps/zip/$z.C || exit 1; done   # ZIP-Kern (auch test/zip_kern.c)
APPOBJ=",obj/zk_CRC.obj" app apps/net/RDFERN.C RDFERN.EXE "Fernsteuerung"   # docs/FERN.md (28.12.2026)
app apps/dos/RDSHELL.C RDSHELL.EXE "DOS-Fenster"
app apps/rechner/RECHNER.C RECHNER.EXE "Rechner"
app apps/optionen/OPTIONEN.C OPTIONEN.EXE "Optionen"
app apps/papierk/PAPIERK.C PAPIERK.EXE "Muell"
app apps/taskman/TASKMAN.C TASKMAN.EXE "Taskmanager"
app apps/dkopie/DKOPIE.C DKOPIE.EXE "Diskette kopieren"
app apps/rdsetup/RDSETUP.C RDSETUP.EXE "Paket installieren"   # SETUP.INF (PLAN_32BIT Schritt 1, 20.11.2026)
app apps/install/INSTALL.C INSTALL.EXE "Installation"
app apps/hallo/HALLO.C HALLO.EXE "Hallo"
app apps/dpruef/DPRUEF.C DPRUEF.EXE "Datentraeger pruefen"
app apps/cdspiel/CDSPIEL.C CDSPIEL.EXE "CD-Spieler"   # Musik-CDs, Auswerfen (22.12.2026)
app apps/usb/RDUSB.C RDUSB.EXE "USB-Sticks"   # USB-Sticks suchen/auswerfen, Gegenstueck zu RDUSB.SYS (09.12.2026)
app apps/joystick/JOYSTICK.C JOYSTICK.EXE "Joystick"   # Anzeige, Kalibrierung, Protokoll (16.12.2026)
app apps/hwverw/HWVERW.C HWVERW.EXE "Hardware"   # Hardwareverwaltung (Optionen > System > Hardware erkennen, H4, 21.12.2026)
app apps/schoner/SCHONER.C SCHONER.EXE "Bildschirmschoner"
app apps/edit/RDEDIT.C RDEDIT.EXE "Editor"
app apps/zip/RDZIP.C RDZIP.EXE "ZIP"
APPFLAGS="-i=apps/zip" APPOBJ=",obj/zk_INFLATE.obj,obj/zk_CRC.obj" app apps/averw/RD2AVERW.C RD2AVERW.EXE "Softwareverwaltung"   # RDP-Pakete (08.12.2026), Entpacken mit dem ZIP-Kern
rm -rf obj/gruss && cp -r apps/averw/beispiel obj/gruss && cp $O/HALLO.EXE obj/gruss/GRUSS.EXE && python3 tools/mkrdp.py $O/GRUSS.RDP obj/gruss >/dev/null || exit 1   # Beispielpaket (HALLO als GRUSS)
# RDFORMAT: RD2-Oberflaeche + FreeDOS FORMAT 0.92a (GPL v2); FreeDOS-Dateien mit src/disk/fdshim.h (DOS ueber RDDISK.MOD)
FDF="createfs floppy hdisk main savefs bcread prf userint driveio getopt init recordbc uformat msghlpr"
for f in $FDF; do wcc -0 -mm -zp1 -os -s -zq -w0 -bt=dos -zl -fi=src/disk/fdshim.h -dRD2 -dNOCATS -i=src/disk/fdformat -fo=obj/fdf_$f.obj src/disk/fdformat/$f.c || exit 1; done
wcc -0 -mm -os -s -zq -w4 -bt=dos -zl -i=sdk -i=disk $RDF_DEF -fo=obj/RDFORMAT.EXE.obj src/disk/RDFORMAT.C || exit 1
wlink option quiet format dos name $O/RDFORMAT.EXE file obj/rd2start.obj,obj/RDFORMAT.EXE.obj$(for f in $FDF; do printf ",obj/fdf_$f.obj"; done) library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,map=obj/RDFORMAT.EXE.map >/dev/null || { echo "RDFORMAT: Linkfehler"; wlink option quiet format dos name $O/RDFORMAT.EXE file obj/rd2start.obj,obj/RDFORMAT.EXE.obj$(for f in $FDF; do printf ",obj/fdf_$f.obj"; done) library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs 2>&1 | head -20; exit 1; }
python3 tools/rdrc.py src/disk/RDFORMAT.RC obj/RDFORMAT.res >/dev/null || exit 1; python3 tools/rd2link.py $O/RDFORMAT.EXE "Formatieren" --res obj/RDFORMAT.res >/dev/null
# RDFDISK: RD2-Oberflaeche + Free FDISK 1.3 (GPL v2): pcompute.c, pdiskio.c, Startcode bootnorm.asm (NASM)
FDK="pcompute pdiskio"
for f in $FDK; do wcc -0 -mm -zp1 -os -s -zq -w0 -bt=dos -zl -fi=src/disk/fdshim.h -dRD2 -i=src/disk/fdfdisk -fo=obj/fdk_$f.obj src/disk/fdfdisk/$f.c || exit 1; done
wcc -0 -mm -zp1 -os -s -zq -w0 -bt=dos -zl -fi=src/disk/fdshim.h -dRD2 -i=src/disk/fdfdisk -fo=obj/fdk_glue.obj src/disk/fdglue.c || exit 1
nasm -f bin -o obj/bootnorm.bin src/disk/fdfdisk/bootnorm.asm || exit 1
python3 -c "d=open('obj/bootnorm.bin','rb').read(); open('obj/bootnorm.c','w').write('char bootnormal_code[] = {'+','.join(str(b) for b in d)+'};\n')"
wcc -0 -mm -os -s -zq -bt=dos -zl -fo=obj/fdk_boot.obj obj/bootnorm.c || exit 1
wcc -0 -mm -os -s -zq -w4 -bt=dos -zl -i=sdk -i=disk -fo=obj/RDFDISK.EXE.obj src/disk/RDFDISK.C || exit 1
wlink option quiet format dos name $O/RDFDISK.EXE file obj/rd2start.obj,obj/RDFDISK.EXE.obj,obj/fdk_glue.obj,obj/fdk_boot.obj$(for f in $FDK; do printf ",obj/fdk_$f.obj"; done) library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,map=obj/RDFDISK.EXE.map >/dev/null || { wlink option quiet format dos name $O/RDFDISK.EXE file obj/rd2start.obj,obj/RDFDISK.EXE.obj,obj/fdk_glue.obj,obj/fdk_boot.obj$(for f in $FDK; do printf ",obj/fdk_$f.obj"; done) library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,map=obj/RDFDISK.EXE.map | grep -v "^$" | head -20; exit 1; }
python3 tools/rdrc.py src/disk/RDFDISK.RC obj/RDFDISK.res >/dev/null || exit 1; python3 tools/rd2link.py $O/RDFDISK.EXE "Festplatte" --res obj/RDFDISK.res >/dev/null
# Leistungsvergleich RD1 gegen RD2 (test/bench.sh): BENCH2 ueber die RD2-API, BENCH1 mit dem RD1-Renderer aus main
app test/bench/BENCH2.C BENCH2.EXE "Bench2"
app test/bench/FENBENCH.C FENBENCH.EXE "Fensterbench"   # Tempo der Oberflaeche, test/fenbench.sh
app test/bench/OBENCH.C OBENCH.EXE "Oberflaechenbench"   # Tempo mit laufendem Schreibtisch, test/obench.sh
( T=obj/bench1; mkdir -p $T; rm -f $T/*; cp test/bench/BENCH1.C $T/bench1.c; cp docs/rd1ref/gfx.c docs/rd1ref/mouse.c docs/rd1ref/gfx.h docs/rd1ref/mouse.h $T/
  cd $T && wcl -0 -ms -os -s -fpi -bt=dos -zq -fe=BENCH1.EXE bench1.c gfx.c mouse.c >/dev/null ) || echo "FEHLER BENCH1"
APPFLAGS=-fpi87 app apps/test/WURM.C WURM.EXE "Wurm"
for t in PING PONG RECHNE MEMTEST; do app apps/test/$t.C $t.EXE "$t"; done
app apps/test/DOSTEST.C DOSTEST.EXE "DOSTEST"
app apps/test/DOSART.C DOSART.EXE "DOSART"
# RD2/32 (PLAN_32BIT Schritt 4a, ab 386): RD32.MOD (Bruecke, Realmodus-Teil in Assembler) und 32-Bit-Programme
wasm -q -3 -fo=obj/rd32a.obj src/rd32/RD32A.ASM
wcc -3 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/RD32.MOD.obj src/rd32/RD32.C
wlink option quiet format dos name $O/RD32.MOD file obj/rd2mod.obj,obj/RD32.MOD.obj,obj/rd32a.obj library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,stack=16,map=obj/RD32.MOD.map disable 1172 >/dev/null
python3 tools/rdrc.py src/rd32/RD32.RC obj/RD32.res >/dev/null && python3 tools/rd2link.py $O/RD32.MOD "RD2/32" --type M --flags 0 --res obj/RD32.res >/dev/null
wasm -q -3 -fo=$O/RD32C0.OBJ sdk/RD32C0.ASM && wasm -q -3 -dVOLL -fo=$O/RD32C0V.OBJ sdk/RD32C0.ASM   # V: Vollzugriff (4 GB) statt Speicherschutz
wcc386 -bt=dos -mf -zl -zm -s -os -zq -w4 -3r -i=sdk -fo=$O/RD32LIB.OBJ sdk/RD32LIB.C   # -zm + eliminate: nur Benutztes ins Bild
wcc386 -bt=dos -mf -zl -zm -s -os -zq -w4 -3r -i=sdk -fo=$O/RD32PRG.OBJ sdk/RD32PRG.C   # nur Programme: DPMI-Speicher, Einsprung, Vollbild, Module laden
wasm -q -3 -fo=$O/RD32M0.OBJ sdk/RD32M0.ASM   # Startcode fuer 32-Bit-Module (.M32)
python3 tools/mk32api.py sdk/RD2API.H obj/RD32API.C >/dev/null && wcc386 -bt=dos -mf -zl -zm -s -os -zq -w4 -3r -i=sdk -fo=$O/RD32API.OBJ obj/RD32API.C   # Stufe 4b: alle einfachen API-Funktionen
wcc -0 -mm -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=$O/RD32STUB.OBJ sdk/RD32STUB.C
wcc386 -bt=dos -mf -zl -zm -s -os -fpc -zq -w4 -3r -i=sdk -fo=$O/RD32C.OBJ sdk/RD32C.C && python3 tools/objkurz.py $O/RD32*.OBJ && rm -f $O/RD32C.LIB && wlib -q -n $O/RD32C.LIB +$O/RD32C.OBJ   # C-Laufzeit fuer RD2/32 (string, stdlib, stdio, printf, time)
app32() {   # $1 Quelle  $2 EXE  $3 Anzeigename: 32-Bit-Bild (raw) + 16-Bit-Vorspann + .RC (BEDARF CPU 386); C-Laufzeit: sdk/rd32c vor Watcoms Headern, Gleitkomma -fpc
  local b=obj/$2; wcc386 -bt=dos -mf -zl -s -os -fpc -zq -w4 -3r $APP32INC -i=sdk/rd32c -i=sdk -fo=$b.o32 $1
  wlink option quiet format raw bin name $b.b32 option offset=0 file $O/RD32C0.OBJ,$b.o32$APP32OBJ,$O/RD32LIB.OBJ,$O/RD32PRG.OBJ,$O/RD32API.OBJ library $O/RD32C.LIB,$WATCOM/lib386/math3r.lib,$WATCOM/lib386/dos/clib3r.lib option nodefaultlibs,eliminate,start=rd32_kopf,map=$b.b32map 2>&1 | grep -v "W1014\|W1023" || true
  wlink option quiet format dos name $O/$2 file obj/rd2start.obj,$O/RD32STUB.OBJ library $O/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs >/dev/null
  python3 tools/rdrc.py "${1%.C}.RC" $b.res >/dev/null || exit 1
  python3 tools/rd32link.py $b.b32 $O/$2 "$3" --res $b.res >/dev/null
}
app32 apps/test32/VOLL32.C VOLL32.EXE "Voll32"
app32 apps/test32/VESA32.C VESA32.EXE "Vesa32"
app32 apps/test32/FEN32.C FEN32.EXE "Fen32"
app apps/test/VOLL2D.C VOLL2D.EXE "Vollbild 2D"   # ScreenOpen, ScreenSprite, ScreenFlip (22.12.2026)
app32 apps/test/VOLL2D.C VOLL2D32.EXE "Vollbild 2D"
app32 apps/test32/ZEILEN32.C ZEILEN32.EXE "Zeilentest"   # ScreenUpdateZeilen (22.12.2026)
app32 apps/test32/SCHUTZ32.C SCHUTZ32.EXE "Schutz32"
app32 apps/test32/GESAMT32.C GESAMT32.EXE "Gesamt32"
app32 apps/test32/TESTC32.C TESTC32.EXE "TestC32"
app32 apps/test32/GROSS32.C GROSS32.EXE "Gross32"   # Test speicher32.sh: 4 MB BSS, malloc bis NULL
app32 apps/test32/TAKT32.C TAKT32.EXE "Takt32"
app32 apps/test32/CD32.C CD32.EXE "CD-Musik 32"   # Cd* aus 32 Bit (22.12.2026)
mod32() {   # $1 Quelle  $2 .M32  $3 Exporte (Komma): 32-Bit-Modul, RD32M0 zuerst, ohne RD32PRG (das stellt das ladende Programm)
  local b=obj/$2; wcc386 -bt=dos -mf -zl -s -os -fpc -zq -w4 -3r -i=sdk/rd32c -i=sdk -fo=$b.o32 $1
  python3 tools/rd32mod.py $O/$2 "$3" $O/RD32M0.OBJ,$b.o32,$O/RD32LIB.OBJ,$O/RD32API.OBJ $O/RD32C.LIB,$WATCOM/lib386/math3r.lib,$WATCOM/lib386/dos/clib3r.lib >/dev/null || exit 1
  mv -f $O/$2.map $b.map
}
mod32 apps/test32/TESTM32.C TESTM32.M32 Addiere,Zaehler,Text,Ticks,Speicher,Fenster
# RD3D (docs/RD3D.md, 23.12.2026): Kern und Treiber als 32-Bit-Module, im Programm nur LIB.C und MATHE.C
wcc386 -bt=dos -mf -zl -zm -s -os -fpc -zq -w4 -3r -i=sdk/rd32c -i=sdk -i=src/rd3d -fo=obj/r3lib.o32 src/rd3d/LIB.C && wcc386 -bt=dos -mf -zl -zm -s -os -fpc -zq -w4 -3r -i=sdk/rd32c -i=sdk -i=src/rd3d -fo=obj/r3mathe.o32 src/rd3d/MATHE.C || exit 1
rm -f $O/RD3D.LIB; cp obj/r3lib.o32 obj/r3lib.obj; cp obj/r3mathe.o32 obj/r3mathe.obj; python3 tools/objkurz.py obj/r3lib.obj obj/r3mathe.obj; wlib -q -n $O/RD3D.LIB +obj/r3lib.obj +obj/r3mathe.obj || exit 1   # fuer das SDK
r3mod() {   # $1 Quelle  $2 Ausgabe  $3 Export  $4 weitere Objekte
  wcc386 -bt=dos -mf -zl -s -otex ${FP:--fpc} -zq -w4 -3r -i=sdk/rd32c -i=sdk -i=src/rd3d -fo=obj/$2.o32 $1 || exit 1
  python3 tools/rd32mod.py $O/$2 $3 $O/RD32M0.OBJ,obj/$2.o32$4,$O/RD32LIB.OBJ,$O/RD32API.OBJ $O/RD32C.LIB,$WATCOM/lib386/${FP:+math387r.lib,$WATCOM/lib386/}math3r.lib,$WATCOM/lib386/dos/clib3r.lib >/dev/null || exit 1
  mv -f $O/$2.map obj/$2.map
}
r3mod src/rd3d/KERN.C RD3DE.M32 R3Kern   # E: ohne 387, rechnet Gleitkomma ueber die Laufzeit
r3mod src/rd3d/SOFT.C SOFT3DE.3DT R3Treiber
FP="-fpi87 -fp3" r3mod src/rd3d/KERN.C RD3D.M32 R3Kern   # mit 387: Befehle direkt, ein Vielfaches schneller
FP="-fpi87 -fp3" r3mod src/rd3d/SOFT.C SOFT3D.3DT R3Treiber
r3mod src/rd3d/S3V.C S3V.3DT R3Treiber   # S3 ViRGE
FP="-fpi87 -fp3" r3mod src/rd3d/VOODOO.C VOODOO.3DT R3Treiber   # 3dfx Voodoo Graphics; nur mit 387
APP32OBJ=,obj/r3lib.o32,obj/r3mathe.o32 APP32INC=-i=src/rd3d app32 apps/test32/WUERFEL.C WUERFEL.EXE "Wuerfel"
APP32OBJ=,obj/r3lib.o32,obj/r3mathe.o32 APP32INC=-i=src/rd3d app32 apps/tafel3d/TAFEL3D.C TAFEL3D.EXE "3D-Testtafel"   # alle 3D-Funktionen in einem Bild (22.12.2026)
APP32OBJ=,obj/r3lib.o32,obj/r3mathe.o32 APP32INC="-i=src/rd3d -i=test/rd3d" app32 apps/test32/R3TEST.C R3TEST.EXE "R3Test"
app32 apps/test32/TESTMOD.C TESTMOD.EXE "TestMod"
app apps/test/AUSLTEST.C AUSLTEST.EXE "AUSLTEST"
app apps/test/SWAPTEST.C SWAPTEST.EXE "Speicher-Test"
app apps/test/PRNTEST.C PRNTEST.EXE "PRNTEST"
app apps/test/SNDTEST.C SNDTEST.EXE "SNDTEST"
app apps/test/MIXTEST.C MIXTEST.EXE "MIXTEST"
app apps/test/ENDTEST.C ENDTEST.EXE "ENDTEST"
app apps/test/VESATEST.C VESATEST.EXE "VESATEST"
app apps/test/GESAMT.C GESAMT.EXE "Gesamt"
app apps/test/NETTEST.C NETTEST.EXE "NETTEST"
app apps/test/NETFEHL.C NETFEHL.EXE "NETFEHL"
wcl -0 -ms -os -s -zq -bt=dos -fe=$O/FREIMEM.EXE -fo=obj/freimem.obj apps/test/FREIMEM.C >/dev/null
wcl -0 -ms -os -s -zq -bt=dos -fe=$O/TSRTEST.EXE -fo=obj/tsrtest.obj apps/test/TSRTEST.C >/dev/null
wcl -0 -ms -os -s -zq -w4 -bt=dos -k4096 -fe=$O/KMESS.EXE -fo=obj/kmess.obj test/k32/KMESS.C >/dev/null || echo "FEHLER KMESS"   # Messprogramm fuer RDKERN.SYS und DOS (docs/KERN32.md, "Messen")
python3 tools/mkpas.py $O/RD2.PAS 2>/dev/null || echo "FEHLER RD2.PAS"   # Unit RD2 fuer Turbo Pascal und Free Pascal (SDK)
# RD32MOD.EXE: 32-Bit-Module unter DOS fertigstellen (DOS-Fassung von rd32mod.py, mit sdk/MKM32.BAT)
wcl -0 -ms -os -s -zq -w4 -bt=dos -fe=$O/RD32MOD.EXE -fo=obj/rd32mod.obj tools/RD32MOD.C >/dev/null || echo "FEHLER RD32MOD"
wcl -0 -ms -os -s -zq -w4 -bt=dos -k4096 -fe=$O/ICO2RDB.EXE -fo=obj/ico2rdb.obj tools/ICO2RDB.C >/dev/null || echo "FEHLER ICO2RDB"   # Windows-Symbole umwandeln (SDK)
# RDRC.EXE: Ressourcen-Compiler und Linker fuer das SDK (DOS-Fassung von rdrc.py + rd2link.py)
# Stapel 6 KB (-k6144): main() hat allein 4 KB Puffer, mit den 2 KB Vorgabe lief er ueber (RD2AVERW.RC: keine Meldung, Haenger)
nasm -f bin -o obj/RD2PAS.BIN sdk/RD2PAS.ASM && python3 -c "d=open('obj/RD2PAS.BIN','rb').read(); open('obj/rd2pas.h','w').write('static const unsigned char rd2pas[%d] = {' % len(d) + ','.join(str(b) for b in d) + '};\\n')" && python3 tools/mkrdrcdef.py obj/rdrcdef.h && wcl -0 -ms -os -s -zq -w4 -bt=dos -k6144 -i=obj -fe=$O/RDRC.EXE -fo=obj/rdrc.obj tools/RDRC.C >/dev/null || echo "FEHLER RDRC"
python3 tools/mkfont.py $O >/dev/null
python3 tools/mkschmal.py $O                  # SYSK.FNT: schmale Schrift fuer 320 Punkte Breite
# Einrichtung: normales DOS-Programm (Small, Watcom-Bibliothek), laeuft ohne RetroDesk
$W -fpi87 -fo=obj/setasm.obj src/setup/SETASM.ASM
# RDSYS.EXE: FreeDOS SYS (GPL v2) unveraendert als eigenes DOS-Programm, RD2SETUP ruft es mit /UPDATE (Festplatte startfaehig)
mkdir -p obj/sys; for t in 12 16; do nasm -dISFAT$t -i src/disk/fdsys/ src/disk/fdsys/boot.asm -o obj/sys/fat${t}com.bin || exit 1
  python3 -c "import sys; d=open(sys.argv[1],'rb').read(); print('unsigned char %s[] = {' % sys.argv[2]); print(','.join('0x%02X' % c for c in d)); print('};')" obj/sys/fat${t}com.bin fat${t}com > obj/sys/fat${t}com.h; done
for t in 32chs:boot32 32lba:boot32lb; do n=${t%%:*}; nasm -i src/disk/fdsys/ src/disk/fdsys/${t#*:}.asm -o obj/sys/fat$n.bin || exit 1   # FAT32 (PLAN_FS 1, 25.11.2026)
  python3 -c "import sys; d=open(sys.argv[1],'rb').read(); print('unsigned char %s[] = {' % sys.argv[2]); print(','.join('0x%02X' % c for c in d)); print('};')" obj/sys/fat$n.bin fat$n > obj/sys/fat$n.h; done
for f in sys fdkrncfg talloc kernel/prf; do wcc -0 -ms -zp1 -os -s -zq -bt=dos -DFORSYS -DWITHFAT32 -i=src/disk/fdsys/hdr -i=obj/sys -fo=obj/sys/${f##*/}.obj src/disk/fdsys/$f.c >/dev/null || exit 1; done
wlink option quiet system dos name $O/RDSYS.EXE file obj/sys/sys.obj,obj/sys/fdkrncfg.obj,obj/sys/talloc.obj,obj/sys/prf.obj >/dev/null || exit 1
# COMMAND.COM: FreeCOM 0.85a deutsch (GPL v2) unveraendert, Diskette 3; INSTALL kopiert es nach C:\RD2 (31.10.2026)
cp src/disk/freecom/COMMAND.COM $O/COMMAND.COM
cp src/disk/cwsdpmi/CWSDPMI.EXE $O/CWSDPMI.EXE   # DPMI-Host fuer DJGPP-Programme (PLAN_32BIT Schritt 3, nur ab 386 installiert)
wcc -0 -ms -os -s -zq -w4 -bt=dos -zl -fo=obj/rd2setup.obj src/setup/RD2SETUP.C
wlink option quiet,dosseg format dos name $O/RD2SETUP.EXE file obj/setasm.obj,obj/rd2setup.obj library $WATCOM/lib286/dos/clibs.lib option nodefaultlibs,map=obj/rd2setup.map >/dev/null   # eigener Startcode und Laufzeit (SETLIB.H)
# G12-Test: LEER.EXE mit Mindestzuteilung FFFFh (Bild + minalloc laeuft ueber 64K Paragraphen), muss RD_ERR_FORMAT liefern
python3 -c "import sys; d=bytearray(open('$O/LEER.EXE','rb').read()); d[10:12]=b'\xff\xff'; open('$O/UEBER.EXE','wb').write(d)"
bash tools/mkk32.sh >/dev/null   # DOS-freier 32-Bit-Kern RDKERN.SYS und seine Treiber *.K32 (docs/KERN32.md)
python3 tools/mktlst.py $O   # Liste der Treiber fuer Setup und Hardwareverwaltung (21.12.2026)
python3 tools/budget.py $O ${1:+$1}
