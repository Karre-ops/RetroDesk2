#!/usr/bin/env python3
"""kernkopf.py DATEI [KB]: Pruefsumme und Datum in den Kopf von RDKERN.SYS eintragen (src/k32/K16.ASM, gelesen von LADER.C),
bei RDLADER.SYS Lage, Laenge und Pruefsumme (LADER.ASM, gelesen von KERNNEU.C).
Mit KB wird der Kern vorher mit Fuelldaten auf diese Groesse gebracht (test/lader.sh). SOURCE_DATE_EPOCH legt das Datum fest."""
import os, random, struct, sys, time, zlib
d = bytearray(open(sys.argv[1], 'rb').read())
if d[2:6] == b'RD2L' and d[28:32] == b'KOPF':
    d += bytes(-len(d) & 3); struct.pack_into('<III', d, 32, 44, len(d) - 44, zlib.crc32(d[44:])); open(sys.argv[1], 'wb').write(d); sys.exit()
assert d[2:6] == b'RD2K' and d[28:32] == b'KOPF', 'kein RDKERN.SYS mit Kopf'
off, n = struct.unpack_from('<II', d, 32)
if len(sys.argv) > 2:
    d = d[:off + n]; d += random.Random(1).randbytes(int(sys.argv[2]) * 1024 - len(d)); n = len(d) - off
    struct.pack_into('<I', d, 36, n)
assert off + n == len(d) and not n & 3 and not off & 3
t = time.localtime(int(os.environ.get('SOURCE_DATE_EPOCH', time.time())))
struct.pack_into('<I32s', d, 40, zlib.crc32(d[off:]), time.strftime('RD2-Kern vom %d.%m.%Y %H:%M', t).encode())
open(sys.argv[1], 'wb').write(d)
