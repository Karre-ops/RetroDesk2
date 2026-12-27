/* KERN.C - Kern von RD3D (RD3D.M32), docs/RD3D.md, 23.12.2026: Zustaende, Lage, Licht, Abschneiden, Texturverwaltung und die
 * Ersatzwege fuer das, was der Treiber der Karte nicht kann. Der Treiber bekommt nur fertige Dreiecke (RD3DDRV.H).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <math.h>
#include "RD3DDRV.H"
#ifndef R3HOST
#include "MATHE.C"                                /* mit derselben Gleitkommaart wie der Kern */
#endif
#define NAUS 512                                  /* Ecken je Paket an den Treiber */

static const R3LADER *ld; static const R3TREIBER *tr; static void *mod; static R3BILD bl; static BYTE offen, chip; static DWORD maske = 0xFFFFFFFFUL;
static R3ZUST zu; static R3TEX *texan; static DWORD uhr; static BYTE neuz;
static R3MAT mat[R3M_ANZ], wk, wkp;               /* Welt * Kamera, * Projektion */
static BYTE neum; static R3MATERIAL ma; static R3LICHT li[8]; static struct { float x, y, z, rx, ry, rz, ci, ca; } lk[8];   /* Lichter im Kameraraum */
#define Z(n) zu.w[n]
#define KANN(k) ((tr->kann & maske & (k)) != 0)
/* ---- Speicher: rd32_alloc kennt nur 32 Bloecke je Programm und ruft jedes Mal den DPMI-Host. Der Kern holt deshalb grosse Bereiche und
   teilt sie selbst auf. Vor jedem Stueck steht seine Groesse in Bytes samt Kopf (Vielfaches von 8, Bit 0 = belegt), am Ende eine 1. */
#if defined(R3HOST) && !defined(R3POOL)            /* Linux mit Speicherpruefung: jedes Stueck einzeln */
#define holen rd32_alloc
#define weg_ rd32_free
#define allesweg()
#else
#define NBER 12
#define BERGR 262144UL
static struct { BYTE *a; DWORD n; } ber[NBER];
#define KO(p) (*(DWORD *)(p))
static void *holen(DWORD n)
{
    WORD i; DWORD g = (n + 15) & ~7UL, w; BYTE *p, *q;
    if (!n || g < n) return 0;
    for (;;) {
        for (i = 0; i < NBER; i++) if (ber[i].a) for (p = ber[i].a; KO(p) != 1; p += KO(p) & ~7UL) {
            if (KO(p) & 1) continue;
            for (q = p + KO(p); !(KO(q) & 1); q += KO(q)) ;   /* freie Nachbarn zusammenlegen */
            KO(p) = (DWORD)(q - p); if (KO(p) < g) continue;
            if (KO(p) - g >= 16) { KO(p + g) = KO(p) - g; KO(p) = g; }
            KO(p) |= 1; return p + 8;
        }
        for (i = 0; i < NBER && ber[i].a; i++) ; if (i == NBER) return 0;
        w = g + 8 > BERGR ? g + 8 : BERGR; if (!(p = rd32_alloc(w)) && !(p = rd32_alloc(w = g + 8))) return 0;
        ber[i].a = p; ber[i].n = w; KO(p) = w - 8; KO(p + w - 8) = 1;
    }
}
static void weg_(void *z)
{
    WORD i; BYTE *p = (BYTE *)z - 8; if (!z) return; KO(p) &= ~1UL;
    for (i = 0; i < NBER; i++) if (ber[i].a && p >= ber[i].a && p < ber[i].a + ber[i].n) {   /* ganz leere Bereiche zurueckgeben, einen behalten */
        for (p = ber[i].a; !(KO(p) & 1); p += KO(p)) ; if (KO(p) != 1) return;
        if (i || ber[i].n > BERGR) { rd32_free(ber[i].a); ber[i].a = 0; } return;
    }
}
static void allesweg(void) { WORD i; for (i = 0; i < NBER; i++) if (ber[i].a) { rd32_free(ber[i].a); ber[i].a = 0; } }
#endif
#define NBACK 32                                   /* vorgerechnete Texturen (Bump-Map ohne DOT3 und ohne Emboss) */
static struct { R3TEX *t, *n, *b; DWORD l; float su, sv, bu, bv; DWORD uhr; } back[NBACK];
static float F(DWORD d) { return *(float *)&d; }
static DWORD B(float f) { return *(DWORD *)&f; }

/* ---- Treiber waehlen --------------------------------------------------------------------------------------------------------- */
#ifdef R3HOST
#define SOFT "SOFT3D.3DT"
#else
static const char *soft_(void) { SYSINFO si; KernInfo(&si); return si.fpu ? "SOFT3D.3DT" : "SOFT3DE.3DT"; }
#define SOFT soft_()
#endif
static int nimm(const char *datei)                 /* Treiber laden, Karte suchen, Bild oeffnen */
{
    const R3TREIBER *(*f)(void); static R3BILD b; b = bl;   /* static: der Treiber behaelt den Zeiger (vorher Stapel: Software zeichnete ins falsche Fenster oder mit falscher Farbtiefe, 23.12.2026) */
    if (!(mod = ld->laden(datei))) return 0;
    if ((f = (const R3TREIBER *(*)(void))ld->proc(mod, "R3Treiber")) != 0 && (tr = f()) != 0 && tr->fassung == R3FASSUNG && tr->finden()) {
        if (tr->open(&b)) { bl = b; return 1; }
        tr->close();
    }
    ld->weg(mod); mod = 0; tr = 0; return 0;
}
#ifndef R3HOST
static int suche(char *z, WORD *unter)             /* alle 3D-Treiber im RD2-Ordner fragen, der hoechste Rang mit Karte (kleiner als *unter) gewinnt */
{
    static FINDDATA f; static char n[8][14], p[96]; WORD i, k = 0, j, best = 0, o; int ok;
    for (o = 0; o < 3; o++) if (HomePath(o, "*.3DT", p, sizeof p))   /* RD2-Ordner, SYSTEM, TREIBER */
    for (ok = !FileFindFirst(p, 0, &f); ok && k < 8; ok = !FileFindNext(&f)) {   /* erst sammeln, dann laden */
        for (j = 0; j < 13 && f.name[j]; j++) n[k][j] = f.name[j]; n[k][j] = 0; if (n[k][0] != 'S' || n[k][1] != 'O' || n[k][2] != 'F') k++;
    }
    for (i = 0; i < k; i++) {
        const R3TREIBER *(*g)(void), *q; void *m = ld->laden(n[i]); if (!m) continue;
        if ((g = (const R3TREIBER *(*)(void))ld->proc(m, "R3Treiber")) != 0 && (q = g()) != 0 && q->fassung == R3FASSUNG && q->rang > best && q->rang < *unter && q->finden()) { best = q->rang; for (j = 0; j < 14; j++) z[j] = n[i][j]; }
        ld->weg(m);
    }
    *unter = best; return best != 0;
}
#endif
static void vorgabe(void)
{
    WORD i; for (i = 0; i < R3Z_ANZ; i++) Z(i) = 0;
    Z(R3Z_TIEFE) = Z(R3Z_TIEFE_SCHREIBEN) = Z(R3Z_VERLAUF) = Z(R3Z_FARBE_SCHREIBEN) = Z(R3Z_RASTER) = Z(R3Z_ECKFARBE) = 1;
    Z(R3Z_TIEFE_VGL) = R3V_KLEINERGL; Z(R3Z_ATEST_VGL) = R3V_GROESSER; Z(R3Z_QUELLE) = R3F_QALPHA; Z(R3Z_ZIEL) = R3F_1_QALPHA;
    Z(R3Z_NEBEL_FERN) = Z(R3Z_NEBEL_DICHTE) = B(1.0f); Z(R3Z_OP0) = Z(R3Z_AOP0) = R3O_MAL; Z(R3Z_FILTER0) = Z(R3Z_FILTER1) = R3T_GLATT;
    Z(R3Z_ST_VGL) = R3V_IMMER; Z(R3Z_ST_MASKE) = Z(R3Z_ST_SCHREIBMASKE) = 255; zu.tex[0] = zu.tex[1] = 0;
    for (i = 0; i < R3M_ANZ; i++) R3Eins(&mat[i]);
    for (i = 0; i < 8; i++) li[i].art = R3L_AUS;
    ma.diffus.r = ma.diffus.g = ma.diffus.b = ma.diffus.a = 1; ma.umgebung = ma.diffus; ma.glanz.r = ma.glanz.g = ma.glanz.b = ma.glanz.a = 0; ma.eigen = ma.glanz; ma.haerte = 0;
    neuz = neum = 1; tr->zustand(&zu);
}
static void k_close(void);
static int k_open(HWND f, WORD w, WORD h, WORD bpp, WORD art)
{
    char t[16];
    if (offen) k_close();
    bl.fenster = f; bl.w = w; bl.h = h; bl.bpp = bpp; bl.art = art; chip = 0; tr = 0; texan = 0; maske = 0xFFFFFFFFUL;
    if (ProfileGetInt("RD2.INI", "System", "Beschleunigung", 1)) {
        ProfileGetStr("RD2.INI", "System", "Treiber3D", "", t, sizeof t);
        if (t[0] && nimm(t)) chip = 1;
#ifndef R3HOST
        if (!t[0]) { WORD u = 0xFFFF; while (!chip && suche(t, &u)) if (nimm(t)) chip = 1; }   /* Fenster: die Voodoo kann es nicht, eine ViRGE daneben schon */
          /* Treiber3D=SOFT schaltet die Suche ab: die Datei gibt es nicht */
#endif
    }
    if (!tr && !nimm(SOFT)) return 0;
    if (!chip) { ProfileGetStr("RD2.INI", "System", "3DMaske", "", t, sizeof t);   /* Test: Software tut so, als koennte sie nur das */
        if (t[0]) { WORD i; for (maske = 0, i = 0; t[i]; i++) maske = maske << 4 | (DWORD)(t[i] <= '9' ? t[i] - '0' : (t[i] | 32) - 'a' + 10); } }
    offen = 1; vorgabe(); return 1;
}
static void k_texweg(R3TEX *t);
static void k_close(void)
{
    WORD i;
    if (!offen) return;
    for (i = 0; i < NBACK; i++) back[i].t = 0;
    while (texan) { texan->emb[0] = texan->emb[1] = 0; k_texweg(texan); }   /* alle stehen selbst in der Liste */
    tr->close(); allesweg(); ld->weg(mod); mod = 0; tr = 0; offen = 0;
}
static void k_info(R3INFO *i)
{
    WORD n;
    if (!tr) { BYTE *p = (BYTE *)i; for (n = 0; n < sizeof *i; n++) p[n] = 0; return; }   /* nichts offen */
    for (n = 0; n < 31 && tr->name[n]; n++) i->name[n] = tr->name[n]; i->name[n] = 0;
    i->w = bl.w; i->h = bl.h; i->bpp = bl.bpp; i->chip = chip; i->kann = tr->kann & maske; i->texmax = tr->texmax; i->texte = (WORD)(KANN(R3K_TEX2) ? 2 : 1);
}
static WORD k_kann(DWORD k)
{
    DWORD e = R3K_TUL | R3K_GLANZ;                             /* Ersatzwege des Kerns: Lage und Licht rechnet er immer */
    if (!offen) return R3_FEHLT;
    if ((tr->kann & maske & k) == k) return (WORD)(chip ? R3_CHIP : R3_SOFTWARE);
    if (KANN(R3K_MISCHF)) e |= R3K_TEX2 | R3K_NEBEL;
    if (KANN(R3K_NEBEL)) e |= R3K_NEBELP;
    if (KANN(R3K_MISCHEN)) e |= R3K_ATEST;
    if (tr->ungefaehr) e |= R3K_MISCHF;
    if (KANN(R3K_TEXTUR)) e |= R3K_DOT3;           /* Emboss oder vorgerechnet */
    return (WORD)(((tr->kann & maske | e) & k) == k ? (chip || maske != 0xFFFFFFFFUL ? R3_ERSATZ : R3_SOFTWARE) : R3_FEHLT);
}

/* ---- Texturen ------------------------------------------------------------------------------------------------------------------ */
static BYTE lg2(WORD n) { BYTE l = 0; while ((1 << l) < n) l++; return l; }
static R3TEX *k_texneu(WORD w, WORD h, WORD f, WORD mip)
{
    R3TEX *t; WORD i; DWORD n, *p; BYTE *z;
    if (!w || !h || w > 2048 || h > 2048 || (w & (w - 1)) || (h & (h - 1)) || f >= R3X_ANZ) { SetLastError(RD_ERR_NOTSUP); return 0; }
    if (!(t = holen(sizeof *t))) return 0;
    for (z = (BYTE *)t, n = 0; n < sizeof *t; n++) z[n] = 0;
    t->w = w; t->h = h; t->format = f; t->lw = lg2(w); t->lh = lg2(h); t->stufen = 1;
    if (mip) t->stufen = (WORD)((t->lw > t->lh ? t->lw : t->lh) + 1);
    for (i = 0, n = 0; i < t->stufen; i++) n += (DWORD)(w >> i ? w >> i : 1) * (h >> i ? h >> i : 1);
    if (!(p = holen(n * 4))) { weg_(t); return 0; }
    t->bytes = n * 4;
    for (i = 0; i < t->stufen; i++) { t->bild[i] = p; p += (DWORD)(w >> i ? w >> i : 1) * (h >> i ? h >> i : 1); }
    for (n = 0; n < 256; n++) t->pal[n] = 0xFF000000UL | n * 0x10101UL;
    if ((t->nach = texan) != 0) texan->vor = t; texan = t;
    return t;
}
static void raus(R3TEX *t) { if (t->platz) { tr->texweg(t); t->platz = 0; } }
static void k_texweg(R3TEX *t)
{
    WORD i; if (!t) return;
    for (i = 0; i < 2; i++) if (t->emb[i]) k_texweg(t->emb[i]);
    if (t->hoch) weg_(t->hoch);
    for (i = 0; i < NBACK; i++) if (back[i].t && (back[i].t == t || back[i].n == t || back[i].b == t)) { R3TEX *b = back[i].t; back[i].t = 0; if (b != t) k_texweg(b); }
    raus(t); if (zu.tex[0] == t) { zu.tex[0] = 0; neuz = 1; } if (zu.tex[1] == t) { zu.tex[1] = 0; neuz = 1; }
    if (t->vor) t->vor->nach = t->nach; else texan = t->nach;
    if (t->nach) t->nach->vor = t->vor;
    weg_(t->bild[0]); weg_(t);
}
static void k_texpal(R3TEX *t, const DWORD *p) { WORD i; for (i = 0; i < 256; i++) t->pal[i] = p[i]; }
static void k_texschl(R3TEX *t, DWORD c) { t->schluessel = c & 0xFFFFFFUL; t->hatschl = 1; }
#define A8(v, b) ((DWORD)(v) * 255UL / ((1UL << (b)) - 1))
static void stufen(R3TEX *t)                       /* Mip-Stufen aus Stufe 0 */
{
    WORD i, x, y, k; DWORD *z;
    for (i = 1; i < t->stufen; i++) {              /* Mittel aus vier Punkten, nach Alpha gewichtet: durchsichtige Punkte faerben nicht ab */
        WORD w0 = (WORD)(t->w >> (i - 1)), h0 = (WORD)(t->h >> (i - 1)), dx, dy; const DWORD *a = t->bild[i - 1];
        if (!w0) w0 = 1; if (!h0) h0 = 1; dx = (WORD)(w0 > 1); dy = (WORD)(h0 > 1 ? w0 : 0); z = t->bild[i];
        for (y = 0; y < h0; y += 2, a += w0 * (h0 > 1 ? 2 : 1)) for (x = 0; x < w0; x += 2) {
            DWORD p[4], s = 0, r = 0, g = 0, b = 0, n; p[0] = a[x]; p[1] = a[x + dx]; p[2] = a[x + dy]; p[3] = a[x + dx + dy];
            for (k = 0; k < 4; k++) { n = p[k] >> 24; s += n; r += (p[k] >> 16 & 255) * n; g += (p[k] >> 8 & 255) * n; b += (p[k] & 255) * n; }
            n = s ? s : 1; *z++ = ((s + 2) >> 2) << 24 | ((r + n / 2) / n) << 16 | ((g + n / 2) / n) << 8 | (b + n / 2) / n;
        }
    }
}
static int k_texladen(R3TEX *t, const void *daten, WORD zeile)
{
    const BYTE *q = daten; DWORD *z = t->bild[0], c, k; WORD x, y, i, bp = (WORD)(t->format == R3X_8888 ? 4 : t->format >= R3X_565 && t->format <= R3X_4444 ? 2 : 1);
    if (!zeile) zeile = (WORD)(t->w * bp);
    t->loch = t->hatschl;
    for (y = 0; y < t->h; y++, q += zeile) for (x = 0; x < t->w; x++) {
        k = bp == 1 ? q[x] : bp == 2 ? ((const WORD *)q)[x] : ((const DWORD *)q)[x];
        switch (t->format) {
        case R3X_P8: c = t->pal[k]; break;
        case R3X_565: c = 0xFF000000UL | A8(k >> 11, 5) << 16 | A8(k >> 5 & 63, 6) << 8 | A8(k & 31, 5); break;
        case R3X_1555: c = (k >> 15 ? 0xFF000000UL : 0) | A8(k >> 10 & 31, 5) << 16 | A8(k >> 5 & 31, 5) << 8 | A8(k & 31, 5); break;
        case R3X_4444: c = (k >> 12) * 17 << 24 | (k >> 8 & 15) * 17 << 16 | (k >> 4 & 15) * 17 << 8 | (k & 15) * 17; break;
        case R3X_A8: c = k << 24 | 0xFFFFFFUL; break;
        case R3X_L8: c = 0xFF000000UL | k * 0x10101UL; break;
        default: c = k;
        }
        if (t->hatschl) c = (c & 0xFFFFFFUL) == t->schluessel ? c & 0xFFFFFFUL : c | 0xFF000000UL;
        if (c < 0xFF000000UL) t->loch = 1;
        *z++ = c;
    }
    stufen(t);
    raus(t); neuz = 1; return 1;
}
static int k_texhoehe(R3TEX *t, const BYTE *h, const float *st)
{
    WORD x, y; DWORD *z = t->bild[0], n = (DWORD)t->w * t->h, i; float s = *st / 255;
    if (!t->hoch && !(t->hoch = holen(n))) return 0;
    for (i = 0; i < n; i++) t->hoch[i] = h[i];
    for (i = 0; i < 2; i++) if (t->emb[i]) { k_texweg(t->emb[i]); t->emb[i] = 0; }
    t->staerke = *st; t->loch = t->hatschl = 0;
    for (y = 0; y < t->h; y++) for (x = 0; x < t->w; x++) {
        const BYTE *q = h + (DWORD)y * t->w; float a = (q[(x + 1) & (t->w - 1)] - q[(x - 1) & (t->w - 1)]) * s, b = (h[(DWORD)((y + 1) & (t->h - 1)) * t->w + x] - h[(DWORD)((y - 1) & (t->h - 1)) * t->w + x]) * s, l = 127 / (float)sqrt(a * a + b * b + 1);
        *z++ = 0xFF000000UL | (DWORD)(128 - a * l) << 16 | (DWORD)(128 - b * l) << 8 | (DWORD)(128 + l);
    }
    stufen(t); raus(t); neuz = 1; return 1;
}
static R3TEX *fest[2];                             /* werden gerade gebraucht, duerfen nicht hinaus */
static int hinein(R3TEX *t)                        /* in die Karte; bei Platzmangel fliegt die am laengsten unbenutzte hinaus */
{
    t->zuletzt = ++uhr;
    while (!t->platz) {
        R3TEX *a = 0, *p;
        if (tr->texladen(t)) { if (!t->platz) t->platz = 1; break; }
        t->platz = 0;
        for (p = texan; p; p = p->nach) if (p->platz && p != fest[0] && p != fest[1] && (!a || p->zuletzt < a->zuletzt)) a = p;
        if (!a) return 0;
        raus(a);
    }
    return 1;
}
static void k_tex(WORD s, R3TEX *t) { if (s < 2 && zu.tex[s] != t) { zu.tex[s] = t; neuz = 1; } }

/* ---- Pakete an den Treiber, Ersatzwege ------------------------------------------------------------------------------------------ */
static R3TL aus[NAUS + 16], um[NAUS + 16]; static WORD ina[NAUS + 48], na, ni;
static int gib(R3ZUST *z)                          /* Zustand uebergeben, notfalls vereinfachen */
{
    WORD i; fest[0] = z->tex[0]; fest[1] = z->tex[1];
    for (i = 0; i < 2; i++) if (z->tex[i] && !hinein(z->tex[i])) z->tex[i] = 0;   /* passt gar nicht: ohne Textur */
    if (z->tex[0] && z->tex[0]->hatschl && !(tr->kann & R3K_SCHL) && !z->w[R3Z_ATEST]) { z->w[R3Z_ATEST] = 1; z->w[R3Z_ATEST_VGL] = R3V_GROESSERGL; z->w[R3Z_ATEST_WERT] = 128; }
    if (z->w[R3Z_ATEST] && !KANN(R3K_ATEST)) {     /* Loecher durch Mischen: gut fuer Schrift und Gitter, ohne Tiefe zu schreiben */
        z->w[R3Z_ATEST] = 0; if (!z->w[R3Z_MISCHEN]) { z->w[R3Z_MISCHEN] = 1; z->w[R3Z_QUELLE] = R3F_QALPHA; z->w[R3Z_ZIEL] = R3F_1_QALPHA; z->w[R3Z_TIEFE_SCHREIBEN] = 0; }
    }
    if (!KANN(R3K_TRILIN)) for (i = R3Z_FILTER0; i <= R3Z_FILTER1; i += R3Z_FILTER1 - R3Z_FILTER0) if (z->w[i] & R3T_TRILIN) z->w[i] = z->w[i] & ~(DWORD)R3T_TRILIN | R3T_MIP;
    if (!KANN(R3K_STENCIL)) z->w[R3Z_STENCIL] = 0;
    if (!KANN(R3K_DOT3)) for (i = R3Z_OP0; i <= R3Z_OP1; i += R3Z_OP1 - R3Z_OP0) if (z->w[i] == R3O_DOT3) z->w[i] = R3O_NIMM;
    if (tr->zustand(z)) return 1;
    z->tex[1] = 0; z->w[R3Z_GLANZ] = 0; if (tr->zustand(z)) return 1;
    z->w[R3Z_NEBEL] = 0; return tr->zustand(z);
}
/* Nebel je Ecke, wenn der Treiber ihn nicht je Bildpunkt rechnet */
static BYTE nebel(float w)
{
    float f;
    if (Z(R3Z_NEBEL) == R3N_LINEAR) { float a = F(Z(R3Z_NEBEL_NAH)), b = F(Z(R3Z_NEBEL_FERN)); f = b > a ? (b - w) / (b - a) : 1; }
    else { f = F(Z(R3Z_NEBEL_DICHTE)) * w; if (Z(R3Z_NEBEL) == R3N_EXP2) f *= f; f = f > 20 ? 0 : (float)exp(-f); }
    return (BYTE)(f <= 0 ? 0 : f >= 1 ? 255 : (int)(f * 255 + 0.5f));
}
static DWORD plus(DWORD a, DWORD b) { DWORD e = a & 0xFF000000UL; WORD i; for (i = 0; i < 24; i += 8) { DWORD c = (a >> i & 255) + (b >> i & 255); e |= (c > 255 ? 255 : c) << i; } return e; }
/* ---- Bump-Map ohne DOT3 im Chip --------------------------------------------------------------------------------------------------
 * Emboss (3DMark 99 prueft es mit 3, 2 und 1 Durchgang): graue Hoehe, darauf ihre Umkehrung, ein Stueck zum Licht verschoben, halb und
 * halb: 0,5 + 0,5 (H - H'). Zuletzt Grundtextur mal Licht mit doppelter Helligkeit darauf. Braucht das Mischen nach der Farbe im Bild und
 * ein Hoehenbild (R3TexHoehe). Sonst rechnet der Prozessor DOT3 in die Grundtextur; das Licht gilt dann fuer das ganze Paket. */
static float *uv(R3TL *e, WORD s) { return s ? &e->u1 : &e->u0; }
static float l_(DWORD c, WORD b) { return ((float)(c >> b & 255) - 128) / 127; }
static int emboss(R3ZUST *z, WORD d, WORD n)       /* d: Stufe mit der Normalentextur; 1 = fertig gezeichnet */
{
    static R3ZUST y; R3TEX *t = z->tex[d], *g = z->tex[1 - d]; WORD i, k, o = (WORD)((1 - d) * (R3Z_OP1 - R3Z_OP0)), q = (WORD)(d * (R3Z_OP1 - R3Z_OP0)); DWORD p;
    for (i = 0; i < 2; i++) if (!t->emb[i]) {
        if (!(t->emb[i] = k_texneu(t->w, t->h, R3X_8888, (WORD)(t->stufen > 1)))) return 0;
        for (p = 0; p < (DWORD)t->w * t->h; p++) t->emb[i]->bild[0][p] = 0xFF000000UL | (DWORD)(i ? 255 - t->hoch[p] : t->hoch[p]) * 0x10101UL;
        stufen(t->emb[i]);
    }
    y = *z; y.tex[0] = t->emb[0]; y.tex[1] = 0; y.w[R3Z_OP0] = R3O_MAL; y.w[R3Z_AOP0] = R3O_NIMM; y.w[R3Z_FILTER0] = z->w[R3Z_FILTER0 + q]; y.w[R3Z_RAND0] = z->w[R3Z_RAND0 + q]; y.w[R3Z_NEBEL] = y.w[R3Z_GLANZ] = 0;
    for (i = 0; i < na; i++) { um[i] = aus[i]; um[i].farbe = 0xFF808080UL; um[i].u0 = uv(&aus[i], d)[0]; um[i].v0 = uv(&aus[i], d)[1]; }
    if (!gib(&y)) return 0; tr->dreiecke(um, ina, n);
    y = *z; y.tex[1] = 0; y.w[R3Z_STENCIL] = 0; y.w[R3Z_ATEST] = 0; y.w[R3Z_NEBEL] = y.w[R3Z_GLANZ] = 0; y.w[R3Z_MISCHEN] = 1; y.w[R3Z_TIEFE_SCHREIBEN] = 0; if (y.w[R3Z_TIEFE] && z->w[R3Z_TIEFE_SCHREIBEN]) y.w[R3Z_TIEFE_VGL] = R3V_GLEICH;
    y.tex[0] = t->emb[1]; y.w[R3Z_OP0] = R3O_MAL; y.w[R3Z_AOP0] = R3O_NIMM; y.w[R3Z_FILTER0] = z->w[R3Z_FILTER0 + q]; y.w[R3Z_RAND0] = z->w[R3Z_RAND0 + q]; y.w[R3Z_QUELLE] = y.w[R3Z_ZIEL] = R3F_EINS;
    for (i = 0; i < na; i++) { float lz = l_(aus[i].farbe, 0), s = 2 * t->staerke / (lz < 0.3f ? 0.3f : lz); if (s > 3) s = 3; um[i].farbe = 0xFF7F7F7FUL; um[i].u0 += l_(aus[i].farbe, 16) * s / t->w; um[i].v0 += l_(aus[i].farbe, 8) * s / t->h; }
    if (gib(&y)) tr->dreiecke(um, ina, n);
    y.tex[0] = g; y.w[R3Z_OP0] = R3O_MAL; y.w[R3Z_FILTER0] = z->w[R3Z_FILTER0 + o]; y.w[R3Z_RAND0] = z->w[R3Z_RAND0 + o]; y.w[R3Z_QUELLE] = R3F_ZFARBE; y.w[R3Z_ZIEL] = R3F_QFARBE;
    for (i = 0; i < na; i++) { float lz = l_(aus[i].farbe, 0); k = (WORD)(lz <= 0 ? 0 : lz >= 1 ? 255 : (int)(lz * 255)); um[i].farbe = 0xFF000000UL | k * 0x10101UL; um[i].u0 = uv(&aus[i], (WORD)(1 - d))[0]; um[i].v0 = uv(&aus[i], (WORD)(1 - d))[1]; }
    if (gib(&y)) tr->dreiecke(um, ina, n);
    if (z->w[R3Z_NEBEL]) {                         /* Nebel zuletzt als halb durchsichtige Schicht */
        y.tex[0] = 0; y.w[R3Z_QUELLE] = R3F_QALPHA; y.w[R3Z_ZIEL] = R3F_1_QALPHA;
        for (i = 0; i < na; i++) { DWORD f = z->w[R3Z_NEBEL] == R3N_ECKE ? aus[i].glanz >> 24 : nebel(aus[i].rhw > 1e-9f ? 1 / aus[i].rhw : 1e9f); um[i].farbe = (255 - f) << 24 | z->w[R3Z_NEBELFARBE] & 0xFFFFFFUL; }
        if (gib(&y)) tr->dreiecke(um, ina, n);
    }
    return 1;
}
static void backen(R3ZUST *z, WORD d)              /* danach ist die Texturstufe 0 fertig gerechnet, Stufe 1 aus */
{
    R3TEX *t = z->tex[d], *g = z->tex[1 - d], *e; WORD o = (WORD)(1 - d), i, k, a = 0, b = 0, c = 0, f = 0, x, y; float l[3], m, su = 1, sv = 1, bu = 0, bv = 0; int L[3], w, h; DWORD q, *p; int gut = 1;
    l[0] = l[1] = l[2] = 0; if (!g) o = d;
    for (i = 0; i < na; i++) { l[0] += l_(aus[i].farbe, 16); l[1] += l_(aus[i].farbe, 8); l[2] += l_(aus[i].farbe, 0); if (uv(&aus[i], o)[0] < uv(&aus[a], o)[0]) a = i; if (uv(&aus[i], o)[0] > uv(&aus[b], o)[0]) b = i; if (uv(&aus[i], o)[1] < uv(&aus[c], o)[1]) c = i; if (uv(&aus[i], o)[1] > uv(&aus[f], o)[1]) f = i; }
    m = 1 / (float)na; for (i = 0; i < 3; i++) l[i] *= m;
    for (i = 0; i < na; i++) { float u = l_(aus[i].farbe, 16) - l[0], v = l_(aus[i].farbe, 8) - l[1], r = l_(aus[i].farbe, 0) - l[2]; if (u * u + v * v + r * r > 0.36f) gut = 0; }   /* Licht zu verschieden: gewoelbte Flaeche */
    if (g) {                                       /* Lage der Normalentextur auf der Grundtextur: ud = su * uo + bu */
        m = uv(&aus[b], o)[0] - uv(&aus[a], o)[0]; if (m > 1e-4f) { su = (uv(&aus[b], d)[0] - uv(&aus[a], d)[0]) / m; bu = uv(&aus[a], d)[0] - su * uv(&aus[a], o)[0]; }
        m = uv(&aus[f], o)[1] - uv(&aus[c], o)[1]; if (m > 1e-4f) { sv = (uv(&aus[f], d)[1] - uv(&aus[c], d)[1]) / m; bv = uv(&aus[c], d)[1] - sv * uv(&aus[c], o)[1]; }
        for (i = 0; i < na; i++) { float u = uv(&aus[i], d)[0] - su * uv(&aus[i], o)[0] - bu, v = uv(&aus[i], d)[1] - sv * uv(&aus[i], o)[1] - bv; if (u * u + v * v > 1e-4f) gut = 0; }
    }
    for (i = 0; i < 4; i++) z->w[R3Z_OP0 + i] = z->w[R3Z_OP0 + o * (R3Z_OP1 - R3Z_OP0) + i];
    for (i = 0; i < na; i++) { float lz = l_(aus[i].farbe, 0); aus[i].u0 = uv(&aus[i], o)[0]; aus[i].v0 = uv(&aus[i], o)[1]; k = (WORD)(lz <= 0 ? 0 : lz >= 1 ? 255 : (int)(lz * 255)); aus[i].farbe = 0xFF000000UL | k * 0x10101UL; }
    z->tex[0] = g; z->tex[1] = 0; z->w[R3Z_OP0] = R3O_MAL; z->w[R3Z_AOP0] = R3O_NIMM;
    if (!gut) return;                              /* dann wenigstens glatt beleuchtet */
    for (i = 0; i < 3; i++) L[i] = (int)(l[i] * 15 + (l[i] < 0 ? -0.5f : 0.5f)); q = (DWORD)(L[0] + 32) << 12 | (DWORD)(L[1] + 32) << 6 | (DWORD)(L[2] + 32);   /* grob gestuft: ruhende Flaechen bleiben gemerkt */
    for (i = 0, k = 0; i < NBACK; i++) {
        if (back[i].t && back[i].n == t && back[i].b == g && back[i].l == q && back[i].su == su && back[i].sv == sv && back[i].bu == bu && back[i].bv == bv) break;
        if (!back[i].t) back[i].uhr = 0; if (back[i].uhr < back[k].uhr) k = i;
    }
    if (i == NBACK) {
        const DWORD *nb = t->bild[0], *gb = g ? g->bild[0] : 0; long fx, fy, dx, dy;
        i = k; w = g ? g->w : t->w; h = g ? g->h : t->h; e = back[i].t;
        if (e && (e->w != w || e->h != h)) { back[i].t = 0; k_texweg(e); e = 0; }
        if (!e && !(e = k_texneu((WORD)w, (WORD)h, R3X_8888, 1))) return;
        back[i].t = e; back[i].n = t; back[i].b = g; back[i].l = q; back[i].su = su; back[i].sv = sv; back[i].bu = bu; back[i].bv = bv;
        dx = (long)(su * t->w * 65536 / w); dy = (long)(sv * t->h * 65536 / h); fy = (long)(bv * t->h * 65536) + dy / 2; p = e->bild[0];
        for (y = 0; y < h; y++, fy += dy) {
            const DWORD *nz = nb + (DWORD)((fy >> 16) & (t->h - 1)) * t->w; fx = (long)(bu * t->w * 65536) + dx / 2;
            for (x = 0; x < w; x++, fx += dx) {
                DWORD v = nz[(fx >> 16) & (t->w - 1)], u = gb ? *gb++ : 0xFFFFFFFFUL; int s = ((int)(v >> 16 & 255) - 128) * L[0] + ((int)(v >> 8 & 255) - 128) * L[1] + ((int)(v & 255) - 128) * L[2];
                s = s <= 0 ? 0 : s * 138 / 1024; if (s > 256) s = 256;   /* 127 * 15 -> 256 */
                *p++ = u & 0xFF000000UL | (((u & 0xFF00FFUL) * s) >> 8 & 0xFF00FFUL) | (((u & 0xFF00UL) * s) >> 8 & 0xFF00UL);
            }
        }
        stufen(e); raus(e);
    }
    back[i].uhr = ++uhr; z->tex[0] = back[i].t; z->w[R3Z_OP0] = R3O_NIMM;
}
static void raus_(void)                            /* Paket zeichnen, wenn noetig in mehreren Durchgaengen */
{
    static R3ZUST z; WORD i, n = (WORD)(ni / 3); int zwei, gla, neb;
    if (!n) { na = ni = 0; return; }
    z = zu; if (!z.w[R3Z_OP0]) z.tex[0] = 0; if (!z.w[R3Z_OP1]) z.tex[1] = 0;
    if (z.w[R3Z_GLANZ] && !z.tex[0] && !z.tex[1] && !z.w[R3Z_NEBEL]) { for (i = 0; i < na; i++) aus[i].farbe = plus(aus[i].farbe, aus[i].glanz); z.w[R3Z_GLANZ] = 0; }   /* ohne Textur gleich dazu */
    if (z.tex[1] && (!z.tex[0] || z.w[R3Z_OP1] == R3O_NIMM && !KANN(R3K_TEX2))) {                   /* nur Stufe 1 benutzt: auf Stufe 0 legen, das kann jede Karte */
        z.tex[0] = z.tex[1]; z.tex[1] = 0; for (i = 0; i < 4; i++) z.w[R3Z_OP0 + i] = z.w[R3Z_OP1 + i];
        for (i = 0; i < na; i++) { aus[i].u0 = aus[i].u1; aus[i].v0 = aus[i].v1; }
    }
    if (!KANN(R3K_DOT3)) {
        WORD d = (WORD)(z.tex[0] && z.w[R3Z_OP0] == R3O_DOT3 ? 0 : z.tex[1] && z.w[R3Z_OP1] == R3O_DOT3 ? 1 : 2);
        if (d < 2) {
            if (z.tex[d]->hoch && KANN(R3K_MISCHF) && !z.w[R3Z_MISCHEN] && emboss(&z, d, n)) { neuz = 1; na = ni = 0; return; }
            backen(&z, d); neuz = 1;
        }
    }
    neb = z.w[R3Z_NEBEL] > R3N_ECKE && !KANN(R3K_NEBELP);
    if (neb) { for (i = 0; i < na; i++) aus[i].glanz = aus[i].glanz & 0xFFFFFFUL | (DWORD)nebel(aus[i].rhw > 1e-9f ? 1 / aus[i].rhw : 1e9f) << 24; z.w[R3Z_NEBEL] = R3N_ECKE; }
    zwei = z.tex[1] && z.tex[0] && !KANN(R3K_TEX2); gla = z.w[R3Z_GLANZ] && !KANN(R3K_GLANZ);
    if (z.w[R3Z_NEBEL] && !KANN(R3K_NEBEL) && !KANN(R3K_NEBELP)) z.w[R3Z_NEBEL] = 0;
    if (zwei || gla) {
        static R3ZUST y; DWORD op = z.w[R3Z_OP1]; int geht = KANN(R3K_MISCHF) && !z.w[R3Z_MISCHEN];   /* halb durchsichtig in zwei Durchgaengen geht nicht auf */
        if (gla && !geht) { for (i = 0; i < na; i++) aus[i].farbe = plus(aus[i].farbe, aus[i].glanz); gla = 0; }   /* besser als gar kein Glanz */
        y = z; y.w[R3Z_GLANZ] = 0; if (zwei) y.tex[1] = 0;
        if (gib(&y)) tr->dreiecke(aus, ina, n);
        if (geht) {
            y = z; y.w[R3Z_GLANZ] = 0; y.w[R3Z_STENCIL] = 0; y.w[R3Z_MISCHEN] = 1; y.w[R3Z_TIEFE_SCHREIBEN] = 0; y.tex[1] = 0;
            if (y.w[R3Z_TIEFE]) y.w[R3Z_TIEFE_VGL] = z.w[R3Z_TIEFE_SCHREIBEN] ? R3V_GLEICH : z.w[R3Z_TIEFE_VGL];
            if (zwei && (op == R3O_MAL || op == R3O_MAL2 || op == R3O_PLUS || op == R3O_NIMM)) {
                static R3ZUST x; x = y; x.tex[0] = z.tex[1]; x.w[R3Z_OP0] = x.w[R3Z_AOP0] = R3O_NIMM; x.w[R3Z_FILTER0] = z.w[R3Z_FILTER1]; x.w[R3Z_RAND0] = z.w[R3Z_RAND1];
                if (op == R3O_MAL) { x.w[R3Z_QUELLE] = R3F_ZFARBE; x.w[R3Z_ZIEL] = R3F_NULL; x.w[R3Z_NEBELFARBE] = 0xFFFFFFUL; }        /* Bild * Textur; im Nebel nichts tun */
                else if (op == R3O_MAL2) { x.w[R3Z_QUELLE] = R3F_ZFARBE; x.w[R3Z_ZIEL] = R3F_QFARBE; x.w[R3Z_NEBELFARBE] = 0x808080UL; }
                else if (op == R3O_PLUS) { x.w[R3Z_QUELLE] = R3F_EINS; x.w[R3Z_ZIEL] = R3F_EINS; x.w[R3Z_NEBELFARBE] = 0; }
                else { x.w[R3Z_QUELLE] = R3F_EINS; x.w[R3Z_ZIEL] = R3F_NULL; }
                for (i = 0; i < na; i++) { um[i] = aus[i]; um[i].u0 = aus[i].u1; um[i].v0 = aus[i].v1; }
                if (gib(&x)) tr->dreiecke(um, ina, n);
            }
            if (gla) {
                static R3ZUST x; x = y; x.tex[0] = 0; x.w[R3Z_QUELLE] = R3F_EINS; x.w[R3Z_ZIEL] = R3F_EINS; x.w[R3Z_NEBELFARBE] = 0; x.w[R3Z_ATEST] = 0;
                for (i = 0; i < na; i++) { um[i] = aus[i]; um[i].farbe = aus[i].glanz | 0xFF000000UL; }
                if (gib(&x)) tr->dreiecke(um, ina, n);
            }
        }
        neuz = 1;
    } else { if (neuz || neb) { if (!gib(&z)) { na = ni = 0; return; } neuz = 0; } else { if (z.tex[0]) z.tex[0]->zuletzt = ++uhr; if (z.tex[1]) z.tex[1]->zuletzt = uhr; } tr->dreiecke(aus, ina, n); }
    na = ni = 0;
}
static void drei(const R3TL *a, const R3TL *b, const R3TL *c)
{
    if (Z(R3Z_WEG)) { float f = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y); if (Z(R3Z_WEG) == R3W_RECHTS ? f > 0 : f < 0) return; }   /* y nach unten: f > 0 laeuft rechtsherum */
    if (na + 3 > NAUS) raus_();
    aus[na] = *a; aus[na + 1] = *b; aus[na + 2] = *c; if (!Z(R3Z_VERLAUF)) { aus[na + 1].farbe = aus[na + 2].farbe = a->farbe; aus[na + 1].glanz = aus[na + 1].glanz & 0xFF000000UL | a->glanz & 0xFFFFFFUL; aus[na + 2].glanz = aus[na + 2].glanz & 0xFF000000UL | a->glanz & 0xFFFFFFUL; }
    ina[ni++] = na; ina[ni++] = (WORD)(na + 1); ina[ni++] = (WORD)(na + 2); na += 3;
}
static void strich(const R3TL *a, const R3TL *b)   /* Linie: ein Punkt breit, als zwei Dreiecke */
{
    R3TL p[4]; float dx = b->x - a->x, dy = b->y - a->y, l; DWORD w = Z(R3Z_WEG);
    l = (float)sqrt(dx * dx + dy * dy); if (l < 0.001f) { dx = 1; dy = 0; l = 1; p[1] = p[2] = *a; p[1].x += 1; p[2].x += 1; } else p[1] = p[2] = *b;
    p[0] = p[3] = *a; dx *= 0.5f / l; dy *= 0.5f / l;
    p[0].x += dy; p[0].y -= dx; p[1].x += dy; p[1].y -= dx; p[2].x -= dy; p[2].y += dx; p[3].x -= dy; p[3].y += dx;
    Z(R3Z_WEG) = 0; drei(&p[0], &p[1], &p[2]); drei(&p[0], &p[2], &p[3]); Z(R3Z_WEG) = w;
}
static void punkt(const R3TL *a)
{
    R3TL p[4]; DWORD w = Z(R3Z_WEG); p[0] = p[1] = p[2] = p[3] = *a; p[0].x -= 0.5f; p[3].x -= 0.5f; p[1].x += 0.5f; p[2].x += 0.5f; p[0].y -= 0.5f; p[1].y -= 0.5f; p[2].y += 0.5f; p[3].y += 0.5f;
    Z(R3Z_WEG) = 0; drei(&p[0], &p[1], &p[2]); drei(&p[0], &p[2], &p[3]); Z(R3Z_WEG) = w;
}
/* Ecken der Figur Nr. i holen; 0 = keine mehr */
static int figur(WORD art, WORD i, WORD n, WORD *k)
{
    switch (art) {
    case R3P_PUNKTE: k[0] = i; return i < n;
    case R3P_LINIEN: k[0] = (WORD)(2 * i); k[1] = (WORD)(2 * i + 1); return 2 * i + 1 < n;
    case R3P_LINIENZUG: k[0] = i; k[1] = (WORD)(i + 1); return i + 1 < n;
    case R3P_DREIECKE: k[0] = (WORD)(3 * i); k[1] = (WORD)(3 * i + 1); k[2] = (WORD)(3 * i + 2); return 3 * i + 2 < n;
    case R3P_STREIFEN: k[0] = i; k[1] = (WORD)(i + 1 + (i & 1)); k[2] = (WORD)(i + 2 - (i & 1)); return i + 2 < n;
    case R3P_FAECHER: k[0] = 0; k[1] = (WORD)(i + 1); k[2] = (WORD)(i + 2); return i + 2 < n;
    }
    return 0;
}
static void k_draw(WORD art, const R3TL *e, WORD n, const WORD *ix, WORD m)
{
    WORD i, k[3], j; if (!offen) return; if (!ix) m = n;
    for (i = 0; figur(art, i, m, k); i++) {
        WORD z = (WORD)(art >= R3P_DREIECKE ? 3 : art == R3P_PUNKTE ? 1 : 2);
        if (ix) for (j = 0; j < z; j++) k[j] = ix[k[j]];
        for (j = 0; j < z && k[j] < n; j++) ; if (j < z) continue;
        if (z == 3) drei(&e[k[0]], &e[k[1]], &e[k[2]]); else if (z == 2) strich(&e[k[0]], &e[k[1]]); else punkt(&e[k[0]]);
    }
    raus_();
}

/* ---- Lage und Licht ------------------------------------------------------------------------------------------------------------- */
typedef struct { float x, y, z, w, c[4], s[3], u0, v0, u1, v1; BYTE da, aus; } RAUM;   /* Schnittraum; aus: Bits der verletzten Ebenen */
#define NC 11                                      /* c .. v1 */
static void drehen(const R3MAT *m, float x, float y, float z, float *e) { int i; for (i = 0; i < 3; i++) e[i] = x * m->m[0][i] + y * m->m[1][i] + z * m->m[2][i]; }
static void norm(float *v) { float l = v[0] * v[0] + v[1] * v[1] + v[2] * v[2]; if (l > 1e-20f) { l = 1 / (float)sqrt(l); v[0] *= l; v[1] *= l; v[2] *= l; } }
static void rechnen(void)                          /* Matrizen und Lichter nach einer Aenderung */
{
    int i; float v[3];
    R3Mal(&wk, &mat[R3M_WELT], &mat[R3M_KAMERA]); R3Mal(&wkp, &wk, &mat[R3M_PROJ]);
    for (i = 0; i < 8; i++) if (li[i].art) {
        const R3MAT *k = &mat[R3M_KAMERA];
        drehen(k, li[i].x, li[i].y, li[i].z, v); lk[i].x = v[0] + k->m[3][0]; lk[i].y = v[1] + k->m[3][1]; lk[i].z = v[2] + k->m[3][2];
        drehen(k, li[i].rx, li[i].ry, li[i].rz, v); norm(v); lk[i].rx = v[0]; lk[i].ry = v[1]; lk[i].rz = v[2];
        lk[i].ci = (float)cos(li[i].innen); lk[i].ca = (float)cos(li[i].aussen);
    }
    neum = 0;
}
static void licht(const float *p, const float *n, const R3FARBE *md, RAUM *a)   /* Formel von DirectX 7, Kameraraum */
{
    float u[3], d[3], s[3], b[3]; int i, j; DWORD um_ = Z(R3Z_UMGEBUNG);
    u[0] = (float)(um_ >> 16 & 255) / 255; u[1] = (float)(um_ >> 8 & 255) / 255; u[2] = (float)(um_ & 255) / 255; d[0] = d[1] = d[2] = s[0] = s[1] = s[2] = 0;
    b[0] = -p[0]; b[1] = -p[1]; b[2] = -p[2]; norm(b);
    for (i = 0; i < 8; i++) if (li[i].art) {
        const R3LICHT *l = &li[i]; float r[3], f = 1, c;
        if (l->art == R3L_RICHTUNG) { r[0] = -lk[i].rx; r[1] = -lk[i].ry; r[2] = -lk[i].rz; }
        else {
            r[0] = lk[i].x - p[0]; r[1] = lk[i].y - p[1]; r[2] = lk[i].z - p[2]; c = (float)sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
            if (l->weite > 0 && c > l->weite) continue;
            f = l->a0 + l->a1 * c + l->a2 * c * c; f = f > 0 ? 1 / f : 1; if (c > 0) { r[0] /= c; r[1] /= c; r[2] /= c; }
            if (l->art == R3L_KEGEL) {
                c = -(r[0] * lk[i].rx + r[1] * lk[i].ry + r[2] * lk[i].rz);
                if (c <= lk[i].ca) continue;
                if (c < lk[i].ci) { c = (c - lk[i].ca) / (lk[i].ci - lk[i].ca); f *= l->abfall > 0 && l->abfall != 1 ? (float)pow(c, l->abfall) : c; }
            }
        }
        u[0] += f * l->umgebung.r; u[1] += f * l->umgebung.g; u[2] += f * l->umgebung.b;
        c = r[0] * n[0] + r[1] * n[1] + r[2] * n[2]; if (c <= 0) continue;
        d[0] += f * c * l->diffus.r; d[1] += f * c * l->diffus.g; d[2] += f * c * l->diffus.b;
        if (ma.haerte > 0 && Z(R3Z_GLANZ)) {
            for (j = 0; j < 3; j++) r[j] += b[j]; norm(r); c = r[0] * n[0] + r[1] * n[1] + r[2] * n[2];
            if (c > 0) { f *= (float)pow(c, ma.haerte); s[0] += f * l->glanz.r; s[1] += f * l->glanz.g; s[2] += f * l->glanz.b; }
        }
    }
    a->c[0] = md->a; a->c[1] = ma.eigen.r + u[0] * ma.umgebung.r + d[0] * md->r; a->c[2] = ma.eigen.g + u[1] * ma.umgebung.g + d[1] * md->g; a->c[3] = ma.eigen.b + u[2] * ma.umgebung.b + d[2] * md->b;
    a->s[0] = s[0] * ma.glanz.r; a->s[1] = s[1] * ma.glanz.g; a->s[2] = s[2] * ma.glanz.b;
    for (i = 0; i < 4; i++) if (a->c[i] > 1) a->c[i] = 1;
    for (i = 0; i < 3; i++) if (a->s[i] > 1) a->s[i] = 1;
}
static void lage(const R3ECKE *e, RAUM *a)
{
    float *z = &a->x, n[3], p[3]; int i; R3FARBE md;
    for (i = 0; i < 4; i++) z[i] = e->x * wkp.m[0][i] + e->y * wkp.m[1][i] + e->z * wkp.m[2][i] + wkp.m[3][i];
    a->aus = (BYTE)((a->x < -a->w) | (a->x > a->w) << 1 | (a->y < -a->w) << 2 | (a->y > a->w) << 3 | (a->z < 0) << 4 | (a->z > a->w) << 5);
    a->u0 = e->u0; a->v0 = e->v0; a->u1 = e->u1; a->v1 = e->v1; a->da = 1;
    if (Z(R3Z_LICHT) || Z(R3Z_ERZEUGE1)) { drehen(&wk, e->nx, e->ny, e->nz, n); norm(n); }
    md.a = (float)(e->farbe >> 24) / 255; md.r = (float)(e->farbe >> 16 & 255) / 255; md.g = (float)(e->farbe >> 8 & 255) / 255; md.b = (float)(e->farbe & 255) / 255;
    if (Z(R3Z_LICHT)) {
        drehen(&wk, e->x, e->y, e->z, p); for (i = 0; i < 3; i++) p[i] += wk.m[3][i];
        licht(p, n, Z(R3Z_ECKFARBE) ? &md : &ma.diffus, a);
    } else { a->c[0] = md.a; a->c[1] = md.r; a->c[2] = md.g; a->c[3] = md.b; a->s[0] = a->s[1] = a->s[2] = 0; }
    if (Z(R3Z_ERZEUGE1)) { a->u1 = n[0] * 0.5f + 0.5f; a->v1 = 0.5f - n[1] * 0.5f; }
}
static DWORD farbe(float a, float r, float g, float b) { return (DWORD)(a * 255 + 0.5f) << 24 | (DWORD)(r * 255 + 0.5f) << 16 | (DWORD)(g * 255 + 0.5f) << 8 | (DWORD)(b * 255 + 0.5f); }
static void schirm(const RAUM *a, R3TL *e)
{
    float w = 1 / a->w;
    e->x = (a->x * w + 1) * 0.5f * bl.w; e->y = (1 - a->y * w) * 0.5f * bl.h; e->z = a->z * w; e->rhw = w;
    if (e->z < 0) e->z = 0; if (e->z > 1) e->z = 1;
    e->farbe = farbe(a->c[0], a->c[1], a->c[2], a->c[3]); e->glanz = farbe(1, a->s[0], a->s[1], a->s[2]); e->u0 = a->u0; e->v0 = a->v0; e->u1 = a->u1; e->v1 = a->v1;
}
static float abstand(const RAUM *a, int eb) { switch (eb) { case 0: return a->w + a->x; case 1: return a->w - a->x; case 2: return a->w + a->y; case 3: return a->w - a->y; case 4: return a->z; } return a->w - a->z; }
static void zwischen(const RAUM *a, const RAUM *b, float t, RAUM *e) { const float *p = &a->x, *q = &b->x; float *z = &e->x; int i; for (i = 0; i < 4 + NC; i++) z[i] = p[i] + (q[i] - p[i]) * t; }
static WORD schneide(RAUM *v, WORD n, BYTE eb)     /* v: Platz fuer 12; ergibt die Zahl der Ecken */
{
    static RAUM t[12]; WORD i, k, m; int e;
    for (e = 0; e < 6; e++) if (eb >> e & 1) {
        for (i = 0, m = 0; i < n; i++) {
            const RAUM *a = &v[i], *b = &v[(i + 1) % n]; float p = abstand(a, e), q = abstand(b, e);
            if (p >= 0) t[m++] = *a;
            if ((p >= 0) != (q >= 0)) zwischen(a, b, p / (p - q), &t[m++]);
        }
        for (k = 0; k < m; k++) v[k] = t[k]; n = m; if (n < 2) return 0;
    }
    return n;
}
static void k_draw3(WORD art, const R3ECKE *e, WORD n, const WORD *ix, WORD m)
{
    static RAUM v[12]; RAUM *r; R3TL *t, p[3]; WORD i, j, k[3], z = (WORD)(art >= R3P_DREIECKE ? 3 : art == R3P_PUNKTE ? 1 : 2);
    if (!offen || !n) return; if (!ix) m = n;
    if (!(r = holen((DWORD)n * (sizeof(RAUM) + sizeof(R3TL))))) { SetLastError(RD_ERR_NOMEM); return; }
    t = (R3TL *)(r + n); if (neum) rechnen();
    for (i = 0; i < n; i++) r[i].da = 0;
    for (i = 0; figur(art, i, m, k); i++) {
        BYTE und = 63, oder = 0;
        if (ix) for (j = 0; j < z; j++) k[j] = ix[k[j]];
        for (j = 0; j < z && k[j] < n; j++) ; if (j < z) continue;
        for (j = 0; j < z; j++) { RAUM *a = &r[k[j]]; if (!a->da) { lage(&e[k[j]], a); if (!a->aus) schirm(a, &t[k[j]]); } und &= a->aus; oder |= a->aus; }
        if (und) continue;                         /* ganz draussen */
        if (!oder) { if (z == 3) drei(&t[k[0]], &t[k[1]], &t[k[2]]); else if (z == 2) strich(&t[k[0]], &t[k[1]]); else punkt(&t[k[0]]); continue; }
        if (z == 1) continue;
        if (!Z(R3Z_VERLAUF)) { for (j = 0; j < z; j++) v[j] = r[k[j]]; for (j = 1; j < z; j++) { WORD q; for (q = 0; q < 4; q++) v[j].c[q] = v[0].c[q]; for (q = 0; q < 3; q++) v[j].s[q] = v[0].s[q]; } }
        else for (j = 0; j < z; j++) v[j] = r[k[j]];
        if (z == 2) {                              /* Linie: Anfang und Ende kuerzen */
            float a = 0, b = 1; int eb; RAUM w;
            for (eb = 0; eb < 6; eb++) { float x = abstand(&v[0], eb), y = abstand(&v[1], eb), q; if (x >= 0 && y >= 0) continue; if (x < 0 && y < 0) { a = 2; break; } q = x / (x - y); if (x < 0) { if (q > a) a = q; } else if (q < b) b = q; }
            if (a >= b) continue; w = v[0]; zwischen(&w, &v[1], a, &v[2]); zwischen(&w, &v[1], b, &v[3]); schirm(&v[2], &p[0]); schirm(&v[3], &p[1]); strich(&p[0], &p[1]); continue;
        }
        { WORD c = schneide(v, 3, oder); if (c < 3) continue; schirm(&v[0], &p[0]); schirm(&v[1], &p[1]); for (j = 2; j < c; j++) { schirm(&v[j], &p[2]); drei(&p[0], &p[1], &p[2]); p[1] = p[2]; } }
    }
    raus_(); weg_(r);
}

/* ---- Rest der Tabelle -------------------------------------------------------------------------------------------------------------- */
static void k_set(WORD n, DWORD w) { if (offen && n < R3Z_ANZ && Z(n) != w) { Z(n) = w; neuz = 1; } }
static void k_matrix(WORD n, const R3MAT *m) { if (n < R3M_ANZ) { mat[n] = *m; neum = 1; } }
static void k_material(const R3MATERIAL *m) { ma = *m; }
static void k_licht(WORD n, const R3LICHT *l) { if (n < 8) { if (l) li[n] = *l; else li[n].art = R3L_AUS; neum = 1; } }
static void k_clear(WORD was, DWORD f, DWORD t, BYTE s) { if (offen) tr->clear(was, f, t, s); }
static int k_lesen(WORD x, WORD y, WORD w, WORD h, DWORD *z) { return offen && tr->lesen(x, y, w, h, z); }
static void k_park(void) { if (offen && tr->park) tr->park(); }
static int k_neu(void)
{
    R3TEX *t; if (!offen) return 0;
    for (t = texan; t; t = t->nach) t->platz = 0;
    neuz = 1; return tr->neu();
}
static void k_flip(WORD warten)
{
    if (!offen) return;
    tr->flip(warten);
    if (tr->tot() == 2) { k_neu(); return; }
    if (tr->tot()) {                               /* Chip haengt: Rest der Sitzung in Software */
        R3TEX *t; for (t = texan; t; t = t->nach) t->platz = 0;
        DbgPrint("RD3D: Chip antwortet nicht, weiter in Software"); tr->close(); ld->weg(mod); mod = 0; tr = 0; chip = 0;
        if (!nimm(SOFT)) { offen = 0; return; }
        neuz = 1; tr->zustand(&zu);
    }
}
static const R3TAB tab = { sizeof tab, R3FASSUNG, k_open, k_close, k_info, k_kann, k_clear, k_flip, k_neu, k_lesen, k_set, k_draw, k_draw3,
    k_texneu, k_texpal, k_texschl, k_texladen, k_texweg, k_tex, k_matrix, k_material, k_licht, k_texhoehe, k_park };
const R3TAB *R3Kern(const R3LADER *l) { ld = l; return &tab; }
#ifndef R3HOST
static void ende(void) { k_close(); }
extern int atexit(void (*f)(void));
int RdMod32Init(void) { atexit(ende); return 0; }
#endif
