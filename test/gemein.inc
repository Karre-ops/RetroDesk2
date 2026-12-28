# Gemeinsames der Testskripte, nach dem cd einbinden: . test/gemein.inc
# Rueckgabewerte: 0 bestanden, 1 Fehler, 77 ausgelassen (Emulator oder Werkzeug fehlt, test/voll.sh zeigt das getrennt).
ausgelassen() { echo "AUSGELASSEN $(basename "$0" .sh): $*"; exit 77; }
vorhanden() { type -ap "$1" 2>/dev/null | grep -qv '/test/huelle/'; }   # die Huellen selbst zaehlen nicht
braucht() { local w; for w; do vorhanden "$w" || ausgelassen "$w fehlt"; done; }
# gezaehlt "$@": Rueckgabe nach der Ausgabe. Eine FEHLER-Zeile oder ein Lauf ohne eine einzige ok-Zeile ergibt 1.
gezaehlt() {
  [ "$GEZAEHLT" = "test/$(basename "$0")" ] && return
  local p rc s; s=test/$(basename "$0"); p=obj/gezaehlt_$(basename "$0" .sh)_$$.txt   # nach dem cd gilt ein relatives $0 nicht mehr
  GEZAEHLT=$s bash "$s" "$@" 2>&1 | tee $p; rc=${PIPESTATUS[0]}
  grep -q '^FEHLER' $p && rc=1
  [ $rc = 0 ] && ! grep -q '^ok' $p && { echo "FEHLER keine einzige Pruefung gelaufen"; rc=1; }
  rm -f $p; exit $rc
}
# Disketten immer aus dem aktuellen Stand in out/ (unter 2 s): frisch satz | verteilung | hdd
frisch() {
  export TESTLOG=1   # Protokoll auf COM1: solche Saetze nie verteilen, vorher tools/mkset.sh und mkverteil.sh ohne TESTLOG
  bash tools/mkset.sh >/dev/null 2>&1 || { echo "FEHLER mkset"; exit 1; }
  case $1 in verteilung) bash tools/mkverteil.sh >/dev/null 2>&1 || { echo "FEHLER mkverteil"; exit 1; };; hdd) bash tools/mkftp.sh >/dev/null 2>&1 || { echo "FEHLER mkftp"; exit 1; };; esac
}
# vorher PLATTE TEST: PLATTE stammt aus einem anderen Test. Fehlt sie oder ist sie aelter als der Bau in out/, laeuft der Test vorher.
vorher() {
  [ -f "$1" ] && [ -z "$(find out -maxdepth 1 -type f -newer "$1" | head -1)" ] && return
  echo "       $1 fehlt oder ist aelter als out/: test/$2.sh laeuft vorher"; rm -f "$1"
  (unset GEZAEHLT FALL; bash test/$2.sh > obj/vorher_$2.txt 2>&1 < /dev/null); [ $? = 0 ] && [ -f "$1" ] && return
  echo "FEHLER test/$2.sh vorher nicht bestanden (obj/vorher_$2.txt)"; exit 1
}
# oberflaeche BILD: 640x480 mit Menueleiste, links "RD" (ein leerer Grafikschirm zaehlt nicht)
oberflaeche() { python3 test/bildtext.py "$1" 8 1 2 2>/dev/null | grep -qx RD; }
# dosmelden NAME: welches DOS lief, fuer die Ergebniszeile von voll.sh (sonst melden es die Huellen in test/huelle)
dosmelden() { [ -z "$DOSLISTE" ] || echo "$*" >> "$DOSLISTE"; }
# schriften [ORDNER]: Schriftdateien fuer die DOSBox-Ordner. Wie tools/mkdisk.sh ohne SYSK.FNT (schmale Schrift auf 320 Punkten), ausser mit SYSK=1;
# die Bildreferenzen auf 320x200 zeigen SYS8.FNT. Die schmale Schrift selbst prueft test/schmal.sh.
schriften() { local f; for f in "${1:-out}"/*.FNT; do [ "${f##*/}" = SYSK.FNT ] && [ -z "$SYSK" ] || echo "$f"; done; }
