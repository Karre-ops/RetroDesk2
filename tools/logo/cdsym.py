# CD-Symbol der Shell (22.12.2026): Scheibe ueber einem Laufwerk; farbig (farbe/CDROM.TXT), schwarz-weiss, CGA und .ICO
# (c) 2026 Karsten, GPL-2.0-or-later. Aufruf: python3 tools/logo/cdsym.py
import os, subprocess, math; os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')); Z = 'src/shell/'
def bild(h, bunt):
    p = [[' '] * 32 for _ in range(h)]; f = h / 32
    for y in range(h):
        for x in range(32):
            dx, dy = x - 15.5, (y + .5) / f - 13; r = math.hypot(dx, dy); w = math.degrees(math.atan2(dy, dx)) % 180
            if r < 13:
                c = '#' if r > 11.9 or 3 < r < 4.3 else ' ' if r <= 3 else '.' if 4.3 <= r < 5.6 else 'g'
                if c == 'g': c = ('C' if 25 < w < 40 else 'y' if 40 <= w < 52 else 'M' if 52 <= w < 64 else 'g') if bunt else ('#' if 30 < w < 50 and (x + y) % 2 else '.')
                p[y][x] = c
    a, b = int(19 * f), int(29 * f)
    for y in range(a, b + 1):
        for x in range(1, 31):
            rand = y in (a, b) or x in (1, 30); p[y][x] = '#' if rand else ('d' if y == a + 1 else 'g') if bunt else '.'
    m = a + max(2, int(4 * f))
    for x in range(4, 28): p[m][x] = '#'
    for x in range(23, 27): p[min(b - 1, m + max(1, int(3 * f)))][x] = 'L' if bunt else '#'
    return '\n'.join(''.join(z) for z in p) + '\n'
open(Z + 'farbe/CDROM.TXT', 'w').write(bild(32, 1)); open(Z + 'CDROM.TXT', 'w').write(bild(32, 0)); open(Z + 'CDROM_C.TXT', 'w').write(bild(16, 0))
subprocess.run(['python3', 'tools/mkrdb.py', Z + 'CDROM.ICO', Z + 'CDROM.TXT', Z + 'CDROM_C.TXT', '--cga'], check=True)
