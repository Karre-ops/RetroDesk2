#!/usr/bin/env python3
"""ico2rdb.py EIN.ICO AUS.RDB   Windows-Symbol in ein RD2-Symbol (RDB1): 32 x 32 mit 16 Farben, dahinter CGA 32 x 16.
   Gleiches Ergebnis wie tools/ICO2RDB.C (DOS, SDK). Gepackte Bilder (PNG) werden uebergangen."""
import sys, struct
WIN = [(0,0,0),(0,0,128),(0,128,0),(0,128,128),(128,0,0),(128,0,128),(128,128,0),(192,192,192),
       (128,128,128),(0,0,255),(0,255,0),(0,255,255),(255,0,0),(255,0,255),(255,255,0),(255,255,255)]
RD = [(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),(170,170,170),
      (85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),(255,85,255),(255,255,85),(255,255,255)]
def wandle(d):
    if len(d) < 6 or struct.unpack_from("<HH", d) != (0, 1): raise ValueError("kein Windows-Symbol (.ICO)")
    best = None
    for i in range(min(struct.unpack_from("<H", d, 4)[0], 64)):
        if len(d) < 22 + 16 * i: continue
        p = struct.unpack_from("<I", d, 18 + 16 * i)[0]
        if len(d) < p + 40: continue
        gr, w, hh, _, bpp, pack = struct.unpack_from("<IIIHHI", d, p); w &= 0xFFFF; h = (hh & 0xFFFF) // 2
        if gr != 40 or pack or not 1 <= w <= 256 or not 1 <= h <= 256 or bpp not in (1, 4, 8, 24, 32): continue
        g = {4: 0, 8: 1, 24: 2, 32: 3, 1: 4}[bpp] + (w - 32 if w >= 32 else (32 - w) * 8) * 8
        if best is None or g < best[0]: best = (g, p, w, h, bpp)
    if best is None: raise ValueError("kein Bild, das ich lesen kann (1, 4, 8, 24 oder 32 Bit, ungepackt)")
    _, p, w, h, bpp = best; px = p + 40; pal = b""
    if bpp <= 8:
        n = struct.unpack_from("<H", d, p + 32)[0] or 1 << bpp
        if n > 256: n = 1 << bpp
        pal = d[px:px + 4 * n].ljust(1024, b"\0"); px += 4 * n
    sz = (w * bpp + 31) // 32 * 4; mz = (w + 31) // 32 * 4; ms = px + sz * h
    if len(d) < ms: raise ValueError("Datei zu kurz")
    alpha = bpp == 32 and any(d[px + 3:ms:4]); b = []
    for y in range(32):
        sy = h - 1 - y * h // 32; z = d[px + sz * sy:px + sz * sy + sz]; m = d[ms + mz * sy:ms + mz * sy + mz]; r = []
        for x in range(32):
            s = x * w // 32
            if bpp >= 24: q = z[bpp // 8 * s:bpp // 8 * s + bpp // 8]
            else:
                k = z[s] if bpp == 8 else z[s >> 1] >> (0 if s & 1 else 4) & 15 if bpp == 4 else z[s >> 3] >> (7 - (s & 7)) & 1
                q = pal[4 * k:4 * k + 4]
            if q[3] < 128 if alpha else len(m) == mz and m[s >> 3] >> (7 - (s & 7)) & 1: r.append(16)
            else: r.append(min(range(16), key=lambda i: 2 * (q[2] - WIN[i][0]) ** 2 + 4 * (q[1] - WIN[i][1]) ** 2 + 3 * (q[0] - WIN[i][2]) ** 2))
        b.append(r)
    def bits(r): return bytes(sum(v << (7 - i) for i, v in enumerate(r[x:x + 8])) for x in range(0, 32, 8))
    dunkel = [sum(a * c for a, c in zip(f, (3, 6, 1))) < 1280 for f in RD] + [False]
    o = b"RDB1" + struct.pack("<HHHH", 32, 32, 4, 1) + b"".join(bytes(f) for f in RD)
    for r in b: o += bytes(min(r[x], 15) << 4 | min(r[x + 1], 15) for x in range(0, 32, 2))
    for r in b: o += bits([v < 16 for v in r])
    o += b"RDB1" + struct.pack("<HHHH", 32, 16, 1, 5); paar = [list(zip(b[y], b[y + 1])) for y in range(0, 32, 2)]
    for r in paar: o += bits([not (dunkel[a] or dunkel[c]) for a, c in r])
    for r in paar: o += bits([a < 16 or c < 16 for a, c in r])
    return o
if __name__ == "__main__":
    if len(sys.argv) != 3: sys.exit(__doc__)
    try: o = wandle(open(sys.argv[1], "rb").read())
    except ValueError as e: sys.exit(f"ico2rdb: {sys.argv[1]}: {e}")
    open(sys.argv[2], "wb").write(o)
