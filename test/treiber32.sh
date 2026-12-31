#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): Treiberschicht. Vertrag 1.6 (Kopf RDK2, Lebenslauf, Geraeteliste, Abschluss, Pruefmodus, Faeden, Besitzliste, ende, takt, Uhr, Nacharbeit, Zeitgeber), Lader, ISA-DMA, Leitung ohne Besitzer, Pruefen von Sektoren, haengende Platte,
# berichtigte Lesefehler, NE2000.K32, Anhalten der USB-Controller vor dem Neustart. Nur QEMU, eines nach dem anderen.
# treiber32.sh [api|zeit|tscsteht|pruef|haengt|elf|netz|usbneu|usbtempo|besitz|faden|dauer|dma|dmaende|kinder|schicht|ende|kopf|leben|auftrag|pruefmodus|t4|schluss]; KOUT=ORDNER prueft einen anderen RDKERN.SYS samt *.K32
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
T=obj/treiber32; mkdir -p $T obj/k32
nasm -f obj -o $T/RDK0.obj src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$T/TESTE.obj test/k32/TESTE.C && python3 tools/rdkmod.py $T/TESTE.K32 $T/RDK0.obj,$T/TESTE.obj >/dev/null || exit 1
nasm -f obj -dZWEI -o $T/RDK2.obj src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$T/TESTL.obj test/k32/TESTL.C && python3 tools/rdkmod.py $T/TESTL.K32 $T/RDK2.obj,$T/TESTL.obj >/dev/null || exit 1
wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$T/TESTA.obj test/k32/TESTA.C && python3 tools/rdkmod.py $T/TESTA.K32 $T/RDK2.obj,$T/TESTA.obj >/dev/null || exit 1
for x in NE EL USB; do wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -isrc/k32/drv -fo=$T/${x}1.obj test/k32/${x}1.C && python3 tools/rdkmod.py $T/${x}1.K32 $T/RDK0.obj,$T/${x}1.obj >/dev/null || exit 1; done   # Fassungen nach 1.x: muessen weiter laufen
for i in 1 2 3 4 5; do wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -dFALL=$i -fo=$T/ATAT$i.obj test/k32/ATAT.C && python3 tools/rdkmod.py $T/ATAT$i.K32 $T/RDK2.obj,$T/ATAT$i.obj >/dev/null || exit 1; done   # ATA.K32 mit Stoerungen am DMA
for x in "SCSI -dSCHICHT" "KARTE -dKARTE"; do wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk ${x#* } -fo=$T/${x%% *}.obj test/k32/TESTS.C && python3 tools/rdkmod.py $T/${x%% *}.K32 $T/RDK2.obj,$T/${x%% *}.obj >/dev/null || exit 1; done   # Schicht und Karte
nasm -f bin -o $T/K11.COM test/k32/K11.ASM && wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/TREIB32.OBJ -fe=$T/TREIB32.EXE test/k32/TREIB32.C || exit 1
python3 test/treiber32.py "$@"; R=$?
[ $R = 0 ] && echo "treiber32: alles ok" || echo "treiber32: Fehler"; exit $R
