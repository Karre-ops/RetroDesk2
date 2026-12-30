#!/usr/bin/env python3
"""mktlst.py - Liste der Treiber TREIBER.LST aus den fertigen Treibern (docs/HARDWARE.md, Liste der Treiber, 21.12.2026).

Sucht in jedem *.DRV des Ausgabeordners die Hardwarebeschreibung HWBESCHR (Kennung "RDHW", Fassung 0x0101,
sdk/RD2DRV.H) und schreibt sie ohne den Zeiger auf pruefe in eine Datei. Setup und Hardwareverwaltung lesen nur diese
Datei und laden einen Treiber erst, wenn seine Bedingung passt.

Aufbau (Little Endian):
  Kopf      "RDTL", WORD Fassung 0x0100, WORD Anzahl, WORD Satzlaenge (101)
  je Satz   char datei[13] (8.3, mit Null), dann die 88 Bytes von HWBESCHR, pruefe = 0
            (pruefe gibt es genau dann, wenn erkennung != HE_HAND)
  Anhang    seit 24.12.2026, aeltere Leser hoeren vorher auf (LSTKOPF, LSTDAT, LSTID in sdk/RD2DRV.H):
            "RDTX", WORD Fassung 0x0100, WORD Dateien, WORD 32, WORD Kennungen, WORD 16, WORD CRC der ganzen Liste (Feld = 0), DWORD 0
            je Datei der Treiberdiskette: Name, Laenge, CRC-16/CCITT, Version und API aus dem RD2-Block
            je Kennung (HWKENN, "RDKN"): Nummer der Datei, HWID. Auch *.3DT, damit eine 3D-Karte nicht als unbekannt gilt.

TREIBER.KLS (30.12.2026): die Kerntreiber *.K32 fuer den 32-Bit-Kern (src/k32/LISTE.C). Eigene Datei: sie liegt nach der Installation in
RD2\\TREIBER, und wo TREIBER.LST liegt, gilt der Ordner RD2 als Treiberquelle, aus der nichts geloescht wird (RDHW.C).
            "RDTK", WORD Fassung 0x0100, WORD Dateien, WORD 16, WORD Zeilen, WORD 20, WORD 0, DWORD CRC-32 der Datei (Feld = 0)
            je Datei: Name (13), BYTE art (1 = nur auf Wunsch), WORD Version; je Zeile der Passliste: WORD Datei, WORD Teststand, KPASS
Aufruf: mktlst.py <Ausgabeordner>      schreibt <Ausgabeordner>/TREIBER.LST
"""
import binascii, os, struct, sys, zlib

HWB_LEN = 88
SATZ = 13 + HWB_LEN

def beschreibung(daten, datei):
    k = daten.find(b'RDHW\x01\x01')
    if k < 0:
        if b'RDHW' in daten:
            sys.exit('mktlst: %s: Beschreibung mit unbekannter Fassung' % datei)
        return None
    if daten.find(b'RDHW\x01\x01', k + 1) >= 0:
        sys.exit('mktlst: %s hat zwei Beschreibungen' % datei)
    h = bytearray(daten[k:k + HWB_LEN])
    if len(h) != HWB_LEN:
        sys.exit('mktlst: %s: Beschreibung abgeschnitten' % datei)
    h[78:82] = b'\0\0\0\0'
    return bytes(h)

def crc(d):
    return binascii.crc_hqx(d, 0xFFFF)

def kennungen(daten, datei):
    """HWID-Saetze aus HWKENN; leer, wenn der Treiber keine hat."""
    k = daten.find(b'RDKN\x00\x01')
    if k < 0:
        return []
    if daten.find(b'RDKN\x00\x01', k + 1) >= 0:
        sys.exit('mktlst: %s hat zwei Tabellen mit Kennungen' % datei)
    gr, n = struct.unpack_from('<HB', daten, k + 6)
    ids = [daten[k + gr + 12 * i:k + gr + 12 * i + 12] for i in range(n)]
    for x in ids:
        bus, stand, hst, ger, sh, sg, kl = struct.unpack('<BB5H', x) if len(x) == 12 else (0,) * 7
        if bus not in (1, 2) or stand > 3 or (hst == 0xFFFF and kl == 0xFFFF) or (ger != 0xFFFF and hst == 0xFFFF):
            sys.exit('mktlst: %s: ungueltige Kennung %s' % (datei, x.hex()))
        if ger == 0xFFFF and kl == 0xFFFF:
            sys.exit('mktlst: %s: Hersteller ohne Geraet und Klasse passt auf alles' % datei)
    return ids

def block(d):
    """Version und API aus dem RD2-Block (tools/rd2link.py), sonst 0, 0."""
    if d[-16:-12] != b'RD2!':
        return 0, 0
    b = struct.unpack_from('<I', d, len(d) - 12)[0]
    return struct.unpack_from('<H', d, b + 28)[0], struct.unpack_from('<H', d, b + 4)[0]

def kern(o):
    """TREIBER.KLS aus TreiberInfo (KTINFO, sdk/RD2K32.H) jedes *.K32 mit Passliste."""
    dat = b''; zeilen = b''; nd = nz = 0
    for f in sorted(x for x in os.listdir(o) if x.upper().endswith('.K32')):
        d = open(os.path.join(o, f), 'rb').read()
        if d[64:68] != b'RDK2':
            continue
        i = struct.unpack_from('<I', d, 92)[0]
        ver, art = struct.unpack_from('<HH', d, i + 44); ab, n = struct.unpack_from('<II', d, i + 56)
        if struct.unpack_from('<H', d, i)[0] < 68 or n > 256 or ab + n * 16 > len(d) or len(f) > 12:
            sys.exit('mktlst: %s: TreiberInfo ungueltig' % f)
        if not n:
            continue
        for k in range(n):
            bus, hst, ger, stand, kl, mas = struct.unpack_from('<4H2I', d, ab + k * 16)
            if bus != 1 or not 1 <= stand <= 3 or hst == 0xFFFF and ger != 0xFFFF or hst == 0xFFFF and not mas:
                sys.exit('mktlst: %s: Passliste, Zeile %d ungueltig' % (f, k + 1))
            zeilen += struct.pack('<HH4H2I', nd, stand, bus, hst, ger, 0, kl, mas); nz += 1
        dat += struct.pack('<13sBH', f.upper().encode('ascii'), art & 1, ver); nd += 1
    k = lambda c: b'RDTK' + struct.pack('<6HI', 0x0100, nd, 16, nz, 20, 0, c)
    return k(zlib.crc32(k(0) + dat + zeilen)) + dat + zeilen, nd, nz

def anhang(o, vorn, mit):
    """mit: Dateien mit HWBESCHR; dazu, was sonst auf der Treiberdiskette liegt (Klasse H), und *.3DT mit Kennungen."""
    bud = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'budget.txt')
    h = [z.split()[0] for z in open(bud, encoding='latin-1') if len(z.split()) > 3 and z.split()[3] == 'H']
    da = {f.upper(): f for f in os.listdir(o)}
    namen = set(mit) | {x for x in h if x in da and x != 'TREIBER.LST'}
    lies = lambda n: open(os.path.join(o, da[n]), 'rb').read()
    namen = sorted(namen | {n for n in da if n.endswith('.3DT') and kennungen(lies(n), n)})
    dat = b''; ids = b''; nid = 0
    for i, n in enumerate(namen):
        d = lies(n); ver, api = block(d)
        dat += struct.pack('<13sBIHHH8x', n.encode('ascii'), 0, len(d), crc(d), ver, api)
        for x in kennungen(d, n):
            ids += struct.pack('<H', i) + x + b'\0\0'; nid += 1
    k = lambda c: b'RDTX' + struct.pack('<HHHHHHI', 0x0100, len(namen), 32, nid, 16, c, 0)
    return k(crc(vorn + k(0) + dat + ids)) + dat + ids, len(namen), nid

def main():
    o = sys.argv[1]
    saetze = []
    for f in sorted(os.listdir(o)):
        if not f.upper().endswith('.DRV'):
            continue
        h = beschreibung(open(os.path.join(o, f), 'rb').read(), f)
        if h is None:
            continue
        n = f.upper().encode('ascii')
        if len(n) > 12:
            sys.exit('mktlst: Name zu lang: %s' % f)
        saetze.append(n.ljust(13, b'\0') + h)
    vorn = b'RDTL' + struct.pack('<HHH', 0x0100, len(saetze), SATZ) + b''.join(saetze)
    x, nd, ni = anhang(o, vorn, [z[:13].rstrip(b'\0').decode('ascii') for z in saetze])
    open(os.path.join(o, 'TREIBER.LST'), 'wb').write(vorn + x)
    print('mktlst: %d Treiber, %d Dateien, %d Kennungen in TREIBER.LST (%d Bytes)' % (len(saetze), nd, ni, len(vorn) + len(x)))
    kt, kd, kz = kern(o)
    open(os.path.join(o, 'TREIBER.KLS'), 'wb').write(kt)
    print('mktlst: %d Kerntreiber mit %d Zeilen in TREIBER.KLS (%d Bytes)' % (kd, kz, len(kt)))

main()
