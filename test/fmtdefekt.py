#!/usr/bin/env python3
"""RDFORMAT auf Datentraegern mit defekten Sektoren und bei offenen Dateien, aufgerufen von test/format.sh. fmtdefekt.py [FALL...]
Am Host wird geprueft, dass jeder Cluster mit einem defekten Sektor gesperrt ist. ALTBAU=Ordner nimmt RDFORMAT.EXE und RDDISK.MOD von dort."""
import os, shutil, struct, subprocess, sys, time
sys.argv, WAHL = [sys.argv[0], 'keiner'], sys.argv[1:]
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, H + '/test')
q = open(H + '/test/dpruef.py', encoding='utf-8').read().split('def tief():')[0]; exec(compile(q.replace("/obj/dpruef", "/obj/fmtdef"), H + '/test/dpruef.py', 'exec'))   # Fat, diskette, platte, fuellen, ok, sh
os.makedirs('/tmp', exist_ok=True)
class Lauf:
    def __init__(s, n, f, defekt=(), hd=0, prog='RDFORMAT.EXE {}:', spt=0, stur=0, wr=0):
        s.n = n; s.ser = O + n + '.ser'; s.sock = f'/tmp/fmtd_{n}{"a" if ALT else ""}.sock'; img = O + n + '.img'; ae = O + n + '.ae'; lw = 'C' if hd else 'B'
        open(ae, 'w').write('@echo off\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\' + prog.format(lw, lw) + '\nA:\\FDAPM.COM POWEROFF\n')
        l = [x.split()[0] for x in open(H + '/tools/budget.txt', encoding='latin-1') if len(x.split()) > 3 and x.split()[3] == 'S']
        env = dict(os.environ, NUR=' '.join(l + ['RDFORMAT.EXE', 'RDDISK.MOD', 'DOPPFMT.EXE', 'ATA.K32']), FMT='1440')
        if os.environ.get('KERN32'): env['SHELLZEILE'] = 'DEVICE=A:\\RD2\\ATA.K32\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P'
        subprocess.run(['bash', 'tools/mkdisk.sh', img, ae], cwd=H, env=env, check=True, stdout=subprocess.DEVNULL)
        if ALT: sh('mcopy', '-o', '-i', img, ALT + '/RDFORMAT.EXE', ALT + '/RDDISK.MOD', '::/RD2/')
        if spt:                                   # Diskette: der Haken an INT 13h meldet die Fehler
            sh('nasm', '-f', 'bin', f'-dSPT={spt}', f'-dSTUR={stur}', '-dTAB=' + ','.join(map(str, defekt or [65535])), '-o', O + n + '.com', H + '/test/k32/FEHL13.ASM'); defekt = ()
            sh('mcopy', '-i', img, O + n + '.com', '::/FEHL13.COM'); a = open(ae).read(); open(ae, 'w').write('@echo off\r\nA:\\FEHL13.COM\r\n' + a[10:].replace('\n', '\r\n')); sh('mcopy', '-o', '-i', img, ae, '::/AUTOEXEC.BAT')
        open(O + n + '.conf', 'w').write(''.join(f'[inject-error]\nevent = "{"write" if wr else "read"}_aio"\nerrno = "5"\nsector = "{x}"\n' for x in defekt))
        d = f'file={"blkdebug:" + O + n + ".conf:" if defekt else ""}{f},format=raw,if=' + ('ide,index=0,cache=unsafe,werror=report,rerror=report' if hd else 'floppy,index=1')
        open(s.ser, 'w').close(); s.q = subprocess.Popen(['timeout', '-k', '5', '500', 'qemu-system-i386', '-cpu', 'pentium', '-m', '8', '-display', 'none', '-no-reboot', '-drive', f'file={img},format=raw,if=floppy,index=0', '-drive', d, '-boot', 'a', '-serial', 'file:' + s.ser, '-monitor', f'unix:{s.sock},server,nowait'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    def t(s): return open(s.ser, encoding='cp437').read().replace('\r', '')
    def warte(s, w, zeit=60):
        for i in range(zeit * 5):
            for x in w:
                if x in s.t(): return x
            if s.q.poll() is not None: break
            time.sleep(.2)
        return ''
    def Q(s, *a): subprocess.run(['timeout', '20', 'python3', H + '/test/qemu/qmon.py', *a], env=dict(os.environ, QMON=s.sock), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    def zu(s): s.Q('quit'); s.q.wait(); [os.remove(p) for p in (s.sock,) if os.path.exists(p)]
    def formatiere(s, hd, zeit=300, schnell=0):
        """vollstaendig (nicht schnell), bis fertig oder Fehler; liefert, womit es endete"""
        if not s.warte(['RDFORMAT: bereit']): return s.t()[-300:]
        time.sleep(3); s.Q(*(['sendkey alt-s', 'sleep0.3'] if hd and not schnell else []), 'sendkey ret')
        if hd: s.warte(['Meldung 22', 'Meldung 42'], 30)
        time.sleep(2); s.Q(*(['sendkey tab', 'sleep0.3'] if hd else []), 'sendkey ret'); r = s.warte(['RDFORMAT: fertig', 'RDFORMAT: Fehler', 'Meldung 42'], zeit); time.sleep(1); return r
def gesperrt(f, vor, defekt, n):
    a = Fat(f, vor); soll = {(d - vor - a.dat) // a.spc + 2 for d in defekt}; ist = {c for c in range(2, a.ncl + 2) if 0x0FFFFFF0 <= a.g(c) <= 0x0FFFFFF7}
    ok(f'{n}: jeder Cluster mit defektem Sektor gesperrt (FAT{a.ft}, {a.spc} je Cluster)', soll <= ist, (sorted(soll - ist)[:8], sorted(ist)[:12])); return a, soll, ist
def fall(n, f, defekt, hd=0, vor=0, spt=0):
    s = Lauf(n, f, defekt, hd, spt=spt); r = s.formatiere(hd, 480); ok(f'{n}: formatiert', r == 'RDFORMAT: fertig', s.t()[-400:]); s.zu(); return gesperrt(f, vor, defekt, n) + (s.t(),)
def hd16():
    f = O + 'hd16.hd'; platte(f, 20, 16, 4); a, soll, ist = fall('hd16', f, [4285, 20001], 1, 63)[:3]; ok('hd16: genau diese Cluster', soll == ist, sorted(ist))
def hd32():
    f = O + 'hd32.hd'; platte(f, 140, 32, 1); s = Fat(f, 63).spc; a, soll, ist, t = fall('hd32', f, [5003, 40003, 200002], 1, 63); ok('hd32: Kennung 0FFFFFF7h', all(a.g(c) == 0x0FFFFFF7 for c in soll)); ok('hd32: beide FATs gleich', a.tab[0] == a.tab[1])
def wurzel32(n='wurzel32', d=35, schnell=0):
    """FAT32 mit 512 Bytes je Cluster: der Wurzelordner belegt 32 Cluster. d: defekter Sektor ab dem Datenbereich. Die Kette laesst gesperrte Cluster aus.
    schnell: ohne Oberflaechentest, der Sektor laesst sich nicht schreiben; er faellt erst beim Anlegen des Wurzelordners auf"""
    f = O + n + '.hd'; platte(f, 140, 32, 1); s = Lauf(n + 'v', f, hd=1); s.formatiere(1, 480, 1); s.zu(); a = Fat(f, 63); dat = a.dat; a.f.close();   # erster Lauf: Lage des Datenbereichs, wie RDFORMAT sie waehlt
    dl = [63 + dat + x for x in (d if isinstance(d, list) else [d])]
    s = Lauf(n, f, dl, 1, wr=schnell); r = s.formatiere(1, 480, schnell); s.zu(); ok(f'{n}: formatiert', r == 'RDFORMAT: fertig', s.t()[-400:]); a, soll, ist = gesperrt(f, 63, dl, n)
    a.f.seek(63 * 512 + 44); w = struct.unpack('<I', a.f.read(4))[0]; k = a.kette(w); ok(f'{n}: Wurzel mit 32 Clustern, genau die defekten gesperrt, der erste im Startsektor', ist == soll and len(k) == 32 and not set(k) & ist and a.g(k[-1]) >= 0x0FFFFFF8 and w == min(set(range(2, 200)) - ist), (w, len(k), sorted(ist)[:9]))
    ok(f'{n}: Wurzel leer', not any(any(a.lies(a.sek(c), a.spc)) for c in k))
    ok(f'{n}: sonst nichts belegt, beide FATs gleich', all(not a.g(c) or c in k or c in ist for c in range(2, a.ncl + 2)) and a.tab[0] == a.tab[1])
def wurzel32a(): wurzel32('wurzel32a', 0)
def wurzel32s(): wurzel32('wurzel32s', [0, 9, 20], 1)
def fd720():
    """720 KB, 2 Sektoren je Cluster: genau der getroffene Cluster, gerade und ungerade Sektoren"""
    f = O + 'fd720_b.img'; diskette(f, 720); a, soll, ist = fall('fd720', f, [100, 201, 1000, 1439], spt=9)[:3]; ok('fd720: genau diese Cluster', soll == ist, (sorted(soll), sorted(ist)))
def fd2880():
    """2,88 MB: 36 Sektoren je Spur, Fehler in der hinteren Haelfte einer Spur"""
    f = O + 'fd2880_b.img'; diskette(f, 2880); a, soll, ist, t = fall('fd2880', f, [36 * 20 + 30, 36 * 41 + 3], spt=36); ok('fd2880: genau diese Cluster', soll == ist, (sorted(soll), sorted(ist))); ok('fd2880: ganze Spur geprueft', 'Only checking' not in t)
def viele():
    """mehr defekte Sektoren als die Tabelle fasst (1024): Abbruch mit Meldung"""
    f = O + 'viele_b.img'; diskette(f, 1440); s = Lauf('viele', f, range(200, 1400), spt=18); r = s.formatiere(0); ok('viele: Fehler gemeldet', r == 'RDFORMAT: Fehler' and 'Too many bad sectors, giving up' in s.t(), (r, s.t()[-300:])); time.sleep(1); s.Q('sendkey ret'); r = s.warte(['Speicher vollstaendig zurueck'], 15); ok('viele: RD2 laeuft weiter', r, s.t()[-200:]); s.zu()
def gewechselt():
    """Spur 0 formatieren meldet immer "Diskette gewechselt": Fehler statt endloser Wiederholung"""
    f = O + 'wechs_b.img'; diskette(f); s = Lauf('gewechselt', f, spt=9, stur=1); r = s.formatiere(0, 40); ok('gewechselt: Fehler gemeldet', r == 'RDFORMAT: Fehler', (r, s.t()[-200:])); time.sleep(1); s.Q('sendkey ret'); ok('gewechselt: RD2 laeuft weiter', s.warte(['Speicher vollstaendig zurueck'], 15), s.t()[-200:]); s.zu()
def offen():
    """offene Datei auf dem Ziel: nicht formatieren"""
    f = O + 'offen_b.img'; diskette(f); fuellen(f, 2); v = open(f, 'rb').read(); s = Lauf('offen', f, prog='DOPPFMT.EXE O{}:\\ORDNER00\\D0.TXT RDFORMAT.EXE {}:'); r = s.formatiere(0, 60); ok('offen: abgelehnt', r == 'Meldung 42', s.t()[-200:]); s.zu(); ok('offen: Diskette unveraendert', v == open(f, 'rb').read())
ALLE = [hd16, hd32, wurzel32, wurzel32a, wurzel32s, fd720, fd2880, viele, gewechselt, offen]
for fn in [x for x in ALLE if x.__name__ in WAHL] or ALLE: fn()
sys.exit(schlecht != 0)
