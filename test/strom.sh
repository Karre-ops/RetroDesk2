#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): Stromausfall und Schreibfehler. test/k32/STROM.C legt an, haengt an, kuerzt, ueberschreibt, verschiebt und
# loescht; QEMU schreibt jeden Zugriff mit. test/k32/strom.py prueft den Stand nach jedem einzelnen Zugriff und Staende, bei denen zwischen zwei
# Leerbefehlen nur ein Teil angekommen ist: kein Cluster doppelt, keine Kette ins Leere, kein Muell, alles fertig Gemeldete da. Dazu Schreibfehler.
# sammel: viele Dateien in einem Schreibabschnitt (FAT12, FAT16, FAT32); hoechst, ende: wann Gesammeltes hinausgeht; spaet: Fehler, der erst dabei auffaellt.
# Der Vermerk "sauber beendet" (FAT[1]) muss in jedem unstimmigen Stand fehlen; pruef: DPRUEF.EXE an einem solchen Stand.
# ende:strg:bios laeuft viermal: der Fehler vom 31.12.2026 (Neustart mitten im Schreiben des BIOS) zeigte sich nur manchmal.
# FALL="strom:16:ata fehler:fat" waehlt aus. KOUT=ORDNER prueft einen anderen RDKERN.SYS samt ATA.K32.
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
T=obj/strom; mkdir -p $T; wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/STROM.OBJ -fe=$T/STROM.EXE test/k32/STROM.C || exit 1
wcl -q -bt=dos -ms -os -3 -w3 -fo=$T/BOESE.OBJ -fe=$T/BOESE.EXE test/k32/BOESE.C && nasm -f obj -o $T/RDK0.obj src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=$T/TESTB.obj test/k32/TESTB.C \
  && python3 tools/rdkmod.py $T/TESTB.K32 $T/RDK0.obj,$T/TESTB.obj >/dev/null || exit 1   # fuer ende:halt, kern, tief
[ -n "$FALL" ] && { python3 test/k32/strom.py $T $FALL; exit; }
L() { python3 test/k32/strom.py $T "$@"; }        # hoechstens zwei QEMU zugleich, jeder Fall nur einmal: die Ordner sind fest
( KERN32=1 L strom:16:ata strom:32:ata pruef:16 pruef:32 sammel:16:ata sammel:16:bios spaet:wurzel spaet:fat spaet:leeren spaet:einmal spaet:leser cd cd:dpmi ) > $T/lauf1.txt 2>&1 & A=$!
L strom:16:bios fehler:eintrag fehler:fat fehler:vermerk fehler:daten fehler:leeren sammel:32:ata sammel:12:ata hoechst:ata hoechst:bios ende:64 ende:92 ende:19 ende:apm ende:panik ende:rechnen ende:dpmi \
  ende:64:bios ende:apm:bios ende:19:bios ende:panik:bios ende:rechnen:bios ende:dpmi:bios \
  ende:still ende:still:bios ende:mitternacht ende:mitternacht:bios ende:strg ende:strg:bios ende:strg:bios ende:strg:bios ende:strg:bios \
  ende:halt ende:halt:bios ende:kern ende:kern:bios ende:tief > $T/lauf2.txt 2>&1; F=$?
wait $A || F=1; mkdir -p $T/4mb; cp $T/*.EXE $T/*.K32 $T/4mb/; MB=4 python3 test/k32/strom.py $T/4mb sammel:16:ata sammel:16:bios > $T/lauf3.txt 2>&1 || F=1   # kleinster Zwischenspeicher
cat $T/lauf1.txt $T/lauf2.txt $T/lauf3.txt; [ $F = 0 ] && echo "strom: alles ok"; exit $F
