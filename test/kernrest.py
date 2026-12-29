"""Faelle zu test/kernrest.sh: baut je Fall eine Startdiskette, startet QEMU und vergleicht die Zeilen auf COM1."""
import os, re, struct, subprocess, sys, time
sys.path.insert(0, 'test/qemu')
T = os.path.abspath('obj/rest'); os.environ['QMON'] = T + '/qmon.sock'
import qmon
ALT = os.environ.get('ALTKERN'); F = 0; N = 0
def ok(t, g):
    global F, N
    print('ok    ' if g else 'FEHLER', t, flush=True); N += 1
    if not g: F = 1
def exe(name, bild, cs, ip, minalloc=16, maxalloc=0xFFFF):
    b = bild + bytes(-len(bild) % 16); g = len(b) + 32
    open(f'{T}/{name}', 'wb').write(struct.pack('<14H', 0x5A4D, g % 512, (g + 511) // 512, 0, 2, minalloc, maxalloc, len(b) // 16, 256, 0, ip, cs, 28, 0).ljust(32, b'\0') + b)
def bauen():
    # Nachbildung des Vorspanns von EXEPACK: 16 Bytes Werte mit "RB" am Ende, Einsprung bei 10h. Wie dort ein Zeiger unterhalb des Bildes, dessen Segment unter 0 durchlaeuft
    # Zweite Fassung: "RB" geloescht wie bei manchen Spielen, erkennbar nur am echten Anfang des Entpackers. Dritte: nur die Meldung am Ende verraet es
    for name, rb, vor in (('EPACK.EXE', b'RB', b''), ('EPACK2.EXE', b'\0\0', bytes.fromhex('8CC0 051000 0E 1F A30400')), ('EPACK3.EXE', b'\0\0', b'')):
        c = vor + bytes.fromhex('8CC8 48 8ED8 8B1E0000 2DFF0F 8EC0 BFF0FF 263B1D 7506 B8424C CD21') ; c = c[:-5] + bytes.fromhex('B8424C CD21')
        c += bytes.fromhex('0E 1F BA') + struct.pack('<H', 0x10 + len(c) + 13) + bytes.fromhex('B409 CD21 B8014C CD21') + b'Packed file is corrupt\r\n$'
        exe(name, b'\x34\x12'.ljust(16, b'\0') + b'\0' * 14 + rb + c + bytes(600), 1, 0x10)
    exe('ETSR.EXE', bytes(30) + b'RB' + bytes.fromhex('B80031 BA2000 CD21'), 1, 0x10)
    exe('KMAX.EXE', bytes.fromhex('B8434C CD21'), 0, 0, 0x100, 0x10); exe('GROSS.EXE', bytes.fromhex('B8004C CD21') + b'\x90' * 340000, 0, 0)
    open(f'{T}/UEBL.EXE', 'wb').write(struct.pack('<16H', 0x5A4D, 48, 1, 1, 2, 0, 0xFFFF, 0, 256, 0, 0, 0, 28, 0, 4, 0) + struct.pack('<3H', 0x5678, 0, 1).ljust(16, b'\0'))
    f = T + '/leer.img'; open(f, 'wb').write(bytes(1474560))
def lauf(name, ae, dateien=(), sek=40, shell=None, qemu=(), wenn=(), ende=None, mb=16, vor=None):
    """wenn: (Text auf COM1, Monitorbefehl); ende: so viele Sekunden nach diesem Text ist Schluss (Text, Sekunden); vor: aendert das fertige Abbild"""
    img = f'{T}/{name}.img'; ser = f'{T}/{name}.txt'; open(f'{T}/ae.txt', 'w').write('@echo off\n' + ae + '\nA:\\FDAPM.COM POWEROFF\n')
    env = dict(os.environ, FMT='1440', NUR='RD2.EXE', KERN32='1', SHELLZEILE=shell or 'SHELL=A:\\COMMAND.COM A:\\ /E:512 /P')
    if ALT == 'DOS': env.pop('KERN32')
    subprocess.run(['bash', 'tools/mkdisk.sh', img, f'{T}/ae.txt'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['mcopy', '-o', '-i', img, *(d if '/' in d else f'{T}/{d}' for d in dateien), '::/'], check=True)
    if ALT and ALT != 'DOS': subprocess.run(['bash', 'tools/kernauf.sh', img, ALT], check=True)
    if vor: vor(img)
    for f in (ser, os.environ['QMON']):
        if os.path.exists(f): os.remove(f)
    q = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', str(mb), '-display', 'none', '-no-reboot', '-drive', f'file={img},format=raw,if=floppy', '-boot', 'a', '-serial', 'file:' + ser,
                          '-monitor', f'unix:{T}/qmon.sock,server,nowait', *qemu], stderr=open(f'{T}/qemu.txt', 'w'))
    wenn = list(wenn); t0 = time.time(); t = ''; aus = 0
    while time.time() - t0 < sek and q.poll() is None:
        time.sleep(.2); t = open(ser, 'rb').read().decode('latin-1').replace('\r', '') if os.path.exists(ser) else ''
        if wenn and wenn[0][0] in t: time.sleep(.5); qmon.mon(wenn.pop(0)[1])
        if ende and ende[0] in t: aus = aus or time.time(); 
        if aus and time.time() - aus > ende[1]: break
    if q.poll() is None: q.terminate()
    q.wait(); return open(ser, 'rb').read().decode('latin-1').replace('\r', '')
def zeile(t, anfang, soll, text):
    """erste Zeile mit diesem Anfang; soll: Muster fuer den Rest"""
    m = re.search('^' + re.escape(anfang) + ' ?(.*)$', t, re.M); g = bool(m and re.match(soll, m[1])); ok(text, g)
    if not g: print('       ', anfang, '->', m[1] if m else 'fehlt')
def selbst(t, n):
    z = [x for x in t.split('\n') if x.startswith(('ok   ', 'FEHLER '))]
    for x in z: ok(x.split(None, 1)[1], x[0] == 'o')
    if len(z) != n: ok(f'{n} Einzelpruefungen gelaufen ({len(z)})', False)
W = sys.argv[1:]
def will(n): return not W or n in W
bauen()
if will('dos'):                                 # 16 Bit, je Buchstabe ein Fall von REST.ASM
    t = lauf('dos', 'A:\\REST.COM B C E G H J L', ['REST.COM', 'EPACK.EXE', 'EPACK2.EXE', 'EPACK3.EXE', 'KMAX.EXE', 'GROSS.EXE', 'UEBL.EXE'], 60); selbst(t, 32)
    t = lauf('etsr', 'A:\\LAGE.COM\nA:\\ETSR.EXE\nA:\\LAGE.COM', ['LAGE.COM', 'ETSR.EXE']); m = [int(x, 16) for x in re.findall(r'^Block \d (\w+)', t, re.M)]; ok(f'gepacktes residentes Programm gibt den Speicher unter 64 KB frei {m}', len(m) == 2 and max(m) < 0x1000)
    t = lauf('brk', 'A:\\REST.COM A', ['REST.COM']); selbst(t, 7)
if will('haken'): t = lauf('haken', 'A:\\REST.COM M', ['REST.COM', 'HAKEN.COM']); selbst(t, 5)
if will('taste'): t = lauf('taste', 'A:\\REST.COM K', ['REST.COM'], wenn=[('STRG+PAUSE', 'sendkey ctrl-pause')]); selbst(t, 1)
if will('taste'): t = lauf('pause', 'A:\\PAUSE.COM', ['PAUSE.COM'], wenn=[('STRG+PAUSE', 'sendkey ctrl-pause')]); zeile(t, 'Kind nach Strg+Pause', '0 0005', 'Strg+Pause, vom vorigen Programm selbst abgeholt, bricht das naechste nicht ab')
if will('pic'): t = lauf('pic', 'A:\\REST.COM D', ['REST.COM'], 60, wenn=[('TASTE a', 'sendkey a')]); selbst(t, 5)
if will('befehle'):
    t = lauf('befehle', 'A:\\REST.COM I\nA:\\V 1\nA:\\V 2\nA:\\V 5\nA:\\V 6\nA:\\V 7\nA:\\V 8', ['REST.COM', 'V.COM']); selbst(t, 1)
    zeile(t, 'Fall 1 MOV EAX,DR7', '0 0400', 'MOV EAX,DR7'); zeile(t, 'Fall 2 LMSW', '0 ', 'LMSW'); zeile(t, 'Fall 5 RDMSR 10h', '0 ', 'RDMSR'); zeile(t, 'Fall 6 BOUND: Aufrufe', '0 0001', 'BOUND ruft INT 5')
    zeile(t, 'Einzelschritte mit IN AL,64h', '0 0009', 'Einzelschritt laesst nach IN AL,64h nichts aus'); zeile(t, 'Fall 7 MOV CR4', '0 ', 'MOV CR0, CR4'); zeile(t, 'Fall 8 INSB 64h, REP INSB 92h', r'0 \w+ 0000 0000 0092', 'REP INSB')
if will('halt'):
    t = lauf('halt', 'A:\\REST.COM F', ['REST.COM'], 40, ende=('VOR HLT', 6)); d = subprocess.run(['mtype', '-i', f'{T}/halt.img', '::/HALT.DAT'], capture_output=True).stdout
    ok('CLI und HLT: der Rechner steht', 'VOR HLT' in t and 'nach CLI' not in t); ok('CLI und HLT: Geschriebenes ist auf der Diskette', d == b'DRUCK')
if will('klein'):
    open(T + '/EIN.TXT', 'w', newline='').write('hallo\r\nzweite\r\n')
    t = lauf('klein', 'A:\\KLEIN.COM\nA:\\UML.COM < A:\\EIN.TXT\nA:\\DBG.COM\nA:\\CALL5.COM', ['KLEIN.COM', 'UML.COM', 'EIN.TXT', 'DBG.COM', 'KIND.COM', 'CALL5.COM'], 60)
    zeile(t, 'Tab: Zelle 1, 2, 8', '0 0720 0720 0762', 'Tabulator rueckt auf Spalte 8'); zeile(t, 'INT 23h bei Ausgabe (AX = Zahl)', '. 0001', 'Strg+C bei 02h ruft INT 23h')
    zeile(t, '0A umgeleitet: Laenge in AH, erste Zeichen', '0 0514 6168', '0Ah liest aus der umgeleiteten Datei')
    m = re.findall(r'^IVT (?:12h,14h,16h,10h vorher|nachher) 0 (.*)$', t, re.M); ok('4B01h: Vektoren nach dem Programmende unveraendert', len(m) == 2 and m[0] == m[1])
    zeile(t, 'zurueck SS SP - CS', r'0 (\w+) 3F00 0000 \1', '4B01h: SS:SP des Debuggers zurueck'); zeile(t, '4D', '0 0007', '4B01h: 4Dh nennt die Rueckgabe')
    if ALT != 'DOS': zeile(t, 'CALL 5 Fkt 19h', '0 0000', 'CALL 5')
B = ['-drive', f'file={T}/leer.img,format=raw,if=floppy,index=1']
if will('krit'):                                # B: ist unformatiert
    t = lauf('i24', 'A:\\I24R.COM', ['I24R.COM'], qemu=B)
    zeile(t, 'Stapel: AX BX CX, CS', '0 3D00 1111 2222', 'INT 24h: Register des Aufrufers auf dem Stapel'); zeile(t, 'nach INT 24h (erwartet BX 1111 CX 2222)', r'\d \w+ 1111 2222', 'INT 24h: Rueckkehr am Kern vorbei')
    zeile(t, '59 im Behandler', '. (?!0001)00', '59h im Behandler nennt den neuen Fehler')
    t = lauf('krb', '', ['KRB.COM'], 25, 'SHELL=A:\\KRB.COM', B, ende=('KRB lebt noch', 0)); zeile(t, '3D nach Geraetefehler', '1 ', 'INT 24h ohne Behandler: Fehler statt endloser Wiederholung'); ok('Programm laeuft danach weiter', 'KRB lebt noch' in t)
if will('dpmi'):
    f = ['D32.COM', 'KENV.COM', 'out/CWSDPMI.EXE']; a = ''.join(f'\nA:\\D32.COM {x}' for x in 'ZINGTPFEHM'); t = lauf('dpmi', ('A:\\CWSDPMI.EXE -p' if ALT == 'DOS' else 'REM') + a, f, 90)
    zeile(t, 'nach DIV 0 (AX = Aufrufe des Behandlers)', '0 0001', 'Ausnahme 0 an den Behandler aus 0205h'); zeile(t, 'INTO: AX = Aufrufe', '0 0001', 'INTO an den Behandler aus 0205h')
    zeile(t, 'Grenze CS in BX', '0 .... FFFF', '0100h mit BX = 0 laesst CS'); zeile(t, '0008h FFFFF, 0009h mit G=1: Grenze AX:DX (Soll FFFF FFFF)', '. FFFF 0000 0000 FFFF', '0009h setzt das G-Bit')
    zeile(t, 'Einzelschritte (AX)', '0 0008', 'Einzelschritt im Schutzmodus'); zeile(t, 'INT 21h mit Praefix', r'0 \w\w(?!00)', 'INT 21h mit Vorsatz im Schutzmodus'); zeile(t, '0301h mit CF=1: Flags in der Funktion (AX), danach CX', r'0 \w{3}3', '0301h uebergibt die Flags')
    ok('Kind mit Umgebung 0 erbt die Umgebung', re.search(r'^\w{4} \S*(PATH|COMSPEC)=', t, re.M) is not None)
    zeile(t, '0B02h: AX = getroffen, BX = INT 1', '0 0001 0001', 'Haltepunkt 0B00h meldet das Schreiben'); zeile(t, '0B02h nach 0B03h', '0 0000', '0B03h setzt zurueck'); zeile(t, '0B01h, danach INT 1 (AX)', '0 0001', '0B01h nimmt ihn weg')
    zeile(t, '0E01h: AX = Zustand, BX = Ausnahmen 7', r'0 0001 0001', '0E01h: Nachbildung bekommt Ausnahme 7, danach wieder der Koprozessor')
    ok('kein Programm abgestuerzt', 'ABSTURZ' not in t and 'HALT' not in t)
    t = lauf('pm24', ('A:\\CWSDPMI.EXE -p' if ALT == 'DOS' else 'REM') + '\nA:\\D32.COM K\nA:\\D32.COM C', f, 40, qemu=B, wenn=[('Fall C', 'sendkey x'), ('Fall C', 'sendkey x')])   # C: der Aufruf beginnt nach INT 23h von vorn und wartet auf eine Taste
    zeile(t, '3D B: AX, Flags, CX = Aufrufe des Behandlers', r'\d \w+ \w+ 0001', 'INT 24h erreicht den Behandler aus 0205h'); zeile(t, 'nach Strg+C, CX = Aufrufe des Behandlers fuer INT 23h', r'\d \w+ \w+ 0001', 'INT 23h erreicht den Behandler aus 0205h')
    t = lauf('block', ('A:\\CWSDPMI.EXE -p' if ALT == 'DOS' else 'REM') + ''.join(f'\nA:\\D32.COM {x}' for x in 'BVWS'), f, 90, mb=64)
    m = re.search(r'Zahl der 64-KB-Bloecke BX \d \w+ (\w+)', t); m = int(m[1], 16) if m else 0; ok(f'0501h: {m} Bloecke zu 64 KB', m > 600)
    zeile(t, '0503h auf die Haelfte verkleinern', '0 ', '0503h verkleinert'); zeile(t, '0503h um 64 KB vergroessern (falls Handle noch gilt)', '0 ', '0503h vergroessert'); zeile(t, '0503h um 1 MB verkleinern', '0 ', '0503h verkleinert einen Block mit 80 Prozent des Speichers')
    zeile(t, '0503h aus Stuecken verkleinert: AX = Seiten, CX = falsche', '0 000D 0000 0000', '0503h: Block aus mehreren Stuecken behaelt beim Verkleinern seinen Inhalt')
if will('bios88'):                              # Speichergroesse von einem alten BIOS, das nur AH=88h kennt
    for cf, was in ((0, 'AH=88h laesst CF stehen'), (1, 'kein AH=88h')):
        def vor(img):                           # BIOS88.COM in den Startsektor (Werte des Datentraegers bleiben), der echte in den letzten Sektor
            d = bytearray(open(img, 'rb').read()); n = bytearray(open(T + '/BIOS88.COM', 'rb').read()); d[-512:] = d[:512]; n[3:62] = d[3:62]; n[509] = cf; d[:512] = n; open(img, 'wb').write(d)
        t = lauf(f'bios88_{cf}', '', ['LAGE.COM'], sek=15, vor=vor, ende=('mindestens 3 MB', 1) if cf else ('XMS', 3))
        m = re.search(r'XMS (\d+) KB', t)
        if cf: ok(f'BIOS: {was}: Meldung statt Start', 'mindestens 3 MB' in t and not m)
        else: ok(f'BIOS: {was}: der Kern startet mit dem gemeldeten Speicher ({m[1] if m else "kein Start"})', 'BIOS88' in t and bool(m) and int(m[1]) > 4000)
print(f'{N} Pruefungen'); sys.exit(F or not N)   # nichts geprueft: Fall falsch geschrieben
