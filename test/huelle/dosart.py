"""dosart.py EMULATOR ARGUMENTE...: welches DOS dieser Aufruf startet (aus dem Startabbild gelesen). Ausgabe eine Zeile, z. B. RDKERN, FreeDOS-2046.
test/huelle steht bei test/voll.sh vorn im PATH; die Huellen schreiben das Ergebnis nach $DOSLISTE."""
import sys, os, struct, subprocess, re
W = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
def kern(f, o, name='KERNEL.SYS'):
    r = subprocess.run(['mtype', '-i', f'{f}@@{o}', '::/' + name], capture_output=True, env={**os.environ, 'MTOOLS_SKIP_CHECK': '1'})
    if r.returncode or not r.stdout: return None
    d = r.stdout
    if d[2:6] == b'RD2L': return kern(f, o, 'RDKERN.SYS')   # Lader (docs/KERN32.md)
    for n, t in (('out/RDKERN.SYS', 'RDKERN'), ('src/disk/fdkern/KERNEL.SYS', 'FreeDOS-2046'), ('src/disk/fdkern/F32/KERNEL.SYS', 'FreeDOS-2046-FAT32')):
        try:
            if open(os.path.join(W, n), 'rb').read() == d: return t
        except OSError: pass
    return 'RDKERN-anderer-Bau' if b'K32: ' in d else 'FreeDOS-Testkern'
def platte(f):                                       # MBR: aktive, sonst erste Partition
    try: d = open(f, 'rb').read(512)
    except OSError: return None
    p = [(d[446 + 16 * i], struct.unpack('<I', d[454 + 16 * i:458 + 16 * i])[0]) for i in range(4) if len(d) == 512 and d[450 + 16 * i]]
    p.sort(key=lambda x: -x[0]); return kern(f, p[0][1] * 512) if p else kern(f, 0)
def cd(f):                                           # El Torito: Lage des Diskettenabzugs
    d = open(f, 'rb'); d.seek(17 * 2048 + 0x47); k, = struct.unpack('<I', d.read(4)); d.seek(k * 2048 + 40); return kern(f, struct.unpack('<I', d.read(4))[0] * 2048)
def main(emu, a):
    if emu.startswith('dosbox'): return 'DOSBox-X' if emu == 'dosbox-x' else 'DOSBox'
    if emu == 'bochs':
        t = open(a[a.index('-f') + 1]).read(); m = re.search(r'^floppya:.*?=([^,\s]+)', t, re.M); return m and kern(m.group(1), 0)
    fl = []; hd = []; c = []; boot = ''
    for i, x in enumerate(a[:-1]):
        w = a[i + 1]
        if x == '-boot': boot = re.sub(r'^order=', '', w).split(',')[0]
        elif x == '-cdrom': c.append(w)
        elif x in ('-fda', '-hda'): (fl if x == '-fda' else hd).append(w)
        elif x == '-drive':
            o = dict(p.split('=', 1) for p in w.split(',') if '=' in p); f = o.get('file')
            if not f: continue
            if o.get('media') == 'cdrom': c.append(f)
            elif o.get('if') == 'floppy': (fl.insert(0, f) if o.get('index', '0') == '0' else fl.append(f))
            elif o.get('if') == 'none' and re.search(r'-device floppy\S*drive=' + re.escape(o.get('id', '?')), ' '.join(a)): fl.append(f)
            else: hd.append(f)
    for b in boot or 'ca':
        for f in {'a': fl[:1], 'c': hd[:1], 'd': c[:1]}.get(b, []):
            k = kern(f, 0) if b == 'a' else platte(f) if b == 'c' else cd(f)
            if k: return k
    return None
try: print(main(sys.argv[1], sys.argv[2:]) or 'unbekannt')
except Exception: print('unbekannt')
