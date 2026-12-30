#!/usr/bin/env python3
"""rdkmod.py AUS.K32 DATEIEN   Kerntreiber fuer den DOS-freien RD2-Kern bauen (sdk/RD2K32.H, docs/KERN32.md)
DATEIEN: Komma-getrennt wie wlink, RDK0.obj zuerst. Zweimal gelinkt (Offset 0 und 1 MB): DWORDs, die sich um genau 1 MB
unterscheiden, sind Verschiebungen. Format: Bild | Anzahl | Lagen (je 32 Bit)."""
import sys, struct, subprocess, os, zlib
aus, dateien = sys.argv[1], sys.argv[2]; D = 0x100000
def link(off, name):
    r = subprocess.run(["wlink", "option", "quiet", "format", "raw", "bin", "option", f"offset={off:#x}", "name", name, "file", dateien,
                        "option", f"nodefaultlibs,dosseg,map={name}.map"], capture_output=True, text=True)
    f = [z for z in (r.stdout + r.stderr).splitlines() if z.strip() and "W1014" not in z]
    if f or r.returncode: sys.exit("rdkmod: " + "\n".join(f))
    b = bytearray(open(name, "rb").read()); os.remove(name); return b
b0, b1 = link(0, aus + ".0"), link(D, aus + ".1")
if len(b0) != len(b1) or b0[64:68] not in (b"RDK1", b"RDK2"): sys.exit("rdkmod: Bilder ungleich lang oder Kopf fehlt (RDK0 zuerst)")
rel, i = [], 0
while i + 4 <= len(b0):
    v0, v1 = struct.unpack_from("<I", b0, i)[0], struct.unpack_from("<I", b1, i)[0]
    if v1 - v0 == D: rel.append(i); i += 4; continue
    if v0 != v1 and b0[i] != b1[i]: sys.exit(f"rdkmod: unerwarteter Unterschied bei {i:#x}")
    i += 1
struct.pack_into("<I", b0, 80, len(b0))
b0 += struct.pack("<I", len(rel)) + b"".join(struct.pack("<I", r) for r in rel)
if b0[64:68] == b"RDK2": struct.pack_into("<I", b0, 88, zlib.crc32(b0))   # das Feld selbst ist dabei 0
open(aus, "wb").write(b0)
os.remove(aus + ".1.map"); os.replace(aus + ".0.map", "obj/k32/" + os.path.basename(aus) + ".map")
print(f"rdkmod: {aus} {len(b0) - 4 - 4 * len(rel)} Bytes, {len(rel)} Verschiebungen")
