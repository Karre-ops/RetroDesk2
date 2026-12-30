/* ATA.C - Festplatten an den IDE-Anschluessen, Kerntreiber ATA.K32 (sdk/RD2K32.H, docs/KERN32.md)
 * PIO mit READ/WRITE MULTIPLE, CHS, LBA28 und LBA48. Abfragen statt Interrupt: die Platte liefert schneller, als ein Wechsel kostet.
 * DMA (B1) ab 4 KB je Zugriff, nur an Intel PIIX, PIIX3 und PIIX4: siehe "Busmaster". Alles andere und jeder Zweifelsfall bleibt bei PIO.
 * Antwortet eine Platte nicht gleich (Anlaufen, Defekt), wartet der Treiber ueber luft(): Uhr, Tastatur und Netz laufen weiter. Der Kern haelt solange
 * jeden anderen Zugriff auf seine Platten fern. Nach einer Zeitueberschreitung wird zurueckgesetzt, bis zum naechsten Erfolg gelten kurze Fristen.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
static const KDIENST *d;
typedef struct { u32 io, st; u8 sl, lba, l48, multi, b32, cache, krank, neu, dma, pio, dfehl, mw, ud; u16 zykl; u32 sekt, zyl, koe, spt; } GER;   /* dma: eingestellte Betriebsart (20h MWDMA, 40h UDMA), 0 = nur PIO; pio: der naechste Zugriff ohne DMA */
typedef struct { u32 bm, *prd, prdbus; GER *volatile x; KAUFTRAG *a; u8 cd, einst, istirq; int erg, nr; volatile u32 da; } KAN;   /* Anschluss: bm Ports des Busmasters, 0 = keiner; x: fuer den laeuft DMA; einst: vor dem naechsten Befehl zuruecksetzen */
static KAN kan[2]; static u32 pciort; static u16 pcityp; static const KGRUND *kg; static const KSPEICHER *ks; static u8 nurpio, probe;
#define KAN_(x) (&kan[(x) - g >> 1])
static GER g[4]; static u16 id[256]; static GER *drin;   /* drin: mitten in einem Befehl; steht das beim Eintritt noch, haelt der Kern gerade an und will retten */
#define ANLAUF 30000                              /* ms: laengste Zeit bis zu den ersten Daten (Platte laeuft aus der Ruhe an) */
#define KRANK  2000                               /* dasselbe nach einer Zeitueberschreitung */
static void kurz(GER *x) { kd_in8(x->st); kd_in8(x->st); kd_in8(x->st); kd_in8(x->st); }   /* 400 ns */
static u32 zu;                                    /* us seit dem letzten luft(), ueber alle Bloecke und Befehle: so lange kam kein IRQ durch (86Box, 28.12.2026: sonst sammelten sich beim Schreiben ueber 55 ms) */
static void atem(void) { if (zu >= 2000 && drin) { zu = 0; d->luft(50); } }
static int warte(GER *x, u8 m, u8 soll, u32 ms)   /* 0 = ok, 1 = Fehlerbit, 2 = Zeit um */
{
    u32 i, t; u8 s; if (x->krank && ms > KRANK) ms = KRANK;
    for (i = 0; i < 2000; i++) { s = kd_in8(x->st); if (!(s & 0x80)) { if (s & 0x21) { zu += i; return 1; } if ((s & m) == soll) { zu += i; return 0; } } }
    zu += i; for (t = 0; t < ms * 1000; ) {                /* us; nur 2 ms ohne IRQs (zu), sonst gehen Takte verloren (KMESS, 28.12.2026). Beim Suchen (drin 0) immer: der Kern haelt dann niemanden vom Anschluss fern */
        if (zu < 2000 || !drin) { d->warte(50); t += 50; zu += 50; } else if (t < 50000UL) { d->luft(100); t += 100; } else { d->luft(1000); t += 1000; }
        s = kd_in8(x->st); if (!(s & 0x80)) { if (s & 0x21) return 1; if ((s & m) == soll) return 0; }
    }
    return 2;
}
static void waehle(GER *x, u8 v) { kd_out8(x->io + 6, (u8)(v | x->sl)); kurz(x); }
static void bmhalt(KAN *k) { if (k->bm) { kd_out8(k->bm, 0); kd_out8(k->bm + 2, (u8)(kd_in8(k->bm + 2) & 0x60 | 6)); } k->x = 0; }   /* anhalten, Fehler und Interrupt quittieren */
static int einstellen(GER *x)                     /* nach dem Ruecksetzen: Einteilung (91h) und Blockgroesse (C6h); 1 = antwortet nicht */
{
    waehle(x, 0xA0); if (warte(x, 0, 0, 5000) == 2) return 1;
    if (!x->lba) { kd_out8(x->io + 2, (u8)x->spt); waehle(x, (u8)(0xA0 | (x->koe - 1))); kd_out8(x->io + 7, 0x91); kurz(x); warte(x, 0, 0, 1000); }
    if (x->multi > 1) { kd_out8(x->io + 2, x->multi); kd_out8(x->io + 7, 0xC6); kurz(x); if (warte(x, 0, 0, 1000)) x->multi = 1; }
    if (x->dma) { kd_out8(x->io + 1, 3); kd_out8(x->io + 2, x->dma); kd_out8(x->io + 7, 0xEF); kurz(x); if (warte(x, 0, 0, 1000)) x->dma = 0; }
    return 0;
}
static void ruecksetzen(GER *x)                   /* trifft beide Geraete am Anschluss */
{
    int i; bmhalt(KAN_(x)); KAN_(x)->einst = 0; x->krank = 1; kd_out8(x->st, 6); d->warte(20); kd_out8(x->st, 2); d->warte(3000);
    for (i = 0; i < 4; i++) if (g[i].sekt && g[i].io == x->io && einstellen(&g[i])) break;   /* belegt meldet der ganze Anschluss */
}
static int frei_(GER *x)                          /* Geraet waehlen; haengt der Anschluss noch von frueher, hilft vielleicht das Ruecksetzen */
{
    waehle(x, (u8)(x->lba ? 0xE0 : 0xA0)); if (warte(x, 0, 0, 5000) != 2) return 0;
    ruecksetzen(x); waehle(x, (u8)(x->lba ? 0xE0 : 0xA0)); return warte(x, 0, 0, 1000) == 2;
}
static void anfang(GER *x) { if (drin && drin->io == x->io || KAN_(x)->einst) ruecksetzen(x); drin = x; }
static int ende(GER *x, int e) { if (!e) x->krank = 0; drin = 0; kd_in8(x->io + 7); kd_out8(x->st, 0); return e; }   /* Interrupt quittieren, Anschluss wie vom BIOS erwartet */
static int befehl(GER *x, u32 lba, u32 n, int wr, int dma)   /* n bis 128 */
{
    u32 hoch = x->l48 && lba + n > 0x0FFFFFFFUL; u8 k;
    kd_out8(x->st, 2);                            /* kein Interrupt */
    if (frei_(x)) return 0x80;
    if (hoch) {
        kd_out8(x->io + 2, 0); kd_out8(x->io + 3, (u8)(lba >> 24)); kd_out8(x->io + 4, 0); kd_out8(x->io + 5, 0);
        kd_out8(x->io + 2, (u8)n); kd_out8(x->io + 3, (u8)lba); kd_out8(x->io + 4, (u8)(lba >> 8)); kd_out8(x->io + 5, (u8)(lba >> 16)); waehle(x, 0xE0);
        k = (u8)(dma ? wr ? 0x35 : 0x25 : wr ? x->multi > 1 ? 0x39 : 0x34 : x->multi > 1 ? 0x29 : 0x24);
    } else {
        kd_out8(x->io + 2, (u8)n);
        if (x->lba) { waehle(x, (u8)(0xE0 | lba >> 24)); kd_out8(x->io + 3, (u8)lba); kd_out8(x->io + 4, (u8)(lba >> 8)); kd_out8(x->io + 5, (u8)(lba >> 16)); }
        else { u32 s = lba % x->spt + 1, h = lba / x->spt, c = h / x->koe; waehle(x, (u8)(0xA0 | h % x->koe)); kd_out8(x->io + 3, (u8)s); kd_out8(x->io + 4, (u8)c); kd_out8(x->io + 5, (u8)(c >> 8)); }
        k = (u8)(dma ? wr ? 0xCA : 0xC8 : wr ? x->multi > 1 ? 0xC5 : 0x30 : x->multi > 1 ? 0xC4 : 0x20);
    }
    if (dma) kd_out8(x->st, 0);                   /* erst jetzt darf der Anschluss einen Interrupt melden */
    kd_out8(x->io + 7, k); kurz(x); return 0;
}
static int fehler(GER *x, int w)                  /* Status in einen INT-13h-Fehler uebersetzen */
{
    u8 e = w == 1 ? kd_in8(x->io + 1) : 0; static u8 oft; if (oft < 20) { oft++; d->melde("ATA: %d: %s, Status %x, Fehlerregister %x\n", (int)(x - g), w == 2 ? "Zeit um" : "Fehler", (u32)kd_in8(x->st), (u32)e); } if (w == 2) { ruecksetzen(x); return 0x80; }
    if (e & 4 && x->multi > 1) einstellen(x);     /* Blockgroesse vergessen? Der Kern wiederholt den Zugriff */
    return e & 0x40 ? 0x10 : e & 0x10 ? 4 : e & 0x80 ? 0x0A : 0x20;
}
static int lauf(GER *x, u32 lba, u32 n, u8 *p, int wr)
{
    u32 k, m; int w, e = 0; anfang(x);
    while (n && !e) {
        k = n > 128 ? 128 : n; n -= k; if ((e = befehl(x, lba, k, wr, 0)) != 0) break; lba += k;
        while (k) {
            if ((w = warte(x, 8, 8, ANLAUF)) != 0) { e = fehler(x, w); break; }
            m = x->multi > 1 ? x->multi : 1; if (m > k) m = k;
            if (wr) { if (x->b32) kd_outs32(x->io, p, m << 7); else kd_outs16(x->io, p, m << 8); } else if (x->b32) kd_ins32(x->io, p, m << 7); else kd_ins16(x->io, p, m << 8);
            p += m << 9; k -= m; kurz(x); zu += m << 6;   /* etwa 8 MB/s */
            if (k) atem();
        }
        if (!e && (w = warte(x, 8, 0, ANLAUF)) != 0) e = fehler(x, w);
    }
    return ende(x, e);
}
static int leeren(GER *x)                         /* FLUSH CACHE; darf nach der Norm 30 s dauern */
{
    int w, e = 0; if (!x->cache) return 1; anfang(x);
    kd_out8(x->st, 2); if (frei_(x)) return ende(x, 0x80);
    kd_out8(x->io + 7, 0xE7); kurz(x); if ((w = warte(x, 0, 0, ANLAUF)) != 0) e = fehler(x, w);
    return ende(x, e);
}
static int pruefe_(GER *x)                        /* IDENTIFY; 1 = Festplatte */
{
    int w; u32 i;
    kd_out8(x->st, 2); waehle(x, 0xA0); if (kd_in8(x->st) == 0xFF) return 0;
    kd_out8(x->io + 2, 0x55); kd_out8(x->io + 3, 0xAA); if (kd_in8(x->io + 2) != 0x55 || kd_in8(x->io + 3) != 0xAA) return 0;
    for (i = 2; i < 6; i++) kd_out8(x->io + i, 0);
    kd_out8(x->io + 7, 0xEC); kurz(x); if (!kd_in8(x->st)) return 0;
    w = warte(x, 8, 8, 1000); if (w) { if (kd_in8(x->io + 4) == 0x14 && kd_in8(x->io + 5) == 0xEB) KAN_(x)->cd = 1; return 0; }   /* CD-Laufwerke lehnen EC ab */
    kd_ins16(x->io, id, 256); if (id[0] & 0x8000 || id[0] == 0x848A && 0) return 0;
    x->zyl = id[1]; x->koe = id[3]; x->spt = id[6]; if (id[53] & 1 && id[55] && id[56]) { x->zyl = id[54]; x->koe = id[55]; x->spt = id[56]; }
    x->lba = (u8)((id[49] & 0x200) != 0); x->l48 = (u8)((id[83] & 0xC400) == 0x4400); x->cache = (u8)((id[83] & 0xD000) == 0x5000);
    x->sekt = x->lba ? id[60] | (u32)id[61] << 16 : x->zyl * x->koe * x->spt;
    if (x->l48) x->sekt = id[102] || id[103] ? 0xFFFFFFFFUL : id[100] | (u32)id[101] << 16;
    if (!x->sekt || !x->lba && (!x->koe || !x->spt)) return 0;
    x->mw = (u8)(id[49] & 0x100 && x->lba ? id[63] & 7 : 0); x->ud = (u8)(id[53] & 4 && x->lba ? id[88] >> 8 : 0); x->zykl = (u16)(id[53] & 2 ? id[65] : 0);
    return 1;
}
static int pruefe(GER *x)                         /* danach steht der Anschluss wieder, wie ihn das BIOS erwartet: Geraet 0, Interrupt an */
{
    int r = pruefe_(x); if (!r) x->sekt = 0; x->multi = 1;
    kd_in8(x->io + 7); kd_out8(x->io + 6, 0xA0); kurz(x); kd_out8(x->st, 0); return r;
}
/* ---- Busmaster ----
 * Zeitwerte stellt das BIOS im Chipsatz ein, der Treiber aendert daran nichts. Er stellt nur die Platte auf eine Betriebsart, die mit diesen Werten nicht zu schnell ist.
 *  - PIIX (1230h) und PIIX3 (7010h): Multiword-DMA. PIIX4 (7111h): nur UDMA, und nur, wenn BIOS, Chipsatz und Platte dieselbe Stufe eingestellt haben, denn
 *    Multiword-DMA kann dort haengen (PIIX4 Erratum 10). Mit einem 450NX im Rechner gar nicht (Errata 19, 20, 25)
 *  - kein DMA, wenn am selben Kabel ein CD-Laufwerk haengt: dort arbeitet RDCD.COM an den Registern
 *  - erst nach einem Probelesen, das dasselbe liefert wie PIO und dessen Interrupt ankam
 * Nach einem Fehler wiederholt der Kern den Zugriff, dann mit PIO. Gelingt er so dreimal, oder kommt ein einziger Zugriff nicht zum Ende: PIO bis zum Neustart */
static int dmaart(GER *x)                         /* Betriebsart fuer SET FEATURES oder 0 */
{
    u32 i = (u32)(x - g), a = i >> 1, s = i & 1, t, b, isp = 11, rtc = 22, z; int m = 0; if (!kan[a].bm || !x->lba) return 0;
    if (pcityp == 0x7111) {
        t = d->pcilies(pciort, 0x48); if (!(t >> i & 1) || !x->ud || x->ud > 7) return 0; while (x->ud >> m + 1) m++;
        return (t >> 16 + 4 * i & 3) == (u32)m ? 0x40 + m : 0;
    }
    t = d->pcilies(pciort, 0x40) >> 16 * a & 0xFFFF; if (!(t & 0x8000)) return 0;
    if (t >> 4 * s & 1) {                         /* schnelle Werte, in Takten zu 30 ns */
        if (s && t & 0x4000) { b = d->pcilies(pciort, 0x44) >> 4 * a; isp = 5 - (b >> 2 & 3); rtc = 4 - (b & 3); } else { isp = 5 - (t >> 12 & 3); rtc = 4 - (t >> 8 & 3); }
    }
    z = (isp + rtc) * 30; isp *= 30; if (z < x->zykl) return 0;
    if (x->mw & 4 && z >= 120 && isp >= 70) return 0x22; if (x->mw & 2 && z >= 150 && isp >= 80) return 0x21; return x->mw & 1 && z >= 480 && isp >= 215 ? 0x20 : 0;
}
static void dmaaus(GER *x, const char *was) { if (x->dma) d->melde("ATA: %d: %s, ab jetzt ohne DMA\n", (int)(x - g), was); x->dma = 0; }
static int irqda(KAN *k)                          /* mit gesperrten Interrupts: 1 = war meiner */
{
    GER *x = k->x; KAUFTRAG *a = k->a; u8 b, s, e = 0; int r = 0; if (!x || !((b = kd_in8(k->bm + 2)) & 4) || kd_in8(x->st) & 0x80) return 0;
    s = kd_in8(x->io + 7); if (s & 1) e = kd_in8(x->io + 1); bmhalt(k); drin = 0;
    if (s & 0x21) r = e & 0x40 ? 0x10 : e & 0x10 ? 4 : 0x20; else if (b & 3 || s & 8) r = 0x20;
    if (r) { x->pio = 1; d->melde("ATA: %d: DMA-Fehler, Status %x, Fehlerregister %x, Busmaster %x\n", (int)(x - g), (u32)s, (u32)e, (u32)b); }
    if (a) { k->a = 0; kg->fertig(a, r, r ? 0 : a->laenge); } else { k->erg = r; k->da = 1; } return 1;
}
static int __cdecl irq(void *k) { ((KAN *)k)->istirq = 1; return irqda((KAN *)k); }
static void __cdecl nachsehen(void *z) { int i; (void)z; for (i = 0; i < 2; i++) if (kan[i].x) { kan[i].istirq = 0; irqda(&kan[i]); } }   /* Interrupt verloren? */
static int dmastart(GER *x, u32 lba, u32 n, const KSTUECK *l, u32 st, int wr, KAUFTRAG *a)
{
    KAN *k = KAN_(x); u32 i; int e; anfang(x); bmhalt(k); if (st > 32) return ende(x, 1);
    for (i = 0; i < st; i++) { k->prd[2 * i] = l[i].bus; k->prd[2 * i + 1] = l[i].n & 0xFFFF; } k->prd[2 * st - 1] |= 0x80000000UL;
    kd_out16(k->bm + 4, (u16)k->prdbus); kd_out16(k->bm + 6, (u16)(k->prdbus >> 16)); kd_out8(k->bm, (u8)(wr ? 0 : 8)); k->a = a; k->da = 0; k->x = x;
    if ((e = befehl(x, lba, n, wr, 1)) != 0) { k->x = 0; k->a = 0; return ende(x, e); }
    kd_out8(k->bm, (u8)(wr ? 1 : 9)); if (!k->x) kd_out8(k->bm, 0); return 0;
}
static int __cdecl absenden(void *g_, KAUFTRAG *a) { return a->befehl != KPB_LESEN && a->befehl != KPB_SCHREIBEN ? 1 : dmastart((GER *)g_, a->block, a->zahl, a->liste, a->stuecke, a->befehl == KPB_SCHREIBEN, a); }
static void halt_(KAN *k)                         /* Busmaster aus, Platte zuruecksetzen: danach greift niemand mehr auf den Puffer zu. Eingestellt wird vor dem naechsten Befehl */
{
    GER *x = k->x; if (!x) return; bmhalt(k); kd_out8(x->st, 6); d->warte(20); kd_out8(x->st, 2); k->einst = 1; drin = 0; x->pio = 1; dmaaus(x, "DMA kommt nicht zum Ende");
}
static void __cdecl abbrechen(void *g_, KAUFTRAG *a) { KAN *k = KAN_((GER *)g_); if (k->a != a) return; halt_(k); k->a = 0; kg->fertig(a, KA_ABGEBROCHEN, 0); }
static void __cdecl zurueck(void *g_, int stufe) { KAN *k = KAN_((GER *)g_); KAUFTRAG *a = k->a; (void)stufe; if (a) abbrechen(g_, a); }
static int __cdecl sofort(void *g_, u32 befehl_, u32 lba, u32 n, void *p);
static const KDMA kdma = { sizeof(KDMA), 1, 2, 0, 0x10000UL, 0, 18 };
static void dmaprobe(GER *x)                      /* zweimal 64 KB, vom Anfang und aus der Mitte: DMA und PIO muessen dasselbe liefern */
{
    static const char *const nm[3] = { "0", "1", "2" }; KSTUECK l[18]; KAN *k = KAN_(x); u32 st = 18, r, i, j, lba; u32 *b, *c; const char *was = 0; int m = dmaart(x);
    if (!m || k->cd || x->sekt < 512) return; if (!(b = (u32 *)ks->dmahol(&kdma, 65536UL, l, &st))) return; if (!(c = (u32 *)d->hol(4096))) { d->frei(b); return; }
    probe = 1; x->dma = (u8)m; x->dfehl = x->pio = 0; anfang(x); kd_out8(x->st, 2); if (einstellen(x) || !x->dma) was = "Platte nimmt die Betriebsart nicht an"; ende(x, 0);
    for (r = 0; r < 2 && !was; r++) {
        lba = r ? x->sekt / 2 - 64 : 0; for (i = 0; i < 16384; i++) b[i] = 0xA5C35A3CUL + i;
        if (dmastart(x, lba, 128, l, st, 0, 0)) was = "Befehl abgelehnt"; else if (!d->warteauf(&k->da, 3000)) { halt_(k); was = "Probelesen ohne Ende"; } else if (k->erg) was = "Probelesen mit Fehler"; else if (!k->istirq) was = "kein Interrupt";
        for (i = 0; i < 128 && !was; i += 8) if (lauf(x, lba + i, 8, (u8 *)c, 0)) was = "Vergleich nicht lesbar"; else for (j = 0; j < 1024; j++) if (c[j] != b[i * 128 + j]) { was = "Probelesen liefert andere Daten"; break; }
    }
    if (was) { x->dma = 0; d->melde("ATA: %d: kein DMA: %s\n", (int)(x - g), was); } else d->melde("ATA: %d: DMA, %s %s, Probelesen stimmt\n", (int)(x - g), m >= 0x40 ? "UDMA" : "Multiword", nm[m & 3]);
    x->pio = 0; probe = 0; d->frei(b); d->frei(c);
}
static int bmsuche(int a)                         /* Busmaster fuer Anschluss a einrichten; 1 = da */
{
    KAN *k = &kan[a]; u32 v; if (nurpio || !pciort) return 0; v = d->pcilies(pciort, 0x20); if (!(v & 1) || !(v & 0xFFF0)) return 0; v = (v & 0xFFF0) + 8 * a;
    if (!k->prd && !(k->prd = (u32 *)d->puffer(4096, &k->prdbus, 0))) return 0; if (d->nimm(KN_PORT, v, 8, 0)) return 0;
    if (!(k->nr = d->irqan(14 + a, irq, k, 0))) { d->gib(KN_PORT, v); return 0; }
    d->pcischr(pciort, 4, d->pcilies(pciort, 4) & 0xFFFF | 5); k->bm = v; bmhalt(k); return 1;
}
/* Der kurze Weg: PIO braucht keinen Auftrag, die Platte liefert schneller, als Absenden und Wecken kosten. Die Blockgroesse stellt der erste Zugriff nach der
 * Anmeldung ein: vorher gehoert die Platte noch dem BIOS, und das kennt nur seine eigene */
static int __cdecl sofort(void *g_, u32 befehl_, u32 lba, u32 n, void *p)
{
    GER *x = (GER *)g_; int e; if (probe) return 0x80;   /* das Probelesen benutzt den Anschluss */
    if (befehl_ & KPB_NOT) { befehl_ &= ~(u32)KPB_NOT; halt_(&kan[0]); halt_(&kan[1]); } else if (x->dma && !x->pio && n >= 8 && (befehl_ == KPB_LESEN || befehl_ == KPB_SCHREIBEN)) return KPL_AUFTRAG;
    if (x->neu) { x->multi = x->neu; x->neu = 0; kd_out8(x->st, 2); einstellen(x); kd_in8(x->io + 7); kd_out8(x->st, 0); }
    if (befehl_ == KPB_LEEREN) return leeren(x); if (befehl_ != KPB_LESEN && befehl_ != KPB_SCHREIBEN) return 1; e = lauf(x, lba, n, (u8 *)p, befehl_ == KPB_SCHREIBEN); if (!e && x->pio) { x->pio = 0; if (++x->dfehl >= 3) dmaaus(x, "DMA unzuverlaessig"); } return e;   /* ging es mit PIO, lag es am DMA; sonst an der Platte */
}
static const KGERAETE *gt; static const KPLATTEN *pt; static u8 nur16;
static int platte(GER *x, GERNR g_, int i)        /* suchen und anmelden; 1 = laeuft */
{
    KPLATTE2 p; const char *s = "ATA-Platte"; u32 j, m; int da; if (!pruefe(x)) return 0; m = id[47] & 255; if (m > 16) m = 16; while (m & m - 1) m &= m - 1;
    for (j = 0; j < sizeof p; j++) ((u8 *)&p)[j] = 0;
    p.groesse = sizeof p; p.fassung = 1; p.geraet = g_; p.g = x; p.sektoren = x->sekt; p.blockgroesse = 512; p.sofort = sofort; p.merkmale = KPL_NOT;
    if (dmaart(x)) { p.merkmale |= KPL_DMA; p.dma = kdma; p.maxn = 128; p.absenden = absenden; p.abbrechen = abbrechen; p.ruecksetzen = zurueck; }
    for (j = 0; s[j]; j++) p.name[j] = s[j]; p.name[j++] = ' '; p.name[j++] = (char)('0' + i);
    da = pt->anmelden(&p) >= 0; if (da) { if (m > 1) x->neu = (u8)m; } else x->sekt = 0;
    d->melde("ATA: %d: %u Sektoren, %s, %u je Block, %u Bit%s%s\n", i, p.sektoren, x->l48 ? "LBA48" : x->lba ? "LBA" : "CHS", da && m ? m : 1UL, x->b32 ? 32UL : 16UL, x->cache ? "" : ", Schreibcache nicht leerbar", da ? "" : ", bleibt beim BIOS"); return da;
}
static int __cdecl start(GERNR g_)                /* ein Anschluss mit beiden Platten */
{
    KGER k; KPCI pci; int i, j, n = 0; k.groesse = sizeof k; if (gt->lies(g_, &k) || k.ort != 0x1F0 && k.ort != 0x170) return 1; i = k.ort == 0x1F0 ? 0 : 2;
    if (d->nimm(KN_PORT, k.ort, 8, 0)) return 1; if (d->nimm(KN_PORT, k.ort + 0x206, 1, 0)) { d->gib(KN_PORT, k.ort); return 1; }   /* den ganzen Anschluss oder gar nichts */
    bmsuche(i >> 1);
    for (j = i; j < i + 2; j++) {
        GER *x = &g[j]; x->io = k.ort; x->st = k.ort + 0x206; x->sl = (u8)((j & 1) << 4); x->b32 = (u8)(!nur16 && !d->pcisuche(0xFFFF, 0x0101, 0, &pci));   /* 32-Bit-Zugriffe nur am PCI-Controller */
        n += platte(x, g_, j);
    }
    for (j = i; j < i + 2 && n; j++) if (g[j].sekt) dmaprobe(&g[j]);
    if (!n) { if (kan[i >> 1].bm) { d->irqaus(kan[i >> 1].nr); d->gib(KN_PORT, kan[i >> 1].bm); kan[i >> 1].bm = 0; } if (kan[i >> 1].prd) { d->frei(kan[i >> 1].prd); kan[i >> 1].prd = 0; } d->gib(KN_PORT, k.ort); d->gib(KN_PORT, k.ort + 0x206); } return n ? 0 : 2;
}
/* Kein ruhe und kein ende: der Kern hat keinen Auftrag mehr offen, vor dem Neustart nimmt er den Busmaster weg, und eine Platte, die RD2 benutzt, bleibt bis zum Neustart beim Treiber */
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, 0, start }; static const KGEB geb[] = { { KG_GERAETE, 1 }, { KG_PLATTE, 1 }, { KG_GRUND, 1 }, { KG_SPEICHER, 1 } };
extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "ATA-Platten", "RD2", 0x0300, 0, geb, 4, 0, 0, &leben };
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    static const char nm[] = "IDE-Anschluss 1"; static const u16 typ[3] = { 0x7010, 0x7111, 0x1230 }; static const KPASS ps = { KBUS_PCI, 0x8086, 0, 0, 0x010100, 0xFFFF00 }; KPASS q; KGER e; KPCI pci; GERNR ctl = 0; int i, j; d = k;
    for (; *z; z++) if (z[0] == '/') { if (z[1] == '1') nur16 = 1; if ((z[1] & 0xDF) == 'P') nurpio = 1; }   /* /16: nur 16 Bit; /PIO: kein DMA */
    if (!(gt = (const KGERAETE *)k->schnittstelle(KG_GERAETE, 1)) || !(pt = (const KPLATTEN *)k->schnittstelle(KG_PLATTE, 1)) || !(kg = (const KGRUND *)k->schnittstelle(KG_GRUND, 1)) || !(ks = (const KSPEICHER *)k->schnittstelle(KG_SPEICHER, 1))) return 1;
    if (!nurpio && k->pcisuche(0x8086, 0x84CB, 0, &pci)) for (i = 0; i < 3 && !ctl; i++) { q = ps; q.ger = typ[i]; e.groesse = sizeof e; if ((ctl = gt->naechstes(0, &q)) != 0 && !gt->lies(ctl, &e)) { pciort = e.ort; pcityp = typ[i]; } }
    if (pciort && k->takt(nachsehen, 0, 110)) pciort = 0;
    for (i = 0; i < 2; i++) {
        for (j = 0; j < sizeof e; j++) ((u8 *)&e)[j] = 0; e.groesse = sizeof e; e.fassung = 1; e.bus = KBUS_ISA; e.ort = i ? 0x170 : 0x1F0; e.irq = (u8)(14 + i); e.klasse = 0x010100; e.eltern = (u16)(pciort ? ctl : 0);
        for (j = 0; nm[j]; j++) e.name[j] = nm[j]; e.name[14] = (char)('1' + i); if (!gt->neu(&e)) return 1;
    }
    return 0;
}
