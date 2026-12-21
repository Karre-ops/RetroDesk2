#!/usr/bin/env python3
"""mktlst.py - Liste der Treiber TREIBER.LST aus den fertigen Treibern (docs/HARDWARE.md, Liste der Treiber, 21.12.2026).

Sucht in jedem *.DRV des Ausgabeordners die Hardwarebeschreibung HWBESCHR (Kennung "RDHW", Fassung 0x0101,
sdk/RD2DRV.H) und schreibt sie ohne den Zeiger auf pruefe in eine Datei. Setup und Hardwareverwaltung lesen nur diese
Datei und laden einen Treiber erst, wenn seine Bedingung passt.

Aufbau (Little Endian):
  Kopf      "RDTL", WORD Fassung 0x0100, WORD Anzahl, WORD Satzlaenge (101)
  je Satz   char datei[13] (8.3, mit Null), dann die 88 Bytes von HWBESCHR, pruefe = 0
            (pruefe gibt es genau dann, wenn erkennung != HE_HAND)
Aufruf: mktlst.py <Ausgabeordner>      schreibt <Ausgabeordner>/TREIBER.LST
"""
import os, struct, sys

HWB_LEN = 88
SATZ = 13 + HWB_LEN

def beschreibung(daten, datei):
    k = daten.find(b'RDHW\x01\x01')
    if k < 0:
        return None
    if daten.find(b'RDHW\x01\x01', k + 1) >= 0:
        sys.exit('mktlst: %s hat zwei Beschreibungen' % datei)
    h = bytearray(daten[k:k + HWB_LEN])
    if len(h) != HWB_LEN:
        sys.exit('mktlst: %s: Beschreibung abgeschnitten' % datei)
    h[78:82] = b'\0\0\0\0'
    return bytes(h)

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
    kopf = b'RDTL' + struct.pack('<HHH', 0x0100, len(saetze), SATZ)
    open(os.path.join(o, 'TREIBER.LST'), 'wb').write(kopf + b''.join(saetze))
    print('mktlst: %d Treiber in TREIBER.LST (%d Bytes)' % (len(saetze), len(kopf) + SATZ * len(saetze)))

main()
