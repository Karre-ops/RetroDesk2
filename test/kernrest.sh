#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): Verhalten wie DOS und DPMI 0.9 an den Raendern - Debugger (4B01h), INT 23h/24h, BREAK, Strg+Pause, Tabulatoren, umgeleitete
# Eingabe, CALL 5, Listen von 52h, EXEPACK, Interruptcontroller umgestellt, CLI+HLT, seltene Befehle, DPMI-Ausnahmen, -Bloecke und -Haltepunkte.
# Aufruf: kernrest.sh [Fall ...]. ALTKERN=Datei: diesen Kern nehmen (Gegenprobe). ALTKERN=DOS: FreeDOS, bei DPMI mit CWSDPMI (Vergleich)
cd "$(dirname "$0")/.." || exit 1
mkdir -p obj/rest; for f in test/k32/rest/*.ASM; do nasm -f bin -i test/k32/rest/ -o obj/rest/$(basename $f .ASM).COM $f || exit 1; done
python3 test/kernrest.py "$@"; R=$?
[ $R = 0 ] && echo "kernrest: alles ok" || echo "kernrest: Fehler"; exit $R
