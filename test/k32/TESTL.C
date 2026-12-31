/* TESTL.C - Kerntreiber mit dem Kopf RDK2 und Lebenslauf (sdk/RD2K32.H ab 1.6, test/treiber32.sh). Zeile: G=n so viele ISA-Geraete nennen, B TreiberStart scheitert,
 * S start des zweiten Geraets scheitert, W start wartet ewig, P Platte aus start anmelden, K die ISA-Geraete haengen an der PCI-Karte 1B36:5, die ein anderer Treiber bekommt. Schalter siehe schalter(). GPL v2 oder spaeter. (c) 2026 Karsten */
#include "RD2K32.H"
#define MAXG 8
typedef struct { GERNR g; u32 port, l; void *gross, *klein; KZEIT z; KWARTE stop, zu; u8 an, ruht; } GER;
static const KDIENST *d; static const KGERAETE *gt; static GER ge[MAXG]; static u32 scheitert, ewig, platte, leck, kind, stur, haengt, falsch, abfr; static volatile u32 takte; static KWARTE nie; static KSPERRE sa, sb;
static u8 bss[100000];                            /* mehr als 64 KB: RDK1 bekaeme sie nicht */
static GER *von(GERNR g) { int i; for (i = 0; i < MAXG; i++) if (ge[i].an && ge[i].g == g) return &ge[i]; return 0; }
static void __cdecl zt(void *g) { (void)g; takte++; if (falsch) { d->frei(d->hol(100)); d->warte(8000); } }
static void __cdecl faden(void *g) { GER *x = (GER *)g; while (!d->harre(&x->stop, 100)) takte++; d->wecke(&x->zu); }
static int __cdecl pl_rw(void *g, u32 lba, u32 n, void *z) { (void)g; (void)lba; (void)n; (void)z; return 0x80; }
static int __cdecl pruefe(GERNR g) { KGER k; k.groesse = sizeof k; if (gt->lies(g, &k) || k.nr != g || k.zustand != KZ_FREI) return 0; d->melde("TESTL: pruefe %u %s %x\n", g, k.name, k.ort); return k.bus == KBUS_PCI ? !kind : k.ort != 0x2F0; }
static int gib(GER *x) { if (x->z.da) d->zeitauswarten(&x->z); d->wecke(&x->stop); d->harre(&x->zu, 2000); d->frei(x->gross); d->frei(x->klein); if (x->port) d->gib(KN_PORT, x->port); x->an = 0; return 1; }
static int __cdecl start(GERNR g)
{
    KGER k; GER *x; int i; k.groesse = sizeof k; gt->lies(g, &k); if (k.zustand != KZ_START) return 9; if (ewig) for (;;) d->harre(&nie, KW_IMMER);
    if (scheitert && k.ort == 0x2A8) { d->luft(30000); return 3; }
    for (i = 0; i < MAXG && ge[i].an; i++) ; if (i == MAXG) return 4; x = &ge[i]; for (i = 0; i < sizeof *x; i++) ((u8 *)x)[i] = 0; x->g = g; x->an = 1;
    if (k.bus == KBUS_PCI) { x->port = gt->bereich(g, 1) & 0xFFF0; d->pcischr(k.ort, 4, (d->pcilies(k.ort, 4) & 0xFFFF) | 5); } else x->port = k.ort;
    if (x->port && d->nimm(KN_PORT, x->port, 8, 0)) { x->an = 0; return 5; }
    if (!(x->gross = d->hol(10000)) || !(x->klein = d->klein(100))) { d->frei(x->gross); d->gib(KN_PORT, x->port); x->an = 0; return 6; }
    if (d->faden(faden, x, "TESTL")) { d->frei(x->gross); d->frei(x->klein); d->gib(KN_PORT, x->port); x->an = 0; return 7; }
    x->z.f = zt; x->z.g = x; if (d->zeitan(&x->z, 50, 50)) { gib(x); return 8; }
    if (platte) { static KPLATTE p; p.groesse = sizeof p; p.lesen = pl_rw; p.sektoren = 1000; p.name[0] = 'T'; i = d->platte(&p); d->melde("TESTL: platte() aus start: %d\n", i); }
    d->luft(20000); d->melde("TESTL: start %u, Port %x\n", g, x->port); return 0;
}
static int __cdecl ruhe(GERNR g, u32 ms)
{
    GER *x = von(g); d->melde("TESTL: ruhe %u, %u ms\n", g, ms); if (haengt == 1) for (;;) d->harre(&nie, KW_IMMER);
    if (haengt == 2) { u32 a = abfr; while (abfr - a < 50) d->luft(1000); }   /* wird nur fertig, wenn der Kern abfragt */
    if (stur && x->port == 0x2A0) return 1; d->luft(30000); x->ruht = 1; d->zeitaus(&x->z); d->melde("TESTL: ruht %u\n", g); return 0;
}
static int __cdecl weiter(GERNR g) { GER *x = von(g); d->melde("TESTL: weiter %u\n", g); x->ruht = 0; d->zeitan(&x->z, 50, 50); return 0; }
static void __cdecl weg(GERNR g) { d->melde("TESTL: weg %u\n", g); }
static void __cdecl ende(GERNR g) { GER *x = von(g); KPCI p; d->melde("TESTL: ende %u\n", g); if (leck) { x->an = 0; return; } gib(x); if (!d->pcisuche(0x1B36, 5, 0, &p)) d->pcischr(p.ort, 4, d->pcilies(p.ort, 4) & 0xFFFB); }
static void __cdecl abfragen(GERNR g) { (void)g; abfr++; }
static u32 zahl(const char *w) { u32 v = 0; while (*w >= '0' && *w <= '9') v = v * 10 + *w++ - '0'; return v; }
static int __cdecl schalter(GERNR g, const char *n, const char *w)
{
    d->melde("TESTL: schalter %u %s=%s\n", g, n, w);
    switch (*n) {
    case 'L': leck = zahl(w); return 0; case 'S': stur = zahl(w); return 0; case 'H': haengt = zahl(w); return 0; case 'F': falsch = zahl(w); return 0;
    case 'W': return gt->weg(g);
    case 'R': d->sperr(&sa, 0); d->sperr(&sb, 0); d->entsperr(&sb); d->entsperr(&sa); d->sperr(&sb, 0); d->sperr(&sa, 0); d->entsperr(&sa); d->entsperr(&sb); return 0;
    case 'T': d->melde("TESTL: takte %u, abfragen %u, bss %x\n", takte, abfr, (u32)bss[99999]); return 0;
    }
    return 1;
}
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, pruefe, start, ruhe, weiter, weg, ende, abfragen, schalter };
static const KGEB geb[] = { { KG_GERAETE, 1 } }; static const KPASS pass[] = { { KBUS_PCI, 0x1B36, 5, 0, 0, 0 } };
extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "Testtreiber 2", "RD2", 0x0102, 0, geb, 1, pass, 1, &leben };
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    u32 i, n = 0; KGER g; const char *s = "Testgeraet"; d = k; for (i = 0; i < sizeof bss; i++) if (bss[i]) return 1; bss[99999] = 0x5A;
    if (!(gt = (const KGERAETE *)k->schnittstelle(KG_GERAETE, 1)) || k->schnittstelle(KG_GERAETE, 2) || k->schnittstelle(99, 1)) return 2;
    for (; *z; z++) switch (*z) { case 'G': n = zahl(z + 2); z += 2; break; case 'B': d->faden(faden, &ge[7], "Rest"); d->hol(5000); return 7; case 'S': scheitert = 1; break; case 'W': ewig = 1; break; case 'P': platte = 1; break; case 'K': kind = gt->naechstes(0, pass); break; }
    for (i = 0; i < sizeof g; i++) ((u8 *)&g)[i] = 0; g.groesse = sizeof g; g.fassung = 1; g.bus = KBUS_PCI; if (gt->neu(&g)) return 3; g.bus = KBUS_ISA; g.eltern = kind; for (i = 0; s[i]; i++) g.name[i] = s[i];
    for (i = 0; i < n; i++) { g.ort = 0x2A0 + i * 8; if (!gt->neu(&g)) return 4; } return 0;
}
