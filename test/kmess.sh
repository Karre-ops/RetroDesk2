#!/bin/bash
# Messprogramm KMESS.EXE (test/k32/KMESS.C, docs/KERN32.md "Messen"), alles in QEMU. Geprueft wird das Programm, nicht das Tempo: Werte aus einem
# Emulator sagen ueber die Kerne nichts aus.
#  dos, bios, ata: FreeDOS; RDKERN.SYS mit der Platte ueber das BIOS; RDKERN.SYS mit ATA.K32. Zwei Laeufe haengen an eine vorhandene Datei an, alle
#        Werte da und groesser 0, Messdatei weg, Vektoren und Zaehler wie vorher, eine vorhandene KMESS$$$.TMP bleibt, wie sie ist, volle Platte, fsck.fat;
#        Betriebsart 2 (SeaBIOS) und 3 (echte BIOS) des Zaehlers, erkannte Interruptsperre (/P)
#  strgdos, strgata: Strg+C mitten im Schreiben: Rueckgabe 2, Messdatei weg, Vektoren wie vorher
#  alt:  8086 und 286 (DOSBox-X): Meldung statt Absturz
# Ohne FALL laufen alle Faelle, hoechstens zwei Emulatoren zugleich. KMESS=Datei prueft ein anderes KMESS.EXE.
cd "$(dirname "$0")/.."
. test/gemein.inc; gezaehlt "$@"
ALLE="dos bios ata strgdos strgata alt"
if [ -z "$FALL" ]; then
  printf '%s\n' $ALLE | xargs -P 2 -I@ bash -c 'FALL=@ bash test/kmess.sh > obj/kmess_@.log 2>&1'
  for f in $ALLE; do echo "=== $f"; grep -E "^(ok|FEHLER|info|AUSGELASSEN)" obj/kmess_$f.log; done
  for f in $ALLE; do grep -q "^ok\|^AUSGELASSEN" obj/kmess_$f.log || { echo "FEHLER $f ohne Ergebnis"; exit 1; }; done
  for f in $ALLE; do grep -q "^FEHLER" obj/kmess_$f.log && exit 1; done; echo "kmess: alles ok"; exit 0
fi
K=$FALL; EXE=${KMESS:-out/KMESS.EXE}; D=obj/kmess_$K; mkdir -p $D; IMG=$D/boot.img; HD=$D/hd.img; SOCK=/tmp/kmess_$K.$$; unset KERN32
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; fi; }
[ -f $EXE ] || { echo "FEHLER $EXE fehlt, zuerst bauen"; exit 1; }
if [ $K = alt ]; then
  braucht dosbox-x; for c in 8086 286; do rm -f $D/AUS$c.TXT; cp $EXE $D/KMESS.EXE
    printf '[dosbox]\nmemsize=1\n[cpu]\ncore=normal\ncputype=%s\ncycles=fixed 3000\n[dos]\nxms=false\nems=false\numb=false\n' $c > $D/$c.conf
    printf '@echo off\r\nKMESS.EXE /K > AUS%s.TXT\r\nIF ERRORLEVEL 1 ECHO RC 1 >> AUS%s.TXT\r\nECHO WEITER >> AUS%s.TXT\r\n' $c $c $c > $D/L$c.BAT
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL 60 dosbox-x -silent -nogui -nomenu -conf $D/$c.conf -c "mount c $PWD/$D" -c "c:" -c "call L$c.BAT" -c exit >/dev/null 2>&1
    A=$(tr -d '\r' < $D/AUS$c.TXT 2>/dev/null); sed 's/^/info   /' <<< "$A"
    ok "$c: Meldung, Rueckgabe 1, DOS laeuft weiter" 'grep -q "braucht einen 386. Dieser Rechner: $c" <<< "$A" && grep -q "^RC 1" <<< "$A" && grep -q "^WEITER" <<< "$A"'; done
  exit 0
fi
case $K in *dos) ;; *) export KERN32=1;; esac
nasm -f bin -o $D/VEK8.COM test/k32/VEK8.ASM || exit 1
python3 - $HD <<'PY'
import sys, struct
z = 64 * 2048 // 1008; n = z * 1008; d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, 6, 15, 63, z - 1]) + struct.pack('<II', 63, n - 63); d[510:512] = b'\x55\xAA'
h = open(sys.argv[1], 'wb'); h.write(d); h.truncate(n * 512); h.close()
PY
mformat -i $HD@@32256 -T $((64 * 2048 / 1008 * 1008 - 63)) -h 16 -s 63 -H 63 -v PLATTE :: || { echo "FEHLER mformat"; exit 1; }
printf 'Vorher da\r\n' > $D/vorher.txt; mcopy -i $HD@@32256 $D/vorher.txt ::/KMESS.TXT; head -c 5000 $EXE > $D/fremd.dat
T='/T:"QEMU, Platte ide-hd, SeaBIOS" /T:Lauf'
if [[ $K == strg* ]]; then L="A:\\KMESS.EXE C: /G:32 $T
IF ERRORLEVEL 2 ECHO RC 2 > C:\\RC1.TXT"
else L="A:\\KMESS.EXE /P /O:C:\\P2.TXT
A:\\VEK8.COM 3 > C:\\V1.TXT
A:\\KMESS.EXE /P /O:C:\\P3.TXT
A:\\KMESS.EXE C: /K $T
IF NOT ERRORLEVEL 1 ECHO RC 0 > C:\\RC1.TXT
A:\\VEK8.COM > C:\\V2.TXT
A:\\KMESS.EXE /G:1 /K /2 $T
IF NOT ERRORLEVEL 1 ECHO RC 0 > C:\\RC2.TXT
A:\\VEK8.COM > C:\\V3.TXT
A:\\KMESS.EXE C: /G:200 /K > C:\\VOLL.TXT
IF ERRORLEVEL 1 ECHO RC 1 > C:\\RC3.TXT
COPY A:\\FREMD.DAT C:\\KMESS\$\$\$.TMP
A:\\KMESS.EXE C: /K > C:\\DA.TXT
IF ERRORLEVEL 1 ECHO RC 1 > C:\\RC4.TXT"; fi
R=REM; [ $K != dos ] || R='A:\RD2\CWSDPMI.EXE -p'
printf '%s\n' '@echo off' "$R" 'C:' 'A:\VEK8.COM > C:\V1.TXT' "$L" 'A:\VEK8.COM > C:\V4.TXT' 'ECHO ENDE > C:\ENDE.TXT' 'A:\FDAPM.COM POWEROFF' > $D/ae.txt
CF='SHELL=A:\COMMAND.COM A:\ /E:512 /P'; [[ $K == *ata ]] && CF=$'DEVICE=A:\\RD2\\ATA.K32\r\n'"$CF"; [ $K != dos ] || CF=$'DEVICE=A:\\HIMEMX.EXE\r\n'"$CF"
SHELLZEILE="$CF" FMT=1440 NUR="ATA.K32 CWSDPMI.EXE" bash tools/mkdisk.sh $IMG $D/ae.txt >/dev/null || { echo "FEHLER mkdisk"; exit 1; }
mcopy -o -i $IMG $EXE ::/KMESS.EXE; mcopy -o -i $IMG $D/VEK8.COM $D/fremd.dat test/qemu/HIMEMX.EXE ::/
rm -f $D/com1.txt
timeout 240 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -drive file=$HD,format=raw,if=ide,index=0 -boot a \
  -serial file:$D/com1.txt -monitor unix:$SOCK,server,nowait >/dev/null 2>$D/qemu.log & Q=$!
if [[ $K == strg* ]]; then
  for i in $(seq 80); do sleep 0.5; QMON=$SOCK timeout 5 python3 test/qemu/qmon.py text 2>/dev/null | grep -q "Schreiben 512, Lauf 2" && break; done
  sleep 0.3; QMON=$SOCK timeout 5 python3 test/qemu/qmon.py "sendkey ctrl-c" >/dev/null 2>&1
fi
wait $Q; rm -f $SOCK
G() { mtype -i $HD@@32256 "::$1" 2>/dev/null | tr -d '\r'; }
da() { mdir -b -i $HD@@32256 "::$1" >/dev/null 2>&1; }
G KMESS.TXT > $D/KMESS.TXT; V=$(G V1.TXT)
ok "bis zum Ende gelaufen" 'grep -q ENDE <<< "$(G ENDE.TXT)"'
ok "Vektoren und Zaehler nach jedem Lauf wie vorher ($V)" '[ -n "$V" ] && [ "$(G V4.TXT)" = "$V" ] && { [[ $K == strg* ]] || [ "$(G V2.TXT)/$(G V3.TXT)" = "$V/$V" ]; }'
ok "an die vorhandene KMESS.TXT angehaengt" '[ "$(head -1 $D/KMESS.TXT)" = "Vorher da" ]'
if [[ $K == strg* ]]; then
  ok "Strg+C: Rueckgabe 2, im Ergebnis vermerkt" 'grep -q "RC 2" <<< "$(G RC1.TXT)" && grep -q "^ABGEBROCHEN" $D/KMESS.TXT && ! grep -q "KMESS fertig" $D/KMESS.TXT'
  ok "Strg+C: Messdatei weg" '! da "KMESS\$\$\$.TMP"'
else
  ok "zwei Laeufe mit Rueckgabe 0" 'grep -q "RC 0" <<< "$(G RC1.TXT)" && grep -q "RC 0" <<< "$(G RC2.TXT)"'
  python3 - $D/KMESS.TXT $K <<'PY'
import sys, re
t = open(sys.argv[1], encoding='latin-1').read(); k = sys.argv[2]; L = t.split('===== KMESS 1.0 =====')[1:]
def ok(s, g): print(('ok     ' if g else 'FEHLER ') + s)
ok('zwei Abschnitte, beide fertig', len(L) == 2 and all('KMESS fertig' in x for x in L))
namen = ['INT 21h AH=30h', 'INT 21h AH=2Ch', 'INT 21h AH=19h', 'IN von Port 61h', 'IN von Port 64h']
for n, x in enumerate(L, 1):
    w = {}
    for z in x.split('\n'):
        m = re.match(r'(.{34})\s+([\d,]+|-)\s+([\d,]+|-)\s+([\d,]+|-)  (us|KB/s)(?:, im Mittel ([\d,]+), (\d+) Takte, (\d+) verloren)?$', z)
        if m: w[m[1].strip() + (' spaet' if m[6] else '')] = [float(v.replace(',', '.')) if v != '-' else None for v in m.group(2, 3, 4)] + ([float(m[6].replace(',', '.')), int(m[7]), int(m[8])] if m[6] else [])
    bl = [f'{r}, Block {b}' for r in ('Schreiben', 'Lesen') for b in (512, 4096, 32768)]
    a = [next((v for s, v in w.items() if s.startswith(x_)), None) for x_ in namen]
    ok(f'Lauf {n}: Aufrufe und Ports: fuenf Werte zwischen 0 und 1000 us, sortiert', all(v and 0 < v[0] <= v[1] <= v[2] < 1000 for v in a))
    ok(f'Lauf {n}: Tempo: sechs Werte ueber 10 KB/s, sortiert', all(b in w and 10 < w[b][0] <= w[b][1] <= w[b][2] for b in bl))
    s = [w.get(b + ' spaet') for b in ['Leerlauf'] + bl]
    def gut(v):                                   # "-": in einem kurzen Durchgang kam kein Takt
        z = [x_ for x_ in v[:3] if x_ is not None]; return z == sorted(z) and all(0 < x_ < 54926 for x_ in z) and (not v[4] or z and 0 < v[3] <= z[-1]) and (len(z) == 3 or v[4] < 30)
    ok(f'Lauf {n}: Verspaetung: sieben Zeilen, 0 bis 54926 us, Mittel hoechstens gleich dem groessten', None not in s and all(gut(v) for v in s) and None not in s[0][:3])
    ok(f'Lauf {n}: Leerlauf: dreimal zwei Sekunden, also 105 bis 111 Takte', s[0] and 105 <= s[0][4] <= 111)
    if s[0]: print(f'info   Lauf {n}: verlorene Takte: Leerlauf {s[0][5]}, Dateien {sum(v[5] for v in s[1:] if v)}')
    ok(f'Lauf {n}: Kopf vollstaendig', all(re.search(p, x, re.M) for p in (r'^Datum +\d\d\.\d\d\.\d{4} \d\d:\d\d$', r'^Rechner +QEMU, Platte ide-hd, SeaBIOS$', r'^Rechner +Lauf$', r'^Prozessor .*Familie 5 .* etwa [1-9]\d* MHz', r'^BIOS-Datum  \d\d/\d\d/\d\d$', r'^Speicher +\d+ KB unten, [1-9]\d* KB', r'^Unten frei .* [1-9]\d* KB,', r'^Zeitgeber .*Betriebsart ' + ('3' if n == 1 else '2'))))
    kern = re.search(r'^Kern +(.*)$', x, re.M); kern = kern[1] if kern else ''
    ok(f'Lauf {n}: Kern erkannt ({kern})', kern.startswith('FreeDOS') if k == 'dos' else kern.startswith('RDKERN, Schnittstelle 1.00') and kern.endswith('ATA.K32' if k == 'ata' else 'keine'))
    ok(f'Lauf {n}: XMS und DPMI', bool(re.search(r'^XMS 3\S+ frei +[1-9]\d* KB', x, re.M) and re.search(r'^DPMI 0\.90, 32 Bit', x, re.M)))
PY
  for i in 2 3; do P=$(G P$i.TXT); grep "^Selbsttest: [0-9]" <<< "$P" | sed "s/^/info   Betriebsart $i: /"
    ok "Betriebsart $i: gesperrte Interrupts: zwei verlorene Takte und die Verspaetung erkannt" 'grep -q "^Zeitgeber .*Betriebsart $i" <<< "$P" && [ "$(grep -c "^Selbsttest: 2 verloren, Verspaetung \(2[789]\|3[0-5]\)...,... us" <<< "$P")" -ge 2 ]'; done
  ok "volle Platte: Meldung, Rueckgabe 1" 'grep -q "zu wenig Platz" <<< "$(G VOLL.TXT)" && grep -q "RC 1" <<< "$(G RC3.TXT)"'
  ok "vorhandene KMESS\$\$\$.TMP: Meldung, Rueckgabe 1, Inhalt unberuehrt" 'grep -q "gibt es schon" <<< "$(G DA.TXT)" && grep -q "RC 1" <<< "$(G RC4.TXT)" && mtype -i $HD@@32256 "::KMESS\$\$\$.TMP" | cmp -s - $D/fremd.dat'
fi
if [ -n "$KERN32" ]; then S=$(tr -d '\r' < $D/com1.txt); ok "Protokoll des Kerns da, kein Halt, kein Absturz" 'grep -aq "^K32: RD2-Kern, Start" <<< "$S" && ! grep -aq "K32: HALT\|K32: ABSTURZ" <<< "$S"'
  [[ $K != *ata ]] || ok "ATA.K32 bedient die Platte" 'grep -aq "Platte 80 laeuft ueber ATA" <<< "$S"'; fi
dd if=$HD of=$HD.fs bs=32256 skip=1 conv=sparse 2>/dev/null; fsck.fat -n $HD.fs > $D/fsck.txt 2>&1; R=$?; ok "fsck.fat ohne Befund" '[ $R = 0 ]'; [ $R = 0 ] || sed 's/^/info   /' $D/fsck.txt
rm -f $HD.fs
