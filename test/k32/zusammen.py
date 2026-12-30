#!/usr/bin/env python3
"""Zusammenspiel im DOS-freien Kern (docs/KERN32.md), gerufen von test/zusammen.sh: gesammeltes Schreiben gegen residente Programme, Takt, DPMI,
abgebrochene Aufrufe und mehrere Laufwerke. GPL v2 oder spaeter. Aufruf im Hauptordner: zusammen.py ORDNER [FALL ...]; KOUT: Ordner mit RDKERN.SYS und ATA.K32
  indos:2 indos:L   Programmende ueber INT 20h, Absturz: ein residentes Programm, das InDOS beachtet, darf DOS waehrend des Leerens nicht rufen
  wechsel   INT 8 schaltet zwischen zwei Aufgaben um, waehrend Gesammeltes faellig wird     rueck  DPMI-Rueckruf mit offenen Interrupts, ebenso
  leeren    zwei Laufwerke auf einer Platte, ein Leeren scheitert: beide melden es           frei   Schreibfehler auf D:, waehrend C: Cluster freigibt
  im13      Programm endet mitten in INT 13h, danach muss die Platte weiter gehen
  stapel    ein Taktbehandler wechselt mitten in INT 13h den Stapel im selben Segment und ruft DOS und INT 13h: das ist kein Sprung aus dem Aufruf
  krit:ata krit:bios   Sprung aus INT 24h heraus, danach muss Gesammeltes trotzdem hinaus     tief:ata tief:bios  Aufrufe schachteln, bis der Kern abweist
  roh:ata roh:bios   unformatierte Partition mit INT 21h AX=7305h roh lesen und beschreiben
  nest      waehrend das BIOS den Vermerk von C: schreibt, schreibt der Takt auf eine Platte an ATA.K32: beide FATs von C: bleiben gleich
  rohfat:7:bios ...   FAT-Sektor 0 roh lesen (7 INT 21h AX=7305h, 4 INT 13h AH=42h, 2 AH=02h) und so zurueckschreiben: der Vermerk bleibt
  setz:0 setz:1   Sektor 0 von FAT 1 oder 2 wird beim Setzen des Vermerks unbeschreibbar: sofort nur noch lesbar, nichts gilt faelschlich als gelungen;
              setz:0:R: auch nicht, wenn danach ein anderer Sektor roh geschrieben wird
  warte     zwei Interrupts zugleich, das Programm wartet mit HLT: der unwichtigere darf nicht liegen bleiben (langsame CPU)"""
import os, re, struct, subprocess, sys
B, KOUT, VOR, schlecht = os.path.abspath(sys.argv[1]), os.environ.get('KOUT', 'out'), 63, 0


def ok(was, gut, zusatz=''):
    global schlecht
    print(('ok     ' if gut else 'FEHLER ') + was + (f' ({zusatz})' if zusatz else ''), flush=True); schlecht |= not gut


def lauf(*a, **k): subprocess.run(a, check=True, stdout=subprocess.DEVNULL, **k)


def platte(f, *teile):                            # Sektoren je Partition; ab 66000 FAT32, sonst FAT16, 1 Sektor je Cluster; Ergebnis: ihre Anfaenge
    d, o, r = bytearray(512), VOR, []; d[510:512] = b'\x55\xAA'
    for i, n in enumerate(teile): d[446 + i * 16:462 + i * 16] = bytes([0, 1, 1, 0, 0xB if n > 66000 else 6, 15, 63, 40]) + struct.pack('<II', o, n); r.append((o, n)); o += n
    with open(f, 'wb') as h: h.write(d); h.truncate((o + 1007) // 1008 * 1008 * 512)
    for o, n in r: lauf('mformat', *(['-F'] if n > 66000 else []), '-i', f'{f}@@{o * 512}', '-c', '1', '-T', str(n), '-h', '16', '-s', '63', '-H', str(o), '::')
    return r


def start(T, zeilen, progs, drv, ata=False, zeit=60, mb=16, nurles=False):
    with open(f'{T}/ae.txt', 'w') as h: h.write('@echo off\n' + zeilen)
    lauf('bash', 'tools/mkdisk.sh', f'{T}/boot.img', f'{T}/ae.txt', env=dict(os.environ, KERN32='1', NUR='RD2.EXE', FMT='1440', SHELLZEILE=('DEVICE=A:\\ATA.K32\r\n' if ata else '') + 'SHELL=A:\\COMMAND.COM A:\\ /E:512 /P'))
    lauf('bash', 'tools/kernauf.sh', f'{T}/boot.img', f'{KOUT}/RDKERN.SYS'); lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{KOUT}/ATA.K32', *(f'{B}/{x}.COM' for x in progs), '::/')
    with open(f'{T}/com1.txt', 'w'): pass
    subprocess.run(['timeout', str(zeit), 'qemu-system-i386', '-cpu', 'pentium', '-m', str(mb), '-display', 'none', '-no-reboot', '-drive', f'file={T}/boot.img,format=raw,if=floppy' + (',readonly=on' if nurles else ''), '-boot', 'a', '-serial', f'file:{T}/com1.txt', *drv], stdout=subprocess.DEVNULL, stderr=open(f'{T}/qemu.log', 'w'))
    return open(f'{T}/com1.txt', 'rb').read().decode('latin-1').replace('\r', '')


def ide(f, mehr=''): return ['-drive', f'file={f},format=raw,if=ide,index=0{mehr}']
def fehler(f, regel): return ['-blockdev', f'{{"driver":"blkdebug","node-name":"d","image":{{"driver":"file","filename":"{f}"}},"inject-error":[{{"event":"none","errno":5,{regel}}}]}}', '-device', 'ide-hd,drive=d,bus=ide.0,werror=report,rerror=report']
def hol(f, name, o=VOR): return subprocess.run(['mtype', '-i', f'{f}@@{o * 512}', '::/' + name], capture_output=True, env=dict(os.environ, MTOOLS_SKIP_CHECK='1')).stdout   # ohne die Pruefung liest mtools kein FAT16 ohne den Vermerk "sauber beendet"


def heil(was, T, f, o, n):
    with open(f, 'rb') as h, open(f'{T}/fs', 'wb') as z: h.seek(o * 512); z.truncate(n * 512); [z.write(h.read(1 << 20)) for _ in range(0, n * 512, 1 << 20)]; z.truncate(n * 512)
    x = subprocess.run(['fsck.fat', '-n', f'{T}/fs'], capture_output=True, text=True); os.unlink(f'{T}/fs'); ok(was + 'fsck.fat ohne Befund', x.returncode == 0, '' if x.returncode == 0 else ' '.join(x.stdout.split('\n')[1:4]))


def ruhig(was, s, sturz=0): ok(was + 'Protokoll des Kerns da, kein Halt' + (f', {sturz} Abstuerze' if sturz else ', kein Absturz'), 'K32: RD2-Kern, Start' in s and 'K32: HALT' not in s and s.count('K32: ABSTURZ') == sturz, (re.findall('K32: (?:HALT|ABSTURZ).*', s) or [''])[0])


AUS = 'A:\\FDAPM.COM POWEROFF\n'


def fall(x):
    a = x.split(':'); T = f'{B}/{x.replace(":", "_")}'; os.makedirs(T, exist_ok=True); f, w = f'{T}/hd.img', x + ': '; ata = a[-1] == 'ata'
    if a[0] == 'indos':
        platte(f, 20000); s = start(T, 'A:\\DAUER.COM\n' + f'A:\\SCHREIB.COM {a[1]}\n' * 4 + 'A:\\WERTE.COM\n' + AUS, ['DAUER', 'SCHREIB', 'WERTE'], ide(f, ',throttling.iops-write=60'), zeit=120)
        z = [int(y, 16) for y in (re.search('WERTE.*: (.*)', s) or ['', '0 1 1'])[1].split()]; l = hol(f, 'LOG.DAT')
        ok(w + 'DOS waehrend des Leerens als belegt gemeldet', z[0] > 0 and z[1] == z[2] == 0, f'gut, Fehler, mitten in INT 13h: {z}'); ok(w + 'Datei des residenten Programms vollstaendig', l == b''.join(struct.pack('<H', i) * 256 for i in range(z[0])), f'{len(l)} Bytes')
        ok(w + 'Dateien des Programms richtig', all(hol(f, f'F0{chr(65 + i)}.DAT') == bytes([65 + i]) * 3000 for i in range(24))); heil(w, T, f, VOR, 20000); ruhig(w, s, 4 if a[1] == 'L' else 0)
    elif a[0] == 'wechsel':
        platte(f, 20000); s = start(T, 'A:\\WECHS.COM\n' + AUS, ['WECHS'], ide(f)); m = re.search(r'WECHS falsch: (\w+)/(\w+) (\w+)', s)
        ok(w + 'immer die Aufgabe, die laut Verwaltung laeuft', bool(m) and int(m[1], 16) == 0 and int(m[3], 16) > 100, m[0] if m else 'keine Meldung'); ruhig(w, s)
    elif a[0] == 'rueck':
        platte(f, 20000); s = start(T, 'A:\\RUECK.COM\n' + AUS, ['RUECK'], ide(f)); m = re.search(r'(\w+) Takte, RUECK falsche Worte auf dem Stapel: (\w+)', s)
        ok(w + 'Stapel des Rueckrufs unversehrt', bool(m) and int(m[1], 16) > 50 and int(m[2], 16) == 0, m[0] if m else 'keine Meldung'); ok(w + 'Datei geschrieben', len(hol(f, 'X.DAT')) == 3000); ruhig(w, s)
    elif a[0] == 'leeren':
        platte(f, 20000, 20000); s = start(T, 'A:\\ZWEI.COM\n' + AUS, ['ZWEI'], fehler(f, '"iotype":"flush","once":true'), ata=True); m = re.search('ZWEI C D: (.*)', s)
        ok(w + 'beide Laufwerke melden das gescheiterte Leeren', bool(m) and '0000' not in m[1], m[0] if m else 'keine Meldung'); ruhig(w, s)
    elif a[0] == 'frei':
        c, d = platte(f, 270000, 30000)
        with open(f'{T}/g', 'wb') as h: h.truncate(100 << 20)
        with open(f'{T}/k', 'wb') as h: h.write(b'x' * 2000)
        lauf('mcopy', '-i', f'{f}@@{c[0] * 512}', f'{T}/g', '::/GROSS.DAT'); lauf('mcopy', '-i', f'{f}@@{d[0] * 512}', f'{T}/k', '::/K.DAT'); os.unlink(f'{T}/g')
        with open(f, 'rb') as h: h.seek(d[0] * 512); fat = d[0] + struct.unpack_from('<H', h.read(512), 14)[0]
        s = start(T, 'A:\\FREI.COM\n' + AUS, ['FREI'], fehler(f, f'"iotype":"write","sector":{fat + 3}'), ata=True, zeit=200, mb=7)
        ok(w + 'D: nur noch lesbar, C: arbeitet weiter', 'K32: D: Schreibfehler' in s and 'K32: C: Schreibfehler' not in s and 'FREI 0000' in s); ok(w + 'neue Datei auf C: ganz da', len(hol(f, 'NEU.DAT')) == 60 << 20); heil(w, T, f, *c); ruhig(w, s); os.unlink(f)
    elif a[0] == 'im13':
        platte(f, 20000)
        with open(f'{T}/x', 'wb') as h: h.write(b'da')
        lauf('mcopy', '-i', f'{f}@@{VOR * 512}', f'{T}/x', '::/DA.DAT'); s = start(T, 'A:\\IM13.COM\nA:\\LIES.COM\n' + AUS, ['IM13', 'LIES'], ide(f, ',throttling.iops-read=30'))
        ok(w + 'mitten im Aufruf beendet, danach Lesen und Anlegen', 'IM13 beendet' in s and 'LIES 0000 0000' in s, (re.findall('LIES.*', s) or ['danach nichts mehr'])[0]); ruhig(w, s)
    elif a[0] == 'stapel':
        platte(f, 20000)
        with open(f, 'r+b') as h: h.seek(400 * 512); h.write(b''.join(struct.pack('<I', i * 2654435761 & 0xFFFFFFFF) for i in range(19600 * 128)))
        s = start(T, 'A:\\STAPEL.COM\n' + AUS, ['STAPEL'], ide(f, ',throttling.iops-read=30')); z = [int(y, 16) for y in (re.search('STAPEL (.*)', s) or ['', ''])[1].split()]
        ok(w + 'der Takt traf den Zugriff', len(z) == 5 and z[4] == 2, str(z)); ok(w + 'innen als belegt abgewiesen, DOS antwortet', len(z) == 5 and z[1] >> 8 == 0x80 and z[2] & 255 >= 5)
        ok(w + 'der unterbrochene Zugriff geht heil zu Ende', len(z) == 5 and z[0] >> 8 == 0 and z[3] == 0); ruhig(w, s)
    elif a[0] == 'krit':
        platte(f, 20000); s = start(T, 'A:\\KRIT.COM\n', ['KRIT'], ide(f), ata=ata, zeit=16, nurles=True)
        ok(w + 'aus INT 24h herausgesprungen, Datei nach 6 s auf der Platte', 'KRIT 6 s um' in s and hol(f, 'X.DAT') != b'', f'{len(hol(f, "X.DAT"))} Bytes'); heil(w, T, f, VOR, 20000); ruhig(w, s)
    elif a[0] == 'tief':
        platte(f, 20000); s = start(T, 'A:\\TIEF1A.COM\nA:\\LIES.COM\n' + AUS, ['TIEF1A', 'LIES'], ide(f), ata=ata, zeit=40)
        ok(w + 'innerer Dateiaufruf abgewiesen, der aeussere gelingt', 'TIEF abgewiesen' in s and len(hol(f, 'Y.DAT')) == 3000)
        ok(w + 'nur das Programm endet, das naechste laeuft', 'TIEF los' in s and 'TIEF kein Ende' not in s and 'LIES 0002 0000' in s); ok(w + 'Datei von davor ist da', len(hol(f, 'X.DAT')) == 3000); heil(w, T, f, VOR, 20000); ruhig(w, s, 1)
    elif a[0] == 'roh':
        o = platte(f, 20000, 20000)[1][0]
        with open(f, 'r+b') as h: h.seek(o * 512); h.write(bytes(64 * 512))
        s = start(T, 'A:\\ROH.COM\n' + AUS, ['ROH'], ide(f), ata=ata); z = (re.search('ROH (.*)', s) or ['', ''])[1].split()
        ok(w + 'unformatiert: Lesen, Schreiben und Zuruecklesen gehen', z[:4] == ['0000', '0000', '0000', '5AA5'], ' '.join(z) or 'keine Meldung'); ok(w + 'hinter dem Ende und ohne Laufwerk abgewiesen', len(z) == 6 and '0000' not in z[4:])
        with open(f, 'rb') as h: h.seek(o * 512); d = h.read(64 * 512); ok(w + 'genau Sektor 5 beschrieben', d == bytes(5 * 512) + b'\xA5\x5A' * 256 + bytes(58 * 512))
        heil(w + 'C: ', T, f, VOR, 20000); ruhig(w, s)
    elif a[0] == 'nest':
        fs = [f'{T}/{y}.img' for y in 'cxd']; [platte(y, 20000) for y in fs]; open(f'{T}/k', 'wb').write(b'x' * 3000); lauf('mcopy', '-i', f'{fs[0]}@@{VOR * 512}', f'{T}/k', '::/X.DAT'); lauf('cp', fs[0], fs[1])   # zwei gleiche Platten: ATA.K32 kann sie nicht zuordnen, das BIOS behaelt sie
        with open(f'{T}/k', 'wb') as h: h.write(b'y' * 90000)
        lauf('mcopy', '-i', f'{fs[2]}@@{VOR * 512}', f'{T}/k', '::/Y.DAT')
        s = start(T, 'A:\\NEST.COM\n' + AUS, ['NEST'], ['-global', 'isa-fdc.bootindexA=0'] + [y for i, (k, g, bus) in enumerate((('c', ',throttling.iops-total=2', 'ide.1,unit=0'), ('x', '', 'ide.1,unit=1'), ('d', '', 'ide.0,unit=0'))) for y in ('-drive', f'file={T}/{k}.img,format=raw,if=none,id={k}{g}', '-device', f'ide-hd,drive={k},bus={bus},bootindex={i + 1}')], ata=True)
        ok(w + 'der Takt traf das Schreiben des Vermerks', 'NEST Treffer 1' in s, (re.findall('NEST.*', s) or ['keine Meldung'])[0])
        for k, y in zip('CDE', fs): heil(f'{w}{k}: ', T, y, VOR, 20000)
        ruhig(w, s)
    elif a[0] == 'rohfat':
        platte(f, 20000); s = start(T, f'A:\\ROHFAT.COM {a[1]}\n' + AUS, ['ROHFAT'], ide(f), ata=ata); z = (re.search('ROHFAT (.*)', s) or ['', ''])[1].split()
        with open(f, 'rb') as h: h.seek(VOR * 512); b = h.read(20000 * 512)
        o, n = 512 * struct.unpack_from('<H', b, 14)[0], 512 * struct.unpack_from('<H', b, 22)[0]
        ok(w + 'gelesen und zurueckgeschrieben', len(z) == 3 and z[0] == z[2] == '0000', str(z)); ok(w + 'gilt danach noch als sauber beendet', b[o + 3] & 0x80 and b[o + n + 3] & 0x80, b[o:o + 4].hex()); heil(w, T, f, VOR, 20000); ruhig(w, s)
    elif a[0] == 'setz':
        platte(f, 20000)
        with open(f, 'rb') as h: h.seek(VOR * 512); b = h.read(512)
        sek = VOR + struct.unpack_from('<H', b, 14)[0] + int(a[1]) * struct.unpack_from('<H', b, 22)[0]
        with open(f'{T}/regel', 'w') as h: h.write(''.join(f'[set-state]\nevent = "write_aio"\nstate = "{i}"\nnew_state = "{i + 1}"\n' for i in range(1, 12)) + f'[inject-error]\nevent = "write_aio"\nerrno = "5"\nstate = "12"\nsector = "{sek}"\n')   # bis zum 11. Schreibzugriff geht alles
        s = start(T, f'A:\\SETZ.COM {a[2] if len(a) > 2 else ""}\n' + AUS, ['SETZ'], ['-drive', f'file=blkdebug:{T}/regel:{f},format=raw,if=ide,index=0,werror=report,rerror=report'], zeit=90)
        ok(w + 'erste Datei gut, Fehler erst beim Setzen des Vermerks', 'SETZ 1 g g g' in s and 'nur noch lesbar' in s and s.index('SETZ 1') < s.index('nur noch lesbar')); z = re.sub(r'K32: [^\n]*\n', '', s.replace('\r', '')); da = [i for i in '123' if f'SETZ {i} g g g' in z]   # Meldungen des Kerns stehen mitten in der Zeile
        ok(w + 'was als gelungen gemeldet wurde, ist da', da == ['1'] and len(hol(f, 'NEU1.DAT')) == 3000 and hol(f, 'NEU1.DAT')[:200] == open(f'{B}/SETZ.COM', 'rb').read()[:200], f'gelungen {da}'); ruhig(w, s)
    elif a[0] == 'warte':
        s = start(T, 'A:\\WARTE.COM\n' + AUS, ['WARTE'], ['-icount', 'shift=9,sleep=on'], zeit=200); m = re.search(r'WARTE (\w+) (\w+) (\w+)', s)
        ok(w + 'Echtzeituhr meldet sich immer, neben dem Takt', bool(m) and int(m[1], 16) <= 4, f'laengste Pause {int(m[1], 16)} von {int(m[2], 16)} Takten, {int(m[3], 16)} Interrupts' if m else 'keine Meldung'); ruhig(w, s)
    else: ok(f'unbekannter Fall {x}', False)


for x in sys.argv[2:] or 'indos:2 indos:L wechsel rueck leeren frei im13 stapel krit:ata krit:bios tief:ata tief:bios roh:ata roh:bios nest rohfat:7:bios rohfat:4:bios rohfat:2:bios rohfat:7:ata rohfat:4:ata rohfat:2:ata setz:0 setz:1 setz:0:R warte'.split(): fall(x)
sys.exit(schlecht)
