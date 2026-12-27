#!/bin/bash
# DOS-freier Kern (docs/KERN32.md): ein Diskettenlaufwerk fuer A: und B:. Der Kern fordert wie DOS zum Wechsel auf; Kopieren darf die Quelle nie beschaedigen.
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH INCLUDE=$WATCOM/h
mkdir -p obj/einlw; wcl -q -bt=dos -ms -os -w3 -s -fo=obj/einlw/EINLW.OBJ -fe=obj/einlw/EINLW.EXE test/k32/EINLW.C || exit 1
wcl -q -bt=dos -ms -os -w0 -s -fo=obj/einlw/EINLWF.OBJ -fe=obj/einlw/EINLWF.EXE test/k32/EINLWF.C || exit 1
( wcc -0 -mm -zu -os -s -zq -w4 -bt=dos -zl -i=sdk -fo=obj/einlw/EINLWRD.OBJ test/k32/EINLWRD.C && wlink option quiet format dos name obj/einlw/EINLWRD.EXE file obj/rd2start.obj,obj/einlw/EINLWRD.OBJ library out/RD2.LIB,$WATCOM/lib286/dos/clibm.lib \
  option nodefaultlibs,map=obj/einlw/EINLWRD.map && python3 tools/rd2link.py obj/einlw/EINLWRD.EXE EINLWRD ) >/dev/null || exit 1
python3 test/einlw.py "$@"; R=$?
[ $R = 0 ] && echo "einlw: alles ok" || echo "einlw: Fehler"; exit $R
