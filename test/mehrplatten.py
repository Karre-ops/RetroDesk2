#!/usr/bin/env python3
"""Mehr Platten als das BIOS kennt, grosse Bloecke, Buchstaben bleiben. Aufruf ueber test/mehrplatten.sh [FALL...]"""
import glob, os, re, socket, struct, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(H); os.environ['PATH'] += ':/usr/sbin'
O = H + '/obj/mehrplatten/'; K = os.environ.get('KOUT', 'out') + '/'; schlecht = 0
def ok(t, g, zusatz=''):
    global schlecht; print(('ok     ' if g else 'FEHLER ') + t + (f'  ({zusatz})' if not g and zusatz != '' else ''), flush=True); schlecht += not g
def muster(n, k): return bytes((i * 7 + (i >> 8) * k + k) & 255 for i in range(n))
DAT = {f'D{i}.BIN': muster(n, i + 3) for i, n in enumerate((1, 511, 2049, 70000, 300001))}

def fs(f, vor, blk, ft, spc, bs=512, name='P', dateien=True, sn='12345678'):
    """FAT ab Block vor, blk Bloecke zu bs Bytes; dazu DATEN\\D0.BIN bis D4.BIN und viele kleine Dateien im Wurzelordner"""
    t = f + '.fs'; open(t, 'wb').truncate(blk * bs)
    subprocess.run(['mkfs.fat', '-F', str(ft), '-S', str(bs), '-s', str(spc), '-h', str(vor), '-n', name, '-i', sn, t], check=True, stdout=subprocess.DEVNULL)
    if dateien:
        q = f + '.d/'; os.makedirs(q + 'DATEN', exist_ok=True)
        for n, b in DAT.items(): open(q + 'DATEN/' + n, 'wb').write(b)
        for i in range(40): open(q + f'K{i}.TXT', 'w').write(f'{name} {i}')
        subprocess.run(['mcopy', '-s', '-i', t, q + 'DATEN', *[q + f'K{i}.TXT' for i in range(40)], '::/'], check=True, env=dict(os.environ, MTOOLS_SKIP_CHECK='1'))
    with open(f, 'r+b') as h: h.seek(vor * bs); h.write(open(t, 'rb').read())
    os.unlink(t)
def tab(ein): return b''.join(struct.pack('<B3sB3sII', a, b'\xfe\xff\xff', t, b'\xfe\xff\xff', l, n) for a, t, l, n in ein).ljust(64, b'\0')
def mbr(f, ein, lba=0, bs=512, marke=b''):
    with open(f, 'r+b') as h: h.seek(lba * bs); h.write(marke.ljust(446, b'\0') + tab(ein) + b'\x55\xAA')
def platte(f, mb, name, teile=1, ft=16):
    n = mb * 2048; open(f, 'wb').truncate(n * 512)
    if teile == 1: mbr(f, [(0x80, 6 if ft == 16 else 0xC, 63, n - 63)], marke=name.encode()); fs(f, 63, n - 63, ft, 4 if ft == 16 else 1, name=name)
    else:                                     # primaer, erweitert mit zwei logischen, dahinter noch eine primaere
        d = n // 4; mbr(f, [(0, 6, 63, d - 63), (0, 5, d, 2 * d), (0, 6, 3 * d, d)], marke=name.encode())
        mbr(f, [(0, 6, 63, d - 63), (0, 5, d, d)], d); mbr(f, [(0, 6, 63, d - 63)], 2 * d)
        for i, v in enumerate((63, d + 63, 2 * d + 63, 3 * d)): fs(f, v, d - (63 if i < 3 else 0), 16, 4, name=f'{name}{i}')
def pruef(f, vor, n, bs=512):
    t = f + '.p'
    with open(f, 'rb') as h: h.seek(vor * bs); open(t, 'wb').write(h.read(n * bs))
    r = subprocess.run(['fsck.fat', '-n', t], capture_output=True, text=True)
    def holen(x): return subprocess.run(['mtype', '-i', t, '::/' + x], capture_output=True, env=dict(os.environ, MTOOLS_SKIP_CHECK='1')).stdout
    return r.returncode, r.stdout + r.stderr, holen

def lauf(n, treiber, zeilen, hds, rom=None, extra=(), dateien=(), tun=(), zeit=150, usb=''):
    """tun: Monitorbefehle je Zeile "HOST" im Protokoll, danach eine Taste"""
    img, ser, mon = O + n + '.img', O + n + '.ser', O + n + '.mon'
    open(img + '.ae', 'w').write('@echo off\n' + '\n'.join(zeilen) + '\nECHO ENDE > COM1\nA:\\FDAPM.COM POWEROFF\n')
    env = dict(os.environ, KERN32='1', NUR='ATA.K32', FMT='1440', SHELLZEILE='RDKERN=COM1\r\n' + ''.join(f'DEVICE=A:\\{t}\r\n' for t in treiber) + 'LASTDRIVE=Z\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F')
    subprocess.run(['bash', 'tools/mkdisk.sh', img, img + '.ae'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['mcopy', '-o', '-i', img, *[K + x for x in ('ATA.K32', 'USB.K32')], O + 'SUCH.COM', *dateien, '::/'], check=True); subprocess.run(['bash', 'tools/kernauf.sh', img, K + 'RDKERN.SYS'], check=True)
    for f in (ser, mon):
        if os.path.exists(f): os.unlink(f)
    a = [x for i, h in enumerate(hds) if h for x in ('-drive', f'file={h},format=raw,if=ide,index={i}')]
    if rom: a += ['-option-rom', O + f'rom{rom}.bin']
    p = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={img},format=raw,if=floppy,index=0', '-boot', 'a', '-serial', 'file:' + ser, '-monitor', f'unix:{mon},server,nowait', *a, *extra],
                         stdout=subprocess.DEVNULL, stderr=open(O + n + '.log', 'w')); s = None; k = 0; t0 = time.time()
    while p.poll() is None and time.time() - t0 < zeit:
        d = open(ser, 'rb').read().decode('latin-1') if os.path.exists(ser) else ''
        if s is None and tun:
            try: s = socket.socket(socket.AF_UNIX); s.connect(mon)
            except OSError: s = None
        if s and k < len(tun) and d.count('HOST') > k:
            for b in tun[k]: s.sendall(b.encode() + b'\n'); time.sleep(.4)
            time.sleep(1); s.sendall(b'sendkey spc\n'); k += 1
        if 'K32: HALT' in d: break
        time.sleep(.1)
    aus = p.poll() is not None
    if not aus: p.kill()
    p.wait(); d = open(ser, 'rb').read().decode('latin-1').replace('\r', '')
    ok(f'{n}: bis zum Ende, kein Halt, kein Absturz', aus and 'ENDE' in d and 'K32: HALT' not in d and 'K32: ABSTURZ' not in d, d[-600:]); return d
def buchst(d): return dict((a, int(b, 16)) for a, b in re.findall(r'^K32: ([C-Z]): (?:BIOS|Platte) (\w+) ab', d, re.M))
def alle(n, was, holen, wo='DATEN'): f = [x for x, b in DAT.items() if holen(wo + '/' + x) != b]; ok(f'{n}: {was}: Dateien am Host richtig', not f, f)

def ohnebios():
    """Vier Platten, das BIOS kennt nur die erste. Die uebrigen haengt der Kern hinten an, C: bleibt C:"""
    n = 'ohnebios'; h = [O + f'{n}{i}.hd' for i in range(4)]; g = (24, 64, 20, 40)
    for i in range(4): platte(h[i], g[i], f'P{i}', 4 if i == 1 else 1, 32 if i == 3 else 16)
    d = lauf(n, ['ATA.K32'], [f'MD {x}:\\NEU\nCOPY C:\\DATEN\\*.BIN {x}:\\NEU' for x in 'DEFGHI'] + ['MD C:\\VOND\nCOPY I:\\DATEN\\*.BIN C:\\VOND', 'DEL D:\\K1.TXT', 'VOL C: > COM1'], h, '10')
    ok(f'{n}: Buchstaben', buchst(d) == dict(C=0x80, D=0x81, E=0x81, F=0x81, G=0x81, H=0x82, I=0x83), buchst(d)); ok(f'{n}: drei Platten ohne BIOS', len(re.findall('laeuft ueber ATA.*, ohne BIOS', d)) == 3)
    q = 64 * 2048 // 4; teile = [(1, 63, q - 63, 'D'), (1, q + 63, q - 63, 'E'), (1, 2 * q + 63, q - 63, 'F'), (1, 3 * q, q, 'G'), (2, 63, 20 * 2048 - 63, 'H'), (3, 63, 40 * 2048 - 63, 'I')]
    for i, v, l, x in teile: r, z, ho = pruef(h[i], v, l); ok(f'{n}: {x}: Dateisystem heil', not r, z); alle(n, x + ':', ho, 'NEU'); alle(n, x + ': alte', ho); ok(f'{n}: {x}: Loeschen nur auf D:', (ho('K1.TXT') == b'') == (x == 'D'))
    r, z, ho = pruef(h[0], 63, 24 * 2048 - 63); ok(f'{n}: C: heil', not r, z); alle(n, 'C: von I:', ho, 'VOND')

def zweifel():
    """Die einzige BIOS-Platte ist die zweite am Kabel, der Treiber meldet zuerst die erste. Nur wenn sie bestimmt eine andere ist, kommt sie dazu"""
    def einer(x):
        art, da = x; n = 'zweifel_' + art; a, b = O + n + '0.hd', O + n + '1.hd'; platte(a, 20, 'EINS'); platte(b, 24, 'ZWEI')
        if art in ('hinten', 'vorn'):             # Sektor 0 der einen steht in der anderen, wie bei Bootmanagern
            q, z, s = (b, a, 40) if art == 'hinten' else (a, b, 1)
            m = open(q, 'rb').read(512)
            with open(z, 'r+b') as h: h.seek(s * 512); h.write(m)
        if art == 'leer': open(a, 'r+b').write(bytes(512))
        if art == 'abbild': open(a, 'wb').write(open(b, 'rb').read())
        v = open(a, 'rb').read(); d = lauf(n, ['ATA.K32'], ['ECHO X > C:\\X.TXT', 'IF EXIST D:\\K1.TXT ECHO D DA > COM1'], [a, b], '11'); return n, da, d, v == open(a, 'rb').read()
    with ThreadPoolExecutor(3) as ex:
        for n, da, d, gl in ex.map(einer, [('normal', 1), ('hinten', 0), ('vorn', 0), ('leer', 0), ('abbild', 0)]):
            ok(f'{n}: ' + ('kommt als D: dazu' if da else 'bleibt weg'), ('D DA' in d) == bool(da) and (', ohne BIOS' in d) == bool(da), d[-500:]); n.endswith('abbild') or ok(f'{n}: erste Platte unveraendert', gl)   # Kopien kann niemand unterscheiden: der Treiber nimmt die erste fuer die des BIOS, wie bisher

def bloecke():
    """Bloecke zu 1024 bis 4096 Bytes, kurzer Weg und Auftraege: alles lesbar, kein einziger Schreibbefehl, DOS meldet Schreibschutz"""
    def einer(x):
        f, w, ft = x; n = f'block{f * 512}{w}{ft}'; c, p = O + n + 'c.hd', O + n + 'p.hd'; bs = f * 512; platte(c, 24, 'C')
        bl = 40 * 1048576 // bs if ft == 16 else 70 * 1048576 // f // 512 * f; spc = 1 if ft == 32 else max(1, 4 // f); open(p, 'wb').truncate((bl + 64) * bs)
        e = bl // 2; mbr(p, [(0x80, 6 if ft == 16 else 0xC, 16, e - 16), (0, 5, e, bl - e)], bs=bs, marke=b'GROSS'); mbr(p, [(0, 6 if ft == 16 else 0xC, 16, bl - e - 16)], e, bs)
        fs(p, 16, e - 16, ft, spc, bs, 'G0'); fs(p, e + 16, bl - e - 16, ft, spc, bs, 'G1'); v = open(p, 'rb').read()
        d = lauf(n, [f'TESTP.K32 2 {f} {w}'], ['MD C:\\D\nCOPY D:\\DATEN\\*.BIN C:\\D', 'MD C:\\E\nCOPY E:\\DATEN\\*.BIN C:\\E', 'COPY D:\\K?.TXT C:\\E', 'COPY C:\\K1.TXT D:\\NEU.TXT', 'IF EXIST D:\\NEU.TXT ECHO DOCH > COM1', 'DEL D:\\K1.TXT', 'IF NOT EXIST D:\\K1.TXT ECHO DOCH > COM1', 'MD E:\\X'],
                 [c, None, p], '10', dateien=[O + 'TESTP.K32']); return n, c, d, v == open(p, 'rb').read()
    with ThreadPoolExecutor(3) as ex:
        for n, c, d, gl in ex.map(einer, [(2, 'S', 16), (4, 'S', 16), (8, 'S', 16), (4, 'A', 16), (8, 'A', 32), (4, 'S', 32), (1, 'A', 16)]):
            r, z, ho = pruef(c, 63, 24 * 2048 - 63); alle(n, 'D:', ho, 'D'); alle(n, 'E:', ho, 'E'); ok(f'{n}: K7.TXT', ho('E/K7.TXT') == b'G0 7'); ok(f'{n}: C: heil', not r, z)
            if n.startswith('block512'): ok(f'{n}: 512 Bytes je Block sind beschreibbar', not gl and 'TESTP: Schreiben' in d); continue
            ok(f'{n}: kein Schreibbefehl, Platte unveraendert', gl and 'TESTP: Schreiben' not in d and 'DOCH' not in d); ok(f'{n}: 768 Bytes abgelehnt', '768 angenommen' not in d and 'Anmeldung der Platte abgelehnt' in d)
            ok(f'{n}: Protokoll nennt die Bloecke', 'nur lesbar' in d)

def usbblock():
    """USB-Speicher mit 2048 und 4096 Bytes je Block, mit und ohne Partition"""
    def einer(x):
        bs, teil, hc = x; n = f'usb{bs}{"p" if teil else "o"}'; c, u = O + n + 'c.hd', O + n + 'u.hd'; platte(c, 24, 'C'); bl = 40 * 1048576 // bs; open(u, 'wb').truncate(bl * bs); vor = 16 if teil else 0
        if teil: mbr(u, [(0x80, 6, 16, bl - 16)], bs=bs)
        fs(u, vor, bl - vor, 16, 1, bs, 'STICK'); v = open(u, 'rb').read()
        d = lauf(n, ['USB.K32 /U:1 /L:F /DS'], ['A:\\SUCH.COM', 'MD C:\\F\nCOPY F:\\DATEN\\*.BIN C:\\F', 'COPY C:\\K1.TXT F:\\NEU.TXT', 'IF EXIST F:\\NEU.TXT ECHO DOCH > COM1', 'IF EXIST F:\\K1.TXT ECHO STICK > COM1', 'DEL F:\\K1.TXT', 'IF NOT EXIST F:\\K1.TXT ECHO DOCH > COM1'], [c],
                 extra=['-device', hc + ',id=hc', '-drive', f'file={u},format=raw,if=none,id=u', '-device', f'usb-storage,bus=hc.0,drive=u,logical_block_size={bs},physical_block_size={bs}']); return n, c, d, v == open(u, 'rb').read()
    with ThreadPoolExecutor(2) as ex:
        for n, c, d, gl in ex.map(einer, [(2048, 1, 'piix3-usb-uhci'), (4096, 1, 'usb-ehci'), (4096, 0, 'qemu-xhci'), (1024, 0, 'usb-ehci')]):
            r, z, ho = pruef(c, 63, 24 * 2048 - 63); alle(n, 'F:', ho, 'F'); ok(f'{n}: C: heil', not r, z); ok(f'{n}: Stick unveraendert, Schreibschutz', gl and 'STICK' in d and 'DOCH' not in d, d[-400:])

def sticks():
    """Zwei Sticks abziehen und in anderer Reihenfolge anstecken: jeder bekommt seinen Buchstaben wieder"""
    n = 'sticks'; c = O + n + 'c.hd'; platte(c, 24, 'C'); s = [O + n + f'{i}.hd' for i in (1, 2, 3)]
    for i, f in enumerate(s): open(f, 'wb').truncate(20 << 20); fs(f, 0, 40960, 16, 4, name=f'S{i + 1}', sn=f'1000000{i}')
    an = lambda i: [f'drive_add 0 if=none,id=d{i}{{0}},file={s[i - 1]},format=raw', f'device_add usb-storage,bus=hc.0,drive=d{i}{{0}},id=u{i}']; weg = lambda i: [f'device_del u{i}']
    f = lambda l, r: [x.format(r) for x in l]
    such = ['A:\\SUCH.COM', 'IF EXIST F:\\K1.TXT TYPE F:\\K1.TXT > COM1', 'ECHO . > COM1', 'IF EXIST G:\\K1.TXT TYPE G:\\K1.TXT > COM1', 'ECHO . > COM1', 'IF EXIST H:\\K1.TXT TYPE H:\\K1.TXT > COM1', 'ECHO # > COM1', 'ECHO HOST > COM1', 'PAUSE']
    d = lauf(n, ['USB.K32 /U:3 /L:F'], ['ECHO HOST > COM1', 'PAUSE'] + such * 5, [c], extra=['-device', 'usb-ehci,id=hc'], zeit=240,
             tun=[f(an(1), 'a'), f(an(2), 'a'), weg(1) + weg(2), f(an(2), 'b'), f(an(1), 'b') + f(an(3), 'a'), []])
    st = [[re.search(r'S\d', y).group() if re.search(r'S\d 1', y) else '-' for y in x.split('HOST')[-1].split('.')] for x in d.split('#')[:5]]
    ok(f'{n}: Buchstaben bleiben', st == [['S1', '-', '-'], ['S1', 'S2', '-'], ['-', '-', '-'], ['-', 'S2', '-'], ['S1', 'S2', 'S3']], st)

F = dict(ohnebios=ohnebios, zweifel=zweifel, bloecke=bloecke, usbblock=usbblock, sticks=sticks)
for x in sys.argv[1:] or F: F[x]()
sys.exit(1 if schlecht else 0)
