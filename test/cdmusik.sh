#!/bin/bash
# Musik-CD (docs/CDROM.md) in DOSBox-X mit nachgebildetem ATAPI-Laufwerk: Daten- und zwei Musiktitel (441 und 882 Hz).
# 1) CDMUSIK.EXE unter DOS: MSCDEX 1510h (Titel, Spielen, Pause, Weiter, Stopp, Q-Kanal, Sektor lesen) und der Geraetekopf direkt.
# 2) CDSPIEL.EXE T in RD2. 3) CD32.EXE: dasselbe aus 32 Bit. Jedes Mal wird der wirklich ausgegebene Ton geprueft. QEMU kann keine Musik von der CD.
cd "$(dirname "$0")/.."; F=0; T=$PWD/obj/cdm
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
command -v dosbox-x >/dev/null || { echo "FEHLER dosbox-x fehlt"; exit 1; }
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH:/usr/sbin INCLUDE=$WATCOM/h
python3 -c "import shutil,os; shutil.rmtree('$T', True); os.makedirs('$T')"
wcc -0 -ms -os -s -zq -w3 -bt=dos -fo=$T/cdmusik.obj test/dos/CDMUSIK.C >/dev/null && wlink option quiet system dos name $T/CDMUSIK.EXE file $T/cdmusik.obj || exit 1
python3 - $T <<'PY'
import sys,io,math,array,pycdlib
T=sys.argv[1]; i=pycdlib.PyCdlib(); i.new(interchange_level=1,vol_ident='MUSIK'); d=b'Musik-CD\r\n'; i.add_fp(io.BytesIO(d),len(d),'/INFO.TXT;1'); i.write(T+'/d.iso'); i.close()
b=open(T+'/d.iso','rb').read().ljust(400*2048,b'\0'); open(T+'/d.iso','wb').write(b)
for n,hz,sek in ((2,441,8),(3,882,6)):
    a=array.array('h')
    for k in range(sek*44100): v=int(12000*math.sin(2*math.pi*hz*k/44100)); a.append(v); a.append(v)
    open(T+'/t%d.bin'%n,'wb').write(a.tobytes())
open(T+'/m.cue','w').write('FILE "d.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\nFILE "t2.bin" BINARY\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\nFILE "t3.bin" BINARY\n  TRACK 03 AUDIO\n    INDEX 01 00:00:00\n')
PY
cat > $T/ton.py <<'PY'
import sys,array,cmath,math   # Folge der Toene: 2 = 441 Hz, 3 = 882 Hz, - = Stille; nur Stuecke ab 0,3 s
d=open(sys.argv[1],'rb').read(); a=array.array('h'); a.frombytes(d[:len(d)//4*4]); l=a[::2]; N=2205; r=[]
for i in range(0,len(l)-N,N):
    w=l[i:i+N]; g=lambda f: abs(sum(v*cmath.exp(2j*math.pi*f*k/44100) for k,v in enumerate(w)))
    c='-' if max(w)-min(w)<400 else '2' if g(441)>3*g(882) else '3' if g(882)>3*g(441) else '?'
    if r and r[-1][0]==c: r[-1][1]+=1
    else: r.append([c,1])
o=''
for c,n in r:
    if n>=6 and o[-1:]!=c: o+=c
print(o)
PY
printf '[sdl]\nfullscreen=false\n[dosbox]\nmachine=svga_s3\nmemsize=8\n[cpu]\ncore=normal\ncputype=486\ncycles=fixed 20000\n[mixer]\nrate=44100\n[speaker]\npcspeaker=false\n[serial]\nserial1=file file:%s/com1.txt\n[ide, primary]\nenable=true\n[ide, secondary]\nenable=true\n' $T > $T/dbx.conf
printf '[System]\r\nGrafik=VGA16\r\n' > $T/RD2.INI; bash tools/mkhd.sh $T/hd.img >/dev/null
lauf() {   # $1 Name, $2 Zeilen in AUTOEXEC.BAT (\r\n wird umgesetzt); DAZU weitere Dateien nach \RD2
  printf '@echo off\r\nA:\\RD2\\RDCD.COM\r\n%b\r\nctty aux\r\ntype D:\\INFO.TXT\r\necho ENDE\r\n' "$2" > $T/ae.txt; FMT=1440 bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1
  mcopy -o -i $T/a.img out/RDCD.COM out/CDSPIEL.EXE out/VGA16.DRV $T/RD2.INI ${DAZU:+$DAZU out/CWSDPMI.EXE} ::/RD2/; mcopy -i $T/a.img $T/CDMUSIK.EXE ::/; rm -f $T/com1.txt $T/ton.raw
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=$T/ton.raw timeout -s KILL 150 dosbox-x -fastlaunch -nomenu -nogui -conf $T/dbx.conf -c "imgmount 2 $T/hd.img -t hdd -fs none -ide 1m" \
    -c "imgmount d $T/m.cue -t cdrom -ide 2m" -c "boot $T/a.img" > $T/dbx_$1.txt 2>&1 & P=$!
  for i in $(seq 140); do grep -aq '^ENDE' $T/com1.txt 2>/dev/null && break; sleep 1; done; sleep 1; kill -9 $(pgrep -f "$T/dbx.conf") 2>/dev/null; wait $P 2>/dev/null
  tr -d '\r' < $T/com1.txt > $T/$1.txt; TON=$(python3 -I $T/ton.py $T/ton.raw); }
echo "=== DOS: MSCDEX 1510h"
lauf dos 'A:\\CDMUSIK.EXE > COM1'
h() { grep -aq "$1" $T/dos.txt; }
ok "Laufwerk, Geraetekopf, Status" "h 'Laufwerke 1 ab D' && h 'Kopf 0100 MSCD001  4' && h 'Status 0100 00000316'"
ok "Wechsel nur einmal gemeldet" "h 'Wechsel FF 01'"
ok "Groesse und Titel" "h 'Groesse 0100 1450' && h 'CD 0100 Titel 1-3 Ende 0:21.25' && h 'Titel 1 0100 0:02.00 Art 41' && h 'Titel 2 0100 0:07.25 Art 01' && h 'Titel 3 0100 0:15.25 Art 01'"
ok "Spielen, Pause, Weiter, Stopp" "h 'Spielen 0300' && h 'Pause 0100' && h 'Pausenbit 1' && h 'Weiter 0300' && h 'Stopp 0100 0100'"
ok "Q-Kanal: Titel" "h 'laeuft: 0300 Titel 02' && h 'Titel 3: 0300 Titel 03'"
ok "Sektor lesen (128)" "h 'Sektor 16 0.00 CD001'"
ok "Geraetekopf direkt gerufen, Musik endet von selbst" "h 'direkt 0300' && h 'fertig 0100'"
ok "danach Dateien lesbar" "h '^Musik-CD'"
ok "Ton: 441 Hz, Pause, 441, dann 882 ($TON)" "echo '$TON' | grep -Eq '^-2-2-?3-$'"
echo "=== RD2: CD-Spieler"
lauf rd2 'A:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\CDSPIEL.EXE T'
h() { grep -aq "$1" $T/rd2.txt; }
ok "Titelliste" "h '^Titel  1   Daten' && h '^Titel  2   0:08' && h '^Titel  3   0:06'"
ok "Pause angezeigt" "h '^Titel  2   0:0.   Pause'"
ok "Ton: Abspielen, Pause, Vor, Zurueck, Stopp ($TON)" "echo '$TON' | grep -Eq '^-2-2-?3-?2-$'"
ok "Speicher zurueck" "h 'Speicher vollstaendig zurueck'"
echo "=== RD2/32: Cd* aus einem 32-Bit-Programm"
DAZU="out/CD32.EXE out/RD32.MOD" lauf rd32 'A:\\RD2\\CWSDPMI.EXE -p -s-\r\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\CD32.EXE'
h() { grep -aq "$1" $T/rd32.txt; }
ok "Laufwerk, Titel, Laenge" "h 'CD32: Laufwerke 0x00010003' && h 'CD32: Titel 0x00010003' && h 'CD32: Laenge 0x00000640'"
ok "Titelarten: Daten, Musik, Musik" "h 'Anfang 0x02000096' && h 'Anfang 0x01000226' && h 'Anfang 0x0100047E'"
ok "Spielen, Pause, Stopp" "h 'CD32: spielt 0x00000002' && h 'laeuft Titel 0x00000002' && h 'CD32: steht 0x00000003' && h 'CD32: fertig 0x00000001' && h 'CD32: Ende'"
ok "Ton: Titel 2, Pause, Titel 3 ($TON)" "echo '$TON' | grep -Eq '^-2-3-$'"
rm -f $T/ton.raw $T/t?.bin
[ $F = 0 ] && echo "CD-Musik: alles ok"; exit $F
