/* TESTH.C - Kerntreiber, der den Start verdirbt (test/lader.py, Faelle sicher-*). Zeile: H haengt gesperrt, I haengt mit offenen Interrupts, P Ausnahme beim Laden,
 * F Fehler 5, N haengt erst 2 s nach dem Laden, sonst gut. GPL v2 oder spaeter. (c) 2026 Karsten */
#include "RD2K32.H"
void aus(void); void an(void);
#pragma aux aus = "cli";
#pragma aux an = "sti";
static const KDIENST *d; static KZEIT z;
static void __cdecl ende(void *g) { (void)g; d->melde("TESTH: haengt spaet\n"); aus(); for (;;) ; }
int __cdecl TreiberStart(const KDIENST *k, const char *q)
{
    d = k; d->melde("TESTH: laedt %s\n", q);
    if (*q == 'H') { aus(); for (;;) ; } if (*q == 'I') { an(); for (;;) ; } if (*q == 'P') *(volatile u32 *)0xE0000000UL = 1;
    if (*q == 'F') return 5; if (*q == 'N') { z.f = ende; if (d->zeitan(&z, 2000, 0)) return 6; } return 0;
}
