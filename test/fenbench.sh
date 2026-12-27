#!/bin/bash
# Tempo der Oberflaeche: FENBENCH.EXE in DOSBox, 8086 mit 315 Takten je ms (ungefaehr ein XT mit 4,77 MHz), CGA, Hercules, VGA s/w.
# Aufruf: fenbench.sh [Ordner mit den Programmen, Vorgabe out]. Ausgabe ms je Vorgang. Grenzwerte (CGA) fangen grobe Rueckschritte ab.
cd "$(dirname "$0")/.."; P=${1:-out}; W=obj/fenb; F=0
. test/gemein.inc; braucht dosbox
for m in "cga CGA" "hercules HGC" "vgaonly VGA"; do set -- $m
  python3 -c "import shutil; shutil.rmtree('$W', True)"; mkdir -p $W/RD2; cp $P/{RD2.EXE,*.MOD,*.DRV,*.LNG} $(schriften $P) out/FENBENCH.EXE $W/RD2/
  printf '[sdl]\nfullscreen=false\n[dosbox]\nmachine=%s\nmemsize=1\n[cpu]\ncore=normal\ncputype=8086\ncycles=fixed 315\n[mixer]\nnosound=true\n[speaker]\npcspeaker=false\n' $1 > $W/c.conf
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 280 dosbox -conf $W/c.conf -c "mount c $W" -c "c:" -c "cd \\RD2" -c "C:\\RD2\\RD2.EXE /D /NOMAUS /$2 C:\\RD2\\FENBENCH.EXE > \\LOG.TXT" -c exit >/dev/null 2>&1
  tr -d '\r' < $W/LOG.TXT | grep "^FENBENCH.* ms$" | sed "s/^FENBENCH: //; s/^/$2 /" > obj/fenb_$2.txt
  grep -q "FENBENCH: fertig" $W/LOG.TXT && grep -q "Speicher vollstaendig zurueck" $W/LOG.TXT && echo "ok     $2: bis Ende, Speicher zurueck" || { echo "FEHLER $2: nicht bis Ende"; tr -d '\r' < $W/LOG.TXT | tail -4; F=1; }
done
paste -d'|' obj/fenb_CGA.txt obj/fenb_HGC.txt obj/fenb_VGA.txt | sed 's/ ms//g; s/|[A-Z]* [^|0-9]*/ | /g; s/^CGA //' | awk 'BEGIN{print "ms je Vorgang: CGA | Hercules | VGA s/w"} {print}'
exit $F
