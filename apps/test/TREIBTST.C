/* TREIBTST.C - Testtreiber fuer RDTREIB.MOD (test/treibdienst.sh, 24.12.2026): benutzt jeden Dienst so, wie es ein Treiber tut.
 * init(n) fuehrt Test n aus und liefert 0 = ok, sonst die Nummer der Stelle, die nicht stimmt.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <i86.h>
#include <conio.h>
#pragma intrinsic(inp, outp, _disable, _enable)
#include "RD2.H"
#include "RD2DRV.H"
static const RDDIENST FAR *d;
static volatile WORD z1, z2, z3; static WORD h1, h2;
static BYTE rtc(BYTE r) { outp(0x70, r); return (BYTE)inp(0x71); }
static void rtcw(BYTE r, BYTE v) { outp(0x70, r); outp(0x71, v); }
static BYTE RDEXPORT uhr1(void FAR *g) { (*(volatile WORD FAR *)g)++; return 0; }                       /* fragt nur: nicht mein Geraet */
static BYTE RDEXPORT uhr2(void FAR *g) { BYTE c = rtc(0x0C); (void)g; if (!(c & 0x40)) return 0; z2++; return 1; }
static BYTE RDEXPORT nie(void FAR *g) { (void)g; z3++; return 0; }
static BYTE RDEXPORT sb(void FAR *g) { (void)g; inp(0x22E); z1++; return 1; }
static void pause(WORD t) { DWORD a = TaktCount(); while (TaktCount() - a < t) ; }
static WORD puffer(void)
{
    static RDPUFFER b[4]; WORD i, e = 0; DWORD a;
    for (i = 0; i < 4 && !e; i++) {
        if (d->puffer(&b[i], 20000)) { e = 1; break; }
        a = ((DWORD)FP_SEG(b[i].p) << 4) + FP_OFF(b[i].p);
        if (a != b[i].bus) e = 2; else if (a >> 16 != (a + 19999) >> 16) e = 3; else if (a + 20000 > 0xA0000UL) e = 4;
    }
    for (i = 0; i < 4; i++) d->pufrei(&b[i]);
    return e;
}
static WORD leitung(void)                         /* Echtzeituhr, IRQ 8, 1024 je Sekunde: zwei Treiber auf einer Leitung */
{
    void FAR * FAR *v = (void FAR * FAR *)MK_FP(0, 0x70 * 4); void FAR *alt = *v; BYTE m = (BYTE)inp(0xA1), b, a; WORD e = 0;
    z1 = z2 = 0;
    if (d->irqan(1, uhr1, 0, 0) || d->irqan(16, uhr1, 0, 0) || d->irqan(6, uhr1, 0, 0)) return 1;   /* Tastatur, zu gross, belegt (Diskette) */
    if (!(h1 = d->irqan(8, uhr1, (void FAR *)&z1, RDI_TEILEN))) return 2;
    if (d->irqan(8, uhr2, 0, 0)) e = 3;            /* belegt und nicht teilbar */
    if (!(h2 = d->irqan(8, uhr2, 0, RDI_TEILEN))) e = 4;
    _disable(); a = rtc(0x0A); b = rtc(0x0B); rtcw(0x0A, 0x26); rtcw(0x0B, b | 0x40); rtc(0x0C); _enable();
    pause(146);
    _disable(); rtcw(0x0B, b & ~0x40); rtcw(0x0A, a); rtc(0x0C); _enable();
    DbgHex("TREIBTST: Uhr", z2);
    if (z2 < 700 || z2 > 1300) e = 5; else if (z1 != z2) e = 6;
    d->irqaus(h1); if (*v == alt) e = 7;           /* der zweite haelt die Leitung noch */
    d->irqaus(h2); if (*v != alt || (BYTE)inp(0xA1) != m) e = 8;
    d->irqaus(h2);                                 /* doppelt: ohne Wirkung */
    return e;
}
static void (__interrupt __far *alt3)(void);
static void __interrupt __far kette(void) { z1++; alt3(); }   /* spaeter eingehaengtes Programm, reicht weiter */
static WORD sturm(void)                           /* niemand meldet sich: nach 1000 Mal wird die Leitung gesperrt */
{
    WORD i, e = 0; BYTE m = (BYTE)inp(0x21), n;
    if (!(m & 0x08)) return 1;                    /* IRQ 3 muss frei sein */
    z3 = 0; if (!(h1 = d->irqan(3, nie, 0, 0))) return 2;
    if (inp(0x21) & 8) e = 3;
    for (i = 0; i < 999; i++) { _asm { int 0Bh } }
    if (inp(0x21) & 8) e = 4;
    _asm { int 0Bh }
    n = (BYTE)inp(0x21); if (!(n & 8) || z3 != 1000) e = 5;
    if (!(h2 = d->irqan(3, nie, 0, RDI_TEILEN))) e = 7; else if (inp(0x21) & 8) e = 8;   /* neue Anmeldung oeffnet die Leitung wieder */
    for (i = 0; i < 999; i++) { _asm { int 0Bh } }
    if (inp(0x21) & 8) e = 9;
    { void (__interrupt __far * __far *v)(void) = (void (__interrupt __far * __far *)(void))MK_FP(0, 0x0B * 4);
      _disable(); alt3 = *v; *v = kette; _enable(); for (i = 0; i < 1100; i++) { _asm { int 0Bh } } if (inp(0x21) & 8) e = 10; _disable(); *v = alt3; _enable(); }
    d->irqaus(h2);
    d->irqaus(h1); if ((BYTE)inp(0x21) != m) e = 6;
    {   /* abmelden, waehrend sich noch jemand dahinter eingehaengt hat: sein Vektor bleibt, die Kette geht weiter, danach alles wie vorher */
        void (__interrupt __far * __far *v)(void) = (void (__interrupt __far * __far *)(void))MK_FP(0, 0x0B * 4); void (__interrupt __far *alt)(void) = *v;
        z1 = 0; if (!(h1 = d->irqan(3, nie, 0, 0))) return 11;
        _disable(); alt3 = *v; *v = kette; _enable();
        d->irqaus(h1);
        if (*v != kette) e = 12; else { _asm { int 0Bh } if (z1 != 1) e = 13; }
        if (d->irqan(3, nie, 0, 0)) e = 14;        /* die Leitung hat noch jemand */
        _disable(); *v = alt3; _enable();
        if (!(h1 = d->irqan(3, nie, 0, 0))) e = 15; else d->irqaus(h1);
        if (*v != alt || (BYTE)inp(0x21) != m) e = 16;
    }
    return e;
}
static WORD zeit(void)
{
    DWORD a; WORD i;
    a = TaktCount(); for (i = 0; i < 100; i++) d->warte(1000); a = TaktCount() - a;
    DbgHex("TREIBTST: 100 ms in Takten zu 6,87 ms", a);
    return (WORD)(a < 14 ? 1 : a > 60 ? 2 : 0);
}
static WORD pci(void)
{
    static RDPCI g; WORD e = 0;
    if (!(d->bus & RDB_PCI)) return d->pcisuche(0x1234, 0x1111, 0, &g) && d->pcilies(0, 0) == 0xFFFF ? 0 : 1;
    if (d->pcisuche(0x1234, 0x1111, 0, &g)) return 2;
    if (g.klasse != 0x0300 || (g.bar[0] & 1) || !(g.bar[0] >> 16)) e = 3;
    if (d->pcilies(g.ort, 0) != 0x1234 || !d->pcisuche(0x1234, 0x1111, 1, &g)) e = 4;
    if (d->pcisuche(0x10EC, 0x8029, 1, &g)) e = 5;  /* die zweite von zwei gleichen Karten */
    d->pcischr(g.ort, 0x3C, 0x0B07); if ((d->pcilies(g.ort, 0x3C) & 0xFF) != 7) e = 6;
    return e;
}
static BYTE dsp(BYTE v) { WORD i; for (i = 0; i < 0xFFFF; i++) if (!(inp(0x22C) & 0x80)) { outp(0x22C, v); return 1; } return 0; }
static WORD dma(void)                             /* Sound Blaster: 2000 Bytes Stille mit 8000 Hz ueber Kanal 1, IRQ 5 */
{
    static RDPUFFER b; WORD i, e = 0, r; BYTE FAR *p;
    if (d->dmaan(4, 0, 16, 0x48) != RD_ERR_NOTSUP || d->dmaan(1, 0x1FFF0UL, 32, 0x48) != RD_ERR_NOTSUP) return 1;
    outp(0x226, 1); d->warte(10); outp(0x226, 0); for (i = 0; i < 100 && inp(0x22A) != 0xAA; i++) d->warte(100);
    if (i == 100) return 2;
    if (d->puffer(&b, 2000)) return 3;
    for (p = b.p, i = 0; i < 2000; i++) p[i] = 0x80;
    z1 = 0; if (!(h1 = d->irqan(5, sb, 0, 0))) { d->pufrei(&b); return 4; }
    if (d->dmaan(1, b.bus, 2000, 0x48)) e = 5;
    if (d->dmaaus(1) != 2000) e = 6;
    d->dmaan(1, b.bus, 2000, 0x48);
    dsp(0x40); dsp(131); dsp(0x14); dsp(0xCF); dsp(0x07);
    for (i = 0; i < 146 && !z1; i++) pause(1);
    r = d->dmaaus(1); DbgHex("TREIBTST: DMA Rest", r);
    if (z1 != 1) e = 7; else if (r && r != 2000) e = 8;   /* QEMU laedt den Zaehler am Ende neu und liest 2000, DOSBox-X und der echte 8237 0 */
    d->irqaus(h1); d->pufrei(&b);
    return e;
}
static WORD RDEXPORT init(WORD n)
{
    switch (n) {
    case 1: return puffer();
    case 2: return leitung();
    case 3: return sturm();
    case 4: return zeit();
    case 5: return pci();
    case 6: return dma();
    case 7: return (WORD)(d->irqan(3, nie, 0, 0) ? 0 : 1);   /* vergisst abzumelden: RDTREIB raeumt am Ende auf */
    }
    return 99;
}
static void RDEXPORT done(void) { }
static DRVHEAD tab = { { 'R', 'D', 'R', 'V' }, 99, 0x0100, sizeof(DRVHEAD), "Test", init, done };
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
static WORD RDEXPORT DrvDienst(const RDDIENST FAR *x) { if (x->version >> 8 != 1 || x->groesse < sizeof(RDDIENST)) return RD_ERR_VERSION; d = x; return 0; }
static WORD RDEXPORT leer(void) { return 0; }
static struct { WORD n; FARPROC f[4]; } ex = { 4, { (FARPROC)DrvTab, (FARPROC)leer, (FARPROC)leer, (FARPROC)DrvDienst } };
void FAR * RDAPI RdModInit(void) { return &ex; }
