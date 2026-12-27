#!/usr/bin/env python3
"""sanduhr_pruef.py KARTE: welche Zeigerform steht in obj/sand_KARTE_*.ppm am gemeldeten Ort? (Formen: tools/zeiger.py)"""
import sys, re, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
from PIL import Image
import zeiger
K = sys.argv[1]; hoch = 200 if K == "CGA" else 480
v = int(re.search(r"ZEIGTEST: Ort 0x([0-9A-F]{8})", open(f"obj/sand_{K}.txt", encoding="latin-1").read()).group(1), 16); X, Y = v & 0xFFFF, v >> 16
def form(t):
    im = Image.open(f"obj/sand_{K}_{t}.ppm").convert("L"); sx = im.size[0] / 640; sy = im.size[1] / hoch
    for n in ("WAIT", "CROSS"):
        hx, hy, art = zeiger.Z[n]
        if all((im.getpixel((int((X - hx + c + .5) * sx), int((Y - hy + r + .5) * sy))) > 127) == (ch == "o")
               for r, z in enumerate(art.strip("\n").split("\n")) for c, ch in enumerate(z) if ch != "."): return n
    return "weder noch"
W, C = "WAIT", "CROSS"; F = 0
for name, soll in (("5", (W, W, C)), ("6", (C, W, C)), ("7", (C, W, C)), ("a", (C, C, C)), ("b", (C, W, C)), ("8", (C, C, C)), ("9", (W, W, None))):
    text = {"5": "DOS mit CursorBusy", "6": "DOS ohne CursorBusy", "7": "rechnet", "a": "holt Nachrichten ab", "b": "zeichnet dauernd", "8": "nur 250 ms", "9": "Programmstart"}[name]
    ist = [form(f"{name}_{t}") for t in ("frueh", "mitte", "ende")]; gut = all(s is None or s == i for s, i in zip(soll, ist)); F |= not gut
    print("ok    " if gut else "FEHLER", K, text + ":", ", ".join(ist))
r = [form(f"c{i}") for i in range(1, 25)]; n = sum(x != C for x in r); F |= n > 0
print("ok    " if not n else "FEHLER", K, f"zeichnet, bis die Sanduhr kommt: danach {n} von 24 Mal nicht der eigene Zeiger")
sys.exit(F)
