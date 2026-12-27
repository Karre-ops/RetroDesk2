"""bildvergleich.py foto.ppm referenz.png [...]: Schwarz/Weiss-Vergleich Pixel fuer Pixel.
Die Uhr oben rechts (64 x Hoehe/20) wird nicht verglichen, ausser mit MIT_UHR=1.
BV_MASKE="name:x0,y0,x1,y1;..." blendet wechselnde Stellen in Bildern aus, deren Dateiname name enthaelt.
Das Foto liegt danach auch als PNG daneben. Eine fehlende Referenz ist ein Fehler; NEUREF=1 legt sie an (vorher das Bild ansehen!)."""
import sys, os
from PIL import Image, ImageChops, ImageDraw
fehler = 0
a = sys.argv[1:]
for foto, ref in zip(a[0::2], a[1::2]):
    if not os.path.exists(foto):
        print(f"FEHLER kein Bild {foto}"); fehler += 1; continue
    b = Image.open(foto).convert('L').point(lambda v: 255 if v >= 128 else 0).convert('1')
    png = os.path.splitext(foto)[0] + '.png'; b.save(png)
    if not os.path.exists(ref):
        if os.environ.get('NEUREF') == '1': b.save(ref); print(f"NEU    Referenz {ref} angelegt ({b.size[0]}x{b.size[1]}), bitte ansehen")
        else: print(f"FEHLER keine Referenz {ref} (Foto: {png})"); fehler += 1
        continue
    r = Image.open(ref).convert('1')
    if b.size == (r.size[0], 2 * r.size[1]): b = b.resize(r.size, Image.NEAREST)   # QEMU verdoppelt CGA-Zeilen
    if r.size != b.size:
        print(f"FEHLER {foto}: Groesse {b.size} statt {r.size}"); fehler += 1; continue
    if not os.environ.get('MIT_UHR'):   # Uhr rechts in der Menueleiste (HH:MM) ausblenden
        w, h = r.size; k = (w - 64, 0, w - 1, h // 20)
        b = b.copy(); r = r.copy(); ImageDraw.Draw(b).rectangle(k, fill=1); ImageDraw.Draw(r).rectangle(k, fill=1)
    for m in filter(None, os.environ.get('BV_MASKE', '').split(';')):
        n, k = m.split(':')
        if n in os.path.basename(foto):
            k = tuple(int(v) for v in k.split(','))
            b = b.copy(); r = r.copy(); ImageDraw.Draw(b).rectangle(k, fill=1); ImageDraw.Draw(r).rectangle(k, fill=1)
    d = ImageChops.logical_xor(b, r).convert('L').histogram()[255]
    print(("ok    " if d == 0 else "FEHLER") + f" {foto}: {d} Pixel abweichend")
    fehler += d != 0
sys.exit(1 if fehler else 0)
