#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): Zusammenspiel von gesammeltem Schreiben mit residenten Programmen, Takt, DPMI, abgebrochenen Aufrufen und mehreren
# Laufwerken. Faelle und Erwartungen: test/k32/zusammen.py, Programme: test/k32/zus. FALL="krit:ata frei" waehlt aus. KOUT=ORDNER prueft einen anderen Kern.
cd "$(dirname "$0")/.." || exit 1
T=obj/zusammen; mkdir -p $T; for f in test/k32/zus/*.ASM; do n=${f##*/}; nasm -f bin -i test/k32/zus/ -o $T/${n%.ASM}.COM $f || exit 1; done
python3 test/k32/zusammen.py $T $FALL; F=$?; [ $F = 0 ] && echo "zusammen: alles ok"; exit $F
