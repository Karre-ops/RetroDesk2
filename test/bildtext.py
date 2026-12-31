"""bildtext.py BILD X Y [ANZAHL]: liest eine Zeile Systemschrift (SYS16.FNT, bei 200 Zeilen SYS8.FNT) ab Punkt X,Y aus einem Bild.
Unbekanntes wird ~ (Unterstrich der Tastenkuerzel zaehlt nicht). Andere Bildgroesse als 640x480 oder 640x200/400: Rueckgabe 1."""
import sys, os, struct
from PIL import Image
def lies(datei, x, y, n=60):
    b = Image.open(datei).convert('L').point(lambda v: 255 if v >= 128 else 0)
    if b.size == (640, 400): b = b.resize((640, 200), Image.NEAREST)   # QEMU verdoppelt CGA-Zeilen
    if b.size not in ((640, 480), (640, 200)): raise ValueError('Groesse %dx%d' % b.size)
    f = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out', 'SYS16.FNT' if b.size[1] == 480 else 'SYS8.FNT'), 'rb').read()
    h, _, _, _, a, z, kurz = struct.unpack('<HHHBBBB', f[4:14]); k = z - a + 1; o = 27 + k; d = o + (0 if kurz else 2 * k); g = {}   # kurz: ohne Versatztabelle (30.12.2026)
    for c in range(k):
        p = d + (c * h if kurz else struct.unpack('<H', f[o + 2 * c:o + 2 * c + 2])[0]); g.setdefault(f[p:p + h], bytes([a + c]).decode('cp437'))
    t = ''
    for i in range(n):
        if x + 8 > b.size[0]: break
        m = [[b.getpixel((x + q, y + r)) == 0 for q in range(8)] for r in range(h)]; x += 8
        roh = bytes(sum(0x80 >> q for q in range(8) if w[q]) for w in m)
        s = g.get(roh)
        if s is None:                                # Unterstrich: eine ganz schwarze Zeile weg
            for r in range(h):
                if roh[r] == 255: s = s or g.get(roh[:r] + b'\0' + roh[r + 1:])
        t += s or '~'
    return t.rstrip()
if __name__ == '__main__':
    try: print(lies(sys.argv[1], *map(int, sys.argv[2:])))
    except Exception as e: print('bildtext: %s' % e, file=sys.stderr); sys.exit(1)
