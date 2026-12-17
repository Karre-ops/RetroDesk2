#!/usr/bin/env python3
"""mksymb.py SYMBOLE.TXT AUS.H   Kleine Symbole fuer RDSYMB.MOD: je Symbol 14 und 8 Zeilen zu 16 Punkten, 4 Bit je Punkt."""
import sys
F = "#bGcrmngdBLCRMy."
z = [l.rstrip("\n") for l in open(sys.argv[1])]
s, i = [], 0
while i < len(z):
    if not z[i].startswith("= "): i += 1; continue
    nr, b = int(z[i].split()[1]), z[i + 1:i + 23]
    b = [l if l else "." * 16 for l in b]
    if len(b) != 22 or any(len(l) != 16 or l.strip(F) for l in b): sys.exit(f"mksymb: {z[i]}: 14 + 8 Zeilen zu 16 Zeichen erwartet")
    s.append((nr, b)); i += 23
h = ["/* erzeugt von tools/mksymb.py aus src/ctl/SYMBOLE.TXT, nicht von Hand aendern */", f"#define NSYM {len(s)}",
     "static const BYTE snr[NSYM] = { " + ", ".join(str(n) for n, _ in s) + " };", "static const BYTE sbild[NSYM][22][8] = {"]
for n, b in s: h.append("{ " + ", ".join("{" + ",".join(f"0x{F.index(l[k]) << 4 | F.index(l[k + 1]):02X}" for k in range(0, 16, 2)) + "}" for l in b) + " },")
open(sys.argv[2], "w").write("\n".join(h) + "\n};\n")
