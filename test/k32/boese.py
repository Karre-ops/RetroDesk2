#!/usr/bin/env python3
"""Absichtlich fehlerhafte Programme am DOS-freien Kern in QEMU (test/k32/BOESE.C, TESTB.C), gerufen von test/boese.sh.
Aufruf im Hauptordner: boese.py ORDNER [FALL ...]     ORDNER: Arbeitsordner mit BOESE.EXE und TESTB.K32; ohne FALL alle, zwei gleichzeitig
KOUT: Ordner mit RDKERN.SYS (Vorgabe out), so laesst sich ein aelterer Stand vorfuehren.
Je Fall: BOESE VOR, der Fehlerfall, BOESE GUT. Danach muss ein weiteres Programm laufen, eine Datei richtig geschrieben und alles wieder
im selben Zustand sein (Speicher, XMS, Vektoren, Bildmodus, PIC, Takt, Treiber). GPL v2 oder spaeter."""
import os, re, socket, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
B, KOUT = os.path.abspath(sys.argv[1]), os.environ.get('KOUT', 'out'); KARTE = 'obj/k32/kern.map' if KOUT == 'out' else f'{KOUT}/kern.map'
# Fall: (Befehlszeile, was, Ausdruck; w = Werte, d = Protokoll, s = Bildschirmtext)
STURZ = "'K32: ABSTURZ' in d"
F = {
 'lgdt':    ('a', 'LGDT: Programm beendet', STURZ + " and 'ging durch' not in d"),
 'dr7':     ('b', 'MOV DR7: nur fuer das Programm selbst, es laeuft weiter', "not " + STURZ + " and 'ging durch' in d"),
 'ffff':    ('c', 'Wort bei FFFFh: Programm beendet', STURZ + " and 'ging durch' not in d"),
 'stapel':  ('d', 'Stapel ueber FFFFh: Programm beendet', STURZ),
 'ud':      ('e', 'unbekannter Befehl: Programm beendet', STURZ),
 'div':     ('f', 'Division durch 0: Programm beendet', STURZ),
 'mcb':     ('g', 'falsche MCB-Laenge: Fehler 7', "w.get('48h Fehler') == 7"),
 'mcbhoch': ('gH', 'falsche MCB-Laenge ganz oben: Fehler 7', "w.get('48h Fehler') == 7"),
 'mcb2':    ('h', 'ueberschriebener MCB: Fehler 7', "w.get('48h Fehler') == 7"),
 'jft':     ('i', 'JFT-Zeiger ins Leere: Fehler', "w.get('3Dh Fehler') in (4, 6)"),
 'xms':     ('j', 'XMS 0Bh mit riesiger Laenge: abgewiesen', "w.get('0Bh') == 0 and w.get('Fehler') in (0xA4, 0xA6, 0xA7)"),
 'int15':   ('k', 'INT 15h/87h: nur eigenes XMS', "w.get('87h in den Treiber') == 2 and w.get('87h aus dem Treiber') == 2 and w.get('87h in eigenes XMS') == 0 and w.get('87h hinter eigenes XMS') == 2"),
 'j60':     ('l', 'Sprung nach 0060:0000: Programm beendet', STURZ),
 'j60n':    ('m', 'Sprung auf den Einsprung fuer das naechste Programm: beendet', STURZ),
 'unten':   ('n', 'Vektoren, Einspruenge und PSP ueberschrieben: Programm beendet', STURZ),
 'zustand': ('o', 'Vektoren, Bild, Zeitgeber, Tastatur, PIC verstellt: Programm beendet', STURZ + " and w.get('Taste') == 32 and w.get('Umschalttasten') == 0 and (hol('OFFEN.BIN') or b'')[:100] == MUSTER[:100]"),
 'takt':    ('p', 'Absturz im Takt, waehrend der Kern auf Diskette schreibt', STURZ),
 'int13':   ('q', 'Absturz im Haken an INT 13h', STURZ),
 'tief':    ('r', 'endlose Schachtelung DOS, INT 1Ah: Programm beendet', STURZ),
 'hma':     ('s', '3Fh mit Puffer hinter der HMA: Kern laeuft weiter', "'3Fh nach FFFF:0' in w"),
 'int25':   ('t', 'INT 25h ueber das erste Megabyte hinaus: Fehler', "w.get('25h Fehler') == 1"),
 'pm0800':  ('PM', '0800h: kein Hauptspeicher, kein Geraet eines Treibers, aber Bildspeicher', "[w.get(k) for k in ('0800 Kern', '0800 ab A0000h ueber den Kern', '0800 Treiberspeicher', '0800 Hauptspeicher', '0800 Geraet des Treibers', '0800 ueber das Geraet hinweg', '0800 Bildspeicher', 'Bildspeicher lesbar', '0800 unter 1 MB')] == [0] * 6 + [1] * 3 and (w.get('0800 bis 4 GB ueber das Geraet'), w.get('0800 BIOS vor 4 GB'), w.get('BIOS lesbar')) == (0, 1, 0xEA)"),
 'pmreg':   ('PZ', 'Geraeteregister des Treibers unerreichbar', "'Register gelesen' not in w and " + STURZ),
 'pmkern':  ('PE', 'INT 31h mit ES:DI im Kern: abgewiesen', "{'000B Kern', '0300 Kern', '0500 Kern', '000C Kern'} <= cf and d.count('PM ENDE') == 2"),
 'pmseite': ('PS', 'INT 31h mit ES:DI ausserhalb von Seite und Segment: abgewiesen', "{'0500 Seite', '0500 Grenze 15'} <= cf and '0500 Grenze 47' not in cf and d.count('PM ENDE') == 2"),
 'pmstapel':('PT', 'Programmstapel im Kern: Programm beendet', STURZ + " and 'ging durch' not in d"),
 'pmring':  ('PR', 'Ruecksprung mit CS = 8: Programm beendet', STURZ),
 'pmruf':   ('PC', 'Rueckruf mit Struktur im Kern: Programm beendet', STURZ),
 'pmlgdt':  ('PL', 'LGDT im Schutzmodus: Programm beendet', STURZ),
 'pmblock': ('PF', 'fremder DPMI-Block bleibt', "{'0502 fremd', '0503 fremd'} <= cf and d.count('0502 fremd CF = 32803') == 3 and '0502 eigen' not in cf and w.get('Block') == 77"),
 'kind':    ('A', 'Kind stuerzt ab, Elternprogramm laeuft weiter', STURZ + " and w.get('Kind Code') == 255 and [w.get(k) for k in ('Vektor bleibt', 'Schreiben danach', 'Schliessen danach')] == [1, 0, 0] and hol('KIND.BIN') == MUSTER * 2"),
 'pmkind':  ('PA', 'Kinder eines DPMI-Programms stuerzen ab, es laeuft weiter', "d.count('K32: ABSTURZ') == 2 and (w.get('Code 1'), w.get('Code 2'), w.get('Block')) == (255, 255, 77) and d.count('PM ENDE') == 2"),
 'pmeltern':('PI', 'Takt eines DPMI-Programms stuerzt ab, waehrend sein Kind laeuft: beide beendet, geerbte Handles zurueck', STURZ + " and 'Kind ueberlebt' not in d and d.count('PM ENDE') == 1 and len(sfts) == 2 and sfts[0] == sfts[1]"),
 'tsrpsp':  ('BP', 'residentes Programm stuerzt mit eigener PSP ab: es bleibt geladen', STURZ + " and w.get('Resident da') == 1 and w.get('Resident belegt') == 1"),
 'wurzel':  ('BW', 'Absturz mit der PSP des Kerns: sein Block bleibt', STURZ),
 'erbe':    ('BE', 'residentes Kind behaelt die geerbte Datei', STURZ + " and w.get('Resident schreibt') == 3 and hol('ERBE.BIN') == MUSTER[:100] + b'TSR' and hol('ANDERE.BIN') == b''"),
 'tsrirq':  ('BI', 'IRQ eines residenten Kindes bleibt offen', STURZ + " and w.get('Resident da') == 1 and w.get('Vektor 0B') == 1 and not g.get('Maske 1', 8) & 8"),
 'neupsp':  ('BN', 'Absturz mit selbst gebauter PSP: ihre Datei ist geschlossen', STURZ + " and w.get('Handle') == 5 and hol('NEU.BIN') == MUSTER[:100] and len(sfts) == 2 and sfts[0] == sfts[1]"),
 'luft':    ('D', 'Takt stuerzt ab, waehrend ein Treiber wartet', STURZ + " and 'nach warteauf' not in d"),
 'pmluft':  ('PD', 'dasselbe aus dem Schutzmodus', STURZ + " and 'nach warteauf' not in d"),
 'pmuhr':   ('PU', 'eigener Zeitgeber eines DPMI-Programms, Prozessor ohne TSC: Uhr geht nicht vor', "8500 <= w.get('Uhr 10 s', 0) <= 10100 and 'rueckwaerts' not in d and not " + STURZ),
 'erlaubt': ('E', 'erlaubte Randfaelle: Laenge 0, HMA, Segmentgrenze, XMS, 87h, Handles, eigene Speicherbloecke', "'ERLAUBT ENDE' in d and d.count('K32: ABSTURZ') == 0 and not nein(d, '3Fh Laenge 0', 'ERLAUBT ENDE', 26)"),
 'pmerlaubt':('PQ', 'erlaubte Randfaelle im Schutzmodus', "d.count('PM ENDE') == 2 and w.get('DOS-Fassung') == 7 and w.get('0500 darunter') == 0 and [w.get(k) for k in ('0300 genau am Segmentende', '000B an die Seitengrenze', '0800 Laenge 0', '0500 nach unten wachsend', '0502 eigener Block')] == [1] * 5"),
 'pmloch':  ('PO', '0800h: Karte zwischen 15 und 16 MB, Speicher endet bei 15 MB', "[w.get(k) for k in ('0800 Karte im Speicherloch', '0800 dieselbe noch einmal', '0800 Teil davon', '0800 groesser', '0800 Speicher darunter')] == [1, 1, 1, 1, 0]"),
 'tsrhalt': ('BF', 'residentes Programm stuerzt bei jedem Takt ab: angehalten, offene Dateien sind vorher gespeichert', "d.count('K32: HALT') == 1 and 'Alles Gepufferte ist gespeichert' in d and 'RD2-Kern angehalten' in s and [hol(f'HALT{i}.BIN') for i in range(3)] == [MUSTER[:3000] * 20] * 3 and len(hol('HALT3.BIN')) >= 18000 and hol('HALT3.BIN') == (MUSTER[:3000] * 20)[:len(hol('HALT3.BIN'))] and heil()"),
 'xmsrest': ('a', 'XMS-Block eines frueheren Programms bleibt', STURZ),
 'unten0':  ('nK', 'Kopf des ersten Speicherblocks zerstoert: Programm beendet', STURZ),
 'kern':    ('u', 'Kernfehler im Modus 13h: Meldung auf dem Textschirm', "'RD2-Kern angehalten' in s and 'Seitenfehler' in s"),
 'kernsvga':('uV', 'Kernfehler im VESA-Modus: Meldung auf dem Textschirm', "'RD2-Kern angehalten' in s and 'Seitenfehler' in s"),
 'ueberlauf':('v', 'Kernstapel laeuft ueber: Meldung', "'Kernstapel' in s and 'Kernstapel' in d"),
 'ueberlaufnach':('vN', 'Stapel der Nacharbeit laeuft ueber: Meldung', "'Kernstapel' in s and 'Kernstapel' in d"),
 'ueberlaufbild':('vV', 'Kernstapel laeuft im Grafikmodus ueber: Meldung', "'Kernstapel' in s and 'Kernstapel' in d"),
 'mitternacht':('w', 'warteauf ueber Mitternacht und bei stehendem Takt, Datum', "2 <= w.get('warteauf 3 s', 0) <= 5 and 1 <= w.get('warteauf 2 s', 0) <= 6 and w.get('Ergebnis') == 0 and (w.get('Jahr'), w.get('Monat'), w.get('Tag'), w.get('Tag nochmal')) == (2027, 1, 1, 1)"),
 'ring':    ('x', 'Protokoll behaelt die letzten 16 KB', "w.get('Ring Bytes') == 16384 and w.get('Ende ist Zeile 699') == 1"),
 'com1':    ('y', 'COM1 bleibt ohne RDKERN=COM1 unberuehrt, Protokoll trotzdem lesbar', "w.get('LCR') != 3 and 'K32:' not in d and w.get('Protokoll lesbar') == 1"),
 'leck':    ('z', 'Fehlstart eines Treibers gibt alles zurueck', "w.get('D703h') == 31 and w.get('KB verloren') == 0 and w.get('Kernseiten KB verloren') == 0 and w.get('Busmaster') == 0 and d.count('TESTF.K32 meldet Fehler 7') >= 5 and 'laedt einen Treiber' in d"),
 'ohnefpu': ('PP', 'Koprozessor abgeschaltet (EM): DPMI meldet keinen, Gleitkomma beendet das Programm', "w.get('0E00') == 0 and 'Gleitkomma ging' not in d and " + STURZ),
 'rd2':     ('', 'RD2 stuerzt ab: Meldung, nach einer Taste laeuft es wieder', "'RD2 abgestuerzt' in s1 and d.count('K32: ABSTURZ') == 1 and d.count('SHELL: bereit') == 2"),
 'rd2oft':  ('', 'RD2 stuerzt immer wieder ab: Eingabe', "d.count('K32: starte A:\\\\RD2\\\\RD2.EXE') == 4 and 'K32: starte A:\\\\COMMAND.COM' in d"),
}
VORHER = {'tsrhalt': 'RF', 'tsrpsp': 'R', 'xmsrest': 'X'}; ZUSATZ = {'zustand': ('', ' TASTE'), 'tsrpsp': ('', ' R'), 'erbe': ('', ' R 5'), 'tsrirq': ('', ' R'), 'pmeltern': (' S', ' S'), 'neupsp': (' S', ' S')}   # davor geladen; Zusatz fuer VOR und GUT
ANDERS = {'erbe': {'DOS frei'}, 'tsrirq': {'DOS frei', 'Maske 1'}}   # im Fall selbst bleibt ein residentes Programm geladen
HALT = {'tsrhalt', 'kern', 'kernsvga', 'ueberlauf', 'ueberlaufnach', 'ueberlaufbild'}; EINZELN = {'rd2', 'rd2oft'}; GRENZE = {'ffff', 'stapel'}
MUSTER = bytes((i * 7) & 255 for i in range(8192)); GLEICH = ['Wurzel belegt', 'DOS frei', 'XMS frei', 'Kernseiten KB', 'Bildmodus', 'Maske 1', 'Maske 2', 'InDOS'] + ['Vektor ' + x for x in ('00', '08', '09', '10', '13', '15', '1C', '21', '2F')]


def lauf(*a, **k): subprocess.run(a, check=True, stdout=subprocess.DEVNULL, **k)

def monitor(mon, befehl):                         # Antwort des QEMU-Monitors
    s = socket.socket(socket.AF_UNIX); s.settimeout(5); s.connect(mon); b = b''
    while not b.endswith(b'(qemu) '): b += s.recv(4096)
    s.send((befehl + '\n').encode()); b = b''
    while not b.endswith(b'(qemu) '): b += s.recv(65536)
    s.close(); return b.decode('latin-1').replace('\r', '')


def nein(d, von, bis, zahl):                      # Zeilen "Name = 0" im Abschnitt; auch falsch, wenn es nicht genau so viele Pruefungen sind
    z = re.findall(r'^(.*) = (-?\d+)$', d[d.find(von):d.find(bis)], re.M); return [a for a, b in z if b != '1'] or len(z) != zahl
def sftref(mon):                                  # Benutzerzahl jedes Dateieintrags im Kern (SFT.ref, 128 Eintraege bis zum naechsten Namen), dafuer KOUT/kern.map oder die des eben gebauten Kerns
    k = open(KARTE).read(); a = int(re.search(r'^([0-9a-f]{8})\s+_sft\s*$', k, re.M).group(1), 16); n = (min(x for x in (int(y, 16) for y in re.findall(r'^([0-9a-f]{8})[ *]*\s\S+\s*$', k, re.M)) if x > a) - a) // 128 & ~3; a -= 0xC0000000
    return [int(x, 16) for z in re.findall(r'^[0-9a-f]{8,}: (.*)$', monitor(mon, f'xp /{n * 32}bx {a:#x}'), re.M) for x in z.split()][::n]


def fall(name):
    arg, was, regel = F[name]; T = f'{B}/{name}'; os.makedirs(T, exist_ok=True); img, ser, mon = f'{T}/boot.img', f'{T}/com1.txt', f'{T}/q.sock'; aus = []
    def ok(n, gut, zusatz=''): aus.append(('OFFEN  ' if gut is None else 'ok     ' if gut else 'FEHLER ') + f'{name}: {n}' + (f' ({zusatz})' if zusatz else ''))
    zeilen = 'DEVICE=A:\\TESTB.K32'; vz, gz = ZUSATZ.get(name, ('', '')); sfts = []
    if name in EINZELN:
        zeilen += f"\r\nINSTALL=A:\\BOESE.EXE T {400 if name == 'rd2' else 150}\r\nSHELL=A:\\RD2\\RD2.EXE /P /VGA /NOMAUS A:\\RD2\\SHELL.EXE"
    else: zeilen += '\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P'
    with open(f'{T}/ae.txt', 'w') as h: h.write('@echo off\n' + (f'A:\\BOESE.EXE {VORHER[name]}\n' if name in VORHER else '') + ('A:\\BOESE.EXE PW\n' if arg[:1] == 'P' else '') + f'A:\\BOESE.EXE VOR{vz}\n' + ('' if name in EINZELN else f'A:\\BOESE.EXE {arg}\n') + f'A:\\BOESE.EXE GUT{gz}\n')
    nur = 'RD2.EXE'
    if name in EINZELN: nur = subprocess.run("awk '$4==\"S\"{print $1}' tools/budget.txt | grep -v 'RD2SETUP\\|INSTALL' | tr '\\n' ' '", shell=True, capture_output=True, text=True).stdout
    env = dict(os.environ, KERN32='1', NUR=nur, FMT='1440', SHELLZEILE=zeilen); 
    if name == 'com1': env['OHNECOM1'] = '1'
    lauf('bash', 'tools/mkdisk.sh', img, f'{T}/ae.txt', env=env); k = bytearray(open(f'{KOUT}/RDKERN.SYS', 'rb').read())
    open(f'{T}/RDKERN.SYS', 'wb').write(k); open(f'{T}/RDKERN.BIN', 'wb').write(k + b'x' * 65536)
    lauf('mcopy', '-o', '-i', img, f'{B}/BOESE.EXE', f'{B}/TESTB.K32', f'{T}/RDKERN.BIN', '::/')
    lauf('bash', 'tools/kernauf.sh', img, f'{T}/RDKERN.SYS')
    if name == 'ohnefpu':                         # Lader: beim Umschalten auch EM setzen, wie ein BIOS ohne Koprozessor
        x = open('out/RDLADER.SYS', 'rb').read(); y = x.replace(bytes.fromhex('0F20C00C01'), bytes.fromhex('0F20C00C05')); assert x != y
        open(f'{T}/LADER.EM', 'wb').write(y); lauf('mcopy', '-o', '-i', img, f'{T}/LADER.EM', '::/KERNEL.SYS')
    if name == 'leck': lauf('mcopy', '-o', '-i', img, f'{B}/TESTB.K32', '::/TESTF.K32')   # gleicher Treiber unter anderem Namen: einen geladenen Namen lehnt der Kern ab
    for f in (ser, mon):
        if os.path.exists(f): os.unlink(f)
    p = subprocess.Popen(['qemu-system-i386', '-cpu', '486' if name == 'pmuhr' else 'pentium', '-m', '15' if name == 'pmloch' else '16', '-display', 'none', '-no-reboot', '-rtc', 'base=2026-12-31T12:00:00,clock=vm', '-drive', f'file={img},format=raw,if=floppy',
                          '-boot', 'a', '-serial', f'file:{ser}', '-monitor', f'unix:{mon},server,nowait'], stdout=subprocess.DEVNULL, stderr=open(f'{T}/qemu.log', 'w'))
    t0 = time.time(); d = s = s1 = ''; n = 0; zeit = 120 if name in EINZELN else 60 if name != 'mitternacht' else 80; halt = 0; hatkopf = False
    def Q(b): return subprocess.run([sys.executable, 'test/qemu/qmon.py'] + b, env=dict(os.environ, QMON=mon), capture_output=True, text=True, timeout=20).stdout
    ende = {'rd2': 'SHELL: bereit.*SHELL: bereit', 'rd2oft': r'K32: starte A:\\COMMAND.COM.*GUT ENDE'}.get(name, '\nGUT ENDE')
    try:
        while time.time() - t0 < zeit and p.poll() is None:
            d = open(ser, 'rb').read().decode('latin-1').replace('\r', '') if os.path.exists(ser) else ''
            while d.count('\nHOST: ') > n: n += 1; time.sleep(.3); sfts += [sftref(mon)] if 'HOST: SFT' in d and os.path.exists(KARTE) else []; Q(['sendkey spc'])
            if re.search(ende, d, re.S): time.sleep(1.5 if name in EINZELN else .3); break
            if name == 'rd2' and not s1 and 'K32: ABSTURZ' in d: time.sleep(2); s1 = Q(['text']); Q(['sendkey spc'])   # der Rest von RD2 wartet auf eine Taste
            if name in HALT and ('KERNFEHLER' in d or 'TIEF' in d or 'gespeichert' in d):
                halt += 1
                if halt > 12: break
            elif 'K32: HALT' in d and halt == 0: halt = 1; time.sleep(1); break
            time.sleep(.25)
        if p.poll() is None: s = Q(['text'])
        if p.poll() is None and time.time() - t0 >= zeit: open(f'{T}/register.txt', 'w').write(monitor(mon, 'info registers'))
    finally:
        if p.poll() is None: p.kill()
        p.wait()
    d = open(ser, 'rb').read().decode('latin-1').replace('\r', ''); vor = re.search(r'^VOR$(.*?)^FALL ', d, re.M | re.S); teile = re.split(r'^GUT$', d, maxsplit=1, flags=re.M); werte = lambda t: dict((k, int(v)) for k, v in re.findall(r'^(.*?)(?: CF| --)? = (-?\d+)$', t, re.M))
    open(f'{T}/schirm.txt', 'w').write(s); w = werte(d); v = werte(vor.group(1) if vor else ''); g = werte(teile[1]) if len(teile) > 1 else {}; cf = set(re.findall(r'^(.*?) CF = ', d, re.M))
    def hol(n): r = subprocess.run(['mtype', '-i', img, '::/' + n], capture_output=True); return r.stdout if r.returncode == 0 else None
    r = eval(regel, {'w': w, 'd': d, 's': s, 's1': s1, 'cf': cf, 'hol': hol, 'MUSTER': MUSTER, 'g': g, 'sfts': sfts, 'nein': nein, 'heil': lambda: subprocess.run(['fsck.fat', '-n', img], capture_output=True).returncode == 0})
    if name in GRENZE and not r and re.search(r'FALL ENDE\nGUT|ging durch', d): r = None   # reine Emulation prueft Segmentgrenzen im V86-Modus nicht, erst KVM oder ein echter Prozessor
    m = re.search(r'^K32: (?:ABSTURZ|HALT).*$', d, re.M); ok(was, r, m.group(0)[5:75] if m else 'QEMU ohne KVM prueft die Segmentgrenze nicht' if r is None else '' if r else 'haengt oder endet ohne Absturzmeldung')
    if name != 'com1': ok('Protokoll des Kerns ist da', 'K32: RD2-Kern, Start' in d)
    if name in HALT: return aus
    ok('kein Halt des Kerns', 'K32: HALT' not in d and 'RD2-Kern angehalten' not in s)
    if name == 'rd2': return aus + [('ok     ' if subprocess.run(['fsck.fat', '-n', img], capture_output=True).returncode == 0 else 'FEHLER ') + 'rd2: Dateisystem heil']
    ok('naechstes Programm laeuft, Datei richtig geschrieben', 'GUT ENDE' in d and g.get('Schreiben') == 0 and g.get('Lesen') == 0 and hol('GUT.BIN') == (MUSTER * 3)[:16384] + MUSTER[:3616])
    ab = [f'{x} {v.get(x)} -> {g.get(x)}' for x in GLEICH if (v.get(x) != g.get(x) or x not in v) and x not in ANDERS.get(name, ())] if name != 'rd2oft' else []
    ok('Zustand danach wie vorher', not ab and g.get('48h') == 0 and g.get('Takt stimmt') == 1 and g.get('Treiber') == 1 and g.get('Treiberspeicher heil') == 1, ', '.join(ab)[:200])
    ok('Dateisystem heil', subprocess.run(['fsck.fat', '-n', img], capture_output=True).returncode == 0); return aus


namen = sys.argv[2:] or list(F); schlecht = offen = 0
with ThreadPoolExecutor(2) as ex:
    for a in ex.map(fall, namen):
        print('\n'.join(a), flush=True); schlecht |= any(x.startswith('FEHLER') for x in a); offen += sum(x.startswith('OFFEN') for x in a)
if offen: print(f'boese: {offen} Punkte nicht pruefbar (OFFEN)')
sys.exit(schlecht)
