"""Umgebung zu test/datei32.py: Abbilder bauen, Kern starten, Protokoll lesen, Dateisystem beschaedigen."""
import os, struct, subprocess, sys
H = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); O = H + '/obj/datei32/'
os.environ['PATH'] += ':/usr/sbin'
V = 63 * 512
def boot(img, plan, ata=1, kern=1, exe=O + 'FSOP.EXE'):
    """Startdiskette mit FSOP als SHELL. KERN=Pfad nimmt einen anderen Kern (Gegenprobe mit einem alten Stand)."""
    env = dict(os.environ); env.pop('KERN32', None)
    if kern: env['KERN32'] = '1'
    ae = img + '.ae'; open(ae, 'w').write('@echo off\n')
    env['SHELLZEILE'] = ('DEVICE=A:\\RD2\\ATA.K32\r\n' if ata and kern else '') + 'LASTDRIVE=Z\r\nFILES=40\r\nSHELL=A:\\FSOP.EXE'
    env['FMT'] = '1440'; env['NUR'] = 'ATA.K32'
    subprocess.run(['bash', 'tools/mkdisk.sh', img, ae], cwd=H, env=env, check=True, stdout=subprocess.DEVNULL)
    p = img + '.ops'; open(p, 'w', newline='').write(''.join(x + '\r\n' for x in plan))
    for q, z in ((exe, 'FSOP.EXE'), (p, 'OPS.TXT')): subprocess.run(['mcopy', '-o', '-i', img, q, '::/' + z], check=True)
    if kern and os.environ.get('KERN'): subprocess.run(['bash', 'tools/kernauf.sh', os.path.abspath(img), os.path.abspath(os.environ['KERN'])], cwd=H, check=True)
def start(img, hds, zeit=300, extra=()):
    ser = img + '.ser'; open(ser, 'w').close()
    a = ['qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={img},format=raw,if=floppy,index=0', '-boot', 'a', '-serial', 'file:' + ser, '-device', 'isa-debug-exit,iobase=0xf4']
    for i, h in enumerate(hds): a += ['-drive', h if ',' in h else f'file={h},format=raw,if=ide,index={i}']
    p = subprocess.Popen(a + list(extra), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); um = 0
    try: p.wait(zeit)
    except subprocess.TimeoutExpired: um = 1; p.kill(); p.wait()
    return open(ser, 'rb').read().decode('latin-1').replace('\r', ''), um
def platte(f, mb, ft, spc, typ=None, extra=()):
    z = mb * 2048 // 1008; n = z * 1008; typ = typ or {12: 1, 16: 6, 32: 0xC}[ft]
    d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, typ, 15, 63 | ((z - 1) >> 8 & 3) << 6, (z - 1) & 255]) + struct.pack('<II', 63, n - 63); d[510:512] = b'\x55\xAA'
    with open(f, 'wb') as h: h.write(d); h.truncate(n * 512)
    subprocess.run(['mkfs.fat', '-F', str(ft), '-s', str(spc), '-h', '63', '-g', '16/63', '-i', '12345678', '--offset', '63', *extra, f, str((n - 63) // 2)], check=True, stdout=subprocess.DEVNULL)
def fsck(f, vor=63):
    t = f + '.fs'; subprocess.run(['dd', f'if={f}', f'of={t}', 'bs=512', f'skip={vor}', 'conv=sparse'], check=True, stderr=subprocess.DEVNULL)
    r = subprocess.run(['fsck.fat', '-n', '-v', t], capture_output=True, text=True); os.remove(t); return r.returncode, r.stdout + r.stderr
def erg(t):
    r = {}
    for l in t.split('\n'):
        i = l.find('@')
        if i >= 0:
            w = l[i + 1:].split()
            if len(w) >= 3 and w[0].isdigit(): r[int(w[0])] = (w[1], int(w[2]), w[3:])
    return r
class Bild:
    """FAT-Partition ab Sektor 63 zum gezielten Beschaedigen"""
    def __init__(s, f):
        s.f = f; s.b = bytearray(open(f, 'rb').read()); b = s.b; w = lambda o: struct.unpack_from('<H', b, V + o)[0]
        s.fat = V + w(14) * 512; s.fs = w(22) or struct.unpack_from('<I', b, V + 36)[0]; s.wz = s.fat + b[V + 16] * s.fs * 512; s.dat = s.wz + w(17) * 32; s.spc = b[V + 13]; s.nsec = w(19) or struct.unpack_from('<I', b, V + 32)[0]
        s.ncl = (s.nsec - (s.dat - V) // 512) // s.spc; s.ft = 32 if not w(22) else 16 if s.ncl >= 4085 else 12
    def cl(s, c): return s.dat + (c - 2) * s.spc * 512
    def setf(s, c, v, k=(0, 1)):
        for i in k: struct.pack_into('<I' if s.ft == 32 else '<H', s.b, s.fat + i * s.fs * 512 + c * (4 if s.ft == 32 else 2), v)
    def ent(s, wo, i, n, a, st, gr=0): struct.pack_into('<11sB8xHHHHI', s.b, wo + i * 32, n, a, st >> 16, 0x6000, 0x5C21, st & 0xFFFF, gr)
    def zu(s): open(s.f, 'wb').write(s.b); s.alt = bytes(s.b)
    def geaendert(s):
        n = open(s.f, 'rb').read(); g = {'MBR': (0, V), 'Startsektor': (V, s.fat), 'FAT': (s.fat, s.wz), 'Wurzel': (s.wz, s.dat), 'Daten': (s.dat, V + s.nsec * 512), 'hinten': (V + s.nsec * 512, len(n))}
        return {k for k, (a, e) in g.items() if n[a:e] != s.alt[a:e]}
