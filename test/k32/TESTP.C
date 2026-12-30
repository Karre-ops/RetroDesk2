/* TESTP.C - Testtreiber: eine IDE-Platte aus QEMU als Platte mit groesseren Bloecken (test/mehrplatten.py). Zeile: P F W mit P = Platte 0 bis 3, F = Sektoren je Block (1, 2, 4, 8),
 * W = S kurzer Weg oder A Auftraege. Zaehlt Schreibbefehle: ueber 512 Bytes je Block darf keiner kommen. Nicht fuer echte Platten. GPL v2 oder spaeter. (c) 2026 Karsten */
#include "RD2K32.H"
static const KDIENST *d; static const KGERAETE *gt; static const KGRUND *gr; static const KPLATTEN *pt; static u32 io, fak; static u8 sl, art; static u16 id[256];
static int frei(void) { u32 i; for (i = 0; i < 1000000UL; i++) { if (!(kd_in8(io + 7) & 0x80)) return 0; d->warte(5); } return 1; }
static int drq(void) { u32 i; u8 s; for (i = 0; i < 1000000UL; i++) { s = kd_in8(io + 7); if (!(s & 0x80)) { if (s & 0x21) return 1; if (s & 8) return 0; } d->warte(5); } return 1; }
static int __cdecl lauf(void *g, u32 bef, u32 lba, u32 n, void *p_)
{
    u8 *p = (u8 *)p_; (void)g; if (bef == KPB_LEEREN) return 1; if (bef == KPB_SCHREIBEN) d->melde("TESTP: Schreiben ab %u\n", lba); kd_out8(io + 0x206, 2);
    for (lba *= fak, n *= fak; n; n--, lba++, p += 512) {
        if (frei()) return 0x80; kd_out8(io + 6, (u8)(0xE0 | sl | lba >> 24)); d->warte(1); if (frei()) return 0x80;
        kd_out8(io + 2, 1); kd_out8(io + 3, (u8)lba); kd_out8(io + 4, (u8)(lba >> 8)); kd_out8(io + 5, (u8)(lba >> 16)); kd_out8(io + 7, (u8)(bef == KPB_SCHREIBEN ? 0x30 : 0x20)); d->warte(1);
        if (drq()) return 0x20; if (bef == KPB_SCHREIBEN) kd_outs16(io, p, 256); else kd_ins16(io, p, 256); if (frei()) return 0x80;
    }
    return 0;
}
static int __cdecl absenden(void *g, KAUFTRAG *a) { int e = lauf(g, a->befehl, a->block, a->zahl, a->puffer); gr->fertig(a, e, e ? 0 : a->laenge); return 0; }
static void __cdecl abbrechen(void *g, KAUFTRAG *a) { (void)g; (void)a; }
static void __cdecl ruecksetzen(void *g, int stufe) { (void)g; (void)stufe; }
static int __cdecl start(GERNR g)
{
    KPLATTE2 p; u32 i; int e; if (d->nimm(KN_PORT, io, 8, 0) || d->nimm(KN_PORT, io + 0x206, 1, 0)) return 1;
    kd_out8(io + 0x206, 2); kd_out8(io + 6, (u8)(0xE0 | sl)); d->warte(10); kd_out8(io + 7, 0xEC); if (drq()) return 2; kd_ins16(io, id, 256); kd_in8(io + 7);
    for (i = 0; i < sizeof p; i++) ((u8 *)&p)[i] = 0; p.groesse = sizeof p; p.fassung = 1; p.geraet = g; p.name[0] = 'T'; p.name[1] = 'P'; p.sektoren = (id[60] | (u32)id[61] << 16) / fak; p.maxn = 128;
    p.blockgroesse = 768; if (art == 'S') p.sofort = lauf; else { p.absenden = absenden; p.abbrechen = abbrechen; p.ruecksetzen = ruecksetzen; }
    if (pt->anmelden(&p) != -1) d->melde("TESTP: 768 angenommen\n"); p.blockgroesse = fak * 512; e = pt->anmelden(&p); d->melde("TESTP: Nummer %d\n", e); return e < 0 ? 3 : 0;
}
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, 0, start }; static const KGEB geb[] = { { KG_GRUND, 1 }, { KG_GERAETE, 1 }, { KG_PLATTE, 1 } };
extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "Testplatte P", "RD2", 0x0100, 0, geb, 3, 0, 0, &leben };
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    KGER e; u32 i; d = k; i = z[0] - '0'; io = i & 2 ? 0x170 : 0x1F0; sl = (u8)((i & 1) << 4); fak = z[2] - '0'; art = z[4];
    gt = (const KGERAETE *)k->schnittstelle(KG_GERAETE, 1); gr = (const KGRUND *)k->schnittstelle(KG_GRUND, 1); pt = (const KPLATTEN *)k->schnittstelle(KG_PLATTE, 1); if (!gt || !gr || !pt) return 1;
    for (i = 0; i < sizeof e; i++) ((u8 *)&e)[i] = 0; e.groesse = sizeof e; e.fassung = 1; e.bus = KBUS_ISA; e.ort = (u16)io; e.klasse = 0x010100; e.name[0] = 'T'; e.name[1] = 'P'; return !gt->neu(&e);
}
