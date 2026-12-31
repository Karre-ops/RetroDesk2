/* TESTS.C - Schicht und Karte zum Pruefen von Gebieten, die ein Treiber liefert, und von Geraeten fuer andere (sdk/RD2K32.H, test/treiber32.sh schicht).
 * -dKARTE: nennt eine ISA-Karte, holt beim start das Gebiet 6 und meldet dort einen Bus an. Sonst: SCSI.K32 als Attrappe, findet an jedem Bus zwei Laufwerke und
 * nennt ein Geraet fuer einen anderen Treiber. GPL v2 oder spaeter. (c) 2026 Karsten */
#include "RD2K32.H"
#ifdef KARTE
#define NAME "KARTE"
#else
#define NAME "SCHICHT"
#endif
typedef struct { u16 groesse, fassung; GERNR (__cdecl *bus_an)(GERNR karte); } TAB;
static const KDIENST *d; static const KGERAETE *gt; static const KGRUND *kg;
static int __cdecl ruhe(GERNR g, u32 ms) { (void)ms; d->melde("%s: ruht %u\n", NAME, g); return 0; }
static void __cdecl ende(GERNR g) { d->melde("%s: ende %u\n", NAME, g); }
static GERNR nenne(u32 bus, GERNR eltern, u32 ort, u32 klasse, u32 merk)
{
    KGER k; u32 i; for (i = 0; i < sizeof k; i++) ((u8 *)&k)[i] = 0; k.groesse = sizeof k; k.fassung = 1; k.bus = (u8)bus; k.eltern = (u16)eltern; k.ort = ort; k.klasse = klasse; k.merk = (u8)merk; k.name[0] = 'T'; return gt->neu(&k);
}
#ifdef KARTE
static const TAB *t;
static int __cdecl start(GERNR g)
{
    KGER k; k.groesse = sizeof k; gt->lies(g, &k); if (k.bus == KBUS_SCSI) { d->melde("KARTE: fremdes Geraet %u, Klasse %x\n", g, k.klasse); return 0; }
    if (!(t = (const TAB *)kg->schicht(6, 1))) { d->melde("KARTE: keine Schicht\n"); return 3; }
    d->melde("KARTE: Fassung 2: %x, nochmal %d, bieten hier %d, Bus %u\n", (u32)kg->schicht(6, 2), kg->schicht(6, 1) == t, kg->bieten(7, t), t->bus_an(g)); return 0;
}
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, 0, start, ruhe, 0, 0, ende, 0, 0 };
static const KPASS pass[] = { { KBUS_SCSI, 0xFFFF, 0xFFFF, 0, 0x070000, 0xFF0000 } };
static const KGEB geb[] = { { KG_GERAETE, 1 } }; extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "Testkarte", "RD2", 0x0100, 0, geb, 1, pass, 1, &leben };
#else
static GERNR __cdecl bus_an(GERNR karte) { GERNR g = nenne(KBUS_SCSI, karte, 0, 0xFF0000, 0); d->melde("SCHICHT: Bus %u an Karte %u\n", g, karte); return g; }
static const TAB tab = { sizeof(TAB), 1, bus_an }; static TAB fremd;
static int __cdecl start(GERNR g)
{
    KGER k; int i; k.groesse = sizeof k; gt->lies(g, &k); d->melde("SCHICHT: start %u, Klasse %x, an %u\n", g, k.klasse, k.eltern);
    if (k.klasse == 0xFF0000) { for (i = 0; i < 2; i++) nenne(KBUS_SCSI, g, i << 8, 0, 0); nenne(KBUS_SCSI, g, 0x200, 0x070000, KGN_FREI); } return 0;
}
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, 0, start, ruhe, 0, 0, ende, 0, 0 };
static const KGEB geb[] = { { KG_GERAETE, 1 } }; extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "Testschicht", "RD2", 0x0100, 0, geb, 1, 0, 0, &leben };
#endif
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    (void)z; d = k; if (!(gt = (const KGERAETE *)k->schnittstelle(KG_GERAETE, 1)) || !(kg = (const KGRUND *)k->schnittstelle(KG_GRUND, 1)) || kg->groesse < sizeof(KGRUND)) return 2;
#ifdef KARTE
    d->melde("KARTE: ungenannt %x\n", (u32)k->schnittstelle(6, 1)); return nenne(KBUS_ISA, 0, 0x2F8, 0, 0) ? 0 : 4;
#else
    { int a, b, c, e; fremd.groesse = 5000; a = kg->bieten(6, &fremd); b = kg->bieten(5, &tab); c = kg->bieten(6, k); e = kg->bieten(6, &tab); d->melde("SCHICHT: falsch %d %d %d, richtig %d, zweimal %d\n", a, b, c, e, kg->bieten(6, &tab)); } return 0;
#endif
}
