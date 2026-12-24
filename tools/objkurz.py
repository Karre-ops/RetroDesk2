#!/usr/bin/env python3
"""objkurz.py DATEI.OBJ ...: kuerzt den Quellnamen im Kopfsatz (THEADR) auf den Dateinamen, damit keine Pfade des Baurechners ausgeliefert werden."""
import sys
for f in sys.argv[1:]:
    d = open(f, 'rb').read()
    if d[0] != 0x80: continue
    n = d[1] | d[2] << 8; name = d[4:4 + d[3]].replace(b'\\', b'/').split(b'/')[-1]
    s = bytes([0x80, len(name) + 2, 0, len(name)]) + name
    open(f, 'wb').write(s + bytes([-sum(s) & 255]) + d[3 + n:])
