#!/usr/bin/env python3
"""tsd.py SOCKET: im laufenden QEMU CR4.TSD setzen (gdb-Protokoll), damit RDTSC ausserhalb von Ring 0 eine Ausnahme ausloest (test/cr4.sh)."""
import re, socket, sys
s = socket.socket(socket.AF_UNIX); s.settimeout(10); s.connect(sys.argv[1]); puf = b''
def lies():
    global puf
    while True:
        m = re.search(rb'\$([^#]*)#..', puf, re.S)
        if m: puf = puf[m.end():]; s.sendall(b'+'); return m.group(1)
        d = s.recv(65536)
        if not d: sys.exit('Verbindung weg')
        puf += d
def ruf(t): s.sendall(b'$%s#%02x' % (t, sum(t) & 255)); return lies()
def wert(n): return bytearray.fromhex(ruf(b'p%x' % n).decode())
ruf(b'?'); ruf(b'qSupported:xmlRegisters=i386')
# Die Nummern stimmen nicht mit der Reihenfolge in QEMUs target.xml ueberein: CR0 am Inhalt erkennen (PG und PE), CR2, CR3, CR4 folgen
n = next((i for i in range(16, 30) if (w := wert(i)) and len(w) == 4 and w[3] & 0x80 and w[0] & 1), None)
if n is None: sys.exit('CR0 nicht gefunden')
n += 3; w = wert(n); print('CR4 vorher %X,' % int.from_bytes(w, 'little'), end=' ')
w[0] |= 4; ruf(b'P%x=%s' % (n, w.hex().encode())); print('CR4 danach %X' % int.from_bytes(wert(n), 'little'))
s.sendall(b'$D#44'); s.settimeout(2)
try: s.recv(100)
except OSError: pass
