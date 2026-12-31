"""fern.py FALL PORT ORDNER - bedient RDFERN.EXE im laufenden QEMU und prueft (test/fern.sh)"""
import sys, os, time, socket, struct, subprocess, zlib
W = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); sys.dont_write_bytecode = True; sys.path.insert(0, os.path.join(W, 'tools'))
import rdfern as r
FALL, PORT, D = sys.argv[1], int(sys.argv[2]), sys.argv[3]; KW = 'geheim-1234' + ('0' * 59 if FALL == 'pkt' else ''); os.environ['QMON'] = D + '/mon.sock'
fehler = 0; T0 = time.time()
def ok(t, b, mehr=''):
    global fehler
    print(('ok     ' if b else 'FEHLER ') + FALL + ': ' + t + (f'  ({mehr})' if mehr else '') + (f'  [{time.time() - T0:.0f} s]' if os.environ.get('ZEITEN') else ''), flush=True); fehler |= not b; return b
def log(): return open(D + '/com1.txt', 'rb').read().decode('cp437', 'replace').replace('\r', '') if os.path.exists(D + '/com1.txt') else ''
def warte(f, s=60):
    e = time.time() + s
    while time.time() < e:
        if f(): return True
        time.sleep(.3)
    return False
def cli(*a, kw=KW, zeit='20'):
    p = subprocess.run([sys.executable, W + '/tools/rdfern.py', '-r', f'127.0.0.1:{PORT}', '-z', zeit, *a], env={**os.environ, 'RDFERN_KENNWORT': kw}, capture_output=True, timeout=500)
    return p.returncode, p.stdout.decode('utf-8').rstrip('\n') + p.stderr.decode('utf-8').rstrip('\n')
def fern(kw=KW, zeit=20): return r.Fern('127.0.0.1', PORT, kw, zeit)
def info(): return dict(z.split('=', 1) for z in cli('info')[1].split('\n') if '=' in z)
def bild(n):
    p = f'{D}/{n}.ppm'; subprocess.run([sys.executable, W + '/test/qemu/qmon.py', f'screendump {p}', 'sleep0.4'], check=True)
    d = open(p, 'rb').read(); k = d.split(b'\n', 3); w, h = map(int, k[1].split()); return w, h, k[3]
def aus(b, x, y, w, h): return b''.join(b[2][((y + i) * b[0] + x) * 3:((y + i) * b[0] + x + w) * 3] for i in range(h))
def tasks(): return cli('tasks')[1]
def hat(name): return warte(lambda: name in tasks(), 12)
def nummer(name): return [z.split()[0] for z in tasks().split('\n') if name in z][0]
def rest():
    try: return fern()
    except r.FernFehler as e: return e

if FALL == 'fremd':
    ok('lauscht, Kennwort umgewandelt', warte(lambda: 'RDFERN: Lauscht auf' in log(), 90))
    c, t = cli('info'); ok('falsche Gegenstelle: keine Verbindung (Rueckgabe 3)', c == 3, t); time.sleep(1); ok('Fenster und Protokoll nennen sie', 'Fremde Gegenstelle: 10.0.2.2' in log()); time.sleep(8); sys.exit(fehler)   # 8 s: der DOS-freie Kern schreibt seinen Puffer verzoegert, sonst waere das wie Strom weg
if FALL == 'aus':
    ok('Schreibtisch da', warte(lambda: 'SHELL: bereit' in log(), 90)); time.sleep(12)
    ok('An fehlt: RDFERN nicht gestartet, kein Netz geladen', 'RDFERN' not in log() and 'RDTCP' not in log()); ok('Verbindung geht nicht (Rueckgabe 3)', cli('info')[0] == 3)
    q = lambda *a: subprocess.run([sys.executable, W + '/test/qemu/qmon.py', *a], check=True)
    q('sendkey alt-spc', 'sleep1', 'sendkey f', 'sleep3'); b = 'RDFERN: Lauscht auf' ; ok('von Hand aus dem RD-Menue: lauscht', warte(lambda: b in log(), 40)); c, t = cli('info'); ok('  und nimmt die Anmeldung an', c == 0 and 'api=2.8' in t)
    cli('neustart-rd2'); ok('nach dem Neustart wieder aus', warte(lambda: log().count('SHELL: bereit') == 2, 60) and not time.sleep(10) and log().count('RDFERN: bereit') == 1); sys.exit(fehler)
if FALL == 'leer':
    ok('laeuft', warte(lambda: 'RDFERN: bereit' in log(), 90)); ok('zu kurzes Kennwort= gemeldet und entfernt', 'zu kurz, entfernt' in log()); time.sleep(10); ok('ohne Kennwort: lauscht nicht, laedt kein Netz', 'Lauscht' not in log() and 'RDTCP' not in log()); ok('Verbindung geht nicht (Rueckgabe 3)', cli('info')[0] == 3); sys.exit(fehler)

c, t = cli('bereit', '120'); ok('von selbst gestartet, Anmeldung mit richtigem Kennwort', c == 0, t)
i = info(); ok('Kennung', i.get('api') == '2.8' and i.get('ordner') == 'C:\\RD2\\' and i.get('kern', '').startswith('RDKERN' if FALL == 'k32' else ''), ' '.join(f'{k}={v}' for k, v in i.items()))
if FALL == 'pkt':
    ok('laeuft mit dem Paketreiber', 'NE2000.DRV' not in log() and 'RDTCP: Netz bereit' in log())
if FALL == 'ls':
    ok('Paketreiber aus RD2 heraus geladen, Netz steht', 'RDTCP: Netz bereit' in log() and 'NE2000.DRV' not in log()); open(D + '/k', 'wb').write(b'x' * 50000); ok('Datei schreiben', cli('senden', D + '/k', 'C:\\FT\\K.BIN')[0] == 0)
    c = cli('neustart-rechner')[0]; ok('nach dem Neustart des Rechners wieder da', c == 0 and warte(lambda: log().count('SHELL: bereit') == 2, 90) and cli('bereit', '90')[0] == 0); sys.exit(fehler)
if FALL in ('wache', 'wache32'):
    q = lambda *a: subprocess.run([sys.executable, W + '/test/qemu/qmon.py', *a], check=True); neu = lambda: log().count('SHELL: bereit')
    ok('unmoegliche Zeiten abgelehnt', cli('wache', '5')[0] == 2 and cli('wache', '3601')[0] == 2)
    f = fern()
    for v in (b'\5\0', b'\xff\xff', b'\x14'):
        try: f.ruf(r.WACHE, v); ok('  auch von RDFERN selbst', False)
        except r.FernFehler as e: e.nr == 0x101 or ok('  auch von RDFERN selbst', False, str(e))
    f.ruf(r.WACHE, b'\x0a\0')
    for k in range(4): time.sleep(4); f.ruf(r.NICHTS)
    f.ruf(r.WACHE, b'\0\0'); f.zu(); time.sleep(14); ok('Befehle halten den Waechter ruhig, 0 schaltet ihn aus', neu() == 1 and cli('info')[0] == 0)
    # Rechner haengt: Frage nach einer Diskette, die niemand beantwortet
    c = cli('wache', '15')[0]; z = time.time(); cli('doppelklick', '36', '165', zeit='4'); a = warte(lambda: 'Bitte Diskette' in log(), 8); bild('frage')
    try: tot = cli('info', zeit='4')[0] == 3
    except Exception: tot = False
    ok('Diskettenabfrage legt RD2 still', c == 0 and a and tot, log()[-200:] if not a else '')
    b = warte(lambda: neu() == 2, 60); ok('  der Waechter startet den Rechner neu', b, f'{time.time() - z:.0f} s'); ok('  danach wieder verbunden, Waechter aus', cli('bereit', '60')[0] == 0 and not time.sleep(18) and cli('info')[0] == 0 and neu() == 2)
    sys.exit(fehler)
if FALL == 'zaeh':
    q = lambda *a: subprocess.run([sys.executable, W + '/test/qemu/qmon.py', *a], check=True)
    lebt = lambda: cli('info', zeit='8')[0] == 0
    def roh(): s = socket.create_connection(('127.0.0.1', PORT)); s.settimeout(10); return s
    def rahmen(art, d, n=1): b = b'RF' + bytes([art, n]) + struct.pack('<H', len(d)) + d; return b + struct.pack('<I', zlib.crc32(b))
    # Laenge nahe 64 K: Laenge + 10 laeuft ueber; ohne Anmeldung
    for n in (0xFFFF, 0xFFFC, 0xFFF6, 0xFFF0, 1037):
        s = roh(); s.recv(100); s.sendall(b'RF\x01\x01' + struct.pack('<H', n)); e = b'x'
        try:
            while e: e = s.recv(100)
        except TimeoutError: pass
        except OSError: e = b''
        s.close()
        if e or not lebt(): ok(f'Rahmen mit Laenge {n:04X}', False)
    ok('Rahmen mit unmoeglicher Laenge vor der Anmeldung: getrennt, RDFERN lebt', lebt())
    # Neustart: wer gleich danach verbindet, darf ihn nicht aufhalten
    for b in ('neustart-rd2', 'neustart-rechner'):
        n = log().count('SHELL: bereit'); c = cli(b)[0]
        try: s = roh(); time.sleep(.5); s.close()
        except OSError: pass
        c2 = cli('bereit', '90')[0]; ok(f'{b}, sofort danach fremde Verbindung und bereit: genau ein Neustart', c == 0 and c2 == 0 and warte(lambda: log().count('SHELL: bereit') == n + 1, 40) and (b[9:] == 'rd2' or 'RDENDE: Neustart' in log()))
        cli('bereit', '60')
    # Pfade, bei denen sonst jemand am Rechner etwas tun muesste
    open(D + '/k', 'wb').write(b'x' * 3000); z = time.time(); r1 = [cli(*a, zeit='10') for a in (('pruefen', 'CON'), ('holen', 'CON', D + '/x'), ('holen', 'C:\\FT\\con.txt', D + '/x'), ('pruefen', 'COM1'), ('pruefen', 'NUL'), ('senden', D + '/k', 'CON'), ('senden', D + '/k', 'C:\\FT\\COM1'), ('start', 'CON'), ('liste', 'B:\\'), ('pruefen', 'B:\\X.TXT'), ('senden', D + '/k', 'B:\\X.TXT'), ('ordner', 'B:\\X'), ('start', 'B:\\X.EXE'))]
    ok('CON, COM1, NUL und Laufwerk B: ohne Diskette: Rueckgabe 1, nichts wartet', all(x[0] == 1 for x in r1) and lebt(), f'{time.time() - z:.0f} s; ' + ' | '.join(x[1][13:] for x in r1))
    ra = cli('start', 'C:\\RD2\\RDEDIT.EXE', 'B:\\X.TXT', zeit='10'); time.sleep(4); l = lebt(); n = ''.join(c for c in ra[1] if c.isdigit())
    ok('gestartetes Programm greift auf B: zu: keine Frage nach der Diskette, Fernsteuerung lebt', ra[0] == 0 and l, ra[1])
    if l: cli('taskende', n, zeit='10'); time.sleep(1)
    c, t = cli('pruefen', 'A:\\COMMAND.COM'); ok('  danach gilt A: weiter als eingelegt', c == 0, t)
    q('eject -f floppy0', 'sleep1'); z = time.time(); c, t = cli('liste', 'A:\\', zeit='30'); ok('Laufwerk A: ohne Diskette: Rueckgabe 1, nichts wartet', c == 1 and lebt() and 'Bitte Diskette' not in log(), f'{time.time() - z:.0f} s; {t}'); q(f'change floppy0 {D}/a.img raw', 'sleep1')
    # Pruefsumme bei jeder Laenge (SHA-256 faengt je nach Rest einen neuen Block an)
    f = fern(); a = []
    for n in range(1, 74):
        try: f.ruf(r.LOESCHEN, r.pfad('C:\\FT\\' + 'x' * n))
        except r.FernFehler as x: a.append(x.nr)
    f.zu(); ok('Befehle mit 7 bis 80 Bytes: Pruefsumme stimmt immer', len(a) == 73 and 0x102 not in a and 0 not in a, str(sorted(set(a))))
    # Schluessel
    c = [cli(*a)[1] for a in (('holen', 'C:\\RD2\\RDFERN.KEY', D + '/x'), ('holen', 'c:/rd2/rdfern.key', D + '/x'), ('senden', D + '/k', 'C:\\RD2\\RDFERN.KEY'), ('umbenennen', 'C:\\RD2\\RDFERN.KEY', 'C:\\X'), ('umbenennen', 'C:\\RD2\\RD2.INI', 'C:\\RD2\\RDFERN.KEY'), ('loeschen', 'C:\\RD2\\RDFERN.KEY'))]
    a = cli('holen', 'C:\\RD2\\RD2.INI', D + '/ini')[0]; ok('Schluesseldatei nicht ueber das Netz, RD2.INI ohne Schluessel', all('0x104' in x for x in c) and a == 0 and b'hluessel' not in open(D + '/ini', 'rb').read() and b'Port=' in open(D + '/ini', 'rb').read())
    # Inhalt unterwegs getauscht, gleiche Laenge und CRC-32
    T = [(lambda c: [c := (c >> 1) ^ (0xEDB88320 if c & 1 else 0) for _ in range(8)][-1])(i) for i in range(256)]
    def passend(d, ziel):
        c = ziel ^ 0xFFFFFFFF; ix = []
        for _ in range(4): i = next(k for k in range(256) if T[k] >> 24 == c >> 24); ix.append(i); c = (c ^ T[i]) << 8 & 0xFFFFFFFF
        u = zlib.crc32(d) ^ 0xFFFFFFFF; x = b''
        for i in reversed(ix): x += bytes([(u ^ i) & 255]); u = u >> 8 ^ T[i]
        return d + x
    echt = b'@echo off\r\nrem harmlos\r\n' + b' ' * 60; f = fern(); f.ruf(r.SENDEN, struct.pack('<II', len(echt), zlib.crc32(echt)) + r.pfad('C:\\FT\\E.BAT') + r.hashlib.sha256(echt).digest())
    falsch = passend((b'@echo off\r\ndel C:\\WICHTIG\r\nrem ' + b' ' * 90)[:len(echt) - 4], zlib.crc32(echt)); f.s.sendall(rahmen(r.DATEN, falsch))
    try: f.ruf(r.FERTIG); e = 0
    except r.FernFehler as x: e = x.nr
    f.zu(); time.sleep(.5); ok('Inhalt unterwegs gefaelscht (gleiche Laenge, gleiche CRC-32): abgelehnt, keine Datei', zlib.crc32(falsch) == zlib.crc32(echt) and falsch != echt and e == 0x105 and cli('pruefen', 'C:\\FT\\E.BAT')[0] == 1)
    ok('senden --schnell (ohne SHA-256)', cli('senden', '--schnell', D + '/k', 'C:\\FT\\K.BIN')[0] == 0 and cli('pruefen', 'C:\\FT\\K.BIN')[1].startswith('3000 '))
    # folge: mehrere Zeilen auf einmal, Rohr bleibt offen; Tippfehler
    p = subprocess.Popen([sys.executable, W + '/tools/rdfern.py', '-r', f'127.0.0.1:{PORT}', 'folge'], env={**os.environ, 'RDFERN_KENNWORT': KW}, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    p.stdin.write(b'nichts\nnichts\nwarte abc\nloeschen "x\nnichts\n'); p.stdin.flush(); z = time.time(); l = [p.stdout.readline() for _ in range(5)]; z = time.time() - z; p.stdin.close(); e = p.stderr.read(); p.wait(20)
    ok('folge: fuenf Zeilen auf einmal bei offenem Rohr, Tippfehler ohne Absturz', [x[:2] for x in l] == [b'ok', b'ok', b'FE', b'FE', b'ok'] and z < 10 and not e and p.returncode == 1, f'{z:.1f} s')
    # Verbindung reisst in der Anmeldung ab: Netzfehler (3), kein falsches Kennwort (4)
    import threading
    t = socket.create_server(('127.0.0.1', 0)); h = b'\x01\0\0\0' + b'n' * 16
    def kurz(): a = t.accept()[0]; a.sendall(rahmen(r.A_HALLO, h, 0)); a.recv(100); a.close()
    threading.Thread(target=kurz, daemon=True).start()
    try: r.Fern('127.0.0.1', t.getsockname()[1], KW, 5); e = 0
    except r.FernFehler as x: e = x.code
    t.close(); ok('Verbindung reisst in der Anmeldung ab: Rueckgabe 3', e == 3)
    # Tasten halten
    ok('halten shift, strg, alt', all(cli('halten', x, '100')[0] == 0 for x in ('shift', 'Umschalt', 'strg', 'alt')))
    f = fern(); f.eingabe([(2, x, 1, 0) for x in range(0x10, 0x18)])
    try: f.eingabe([(2, 0x18, 1, 0)]); e = 0
    except r.FernFehler as x: e = x.nr
    f.zu(); ok('neunte gehaltene Taste abgelehnt, sonst bliebe sie nach dem Trennen unten', e == 7)
    # Maus ausserhalb
    cli('maus', '40000', '40000'); a = info(); cli('maus', '900', '700'); b = info(); cli('maus', '-5', '-5'); c = info(); ok('Maus ausserhalb des Schirms: am Rand', [(x['x'], x['y']) for x in (a, b, c)] == [('0', '0'), ('639', '479'), ('0', '0')], str([(x['x'], x['y']) for x in (a, b, c)]))
    # Formatsperre
    open(D + '/x.bat', 'wb').write(b'@echo off\r\n'); cli('ordner', 'C:\\INFORMAT'); cli('senden', D + '/x.bat', 'C:\\INFORMAT\\X.BAT'); a = cli('start', 'C:\\INFORMAT\\X.BAT', 'information')
    ok('Ordner INFORMAT darf, /CFORMAT und FORMAT nicht', a[0] == 0 and all('0x104' in cli('start', *x)[1] for x in (['C:\\COMMAND.COM', '/Cformat', 'c:'], ['C:\\FT\\X.BAT', 'format c:'])), a[1])
    # DOS-Programm wartet auf eine Taste: der Client gibt nach --warte auf, danach geht es weiter
    open(D + '/w.bat', 'wb').write(b'@echo off\r\npause\r\n'); cli('senden', D + '/w.bat', 'C:\\FT\\W.BAT'); z = time.time(); c = cli('start', '--warte', '5', 'C:\\FT\\W.BAT')[0]; z = time.time() - z; q('sendkey ret', 'sleep2'); ok('start --warte 5: Client gibt auf, nach dem Programm wieder erreichbar', c == 3 and z < 15 and cli('bereit', '40')[0] == 0, f'{z:.0f} s')
    # RD-Menue, waehrend ein Programm vorn ist
    cli('start', 'C:\\RD2\\RDEDIT.EXE'); hat('Editor'); time.sleep(1); cli('taste', 'alt+leer', 'u'); a = hat('Uhr'); cli('taskende', nummer('Uhr')) if a else 0
    ok('RD-Menue ueber einem aktiven Programm nimmt Tasten an (InputSend)', a)
    cli('start', 'C:\\RD2\\RDEDIT.EXE') if 'Editor' not in tasks() else 0; time.sleep(1); b1 = bild('m1'); q('sendkey alt-spc', 'sleep1'); b2 = bild('m2'); q('sendkey esc', 'sleep1'); b3 = bild('m3'); q('sendkey alt-spc', 'sleep1', 'sendkey u', 'sleep2'); a = hat('Uhr'); cli('taskende', nummer('Uhr')) if a else 0
    o = lambda b: aus(b, 0, 20, 100, 200); ok('  ebenso von der Tastatur, Esc schliesst es', a and o(b1) != o(b2) and o(b1) == o(b3)); cli('taskende', nummer('Editor'))
    # Einstellungen offen: Pruefen laeuft weiter, nicht nur im Sekundentakt
    open(D + '/g', 'wb').write(os.urandom(700000)); cli('senden', D + '/g', 'C:\\FT\\G.BIN'); cli('klick', '250', '300'); cli('taste', 'alt+tab', 'alt+f', 'e'); time.sleep(1); bild('einst'); a = info().get('fenster'); z = time.time(); c = cli('pruefen', 'C:\\FT\\G.BIN')[0]; z = time.time() - z; cli('taste', 'esc')
    ok('Pruefen bei offenem Einstelldialog ohne Bremse', c == 0 and z < 15, f'{z:.1f} s, Fenster {a}')
    # Alt+F4
    cli('klick', '250', '300'); cli('taste', 'alt+tab', 'alt+f4'); time.sleep(1); bild('ende'); a = lebt(); cli('taste', 'enter'); time.sleep(1); ok('Alt+F4 auf der Fernsteuerung: Rueckfrage, Eingabe heisst Nein', a and lebt() and 'Fernsteuerung' in tasks())
    try: cli('taste', 'alt+f4', 'tab', 'enter', zeit='8')
    except Exception: pass
    time.sleep(3); bild('ende2'); ok('  ausdruecklich Ja beendet sie', cli('info', zeit='8')[0] == 3 and lebt() is False); sys.exit(fehler)
ok('Tasks', 'Shell' in tasks() and 'Fernsteuerung' in tasks())
# --- Dateien
gross = os.urandom(1300000 + 777) if FALL != 'xt' else os.urandom(300001); open(D + '/gross', 'wb').write(gross)
c, t = cli('senden', D + '/gross', 'C:\\FT\\GROSS.BIN'); ok(f'Datei schreiben, {len(gross)} Bytes', c == 0, t)
c, t = cli('pruefen', 'C:\\FT\\GROSS.BIN'); ok('CRC-32 auf dem Rechner gleich', f'{len(gross)} Bytes, CRC {zlib.crc32(gross):08X}' in t, t)
c, t = cli('holen', 'C:\\FT\\GROSS.BIN', D + '/zurueck'); ok('Datei holen, bytegleich', c == 0 and open(D + '/zurueck', 'rb').read() == gross, t)
for n in (0, 1, 1023, 1024, 1025, 7168, 7169, 8192, 8193):
    open(D + '/k', 'wb').write(gross[:n]); a = cli('senden', D + '/k', 'C:\\FT\\K.BIN')[0]; b = cli('holen', 'C:\\FT\\K.BIN', D + '/k2')[0]
    if a or b or open(D + '/k2', 'rb').read() != gross[:n]: ok(f'Datei mit {n} Bytes', False)
ok('Groessen 0 bis 8193 an den Puffergrenzen, vorhandene Datei ersetzt', open(D + '/k2', 'rb').read() == gross[:8193])
ok('umbenennen', cli('umbenennen', 'C:\\FT\\K.BIN', 'C:\\FT\\L.BIN')[0] == 0); ok('loeschen', cli('loeschen', 'C:\\FT\\L.BIN')[0] == 0)
ok('Ordner anlegen und entfernen', cli('ordner', 'C:\\FT\\NEU')[0] == 0 and '<ORDNER> --- NEU' in cli('liste', 'C:\\FT')[1] and cli('ordnerweg', 'C:\\FT\\NEU')[0] == 0)
c, t = cli('liste', 'C:\\FT'); ok('Verzeichnis', c == 0 and [z.split()[-1] for z in t.split('\n')] == ['.', '..', 'GROSS.BIN'], t.split('\n')[-1])
ok('fehlende Datei, fehlender Ordner: Rueckgabe 1', cli('holen', 'C:\\FT\\NIX', D + '/x')[0] == 1 and not os.path.exists(D + '/x') and cli('liste', 'C:\\NIX')[0] == 1)
# Abbruch mitten in der Uebertragung
def halb(ende):
    f = fern(); f.ruf(r.SENDEN, struct.pack('<II', len(gross), zlib.crc32(gross)) + r.pfad('C:\\FT\\GROSS.BIN'))
    for j in range(200): f.schicken(r.DATEN, b'x' * 1024, False)
    if ende == 'weg': f.s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0)); f.zu(); return 0
    if ende == 'abbruch': f.ruf(r.ABBRUCH); f.zu(); return 0
    try:
        if ende == 'crc':
            for j in range((len(gross) - 204800) // 1024): f.schicken(r.DATEN, b'x' * 1024, False)
            f.schicken(r.DATEN, b'x' * (len(gross) % 1024), False)
        f.ruf(r.FERTIG); return 0
    except r.FernFehler as e: return e.nr
    finally: f.zu()
for a, t in (('weg', 'Verbindung mitten in der Datei weg'), ('abbruch', 'Abbruch-Befehl'), ('kurz', 'zu wenig Daten'), ('crc', 'falsche Pruefsumme')):
    e = halb(a); time.sleep(1); warte(lambda: cli('info')[0] == 0, 20); l = cli('liste', 'C:\\FT')[1]
    ok(f'{t}: alte Datei bleibt, nichts Halbes', (e == 0x105 if a in ('kurz', 'crc') else e == 0) and len(l.split('\n')) == 3 and cli('pruefen', 'C:\\FT\\GROSS.BIN')[1].endswith(f'{zlib.crc32(gross):08X}'))
f = fern(); f.schicken(r.HOLEN, r.pfad('C:\\FT\\GROSS.BIN')); f.lesen(); f.schicken(r.ABBRUCH); n = 1024
while (x := f.lesen())[0] in (r.A_DATEN, r.A_ENDE): n += len(x[1])
ok('Holen abbrechen, Verbindung bleibt brauchbar', b'api=' in f.ruf(r.INFO) and n < len(gross), f'nach {n} Bytes')
# --- nur eine Verbindung
e = rest(); ok('zweite Verbindung abgewiesen, die erste bleibt', isinstance(e, r.FernFehler) and e.code == 3 and b'api=' in f.ruf(r.INFO)); f.zu()
# --- Tasten, Editor
open(D + '/t', 'wb').write(b'Anfang\r\n'); cli('senden', D + '/t', 'C:\\FT\\T.TXT'); c, t = cli('start', 'C:\\RD2\\RDEDIT.EXE', 'C:\\FT\\T.TXT'); ok('RD2-Programm starten', c == 0 and hat('Editor'), t)
time.sleep(1); s = 'Hällo Wörld, {a/b} "Test" @x: ÄÖÜß 0123456789 +-*/=?!'; c, t = cli('text', s + '\\n2. Zeile\\n'); cli('taste', 'strg+s'); time.sleep(1)
cli('holen', 'C:\\FT\\T.TXT', D + '/t2'); g = open(D + '/t2', 'rb').read().decode('cp437'); ok('Tasten kommen im Editor an, Strg+S speichert', g == s + '\r\n2. Zeile\r\nAnfang\r\n', repr(g[:70]))
cli('taste', 'x', 'alt+f4'); time.sleep(1); bild('frage'); da = 'Editor' in tasks(); cli('taste', 'tab', 'enter'); ok('Alt+F4: Rueckfrage, Taste im Meldungsfenster beantwortet sie', da and warte(lambda: 'Editor' not in tasks(), 8))
cli('holen', 'C:\\FT\\T.TXT', D + '/t2'); ok('  Antwort war Nein: Datei unveraendert', open(D + '/t2', 'rb').read().decode('cp437') == g)
cli('taste', 'alt+leer', 'u'); ok('Menue RD mit Alt+Leertaste und Kuerzel: Uhr', hat('Uhr'))
v = info().get('fenster'); cli('taste', 'alt+tab'); n = info().get('fenster'); ok('Alt+Tab wechselt das Fenster', v != n, f'{v} -> {n}'); cli('taskende', nummer('Uhr')); ok('Programm beenden', 'Uhr' not in tasks())
# --- Maus
cli('klick', '10', '6'); time.sleep(.5); bild('menue'); cli('klick', '30', '56'); ok('Mausklick im Menue oeffnet die Uhr', hat('Uhr')); cli('taskende', nummer('Uhr'))
i = info(); ok('Mauszeiger steht, wo er hin soll', (i['x'], i['y']) == ('30', '56'))
cli('doppelklick', '36', '115'); time.sleep(1); t = info()['fenster']; ok('Doppelklick oeffnet Laufwerk C:', 'C:' in t, t); cli('taste', 'alt+f4')
time.sleep(1); a = bild('zieh1'); cli('ziehen', '400', '367', '200', '167'); time.sleep(1); b = bild('zieh2'); cli('maus', '5', '470')
ok('Fenster mit der Maus gezogen', aus(a, 420, 362, 120, 12) == aus(b, 220, 162, 120, 12) and aus(a, 220, 162, 120, 12) != aus(b, 220, 162, 120, 12))
open(D + '/l', 'wb').write(b''.join(b'Zeile %d\r\n' % k for k in range(200))); cli('senden', D + '/l', 'C:\\FT\\L.TXT'); cli('start', 'C:\\RD2\\RDEDIT.EXE', 'C:\\FT\\L.TXT'); time.sleep(1.5)
a = bild('rad1'); cli('rad', '300', '220', '3'); time.sleep(1); b = bild('rad2'); cli('rad', '300', '220', '-3'); time.sleep(1); e = bild('rad3'); ok('Mausrad rollt hin und zurueck', aus(a, 40, 100, 200, 300) != aus(b, 40, 100, 200, 300) and aus(a, 40, 100, 200, 300) == aus(e, 40, 100, 200, 300)); cli('taskende', nummer('Editor'))
# --- DOS-Programm
open(D + '/x.bat', 'wb').write(b'@echo off\r\ncd > C:\\FT\\AUS.TXT\r\necho %1 %2 >> C:\\FT\\AUS.TXT\r\n'); cli('senden', D + '/x.bat', 'C:\\FT\\X.BAT'); c, t = cli('start', 'C:\\FT\\X.BAT', 'eins', 'zwei')
c2 = cli('holen', 'C:\\FT\\AUS.TXT', D + '/aus')[0]; ok('DOS-Programm im eigenen Ordner mit Parametern, Verbindung haelt', c == 0 and c2 == 0 and open(D + '/aus', 'rb').read().split() == [b'C:\\FT', b'eins', b'zwei'], t)
n = log().count('SHELL: bereit'); c, t = cli('start', '--voll', 'C:\\FT\\X.BAT', 'drei'); b = warte(lambda: log().count('SHELL: bereit') == n + 1, 60) and cli('bereit', '60')[0] == 0; cli('holen', 'C:\\FT\\AUS.TXT', D + '/aus'); ok('Startart Voll: RD2 endet, Programm allein, RD2 und Verbindung kommen wieder', c == 0 and b and b'drei' in open(D + '/aus', 'rb').read(), t)
ok('Taste halten und loslassen', cli('halten', 'up', '300')[0] == 0)
ok('Formatieren und Partitionieren abgelehnt', all('0x104' in cli('start', *x)[1] for x in (['C:\\RD2\\RDFORMAT.EXE', 'C:'], ['C:\\DOS\\FORMAT.COM', 'C:'], ['C:\\RD2\\RDFDISK.EXE'], ['C:\\COMMAND.COM', '/C', 'fdisk'])))
# --- Anmeldung, Faelschungen
f = fern(); f.sk = b'x' * 32
try: f.ruf(r.LOESCHEN, r.pfad('C:\\FT\\GROSS.BIN')); e = 0
except r.FernFehler as x: e = x.nr or x.code
f.zu(); ok('Befehl ohne gueltigen Sitzungsschluessel: abgelehnt und getrennt', e == 0x102 and 'GROSS.BIN' in cli('liste', 'C:\\FT')[1])
s = socket.create_connection(('127.0.0.1', PORT)); s.settimeout(30); s.recv(100); s.sendall(b'GET / HTTP/1.0\r\n\r\n' * 3); d = b''
try:
    while (x := s.recv(100)): d += x
except OSError: pass
s.close(); ok('Unsinn statt Rahmen: getrennt, RDFERN laeuft weiter', cli('info')[0] == 0)
s = socket.create_connection(('127.0.0.1', PORT)); s.settimeout(40); s.recv(100); z = time.time()
try: d = s.recv(100)
except OSError: d = b''
z = time.time() - z; s.close(); ok('Verbindung ohne Anmeldung endet nach 15 s', d == b'' and 10 < z < 25, f'{z:.0f} s')
c = [cli('info', kw='falsches Kennwort') for _ in range(3)]; ok('falsches Kennwort: Rueckgabe 4', all(x[0] == 4 for x in c), c[0][1])
c, t = cli('info'); ok('nach drei Fehlversuchen gesperrt, auch mit richtigem Kennwort (Rueckgabe 5)', c == 5, t)
# --- Neustarts (loesen auch die Sperre)
if FALL in ('isa', 'k32'):
    ok('Sperre endet nach einer Minute', warte(lambda: cli('info')[0] == 0, 75))
else: warte(lambda: cli('info')[0] == 0, 75)
# --- zweiter Start holt das laufende Fenster nach vorn; DOS-Programm nach einem 32-Bit-Programm (Pentium, 28.12.2026: "Speicher belegt", RD2 weg)
cli('start', 'C:\\RD2\\RDEDIT.EXE'); hat('Editor'); time.sleep(1); v = info().get('fenster', ''); cli('start', 'C:\\RD2\\RDFERN.EXE'); time.sleep(1); n = info().get('fenster', ''); ok('zweiter Start: laufendes Fenster nach vorn, keine zweite Fernsteuerung', 'Fernsteuerung' not in v and n == 'Fernsteuerung' and tasks().count('Fernsteuerung') == 1, f'{v} -> {n}')
if FALL == 'isa':
    cli('start', 'C:\\RD2\\FEN32.EXE'); d = warte(lambda: 'RD32: DPMI angemeldet' in log() and ('DOS-Block des Hosts' in log() or i.get('kern', '').startswith('RDKERN')), 20); time.sleep(2); s = log().count('SHELL: bereit')
    c, t = cli('start', 'C:\\FT\\X.BAT', 'nach32'); ok('DOS-Programm nach einem 32-Bit-Programm: RD2 kommt zurueck', d and c == 0 and cli('bereit', '20')[0] == 0 and log().count('SHELL: bereit') == s, t)
n = log().count('SHELL: bereit'); c = cli('neustart-rd2')[0]; ok('RD2 neu starten', c == 0 and warte(lambda: log().count('SHELL: bereit') == n + 1, 60)); c, t = cli('bereit', '60'); ok('  danach wieder verbunden', c == 0)
n = log().count('SHELL: bereit'); c = cli('neustart-rechner')[0]; ok('Rechner neu starten', c == 0 and warte(lambda: 'RDENDE: Neustart' in log() and log().count('SHELL: bereit') == n + 1, 90)); c, t = cli('bereit', '60'); ok('  danach wieder verbunden, Datei noch da', c == 0 and cli('pruefen', 'C:\\FT\\GROSS.BIN')[1].endswith(f'{zlib.crc32(gross):08X}'))
p = subprocess.run([sys.executable, W + '/tools/rdfern.py', '-r', f'127.0.0.1:{PORT}', 'folge'], env={**os.environ, 'RDFERN_KENNWORT': KW}, input=b'info\nliste C:\\FT\nwarte 2\nnichts\ngibtsnicht\n', capture_output=True, timeout=60)
ok('folge: mehrere Befehle in einer Verbindung', p.stdout.count(b'\nok') + p.stdout.startswith(b'ok') == 3 and b'FEHLER Befehl gibtsnicht' in p.stdout and p.returncode == 1)
c = cli('beenden')[0]; ok('RD2 beenden, Speicher vollstaendig zurueck', c == 0 and warte(lambda: 'RD2: Speicher vollstaendig zurueck' in log().split('RDENDE: Neustart')[-1], 30))
sys.exit(fehler)
