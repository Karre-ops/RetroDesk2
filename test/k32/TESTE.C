/* TESTE.C - Kerntreiber zum Pruefen der Schnittstelle 1.2 (sdk/RD2K32.H, test/treiber32.sh): ende(), takt(), DMA-Puffer, ISA-DMA, Leitung ohne
 * Besitzer. INT 2Fh AH=DEh. Auch mit einem Kern der Fassung 1.1 ladbar, ende und takt fehlen dann.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
static const KDIENST *d; static volatile u32 takte, zweite, leer3; static int l3;
static void __cdecl takt(void *g) { ++*(volatile u32 *)g; }
static int __cdecl nie(void *g) { (void)g; leer3++; return 0; }
static void __cdecl ende(void *g, u32 art) { d->luft(1000); d->melde("TESTE: ende %u, %x\n", art, (u32)g); }
static u32 puffer(void)                           /* ISA-Puffer verschiedener Groesse, mit verschobenem Anfang; 0 = alle richtig */
{
    static const u32 gr[6] = { 40000, 65536, 61440, 33000, 65536, 4096 }; void *v[6], *f[3]; u32 i, k, bus, e = 0;
    for (k = 0; k < 3; k++) {
        f[k] = d->hol(4096 + k * 20480);
        for (i = 0; i < 6; i++) { v[i] = d->puffer(gr[i], &bus, KP_ISA); if (!v[i]) e |= 1; else if (bus >> 16 != (bus + gr[i] - 1) >> 16 || bus + gr[i] > 0x1000000UL) e |= 2; }
        for (i = 0; i < 6; i++) d->frei(v[i]);
    }
    for (k = 0; k < 3; k++) d->frei(f[k]); if (d->puffer(65537UL, &bus, KP_ISA)) e |= 4;
    return e;
}
static u32 dma(void)                              /* Kanal 1 und 5 gestellt, das Geraet beginnt nie: alles muss noch fehlen */
{
    u32 bus, e = 0; void *p = d->puffer(65536UL, &bus, KP_ISA); if (!p) return 1;
    if (d->dmaan(1, bus, 65536UL, 0x48) || d->dmaaus(1) != 65536UL) e |= 2; if (d->dmaan(1, bus, 5000, 0x48) || d->dmaaus(1) != 5000) e |= 4;
    if (d->dmaan(5, bus, 65536UL, 0x48) || d->dmaaus(5) != 65536UL) e |= 8; d->frei(p); return e;
}
static void __cdecl dienst(KREGS *r)
{
    switch (r->ax & 0xFF) {
    case 0: r->ax = 0x5445; r->bx = (u16)takte; r->cx = (u16)zweite; r->dx = (u16)leer3; break;
    case 1: r->ax = (u16)puffer(); break;
    case 2: r->ax = (u16)dma(); break;
    case 3: r->ax = (u16)(l3 = d->irqan(3, nie, 0, 0)); break;
    case 4: d->irqaus(l3); break;
    case 5: r->ax = (u16)(KD_HAT(d, takt) ? d->takt(takt, (void *)&zweite, 0) : 99); break;   /* den zweiten abmelden */
    default: r->ax = 1; r->cf = 1; return;
    }
    r->cf = 0;
}
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    int e = 0; (void)z; d = k; if (d->fassung >> 8 != 1 || !KD_HAT(d, dienst2f)) return 1; d->melde("TESTE: Start\n");
    if (d->dienst2f(0xDE, dienst)) return 2;
    if (KD_HAT(d, takt)) { e = d->ende(ende, (void *)0x1234) | d->takt(takt, (void *)&takte, 55) | d->takt(takt, (void *)&zweite, 1000); d->melde("TESTE: ende und takt angemeldet, %d\n", e); }
    return e ? 3 : 0;
}
