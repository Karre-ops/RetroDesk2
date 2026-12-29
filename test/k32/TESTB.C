/* TESTB.C - Kerntreiber fuer test/boese.sh: Ziele fuer verbotene Zugriffe, Kernfehler auf Befehl, Fehlstart mit Leck (sdk/RD2K32.H)
 * INT 2Fh AH=DEh. Zeile: FEHLER = Speicher, DMA, Abbildung und Busmaster belegen und dann den Start scheitern lassen.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
#define MMIO 0xFEC00000UL                         /* Geraetespeicher, den der Treiber besitzt */
static const KDIENST *d; static u32 *stueck; static u8 *mm; static volatile u32 nichts, tiefe;
static u32 tief(u32 n) { volatile u32 a[64]; u32 i; for (i = 0; i < 64; i++) a[i] = n; tiefe = n; return tief(n + 1) + a[n & 63]; }
static KNACH na; static void __cdecl tiefn(void *g) { (void)g; tief(0); }
static void __cdecl dienst(KREGS *r)
{
    u32 i, a;
    switch (r->ax & 0xFF) {
    case 0: a = (u32)stueck - 0xC0000000UL; r->bx = (u16)(a >> 16); r->cx = (u16)a; for (i = 0; i < 16384 && stueck[i] == 0x5A5A5A5AUL; i++) ; r->dx = (u16)(i == 16384); r->ax = 0x5442; break;
    case 1: r->bx = (u16)tief(0); break;          /* Kernstapel ueberlaufen lassen */
    case 2: r->ax = (u16)d->warteauf(&nichts, r->bx); break;
    case 3: *(volatile u32 *)0xFFFFF000UL = 1; break;   /* Seitenfehler im Kern */
    case 4: na.f = tiefn; d->einreihen(&na); break;   /* ebenso den Stapel der Nacharbeit */
    case 5: a = d->ms(); r->bx = (u16)(a >> 16); r->cx = (u16)a; break;
    default: r->ax = 1; r->cf = 1; return;
    }
    r->cf = 0;
}
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    u32 i, bus; KPCI g; d = k;
    for (; *z; z++) if (z[0] == 'F' && z[1] == 'E') {
        if (!d->hol(65536UL) || !d->puffer(8192, &bus, KP_ISA)) return 9;
        d->dmaan(1, bus, 4096, 0x44); if (!d->abbild(0xFEE00000UL, 4096)) return 10;
        if (!d->pcisuche(0xFFFF, 0x0101, 0, &g)) d->pcischr(g.ort, 4, d->pcilies(g.ort, 4) | 4);
        return 7;
    }
    if (!(stueck = d->hol(65536UL))) return 2; for (i = 0; i < 16384; i++) stueck[i] = 0x5A5A5A5AUL;
    if (!(mm = d->abbild(MMIO, 4096))) return 3;
    d->melde("TESTB: Speicher %x, Geraet %x\n", (u32)stueck - 0xC0000000UL, (u32)mm);
    return d->dienst2f(0xDE, dienst) ? 5 : 0;
}
