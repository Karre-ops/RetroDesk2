#!/usr/bin/env python3
"""Treiberschicht des 32-Bit-Kerns in QEMU, aufgerufen von test/treiber32.sh. treiber32.py [FALL...]; KOUT=ORDNER nimmt RDKERN.SYS und *.K32 von dort.
api: Dienste der Fassung 1.2, Lader, Leitung ohne Besitzer. pruef: INT 13h 04h, 44h und 440Dh/62h an einem defekten Sektor. haengt: Platte antwortet
15 s oder gar nicht. entf: Strg+Alt+Entf mitten im Schreiben. elf: berichtigte Lesefehler (11h). netz: NE2000.K32. faden: Faeden, Wecken, Sperren. dauer: Dateien und Faeden nebeneinander. ende: Neustart und Ausschalten, auch mit laufenden USB-Controllern."""
import os, re, socket, struct, subprocess, sys, time, zlib
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(H); sys.path.insert(0, H + '/test/k32')
from fsop import platte, fsck, V
O = H + '/obj/treiber32/'; K = os.environ.get('KOUT', 'out') + '/'; schlecht = 0
MUSTER = bytes((i * 7 + (i >> 8)) & 255 for i in range(300000))


def ok(t, g, zusatz=''):
    global schlecht; print(('ok     ' if g else 'FEHLER ') + t + (f'  ({zusatz})' if zusatz != '' else ''), flush=True); schlecht += not g


def lauf(n, treiber, befehl, extra=(), dateien=(), zeit=60, tun={}, vorher='', config=''):
    """Startdiskette mit DEVICE-Zeilen, dann TREIB32 befehl. tun: {Zeile: Monitorbefehl}; bei "HOST: x" folgt ein Tastendruck. Protokoll, Werte, von selbst beendet?"""
    img, ser, mon = O + n + '.img', O + n + '.ser', O + n + '.mon'
    open(img + '.ae', 'w').write(f'@echo off\n{vorher}A:\\TREIB32.EXE {befehl}\n')
    env = dict(os.environ, KERN32='1', NUR='RD2.EXE', FMT='1440', SHELLZEILE=config + ''.join(f'DEVICE=A:\\{t}\r\n' for t in treiber) + 'LASTDRIVE=Z\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P /F')
    subprocess.run(['bash', 'tools/mkdisk.sh', img, img + '.ae'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['mcopy', '-o', '-i', img, O + 'TREIB32.EXE', *[K + x for x in ('ATA.K32', 'NE2000.K32', 'USB.K32')], *dateien, '::/'], check=True); subprocess.run(['bash', 'tools/kernauf.sh', img, K + 'RDKERN.SYS'], check=True)
    for f in (ser, mon):
        if os.path.exists(f): os.unlink(f)
    p = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={img},format=raw,if=floppy,index=0', '-boot', 'a', '-serial', 'file:' + ser, '-serial', 'null',
                          '-monitor', f'unix:{mon},server,nowait', '-device', 'isa-debug-exit,iobase=0xf4', *extra], stdout=subprocess.DEVNULL, stderr=open(O + n + '.log', 'w'))
    s = None; k = 0; t0 = time.time()
    while p.poll() is None and time.time() - t0 < zeit:
        if s is None and os.path.exists(mon):
            try: s = socket.socket(socket.AF_UNIX); s.connect(mon); s.setblocking(False)
            except OSError: s = None
        d = open(ser, 'rb').read().decode('latin-1').replace('\r', '') if os.path.exists(ser) else ''
        z = [x for x in d.split('\n')[:-1] if x.startswith('HOST: ')]
        if s and k < len(z):
            t = tun.get(z[k], '')
            if callable(t): t()
            for b in ('' if callable(t) else t).split('\n'):
                if b.startswith('WARTE '): time.sleep(float(b[6:]))
                elif b: s.sendall(b.encode() + b'\n')
            if callable(t) or 'sendkey' not in t: time.sleep(.3); s.sendall(b'sendkey spc\n')
            k += 1
        if 'K32: HALT' in d: break
        try:
            if s: s.recv(65536)
        except OSError: pass
        time.sleep(.05)
    aus = p.poll() is not None
    if not aus: p.kill()
    p.wait(); d = open(ser, 'rb').read().decode('latin-1').replace('\r', '')
    for x in d.split('\n'):
        if x.startswith(('ok     ', 'FEHLER ')): ok(f'{n}: {x[7:]}', x[0] == 'o')
    return d, dict((a, int(b)) for a, b in re.findall(r'^(.*?) = (-?\d+)$', d, re.M)), aus


def fertig(n, d): ok(f'{n}: bis zum Ende, kein Halt, kein Absturz', 'TREIB32 ENDE' in d and 'K32: HALT' not in d and 'K32: ABSTURZ' not in d, '' if 'TREIB32 ENDE' in d else d[-300:])


def api():
    b = open(O + 'TESTE.K32', 'rb').read(); bild = struct.unpack_from('<I', b, 80)[0]
    def anders(o, v): x = bytearray(b); struct.pack_into('<I', x, o, v); return bytes(x)
    kopien = [b, anders(80, 0xFFFFFFFC), anders(bild, 0x40000000), anders(68, 0x200000), anders(bild + 4, 0xFFFFFFFE), b[:bild + 8], anders(76, 0x7FFFFFFF)]
    for i, x in enumerate(kopien): open(f'{O}K{i}.K32', 'wb').write(x)
    d, w, _ = lauf('api', ['TESTE.K32'], 'a', dateien=[O + 'TESTE.K32'] + [f'{O}K{i}.K32' for i in range(7)]); fertig('api', d)
    ok('api: ende und takt sind da', 'TESTE: ende und takt angemeldet, 0' in d); ok('api: Treiber laeuft nicht zweimal an', d.count('TESTE: Start') == 2 and 'ist schon geladen' in d, d.count('TESTE: Start'))


def zeit():
    """Uhr, Nacharbeit, Zeitgeber, kleine Stuecke: mit TSC und ohne (dann laeuft der Zeitgeberbaustein durch die Portfalle), beide nebeneinander"""
    from concurrent.futures import ThreadPoolExecutor
    open(O + 'TESTF.K32', 'wb').write(open(O + 'TESTE.K32', 'rb').read()); cpus = ('pentium', '486')
    # icount: Zeit nach gezaehlten Befehlen; sonst verschluckt QEMU auf einem ausgelasteten Rechner Takte bei 1000 Hz, und die Uhr ohne TSC geht nach
    def einer(c): return lauf('zeit' + c, ['TESTE.K32'], 'z', extra=('-cpu', c, '-icount', 'shift=6,sleep=off', '-rtc', 'clock=vm'), dateien=[O + 'TESTE.K32', O + 'TESTF.K32'], zeit=120)[0]
    with ThreadPoolExecutor(2) as ex: erg = list(ex.map(einer, cpus))
    for c, d in zip(cpus, erg):
        n = 'zeit' + c; fertig(n, d)
        ok(n + ': Quelle der Uhr', ('Uhr nach TSC' if c == 'pentium' else 'Uhr nach dem Zeitgeber') in d and 'TSC steht' not in d)
        ok(n + ': doppelt oder falsch Freigegebenes gemeldet', d.count('schon frei') == 1 and d.count('kein Anfang eines') == 1)


def poke(sock, name, f):
    """Doppelwort des laufenden Kerns ueber die gdb-Schnittstelle aendern"""
    a = next(int(m[1], 16) for m in re.finditer(r'^([0-9a-f]{8})[*+ ]*\s+(\S+)', open(H + '/obj/k32/kern.map').read(), re.M) if m[2] == name); s = socket.socket(socket.AF_UNIX); s.settimeout(10); s.connect(sock)
    def ruf(t):
        s.sendall(b'$%s#%02x' % (t, sum(t) & 255)); p = b''
        while not (m := re.search(rb'\$([^#]*)#..', p, re.S)): p += s.recv(4096)
        s.sendall(b'+'); return m[1]
    ruf(b'?'); v = int.from_bytes(bytes.fromhex(ruf(b'm%x,4' % a).decode()), 'little'); e = ruf(b'M%x,4:%s' % (a, f(v).to_bytes(4, 'little').hex().encode())); s.sendall(b'$D#44'); time.sleep(.2); s.close(); ok(f'{name} von {v} auf {f(v)}', v and e == b'OK', e)


def tscsteht():
    """Manche Prozessoren halten den TSC mit HLT an: der Kern merkt es binnen 40 s und nimmt den Zeitgeber"""
    g = O + 'gdb.sock'
    if os.path.exists(g): os.unlink(g)
    d, w, _ = lauf('tscsteht', ['TESTE.K32'], 'Z', extra=('-chardev', f'socket,path={g},server=on,wait=off,id=g', '-gdb', 'chardev:g'), dateien=[O + 'TESTE.K32'], zeit=100, tun={'HOST: TSC': lambda: poke(g, '_zeit_skal', lambda v: v // 2)}); fertig('tscsteht', d)
    ok('tscsteht: bemerkt', d.count('TSC steht zeitweise') == 1)


def pruef():
    f = O + 'pruef.hd'; platte(f, 20, 16, 2); c = O + 'pruef.conf'; open(c, 'w').write('[inject-error]\nevent = "read_aio"\nerrno = "5"\nsector = "5000"\n')
    for n, t in (('pruef_ata', ['ATA.K32']), ('pruef_bios', [])):
        d, w, _ = lauf(n, t, 'v' if t else 'vb', ['-drive', f'file=blkdebug:{c}:{f},format=raw,if=ide,index=0,werror=report,rerror=report']); fertig(n, d)


def haengt():
    for n, bremse, soll in (('anlauf', 1100, (10, 35)), ('tot', 100, (25, 60))):   # der erste Zugriff geht noch durch, der zweite wartet Bytes / Bremse Sekunden
        f = O + n + '.hd'; platte(f, 20, 16, 2); g = O + 'gross'; open(g, 'wb').write(MUSTER); subprocess.run(['mcopy', '-i', f'{f}@@{V}', g, '::/GROSS.BIN'], check=True)
        d, w, _ = lauf(n, ['ATA.K32'], 'h', ['-drive', f'file={f},format=raw,if=none,id=p0', '-device', 'ide-hd,drive=p0,bus=ide.0,unit=0'], zeit=200,
                       tun={'HOST: BREMSE': f'block_set_io_throttle p0 {bremse} 0 0 0 0 0', 'HOST: LOS': 'block_set_io_throttle p0 0 0 0 0 0 0'}); fertig(n, d)
        s, t = w.get('Sekunden', 0), w.get('Takte', 0)
        ok(f'{n}: ' + ('Platte braucht laenger als 10 s: gelesen' if n == 'anlauf' else 'Platte antwortet nicht: Fehler nach begrenzter Zeit'), (w.get('Fehler') == 0) == (n == 'anlauf') and soll[0] <= s <= soll[1], f"Fehler {w.get('Fehler')} nach {s} s")
        ok(f'{n}: die Uhr geht dabei weiter', s and abs(t - s * 18.2) < 40, f'{t} Takte in {s} s')
        ok(f'{n}: Zugriffe von innen abgewiesen', w.get('abgewiesen', 0) > 3 and w.get('durchgelassen') == 0, f"{w.get('abgewiesen')}, {w.get('durchgelassen')}")
        ok(f'{n}: danach geht die Platte wieder', w.get('danach lesen') == 0 and w.get('Bytes') == 300000 and w.get('danach schreiben') == 0, (w.get('danach lesen'), w.get('danach schreiben')))
        r, a = fsck(f); x = subprocess.run(['mtype', '-i', f'{f}@@{V}', '::/NEU.BIN'], capture_output=True).stdout; ok(f'{n}: Dateisystem heil, Datei am Host richtig', not r and x == b'\x5A' * 16384 + x[16384:] and len(x) == 20000, '' if not r else a[-300:])



def entf():
    f = O + 'entf.hd'; platte(f, 20, 16, 2)       # acht kleine Dateien, 1500 Bytes je Sekunde; Strg+Alt+Entf gleich nach dem letzten Schliessen
    d, w, aus = lauf('entf', ['ATA.K32'], 'k', ['-drive', f'file={f},format=raw,if=none,id=p0', '-device', 'ide-hd,drive=p0,bus=ide.0,unit=0'], zeit=40,
                     tun={'HOST: BREMSE': 'block_set_io_throttle p0 1500 0 0 0 0 0', 'HOST: ENTF': 'WARTE 0.1\nsendkey ctrl-alt-delete'})
    r, a = fsck(f); x = [subprocess.run(['mtype', '-i', f'{f}@@{V}', f'::/NEU/Q{i}.DAT'], capture_output=True).stdout for i in range(8)]
    ok('entf: Strg+Alt+Entf, waehrend die Platte schreibt: Neustart erst danach, alles da', aus and w.get('schreiben') == 0 and 'K32: Neustart' in d and not r and x == [b'\x5A' * 1000] * 8, (aus, [len(y) for y in x], r))


def elf():
    f = O + 'elf.hd'; platte(f, 20, 16, 2); g = O + 'gross'; open(g, 'wb').write(MUSTER); subprocess.run(['mcopy', '-i', f'{f}@@{V}', g, '::/GROSS.BIN'], check=True)
    d, w, _ = lauf('elf', [], 'l', ['-drive', f'file={f},format=raw,if=ide,index=0'], dateien=[O + 'K11.COM'], vorher='A:\\K11.COM\n'); fertig('elf', d)


def netz():
    def karte(n, zeile, irq=3, da=1, tr='NE2000.K32', bef='n', dat=(), ger=None):
        cap = O + n + '.cap'
        d, w, _ = lauf(n, [tr + ' ' + zeile] if zeile is not None else [tr], bef if da else 'x', ['-netdev', 'user,id=n0', '-device', (ger or f'ne2k_isa,iobase=0x300,irq={irq}') + ',netdev=n0', '-object', f'filter-dump,id=f0,netdev=n0,file={cap}'], dateien=dat); fertig(n, d)
        if da:
            b = open(cap, 'rb').read(); i = 24; r = []
            while i + 16 <= len(b): l = struct.unpack_from('<I', b, i + 8)[0]; r.append(b[i + 16:i + 16 + l]); i += 16 + l
            r = [x for x in r if x[12:14] == b'\x08\x06' and x[21] == 1 and x[31] == 15]; ok(f'{n}: kurzer Rahmen mit Nullen aufgefuellt', r and len(r[0]) >= 60 and not any(r[0][42:]), r[0][42:].hex() if r else 'fehlt')
        return d
    d = karte('netz0x', 'PORT=0x300 IRQ=3'); ok('netz0x: PORT=0x300 wird verstanden', 'NE2000: Port 300, IRQ 3' in d and 'nichts an' not in d)
    d = karte('netzohne', None); ok('netzohne: ohne Angabe 300h', 'NE2000: Port 300, IRQ 3' in d)
    d = karte('netzirq', 'PORT=300 IRQ=5'); ok('netzirq: falsche Leitung erkannt, Abfrage mit dem Zeitgeber', 'auf IRQ 5 kommt nichts an' in d)
    for n, z, irq, ger in (('netzneu', None, 3, None), ('netzneupci', None, 3, 'ne2k_pci'), ('netzneuab', 'IRQ=5', 3, None)):   # A4b3: entladen und neu laden, ISA, PCI, ohne Leitung
        d = karte(n, z, irq, ger=ger, bef='N NE2000.K32' + (' ' + z if z else '')); ok(f'{n}: dreimal sauber entladen', d.count('K32: NE2000.K32 entladen') == 3 and 'gibt nicht zurueck' not in d and d.count('K32: Netz 0: NE2000') == 4, d.count('K32: Netz 0: NE2000'))
    d = karte('netzpciab', None, ger='ne2k_pci', bef='n'); ok('netzpciab: PCI-Karte ueber die Passliste', 'Geraet' in d and 'nichts an' not in d)
    d = karte('netzalt', 'PORT=300 IRQ=3', tr='NE1.K32', dat=[O + 'NE1.K32']); ok('netzalt: Treiber nach 1.x (Kopf RDK1) laeuft weiter', 'K32: Treiber NE1.K32 PORT=300' in d and 'nichts an' not in d)
    d = karte('netzleer', 'PORT=320', da=0); ok('netzleer: an der Adresse ist keine Karte', 'start meldet Fehler 2' in d and 'kein passendes Geraet' in d and 'nicht zurueckgegeben' not in d)
    d = karte('netzport', 'PORT=1F', da=0); ok('netzport: Port unter 200h abgelehnt', 'NE2000: Port 1F ungueltig' in d and 'Fehler 5' in d)


def usbneu():
    """A4b3: USB.K32 mit dem Kopf RDK2 an allen vier Controllern: Suche im Faden, Entladen (auch mitten in der Suche), neu laden; dazu die Fassung nach 1.x"""
    hc = {'uhci': 'piix3-usb-uhci', 'ohci': 'pci-ohci', 'ehci': 'usb-ehci', 'xhci': 'qemu-xhci'}
    def einer(c):
        n = 'usbneu' + c; f = O + n + '.hd'; open(f, 'wb').truncate(32 << 20); subprocess.run(['mkfs.fat', '-F', '16', f], check=True, stdout=subprocess.DEVNULL); q = f + '.q'; open(q, 'wb').write(bytes((p * 13 + (p >> 8) * 5 + (p >> 16)) & 255 for p in range(200000))); subprocess.run(['mcopy', '-i', f, q, '::/EINS.BIN'], check=True)
        return n, lauf(n, [], 'S', ['-device', hc[c] + ',id=u', '-drive', f'if=none,id=s,file={f},format=raw', '-device', 'usb-storage,bus=u.0,drive=s'], zeit=150)[0]
    with ThreadPoolExecutor(2) as ex:
        for n, d in ex.map(einer, hc): fertig(n, d); ok(f'{n}: nichts blieb liegen', 'gibt nicht zurueck' not in d and 'nicht fertig' not in d, re.findall('.*gibt nicht.*|.*nicht fertig.*', d)[:2])
    d, w, _ = lauf('usbalt', ['USB1.K32 /U:1'], 'x', ['-device', 'usb-ehci'], dateien=[O + 'USB1.K32']); fertig('usbalt', d); ok('usbalt: Treiber nach 1.x (Kopf RDK1) laeuft weiter', 'Controller: 0 UHCI, 0 OHCI, 1 EHCI' in d)
    d, w, _ = lauf('usbkeins', ['USB.K32'], 'x'); fertig('usbkeins', d); ok('usbkeins: ohne Controller nicht geladen, kein leerer Buchstabe', 'kein passendes Geraet' in d and 'USB-Speicher\n' not in d.replace('USB-Speicher 2', ''))


def usbtempo():
    """Lesen ueber USB.K32 gegen die Fassung nach 1.x, in Rechenzeit gemessen (-icount)"""
    def einer(x):
        c, h, tr, i = x; n = f'tempo{c}{tr[3]}{i}'; f = O + n + '.hd'; open(f, 'wb').truncate(32 << 20); subprocess.run(['mkfs.fat', '-F', '16', f], check=True, stdout=subprocess.DEVNULL); q = f + '.q'; open(q, 'wb').write(bytes((p * 13 + (p >> 8) * 5 + (p >> 16)) & 255 for p in range(200000))); subprocess.run(['mcopy', '-i', f, q, '::/EINS.BIN'], check=True)
        d, w, _ = lauf(n, [tr + ' /U:1 /L:F'], 'V', ['-icount', 'shift=4,sleep=off', '-rtc', 'clock=vm', '-device', h + ',id=u', '-drive', f'if=none,id=s,file={f},format=raw', '-device', 'usb-storage,bus=u.0,drive=s'], dateien=[O + 'USB1.K32'], zeit=150); fertig(n, d); return c, tr, w.get('Takte', 0)
    m = {}
    with ThreadPoolExecutor(2) as ex:
        for c, tr, t in ex.map(einer, [(c, h, tr, i) for c, h in (('uhci', 'piix3-usb-uhci'), ('ohci', 'pci-ohci'), ('ehci', 'usb-ehci'), ('xhci', 'qemu-xhci')) for i in range(3 if c == 'uhci' else 1) for tr in ('USB1.K32', 'USB.K32')]): m.setdefault(c, {}).setdefault(tr, []).append(t)   # UHCI streut um 10 % (Rahmen zu 1 ms gegen die Platte des Hosts): der beste von dreien, 8 % Spielraum; 12 Laeufe am 30.12.2026: im Mittel 2,3 % langsamer
    for c, z in m.items(): a, b = min(z['USB1.K32']), min(z['USB.K32']); ok(f'usbtempo {c}: nicht langsamer als 1.x', a and b and b <= a * (1.08 if c == 'uhci' else 1.03) + 1, f'{a} und {b} Takte')


def besitz():
    open(O + 'TESTF.K32', 'wb').write(open(O + 'TESTE.K32', 'rb').read())
    d, w, _ = lauf('besitz', ['NE2000.K32', 'TESTE.K32'], 'b', ['-netdev', 'user,id=n0', '-device', 'ne2k_isa,iobase=0x300,irq=3,netdev=n0'], dateien=[O + 'TESTE.K32', O + 'TESTF.K32']); fertig('besitz', d)
    for x in ('Port 310-313 fuer TESTE.K32 abgelehnt, gehoert NE2000.K32', 'Port 300-31F fuer PROG abgelehnt, gehoert NE2000.K32', 'IRQ 3 fuer PROG abgelehnt, gehoert NE2000.K32', 'DMA 1 fuer TESTE.K32 abgelehnt, gehoert PROG', 'Port 60-60 fuer TESTE.K32 abgelehnt, gehoert Rechner'): ok('besitz: Protokoll nennt beide: ' + x, x in d)


def faden():
    open(O + 'TESTF.K32', 'wb').write(open(O + 'TESTE.K32', 'rb').read())
    d, w, _ = lauf('faden', ['TESTE.K32'], 'f', dateien=[O + 'TESTE.K32', O + 'TESTF.K32']); fertig('faden', d)
    for x in ('platte() ist im Interrupt, in der Nacharbeit und in einem Faden verboten', 'entsperr() von einem, der die Sperre nicht hat'): ok('faden: Protokoll: ' + x, x in d)
    d, w, _ = lauf('ueberlauf', ['TESTE.K32'], 'U', dateien=[O + 'TESTE.K32']); ok('ueberlauf: Stapel eines Fadens: Halt mit Namen, nichts beschaedigt', 'Stapel des Fadens tief uebergelaufen' in d and 'HALT Kernstapel uebergelaufen' in d and 'kein Halt' not in d, d[-200:] if 'HALT' not in d else '')


def dauer():
    for n, extra, tr in (('dauer_bios', [], []), ('dauer_ata', [], ['ATA.K32'])):
        f = O + n + '.hd'; platte(f, 20, 16, 2); d, w, _ = lauf(n, tr + ['TESTE.K32'], 'd', ['-drive', f'file={f},format=raw,if=ide,index=0'], dateien=[O + 'TESTE.K32'], zeit=110); fertig(n, d); e, a = fsck(f); ok(n + ': Dateisystem heil', not e, a[-200:] if e else '')


def dma():
    """IDE-DMA am PIIX3 von QEMU: jede Stoerung endet bei PIO, nie bei falschen Daten"""
    AN, AUS = 'Probelesen stimmt', 'ab jetzt ohne DMA'
    F = (('an', 'ATA.K32', [AN], [AUS, 'kein DMA', 'DMA-Fehler']), ('pio', 'ATA.K32 /PIO', [], ['DMA']), ('cd', 'ATA.K32', [], ['DMA']),
         ('daten', 'ATAT1.K32', ['kein DMA: Probelesen liefert andere Daten'], [AN]), ('irq', 'ATAT2.K32', ['kein DMA: Probelesen ohne Ende'], [AN]),
         ('haengt', 'ATAT3.K32', [AN, 'breche ab', 'kommt nicht zum Ende, ' + AUS], ['abgemeldet']), ('fehler', 'ATAT4.K32', [AN, 'unzuverlaessig, ' + AUS], ['abgemeldet']), ('einmal', 'ATAT5.K32', [AN, 'DMA-Fehler'], [AUS]))
    def einer(x):
        n, t, da, weg = x; n = 'dma_' + n; f = O + n + '.hd'; platte(f, 20, 16, 2); time.sleep(F.index(x) % 4)
        extra = ['-drive', f'file={f},format=raw,if=ide,index=0,cache=unsafe'] + (['-drive', 'if=ide,index=1,media=cdrom'] if n == 'dma_cd' else [])
        d, w, _ = lauf(n, [t, 'TESTE.K32'], 'd', extra, dateien=[O + 'TESTE.K32', *[O + f'ATAT{i}.K32' for i in range(1, 6)]], zeit=150); return n, da, weg, f, d
    with ThreadPoolExecutor(4) as ex:
        for n, da, weg, f, d in ex.map(einer, F):
            fertig(n, d); z = '\n'.join(x for x in d.split('\n') if x.startswith('ATA: ') or 'K32: ATA-Platte' in x or 'zurueckgegeben' in x); e, a = fsck(f); ok(n + ': Dateisystem heil', not e, a[-200:] if e else '')
            ok(n + ': Meldungen wie erwartet', 'laeuft ueber ATA-Platte' in d and all(x in z for x in da) and not any(x in z for x in weg + ['zurueckgegeben']), z[-400:] if not all(x in z for x in da) or any(x in z for x in weg + ['zurueckgegeben']) else '')


def kinder():
    """K3: Beim Abschluss ruhen die Kinder vor ihrer Karte, auch wenn deren Treiber juenger ist; beim Weiterlaufen die Karte zuerst"""
    open(O + 'TESTM.K32', 'wb').write(open(O + 'TESTL.K32', 'rb').read())
    for b, was in (('2', 'Port 64h'), ('8', 'Ausschalten misslungen')):
        n = 'kinder' + b; d, w, aus = lauf(n, ['TESTM.K32 G=2 K', 'TESTL.K32'], 'e' + b, ['-device', 'pci-testdev'], dateien=[O + 'TESTM.K32', O + 'TESTL.K32'], zeit=60); j = d.split('JETZT')[-1]
        karte = re.findall(r'TESTL.K32: Geraet (\d+) laeuft\n', d); r = re.findall(r'TESTL: ruht (\d+)', j); v = re.findall(r'TESTL: weiter (\d+)', j)
        ok(f'{n}: {was}: erst die beiden Kinder, dann die Karte', aus and len(karte) == 1 and len(r) == 3 and r[-1:] == karte, (karte, r))
        if b == '8': ok(f'{n}: danach laeuft die Karte zuerst', len(v) == 3 and v[:1] == karte, v)


def schicht():
    """K1, K2: Gebiet aus einem Treiber, nachgeladen aus start; Geraete, die beim Laden genannt werden; Abschluss von unten nach oben. Mit D703h und ueber CONFIG.SYS"""
    zwei = [O + 'KARTE.K32', O + 'SCSI.K32']; sag = ('SCHICHT: falsch 1 1 1, richtig 0, zweimal 1', 'KARTE: ungenannt 0\n', 'KARTE: Fassung 2: 0, nochmal 1, bieten hier 1, Bus')
    fall = {'schicht1': ([], 'Y1', zwei), 'schicht0': ([], 'Y0', zwei[:1]), 'schichtc': (['KARTE.K32'], 'e2', zwei), 'schichta': (['KARTE.K32'], 'e8', zwei)}
    def einer(n): t, b, x = fall[n]; return n, lauf(n, t, b, dateien=x, zeit=60)
    with ThreadPoolExecutor(4) as ex:
        for n, (d, w, aus) in ex.map(einer, fall):
            if n in ('schicht1', 'schicht0', 'schichta'): fertig(n, d)
            if n == 'schicht0': ok(n + ': Protokoll', 'Schicht SCSI.K32 fehlt, Fehler 2' in d and 'KARTE: keine Schicht' in d); continue
            ok(n + ': Dienste wie zugesagt', all(x in d for x in sag), [x for x in sag if x not in d]); x = re.findall(r'SCHICHT: start (\d+), Klasse (\w+), an (\d+)', d)
            ok(n + ': erst der Bus, dann die Laufwerke daran', [a[1] for a in x] == ['FF0000', '0', '0'] and {a[2] for a in x[1:]} == {x[0][0]} and d.count('KARTE: fremdes Geraet') == 1, x)
            if n[-1] in 'ca': j = re.findall(r'(\w+): ruht (\d+)', d.split('JETZT')[-1]); ok(n + ': Abschluss von unten nach oben', aus and len(j) == 5 and j[-1][0] == 'KARTE' and j[-2] == ('SCHICHT', x[0][0]), j)


def dmaende():
    """T13 mit laufendem DMA: Neustart aus dem Zeitgeber-Interrupt, waehrend der Busmaster eine grosse Datei schreibt. Fertiges bleibt heil"""
    def einer(b):
        n = 'dmaende' + b; f = O + n + '.hd'; platte(f, 20, 16, 2)
        d, w, aus = lauf(n, ['ATA.K32'], 'D' + b, ['-drive', f'file={f},format=raw,if=none,id=p0,cache=unsafe', '-device', 'ide-hd,drive=p0,bus=ide.0,unit=0'], zeit=60, tun={'HOST: BREMSE': 'block_set_io_throttle p0 300000 0 0 0 0 0'}); return n, f, d, w, aus
    with ThreadPoolExecutor(4) as ex:
        for n, f, d, w, aus in ex.map(einer, '1236'):
            e, a = fsck(f); x = subprocess.run(['mtype', '-i', f'{f}@@{V}', '::/ALT.DAT'], capture_output=True).stdout; j = d.split('JETZT, DMA laeuft')
            ok(n + ': mitten in der Uebertragung ausgeloest, Rechner startet neu', aus and len(j) == 2 and 'HALT' not in j[1] and 'ABSTURZ' not in j[1], (aus, d[-300:]) if not aus or len(j) != 2 else '')
            ok(n + ': fertige Datei und Dateisystem heil', w.get('ALT.DAT') == 0 and len(x) == 200000 and not e, a[-300:] if e else len(x))


def ende():
    for b, was, art in (('1', 'INT 19h', 1), ('2', 'Port 64h', 1), ('3', 'Port 92h', 1), ('4', 'APM aus', 2), ('5', 'APM Bereitschaft', 0), ('6', 'FFFF:0', 1), ('7', 'Dienst D70Ah', 1)):
        n = 'ende' + b; d, w, aus = lauf(n, ['TESTE.K32'], 'e' + b, dateien=[O + 'TESTE.K32'], zeit=30); z = re.findall(r'TESTE: ende (\d), (\w+)', d)
        ok(f'{n}: {was}: ' + (f'Treiber einmal gerufen, Art {art}' if art else 'Treiber nicht gerufen, es geht weiter'), aus and 'JETZT' in d and (z == [(str(art), '1234')] if art else not z and 'weiter' in d), z)
    marken = {'uhci': (r'mmio_writew addr 0x0+, val 0x0*c1\b', r'mmio_writew addr 0x0+, val 0x0+\b', ['usb_uhci_mmio_writew']), 'ohci': (r'usb_ohci_start', r'usb_ohci_stop|usb_ohci_reset', ['usb_ohci_*']), 'ehci': (r'usb_ehci_usbsts.*HALT 0', r'usb_ehci_usbsts.*HALT 1', ['usb_ehci_usbsts']), 'xhci': (r'usb_xhci_run', r'usb_xhci_stop', ['usb_xhci_run', 'usb_xhci_stop'])}
    for c, h in (('uhci', 'piix3-usb-uhci'), ('ohci', 'pci-ohci'), ('ehci', 'usb-ehci'), ('xhci', 'qemu-xhci')):
        for b, was in (('u1', 'nach der Suche'), ('w', 'mitten in der Suche')):
            n = f'usb_{c}_{b}'; f = O + n + '.stick'; subprocess.run(['mformat', '-C', '-i', f, '-T', '32768', '-h', '16', '-s', '32', '::'], check=True)
            d, w, aus = lauf(n, ['USB.K32'], b, ['-device', h + ',id=u', '-drive', f'if=none,id=s,file={f},format=raw', '-device', 'usb-storage,bus=u.0,drive=s', *[y for x in marken[c][2] for y in ('-trace', x)]], zeit=60)
            t = open(O + n + '.log').read(); a = [m.start() for m in re.finditer(marken[c][0], t)]; z = [m.start() for m in re.finditer(marken[c][1], t)]; os.unlink(f)
            ok(f'{n}: Neustart {was}: Controller vorher angehalten', aus and 'JETZT' in d and 'zu kurz' not in d and a and z and z[-1] > a[-1] and (b == 'w' or w.get('Sticks') == 1), (len(a), len(z)))


def info():
    """Lage von TreiberInfo, Lebenslauf und Gebieten im Bild von TESTL.K32"""
    b = open(O + 'TESTL.K32', 'rb').read(); i = struct.unpack_from('<I', b, 92)[0]; return b, i, struct.unpack_from('<I', b, i + 64)[0], struct.unpack_from('<I', b, i + 48)[0]


def kopf():
    b, i, l, g = info()
    def bau(aend, crc=1, ende=None):
        x = bytearray(b)
        for o, f, v in aend: struct.pack_into(f, x, o, v)
        x = x[:ende]
        if crc: x[88:92] = bytes(4); x[88:92] = struct.pack('<I', zlib.crc32(x))
        return bytes(x)
    n = struct.unpack_from('<H', b, i)[0]; ok('kopf: TreiberInfo 68 Bytes', n == 68, n)
    # laenger: hinter dem Lebenslauf stehen im Bild die Gebiete (nicht null), hinter TreiberInfo beginnt die BSS (null)
    f = [bau([(200, 'B', b[200] ^ 4)], 0), bau([(76, '<I', 0x7FFFFFF)]), bau([(84, '<I', 0x109)]), bau([(84, '<I', 0x200)]), bau([(g, '<H', 77)]), bau([(l, '<H', 40)]), bau([(i, '<H', 72)]), bau([(l, '<H', 20)]), bau([], 1, len(b) - 900),
         bau([(i + 4 + k, 'B', 65) for k in range(16)]), None, None, bau([(64, 'B', 88)])]
    # Rueckrufe: start ist die zweite Adresse; ohne Verschiebung bleibt der Wert, wie er ist
    bild = struct.unpack_from('<I', b, 80)[0]; nr = struct.unpack_from('<I', b, bild)[0]; lagen = [struct.unpack_from('<I', b, bild + 4 + 4 * k)[0] for k in range(nr)]; k = lagen.index(l + 8); o = bild + 4 + 4 * k; ruhig = i + 4 + 16 + 8
    f[10] = bau([(l + 8, '<I', 0), (o, '<I', ruhig)]); f[11] = bau([(l + 8, '<I', 0x7000000)])
    for k, x in enumerate(f): open(f'{O}L{k:02d}.K32', 'wb').write(x)
    d, w, _ = lauf('kopf', ['TESTE.K32'], 'K', dateien=[O + 'TESTE.K32', O + 'TESTL.K32'] + [f'{O}L{k:02d}.K32' for k in range(13)]); fertig('kopf', d)
    for x in ('Pruefsumme falsch, Datei beschaedigt', 'Bedarf an Speicher unsinnig', 'braucht Schnittstelle 109', 'braucht Schnittstelle 200', 'braucht Gebiet 77', 'Lebenslauf in neuerer Fassung', 'Lebenslauf zu kurz', 'TreiberInfo ohne Namen', 'Lebenslauf ohne start', 'Rueckruf ausserhalb', 'L12.K32: kein Treiber'): ok('kopf: Grund im Protokoll: ' + x, x in d)


def leben():
    d, w, _ = lauf('leben', [], 'L', ['-device', 'pci-testdev'], dateien=[O + 'TESTL.K32'], zeit=60); fertig('leben', d)
    for x in ('gibt nicht zurueck: ', 'ruhe ist nach 5000 ms nicht fertig', 'start meldet Fehler 3', 'bleibt geladen, ein Geraet ist beschaeftigt', 'TESTL: platte() aus start: -1'): ok('leben: Protokoll: ' + x, x in d)
    ok('leben: nach weg folgt ende', re.search(r'TESTL: weg (\d+)\nTESTL: ende \1\n', d)); ok('leben: Reste nur beim Treiber, der sie laesst', d.count('gibt nicht zurueck') == 1, d.count('gibt nicht zurueck'))
    m = re.search(r'TESTL: takte (\d+), abfragen (\d+), bss 5A', d); ok('leben: Zeitgeber, Faden und abfragen laufen, 100 KB BSS', m and int(m[1]) > 20 and int(m[2]) > 10, m and m[0])


def auftrag():
    """T5: Platte ueber Auftraege, mit echtem DMA (D) und ueber einen Faden (F). Der Treiber meldet nie, doppelt, zu spaet, zu wenig oder lehnt ab.
    cache=unsafe: stockt die Platte des Hosts laenger als die 5 s in TESTA.C, scheiterte sonst schon das Schreiben davor"""
    sag = {'1': 'breche ab', '2': 'setze das Geraet zurueck', '3': 'setze den Controller zurueck', '4': 'bis zum Neustart abgemeldet', '5': 'zweimal fertig gemeldet', '6': 'Bytes', '7': '', '8': 'unbekannter Auftrag'}
    def einer(x):
        a, b = x; n = 'auftrag' + a + b; f = O + n + '.hd'; platte(f, 20, 16, 2)
        d, w, _ = lauf(n, ['TESTA.K32 ' + a], 'A' + b, ['-drive', f'file={f},format=raw,if=ide,index=0,cache=unsafe'], dateien=[O + 'TESTA.K32'], zeit=300); return a, b, n, f, d
    with ThreadPoolExecutor(3) as ex:
        for a, b, n, f, d in ex.map(einer, [(a, b) for a in 'DF' for b in '412305678']):
            fertig(n, d); r, z = fsck(f); m = lambda k: bytes((p * 13 + (p >> 8) * 5 + (p >> 16)) & 255 for p in range(k)); h = lambda x: subprocess.run(['mtype', '-i', f'{f}@@{V}', '::/' + x], capture_output=True).stdout
            ok(f'{n}: Speicher fuer DMA, unvollstaendige Anmeldungen abgelehnt', 'TESTA: Speicher 0\n' in d and 'Anmeldungen 0\n' in d, re.findall('TESTA: (?:Sp|unv).*', d))
            ok(f'{n}: Dateisystem heil, Dateien am Host richtig', not r and h('EINS.BIN') == m(200000) and (b in '04' or h('ZWEI.BIN') == m(100000)), z[-300:] if r else (len(h('EINS.BIN')), len(h('ZWEI.BIN'))))
            if b != '0': ok(f'{n}: Protokoll', sag[b] in d and (b != '4' or 'nach dem Abmelden fertig gemeldet' in d), sag[b])
            else: x = re.findall(r'Auftraege (\d+), ohne Umweg (\d+), Stuecke bis (\d+)', d)[-1]; ok(f'{n}: ' + ('DMA direkt in den Speicher des Programms' if a == 'D' else 'ohne DMA immer ueber den Zwischenpuffer'), (int(x[1]) > 5) == (a == 'D') and (a == 'D' or x[1] == '0'), x)


def pruefmodus():
    d, w, _ = lauf('pruefmodus', [], 'P', dateien=[O + 'TESTL.K32'], config='RDKERN=PRUEF\r\n'); fertig('pruefmodus', d)
    for x in ('K32: Pruefmodus\n', 'TESTL.K32 ruft hol im Interrupt oder in der Nacharbeit', r'TESTL.K32: Nacharbeit dauerte', 'TESTL.K32 nimmt zwei Sperren in wechselnder Reihenfolge'): ok('pruefmodus: ' + x.strip(), x in d)


def t4():
    """T4: bei jedem Treiberstart scheitert die n-te Anforderung. Bleibt ein Treiber nach RDK1 trotzdem geladen (er kommt ohne aus), geht es im naechsten Lauf dahinter weiter"""
    f = O + 't4.hd'; platte(f, 20, 16, 2)
    faelle = {'TESTL': ('TESTL.K32_G=2', []), 'NE2000': ('NE2000.K32_PORT=300', ['-device', 'ne2k_isa,iobase=0x300,irq=3']), 'TESTA': ('TESTA.K32_D', ['-drive', f'file={f},format=raw,if=ide,index=0,snapshot=on']), 'ATA': ('ATA.K32', ['-drive', f'file={f},format=raw,if=ide,index=0,snapshot=on']),
              **{c: ('USB.K32', ['-device', h]) for c, h in (('uhci', 'piix3-usb-uhci'), ('ohci', 'pci-ohci'), ('ehci', 'usb-ehci'), ('xhci', 'qemu-xhci'))}}
    def einer(n):
        z, extra = faelle[n]; ab, k, aus = 1, 1, []
        while ab <= k and len(aus) < 40:
            d, w, _ = lauf('t4_' + n, [], f'T {z} {ab}', extra, dateien=[O + 'TESTL.K32', O + 'TESTA.K32'], config='RDKERN=PRUEF\r\n', zeit=50); k = w.get('Anforderungen', 0); aus.append(('TREIB32 ENDE' in d and 'HALT' not in d and 'ABSTURZ' not in d and k > 0, w.get('geladen'))); ab = (w.get('geladen') or 9999) + 1
        return n, k, aus
    with ThreadPoolExecutor(3) as ex:
        for n, k, aus in ex.map(einer, faelle): ok(f't4: {n}: {k} Anforderungen, {len(aus)} Laeufe, kein Halt', k > 0 and all(a for a, _ in aus), aus if not all(a for a, _ in aus) else '')


def schluss():
    """T13: Neustart und Ausschalten auf jedem Weg, mit einem Geraet am Bus. Ein Treiber, der nicht fertig wird, haelt nichts auf"""
    faelle = [('1', 'INT 19h', ''), ('2', 'Port 64h', ''), ('3', 'Port 92h', ''), ('6', 'FFFF:0', ''), ('7', 'Dienst D70Ah', ''), ('4', 'APM aus', ''), ('8', 'Ausschalten misslungen', ''), ('6', 'FFFF:0, ruhe haengt', ' HAENGT=1'), ('2', 'Port 64h, fertig nur mit abfragen', ' HAENGT=2')]
    def einer(f):
        b, was, zus = f; n = 'schluss' + b + zus[-1:]; t = time.time(); d, w, aus = lauf(n, ['TESTL.K32 G=2', 'TESTE.K32'], 'e' + b + zus, ['-device', 'pci-testdev'], dateien=[O + 'TESTE.K32', O + 'TESTL.K32'], zeit=60); return b, was, zus, n, d, aus
    with ThreadPoolExecutor(3) as ex:
        for b, was, zus, n, d, aus in ex.map(einer, faelle):
            j = d.split('JETZT')[-1]; ruht = len(re.findall(r'TESTL: ruht \d', j)); alt = re.findall(r'TESTE: ende (\d), 1234', j); art = '2' if b in '48' else '1'
            ok(f'{n}: {was}: ' + ('Frist eingehalten, trotzdem Neustart' if '=1' in zus else 'alle drei Geraete ruhen, alter Treiber einmal gerufen'), aus and alt == [art] and (ruht == 3 if '=1' not in zus else 'ruhe ist nach 5000 ms nicht fertig' in j) and 'HALT' not in j, (aus, ruht, alt, j[-300:]) if not aus or alt != [art] or ruht != 3 and '=1' not in zus else '')
            if b == '1': ok(f'{n}: der juengere Treiber zuerst', j.find('TESTE: ende') < j.find('TESTL: ruhe'))
            if art == '1' and '=' not in zus: ok(f'{n}: Busmaster ist aus', 'TESTL.K32: Busmaster abgeschaltet' in j)
            if b == '8': ok(f'{n}: danach laufen die Geraete weiter', 'weiter\n' in j and len(re.findall('Geraet \\d+ laeuft weiter, 0', j)) == 3)


F = {'kopf': kopf, 'leben': leben, 'auftrag': auftrag, 'pruefmodus': pruefmodus, 't4': t4, 'schluss': schluss, 'api': api, 'zeit': zeit, 'tscsteht': tscsteht, 'pruef': pruef, 'haengt': haengt, 'entf': entf, 'elf': elf, 'netz': netz, 'usbneu': usbneu, 'usbtempo': usbtempo, 'besitz': besitz, 'faden': faden, 'dauer': dauer, 'dma': dma, 'dmaende': dmaende, 'kinder': kinder, 'schicht': schicht, 'ende': ende}
for x in sys.argv[1:] or F: F[x]()
sys.exit(1 if schlecht else 0)
