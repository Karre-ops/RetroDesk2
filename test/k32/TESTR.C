/* TESTR.C - Kerntreiber fuer das Laden ueber TREIBER.LST (test/lader.py, Faelle liste-*). -dSTAND=, -dART=, -dVER=, -dGENAU: QEMU-Netzkarte 10EC:8029 genau statt nach
 * Klasse, -dHAENGT: haengt in start, -dNEIN: nimmt das Geraet nicht. GPL v2 oder spaeter. (c) 2026 Karsten */
#include "RD2K32.H"
void aus(void);
#pragma aux aus = "cli";
static const KDIENST *d;
static int __cdecl pruefe(GERNR g) { (void)g;
#ifdef NEIN
    return 0;
#else
    return 1;
#endif
}
static int __cdecl start(GERNR g)
{
#ifdef HAENGT
    d->melde("TESTR: haengt\n"); (void)g; aus(); for (;;) ;
#else
    d->melde("TESTR: " NAME " an Geraet %u\n", g); return 0;
#endif
}
static int __cdecl ruhe(GERNR g, u32 ms) { (void)g; (void)ms; return 0; }
static void __cdecl ende(GERNR g) { (void)g; }
#ifdef GENAU
static const KPASS pass[] = { { KBUS_PCI, 0x10EC, 0x8029, STAND, 0, 0 } };
#else
static const KPASS pass[] = { { KBUS_PCI, 0xFFFF, 0xFFFF, STAND, 0x020000, 0xFFFF00 } };
#endif
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, pruefe, start, ruhe, 0, 0, ende, 0 }; static const KGEB geb[] = { { KG_GERAETE, 1 } };
extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, NAME, "RD2", VER, ART, geb, 1, pass, 1, &leben };
int __cdecl TreiberStart(const KDIENST *k, const char *z) { d = k; if (*z) d->melde("TESTR: Zeile %s\n", z); return 0; }
