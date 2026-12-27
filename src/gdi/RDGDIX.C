/* RDGDIX.C - selten gebrauchte Zeichenfunktionen von RDGDI: Ellipse, runde Rechtecke,
 * Polygone, Fuellen. Verwerfbares Modul, laedt RDGDI beim ersten Aufruf nach. Kein
 * eigener Zustand ueber einen Aufruf hinaus; gezeichnet wird ueber die Tabelle GI. */
#include <i86.h>
#include "GDII.H"
#include "RD2DRV.H"

static GIS s;
static WORD isqrt(DWORD v)
{
    DWORD r = 0, b = 1UL << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return (WORD)r;
}

/* Ellipse im Rechteck l..r-1, t..b-1: erster Punkt der Zeile y. Punktmitten innerhalb der Ellipse, deshalb sind auch
   oberste und unterste Zeile breit (17.12.2026: sie fehlten, ebenso die flachen Stuecke des Randes). */
static WORD wurzel(WORD v)                        /* 16 Bit: Kreise bis 60 Zeilen, also alle Optionsfelder */
{
    WORD r = 0, b = 0x4000;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
static short ex0(short y, short l, short r, short t, short b)
{
    WORD RX = r - l, RY = b - t, hx; short dy = (short)(2 * y - (t + b - 1));
    if (dy < 0) dy = -dy;
    if ((WORD)dy >= RY) return 0x7FFF;
    if (RY <= 60) hx = (WORD)((DWORD)RX * wurzel((WORD)(RY + dy) * (WORD)(RY - dy) << 4) / (RY << 2));
    else hx = (WORD)((DWORD)RX * isqrt((DWORD)(RY + dy) * (WORD)(RY - dy)) / RY);
    return (short)((l + r - (short)hx) >> 1);
}
void RDEXPORT x_Ellipse(GI FAR *g, HDC h, const RECT FAR *rp, WORD fl, WORD frei)
{
    short l, t, r, b, y, x0, n0, vor, cx2, i, z;
    (void)frei;
    if (!rp || !g->begin(h, &s)) return;
    l = (short)(rp->l + s.ox); r = (short)(rp->r + s.ox); t = (short)(rp->t + s.oy); b = (short)(rp->b + s.oy);
    if (l >= r || t >= b) { g->end(); return; }
    cx2 = (short)(l + r - 1); vor = 0x7FFF;
    for (y = t; y <= (t + b - 1) >> 1; y++) {     /* obere Haelfte, die untere gespiegelt */
        x0 = ex0(y, l, r, t, b); if (x0 > cx2 >> 1) x0 = cx2 >> 1;
        n0 = (short)(vor - 1); vor = x0;          /* Rand bis an die Nachbarzeile nach aussen */
        if (n0 < x0) n0 = x0;
        for (i = 0, z = y; i < 2; i++, z = (short)(t + b - 1 - y)) {
            if (i && z == y) break;
            if (fl && !s.brnone) g->span(z, x0, (short)(cx2 - x0), 1);
            if (n0 >= cx2 - n0 - 1) { g->span(z, x0, (short)(cx2 - x0), 0); continue; }
            g->span(z, x0, n0, 0); g->span(z, (short)(cx2 - n0), (short)(cx2 - x0), 0);
        }
    }
    g->end();
}

void RDEXPORT x_RoundRect(GI FAR *g, HDC h, const RECT FAR *rp, WORD rad, WORD fl)
{
    short l, t, r, b, y, i, in, nin;
    if (!rp || !g->begin(h, &s)) return;
    l = (short)(rp->l + s.ox); r = (short)(rp->r + s.ox); t = (short)(rp->t + s.oy); b = (short)(rp->b + s.oy);
    if (l >= r || t >= b) { g->end(); return; }
    if ((short)rad * 2 > r - l) rad = (WORD)((r - l) / 2);
    if ((short)rad * 2 > b - t) rad = (WORD)((b - t) / 2);
    for (y = t; y < b; y++) {
        i = (short)(y - t < b - 1 - y ? y - t : b - 1 - y);          /* Abstand zum naechsten Rand */
        #define INSET(k) ((k) >= (short)rad ? 0 : (short)rad - (short)((isqrt(4UL * rad * rad - (DWORD)(2L * (rad - (k)) - 1) * (2L * (rad - (k)) - 1)) + 1) >> 1))
        in = INSET(i);
        if (fl && !s.brnone) g->span(y, (short)(l + in), (short)(r - 1 - in), 1);
        if (i == 0) { g->span(y, (short)(l + in), (short)(r - 1 - in), 0); continue; }
        nin = INSET(i - 1);                                          /* Nachbar zum Rand hin */
        nin = (short)(nin > in ? nin - 1 : in);
        g->span(y, (short)(l + in), (short)(l + nin), 0);
        g->span(y, (short)(r - 1 - nin), (short)(r - 1 - in), 0);
        #undef INSET
    }
    g->end();
}

#define MAXPX 32
void RDEXPORT x_Polygon(GI FAR *g, HDC h, const POINT FAR *p, WORD n, WORD fl)
{
    WORD i, j, k; short y, ymin, ymax, xs[MAXPX]; long dx, dy;
    if (!p || n < 2 || !g->begin(h, &s)) return;
    ymin = ymax = p[0].y;
    for (i = 1; i < n; i++) { if (p[i].y < ymin) ymin = p[i].y; if (p[i].y > ymax) ymax = p[i].y; }
    y = (short)(s.bb.t - s.oy); if (ymin < y) ymin = y;   /* nur sichtbare Zeilen, kein Ueberlauf bei 32767 */
    y = (short)(s.bb.b - s.oy - 1); if (ymax > y) ymax = y;
    if (fl && !s.brnone && n > 2)
        for (y = ymin; y <= ymax; y++) {
            for (i = 0, k = 0; i < n && k < MAXPX; i++) {
                const POINT FAR *a = &p[i], FAR *c = &p[(i + 1) % n];
                if ((a->y <= y && c->y > y) || (c->y <= y && a->y > y)) {
                    short x;
                    dx = (long)c->x - a->x; dy = (long)c->y - a->y;
                    if ((dy > 32767 || dy < -32767) && (dx > 32767 || dx < -32767)) {   /* sonst passt das Produkt in 32 Bit */ dx /= 2; dy /= 2; }
                    x = dy ? (short)(a->x + ((long)y - a->y) * dx / dy) : a->x;
                    for (j = k++; j > 0 && xs[j - 1] > x; j--) xs[j] = xs[j - 1];   /* einsortieren */
                    xs[j] = x;
                }
            }
            for (i = 0; i + 1 < k; i += 2)
                g->span((short)(y + s.oy), (short)(xs[i] + s.ox), (short)(xs[i + 1] + s.ox), 1);
        }
    for (i = 0; i < n; i++) {
        WORD c = (i + 1) % n;
        if (c == 0 && n == 2) break;
        g->line((short)(p[i].x + s.ox), (short)(p[i].y + s.oy), (short)(p[c].x + s.ox), (short)(p[c].y + s.oy));
    }
    g->end();
}

static BYTE FAR *reihe(BYTE FAR *v, WORD n, WORD bpr)   /* Zeile n der Bitkarte, Segment nachgefuehrt */
{
    DWORD o = (DWORD)n * bpr + FP_OFF(v);
    return (BYTE FAR *)MK_FP(FP_SEG(v) + (WORD)(o >> 4), (WORD)o & 15);
}
/* Fuellen ab x,y: Bereich gleicher Farbe; besuchte Punkte merkt eine Bitkarte */
void RDEXPORT x_FloodFill(GI FAR *g, HDC h, short x, short y)
{
    RECT bb; WORD bw, bh, bpr, tgt, sp = 0; HMEM hm; BYTE FAR *vis; short FAR *st;
    #define STK 1024
    if (!g->begin(h, &s)) return;                  /* Huelle bestimmen, dann Speicher holen */
    bb = s.bb; g->end();
    x = (short)(x + s.ox); y = (short)(y + s.oy);
    if (!s.nclip || x < bb.l || x >= bb.r || y < bb.t || y >= bb.b || s.brnone) return;
    bw = (WORD)(bb.r - bb.l); bh = (WORD)(bb.b - bb.t);
    bpr = (bw + 7) >> 3;
    hm = MemAlloc((DWORD)bpr * bh + STK * 4, MEM_ZEROINIT);
    if (!hm) return;
    vis = (BYTE FAR *)MemLock(hm); st = (short FAR *)vis; vis += STK * 4;   /* die Bitkarte kann ueber 64 KB gross sein */
    if (!g->begin(h, &s)) { MemUnlock(hm); MemFree(hm); return; }
    tgt = g->get(x, y);
    #define ZEILE(yy) reihe(vis, (WORD)((yy) - bb.t), bpr)
    #define VB(xx) (z + ((WORD)((xx) - bb.l) >> 3))
    #define VM(xx) ((BYTE)(0x80 >> (((xx) - bb.l) & 7)))
    #define IN(xx, yy) (!(*VB(xx) & VM(xx)) && g->get(xx, yy) == tgt)
    st[sp++] = x; st[sp++] = y;
    while (sp) {
        short a, b, yy, k; BYTE FAR *z;
        y = st[--sp]; x = st[--sp]; z = ZEILE(y);
        if (!IN(x, y)) continue;
        for (a = x; a > bb.l && IN(a - 1, y); a--) ;
        for (b = x; b < bb.r - 1 && IN(b + 1, y); b++) ;
        for (k = a; k <= b; k++) *VB(k) |= VM(k);
        g->span(y, a, b, 1);
        for (yy = (short)(y - 1); yy <= y + 1; yy += 2) {
            int run = 0;
            if (yy < bb.t || yy >= bb.b) continue;
            z = ZEILE(yy);
            for (k = a; k <= b; k++) {
                if (IN(k, yy)) { if (!run && sp < STK * 2 - 2) { st[sp++] = k; st[sp++] = yy; } run = 1; }
                else run = 0;
            }
        }
    }
    g->end();
    MemUnlock(hm); MemFree(hm);
}

/* Farbiges Symbol (RDKX IconDraw): b im Geraeteformat (4/8 Bit), m Maske (1 = deckend). Hintergrund in
   eine Bitmap holen, deckende Punkte einsetzen, zurueck auf den Schirm. */
static void RDEXPORT x_IconColor(HDC dc, short x, short y, HBMP b, HBMP m)
{
    WORD FAR *bh = (WORD FAR *)MemLock(b), w = bh[0], h = bh[1], fb = bh[2], zb = bh[3], mb = (w + 7) >> 3, yy, xx;
    HBMP t = BmpCreate(w, h, 0); HDC s; BYTE FAR *p, FAR *c = (BYTE FAR *)bh + 8, FAR *k = (BYTE FAR *)MemLock(m) + 8;
    if (t && (s = BmpDC(t)) != 0) {
        BitBlt(s, 0, 0, w, h, dc, x, y, ROP_COPY);
        p = (BYTE FAR *)MemLock(t) + 8;
        for (yy = 0; yy < h; yy++, p += zb, c += zb, k += mb)
            for (xx = 0; xx < w; xx++)
                if (k[xx >> 3] & (0x80 >> (xx & 7))) {
                    if (fb == 8) p[xx] = c[xx];
                    else { BYTE n = (BYTE)(xx & 1 ? 0x0F : 0xF0); p[xx >> 1] = (BYTE)((p[xx >> 1] & ~n) | (c[xx >> 1] & n)); }
                }
        MemUnlock(t);
        BitBlt(dc, x, y, w, h, s, 0, 0, ROP_COPY); DCFree(s);
    }
    if (t) BmpFree(t);
    MemUnlock(b); MemUnlock(m);
}
/* Grafikwahl (Menue Grafik): Namen in der Reihenfolge der Kandidaten von RDGDI (kand[]) */
static const char *const gnam[] = { "VGA", "EGA", "VESA", "Hercules", "VGA", "CGA", "EGA/VGA", "EGA", "EGA", "VGA", "EGA", "VESA", "MCGA/VGA", "VESA", "VESA", "CGA", "Karte" };   /* Optionen zeigt dazu Aufloesung und Farben */
static BYTE karte(void)                           /* Kartenklasse per BIOS: 1 CGA/MDA/HGC, 2 EGA, 3 VGA/MCGA */
{
    BYTE a = 0, b = 0;
    _asm {
        mov ax, 1A00h
        int 10h
        mov a, al
        mov b, bl
    }
    if (a == 0x1A && b >= 7 && b != 0xFF) return 3;
    _asm {
        mov ah, 12h
        mov bl, 10h
        int 10h
        mov b, bl
    }
    return (BYTE)(b != 0x10 ? 2 : 1);
}
static BYTE geht(WORD y, BYTE k)                  /* kann die Karte die Art ueberhaupt? sonst Treiber gar nicht laden (XT: Optionen, 31.10.2026) */
{
    if (y == GFX_HGC) return k < 3;
    if (y == GFX_CGA || y == GFX_CGA4) return 1;
    return k >= (y == GFX_EGA || y == GFX_EGA320 || y == GFX_EGAMONO || y == GFX_EGA4 || y == GFX_EGA200 ? 2 : 3);
}
static WORD RDEXPORT x_GfxList(GI FAR *g, GFXINFO FAR *l, WORD max)
{
    BYTE kk = karte();
    WORD i, n = 0, std = 0, t, f, k; GFXMODE m; const char *q; GFXINFO FAR *e;
    for (i = 0; n < max && (t = g->gfx(i, 0, 0)) != 0xFFFF; i++) {
        if ((i && !geht(t, kk)) || (f = g->gfx(i, 1, (void FAR *)&m)) == 0xFFFF) continue;   /* i = 0 immer: RDGDI liest dabei RD2.INI */
        e = &l[n++];
        e->typ = t; e->w = m.w; e->h = m.h; e->farben = m.farben; e->flags = 0;
        if (f & 1) e->flags |= GI_AKTIV;
        if (f & 2) e->flags |= GI_GEWAEHLT;
        if (!std && (f & 4)) { e->flags |= GI_STANDARD; std = 1; }
        for (q = i < sizeof gnam / sizeof gnam[0] ? gnam[i] : "?", k = 0; *q && k < sizeof e->name - 1; ) e->name[k++] = *q++;
        e->name[k] = 0;
    }
    return n;
}
static WORD RDEXPORT x_GfxSelect(GI FAR *g, WORD typ)
{
    WORD i, t; GFXMODE m;
    if (!typ) return g->gfx(0xFFFF, 2, 0);
    for (i = 0; (t = g->gfx(i, 0, 0)) != 0xFFFF && t != typ; i++) ;
    if (t == 0xFFFF || g->gfx(i, 1, (void FAR *)&m) == 0xFFFF) { SetLastError(RD_ERR_NOTSUP); return RD_ERR_NOTSUP; }
    return g->gfx(i, 2, 0);
}
static struct { WORD n; FARPROC f[7]; } ext = { 7, { (FARPROC)x_Ellipse, (FARPROC)x_RoundRect, (FARPROC)x_Polygon, (FARPROC)x_FloodFill, (FARPROC)x_IconColor,
                                               (FARPROC)x_GfxList, (FARPROC)x_GfxSelect } };
void FAR * RDAPI RdModInit(void) { return &ext; }
