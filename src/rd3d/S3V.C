/* S3V.C - RD3D-Treiber S3V.3DT fuer S3 ViRGE und ViRGE/VX (3D-Einheit "S3d"), docs/RD3D.md, docs/S3.md Stufe S6, 23.12.2026.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Vollbild und Fenster (Schreibtisch mit S3V.DRV in 15 Bit). Bild 15 Bit (1555), Tiefe 16 Bit, dahinter Texturen (1555 oder 4444).
 * Der Chip kann nur nach Alpha mischen (Kapitel 15.4.8.5 im Datenbuch): entweder Alpha der Textur oder der Ecke, mit Nebel nur das der
 * Textur. Addieren naehert der Treiber an: Alpha = hellster Farbanteil. Nebel gilt je Ecke.
 * Register nach dem Datenbuch DB019-B, X.Org xf86-video-s3virge (MIT/X11), Mesa 6.5 s3v (nur Fakten) und DOSBox-X 2026.12.01; kein Code
 * uebernommen. Geprueft nur in DOSBox-X. Selbsttest beim Oeffnen, Zeitgrenze beim Warten: geht etwas schief, zeichnet die Software. */
#include "RD3DDRV.H"
#include "RD32INT.H"
#include "KARTE.H"
static BYTE cr(BYTE i) { outb(0x3D4, i); return inb(0x3D5); }
static void cw(BYTE i, BYTE v) { outw(0x3D4, (WORD)(i | (WORD)v << 8)); }

static WORD selm, selv; static DWORD vram;         /* Selektoren: Register (64 KB), Bildspeicher */
static BYTE vx, tot, a53, a66; static DWORD back, zpuf, texan, texend; static WORD zeile, hoehe, breite; static R3BILD *bl;
/* Fenster: Rueckpuffer, Z und Texturen liegen in einem Block der Ablage von RDFB (BMP_ROH). Der Chip zeichnet abwechselnd fuer den
   Schreibtisch; beide teilen sich die Basisregister, deshalb vor jedem Dreieck neu setzen und dabei nicht umschalten lassen. */
static BYTE fen, still; static HBMP blk; static short bx, by;
static R3ZUST zu; static DWORD kopf; static BYTE per, lit, nebl, talpha, klemm, mal2, halbst, nurz; static DWORD randf;   /* halbst: Mip-Stufe des Dreiecks, um deren halben Texel verschoben wird (der Chip zaehlt ab der Ecke) */   /* kopf: Befehlswort des Zustands */
#define Z(n) zu.w[n]
#define MM(o) (*(volatile DWORD __far *)(selm :> (void __near *)(DWORD)(o)))
#define VW(o) (*(volatile WORD __far *)(selv :> (void __near *)(DWORD)(o)))

static int v_da(void)                              /* nur gepruefte Arten: ViRGE (5631), ViRGE/VX (883D) */
{
    BYTE a38, a39, a35, i, ok = 0; WORD id;
    if (!(inb(0x3CC) & 1)) return 0;
    i = inb(0x3D4); a38 = cr(0x38); a39 = cr(0x39); cw(0x38, 0); a35 = cr(0x35); cw(0x35, (BYTE)(a35 ^ 15));
    if (cr(0x35) == a35) { cw(0x38, 0x48); a35 = cr(0x35); cw(0x35, (BYTE)(a35 ^ 15)); ok = (BYTE)(((cr(0x35) ^ a35) & 15) == 15); }   /* gesperrt fest, entsperrt aenderbar: S3 */
    cw(0x35, a35);
    if (ok) {
        static const BYTE mb[8] = { 4, 0, 0, 0, 2, 0, 1, 0 };
        cw(0x39, 0xA5); id = (WORD)(cr(0x2D) << 8 | cr(0x2E)); ok = (BYTE)((cr(0x30) & 0xF0) == 0xE0 && (id == 0x5631 || id == 0x883D));
        vx = (BYTE)(id == 0x883D); vram = vx ? (DWORD)(((cr(0x36) >> 5) & 3) + 1) << 21 : (DWORD)mb[cr(0x36) >> 5] << 20;
        if (vram > 0x400000UL) vram = 0x400000UL;  /* Basisregister reichen bis 4 MB */
        if (!vram) ok = 0;
    }
    cw(0x39, a39); cw(0x38, a38); outb(0x3D4, i); return ok;
}
static int warten(BYTE n)                          /* n freie Eintraege, 0 = fertig; 1 = Zeitgrenze (gut 0,5 s) */
{
    WORD t, s; DWORD k; BYTE reg = (BYTE)(vx ? 0x63 : 0x66), v;
    if (tot) return 1;
    t = TAKT;
    for (k = 0; k < (fen ? 2000000UL : 20000000UL); k++) {   /* Fenster: Interrupts sind aus, der Takt steht */
        s = (WORD)MM(0x8504); if (n ? ((s >> 8) & 31) >= n : (s & 0x2000)) return 0;
        if ((WORD)(TAKT - t) > 10) break;
    }
    tot = 1; v = cr(reg); cw(reg, (BYTE)(v | 2)); for (k = 0; k < 1000; k++) inb(0x80); cw(reg, (BYTE)(v & ~2)); return 1;
}
static void an(void)                               /* Register einschalten (auch nach jedem Moduswechsel) */
{
    BYTE reg = (BYTE)(vx ? 0x63 : 0x66); cw(0x38, 0x48); cw(0x39, 0xA5); cw(0x53, (BYTE)(cr(0x53) | 0x08)); cw(0x40, (BYTE)(cr(0x40) | 1)); cw(reg, (BYTE)(cr(reg) | 1));
}
static void fuell(DWORD basis_, DWORD f)           /* 2D-Einheit, 16 Bit je Punkt */
{
    DWORD i = aus_(); if (warten(9)) { an_(i); return; }
    MM(0xA4D8) = basis_; MM(0xA4E4) = (DWORD)zeile << 16 | zeile; MM(0xA4E8) = 0xFFFFFFFFUL; MM(0xA4EC) = 0xFFFFFFFFUL; MM(0xA4F4) = f; MM(0xA504) = (DWORD)(breite - 1) << 16 | hoehe; MM(0xA50C) = 0;
    if (!warten(1)) MM(0xA500) = 0x06000124UL | 0xF0UL << 17;
    an_(i);
}
static void kopiere(DWORD von, DWORD nach)
{
    if (warten(8)) return;
    MM(0xA4D4) = von; MM(0xA4D8) = nach; MM(0xA4E4) = (DWORD)zeile << 16 | zeile; MM(0xA504) = (DWORD)(breite - 1) << 16 | hoehe; MM(0xA508) = 0; MM(0xA50C) = 0;
    if (!warten(1)) MM(0xA500) = 0x06000024UL | 0xCCUL << 17;
}

/* ---- Texturen: quadratisch, 1555 (deckend oder Loch) oder 4444 (Alpha, leuchtend) ----------------------------------------------- */
#define NTEX 64
typedef struct { R3TEX *t; DWORD off, n; BYTE lg, art; } PLATZ;   /* art: 0 1555, 1 4444, 2 4444 leuchtend (Addieren) */
static PLATZ tx[NTEX]; static WORD ntx;            /* nach off sortiert */
static BYTE leucht;                                /* art 2 verlangt */
static int v_texladen(R3TEX *t)
{
    WORD i, k, s; DWORD n = 0, p; BYTE lg = t->lw > t->lh ? t->lw : t->lh, art = 0; PLATZ *q;
    if (lg > 9) return 0;
    if (leucht) art = 2; else { const DWORD *b = t->bild[0]; for (p = 0; p < (DWORD)t->w * t->h; p++) { BYTE a = (BYTE)(b[p] >> 24); if (a != 255 && a != 0) { art = 1; break; } } }
    for (s = 0; s <= lg; s++) n += 2UL << (2 * (lg - s)); n = (n + 7) & ~7UL;   /* immer mit allen Stufen: der Chip rechnet die Lage daraus */
    if (t->stufen == 1) n = 2UL << (2 * lg);
    if (ntx == NTEX || warten(0)) return 0;
    for (i = 0, p = texan; i < ntx && tx[i].off - p < n; i++) p = tx[i].off + tx[i].n;
    if (i == ntx && p + n > texend) return 0;
    for (k = ntx++; k > i; k--) { tx[k] = tx[k - 1]; tx[k].t->platz = k + 1; }
    q = &tx[i]; q->t = t; q->off = p; q->n = n; q->lg = lg; q->art = art; t->platz = i + 1;
    for (s = 0; s < t->stufen && s <= lg; s++) {
        WORD g = (WORD)(1 << (lg - s)), x, y, w = (WORD)(t->w >> s ? t->w >> s : 1), h = (WORD)(t->h >> s ? t->h >> s : 1); const DWORD *b = t->bild[s];
        for (y = 0; y < g; y++) for (x = 0; x < g; x++, p += 2) {
            DWORD c = b[(DWORD)(y * h / g) * w + x * w / g], a = c >> 24, r = c >> 16 & 255, gr = c >> 8 & 255, bb = c & 255;
            if (art == 2) { a = r > gr ? r : gr; if (bb > a) a = bb; if (a) { r = r * 255 / a; gr = gr * 255 / a; bb = bb * 255 / a; } }
            VW(p) = art ? (WORD)((a >> 4) << 12 | (r >> 4) << 8 | gr & 0xF0 | bb >> 4) : (WORD)((a > 127 ? 0x8000 : 0) | (r >> 3) << 10 | (gr >> 3) << 5 | bb >> 3);
        }
    }
    return 1;
}
static void v_texweg(R3TEX *t) { WORD i; if (!t->platz || t->platz > ntx) return; if (!tot) warten(0); for (i = (WORD)(t->platz - 1), ntx--; i < ntx; i++) { tx[i] = tx[i + 1]; tx[i].t->platz = i + 1; } t->platz = 0; }

/* ---- Dreieck: Werte in Festkomma, der Chip zeichnet von unten nach oben ------------------------------------------------------------- */
#define NA 9
typedef struct { FIX x, y; long a[NA]; } ECKE;     /* a: B, G, R, Alpha (S8.7), Z (16.8), U, V, W, Stufe */
#define HOCH(f) (((f) + 0xFFFF) >> 16)
static long begrenzt(__int64 w, long g) { return w > g ? g : w < -g ? -g : (long)w; }
static void dreieck(const ECKE *p, const ECKE *q, const ECKE *s, DWORD cmd, BYTE lg, DWORD tex)
{
    const ECKE *t; long dx[NA], dy[NA], st[NA], x02, m02, m01, m12, x01, x12, ys, yb, yc, n01, n12, k, ri; __int64 d; DWORD o; WORD i;
    if (q->y > p->y) { t = p; p = q; q = t; } if (s->y > q->y) { t = q; q = s; s = t; } if (q->y > p->y) { t = p; p = q; q = t; }   /* p unten, s oben */
    ys = HOCH(p->y) - 1; yb = HOCH(q->y); yc = HOCH(s->y); if (yc < 0) yc = 0; if (yb < yc) yb = yc; if (ys > hoehe - 1) ys = hoehe - 1; if (yb > ys + 1) yb = ys + 1;
    n01 = ys + 1 - yb; n12 = yb - yc; if (n01 + n12 <= 0) return;
    d = ((__int64)(q->x - p->x) * (s->y - p->y) - (__int64)(s->x - p->x) * (q->y - p->y)) >> 16; if (!d) return;
#define STEIG(a, b) (a->y - b->y > 0 ? begrenzt(((__int64)(b->x - a->x) << 20) / (a->y - b->y), 0x7FFFFFFFL) : 0)   /* je Zeile nach oben, 11.20 */
#define BEI(a, m, zl) ((long)((__int64)a->x * 16 + (((__int64)(m) * (a->y - ((zl) << 16))) >> 16)))
    m02 = STEIG(p, s); m01 = STEIG(p, q); m12 = STEIG(q, s); x02 = BEI(p, m02, ys); x01 = BEI(p, m01, ys); k = yb - 1; x12 = BEI(q, m12, k);
    ri = d < 0 ? 1 : -1;                           /* Mitte rechts der langen Kante: nach rechts zeichnen */
    for (i = 0; i < NA; i++) {
        long a0 = p->a[i], a1 = q->a[i], a2 = s->a[i]; __int64 gx, gy;
        gx = ((__int64)(a1 - a0) * (s->y - p->y) - (__int64)(a2 - a0) * (q->y - p->y)) / d; gy = ((__int64)(a2 - a0) * (q->x - p->x) - (__int64)(a1 - a0) * (s->x - p->x)) / d;
        st[i] = (long)(a0 + ((gx * ((x02 >> 4) - p->x) + gy * ((ys << 16) - p->y)) >> 16)); dy[i] = (long)(((gx * m02) >> 20) - gy); dx[i] = (long)(gx * ri);
    }
    for (i = 0; i < 4; i++) { st[i] = st[i] < 0 ? 0 : st[i] > 0x7FFF ? 0x7FFF : st[i]; dx[i] = begrenzt(dx[i], 0x7FFF); dy[i] = begrenzt(dy[i], 0x7FFF); }
    if (warten(15)) return;
    MM(0xB53C) = (DWORD)(WORD)dx[1] << 16 | (WORD)dx[0]; MM(0xB540) = (DWORD)(WORD)dx[3] << 16 | (WORD)dx[2]; MM(0xB544) = (DWORD)(WORD)dy[1] << 16 | (WORD)dy[0]; MM(0xB548) = (DWORD)(WORD)dy[3] << 16 | (WORD)dy[2];
    MM(0xB54C) = (DWORD)st[1] << 16 | (WORD)st[0]; MM(0xB550) = (DWORD)st[3] << 16 | (WORD)st[2]; MM(0xB554) = (DWORD)dx[4] << 7; MM(0xB558) = (DWORD)dy[4] << 7; MM(0xB55C) = st[4] < 0 ? 0 : (DWORD)st[4] << 7;
    if (lg != 0xFF) {
        o = per ? 0 : 11 - lg;                     /* U, V: 2^27 = ganze Textur; perspektivisch schon mit W malgenommen */
        if (warten(15)) return;
        MM(0xB4EC) = tex; MM(0xB4F0) = randf; MM(0xB504) = MM(0xB508) = Z(R3Z_FILTER0) & R3T_GLATT ? (0UL - (32768UL >> (lg - halbst))) & 0xFFFFFUL : 0; MM(0xB51C) = (DWORD)dx[6] << o; MM(0xB520) = (DWORD)dx[5] << o; MM(0xB528) = (DWORD)dy[6] << o; MM(0xB52C) = (DWORD)dy[5] << o;
        MM(0xB534) = (DWORD)st[6] << o; MM(0xB538) = (DWORD)st[5] << o; MM(0xB50C) = dx[7]; MM(0xB510) = dy[7]; MM(0xB514) = st[7]; MM(0xB518) = dx[8]; MM(0xB524) = dy[8]; MM(0xB530) = st[8] < 0 ? 0 : st[8];
    }
    if (warten(11)) return;
    MM(0xB4E4) = (DWORD)zeile << 16 | (lg != 0xFF ? 2UL << lg : zeile); MM(0xB560) = m12; MM(0xB564) = x12; MM(0xB568) = m01; MM(0xB56C) = x01; MM(0xB570) = m02; MM(0xB574) = x02;
    MM(0xB578) = ys; MM(0xB57C) = (ri > 0 ? 0x80000000UL : 0) | (DWORD)n01 << 16 | n12; MM(0xB500) = cmd;
}
static void basis(void) { MM(0xB4D4) = zpuf; MM(0xB4D8) = back; MM(0xB4DC) = breite - 1; MM(0xB4E0) = hoehe - 1; MM(0xB4E8) = zeile; MM(0xB4F4) = Z(R3Z_NEBELFARBE) & 0xFFFFFFUL; }
static void misch(const ECKE *a, const ECKE *b, FIX x, ECKE *e) { __int64 n = x - a->x, d = b->x - a->x; WORD i; e->x = x; e->y = a->y + (FIX)((__int64)(b->y - a->y) * n / d); for (i = 0; i < NA; i++) e->a[i] = a->a[i] + (long)((__int64)(b->a[i] - a->a[i]) * n / d); }
static WORD schneide(const ECKE *q, WORD n, ECKE *z, FIX x, int links)   /* Vieleck an der Senkrechten x abschneiden */
{
    WORD i, m = 0; for (i = 0; i < n; i++) { const ECKE *a = &q[i], *b = &q[i + 1 == n ? 0 : i + 1]; int ia = links ? a->x >= x : a->x <= x, ib = links ? b->x >= x : b->x <= x; if (ia) z[m++] = *a; if (ia != ib) misch(a, b, x, &z[m++]); } return m;
}
static float ab_(float f) { return f < 0 ? -f : f; }
static long ganz(float f) { long i = (long)f; return f < i ? i - 1 : i; }
static void mitte(const R3TL *a, const R3TL *b, R3TL *m)   /* Mitte der Kante im Bild, Textur perspektivisch richtig */
{
    WORD i; float w = (a->rhw + b->rhw) * 0.5f, k = 0.5f / w; m->x = (a->x + b->x) * 0.5f; m->y = (a->y + b->y) * 0.5f; m->z = (a->z + b->z) * 0.5f; m->rhw = w;
    m->u0 = (a->u0 * a->rhw + b->u0 * b->rhw) * k; m->v0 = (a->v0 * a->rhw + b->v0 * b->rhw) * k; m->farbe = m->glanz = 0;
    for (i = 0; i < 32; i += 8) { m->farbe |= (((a->farbe >> i & 255) + (b->farbe >> i & 255) + 1) >> 1) << i; m->glanz |= (((a->glanz >> i & 255) + (b->glanz >> i & 255) + 1) >> 1) << i; }
}
static void ein(const R3TL *v[3], WORD tief)       /* ein Dreieck aus dem Kern */
{
    static ECKE e[8], g[8]; WORD i, k, n = 3; BYTE lg = 0xFF; DWORD tex = 0, cmd = kopf; float wm, um = 0, vm = 0, gr = 0; static float lod[3];
    if (talpha == 2 && zu.tex[0]) {                /* dunkler Schein wuerde mit dem Alpha der Textur abdunkeln statt aufhellen: weglassen */
        DWORD c = v[0]->farbe; if ((c & 255) < 160 && (c >> 8 & 255) < 160 && (c >> 16 & 255) < 160) return;
    }
    if (zu.tex[0]) {
        PLATZ *p = &tx[zu.tex[0]->platz - 1]; lg = p->lg; tex = p->off; halbst = 0; gr = (float)(1 << lg); cmd |= (DWORD)lg << 8;
        wm = v[0]->rhw; for (i = 1; i < 3; i++) if (v[i]->rhw > wm) wm = v[i]->rhw; if (wm <= 0) return;
        um = v[0]->u0; vm = v[0]->v0; for (i = 1; i < 3; i++) { if (v[i]->u0 < um) um = v[i]->u0; if (v[i]->v0 < vm) vm = v[i]->v0; } if (klemm) um = vm = 0; else { um = (float)ganz(um); vm = (float)ganz(vm); }   /* ganze Wiederholungen abziehen */
        if (Z(R3Z_FILTER0) & (R3T_MIP | R3T_TRILIN)) {   /* Mip-Stufe je Ecke: Texel je Punkt */
            float x1 = v[1]->x - v[0]->x, y1 = v[1]->y - v[0]->y, x2 = v[2]->x - v[0]->x, y2 = v[2]->y - v[0]->y, d = x1 * y2 - x2 * y1, a[3], b[3], wx, wy, ux, uy, vx_, vy;
            if (d > -0.001f && d < 0.001f) return; d = 1 / d; for (i = 0; i < 3; i++) { a[i] = (v[i]->u0 - um) * v[i]->rhw; b[i] = (v[i]->v0 - vm) * v[i]->rhw; }
#define GX(p, q, r) (((q - p) * y2 - (r - p) * y1) * d)
#define GY(p, q, r) (((r - p) * x1 - (q - p) * x2) * d)
            wx = GX(v[0]->rhw, v[1]->rhw, v[2]->rhw); wy = GY(v[0]->rhw, v[1]->rhw, v[2]->rhw); ux = GX(a[0], a[1], a[2]); uy = GY(a[0], a[1], a[2]); vx_ = GX(b[0], b[1], b[2]); vy = GY(b[0], b[1], b[2]);
            for (i = 0; i < 3; i++) { float w = 1 / v[i]->rhw, u = v[i]->u0 - um, t = v[i]->v0 - vm, p1 = ab_(ux - u * wx), p2 = ab_(vx_ - t * wx), p3 = ab_(uy - u * wy), p4 = ab_(vy - t * wy), m; float l = 0; if (p2 > p1) p1 = p2; if (p4 > p3) p3 = p4; m = (p3 > p1 ? p3 : p1) * w * gr; while (m >= 2 && l < lg) { m *= 0.5f; l += 1; } if (m > 1 && l < lg) l += m - 1; lod[i] = l; }
            /* der Chip fuehrt die Stufe linear durch das Bild, richtig waere gekruemmt: Flaechen, die weit nach hinten reichen, teilen */
            for (i = 0, k = 0; i < 3; i++) { float q = ab_(lod[i] - lod[(i + 1) % 3]); if (q > 0.6f && (!k || q > gr)) { gr = q; k = i + 1; } }
            if (k && tief < 6) { R3TL m; const R3TL *a = v[k - 1], *b = v[k % 3], *c = v[(k + 1) % 3], *w1[3]; mitte(a, b, &m); w1[0] = a; w1[1] = &m; w1[2] = c; ein(w1, (WORD)(tief + 1)); w1[0] = &m; w1[1] = b; w1[2] = c; ein(w1, (WORD)(tief + 1)); return; }
            gr = (float)(1 << lg); halbst = (BYTE)((lod[0] + lod[1] + lod[2]) / 3 + 0.5f); if (halbst > lg) halbst = lg;
        }
    } else wm = 1;
    for (i = 0; i < 3; i++) {
        DWORD c = v[i]->farbe; ECKE *z = &e[i]; long f = (long)(v[i]->glanz >> 24), r[3]; float tz = v[i]->z;
        z->x = (FIX)((v[i]->x - 0.5f) * 65536); z->y = (FIX)((v[i]->y - 0.5f) * 65536);   /* Bildpunkte in ihrer Mitte treffen */
        r[0] = (long)(c & 255); r[1] = (long)(c >> 8 & 255); r[2] = (long)(c >> 16 & 255);
        if (mal2) for (k = 0; k < 3; k++) { r[k] *= 2; if (r[k] > 255) r[k] = 255; }   /* doppelt so hell kann der Chip nicht */
        if (nebl && !zu.tex[0]) for (k = 0; k < 3; k++) r[k] = (r[k] * f + (long)(Z(R3Z_NEBELFARBE) >> (8 * k) & 255) * (255 - f)) / 255;   /* ohne Textur kennt der Chip keinen Nebel */
        for (k = 0; k < 3; k++) z->a[k] = r[k] << 7;
        z->a[3] = nurz ? 0 : (nebl && zu.tex[0] ? f : talpha == 2 && !zu.tex[0] ? (r[0] > r[1] ? r[0] > r[2] ? r[0] : r[2] : r[1] > r[2] ? r[1] : r[2]) : (long)(c >> 24)) << 7;
        z->a[4] = (long)((tz < 0 ? 0 : tz > 1 ? 1 : tz) * 65535) << 8; z->a[5] = z->a[6] = z->a[7] = z->a[8] = 0;
        if (lg != 0xFF) {
            float u = (v[i]->u0 - um) * gr, t = (v[i]->v0 - vm) * gr, w = v[i]->rhw / wm;
            if (per) { z->a[5] = (long)(u * w * 524288); z->a[6] = (long)(t * w * 524288); z->a[7] = (long)(w * 67108864); }   /* W 2^26, U und V 2^(19 + lg): so teilen ViRGE und VX */
            else { z->a[5] = (long)(u * 65536); z->a[6] = (long)(t * 65536); }
            if (Z(R3Z_FILTER0) & (R3T_MIP | R3T_TRILIN)) z->a[8] = (long)(lod[i] * 134217728.0f);   /* S4.27 */
        }
    }
    for (i = 0, k = 0; i < 3; i++) if (e[i].x < FX(-1900) || e[i].x > FX(1900)) k = 1;
    if (k) { n = schneide(e, n, g, FX(-8), 1); n = schneide(g, n, e, (FIX)(breite + 8) << 16, 0); }   /* x hat nur 11 Bit vor dem Komma */
    for (i = 2; i < n; i++) { DWORD fl = 0; if (fen) { if (warten(15)) return; fl = aus_(); if (!warten(15)) basis(); } dreieck(&e[0], &e[i - 1], &e[i], cmd, lg, tex); if (fen) an_(fl); }
}
static void v_dreiecke(const R3TL *e, const WORD *ix, WORD n)
{
    const R3TL *v[3]; if (tot || still) return;
    for (; n; n--, ix += 3) { WORD i; v[0] = &e[ix[0]]; v[1] = &e[ix[1]]; v[2] = &e[ix[2]]; for (i = 0; i < 3; i++) if (!(v[i]->x > -8000 && v[i]->x < 8000 && v[i]->y > -8000 && v[i]->y < 8000)) break; if (i == 3) ein(v, 0); }
}
static int v_zustand(const R3ZUST *z)
{
    static const BYTE vg[8] = { 0, 4, 2, 6, 1, 5, 3, 7 }; DWORD op; BYTE l; R3TEX *t = z->tex[0];   /* Vergleich des Chips: Bit 0 groesser, 1 gleich, 2 kleiner */
    zu = *z; nurz = (BYTE)!Z(R3Z_FARBE_SCHREIBEN); if (nurz) { zu.tex[0] = t = 0; Z(R3Z_MISCHEN) = 1; Z(R3Z_QUELLE) = R3F_QALPHA; Z(R3Z_ZIEL) = R3F_1_QALPHA; }   /* Farbe abschalten: mit Alpha 0 mischen */
    op = Z(R3Z_OP0); talpha = 0; nebl = (BYTE)(Z(R3Z_NEBEL) != 0); per = lit = klemm = mal2 = 0;
    if (t && op != R3O_NIMM && op != R3O_MAL && op != R3O_MAL2 && op != R3O_PLUS) return 0;
    kopf = 0x80000000UL | 1UL << 2 | 2;   /* 3D, 16 Bit je Punkt, am Bild abschneiden */
    if (Z(R3Z_TIEFE) && Z(R3Z_TIEFE_VGL) != R3V_NIE) { kopf |= (DWORD)vg[Z(R3Z_TIEFE_VGL)] << 20; if (Z(R3Z_TIEFE_SCHREIBEN)) kopf |= 1UL << 23; } else kopf |= 3UL << 24;
    if (Z(R3Z_MISCHEN)) {
        DWORD q = Z(R3Z_QUELLE), s = Z(R3Z_ZIEL); int al = q == R3F_QALPHA && s == R3F_1_QALPHA;
        if (!al && !(q == R3F_EINS && (s == R3F_EINS || s == R3F_1_QFARBE))) return 0;
        talpha = (BYTE)(al ? 1 : 2);
    }
    l = (BYTE)(talpha == 2);
    if (t) {
        if (t->platz && (tx[t->platz - 1].art == 2) != l) { v_texweg(t); leucht = l; if (!v_texladen(t)) { leucht = 0; return 0; } leucht = 0; }
        per = 1; lit = (BYTE)(op != R3O_NIMM); mal2 = (BYTE)(op == R3O_MAL2); klemm = (BYTE)(Z(R3Z_RAND0) == R3R_KLEMMEN);
        if (klemm) { DWORD c = t->bild[0][0]; randf = tx[t->platz - 1].art ? (c >> 28) << 12 | (c >> 20 & 15) << 8 | (c >> 12 & 15) << 4 | (c >> 4 & 15) : (c >> 31) << 15 | (c >> 19 & 31) << 10 | (c >> 11 & 31) << 5 | (c >> 3 & 31); }   /* ausserhalb: Farbe der Ecke */
        kopf |= (lit ? 5UL : 6UL) << 27 | (klemm ? 0 : 1UL << 26) | (op == R3O_PLUS ? 0UL : 1UL) << 15 | (tx[t->platz - 1].art ? 1UL : 2UL) << 5;
        op = Z(R3Z_FILTER0); kopf |= (t->stufen > 1 && (op & R3T_TRILIN) ? op & R3T_GLATT ? 3UL : 1UL : t->stufen > 1 && (op & R3T_MIP) ? op & R3T_GLATT ? 2UL : 0UL : op & R3T_GLATT ? 6UL : 4UL) << 12;
        if (nebl) kopf |= 1UL << 17;
        if (talpha) kopf |= (tx[t->platz - 1].art || t->loch || nebl ? 2UL : 3UL) << 18;   /* Alpha der Textur, sonst das der Ecke (geht mit Nebel nicht) */
    } else if (talpha) kopf |= 3UL << 18;
    if (!fen && !warten(8)) basis();
    return 1;
}

/* ---- Oeffnen, Selbsttest, Zeigen -------------------------------------------------------------------------------------------------------- */
static void neu_(void)
{
    DWORD fl; int w; WORD i; if (tot) return;
    fl = aus_(); an(); w = warten(8); if (!w) basis(); an_(fl); if (w) return;
    for (i = 0; i < ntx; i++) tx[i].t->platz = 0; ntx = 0;
    if (fen) VW(texend) = 0x5A3C;                  /* Merkzeichen: nach DOS-Programm oder Vollbild ist der Block leer */
}
static WORD p15(DWORD c) { return (WORD)((c >> 19 & 31) << 10 | (c >> 11 & 31) << 5 | (c >> 3 & 31)); }
static void v_clear(WORD was, DWORD farbe, DWORD tiefe, BYTE st)
{
    (void)st;
    if (fen) { HDC d = GetDC(bl->fenster); still = (BYTE)!d; if (d) ReleaseDC(bl->fenster, d); if (still) return; }   /* gehoert der Schirm gerade RD2? */
    if (was & R3C_FARBE) fuell(back, p15(farbe)); if (was & R3C_TIEFE) fuell(zpuf, tiefe >> 16);
}
static int nah15(WORD a, WORD b) { WORD i; for (i = 0; i < 15; i += 5) { int d = (int)(a >> i & 31) - (int)(b >> i & 31); if (d > 1 || d < -1) return 0; } return 1; }
static int selbsttest(void)
{
    static R3ZUST z; static R3TL v[3]; static const WORD ix[3] = { 0, 1, 2 }; static const float xy[3][2] = { { 8, 8 }, { 40, 8 }, { 8, 40 } }; static DWORD probe[64]; static R3TEX t; WORD i; int ok;
#define P15(x, y) (VW(back + (DWORD)(y) * zeile + (x) * 2) & 0x7FFF)
    for (i = 0; i < R3Z_ANZ; i++) z.w[i] = 0; z.tex[0] = z.tex[1] = 0; z.w[R3Z_TIEFE] = z.w[R3Z_TIEFE_SCHREIBEN] = z.w[R3Z_VERLAUF] = z.w[R3Z_FARBE_SCHREIBEN] = 1; z.w[R3Z_TIEFE_VGL] = R3V_KLEINERGL;
    for (i = 0; i < 3; i++) { v[i].x = xy[i][0]; v[i].y = xy[i][1]; v[i].z = 0.2f; v[i].rhw = 1; v[i].farbe = 0xFF20F840UL; v[i].glanz = 0xFF000000UL; v[i].u0 = (xy[i][0] - 8) / 32; v[i].v0 = (xy[i][1] - 8) / 32; }
    v_clear(R3C_FARBE | R3C_TIEFE, 0, 0xFFFFFFFFUL, 0); if (!v_zustand(&z)) return 0; v_dreiecke(v, ix, 1);
    for (i = 0; i < 3; i++) { v[i].z = 0.4f; v[i].farbe = 0xFFF80000UL; } v_dreiecke(v, ix, 1);   /* weiter hinten: darf nichts aendern */
    ok = !warten(0) && nah15(P15(12, 12), p15(0x20F840UL)) && nah15(P15(8, 8), p15(0x20F840UL)) && nah15(P15(7, 12), 0) && nah15(P15(30, 30), 0) && VW(zpuf + 12UL * zeile + 24) / 256 == 51 && VW(zpuf + 30UL * zeile + 60) == 0xFFFF;
    for (i = 0; i < 64; i++) probe[i] = i & 4 ? 0xFF0000F8UL : 0xFFF8F800UL; for (i = 0; i < sizeof t; i++) ((BYTE *)&t)[i] = 0; t.w = t.h = 8; t.lw = t.lh = 3; t.stufen = 1; t.bild[0] = probe;
    for (i = 0; i < 3; i++) { v[i].z = 0.1f; v[i].farbe = 0xFFFFFFFFUL; } z.tex[0] = &t; z.w[R3Z_OP0] = R3O_NIMM; z.w[R3Z_FILTER0] = R3T_PUNKT; z.w[R3Z_TIEFE_SCHREIBEN] = 0;
    if (!v_texladen(&t) || !v_zustand(&z)) return 0; v_dreiecke(v, ix, 1);
    ok = ok && !warten(0) && nah15(P15(12, 12), p15(0xF8F800UL)) && nah15(P15(28, 10), p15(0x0000F8UL)) && VW(zpuf + 12UL * zeile + 24) / 256 == 51;
    v_texweg(&t); return ok;
}
static void v_close(void)
{
    if (selm && fen) warten(0);                    /* die uebrigen Einstellungen gehoeren dem Schreibtisch */
    else if (selm) { warten(0); cw(0x53, a53); cw((BYTE)(vx ? 0x63 : 0x66), a66); }
    selweg(&selm); selweg(&selv); if (blk) { BmpFree(blk); blk = 0; } fen = still = 0; ntx = 0;
}
static int fenster(R3BILD *b)                      /* Block in der Ablage holen; 0 = kein 15-Bit-Schreibtisch ueber den Kartentreiber oder kein Platz */
{
    ABLAGE a; WORD k, t, gr = 0; HDC d = GetDC(b->fenster);
    if (d) { if (GetCaps(d, CAPS_FARBEN) > 256) gr = GetCaps(d, CAPS_W); ReleaseDC(b->fenster, d); }
    if (!gr || b->w > gr) return 0;
    for (k = 0; k < 4 && !blk; k++) { t = (WORD)((262144UL >> k) / (gr * 2UL)) + 2; if ((DWORD)b->h * 2 + t < 4000) blk = BmpCreate(b->w, (WORD)(b->h * 2 + t), BMP_ROH | BMP_NURVR); }
    if (!blk) return 0;
    bx = by = 0; if (!VollAblage(blk, 0, 0, &a) || a.bpp != 16 || a.gruen != 5) { BmpFree(blk); blk = 0; return 0; }
    zeile = a.zeile; back = a.adr; zpuf = back + (DWORD)a.zeile * b->h; texan = zpuf + (DWORD)a.zeile * b->h; texend = back + (DWORD)a.zeile * (a.zeilen - 1); fen = 1; still = 0; return 1;
}
static int v_open(R3BILD *b)
{
    DWORD phys; SCREENINFO si; bl = b; tot = 0; selm = selv = 0; ntx = 0;
    if (b->art & R3_VOLL) {
        if (!ScreenModeVesa(b->w, b->h, 15, &si)) return 0;
        b->w = si.w; b->h = si.h; b->bpp = 15; zeile = si.zeilenbytes; back = ((DWORD)zeile * b->h + 7) & ~7UL; zpuf = back * 2; texan = back * 3; texend = vram; phys = lfbadr(b->w, b->h, 15);
    } else { b->w = (WORD)((b->w + 3) & ~3); if (!fenster(b)) return 0; b->bpp = 15; phys = lfbadr(640, 480, 15); }
    breite = b->w; hoehe = b->h;
    if (!phys || (zeile & 7) || zeile > 0xFF8 || texan + 65536UL > texend) return 0;   /* zu wenig Bildspeicher */
    cw(0x38, 0x48); cw(0x39, 0xA5); a53 = cr(0x53); a66 = cr((BYTE)(vx ? 0x63 : 0x66)); an();
    if (!(selm = selneu(phys + 0x1000000UL, 0x10000UL)) || !(selv = selneu(phys, vram))) return 0;
    neu_(); if (tot || !selbsttest()) return 0;
    if (!fen) fuell(0, 0); return 1;
}
static void v_flip(WORD w)
{
    HDC d, s; POINT p; (void)w;
    if (!fen) { kopiere(back, 0); warten(0); return; }
    if (still || warten(0)) return;
    p.x = p.y = 0; ClientToScreen(bl->fenster, &p);
    if (p.x != bx || p.y != by) { if (!VollAblage(blk, p.x, p.y, 0)) return; bx = p.x; by = p.y; }   /* Fenster verschoben */
    if (!(d = GetDC(bl->fenster))) return;
    if ((s = BmpDC(blk)) != 0) { BitBlt(d, 0, 0, breite, hoehe, s, 0, 0, ROP_COPY); DCFree(s); }   /* RDGDI schneidet an verdeckten Teilen ab, der Chip kopiert */
    ReleaseDC(bl->fenster, d);
}
static int v_lesen(WORD x, WORD y, WORD w, WORD h, DWORD *z)
{
    WORD i; if (warten(0) || x + w > breite || y + h > hoehe) return 0;
    for (; h; h--, y++) for (i = 0; i < w; i++) { DWORD c = P15(x + i, y); *z++ = 0xFF000000UL | (c >> 10 & 31) * 255 / 31 << 16 | (c >> 5 & 31) * 255 / 31 << 8 | (c & 31) * 255 / 31; }
    return 1;
}
static int v_tot(void) { if (fen && !still && !tot && VW(texend) != 0x5A3C) return 2; return tot; }   /* 2: Texturen weg, bitte neu laden */
static int v_neu(void) { if (!fen) { ScreenRestore(); } neu_(); return !tot; }
static const R3TREIBER tr = { sizeof tr, R3FASSUNG, "S3 ViRGE", R3K_TEXTUR | R3K_GLATT | R3K_MIP | R3K_TRILIN | R3K_MISCHEN | R3K_NEBEL | R3K_FENSTER, 512, 512, 1, 1, 10, 0,
    v_da, v_open, v_close, v_clear, v_zustand, v_texladen, v_texweg, v_dreiecke, v_flip, v_lesen, v_tot, v_neu, { 0 } };
int RdMod32Init(void) { return 0; }
const R3TREIBER *R3Treiber(void) { return &tr; }
/* PCI-Kennungen fuer TREIBER.LST (tools/mktlst.py liest sie aus der Datei, HWKENN in sdk/RD2DRV.H, 24.12.2026) */
const struct { char sig[4]; unsigned short version, groesse; unsigned char n, frei; struct { unsigned char bus, stand; unsigned short w[5]; } id[2]; } r3_kenn = { { 'R', 'D', 'K', 'N' }, 0x0100, 10, 2, 0, {
    { 1, 2, { 0x5333, 0x5631, 0xFFFF, 0xFFFF, 0xFFFF } },
    { 1, 2, { 0x5333, 0x883D, 0xFFFF, 0xFFFF, 0xFFFF } } } };
