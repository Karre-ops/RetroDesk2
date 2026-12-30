/* EL90X.C - 3Com 3C905B-TX und gleich zu bedienende PCI-Karten, Kerntreiber EL90X.K32 (sdk/RD2K32.H, docs/KERN32.md), 28.12.2026.
 * Keine Parameter. Empfang und Fehler per Interrupt; kommt auf der Leitung nichts an, fragt der Treiber die Karte mit dem Zeitgeber ab. Alles zum
 * Chip und die Quellen stehen in src/drv/EL90X.H (gemeinsam mit EL90X.DRV).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
typedef u8 BYTE; typedef u16 WORD; typedef u32 DWORD;
static const KDIENST *d; static u32 io;
#ifdef EL_PROBE                                   /* test/net/EL90PROB.C: Ports eines Registermodells */
#include "EL90PORT.H"
#else
u32 ein32(u32 p); void aus32(u32 p, u32 v);
#pragma aux ein32 = "in eax,dx" parm [edx] value [eax];
#pragma aux aus32 = "out dx,eax" parm [edx] [eax];
#define e8(r) kd_in8(io + (r))
#define e16(r) kd_in16(io + (r))
#define e32(r) ein32(io + (r))
#define a8(r, v) kd_out8(io + (r), (u8)(v))
#define a16(r, v) kd_out16(io + (r), (u16)(v))
#define a32(r, v) aus32(io + (r), (v))
/* ab 40h (Stromsparregister) wortweise wie REF 224: der 40-0483-001 vertraegt dort nur Worte, die Dienste des Kerns lesen und schreiben Doppelworte */
static u16 pwl(u32 o, u32 r) { aus32(0xCF8, 0x80000000UL | o << 8 | r & 0xFC); return kd_in16(0xCFC + (r & 2)); }
static void pws(u32 o, u32 r, u32 w) { aus32(0xCF8, 0x80000000UL | o << 8 | r & 0xFC); kd_out16(0xCFC + (r & 2), (u16)w); }
#endif
#define FERN
#define WARTE(us) d->warte(us)
static u16 plies(u32 o, u32 r) { return r < 0x40 ? (u16)(d->pcilies(o, r & 0xFC) >> (r & 2) * 8) : pwl(o, r); }
#define PLIES(o, r) plies(o, r)
static void pschr(u32 o, u32 r, u32 w)            /* 16 Bits; im Statusregister loescht eine 1: dort Nullen schreiben */
{
    u32 a = r & 0xFC, v, s = (r & 2) * 8;
    if (r >= 0x40) { pws(o, r, w); return; }
    v = a == 4 ? 0 : d->pcilies(o, a);
    d->pcischr(o, a, v & ~(0xFFFFUL << s) | w << s);
}
#define PSCHR(o, r, w) pschr(o, r, w)
#include "../../src/drv/EL90X.H"

static int nz = -1, hirq; static volatile u32 da; static u8 probe, altv = 9, altd;
static void empfange(void) { u32 n; while ((n = rxda()) != 0) { d->empfang(nz, rxpuf(), n); rxfrei(); } }
static void sag(void)                             /* Verbindung ins Protokoll, wenn sie sich geaendert hat */
{
    if (verb == altv && voll == altd) return; altv = verb; altd = voll;
    if (verb == 2 && !mbit) d->melde("EL90X: Verbindung, Tempo unbekannt, halb duplex\n"); else if (verb == 2) d->melde("EL90X: Verbindung %u Mbit, %s\n", mbit, voll ? "voll duplex" : "halb duplex"); else d->melde("EL90X: %s\n", verb ? "keine Verbindung" : "PHY antwortet nicht");
}
static int __cdecl irq(void *g)
{
    u32 k; u16 s; (void)g;
    if (kaputt && !probe) return 0;
    s = e16(R_BEF); if (s == 0xFFFF || !(s & 1)) return 0;
    if (probe) { bef(B_INTAN); bef(B_QUIT | QUITT); if (s & 0x40) da = 1; return 1; }
    for (k = 0; k < 8 && !kaputt && s != 0xFFFF && s & 1; k++) { bef((u16)(B_QUIT | s & QUITT)); pflege(); empfange(); s = e16(R_BEF); }
    if (!kaputt) bef(B_INTAN | ANZEIGE | 1);      /* pflege() kann die Karte neu eingerichtet haben */
    return 1;
}
static void __cdecl takt(void *g)                 /* Verbindung, stehende Karte; ohne Interrupt auch der Empfang */
{
    (void)g; if (kaputt || nz < 0) return;
    zeit0 = 0xFFFF; pflege(); empfange(); sag(); if (hirq && !kaputt) bef(B_INTAN | ANZEIGE | 1);   /* nach einem Neustart sind die Interrupts aus */
}
static int __cdecl senden(void *g, const void *f, u32 n)
{
    const u8 *q = (const u8 *)f; u32 k; (void)g;
    if (n > 1514 || !txfrei()) return 1;
    for (k = 0; k < n; k++) sp[k] = q[k]; while (n < 60) sp[n++] = 0;
    txlos((WORD)n); return 0;
}
static void __cdecl schluss(void *g, u32 art) { (void)g; (void)art; halt(); kaputt = 1; }
static int leitung_irq(void)                      /* Interrupt anfordern: kommt er auf der angemeldeten Leitung an? */
{
    da = 0; probe = 1; bef(B_QUIT | QUITT); bef(B_ANZ | 0x40); bef(B_INTAN | 0x41); bef(B_IRQ); d->warteauf(&da, 20);
    bef(B_INTAN); bef(B_QUIT | QUITT); probe = 0; return da != 0;
}
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    static const u16 id[4] = { 0x9055, 0x9200, 0x9800, 0x7646 }; static const char *const woran[8] = { "", "", "", "antwortet nicht", "Ruecksetzen haengt", "EEPROM antwortet nicht", "keine Netzadresse", "" };
    KPCI g; KNETZ n; u32 i, nr, bus; u8 *p; int ok = 0; const char *s = "3Com EtherLink XL"; (void)z;
    d = k; if (k->fassung >> 8 != KD_FASSUNG >> 8 || !KD_HAT(k, takt)) return 1;
    for (i = 0; i < 4 && !ok; i++) for (nr = 0; nr < 4 && !ok && !k->pcisuche(0x10B7, id[i], nr, &g); nr++) {
        io = g.bar[0] & 0xFF80; ort = (WORD)g.ort; if (!(g.bar[0] & 1) || !io) { k->melde("EL90X: Karte ohne Ports\n"); continue; }
        if (KD_NIMM(k, KN_PORT, io, 128, 0)) continue;
        strom(); if (!(ok = karte())) { KD_GIB(k, KN_PORT, io); k->melde("EL90X: Karte %x an Port %x: %s\n", g.ger, io, woran[schritt & 7]); }
    }
    if (!ok) return 2;
    for (nrx = 24; !(p = (u8 *)k->puffer(ELPLATZ(nrx), &bus, 0)); nrx >>= 1) if (nrx <= 3) { halt(); return 7; }   /* 38 KB, notfalls 20, 11 oder 6 */
    dpd = (volatile ELD *)p; upd = dpd + 1; sp = p + 16 + 16 * nrx; ep = sp + PUFG; bbus = bus; dpd->len = 0; busan();
    k->melde("EL90X: 3Com %x, Port %x, IRQ %u, Adresse %x:%x:%x:%x:%x:%x%s\n", g.ger, io, g.irq, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], summe ? "" : ", EEPROM-Pruefsumme falsch");
    if ((hirq = k->irqan(g.irq, irq, 0, KI_TEILEN)) != 0 && !leitung_irq()) { k->irqaus(hirq); hirq = 0; }
    if (!hirq) k->melde("EL90X: auf IRQ %u kommt nichts an, Abfrage mit dem Zeitgeber (langsam)\n", g.irq);
    leitung(); for (i = 0; i < 25 && verb == 1; i++) { k->luft(20000); leitung(); }
    sag();
    if (!einrichten() || k->ende(schluss, 0) || k->takt(takt, 0, hirq ? 500 : 1)) { if (hirq) k->irqaus(hirq); halt(); k->frei(p); return 6; }
    for (i = 0; i < sizeof n; i++) ((u8 *)&n)[i] = 0;
    n.groesse = sizeof n; n.senden = senden; for (i = 0; i < 6; i++) n.mac[i] = mac[i]; for (i = 0; s[i]; i++) n.name[i] = s[i];
    if ((nz = k->netz(&n)) < 0) { if (hirq) k->irqaus(hirq); k->takt(takt, 0, 0); halt(); kaputt = 1; return 4; }
    if (hirq) bef(B_INTAN | ANZEIGE | 1);
    return 0;
}
