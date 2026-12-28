#!/bin/bash
# T6 (docs/S3.md, 22.12.2026): S3.DRV auf der Trio64-Nachbildung von DOSBox 0.74-3. S3TEST.EXE zeichnet sechs Bilder,
# je Modus einmal in Software (Beschleunigung=0) und einmal mit der 2D-Einheit (1): der Bildspeicher muss Byte fuer Byte
# gleich sein. Dazu: Chip wirklich benutzt (Kennzeichen), Zeiger in Hardware, keine unbekannten Befehle (DOSBox-Meldungen
# "XGA:"; 42E8h und 4AE8h, Ruecksetzen und Einschalten, kennt DOSBox nicht und braucht es nicht), Speicher zurueck. Kein Beleg fuer echte Karten und keine Aussage ueber deren Geschwindigkeit.
# Aufruf: bash test/s3.sh [Modus ...]
# EMU=dosbox (Vorgabe, nur Trio64, 2 MB) oder EMU=dosbox-x (4 MB) mit MACH=svga_s3trio64|svga_s3trio32|svga_s3trio64v+|
# svga_s386c928|svga_s3vision864|svga_s3vision868|svga_s3vision964|svga_s3vision968 (S3.DRV) oder svga_s3virge|svga_s3virgevx (S3V.DRV).
# DBX=Pfad nimmt ein anderes DOSBox-X (3D der ViRGE braucht 2026.12.01 oder neuer).
# KSTART=rd2 oder dos: von einem Startabbild statt im DOS von DOSBox (test/kgrafik.sh, nur DOSBox-X).
# BES=2 schaltet den Chipweg auch fuer ungepruefte Chips an (KI_UNGEPRUEFT).
cd "$(dirname "$0")/.."; F=0; EMU=${EMU:-dosbox}; MACH=${MACH:-svga_s3}; BES=${BES:-1}
. test/gemein.inc; . test/kstart.inc; braucht "${DBX:-$EMU}"; AB=$PWD/obj/${KD}s3/$EMU-$MACH   # KSTART: siehe kstart.inc
DRV=S3.DRV; KF=239; case $MACH in *virge*) DRV=S3V.DRV; KF=111;; *928|*964|*968) KF=207;; esac   # 928, 964, 968: Zeiger in Software
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
X=; [ $EMU = dosbox-x ] && X='-fastlaunch -nomenu -nogui'
lauf() {   # $1 Modus, $2 Beschleunigung, $3 Maus-Schalter
  R=$AB/$1_$2${3:-/MAUS}; python3 -c "import shutil; shutil.rmtree('$R', True)"; mkdir -p $R/RD2
  cp out/RD2.EXE out/*.MOD out/$DRV out/VGA16.DRV out/VGAM.DRV out/SPEAKER.DRV $(schriften) out/S3TEST.EXE $R/RD2/
  printf '[System]\r\nGrafik=KARTE\r\nProfil=KOMFORT\r\nKarte=%s\r\nModus=%s\r\nBeschleunigung=%s\r\n' $DRV $1 $2 > $R/RD2/RD2.INI
  printf '[sdl]\nfullscreen=false\n[dosbox]\nmachine=%s\nvmemsize=4\nmemsize=4\n[cpu]\ncore=normal\ncputype=386\ncycles=fixed 60000\n[mixer]\nnosound=true\n[speaker]\npcspeaker=false\n' $MACH > $R/c.conf
  M=(); [ -n "$3" ] || [ -z "$KSTART" ] || { cp out/RDMAUS.COM $R/RD2/; M=(RDMAUS.COM); }   # ohne DOSBox-DOS gibt es keinen fertigen INT 33h
  dbxlauf $R 300 "${M[@]}" "C:\\RD2\\RD2.EXE /D $3 S3TEST.EXE > C:\\LOG.TXT"
  tr -d '\r' < $R/LOG.TXT > $R/log.txt
}
hex() { grep "$1" $2 | grep -o '0x[0-9A-Fa-f]*' | while read v; do printf '%d ' $v; done; }
ALLE='640x480x8 640x480x16 640x480x32 800x600x8 800x600x16 800x600x32 1024x768x8 1024x768x16'
[ $EMU = dosbox-x ] && ALLE="$ALLE 1024x768x32"   # braucht mehr als 2 MB
[ $DRV = S3V.DRV ] && ALLE='640x480x8 640x480x15 640x480x16 800x600x8 800x600x15 800x600x16 1024x768x8 1024x768x15 1024x768x16'   # die 2D-Einheit kann kein 32 Bit
for m in ${@:-$ALLE}; do
  lauf $m 0 /NOMAUS; lauf $m $BES /NOMAUS; A=$AB/${m}_0/NOMAUS; B=$AB/${m}_$BES/NOMAUS
  b=${m##*x}; [ $b = 15 ] && b=16   # 15 Bit: zwei Bytes je Punkt, GetCaps meldet 16
  pr "$m: beide Laeufe bis Ende, $b Bit, Speicher zurueck" "for l in $A $B; do grep -q 'S3TEST: fertig' \$l/log.txt && grep -q 'Speicher vollstaendig zurueck' \$l/log.txt && [ \"\$(hex 'S3TEST: Bit' \$l/log.txt)\" = '$b ' ] || exit 1; done"
  pr "$m: Chip aus (0) und an (1)" "[ \"\$(hex 'RDFB: Chipteile' $A/log.txt)\" = '0 ' ] && [ \"\$(hex 'RDFB: Chipteile' $B/log.txt)\" = '$KF ' ]"
  for i in 1 2 3 4 5 6; do pr "$m: Bild $i mit Chip gleich Software" "cmp -s $A/RD2/BILD$i.BIN $B/RD2/BILD$i.BIN"; done
  [ $EMU$m = dosbox800x600x32 ] ||             # 2 MB: unter dem Bild bleiben nur 54 Zeilen
  pr "$m: Ablage im Bildspeicher (Bild 6 = Bild 5)" "cmp -s $B/RD2/BILD5.BIN $B/RD2/BILD6.BIN && ! grep -q 'keine Ablage' $B/log.txt"
  pr "$m: DOSBox kennt alle Chipbefehle" "! grep 'XGA:' $B/dosbox.txt | grep -qv 'port 4[2a]e8 '"
  rm -f $A/RD2/*.BIN $B/RD2/BILD*.BIN              # bis 18 MB je Lauf
  echo "       Zeit je Bild (ms, nur DOSBox): Software $(hex 'Zeit ms' $A/log.txt)| Chip $(hex 'Zeit ms' $B/log.txt)"
done
# Zeiger in Hardware: Maus aus DOSBox, Pfeil oder Sanduhr von RD2 (Form im letzten KB: je 16 Punkte ein Wort UND, ein Wort XOR)
if [ $KF = 111 ]; then lauf 640x480x16 $BES; Z=$AB/640x480x16_$BES/MAUS
pr "Zeiger: an, Mitte des Schirms, Form am Ende des Bildspeichers" "python3 -I - $Z <<'P'
import sys,re
z=sys.argv[1]; r={}
for l in open(z+'/log.txt'):
    m=re.search(r'CR45\\+ 0x([0-9A-Fa-f]+)',l)
    if m: v=int(m[1],16); r[0x45+(v>>8)]=v&255
f=open(z+'/RD2/ZEIGER.BIN','rb').read()
x=r[0x46]<<8|r[0x47]; y=r[0x48]<<8|r[0x49]
u=f[:4]==b'\\0\\3\\0\\0'; h=7*u   # S3TEST holt keine Nachrichten: RD2 zeigt die Sanduhr (Mitte 7, 7) statt des Pfeils (0, 0)
ok=r[0x45]&1 and abs(x+h-320)<3 and abs(y+h-240)<3 and not r[0x4e] and not r[0x4f]
ok=ok and f[:16]==(b'\\0\\3\\0\\0' if u else b'\\x7f\\xff\\0\\0')+b'\\xff\\xff\\0\\0'*3 and f[32:36]==(b'\\x80\\7\\x3f\\xf0' if u else b'\\x1f\\xff\\x40\\0') and f[256:]==b'\\xff\\xff\\0\\0'*192
sys.exit(not ok)
P"
pr "Zeiger bleibt beim Zeichnen darunter stehen" "[ \"\$(hex 'Zeiger nach dem Zeichnen' $Z/log.txt)\" = '1 ' ]"
fi
[ $F = 0 ] && echo "s3: alle ok"; exit $F
