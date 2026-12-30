/* XMS.C - XMS 3.0 fuer die V86-Aufgaben und die Speicherfunktionen von INT 15h (docs/KERN32.md)
 * Ein Handle ist immer am Stueck im physischen Speicher (wie bei HIMEM), deshalb gibt Lock die echte Adresse. */
#include "K.H"
#define NH 64                                     /* fuer XMS; dahinter die Stuecke fuer DPMI-Bloecke und Treiber */
static struct HAND { u8 da, lock; u16 id, nx, eig; u32 p, n; } *h;   /* p, n in KB; eig: PSP, fuer das Aufraeumen nach einem Absturz; nx: Kette nach Adressen ab h[0], 0 = Ende */
static u32 nh;                                    /* letzter Eintrag */
int ohnexms; static u32 b0, bn; static u8 hma, a20g; static u32 a20n;   /* a20g: global eingeschaltet, zaehlt in a20n einmal mit */
static u16 hmaeig;

void xms_vor(u32 stueck) { nh = NH + stueck; h = (struct HAND *)kalloc((nh + 1) * sizeof *h); }
static void ein(u32 i) { u32 v = 0; while (h[v].nx && h[h[v].nx].p < h[i].p) v = h[v].nx; h[i].nx = h[v].nx; h[v].nx = (u16)i; h[i].da = 1; }
static void aus(u32 i) { u32 v = 0; while (h[v].nx && h[v].nx != i) v = h[v].nx; if (h[v].nx) h[v].nx = h[i].nx; h[i].da = 0; }
static void c5(u8 *p) { p[0] = 0xEA; W(p + 1) = S_C5 * 4; W(p + 3) = STUBS >> 4; }   /* CALL 5 im PSP fuehrt ueber F01D:FEF0 nach 0:C0 oder, mit A20, nach FFFF:D0, solange niemand die HMA benutzt */
void hma_c5(void) { c5((u8 *)P2V(0x1000C0UL)); }
void xms_init(void) { b0 = (xms0 + 4095) >> 12 << 2; bn = (xms0 + xmsn) >> 12 << 2; bn = bn > b0 ? bn - b0 : 0; hma_c5(); c5((u8 *)0xC0); }

static u32 luecke(u32 n, u32 *gr)                 /* erste Luecke mit n KB: Anfang + 1, 0 = keine; *gr = groesste */
{
    u32 a = b0, e, i = 0, best = 0, erg = 0; n = (n + 3) & ~3UL;   /* immer ganze Seiten */
    for (;;) {
        do i = h[i].nx; while (i && !h[i].n);
        e = i ? h[i].p : b0 + bn;
        if (e - a > best) best = e - a;
        if (!erg && e - a >= n) erg = a + 1;
        if (!i) break;
        a = h[i].p + ((h[i].n + 3) & ~3UL);
    }
    if (gr) *gr = best;
    return erg;
}
static u32 frei(void) { u32 i, s = bn; for (i = h[0].nx; i; i = h[i].nx) s -= (h[i].n + 3) & ~3UL; return s; }
u32 kb_frei(void) { return frei(); }
u32 kb_alloc(u32 *k, int id)                      /* bis zu *k Seiten am Stueck; physische Adresse, 0 = nichts */
{
    u32 i, g, a, n = *k * 4;
    a = luecke(n, &g); if (!a) { n = g; if (!n || !(a = luecke(n, 0))) return 0; }
    if (id > KB_TREIBER) for (i = h[0].nx; i; i = h[i].nx) if (h[i].id == id && h[i].p + h[i].n == a - 1) { h[i].n += n; *k = n >> 2; return (a - 1) << 10; }   /* ein DPMI-Block waechst: gleiches Stueck */
    for (i = NH + 1; i <= nh && h[i].da; i++) ;
    if (i > nh) return 0;
    h[i].id = (u16)id; h[i].p = a - 1; h[i].n = n; ein(i); *k = n >> 2; return (a - 1) << 10;
}
u32 kb_kurz(int id, u32 p, u32 n)                 /* von hinten hoechstens n Seiten zurueck; p: physische Adresse der letzten Seite. Liefert, wie viele es waren */
{
    u32 i; p >>= 10; for (i = h[0].nx; i; i = h[i].nx) if (h[i].id == id && p >= h[i].p && p < h[i].p + h[i].n) {
        if (n > h[i].n >> 2) n = h[i].n >> 2; if (!(h[i].n -= n << 2)) aus(i); return n; }
    return n;
}
#define FUELL(i) { if (k_pruef && h[i].id <= KB_TREIBER) kset(P2V(h[i].p << 10), 0xCC, h[i].n << 10); }   /* Pruefmodus: wer nach der Freigabe noch hineingreift, faellt auf */
void kb_free1(u32 p) { u32 i; for (i = NH + 1; i <= nh; i++) if (h[i].da && h[i].p << 10 == p) { FUELL(i); aus(i); } }
u32 kb_menge(int id) { u32 i, s = 0; for (i = h[0].nx; i; i = h[i].nx) if (i > NH && h[i].id == id) s += h[i].n >> 2; return s; }   /* Seiten */
void kb_free(int id) { u32 v, i; for (v = 0; (i = h[v].nx) != 0; ) if (i > NH && h[i].id == id) { FUELL(i); h[v].nx = h[i].nx; h[i].da = 0; } else v = i; }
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
    case 0x02: if (!hma) FEHL(0x93); hma = 0; hma_c5(); AX(f) = 1; return;
    case 0x03: case 0x05: if (AH(f) == 5) a20n++; else if (!a20g) { a20g = 1; a20n++; } k_a20(1); AX(f) = 1; BL(f) = 0; return;
    case 0x04: case 0x06: if (AH(f) == 4) { if (a20g) { a20g = 0; a20n--; } } else if (a20n > a20g) a20n--; if (a20n) FEHL(0x94); k_a20(0); AX(f) = 1; BL(f) = 0; return;
    case 0x07: AX(f) = k_a20da; BL(f) = 0; return;
    case 0x08: luecke(0, &g); n = frei(); if (g > 0xFFFF) g = 0xFFFF; if (n > 0xFFFF) n = 0xFFFF;
        AX(f) = (u16)g; DX(f) = (u16)n; BL(f) = (u8)(n ? 0 : 0xA0); return;
    case 0x88: luecke(0, &g); f->eax = g; f->edx = frei(); f->ecx = ((b0 + bn) << 10) - 1; BL(f) = (u8)(g ? 0 : 0xA0); return;
    case 0x09: case 0x89: n = gross ? f->edx : DX(f); if (n > bn) FEHL(0xA0);
        for (i = 1; i <= NH && h[i].da; i++) ;
        if (i > NH) FEHL(0xA1);
        if (!(a = luecke(n, 0))) FEHL(0xA0);
        h[i].lock = 0; h[i].id = 0; h[i].eig = dos_psp(); h[i].p = a - 1; h[i].n = n; ein(i); DX(f) = (u16)i; AX(f) = 1; BL(f) = 0; return;
    case 0x0B: { u8 *q = LIN(f->ds, f->esi); u8 b[16]; kcpy(b, q, 16); i = W(b + 4) && W(b + 10) ? k_a20da : k_a20(1); e = verschieben(b); k_a20(i); } if (e) FEHL(e); AX(f) = 1; BL(f) = 0; return;
    }
    if (AH(f) < 0x0A || (AH(f) > 0x0F && AH(f) != 0x8E && AH(f) != 0x8F)) FEHL(0x80);
    if (!hd || hd > NH || !h[hd].da) FEHL(0xA2);
    switch (AH(f)) {
    case 0x0A: if (h[hd].lock) FEHL(0xAB); aus(hd); break;
    case 0x0C: if (h[hd].lock == 255) FEHL(0xAC); h[hd].lock++; a = h[hd].p << 10; DX(f) = (u16)(a >> 16); BX(f) = (u16)a; AX(f) = 1; return;
    case 0x0D: if (!h[hd].lock) FEHL(0xAA); h[hd].lock--; break;
    case 0x0E: case 0x8E: for (n = 0, i = 1; i <= NH; i++) if (!h[i].da) n++;
        BH(f) = h[hd].lock; if (gross) { CX(f) = (u16)n; f->edx = h[hd].n; } else { BL(f) = (u8)n; DX(f) = (u16)(h[hd].n > 0xFFFF ? 0xFFFF : h[hd].n); }
        AX(f) = 1; return;
    case 0x0F: case 0x8F: n = gross ? f->ebx : BX(f);
        if (h[hd].lock) FEHL(0xAB); if (n > bn) FEHL(0xA0);
        if (n > h[hd].n) {
            u32 alt = h[hd].p, an = h[hd].n;
            for (g = b0 + bn, i = h[0].nx; i; i = h[i].nx) if (h[i].n && h[i].p >= alt + an) { g = h[i].p; break; }
            if (!an || alt + n > g) {             /* ohne Inhalt: die Adresse kann laengst in einem anderen Block liegen */
                if (!(a = luecke(n, 0))) FEHL(0xA0);
                kcpy(P2V((a - 1) << 10), P2V(alt << 10), an << 10); aus(hd); h[hd].p = a - 1; ein(hd);
            }
        }
        h[hd].n = n; break;
    default: FEHL(0x80);
    }
    AX(f) = 1; BL(f) = 0;
}
void xms_weg(u16 p, int da)                       /* da 0: abgestuerztes Programm, alles zurueck; 1: ordentliches Ende, der Rest bleibt wie bei HIMEM belegt und gehoert niemandem mehr */
{
    u32 i; for (i = 1; i <= NH; i++) if (h[i].da && h[i].eig == p) { if (!da) aus(i); h[i].eig = 0; } if (hma && hmaeig == p) { hma = (u8)da; hmaeig = 0; if (!da) hma_c5(); }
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
    if (AH(f) == 0x24 && AL(f) < 4) { if (AL(f) == 3) BX(f) = 3; else if (AL(f) == 2) AL(f) = k_a20da; else k_a20(AL(f)); AH(f) = 0; setcf(f, 0); return 1; }
    if (AH(f) == 0x87) {                          /* Block verschieben: Deskriptoren bei ES:SI, CX Woerter */
        u8 *t = LIN(f->es, f->esi); u32 s, d, n = (u32)CX(f) << 1;
        s = W(t + 0x12) | (u32)t[0x14] << 16 | (u32)t[0x17] << 24; d = W(t + 0x1A) | (u32)t[0x1C] << 16 | (u32)t[0x1F] << 24;
        if (!drin(s, n) || !drin(d, n)) { AH(f) = 2; setcf(f, 1); return 1; }
        { int a = k_a20(1); kcpy(d < 0x110000UL ? (u8 *)d : P2V(d), s < 0x110000UL ? (u8 *)s : P2V(s), n); k_a20(a); }
        AH(f) = 0; setcf(f, 0); return 1;
    }
    if (AH(f) == 0x89) { AH(f) = 0xFF; setcf(f, 1); return 1; }
    return 0;
}
