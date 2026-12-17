/* ICO2RDB.C - Windows-Symbol (.ICO) in ein RD2-Symbol (RDB1) umwandeln, DOS-Programm im SDK.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 *   ICO2RDB EIN.ICO AUS.RDB
 * Ergebnis: 32 x 32 in 16 Farben mit Maske, dahinter die CGA-Fassung 32 x 16 schwarz-weiss. Auf S/W-Schirmen rechnet RD2 um.
 * Nimmt das Bild mit 32 x 32 Punkten und 16 Farben, sonst das naechstbeste (1, 4, 8, 24, 32 Bit). Gepackte Bilder (PNG, 256 x 256)
 * werden uebergangen. tools/ico2rdb.py rechnet gleich, test/ico2rdb.sh vergleicht. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned char B; typedef unsigned short W; typedef unsigned long D;

static FILE *f; static B kopf[40], pal[1024], zeile[1024], mz[32], bild[32][32];   /* bild: Farbe 0..15, 16 = durchsichtig */
static const B win[16][3] = { {0,0,0}, {0,0,128}, {0,128,0}, {0,128,128}, {128,0,0}, {128,0,128}, {128,128,0}, {192,192,192},   /* Farben unter Windows ... */
    {128,128,128}, {0,0,255}, {0,255,0}, {0,255,255}, {255,0,0}, {255,0,255}, {255,255,0}, {255,255,255} };
static const B rd[16][3] = { {0,0,0}, {0,0,170}, {0,170,0}, {0,170,170}, {170,0,0}, {170,0,170}, {170,85,0}, {170,170,170},     /* ... und auf dem Schirm von RD2 */
    {85,85,85}, {85,85,255}, {85,255,85}, {85,255,255}, {255,85,85}, {255,85,255}, {255,255,85}, {255,255,255} };

static void fehler(const char *t) { printf("ICO2RDB: %s\n", t); exit(1); }
static W w16(const B *p) { return (W)(p[0] | (W)p[1] << 8); }
static D w32(const B *p) { return w16(p) | (D)w16(p + 2) << 16; }
static int lies(D pos, void *b, unsigned n) { return !fseek(f, (long)pos, SEEK_SET) && fread(b, 1, n, f) == n; }
static int naechste(int r, int g, int b)
{
    int i, n = 0; D a, best = 0xFFFFFFFFUL; long x, y, z;
    for (i = 0; i < 16; i++) {
        x = r - win[i][0]; y = g - win[i][1]; z = b - win[i][2]; a = (D)(2 * x * x + 4 * y * y + 3 * z * z);
        if (a < best) { best = a; n = i; }
    }
    return n;
}
static void w2(FILE *o, W v) { putc(v & 255, o); putc(v >> 8, o); }

int main(int c, char **v)
{
    FILE *o; B d[16]; W n, i, bw, bh, bpp, best = 0xFFFF, g, w = 0, h = 0, bp = 0; D off = 0, p, px, ms; int x, y, k, alpha = 0, sz, ms_z, hell; B *q;
    if (c != 3) fehler("Aufruf: ICO2RDB EIN.ICO AUS.RDB");
    f = fopen(v[1], "rb"); if (!f) fehler("Datei fehlt");
    if (!lies(0, d, 6) || w16(d) || w16(d + 2) != 1) fehler("kein Windows-Symbol (.ICO)");
    for (n = w16(d + 4), i = 0; i < n && i < 64; i++) {
        if (!lies(6 + 16L * i, d, 16) || !lies(p = w32(d + 12), kopf, 40)) continue;
        bw = w16(kopf + 4); bh = w16(kopf + 8) / 2; bpp = w16(kopf + 14);
        if (w32(kopf) != 40 || w32(kopf + 16) || !bw || !bh || bw > 256 || bh > 256) continue;   /* gepackt oder unbekannt */
        g = bpp == 4 ? 0 : bpp == 8 ? 1 : bpp == 24 ? 2 : bpp == 32 ? 3 : bpp == 1 ? 4 : 9; if (g == 9) continue;
        g += (W)(bw >= 32 ? bw - 32 : (32 - bw) * 8) * 8;
        if (g < best) { best = g; off = p; w = bw; h = bh; bp = bpp; }
    }
    if (best == 0xFFFF) fehler("kein Bild, das ich lesen kann (1, 4, 8, 24 oder 32 Bit, ungepackt)");
    lies(off, kopf, 40); px = off + 40;
    if (bp <= 8) { n = (W)w32(kopf + 32); if (!n || n > 256) n = (W)(1 << bp); memset(pal, 0, sizeof pal); if (!lies(px, pal, n * 4)) fehler("Datei zu kurz"); px += n * 4L; }
    sz = (int)(((D)w * bp + 31) / 32 * 4); ms_z = (w + 31) / 32 * 4; ms = px + (D)sz * h;
    if (bp == 32) for (y = 0; y < h && !alpha; y++) { if (!lies(px + (D)sz * y, zeile, sz)) fehler("Datei zu kurz"); for (x = 0; x < w; x++) if (zeile[4 * x + 3]) { alpha = 1; break; } }
    for (y = 0; y < 32; y++) {
        int sy = h - 1 - y * h / 32, hm;
        if (!lies(px + (D)sz * sy, zeile, sz)) fehler("Datei zu kurz");
        hm = lies(ms + (D)ms_z * sy, mz, ms_z);
        for (x = 0; x < 32; x++) {
            int s = x * w / 32;
            q = bp == 32 ? zeile + 4 * s : bp == 24 ? zeile + 3 * s : pal + 4 * (bp == 8 ? zeile[s] : bp == 4 ? (zeile[s >> 1] >> (s & 1 ? 0 : 4)) & 15 : (zeile[s >> 3] >> (7 - (s & 7))) & 1);
            k = alpha ? q[3] < 128 : hm && (mz[s >> 3] >> (7 - (s & 7)) & 1);
            bild[y][x] = (B)(k ? 16 : naechste(q[2], q[1], q[0]));
        }
    }
    fclose(f);
    o = fopen(v[2], "wb"); if (!o) fehler("kann das Ziel nicht schreiben");
    fwrite("RDB1", 1, 4, o); w2(o, 32); w2(o, 32); w2(o, 4); w2(o, 1); fwrite(rd, 1, 48, o);
    for (y = 0; y < 32; y++) for (x = 0; x < 32; x += 2) putc((bild[y][x] > 15 ? 15 : bild[y][x]) << 4 | (bild[y][x + 1] > 15 ? 15 : bild[y][x + 1]), o);
    for (y = 0; y < 32; y++) for (x = 0; x < 32; x += 8) { for (k = i = 0; i < 8; i++) k = k << 1 | (bild[y][x + i] < 16); putc(k, o); }
    fwrite("RDB1", 1, 4, o); w2(o, 32); w2(o, 16); w2(o, 1); w2(o, 5);
    for (hell = 1; hell >= 0; hell--) for (y = 0; y < 32; y += 2) for (x = 0; x < 32; x += 8) {   /* erst die Punkte (1 = hell), dann die Maske (1 = deckend) */
        for (k = i = 0; i < 8; i++) {
            B a = bild[y][x + i], b = bild[y + 1][x + i]; int da = a < 16 && rd[a][0] * 3 + rd[a][1] * 6 + rd[a][2] < 1280, db = b < 16 && rd[b][0] * 3 + rd[b][1] * 6 + rd[b][2] < 1280;
            k = k << 1 | (hell ? !(da || db) : a < 16 || b < 16);
        }
        putc(k, o);
    }
    if (ferror(o) || fclose(o)) fehler("Schreibfehler, Diskette voll?");
    printf("ICO2RDB: %s: aus %d x %d, %d Bit\n", v[2], w, h, bp);
    return 0;
}
