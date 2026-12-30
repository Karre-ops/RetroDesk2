#!/usr/bin/env python3
"""Lader RDLADER.SYS (docs/KERN32.md, Abschnitt Lader) in QEMU: Dateisysteme, grosse, kaputte und fehlende Kerne, Startauswahl.
Aufruf ueber test/lader.sh [FALL ...]; "sicher" und "meldung" nehmen alle Faelle zum Startvermerk der Treiber. Abbilder in obj/lader."""
import fcntl, os, re, shutil, socket, struct, subprocess, sys, time, zlib
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SPERRE = open('obj/lader.lock', 'w'); fcntl.flock(SPERRE, fcntl.LOCK_EX)   # ein zweiter Lauf im selben Ordner wartet
O = 'obj/lader'; shutil.rmtree(O, True); os.makedirs(O)
run = lambda *a: subprocess.run(a, check=True, stdout=subprocess.DEVNULL)
lade = lambda p: open(p, 'rb').read()
neu = lade('out/RDKERN.SYS'); lader = lade('out/RDLADER.SYS')
quelle = subprocess.run(['bash', 'tools/bootimg.sh'], capture_output=True, text=True, check=True).stdout.strip()
def aus(name, ziel):
    run('mcopy', '-n', '-o', '-i', quelle, '::/' + name, ziel); return lade(ziel)
fd = lade('src/disk/fdkern/F32/KERNEL.SYS'); com = aus('FREEDOS/BIN/COMMAND.COM', O + '/c'); apm = aus('FREEDOS/BIN/FDAPM.COM', O + '/a')
def gross(kb):
    shutil.copy('out/RDKERN.SYS', O + '/g'); run('python3', 'tools/kernkopf.py', O + '/g', str(kb)); return lade(O + '/g')
def kaputt(d, wo=None):
    d = bytearray(d); d[len(d) // 2 if wo is None else wo] ^= 0x10; return bytes(d)
def direkt():
    """Kern, der noch ohne Lader als KERNEL.SYS startet (bis 128 KB, das schafft der Startsektor): der letzte vor A4a, einmal aus dem Repository gebaut"""
    p = 'obj/alterkern/out/RDKERN.SYS'
    if not os.path.exists(p):
        os.makedirs('obj/alterkern', exist_ok=True); a = subprocess.run(['git', 'archive', 'ff1fe34', 'src', 'sdk', 'tools'], capture_output=True, check=True).stdout
        subprocess.run(['tar', '-x', '-C', 'obj/alterkern'], input=a, check=True); subprocess.run(['bash', 'tools/mkk32.sh'], cwd='obj/alterkern', check=True, stdout=subprocess.DEVNULL)
    d = lade(p); assert len(d) <= 128 << 10; return d
frueher = direkt(); alt = frueher[:28] + b'ALT!' + frueher[32:]   # Kern aus der Zeit vor dem Lader: ohne Kopf
ohne_lba = lader.replace(b'\xB8\x00\x41', b'\xB8\x00\x4F')  # mov ax, 4100h: gibt es dann nicht
if ohne_lba == lader: ohne_lba = lader.replace(b'\x68\x00\x41', b'\x68\x00\x4F')
assert ohne_lba != lader

def bild(name, dateien, art='fd', luecken=None, cl=None, ab=63, mb=40, voll=0, bs='32lba'):
    """art: fd, 16, 32. dateien: {Name: Inhalt}. luecken: Name im Verzeichnis, dessen Datei zerlege() verteilt"""
    p = '%s/%s.img' % (O, name); nur = p + '.p'
    sek = 2880 if art == 'fd' else mb * 2048
    with open(nur, 'wb') as f: f.truncate(sek * 512)
    if art == 'fd': run('mformat', '-f', '1440', '-i', nur, '::')
    else: run('mkfs.fat', '-F', art, '-h', str(ab), '-g', '16/63', '-s', str(cl or (4 if art == '16' else 1)), nur)
    with open(nur, 'r+b') as f:
        b = bytearray(f.read(512)); von = 0x5A if art == '32' else 0x3E
        q = lade(quelle)[:512] if art == 'fd' else lade('obj/sys/fat%s.bin' % {'16': '16com', '32': bs}[art])[:512]
        b[0:3] = q[0:3]; b[von:512] = q[von:512]; f.seek(0); f.write(b)
        if art == '32': f.seek(6 * 512); f.write(b)
    conf = b'SHELL=\\COMMAND.COM \\ /E:512 /P\r\nRDKERN=COM1\r\n'
    alles = {'KERNEL.SYS': lader, 'COMMAND.COM': com, 'FDAPM.COM': apm, 'CONFIG.SYS': conf, 'AUTOEXEC.BAT': b'@ECHO OFF\r\nECHO LAEUFT>COM1\r\n\\FDAPM.COM POWEROFF\r\n'}
    alles.update(dateien)
    for o in sorted({'/'.join(n.split('/')[:i]) for n in alles for i in range(1, n.count('/') + 1)}): run('mmd', '-i', nur, '::/' + o)
    for n, d in alles.items():
        if d is None: continue
        open(nur + 'x', 'wb').write(d)
        run('mcopy', '-o', '-i', nur, nur + 'x', '::/' + n)
    if voll:                                                # bis auf VOLL KB fuellen
        r = subprocess.run(['mdir', '-i', nur, '::/'], capture_output=True, text=True).stdout; n = int(''.join(re.search(r'([\d ]+) bytes free', r)[1].split()))
        open(nur + 'x', 'wb').truncate(n - voll * 1024); run('mcopy', '-i', nur, nur + 'x', '::/VOLL.BIN')
    os.remove(nur + 'x')
    if luecken: zerlege(nur, luecken)
    if art == 'fd': os.replace(nur, p); return p
    with open(p, 'wb') as f:
        m = bytearray(512); q = lade('obj/bootnorm.bin'); m[:min(446, len(q))] = q[:446]
        m[446:462] = bytes([0x80, 254, 255, 255, 6 if art == '16' else 12, 254, 255, 255]) + struct.pack('<II', ab, sek)
        if ab == 63: m[447:450] = bytes([1, 1, 0])
        m[510:512] = b'\x55\xaa'; f.write(m); f.truncate((ab + sek + 2048) * 512); f.seek(ab * 512); f.write(lade(nur))
    os.remove(nur); return p

def fatinfo(d):
    spc, res, nf, wz, spf = d[13], *struct.unpack_from('<H', d, 14), d[16], *struct.unpack_from('<H', d, 17), *struct.unpack_from('<H', d, 22)
    if not spf: spf, = struct.unpack_from('<I', d, 36)
    return spc, res, nf, wz, spf, res + nf * spf + (wz + 15) // 16
def zerlege(p, name):
    """Cluster einer Datei rueckwaerts ueber das Ende der belegten verteilen (nur FAT16/32): jeder Cluster einzeln, Kette laeuft abwaerts"""
    d = bytearray(lade(p)); spc, res, nf, wz, spf, da = fatinfo(d); b = 2 if wz else 4; f = res * 512
    get = lambda c: int.from_bytes(d[f + c * b:f + c * b + b], 'little') & 0x0FFFFFFF
    def put(c, w):
        for i in range(nf): d[f + i * spf * 512 + c * b:f + i * spf * 512 + c * b + b] = (w & (1 << 8 * b) - 1).to_bytes(b, 'little')
    wurz = (res + nf * spf) * 512 if wz else (da + (struct.unpack_from('<I', d, 44)[0] - 2) * spc) * 512
    e = d.index(name.encode(), wurz); c = struct.unpack_from('<H', d, e + 26)[0] | (0 if wz else struct.unpack_from('<H', d, e + 20)[0] << 16)
    kette = []
    ende = 0xFFF8 if b == 2 else 0x0FFFFFF8
    while c < ende: kette.append(c); c = get(c)
    frei = [c for c in range(2, spf * 512 // b - 4) if not get(c)][:2 * len(kette)][::2][::-1]
    ort = lambda c: (da + (c - 2) * spc) * 512
    for a, z in zip(kette, frei): d[ort(z):ort(z) + spc * 512] = d[ort(a):ort(a) + spc * 512]; d[ort(a):ort(a) + spc * 512] = bytes(spc * 512)
    for a in kette: put(a, 0)
    for i, z in enumerate(frei): put(z, frei[i + 1] if i + 1 < len(frei) else 0x0FFFFFFF)
    struct.pack_into('<H', d, e + 26, frei[0] & 0xFFFF)
    if not wz: struct.pack_into('<H', d, e + 20, frei[0] >> 16)
    open(p, 'wb').write(d)

def lies(s):
    b = s.recv(65536)
    if not b: raise OSError('QEMU ist zu Ende')
    return b
def mon(SOCK, cmd):
    s = socket.socket(socket.AF_UNIX); s.settimeout(5); s.connect(SOCK); b = b''
    while not b.endswith(b'(qemu) '): b += lies(s)
    s.send((cmd + '\n').encode()); b = b''
    while not b.rstrip().endswith(b'(qemu)') or b.count(b'\n') < 1: b += lies(s)
    s.close(); return b.decode('latin-1')
def schirm(SOCK):
    w = [int(t, 16) for t in re.findall(r'0x([0-9a-f]{4})\b', mon(SOCK, 'xp /2000hx 0xb8000'))]
    return ' '.join(bytes(x & 255 for x in w).decode('cp437').split())
def lauf(p, tasten=(), ram=16, warte=30, defekt=(), log=None, geraet='index=0', dazu=()):
    """tasten: [(Text auf dem Schirm, Taste)]. Rueckgabe: (COM1, alle Schirminhalte, Sekunden)"""
    ser = p[:-4] + '.txt'; SOCK = '/tmp/ql%d_%s.sock' % (os.getpid(), os.path.basename(p)[:-4])
    for x in (ser, SOCK):
        if os.path.exists(x): os.remove(x)
    fdq = os.path.getsize(p) == 1474560
    dr = 'file=%s,format=raw,cache=unsafe,' % p
    if defekt:
        open(p + '.bd', 'w').write(''.join('[inject-error]\nevent = "read_aio"\nerrno = "5"\nsector = "%d"\n' % s for s in defekt))
        dr = 'driver=raw,file.driver=blkdebug,file.config=%s.bd,file.image.driver=file,file.image.filename=%s,rerror=report,' % (p, p)
    q = subprocess.Popen(['timeout', str(warte + 20), os.environ.get('QEMU', '/usr/bin/qemu-system-i386'), '-m', str(ram), '-display', 'none', '-no-reboot', '-serial', 'file:' + ser, '-monitor', 'unix:%s,server,nowait' % SOCK,
        *(['-blockdev', 'driver=file,filename=%s,node-name=f' % p, '-blockdev', 'driver=file,filename=%s,node-name=l' % log, '-blockdev', 'driver=blklogwrites,node-name=d,file=f,log=l,log-sector-size=512', '-device', 'ide-hd,drive=d,bus=ide.0'] if log else []),
        *([] if log else ['-drive', dr + ('if=floppy,index=0' if fdq else 'if=ide,' + geraet)]), '-boot', 'a' if fdq else 'c', *dazu], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    t = time.time(); sch = []; tasten = list(tasten); letzt = ''
    while q.poll() is None and time.time() - t < warte:
        time.sleep(0.15)
        try: s = schirm(SOCK)
        except (OSError, ValueError): continue
        if s != letzt: sch.append(s); letzt = s
        if tasten and tasten[0][0] in s: mon(SOCK, 'sendkey ' + tasten.pop(0)[1])
        if 'Bitte von einer Startdiskette' in s or 'Startlaufwerk läßt' in s: break
        if os.path.exists(ser) and L.encode() in lade(ser): break   # AUTOEXEC.BAT laeuft: Ergebnis steht fest
    d = time.time() - t
    if q.poll() is None:
        try: mon(SOCK, 'quit')
        except OSError: pass
    q.wait(); f = q.stderr.read().decode()
    if f.strip(): print(f.strip()[:300])
    return lade(ser).decode('cp437') if os.path.exists(ser) else '', '\n'.join(sch), d

F8 = ('F8 = Startauswahl', 'f8')
auftrag = []
def fall(*a, **k):
    if not wahl or a[0] in wahl: auftrag.append((a, k))
def pruefe(name, dateien, com1=(), schirmt=(), nicht=(), **k):
    b = {x: k.pop(x) for x in ('art', 'luecken', 'cl', 'ab', 'mb', 'voll', 'bs') if x in k}; df = k.pop('sektoren', None); bed = k.pop('bedarf', 0); nach = k.pop('nach', None); vorher = k.pop('vorher', 0)
    p = bild(name, dateien, **b)
    if df: k['defekt'] = df(p)
    if vorher: lauf(p, warte=vorher)                        # erster Start: der Kern haengt
    c, s, d = lauf(p, **k); weg = [x for x in com1 if x not in c] + [x for x in schirmt if x not in s]
    da = [x for x in nicht if x in c or x in s]
    zus = ''
    if bed:
        m = re.search(r'(\d+) KB oben', c), re.search(r'XMS (\d+) KB', c); n = int(m[0][1]) - int(m[1][1]) if all(m) else 9999
        zus = ', Kern belegt %d KB' % n; weg += ['Bedarf %d statt hoechstens %d KB' % (n, bed)] * (n > bed)
    if nach: weg += nach(p)
    if name not in wahl: os.remove(p)
    if weg or da: print('FEHLER %s: fehlt %s, zuviel %s (%.1f s)\n  COM1: %r\n  Schirm: %s' % (name, weg, da, d, c[-400:], s[-900:]), flush=True)
    else: print('ok     %s (%.1f s%s)' % (name, d, zus), flush=True)
    return not (weg or da)
def datsek(p, name, wo):                                    # Sektor des Datentraegers im Inhalt einer Datei
    d = lade(p); ab = struct.unpack_from('<I', d, 454)[0] * 512 if len(d) != 1474560 else 0
    i = d.index(name, ab); return (i + wo) // 512
wahl = sys.argv[1:]
S = 'K32: Lader: RDKERN.SYS'; A = 'K32: Lader: RDKERN.ALT'; R = ', ein anderer Kern ging nicht'; L = 'LAEUFT'; ST = 'F8 = Startauswahl'
ohne = 'K32: RD2-Kern'
g300 = gross(300)
fall('diskette', {'RDKERN.SYS': neu}, [S, L], nicht=[ST, R])
fall('diskette-gross', {'RDKERN.SYS': g300}, [S, L])
fall('fat16', {'RDKERN.SYS': g300}, [S, L], art='16')
fall('fat16-chs', {'KERNEL.SYS': ohne_lba, 'RDKERN.SYS': g300}, [S, L], art='16')
fall('fat16-stuecke', {'RDKERN.SYS': g300}, [S, L], art='16', luecken='RDKERN  SYS')
fall('fat32', {'RDKERN.SYS': g300}, [S, L], art='32')
fall('fat32-chs-startsektor', {'RDKERN.SYS': g300}, [S, L], art='32', bs='32chs')
fall('fat32-stuecke', {'RDKERN.SYS': g300}, [S, L], art='32', luecken='RDKERN  SYS')
fall('fat32-hinten', {'RDKERN.SYS': g300}, [S, L], art='32', ab=20000000)          # Partition hinter 8 GB: nur ueber LBA
fall('fat16-32k', {'RDKERN.SYS': g300}, [S, L], art='16', cl=64, mb=160)
fall('4mb-768k', {'RDKERN.SYS': gross(768)}, [S, L], art='16', ram=4)
fall('4mb', {'RDKERN.SYS': neu}, [S, L], art='16', ram=4, bedarf=840)   # KB ueber 1 MB, die der Kern auf 4 MB fuer sich braucht (samt HMA)
fall('3mb', {'RDKERN.SYS': neu}, [S, L], art='16', ram='3200K')   # SeaBIOS behaelt 128 KB
fall('mit-alt', {'RDKERN.SYS': neu, 'RDKERN.ALT': g300}, [S, L], [ST], [R], art='16')
fall('f8-alt', {'RDKERN.SYS': neu, 'RDKERN.ALT': g300, 'FDKERN.SYS': fd}, [A, L], ['Welcher Kern', 'RD2-Kern vom', '300 KB', 'FreeDOS'], [R], art='16', tasten=[F8, ('Ziffer', '2')])
fall('f8-eingabe', {'RDKERN.SYS': neu, 'RDKERN.ALT': g300}, [S, L], ['Welcher Kern'], [R], art='16', tasten=[F8, ('Ziffer', 'ret')])
fall('f8-freedos', {'RDKERN.SYS': neu, 'FDKERN.SYS': fd}, [L], ['Welcher Kern'], [ohne], art='32', tasten=[F8, ('Ziffer', '3')])
fall('f8-freedos-fd', {'RDKERN.SYS': neu, 'FDKERN.SYS': fd}, [L], ['Welcher Kern'], [ohne], tasten=[F8, ('Ziffer', '3')])
fall('alter-kern', {'RDKERN.SYS': kaputt(neu), 'RDKERN.ALT': alt}, [ohne, L], ['RDKERN.SYS ist beschädigt', 'Es startet RDKERN.ALT'], art='16')
fall('alter-kern-fd', {'RDKERN.SYS': alt}, [ohne, L])
fall('kaputt', {'RDKERN.SYS': kaputt(g300), 'RDKERN.ALT': neu}, [A + R, L], ['RDKERN.SYS ist beschädigt (Prüfsumme)'], art='16')
fall('kaputt-ende', {'RDKERN.SYS': kaputt(g300, len(g300) - 1), 'RDKERN.ALT': neu}, [A + R, L], art='32')
fall('kaputt-kopf', {'RDKERN.SYS': neu[:36] + b'\xff' * 4 + neu[40:], 'RDKERN.ALT': neu}, [A + R, L], ['RDKERN.SYS ist beschädigt'], art='16')
fall('gekuerzt', {'RDKERN.SYS': g300[:200000], 'RDKERN.ALT': neu}, [A + R, L], ['RDKERN.SYS ist beschädigt'], art='16')
fall('leer', {'RDKERN.SYS': b'', 'RDKERN.ALT': neu}, [A + R, L], ['RDKERN.SYS ist leer'], art='16')
fall('fremd', {'RDKERN.SYS': fd, 'RDKERN.ALT': neu}, [A + R, L], ['ist kein RD2-Kern'], art='16')
fall('fehlt', {'RDKERN.ALT': neu}, [A + R, L], ['RDKERN.SYS fehlt'], art='16')
fall('f8-alt-kaputt', {'RDKERN.SYS': neu, 'RDKERN.ALT': kaputt(neu)}, [S + R, L], ['RDKERN.ALT ist beschädigt'], art='16', tasten=[F8, ('Ziffer', '2')])
fall('beide-kaputt', {'RDKERN.SYS': kaputt(neu), 'RDKERN.ALT': kaputt(neu), 'FDKERN.SYS': fd}, [L], ['Es startet FDKERN.SYS'], [ohne], art='16')
fall('keiner', {}, (), ['Kein startfähiger Kern'], [L], art='16')
fall('alle-kaputt', {'RDKERN.SYS': kaputt(neu), 'RDKERN.ALT': b''}, (), ['Kein startfähiger Kern'], [L], art='32')
fall('2mb', {'RDKERN.SYS': neu, 'FDKERN.SYS': fd}, [L], ['braucht mindestens 3 MB'], [ohne], art='16', ram=2)
fall('lesefehler-kern', {'RDKERN.SYS': g300, 'RDKERN.ALT': neu}, [A + R, L], ['RDKERN.SYS läßt sich nicht lesen'], art='16', sektoren=lambda p: [datsek(p, g300[150000:150064], 0)])
def fatsek(p):                                              # erster FAT-Sektor, den nur der Lader fuer RDKERN.SYS braucht
    d = lade(p); ab = struct.unpack_from('<I', d, 454)[0]; v = d[ab * 512:]; spc, res, nf, wz, spf, da = fatinfo(v)
    e = v.index(b'RDKERN  SYS', da * 512); c = struct.unpack_from('<H', v, e + 26)[0]; return [ab + res + (c + 300) * 4 // 512]
fall('lesefehler-fat', {'FUELL.BIN': bytes(3000000), 'RDKERN.SYS': g300}, [S, L], nicht=[R], art='32', sektoren=fatsek)
# Neuer Kern auf Probe: RDKERN.TST
TST = lambda n: b'RD2PROBE' + n + bytes(503)
def tst(n):
    def f(p):
        q = p if os.path.getsize(p) == 1474560 else p + '@@32256'; r = subprocess.run(['mtype', '-i', q, '::/RDKERN.TST'], capture_output=True); ist = None if r.returncode else r.stdout[:9]
        return [] if ist == (n and b'RD2PROBE' + n) else ['RDKERN.TST: %r statt %r' % (ist, n)]
    return f
HING = 'RDKERN.SYS kam beim letzten Start nicht bis zum Ende'
def haengend():                                             # heiler Kern, der gleich nach dem Sprung stehen bleibt
    d = bytearray(neu); o = struct.unpack_from('<I', d, 32)[0]; d[o:o + 2] = b'\xEB\xFE'; open(O + '/h', 'wb').write(d); run('python3', 'tools/kernkopf.py', O + '/h'); return lade(O + '/h')
# WART.COM: 12 s lang DOS nach der Uhrzeit fragen, wie es die Oberflaeche tut
WART = bytes.fromhex('31c08ed8 8b1e6c04 81c3dc00 b42ccd21 a16c04 29d8 78f5 c3'.replace(' ', ''))
for a, k in ('16', {}), ('32', {}), ('fd', {}):
    z = {} if a == 'fd' else {'RDKERN.ALT': neu}
    fall('probe-start-' + a, {'RDKERN.SYS': neu, 'FDKERN.SYS': fd, 'RDKERN.TST': TST(b'1')}, [S, L], nicht=[R, HING], nach=tst(b'2'), art=a)
    fall('probe-gut-' + a, {'RDKERN.SYS': neu, **z, 'RDKERN.TST': TST(b'1'), 'WART.COM': WART, 'AUTOEXEC.BAT': b'@ECHO OFF\r\nWART\r\nECHO LAEUFT>COM1\r\n'}, [S, 'neuer Kern bestaetigt\r\n', L], nicht=[R, HING], nach=tst(None), art=a)
fall('probe-haengt', {'RDKERN.SYS': haengend(), 'RDKERN.ALT': neu, 'RDKERN.TST': TST(b'1')}, [A + R, L], [HING, 'Es startet RDKERN.ALT'], art='16', vorher=8, nach=tst(b'2'))
fall('probe-haengt-dos', {'RDKERN.SYS': haengend(), 'FDKERN.SYS': fd, 'RDKERN.TST': TST(b'1')}, [L], [HING, 'Es startet FDKERN.SYS'], [ohne], art='32', vorher=8)
fall('probe-f8', {'RDKERN.SYS': neu, 'RDKERN.ALT': neu, 'RDKERN.TST': TST(b'2')}, [S, L], ['Welcher Kern'], [R, HING], art='16', tasten=[F8, ('Ziffer', '1')])
fall('probe-alt-kaputt', {'RDKERN.SYS': neu, 'RDKERN.ALT': kaputt(neu), 'RDKERN.TST': TST(b'2')}, [S + R, L], [HING], art='16')
fall('probe-einziger', {'RDKERN.SYS': neu, 'RDKERN.TST': TST(b'2')}, [S, L], nicht=[HING, R], art='16')
fall('probe-fremd', {'RDKERN.SYS': neu, 'RDKERN.ALT': neu, 'RDKERN.TST': b'x' * 512}, [S, L], nicht=[HING, R], art='16', nach=lambda p: [] if b'x' * 512 in lade(p) else ['RDKERN.TST geaendert'])
# KERNNEU.EXE: aufspielen, wiederholen, zurueck. Der Lauf endet mit LAEUFT, danach zaehlen die Dateien auf dem Datentraeger
KN = lade('out/KERNNEU.EXE'); EIN = b'@ECHO OFF\r\n%s\r\nECHO LAEUFT>COM1\r\n\\FDAPM.COM POWEROFF\r\n'
def liegt(**soll):
    def f(p):
        q = p if os.path.getsize(p) == 1474560 else p + '@@32256'; aus = []
        for n, d in soll.items():
            n = n.replace('_', '.'); r = subprocess.run(['mtype', '-i', q, '::/' + n], capture_output=True); ist = None if r.returncode else r.stdout
            if ist != d: aus.append('%s: %s statt %s' % (n, 'fehlt' if ist is None else '%d Bytes' % len(ist), 'nichts' if d is None else '%d Bytes' % len(d)))
        return aus + [x for x in ('RDKERN.NEU', 'RDLADER.NEU', 'RDKERN.TMP') if not subprocess.run(['mtype', '-i', q, '::/' + x], capture_output=True).returncode]
    return f
def kn(name, dateien, befehl, soll, com1=(), **k):
    fall(name, {'KERNNEU.EXE': KN, 'AUTOEXEC.BAT': EIN % befehl, **dateien}, com1=[L, *com1], nach=liegt(**soll), art='16', mb=20, **k)
ALTN = gross(160)                                           # neuer Kern, passt samt Rest auf jede Platte
QN = {'NEU/RDKERN.SYS': g300, 'NEU/RDLADER.SYS': lader}
AN = b'\\KERNNEU \\NEU C:'
kn('neu-von-dos', {**QN, 'KERNEL.SYS': fd}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=None, FDKERN_SYS=fd), schirmt=['Fertig'])
kn('neu-von-kern', {**QN, 'KERNEL.SYS': frueher}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=frueher, FDKERN_SYS=None))
kn('neu-von-lader', {**QN, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'FDKERN.SYS': fd}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=neu, FDKERN_SYS=fd))
kn('neu-zweimal', {**QN, 'RDKERN.SYS': neu}, AN + b'\r\n' + AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=neu))
kn('neu-kaputt-da', {**QN, 'RDKERN.SYS': kaputt(neu), 'RDKERN.ALT': ALTN}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=ALTN))
kn('neu-quelle-kaputt', {'NEU/RDKERN.SYS': kaputt(g300), 'NEU/RDLADER.SYS': lader, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=neu, RDKERN_ALT=ALTN), schirmt=['RDKERN.SYS fehlt oder ist beschädigt'])
kn('neu-voll', {'NEU/RDKERN.SYS': g300, 'NEU/RDLADER.SYS': lader, 'KERNEL.SYS': fd, 'VOLL.BIN': None}, AN, dict(KERNEL_SYS=fd, RDKERN_SYS=None, FDKERN_SYS=None), schirmt=['läßt sich nicht auf C: schreiben'], voll=100)
kn('zurueck', {'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN}, b'\\KERNNEU /ZURUECK C:', dict(KERNEL_SYS=lader, RDKERN_SYS=ALTN, RDKERN_ALT=neu))
kn('zurueck-kaputt', {'RDKERN.SYS': neu, 'RDKERN.ALT': kaputt(neu)}, b'\\KERNNEU /ZURUECK C:', dict(KERNEL_SYS=lader, RDKERN_SYS=neu, RDKERN_ALT=kaputt(neu)), schirmt=['kein brauchbarer voriger Kern'])
kn('neu-lader-kurz', {'NEU/RDKERN.SYS': g300, 'NEU/RDLADER.SYS': lader[:3000], 'KERNEL.SYS': fd}, AN, dict(KERNEL_SYS=fd, RDKERN_SYS=None, FDKERN_SYS=None), schirmt=['RDLADER.SYS fehlt oder ist beschädigt'])
kn('neu-lader-kaputt', {'NEU/RDKERN.SYS': g300, 'NEU/RDLADER.SYS': kaputt(lader), 'KERNEL.SYS': fd}, AN, dict(KERNEL_SYS=fd, RDKERN_SYS=None, FDKERN_SYS=None), schirmt=['RDLADER.SYS fehlt oder ist beschädigt'])
# RDKERN.SYS haengt, RDKERN.ALT laeuft (F8): der laufende bleibt der vorige
kn('neu-alt-laeuft', {**QN, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=ALTN), schirmt=['RDKERN.ALT bleibt der vorige Kern'], tasten=[F8, ('Ziffer', '2')])
for t, a in ('n', ALTN), ('j', neu):                        # unter FreeDOS fragt KERNNEU
    kn('neu-dos-' + t, {**QN, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'FDKERN.SYS': fd}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=a, FDKERN_SYS=fd), tasten=[F8, ('Ziffer', '3'), ('funktioniert', t)])
kn('neu-ohne-lader', {**QN, 'KERNEL.SYS': frueher, 'RDKERN.SYS': ALTN}, AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, RDKERN_ALT=frueher))
kn('zurueck-rest1', {'RDKERN.SYS': None, 'RDKERN.TMP': ALTN, 'RDKERN.ALT': neu}, b'\\KERNNEU /ZURUECK C:', dict(KERNEL_SYS=lader, RDKERN_SYS=neu, RDKERN_ALT=ALTN))
kn('zurueck-rest2', {'RDKERN.SYS': neu, 'RDKERN.TMP': ALTN}, b'\\KERNNEU /ZURUECK C:', dict(KERNEL_SYS=lader, RDKERN_SYS=neu, RDKERN_ALT=ALTN))   # war schon getauscht: nicht noch einmal
# Strg+C waehrend des Kopierens wirkt nicht: STRGC.COM legt es vorher in den Tastaturpuffer
STRGC = bytes.fromhex('b405b9032ecd16c3')
for t, k in ('dos', fd), ('kern', frueher):
    kn('neu-strgc-' + t, {**QN, 'KERNEL.SYS': k, 'STRGC.COM': STRGC}, b'BREAK OFF\r\n\\STRGC\r\n' + AN, dict(KERNEL_SYS=lader, RDKERN_SYS=g300, **({'FDKERN_SYS': fd} if k is fd else {'RDKERN_ALT': frueher})), schirmt=['Fertig'])
# Treiber: der neue kommt an jede Stelle, an der es ihn gibt, der bisherige bleibt fuer den vorigen Kern
ATA = lade('out/ATA.K32'); ATB, ATC = ATA.replace(b'ATA-Platte', b'ATA-PLATTB'), ATA.replace(b'ATA-Platte', b'ATA-PLATTC'); assert ATB != ATA
CT = {'CONFIG.SYS': b'DEVICE=C:\\TRB\\ATA.K32\r\nSHELL=\\COMMAND.COM \\ /E:512 /P\r\nRDKERN=COM1\r\n'}
QT = {**QN, 'NEU/ATA.K32': ATA, 'NEU/NE2000.K32': lade('out/NE2000.K32'), **CT}
kn('treiber-neu', {**QT, 'RDKERN.SYS': neu, 'TRB/ATA.K32': ATB, 'RD2/ATA.K32': ATB}, AN, {'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB, 'RD2/ATA.K32': ATA, 'RD2/ATA.K3A': ATB, 'TRB/NE2000.K32': None, 'TRB/ATA.NEU': None, 'RDKERN.TST': TST(b'1')}, schirmt=['2 Treiber ersetzt'])
kn('treiber-gleich', {**QT, 'RDKERN.SYS': neu, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATC}, AN, {'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': None}, nicht=['Treiber ersetzt'])
kn('treiber-alt-laeuft', {**QT, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'TRB/ATA.K32': ATB, 'TRB/ATA.K3A': ATC}, AN, {'RDKERN.SYS': g300, 'RDKERN.ALT': ALTN, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATC}, com1=['nehme C:\\TRB\\ATA.K3A'], tasten=[F8, ('Ziffer', '2')])
kn('treiber-zurueck', {**CT, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'RDKERN.TST': TST(b'2'), 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB}, b'\\KERNNEU /ZURUECK C:', {'RDKERN.SYS': ALTN, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATB, 'TRB/ATA.K3A': ATA, 'TRB/ATA.TMP': None, 'RDKERN.TST': None})
kn('treiber-rest', {**CT, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'TRB/ATA.TMP': ATA, 'TRB/ATA.K3A': ATB}, b'\\KERNNEU /ZURUECK C:', {'RDKERN.SYS': ALTN, 'TRB/ATA.K32': ATB, 'TRB/ATA.K3A': ATA, 'TRB/ATA.TMP': None}, com1=['nehme C:\\TRB\\ATA.K3A'])
fall('treiber-k32', {**CT, 'RDKERN.SYS': neu, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB}, [S, 'Treiber ATA.K32', L], nicht=['nehme'], art='16')
# Stromausfall mitten im Aufspielen oder Zurueckstellen: Der zweite Aufruf bringt genau das zu Ende
ZU = b'\\KERNNEU /ZURUECK C:'
FERTIG = {'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB, 'TRB/ATA.NEU': None}
kn('strom-auf1', {**QT, 'RDKERN.SYS': neu, 'RDKERN.NEU': g300, 'TRB/ATA.K32': ATB, 'TRB/ATA.K3A': ATC, 'TRB/ATA.NEU': ATA}, AN, FERTIG)     # RDKERN.ALT weg
kn('strom-auf2', {**QT, 'RDKERN.SYS': None, 'RDKERN.ALT': neu, 'RDKERN.NEU': g300, 'TRB/ATA.K32': ATB, 'TRB/ATA.NEU': ATA}, AN, FERTIG)      # SYS -> ALT
kn('strom-auf3', {**QT, 'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATB, 'TRB/ATA.NEU': ATA}, AN, FERTIG)                          # NEU -> SYS
kn('strom-auf4', {**QT, 'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K3A': ATB, 'TRB/ATA.NEU': ATA}, AN, FERTIG, com1=['nehme C:\\TRB\\ATA.K3A'])   # K32 -> K3A
kn('strom-auf5', {**QT, 'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB}, AN, FERTIG)                          # alles getan
kn('strom-auf6', {**QT, 'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K3A': ATB, 'TRB/ATA.NEU': ATA}, ZU, {'RDKERN.SYS': neu, 'RDKERN.ALT': g300, 'TRB/ATA.K32': ATB, 'TRB/ATA.K3A': ATA, 'TRB/ATA.NEU': None})
WEG = {'RDKERN.SYS': ALTN, 'RDKERN.ALT': neu, 'RDKERN.TST': None, 'TRB/ATA.K32': ATB, 'TRB/ATA.K3A': ATA, 'TRB/ATA.TMP': None}
for i, z in enumerate((
    {'RDKERN.SYS': None, 'RDKERN.TMP': neu, 'RDKERN.ALT': ALTN, 'RDKERN.TST': TST(b'2'), 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB},
    {'RDKERN.SYS': ALTN, 'RDKERN.TMP': neu, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB},
    {'RDKERN.SYS': ALTN, 'RDKERN.TMP': neu, 'TRB/ATA.TMP': ATA, 'TRB/ATA.K3A': ATB},
    {'RDKERN.SYS': ALTN, 'RDKERN.TMP': neu, 'TRB/ATA.TMP': ATA, 'TRB/ATA.K32': ATB},
    {'RDKERN.SYS': ALTN, 'RDKERN.ALT': neu, 'TRB/ATA.TMP': ATA, 'TRB/ATA.K32': ATB})): kn('strom-zur%d' % (i + 1), {**CT, **z}, ZU, WEG, schirmt=['startet jetzt wieder'])
kn('strom-zur-auf', {**QT, 'RDKERN.SYS': ALTN, 'RDKERN.TMP': neu, 'TRB/ATA.TMP': ATC, 'TRB/ATA.K32': ATB}, AN, {'RDKERN.SYS': g300, 'RDKERN.ALT': ALTN, 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB, 'TRB/ATA.TMP': None})
# Dasselbe ohne ausgedachte Staende: QEMU schreibt jeden Zugriff mit, jeder Verzeichnisstand dazwischen startet neu und gibt den Befehl noch einmal
def rein(p, q=None):                                        # Vermerk "nicht sauber beendet" in FAT[1] weg, sonst lesen die mtools nichts
    if q: shutil.copy(p, q)
    with open(q or p, 'r+b') as f:
        f.seek(32256); b = f.read(512); res, spf = struct.unpack_from('<H', b, 14)[0], struct.unpack_from('<H', b, 22)[0]; g = 2 if spf else 4
        for i in range(b[16]): f.seek(32256 + (res + i * (spf or struct.unpack_from('<I', b, 36)[0])) * 512 + g); f.write(b'\xff\xff' if g == 2 else b'\xff\xff\xff\x0f')
def schnitt(name, dateien, befehl, soll):
    p = bild(name, {'KERNNEU.EXE': KN, 'AUTOEXEC.BAT': EIN % befehl, **dateien}, art='16', mb=20); log = p[:-4] + '.log'; open(log, 'wb').close(); b = lade(p)
    def stand(q):
        rein(q, q + 'r'); return subprocess.run(['mdir', '-a', '-i', q + 'r@@32256', '::/', '::/TRB'], capture_output=True, env={**os.environ, 'MTOOLS_NO_VFAT': '1'}).stdout.split(b'bytes free')[0]
    lauf(p, log=log); ende = stand(p); d = lade(log); n = struct.unpack_from('<Q', d, 16)[0]; o = 512; q = p[:-4] + '_s.img'; open(q, 'wb').write(b); da = {stand(q)}; bilder = []
    with open(q, 'r+b') as f:
        for i in range(n):
            s, k, fl, _ = struct.unpack_from('<QQQQ', d, o); o += 512
            if fl & 4 or not k: continue
            f.seek(s * 512); f.write(d[o:o + k * 512]); f.flush(); o += k * 512; z = stand(q)
            if z in da or z == ende: continue
            da.add(z); r = '%s_%d.img' % (p[:-4], len(bilder)); shutil.copy(q, r); bilder.append(r)
    os.remove(q); os.remove(q + 'r'); os.remove(p + 'r'); os.remove(log); os.remove(p); gut = len(bilder) > 5
    with ThreadPoolExecutor(2) as zwei: erg = list(zwei.map(lauf, bilder))
    for r, (c, s, _) in zip(bilder, erg):
        rein(r); f = ([] if L in c else ['kommt nicht hoch']) + liegt(**soll)(r)
        if f: gut = False; print('FEHLER %s: %s\n  COM1: %r\n  Schirm: %s' % (r, f, c[-300:], s[-300:]), flush=True)
        else: os.remove(r)
    print('%s %s: %d Staende' % ('ok    ' if gut else 'FEHLER', name, len(bilder)), flush=True); return gut
if not wahl or 'schnitt-auf' in wahl: auftrag.insert(0, (('schnitt-auf', {**QT, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'TRB/ATA.K32': ATB, 'TRB/ATA.K3A': ATC}, AN, FERTIG), schnitt))
if not wahl or 'schnitt-zur' in wahl: auftrag.insert(0, (('schnitt-zur', {**CT, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'RDKERN.TST': TST(b'2'), 'TRB/ATA.K32': ATA, 'TRB/ATA.K3A': ATB}, ZU, WEG), schnitt))
# Ohne Neustart dazwischen: Der laufende Kern bleibt der vorige, auch wenn er inzwischen anders heisst
kn('zurueck-dann-neu', {**QN, 'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN}, ZU + b'\r\n' + AN, dict(RDKERN_SYS=g300, RDKERN_ALT=neu))
kn('neu-dann-neu', {**QN, 'RDKERN.SYS': neu, 'ZWEI/RDKERN.SYS': ALTN, 'ZWEI/RDLADER.SYS': lader}, b'\\KERNNEU \\ZWEI C:\r\n' + AN, dict(RDKERN_SYS=g300, RDKERN_ALT=neu))
kn('treiber-nur', {**QT, 'RDKERN.SYS': g300, 'RDKERN.ALT': neu, 'TRB/ATA.K32': ATB}, AN, {**FERTIG, 'RDKERN.TST': TST(b'1')}, schirmt=['1 Treiber ersetzt', 'war schon aufgespielt'])
# Die Oberflaeche fragt DOS einmal und haengt dann: nicht bestanden, gleich bei welchem Uhrtakt sie begann. Kurz vor Mitternacht ebenso
HAENG = bytes.fromhex('b430cd21fbebfe')
for i in range(4): fall('probe-takt%d' % i, {'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'RDKERN.TST': TST(b'1'), 'HAENG.COM': HAENG, 'CONFIG.SYS': b'SHELL=\\HAENG.COM\r\nRDKERN=COM1\r\n'}, [S], nicht=['bestaetigt'], art='16', warte=7 + i * 0.05, nach=tst(b'2'))
# Einrichtung und Schreibtisch warten ohne DOS: mit HLT, auf eine Taste im BIOS (INT 16h/00h) oder fragend (01h). Das besteht
for n, h in ('hlt', 'fb f4 ebfd'), ('taste', 'b400 cd16 ebfa'), ('frage', 'b401 cd16 ebfa'):
    for a in '16', '32': fall('probe-leer-%s-%s' % (n, a), {'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'RDKERN.TST': TST(b'1'), 'LEER.COM': bytes.fromhex(h.replace(' ', '')), 'CONFIG.SYS': b'SHELL=\\LEER.COM\r\nRDKERN=COM1\r\n'}, [S, 'bestaetigt'], art=a, warte=18, nach=tst(None))
# NACHT.COM: Uhr auf 2 s vor Mitternacht, 4 s lang DOS fragen, dann haengen
NACHT = bytes.fromhex('b401 b91800 ba8c00 cd1a 31c08ed8 bb4900 8b0e6c04 b419 cd21 3b0e6c04 74f6 4b 75ef ebfe'.replace(' ', ''))
fall('probe-nacht', {'RDKERN.SYS': neu, 'RDKERN.ALT': ALTN, 'RDKERN.TST': TST(b'1'), 'NACHT.COM': NACHT, 'CONFIG.SYS': b'SHELL=\\NACHT.COM\r\nRDKERN=COM1\r\n'}, [S], nicht=['bestaetigt'], art='16', warte=14, nach=tst(b'2'))
# Sicheres Laden (START.C): RDSTART.TST merkt sich, welcher Treiber gerade geladen wird. Jeder Schritt ist ein Start auf demselben Abbild
W = os.environ.get('WATCOM', '/opt/ow'); TE = O + '/TESTH'
subprocess.run('nasm -f obj -o %s.r src/k32/drv/RDK0.ASM && wcc386 -q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk -fo=%s.o test/k32/TESTH.C && python3 tools/rdkmod.py %s.K32 %s.r,%s.o && nasm -f bin -o %s.COM test/k32/STARTAPI.ASM' % ((TE,) * 6), shell=True, check=True,
    env={**os.environ, 'PATH': W + '/binl64:' + W + '/binl:' + os.environ['PATH'], 'INCLUDE': W + '/h'}, stdout=subprocess.DEVNULL)
TH = lade(TE + '.K32'); SA = lade(TE + '.COM'); GUT = 'K32: Start gelungen'; SPERR = 'TESTH.K32 gesperrt'; ABG = 'K32: abgesicherter Start'
def kette(name, schritte, dateien={}, art='16', **bk):
    """schritte: [(Parameter von TESTH, AUTOEXEC-Zeilen, muss auf COM1, darf nicht, dran danach, weiteres)]"""
    p = bild(name, {'RDKERN.SYS': neu, 'TESTH.K32': TH, 'STARTAPI.COM': SA, 'WART.COM': WART, 'ATA.K32': lade('out/ATA.K32'), **dateien}, art=art, **bk); q = p if art == 'fd' else p + '@@32256'; gut = True
    def hin(n, d): open(p + 'x', 'wb').write(d); run('mcopy', '-o', '-i', q, p + 'x', '::/' + n)
    for i, (par, bat, da, nicht, dran, *mehr) in enumerate(schritte):
        k = dict(mehr[0]) if mehr else {}; nach = k.pop('nach', None)
        for n, d in k.pop('neu', {}).items(): hin(n, d)
        hin('CONFIG.SYS', b'DEVICE=\\TESTH.K32 ' + par + b'\r\nDEVICE=\\ATA.K32\r\nSHELL=\\COMMAND.COM \\ /E:512 /P\r\nRDKERN=COM1\r\n')
        hin('AUTOEXEC.BAT', b'@ECHO OFF\r\n' + bat + b'ECHO LAEUFT>COM1\r\n')
        n = 0
        while k.get('randvoll') and not subprocess.run(['mcopy', '-i', q, p + 'x', '::/V%d' % n], capture_output=True).returncode: n += 1
        k.pop('randvoll', 0); c, s, d = lauf(p, warte=k.pop('warte', 30), **k)
        if dran == 2 and par != b'N': rein(p)               # der Lauf endet mitten im Betrieb; nach einem Haenger beim Laden muss der Datentraeger dagegen sauber sein
        r = subprocess.run(['mtype', '-i', q, '::/RDSTART.TST'], capture_output=True); v = r.stdout if not r.returncode else None
        ist = None if v is None else v[9] if len(v) == 512 else -1
        f = ['fehlt ' + x for x in da if x not in c and x not in s] + ['zuviel ' + x for x in nicht if x in c or x in s] + (['RDSTART.TST: %s statt %s, %s' % (ist, dran, r.stderr[:80])] if ist != dran else []) + (nach(q) if nach else [])
        if f: gut = False; print('FEHLER %s, Start %d: %s\n  COM1: %r\n  Schirm: %s' % (name, i + 1, f, c[-900:], s[-400:]), flush=True); break
    if gut: print('ok     %s (%d Starts)' % (name, len(schritte)), flush=True)
    if name not in wahl: os.remove(p)
    if os.path.exists(p + 'x'): os.remove(p + 'x')
    return gut
def sicher(name, *a, **k):
    if not wahl or name in wahl or 'sicher' in wahl: auftrag.append(((name, *a), (lambda *x: kette(*x, **k))))
def stand(art, *zu):
    def f(q):
        d = subprocess.run(['mtype', '-i', q, '::/STAND.BIN'], capture_output=True).stdout; ist = (d[0], [d[8 + i * 12:20 + i * 12].rstrip(b'\0').decode('latin-1') for i in range(d[3])]) if len(d) == 104 else d
        return [] if ist == (art, list(zu)) else ['KSTART: %r' % (ist,)]
    return f
ATG = 'Treiber ATA.K32'; TAD = 'TESTH: laedt'; WA = b'WART\r\n'; ST_ = b'STARTAPI\r\n'
for a in '16', '32':
    sicher('sicher-haengt-' + a, [(b'H', b'', [TAD], [L], 1, {'warte': 12}), (b'H', ST_, ['TESTH.K32 kam beim letzten Start nicht zurueck', SPERR, ATG, L], [TAD], 2, {'nach': stand(0, 'TESTH.K32')}),
        (b'H', WA, [SPERR, ATG, GUT, L], [TAD, 'kam beim'], 0), (b'S', ST_, [TAD, ATG, L], [SPERR], 2, {'nach': stand(0, 'TESTH.K32')}), (b'H', b'STARTAPI TESTH.K32\r\n' + ST_ + WA, [SPERR, 'STARTAPI=0', L], [TAD], 0, {'nach': stand(0)}), (b'H', b'', [TAD], [L, SPERR], 1, {'warte': 12})], art=a)
sicher('sicher-offen', [(b'I', b'', [TAD], [L], 1, {'warte': 12}), (b'I', b'STARTAPI NIX.K32\r\nSTARTAPI *\r\n', [SPERR, ATG, 'STARTAPI=2', 'STARTAPI=0', L], [TAD], 2)])
sicher('sicher-ausnahme', [(b'P', b'', [TAD, 'HALT'], [L], 1, {'warte': 12}), (b'P', b'', [SPERR, ATG, L], [TAD], 2)])
sicher('sicher-fehler', [(b'F', WA, [TAD, ATG, GUT, L], [SPERR], 0), (b'F', b'', [TAD, ATG, L], [SPERR], 2)])
SPAET = (b'N', WA, [TAD, ATG, 'haengt spaet'], [L, ABG], 2, {'warte': 14})
sicher('sicher-spaet', [SPAET, SPAET, (b'N', ST_ + WA, [ABG + ' nach zwei Fehlstarts', 'zwei Fehlstarts, diesmal ohne', GUT, L], [TAD, ATG], 0, {'nach': stand(2)}), (b'S', WA, [TAD, ATG, GUT, L], [ABG], 0)])
sicher('sicher-kern', [(b'H', b'', [TAD], [L], 1, {'warte': 12}), (b'H', b'', [TAD], [L, SPERR], 1, {'warte': 12, 'neu': {'RDKERN.SYS': g300}}), (b'H', b'', [SPERR, L], [TAD], 2)])
def meldung(name, taste, ende, zu):
    """RD2 fragt nach dem haengenden Treiber (RDDISK.MOD, Export 6): Bild obj/lader/NAME.ppm, danach die Taste"""
    sys_ = [z.split()[0] for z in lade('tools/budget.txt').decode('latin-1').split('\n') if len(z.split()) > 3 and z.split()[3] == 'S' and not z.startswith('#')] + ['RDDISK.MOD']
    d = {'RD2/RD2.INI': b'[System]\r\nGrafik=VGA16\r\nKlang=0\r\n', **{'RD2/' + x: lade('out/' + x) for x in sys_ if os.path.exists('out/' + x)}}
    p = bild(name, {'RDKERN.SYS': neu, 'TESTH.K32': TH, 'CONFIG.SYS': (b'' if ende == 3 else b'DEVICE=\\TESTH.K32 H\r\n') + b'SET RDLOG=COM1\r\nSHELL=C:\\RD2\\RD2.EXE' + (b' /VGA' if ende == 1 else b'') + b' C:\\RD2\\SHELL.EXE\r\nRDKERN=COM1\r\n', **({'RDSTURZ.TXT': b''.join((b'RDSTURZ1 %02d 1234ABCD\r\n%s' % (i, b'' if i else b'BERICHT neu\r\n')).ljust(510) + b'\r\n' for i in range(16))} if ende == 3 else {}), **d}, art='16')
    if ende != 3: lauf(p, warte=8)
    if ende == 2:                                           # zwei Fehlstarts: kein Treiber gesperrt
        q = p + '@@32256'; run('mcopy', '-o', '-i', q, '::/RDSTART.TST', p + 'x'); v = bytearray(lade(p + 'x')); v[8] = 2; v[9] = 0; struct.pack_into('<I', v, 508, zlib.crc32(v[:508]) ^ 0xFFFFFFFF); open(p + 'x', 'wb').write(v); run('mcopy', '-o', '-i', q, p + 'x', '::/RDSTART.TST'); os.remove(p + 'x')
    SOCK = '/tmp/qm%d_%s.sock' % (os.getpid(), name); ser = p[:-4] + '.txt'
    if os.path.exists(ser): os.remove(ser)
    q = subprocess.Popen(['timeout', '60', 'qemu-system-i386', '-m', '16', '-display', 'none', '-no-reboot', '-serial', 'file:' + ser, '-monitor', 'unix:%s,server,nowait' % SOCK, '-drive', 'file=%s,format=raw,if=ide,index=0' % p, '-boot', 'c'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    def warte(t, s=30):
        z = time.time()
        while time.time() - z < s:
            if os.path.exists(ser) and t in lade(ser).decode('latin-1'): return True
            time.sleep(0.2)
        return False
    f = [] if warte('Startbild') else ['RD2 kommt nicht']; time.sleep(5); vorher = 'SHELL: bereit' in lade(ser).decode('latin-1')
    if vorher: f.append('keine Frage')
    if ende == 2 and 'VGAM.DRV' not in lade(ser).decode('latin-1'): f.append('nicht einfarbiges VGA')
    mon(SOCK, 'screendump %s.ppm' % p[:-4]); [mon(SOCK, 'sendkey ' + t) or time.sleep(0.3) for t in taste.split()]
    if not warte('SHELL: bereit', 10): f.append('RD2 geht nicht weiter')
    if ende == 2 and not warte('Start gelungen', 20): f.append('kein gelungener Start')
    time.sleep(8)
    try: mon(SOCK, 'quit')
    except OSError: pass
    q.wait(); rein(p); v = subprocess.run(['mtype', '-i', p + '@@32256', '::/RDSTART.TST'], capture_output=True).stdout
    if ende == 3:                                           # als gelesen vermerkt, der Rest der Datei bleibt; der naechste Start meldet nichts mehr
        t = subprocess.run(['mtype', '-i', p + '@@32256', '::/RDSTURZ.TXT'], capture_output=True).stdout; c = lauf(p, warte=30)[0]
        if len(t) != 8192 or t[22:33] != b'BERICHT alt' or any(t[i * 512:i * 512 + 11] != b'RDSTURZ1 %02d' % i for i in range(16)): f.append('RDSTURZ.TXT: %r' % t[:60])
        if 'der letzte Absturz steht' in c or 'SHELL: bereit' not in c: f.append('naechster Start: %r' % c[-400:])
    elif len(v) != 512 or v[8] or v[9] or bool(v[28]) != zu: f.append('RDSTART.TST: %r' % v[:60])
    print('%s %s' % ('FEHLER' if f else 'ok    ', name), f or '', '' if not f else lade(ser).decode('latin-1')[-600:], flush=True)
    if not f: os.remove(p)
    return not f
if not wahl or 'meldung' in wahl:
    for x in ('meldung-ja', 'ret', 1, False), ('meldung-nein', 'tab ret', 1, True), ('meldung-fehlstart', 'ret', 2, False), ('meldung-sturz', 'ret', 3, False): auftrag.append((x, meldung))
def sturz(name, art, mehr, schirmt, soll, geraet='index=0', davor=b'', **bk):
    """Der Kern haelt beim Laden von TESTH.K32 P an: RDSTURZ.TXT bekommt den Bericht, sonst aendert sich auf der Platte nur der Startvermerk"""
    p = bild(name, {'RDKERN.SYS': neu, 'TESTH.K32': TH, 'CONFIG.SYS': b'DEVICE=\\TESTH.K32 S\r\nSHELL=\\COMMAND.COM \\ /E:512 /P\r\nRDKERN=COM1\r\n', 'WART.COM': WART, 'AUTOEXEC.BAT': b'@ECHO OFF\r\nWART\r\nWART\r\nECHO LAEUFT>COM1\r\n', **mehr}, art=art, **bk); q = p + '@@32256'; f = []
    lauf(p, warte=45, geraet=geraet); rein(p); open(p + 'x', 'wb').write(davor + b'DEVICE=\\TESTH.K32 P\r\nSHELL=\\COMMAND.COM \\ /E:512 /P\r\nRDKERN=COM1\r\n'); run('mcopy', '-o', '-i', q, p + 'x', '::/CONFIG.SYS'); vorher = lade(p)
    c, s, d = lauf(p, warte=14, geraet=geraet); nachher = lade(p)
    f += ['fehlt ' + x for x in schirmt if x not in s and x not in c] + ([] if 'HALT' in c else ['kein Halt'])
    t = subprocess.run(['mtype', '-i', q, '::/RDSTURZ.TXT'], capture_output=True).stdout; anders = [i for i in range(len(vorher) // 512) if vorher[i * 512:i * 512 + 512] != nachher[i * 512:i * 512 + 512]]
    ber = [i for i in anders if nachher[i * 512:i * 512 + 8] == b'RDSTURZ1']
    if soll:
        f += ['Bericht: fehlt %r' % x for x in (b'BERICHT neu', b'K32: HALT', b'Treiber TESTH.K32 ab', b'Kernstapel', b'Ausnahme E ') if x not in t] + ([] if len(t) == 8192 and all(t[i * 512:i * 512 + 11] == b'RDSTURZ1 %02d' % i and t[i * 512 + 510:i * 512 + 512] == b'\r\n' for i in range(16)) else ['Kennzeilen'])
        if ber and ber != list(range(ber[0], ber[0] + len(ber))) or not ber: f.append('Sektoren %r' % ber)
    elif ber: f.append('doch geschrieben')
    if len(anders) - len(ber) > 6: f.append('zu viele Sektoren geaendert: %r' % anders[:40])
    if soll: open(O + '/' + name + '.txt.bericht', 'wb').write(t)
    c, s, d = lauf(p, warte=30, geraet=geraet)
    if ('der letzte Absturz steht in RDSTURZ.TXT' in c) != soll or L not in c: f.append('naechster Start: %r' % c[-500:])
    with open(p, 'rb') as g, open(p + 'x', 'wb') as h: rein(p); g.seek(32256); h.write(g.read(int.from_bytes(vorher[458:462], 'little') * 512))
    r = subprocess.run(['fsck.fat', '-n', p + 'x'], capture_output=True, text=True); f += ['fsck: ' + r.stdout[-300:]] if r.returncode else []
    os.remove(p + 'x'); print('%s %s (%d Sektoren Bericht, %d andere)' % ('FEHLER' if f else 'ok    ', name, len(ber), len(anders) - len(ber)), f or '', flush=True)
    if not f: os.remove(p)
    return not f
if not wahl or any(x.startswith('sturz') for x in wahl):
    STUECKE = b''.join((b'RDSTURZ1 %02d 1234ABCD\r\n' % i).ljust(510) + b'\r\n' for i in range(16)); OK = ['Bericht gespeichert']
    for x in ('sturz-16', '16', {}, OK, True), ('sturz-32', '32', {}, OK, True), ('sturz-da', '16', {'RDSTURZ.TXT': STUECKE}, OK, True), ('sturz-falsch', '16', {'RDSTURZ.TXT': b'x' * 8192}, OK, True): auftrag.append((x, sturz))
    for i in 1, 2, 3: auftrag.append((('sturz-ide%d' % i, '16', {}, OK, True), lambda *a, i=i: sturz(*a, geraet='index=%d' % i)))
    auftrag.append((('sturz-ata', '32', {'ATA.K32': lade('out/ATA.K32')}, OK + ['laeuft ueber ATA-Platte'], True), lambda *a: sturz(*a, davor=b'DEVICE=\\ATA.K32\r\n')))
    auftrag.append((('sturz-stuecke', '16', {'RDSTURZ.TXT': STUECKE}, ['kein Absturzbericht'], False), lambda *a: sturz(*a, luecken='RDSTURZ TXT')))
sicher('sicher-neustart', [(b'S', b'STARTAPI /N\r\n', [GUT, 'K32: Neustart'], [L], 0)])
sicher('sicher-diskette', [(b'S', WA, [TAD, L], [GUT], None)], art='fd')
sicher('sicher-voll', [(b'S', b'', [TAD, ATG, 'kein Startvermerk', L], [], None, {'randvoll': 1})], voll=8)
sicher('sicher-f8', [(b'H', WA, [ABG, 'abgesichert, ohne Treiber', L], [TAD, ATG], None, {'tasten': [F8, ('Ziffer', '4')]})], {'RDKERN.ALT': neu})
sicher('sicher-f8-einer', [(b'H', WA, [ABG, L], [TAD, ATG], None, {'tasten': [('Booting', 'f8'), ('Ziffer', '4')]})])
# Laden ueber TREIBER.KLS (LISTE.C). TESTR.K32 in Fassungen: Klasse Netz (die e1000 von QEMU) oder genau 10EC:8029
def treiberw():
    d = O + '/w'; os.makedirs(d, exist_ok=True); [os.remove(d + '/' + x) for x in os.listdir(d)]; erg = {}
    env = {**os.environ, 'PATH': W + '/binl64:' + W + '/binl:' + os.environ['PATH'], 'INCLUDE': W + '/h'}; run('nasm', '-f', 'obj', '-dZWEI', '-o', d + '/R.obj', 'src/k32/drv/RDK0.ASM')
    for n, o in {'WA': 'STAND=3 ART=0 VER=0x100', 'WB': 'STAND=3 ART=0 VER=0x200', 'WG': 'STAND=3 ART=0 VER=0x100 GENAU', 'WE': 'STAND=2 ART=0 VER=0x300', 'WW': 'STAND=3 ART=1 VER=0x400', 'WH': 'STAND=3 ART=0 VER=0x300 HAENGT', 'WN': 'STAND=3 ART=0 VER=0x300 NEIN'}.items():
        subprocess.run(['wcc386', *'-q -3r -mf -s -zl -zls -zq -ox -wx -we -isdk'.split(), '-dNAME="%s"' % n, *['-d' + x for x in o.split()], '-fo=%s/%s.obj' % (d, n), 'test/k32/TESTR.C'], check=True, env=env)
        subprocess.run([sys.executable, 'tools/rdkmod.py', '%s/%s.K32' % (d, n), '%s/R.obj,%s/%s.obj' % (d, d, n)], check=True, env=env, stdout=subprocess.DEVNULL); erg[n] = lade('%s/%s.K32' % (d, n))
    return erg
def mitliste(name, wer, aendern=None, ohne=()):
    """Dateien fuer \\RD2\\TREIBER: die Treiber aus wer und ihre Liste"""
    d = O + '/w_' + name; os.makedirs(d, exist_ok=True); [os.remove(d + '/' + x) for x in os.listdir(d)]
    for n in wer.split(): open('%s/%s.K32' % (d, n), 'wb').write(TW[n] if n in TW else lade('out/%s.K32' % n))
    subprocess.run([sys.executable, 'tools/mktlst.py', d], check=True, stdout=subprocess.DEVNULL); l = lade(d + '/TREIBER.KLS'); l = aendern(l) if aendern else l
    return {'RD2/TREIBER/TREIBER.KLS': l, **{'RD2/TREIBER/%s.K32' % n: lade('%s/%s.K32' % (d, n)) for n in wer.split() if n not in ohne}}
def liste(name, dateien, *schritte):
    """schritte: (Zeilen fuer CONFIG.SYS, muss auf COM1 stehen, darf nicht, Weiteres fuer lauf)"""
    p = bild(name, {'RDKERN.SYS': neu, 'AUTOEXEC.BAT': b'@ECHO OFF\r\nECHO LAEUFT>COM1\r\n', **dateien}, art='16'); f = []
    for i, (conf, da, nicht, *k) in enumerate(schritte):
        open(p + 'x', 'wb').write(conf + b'SHELL=\\COMMAND.COM \\ /E:512 /P\r\nRDKERN=COM1\r\n'); run('mcopy', '-o', '-i', p + '@@32256', p + 'x', '::/CONFIG.SYS'); os.remove(p + 'x')
        c = lauf(p, **{'warte': 30, **(k[0] if k else {})})[0]; rein(p); f = ['fehlt ' + x for x in da if x not in c] + ['zuviel ' + x for x in nicht if x in c]
        if f: print('FEHLER %s, Start %d: %s\n%s' % (name, i + 1, f, c[-1500:]), flush=True); return False
    print('ok     %s (%d Starts)' % (name, len(schritte)), flush=True); os.remove(p); return True
if not wahl or any(x.startswith('liste') for x in wahl):
    TW = treiberw(); an = lambda x: 'TESTR: %s an Geraet' % x; aus = lambda x: x + '.K32 aus TREIBER.KLS'; P_ = b'DEVICE=\\RD2\\TREIBER\\'; ALLE = b'RDKERN=TREIBER\r\n'; UNG = 'noch nicht auf echter Hardware'; NIE = 'TREIBER.KLS beschaedigt'
    kipp = lambda l: l[:-3] + bytes([l[-3] ^ 1]) + l[-2:]
    for n, d, *s in [
        ('liste-klasse', mitliste('klasse', 'WA WB'), (b'', [aus('WB'), an('WB'), L], ['WA.K32'])),
        ('liste-genau', mitliste('genau', 'WA WB WG'), (b'', [an('WB'), an('WG'), L], ['WA.K32'], {'dazu': ('-device', 'e1000', '-device', 'ne2k_pci')})),
        ('liste-stand', mitliste('stand', 'WE'), (b'', [UNG, L], ['aus TREIBER.KLS', 'TESTR']), (ALLE, [an('WE'), L], [UNG])),
        ('liste-wunsch', mitliste('wunsch', 'WW'), (ALLE, [L], ['WW.K32', UNG]), (P_ + b'WW.K32\r\n', [an('WW'), L], [aus('WW')])),
        ('liste-aus', mitliste('aus', 'WA WB'), (P_ + b'WB.K32 /AUS\r\n', ['abgeschaltet', an('WA'), L], [an('WB')]), (b'DEVICE=WA.K32 /AUS\r\nDEVICE=WB.K32 /AUS\r\n', [L], ['TESTR'])),
        ('liste-device', mitliste('device', 'WA WB'), (P_ + b'WA.K32 P1\r\n', ['Zeile P1', an('WA'), L], ['aus TREIBER.KLS', 'schon geladen'])),
        ('liste-haengt', mitliste('haengt', 'WB WH'), (b'', [aus('WH'), 'TESTR: haengt'], [L], {'warte': 12}), (b'', ['WH.K32 gesperrt', an('WB'), L], ['TESTR: haengt'])),
        ('liste-gesperrt', mitliste('gesperrt', 'WH'), (P_ + b'WH.K32 P\r\n', ['TESTR: haengt'], [L], {'warte': 12}), (P_ + b'WH.K32 P\r\n', ['WH.K32 gesperrt', L], ['TESTR: haengt', aus('WH')])),
        ('liste-nein', mitliste('nein', 'WA WN'), (b'', [aus('WN'), 'kein passendes', an('WA'), L], [])),
        ('liste-fehlt', mitliste('fehlt', 'WA WB', ohne=('WB',)), (b'', ['WB.K32: Fehler 2', an('WA'), L], [])),
        ('liste-kaputt', mitliste('kaputt', 'WA', kipp), (b'', [NIE, L], ['TESTR'])),
        ('liste-kurz', mitliste('kurz', 'WA', lambda l: l[:-10]), (b'', [NIE, L], ['TESTR'])),
        ('liste-alt', mitliste('alt', 'WA', lambda l: l[:4] + b'\0\2' + l[6:]), (b'', [NIE, L], ['TESTR'])),
        ('liste-ohne', {}, (b'', [L], ['TREIBER.KLS'])),
        ('liste-f8', {'RDKERN.ALT': neu, **mitliste('f8', 'WA')}, (b'', [ABG, L], ['TESTR'], {'tasten': [F8, ('Ziffer', '4')]})),
        ('liste-echt', mitliste('echt', 'ATA EL90X NE2000 USB'), (b'', [UNG, L], ['Treiber USB', 'Treiber ATA', 'Treiber NE'], {'dazu': ('-usb', '-device', 'ne2k_pci')}), (ALLE, [aus('USB'), 'Treiber USB.K32', L], ['Treiber ATA', 'Treiber NE'], {'dazu': ('-usb', '-device', 'ne2k_pci')}))]:
        if not wahl or n in wahl or 'liste' in wahl: auftrag.append(((n, d, *s), liste))
def einzeln(x):
    try: return x[1](*x[0]) if callable(x[1]) else pruefe(*x[0], **x[1])
    except Exception as e: print('FEHLER %s: %r' % (x[0][0], e), flush=True); return False
auftrag = [x for x in auftrag if not wahl or x[0][0] in wahl or x[0][0].split('-')[0] in wahl]
with ThreadPoolExecutor(int(os.environ.get('PAR', '3'))) as pool: erg = list(pool.map(einzeln, auftrag))   # PAR: so viele QEMU zugleich
print('Lader: %d ok, %d Fehler' % (sum(erg), len(erg) - sum(erg))); sys.exit(not all(erg) or not erg)
