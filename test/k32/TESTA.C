/* TESTA.C - Testtreiber fuer Auftraege (sdk/RD2K32.H, Gebiete 1, 2, 5; test/treiber32.sh, Fall auftrag). Erste Platte am PIIX aus QEMU, LBA28. Zeile: D Busmaster-DMA mit Leitung 14,
 * F Faden mit PIO. Schalter B=n: der naechste Auftrag geht schief, siehe absenden(); T=1: Zahlen ins Protokoll. Nicht fuer echte Platten. GPL v2 oder spaeter. (c) 2026 Karsten */
#include "RD2K32.H"
static const KDIENST *d; static const KGERAETE *gt; static const KGRUND *gr; static const KSPEICHER *sp; static const KPLATTEN *pt;
static u8 dma, boese, art, *prd; static u32 prdbus, bm, zahl, direkt, maxst; static u16 id[256]; static KAUFTRAG *akt, *haengt, fremd; static KWARTE los; static KZEIT spaet;
static int frei(void) { u32 i; for (i = 0; i < 1000000UL; i++) { if (!(kd_in8(0x1F7) & 0x80)) return 0; d->warte(5); } return 1; }
static int drq(void) { u32 i; u8 s; for (i = 0; i < 1000000UL; i++) { s = kd_in8(0x1F7); if (!(s & 0x80)) { if (s & 0x21) return 1; if (s & 8) return 0; } d->warte(5); } return 1; }
static void stelle(u32 lba, u32 n, u8 b) { kd_out8(0x1F6, (u8)(0xE0 | lba >> 24)); d->warte(1); kd_out8(0x1F2, (u8)n); kd_out8(0x1F3, (u8)lba); kd_out8(0x1F4, (u8)(lba >> 8)); kd_out8(0x1F5, (u8)(lba >> 16)); kd_out8(0x1F7, b); d->warte(1); }
static void fertig(KAUFTRAG *a, long e)           /* mit den Unarten, die sich erst hier zeigen */
{
    u8 b = art; u32 n = a->laenge; art = 0; if (b == 6 && n) n -= 512; if (b == 8) gr->fertig(&fremd, 0, 0);
    gr->fertig(a, e, n); if (b == 5) gr->fertig(a, e, n);
}
static int __cdecl irq(void *g)
{
    KAUFTRAG *a = akt; u8 s = kd_in8(bm + 2); (void)g; if (!(s & 4)) return 0; kd_out8(bm, 0); kd_out8(bm + 2, 6); s = (u8)(s & 2 | kd_in8(0x1F7) & 0x21); akt = 0; if (a) fertig(a, s ? 0x20 : 0); return 1;
}
static void start_dma(KAUFTRAG *a)
{
    u32 i, *p = (u32 *)prd, wr = a->befehl == KPB_SCHREIBEN; for (i = 0; i < a->stuecke; i++) { p[i * 2] = a->liste[i].bus; p[i * 2 + 1] = a->liste[i].n & 0xFFFF | (i + 1 == a->stuecke ? 0x80000000UL : 0); }
    kd_out8(0x3F6, 0); frei(); kd_out8(bm, 0); kd_out8(bm + 2, 6); kd_out16(bm + 4, (u16)prdbus); kd_out16(bm + 6, (u16)(prdbus >> 16)); kd_out8(bm, (u8)(wr ? 0 : 8)); akt = a; stelle(a->block, a->zahl, (u8)(wr ? 0xCA : 0xC8)); kd_out8(bm, (u8)(wr ? 1 : 9));
}
static int pio(KAUFTRAG *a)
{
    u32 i; u8 *p = (u8 *)a->puffer; kd_out8(0x3F6, 2); if (frei()) return 0x80;
    for (i = 0; i < a->zahl; i++, p += 512) { stelle(a->block + i, 1, (u8)(a->befehl == KPB_SCHREIBEN ? 0x30 : 0x20)); if (drq()) return 0x20; if (a->befehl == KPB_SCHREIBEN) kd_outs16(0x1F0, p, 256); else kd_ins16(0x1F0, p, 256); if (frei()) return 0x80; if (!(i & 7)) d->abgeben(); }
    return 0;
}
static void __cdecl faden(void *g) { KAUFTRAG *a; (void)g; for (;;) { d->harre(&los, KW_IMMER); if ((a = akt) != 0) { int e = pio(a); akt = 0; fertig(a, e); } } }
static void __cdecl zuspaet(void *g) { (void)g; if (haengt) { gr->fertig(haengt, 0, haengt->laenge); haengt = 0; } }
/* B=1 fertig erst nach abbrechen, 2 erst nach dem Zuruecksetzen des Geraets, 3 des Controllers, 4 nie (spaeter doch noch), 5 zweimal, 6 ein Sektor zu wenig, 7 abgelehnt, 8 dazu ein fremder Auftrag */
static int __cdecl absenden(void *g, KAUFTRAG *a)
{
    (void)g; zahl++; if (a->stuecke > maxst) maxst = a->stuecke; if (a->stuecke && (u32)a->liste[0].p < 0x100000UL) direkt++;
    if (a->befehl == KPB_LEEREN) { frei(); kd_out8(0x3F6, 2); kd_out8(0x1F7, 0xE7); d->warte(1); if (frei()) return 0x80; gr->fertig(a, 0, 0); return 0; }   /* schon hier fertig */
    art = boese; boese = 0; if (art == 7) { art = 0; return 0x20; } if (art && art < 5) { haengt = a; if (art == 4) d->zeitan(&spaet, dma ? 20000 : 50000, 0); return 0; }
    if (dma) start_dma(a); else { akt = a; d->wecke(&los); } return 0;
}
static void loes(void) { KAUFTRAG *a = haengt; haengt = 0; art = 0; if (a) gr->fertig(a, KA_ABGEBROCHEN, 0); }
static void __cdecl abbrechen(void *g, KAUFTRAG *a) { (void)g; d->melde("TESTA: abbrechen %u\n", a->block); if (art == 1) loes(); }
static void __cdecl ruecksetzen(void *g, int stufe) { (void)g; d->melde("TESTA: ruecksetzen %d\n", stufe); if (art == stufe + 1) loes(); }
static int speicher(void)                         /* dmahol und stuecke: Ausrichtung, Grenze, hoechste Adresse, Zahl */
{
    KDMA b; KSTUECK l[20]; u32 k, i, n; u8 *p, *q; int f = 0; for (i = 0; i < sizeof b; i++) ((u8 *)&b)[i] = 0; b.groesse = sizeof b; b.fassung = 1; b.stuecke = 1;
    b.ausr = 0x4000; b.grenze = 0x10000; k = 20; p = (u8 *)sp->dmahol(&b, 0x6000, l, &k); if (!p || k != 1 || l[0].bus & 0x3FFF || l[0].bus >> 16 != (l[0].bus + 0x5FFF) >> 16 || l[0].p != p || l[0].n != 0x6000) f |= 1; d->frei(p);
    b.ausr = 0; b.hoechst = 0xFFFF; k = 20; if (sp->dmahol(&b, 4096, l, &k)) f |= 2;                      /* so tief liegt nichts Freies */
    b.hoechst = 0xFFFFFF; b.stuecke = 20; k = 20; p = (u8 *)sp->dmahol(&b, 0x28000, l, &k); if (!p || k < 3) f |= 4; else { for (n = i = 0; i < k; i++) { if (l[i].bus >> 16 != (l[i].bus + l[i].n - 1) >> 16 || l[i].p != p + n) f |= 8; n += l[i].n; } if (n != 0x28000) f |= 16; } d->frei(p);
    b.grenze = 0; b.maxstueck = 1000; p = (u8 *)d->hol(8192); if (sp->stuecke(&b, p + 10, 3500, 1, l, 20) != 4 || l[3].n != 500 || sp->stuecke(&b, p, 8192, 1, l, 3)) f |= 32;
    b.ausr = 512; if (sp->stuecke(&b, p + 10, 100, 1, l, 20) || sp->stuecke(&b, (void *)0xB8000UL, 512, 1, l, 20) || sp->stuecke(&b, 0, 0, 1, l, 20)) f |= 64; q = p; d->frei(q);
    b.ausr = 3; k = 20; if (sp->dmahol(&b, 100, l, &k)) f |= 128; return f;
}
static int __cdecl start(GERNR g)
{
    KPLATTE2 p; KSTUECK l; KPCI c; KDMA b; u32 i, k = 1; int e = speicher(); d->melde("TESTA: Speicher %d\n", e); if (gt->bereich(g, 4) == 0) return 1; bm = gt->bereich(g, 4) & 0xFFFC;
    if (d->nimm(KN_PORT, 0x1F0, 8, 0) || d->nimm(KN_PORT, 0x3F6, 1, 0) || d->nimm(KN_PORT, bm, 8, 0) || d->pcisuche(0x8086, 0x7010, 0, &c)) return 2;
    kd_out8(0x3F6, 2); kd_out8(0x1F6, 0xE0); d->warte(10); kd_out8(0x1F7, 0xEC); if (drq()) return 3; kd_ins16(0x1F0, id, 256); kd_in8(0x1F7);
    for (i = 0; i < sizeof b; i++) ((u8 *)&b)[i] = 0; b.groesse = sizeof b; b.fassung = 1; b.ausr = 4; b.grenze = 0x10000; b.stuecke = 1; if (!(prd = (u8 *)sp->dmahol(&b, 512, &l, &k))) return 4; prdbus = l.bus;
    if (dma) { d->pcischr(c.ort, 4, d->pcilies(c.ort, 4) & 0xFFFF | 5); if (!d->irqan(14, irq, 0, 0)) return 5; kd_out8(0x3F6, 0); } else if (d->faden(faden, 0, "TESTA")) return 6;
    spaet.f = zuspaet;
    for (i = 0; i < sizeof p; i++) ((u8 *)&p)[i] = 0; p.groesse = sizeof p; p.fassung = 1; p.geraet = g; p.name[0] = 'T'; p.name[1] = 'A'; p.sektoren = id[60] | (u32)id[61] << 16; p.blockgroesse = 512; p.maxn = 128; p.frist_ms = dma ? 3000 : 0; p.merkmale = KPL_LEEREN | (dma ? KPL_DMA : 0);
    p.dma = b; p.dma.ausr = 2; p.dma.maxstueck = 0x10000; p.dma.stuecke = 18; p.absenden = absenden; p.abbrechen = abbrechen; i = 0; if (pt->anmelden(&p) != -1) i |= 1; p.ruecksetzen = ruecksetzen;   /* unvollstaendig: abgelehnt */
    p.blockgroesse = 2048; if (pt->anmelden(&p) != -1) i |= 2; p.blockgroesse = 512; d->melde("TESTA: unvollstaendige Anmeldungen %u\n", i); if (pt->anmelden(&p) != 0x80) return 7; direkt = 0; return 0;
}
static int __cdecl schalter(GERNR g, const char *n, const char *w)
{
    (void)g; if (*n == 'B') { boese = (u8)(*w - '0'); return 0; } if (*n == 'T') { d->melde("TESTA: Auftraege %u, ohne Umweg %u, Stuecke bis %u\n", zahl, direkt, maxst); return 0; } return 1;
}
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, 0, start, 0, 0, 0, 0, 0, schalter }; static const KPASS pass[] = { { KBUS_PCI, 0x8086, 0x7010, 0, 0, 0 } };
static const KGEB geb[] = { { KG_GRUND, 1 }, { KG_SPEICHER, 1 }, { KG_GERAETE, 1 }, { KG_PLATTE, 1 } };
extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "Testplatte", "RD2", 0x0100, 0, geb, 4, pass, 1, &leben };
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    d = k; dma = *z == 'D'; gt = (const KGERAETE *)k->schnittstelle(KG_GERAETE, 1); gr = (const KGRUND *)k->schnittstelle(KG_GRUND, 1); sp = (const KSPEICHER *)k->schnittstelle(KG_SPEICHER, 1); pt = (const KPLATTEN *)k->schnittstelle(KG_PLATTE, 1);
    return !gt || !gr || !sp || !pt;
}
