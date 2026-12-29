/* ATA.C - Festplatten an den IDE-Anschluessen, Kerntreiber ATA.K32 (sdk/RD2K32.H, docs/KERN32.md)
 * PIO mit READ/WRITE MULTIPLE, CHS, LBA28 und LBA48. Abfragen statt Interrupt: die Platte liefert schneller, als ein Wechsel kostet.
 * Antwortet eine Platte nicht gleich (Anlaufen, Defekt), wartet der Treiber ueber luft(): Uhr, Tastatur und Netz laufen weiter. Der Kern haelt solange
 * jeden anderen Zugriff auf seine Platten fern. Nach einer Zeitueberschreitung wird zurueckgesetzt, bis zum naechsten Erfolg gelten kurze Fristen.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
static const KDIENST *d;
typedef struct { u32 io, st; u8 sl, lba, l48, multi, b32, cache, krank; u32 sekt, zyl, koe, spt; } GER;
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
static int einstellen(GER *x)                     /* nach dem Ruecksetzen: Einteilung (91h) und Blockgroesse (C6h); 1 = antwortet nicht */
{
    waehle(x, 0xA0); if (warte(x, 0, 0, 5000) == 2) return 1;
    if (!x->lba) { kd_out8(x->io + 2, (u8)x->spt); waehle(x, (u8)(0xA0 | (x->koe - 1))); kd_out8(x->io + 7, 0x91); kurz(x); warte(x, 0, 0, 1000); }
    if (x->multi > 1) { kd_out8(x->io + 2, x->multi); kd_out8(x->io + 7, 0xC6); kurz(x); if (warte(x, 0, 0, 1000)) x->multi = 1; }
    return 0;
}
static void ruecksetzen(GER *x)                   /* trifft beide Geraete am Anschluss */
{
    int i; x->krank = 1; kd_out8(x->st, 6); d->warte(20); kd_out8(x->st, 2); d->warte(3000);
    for (i = 0; i < 4; i++) if (g[i].sekt && g[i].io == x->io && einstellen(&g[i])) break;   /* belegt meldet der ganze Anschluss */
}
static int frei_(GER *x)                          /* Geraet waehlen; haengt der Anschluss noch von frueher, hilft vielleicht das Ruecksetzen */
{
    waehle(x, (u8)(x->lba ? 0xE0 : 0xA0)); if (warte(x, 0, 0, 5000) != 2) return 0;
    ruecksetzen(x); waehle(x, (u8)(x->lba ? 0xE0 : 0xA0)); return warte(x, 0, 0, 1000) == 2;
}
static void anfang(GER *x) { if (drin && drin->io == x->io) ruecksetzen(x); drin = x; }
static int ende(GER *x, int e) { if (!e) x->krank = 0; drin = 0; kd_in8(x->io + 7); kd_out8(x->st, 0); return e; }   /* Interrupt quittieren, Anschluss wie vom BIOS erwartet */
static int befehl(GER *x, u32 lba, u32 n, int wr) /* n bis 128 */
{
    u32 hoch = x->l48 && lba + n > 0x0FFFFFFFUL; u8 k;
    kd_out8(x->st, 2);                            /* kein Interrupt */
    if (frei_(x)) return 0x80;
    if (hoch) {
        kd_out8(x->io + 2, 0); kd_out8(x->io + 3, (u8)(lba >> 24)); kd_out8(x->io + 4, 0); kd_out8(x->io + 5, 0);
        kd_out8(x->io + 2, (u8)n); kd_out8(x->io + 3, (u8)lba); kd_out8(x->io + 4, (u8)(lba >> 8)); kd_out8(x->io + 5, (u8)(lba >> 16)); waehle(x, 0xE0);
        k = (u8)(wr ? x->multi > 1 ? 0x39 : 0x34 : x->multi > 1 ? 0x29 : 0x24);
    } else {
        kd_out8(x->io + 2, (u8)n);
        if (x->lba) { waehle(x, (u8)(0xE0 | lba >> 24)); kd_out8(x->io + 3, (u8)lba); kd_out8(x->io + 4, (u8)(lba >> 8)); kd_out8(x->io + 5, (u8)(lba >> 16)); }
        else { u32 s = lba % x->spt + 1, h = lba / x->spt, c = h / x->koe; waehle(x, (u8)(0xA0 | h % x->koe)); kd_out8(x->io + 3, (u8)s); kd_out8(x->io + 4, (u8)c); kd_out8(x->io + 5, (u8)(c >> 8)); }
        k = (u8)(wr ? x->multi > 1 ? 0xC5 : 0x30 : x->multi > 1 ? 0xC4 : 0x20);
    }
    kd_out8(x->io + 7, k); kurz(x); return 0;
}
static int fehler(GER *x, int w)                  /* Status in einen INT-13h-Fehler uebersetzen */
{
    u8 e = w == 1 ? kd_in8(x->io + 1) : 0; if (w == 2) { ruecksetzen(x); return 0x80; }
    if (e & 4 && x->multi > 1) einstellen(x);     /* Blockgroesse vergessen? Der Kern wiederholt den Zugriff */
    return e & 0x40 ? 0x10 : e & 0x10 ? 4 : e & 0x80 ? 0x0A : 0x20;
}
static int lauf(GER *x, u32 lba, u32 n, u8 *p, int wr)
{
    u32 k, m; int w, e = 0; anfang(x);
    while (n && !e) {
        k = n > 128 ? 128 : n; n -= k; if ((e = befehl(x, lba, k, wr)) != 0) break; lba += k;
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
static int __cdecl lesen(void *x, u32 lba, u32 n, void *z) { return lauf((GER *)x, lba, n, (u8 *)z, 0); }
static int __cdecl schreiben(void *x, u32 lba, u32 n, const void *q) { return lauf((GER *)x, lba, n, (u8 *)q, 1); }
static int __cdecl leeren(void *g_)               /* FLUSH CACHE; darf nach der Norm 30 s dauern */
{
    GER *x = (GER *)g_; int w, e = 0; if (!x->cache) return 1; anfang(x);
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
    w = warte(x, 8, 8, 1000); if (w) return 0;   /* CD-Laufwerke lehnen EC ab */
    kd_ins16(x->io, id, 256); if (id[0] & 0x8000 || id[0] == 0x848A && 0) return 0;
    x->zyl = id[1]; x->koe = id[3]; x->spt = id[6]; if (id[53] & 1 && id[55] && id[56]) { x->zyl = id[54]; x->koe = id[55]; x->spt = id[56]; }
    x->lba = (u8)((id[49] & 0x200) != 0); x->l48 = (u8)((id[83] & 0xC400) == 0x4400); x->cache = (u8)((id[83] & 0xD000) == 0x5000);
    x->sekt = x->lba ? id[60] | (u32)id[61] << 16 : x->zyl * x->koe * x->spt;
    if (x->l48) x->sekt = id[102] || id[103] ? 0xFFFFFFFFUL : id[100] | (u32)id[101] << 16;
    if (!x->sekt || !x->lba && (!x->koe || !x->spt)) return 0;
    return 1;
}
static int pruefe(GER *x)                         /* danach steht der Anschluss wieder, wie ihn das BIOS erwartet: Geraet 0, Interrupt an */
{
    int r = pruefe_(x); if (!r) x->sekt = 0; x->multi = 1;
    kd_in8(x->io + 7); kd_out8(x->io + 6, 0xA0); kurz(x); kd_out8(x->st, 0); return r;
}
static void bloecke(GER *x, u32 m)                /* erst wenn der Kern die Platte uebernommen hat: das BIOS kennt nur seine eigene Blockgroesse */
{
    x->multi = (u8)m; if (x->multi > 16) x->multi = 16; while (x->multi & x->multi - 1) x->multi &= x->multi - 1;
    kd_out8(x->st, 2); if (x->multi > 1) einstellen(x); kd_in8(x->io + 7); kd_out8(x->st, 0);
}
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    static const u32 io[2] = { 0x1F0, 0x170 }; int i, j, n = 0; KPLATTE p; KPCI pci; const char *s = "ATA-Platte";
    d = k; if (k->fassung >> 8 != KD_FASSUNG >> 8 || !KD_HAT(k, luft)) return 1;
    for (i = 0; i < 4; i++) {
        GER *x = &g[i];
        if (!(i & 1) && KD_NIMM(k, KN_PORT, io[i >> 1], 8, 0)) { i++; continue; }   /* den ganzen Anschluss oder gar nichts */
        if (!(i & 1) && KD_NIMM(k, KN_PORT, io[i >> 1] + 0x206, 1, 0)) { KD_GIB(k, KN_PORT, io[i >> 1]); i++; continue; }
        x->io = io[i >> 1]; x->st = x->io + 0x206; x->sl = (u8)((i & 1) << 4);
        x->b32 = (u8)(!k->pcisuche(0xFFFF, 0x0101, 0, &pci));       /* 32-Bit-Zugriffe nur am PCI-Controller */
        for (j = 0; z[j]; j++) if (z[j] == '/' && z[j + 1] == '1') x->b32 = 0;   /* /16: nur 16 Bit */
        if (!pruefe(x)) continue;
        for (j = 0; j < sizeof p; j++) ((u8 *)&p)[j] = 0;
        p.groesse = sizeof p; p.g = x; p.sektoren = x->sekt; p.lesen = lesen; p.schreiben = schreiben; p.leeren = leeren;
        for (j = 0; s[j]; j++) p.name[j] = s[j]; p.name[j++] = ' '; p.name[j++] = (char)('0' + i);
        { u32 m = id[47]; int da = k->platte(&p) >= 0; if (da) { bloecke(x, m); n++; } else x->sekt = 0;
          k->melde("ATA: %d: %u Sektoren, %s, %u je Block, %u Bit%s%s\n", i, p.sektoren, x->l48 ? "LBA48" : x->lba ? "LBA" : "CHS", (u32)x->multi, x->b32 ? 32UL : 16UL, x->cache ? "" : ", Schreibcache nicht leerbar", da ? "" : ", bleibt beim BIOS"); }
    }
    for (i = 0; i < 4; i += 2) if (!g[i].sekt && !g[i + 1].sekt) { KD_GIB(k, KN_PORT, io[i >> 1]); KD_GIB(k, KN_PORT, io[i >> 1] + 0x206); }
    return n ? 0 : 2;
}
