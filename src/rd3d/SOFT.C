/* SOFT.C - Software-Treiber fuer RD3D (SOFT3D.3DT), docs/RD3D.md, 23.12.2026. Rechnet jede Funktion und liefert das Vergleichsbild fuer
 * die Karten: richtig vor schnell. Bild 32 Bit ARGB, Tiefe 24 Bit und Stencil 8 Bit in einem DWORD; gezeigt wird in der Farbtiefe des
 * Schirms, bei 8 Bit und im Fenster mit der Systempalette und Streuraster.
 * Bildpunkte zaehlen, wenn ihre Mitte im Dreieck liegt (links und oben einschliesslich): gemeinsame Kanten ohne Luecken und ohne Doppelte.
 * Textur und Nebel perspektivisch richtig alle 8 Punkte, dazwischen linear.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD3DDRV.H"
#define TEIL 8                                    /* Punkte zwischen zwei Divisionen */

static R3BILD *bl; static WORD W, H; static DWORD *farb, *zs; static RDBUF buf; static BYTE hatbuf, map16[4096]; static WORD zeile, dbpp;
static R3ZUST zu; static DWORD *z_ = zu.w;
static float nnah, nfern, ndicht;

static float r3bits(DWORD d) { return *(float *)&d; }
static int ifl(float f) { int i = (int)f; return f < (float)i ? i - 1 : i; }
#define MUL(x, y) (int)((((DWORD)(x) * (DWORD)(y) + 128) * 257) >> 16)   /* x * y / 255 gerundet */
#define ENG(v) ((v) < 0 ? 0 : (v) > 255 ? 255 : (v))

/* ---- Textur ------------------------------------------------------------------------------------------------------------- */
static int rand_(int i, int n, DWORD art)          /* Texelnummer in die Textur holen; n Zweierpotenz */
{
    if (art == R3R_WIEDER) return i & (n - 1);
    if (art == R3R_SPIEGEL) { i &= 2 * n - 1; return i < n ? i : 2 * n - 1 - i; }
    return i < 0 ? 0 : i >= n ? n - 1 : i;
}
#define MISCH2(p, q, f) ((((p) * (256 - (f)) + (q) * (f)) >> 8) & 0xFF00FFUL)   /* zwei Farben auf einmal: 00RR00BB oder 00AA00GG */
/* Texel bei u, v (1/65536 der ganzen Textur), Stufe s; Breite und Hoehe sind Zweierpotenzen: schieben statt malnehmen */
static DWORD holen(const R3TEX *t, int s, long u, long v, int glatt, DWORD art)
{
    int lw = t->lw > s ? t->lw - s : 0, lh = t->lh > s ? t->lh - s : 0, x, y, x1, y1; const DWORD *b = t->bild[s]; DWORD a, c, d, e, fu, fv, r, g; long tu, tv;
    if (!glatt) { x = (int)(u >> (16 - lw)); y = (int)(v >> (16 - lh)); if (art == R3R_WIEDER) return b[((y & ((1 << lh) - 1)) << lw) + (x & ((1 << lw) - 1))]; return b[(rand_(y, 1 << lh, art) << lw) + rand_(x, 1 << lw, art)]; }
    tu = (lw > 8 ? u << (lw - 8) : u >> (8 - lw)) - 128; tv = (lh > 8 ? v << (lh - 8) : v >> (8 - lh)) - 128;   /* 24.8, Texelmitte */
    x = (int)(tu >> 8); y = (int)(tv >> 8); fu = tu & 255; fv = tv & 255;
    if (art == R3R_WIEDER) { int mx = (1 << lw) - 1, my = (1 << lh) - 1; x1 = (x + 1) & mx; x &= mx; y1 = ((y + 1) & my) << lw; y = (y & my) << lw; }
    else { x1 = rand_(x + 1, 1 << lw, art); y1 = rand_(y + 1, 1 << lh, art) << lw; x = rand_(x, 1 << lw, art); y = rand_(y, 1 << lh, art) << lw; }
    a = b[y + x]; c = b[y + x1]; d = b[y1 + x]; e = b[y1 + x1];
    if (a == c && a == d && a == e) return a;      /* einfarbige Stellen */
    r = MISCH2(MISCH2(a & 0xFF00FFUL, c & 0xFF00FFUL, fu), MISCH2(d & 0xFF00FFUL, e & 0xFF00FFUL, fu), fv);
    a >>= 8; c >>= 8; d >>= 8; e >>= 8;
    g = MISCH2(MISCH2(a & 0xFF00FFUL, c & 0xFF00FFUL, fu), MISCH2(d & 0xFF00FFUL, e & 0xFF00FFUL, fu), fv);
    return g << 8 | r;
}
typedef struct { const R3TEX *t; DWORD filter, rand, op, aop; int s0; DWORD fs; long u, v, du, dv; } STUFE;   /* s0, fs: Mip-Stufe und Anteil der naechsten */
static DWORD texel(const STUFE *s)
{
    DWORD a = holen(s->t, s->s0, s->u, s->v, (int)(s->filter & R3T_GLATT), s->rand), b, r, g;
    if (!s->fs) return a;
    b = holen(s->t, s->s0 + 1, s->u, s->v, (int)(s->filter & R3T_GLATT), s->rand);
    r = MISCH2(a & 0xFF00FFUL, b & 0xFF00FFUL, s->fs); g = MISCH2((a >> 8) & 0xFF00FFUL, (b >> 8) & 0xFF00FFUL, s->fs);
    return g << 8 | r;
}
/* Texturstufe: c = Farbe bisher (A, R, G, B), t = Texel */
static void stufe(const STUFE *s, int *c, DWORD t)
{
    int i, ta = (int)(t >> 24), v;
    if (s->op == R3O_MAL && s->aop == R3O_MAL) {   /* der haeufigste Fall */
        c[1] = MUL(t >> 16 & 255, c[1]); c[2] = MUL(t >> 8 & 255, c[2]); c[3] = MUL(t & 255, c[3]); if (ta != 255) c[0] = MUL(c[0], ta); return;
    }
    if (s->op == R3O_MAL2 && !s->aop) { v = MUL(t >> 16 & 255, c[1]) * 2; c[1] = v > 255 ? 255 : v; v = MUL(t >> 8 & 255, c[2]) * 2; c[2] = v > 255 ? 255 : v; v = MUL(t & 255, c[3]) * 2; c[3] = v > 255 ? 255 : v; return; }
    if (s->op == R3O_DOT3) {
        v = (c[1] - 128) * ((int)(t >> 16 & 255) - 128) + (c[2] - 128) * ((int)(t >> 8 & 255) - 128) + (c[3] - 128) * ((int)(t & 255) - 128);
        v = v * 4 / 255; c[1] = c[2] = c[3] = ENG(v);
    } else for (i = 1; i < 4; i++) {
        int x = (int)(t >> (24 - 8 * i) & 255), y = c[i];
        switch (s->op) {
        case R3O_NIMM: v = x; break;
        case R3O_MAL: v = MUL(x, y); break;
        case R3O_MAL2: v = MUL(x, y) * 2; break;
        case R3O_MAL4: v = MUL(x, y) * 4; break;
        case R3O_PLUS: v = x + y; break;
        case R3O_PLUSV: v = x + y - 128; break;
        case R3O_MINUS: v = x - y; break;
        case R3O_MISCH: v = MUL(x, ta) + MUL(y, 255 - ta); break;
        default: v = y;
        }
        c[i] = ENG(v);
    }
    switch (s->aop) {
    case R3O_NIMM: c[0] = ta; break;
    case R3O_MAL: c[0] = MUL(c[0], ta); break;
    case R3O_PLUS: v = c[0] + ta; c[0] = ENG(v); break;
    }
}

/* ---- Vergleichen, Mischen, Stencil --------------------------------------------------------------------------------------- */
static int vgl(DWORD art, DWORD neu, DWORD alt)
{
    switch (art) {
    case R3V_NIE: return 0; case R3V_KLEINER: return neu < alt; case R3V_GLEICH: return neu == alt; case R3V_KLEINERGL: return neu <= alt;
    case R3V_GROESSER: return neu > alt; case R3V_UNGLEICH: return neu != alt; case R3V_GROESSERGL: return neu >= alt;
    }
    return 1;
}
static int faktor(DWORD f, int i, const int *q, const int *z)   /* i: 0 A, 1 R, 2 G, 3 B */
{
    switch (f) {
    case R3F_NULL: return 0; case R3F_EINS: return 255;
    case R3F_QFARBE: return q[i]; case R3F_1_QFARBE: return 255 - q[i];
    case R3F_QALPHA: return q[0]; case R3F_1_QALPHA: return 255 - q[0];
    case R3F_ZALPHA: return z[0]; case R3F_1_ZALPHA: return 255 - z[0];
    case R3F_ZFARBE: return z[i]; case R3F_1_ZFARBE: return 255 - z[i];
    case R3F_QALPHASAT: return !i ? 255 : q[0] < 255 - z[0] ? q[0] : 255 - z[0];
    }
    return 255;
}
static DWORD stenc(DWORD op, DWORD s)
{
    DWORD n = s;
    switch (op) {
    case R3S_NULL: n = 0; break; case R3S_WERT: n = z_[R3Z_ST_WERT]; break;
    case R3S_PLUS: if (n < 255) n++; break; case R3S_MINUS: if (n) n--; break;
    case R3S_UMKEHR: n = ~n; break; case R3S_PLUSU: n++; break; case R3S_MINUSU: n--; break;
    }
    return (s & ~z_[R3Z_ST_SCHREIBMASKE] | n & z_[R3Z_ST_SCHREIBMASKE]) & 255;
}
/* Nebelfaktor (255 klar .. 0 Nebel) in Entfernung w */
static int nebel(float w)
{
    float f;
    switch (z_[R3Z_NEBEL]) {
    case R3N_LINEAR: f = nfern > nnah ? (nfern - w) / (nfern - nnah) : 1; break;
    case R3N_EXP: case R3N_EXP2: {                 /* exp(-x) = 1 / (1 + x/16)^16 genaehert reicht nicht: Reihe ueber Halbieren */
        float x = ndicht * w, e; int k = 0;
        if (z_[R3Z_NEBEL] == R3N_EXP2) x *= x;
        if (x > 12) return 0;
        while (x > 0.25f) { x *= 0.5f; k++; }
        e = 1 - x + x * x * 0.5f - x * x * x * (1.0f / 6); while (k--) e *= e;
        f = e; break; }
    default: return 255;
    }
    return f <= 0 ? 0 : f >= 1 ? 255 : (int)(f * 255 + 0.5f);
}

/* ---- Dreieck -------------------------------------------------------------------------------------------------------------- */
typedef struct { float a, dx, dy; } EBENE;         /* a: Wert bei (0, 0) */
static float ix, iy, jx, jy, xo, yo;               /* Kanten durch Flaeche; Bezugsecke */
static void ebene(EBENE *e, float a, float b, float c)
{
    float p = b - a, q = c - a;
    e->dx = p * jy - q * iy; e->dy = q * ix - p * jx; e->a = a - e->dx * xo - e->dy * yo;
}
#define WERT(e, x, y) ((e).a + (e).dx * (x) + (e).dy * (y))
static long kante(long x0, long y0, long x1, long y1, long y)   /* 24.8; x bei y; Ecke mit kleinerem y zuerst, damit beide Dreiecke gleich rechnen */
{
    return x0 + (long)((__int64)(x1 - x0) * (y - y0) / (y1 - y0));
}
static void dreieck(const R3TL *a, const R3TL *b, const R3TL *c)
{
    const R3TL *e[3], *t; long X[3], Y[3], y, y1; float fl, x0f; int i, k, nst = 0; STUFE st[2];
    EBENE ez, ew, eu[2], ev[2], ec[4], eg[4];
    DWORD vz = z_[R3Z_TIEFE] ? z_[R3Z_TIEFE_VGL] : R3V_IMMER; int zschr = z_[R3Z_TIEFE] && z_[R3Z_TIEFE_SCHREIBEN], sten = z_[R3Z_STENCIL] != 0;
    int mode = !z_[R3Z_MISCHEN] ? 0 : z_[R3Z_QUELLE] == R3F_QALPHA && z_[R3Z_ZIEL] == R3F_1_QALPHA ? 1 : 2;
    int gla = z_[R3Z_GLANZ] != 0, neb = (int)z_[R3Z_NEBEL], nr = (int)(z_[R3Z_NEBELFARBE] >> 16 & 255), ng = (int)(z_[R3Z_NEBELFARBE] >> 8 & 255), nb = (int)(z_[R3Z_NEBELFARBE] & 255);
    fl = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    if (fl > -0.0005f && fl < 0.0005f) return;
    fl = 1 / fl; ix = (b->x - a->x) * fl; iy = (b->y - a->y) * fl; jx = (c->x - a->x) * fl; jy = (c->y - a->y) * fl; xo = a->x; yo = a->y;
    ebene(&ez, a->z, b->z, c->z); ebene(&ew, a->rhw, b->rhw, c->rhw);
    if (z_[R3Z_VERLAUF]) for (i = 0; i < 4; i++) { k = 24 - 8 * i; ebene(&ec[i], (float)(a->farbe >> k & 255), (float)(b->farbe >> k & 255), (float)(c->farbe >> k & 255)); }
    else for (i = 0; i < 4; i++) { k = 24 - 8 * i; ec[i].a = (float)(a->farbe >> k & 255); ec[i].dx = ec[i].dy = 0; }
    if (gla || neb == R3N_ECKE) for (i = 0; i < 4; i++) { k = 24 - 8 * i; ebene(&eg[i], (float)(a->glanz >> k & 255), (float)(b->glanz >> k & 255), (float)(c->glanz >> k & 255)); }
    for (i = 0; i < 2; i++) if (zu.tex[i]) {
        STUFE *s = &st[nst]; WORD d = (WORD)(i * (R3Z_OP1 - R3Z_OP0));
        s->t = zu.tex[i]; s->op = z_[R3Z_OP0 + d]; s->aop = z_[R3Z_AOP0 + d]; s->filter = z_[R3Z_FILTER0 + d]; s->rand = z_[R3Z_RAND0 + d]; s->s0 = 0; s->fs = 0;
        if (i) { ebene(&eu[nst], a->u1 * a->rhw, b->u1 * b->rhw, c->u1 * c->rhw); ebene(&ev[nst], a->v1 * a->rhw, b->v1 * b->rhw, c->v1 * c->rhw); }
        else { ebene(&eu[nst], a->u0 * a->rhw, b->u0 * b->rhw, c->u0 * c->rhw); ebene(&ev[nst], a->v0 * a->rhw, b->v0 * b->rhw, c->v0 * c->rhw); }
        nst++;
    }
    e[0] = a; e[1] = b; e[2] = c;
    if (e[1]->y < e[0]->y) { t = e[0]; e[0] = e[1]; e[1] = t; }
    if (e[2]->y < e[1]->y) { t = e[1]; e[1] = e[2]; e[2] = t; }
    if (e[1]->y < e[0]->y) { t = e[0]; e[0] = e[1]; e[1] = t; }
    for (i = 0; i < 3; i++) { X[i] = (long)ifl(e[i]->x * 256 + 0.5f); Y[i] = (long)ifl(e[i]->y * 256 + 0.5f); }
    y = (Y[0] + 127) >> 8; if (y < 0) y = 0;       /* erste Zeile mit Mitte >= Y[0] */
    y1 = (Y[2] + 127) >> 8; if (y1 > H) y1 = H;
    for (; y < y1; y++) {
        long yc = (y << 8) + 128, xl, xr, x, xe; DWORD *pf, *pz; float yf = (float)y + 0.5f, w0;
        if (Y[2] == Y[0]) return;
        xl = kante(X[0], Y[0], X[2], Y[2], yc);
        if (yc < Y[1]) xr = kante(X[0], Y[0], X[1], Y[1], yc); else { if (Y[2] == Y[1]) continue; xr = kante(X[1], Y[1], X[2], Y[2], yc); }
        if (xl > xr) { x = xl; xl = xr; xr = x; }
        x = (xl + 127) >> 8; xe = (xr + 127) >> 8; if (x < 0) x = 0; if (xe > W) xe = W;
        if (x >= xe) continue;
        pf = farb + y * W + x; pz = zs + y * W + x; x0f = (float)x + 0.5f;
        w0 = WERT(ew, x0f, yf); w0 = w0 > 1e-9f ? 1 / w0 : 1e9f;
        while (x < xe) {                           /* Stueck aus hoechstens TEIL Punkten */
            int n = xe - x > TEIL ? TEIL : (int)(xe - x), ci[4], cd[4], gi[4], gd[4], nf = 0, nfd = 0; long zi, zd; float x1f = x0f + n, w1, zf;
            w1 = WERT(ew, x1f, yf); w1 = w1 > 1e-9f ? 1 / w1 : 1e9f;
            zf = WERT(ez, x0f, yf); zf = zf < 0 ? 0 : zf > 1 ? 1 : zf; zi = (long)(zf * 16777215.0f);
            zf = WERT(ez, x1f, yf); zf = zf < 0 ? 0 : zf > 1 ? 1 : zf; zd = ((long)(zf * 16777215.0f) - zi) / n;
            for (i = 0; i < 4; i++) {
                float p = WERT(ec[i], x0f, yf), q = WERT(ec[i], x1f, yf); p = ENG(p); q = ENG(q); ci[i] = (int)(p * 65536) + 0x7FFF; cd[i] = ((int)(q * 65536) + 0x7FFF - ci[i]) / n;
                if (gla || neb == R3N_ECKE) { p = WERT(eg[i], x0f, yf); q = WERT(eg[i], x1f, yf); p = ENG(p); q = ENG(q); gi[i] = (int)(p * 65536) + 0x7FFF; gd[i] = ((int)(q * 65536) + 0x7FFF - gi[i]) / n; }
            }
            if (neb > R3N_ECKE) { nf = nebel(w0) << 16; nfd = ((nebel(w1) << 16) - nf) / n; nf += 0x7FFF; }
            for (k = 0; k < nst; k++) {
                STUFE *s = &st[k]; float u = WERT(eu[k], x0f, yf) * w0, v = WERT(ev[k], x0f, yf) * w0, uu = WERT(eu[k], x1f, yf) * w1, vv = WERT(ev[k], x1f, yf) * w1; int r;
                if (s->rand != R3R_KLEMMEN) { r = ifl(u * 0.5f) * 2; u -= r; uu -= r; r = ifl(v * 0.5f) * 2; v -= r; vv -= r; }
#define GR(f) f = f > 8000 ? 8000 : f < -8000 ? -8000 : f
                GR(u); GR(v); GR(uu); GR(vv);
                s->u = (long)ifl(u * 65536); s->v = (long)ifl(v * 65536); s->du = ((long)ifl(uu * 65536) - s->u) / n; s->dv = ((long)ifl(vv * 65536) - s->v) / n;
                s->s0 = 0; s->fs = 0;
                if ((s->filter & (R3T_MIP | R3T_TRILIN)) && s->t->stufen > 1) {   /* Texel je Punkt, groesste der beiden Richtungen */
                    float ax = (eu[k].dx - u * ew.dx) * w0, ay = (eu[k].dy - u * ew.dy) * w0, bx = (ev[k].dx - v * ew.dx) * w0, by = (ev[k].dy - v * ew.dy) * w0, m, m2; int g = 0;
                    /* u ist um r verschoben: die Ableitung braucht den echten Wert */
                    ax = WERT(eu[k], x0f, yf) * w0; bx = WERT(ev[k], x0f, yf) * w0;
                    ay = (eu[k].dy - ax * ew.dy) * w0 * s->t->w; ax = (eu[k].dx - ax * ew.dx) * w0 * s->t->w; by = (ev[k].dy - bx * ew.dy) * w0 * s->t->h; bx = (ev[k].dx - bx * ew.dx) * w0 * s->t->h;
                    m = ax * ax + bx * bx; m2 = ay * ay + by * by; if (m2 > m) m = m2;   /* Quadrat: je Stufe Faktor 4 */
                    while (m >= 4 && g < s->t->stufen - 1) { m *= 0.25f; g++; }
                    s->s0 = g;
                    if (g < s->t->stufen - 1 && m > 1) {   /* Anteil: log2 von 1..2 genaehert */
                        float q = m > 2 ? 0.5f + (m - 2) * 0.25f : (m - 1) * 0.5f; int f = (int)(q * 256);
                        if (s->filter & R3T_TRILIN) s->fs = (DWORD)(f > 255 ? 255 : f); else if (f >= 128) s->s0++;
                    }
                }
            }
            for (i = 0; i < n; i++, pf++, pz++) {
                DWORD zz = (DWORD)zi, sv = *pz & 255; int zok, f[4], g; zi += zd;
                zok = vz == R3V_KLEINERGL ? zz <= *pz >> 8 : vz == R3V_IMMER ? 1 : vgl(vz, zz, *pz >> 8);
                if (!zok && !sten) goto weiter;
                f[0] = ci[0] >> 16; f[1] = ci[1] >> 16; f[2] = ci[2] >> 16; f[3] = ci[3] >> 16;
                for (k = 0; k < nst; k++) {
                    DWORD tx = texel(&st[k]);
                    if (st[k].t->hatschl && !(tx >> 31)) goto weiter;   /* Farbschluessel: Texel zaehlt nicht */
                    stufe(&st[k], f, tx);
                }
                if (z_[R3Z_ATEST] && !vgl(z_[R3Z_ATEST_VGL], (DWORD)f[0], z_[R3Z_ATEST_WERT])) goto weiter;
                if (sten) {
                    DWORD m = z_[R3Z_ST_MASKE]; int sok = vgl(z_[R3Z_ST_VGL], z_[R3Z_ST_WERT] & m, sv & m);
                    sv = stenc(z_[!sok ? R3Z_ST_FEHL : !zok ? R3Z_ST_ZFEHL : R3Z_ST_GUT], sv); *pz = *pz & ~255UL | sv;
                    if (!sok || !zok) goto weiter;
                }
                if (zschr) *pz = zz << 8 | sv;
                if (!z_[R3Z_FARBE_SCHREIBEN]) goto weiter;
                if (gla) for (g = 1; g < 4; g++) { f[g] += gi[g] >> 16; if (f[g] > 255) f[g] = 255; }
                if (neb) { int q = neb == R3N_ECKE ? gi[0] >> 16 : nf >> 16; f[1] = MUL(f[1], q) + MUL(nr, 255 - q); f[2] = MUL(f[2], q) + MUL(ng, 255 - q); f[3] = MUL(f[3], q) + MUL(nb, 255 - q); }
                if (mode == 1) {                   /* nach Alpha */
                    DWORD o = *pf; int q = f[0], w = 255 - q, v; if (!q) goto weiter;
                    if (q != 255) { v = MUL(f[1], q) + MUL(o >> 16 & 255, w); f[1] = v; v = MUL(f[2], q) + MUL(o >> 8 & 255, w); f[2] = v; v = MUL(f[3], q) + MUL(o & 255, w); f[3] = v; v = MUL(q, q) + MUL(o >> 24, w); f[0] = v; }
                } else if (mode) {
                    int d[4], q[4]; d[0] = (int)(*pf >> 24); d[1] = (int)(*pf >> 16 & 255); d[2] = (int)(*pf >> 8 & 255); d[3] = (int)(*pf & 255);
                    for (g = 0; g < 4; g++) q[g] = f[g];
                    for (g = 0; g < 4; g++) { int s = MUL(q[g], faktor(z_[R3Z_QUELLE], g, q, d)); s += MUL(d[g], faktor(z_[R3Z_ZIEL], g, q, d)); f[g] = s > 255 ? 255 : s; }
                }
                *pf = (DWORD)f[0] << 24 | (DWORD)ENG(f[1]) << 16 | (DWORD)ENG(f[2]) << 8 | (DWORD)ENG(f[3]);
weiter:         for (k = 0; k < 4; k++) ci[k] += cd[k];
                if (gla || neb == R3N_ECKE) for (k = 0; k < 4; k++) gi[k] += gd[k];
                nf += nfd;
                for (k = 0; k < nst; k++) { st[k].u += st[k].du; st[k].v += st[k].dv; }
            }
            x += n; x0f = x1f; w0 = w1;
        }
    }
}
static void s_dreiecke(const R3TL *e, const WORD *ix_, WORD n) { for (; n; n--, ix_ += 3) dreieck(&e[ix_[0]], &e[ix_[1]], &e[ix_[2]]); }

/* ---- Bild ------------------------------------------------------------------------------------------------------------------ */
static const BYTE bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static const BYTE std16[16][3] = { { 0, 0, 0 }, { 0, 0, 170 }, { 0, 170, 0 }, { 0, 170, 170 }, { 170, 0, 0 }, { 170, 0, 170 }, { 170, 85, 0 }, { 170, 170, 170 },
    { 85, 85, 85 }, { 85, 85, 255 }, { 85, 255, 85 }, { 85, 255, 255 }, { 255, 85, 85 }, { 255, 85, 255 }, { 255, 255, 85 }, { 255, 255, 255 } };
static void zeig(void)                             /* 8 Bit: Farbwuerfel 6 x 6 x 6 ab Nummer 16, wie die Systempalette */
{
    static BYTE p[768]; WORD i, r, g, b;
    for (i = 0; i < 16; i++) { p[i * 3] = std16[i][0] >> 2; p[i * 3 + 1] = std16[i][1] >> 2; p[i * 3 + 2] = std16[i][2] >> 2; }
    for (i = 16, r = 0; r < 6; r++) for (g = 0; g < 6; g++) for (b = 0; b < 6; b++, i++) { p[i * 3] = (BYTE)(r * 63 / 5); p[i * 3 + 1] = (BYTE)(g * 63 / 5); p[i * 3 + 2] = (BYTE)(b * 63 / 5); }
    ScreenPalette(0, 256, p);
}
static BYTE w36[304], w6[304], w1[304];            /* Anteil am Farbwuerfel fuer Farbe + Raster: spart drei Divisionen je Punkt */
static void wuerfel(void) { WORD i; for (i = 0; i < 304; i++) { w1[i] = (BYTE)(16 + i / 51); w6[i] = (BYTE)(6 * (i / 51)); w36[i] = (BYTE)(36 * (i / 51)); } }
static BYTE nr8(DWORD c, WORD x, WORD y, int rast)
{
    int d = rast ? bayer[y & 3][x & 3] * 51 / 16 : 25, r = (int)(c >> 16 & 255), g = (int)(c >> 8 & 255), b = (int)(c & 255);
    if (dbpp == 4) { d = rast ? bayer[y & 3][x & 3] * 5 - 38 : 0; r += d; g += d; b += d; r = ENG(r); g = ENG(g); b = ENG(b); return map16[(r >> 4) << 8 | (g >> 4) << 4 | b >> 4]; }
    if (dbpp == 1) return (BYTE)((r * 3 + g * 6 + b) / 10 > (rast ? bayer[y & 3][x & 3] * 16 + 8 : 127) ? 15 : 0);
    return (BYTE)(w36[r + d] + w6[g + d] + w1[b + d]);
}
static void reihe8(BYTE *p, const DWORD *q, WORD y, int rast)
{
    WORD x; int d[4]; DWORD c;
    if (dbpp != 8) { for (x = 0; x < W; x++) p[x] = nr8(q[x], x, y, rast); return; }
    for (x = 0; x < 4; x++) d[x] = rast ? bayer[y & 3][x] * 51 / 16 : 25;
    for (x = 0; x < W; x++) { int k = d[x & 3]; c = q[x]; p[x] = (BYTE)(w36[(c >> 16 & 255) + k] + w6[(c >> 8 & 255) + k] + w1[(c & 255) + k]); }
}
static int s_open(R3BILD *b)
{
    SCREENINFO si; static const WORD tiefen[] = { 0, 16, 15, 32, 24, 8 }; WORD i, r, n; DWORD k;
    bl = b; hatbuf = 0; dbpp = 8; wuerfel();
    if (b->art & R3_VOLL) {
        if (b->w == 320 && b->h == 200) { if (!ScreenMode(SM_13H, &si)) return 0; }
        else { for (i = 0; i < 6; i++) if (ScreenModeVesa(b->w, b->h, i ? tiefen[i] : b->bpp, &si)) break; if (i == 6) return 0; }
        b->w = si.w; b->h = si.h; b->bpp = si.bpp; zeile = si.zeilenbytes;
        if (b->bpp == 8) zeig();
    } else {
        WORD __far *bh; b->w = (WORD)((b->w + 3) & ~3); b->bpp = 8;
        if (!BufCreate(&buf, b->w, b->h)) return 0;
        hatbuf = 1; bh = MemLock(buf.bmp); dbpp = bh[2] & 0xFF; MemUnlock(buf.bmp);
        if (dbpp == 4) for (r = 0; r < 4096; r++) { long best = 0x7FFFFFFF; for (n = 0; n < 16; n++) { long x = (long)(r >> 8) * 17 - std16[n][0], y = (long)(r >> 4 & 15) * 17 - std16[n][1], z = (long)(r & 15) * 17 - std16[n][2]; x = x * x + y * y + z * z; if (x < best) { best = x; map16[r] = (BYTE)n; } } }
    }
    W = b->w; H = b->h; k = (DWORD)W * H * 4;
    farb = rd32_alloc(k); zs = rd32_alloc(k);
    return farb && zs;
}
static void s_close(void) { if (farb) rd32_free(farb); if (zs) rd32_free(zs); farb = zs = 0; if (hatbuf) BufFree(&buf); hatbuf = 0; }
static void s_clear(WORD was, DWORD f, DWORD t, BYTE s)
{
    DWORD n = (DWORD)W * H, i, z = t & ~255UL | s, m = (was & R3C_TIEFE ? 0xFFFFFF00UL : 0) | (was & R3C_STENCIL ? 255 : 0);
    if (was & R3C_FARBE) for (i = 0; i < n; i++) farb[i] = f;
    if (m == 0xFFFFFFFFUL) for (i = 0; i < n; i++) zs[i] = z; else if (m) for (i = 0; i < n; i++) zs[i] = zs[i] & ~m | z & m;
}
static int s_zustand(const R3ZUST *z) { zu = *z; nnah = r3bits(z_[R3Z_NEBEL_NAH]); nfern = r3bits(z_[R3Z_NEBEL_FERN]); ndicht = r3bits(z_[R3Z_NEBEL_DICHTE]); return 1; }
static void s_flip(WORD warten)
{
    WORD x, y; DWORD *q = farb; int rast = z_[R3Z_RASTER] != 0; BYTE *sp;
    (void)warten;
    if (hatbuf) {
        HDC dc; BYTE *p = buf.pix; for (y = 0; y < H; y++, p += W, q += W) reihe8(p, q, y, rast);
        if ((dc = GetDC(bl->fenster)) != 0) { BufShow(&buf, dc, 0, 0); ReleaseDC(bl->fenster, dc); }
        return;
    }
    if (!(sp = ScreenPtr())) return;
    for (y = 0; y < H; y++, sp += zeile) switch (bl->bpp) {
    case 8: reihe8(sp, q, y, rast); q += W; break;
    case 15: case 16: {
        WORD *p = (WORD *)sp; BYTE gr = (BYTE)(bl->bpp == 16);
        for (x = 0; x < W; x++) { DWORD c = *q++; int d = rast ? bayer[y & 3][x & 3] >> 1 : 0, r = (int)(c >> 16 & 255) + d, g = (int)(c >> 8 & 255) + (gr ? d >> 1 : d), b = (int)(c & 255) + d;
            r = ENG(r); g = ENG(g); b = ENG(b); p[x] = (WORD)(gr ? (r >> 3) << 11 | (g >> 2) << 5 | b >> 3 : (r >> 3) << 10 | (g >> 3) << 5 | b >> 3); } break; }
    case 24: for (x = 0; x < W; x++) { DWORD c = *q++; sp[x * 3] = (BYTE)c; sp[x * 3 + 1] = (BYTE)(c >> 8); sp[x * 3 + 2] = (BYTE)(c >> 16); } break;
    default: for (x = 0; x < W; x++) ((DWORD *)sp)[x] = *q++;
    }
    ScreenUpdate();
}
static int s_lesen(WORD x, WORD y, WORD w, WORD h, DWORD *z)
{
    WORD i; if (x + w > W || y + h > H) return 0;
    for (; h; h--, y++) for (i = 0; i < w; i++) *z++ = farb[(DWORD)y * W + x + i];
    return 1;
}
static int s_ja(void) { return 1; }
static int s_nein(void) { return 0; }
static int s_tex(R3TEX *t) { t->platz = 1; return 1; }   /* zeichnet aus dem Bild des Kerns */
static void s_texweg(R3TEX *t) { t->platz = 0; }
static int s_neu(void) { ScreenRestore(); return 1; }
static const R3TREIBER tr = { sizeof tr, R3FASSUNG, "Software",
    R3K_TEXTUR | R3K_GLATT | R3K_MIP | R3K_TRILIN | R3K_MISCHEN | R3K_MISCHF | R3K_ATEST | R3K_NEBEL | R3K_NEBELP | R3K_GLANZ | R3K_TEX2 | R3K_STENCIL | R3K_DOT3 | R3K_FENSTER | R3K_SCHL,
    2048, 2048, 2, 0, 0, 0, s_ja, s_open, s_close, s_clear, s_zustand, s_tex, s_texweg, s_dreiecke, s_flip, s_lesen, s_nein, s_neu, { 0 } };
#ifdef R3HOST
const R3TREIBER *R3Treiber_soft(void) { return &tr; }
#else
int RdMod32Init(void) { return 0; }
const R3TREIBER *R3Treiber(void) { return &tr; }
#endif
