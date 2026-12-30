/* NE2000.C - Netzkarten mit DP8390 (NE2000 ISA, RTL8029 und Nachbauten), Kerntreiber NE2000.K32 (sdk/RD2K32.H, docs/KERN32.md)
 * Zeile: PORT=300 IRQ=3 (nur ISA-Karten, auch 0x300; PCI-Karten findet der Kern). Eine Karte je Rechner, PCI vor ISA. Meldet sich die Leitung nicht,
 * fragt der Kern mit abfragen() nach. Laesst sich entladen. Gebaut nach dem Datenblatt DP8390D/NS32490D.
 * start, ruhe, weiter und ende laufen in einem Faden, also mit offenen Interrupts: solange zu gesetzt ist, fassen irq() und senden() die Karte nicht an.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
#define SENDE 0x40
#define VORN  0x46
#define HINTEN 0x80
static const KDIENST *d; static const KGERAETE *gt; static u32 io, haelt; static int leitg; static volatile u8 zu = 1; static u8 geraten, soll;   /* haelt: Geraet, das laeuft; soll: imr im Betrieb */
static u8 naechste, mac[6]; static u32 haengt; static int nz = -1; static u8 rahmen[1520]; static volatile u32 da; static volatile u8 probe; static u8 imr;   /* imr: 11h = Interrupt bei Empfang und Ueberlauf */
#define o(r, v) kd_out8(io + (r), (u8)(v))
#define i_(r) kd_in8(io + (r))
static void fern(u32 a, u32 n, u8 art) { o(0, 0x22); o(7, 0x40); o(10, n); o(11, n >> 8); o(8, a); o(9, a >> 8); o(0, art); }
static void hole(u32 a, u8 *z, u32 n)
{
    if (!n) return; fern(a, (n + 1) & ~1UL, 0x0A); if (n > 1) kd_ins16(io + 16, z, n >> 1); if (n & 1) z[n - 1] = (u8)kd_in16(io + 16); o(0, 0x22);
}
static void einrichten(void)
{
    u32 k; o(0, 0x21); o(14, 0x49); o(10, 0); o(11, 0); o(12, 0x20); o(13, 2); o(1, VORN); o(2, HINTEN); o(3, VORN); o(4, SENDE); o(7, 0xFF); o(15, 0);
    o(0, 0x61); for (k = 0; k < 6; k++) o(1 + k, mac[k]); for (k = 8; k < 16; k++) o(k, 0); naechste = VORN + 1; o(7, naechste);
    o(0, 0x22); o(13, 0); o(12, 4); o(15, imr); haengt = 0;   /* eigene Adresse und Rundrufe */
}
static int karte(u32 p)
{
    static u8 pr[32]; u32 k;
    io = p; if (i_(0) == 0xFF) return 0;
    o(31, i_(31)); for (k = 0; k < 50 && !(i_(7) & 0x80); k++) d->warte(100);
    o(0, 0x21); d->warte(2000); if ((i_(0) & 0x3F) != 0x21) return 0;
    o(14, 0x49); o(10, 0); o(11, 0); o(12, 0x20); o(13, 2); o(7, 0xFF); o(15, 0); hole(0, pr, 32);
    for (k = 0; k < 6; k++) { mac[k] = pr[2 * k]; if (pr[2 * k] != pr[2 * k + 1]) return 0; }   /* 16-Bit-Zugriff: jedes Byte doppelt */
    for (k = 0; k < 6 && !mac[k]; k++) ;
    return k < 6 && !(mac[0] & 1) && pr[28] != 'B';
}
static void empfange(void)
{
    static u8 k[4]; u32 n, t, w; u8 c, voll = 0, noch = 0;
    if (i_(7) & 0x10) { noch = (u8)(i_(0) & 4); o(0, 0x21); d->warte(2000); if (i_(7) & 0x0A) noch = 0; o(10, 0); o(11, 0); o(13, 2); o(0, 0x22); voll = 1; }
    for (w = 0; w < 64; w++) {
        o(0, 0x62); c = i_(7); o(0, 0x22); if (c == naechste && !voll) break;
        hole(naechste << 8, k, 4); n = (k[2] | (u32)k[3] << 8) - 4; t = naechste + ((n + 4 + 255) >> 8); if (t >= HINTEN) t -= HINTEN - VORN;
        if (c < VORN || c >= HINTEN || k[1] < VORN || k[1] >= HINTEN || n < 14 || n > 1518 || k[1] != t && k[1] != (t + 1 >= HINTEN ? VORN : t + 1)) { einrichten(); return; }
        if (k[0] & 1) { u32 p = ((u32)naechste << 8) + 4, r = ((u32)HINTEN << 8) - p; if (r > n) r = n; hole(p, rahmen, r); hole(VORN << 8, rahmen + r, n - r); d->empfang(nz, rahmen, n); }
        naechste = k[1]; o(3, naechste == VORN ? HINTEN - 1 : naechste - 1);
        if (voll) { o(7, 0x10); o(13, 0); voll = 0; if (noch) o(0, 0x26); }
    }
}
static int __cdecl irq(void *g)
{
    u8 s; (void)g; if (zu && !probe) return 0; s = i_(7); if (probe) { if (!(s & 0x40)) return 0; o(15, 0); o(7, 0x40); da = 1; return 1; }
    s &= 0x11; if (!s) return 0;
    o(15, 0); o(7, 1); if (nz >= 0) empfange(); else o(7, 0x10); o(15, imr); return 1;
}
static int __cdecl senden(void *g, const void *f, u32 n)   /* laeuft mit gesperrten Interrupts, irq() kann nicht dazwischen */
{
    static u8 kurz[60]; u32 k, l; const u8 *q = (const u8 *)f; (void)g; if (zu || n > 1514) return 1;
    if (n < 60) { for (k = 0; k < 60; k++) kurz[k] = k < n ? q[k] : 0; f = kurz; q = kurz; n = 60; }   /* mit Nullen auffuellen, nicht mit dem, was in der Karte steht */
    l = (n + 1) & ~1UL;
    for (k = 0; k < 200 && i_(0) & 4; k++) d->warte(10);
    if (i_(0) & 4) { if (++haengt > 100) einrichten(); return 1; }
    haengt = 0; fern((u32)SENDE << 8, l, 0x12); kd_outs16(io + 16, f, n >> 1); if (n & 1) kd_out16(io + 16, q[n - 1]);
    for (k = 0; k < 100 && !(i_(7) & 0x40); k++) d->warte(10);
    if (!(i_(7) & 0x40)) { einrichten(); return 1; }
    o(7, 0x4A); o(5, n); o(6, n >> 8); o(0, 0x26); return 0;
}
static u32 zahl(const char *z, char a, u32 basis, u32 vor)   /* Wert hinter "A...=" */
{
    u32 v = 0; for (; *z; z++) if ((*z & 0xDF) == a) { while (*z && *z != '=') z++; if (!*z) break;
        z++; if (basis == 16 && *z == '0' && (z[1] & 0xDF) == 'X') z += 2;
        for (; ; z++) { u32 c = *z >= '0' && *z <= '9' ? *z - '0' : (*z & 0xDF) >= 'A' && (*z & 0xDF) <= 'F' ? (*z & 0xDF) - 'A' + 10 : 99; if (c >= basis) return v; v = v * basis + c; } }
    else while (*z && *z != ' ') { if (!z[1]) return vor; z++; }
    return vor;
}
static int leitung(void)                          /* Interrupt "fern fertig" ausloesen: kommt er auf der angemeldeten Leitung an? */
{
    da = 0; probe = 1; o(0, 0x21); o(7, 0xFF); o(15, 0x40); fern(0, 2, 0x0A); kd_in16(io + 16); d->warteauf(&da, 20);
    o(0, 0x21); o(15, 0); o(7, 0xFF); probe = 0; return da != 0;
}
static void los(void) { imr = 0; einrichten(); imr = soll; zu = 0; o(15, imr); }   /* erst freigeben, dann den Interrupt zulassen: sonst ginge der erste verloren */
static void still(void) { imr = 0; o(15, 0); zu = 1; o(0, 0x21); d->warte(2000); o(7, 0xFF); }
static int __cdecl pruefe(GERNR g_) { KGER k; k.groesse = sizeof k; return !haelt && !gt->lies(g_, &k) && (k.bus == KBUS_ISA || gt->bereich(g_, 0) & 1); }
static int __cdecl start(GERNR g_)
{
    KGER k; KNETZ n; u32 i, p, q; const char *s = "NE2000"; k.groesse = sizeof k; if (gt->lies(g_, &k)) return 1; q = k.irq; p = k.ort;
    if (k.bus == KBUS_PCI) { p = gt->bereich(g_, 0) & 0xFFE0; d->pcischr(k.ort, 4, (d->pcilies(k.ort, 4) & 0xFFFF) | 1); }
    if (d->nimm(KN_PORT, p, 32, 0)) return 2;
    i = geraten ? kd_in8(p) : 0;                  /* nur geraten: beschreiben erst, wenn dort ein ruhender DP8390 stehen kann */
    if (i & 0x3C && (i & 0x3C) != 0x20 || !karte(p)) { d->gib(KN_PORT, p); return 2; }
    d->melde("NE2000: Port %x, IRQ %u\n", io, q);
    leitg = q && q < 16 ? d->irqan(q, irq, 0, k.bus == KBUS_PCI ? KI_TEILEN : 0) : 0; soll = 0x11;
    if (!leitg || !leitung()) { if (leitg) d->irqaus(leitg); leitg = 0; soll = 0; d->melde("NE2000: auf IRQ %u kommt nichts an, Abfrage mit dem Zeitgeber (langsam)\n", q); }
    for (i = 0; i < sizeof n; i++) ((u8 *)&n)[i] = 0;
    n.groesse = sizeof n; n.senden = senden; for (i = 0; i < 6; i++) n.mac[i] = mac[i]; for (i = 0; s[i]; i++) n.name[i] = s[i];
    if ((nz = d->netz(&n)) < 0) { still(); if (leitg) d->irqaus(leitg); d->gib(KN_PORT, p); return 4; }
    los(); haelt = g_; return 0;
}
static int __cdecl ruhe(GERNR g_, u32 ms) { (void)g_; (void)ms; still(); return 0; }
static int __cdecl weiter(GERNR g_) { (void)g_; los(); return 0; }
static void __cdecl ende(GERNR g_) { (void)g_; if (leitg) d->irqaus(leitg); d->gib(KN_PORT, io); leitg = 0; haelt = 0; nz = -1; }   /* das Netz meldet der Kern ab */
static void __cdecl abfragen(GERNR g_) { (void)g_; irq(0); }
#define P(h, g) { KBUS_PCI, h, g, KP_UNGEPRUEFT, 0, 0 }
static const KPASS pass[] = { { KBUS_PCI, 0x10EC, 0x8029, KP_EMULATOR, 0, 0 }, P(0x1050, 0x0940), P(0x11F6, 0x1401), P(0x8E2E, 0x3000), P(0x4A14, 0x5000), P(0x1106, 0x0926), P(0x10BD, 0x0E34) };
#define NPASS (sizeof pass / sizeof pass[0])
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, pruefe, start, ruhe, weiter, 0, ende, abfragen }; static const KGEB geb[] = { { KG_GERAETE, 1 } };
extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "NE2000", "RD2", 0x0200, KI_WUNSCH, geb, 1, pass, NPASS, &leben };
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    KGER e; KPCI g; u32 i, p = zahl(z, 'P', 16, 0); const char *s = "NE2000 (ISA)"; d = k; if (!(gt = (const KGERAETE *)k->schnittstelle(KG_GERAETE, 1))) return 1;
    for (i = 0; i < NPASS; i++) if (!k->pcisuche(pass[i].hst, pass[i].ger, 0, &g) && g.bar[0] & 1) return 0;
    if (!p) { p = 0x300; geraten = 1; }
    if (p < 0x200 || p > 0x3E0 || p & 31) { k->melde("NE2000: Port %x ungueltig\n", p); return 5; }   /* darunter liegen DMA, Zeitgeber und Interruptcontroller */
    for (i = 0; i < sizeof e; i++) ((u8 *)&e)[i] = 0; e.groesse = sizeof e; e.fassung = 1; e.bus = KBUS_ISA; e.ort = p; e.irq = (u8)zahl(z, 'I', 10, 3); e.klasse = 0x020000;
    for (i = 0; s[i]; i++) e.name[i] = s[i]; return gt->neu(&e) ? 0 : 1;
}
