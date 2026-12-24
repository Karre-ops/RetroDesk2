/* KDRV.C - 32-Bit-Treiber des RD2-Kerns: Lader, Dienste (sdk/RD2K32.H), Platten und Netz, Kern-API INT 2Fh AH=D7h (docs/KERN32.md) */
#include "K.H"
#include "RD2K32.H"
#define MAXT 16
#define NRING 32
static struct { char name[13]; u8 da; u32 groesse; } tr[MAXT]; static int ntr;
static struct { KIRQ f; void *g; u8 irq, flags; } ih[16]; static u32 irqda, leer[16]; static u8 frueher[2];
static KPLATTE pl[4]; static u8 plda[4], plfehl; static u32 plspt[4], plkoe[4];
static KNETZ nz[2]; static int nnz; static struct { u8 *d; u16 len[NRING]; volatile u32 ein, aus; u32 verworfen; } nr[2];
static char kopie[104]; static u32 jems = 1000; static KDIENST kd;

/* ---- Dienste ---- */
static void *__cdecl d_hol(u32 n)
{
    u32 k = (n + 4095) >> 12, w = k, p; if (!n) return 0;
    p = kb_alloc(&k, KB_TREIBER); if (!p) return 0; if (k < w) { kb_free1(p); return 0; }
    kset(P2V(p), 0, w << 12); return P2V(p);
}
static void __cdecl d_frei(void *p) { if (p) kb_free1(V2P(p) & ~4095UL); }
static void *__cdecl d_puffer(u32 n, u32 *bus, u32 flags)
{
    void *v[4]; int i, k; u32 a = 0;
    for (i = 0; i < 4; i++) { if (!(v[i] = d_hol(n))) break; a = V2P(v[i]); if (!(flags & KP_ISA) || a + n <= 0x1000000UL && a >> 16 == (a + n - 1) >> 16) break; }
    for (k = 0; k < i && k < 4; k++) d_frei(v[k]);
    if (i == 4 || !v[i]) return 0;
    *bus = a; return v[i];
}
static void *__cdecl d_abbild(u32 phys, u32 n) { return (void *)dpmi_abbild(phys, n); }
static void maske(u32 irq, int zu) { u16 p = irq < 8 ? 0x21 : 0xA1; u8 b = (u8)(1 << (irq & 7)), m = k_inb(p); k_outb(p, (u8)(zu ? m | b : m & ~b)); if (!zu && irq > 7) k_outb(0x21, (u8)(k_inb(0x21) & ~4)); }
static int __cdecl d_irqan(u32 irq, KIRQ f, void *g, u32 flags)
{
    int i, k = -1; u8 b;
    if (irq == 2) irq = 9; if (irq > 15 || irq < 3 || irq == 8 || irq == 13) return 0;
    for (i = 0; i < 16; i++) if (ih[i].f) { if (ih[i].irq == irq && !(ih[i].flags & flags & KI_TEILEN)) return 0; } else if (k < 0) k = i;
    if (k < 0) return 0;
    b = (u8)(1 << (irq & 7)); if (!(irqda >> irq & 1)) { if (k_inb(irq < 8 ? 0x21 : 0xA1) & b) frueher[irq >> 3] &= ~b; else frueher[irq >> 3] |= b; }
    ih[k].irq = (u8)irq; ih[k].flags = (u8)flags; ih[k].g = g; ih[k].f = f; irqda |= 1UL << irq; leer[irq] = 0; maske(irq, 0); return k + 1;
}
static void __cdecl d_irqaus(int n)
{
    u32 irq; int i; if (n < 1 || n > 16 || !ih[n - 1].f) return;
    irq = ih[n - 1].irq; ih[n - 1].f = 0; for (i = 0; i < 16; i++) if (ih[i].f && ih[i].irq == irq) return;
    irqda &= ~(1UL << irq); if (!(frueher[irq >> 3] >> (irq & 7) & 1)) maske(irq, 1);
}
int kdrv_irq(int irq)                             /* aus trap(): 1 = erledigt, EOI gegeben */
{
    int i, da = 0;
    if (!(irqda >> irq & 1)) return 0;
    if ((irq & 7) == 7) { u16 p = irq < 8 ? 0x20 : 0xA0; u8 r; k_outb(p, 0x0B); r = k_inb(p); k_outb(p, 0x0A); if (!(r & 0x80)) { if (irq == 15) k_outb(0x20, 0x20); return 1; } }   /* Stoerimpuls */
    for (i = 0; i < 16; i++) if (ih[i].f && ih[i].irq == irq && ih[i].f(ih[i].g)) da = 1;
    if (!da) { if (frueher[irq >> 3] >> (irq & 7) & 1) return 0;   /* gehoert auch dem unteren Speicher */
        if (++leer[irq] >= 1000) { maske(irq, 1); kprintf("K32: IRQ %u abgeschaltet, niemand quittiert\n", irq); } } else leer[irq] = 0;
    if (irq > 7) k_outb(0xA0, 0x20); k_outb(0x20, 0x20); return 1;
}
static const u8 seite[8] = { 0x87, 0x83, 0x81, 0x82, 0, 0x8B, 0x89, 0x8A };
static int __cdecl d_dmaan(u32 k, u32 bus, u32 n, u32 modus)
{
    u16 b, z; u32 a = bus, w = n;
    if (!k || k == 4 || k > 7 || !n || bus + n > 0x1000000UL) return 1;
    if (k < 4) { if (bus >> 16 != (bus + n - 1) >> 16) return 1; b = (u16)(k * 2); z = (u16)(b + 1); }
    else { if (bus & 1 || n & 1 || bus >> 17 != (bus + n - 1) >> 17) return 1; a = bus >> 1; w = n >> 1; b = (u16)(0xC0 + (k - 4) * 4); z = (u16)(b + 2); }
    k_outb(k < 4 ? 0x0A : 0xD4, (u8)(4 | k & 3)); k_outb(k < 4 ? 0x0B : 0xD6, (u8)(modus | k & 3)); k_outb(k < 4 ? 0x0C : 0xD8, 0);
    k_outb(b, (u8)a); k_outb(b, (u8)(a >> 8)); k_outb(seite[k], (u8)(bus >> 16)); w--; k_outb(z, (u8)w); k_outb(z, (u8)(w >> 8));
    k_outb(k < 4 ? 0x0A : 0xD4, (u8)(k & 3)); return 0;
}
static u32 __cdecl d_dmaaus(u32 k)
{
    u32 r; u16 z = (u16)(k < 4 ? k * 2 + 1 : 0xC0 + (k - 4) * 4 + 2); k_outb(k < 4 ? 0x0A : 0xD4, (u8)(4 | k & 3));
    k_outb(k < 4 ? 0x0C : 0xD8, 0); r = k_inb(z); r |= (u32)k_inb(z) << 8; r = (r + 1) & 0xFFFF; return k < 4 ? r : r * 2;
}
static void __cdecl d_warte(u32 us) { u32 n = us / 1000 * jems + us % 1000 * jems / 1000 + 1; while (n--) k_inb(0x61); }
static void eichen(void)                          /* 10 ms am Lautsprecherzaehler (Kanal 2), der Systemtakt bleibt unberuehrt */
{
    u8 a = k_inb(0x61); u32 n = 0;
    k_outb(0x61, (u8)((a & 0xFC) | 0)); k_outb(0x43, 0xB0); k_outb(0x42, 11932 & 255); k_outb(0x42, 11932 >> 8); k_outb(0x61, (u8)((a & 0xFC) | 1));
    while (!(k_inb(0x61) & 0x20) && n < 10000000UL) n++;
    k_outb(0x61, a); jems = n / 10 + n / 40 + 1;
}
static int __cdecl d_warteauf(volatile u32 *z, u32 ms)
{
    u32 t = D(0x46C), n = ms / 55 + 2;
    while (!*z) { if (D(0x46C) - t >= n) return 0; v86_wait(); }
    return 1;
}
static u32 __cdecl d_pcilies(u32 ort, u32 reg) { k_outl(0xCF8, 0x80000000UL | ort << 8 | reg & 0xFC); return k_inl(0xCFC); }
static void __cdecl d_pcischr(u32 ort, u32 reg, u32 v) { k_outl(0xCF8, 0x80000000UL | ort << 8 | reg & 0xFC); k_outl(0xCFC, v); }
static int pcida(void) { u32 a = k_inl(0xCF8), r; k_outl(0xCF8, 0x80000000UL); r = k_inl(0xCF8); k_outl(0xCF8, a); return r == 0x80000000UL; }   /* nur Verfahren 1 */
static int __cdecl d_pcisuche(u32 hst, u32 ger, u32 nr_, KPCI *g)
{
    u32 o, v, k, i, max = 0x100; if (!pcida()) return 1;
    for (o = 0; o < max; o++) {
        if (o & 7 && !(d_pcilies(o & ~7UL, 12) >> 16 & 0x80)) continue;
        v = d_pcilies(o, 0); if ((v & 0xFFFF) == 0xFFFF || !v) continue; k = d_pcilies(o, 8) >> 8;
        if (k >> 8 == 0x0604) { i = (d_pcilies(o, 0x18) >> 16 & 0xFF) + 1; if (i << 8 > max) max = i << 8; }   /* Bruecke: Busse dahinter auch */
        if (hst == 0xFFFF ? k >> 8 != ger : v != (hst | ger << 16)) continue;
        if (nr_--) continue;
        g->ort = o; g->hst = (u16)v; g->ger = (u16)(v >> 16); g->klasse = k; g->irq = d_pcilies(o, 0x3C) & 0xFF; for (i = 0; i < 6; i++) g->bar[i] = d_pcilies(o, 0x10 + i * 4);
        return 0;
    }
    return 1;
}

/* ---- Platten: der Treiber ersetzt das BIOS erst, wenn beide nachweislich dieselbe Platte lesen ---- */
static int __cdecl d_platte(const KPLATTE *p)
{
    static u8 a[512], b[512]; int i, k, n = *(u8 *)0x475, wahl = -1; u32 s, h, probe[3];
    if (p->groesse < sizeof(KPLATTE)) return -1; if (n > 4) n = 4;
    for (i = 0; i < n; i++) {
        if (plda[i] || bios_geo(0x80 + i, &s, &h)) continue;
        probe[0] = 0; probe[1] = s; probe[2] = s * h;
        for (k = 0; k < 3; k++) { if (bios_rw(0x80 + i, probe[k], 1, a, 0) || p->lesen(p->g, probe[k], 1, b) || kcmp(a, b, 512)) break; }
        if (k < 3) continue;
        if (wahl >= 0) { kprintf("K32: %s: nicht eindeutig, BIOS bleibt zustaendig\n", p->name); return -1; }
        wahl = i; plspt[i] = s; plkoe[i] = h;
    }
    if (wahl < 0) { kprintf("K32: %s: keine passende BIOS-Platte\n", p->name); return -1; }
    pl[wahl] = *p; plda[wahl] = 1; kprintf("K32: Platte %x laeuft ueber %s, %u MB\n", 0x80 + wahl, p->name, p->sektoren >> 11); return 0x80 + wahl;
}
int kdrv_platte(int bios) { return bios >= 0x80 && bios < 0x84 && plda[bios - 0x80]; }
int kdrv_rw(int bios, u32 lba, u32 n, void *b, int wr)
{
    KPLATTE *p = &pl[bios - 0x80]; int e, v;
    if (lba + n > p->sektoren || lba + n < lba) return 4;
    for (v = 0; v < 3; v++) if (!(e = wr ? p->schreiben(p->g, lba, n, b) : p->lesen(p->g, lba, n, b))) return 0;
    return e;
}
int kdrv_13(FRAME *f)                             /* INT 13h auf eine Platte mit Treiber: 1 = erledigt */
{
    int d = DL(f), i = d - 0x80; u32 n, lba, z; u8 *p; int e = 0;
    if (!kdrv_platte(d)) return 0;
    switch (AH(f)) {
    case 0x00: case 0x0C: case 0x0D: case 0x10: case 0x11: case 0x14: case 0x47: break;
    case 0x01: e = plfehl; AL(f) = plfehl; break;
    case 0x02: case 0x03: case 0x04:
        n = AL(f); z = CH(f) | (CL(f) & 0xC0UL) << 2; if (!n || n > 128 || !(CL(f) & 63) || (CL(f) & 63) > plspt[i] || DH(f) >= plkoe[i]) { e = 1; break; }
        lba = (z * plkoe[i] + DH(f)) * plspt[i] + (CL(f) & 63) - 1; if (AH(f) != 4) e = kdrv_rw(d, lba, n, LIN(f->es, BX(f)), AH(f) == 3); if (e) AL(f) = 0; break;
    case 0x08: z = pl[i].sektoren / plspt[i] / plkoe[i]; if (z > 1024) z = 1024; z--; CH(f) = (u8)z; CL(f) = (u8)(plspt[i] | z >> 2 & 0xC0); DH(f) = (u8)(plkoe[i] - 1); DL(f) = *(u8 *)0x475; AL(f) = 0; break;
    case 0x15: n = pl[i].sektoren; CX(f) = (u16)(n >> 16); DX(f) = (u16)n; AH(f) = 3; setcf(f, 0); return 1;
    case 0x41: if (BX(f) != 0x55AA) { e = 1; break; } BX(f) = 0xAA55; CX(f) = 1; AH(f) = 0x21; setcf(f, 0); return 1;
    case 0x42: case 0x43: case 0x44:
        p = LIN(f->ds, SI(f)); if (p[0] < 16 || D(p + 12)) { e = 1; break; } n = W(p + 2); if (n > 127) { e = 1; break; }
        if (AH(f) != 0x44) e = kdrv_rw(d, D(p + 8), n, LIN(W(p + 6), W(p + 4)), AH(f) == 0x43); if (e) W(p + 2) = 0; break;
    case 0x48: p = LIN(f->ds, SI(f)); if (W(p) < 26) { e = 1; break; } W(p) = 26; W(p + 2) = 2; D(p + 4) = pl[i].sektoren / plspt[i] / plkoe[i]; D(p + 8) = plkoe[i]; D(p + 12) = plspt[i]; D(p + 16) = pl[i].sektoren; D(p + 20) = 0; W(p + 24) = 512; break;
    default: e = 1;
    }
    if (AH(f) != 1) plfehl = (u8)e; AH(f) = (u8)e; setcf(f, e != 0); return 1;
}

/* ---- Netz ---- */
static int __cdecl d_netz(const KNETZ *n)
{
    int i = nnz; if (n->groesse < sizeof(KNETZ) || nnz >= 2 || !(nr[i].d = d_hol(NRING * 1536UL))) return -1;
    nz[i] = *n; nnz++; kprintf("K32: Netz %d: %s, %x:%x:%x:%x:%x:%x\n", i, n->name, n->mac[0], n->mac[1], n->mac[2], n->mac[3], n->mac[4], n->mac[5]); return i;
}
static void __cdecl d_empfang(int i, const void *r, u32 n)
{
    u32 e; if (i < 0 || i >= nnz || n > 1518) return; e = nr[i].ein;
    if (e - nr[i].aus >= NRING) { nr[i].verworfen++; return; }
    kcpy(nr[i].d + (e % NRING) * 1536, r, n); nr[i].len[e % NRING] = (u16)n; nr[i].ein = e + 1;
}

/* ---- Lader ---- */
int kdrv_lade(const char *zeile)                  /* "PFAD PARAMETER"; 0 oder DOS-Fehler */
{
    static char z[128]; static SFT s; u32 i, n, g, bild, mem, nrel, p; u8 *b; const char *q; int e;
    for (i = 0; zeile[i] && zeile[i] != ' ' && zeile[i] != 9 && i < 100; i++) kopie[i] = zeile[i]; kopie[i] = 0; while (zeile[i] == ' ') i++; q = zeile + i;
    if ((e = fat_pfad(kopie, z)) != 0) return e;
    kset(&s, 0, sizeof s); if (z[0] - 'A' >= ndrv) return 15; if ((e = fat_open(z, &s)) != 0) return e; n = s.size;
    if (n < 92 || n > 0x100000UL) { drv[s.drv].offen--; return 11; }
    if (!(b = d_hol(n + 65536UL))) { drv[s.drv].offen--; return 8; }   /* 64 KB BSS genuegen; mehr mit hol() */
    e = fat_read(&s, b, n, &g); drv[s.drv].offen--;
    bild = D(b + 80); mem = D(b + 76); nrel = bild + 4 <= n ? D(b + bild) : 0;
    if (e || g != n || kcmp(b + 64, "RDK1", 4) || D(b + 84) >> 8 != KD_FASSUNG >> 8 || bild + 4 + nrel * 4 > n || mem > n + 65536UL || ntr >= MAXT) { d_frei(b); return e ? e : 11; }
    for (i = 0; i < nrel; i++) { p = D(b + bild + 4 + i * 4); if (p + 4 > bild) { d_frei(b); return 11; } D(b + p) += (u32)b; }
    kset(b + bild, 0, n + 65536UL - bild);
    for (p = i = 0; z[i]; i++) if (z[i] == '\\') p = i + 1; for (i = 0; i < 12 && z[p + i]; i++) tr[ntr].name[i] = z[p + i]; tr[ntr].name[i] = 0;
    kprintf("K32: Treiber %s %s\n", tr[ntr].name, q);
    if ((e = ((int (__cdecl *)(const KDIENST *, const char *))D(b + 68))(&kd, q)) != 0) { kprintf("K32: %s meldet Fehler %d\n", tr[ntr].name, e);
#define IMB(a) ((u32)(a) - (u32)b < n + 65536UL)   /* zeigt in den Treiber: abmelden, bevor sein Speicher frei wird */
        for (i = 0; i < 16; i++) if (ih[i].f && IMB(ih[i].f)) d_irqaus(i + 1);
        for (i = 0; i < 4; i++) if (plda[i] && IMB(pl[i].lesen)) plda[i] = 0;
        while (nnz && IMB(nz[nnz - 1].senden)) d_frei(nr[--nnz].d);
        d_frei(b); return 31; }
    tr[ntr].da = 1; tr[ntr].groesse = n; ntr++; return 0;
}

/* ---- Kern-API fuer RD2 und seine Module: INT 2Fh AH=D7h, CF und AX wie DOS ---- */
void kdrv_api(FRAME *f)
{
    u8 *p = LIN(f->es, DI(f)); u32 i, n; int e = 0;
    switch (AL(f)) {
    case 0x00: AX(f) = 0x5244; BX(f) = 0x0100; CX(f) = 0x000F; DX(f) = (u16)ntr; setcf(f, 0); return;   /* "RD", Fassung, Bits: DPMI, Treiber, Platten, Netz */
    case 0x01: D(p) = (0x100000UL >> 10) + ki.ext; D(p + 4) = kb_frei(); D(p + 8) = pg_frei * 4; D(p + 12) = ki.conv; D(p + 16) = kd.cpu; D(p + 20) = D(0x46C); W(p + 24) = (u16)ntr; W(p + 26) = (u16)nnz; W(p + 28) = (u16)(plda[0] | plda[1] << 1 | plda[2] << 2 | plda[3] << 3); W(p + 30) = 0; break;   /* 32 Bytes, Groessen in KB */
    case 0x02: if (BX(f) >= ntr) { e = 18; break; } kset(p, 0, 20); kcpy(p, tr[BX(f)].name, 13); D(p + 16) = tr[BX(f)].groesse; break;
    case 0x03: e = kdrv_lade((char *)LIN(f->ds, SI(f))); break;
    case 0x04: kputs((char *)LIN(f->ds, SI(f))); break;
    case 0x05: AX(f) = (u16)kprot(BX(f), p, CX(f)); setcf(f, 0); return;     /* Kernprotokoll ab BX */
    case 0x10: if (BX(f) >= nnz) { e = 18; break; } kcpy(p, nz[BX(f)].mac, 6); break;
    case 0x11: if (BX(f) >= nnz || CX(f) > 1514) { e = 18; break; } e = nz[BX(f)].senden(nz[BX(f)].g, LIN(f->ds, SI(f)), CX(f)) ? 31 : 0; break;
    case 0x12: if (BX(f) >= nnz) { e = 18; break; } i = BX(f); if (nr[i].ein == nr[i].aus) { AX(f) = 0; setcf(f, 0); return; }
        n = nr[i].len[nr[i].aus % NRING]; if (n <= CX(f)) kcpy(p, nr[i].d + (nr[i].aus % NRING) * 1536, n); else n = 0; nr[i].aus++; AX(f) = (u16)n; setcf(f, 0); return;
    default: e = 1;
    }
    AX(f) = (u16)e; setcf(f, e != 0);
}
void kdrv_init(void)
{
    eichen(); kcpy(kd.sig, "RDKD", 4); kd.fassung = KD_FASSUNG; kd.groesse = sizeof kd; kd.cpu = k_cpu(); kd.melde = kprintf; kd.hol = d_hol; kd.frei = d_frei;
    kd.puffer = d_puffer; kd.abbild = d_abbild; kd.irqan = d_irqan; kd.irqaus = d_irqaus; kd.dmaan = d_dmaan; kd.dmaaus = d_dmaaus; kd.warte = d_warte; kd.warteauf = d_warteauf;
    kd.pcisuche = d_pcisuche; kd.pcilies = d_pcilies; kd.pcischr = d_pcischr; kd.platte = d_platte; kd.netz = d_netz; kd.empfang = d_empfang;
}
