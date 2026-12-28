#!/usr/bin/env python3
"""Datentraeger pruefen an beschaedigten Dateisystemen, aufgerufen von test/dpruef.sh. dpruef.py [FALL...]
Nach jedem Lauf (pruefen, reparieren, pruefen) muss am Host der Inhalt jeder lebenden Datei stimmen. ALTBAU=Ordner nimmt DPRUEF.EXE und
RDDISK.MOD von dort (Gegenprobe). Mit KERN32=1 auf dem 32-Bit-Kern, sonst auf FreeDOS."""
import os, shutil, struct, subprocess, sys
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); O = H + '/obj/dpruef%s/' % ('_alt' if os.environ.get('ALTBAU') else ''); os.makedirs(O, exist_ok=True)
os.environ['PATH'] += ':/usr/sbin'; os.environ['MTOOLS_SKIP_CHECK'] = '1'
schlecht = 0; ALT = os.environ.get('ALTBAU')
def ok(t, g, zusatz=''):
    global schlecht; print(('ok     ' if g else 'FEHLER ') + t + ('' if g else f'  {zusatz}'), flush=True); schlecht += not g
def sh(*a, **k): return subprocess.run(a, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **k)
class Fat:
    """Abbild oder Partition ab Sektor vor, gelesen und geaendert ueber die Datei (Platten sind duenn belegt)"""
    def __init__(s, f, vor=0):
        s.f = open(f, 'r+b'); s.v = vor * 512; b = s.lies(0, 512); w = lambda o: struct.unpack_from('<H', b, o)[0]; d = lambda o: struct.unpack_from('<I', b, o)[0]
        s.spc = b[13]; s.nf = b[16]; s.fs = w(22) or d(36); s.fat = w(14); s.wz = s.fat + s.nf * s.fs; s.wn = w(17); s.dat = s.wz + s.wn // 16; s.ncl = ((w(19) or d(32)) - s.dat) // s.spc
        s.ft = 32 if not w(22) else 16 if s.ncl >= 4085 else 12; s.wcl = d(44) if s.ft == 32 else 0; s.neu()
    def neu(s): s.tab = [bytearray(s.lies(s.fat + i * s.fs, s.fs * 512)) for i in range(s.nf)]
    def lies(s, sek, n): s.f.seek(s.v + sek * 512); return s.f.read(n)
    def schreib(s, sek, b): s.f.seek(s.v + sek * 512); s.f.write(b); s.f.flush()
    def g(s, c, k=0):
        t = s.tab[k]
        if s.ft == 12: x = struct.unpack_from('<H', t, c * 3 // 2)[0]; x = x >> 4 if c & 1 else x & 0xFFF; return x | 0x0FFFF000 if x >= 0xFF7 else x
        if s.ft == 16: x = struct.unpack_from('<H', t, c * 2)[0]; return x | 0x0FFF0000 if x >= 0xFFF7 else x
        return struct.unpack_from('<I', t, c * 4)[0] & 0x0FFFFFFF
    def st(s, c, v, wo=(0, 1)):
        for k in wo:
            t = s.tab[k]
            if s.ft == 12: o = c * 3 // 2; x = struct.unpack_from('<H', t, o)[0]; struct.pack_into('<H', t, o, (x & 15) | (v & 0xFFF) << 4 if c & 1 else (x & 0xF000) | v & 0xFFF)
            elif s.ft == 16: struct.pack_into('<H', t, c * 2, v & 0xFFFF)
            else: struct.pack_into('<I', t, c * 4, v)
            s.schreib(s.fat + k * s.fs, t)
    def sek(s, c): return s.dat + (c - 2) * s.spc
    def kette(s, c):
        r = []
        while 2 <= c < s.ncl + 2 and len(r) <= s.ncl: r.append(c); c = s.g(c)
        return r
    def ordner(s, c):
        if not c and s.ft != 32: return s.lies(s.wz, s.wn * 32)
        return b''.join(s.lies(s.sek(k), s.spc * 512) for k in s.kette(c or s.wcl))
    def baum(s, c=0, p='', tief=0):
        """alle Dateien: Pfad -> (Startcluster, Inhalt); Ordner -> (Start, None)"""
        r = {}; b = s.ordner(c)
        for i in range(0, len(b), 32):
            e = b[i:i + 32]
            if not e[0]: break
            if e[0] in (0xE5, 0x2E) or e[11] & 8: continue
            n = p + '/' + e[:8].decode('latin-1').strip() + ('.' + e[8:11].decode('latin-1').strip()).rstrip('.'); a = struct.unpack_from('<H', e, 26)[0] | (struct.unpack_from('<H', e, 20)[0] << 16 if s.ft == 32 else 0); g = struct.unpack_from('<I', e, 28)[0]
            if e[11] & 16:
                r[n] = (a, None)
                if tief < 100 and a: r.update(s.baum(a, n, tief + 1))
            else: r[n] = (a, b''.join(s.lies(s.sek(k), s.spc * 512) for k in s.kette(a))[:g])
        return r
    def verm(s, an=None):
        """Vermerk "sauber beendet" (FAT[1]); an 0/1: in allen FATs setzen"""
        o, m = (3, 0x80) if s.ft == 16 else (7, 8)
        if an is not None:
            for k in range(s.nf): s.tab[k][o] = s.tab[k][o] | m if an else s.tab[k][o] & ~m; s.schreib(s.fat + k * s.fs, s.tab[k])
        return [bool(t[o] & m) for t in s.tab]
    def eintrag(s, name):
        """Sektor und Versatz eines Eintrags der Wurzel"""
        for q in [s.sek(k) + i for k in s.kette(s.wcl) for i in range(s.spc)] if s.ft == 32 else range(s.wz, s.dat):
            i = s.lies(q, 512).find(name)
            if i >= 0 and not i % 32: return q, i
def diskette(f, kb=360): open(f, 'wb').truncate(kb * 1024); sh('mformat', '-f', str(kb), '-v', 'PRUEF', '-i', f, '::')
def platte(f, mb, ft, spc):
    z = mb * 2048 // 1008; n = z * 1008; d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, {16: 6, 32: 0xC}[ft], 15, 63 | (min(z - 1, 1023) >> 8) << 6, min(z - 1, 1023) & 255]) + struct.pack('<II', 63, n - 63); d[510:] = b'\x55\xAA'
    with open(f, 'wb') as h: h.write(d); h.truncate(n * 512)
    sh('mkfs.fat', '-F', str(ft), '-s', str(spc), '-h', '63', '-g', '16/63', '--offset', '63', f, str((n - 63) // 2))
def fuellen(wo, tief=3, name='ORDNER{:02}', n=1):
    p = '::'; q = O + 'inhalt.txt'
    for i in range(tief):
        p += '/' + name.format(i); sh('mmd', '-i', wo, p)
        if i % n == n - 1: open(q, 'wb').write((p.encode() + b' ') * 60); sh('mcopy', '-i', wo, q, p + '/D%d.TXT' % i)
    sh('mcopy', '-i', wo, H + '/tools/budget.txt', p + '/WICHTIG.TXT')
def lauf(n, b, hd=0, zeit=100, konf='', prog='DPRUEF.EXE T {}:', ro=0, heim=0):
    img = O + n + '.img'; ser = O + n + '.ser'; ae = O + n + '.ae'; lw = 'C' if hd else 'B'
    open(ae, 'w').write('@echo off\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\' + prog.format(lw, lw) + '\nA:\\FDAPM.COM POWEROFF\n')
    s = [l.split()[0] for l in open(H + '/tools/budget.txt', encoding='latin-1') if len(l.split()) > 3 and l.split()[3] == 'S']
    env = dict(os.environ, NUR=' '.join(s + ['DPRUEF.EXE', 'RDDISK.MOD', 'DOPPFMT.EXE', 'ATA.K32']), FMT='1440')
    if os.environ.get('KERN32') and hd != 2: env['SHELLZEILE'] = 'DEVICE=A:\\RD2\\ATA.K32\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P'
    subprocess.run(['bash', 'tools/mkdisk.sh', img, ae], cwd=H, env=env, check=True, stdout=subprocess.DEVNULL)
    if heim:
        w = b + '@@32256'; sh('mcopy', '-s', '-i', img, '::/RD2', O); sh('mcopy', '-s', '-i', w, O + 'RD2', '::/'); shutil.rmtree(O + 'RD2')
        open(ae, 'w').write('@echo off\nC:\nC:\\RD2\\RD2.EXE /NOMAUS /VGA C:\\RD2\\DPRUEF.EXE T C:\nA:\\FDAPM.COM POWEROFF\n'); sh('mcopy', '-o', '-i', img, ae, '::/AUTOEXEC.BAT')
    if ALT: sh('mcopy', '-o', '-i', img, ALT + '/DPRUEF.EXE', ALT + '/RDDISK.MOD', '::/RD2/')
    d = f'file={b},format=raw,if=' + ('ide,index=0,werror=report,rerror=report' if hd else 'floppy,index=1') + (',readonly=on' if ro else '')
    if konf: open(O + n + '.conf', 'w').write(konf); d = d.replace('file=', f'file=blkdebug:{O + n}.conf:')
    open(ser, 'w').close(); um = subprocess.run(['timeout', '-k', '5', str(zeit), 'qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={img},format=raw,if=floppy,index=0', '-drive', d, '-boot', 'a', '-serial', 'file:' + ser], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
    t = open(ser, encoding='cp437').read().replace('\r', ''); ok(f'{n}: laeuft durch', not um and 'Test fertig' in t, t[-300:]); return t
def fall(n, f, vor, was, frei, bleibt=(), hd=0, fehlt=(), **k):
    """was: Texte im Protokoll; frei: diese Cluster muessen danach frei sein; bleibt: diese belegt; sonst darf sich an der FAT nichts aendern"""
    a = Fat(f, vor); vorher = a.baum(); fat0 = [a.g(c) for c in range(2, a.ncl + 2)]; a.f.close(); t = lauf(n, f, hd, **k); a = Fat(f, vor); nach = a.baum()
    ok(f'{n}: alle {len(vorher)} Dateien und Ordner unversehrt', vorher == nach, [x for x in vorher if vorher[x] != nach.get(x)])
    x = [c for c in range(2, a.ncl + 2) if fat0[c - 2] and not a.g(c)]; ok(f'{n}: genau die verlorenen Cluster frei', x == sorted(frei), x[:20]); ok(f'{n}: Meldungen', all(w in t for w in was) and not any(w in t for w in fehlt), [l for l in t.split('\n') if 'DPRUEF' in l or 'uster' in l][-12:]); return t, a
def funde(t): return [int(l.split()[-1], 16) for l in t.split('\n') if 'DPRUEF: Funde' in l]

def tief():
    f = O + 'tief_b.img'; diskette(f); fuellen(f, 14); Fat(f).st(301, 0xFFF); t, a = fall('tief', f, 0, ['Verlorene Cluster: 1'], [301]); ok('tief: genau ein Fund, danach keiner', funde(t)[-1:] == [0] and funde(t)[0] == 1, funde(t))
def ebenen():
    f = O + 'ebenen_b.img'; diskette(f); fuellen(f, 70, 'E', 7); Fat(f).st(301, 0xFFF); fall('ebenen', f, 0, ['Baum unvollstaendig'], [], fehlt=['Verlorene Cluster'])
def kreis():
    f = O + 'kreis_b.img'; diskette(f); fuellen(f, 2); a = Fat(f); a.st(2, 300); a.st(300, 2); a.st(310, 0xFFF)
    for i, c in enumerate((2, 300)):
        b = bytearray(a.lies(a.sek(c), 1024))
        for k in range(32):
            if not b[k * 32]: struct.pack_into('<11sB20x', b, k * 32, b'K%07dTXT' % (c * 100 + k), 0x20)
        a.schreib(a.sek(c), b)
    a.f.close(); fall('kreis', f, 0, ['Querverweis', 'Baum unvollstaendig'], [])
def rueck():
    """Unterordner zeigt auf den Ordner darueber"""
    f = O + 'rueck_b.img'; diskette(f); fuellen(f, 2); a = Fat(f); s = a.sek(2); b = bytearray(a.lies(s, 1024)); i = b.find(b'ORDNER01'); struct.pack_into('<H', b, i + 26, 2); a.schreib(s, b); a.f.close(); fall('rueck', f, 0, ['Querverweis', 'Baum unvollstaendig'], [])
def null():
    f = O + 'null.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256'); a = Fat(f, 63); q, i = a.eintrag(b'ORDNER00'); b = bytearray(a.lies(q, 512)); struct.pack_into('<H', b, i + 26, 0); a.schreib(q, b); a.f.close(); fall('null', f, 63, ['Baum unvollstaendig'], [], hd=1)
def falsch():
    """Ordnereintrag zeigt mitten in eine Datei"""
    f = O + 'falsch.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256'); sh('mcopy', '-i', f + '@@32256', H + '/tools/budget.txt', '::/B.TXT'); a = Fat(f, 63); c = a.baum()['/B.TXT'][0] + 1
    q, i = a.eintrag(b'ORDNER00'); b = bytearray(a.lies(q, 512)); struct.pack_into('<H', b, i + 26, c); a.schreib(q, b); a.f.close(); fall('falsch', f, 63, ['Baum unvollstaendig'], [], hd=1)
def ende():
    f = O + 'ende.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256'); a = Fat(f, 63); c = a.ncl - 1
    for x, y in ((500, 501), (501, c), (c, 0xFFFF)): a.st(x, y)
    a.f.close(); t, a = fall('ende', f, 63, ['Verlorene Cluster: 3'], [500, 501, c], hd=1); ok('ende: FATs gleich', a.tab[0] == a.tab[1])
def lesefehler():
    f = O + 'lese.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256', 4); a = Fat(f, 63); a.st(500, 0xFFFF); c = a.baum()['/ORDNER00/ORDNER01'][0]; s = 63 + a.sek(c); a.f.close(); v = open(f, 'rb').read()
    fall('lesefehler', f, 63, ['nicht lesbar', 'Baum unvollstaendig'], [], hd=1, konf=f'[inject-error]\nevent = "read_aio"\nerrno = "5"\nsector = "{s}"\n'); ok('lesefehler: Platte unveraendert', v == open(f, 'rb').read())
def fatfehler():
    """ein Sektor beider FATs unlesbar"""
    f = O + 'fatf.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256', 4); a = Fat(f, 63); a.st(500, 0xFFFF); s = 63 + a.fat; n = a.fs; a.f.close(); v = open(f, 'rb').read()
    fall('fatfehler', f, 63, ['Baum unvollstaendig'], [], hd=1, konf=''.join(f'[inject-error]\nevent = "read_aio"\nerrno = "5"\nsector = "{s + k * n + 3}"\n' for k in (0, 1))); ok('fatfehler: Platte unveraendert', v == open(f, 'rb').read())
def fat32():
    f = O + 'f32.hd'; platte(f, 40, 32, 1); fuellen(f + '@@32256', 14); a = Fat(f, 63)
    for x, y in ((60000, 60001), (60001, 0x0FFFFFFF), (70000, 0xF0000000 | 0x0FFFFFFF)): a.st(x, y)
    a.f.close(); t, a = fall('fat32', f, 63, ['Verlorene Cluster: 3'], [60000, 60001, 70000], hd=1); ok('fat32: danach keine Funde', funde(t)[-1:] == [0], funde(t)); ok('fat32: obere 4 Bits bleiben', a.tab[0][280000:280004] == b'\0\0\0\xF0', a.tab[0][280000:280004])
    i = a.lies(1, 512); ok('fat32: freier Platz in FSINFO richtig', struct.unpack_from('<I', i, 488)[0] == sum(not a.g(c) for c in range(2, a.ncl + 2)), struct.unpack_from('<I', i, 488)); a.f.close()
    p = O + 'f32.teil'; sh('dd', 'if=' + f, 'of=' + p, 'bs=512', 'skip=63', 'conv=sparse'); r = subprocess.run(['fsck.fat', '-n', p], capture_output=True, text=True); os.remove(p); ok('fat32: fsck ohne Befund', not r.returncode, r.stdout[-300:])
def fenster():
    """mehr Cluster, als die Merkliste fasst: mehrere Durchgaenge"""
    f = O + 'fen.hd'; platte(f, 260, 32, 1); w = f + '@@32256'; fuellen(w, 3); a = Fat(f, 63); i = bytearray(a.lies(1, 512)); struct.pack_into('<I', i, 492, 450000); a.schreib(1, i); a.f.close(); sh('mmd', '-i', w, '::/OBEN'); sh('mcopy', '-i', w, H + '/tools/budget.txt', '::/OBEN/HOCH.TXT')
    a = Fat(f, 63); ok('fenster: Datei liegt hinter dem ersten Fenster', a.baum()['/OBEN/HOCH.TXT'][0] > 400000 and a.ncl > 480000, a.ncl); a.st(300000, 480000); a.st(480000, 0x0FFFFFFF); a.f.close(); t, a = fall('fenster', f, 63, ['Verlorene Cluster: 2'], [300000, 480000], hd=1, zeit=300); ok('fenster: danach keine Funde', funde(t)[-1:] == [0], funde(t))
def spiegel():
    """FAT32, nur die zweite FAT gilt: die erste ist alt"""
    f = O + 'spie.hd'; platte(f, 40, 32, 1); fuellen(f + '@@32256', 3); a = Fat(f, 63); b = bytearray(a.lies(0, 512)); struct.pack_into('<H', b, 40, 0x81); a.schreib(0, b); a.st(60000, 0x0FFFFFFF, (1,)); alt = bytearray(a.fs * 512); a.schreib(a.fat, alt); a.f.close()
    t = lauf('spiegel', f, 1); a = Fat(f, 63); ok('spiegel: verlorener Cluster in der gueltigen FAT frei, sonst nichts', 'Verlorene Cluster: 1' in t and funde(t)[-1:] == [0] and not a.g(60000, 1) and a.tab[0] == alt, funde(t))
def offen():
    f = O + 'offen_b.img'; diskette(f); fuellen(f, 2); Fat(f).st(301, 0xFFF); v = open(f, 'rb').read(); t = lauf('offen', f, prog='DOPPFMT.EXE O{}:\\ORDNER00\\D0.TXT DPRUEF.EXE T {}:'); ok('offen: bei offener Datei nichts geaendert', 'Dateien offen' in t and v == open(f, 'rb').read(), t[-300:])
def heim():
    """RD2 laeuft von der geprueften Platte: seine eigenen Dateien stehen der Reparatur nicht im Weg"""
    f = O + 'heim.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256'); Fat(f, 63).st(9000, 0xFFFF); t = lauf('heim', f, 1, heim=1); ok('heim: repariert', 'Dateien offen' not in t and 'DPRUEF: repariert' in t and funde(t)[-1:] == [0] and not Fat(f, 63).g(9000), t[-400:])
def schutz():
    f = O + 'schutz_b.img'; diskette(f); fuellen(f, 2); Fat(f).st(301, 0xFFF); t = lauf('schutz', f, ro=1); ok('schutz: Schreibfehler gemeldet', 'DPRUEF: Schreibfehler' in t and 'DPRUEF: repariert' not in t, t[-300:])
def verschieden():
    """FAT 1 mit unterbrochener Kette, FAT 2 heil: keine von beiden anfassen"""
    f = O + 'versch_b.img'; diskette(f); fuellen(f, 2); a = Fat(f); c = a.baum()['/ORDNER00/ORDNER01/WICHTIG.TXT'][0]; a.st(c + 3, 0, (0,)); a.f.close(); v = open(f, 'rb').read(); t = lauf('verschieden', f); ok('verschieden: FAT 1 beschaedigt, nichts geaendert', 'Kette unterbrochen' in t and v == open(f, 'rb').read(), t[-300:])
def lfn(kurz, name):
    """Eintraege eines langen Namens zu den 11 Zeichen kurz"""
    p = 0
    for c in kurz: p = ((p & 1) << 7 | p >> 1) + c & 255
    u = name.encode('utf-16-le') + b'\0\0'; n = (len(u) + 25) // 26 if len(u) % 26 else len(u) // 26; u = u.ljust(n * 26, b'\xFF'); r = []
    for i in range(n, 0, -1): t = u[i * 26 - 26:i * 26]; r.append(bytes([i | (0x40 if i == n else 0)]) + t[:10] + b'\x0F\0' + bytes([p]) + t[10:22] + b'\0\0' + t[22:])
    return r
def fsckrein(f, n):
    p = O + n + '.teil'; sh('dd', 'if=' + f, 'of=' + p, 'bs=512', 'skip=63', 'conv=sparse'); r = subprocess.run(['fsck.fat', '-n', p], capture_output=True, text=True); os.remove(p); return not r.returncode, r.stdout[-300:]
def doppelt(ft, anders=0):
    """Stromausfall beim Verschieben: D0.TXT steht auch in ORDNER01, dort mit langem Namen ueber die Sektorgrenze; anders: die Laengen weichen ab, dann darf nichts geschehen"""
    n = f'doppelt{ft}' + ('x' if anders else ''); f = O + n + '.hd'; platte(f, 40 if ft == 32 else 20, ft, 2 if ft == 16 else 1); w = f + '@@32256'; fuellen(w); a = Fat(f, 63); b0 = a.baum(); d, i = b0['/ORDNER00'][0], b0['/ORDNER00/ORDNER01'][0]
    o = a.ordner(d); k = o.index(b'D0      TXT'); neu = bytearray(o[k:k + 32]); neu[:11] = b'NEUDA   TXT'
    if anders: struct.pack_into('<I', neu, 28, 100)
    if ft == 32:                                  # der Ordner bekommt einen zweiten Cluster, damit es eine Grenze gibt
        c = next(c for c in range(2, a.ncl) if not a.g(c)); a.st(i, c); a.st(c, 0x0FFFFFFF); a.schreib(a.sek(c), bytes(512))
    o = bytearray(a.ordner(i)); ende_ = next(x for x in range(0, len(o), 32) if not o[x]); l = lfn(neu[:11], 'Ein recht langer Name fuer die Datei.txt'); assert len(l) == 4 and ende_ < 13 * 32
    for x in range(ende_, 13 * 32, 32): o[x:x + 32] = b'\xE5' + b'WEG    TXT' + bytes(21)
    o[13 * 32:18 * 32] = b''.join(l) + neu; [a.schreib(a.sek(c) + x, bytes(o[(m * a.spc + x) * 512:][:512])) for m, c in enumerate(a.kette(i)) for x in range(a.spc)]
    a.st(9000, 0xFFFF if ft == 16 else 0x0FFFFFFF); a.verm(0); vor = a.baum(); a.f.close(); roh = open(f, 'rb').read(); assert '/ORDNER00/ORDNER01/NEUDA.TXT' in vor; t = lauf(n, f, 1); a = Fat(f, 63); nach = a.baum()
    if anders: ok(f'{n}: kein Verschiebestand, beide Eintraege bleiben, weiter unsauber', nach == vor and 'Querverweis' in t and 'Doppelter Eintrag' not in t and not any(a.verm()), funde(t)); return
    del vor['/ORDNER00/ORDNER01/NEUDA.TXT']; ok(f'{n}: ein Eintrag weg, alle Inhalte da', nach == vor, sorted(set(nach) ^ set(vor))); ok(f'{n}: gemeldet, danach keine Funde', 'Doppelter Eintrag, gleiche Datei: C:\\ORDNER00\\ORDNER01\\NEUDA.TXT' in t and 'Querverweis' not in t and funde(t) and funde(t)[0] == 2 and funde(t)[-1] == 0, t[-400:])
    ok(f'{n}: in allen FATs sauber vermerkt', all(a.verm()) and a.tab[0] == a.tab[1] and not a.g(9000), a.verm()); ok(f'{n}: fsck ohne Befund, auch kein Rest des langen Namens', *fsckrein(f, n))
def doppelt16(): doppelt(16)
def doppelt32(): doppelt(32)
def anders(): doppelt(16, 1)
def doppeltw(rueck=0):
    """doppelter Eintrag, dessen Kette ueber das Fenster der Merkliste reicht (393216 Cluster): nur als doppelt gemeldet. rueck: sie faengt am Ende der Platte an
    und geht vorn weiter, dazu ein verlorener Cluster und eine abweichende FAT 2: alles in einem Lauf behoben"""
    n = 'doppeltr' if rueck else 'doppeltw'; f = O + n + '.hd'; platte(f, 260, 32, 1); w = f + '@@32256'; fuellen(w, 2); a = Fat(f, 63); i = bytearray(a.lies(1, 512)); struct.pack_into('<I', i, 492, (a.ncl + 2 if rueck else 393216) - 60); a.schreib(1, i); a.f.close()
    open(O + 'q', 'wb').write(os.urandom(60000)); sh('mcopy', '-i', w, O + 'q', '::/A.DAT'); a = Fat(f, 63); b0 = a.baum(); k = a.kette(b0['/A.DAT'][0]); d = b0['/ORDNER00'][0]; assert k[-1] < 1000 < 393218 < k[0] if rueck else k[0] < 393216 + 2 <= k[-1]
    o = a.ordner(0); e = o.index(b'A       DAT'); e = b'A2      DAT' + bytes(o[e + 11:e + 32]); o = a.ordner(d); x = next(x for x in range(0, len(o), 32) if not o[x]); o = bytearray(o[x // 512 * 512:][:512]); o[x % 512:x % 512 + 32] = e; a.schreib(a.sek(a.kette(d)[x // 512]), bytes(o))
    if rueck: a.st(300000, 0x0FFFFFFF); a.st(300500, 0x0FFFFFFF, (1,))
    a.verm(0); vor = a.baum(); a.f.close(); t = lauf(n, f, 1, zeit=300); a = Fat(f, 63); nach = a.baum(); del vor['/A.DAT']   # der Ordner kommt zuerst dran
    ok(f'{n}: ein Eintrag weg, alle Inhalte da, sauber vermerkt', nach == vor and all(a.verm()), sorted(set(nach) ^ set(vor))); ok(f'{n}: als doppelt gemeldet, kein Querverweis, danach keine Funde', 'Doppelter Eintrag' in t and 'Querverweis' not in t and funde(t)[-1] == 0, funde(t)); ok(f'{n}: fsck ohne Befund', *fsckrein(f, n))
def doppeltr(): doppeltw(1)
def unsauber():
    """nur der Vermerk fehlt, in der zweiten FAT nicht: kein Fund, danach sauber, sonst aendert sich nichts"""
    f = O + 'unsauber.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256'); v = open(f, 'rb').read(); a = Fat(f, 63); a.verm(0); a.tab[1][3] |= 0x80; a.schreib(a.fat + a.fs, a.tab[1]); a.f.close(); t = lauf('unsauber', f, 1)
    ok('unsauber: kein Fund, sauber vermerkt, sonst unveraendert', set(funde(t)) == {0} and 'DPRUEF: sauber vermerkt' in t and v == open(f, 'rb').read(), t[-300:])
    if os.environ.get('KERN32'): ok('unsauber: der Kern meldet es beim Start', 'K32: C: nicht sauber beendet' in t)
def unoffen():
    """dasselbe mit einer offenen Datei: der Vermerk bleibt weg"""
    f = O + 'unoffen.hd'; platte(f, 20, 16, 2); fuellen(f + '@@32256'); a = Fat(f, 63); a.verm(0); a.f.close(); v = open(f, 'rb').read(); t = lauf('unoffen', f, 1, prog='DOPPFMT.EXE O{}:\\ORDNER00\\D0.TXT DPRUEF.EXE T {}:'); ok('unoffen: nichts geaendert', 'Dateien offen' in t and v == open(f, 'rb').read(), t[-300:])
def anker():
    """Kreis in FAT 1, den die Schleifenbremse zuerst bemerkt (Einstieg an zweiter Stelle), FAT 2 heil: gemeldet, nichts geaendert"""
    f = O + 'anker_b.img'; diskette(f); fuellen(f, 2); a = Fat(f); k = a.kette(a.baum()['/ORDNER00/ORDNER01/WICHTIG.TXT'][0]); a.st(k[1], k[1], (0,)); [a.st(c, 0, (0,)) for c in k[2:]]; a.f.close(); v = open(f, 'rb').read(); t = lauf('anker', f)
    ok('anker: Kreis gemeldet, heile FAT 2 nicht ueberschrieben', 'Querverweis' in t and 'Kopien bleiben' in t and v == open(f, 'rb').read(), t[-300:])
def fremd():
    """eine fremde Kette laeuft in den Anfang zweier gleicher Eintraege: keiner davon darf geloescht werden"""
    f = O + 'fremd_b.img'; diskette(f); q = O + 'q'
    for n, g in (('X.DAT', 1500), ('A.DAT', 1500)): open(q, 'wb').write(os.urandom(g)); sh('mcopy', '-i', f, q, '::/' + n)
    a = Fat(f); b = a.baum(); a.st(a.kette(b['/X.DAT'][0])[-1], b['/A.DAT'][0]); w = bytearray(a.lies(a.wz, 512)); i = w.index(b'A       DAT'); w[i + 32:i + 64] = b'B' + w[i + 1:i + 32]; a.schreib(a.wz, w); vor = a.baum(); a.f.close(); t = lauf('fremd', f); nach = Fat(f).baum()
    ok('fremd: beide Eintraege bleiben, Querverweis gemeldet', nach == vor and len(nach) == 3 and 'Querverweis' in t and 'Doppelter Eintrag' not in t, sorted(nach))
def voll16():
    """FAT16 mit 65524 Clustern: Clusternummern ab FFF0h sind gueltig, eine Datei dort bleibt heil"""
    f = O + 'voll16.hd'; n = 1 + 2 * 256 + 32 + 65524; d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, 6, 15, 63, 65]) + struct.pack('<II', 63, n); d[510:] = b'\x55\xAA'
    with open(f, 'wb') as h: h.write(d); h.truncate((n + 63 + 1007) // 1008 * 1008 * 512)
    p = f + '.teil'; open(p, 'wb').truncate(n * 512); sh('mformat', '-i', p, '-c', '1', '-T', str(n), '-h', '16', '-s', '63', '-H', '63', '-r', '32', '-d', '2', '::'); sh('dd', 'if=' + p, 'of=' + f, 'bs=512', 'seek=63', 'conv=notrunc,sparse'); os.remove(p); fuellen(f + '@@32256')
    a = Fat(f, 63); assert a.ncl == 65524, a.ncl; i = bytearray(a.lies(a.wz, 512)); x = next(x for x in range(0, 512, 32) if not i[x]); e = bytearray(32); e[:12] = b'LETZTE  DAT '; struct.pack_into('<HI', e, 26, 65519, 1500); i[x:x + 32] = e; a.schreib(a.wz, bytes(i))
    a.st(65519, 65520); a.st(65520, 65521); a.st(65521, 0xFFFF); [a.schreib(a.sek(c), bytes([c & 255]) * 512) for c in (65519, 65520, 65521)]; vor = a.baum(); a.f.close(); v = open(f, 'rb').read(); t = lauf('voll16', f, 1)
    ok('voll16: kein Fund, nichts geaendert', set(funde(t)) == {0} and v == open(f, 'rb').read() and len(vor['/LETZTE.DAT'][1]) == 1500, (funde(t), t[-300:]))
ALLE = [anker, fremd, voll16, doppelt16, doppelt32, doppeltw, doppeltr, anders, unsauber, unoffen, tief, ebenen, kreis, rueck, null, falsch, ende, lesefehler, fatfehler, fat32, fenster, spiegel, offen, heim, schutz, verschieden]
if __name__ == '__main__':
    for fn in [x for x in ALLE if x.__name__ in sys.argv[1:]] or ALLE: fn()
    sys.exit(schlecht != 0)
