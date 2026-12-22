/* RDSYMB.C - kleine Symbole fuer Listen (verwerfbares Modul, API 2.6): Ordner, Laufwerke, Dateitypen (src/ctl/SYMBOLE.TXT)
 * und die Symbole von RD2-Programmen, auf 16 Punkte verkleinert. Gerufen von RDLISTE.MOD, Programme nehmen FileType,
 * TA_SYMBOL (docs/LISTEN.md) und FileIcon. Fehlt das Modul, zeichnen die Listen ihre einfachen Symbole.
 * Geschrieben wird in Bitmaps im Format des Schirms (1, 4 oder 8 Bit je Punkt), danach kostet ein Symbol nur ein BitBlt. */
#include "RD2.H"
#include "SYMBOLE.H"

#define SYB 16
#define DUNKEL 0x0177                             /* Farben, die auf S/W-Schirmen schwarz werden: # b G r m n d */
#define LEER 0xFFFF
typedef struct { WORD w, h, bpp, bpr; } BMPH;     /* Kopf einer Bitmap (RDGDI.C), danach die Zeilen */

static void punkt(BYTE FAR *z, WORD bpp, WORD x, BYTE v)
{
    if (bpp == 8) z[x] = v;
    else if (bpp == 4) { if (x & 1) z[x >> 1] = (BYTE)((z[x >> 1] & 0xF0) | v); else z[x >> 1] = (BYTE)((z[x >> 1] & 0x0F) | v << 4); }
    else if (v) z[x >> 3] |= (BYTE)(0x80 >> (x & 7)); else z[x >> 3] &= (BYTE)~(0x80 >> (x & 7));
}
static WORD hole(const BMPH FAR *a, WORD x, WORD y)   /* Farbe eines Punkts, bei 1 Bit 0/1 */
{
    const BYTE FAR *z = (const BYTE FAR *)(a + 1) + y * a->bpr + 0; WORD bpp = a->bpp & 0xFF;
    return bpp == 8 ? z[x] : bpp == 4 ? (z[x >> 1] >> (x & 1 ? 0 : 4)) & 15 : (z[x >> 3] >> (7 - (x & 7))) & 1;
}
static void fest(BMPH FAR *k, WORD x0, WORD nr)    /* Symbol nr (SYM_*) ab Spalte x0, ganze Hoehe, Rest weiss */
{
    BYTE FAR *z = (BYTE FAR *)(k + 1); WORD s, x, y, h = k->h, n = h >= 14 ? 14 : 8, v, o = h > n ? (h - n) / 2 : 0; const BYTE *q;
    for (s = 0; s < NSYM && snr[s] != (BYTE)nr; s++) ;
    for (y = 0; y < h; y++, z += k->bpr) {
        q = s < NSYM && y >= o && y - o < n ? sbild[s][(n == 8 ? 14 : 0) + y - o] : 0;
        for (x = 0; x < SYB; x++) {
            v = q ? (q[x >> 1] >> (x & 1 ? 0 : 4)) & 15 : 15;
            if (k->bpp == 1) v = !(DUNKEL >> v & 1);
            punkt(z, k->bpp, x0 + x, (BYTE)v);
        }
    }
}
/* Farbtiefe der Symbolbitmaps: wie der Schirm, bei 16/32 Bit 8 Bit mit VESA-Farben (RDFB rechnet beim Zeigen um), 22.12.2026 */
static WORD tiefe(void) { HDC d = GetDC(0); WORD b = d ? (WORD)GetCaps(d, CAPS_BPP) : 1; if (d) ReleaseDC(0, d); return b > 8 ? 8 : b; }
/* Alle festen Symbole: ein Streifen, Platz (SYM_* - 1) * 16, h Punkte hoch; 0 = kein Speicher */
static HBMP RDEXPORT s_Typen(short h)
{
    HBMP b = BmpCreate(SYM_ALLE * SYB, (WORD)h, tiefe()); BMPH FAR *k; WORD i;
    if (!b || !(k = (BMPH FAR *)MemLock(b))) return 0;
    for (i = 0; i < NSYM; i++) fest(k, (snr[i] - 1) * SYB, snr[i]);
    MemUnlock(b); return b;
}
/* Symbol der Programmdatei pfad verkleinert in Platz nr der Bitmap b; 0 = die Datei hat keins */
static WORD RDEXPORT s_Datei(HBMP b, WORD nr, LPCSTR pfad)
{
    HMOD m; WORD (RDAPI *f)(LPCSTR, WORD, WORD, HBMP FAR *, HBMP FAR *); HBMP a = 0, s = 0; BMPH FAR *k, FAR *p, FAR *q = 0; BYTE FAR *z, FAR *mk = 0;
    WORD r = 0, x, y, i, j, n, o, bb, bh, mb = 0, weiss; BYTE fa[4], an[4]; WORD fn, v, d, zahl;
    if (!(k = (BMPH FAR *)MemLock(b))) return 0;
    n = k->h >= 14 ? 16 : 8; weiss = k->bpp == 1 ? 1 : 15;
    if ((m = ModLoad("RDKX.MOD")) != 0) {
        if ((f = (WORD (RDAPI *)(LPCSTR, WORD, WORD, HBMP FAR *, HBMP FAR *))ModProc(m, 21)) != 0) r = f(pfad, k->bpp, n == 8, &a, &s);
        ModFree(m);
    }
    if (!r) { MemUnlock(b); return 0; }
    p = (BMPH FAR *)MemLock(a); if (s) q = (BMPH FAR *)MemLock(s);
    if (!s) { mb = (p->w + 7) >> 3; mk = (BYTE FAR *)(p + 1) + p->bpr * p->h; }   /* Maske hinter den Punkten */
    bb = (p->w + SYB - 1) / SYB; bh = (p->h + n - 1) / n;   /* leere Zeilen am Ende fehlen im Bild: aufrunden */
    o = n > k->h ? (n - k->h) / 2 : 0;            /* Zeile niedriger als das Symbol (EGA 14): oben und unten kuerzen */
    z = (BYTE FAR *)(k + 1); if (k->h > n) z += (k->h - n) / 2 * k->bpr;
    for (y = o; y < n && y - o < k->h; y++, z += k->bpr) for (x = 0; x < SYB; x++) {
        fn = zahl = 0;                            /* haeufigste Farbe des Felds, bei Gleichstand die dunklere; halb leer = weiss */
        for (j = 0; j < bh; j++) for (i = 0; i < bb; i++) {
            WORD px = x * bb + i, py = y * bh + j, t;
            if (px >= p->w || py >= p->h) continue;
            v = hole(p, px, py);
            if (mk) { if (!(mk[py * mb + (px >> 3)] >> (7 - (px & 7)) & 1)) continue; }
            else if (p->bpp == 1) { if (!v) { if (!hole(q, px, py)) continue; } }   /* a = helle, s = dunkle Punkte */
            else if (!hole(q, px, py)) continue;
            zahl++;
            for (t = 0; t < fn && fa[t] != (BYTE)v; t++) ;
            if (t < fn) an[t]++; else if (fn < 4) { fa[fn] = (BYTE)v; an[fn++] = 1; }
        }
        v = weiss;
        if (zahl && zahl * 2 >= bb * bh) for (d = 0, i = 0; i < fn; i++) if (an[i] > d || (an[i] == d && (v == weiss || fa[i] < v))) { d = an[i]; v = fa[i]; }
        punkt(z, k->bpp, nr * SYB + x, (BYTE)v);
    }
    if (s) { MemUnlock(s); BmpFree(s); }
    MemUnlock(a); BmpFree(a); MemUnlock(b);
    return 1;
}

/* FileIcon (RD2API.H): ein einzelnes Symbol. Gross: Programme mit eigenem Symbol, sonst ein Blatt mit dem kleinen darauf */
static WORD RDEXPORT s_FileIcon(HDC d, short x, short y, LPCSTR p, WORD attr, WORD fl)
{
    WORD t = FileType(p, attr, 0, 0), r = 0; short h, u; HBMP b; HDC s; BMPH FAR *k; LPCSTR q; RECT w;
    if (fl & FI_KLEIN) h = GetCaps(d, CAPS_TEXTH);
    else {
        if (t == SYM_PROG) return IconDrawFile(d, x, y, p, 1);
        if ((t < SYM_BILD || t > SYM_SYSTEM) && (!(fl & FI_BLATT) || (attr & FA_DIR))) return 0;
        if ((s = GetDC(0)) == 0) return 0;
        u = (short)(GetCaps(s, CAPS_H) > 200 ? 30 : 14); ReleaseDC(0, s);   /* d kann eine kleine Bitmap sein */ h = (short)(u == 30 ? 14 : 8); x += 6; y++;   /* Blatt wie DOK.TXT, 20 Punkte breit */
        w.l = x; w.t = y; w.r = (short)(x + 14); w.b = (short)(y + u); SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &w); w.r = (short)(x + 20); w.t = (short)(y + (u == 30 ? 7 : 3)); FillRect(d, &w);
        SetPen(d, C_BLACK); Line(d, x, y, (short)(x + 13), y); Line(d, x, y, x, (short)(y + u - 1)); Line(d, x, (short)(y + u - 1), (short)(x + 19), (short)(y + u - 1));
        Line(d, (short)(x + 19), w.t, (short)(x + 19), (short)(y + u - 1)); Line(d, (short)(x + 13), y, (short)(x + 13), w.t); Line(d, (short)(x + 13), w.t, (short)(x + 19), w.t); Line(d, (short)(x + 13), y, (short)(x + 19), w.t);
        x += 2; y = (short)(u == 30 ? y + 11 : y + 4); r = 1;
    }
    if (!(b = BmpCreate(SYB, (WORD)h, tiefe()))) return r;
    if (t == SYM_PROG) for (q = p; *q && *q != '\\'; q++) ;   /* eigenes Symbol nur mit Pfad: sonst liefe bei jedem Zeichnen das Laufwerk */
    if (t != SYM_PROG || !*q || !s_Datei(b, 0, p)) { if ((k = (BMPH FAR *)MemLock(b)) != 0) { fest(k, 0, t); MemUnlock(b); } }
    if ((s = BmpDC(b)) != 0) { BitBlt(d, x, y, SYB, h, s, 0, 0, ROP_COPY); DCFree(s); r = 1; }
    BmpFree(b); return r;
}

static void RDEXPORT s_ende(void) { }
static struct { WORD n; FARPROC f[4]; } ext = { 4, { (FARPROC)s_ende, (FARPROC)s_Typen, (FARPROC)s_Datei, (FARPROC)s_FileIcon } };
void FAR * RDAPI RdModInit(void) { return &ext; }
