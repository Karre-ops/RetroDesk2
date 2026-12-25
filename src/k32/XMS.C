/* XMS.C - XMS 3.0 fuer die V86-Aufgaben und die Speicherfunktionen von INT 15h (docs/KERN32.md)
 * Ein Handle ist immer am Stueck im physischen Speicher (wie bei HIMEM), deshalb gibt Lock die echte Adresse. */
#include "K.H"
#define NH 64                                     /* fuer XMS; dahinter NK Stuecke fuer DPMI-Bloecke */
#define NK 128
static struct { u8 da, lock, id; u16 eig; u32 p, n; } h[NH + NK + 1];   /* p, n in KB; eig: PSP, fuer das Aufraeumen nach einem Absturz */
int ohnexms; static u32 b0, bn; static u8 hma, a20n = 1; static u16 hmaeig;

void xms_init(void) { b0 = (xms0 + 4095) >> 12 << 2; bn = (xms0 + xmsn) >> 12 << 2; bn = bn > b0 ? bn - b0 : 0; }

static u32 luecke(u32 n, u32 *gr)                 /* erste Luecke mit n KB: Anfang + 1, 0 = keine; *gr = groesste */
{
    u32 a = b0, e, i, best = 0, erg = 0; int neu; n = (n + 3) & ~3UL;   /* immer ganze Seiten */
    for (;;) {
        e = b0 + bn; neu = 0;
        for (i = 1; i <= NH + NK; i++) if (h[i].da && h[i].n && h[i].p >= a && h[i].p < e) { e = h[i].p; neu = i; }
        if (e - a > best) best = e - a;
        if (!erg && e - a >= n) erg = a + 1;
        if (!neu) break;
        a = h[neu].p + ((h[neu].n + 3) & ~3UL);
    }
    if (gr) *gr = best;
    return erg;
}
static u32 frei(void) { u32 i, s = bn; for (i = 1; i <= NH + NK; i++) if (h[i].da) s -= (h[i].n + 3) & ~3UL; return s; }
u32 kb_frei(void) { return frei(); }
u32 kb_alloc(u32 *k, int id)                      /* bis zu *k Seiten am Stueck; physische Adresse, 0 = nichts */
{
    u32 i, g, a, n = *k * 4;
    for (i = NH + 1; i <= NH + NK && h[i].da; i++) ;
    if (i > NH + NK) return 0;
    a = luecke(n, &g); if (!a) { n = g; if (!n || !(a = luecke(n, 0))) return 0; }
    h[i].da = 1; h[i].id = (u8)id; h[i].p = a - 1; h[i].n = n; *k = n >> 2; return (a - 1) << 10;
}
void kb_free1(u32 p) { u32 i; for (i = NH + 1; i <= NH + NK; i++) if (h[i].da && h[i].p << 10 == p) h[i].da = 0; }
void kb_id(int a, int n) { u32 i; for (i = NH + 1; i <= NH + NK; i++) if (h[i].da && h[i].id == a) h[i].id = (u8)n; }
void kb_free(int id) { u32 i; for (i = NH + 1; i <= NH + NK; i++) if (h[i].da && h[i].id == id) h[i].da = 0; }
static u8 *adr(u16 hd, u32 off, u32 len, int *err, u8 ehd, u8 eof)
{
    if (!hd) { u32 l = ((off >> 16) << 4) + (off & 0xFFFF); if (len > 0x110000UL - l) *err = eof; return (u8 *)l; }
    if (hd > NH || !h[hd].da) { *err = ehd; return 0; }
    if (off > h[hd].n << 10 || len > (h[hd].n << 10) - off) { *err = eof; return 0; }
    return P2V((h[hd].p << 10) + off);
}
static int verschieben(u8 *t)
{
    u32 n = D(t); int e = 0; u8 *s, *d;
    s = adr(W(t + 4), D(t + 6), n, &e, 0xA3, 0xA4); if (e) return e;
    d = adr(W(t + 10), D(t + 12), n, &e, 0xA5, 0xA6); if (e) return e;
    if (n & 1) return 0xA7;
    if (d > s && d < s + n) { while (n) { n--; d[n] = s[n]; } } else kcpy(d, s, n);
    return 0;
}
void xms_ruf(FRAME *f)
{
    u32 n, a, g; int e = 0, i; u16 hd = DX(f); int gross = AH(f) >= 0x80;
#define FEHL(x) do { AX(f) = 0; BL(f) = (u8)(x); return; } while (0)
    switch (AH(f)) {
    case 0x00: AX(f) = 0x0300; BX(f) = 0x0100; DX(f) = 1; return;
    case 0x01: if (hma) FEHL(0x91); hma = 1; hmaeig = dos_psp(); AX(f) = 1; return;
    case 0x02: if (!hma) FEHL(0x93); hma = 0; AX(f) = 1; return;
    case 0x03: case 0x05: a20n++; AX(f) = 1; BL(f) = 0; return;   /* A20 bleibt immer an */
    case 0x04: case 0x06: if (a20n > 1) a20n--; AX(f) = 1; BL(f) = 0; return;
    case 0x07: AX(f) = 1; BL(f) = 0; return;
    case 0x08: luecke(0, &g); n = frei(); if (g > 0xFFFF) g = 0xFFFF; if (n > 0xFFFF) n = 0xFFFF;
        AX(f) = (u16)g; DX(f) = (u16)n; BL(f) = (u8)(n ? 0 : 0xA0); return;
    case 0x88: luecke(0, &g); f->eax = g; f->edx = frei(); f->ecx = ((b0 + bn) << 10) - 1; BL(f) = (u8)(g ? 0 : 0xA0); return;
    case 0x09: case 0x89: n = gross ? f->edx : DX(f); if (n > bn) FEHL(0xA0);
        for (i = 1; i <= NH && h[i].da; i++) ;
        if (i > NH) FEHL(0xA1);
        if (!(a = luecke(n, 0))) FEHL(0xA0);
        h[i].da = 1; h[i].lock = 0; h[i].eig = dos_psp(); h[i].p = a - 1; h[i].n = n; DX(f) = (u16)i; AX(f) = 1; BL(f) = 0; return;
    case 0x0B: if ((e = verschieben(LIN(f->ds, f->esi))) != 0) FEHL(e); AX(f) = 1; BL(f) = 0; return;
    }
    if (AH(f) < 0x0A || (AH(f) > 0x0F && AH(f) != 0x8E && AH(f) != 0x8F)) FEHL(0x80);
    if (!hd || hd > NH || !h[hd].da) FEHL(0xA2);
    switch (AH(f)) {
    case 0x0A: if (h[hd].lock) FEHL(0xAB); h[hd].da = 0; break;
    case 0x0C: if (h[hd].lock == 255) FEHL(0xAC); h[hd].lock++; a = h[hd].p << 10; DX(f) = (u16)(a >> 16); BX(f) = (u16)a; AX(f) = 1; return;
    case 0x0D: if (!h[hd].lock) FEHL(0xAA); h[hd].lock--; break;
    case 0x0E: case 0x8E: for (n = 0, i = 1; i <= NH; i++) if (!h[i].da) n++;
        BH(f) = h[hd].lock; if (gross) { CX(f) = (u16)n; f->edx = h[hd].n; } else { BL(f) = (u8)n; DX(f) = (u16)(h[hd].n > 0xFFFF ? 0xFFFF : h[hd].n); }
        AX(f) = 1; return;
    case 0x0F: case 0x8F: n = gross ? f->ebx : BX(f);
        if (h[hd].lock) FEHL(0xAB); if (n > bn) FEHL(0xA0);
        if (n > h[hd].n) {
            u32 alt = h[hd].p, an = h[hd].n;
            for (g = b0 + bn, i = 1; i <= NH + NK; i++) if (h[i].da && h[i].n && h[i].p >= alt + an && h[i].p < g) g = h[i].p;
            if (alt + n > g) {
                if (!(a = luecke(n, 0))) FEHL(0xA0);
                kcpy(P2V((a - 1) << 10), P2V(alt << 10), an << 10); h[hd].p = a - 1;
            }
        }
        h[hd].n = n; break;
    default: FEHL(0x80);
    }
    AX(f) = 1; BL(f) = 0;
}
void xms_weg(u16 p, int da)                       /* da 0: abgestuerztes Programm, alles zurueck; 1: ordentliches Ende, der Rest bleibt wie bei HIMEM belegt und gehoert niemandem mehr */
{
    u32 i; for (i = 1; i <= NH; i++) if (h[i].da && h[i].eig == p) { h[i].da = (u8)da; h[i].eig = 0; } if (hma && hmaeig == p) { hma = (u8)da; hmaeig = 0; }
}
static int drin(u32 a, u32 n)                     /* ganz unten oder ganz in einem Stueck, das ein Programm ueber XMS bekommen hat: der Rest gehoert Kern, Treibern und DPMI-Programmen */
{
    u32 i, p; if (a < 0x110000UL) return n <= 0x110000UL - a;
    for (i = 1; i <= NH; i++) { p = h[i].p << 10; if (h[i].da && a >= p && a - p <= h[i].n << 10 && n <= (h[i].n << 10) - (a - p)) return 1; }
    return 0;
}
int int15(FRAME *f)
{
    if (AH(f) == 0x88) { AX(f) = 0; setcf(f, 0); return 1; }          /* alles liegt bei XMS */
    if (AX(f) == 0xE801) { AX(f) = BX(f) = CX(f) = DX(f) = 0; setcf(f, 0); return 1; }
    if (AX(f) == 0xE820) { setcf(f, 1); return 1; }
    if (AH(f) == 0x24 && AL(f) < 4) { if (AL(f) == 3) BX(f) = 3; if (AL(f) == 2) AL(f) = 1; AH(f) = 0; setcf(f, 0); return 1; }
    if (AH(f) == 0x87) {                          /* Block verschieben: Deskriptoren bei ES:SI, CX Woerter */
        u8 *t = LIN(f->es, f->esi); u32 s, d, n = (u32)CX(f) << 1;
        s = W(t + 0x12) | (u32)t[0x14] << 16 | (u32)t[0x17] << 24; d = W(t + 0x1A) | (u32)t[0x1C] << 16 | (u32)t[0x1F] << 24;
        if (!drin(s, n) || !drin(d, n)) { AH(f) = 2; setcf(f, 1); return 1; }
        kcpy(d < 0x110000UL ? (u8 *)d : P2V(d), s < 0x110000UL ? (u8 *)s : P2V(s), n);
        AH(f) = 0; setcf(f, 0); return 1;
    }
    if (AH(f) == 0x89) { AH(f) = 0xFF; setcf(f, 1); return 1; }
    return 0;
}
