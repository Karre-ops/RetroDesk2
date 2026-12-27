#!/bin/bash
# Symbole fremder Programme. 1. ICO2RDB.EXE (DOS, SDK) gegen tools/ico2rdb.py: Windows-Symbole mit 1, 4, 8, 24, 32 Bit, andere
# Groessen, mehrere Bilder, PNG, kaputte Dateien: RDB byte-gleich, Fehler gleich. RDRC lehnt ein Windows-Symbol verstaendlich ab.
# 2. Paket mit NAME.ICO (mkrdp.py). 3. Programm mit eigenem farbigem Symbol im Dateimanager (VGA16, VGA s/w, CGA): als UHR.EXE geht es
# vor FARBSYM.DAT, als FREMD.EXE ohne Eintrag dort. NOTIZ.EXE (Symbol s/w) behaelt die Farbe aus FARBSYM.DAT. Referenzen test/ref/ico_*.png.
cd "$(dirname "$0")/.."
. test/gemein.inc; braucht dosbox
W=obj/icot; F=0; IMG=obj/ico.img; SER=obj/ico_com1.txt; SOCK=/tmp/qmon_ico.sock
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
python3 -c "import shutil; shutil.rmtree('$W', True)"; mkdir -p $W/TYPEN $W/paket; cp out/{ICO2RDB,RDRC}.EXE $W/
python3 - $W <<'P' || exit 1
import struct, sys, random
W = sys.argv[1]; random.seed(7)
def bild(w, h, bpp, alpha=False):
    """Roter Kreis mit gelbem Rand und blauem Kern, aussen durchsichtig"""
    def far(x, y):
        r = ((x + .5) / w - .5) ** 2 + ((y + .5) / h - .5) ** 2
        return None if r > .24 else (250, 240, 20) if r > .16 else (220, 10, 20) if r > .04 else (10, 20, 230)
    pal = [(0,0,0),(128,0,0),(0,128,0),(128,128,0),(0,0,128),(128,0,128),(0,128,128),(192,192,192),(128,128,128),(255,0,0),(0,255,0),(255,255,0),(0,0,255),(255,0,255),(0,255,255),(255,255,255)]
    if bpp == 8: pal = [(random.randrange(256), random.randrange(256), random.randrange(256)) for _ in range(256)]
    if bpp == 1: pal = [(0,0,0),(255,255,255)]
    px = b""; ma = b""
    for y in range(h - 1, -1, -1):
        z = [far(x, y) for x in range(w)]
        if bpp >= 24: r = b"".join(bytes((c or (0,0,0))[::-1]) + (bytes([255 if c else 0]) if alpha else b"\0" if bpp == 32 else b"") for c in z)
        else:
            v = 0
            for c in z: v = v << bpp | (min(range(len(pal)), key=lambda i: sum((a - b) ** 2 for a, b in zip(pal[i], c))) if c else 0)
            r = (v << (-w * bpp) % 8).to_bytes((w * bpp + 7) // 8, "big")
        px += r.ljust((w * bpp + 31) // 32 * 4, b"\0")
        v = 0
        for c in z: v = v << 1 | (c is None)
        ma += (v << -w % 8).to_bytes((w + 7) // 8, "big").ljust((w + 31) // 32 * 4, b"\0")
    p = b"".join(bytes(c[::-1]) + b"\0" for c in pal) if bpp <= 8 else b""
    return struct.pack("<IIIHHIIIIII", 40, w, 2 * h, 1, bpp, 0, 0, 0, 0, 0, 0) + p + px + ma
def ico(n, *bs):
    o = struct.pack("<HHH", 0, 1, len(bs)); p = 6 + 16 * len(bs)
    for b in bs: o += struct.pack("<BBBBHHII", 0, 0, 0, 0, 1, 0, len(b), p); p += len(b)
    open(f"{W}/{n}.ICO", "wb").write(o + b"".join(bs))
png = b"\x89PNG\r\n\x1a\n" + bytes(range(60))
ico("I1", bild(32, 32, 1)); ico("I4", bild(32, 32, 4)); ico("I8", bild(32, 32, 8)); ico("I24", bild(32, 32, 24)); ico("I32", bild(32, 32, 32, True)); ico("I32M", bild(32, 32, 32))
ico("K16", bild(16, 16, 4)); ico("G48", bild(48, 48, 8)); ico("G256", bild(256, 256, 32, True)); ico("UNG", bild(21, 37, 24))
ico("MEHR", bild(16, 16, 4), png, bild(48, 48, 32, True), bild(32, 32, 8), bild(32, 32, 1), bild(32, 32, 4))
ico("PNG", png); ico("KURZ", bild(32, 32, 8)[:900]); open(f"{W}/KEIN.ICO", "wb").write(b"RDB1 ist kein ICO")
P
ALLE="I1 I4 I8 I24 I32 I32M K16 G48 G256 UNG MEHR"; BOES="PNG KURZ KEIN"
: > $W/T.BAT; for n in $ALLE $BOES; do python3 tools/ico2rdb.py $W/$n.ICO $W/$n.PY 2>/dev/null; printf 'ICO2RDB %s.ICO %s.RDB > %s.TXT\r\nif errorlevel 1 echo FEHLERCODE >> %s.TXT\r\n' $n $n $n $n >> $W/T.BAT; done
cp out/LEER.EXE $W/FREMD.EXE; cp out/LEER.EXE $W/BOES.EXE; printf 'SYMBOL 1 "MEHR.RDB"\r\n' > $W/FREMD.RC; printf 'SYMBOL 1 "MEHR.ICO"\r\n' > $W/BOES.RC
printf 'RDRC FREMD.RC FREMD.EXE "Fremd" > FREMD.TXT\r\nRDRC BOES.RC BOES.EXE "Boes" > BOES.TXT\r\necho ENDE > ENDE.TXT\r\nexit\r\n' >> $W/T.BAT
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 100 dosbox -noconsole -c "mount c $W" -c "c:" -c "T.BAT" -exit >/dev/null 2>&1
ok "DOSBox-Lauf fertig" "[ -f $W/ENDE.TXT ]"
for n in $ALLE; do ok "$n.ICO: ICO2RDB = ico2rdb.py ($(tr -d '\r' < $W/$n.TXT | sed 's/.*: //'))" "[ -s $W/$n.PY ] && cmp -s $W/$n.PY $W/$n.RDB"; done
for n in $BOES; do ok "$n.ICO abgelehnt: $(tr -d '\r' < $W/$n.TXT | head -1)" "grep -q FEHLERCODE $W/$n.TXT && [ ! -e $W/$n.PY ]"; done
cmp -s $W/MEHR.RDB $W/I4.RDB; ok "aus mehreren Bildern 32 x 32 mit 16 Farben genommen" "[ $? = 0 ]"
python3 tools/rdrc.py $W/BOES.RC $W/b.res >$W/BOESPY.TXT 2>&1; ok "RDRC und rdrc.py: $(tr -d '\r' < $W/BOES.TXT | head -1)" "grep -q ICO2RDB $W/BOES.TXT && grep -q ICO2RDB $W/BOESPY.TXT"
# Paket
cp $W/MEHR.ICO $W/paket/FREMD.ICO; cp $W/FREMD.EXE $W/paket/; printf '[Paket]\r\nName=Fremd\r\nKurzname=FREMD\r\nVersion=1.0\r\nProgramm=FREMD.EXE\r\nSymbol=FREMD.RDB\r\n[Dateien]\r\n1=*\r\n' > $W/paket/INSTALL.INI
python3 tools/mkrdp.py $W/FREMD.RDP $W/paket > $W/rdp.txt 2>&1; ok "Paket mit FREMD.ICO: Symbol umgewandelt $(tail -1 $W/rdp.txt)" "unzip -p $W/FREMD.RDP FREMD.RDB | cmp -s - $W/MEHR.PY"
# Anzeige
Q() { QMON=$SOCK timeout 60 python3 test/qemu/qmon.py "$@"; }
waitn() { local r; for r in $(seq 400); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -c -- "$1")" -ge "$2" ] && return 0; sleep 0.2; done; echo "FEHLER: warte vergeblich auf '$1' ($2)"; F=1; return 1; }
cp $W/FREMD.EXE $W/TYPEN/UHR.EXE; cp $W/FREMD.EXE $W/TYPEN/FREMD.EXE; cp out/NOTIZ.EXE $W/TYPEN/; Z=$W/ae.txt; printf '@echo off\n' > $Z
i=0; for g in VGA16 VGAMONO CGA; do i=$((i + 1)); printf "[System]\r\nGrafik=$g\r\n[Dateimanager]\r\nDiskSymbole=1\r\n" > $W/INI$i.TXT; o=/NOMAUS; [ $g = VGAMONO ] && o="/NOMAUS /VGA"; [ $g = CGA ] && o="/NOMAUS /CGA"
  printf 'copy A:\\INI%s.TXT A:\\RD2\\RD2.INI > NUL\nA:\\RD2\\RD2.EXE %s A:\\RD2\\RDDATEI.EXE T A:\\TYPEN\\\n' $i "$o" >> $Z; done; printf 'rem RDSYMB.MOD\nA:\\FDAPM.COM POWEROFF\n' >> $Z
FMT=1440 bash tools/mkdisk.sh $IMG $Z >/dev/null && mcopy -o -i $IMG $W/INI?.TXT ::/ && mcopy -o -i $IMG out/{FARBSYM.DAT,VGA16.DRV} ::/RD2/ && mcopy -m -s -i $IMG $W/TYPEN ::/ || exit 1
rm -f $SER $SOCK obj/ico_*.ppm; touch $SER
timeout 200 qemu-system-i386 -m 1 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1 & QP=$!
r=0; for k in vga16 vga cga; do r=$((r + 1)); waitn "DATEI: bereit" $r && waitn "DATEI: Symbol .*UHR.EXE" $r || break; sleep 1; Q "screendump obj/ico_$k.ppm" "sendkey alt-x"; waitn "Speicher vollstaendig zurueck" $r || break; done
wait $QP; ok "drei Laeufe bis Ende, Speicher vollstaendig zurueck" "[ \$(grep -c 'Speicher vollstaendig zurueck' $SER) = 3 ]"
for k in vga16 vga cga; do
  python3 -c "import sys; from PIL import Image; b = Image.open(sys.argv[1]).convert('RGB'); b.crop((0, 0, 330, b.size[1] - (48 if b.size[1] > 200 else 30))).save(sys.argv[1])" obj/ico_$k.ppm && python3 test/bildvergleich.py obj/ico_$k.ppm test/ref/ico_$k.png || F=1; done
exit $F
