#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): Dateisystem und Dateifunktionen. FCB, Geraetenamen, Sprung aus INT 23h, beschaedigte Dateisysteme, Partitionen, E/A-Fehler, Zufallsfolgen gegen ein Modell.
# datei32.sh [api|kaputt|teile|fehler|zufall]; KERN=Pfad prueft einen anderen Kern
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
mkdir -p obj/datei32; for n in DATEI32:s FSOP:l; do m=${n#*:}; n=${n%:*}; wcl -q -bt=dos -m$m -os -w0 -s -fo=obj/datei32/$n.OBJ -fe=obj/datei32/$n.EXE test/k32/$n.C || exit 1; done
python3 test/datei32.py "$@"; R=$?
[ $R = 0 ] && echo "datei32: alles ok" || echo "datei32: Fehler"; exit $R
