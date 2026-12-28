#!/usr/bin/env python3
"""Stromausfall und Schreibfehler am DOS-freien Kern (docs/KERN32.md), gerufen von test/strom.sh. GPL v2 oder spaeter.
Aufruf im Hauptordner: strom.py ORDNER FALL ...    ORDNER: Arbeitsordner mit STROM.EXE; KOUT: Ordner mit RDKERN.SYS und ATA.K32 (Vorgabe out)
  strom:16:ata  strom:32:ata  strom:16:bios    QEMU schreibt jeden Zugriff mit (blklogwrites). Geprueft wird der Stand nach jedem einzelnen Zugriff,
                dazu Staende, bei denen zwischen zwei Leerbefehlen nur ein Teil angekommen ist (nur ata: das BIOS leert nicht).
  sammel:16:ata usw., auch 12 und bios   dasselbe mit Marken ueber DOS, die kein Leeren ausloesen: viele Dateien in einem Schreibabschnitt. Erlaubt ist
                jeder Stand seit dem letzten Befehl, der Dauerhaftigkeit verspricht (AH=0Dh, AH=68h, gut 1 s Ruhe); das Dateisystem muss immer heil sein.
  ende:ART      ART = 64, 92, 19 (Neustart), apm, panik (das Programm stuerzt ab): gleich nach dem letzten Schliessen; rechnen, dpmi: danach rechnet das Programm nur noch;
                still: es ruft dabei das BIOS am Zeitgeber nicht mehr, dessen Uhr steht; mitternacht: sie springt auf 0; strg: Strg+Alt+Entf; alles muss auf der Platte stehen
                halt: ein residentes Programm stuerzt bei jedem Takt ab, bis der Kern anhaelt; ebenso, samt einer noch offenen Datei
                kern, tief: der Kern selbst stuerzt ab (Treiber TESTB.K32, Kernstapel laeuft ueber): dann darf nichts mehr geschrieben werden
  spaet:ORT     Schreibfehler, den erst das spaetere Leeren bemerkt; einmal: nur das erste Leeren scheitert; leser: die neue Datei ist schon wieder zum Lesen offen
  cd            INT 2Fh AH=15h an RDCD.COM, waehrend Gesammeltes faellig wird; cd:dpmi dasselbe ueber INT 31h AX=0300h, mit Blick auf den Anschluss
  fehler:ORT    ORT = eintrag, fat, daten, leeren, vermerk: Schreibfehler auf einem Sektor (blkdebug)
  pruef:16 pruef:32   DPRUEF.EXE an einem Stand mitten im Verschieben, den strom:..:ata aufgehoben hat; vorher meldet der Kern ihn beim Start
In jedem geprueften Stand mit verlorenen Clustern, zwei Eintraegen auf einer Kette oder zu langer Kette muss der Vermerk in FAT[1] "unsauber" sein;
FAT12 hat keinen, dort bleibt FAT[1] unberuehrt."""
import array, collections, os, random, re, socket, struct, subprocess, sys, time
B, KOUT = os.path.abspath(sys.argv[1]), os.environ.get('KOUT', 'out')
VOR, schlecht = 63, 0


def ok(was, gut, zusatz=''):
    global schlecht
    print(('ok     ' if gut else 'FEHLER ') + was + (f' ({zusatz})' if zusatz else ''), flush=True); schlecht |= not gut


def heil(was, s, erlaubt=()):                     # das Kernprotokoll muss da sein (RDKERN=COM1, tools/mkdisk.sh), Halt und Absturz nur, wo der Fall sie verlangt
    fund = [x for x in ('HALT', 'ABSTURZ') if 'K32: ' + x in s]; ok(was + 'Protokoll des Kerns da, ' + ('mit ' + ' und '.join(erlaubt) if erlaubt else 'kein Halt, kein Absturz'), 'K32: RD2-Kern, Start' in s and fund == list(erlaubt), (re.findall('K32: (?:HALT|ABSTURZ).*', s) or [''])[0])


def lauf(*a): subprocess.run(a, check=True, stdout=subprocess.DEVNULL)


# ---- Arbeitsplan und das, was danach auf der Platte stehen muss ----
def plan(ft):
    sek = 256 if ft == 16 else 128                # Cluster je FAT-Sektor, 1 Cluster = 1 Sektor
    z, n = [], [0]

    def neu(p, l, st=4096): n[0] += 1; z.append(('N', p, p.split('\\')[-1].split('.')[0], n[0], l, st))
    z += [('O', 'EINS'), ('O', 'ZWEI')]
    neu('A.DAT', 5000); neu('EINS\\B.DAT', 700, 300); neu('GROSS.DAT', sek * 512 * 2 + 3000, 8192)
    n[0] += 2; z.append(('Z', 'EINS\\C.DAT', 'C', n[0] - 1, 30000, 1500, 'D.DAT', 'D', n[0], 26000, 2048))
    z.append(('A', 'EINS\\C.DAT', 'C', n[0] - 1, 30000 + sek * 512, 4096)); z.append(('K', 'GROSS.DAT', 9000)); neu('E.DAT', 40000)
    neu('A.DAT', 9000); neu('A.DAT', 2000, 512); z.append(('D', 'EINS\\C.DAT')); neu('F.DAT', 50000, 8192); z.append(('M', 'F.DAT', 'ZWEI\\F.DAT')); z.append(('M', 'EINS\\B.DAT', 'ZWEI\\B.DAT'))
    for i in range(20): neu(f'ZWEI\\V{i}.DAT', 100 + i * 90, 512)   # der Ordner waechst ueber mehrere Cluster
    z += [('O', 'EINS\\TIEF')]; neu('EINS\\TIEF\\G.DAT', 3000); z += [('D', 'ZWEI\\V3.DAT'), ('D', 'ZWEI\\V4.DAT'), ('M', 'ZWEI\\V5.DAT', 'EINS\\TIEF\\V5.DAT'), ('O', 'WEG'), ('R', 'WEG')]
    z.append(('A', 'E.DAT', 'E', next(x[3] for x in z if x[1] == 'E.DAT'), 350000, 1000)); z.append(('D', 'GROSS.DAT'))   # kleine Stuecke laufen durch den Zwischenspeicher und verdraengen dort FAT-Sektoren
    neu('H.DAT', 20000); z.append(('K', 'E.DAT', 0)); z.append(('D', 'ZWEI\\F.DAT')); neu('EINS\\I.DAT', 60000, 8192)
    return z


def staende(z):                                   # je Befehl: {Pfad: (Kennung, Fassung, Laenge)} oder None fuer Ordner
    s = {}; r = [{}]
    for c in z:
        s = dict(s); a = c[0]
        if a in 'NYZ':
            for i in range(1, len(c), 5): s[c[i]] = (c[i + 1], c[i + 2], c[i + 3])
        elif a == 'A': s[c[1]] = (c[2], c[3], c[4])
        elif a == 'K': s[c[1]] = s[c[1]][:2] + (c[2],)
        elif a in 'DR': del s[c[1]]
        elif a == 'M': s[c[2]] = s.pop(c[1])
        elif a == 'O': s[c[1]] = None
        r.append(s)
    return r


_inh = {}


def inhalt(kenn, ver, blk):
    k = (kenn, ver, blk)
    if k not in _inh: t = b'%-8s %04d %08d ' % (kenn.encode(), ver, blk); _inh[k] = t + bytes((blk * 7 + i + ver) & 255 for i in range(len(t), 512))
    return _inh[k]


# ---- eigener Pruefer: Verzeichnisbaum, Ketten, doppelt belegte Cluster, Inhalt ----
class Platte:
    def __init__(s, d, ft):
        s.d, s.ft, s.marke, s.geteilt, o = d, ft, 0, None, VOR * 512; w = lambda x: struct.unpack_from('<H', d, o + x)[0]
        s.fat = o + w(14) * 512; fs = w(22) or struct.unpack_from('<I', d, o + 36)[0]; s.wurzel = s.fat + d[o + 16] * fs * 512; s.nw = w(17)
        s.vb = {12: None, 16: (s.fat + 3, 0x80), 32: (s.fat + 7, 8)}[ft]; s.unstimmig = []
        s.dat = s.wurzel + s.nw * 32; s.bpc = d[o + 13] * 512; n = w(19) or struct.unpack_from('<I', d, o + 32)[0]; s.ncl = (o + n * 512 - s.dat) // s.bpc; s.rcl = struct.unpack_from('<I', d, o + 44)[0] if ft == 32 else 0

    def sauber(s): return s.vb is None or bool(s.d[s.vb[0]] & s.vb[1])   # Vermerk "sauber beendet" in FAT[1]; FAT12 hat keinen

    def verloren(s):                              # Zahl der belegten Cluster, die zu nichts gehoeren
        if s.ft == 12: return sum(s.fatwert(c) != 0 for c in range(2, s.ncl + 2)) - len(s.belegt)
        w = array.array('H' if s.ft == 16 else 'I'); w.frombytes(s.d[s.fat + 2 * w.itemsize:s.fat + (s.ncl + 2) * w.itemsize]); return s.ncl - w.count(0) - len(s.belegt)

    def fatwert(s, c):
        if s.ft == 12: w = struct.unpack_from('<H', s.d, s.fat + c * 3 // 2)[0]; return w >> 4 if c & 1 else w & 0xFFF
        return struct.unpack_from('<H', s.d, s.fat + c * 2)[0] if s.ft == 16 else struct.unpack_from('<I', s.d, s.fat + c * 4)[0] & 0x0FFFFFFF

    def kette(s, c, wer, belegt, fehl):
        r = []; ende = {12: 0xFF8, 16: 0xFFF8, 32: 0x0FFFFFF8}[s.ft]
        while True:
            if (c < 2 or c >= s.ncl + 2) and s.ft == 12 and r and r[-1] * 3 // 2 & 511 == 511: s.geteilt = wer   # bekannte Grenze: der Eintrag liegt in zwei Sektoren
            if c < 2 or c >= s.ncl + 2: fehl.append(f'{wer}: Kette zeigt auf {c:x} (Glied {len(r)})'); return r
            if c in belegt and belegt[c] != wer: fehl.append(f'{wer} und {belegt[c]}: Cluster {c} doppelt belegt'); return r
            if c in belegt: fehl.append(f'{wer}: Kette im Kreis'); return r
            belegt[c] = wer; r.append(c)
            c = s.fatwert(c)
            if c >= ende: return r

    def lies(s, namen, doppelt=()):               # {Pfad: (Kennung, Fassung, Laenge) oder None}, Fehlerliste. doppelt: Paare, die beim Verschieben dieselbe Kette haben duerfen
        fehl, belegt, da, anf = [], {}, {}, {}; s.unstimmig = []

        def ordner(pfad, c):
            if c == 0 and s.ft != 32: orte = [s.wurzel + i * 32 for i in range(s.nw)]
            else: orte = [s.dat + (k - 2) * s.bpc + i * 32 for k in s.kette(c or s.rcl, pfad or 'Wurzel', belegt, fehl) for i in range(s.bpc // 32)]
            for n, o in enumerate(orte):
                e = s.d[o:o + 32]
                if not e[0]: return
                if e[0] == 0xE5 or e[11] & 8: continue
                st, gr = struct.unpack_from('<H', e, 26)[0] | (struct.unpack_from('<H', e, 20)[0] << 16 if s.ft == 32 else 0), struct.unpack_from('<I', e, 28)[0]
                name = e[:8].decode('latin-1').rstrip() + ('.' + e[8:11].decode('latin-1').rstrip() if e[8:11] != b'   ' else '')
                if pfad and n < 2:
                    if name != '..'[:n + 1] or n == 0 and st != c: fehl.append(f'{pfad}: Eintrag {n} ist {name!r}')
                    continue
                p = pfad + '\\' + name if pfad else name
                if p == 'MARKE.DAT': s.marke = s.dat + (st - 2) * s.bpc >> 9; s.kette(st, p, belegt, fehl); continue
                if p not in namen: fehl.append(f'Muell im Ordner {pfad or "Wurzel"}: {bytes(e[:11])!r}'); return
                if p in da: fehl.append(f'{p}: zweimal im selben Ordner'); continue
                if e[11] & 16:
                    da[p] = None
                    if st == 0: fehl.append(f'{p}: Ordner ohne Cluster')
                    else: ordner(p, st)
                    continue
                if st in anf and frozenset((anf[st], p)) in doppelt: da[p] = da[anf[st]]; s.unstimmig.append(f'{anf[st]} und {p} auf derselben Kette'); continue
                k = s.kette(st, p, belegt, fehl) if st else []
                if st: anf[st] = p
                if gr > len(k) * s.bpc: fehl.append(f'{p}: {gr} Bytes, Kette nur {len(k)} Cluster'); da[p] = ('?', 0, gr); continue
                if len(k) > (gr + s.bpc - 1) // s.bpc: s.unstimmig.append(f'{p}: Kette laenger als die Datei')
                sek = [s.dat + (x - 2) * s.bpc + i * 512 for x in k for i in range(s.bpc // 512)][:(gr + 511) // 512]; kenn, ver = '', 0
                if gr:
                    try: t = s.d[sek[0]:sek[0] + 23].decode('ascii').split(); kenn, ver = t[0], int(t[1])
                    except (UnicodeDecodeError, IndexError, ValueError): fehl.append(f'{p}: fremder Inhalt am Anfang'); kenn = '?'
                if kenn not in ('', '?'):
                    for i, x in enumerate(sek):
                        m = min(512, gr - i * 512)
                        if s.d[x:x + m] != inhalt(kenn, ver, i)[:m]: fehl.append(f'{p}: falscher Inhalt in Sektor {i} von {len(sek)}'); break
                da[p] = (kenn, ver, gr)
        s.geteilt = None; ordner('', 0); s.belegt = belegt; n = s.verloren()
        if n: s.unstimmig.append(f'{n} verlorene Cluster')
        if s.vb and s.unstimmig and s.sauber(): fehl.append(f'Vermerk sauber, aber {s.unstimmig[0]}')
        if not s.vb and (s.d[s.fat + 1] >> 4 | s.d[s.fat + 2] << 4) != 0xFFF: fehl.append('FAT12: FAT[1] veraendert')   # dort gibt es den Vermerk nicht
        return da, fehl


def vergleich(da, soll, neu, c):                  # soll: Stand vor Befehl c, neu: danach; c None = nichts in Arbeit
    f = []; arbeit = set() if c is None else {x for x in list(soll) + list(neu) if soll.get(x, 0) != neu.get(x, 0)} | ({c[i] for i in range(1, len(c), 5)} if c[0] in 'NZ' else set())
    gl = lambda v: v if v is None or v[2] else ('', 0, 0)   # leere Dateien haben keinen Inhalt
    for p, v in soll.items():
        if p not in arbeit and (p not in da or gl(da[p]) != gl(v)): f.append(f'{p}: {da.get(p, "fehlt")} statt {v}')
    for p in da:
        if p not in soll and p not in arbeit: f.append(f'{p}: wieder da')
    if c and c[0] == 'M' and c[1] not in da and c[2] not in da: f.append(f'{c[1]} beim Verschieben verschwunden')
    for p in arbeit:
        if p not in da or da[p] is None: continue
        gut = [x for x in (soll.get(p), neu.get(p)) if x] + ([('', 0, 0)] if c[0] in 'NZK' else [])
        if gl(da[p]) not in [gl(x) for x in gut]: f.append(f'{p}: {da[p]} in Arbeit, erlaubt {gut}')
    if c and c[0] in 'NZAK':
        for p in arbeit:
            if p in soll and p not in da: f.append(f'{p}: beim Aendern verschwunden')
    return f


HARMLOS = re.compile(r'^(fsck\.fat|Checking|Leaving|Reclaim|Reclaimed|\S+: \d+ files|FATs differ|There are differences|Free cluster summary|  (File size is .*cluster chain length is >|Truncating)|.* file\(s\)|\s*$|/|  Free cluster|Orphan|  \(|.*unused cluster|Dirty bit|\s*Automatically|  Using first FAT|  Auto-correcting)')


def fsck(f, zieht=False):                         # zieht: beim Verschieben duerfen zwei Eintraege auf dieselbe Kette zeigen, die einzige Ausnahme
    r = subprocess.run(['fsck.fat', '-n', f], capture_output=True, text=True); return [] if r.returncode == 0 else [x for x in r.stdout.split('\n') if not HARMLOS.match(x) and not (zieht and re.match('  share clusters|  Truncating|  File size is .*length is 0 bytes', x))]


def anlegen(T, ft, weg, z, stur=False):
    n = {12: 8000, 16: 20000, 32: 72000}[ft]; f = f'{T}/hd.img'; ein = b'MUELL%03dDAT ' + b'\0' * 10 + b'\x21\x5a\x21\x5a\x99\x09' + struct.pack('<I', 77777)
    with open(f, 'wb') as h:                      # freier Platz voller glaubhafter Verzeichniseintraege: Ungenulltes faellt auf
        d = bytearray(512); d[446:462] = bytes([0x80, 1, 1, 0, {12: 1, 16: 6, 32: 0xB}[ft], 15, 63, 40]) + struct.pack('<II', VOR, n); d[510:512] = b'\x55\xAA'; h.write(d + bytes(512 * (VOR - 1)))
        s = b''.join(ein % i for i in range(16)); assert len(s) == 512; h.write(bytes(64 * 512) + s * (n - 64));   # der reservierte Bereich bleibt leer, mformat fuellt ihn nicht ganz
        h.write(bytes((1008 - (n + VOR) % 1008) * 512))
    lauf('mformat', '-i', f'{f}@@{VOR * 512}', *(['-F'] if ft == 32 else []), '-c', '2' if ft == 12 else '1', '-T', str(n), '-h', '16', '-s', '63', '-H', str(VOR), '-v', 'STROM', '::')
    if stur == 'M':
        with open(f'{T}/marke', 'wb') as h: h.write(b'M' * 512)
        lauf('mcopy', '-i', f'{f}@@{VOR * 512}', f'{T}/marke', '::/MARKE.DAT')
    startdisk(T, z, weg, stur); return f


def startdisk(T, z, weg, stur):                   # stur: Aufruf von STROM.EXE, True = S
    with open(f'{T}/PLAN.TXT', 'w', newline='\r\n') as h: h.write(''.join(c[0] + ''.join(' ' + ('C:\\' + str(x) if str(x).endswith('.DAT') or c[0] in 'ORG' else str(x)) for x in c[1:]) + '\n' for c in z))
    with open(f'{T}/ae.txt', 'w') as h: h.write(f'@echo off\nA:\\STROM.EXE {"S" if stur is True else stur or ""}\nA:\\FDAPM.COM POWEROFF\n')
    lauf('env', 'KERN32=1', 'NUR=ATA.K32', 'FMT=720', 'SHELLZEILE=' + ('DEVICE=A:\\ATA.K32\r\n' if weg == 'ata' else '') + 'SHELL=A:\\COMMAND.COM A:\\ /E:512 /P', 'bash', 'tools/mkdisk.sh', f'{T}/boot.img', f'{T}/ae.txt')
    lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{B}/STROM.EXE', f'{T}/PLAN.TXT', f'{KOUT}/ATA.K32', '::/'); lauf('bash', 'tools/kernauf.sh', f'{T}/boot.img', f'{KOUT}/RDKERN.SYS')


MB = os.environ.get('MB', '7')                    # Speicher des Rechners: bis 4 MB hat der Kern den kleinsten Zwischenspeicher
def qemu(T, *a, zeit=100):
    ser = f'{T}/com1.txt'
    if os.path.exists(ser): os.unlink(ser)
    subprocess.run(['timeout', str(zeit), 'qemu-system-i386', '-cpu', 'pentium', '-m', MB, '-display', 'none', '-no-reboot', '-drive', f'file={T}/boot.img,format=raw,if=floppy', '-boot', 'a', '-serial', f'file:{ser}', *a], stdout=subprocess.DEVNULL, stderr=open(f'{T}/qemu.log', 'w'))
    return open(ser, 'rb').read().decode('latin-1').replace('\r', '')


def mitschnitt(f):                                # blklogwrites: Kopf, dann je Eintrag ein Sektor Kopf und die Daten; Ergebnis (Sektor, Daten), None = Leerbefehl
    d = open(f, 'rb').read(); n = struct.unpack_from('<Q', d, 16)[0]; p, r = 512, []
    while len(r) < n and p + 32 <= len(d):
        s, k, fl, _ = struct.unpack_from('<QQQQ', d, p); p += 512
        if fl & 1: r.append(None)
        if k and not fl & 4: r.append((s, d[p:p + k * 512])); p += k * 512
        elif not fl & 1: r.append((0, b''))
    return [x for x in r if x is None or x[1]]


def zeige(fehler):                                # nach Art zusammengefasst, je ein Beispiel
    art = collections.OrderedDict()
    for y in fehler: k = re.sub(r"^.*Befehl \d+ \('?(\w).*?\): .*?: ", r'\1: ', y); k = re.sub(r'[0-9a-f]*\d[0-9a-f]*|b?\'.*|EINS\S*', '#', k)[:60]; art.setdefault(k, [0, y])[0] += 1
    for n, y in sorted(art.values(), reverse=True)[:12]: print(f'info     {n}x wie {y}')


def strom(ft, weg):
    T = f'{B}/strom_{ft}_{weg}'; os.makedirs(T, exist_ok=True); z = plan(ft); st = staende(z); namen = {p for s in st for p in s}; f = anlegen(T, ft, weg, z); vorher = bytearray(open(f, 'rb').read())
    with open(f'{T}/log', 'wb'): pass
    s = qemu(T, '-blockdev', f'driver=file,filename={f},node-name=f', '-blockdev', f'driver=file,filename={T}/log,node-name=l', '-blockdev', 'driver=blklogwrites,node-name=d,file=f,log=l,log-sector-size=512', '-device', 'ide-hd,drive=d,bus=ide.0')
    was = f'FAT{ft} ueber {"ATA.K32" if weg == "ata" else "BIOS"}: '; ok(was + 'Programm bis zum Ende, ohne Fehler', 'STROM ENDE' in s and 'FEHL' not in s and 'HALT' not in s, (re.findall('FEHL.*|K32: HALT.*', s) or [''])[0])
    heil(was, s)
    if weg == 'ata': ok(was + 'Treiber bedient die Platte', 'laeuft ueber ATA' in s)
    log = mitschnitt(f'{T}/log'); os.unlink(f'{T}/log'); d = bytearray(vorher); pl = Platte(d, ft); nr = -1; fehler, anz, erst = [], 0, None; leer = sum(x is None for x in log)
    print(f'info   {was}{len(z)} Befehle, {len(log) - leer} Schreibzugriffe, {sum(len(x[1]) for x in log if x) >> 9} Sektoren, {leer} Leerbefehle')

    letzt = [None, None]

    def pruefe(nr, wo, x=None):                   # x: nur dieser Zugriff kam dazu; traf er einen Cluster, der zu nichts gehoert, gilt der letzte Befund weiter
        c = z[nr] if nr < len(z) else None; paar = {frozenset(c[1:3])} if c and c[0] == 'M' else set()
        if not (x and letzt[0] == paar and x[0] * 512 >= pl.dat and (x[0] * 512 - pl.dat) // pl.bpc + 2 not in pl.belegt): letzt[:] = paar, pl.lies(namen, paar)
        da, fe = letzt[1]; return [f'{wo}, Befehl {nr + 1} {c and c[:2]}: {x}' for x in fe + vergleich(da, st[nr], st[min(nr + 1, len(z))], c)]

    def marke(x): m = re.match(rb'RDMARKE (\d+)', x[1]) if x and x[0] < VOR else None; return int(m[1]) if m else None
    # 1: der Reihe nach
    h = open(f'{T}/stand.img', 'w+b'); h.write(d[VOR * 512:]); tief, je = [], max(1, (len(log) - leer) // 60); unst = dopp = 0
    for i, x in enumerate(log):
        if not x: continue
        d[x[0] * 512:x[0] * 512 + len(x[1])] = x[1]; m = marke(x)
        if m is not None: nr = m
        elif x[0] >= VOR: h.seek((x[0] - VOR) * 512); h.write(x[1])
        if nr < 0: continue
        anz += 1; fehler += pruefe(nr, f'Zugriff {i}', x); unst += bool(pl.unstimmig)
        if any('derselben Kette' in y for y in pl.unstimmig):
            dopp += 1
            if dopp == 1: open(f'{B}/doppelt_{ft}_{weg}.img', 'wb').write(d)   # fuer pruef:
        if anz % je == 0: h.flush(); tief += [f'Zugriff {i}: {y}' for y in fsck(h.name, nr < len(z) and z[nr][0] == 'M')]
    h.close(); os.unlink(h.name); ok(f'{was}Stand nach jedem von {anz} Zugriffen', not fehler and anz > 100, f'{len(fehler)} Befunde' if fehler else '')
    zeige(fehler)
    ok(f'{was}fsck.fat an {anz // je} Staenden, nur verlorene Cluster', not tief, f'{len(tief)} Zeilen' if tief else ''); [print('info     ' + y) for y in tief[:4]]
    ok(f'{was}unstimmige Staende kamen vor und waren alle als unsauber vermerkt', unst and dopp and not any('Vermerk' in y for y in fehler), f'{unst}, davon {dopp} mit zwei Eintraegen auf einer Kette'); ok(was + 'am Ende sauber vermerkt', pl.sauber() and not pl.unstimmig)
    # 2: zwischen zwei Leerbefehlen kommt nur ein Teil an
    if weg == 'ata':
        d[:] = vorher; letzt[0] = None; rnd = random.Random(1); fehler, anz, offen, nr = [], 0, [], -1; proben = 4 if ft == 16 else 3
        for i, x in enumerate(log + [None]):
            if x and marke(x) is not None: fest = nr; nr = marke(x)
            if x: offen.append(x)
            if x and marke(x) is None: continue       # geprueft wird an jeder Marke (alles Gemeldete muss da sein) und vor jedem Leerbefehl
            if nr >= 0 and offen:
                for k in range(proben):
                    alt = []
                    n_ = nr
                    teil = [y for y in offen if marke(y) is None and rnd.random() < (.5, .2, .8, 0)[k]]
                    for y in teil: a = y[0] * 512; alt.append((a, bytes(d[a:a + len(y[1])]))); d[a:a + len(y[1])] = y[1]
                    anz += 1; fehler += pruefe(n_, f'vor Zugriff {i}, {len(teil)} von {len(offen)}')
                    for a, y in reversed(alt): d[a:a + len(y)] = y
            if x is None:
                for y in offen: d[y[0] * 512:y[0] * 512 + len(y[1])] = y[1]
                offen = []
        ok(f'{was}umgeordnet zwischen Leerbefehlen, {anz} Staende', not fehler and anz > 50, f'{len(fehler)} Befunde' if fehler else '')
        zeige(fehler)


def plan_sammel(ft):                              # der alte Plan in drei Abschnitten, dazu, was nur beim Sammeln vorkommt; F, Y, W und T stehen am Ende jedes Abschnitts
    a = plan(ft); z = a[:14] + [('F',)] + a[14:36] + [('W', 45)] + a[36:]; n = [500]

    def neu(p, l, st=4096, was='N'): n[0] += 1; z.append((was, p, p.split('\\')[-1].split('.')[0], n[0], l, st))
    neu('LETZT.DAT', 3000, was='Y'); z.append(('O', 'VIELE'))
    for i in range(60): neu(f'VIELE\\K{i}.DAT', 300 + i * 70, 1024)                           # viele Dateien in einem Abschnitt
    for i in range(0, 60, 2): z.append(('D', f'VIELE\\K{i}.DAT'))                              # loeschen und im selben Abschnitt neu belegen
    for i in range(40): neu(f'VIELE\\N{i}.DAT', 2500 - i * 50, 1024)
    z.append(('F',))
    for i in range(1, 40, 2): neu(f'VIELE\\K{i}.DAT', 1200 + i * 10)                          # ueberschreiben
    z.append(('T', 45, '16'))
    for i in range(8):                                                                         # sicheres Schreiben: neue Datei, alte weg, umbenennen
        neu('VIELE\\TMP.DAT', 900 + i * 300); z[-1] = z[-1][:2] + (f'K{i * 2 + 1}',) + z[-1][3:]; z.append(('D', f'VIELE\\K{i * 2 + 1}.DAT')); z.append(('M', 'VIELE\\TMP.DAT', f'VIELE\\K{i * 2 + 1}.DAT'))
    for i in range(5): z += [('O', f'ORD{i}')]; neu(f'ORD{i}\\X{i}.DAT', 2000); z += [('O', f'ORD{i}\\UNTER')]; neu(f'ORD{i}\\UNTER\\Y{i}.DAT', 700)
    z.append(('T', 45, '21'))
    for i in range(4): z += [('D', f'ORD{i}\\UNTER\\Y{i}.DAT'), ('R', f'ORD{i}\\UNTER'), ('M', f'ORD{i}\\X{i}.DAT', f'VIELE\\X{i}.DAT'), ('R', f'ORD{i}')]; z.append(('O', f'ORD{i + 5}')); neu(f'ORD{i + 5}\\Z{i}.DAT', 1500)
    neu('LANG.DAT', 3000); z.append(('A', 'LANG.DAT', 'LANG', n[0], 90000, 4096)); z.append(('K', 'LANG.DAT', 41000)); z.append(('A', 'LANG.DAT', 'LANG', n[0], 60000, 4096)); z.append(('T', 45, '2F'))
    k = n[0]; z += [('K', 'LANG.DAT', 5000), ('A', 'LANG.DAT', 'LANG', k, 300000, 8192), ('F',), ('A', 'LANG.DAT', 'LANG', k, 520000, 8192), ('K', 'LANG.DAT', 260000)]   # was schon auf der Platte steht, kuerzen und verlaengern
    for i in range(50): neu(f'VIELE\\P{i}.DAT', 600)                                           # ein Ordner, der schon auf der Platte steht, waechst
    z += [('F',), ('O', 'NAH')]                    # dasselbe, der neue Cluster liegt gleich dahinter im selben FAT-Sektor
    voll = 30 if ft == 12 else 14                 # samt . und .. ein voller Cluster
    for i in range(voll): neu(f'NAH\\Q{i}.DAT', 300)
    z.append(('F',))
    for i in range(voll, 60): neu(f'NAH\\Q{i}.DAT', 300)
    z.append(('F',))
    for i in range(40): neu(f'VIELE\\N{i}.DAT', 700 + i * 30); z.append(('D', f'VIELE\\N{i}.DAT')); neu(f'VIELE\\N{i}.DAT', 300 + i * 10)
    return z


def spielraum(da, z, st, fest, nr):               # jeder Stand von fest bis nr + 1 ist erlaubt, je Datei einzeln
    f = []; bis_ = min(nr + 1, len(z)); reihe = st[fest:bis_ + 1]; arbeit = z[fest:bis_]; gl = lambda v: v if v is None or v[2] else ('', 0, 0)
    leer = {c[i] for c in arbeit if c[0] in 'NYZ' for i in range(1, len(c), 5)} | {c[1] for c in arbeit if c[0] == 'K' and not c[2]}
    for p in {x for s in reihe for x in s} | set(da):
        gut = {gl(s[p]) for s in reihe if p in s} | ({('', 0, 0)} if p in leer else set())
        if p not in da:
            if all(p in s for s in reihe): f.append(f'{p}: fehlt')
        elif not gut: f.append(f'{p}: wieder da')
        elif gl(da[p]) not in gut: f.append(f'{p}: {da[p]}, erlaubt {sorted(gut, key=str)[:3]}')
    for c in arbeit:                              # was vorher sicher war, geht beim Verschieben nicht verloren
        if c[0] == 'M' and c[1] in reihe[0] and c[1] not in da and c[2] not in da and not any(x[0] == 'D' and x[1] in c[1:3] or x[0] == 'M' and x[1] == c[2] for x in arbeit): f.append(f'{c[1]} beim Verschieben verschwunden')
    return f


def sammel(ft, weg):
    T = f'{B}/sammel_{ft}_{weg}'; os.makedirs(T, exist_ok=True); z = plan_sammel(ft); st = staende(z); namen = {p for s in st for p in s}; f = anlegen(T, ft, weg, z, 'M'); vorher = bytearray(open(f, 'rb').read())
    with open(f'{T}/log', 'wb'): pass
    s = qemu(T, '-blockdev', f'driver=file,filename={f},node-name=f', '-blockdev', f'driver=file,filename={T}/log,node-name=l', '-blockdev', 'driver=blklogwrites,node-name=d,file=f,log=l,log-sector-size=512', '-device', 'ide-hd,drive=d,bus=ide.0')
    was = f'Sammeln, FAT{ft} ueber {"ATA.K32" if weg == "ata" else "BIOS"}: '; ok(was + 'Programm bis zum Ende, ohne Fehler', 'STROM ENDE' in s and 'FEHL' not in s and 'HALT' not in s, (re.findall('FEHL.*|K32: HALT.*', s) or [''])[0]); heil(was, s)
    log = mitschnitt(f'{T}/log'); os.unlink(f'{T}/log'); d = bytearray(vorher); pl = Platte(d, ft); pl.lies(namen); mlba = pl.marke; leer = sum(x is None for x in log)

    def marke(x): m = re.match(rb'RDMARKE (\d+)', x[1]) if x and x[0] == mlba else None; return int(m[1]) if m else None
    fertig, je = [], {}                           # je Marke: (Befehle fertig, ab hier sicher)
    fest = 0; menge = 0; meist = 0
    for x in log:
        m = marke(x)
        if m is not None: menge += 1; meist = max(meist, menge); fest = m if m and z[m - 1][0] in 'FYWT' else fest
        if x is None: menge = 0
    print(f'info   {was}{len(z)} Befehle, {len(log) - leer} Schreibzugriffe, {leer} Leerbefehle, bis zu {meist} Befehle ohne Leeren')
    if weg == 'ata': ok(was + 'viele Dateien in einem Abschnitt', meist >= 60)
    letzt, grenze = [None, None], [0]

    def pruefe(nr, fest, wo, x=None):
        paare = {frozenset(c[1:3]) for c in z[fest:nr + 1] if c[0] == 'M'}
        if not (x and letzt[0] == paare and x[0] * 512 >= pl.dat and (x[0] * 512 - pl.dat) // pl.bpc + 2 not in pl.belegt): letzt[:] = paare, pl.lies(namen, paare)
        da, fe = letzt[1]; fe = fe + spielraum(da, z, st, fest, nr)
        if pl.geteilt: grenze[0] += 1; fe = [y for y in fe if not y.startswith(pl.geteilt + ':')]
        return [f'{wo}, Befehl {nr + 1} {z[nr][:2] if nr < len(z) else None}: {y}' for y in fe]
    h = open(f'{T}/stand.img', 'w+b'); h.write(d[VOR * 512:]); fehler, tief, anz, nr, fest = [], [], 0, -1, 0; jed = max(1, (len(log) - leer) // 60)
    for i, x in enumerate(log):
        if not x: continue
        d[x[0] * 512:x[0] * 512 + len(x[1])] = x[1]; m = marke(x); h.seek((x[0] - VOR) * 512); h.write(x[1])
        if m is not None: nr = m; fest = m if m and z[m - 1][0] in 'FYWT' else fest
        if nr < 0: continue
        anz += 1; fehler += pruefe(nr, fest, f'Zugriff {i}', None if m is not None else x)
        if anz % jed == 0: h.flush(); tief += [f'Zugriff {i}: {y}' for y in fsck(h.name, any(c[0] == 'M' for c in z[fest:nr + 1]))]
    h.close(); os.unlink(h.name); ok(f'{was}Stand nach jedem von {anz} Zugriffen', not fehler and anz > 100, f'{len(fehler)} Befunde' if fehler else ''); zeige(fehler)
    ok(f'{was}fsck.fat an {anz // jed} Staenden, nur verlorene Cluster', not tief, f'{len(tief)} Zeilen' if tief else ''); [print('info     ' + y) for y in tief[:4]]
    if ft == 12: ok(f'{was}Verweis ueber zwei FAT-Sektoren halb geschrieben: hoechstens 1 % der Staende', grenze[0] * 100 <= anz, f'{grenze[0]}, bekannte Grenze von FAT12')
    letzt[0] = None; fe = pruefe(len(z), len(z), 'Programmende'); ok(was + 'nach dem Programmende alles da', not fe, '; '.join(fe[:3])); ok(was + 'am Ende sauber vermerkt', pl.sauber() and not pl.unstimmig, '; '.join(pl.unstimmig))
    if weg != 'ata': return
    d[:] = vorher; letzt[0] = None; rnd = random.Random(2); fehler, anz, offen, nr, fest = [], 0, [], -1, 0
    for i, x in enumerate(log + [None]):
        m = marke(x)
        if m is not None: nr = m; fest = m if m and z[m - 1][0] in 'FYWT' else fest
        if x: offen.append(x)
        if x and (m is None or m % 7): continue
        if nr >= 0 and offen:
            for k in range(8 if x is None else 2):
                teil = [y for y in offen if rnd.random() < (.5, .2, .8, .95, .05, .5, .3, .7)[k]]; alt = []
                for y in teil: a = y[0] * 512; alt.append((a, bytes(d[a:a + len(y[1])]))); d[a:a + len(y[1])] = y[1]
                anz += 1; fehler += pruefe(nr, fest, f'vor Zugriff {i}, {len(teil)} von {len(offen)}')
                for a, y in reversed(alt): d[a:a + len(y)] = y
        if x is None:
            for y in offen: d[y[0] * 512:y[0] * 512 + len(y[1])] = y[1]
            offen = []
    ok(f'{was}umgeordnet zwischen Leerbefehlen, {anz} Staende', not fehler and anz > 50, f'{len(fehler)} Befunde' if fehler else ''); zeige(fehler)


def hoechst(weg):                                 # ein Programm schreibt alle 5 Takte und kommt nie zur Ruhe
    T = f'{B}/hoechst_{weg}'; os.makedirs(T, exist_ok=True); z = [('H', 40)]; f = anlegen(T, 16, weg, z, 'M'); pl = Platte(bytearray(open(f, 'rb').read()), 16); pl.lies(set()); mlba = pl.marke
    with open(f'{T}/log', 'wb'): pass
    s = qemu(T, '-blockdev', f'driver=file,filename={f},node-name=f', '-blockdev', f'driver=file,filename={T}/log,node-name=l', '-blockdev', 'driver=blklogwrites,node-name=d,file=f,log=l,log-sector-size=512', '-device', 'ide-hd,drive=d,bus=ide.0')
    log = mitschnitt(f'{T}/log'); os.unlink(f'{T}/log'); verm = [bool(x[1][pl.vb[0] & 511] & pl.vb[1]) for x in log if x and x[0] == pl.fat >> 9]; takte, t, wurz = [], None, pl.wurzel >> 9   # Takt der letzten Marke bei jedem Schreiben des Ordners
    for x in log:
        if not x: continue
        m = re.match(rb'RDMARKE (\d+) (\d+) ', x[1]) if x[0] == mlba else None
        if m: t = int(m[2]); start = t if not int(m[1]) and 'start' not in locals() else start
        elif t is not None and wurz <= x[0] < wurz + pl.nw // 16 and (not takte or takte[-1] != t): takte.append(t)
    abst = [(b - a) & 0xFFFF for a, b in zip([start] + takte, takte)]; was = f'Hoechstzeit ({weg}): '
    print(f'info   {was}Ordner geschrieben nach {abst} Takten'); ok(was + 'Programm bis zum Ende', 'STROM ENDE' in s and 'FEHL' not in s); heil(was, s)
    ok(was + 'trotz laufender Arbeit spaetestens nach gut 5 s, nicht dauernd', len(abst) >= 2 and max(abst) <= 105 and min(abst[:2]) >= 80)
    ok(was + 'Vermerk nur einmal weg und am Ende einmal wieder da', verm and not verm[0] and verm[-1] and sum(a != b for a, b in zip(verm, verm[1:])) == 1, ''.join('US'[x] for x in verm))


def entf(T, n, *a):                               # sofort nach dem n-ten Befehl Strg+Alt+Entf druecken; Ausgabe und ob der Rechner neu startet
    ser, mon = f'{T}/com1.txt', os.path.relpath(f'{T}/mon'); [os.path.exists(x) and os.unlink(x) for x in (ser, mon)]; lies = lambda: open(ser, 'rb').read().decode('latin-1').replace('\r', '') if os.path.exists(ser) else ''
    p = subprocess.Popen(['qemu-system-i386', '-cpu', 'pentium', '-m', MB, '-display', 'none', '-no-reboot', '-drive', f'file={T}/boot.img,format=raw,if=floppy', '-boot', 'a', '-serial', f'file:{ser}', '-monitor', f'unix:{mon},server,nowait', *a], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    t = time.time() + 60
    while time.time() < t and p.poll() is None and f'GUT {n}\n' not in lies(): time.sleep(.05)
    k = socket.socket(socket.AF_UNIX); k.connect(mon); k.sendall(b'sendkey ctrl-alt-delete\n')
    try: p.wait(5); neu = True
    except subprocess.TimeoutExpired: p.kill(); p.wait(); neu = False
    k.close(); return lies(), neu


def ende(art, weg='ata'):                         # nach dem letzten Schliessen sofort Schluss
    T = f'{B}/ende_{art}_{weg}'; os.makedirs(T, exist_ok=True); z = [('O', 'EINS')] + [('N', f'EINS\\Q{i}.DAT', f'Q{i}', i + 1, 1000 + i * 300, 1024) for i in range(12)] + [('D', 'EINS\\Q3.DAT'), ('N', 'NEU.DAT', 'NEU', 77, 20000, 4096)]
    st = staende(z); f = anlegen(T, 16, weg, z + [('X', {'64': '6', '92': '9', '19': 'I', 'apm': 'A', 'panik': 'P', 'rechnen': 'V', 'dpmi': 'R', 'still': 'B', 'mitternacht': 'M', 'strg': 'V', 'halt': 'H', 'kern': 'K', 'tief': 'S'}[art])], 'U'); platte = ('-drive', f'file={f},format=raw,if=ide,index=0')
    if art in ('halt', 'kern', 'tief'):           # residentes Programm, das bei jedem Takt abstuerzt; Treiber, der auf Wunsch im Kern abstuerzt (test/boese.sh)
        lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{B}/BOESE.EXE', f'{B}/TESTB.K32', '::/'); c = subprocess.run(['mtype', '-i', f'{T}/boot.img', '::/CONFIG.SYS'], capture_output=True, check=True).stdout
        with open(f'{T}/cfg', 'wb') as h: h.write(b'DEVICE=A:\\TESTB.K32\r\n' + c)
        with open(f'{T}/ae.txt', 'w', newline='\r\n') as h: h.write('@echo off\n' + ('A:\\BOESE.EXE RF\n' if art == 'halt' else '') + 'A:\\STROM.EXE U\nA:\\FDAPM.COM POWEROFF\n')
        lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{T}/cfg', '::/CONFIG.SYS'); lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{T}/ae.txt', '::/AUTOEXEC.BAT')
    if art == 'strg': s, neu = entf(T, len(z), *platte)
    else: s = qemu(T, *platte, zeit=20 if art in ('halt', 'kern', 'tief', 'panik', 'rechnen', 'dpmi', 'still', 'mitternacht') else 60)
    pl = Platte(bytearray(open(f, 'rb').read()), 16); da, fe = pl.lies(set(st[-1]) | {'OFFEN.DAT'}); was = f'Ende ({art}, {weg}): '; offen = da.pop('OFFEN.DAT', None)
    if art in ('kern', 'tief'):                   # Fehler im Kern: danach geht nichts mehr hinaus, auch nicht vom Zeitgeber aus; der letzte heile Stand bleibt
        fe += spielraum(da, z, st, 0, len(z)); ok(was + 'Befehle gelungen, danach steht der Kern', len(re.findall('^GUT', s, re.M)) == len(z) and 'STROM ENDE' not in s and 'nicht Gespeichertes ist verloren' in s)
        ok(was + 'Dateisystem heil, nach dem Fehler nichts mehr geschrieben', not fe and 'NEU.DAT' not in da, '; '.join(fe[:3]) or f'{sorted(da)}'[:80]); heil(was, s, ['HALT']); return
    fe += spielraum(da, z, st, len(z), len(z)); ok(was + 'Befehle gelungen, kein geordnetes Programmende', len(re.findall('^GUT', s, re.M)) == len(z) and 'STROM ENDE' not in s); ok(was + 'alles auf der Platte', not fe, '; '.join(fe[:3])); ok(was + 'sauber vermerkt', pl.sauber() and not pl.unstimmig, '; '.join(pl.unstimmig))
    if art == 'dpmi': ok(was + 'Schutzmodus erreicht', 'SCHUTZMODUS' in s)
    if art == 'halt': ok(was + 'auch die noch offene Datei in voller Laenge', offen == ('OFFEN', 5, 3000) and 'Alles Gepufferte ist gespeichert' in s, f'{offen}')
    heil(was, s, {'panik': ['ABSTURZ'], 'halt': ['HALT', 'ABSTURZ']}.get(art, ()))
    if art == 'strg': ok(was + 'Rechner startet neu, kein Halt', neu and 'HALT' not in s)


def cd():                                         # CD am selben Kabel: RDCD.COM spricht selbst mit dem Anschluss, waehrenddessen darf das Sammeln nicht dazwischenkommen
    import io, pycdlib
    T = f'{B}/cd'; os.makedirs(T, exist_ok=True); i = pycdlib.PyCdlib(); i.new(interchange_level=1, vol_ident='STROM'); g = os.urandom(200000); i.add_fp(io.BytesIO(g), len(g), '/G.BIN;1'); i.write(f'{T}/cd.iso'); i.close()
    z = [('O', 'EINS')]
    for k in range(8): z += [('N', f'EINS\\Q{k}.DAT', f'Q{k}', k + 1, 3000, 1024), ('C', 40)]
    st = staende(z); f = anlegen(T, 16, 'ata', z, 'U'); lauf('mcopy', '-o', '-i', f'{T}/boot.img', 'out/RDCD.COM', '::/')
    with open(f'{T}/ae.txt', 'w', newline='\r\n') as h: h.write('@echo off\nA:\\RDCD.COM\nA:\\STROM.EXE U\nA:\\FDAPM.COM POWEROFF\n')
    lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{T}/ae.txt', '::/AUTOEXEC.BAT')
    s = qemu(T, '-drive', f'file={f},format=raw,if=ide,index=0', '-drive', f'file={T}/cd.iso,media=cdrom,if=ide,index=1'); da, fe = Platte(bytearray(open(f, 'rb').read()), 16).lies(set(st[-1])); was = 'CD am selben Kabel: '
    zahl = re.findall(r'CD (\d+) mal gelesen, (\d+) schlecht', s); print(f'info   {was}gelesen, schlecht: {zahl}'); ok(was + 'kein CD-Zugriff gestoert', len(zahl) == 8 and 'FEHL' not in s and 'STROM ENDE' in s); heil(was, s)
    fe += spielraum(da, z, st, len(z), len(z)); ok(was + 'Dateien in Ordnung', not fe, '; '.join(fe[:3]))


def cd_dpmi():                                    # aus dem Schutzmodus: alle gut 1 s eine Datei, dazwischen CD lesen; QEMU schreibt die Befehle am Anschluss mit
    import io, pycdlib
    T = f'{B}/cd_dpmi'; os.makedirs(T, exist_ok=True); i = pycdlib.PyCdlib(); i.new(interchange_level=1, vol_ident='STROM'); g = os.urandom(200000); i.add_fp(io.BytesIO(g), len(g), '/G.BIN;1'); i.write(f'{T}/cd.iso'); i.close()
    f = anlegen(T, 16, 'ata', [('O', 'EINS'), ('X', 'Q')], 'U'); lauf('mcopy', '-o', '-i', f'{T}/boot.img', 'out/RDCD.COM', '::/')
    with open(f'{T}/ae.txt', 'w', newline='\r\n') as h: h.write('@echo off\nA:\\RDCD.COM\nA:\\STROM.EXE U\n')
    lauf('mcopy', '-o', '-i', f'{T}/boot.img', f'{T}/ae.txt', '::/AUTOEXEC.BAT')
    s = qemu(T, '-drive', f'file={f},format=raw,if=ide,index=0', '-drive', f'file={T}/cd.iso,media=cdrom,if=ide,index=1', *(x for e in ('ide_ioport_write', 'ide_atapi_cmd_packet', 'ide_atapi_cmd_reply_end_eot') for x in ('-trace', f'enable={e}')), zeit=60)
    drin, stoer, schr, was = False, 0, 0, 'CD aus dem Schutzmodus: '
    for x in open(f'{T}/qemu.log'):
        if 'cmd_packet' in x: drin = x.split('packet:')[1].split()[0] == '28'
        elif '_eot' in x: drin = False
        elif '0x1f7' in x and 'val 0xa0' not in x: schr += 'val 0xe7' in x; stoer += drin; drin = False
    os.unlink(f'{T}/qemu.log'); print(f'info   {was}{s.count("CD" + chr(10))} mal 64 Bloecke gelesen, {schr} Leerbefehle der Platte, {stoer} Plattenbefehle mitten im CD-Lesen')
    ok(was + 'Schutzmodus, CD und Platte arbeiten', 'SCHUTZMODUS' in s and 'FEHL' not in s and schr >= 20 and s.count('CD\n') >= 100); ok(was + 'kein Plattenbefehl mitten im CD-Lesen', not stoer); heil(was, s)


def spaet_mehr(ort):
    T = f'{B}/spaet_{ort}'; os.makedirs(T, exist_ok=True); was = f'Spaeter Schreibfehler ({ort}): '; f = anlegen(T, 16, 'ata', [('O', 'EINS')]); qemu(T, '-drive', f'file={f},format=raw,if=ide,index=0'); pl = Platte(bytearray(open(f, 'rb').read()), 16)
    startdisk(T, [('N', 'C.DAT', 'C', 3, 3000, 4096), ('Y', 'D.DAT', 'D', 4, 3000, 4096) if ort == 'einmal' else ('L', 'C.DAT', 3000, 45), ('G', 'EINS')], 'ata', 'U')
    regel = '"iotype":"flush","once":true' if ort == 'einmal' else f'"iotype":"write","sector":{pl.fat >> 9}'
    s = qemu(T, '-blockdev', f'{{"driver":"blkdebug","node-name":"d","image":{{"driver":"file","filename":"{f}"}},"inject-error":[{{"event":"none","errno":5,{regel}}}]}}', '-device', 'ide-hd,drive=d,bus=ide.0,werror=report,rerror=report')
    x = re.findall('^(?:GUT|FEHL|GELESEN).*', s, re.M); print(f'info   {was}{x}'); ok(was + 'nur noch lesbar', 'nur noch lesbar' in s and 'STROM ENDE' in s); heil(was, s)
    if ort == 'einmal': ok(was + 'AH=68h meldet das gescheiterte Leeren', bool(re.search('^FEHL 2 ', s, re.M)))
    else: ok(was + 'das Handle meldet einen Fehler, kein vorzeitiges Dateiende', bool(re.search('^GELESEN .* Fehler [1-9]', s, re.M)))


vorbereitet = []


def fehlerfall(ort, spaet=False):                              # erst ohne Fehler Ordner und zwei Dateien anlegen, dann mit gestoerter Platte weiterarbeiten
    T = f'{B}/{"spaet" if spaet else "fehler"}_{ort}'; os.makedirs(T, exist_ok=True); was = f'{"Spaeter " if spaet else ""}Schreibfehler ({ort}): '
    z = [('O', 'EINS'), ('O', 'ZWEI'), ('N', 'EINS\\A.DAT', 'A', 1, 5000, 4096), ('N', 'EINS\\B.DAT', 'B', 2, 9000, 4096)]
    if not vorbereitet:                           # einmal fuer alle Faelle
        f = anlegen(T, 16, 'ata', z); s = qemu(T, '-drive', f'file={f},format=raw,if=ide,index=0'); ok('Schreibfehler: Vorbereitung', 'STROM ENDE' in s and 'FEHL' not in s); heil('Schreibfehler, Vorbereitung: ', s); vorbereitet.append(open(f, 'rb').read())
    f = f'{T}/hd.img'; open(f, 'wb').write(vorbereitet[0])
    pl = Platte(bytearray(open(f, 'rb').read()), 16); z2 = [('M', 'EINS\\A.DAT', 'ZWEI\\A.DAT'), ('N', 'C.DAT', 'C', 3, 3000, 4096), ('D', 'EINS\\B.DAT'), ('K', 'EINS\\B.DAT', 100)]
    if spaet: z2 = [('N', 'C.DAT', 'C', 3, 3000, 4096), ('W', 45), ('G', 'EINS'), ('G', 'EINS'), ('G', 'EINS\\A.DAT'), ('D', 'EINS\\B.DAT'), ('N', 'E.DAT', 'E', 4, 10, 10)]
    if ort == 'fat' and not spaet:                # schon unsauber: den Sektor schreibt erst Befehl 2. Sonst, im Fall vermerk, scheitert schon das Austragen des Vermerks
        with open(f, 'r+b') as h: h.seek(pl.vb[0]); h.write(bytes([pl.d[pl.vb[0]] & ~pl.vb[1]]))
    startdisk(T, z2, 'ata', 'U' if spaet else True); da, _ = pl.lies({x for y in z + z2 for x in y}); frei = 2 + 1 + 1 + 10 + 18   # hinter EINS, ZWEI, A.DAT und B.DAT
    sek = {'eintrag': pl.ordnersektor('ZWEI'), 'fat': pl.fat >> 9, 'vermerk': pl.fat >> 9, 'wurzel': pl.wurzel >> 9, 'daten': (pl.dat >> 9) + frei + 3 - 2, 'leeren': 0}[ort]
    regel = f'{{"event":"none","iotype":"write","errno":5,"sector":{sek}}}' if sek else '{"event":"none","iotype":"flush","errno":5}'
    s = qemu(T, '-blockdev', f'{{"driver":"blkdebug","node-name":"d","image":{{"driver":"file","filename":"{f}"}},"inject-error":[{regel}]}}', '-device', 'ide-hd,drive=d,bus=ide.0,werror=report,rerror=report')
    d = bytearray(open(f, 'rb').read()); pe = Platte(d, 16); da, fe = pe.lies({x for y in z + z2 for x in y if isinstance(x, str)}, set() if spaet else {frozenset(z2[0][1:])} if ort == 'leeren' else ())
    with open(f'{T}/fs.img', 'wb') as h: h.write(d[VOR * 512:])
    fe += fsck(f'{T}/fs.img', ort == 'leeren'); os.unlink(f'{T}/fs.img')
    gut = [int(x) for x in re.findall(r'^GUT (\d+)', s, re.M)]; fehl = [int(x) for x in re.findall(r'^FEHL (\d+)', s, re.M)]; dat = {k: v for k, v in da.items() if v}
    print(f'info   {was}gelungen {gut}, gemeldet {fehl}, {dat} ' + '; '.join(re.findall('^K32: .*(?:Schreibfehler|HALT).*', s, re.M)))
    ok(was + 'Programm laeuft zu Ende', 'STROM ENDE' in s and 'HALT' not in s); heil(was, s); ok(was + 'Dateisystem in Ordnung', not fe, '; '.join(fe[:3]))
    if ort == 'daten' and not spaet:              # ein defekter Datensektor trifft nur den Aufruf, der ihn schreibt: Loeschen danach geht, das Kuerzen findet die Datei dann nicht mehr
        ok(was + 'nur Befehl 2 meldet ihn, das Laufwerk bleibt beschreibbar', gut == [1, 3] and fehl == [2, 4] and 'nur noch lesbar' not in s, f'{gut} {fehl}')
        ok(was + 'A.DAT verschoben und heil, B.DAT geloescht', dat.get('ZWEI\\A.DAT') == ('A', 1, 5000) and dat.get('EINS\\A.DAT') is None and dat.get('EINS\\B.DAT') is None, str(dat)); return
    ok(was + 'keine Datei verloren', any(dat.get(o + '\\A.DAT') == ('A', 1, 5000) for o in ('EINS', 'ZWEI')) and dat.get('EINS\\B.DAT') == ('B', 2, 9000))
    if spaet:
        ok(was + 'der naechste Aufruf meldet ihn, einmal; dann Lesen ja, Schreiben nein', gut == [1, 2, 4, 5] and fehl == [3, 6, 7] and 'nur noch lesbar' in s, f'{gut} {fehl}'); return
    ok(was + 'nicht als sauber vermerkt, ausser nichts wurde geaendert', not pe.sauber() or ort == 'vermerk' and not pe.unstimmig); erst = {'eintrag': 1, 'fat': 2, 'leeren': 1, 'vermerk': 1}[ort]; ok(was + f'Befehl {erst} meldet ihn, danach nur noch lesbar', fehl == list(range(erst, 5)) and 'nur noch lesbar' in s)
    if ort != 'leeren': ok(was + 'Verschieben ganz oder gar nicht', (dat.get('EINS\\A.DAT') is None) == (erst > 1) and (dat.get('ZWEI\\A.DAT') is None) == (erst == 1))


def pruef(ft):                                    # echter Zwischenstand: zwei Eintraege auf derselben Kette
    sys.path.insert(0, 'test'); import dpruef as dp
    v = f'{B}/doppelt_{ft}_ata.img'; f = f'{B}/pruef_{ft}.img'; was = f'DPRUEF nach Stromausfall beim Verschieben, FAT{ft}: '
    if not os.path.exists(v): ok(was + 'Stand aus strom:' + str(ft) + ':ata da', False); return
    d = open(v, 'rb').read(); open(f, 'wb').write(d); z = plan(ft); namen = {p for s in staende(z) for p in s}; paare = {frozenset(c[1:3]) for c in z if c[0] == 'M'}; a = Platte(bytearray(d), ft); vor, _ = a.lies(namen, paare); print(f'info   {was}{a.unstimmig}')
    t = dp.lauf(f'strom{ft}', f, 1); n = Platte(bytearray(open(f, 'rb').read()), ft); da, fe = n.lies(namen); fehlt = sorted(set(vor) - set(da)); zwei = [set(p) for p in paare if p <= set(vor)]
    ok(was + 'alles stimmt, sauber vermerkt', not fe and not n.unstimmig and n.sauber() and not a.sauber(), '; '.join(fe[:3] + n.unstimmig[:2])); ok(was + 'nur der doppelte Name ist weg, alle Inhalte da', len(zwei) == 1 and len(fehlt) == 1 and fehlt[0] in zwei[0] and all(da[p] == vor[p] for p in da), str(fehlt))
    if os.environ.get('KERN32'): ok(was + 'Kern meldet beim Start das unsaubere Ende', 'K32: C: nicht sauber beendet' in t)
    os.unlink(f)


def ordnersektor(s, name):
    for i in range(s.nw):
        e = s.d[s.wurzel + i * 32:s.wurzel + i * 32 + 32]
        if e[:8].decode('latin-1').rstrip() == name: return (s.dat >> 9) + struct.unpack_from('<H', e, 26)[0] - 2


Platte.ordnersektor = ordnersektor
for a in sys.argv[2:]:
    a = a.split(':')
    if a[0] in ('strom', 'sammel'): globals()[a[0]](int(a[1]), a[2])
    elif a[0] == 'pruef': pruef(int(a[1])); os.unlink(f'{B}/doppelt_{a[1]}_ata.img')
    elif a[0] in ('hoechst', 'ende'): globals()[a[0]](*a[1:])
    elif a[0] == 'cd': cd_dpmi() if a[1:] else cd()
    elif a[0] == 'spaet' and a[1] in ('einmal', 'leser'): spaet_mehr(a[1])
    else: fehlerfall(a[1], a[0] == 'spaet')
sys.exit(schlecht)
