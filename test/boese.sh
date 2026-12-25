#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): absichtlich fehlerhafte Programme (T2) und Einzeltests (T14) aus docs/PLAN_KERN2.md, nur in QEMU, zwei
# gleichzeitig. Je Fall laufen test/k32/BOESE.C vorher, der Fehler und BOESE noch einmal: der Kern steht, das naechste Programm laeuft, eine
# Datei ist richtig geschrieben, Speicher, Vektoren, Bildmodus, PIC und Takt sind wie vorher. Aufruf: test/boese.sh [FALL ...]
# Aelteren Kern vorfuehren: KOUT=Ordner mit RDKERN.SYS
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
T=$PWD/${ORDNER:-obj/boese}; mkdir -p "$T"
wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/BOESE.OBJ -fe=$T/BOESE.EXE test/k32/BOESE.C || { echo "FEHLER Bau BOESE"; exit 1; }
nasm -f obj -o $T/RDK0.obj src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$T/TESTB.obj test/k32/TESTB.C && python3 tools/rdkmod.py $T/TESTB.K32 $T/RDK0.obj,$T/TESTB.obj >/dev/null || { echo "FEHLER Bau TESTB"; exit 1; }
if python3 test/k32/boese.py $T "$@"; then echo "boese: kein Fehler"; else exit 1; fi
