/* NE2000.C - Netzkarten mit DP8390 (NE2000 ISA, RTL8029 und Nachbauten), Kerntreiber NE2000.K32 (sdk/RD2K32.H, docs/KERN32.md)
 * Zeile: PORT=300 IRQ=3 (nur ISA-Karten, auch 0x300; PCI-Karten findet der Treiber selbst). Meldet sich die Leitung nicht, fragt der Treiber die
 * Karte mit dem Zeitgeber ab. Gebaut nach dem Datenblatt DP8390D/NS32490D.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
#define SENDE 0x40
#define VORN  0x46
#define HINTEN 0x80
static const KDIENST *d; static u32 io; static u8 naechste, mac[6]; static u32 haengt; static int nz = -1; static u8 rahmen[1520]; static volatile u32 da; static u8 probe, imr = 0x11;   /* imr: Interrupt bei Empfang und Ueberlauf */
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
static int nimm(u32 p) { if (KD_NIMM(d, KN_PORT, p, 32, 0)) return 0; if (karte(p)) return 1; KD_GIB(d, KN_PORT, p); return 0; }   /* 1 = Karte da, ihre Ports gehoeren uns */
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
    u8 s = i_(7); (void)g; if (probe) { if (!(s & 0x40)) return 0; o(15, 0); o(7, 0x40); da = 1; return 1; }
    s &= 0x11; if (!s) return 0;
    o(15, 0); o(7, 1); if (nz >= 0) empfange(); else o(7, 0x10); o(15, imr); return 1;
}
static int __cdecl senden(void *g, const void *f, u32 n)   /* laeuft mit gesperrten Interrupts, irq() kann nicht dazwischen */
{
    static u8 kurz[60]; u32 k, l; const u8 *q = (const u8 *)f; (void)g;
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
static void __cdecl abfrage(void *g) { irq(g); }
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    static const u16 id[][2] = { { 0x10EC, 0x8029 }, { 0x1050, 0x0940 }, { 0x11F6, 0x1401 }, { 0x8E2E, 0x3000 }, { 0x4A14, 0x5000 }, { 0x1106, 0x0926 }, { 0x10BD, 0x0E34 } };
    KPCI g; KNETZ n; u32 i, q = 0, fl = 0; int h; const char *s = "NE2000";
    d = k; if (k->fassung >> 8 != KD_FASSUNG >> 8 || !KD_HAT(k, empfang)) return 1;
    for (i = 0; i < 7; i++) if (!k->pcisuche(id[i][0], id[i][1], 0, &g) && g.bar[0] & 1) { k->pcischr(g.ort, 4, (k->pcilies(g.ort, 4) & 0xFFFF) | 1); if (nimm(g.bar[0] & 0xFFE0)) { q = g.irq; fl = KI_TEILEN; break; } }
    if (i == 7) {
        u32 p = zahl(z, 'P', 16, 0);
        if (!p) { p = 0x300; if (KD_NIMM(k, KN_PORT, p, 32, 0)) return 2; i = kd_in8(p); if (i & 0x3C && (i & 0x3C) != 0x20) return 2; }   /* nur geraten: beschreiben erst, wenn dort ein ruhender DP8390 stehen kann */
        if (p < 0x200 || p > 0x3E0 || p & 31) { k->melde("NE2000: Port %x ungueltig\n", p); return 5; }   /* darunter liegen DMA, Zeitgeber und Interruptcontroller */
        if (!nimm(p)) return 2; q = zahl(z, 'I', 10, 3);
    }
    for (i = 0; i < sizeof n; i++) ((u8 *)&n)[i] = 0;
    n.groesse = sizeof n; n.senden = senden; for (i = 0; i < 6; i++) n.mac[i] = mac[i]; for (i = 0; s[i]; i++) n.name[i] = s[i];
    k->melde("NE2000: Port %x, IRQ %u\n", io, q);
    if (!(h = k->irqan(q, irq, 0, fl))) return 3;       /* erst die Leitung, dann melden: ein Fehler darf nichts zuruecklassen */
    if (!leitung()) {
        k->irqaus(h); h = 0; k->melde("NE2000: auf IRQ %u kommt nichts an%s\n", q, KD_HAT(k, takt) ? ", Abfrage mit dem Zeitgeber (langsam)" : "");
        if (!KD_HAT(k, takt) || k->takt(abfrage, 0, 1)) return 6; imr = 0;
    }
    if ((nz = k->netz(&n)) < 0) { if (h) k->irqaus(h); else k->takt(abfrage, 0, 0); return 4; }
    einrichten(); return 0;
}
