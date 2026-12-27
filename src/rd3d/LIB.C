/* LIB.C - RD3D.LIB: laedt den Kern aus dem RD2-Ordner (oder dem Ordner des Programms) und reicht die Aufrufe weiter (docs/RD3D.md).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD3DDRV.H"
static const R3TAB *t; static void *kern;
#ifdef R3HOST
const R3TREIBER *R3Treiber_soft(void);
static void *laden(const char *n) { return (void *)n; }
static void *proc(void *m, const char *n) { (void)m; (void)n; return (void *)R3Treiber_soft; }
static void weg(void *m) { (void)m; }
#else
static void *laden(const char *n)                  /* erst der RD2-Ordner, dann der des Programms */
{
    static char p[96]; SYSINFO si; WORD i = 0; const char *q = n; void *m;
    KernInfo(&si); while (si.home[i] && i < 80) { p[i] = si.home[i]; i++; } if (i && p[i - 1] != '\\') p[i++] = '\\';
    while (*q && i < 95) p[i++] = *q++; p[i] = 0;
    return (m = rd32_modload(p)) != 0 ? m : rd32_modload(n);
}
#define proc rd32_modproc
#define weg rd32_modfree
#endif
static const R3LADER ld = { sizeof ld, R3FASSUNG, laden, proc, weg };
int R3Open(HWND f, WORD w, WORD h, WORD bpp, WORD art)
{
    if (!t) {
#ifdef R3HOST
        t = R3Kern(&ld);
#else
        const R3TAB *(*k)(const R3LADER *);
        SYSINFO si; KernInfo(&si);
        if (!(kern = laden(si.fpu ? "RD3D.M32" : "RD3DE.M32"))) return 0;   /* ohne 387: eigene Fassung */
        if (!(k = (const R3TAB *(*)(const R3LADER *))rd32_modproc(kern, "R3Kern")) || !(t = k(&ld)) || t->fassung != R3FASSUNG || t->groesse < sizeof *t) { t = 0; rd32_modfree(kern); SetLastError(RD_ERR_FORMAT); return 0; }
#endif
    }
    return t->open(f, w, h, bpp, art);
}
void R3Close(void) { if (t) t->close(); }
void R3Info(R3INFO *i) { if (t) t->info(i); else { BYTE *p = (BYTE *)i; WORD n = sizeof *i; while (n--) *p++ = 0; } }   /* vor R3Open: alles 0 */
WORD R3Kann(DWORD m) { return t ? t->kann(m) : R3_FEHLT; }
void R3Clear(WORD w, DWORD f, float z, BYTE s) { t->clear(w, f, z <= 0 ? 0 : z >= 1 ? 0xFFFFFFFFUL : (DWORD)(z * 65535) * 65537UL, s); }
void R3Flip(WORD w) { t->flip(w); }
void R3Park(void) { if (t) t->park(); }
int  R3Neu(void) { return t->neu(); }
int  R3Lesen(WORD x, WORD y, WORD w, WORD h, DWORD *a) { return t->lesen(x, y, w, h, a); }
void R3Set(WORD z, DWORD w) { t->set(z, w); }
void R3SetF(WORD z, float w) { t->set(z, *(DWORD *)&w); }
void R3Draw(WORD a, const R3TL *e, WORD n) { t->draw(a, e, n, 0, 0); }
void R3DrawIndex(WORD a, const R3TL *e, WORD n, const WORD *i, WORD m) { t->draw(a, e, n, i, m); }
void R3Draw3(WORD a, const R3ECKE *e, WORD n) { t->draw3(a, e, n, 0, 0); }
void R3Draw3Index(WORD a, const R3ECKE *e, WORD n, const WORD *i, WORD m) { t->draw3(a, e, n, i, m); }
R3TEX *R3TexNeu(WORD w, WORD h, WORD f, WORD m) { return t->texneu(w, h, f, m); }
void R3TexPal(R3TEX *x, const DWORD *p) { t->texpal(x, p); }
void R3TexSchluessel(R3TEX *x, DWORD c) { t->texschl(x, c); }
int  R3TexLaden(R3TEX *x, const void *d, WORD z) { return t->texladen(x, d, z); }
int  R3TexHoehe(R3TEX *x, const BYTE *h, float s) { return t->texhoehe(x, h, &s); }
void R3TexWeg(R3TEX *x) { t->texweg(x); }
void R3Tex(WORD s, R3TEX *x) { t->tex(s, x); }
void R3Matrix(WORD w, const R3MAT *m) { t->matrix(w, m); }
void R3Material(const R3MATERIAL *m) { t->material(m); }
void R3Licht(WORD n, const R3LICHT *l) { t->licht(n, l); }
