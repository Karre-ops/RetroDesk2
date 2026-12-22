#!/bin/bash
# CD-ROM-Treiber RDCD.COM (docs/CDROM.md) in QEMU: DOS (DIR, TYPE, COPY, Suche, Schreiben abgelehnt, MSCDEX-Aufrufe, Entfernen),
# CD-Wechsel und leeres Laufwerk, CD und Festplatte am selben Kabel, RD2 (CD-Symbol, FileJob von der CD), Installation traegt den Treiber ein.
cd "$(dirname "$0")/.."
F=0; T=obj/cdt; S=/tmp/qmon_cdt.sock; SER=$T/com1.txt; export QMON=$S
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 10 python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
W() { for i in $(seq ${2:-300}); do grep -aq "$1" $SER 2>/dev/null && return 0; sleep 0.2; done; echo "       vergeblich: $1"; return 1; }
hat() { tr -d '\r' < $SER | grep -aq "$1"; }
start() { rm -f $S $SER; touch $SER; timeout ${ZEIT:-150} qemu-system-i386 -m 4 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 \
  -drive file=$T/hd.img,format=raw,if=ide,index=0 -drive id=cdr,file=$T/1.iso,media=cdrom,if=ide,index=$1 -boot a -serial file:$SER -monitor unix:$S,server,nowait >/dev/null 2>&1 & QP=$!; }
python3 -c "import shutil,os; shutil.rmtree('$T', True); os.makedirs('$T')"
python3 - $T <<'PY'
import sys, os, io, pycdlib
T = sys.argv[1]
def iso(name, vol, dateien):
    i = pycdlib.PyCdlib(); i.new(interchange_level=1, vol_ident=vol); da = set()
    for p, d in dateien.items():
        o = p.split('/')[1:-1]
        for k in range(1, len(o) + 1):
            q = '/' + '/'.join(o[:k])
            if q not in da: i.add_directory(q); da.add(q)
        i.add_fp(io.BytesIO(d), len(d), p + ';1')
    i.write(T + '/' + name); i.close()
g = os.urandom(700001); n = os.urandom(4096)
open(T + '/GROSS.BIN', 'wb').write(g); open(T + '/GENAU.BIN', 'wb').write(n)
d = {'/LIESMICH.TXT': b'Hallo von der CD\r\n', '/GROSS.BIN': g, '/GENAU.BIN': n, '/LEER.DAT': b'', '/SPIELE/TIEF/TIEFER/UNTEN.TXT': b'ganz unten\r\n'}
for k in range(200): d['/VIELE/DATEI%03d.TXT' % k] = b'%d\r\n' % k
iso('1.iso', 'TESTCD', d); iso('2.iso', 'ZWEITE', {'/ZWEI.TXT': b'zweite CD\r\n'})
PY
nasm -f bin -o $T/CDTEST.COM test/dos/CDTEST.ASM; printf '\x31\xc0\x8e\xc0\x26\x8b\x1e\x6c\x04\x83\xc3\x5a\xf4\x26\x39\x1e\x6c\x04\x72\xf8\xc3' > $T/WARTE.COM   # 90 Takte (5 s) am BIOS-Zaehler warten
platte() { bash tools/mkhd.sh $T/hd.img >/dev/null; }
echo "=== DOS, CD und Festplatte am selben Kabel"
cat > $T/ae.txt <<'X'
@echo off
ctty aux
A:\RD2\RDCD.COM
A:\CDTEST.COM
dir D:\
type D:\LIESMICH.TXT
type D:\SPIELE\TIEF\TIEFER\UNTEN.TXT
copy D:\GROSS.BIN C:\G.BIN
copy C:\G.BIN C:\H.BIN
copy D:\GENAU.BIN C:\N.BIN
copy D:\LEER.DAT C:\L.DAT
if exist D:\VIELE\DATEI199.TXT echo da199
if exist D:\VIELE\DATEI200.TXT echo da200
echo x > D:\NEU.TXT
del D:\LIESMICH.TXT
if exist D:\LIESMICH.TXT echo nochda
A:\RD2\RDCD.COM
echo M1-WECHSEL
A:\WARTE.COM
type D:\ZWEI.TXT
echo M2-LEER
A:\WARTE.COM
dir D:\
echo M3-ZURUECK
A:\WARTE.COM
type D:\LIESMICH.TXT
A:\RD2\RDCD.COM /U
if exist D:\LIESMICH.TXT echo spukt
echo ENDE
A:\FDAPM.COM POWEROFF
X
platte; FMT=1440 NUR="RDCD.COM" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1; mcopy -i $T/a.img $T/CDTEST.COM $T/WARTE.COM ::/
start 1; W M1-WECHSEL; Q "change cdr $T/2.iso"; W M2-LEER; Q "eject -f cdr"; W M3-ZURUECK; Q "change cdr $T/1.iso"; W ENDE; wait $QP 2>/dev/null
ok "Laufwerk gefunden, D:" "hat 'CD-Laufwerk D:'"
ok "MSCDEX: ein Laufwerk, D:, C: ist keine CD, Sektor 16 direkt gelesen" "hat 'MSCDEX: 1 D J' && hat '^CD001'"
ok "DIR, TYPE, Unterordner" "hat 'LIESMICH TXT' && hat 'Hallo von der CD' && hat 'ganz unten'"
ok "Suche in 200 Dateien" "hat '^da199' && ! hat '^da200'"
ok "Schreiben und Loeschen abgelehnt" "hat '^nochda'"
ok "zweites Laden erkannt" "hat 'schon geladen'"
ok "CD-Wechsel erkannt" "hat 'zweite CD'"
ok "nach leerem Laufwerk wieder da" "[ \$(tr -d '\r' < $SER | grep -ac 'Hallo von der CD') = 2 ]"
ok "entfernt" "hat 'RDCD entfernt' && ! hat spukt && hat '^ENDE'"
holen() { rm -f $T/x; mcopy -n -o -i $T/hd.img@@32256 "::/$1" $T/x 2>/dev/null; }
for p in "G.BIN GROSS.BIN" "H.BIN GROSS.BIN" "N.BIN GENAU.BIN"; do set -- $p; holen $1; ok "Kopie $1 gleich" "cmp -s $T/x $T/$2"; done
echo "=== RD2: Dateien von der CD kopieren (FileJob), CD-Symbol"
printf '1 4 D:\\ GROSS.BIN,SPIELE C:\\\r\n4 4 D:\\ LIESMICH.TXT\r\n' > $T/JOBS.TXT
printf '@echo off\nA:\\RD2\\RDCD.COM\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\KOPTEST.EXE\nA:\\RD2\\RD2.EXE /NOMAUS A:\\RD2\\SHELL.EXE\nA:\\FDAPM.COM POWEROFF\n' > $T/ae.txt
platte; FMT=1440 bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1
printf '[System]\r\nGrafik=VGA16\r\n' > $T/RD2.INI; mcopy -o -i $T/a.img out/RDCD.COM out/KOPTEST.EXE out/VGA16.DRV out/FARBSYM.DAT $T/RD2.INI ::/RD2/; mcopy -i $T/a.img $T/JOBS.TXT ::/
start 2; W "SHELL: bereit"; sleep 2; Q "screendump $T/shell.ppm"; Q "sendkey kp_2"; sleep 0.5; Q "sendkey kp_2"; sleep 0.5; Q "sendkey ret"; ok "Ordner der CD geoeffnet" "W 'SHELL: Ordner D:' 50"; sleep 2
Q "screendump $T/ordner.ppm"; Q quit; wait $QP 2>/dev/null
tr -d '\r' < $SER | grep -a "^KOPTEST" | sed 's/^/       /'
ok "FileJob: Dateien und Ordner nach C:" "hat 'KOPTEST: 1 1 0 2'"
ok "FileJob: Loeschen auf der CD geht nicht" "mdir -i $T/hd.img@@32256 ::/GROSS.BIN >/dev/null 2>&1 && ! hat 'KOPTEST: 2 1 0 1'"
holen GROSS.BIN; ok "Kopie gleich" "cmp -s $T/x $T/GROSS.BIN"
holen SPIELE/TIEF/TIEFER/UNTEN.TXT; ok "Ordner samt Unterordnern kopiert" "grep -q 'ganz unten' $T/x"
ok "Kopien sind nicht schreibgeschuetzt" "! mattrib -i $T/hd.img@@32256 ::/GROSS.BIN | grep -q 'R '"
python3 -c "
from PIL import Image; import sys
for n in ('shell','ordner'): Image.open('$T/'+n+'.ppm').convert('RGB').save('$T/'+n+'.png')
a=Image.open('$T/shell.png').crop((20,148,52,182)); b=Image.open('$T/shell.png').crop((20,88,52,122))
sys.exit(0 if a.tobytes()!=b.tobytes() and len(a.getcolors())>5 else 1)" && echo "ok     eigenes CD-Symbol" || { echo "FEHLER CD-Symbol"; F=1; }
echo "=== Laufwerksmenue: Auswerfen (Rechtsklick auf die CD)"
printf '@echo off\r\nA:\\RD2\\RDCD.COM\r\nA:\\RD2\\RDMAUS.COM /P\r\nA:\\RD2\\RD2.EXE A:\\RD2\\SHELL.EXE\r\n' > $T/ae.txt; mcopy -o -i $T/a.img $T/ae.txt ::/AUTOEXEC.BAT; mcopy -o -i $T/a.img out/CDSPIEL.EXE ::/RD2/
start 2; W "SHELL: bereit"; sleep 2; M=(); for i in $(seq 60); do M+=("mouse_move -8 -8" sleep0.04); done; for i in $(seq 8); do M+=("mouse_move 4 0" sleep0.05); done; for i in $(seq 79); do M+=("mouse_move 0 4" sleep0.05); done
timeout 40 python3 test/qemu/qmon.py "${M[@]}" sleep0.5 "mouse_button 2" sleep0.3 "mouse_button 0" sleep2 "screendump $T/menue.ppm" "sendkey a" >/dev/null 2>&1
ok "CDSPIEL A D: gestartet" "W 'CDSPIEL: ausgeworfen' 60"
ok "Schublade offen" "python3 - $S <<'P'
import socket,sys,time
s=socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); time.sleep(.3); s.recv(9999); s.send(b'info block cdr\n'); time.sleep(.5); sys.exit(b'tray open' not in s.recv(9999))
P"
Q quit; wait $QP 2>/dev/null
rm -f $T/x
[ $F = 0 ] && echo "CD-ROM: alles ok"; exit $F
