"""Rechner mit einem Diskettenlaufwerk am DOS-freien Kern: tauscht im QEMU-Monitor die Disketten, sobald der Kern (Schirm) oder das Testprogramm (COM1) darum bittet."""
import os, random, re, subprocess, sys, time
sys.path.insert(0, 'test/qemu')
T = os.path.abspath('obj/einlw'); os.makedirs(T, exist_ok=True); os.environ['QMON'] = T + '/qmon.sock'
import qmon, socket
class Sock(socket.socket):                      # QEMU ist weg: Fehler statt Endlosschleife in qmon
    def recv(s, n):
        d = super().recv(n)
        if not d: raise OSError('QEMU beendet')
        return d
qmon.socket = type('S', (), {'socket': Sock, 'AF_UNIX': socket.AF_UNIX})
F = 0
def ok(t, g):
    global F
    print('ok    ' if g else 'FEHLER', t, flush=True)
    if not g: F = 1
def run(*a, **k): return subprocess.run(a, check=True, stdout=subprocess.DEVNULL, **k)
def disk(n, dateien=()):
    f = f'{T}/{n}.img'
    if os.path.exists(f): os.remove(f)
    run('mformat', '-C', '-f', '1440', '-v', 'GLEICH', '-N', '12345678', '-i', f, '::')
    for q, z in dateien: run('mcopy', '-o', '-i', f, q, '::/' + z)
    return f
def boot(ae, dateien=(), nur='KEINE.EXE'):
    f = T + '/A.img'; open(T + '/ae.txt', 'w').write('@echo off\n' + ae)
    env = dict(os.environ, KERN32='1', FMT='1440', NUR=nur); env.pop('SHELLZEILE', None); nur or env.pop('NUR'); run('bash', 'tools/mkdisk.sh', f, T + '/ae.txt', env=env)
    for q, z in dateien: run('mcopy', '-o', '-i', f, q, '::/' + z)
    return f
def lies(img, n):
    r = subprocess.run(['mtype', '-i', f'{T}/{img}.img', '::/' + n], capture_output=True); return r.stdout if not r.returncode else None
def fsck(img): return subprocess.run(['fsck.fat', '-n', f'{T}/{img}.img'], capture_output=True).returncode == 0
FRAGE = re.compile(r'([AB]): einlegen, dann Taste (druecken|\(Esc: Abbruch.*\))$')
def lauf(antwort, zeit=120, ende='FERTIG'):
    """antwort(Nummer, Zeile, Buchstabe) -> (Abbild oder None = liegen lassen, Taste); liefert die Zeilen der Aufforderungen"""
    ser = T + '/com1.txt'
    for f in (ser, os.environ['QMON']):
        if os.path.exists(f): os.remove(f)
    q = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={T}/A.img,format=raw,if=floppy,index=0', '-boot', 'a', '-serial', 'file:' + ser,
                          '-monitor', f'unix:{T}/qmon.sock,server,nowait'], stderr=open(T + '/qemu.txt', 'w'))
    fragen = []; host = 0; t0 = time.time(); liegt = 'A'; txt = ''
    def rein(d):
        nonlocal liegt
        if d and d != liegt: qmon.mon(f'change floppy0 {T}/{d}.img raw'); liegt = d
    try:
        while time.time() - t0 < zeit and q.poll() is None:
            time.sleep(.25)
            try: txt = qmon.text(); com = open(ser, 'rb').read().decode('latin-1').replace('\r', '')
            except OSError: continue
            h = re.findall(r'^HOST: (.)$', com, re.M)
            if len(h) > host: time.sleep(1.2); rein(h[host]); host += 1; qmon.mon('sendkey spc'); time.sleep(.3); continue
            z = txt.rstrip().split('\n')[-1] if txt.strip() else ''; m = FRAGE.search(z)
            if m:
                d, taste = antwort(len(fragen), z, m[1]); fragen.append(z); rein(d); qmon.mon('sendkey ' + taste); time.sleep(.5); continue
            if ende in txt: break
        else: print('info   Zeitgrenze, Schirm:\n' + txt)
        try: qmon.mon('quit')
        except OSError: pass
    except OSError as e: print('info   Monitor:', e)
    try: q.wait(5)
    except subprocess.TimeoutExpired: q.kill(); q.wait()
    lauf.com = open(ser, 'rb').read().decode('latin-1').replace('\r', ''); lauf.txt = txt; return fragen
gut = lambda i, z, b: (b, 'spc')
gross = bytes((i * 11 + (i >> 9)) & 255 for i in range(230000)); open(T + '/gross.dat', 'wb').write(gross); open(T + '/klein.txt', 'w').write('Quelle\r\n')
ein = [(T + '/gross.dat', 'GROSS.DAT'), (T + '/klein.txt', 'X.TXT'), (T + '/klein.txt', 'LOESCH.TXT')]
W = sys.argv[1:]
if not W or 'kopie' in W:
    boot('COPY A:\\GROSS.DAT B:\\\nCOPY A:\\X.TXT B:\nDEL B:\\LOESCH.TXT\nDIR A:\\X.TXT\nECHO FERTIG\n', ein); disk('B', [(T + '/klein.txt', 'LOESCH.TXT')]); n = lauf(gut)
    ok(f'COPY A: nach B: mit Wechseln ({len(n)} Aufforderungen)', len(n) >= 4 and lies('B', 'GROSS.DAT') == gross and lies('B', 'X.TXT') == b'Quelle\r\n')
    ok('Quellen heil', lies('A', 'GROSS.DAT') == gross and lies('A', 'X.TXT') == b'Quelle\r\n'); ok('DEL B: loescht nur auf B:', lies('B', 'LOESCH.TXT') is None and lies('A', 'LOESCH.TXT') is not None); ok('fsck beide', fsck('A') and fsck('B'))
if not W or 'liegt' in W:                       # die Diskette bleibt liegen: nachfragen, bei Esc abbrechen, Quelle heil; mit G dieselbe fuer beide
    boot('COPY A:\\GROSS.DAT B:\\\nECHO FERTIG\n', ein); disk('B'); n = lauf(lambda i, z, b: (None, 'spc' if i < 2 else 'esc'), 40)
    ok(f'gleiche Diskette bleibt liegen: erneute Frage ({len(n)})', len(n) >= 3 and 'G: dieselbe' in n[1]); ok('Quelle heil', lies('A', 'GROSS.DAT') == gross); ok('fsck', fsck('A'))
    boot('COPY B:\\X.TXT A:\\NEU.TXT\nCOPY A:\\GROSS.DAT B:\\ZWEI.DAT\nTYPE B:\\X.TXT\nECHO FERTIG\n', ein); n = lauf(lambda i, z, b: (None, 'g' if 'G:' in z else 'spc'))
    ok(f'G nimmt dieselbe fuer beide ({len(n)} Aufforderungen)', len(n) == 2 and lies('A', 'NEU.TXT') == b'Quelle\r\n'); ok('Kopieren auf derselben Diskette ohne weitere Frage', lies('A', 'GROSS.DAT') == lies('A', 'ZWEI.DAT') == gross); ok('fsck', fsck('A'))
if not W or 'selbst' in W:                      # G: COPY auf dieselbe Datei leert sie nicht, gelesene oder nur ueber B: benutzte Dateien lassen sich ersetzen und loeschen
    boot('COPY A:\\X.TXT B:\\X.TXT\nCOPY /Y A:\\GROSS.DAT B:\\\nCOPY A:\\*.DAT B:\\\nCOPY A:\\X.TXT+A:\\LOESCH.TXT B:\\X.TXT\nCOPY A:\\GROSS.DAT B:\\ZWEI.DAT\nTYPE A:\\ZWEI.DAT >NUL\nCOPY A:\\X.TXT B:\\ZWEI.DAT\nDIR A:\\ >NUL\nIF EXIST A:\\LOESCH.TXT DEL B:\\LOESCH.TXT\nECHO FERTIG\n', ein); n = lauf(lambda i, z, b: (None, 'g' if 'G:' in z else 'spc'))
    ok(f'COPY A:X B:X auf derselben Diskette laesst die Datei heil ({len(n)} Aufforderungen)', len(n) == 2 and lies('A', 'X.TXT') == b'Quelle\r\n' and lies('A', 'GROSS.DAT') == gross); ok('Ersetzen und Loeschen gehen weiter', lies('A', 'ZWEI.DAT') == b'Quelle\r\n' and lies('A', 'LOESCH.TXT') is None); ok('fsck', fsck('A'))
if not W or 'falsch' in W:                      # beim Wechsel zurueck liegt eine dritte, gleich formatierte Diskette
    boot('COPY A:\\GROSS.DAT B:\\\nECHO FERTIG\n', ein); disk('B'); disk('C', [(T + '/klein.txt', 'FREMD.TXT')]); vor = open(T + '/C.img', 'rb').read(); st = {'f': 0}
    def antwort(i, z, b):
        if i in (4, 6): st['f'] += 1; return 'C', 'spc'
        return b, 'spc'
    n = lauf(antwort); ok(f'falsche Diskette abgewiesen ({sum("Die richtige" in x for x in n)} mal)', sum('Die richtige' in x for x in n) == st['f'] == 2)
    ok('Kopie trotzdem richtig', lies('B', 'GROSS.DAT') == gross and lies('A', 'GROSS.DAT') == gross); ok('falsche Diskette unveraendert', open(T + '/C.img', 'rb').read() == vor); ok('fsck beide', fsck('A') and fsck('B'))
if not W or 'programm' in W:
    boot('A:\\EINLW.EXE\nECHO FERTIG\n', [(T + '/EINLW.EXE', 'EINLW.EXE'), (T + '/klein.txt', 'LOESCH.TXT')]); disk('B', [(T + '/klein.txt', 'LOESCH.TXT')]); disk('C', [(T + '/klein.txt', 'FREMD.TXT')]); vor = open(T + '/C.img', 'rb').read(); n = lauf(gut)
    for z in lauf.com.split('\n'):
        if z.startswith('ok ') or z.startswith('FEHLER'): ok(z[7:], z.startswith('ok'))
    ok('Programm bis zum Ende', 'EINLW ENDE' in lauf.com); ok('falsche Diskette unveraendert', open(T + '/C.img', 'rb').read() == vor)
    ok('Dateien auf der richtigen Diskette', lies('B', 'SELBST.TXT') is not None and lies('A', 'SELBST.TXT') is None and lies('A', 'NACH440F.TXT') is not None and lies('B', 'NACH440F.TXT') is None); ok('fsck beide', fsck('A') and fsck('B'))
if not W or 'fcb' in W:
    boot('A:\\EINLWF.EXE\nECHO FERTIG\n', ein + [(T + '/EINLWF.EXE', 'EINLWF.EXE')]); disk('B'); n = lauf(gut)
    for z in lauf.com.split('\n'):
        if z.startswith('ok ') or z.startswith('FEHLER'): ok(z[7:], z.startswith('ok'))
    x = lies('B', 'FCB.DAT') or b''; ok(f'Kopie ueber FCB ({len(n)} Aufforderungen)', x[:len(gross)] == gross and not any(x[len(gross):]) and lies('A', 'GROSS.DAT') == gross)
    ok('offene Datei auf A: nach INT 26h und Wechsel ganz', len(lies('A', 'ROH.DAT') or b'') == 1400 and len(lies('B', 'DAZU.DAT') or b'') == 300); ok('fsck beide', fsck('A') and fsck('B'))
if not W or 'bedienung' in W:                   # mehrere Dateien; der Benutzer laesst oft die alte Diskette liegen oder das Laufwerk leer
    alt = qmon.mon; qmon.mon = lambda c: alt('eject -f floppy0' if 'LEER' in c else c); R = random.Random(7); ds = []; falsch = [0, '']
    for i, g in enumerate((10, 700, 40000, 90000)): p = f'{T}/d{i}.dat'; b = R.randbytes(g); open(p, 'wb').write(b); ds.append((p, f'D{i}.DAT', b))
    boot('COPY /Y A:\\D?.DAT B:\\\nCOPY /Y B:\\D3.DAT A:\\RUECK.DAT\nECHO FERTIG\n', [(p, z) for p, z, _ in ds]); disk('B', [(T + '/klein.txt', 'D2.DAT')])
    def antwort(i, z, b):
        x = 1 if falsch[1] == 'LEER' else R.random(); d = 'LEER' if x < .15 else None if x < .35 else b; falsch[0] += d != b; falsch[1] = d; return d, 'spc'
    n = lauf(antwort, 200); qmon.mon = alt; ok(f'{len(n)} Aufforderungen, {falsch[0]} falsch bedient: alle Quellen heil', falsch[0] > 3 and all(lies('A', z) == i for _, z, i in ds)); ok('alle Ziele richtig', all(lies('B', z) == i for _, z, i in ds) and lies('A', 'RUECK.DAT') == ds[3][2]); ok('fsck beide', fsck('A') and fsck('B'))
def rd2(arg, zeit=120):
    """RD2 mit EINLWRD: tauscht je Aufforderung von RD2 die Diskette; nach "jetzt Esc" ohne Wechsel Esc. Liefert Buchstaben und COM1"""
    boot('A:\\RD2\\RD2.EXE /VGA A:\\EINLWRD.EXE' + arg + '\nECHO FERTIG\n', [(T + '/EINLWRD.EXE', 'EINLWRD.EXE')], ''); disk('B'); ser = T + '/com1.txt'
    for f in (ser, os.environ['QMON']):
        if os.path.exists(f): os.remove(f)
    q = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={T}/A.img,format=raw,if=floppy,index=0', '-boot', 'a', '-serial', 'file:' + ser, '-monitor', f'unix:{T}/qmon.sock,server,nowait'], stderr=open(T + '/qemu.txt', 'w'))
    n = []; t0 = time.time(); com = ''
    while time.time() - t0 < zeit and q.poll() is None and 'EINLWRD: Ende' not in com:
        time.sleep(.3); com = open(ser, 'rb').read().decode('latin-1').replace('\r', '') if os.path.exists(ser) else ''; m = re.findall(r'^Bitte Diskette .*in Laufwerk ([AB]): einlegen', com, re.M)
        if len(m) > len(n):
            n.append(m[len(n)]); time.sleep(1); qmon.mon(f'screendump {T}/frage{arg.strip()}.ppm')
            if 'jetzt Esc' in com and 'Esc vorbei' not in com: qmon.mon('sendkey esc'); continue
            qmon.mon(f'change floppy0 {T}/{n[-1]}.img raw'); qmon.mon('sendkey ret')
    if 'EINLWRD: Ende' not in com: qmon.mon(f'screendump {T}/haengt{arg.strip()}.ppm')
    time.sleep(2); q.terminate(); q.wait(); return ''.join(n), com
if not W or 'rd2' in W:                         # RD2 fragt im Grafikbetrieb selbst (440Eh, eigener Kasten, 440Fh); fragte der Kern noch einmal, bliebe das Programm stehen
    n, com = rd2(''); g = re.findall(r'^EINLWRD: (?:angelegt|gelesen) (\w+)', com, re.M)
    ok(f'RD2 fragt je Wechsel einmal ({n})', n == 'BABABABAB' and 'EINLWRD: Ende' in com); ok('alle sechs Zugriffe richtig', len(g) == 6 and all(int(x, 16) == 1 for x in g))
    ok('Dateien auf A: und B: zugleich offen, abwechselnd gelesen', 'beide offen 0x00000001' in com and 'abwechselnd 0x00000004' in com)
    ok('Dateien auf der richtigen Diskette', lies('A', 'RDA.TXT') == b'Auf A...' and lies('B', 'RDB.TXT') == b'Zu B:...' and lies('A', 'RDB.TXT') is None and lies('B', 'RDA.TXT') is None); ok('fsck beide', fsck('A') and fsck('B'))
if not W or 'rd2roh' in W:                      # eigene DOS-Aufrufe eines RD2-Programms: der Kern ruft INT 2Fh AX=4A00h, RD2 fragt mit seinem Kasten statt Text im Bild; Esc gibt auf
    n, com = rd2(' R'); ok(f'INT 2Fh AX=4A00h: RD2 fragt ({n})', n == 'BABABAA' and 'EINLWRD: Ende' in com); ok('alle Aufrufe richtig', 'roh 0x0000000C' in com); ok('Esc: Fehler, danach geht es weiter', 'danach gut 0x00000003' in com)
    m = re.search(r'Kernstapel frei (\w+)', com); m = int(m[1], 16) if m else 0; ok(f'Kernstapel waehrend der Frage: {m} Bytes frei', m >= 256)
    ok('Dateien auf der richtigen Diskette', lies('A', 'ROHA.TXT') == b'Auf Auf ' and lies('B', 'ROHB.TXT') == b'Zu BZu B'); ok('fsck beide', fsck('A') and fsck('B'))
sys.exit(F)
