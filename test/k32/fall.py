#!/usr/bin/env python3
"""Einzelne Fehlerfaelle am DOS-freien Kern in QEMU (test/k32/USBFALL.C), gerufen von test/usbk32.sh und test/k32.sh.
Aufruf im Hauptordner: fall.py ORDNER FALL[:Controller[:ms]] ...    ORDNER: Arbeitsordner mit USBFALL.EXE
KOUT: Ordner mit RDKERN.SYS und USB.K32 (Vorgabe out), so laesst sich ein aelterer Stand vorfuehren.
DOSKERN: KERNEL.SYS eines DOS; dann laeuft statt des Kerns dieses DOS mit KOUT/RDUSB.SYS (nur klon, tausch, tauscho, tauschn, offen).
Faelle: cache klon tausch tauscho tauschn nachbar kopie offen frage mitten bfrage ende ende_KS.. zeit puffer seite a20_1..a20_4. GPL v2 oder spaeter."""
import os, re, socket, subprocess, sys, time
B, KOUT = os.path.abspath(sys.argv[1]), os.environ.get('KOUT', 'out')
DOSK = os.environ.get('DOSKERN'); TR, KERN = ('RDUSB.SYS', DOSK) if DOSK else ('USB.K32', KOUT + '/RDKERN.SYS')
HC = {'uhci': 'piix3-usb-uhci', 'ohci': 'pci-ohci', 'ehci': 'usb-ehci', 'xhci': 'qemu-xhci'}
HUB = {'uhcihub': ['-device', 'piix3-usb-uhci,id=u', '-device', 'usb-hub,bus=u.0,port=1'], 'xhcihub': ['-device', 'qemu-xhci,id=u', '-device', 'usb-hub,bus=u.0,port=1'],
       'ich9hub': ['-device', 'ich9-usb-ehci1,id=u', '-device', 'ich9-usb-uhci1,masterbus=u.0,firstport=0', '-device', 'usb-hub,bus=u.0,port=1']}   # EHCI gibt den Hub an den Begleiter ab
schlecht = 0


def lauf(*a): subprocess.run(a, check=True, stdout=subprocess.DEVNULL)


def ok(was, gut, zusatz=''):
    global schlecht
    print(('ok     ' if gut else 'FEHLER ') + was + (f' ({zusatz})' if zusatz else ''), flush=True)
    schlecht |= not gut


def stick(f, inhalt, serie='12345678'):
    if os.path.exists(f): os.unlink(f)
    with open(f, 'wb') as h: h.truncate(32 << 20)
    lauf('mformat', '-i', f, '-T', '65536', '-h', '16', '-s', '32', '-c', '4', '-N', serie, '-v', 'STICK', '::')
    with open(f + '.t', 'w') as h: h.write(inhalt)
    lauf('mcopy', '-i', f, f + '.t', f'::/HALLO{inhalt}.TXT')


def hol(f, n):
    r = subprocess.run(['mtype', '-i', f, '::/' + n], capture_output=True); return r.stdout if r.returncode == 0 else None


def heil(f): return subprocess.run(['fsck.fat', '-n', f], capture_output=True).returncode == 0


def rechner(T, art, geraete, tun, zeit=100):
    """Startet USBFALL.EXE art. tun: {Marke: [(ms, Monitorbefehl), ...]}; bei "HOST: x" folgt zuletzt ein Tastendruck."""
    with open(f'{T}/ae.txt', 'w') as h: h.write(f'@echo off\nA:\\USBFALL.EXE {art}\n')
    lauf('env', 'KERN32=1', 'NUR=RD2.EXE', 'FMT=720', f'SHELLZEILE=LASTDRIVE=Z\r\nDEVICE=A:\\{TR} /U:2 /L:F\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P',
         'bash', 'tools/mkdisk.sh', f'{T}/boot.img', f'{T}/ae.txt')
    lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{B}/USBFALL.EXE', f'{KOUT}/{TR}', '::/'); lauf('bash', 'tools/kernauf.sh', f'{T}/boot.img', KERN)
    ser, mon = f'{T}/com1.txt', f'{T}/q.sock'
    for f in (ser, mon):
        if os.path.exists(f): os.unlink(f)
    p = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', '16', '-display', 'none', '-no-reboot', '-drive', f'file={T}/boot.img,format=raw,if=floppy',
                          '-boot', 'a', '-serial', f'file:{ser}', '-monitor', f'unix:{mon},server,nowait'] + geraete, stdout=subprocess.DEVNULL, stderr=open(f'{T}/qemu.log', 'w'))
    t0 = time.time(); s = None; n = 0; d = ''
    try:
        while time.time() - t0 < zeit and p.poll() is None:
            if s is None and os.path.exists(mon):
                try: s = socket.socket(socket.AF_UNIX); s.connect(mon); s.setblocking(False)
                except OSError: s = None
            d = open(ser, 'rb').read().decode('latin-1').replace('\r', '') if os.path.exists(ser) else ''
            z = [x for x in d.split('\n')[:-1] if x == 'JETZT' or x.startswith('HOST: ')]
            if s and n < len(z):
                x = z[n]; n += 1
                for ms, b in tun.get(x, []): time.sleep(ms / 1000); s.sendall(b.encode() + b'\n')
                if x.startswith('HOST: '): time.sleep(.1); s.sendall(b'sendkey spc\n')
            try:
                if s: s.recv(65536)
            except OSError: pass
            if re.search(r'^(ENDE|K32: (HALT|ABSTURZ).*)$', d, re.M): break
            time.sleep(.005)
        time.sleep(.3)
    finally:
        aus = p.poll() is not None
        if not aus: p.kill()
        p.wait()
    d = open(ser, 'rb').read().decode('latin-1').replace('\r', '')
    return d, dict((k, int(v)) for k, v in re.findall(r'^(.*?) = (-?\d+)$', d, re.M)), aus


def usb(T, c, namen, port=None):
    a = list(HUB[c]) if c in HUB else ['-device', HC[c] + ',id=u']
    if c in HUB: port = '1.2'
    for i in namen: a += ['-drive', f'if=none,id=d{i},file={T}/{i}.img,format=raw', '-device', f'usb-storage,bus=u.0,drive=d{i},id=s{i}' + (f',port={port}' if port else '')]
    return a


MUSTER = bytes((i * 7) & 255 for i in range(8192))
for auftrag in sys.argv[2:]:
    fall, c, ms = (auftrag.split(':') + ['ehci', '0'])[:3] if auftrag.count(':') == 0 else (auftrag.split(':') + ['0'])[:3]
    T = f"{B}/{auftrag.replace(':', '_')}"; os.makedirs(T, exist_ok=True); vor = f'{auftrag}: '
    if fall.startswith('ende_'):                  # nur ein Kindprogramm, zum Vorfuehren am alten Stand
        stick(f'{T}/A.img', 'A'); k = fall[5:]; d, w, _ = rechner(T, 'E' + k, [x + (',throttling.bps-write=300000' if 'if=none' in x and k == 'KW' else '') for x in usb(T, c, 'A')], {}, 60)
        ok(vor + 'Speicher geht weiter', w.get('Kind ' + k, 0) >= 7 and w.get('Suche nach ' + k) == 1 and w.get('Inhalt nach ' + k) == 0 and w.get('Schreiben') == 0 and w.get('InDOS') == 0 and heil(f'{T}/A.img'), f"{w.get('Kind ' + k)}, {w.get('Suche nach ' + k)}, {w.get('Inhalt nach ' + k)}")
    elif fall == 'cache':                           # SYNCHRONIZE CACHE scheitert immer: nie "sicher entfernbar"
        stick(f'{T}/A.img', 'A'); open(f'{T}/r.conf', 'w').write('[inject-error]\nevent = "flush_to_disk"\niotype = "flush"\nerrno = "5"\n')
        d, w, _ = rechner(T, 'F', ['-device', HC[c] + ',id=u', '-drive', f'if=none,id=s,file=blkdebug:{T}/r.conf:{T}/A.img,format=raw,werror=report', '-device', 'usb-storage,bus=u.0,drive=s'], {})
        ok(vor + 'Schliessen meldet den Fehler', w.get('Schreiben', 0) != 0, w.get('Schreiben')); ok(vor + 'D503h danach: nicht bestaetigt', w.get('D503h') == 1, w.get('D503h'))
        ok(vor + 'D503h nach neuer Suche: nicht bestaetigt', w.get('D503h nach Suche') == 1, w.get('D503h nach Suche'))
    elif fall in ('klon', 'tausch', 'tauscho', 'tauschn', 'nachbar'):   # zwei Sticks mit gleicher Kennung; der erste geht waehrend der Suche, bei "tausch" kommt der zweite in denselben Anschluss (o: mit offener Datei, n: unter DOS ohne AH=0Dh vor der Suche)
        stick(f'{T}/A.img', 'A'); stick(f'{T}/B.img', 'B'); voll = bytes((j * 3 + (j >> 8)) & 255 for j in range(100000)); open(f'{T}/voll', 'wb').write(voll)
        lauf('mcopy', '-i', f'{T}/B.img', f'{T}/voll', '::/WICHTIG.BIN')
        if fall == 'klon': g, tun = usb(T, c, 'AB'), [(int(ms), 'device_del sA')]
        elif fall == 'nachbar':                   # daneben steckt ein dritter gleicher Stick und bleibt: der Controller laeuft durch
            stick(f'{T}/N.img', 'N'); g = ['-device', HC[c] + ',id=u']
            for i, p in (('A', 1), ('N', 2)): g += ['-drive', f'if=none,id=d{i},file={T}/{i}.img,format=raw', '-device', f'usb-storage,bus=u.0,drive=d{i},id=s{i},port={p}']
            g += ['-drive', f'if=none,id=dB,file={T}/B.img,format=raw']; tun = [(int(ms), 'device_del sA\ndevice_add usb-storage,bus=u.0,port=1,drive=dB,id=sB')]
        else:                                     # drei andere Geraete davor halten die Suche auf, der Stick steckt im letzten Anschluss
            p = {'uhci': 2, 'ohci': 3, 'ehci': 4, 'xhci': 4}.get(c, 0); vorn = [x for i in range(1, p) for x in ('-device', f'usb-tablet,bus=u.0,port={i}')]
            g = usb(T, c, 'A', p) + vorn + ['-drive', f'if=none,id=dB,file={T}/B.img,format=raw']; tun = [(int(ms), f'device_del sA\ndevice_add usb-storage,bus=u.0,port={p or '1.2'},drive=dB,id=sB')]
        d, w, _ = rechner(T, {'tauscho': 'CO', 'tauschn': 'CN'}.get(fall, 'C'), g, {'JETZT': tun})
        info = f"Suche {w.get('Suche Takte')} Takte, F: {'A' if w.get('F: HALLOA danach') == 0 else 'B' if w.get('F: HALLOB danach') == 0 else '-'}"
        ok(vor + 'Dateien des zweiten Sticks unversehrt', hol(f'{T}/B.img', 'WICHTIG.BIN') == voll and hol(f'{T}/B.img', 'HALLOB.TXT') == b'B' and heil(f'{T}/B.img'), info)
        if fall == 'nachbar': ok(vor + 'Nachbar unversehrt', hol(f'{T}/N.img', 'HALLON.TXT') == b'N' and heil(f'{T}/N.img'))
        ok(vor + 'kein Verzeichnis des abgezogenen Sticks', '\nENDE' in d and w.get('F: HALLOA danach') != 0)
    elif fall == 'kopie':                         # Tausch gegen eine bitgleiche Kopie, eine Datei ist offen: am Inhalt nicht zu erkennen
        stick(f'{T}/A.img', 'A'); lauf('cp', f'{T}/A.img', f'{T}/B.img'); port = '1.2' if c in HUB else '1'
        d, w, _ = rechner(T, 'CO', usb(T, c, 'A', port) + ['-drive', f'if=none,id=dB,file={T}/B.img,format=raw'], {'JETZT': [(int(ms), f'device_del sA\ndevice_add usb-storage,bus=u.0,port={port},drive=dB,id=sB')]})
        ok(vor + 'offene Datei ungueltig, Kopie unversehrt', '\nENDE' in d and w.get('offenes Handle', 0) != 0 and hol(f'{T}/B.img', 'OFFEN.BIN') is None and hol(f'{T}/B.img', 'HALLOA.TXT') == b'A' and heil(f'{T}/B.img'), f"{w.get('offenes Handle')}, Suche {w.get('Suche Takte')} Takte")
    elif fall == 'offen':                         # nichts passiert: das offene Handle ueberlebt die Suche
        stick(f'{T}/A.img', 'A'); d, w, _ = rechner(T, 'CO', usb(T, c, 'A'), {})
        ok(vor + 'offene Datei gilt nach neuer Suche weiter', w.get('offenes Handle') == 0 and w.get('Schreiben') == 0 and hol(f'{T}/A.img', 'OFFEN.BIN') == MUSTER[:5000] + MUSTER[:100] and heil(f'{T}/A.img'), f"{w.get('offenes Handle')}, Suche {w.get('Suche Takte')} Takte")
    elif fall == 'frage':                         # pausenloses Fragen darf das Abziehen nicht verdecken
        stick(f'{T}/A.img', 'A'); d, w, _ = rechner(T, 'P', ['-device', HC[c] + ',id=u', '-drive', f'if=none,id=dA,file={T}/A.img,format=raw'],
                                                    {'HOST: AN A': [(0, 'device_add usb-storage,bus=u.0,drive=dA,id=sA')], 'JETZT': [(1500, 'device_del sA')]})
        ok(vor + 'Abziehen faellt ohne Pause auf', w.get('Schleife Fehler', 0) != 0 and w['Takte'] < 60, f"nach {w.get('Takte')} Takten, {w.get('Aufrufe')} Aufrufe")
    elif fall == 'mitten':                        # der Stick geht, waehrend eine Uebertragung laeuft: der Treiber darf nicht bis zur Zeitgrenze (5 s, 91 Takte) warten; hinter einem Hub hoechstens eine Zeitgrenze, nicht fuer jeden Versuch eine
        stick(f'{T}/A.img', 'A'); open(f'{T}/g', 'wb').write(MUSTER * 128); lauf('mcopy', '-i', f'{T}/A.img', f'{T}/g', '::/GROSS.BIN')
        d, w, _ = rechner(T, 'L', usb(T, c, 'A'), {'HOST: BREMSE': [(0, 'block_set_io_throttle dA 0 4096 0 0 0 0')], 'JETZT': [(1500, 'device_del sA')]})
        ok(vor + 'Abziehen mitten in einer Uebertragung faellt ' + ('nach einer Zeitgrenze' if c in HUB else 'sofort') + ' auf', w.get('Oeffnen') == 0 and w.get('Lesen Fehler', 0) != 0 and w['Takte'] < (160 if c in HUB else 45) and '\nENDE' in d and 'K32: HALT' not in d and 'K32: ABSTURZ' not in d, f"nach {w.get('Takte')} Takten, {w.get('Bloecke')} Bloecke, Fehler {w.get('Lesen Fehler')}")
    elif fall == 'bfrage':                        # dasselbe mit einer Diskette in B:
        for i in 'AB':
            f = f'{T}/f{i}.img'; os.path.exists(f) and os.unlink(f); lauf('mformat', '-C', '-f', '1440', '-i', f, '::'); open(f'{T}/h', 'w').write(i); lauf('mcopy', '-i', f, f'{T}/h', f'::/HALLO{i}.TXT')
        d, w, _ = rechner(T, 'PB', ['-drive', f'file={T}/fA.img,format=raw,if=floppy,index=1'], {'JETZT': [(1500, f'change floppy1 {T}/fB.img raw')]})
        ok(vor + 'Diskettenwechsel faellt ohne Pause auf', w.get('Schleife Fehler', 0) != 0 and w['Takte'] < 80 and w.get('B: HALLOB') == 0, f"nach {w.get('Takte')} Takten, {w.get('Aufrufe')} Aufrufe")
    elif fall == 'ende':                          # 4Ch im Taktbehandler, waehrend der Treiber wartet
        stick(f'{T}/A.img', 'A'); d, w, _ = rechner(T, 'E', usb(T, c, 'A'), {'HOST: BREMSE': [(0, 'block_set_io_throttle dA 0 0 300000 0 0 0')], 'HOST: LOS': [(0, 'block_set_io_throttle dA 0 0 0 0 0 0')]}, 150)
        for k, rc, was in (('K', 7, 'ausserhalb des Treibers'), ('KS', 7, 'waehrend der Suche'), ('KE', 8, 'waehrend der Suche, ohne EOI'), ('KP', 9, 'DPMI, ausserhalb des Treibers'), ('KPS', 9, 'DPMI, waehrend der Suche'), ('KW', 7, 'beim Schreiben')):
            ok(vor + f'Programmende {was}: beendet, Speicher geht weiter', w.get('Kind ' + k) == rc and w.get('Suche nach ' + k) == 1 and w.get('Inhalt nach ' + k) == 0, f"{w.get('Kind ' + k)}, {w.get('Suche nach ' + k)}, {w.get('Inhalt nach ' + k)}")
        ok(vor + 'Ende kam wirklich waehrend der Suche', '\nSUCHE ZU KURZ' not in d)
        ok(vor + 'danach schreiben und auswerfen, InDOS 0', '\nENDE' in d and w.get('Schreiben') == 0 and w.get('D503h') == 0 and w.get('InDOS') == 0)
        ok(vor + 'Dateisystem heil', heil(f'{T}/A.img') and hol(f'{T}/A.img', 'NACH.BIN') == MUSTER)
    elif fall == 'zeit':                          # der Port bleibt verbunden, aber nichts antwortet
        stick(f'{T}/A.img', 'A'); d, w, _ = rechner(T, 'Z', usb(T, c, 'A'), {}, 120)
        ok(vor + 'stockt 70 Takte: der Zugriff wartet und gelingt', w.get('gestoert') == 0 and 60 <= w.get('Takte', 0) <= 110, f"{w.get('gestoert')} nach {w.get('Takte')} Takten"); ok(vor + 'danach geht es ohne Suche weiter', w.get('danach') == 0, w.get('danach'))
        ok(vor + 'Ungeschriebenes erhalten', w.get('Rest schreiben') == 0 and w.get('Schliessen') == 0 and hol(f'{T}/A.img', 'ZEIT.BIN') == MUSTER and heil(f'{T}/A.img'))
        ok(vor + 'dauerhaft: abgemeldet, wartet nicht mehr', w.get('abgemeldet, Takte', 99) < 3, w.get('abgemeldet, Takte')); ok(vor + 'neue Suche findet ihn wieder', w.get('Suche danach') == 1 and w.get('Inhalt') == 0)
    elif fall == 'puffer':                        # INT 2Fh aus dem Schutzmodus mit zu kleinen Puffern
        stick(f'{T}/A.img', 'A'); d, w, _ = rechner(T, 'D', usb(T, c, 'A'), {}); f = dict(re.findall(r'^(D\w+ .*?) (?:CF|--) = (-?\d+)$', d, re.M)); cf = set(re.findall(r'^(D\w+ .*?) CF', d, re.M)); by = re.findall(r'^Byte (\d+) = (\d+)$', d, re.M)
        ok(vor + 'gueltige Puffer', 'D502 gut' in f and not cf & {'D502 gut', 'D502 Grenze 31', 'D701 gut', 'D704 gut'} and by[:3] == [('0', '1'), ('31', '0'), ('32', '170')] and 3 <= w.get('Prozessor', 0) <= 6 and '\nText aus dem Schutzmodus\n' in d)
        ok(vor + 'Segmentgrenze: abgewiesen, nichts dahinter geschrieben', {'D502 Grenze 15', 'D502 Selektor 0'} <= cf and ('16', '170') in by)
        ok(vor + 'Seitengrenze: abgewiesen, Kern laeuft weiter', {'D506 lang', 'D705 lang', 'D704 ohne Ende', 'D502 Seite'} <= cf and '\nENDE' in d and 'K32: RD2-Kern, Start' in d and 'K32: HALT' not in d and 'K32: ABSTURZ' not in d)
    elif fall == 'seite':                         # nur die Seitengrenze
        stick(f'{T}/A.img', 'A'); d, w, _ = rechner(T, 'DS', usb(T, c, 'A'), {}); ok(vor + 'Puffer reicht in eine fehlende Seite: abgewiesen, Kern laeuft weiter', '\nD502 Seite CF' in d and '\nENDE' in d)
    elif fall.startswith('a20_'):                 # A20 ueber den Tastaturcontroller
        d, w, aus = rechner(T, 'A' + fall[4], [], {}, 40)
        ok(vor + 'Kern laeuft weiter, Tastatur geht', 'DOS' in w and '\nNEUSTART' in d, f"92h = {w.get('92h')}, 64h {w.get('Lesen von 64h je Takt')} und 61h {w.get('Lesen von 61h je Takt')} mal je Takt lesbar"); ok(vor + 'Neustart ueber FEh', aus and 'kein Neustart' not in d and '\nNEUSTART' in d)
    if schlecht and '-v' in os.environ.get('FALLOPT', ''): print('\n'.join('info   ' + x for x in d.split('\n')[-45:]))
sys.exit(schlecht)
