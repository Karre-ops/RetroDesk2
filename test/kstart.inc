# DOSBox-X-Laeufe der Grafiktests, nach gemein.inc einbinden (s3.sh, s3d.sh, voodoo.sh, voll2d.sh).
# KSTART leer: im eingebauten DOS von DOSBox. KSTART=rd2 (RDKERN.SYS) oder KSTART=dos (FreeDOS): Startdiskette und Festplattenabbild C:,
# in DOSBox-X mit boot gestartet (test/kgrafik.sh). Die Pruefungen der Skripte bleiben dieselben.
KD=${KSTART:+kgrafik/$KSTART/${KABL:+$KABL/}}   # eigene Ablage unter obj/, KABL: Unterordner
[ -z "$KSTART" ] || DBX=${DBX:-$HOME/emulatoren/dosbox-x-2026.12.01/dosbox-x.sh}
# dbxlauf ORDNER SEKUNDEN BEFEHL...: ORDNER (absolut) ist C:, Einstellungen in ORDNER/c.conf, Befehle laufen in C:\RD2. ENDE=nein: der Lauf
# endet nur durch die Zeitgrenze. IN=Ordner: aktueller Ordner des Emulators (dorthin kommen Bilder).
dbxlauf() {
  local r=$1 z=$2 b a=(); shift 2
  [ -z "$KSTART" ] || { abbildlauf "$r" "$z" "$@"; return; }
  for b; do a+=(-c "$b"); done
  (cd "${IN:-.}" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL $z "${DBX:-$EMU}" $X -conf $r/c.conf -c "mount c $r" -c c: -c "cd \\RD2" "${a[@]}" -c exit > $r/dosbox.txt 2>&1) 2>/dev/null
}
# KGIFT=Ordner (Gegenprobe): seine Dateien ersetzen gleichnamige in C:\RD2, leere loeschen sie dort. KZEIT=Sekunden: andere Zeitgrenze.
abbildlauf() {
  local r=$1 z=${KZEIT:-$2} n=${1##*/obj/} b rc s dos cf m=64 k; k=$((m * 2048 / 1008)); shift 2
  for b in ${KGIFT:+"$KGIFT"/*}; do [ ! -f $r/RD2/${b##*/} ] || if [ -s $b ]; then cp $b $r/RD2/; else rm -f $r/RD2/${b##*/}; fi; done
  # Platte: eine Partition FAT16 ab Sektor 63, 16 Koepfe, 63 Sektoren
  python3 - $r/c.img $k <<'P'
import sys, struct
f, z = sys.argv[1], int(sys.argv[2]); d = bytearray(512)
d[446:462] = bytes([0x80, 1, 1, 0, 6, 15, 63 | ((z - 1) >> 8 & 3) << 6, (z - 1) & 255]) + struct.pack('<II', 63, z * 1008 - 63); d[510:512] = b'\x55\xAA'
with open(f, 'wb') as h: h.write(d); h.truncate(z * 1008 * 512)
P
  mformat -i $r/c.img@@32256 -T $((k * 1008 - 63)) -h 16 -s 63 -H 63 -v PLATTE :: && mcopy -s -i $r/c.img@@32256 $r/RD2 ::/ || { echo "FEHLER $n: Platte nicht gebaut"; F=1; return; }
  { echo '@ECHO OFF'; echo 'C:'; echo 'CD \RD2'
    for b; do [ $KSTART = rd2 ] && [[ $b == CWSDPMI* ]] && continue; echo "$b"; done   # RDKERN bringt DPMI selbst mit
    echo 'A:\FDAPM.COM POWEROFF'; } > $r/ae.txt
  (unset KERN32; [ $KSTART = dos ] || export KERN32=1; FMT=720 NUR=KEINE bash tools/mkdisk.sh $r/a.img $r/ae.txt > /dev/null) || { echo "FEHLER $n: Startdiskette nicht gebaut"; F=1; return; }
  dos=$(python3 test/huelle/dosart.py qemu-system-i386 -boot a -fda $r/a.img); dosmelden "$dos"   # welcher Kern auf der Diskette liegt
  cf=$r/k.conf; { cat $r/c.conf; printf '\n[serial]\nserial1=file file:%s\n' $r/com1.txt; } > $cf
  (cd "${IN:-.}" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL $z "$DBX" $X -conf $cf -c "imgmount 0 $r/a.img -t floppy -fs none" -c "imgmount 2 $r/c.img -t hdd -fs none -size 512,63,16,$k" -c "boot -l a" > $r/dosbox.txt 2>&1) 2>/dev/null; rc=$?
  mcopy -s -n -o -i $r/c.img@@32256 '::/*' $r/ 2>/dev/null; rm -f $r/c.img $r/a.img
  [ "$ENDE" != nein ] || [ -f $r/LOG.TXT ] || : > $r/LOG.TXT   # bis zur Zeitgrenze nie geschlossen, steht dann nicht im Verzeichnis
  [ -f $r/com1.txt ] && s=$(tr -d '\r' < $r/com1.txt)
  if [ $KSTART = rd2 ]; then grep -aq '^K32: RD2-Kern, Start' <<< "$s" && grep -aq '^K32: Lader:' <<< "$s" && ! grep -aq 'K32: HALT\|K32: ABSTURZ' <<< "$s"; else [[ $dos == FreeDOS* ]] && ! grep -aq 'K32:' <<< "$s"; fi
  if [ $? = 0 ] && { [ "$ENDE" = nein ] || [ $rc = 0 ]; }; then echo "ok     $n: $dos$([ $KSTART = dos ] || echo ', kein Halt, kein Absturz')$([ "$ENDE" = nein ] || echo ', selbst ausgeschaltet')"
  else echo "FEHLER $n: $dos, Rueckgabe $rc$([[ $rc = 124 || $rc = 137 ]] && [ "$ENDE" != nein ] && echo ' (Zeitgrenze)')"; tail -5 <<< "$s" | sed 's/^/       COM1: /'; F=1; fi
}
