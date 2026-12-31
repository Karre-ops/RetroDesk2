/* AUFTRAG.C - Speicher fuer DMA, Auftraege an Geraete, Plattentreiber ab Schnittstelle 1.6 (sdk/RD2K32.H, docs/KERN32.md, Etappe A4b1)
 *
 * Ein Auftrag geht an den Treiber und kommt mit genau einer Fertigmeldung zurueck. Bis dahin gehoert der Puffer dem Geraet: erst danach wird wiederholt, und erst
 * danach bekommt das Programm seinen Speicher zurueck. Kommt sie nicht, folgen Abbrechen, Geraet, Controller zuruecksetzen und zuletzt das Abmelden. Direkt in den
 * Speicher eines Programms schreibt nur ein Geraet, dem der Kern den Busmaster nehmen kann; alle anderen benutzen einen Zwischenpuffer, der notfalls liegen bleibt.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "K.H"
#include "RD2K32.H"
extern u32 hret;
#define MAXST 18                                  /* Stuecke je Auftrag: 64 KB in lauter einzelnen Seiten, eine angeschnitten */
#define NAUF 4                                    /* reihum: eine zweite Fertigmeldung trifft dann keinen neuen Auftrag */
enum { A_FREI, A_UNTERWEGS, A_FERTIG, A_GESPERRT };
typedef struct AUF_ { KAUFTRAG a; volatile u32 signal; volatile u8 zust; KSTUECK l[MAXST]; } AUF;
static AUF *vorrat[MAXP];                           /* je Platte einer, fuer die Pruefung in fertig() */

/* ---- Gebiet 2: Speicher ---- */
static u32 phys(u32 v, int schreibt)              /* Busadresse zu einer Adresse im Kern oder Programm + 1; 0 = nicht da, nicht beschreibbar oder kein Hauptspeicher */
{
    u32 t = ((u32 *)P2V(k_cr3() & ~4095UL))[v >> 22], p; if (!(t & 1)) return 0; p = ((u32 *)P2V(t & ~4095UL))[v >> 12 & 1023]; if (!(p & 1) || schreibt && !(p & t & 2)) return 0;
    p = p & ~4095UL | v & 4095; return p >= ramende || p >= 0xA0000UL && p < 0x100000UL ? 0 : p + 1;
}
static int gut(const KDMA *b) { return b->groesse >= sizeof(KDMA) && b->fassung == 1 && !(b->ausr & b->ausr - 1) && !(b->grenze & b->grenze - 1) && b->stuecke; }
int auf_stuecke(const KDMA *b, const void *q, u32 n, int schreibt, KSTUECK *l, u32 max)   /* Zahl der Stuecke, 0 = das Geraet erreicht es so nicht */
{
    u32 v = (u32)q, p, k, z = 0; if (!n || !gut(b)) return 0; if (max > b->stuecke) max = b->stuecke;
    while (n) {
        if (!(p = phys(v, schreibt))) return 0; p--; k = 4096 - (p & 4095); if (k > n) k = n; if (b->hoechst && p + k - 1 > b->hoechst) return 0;
        if (b->grenze && k > b->grenze - (p & b->grenze - 1)) k = b->grenze - (p & b->grenze - 1);
        if (z && l[z - 1].bus + l[z - 1].n == p && (!b->grenze || p & b->grenze - 1) && (!b->maxstueck || l[z - 1].n + k <= b->maxstueck)) l[z - 1].n += k;
        else { if (z == max || b->ausr && p & b->ausr - 1) return 0; if (b->maxstueck && k > b->maxstueck) k = b->maxstueck; l[z].p = (void *)v; l[z].bus = p; l[z].n = k; z++; }
        v += k; n -= k;
    }
    return (int)z;
}
static void *dmahol(const KDMA *b, u32 n, KSTUECK *l, u32 *k, u16 w)   /* am Stueck; liegt es falsch, bekommt die Luecke bis zur naechsten passenden Adresse ein Fueller */
{
    void *v = 0, *f[16]; u32 a, s, z = 0, m = 0; if (!n || !gut(b) || !k) return 0; s = b->ausr > 4096 ? b->ausr : 4096; if (b->grenze > s) s = b->grenze;
    for (;;) {
        if (!(v = kdrv_hol(n, w))) break; a = V2P(v); if ((z = (u32)auf_stuecke(b, v, n, 1, l, *k)) != 0) break;
        kb_free1(a); v = 0; if (b->hoechst && a + n - 1 > b->hoechst || m == 16 || !(a & s - 1) || !(f[m] = kdrv_hol(s - (a & s - 1), w))) break; m++;   /* hoeher hilft nicht; liegt es schon richtig, reicht die Zahl der Stuecke nicht */
    }
    while (m) kb_free1(V2P(f[--m])); if (v) *k = z; return v;
}
static void *__cdecl d_dmahol(const KDMA *b, u32 n, KSTUECK *l, u32 *k) { if (imirq || SOLL("dmahol")) return 0; return dmahol(b, n, l, k, tr_rufer()); }
static int __cdecl d_stuecke(const KDMA *b, const void *p, u32 n, u32 schreibt, KSTUECK *l, u32 max) { return auf_stuecke(b, p, n, schreibt != 0, l, max); }

/* ---- Gebiet 1: Fertigmeldung, von ueberall, auch aus dem Interrupt ---- */
static void __cdecl d_fertig(KAUFTRAG *k, long erg, u32 n)
{
    AUF *a = (AUF *)k; const char *was; int i; for (i = 0; i < MAXP; i++) if (vorrat[i] && (u32)k - (u32)vorrat[i] < NAUF * sizeof(AUF) && !(((u32)k - (u32)vorrat[i]) % sizeof(AUF))) break;
    if (i == MAXP) was = "unbekannter Auftrag fertig gemeldet"; else if (a->zust == A_GESPERRT) was = "Auftrag nach dem Abmelden fertig gemeldet"; else if (a->zust != A_UNTERWEGS) was = "Auftrag zweimal fertig gemeldet"; else was = 0;
    if (was) { static u8 oft; if (oft < 20) { oft++; kprintf("K32: %s: %s, ohne Wirkung\n", tr_name(tr_wer(hret)), was); } return; }
    a->a.ergebnis = erg; a->a.fertig = n; a->zust = A_FERTIG; a->signal = 1;
}

/* ---- Gebiet 5: Platten ---- */
int auf_neu(PL *p, const void *q, u16 w)          /* Anmeldung pruefen und Vorrat anlegen: 0 = ok */
{
    KSTUECK l[MAXST]; u32 k = MAXST, i; KPLATTE2 *z = &p->p; KGER *g; if (k_struktur(z, sizeof *z, q, sizeof *z) || z->fassung != 1) return 1;
    z->name[39] = 0; if (!z->sofort && !z->absenden || !z->sektoren || z->sektorenh) return 1;
    i = z->blockgroesse; if (i != 512 && i != 1024 && i != 2048 && i != 4096 || z->sektoren > 0xFFFFFFFFUL / (i >> 9)) return 1; p->fak = i >> 9;   /* bis 2 TB */
    p->code = z->sofort ? (u32)z->sofort : (u32)z->absenden; if (!z->absenden) return 0;
    if (!z->abbrechen || !z->ruecksetzen || !z->maxn) return 1; if (z->maxn > 128 / p->fak) z->maxn = 128 / p->fak;
    if (z->merkmale & KPL_DMA) { if (!gut(&z->dma)) return 1; g = ger(z->geraet); if (g && g->bus != KBUS_PCI && g->treiber == w && g->eltern) { g = ger(g->eltern); if (g && g->bus == KBUS_PCI && (!g->treiber || g->treiber == w)) p->bm = 1; }   /* IDE-Anschluss: den Busmaster hat der Controller davor */
        else p->bm = (u8)(g && g->bus == KBUS_PCI && g->treiber == w); if (p->bm) p->bmort = g->ort; }
    else { z->dma.groesse = sizeof z->dma; z->dma.fassung = 1; z->dma.ausr = z->dma.grenze = z->dma.hoechst = z->dma.maxstueck = 0; z->dma.stuecke = MAXST; }
    if (!(p->auf = (AUF *)kdrv_hol(NAUF * sizeof(AUF), w)) || !(p->puf = (u8 *)dmahol(&z->dma, z->maxn * z->blockgroesse, l, &k, w))) { auf_weg(p); kprintf("K32: %s: kein Speicher fuer Auftraege\n", z->name); return 1; }
    for (i = 0; i < MAXP && vorrat[i]; i++) ; if (i == MAXP) { auf_weg(p); return 1; } vorrat[i] = p->auf; return 0;
}
void auf_weg(PL *p) { int i; for (i = 0; i < MAXP; i++) if (p->auf && vorrat[i] == p->auf) vorrat[i] = 0; if (p->auf) kb_free1(V2P(p->auf)); if (p->puf) kb_free1(V2P(p->puf)); p->auf = 0; p->puf = 0; }
static int warte(AUF *a, u32 ms) { return kdrv_warteauf(&a->signal, ms); }
static int stufen(PL *p, AUF *a)                  /* die Frist ist um: 1 = kam doch noch zurueck */
{
    KPLATTE2 *z = &p->p; kprintf("K32: %s: Auftrag %u ab %u nach %u ms nicht fertig, breche ab\n", z->name, (u32)a->a.befehl, a->a.block, a->a.frist_ms); p->krank = 1;
    z->abbrechen(z->g, &a->a); if (warte(a, 2000)) return 1;
    kprintf("K32: %s: setze das Geraet zurueck\n", z->name); z->ruecksetzen(z->g, 1); if (warte(a, 3000)) return 1;
    kprintf("K32: %s: setze den Controller zurueck\n", z->name); z->ruecksetzen(z->g, 2); if (warte(a, 5000)) return 1;
    if (p->bm) { u32 o = p->bmort; kdrv_pcischr(o, 4, kdrv_pcilies(o, 4) & 0xFFFB); }
    if (a->zust == A_UNTERWEGS) a->zust = A_GESPERRT; p->tot = 1; kprintf("K32: %s antwortet nicht mehr und ist bis zum Neustart abgemeldet\n", z->name); return 0;
}
static int einer(PL *p, u32 bef, u32 lba, u32 n, u8 *b)   /* ein Auftrag; 0 oder BIOS-Fehlercode */
{
    KPLATTE2 *z = &p->p; AUF *a = 0; int i, e, st = 0, direkt = 0, liest = bef == KPB_LESEN; u32 s = n * z->blockgroesse; long r;
    for (i = 0; i < NAUF; i++) { p->nr = (u8)((p->nr + 1) % NAUF); if (p->auf[p->nr].zust == A_FREI) { a = &p->auf[p->nr]; break; } } if (!a) return 0x80;
    kset(a, 0, sizeof *a);
    if (n) {
        if (p->bm) direkt = st = auf_stuecke(&z->dma, b, s, liest, a->l, MAXST);
        if (!st) { if (!liest) kcpy(p->puf, b, s); st = auf_stuecke(&z->dma, p->puf, s, 1, a->l, MAXST); }
    }
    a->a.groesse = sizeof(KAUFTRAG); a->a.fassung = 1; a->a.gebiet = KG_PLATTE; a->a.befehl = (u16)bef; a->a.geraet = z->geraet; a->a.puffer = direkt ? b : p->puf; a->a.liste = a->l; a->a.stuecke = (u32)st;
    a->a.laenge = s; a->a.block = lba; a->a.zahl = n; a->a.frist_ms = z->frist_ms ? z->frist_ms : 30000; if (p->krank && a->a.frist_ms > 5000) a->a.frist_ms = 5000; a->zust = A_UNTERWEGS;
    if ((e = z->absenden(z->g, &a->a)) != 0) { if (a->zust == A_UNTERWEGS) { a->zust = A_FREI; return e > 0 && e < 0x100 ? e : 0x20; } kprintf("K32: %s: Auftrag abgelehnt und trotzdem fertig gemeldet\n", z->name); a->zust = A_FREI; return 0x20; }
    if (!warte(a, a->a.frist_ms) && !stufen(p, a)) return 0x80;
    r = a->a.ergebnis; s = a->a.fertig; a->zust = A_FREI; if (r) return r > 0 && r < 0x100 ? (int)r : 0x80;
    if (s != a->a.laenge) { kprintf("K32: %s: %u statt %u Bytes\n", z->name, s, a->a.laenge); return 0x20; }
    p->krank = 0; if (n && liest && !direkt) kcpy(b, p->puf, s); return 0;
}
static int platte(PL *p, u32 bef, u32 lba, u32 n, u8 *b)   /* in Bloecken des Geraets, aus der DOS-Maschine, hoechstens einer zugleich (pllauf). 0, BIOS-Fehlercode oder bei KPB_LEEREN 1 = kennt die Platte nicht */
{
    int e, not_ = k_halt || imirq || faden_ich(); u32 k;
    if (p->alt) { KPLATTE *v = &p->v1; return bef == KPB_LEEREN ? v->leeren ? v->leeren(v->g) : 1 : bef == KPB_LESEN ? v->lesen(v->g, lba, n, b) : v->schreiben(v->g, lba, n, b); }
    if (p->tot) return 0x80; if (p->p.sofort && (e = p->p.sofort(p->p.g, not_ && p->p.merkmale & KPL_NOT ? bef | KPB_NOT : bef, lba, n, b)) != KPL_AUFTRAG) return e;
    if (!p->auf || not_) return 0x80;   /* nach einem Kernfehler gibt es weder Interrupts noch Faeden: nur der kurze Weg */
    if (bef == KPB_LEEREN) return p->p.merkmale & KPL_LEEREN ? einer(p, bef, 0, 0, 0) : 1;
    for (e = 0; n && !e; n -= k, lba += k, b += k * p->p.blockgroesse) { k = n > p->p.maxn ? p->p.maxn : n; e = einer(p, bef, lba, k, b); } return e;
}

/* Bloecke groesser als 512 Bytes, nur lesend: ein kleinerer Schreibzugriff muesste den Block erst lesen, und ein Stromausfall traefe dann auch die Nachbarn */
int gross_lies(int (__cdecl *lies)(void *g, u32 lba, u32 n, void *z), void *g, u32 fak, u32 lba, u32 n, u8 *z, u8 *puf)
{
    u32 o, k; int e;
    for (; n; n -= k, lba += k, z += k << 9) {
        o = lba % fak; if (!o && n >= fak) { k = n / fak; if ((e = lies(g, lba / fak, k, z)) != 0) return e; k *= fak; continue; }
        if ((e = lies(g, lba / fak, 1, puf)) != 0) return e; k = fak - o; if (k > n) k = n; kcpy(z, puf + (o << 9), k << 9);
    }
    return 0;
}
static int __cdecl pllies(void *g, u32 lba, u32 n, void *z) { return platte((PL *)g, KPB_LESEN, lba, n, (u8 *)z); }
int auf_platte(PL *p, u32 bef, u32 lba, u32 n, u8 *b)   /* in Sektoren zu 512 Bytes */
{
    static u8 puf[4096]; if (p->fak <= 1 || bef == KPB_LEEREN) return platte(p, bef, lba, n, b); return bef == KPB_LESEN ? gross_lies(pllies, p, p->fak, lba, n, b, puf) : 3;
}

static KGRUND t1; static KSPEICHER t2; static KPLATTEN t5;
static int __cdecl d_anmelden(const KPLATTE2 *p) { return kdrv_platte2(p); }
const void *auf_gebiet(u32 g)
{
    if (!t1.groesse) {
        *(void **)&t1.fertig = k_huelle((void *)d_fertig); *(void **)&t1.bieten = k_huelle((void *)tr_bieten); *(void **)&t1.schicht = (void *)tr_schicht; t1.fassung = 1; t1.groesse = sizeof t1;
        *(void **)&t2.dmahol = k_huelle((void *)d_dmahol); *(void **)&t2.stuecke = k_huelle((void *)d_stuecke); t2.fassung = 1; t2.groesse = sizeof t2;
        t5.anmelden = d_anmelden; t5.fassung = 1; t5.groesse = sizeof t5;
    }
    return g == KG_GRUND ? (const void *)&t1 : g == KG_SPEICHER ? (const void *)&t2 : (const void *)&t5;
}
