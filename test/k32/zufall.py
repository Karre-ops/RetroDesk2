"""Zufallstest: Folge von Dateibefehlen gegen ein Modell. zufall.py FT SAAT ANZAHL [bios]; aufgerufen von test/datei32.py"""
from fsop import *
import random, struct
FT, SAAT, N = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]); BIOS = 'bios' in sys.argv[4:]; FREE = 'free' in sys.argv[4:]
R = random.Random(SAAT * 100 + FT); MB, SPC = {12: (3, 2), 16: (9, 2), 32: (36, 1)}[FT]
nam = f'{O}z{FT}_{SAAT}' + ('b' if BIOS else '') + ('f' if FREE else ''); f = nam + '.hd'
if FT == 12: platte(f, MB, 12, SPC, extra=('-r', '64'))
else: platte(f, MB, FT, SPC, extra=() if FT == 32 else ('-r', '112'))
class D:
    def __init__(s, p, wurz=False): s.p, s.e, s.wurz, s.sl = p, {}, wurz, ([] if wurz else ['.', '..']); s.ncl = 0 if wurz and FT != 32 else 1; s.a = 0x10
class F:
    def __init__(s): s.b = bytearray(); s.m = bytearray(); s.a = 0x20; s.offen = 0; s.zeit = None; s.k = 0; s.geteilt = False
BPC = SPC * 512
with open(f, 'rb') as h: h.seek(63 * 512); bs = h.read(512)
w = lambda o: struct.unpack_from('<H', bs, o)[0]
fs = w(22) or struct.unpack_from('<I', bs, 36)[0]; ns = w(19) or struct.unpack_from('<I', bs, 32)[0]
NCL = (ns - w(14) - bs[16] * fs - w(17) // 16) // SPC; ROOTN = w(17)
wurz = D(None, True); frei = [NCL - wurz.ncl]
class Voll(Exception): pass
def platz(d, n):                       # Eintrag anlegen
    for i, x in enumerate(d.sl):
        if x is None: d.sl[i] = n; return
    if d.wurz and FT != 32:
        if len(d.sl) >= ROOTN: raise Voll
    elif len(d.sl) + 1 > d.ncl * BPC // 32:
        if frei[0] < 1: raise Voll
        frei[0] -= 1; d.ncl += 1
    d.sl.append(n)
def alle(d, p='C:'):
    yield d, p
    for n, x in list(d.e.items()):
        if isinstance(x, D): yield from alle(x, p + '\\' + n)
def hash_(n, a, g):
    h = 0
    for c in n.encode('latin-1'): h = (h * 33 + c) & 0xFFFFFFFF
    h = (h * 33 + a) & 0xFFFFFFFF; return (h * 33 + g) & 0xFFFFFFFF
def liste(d, nurdat=False):
    k = c = 0
    for n in d.sl:
        if n is None: continue
        if n in ('.', '..'): a, g = 0x10, 0
        else: x = d.e[n]; a, g = (x.a, 0) if isinstance(x, D) else (x.a, x.gr)
        if a & 0x1E & ~0x16: continue
        k += 1; c = (c + hash_(n, a, g)) & 0xFFFFFFFF
    return k, c
plan, soll = ['M C:\\D0'], [('M', 0, None)]
def op(z, e, erw=None): plan.append(z); soll.append((z[0], e, erw))
platz(wurz, 'D0'); wurz.e['D0'] = D(wurz); frei[0] -= 1
hd = [None] * 12       # (Datei, pos, mode, verz, name)
nass = [0] * 12        # geschrieben: beim Schliessen setzt DOS das Archivbit, ausser das Programm hat danach die Zeit gesetzt
def fest(h):
    if nass[h]: hd[h][0].a |= 0x20
    nass[h] = 0
NAMEN = [f'{a}{i}{b}' for i in range(10) for a, b in (('A', ''), ('DATEI', '.TXT'), ('\x99L', '.\x8eX'), ('\xe5E', '.E'), ('LANGNAM', '.BIN'), ('X-Y_', '.C'))]
def pfad(p, n): s = p + '\\' + n; return s if R.random() < .7 else s.lower().replace('\x99', '\x94').replace('\x8e', '\x84')
seq = 0
while len(plan) < N:
    seq += 1; ds = list(alle(wurz)); d, p = R.choice(ds); x = R.random(); n = R.choice(NAMEN); h = R.randrange(12); H = hd[h]
    if d.e and R.random() < .6: n = R.choice(list(d.e))
    E = d.e.get(n)
    if len(p) > 50 and x < .3: continue
    if x < .16 and H is None:                                    # anlegen
        a = R.choice([0, 0, 0, 2, 4, 1]) ; art = 'C' if R.random() < .85 else 'c'
        z = f'{art} {h} {pfad(p, n)} {a}'
        if E is not None and art == 'c': op(z, 80); continue
        if isinstance(E, D) or (E and (E.a & 1 or E.a & 6 & ~a)): op(z, 5); continue
        if E and E.offen: op(z, 32); continue
        if E is None:
            try: platz(d, n)
            except Voll: op(z, (5, 39)); continue
            E = d.e[n] = F()
        else: frei[0] += E.k; E.k = 0; E.b = bytearray(); E.m = bytearray()
        E.a = a | 0x20; E.gr = 0; E.offen += 1; E.zeit = None; hd[h] = [E, 0, 2]; op(z, 0)
    elif x < .28 and H is None:                                  # oeffnen
        m = R.choice([0, 1, 2, 2]); z = f'O {h} {pfad(p, n)} {m}'
        if E is None: op(z, 2)
        elif isinstance(E, D) or (E.a & 1 and m): op(z, 5)
        else: E.offen += 1; hd[h] = [E, 0, m]; op(z, 0)
    elif x < .52 and H:                                          # schreiben
        E = H[0]; l = R.choice([R.randrange(1, 600), R.randrange(1, 9000), R.randrange(1, 60000 if FT != 12 else 30000), 512 * R.randrange(1, 40), 0]); v = R.randrange(256); z = f'W {h} {l} {v} {R.randrange(4)}'
        if not H[2]: op(z, 5); continue
        P = H[1]
        if l == 0:
            soll_k = (P + BPC - 1) // BPC
            if soll_k - E.k > frei[0]:
                if P > E.gr: op(z, 39); continue
            if P <= E.gr: frei[0] += max(0, E.k - soll_k); E.k = min(E.k, soll_k)
            else: frei[0] -= soll_k - E.k; E.k = soll_k
            if P < E.gr: del E.b[P:]; del E.m[P:]
            else: E.b.extend(bytes(P - E.gr)); E.m.extend(bytes(P - E.gr))
            E.gr = P; op(z, 0, ['0']); E.zeit = None; nass[h] = 1; continue
        if P > E.gr and P // BPC + 1 - E.k > frei[0]: op(z, 0, ['0']); continue
        geht = (E.k + frei[0]) * BPC - P; g = min(l, max(0, geht)); k = max(E.k, (P + g + BPC - 1) // BPC)
        frei[0] -= k - E.k; E.k = k
        if P > E.gr: E.b.extend(bytes(P - E.gr)); E.m.extend(bytes(P - E.gr))
        E.b[P:P + g] = bytes((v + i * 7 + (i >> 8)) & 255 for i in range(g)); E.m[P:P + g] = b'\1' * g
        E.gr = len(E.b); H[1] = P + g; E.zeit = None; op(z, 0, [str(g)]); nass[h] = 1
    elif x < .62 and H:                                          # lesen
        E = H[0]; l = R.choice([R.randrange(1, 700), R.randrange(1, 20000)]); z = f'R {h} {l} {R.randrange(4)}'
        if H[2] == 1: op(z, 5); continue
        q = E.b[H[1]:H[1] + l]; c = 0
        for b in q: c = ((c << 1 | c >> 15) + b) & 0xFFFF
        op(z, 0, [str(len(q)), str(c)] if all(E.m[H[1]:H[1] + l]) else [str(len(q))]); H[1] += len(q)
    elif x < .70 and H:                                          # Zeiger
        E = H[0]; m = R.randrange(3); z0 = R.choice([R.randrange(0, E.gr + 1), R.randrange(0, E.gr + 1), E.gr, E.gr + R.randrange(30000), R.randrange(0, E.gr + 1) // 512 * 512]) if R.random() < .97 else 200000000
        H[1] = z0; op(f'S {h} {m} {z0 - [0, None, E.gr][m] if m != 1 else z0 - H[3] if len(H) > 3 else z0}' if m != 1 else f'S {h} 0 {z0}', 0, [str(z0)])
    elif x < .78 and H: fest(h); H[0].offen -= 1; hd[h] = None; op(f'X {h}', 0)
    elif x < .83:                                                # loeschen
        z = f'D {pfad(p, n)}'
        if E is None: op(z, 2)
        elif isinstance(E, D) or E.a & 1: op(z, 5)
        elif E.offen: op(z, 32)
        else: frei[0] += E.k; d.sl[d.sl.index(n)] = None; del d.e[n]; op(z, 0)
    elif x < .88:                                                # umbenennen
        d2, p2 = R.choice(ds) if R.random() < .5 else (d, p); n2 = R.choice(NAMEN); z = f'N {pfad(p, n)} {pfad(p2, n2)}'
        if E is None: op(z, 2); continue
        if d2 is d and n2 == n: continue
        if n2 in d2.e: op(z, 5); continue
        if d2 is not d and isinstance(E, D): op(z, 5); continue
        if d2 is d: d.sl[d.sl.index(n)] = n2; e = dict(d.e); del e[n]; e[n2] = E; d.e = e
        else:
            try: platz(d2, n2)
            except Voll: op(z, (5, 39)); continue
            d.sl[d.sl.index(n)] = None; del d.e[n]; d2.e[n2] = E
        op(z, 0)
    elif x < .915:                                               # Ordner
        if len(ds) > 25 or len(p) > 45: continue
        n = 'O' + n[:6].split('.')[0] ; z = f'M {pfad(p, n)}'
        if n in d.e: op(z, 5); continue
        if frei[0] < 1: op(z, 5); continue
        try: frei[0] -= 1; platz(d, n)
        except Voll: frei[0] += 1; op(z, (5, 39)); continue
        d.e[n] = D(d); op(z, 0)
    elif x < .94 and p != 'C:':
        z = f'K {p}'
        if d.e: op(z, 5)
        else: q = [k for k, v in d.p.e.items() if v is d][0]; frei[0] += d.ncl; d.p.sl[d.p.sl.index(q)] = None; del d.p.e[q]; op(z, 0)
    elif x < .955 and E is not None and not (isinstance(E, F) and E.offen):
        a = R.choice([0, 0x20, 1, 2, 0x21, 0x26]); E.a = (E.a & 0x10) | a if isinstance(E, D) else a; op(f'A {pfad(p, n)} {a}', 0)
    elif x < .965: op(f'Q C:' if FT != 32 else 'q C:\\', 0, [str(frei[0] * (SPC if FT != 32 else 1))])
    elif x < .985: k, c = liste(d); op(f'F {p}\\*.* 22', 18, [str(k), str(c)] if not any(isinstance(q, F) and q.offen for q in d.e.values()) else [str(k)])
    elif x < .99 and H: t = R.randrange(1, 40000), R.randrange(33, 20000); H[0].zeit = None; nass[h] = 0; op(f'J {h} {t[0]} {t[1]}', 0)
    elif x < .995 and H: fest(h); op(f'E {h}', 0)
    elif x < .998: op(R.choice(['Z', 'B 25']), 0)
for h in range(12):
    if hd[h]: fest(h); op(f'X {h}', 0)
op('Q C:' if FT != 32 else 'q C:\\', 0, [str(frei[0] * (SPC if FT != 32 else 1))])
plan = [x.encode('latin-1').decode('latin-1') for x in plan]
import builtins
_o = builtins.open
def open(a, m='r', **k): return _o(a, m, **({**k, 'encoding': 'latin-1'} if 'b' not in m else k))
import fsop; fsop.open = open
boot(nam + '.img', plan, ata=not BIOS, kern=not FREE); t, aus = start(nam + '.img', [f], 900); r = erg(t); bad = 0; cnt = {}
for i, (z, s) in enumerate(zip(plan, soll), 1):
    g = r.get(i); cnt[s[1] if not isinstance(s[1], tuple) else s[1]] = cnt.get(s[1], 0) + 1
    if g is None: print('kein Ergebnis ab', i, z); bad += 1; break
    e = g[1] in s[1] if isinstance(s[1], tuple) else g[1] == s[1]
    if not e or (s[2] and g[2][:len(s[2])] != s[2]):
        bad += 1
        if bad < 12: print(f'ABWEICHUNG {i}: {z!r} soll {s[1:]} ist {g[1:]}')
print('Protokoll:', [x for x in t.split('\n') if 'K32: ' in x and any(k in x for k in ('HALT', 'ABST', 'fehler', 'lesbar'))][:3], 'Zeit um' if aus else '')
# ---- Host: eigener Leser ----
b = _o(f, 'rb').read()[63 * 512:]; fat = w(14) * 512; wz = fat + bs[16] * fs * 512; dat = wz + ROOTN * 32
if b[fat:fat + fs * 512] != b[fat + fs * 512:fat + 2 * fs * 512]: print('FAT-Kopien ungleich'); bad += 1
def fw(c):
    if FT == 12: v = struct.unpack_from('<H', b, fat + c * 3 // 2)[0]; return v >> 4 if c & 1 else v & 0xFFF
    return struct.unpack_from('<H', b, fat + c * 2)[0] if FT == 16 else struct.unpack_from('<I', b, fat + c * 4)[0] & 0xFFFFFFF
def kette(c):
    r = []
    while 2 <= c < NCL + 2 and len(r) <= NCL: r.append(c); c = fw(c)
    return b''.join(b[dat + (x - 2) * BPC:dat + (x - 1) * BPC] for x in r), len(r)
nd = 0
def pruef(d, c, p):
    global bad, nd
    raw = kette(c)[0] if c else b[wz:dat]; da = {}
    for i in range(0, len(raw), 32):
        e = raw[i:i + 32]
        if not e[0]: break
        if e[0] == 0xE5 or e[11] & 8: continue
        nn = bytes([0xE5 if e[0] == 5 else e[0]]) + e[1:8]; nn = nn.decode('latin-1').rstrip() + ('.' + e[8:11].decode('latin-1').rstrip() if e[8:11] != b'   ' else '')
        if nn in ('.', '..'): continue
        st = struct.unpack_from('<H', e, 26)[0] | (struct.unpack_from('<H', e, 20)[0] << 16 if FT == 32 else 0); da[nn] = (e[11], st, struct.unpack_from('<I', e, 28)[0])
    if set(da) != set(d.e): print('Ordner', p, 'fehlt', set(d.e) - set(da), 'zuviel', set(da) - set(d.e)); bad += 1
    for n, x in d.e.items():
        if n not in da: continue
        a, st, g = da[n]; nd += 1
        if a & 0x37 != x.a: print('Attribut', p, n, hex(a), hex(x.a)); bad += 1
        if isinstance(x, D): pruef(x, st, p + '\\' + n); continue
        q, k = kette(st) if st else (b'', 0)
        if g != x.gr or k != x.k or any(m and u != v for m, u, v in zip(x.m, q, x.b)): print('Datei', p, n, 'Laenge', g, x.gr, 'Cluster', k, x.k); bad += 1
pruef(wurz, struct.unpack_from('<I', bs, 44)[0] if FT == 32 else 0, 'C:')
rc, tx = fsck(f)
if rc: print(tx[-1500:]); bad += 1
print(f'FAT{FT} Saat {SAAT} {"BIOS" if BIOS else "ATA"}: {len(plan)} Befehle, {nd} Eintraege verglichen, frei {frei[0]}/{NCL}, erwartete Fehler {({k: v for k, v in cnt.items() if k})}, {"OK" if not bad else str(bad) + " ABWEICHUNGEN"}')
