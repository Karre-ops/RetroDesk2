/* KDRV.C - 32-Bit-Treiber des RD2-Kerns: Dienste (sdk/RD2K32.H), Platten und Netz, Kern-API INT 2Fh AH=D7h (docs/KERN32.md) */
#include "K.H"
#include "RD2K32.H"
#define NRING 32
static struct { KIRQ f; void *g; u8 irq, flags; } ih[16]; static u32 irqda, leer[16], vek0[16]; static u8 frueher[2];
static PL pl[MAXP]; static u8 plfehl;
static int pllauf; static u32 plus; static u8 tastzu;   /* > 0: ein Plattentreiber ist mitten in einem Befehl; plus: us, die er schon wartet; tastzu: IRQ 1 solange gesperrt */
static struct { KENDE f; void *g; } en[8]; static struct { KTAKT f; void *g; u32 ms, t; } zg[8];
static KNETZ nz[2]; static int nnz; static int __cdecl niemand(void *g, const void *r, u32 n); static struct { u8 *d; u16 len[NRING]; volatile u32 ein, aus; u32 verworfen; } nr[2];
static struct { u8 da, lw, nass; volatile u8 meld; u32 sekt, fak; KWECHSEL w; } wl[MAXW];   /* BIOS-Nummern ab E0h; meld: medium() gerufen, nass: seit leeren() geschrieben */
static struct { u8 ah; void (__cdecl *f)(KREGS *); } d2f[4]; int imirq;
static u8 dmada, dmavoll, dmatc; static u16 dmawer[8];   /* wer den Kanal gestellt hat */
static u32 jems = 1000; KDIENST kd; extern u32 hret;

/* ---- Dienste ---- */
#define VERB(was, von) { if (k_pruef) pruef_kontext(was, von); }   /* Pruefmodus: Dienst, der im Interrupt nichts zu suchen hat; von: Ruecksprungadresse */
#define RUECK(erster) (((u32 *)&(erster))[-1])
void *kdrv_hol(u32 n, u16 w_)                     /* w_: wem es gehoert, 0 = Kern */
{
    u32 k = (n + 4095) >> 12, w = k, p; if (!n) return 0;
    p = kb_alloc(&k, KB_VON(w_)); if (!p) return 0; if (k < w) { kb_free1(p); return 0; }
    kset(P2V(p), 0, w << 12); return P2V(p);
}
static void *__cdecl d_hol(u32 n) { VERB("hol", hret); if (SOLL("hol")) return 0; return kdrv_hol(n, tr_rufer()); }
static void __cdecl d_frei(void *p) { if (p && !zeit_frei(p)) kb_free1(V2P(p) & ~4095UL); }
static void *__cdecl d_puffer(u32 n, u32 *bus, u32 flags)
{
    void *v, *f[16]; int k = 0; u32 a = 0, isa = flags & KP_ISA; u16 w = tr_rufer(); VERB("puffer", hret); if (SOLL("puffer")) return 0; if (isa && n > 0x10000UL) return 0;
    for (;;) {
        if (!(v = kdrv_hol(n, w))) break; a = V2P(v); if (!isa || a + n <= 0x1000000UL && a >> 16 == (a + n - 1) >> 16) break;
        d_frei(v); v = 0; if (a + n > 0x1000000UL || k == 16 || !(f[k] = kdrv_hol(0x10000UL - (a & 0xFFFF), w))) break; k++;   /* ueber einer 64-KB-Grenze: die Luecke bis dorthin fuellen, der naechste beginnt darauf */
    }
    while (k) d_frei(f[--k]); if (v) *bus = a; return v;
}
static void *__cdecl d_abbild(u32 phys, u32 n) { VERB("abbild", hret); if (SOLL("abbild")) return 0; return (void *)dpmi_abbild(phys, n); }
/* Besitzliste (BESITZ.C): der Rufer ist der Treiber, in den die Ruecksprungadresse oder der Behandler zeigt */
#define wer(a) tr_wer(a)
static int __cdecl d_nimm(u32 art, u32 ab, u32 n, u32 flags) { u16 w = wer(hret); if (SOLL("nimm")) return 1; return w ? bes_nimm(art, ab, n, flags & KN_TEILEN, w, tr_name(w), 0) : 2; }
static void __cdecl d_gib(u32 art, u32 ab) { u16 w = wer(hret); if (w) bes_gib(art, ab, w); }
static void maske(u32 irq, int zu) { u16 p = irq < 8 ? 0x21 : 0xA1; u8 b = (u8)(1 << (irq & 7)), m = k_inb(p); k_outb(p, (u8)(zu ? m | b : m & ~b)); if (!zu && irq > 7) k_outb(0x21, (u8)(k_inb(0x21) & ~4)); }
#define VEKTOR(i) D(irqvek(i) * 4UL)   /* Behandler im unteren Speicher */
static int __cdecl d_irqan(u32 irq, KIRQ f, void *g, u32 flags)
{
    int i, k = -1; u8 b; u16 w = wer((u32)f); VERB("irqan", hret); if (SOLL("irqan")) return 0;
    if (irq == 2) irq = 9; if (irq > 15 || irq < 3 || irq == 8 || irq == 13) return 0;
    for (i = 0; i < 16; i++) if (ih[i].f) { if (ih[i].irq == irq && !(ih[i].flags & flags & KI_TEILEN)) return 0; } else if (k < 0) k = i;
    if (k < 0 || w && bes_nimm(KN_IRQ, irq, 1, flags & KI_TEILEN, w, tr_name(w), 0)) return 0;
    b = (u8)(1 << (irq & 7)); if (!(irqda >> irq & 1)) { vek0[irq] = VEKTOR(irq); if (k_inb(irq < 8 ? 0x21 : 0xA1) & b) frueher[irq >> 3] &= ~b; else frueher[irq >> 3] |= b; }
    ih[k].irq = (u8)irq; ih[k].flags = (u8)flags; ih[k].g = g; ih[k].f = f; irqda |= 1UL << irq; leer[irq] = 0; maske(irq, 0); return k + 1;
}
static void __cdecl d_irqaus(int n)
{
    u32 irq; int i; if (n < 1 || n > 16 || !ih[n - 1].f) return;
    irq = ih[n - 1].irq; { u16 w = wer((u32)ih[n - 1].f); if (w) bes_gib(KN_IRQ, irq, w); } ih[n - 1].f = 0; for (i = 0; i < 16; i++) if (ih[i].f && ih[i].irq == irq) return;
    irqda &= ~(1UL << irq); if (!(frueher[irq >> 3] >> (irq & 7) & 1) && VEKTOR(irq) == vek0[irq]) maske(irq, 1);
}
static void zeitgeber(void)                       /* mit jedem IRQ 0, nach der Uhr des BIOS; haelt ein Programm sie an, nach der Zahl der Interrupts */
{
    static u32 alt, still; u32 a = D(0x46C), n = 1; int i;
    if (a == alt) { if (++still < 1024) return; n = 18; } else if (a > alt && a - alt < 1000) n = a - alt;
    alt = a; still = 0; if (k_halt) return; tr_takt();
    for (i = 0; i < 8; i++) if (zg[i].f && (zg[i].t += n * 55) >= zg[i].ms) { zg[i].t = 0; imirq++; if (k_pruef) { u32 us = k_us(), f = (u32)zg[i].f; zg[i].f(zg[i].g); pruef_dauer("takt", f, k_us() - us, 500); } else zg[i].f(zg[i].g); imirq--; }
}
int kdrv_irq(int irq)                             /* aus trap(): 1 = erledigt, EOI gegeben */
{
    int i, da = 0;
    if (!irq) zeitgeber(); if (!(irqda >> irq & 1)) return 0;
    if ((irq & 7) == 7) { u16 p = irq < 8 ? 0x20 : 0xA0; u8 r; k_outb(p, 0x0B); r = k_inb(p); k_outb(p, 0x0A); if (!(r & 0x80)) { if (irq == 15) k_outb(0x20, 0x20); return 1; } }   /* Stoerimpuls */
    for (i = 0; i < 16; i++) if (ih[i].f && ih[i].irq == irq) { u32 us = k_pruef ? k_us() : 0, f = (u32)ih[i].f; imirq++; if (ih[i].f(ih[i].g)) da = 1; if (k_pruef) pruef_dauer("Interrupt", f, k_us() - us, 500); imirq--; }
    if (!da) { if (frueher[irq >> 3] >> (irq & 7) & 1 || VEKTOR(irq) != vek0[irq]) return 0;   /* gehoert auch dem unteren Speicher, oder dort hat sich inzwischen jemand eingehaengt */
        if (++leer[irq] >= 1000) { maske(irq, 1); kprintf("K32: IRQ %u abgeschaltet, niemand quittiert\n", irq); } } else leer[irq] = 0;
    if (irq > 7) k_outb(0xA0, 0x20); k_outb(0x20, 0x20); return 1;
}
static const u8 seite[8] = { 0x87, 0x83, 0x81, 0x82, 0, 0x8B, 0x89, 0x8A };
static void dmastand(int hoch) { u8 s = k_inb(hoch ? 0xD0 : 0x08) & 15; dmatc |= hoch ? s << 4 : s; }   /* Lesen loescht die Fertig-Bits aller vier Kanaele: merken */
static int __cdecl d_dmaan(u32 k, u32 bus, u32 n, u32 modus)
{
    u16 b, z, t = wer(hret); u32 a = bus, w = n; if (SOLL("dmaan")) return 1;
    if (!k || k == 4 || k > 7 || !n || bus + n > 0x1000000UL) return 1;
    if (k < 4) { if (bus >> 16 != (bus + n - 1) >> 16) return 1; b = (u16)(k * 2); z = (u16)(b + 1); }
    else { if (bus & 1 || n & 1 || bus >> 17 != (bus + n - 1) >> 17) return 1; a = bus >> 1; w = n >> 1; b = (u16)(0xC0 + (k - 4) * 4); z = (u16)(b + 2); }
    if (t && bes_nimm(KN_DMA, k, 1, KN_STILL, t, tr_name(t), 0)) return 1;
    k_outb(k < 4 ? 0x0A : 0xD4, (u8)(4 | k & 3)); k_outb(k < 4 ? 0x0B : 0xD6, (u8)(modus | k & 3)); k_outb(k < 4 ? 0x0C : 0xD8, 0);
    k_outb(b, (u8)a); k_outb(b, (u8)(a >> 8)); k_outb(seite[k], (u8)(bus >> 16)); w--; k_outb(z, (u8)w); k_outb(z, (u8)(w >> 8));
    dmavoll &= ~(1 << k); if (w == 0xFFFF) { dmastand(k > 3); dmatc &= ~(1 << k); dmavoll |= 1 << k; }   /* der Zaehler steht vor und nach einer ganzen Seite auf demselben Wert */
    k_outb(k < 4 ? 0x0A : 0xD4, (u8)(k & 3)); dmada |= 1 << k; dmawer[k] = t; return 0;
}
static u32 __cdecl d_dmaaus(u32 k)
{
    u32 r; u16 z = (u16)(k < 4 ? k * 2 + 1 : 0xC0 + (k - 4) * 4 + 2); k_outb(k < 4 ? 0x0A : 0xD4, (u8)(4 | k & 3));
    k_outb(k < 4 ? 0x0C : 0xD8, 0); r = k_inb(z); r |= (u32)k_inb(z) << 8; r = (r + 1) & 0xFFFF; if (!r && dmavoll >> k & 1) { dmastand(k > 3); if (!(dmatc >> k & 1)) r = 0x10000UL; } dmada &= ~(1 << k); bes_gib(KN_DMA, k, 0); return k < 4 ? r : r * 2;
}
u32 kdrv_stand(void) { u32 k; for (k = 1; k < 8; k++) if (k != 2 && k != 4 && !(dmada >> k & 1)) k_outb(k < 4 ? 0x0A : 0xD4, (u8)(4 | k & 3)); return irqda; }   /* DMA eines abgestuerzten Programms anhalten; 2 gehoert der Diskette */
static void __cdecl d_warte(u32 us) { u32 n = us / 1000 * jems + us % 1000 * jems / 1000 + 1; while (n--) k_inb(0x61); }
static void eichen(void)                          /* 10 ms am Lautsprecherzaehler (Kanal 2), der Systemtakt bleibt unberuehrt */
{
    u8 a = k_inb(0x61); u32 n = 0, w[2], v[2], best = 0; int i, tsc = k_cpu() > 4 && k_merkm() & 16;
    for (jems = i = 0; i < 3; i++) {              /* der groesste von drei Laeufen: eine Unterbrechung (SMI, Gast unter Last) macht den Wert nur kleiner und jede Frist danach zu kurz */
        k_outb(0x61, (u8)((a & 0xFC) | 0)); k_outb(0x43, 0xB0); k_outb(0x42, 11932 & 255); k_outb(0x42, 11932 >> 8); k_outb(0x61, (u8)((a & 0xFC) | 1));
        for (n = 0; !(k_inb(0x61) & 0x20) && n < 10000000UL; n++) ; n = n / 10 + n / 40 + 1; if (n > jems) jems = n;
    }
    for (i = 0; tsc && i < 3; i++) {              /* die Uhr nach dem TSC: der kuerzeste von drei Laeufen, laenger macht ihn nur eine Unterbrechung durch das BIOS (SMI) */
        k_outb(0x61, (u8)(a & 0xFC)); k_outb(0x43, 0xB0); k_outb(0x42, 11932 & 255); k_outb(0x42, 11932 >> 8); k_tsc(w); k_outb(0x61, (u8)((a & 0xFC) | 1));
        for (n = 0; !(k_inb(0x61) & 0x20) && n < 10000000UL; n++) ; k_tsc(v); v[0] -= w[0]; if (n < 10000000UL && (!best || v[0] < best)) best = v[0];
    }
    k_outb(0x61, a); zeit_eichen(best);
}
/* InDOS sagt den Behandlern im unteren Speicher, dass DOS beschaeftigt ist. Endet dabei ein Programm, geht es hier weiter, das Ende
 * folgt nach dem Aufruf (dos_spaeter): sonst bliebe der Treiber mitten in der Arbeit stehen */
static void luftan(EBENE *e, const EBENE **alt) { ++*(u8 *)INDOS; dm.inluft++; k_ebene(e); *alt = dm.luft_; dm.luft_ = e; }
static void luftaus(const EBENE *alt) { dm.luft_ = alt; dm.inluft--; --*(u8 *)INDOS; }
const EBENE *kdrv_wartet(const EBENE *e) { const EBENE *x = dm.luft_; if (dm.fest_ && (!x || dm.fest_->esp0 < x->esp0)) x = dm.fest_; return x && (!e || e->esp0 >= x->esp0) ? x : 0; }
/* Strg+Alt+Entf startet aus dem Tastaturbehandler neu. Schreibt gerade eine Platte, wartet die Taste im Interruptbaustein, sonst fehlte der Rest;
 * nach 10 s darf sie durch, die Platte ist dann wohl hin */
static void taste(u32 us)
{
    if (!pllauf) return; plus += us;
    if (plus < 10000000UL) { if (!tastzu && !(k_inb(0x21) & 2)) { tastzu = 1; k_outb(0x21, (u8)(k_inb(0x21) | 2)); } }
    else if (tastzu) { tastzu = 0; k_outb(0x21, (u8)(k_inb(0x21) & ~2)); }
}
/* Dasselbe, wenn der Kern Gesammeltes ueber das BIOS schreibt (FAT.C, 31.12.2026): das BIOS startete sonst mitten in seinem eigenen INT 13h neu, und der Abschluss
 * liesse die Platte aus. Eine schon angenommene Taste wartet mit. Nach 182 Takten (10 s, bei schnellerem Takt eher) darf sie durch */
static u8 tastfat, tastoff; static u32 tastab;
void kdrv_tastfat(int an)
{
    if (an) {
        if (tastfat || tastzu || k_inb(0x21) & 2) return; tastfat = 1; tastab = irq0; k_outb(0x21, (u8)(k_inb(0x21) | 2));
        if (dm.offen & 2) { dm.offen &= ~2UL; tastoff = 1; k_outb(0x20, 0x61); }
    } else if (tastfat) { tastfat = 0; if (tastoff) { tastoff = 0; dm.offen |= 2; } k_outb(0x21, (u8)(k_inb(0x21) & ~2)); }
}
void kdrv_tasttakt(void) { if (tastfat && irq0 - tastab > 182) kdrv_tastfat(0); }
static void plan(int an) { pllauf += an ? 1 : -1; if (!pllauf && tastzu) { tastzu = 0; k_outb(0x21, (u8)(k_inb(0x21) & ~2)); } plus = 0; }
static int __cdecl d_warteauf(volatile u32 *z, u32 ms)   /* nach dem Zeitgeber, notfalls nach d_warte: ein Programm kann INT 8 verbogen haben. Um Mitternacht springt der Zaehler auf 0 */
{
    u32 t = D(0x46C), a, n = ms / 55 + 2, k = ms * 8 + 880, t0 = k_ms(), mehr = 7; EBENE e; const EBENE *alt; if (ms > 500000000UL) k = n = 0xFFFFFFFFUL; VERB("warteauf", RUECK(z));
    if (imirq) { while (!*z && ms--) d_warte(1000); return *z != 0; }
    if (faden_ich()) { t = k_ms(); while (!*z && (ms == KW_IMMER || k_ms() - t < ms)) faden_ab(); return *z != 0; }
    luftan(&e, &alt); while (!*z && n) { if (!k--) { if (!mehr-- || k_ms() - t0 >= ms) break; k = ms * 8 + 880; } taste(250); d_warte(250); v86_luft(); if ((a = D(0x46C)) != t) { a = a > t ? a - t : a + (t < 0x1800B0UL ? 0x1800B0UL - t : 1); t = D(0x46C); if (a > 1000) a = 1; n = a < n ? n - a : 0; } }
    luftaus(alt); return *z != 0;
}
int kdrv_warteauf(volatile u32 *z, u32 ms) { return d_warteauf(z, ms); }
static void __cdecl d_luft(u32 us)                /* in kleinen Stuecken warten */
{
    u32 k; EBENE e; const EBENE *alt; if (imirq) { VERB("luft", RUECK(us)); d_warte(us); return; }
    if (faden_ich()) { if (us >= 100000UL) { KWARTE w; w.n = 0; faden_harre(&w, us / 1000 + 1); } else for (k = k_us(); k_us() - k < us; ) faden_ab(); return; }
    /* Treiber zaehlen ihre Fristen in luft(): die Zeit muss nach der Uhr um sein, nicht nur nach der Eichung. Steht die Uhr, ist nach dem Achtfachen Schluss */
    { u32 t0 = k_us(), soll = us, mehr = us / 25 + 8; luftan(&e, &alt); do { k = us > 200 ? 200 : us; if (!k) k = soll < 200 ? 20 : 200; taste(k); d_warte(k); us -= us > k ? k : us; v86_luft(); } while (us || k_us() - t0 < soll && mehr--); luftaus(alt); }
}
/* Adresse und Daten sind zwei Zugriffe: unteilbar, weil Faeden mit offenen Interrupts laufen, und danach steht wieder die alte Adresse da, falls ein Programm gerade zwischen seinen beiden Zugriffen unterbrochen ist */
u32 k_pcisperre(void); void k_pciwieder(u32 f);
#pragma aux k_pcisperre = "pushfd" "cli" "pop eax" value [eax];
#pragma aux k_pciwieder = "push eax" "popfd" parm [eax];
static u32 __cdecl d_pcilies(u32 ort, u32 reg) { u32 f = k_pcisperre(), a = k_inl(0xCF8), v; k_outl(0xCF8, 0x80000000UL | ort << 8 | reg & 0xFC); v = k_inl(0xCFC); k_outl(0xCF8, a); k_pciwieder(f); return v; }
void kdrv_pcischr(u32 ort, u32 reg, u32 v) { u32 f = k_pcisperre(), a = k_inl(0xCF8); k_outl(0xCF8, 0x80000000UL | ort << 8 | reg & 0xFC); k_outl(0xCFC, v); k_outl(0xCF8, a); k_pciwieder(f); }
u32 kdrv_pcilies(u32 ort, u32 reg) { return d_pcilies(ort, reg); }
static void __cdecl d_pcischr(u32 ort, u32 reg, u32 v) { if ((reg & 0xFC) == 4 && v & 4) tr_busmaster(ort); kdrv_pcischr(ort, reg, v); }   /* wer den Busmaster braucht, dem nimmt ihn der Kern beim Entladen und vor dem Neustart weg */
static int pcida(void) { u32 a = k_inl(0xCF8), r; k_outl(0xCF8, 0x80000000UL); r = k_inl(0xCF8); k_outl(0xCF8, a); return r == 0x80000000UL; }   /* nur Verfahren 1 */
void kdrv_stumm(void)                             /* vor einem Neustart ohne die Treiber: kein Geraet greift mehr von sich aus auf den Speicher zu. Bruecken bleiben */
{
    u32 b, o, k; if (!pcida()) return;
    for (b = 0; b < 8; b++) for (o = b << 8; o < (b + 1) << 8; o++) { if (o & 7 && !(d_pcilies(o & ~7UL, 12) >> 16 & 0x80)) continue;
        k = d_pcilies(o, 0); if ((k & 0xFFFF) == 0xFFFF || !k || d_pcilies(o, 8) >> 24 == 6) continue; k = d_pcilies(o, 4); if (k & 4) kdrv_pcischr(o, 4, k & 0xFFFB); }
}
static int __cdecl d_pcisuche(u32 hst, u32 ger, u32 nr_, KPCI *g)
{
    u32 o, v, k, i, max = 0x100; if (!pcida()) return 1;
    for (o = 0; o < max; o++) {
        if (o & 7 && !(d_pcilies(o & ~7UL, 12) >> 16 & 0x80)) continue;
        v = d_pcilies(o, 0); if ((v & 0xFFFF) == 0xFFFF || !v) continue; k = d_pcilies(o, 8) >> 8;
        if (k >> 8 == 0x0604) { i = (d_pcilies(o, 0x18) >> 16 & 0xFF) + 1; if (i << 8 > max) max = i << 8; }   /* Bruecke: Busse dahinter auch */
        if (hst == 0xFFFF ? ger != 0xFFFFFFFFUL && k >> 8 != ger : v != (hst | ger << 16)) continue;
        if (nr_--) continue;
        g->ort = o; g->hst = (u16)v; g->ger = (u16)(v >> 16); g->klasse = k; g->irq = d_pcilies(o, 0x3C) & 0xFF; for (i = 0; i < 6; i++) g->bar[i] = d_pcilies(o, 0x10 + i * 4);
        return 0;
    }
    return 1;
}

int kdrv_pcisuche(u32 hst, u32 ger, u32 nr, KPCI *g) { return d_pcisuche(hst, ger, nr, g); }   /* hst FFFFh, ger FFFFFFFFh: alle */

/* ---- Neustart, Ausschalten, Zeitgeber (ab 1.2) ---- */
static int __cdecl d_ende(KENDE f, void *g) { int i; if (SOLL("ende")) return 1; for (i = 0; i < 8 && en[i].f; i++) ; if (i == 8 || !f) return 1; en[i].g = g; en[i].f = f; return 0; }
void kdrv_enderuf(u32 ab, u32 n, u32 art)         /* imirq: luft() laesst jetzt niemanden mehr dazwischen */
{
    int i; u8 p = k_pruef; k_pruef = 0; imirq++; for (i = 8; i--; ) if (en[i].f && (u32)en[i].f - ab < n) en[i].f(en[i].g, art); imirq--; k_pruef = p;
}
static int __cdecl d_takt(KTAKT f, void *g, u32 ms)
{
    int i, k = -1; if (!f || ms && SOLL("takt")) return 1;
    for (i = 0; i < 8; i++) if (zg[i].f == f && zg[i].g == g) { k = i; break; } else if (!zg[i].f && k < 0) k = i;
    if (!ms) { if (i < 8) zg[i].f = 0; return i == 8; } if (k < 0) return 1;
    zg[k].f = 0; zg[k].g = g; zg[k].ms = ms; zg[k].t = 0; zg[k].f = f; return 0;
}

/* ---- Platten: der Treiber ersetzt das BIOS erst, wenn beide nachweislich dieselbe Platte lesen ---- */
static int nurkern(const char *was) { if (!imirq && !faden_ich()) return 0; kprintf("K32: %s ist im Interrupt, in der Nacharbeit und in einem Faden verboten\n", was); return 1; }
static u8 pla[512], plb[512]; u8 pruefpuf[4096];  /* pruefpuf: was nur auf Lesbarkeit geprueft wird, auch in GERPAR.C, niemand wertet es aus; hier acht Sektoren zum Vergleichen */
static int trlies(PL *p, u32 lba, u32 n, u8 *z) { int e; u8 i13 = dm.i13da; dm.i13da = 1; plan(1); e = auf_platte(p, KPB_LESEN, lba, n, z); plan(0); dm.i13da = i13; return e; }
static int leersek(const u8 *s) { u32 i; for (i = 1; i < 512 && s[i] == s[0]; i++) ; return i == 512; }
/* Ist die Platte des Treibers bestimmt nicht die BIOS-Platte b? Manche BIOS und Bootmanager zeigen dieselbe Platte versetzt. Doppelt eingehaengt gingen ihre Daten kaputt, deshalb: beide
 * Sektoren 0 haben Inhalt, sind verschieden, und keiner steht in den ersten 64 Sektoren der anderen. pla, plb: Sektor 0 ueber BIOS und Treiber */
static int andere(PL *p, int b)
{
    u32 s, i; if (bios_rw(b, 0, 1, pla, 0) || trlies(p, 0, 1, plb) || leersek(pla) || leersek(plb) || !kcmp(pla, plb, 512)) return 0;
    for (s = 0; s < 64; s += 8) {
        if (bios_rw(b, s, 8, pruefpuf, 0)) return 0; for (i = 0; i < 8; i++) if (!kcmp(pruefpuf + i * 512, plb, 512)) return 0;
        if (trlies(p, s, 8, pruefpuf)) return 0; for (i = 0; i < 8; i++) if (!kcmp(pruefpuf + i * 512, pla, 512)) return 0;
    }
    return 1;
}
static int gleich(PL *p)                          /* welche BIOS-Platte ist es? Nummer 0.. oder -1 */
{
    int i, k, n = *(u8 *)0x475, wahl = -1, sicher = 1; u32 s, h, probe[3]; const char *name = p->alt ? p->v1.name : p->p.name;
    if (n > MAXBP) sicher = 0, n = MAXBP;
    for (i = 0; i < n; i++) {
        if (pl[i].da) continue; if (bios_geo(0x80 + i, &s, &h)) { sicher = 0; continue; }
        probe[0] = 0; probe[1] = s; probe[2] = s * h;
        for (k = 0; k < 3; k++) if (bios_rw(0x80 + i, probe[k], 1, pla, 0) || trlies(p, probe[k], 1, plb) || kcmp(pla, plb, 512)) break;
        if (k < 3) continue;
        if (wahl >= 0) { kprintf("K32: %s: nicht eindeutig, BIOS bleibt zustaendig\n", name); return -1; }
        wahl = i; p->spt = s; p->koe = h;
    }
    if (wahl >= 0) { if (p->fak > 1) { kprintf("K32: %s: Bloecke zu %u Bytes, BIOS bleibt zustaendig\n", name, p->fak << 9); return -1; } }
    else {
        for (i = 0; i < n && sicher; i++) if (!pl[i].da && !andere(p, 0x80 + i)) sicher = 0;
        if (!sicher || trlies(p, 0, 1, plb)) { kprintf("K32: %s: keine passende BIOS-Platte\n", name); return -1; }
        if (!leersek(plb)) for (i = 0; i < MAXP; i++) if (pl[i].da && (trlies(&pl[i], 0, 1, pla) || !kcmp(pla, plb, 512))) {   /* Kopie: welche von beiden das BIOS meint, ist nicht zu erkennen. Nicht lesbar: im Zweifel auch weg */
            kprintf("K32: %s: Kopie von Platte %x oder diese nicht lesbar, bleibt weg\n", name, 0x80 + i); return -1; }
        for (i = n; i < MAXP && pl[i].da; i++) ; if (i == MAXP) { kprintf("K32: %s: zu viele Platten\n", name); return -1; }
        wahl = i; p->spt = 63; p->koe = 255; p->fremd = 1;
    }
    p->da = 1; pl[wahl] = *p; kprintf("K32: Platte %x laeuft ueber %s, %u MB%s\n", 0x80 + wahl, name, p->sekt >> 11, p->fremd ? ", ohne BIOS" : "");
    if (p->fremd) lw_platte(0x80 + wahl); return wahl;
}
static PL plneu;                                  /* wird gerade geprueft; nur in der DOS-Maschine, nie verschachtelt */
static int __cdecl d_platte(const KPLATTE *p)     /* nach 1.x */
{
    int e; if (tr_bitte(1, p, 0, &e)) return e; if (nurkern("platte()") || SOLL("platte") || p->groesse < sizeof(KPLATTE) - 4) return -1;
    kset(&plneu, 0, sizeof plneu); kcpy(&plneu.v1, p, p->groesse < sizeof(KPLATTE) ? p->groesse : sizeof(KPLATTE)); plneu.alt = 1; plneu.code = (u32)p->lesen; plneu.sekt = p->sektoren; plneu.fak = 1; e = gleich(&plneu); return e < 0 ? e : 0x80 + e;
}
int __cdecl kdrv_platte2(const KPLATTE2 *p)       /* Gebiet 5 */
{
    int e; u16 w; if (tr_bitte(4, p, 0, &e)) return e; if (nurkern("anmelden()") || SOLL("anmelden")) return -1; w = tr_wer((u32)(p->sofort ? (void *)p->sofort : (void *)p->absenden));
    kset(&plneu, 0, sizeof plneu); if (!w || auf_neu(&plneu, p, w)) { kprintf("K32: %s: Anmeldung der Platte abgelehnt\n", tr_name(w)); return -1; } plneu.sekt = p->sektoren * plneu.fak; if ((e = gleich(&plneu)) < 0) { auf_weg(&plneu); return -1; } return 0x80 + e;
}
int kdrv_platte(int bios) { return bios >= 0x80 && bios < 0x80 + MAXP && pl[bios - 0x80].da; }
int kdrv_fremd(int bios, u32 *spt, u32 *koe) { if (!kdrv_platte(bios) || !pl[bios - 0x80].fremd) return 0; *spt = pl[bios - 0x80].spt; *koe = pl[bios - 0x80].koe; return 1; }
u32 kdrv_fak(int bios) { u32 k = WL(bios) ? wl[bios - WBIOS].fak : kdrv_platte(bios) ? pl[bios - 0x80].fak : 1; return k ? k : 1; }
/* Der Treiber darf mit luft() warten. Wer dabei dazwischenkommt, findet das BIOS (i13da) und jede Platte mit Treiber belegt: sie haengen
 * vielleicht am selben Kabel. Nur panik() darf hinein, der Treiber bricht den angefangenen Befehl dann ab */
int kdrv_belegt(int bios) { return pllauf && !k_halt && kdrv_platte(bios); }
int kdrv_rw(int bios, u32 lba, u32 n, void *b, int wr)
{
    PL *p = &pl[bios - 0x80]; int e = 0, v; u8 a = dm.i13da; if (kdrv_belegt(bios)) return 0x80;
    if (lba + n > p->sekt || lba + n < lba) return 4; if (wr) { if (p->fak > 1) return 3; p->nass = 1; }
    plan(1); dm.i13da = 1;
    for (v = 0; v < 3; v++) { e = auf_platte(p, wr ? KPB_SCHREIBEN : KPB_LESEN, lba, n, (u8 *)b); if (!e || e == 0x80 && v) break; }   /* antwortet nicht: nur noch einmal */
    dm.i13da = a; plan(0); return e;
}
int kdrv_leeren(int bios)                         /* Schreibcache der Platte; Platten ohne Treiber oder ohne diesen Befehl: kein Fehler, aber auch keine Zusage */
{
    /* kein zweiter Versuch: nach einem Fehler wirft die Platte den Sektor weg und meldet beim naechsten Leeren Erfolg */
    PL *p; int e; u8 a = dm.i13da; if (kdrv_belegt(bios)) return 0x80; if (!kdrv_platte(bios)) return 0; p = &pl[bios - 0x80]; if ( p->ohneleer || !p->nass) return 0;
    plan(1); dm.i13da = 1; e = auf_platte(p, KPB_LEEREN, 0, 0, 0); dm.i13da = a; plan(0); if (e == 1) { p->ohneleer = 1; e = 0; } if (!e) p->nass = 0; else fat_leerfehl(bios, e); return e;
}
static int pruefen(int d, u32 lba, u32 n)         /* Lesbarkeit; die Daten bleiben hier */
{
    u8 *b = pruefpuf; u32 k; int e = 0; for (; n && !e; n -= k, lba += k) { k = n > 8 ? 8 : n; e = kdrv_rw(d, lba, k, b, 0); } return e;
}
int kdrv_13(FRAME *f)                             /* INT 13h auf eine Platte mit Treiber: 1 = erledigt */
{
    int d = DL(f), i = d - 0x80; u32 n, lba, z; u8 *p; int e = 0;
    if (!kdrv_platte(d)) return 0; if (kdrv_belegt(d)) { AX(f) = 0x8000; setcf(f, 1); return 1; }
    switch (AH(f)) {
    case 0x00: case 0x0D: e = kdrv_leeren(d); break;
    case 0x0C: case 0x10: case 0x11: case 0x14: case 0x47: break;
    case 0x01: e = plfehl; AL(f) = plfehl; break;
    case 0x02: case 0x03: case 0x04:
        n = AL(f); z = CH(f) | (CL(f) & 0xC0UL) << 2; if (!n || n > 128 || !(CL(f) & 63) || (CL(f) & 63) > pl[i].spt || DH(f) >= pl[i].koe) { e = 1; break; }
        lba = (z * pl[i].koe + DH(f)) * pl[i].spt + (CL(f) & 63) - 1; e = AH(f) == 4 ? pruefen(d, lba, n) : kdrv_rw(d, lba, n, LIN(f->es, BX(f)), AH(f) == 3); if (e) AL(f) = 0; break;
    case 0x08: z = pl[i].sekt / pl[i].spt / pl[i].koe; if (z > 1024) z = 1024; z--; CH(f) = (u8)z; CL(f) = (u8)(pl[i].spt | z >> 2 & 0xC0); DH(f) = (u8)(pl[i].koe - 1); DL(f) = *(u8 *)0x475; AL(f) = 0; break;
    case 0x15: n = pl[i].sekt; CX(f) = (u16)(n >> 16); DX(f) = (u16)n; AH(f) = 3; setcf(f, 0); return 1;
    case 0x41: if (BX(f) != 0x55AA) { e = 1; break; } BX(f) = 0xAA55; CX(f) = 1; AH(f) = 0x21; setcf(f, 0); return 1;
    case 0x42: case 0x43: case 0x44:
        p = LIN(f->ds, SI(f)); if (p[0] < 16 || D(p + 12)) { e = 1; break; } n = W(p + 2); if (n > 127) { e = 1; break; }
        e = AH(f) == 0x44 ? pruefen(d, D(p + 8), n) : kdrv_rw(d, D(p + 8), n, LIN(W(p + 6), W(p + 4)), AH(f) == 0x43); if (e) W(p + 2) = 0; break;
    case 0x48: p = LIN(f->ds, SI(f)); if (W(p) < 26) { e = 1; break; } W(p) = 26; W(p + 2) = 2; D(p + 4) = pl[i].sekt / pl[i].spt / pl[i].koe; D(p + 8) = pl[i].koe; D(p + 12) = pl[i].spt; D(p + 16) = pl[i].sekt; D(p + 20) = 0; W(p + 24) = 512; break;
    default: e = 1;
    }
    if (AH(f) != 1) plfehl = (u8)e; AH(f) = (u8)e; setcf(f, e != 0); return 1;
}

/* ---- Laufwerke mit Wechseldatentraeger ---- */
#define WX(b) (&wl[(b) - WBIOS])
static int __cdecl d_wechselan(const KWECHSEL *k, int lw)
{
    int i, d; if (tr_bitte(2, k, lw, &d)) return d; if (nurkern("wechsel()") || SOLL("wechsel") || k->groesse < sizeof(KWECHSEL) - 4) return -1;
    for (i = 0; i < MAXW && wl[i].da; i++) ;
    if (i == MAXW || (d = lw_neu(WBIOS + i, lw)) < 0) return -1;
    kset(&wl[i], 0, sizeof wl[i]); kcpy(&wl[i].w, k, k->groesse < sizeof(KWECHSEL) ? k->groesse : sizeof(KWECHSEL)); wl[i].lw = (u8)d; wl[i].da = 1; kprintf("K32: %c: %s\n", 'A' + d, k->name); return d;
}
int kdrv_wmeld(int b) { int m = WX(b)->meld; WX(b)->meld = 0; if (m) WX(b)->nass = 0; return m; }   /* wurde medium() gerufen? */
int kdrv_wbereit(int b, u32 *n)
{
    int e; if (!WX(b)->da || dm.inluft) return 0x80;   /* aus einem Behandler, waehrend ein Treiber arbeitet: nicht hinein */
    e = WX(b)->w.bereit(WX(b)->w.g, n); if (!e) {
        u32 (__cdecl *bl)(void *) = WX(b)->w.block, g = bl ? bl(WX(b)->w.g) : 512; if (g != 512 && g != 1024 && g != 2048 && g != 4096 || *n > 0xFFFFFFFFUL / (g >> 9)) return 0x20;
        WX(b)->fak = g >> 9; *n *= WX(b)->fak; WX(b)->sekt = *n;
    }
    if (e == 6) WX(b)->nass = 0; return e;
}
int kdrv_wrw(int b, u32 lba, u32 n, void *p, int wr)
{
    static u8 puf[4096]; KWECHSEL *w = &WX(b)->w; int e = 0; u32 s = WX(b)->sekt;
    if (!WX(b)->da || dm.inluft) return 0x80; if (!n) return 0;
    if (!WX(b)->meld) {
        if (s && (lba >= s || n > s - lba)) return 4;
        if (WX(b)->fak > 1) { if (wr) return 3; e = gross_lies(w->lesen, w->g, WX(b)->fak, lba, n, (u8 *)p, puf); }
        else { if (wr) WX(b)->nass = 1; e = wr ? w->schreiben(w->g, lba, n, p) : w->lesen(w->g, lba, n, p); }
    }
    if (kdrv_wmeld(b)) e = 6; if (e == 6) { WX(b)->nass = 0; fat_neuedisk(b); }   /* nichts vom alten Datentraeger darf bleiben */
    return e;
}
int kdrv_wleeren(int b)                           /* 1 = kennt das Geraet nicht: kein Fehler */
{
    int e; if (!WX(b)->da || !WX(b)->nass) return 0; if (dm.inluft) return 0x80;
    e = WX(b)->w.leeren(WX(b)->w.g); if (e == 6) WX(b)->meld = 1; if (e == 1) e = 0; if (!e) WX(b)->nass = 0; return e;
}
static void __cdecl d_medium(int lw) { if (drv_gibt(lw) && WL(drv[lw].bios)) WX(drv[lw].bios)->meld = 1; }   /* wirkt beim naechsten Zugriff: hier koennte das Dateisystem mitten in der Arbeit sein */
static int __cdecl d_lwleeren(int lw)
{
    if (!drv_gibt(lw) || !WL(drv[lw].bios)) return 15; if (dm.inluft || imirq || (dm.imdienst ? !dm.dosruht : *(u8 *)INDOS)) return 21;
    return fs_alles(lw);
}

/* ---- INT 2Fh fuer Treiber ---- */
static int __cdecl d_dienst2f(u32 ah, void (__cdecl *f)(KREGS *))
{
    int i; if (SOLL("dienst2f")) return 1; if (ah < 0xC0 || ah > 0xFF || ah == 0xD7 || kdrv_2fda((int)ah)) return 1;
    for (i = 0; i < 4 && d2f[i].f; i++) ; if (i == 4) return 1;
    d2f[i].ah = (u8)ah; d2f[i].f = f; return 0;
}
int kdrv_2fda(int ah) { int i; for (i = 0; i < 4; i++) if (d2f[i].f && d2f[i].ah == ah) return 1; return 0; }
int kdrv_2f(FRAME *f, u8 *dx, u8 *si, u8 *di, int cf)
{
    KREGS r; int i; for (i = 0; d2f[i].ah != AH(f) || !d2f[i].f; i++) ;
    if (dm.imdienst || dm.inluft) { AX(f) = 21; return 1; }   /* der Treiber arbeitet gerade */
    r.ax = AX(f); r.bx = BX(f); r.cx = CX(f); r.dx = DX(f); r.si = SI(f); r.di = DI(f); r.cf = (u8)(cf != 0); r.frei = 0; r.dsdx = dx; r.dssi = si; r.esdi = di;
    dm.dosruht = (u8)!*(u8 *)INDOS; ++*(u8 *)INDOS; dm.imdienst = 1; d2f[i].f(&r); dm.imdienst = 0; --*(u8 *)INDOS;
    AX(f) = r.ax; BX(f) = r.bx; CX(f) = r.cx; DX(f) = r.dx; SI(f) = r.si; DI(f) = r.di; return r.cf != 0;
}

/* ---- Netz ---- */
static int __cdecl d_netz(const KNETZ *n)
{
    int i; if (tr_bitte(3, n, 0, &i)) return i; for (i = 0; i < nnz && nz[i].senden != niemand; i++) ;   /* auch den Platz eines entladenen Treibers */
    if (nurkern("netz()") || SOLL("netz") || n->groesse < sizeof(KNETZ) || i >= 2 || !(nr[i].d = kdrv_hol(NRING * 1536UL, wer((u32)n->senden)))) return -1;
    nz[i] = *n; if (i == nnz) nnz++; kprintf("K32: Netz %d: %s, %x:%x:%x:%x:%x:%x\n", i, n->name, n->mac[0], n->mac[1], n->mac[2], n->mac[3], n->mac[4], n->mac[5]); return i;
}
static void __cdecl d_empfang(int i, const void *r, u32 n)
{
    u32 e; if (i < 0 || i >= nnz || n > 1518) return; e = nr[i].ein;
    if (e - nr[i].aus >= NRING) { nr[i].verworfen++; return; }
    kcpy(nr[i].d + (e % NRING) * 1536, r, n); nr[i].len[e % NRING] = (u16)n; nr[i].ein = e + 1;
}

/* ---- Fuer TREIBER.C: was zu einem Treiber gehoert, der bei ab liegt ---- */
#define IMB(a) ((u32)(a) - ab < n)
static int __cdecl niemand(void *g, const void *r, u32 n) { (void)g; (void)r; (void)n; return 1; }   /* Netz eines entladenen Treibers: die Nummern der anderen bleiben */
int kdrv_loese(u32 ab, u32 n, u16 w)              /* abmelden, bevor der Speicher frei wird; liefert, wie viele Leitungen, Takte und DMA-Kanaele noch da waren (nur die kann ein Treiber selbst zurueckgeben) */
{
    int i, k = 0; for (i = 1; i < 8; i++) if (dmada >> i & 1 && dmawer[i] == w) { d_dmaaus(i); k++; }
    for (i = 0; i < 16; i++) if (ih[i].f && IMB(ih[i].f)) { d_irqaus(i + 1); k++; }
    for (i = 0; i < MAXP; i++) if (pl[i].da && IMB(pl[i].code)) { int d; for (d = ndrv - 1; d > 1; d--) if (pl[i].fremd && d < ndrv && drv[d].bios == 0x80 + i) lw_weg(d); auf_weg(&pl[i]); pl[i].da = 0; }
    for (i = 0; i < MAXW; i++) if (wl[i].da && IMB(wl[i].w.bereit)) { lw_weg(wl[i].lw); wl[i].da = 0; }
    for (i = 0; i < 8; i++) { if (en[i].f && IMB(en[i].f)) en[i].f = 0; if (zg[i].f && IMB(zg[i].f)) { zg[i].f = 0; k++; } }
    for (i = 0; i < 4; i++) if (d2f[i].f && IMB(d2f[i].f)) d2f[i].f = 0;
    for (i = 0; i < nnz; i++) if (IMB(nz[i].senden)) { nz[i].senden = niemand; kb_free1(V2P(nr[i].d)); nr[i].d = 0; nr[i].ein = nr[i].aus = 0; }
    while (nnz && nz[nnz - 1].senden == niemand) nnz--;
    return k;
}
int kdrv_hatirq(u32 ab, u32 n) { int i; for (i = 0; i < 16; i++) if (ih[i].f && IMB(ih[i].f)) return 1; return 0; }
int kdrv_benutzt(u32 ab, u32 n)                   /* Festplatten bleiben, solange der Kern laeuft; Wechsellaufwerke, solange dort Dateien offen sind */
{
    int i; for (i = 0; i < MAXP; i++) if (pl[i].da && IMB(pl[i].code)) return 1;
    for (i = 0; i < MAXW; i++) if (wl[i].da && IMB(wl[i].w.bereit) && (drv[wl[i].lw].offen || wl[i].lw == aktlw || fs_alles(wl[i].lw))) return 1; return 0;
}
int kdrv_fuer(int art, const void *p, int lw) { return art == 5 ? tr_nachlade((u32)p) : art == 4 ? kdrv_platte2((const KPLATTE2 *)p) : art == 1 ? d_platte((const KPLATTE *)p) : art == 2 ? d_wechselan((const KWECHSEL *)p, lw) : d_netz((const KNETZ *)p); }
void kdrv_dmastill(void) { int i; for (i = 1; i < 8; i++) if (dmada >> i & 1) d_dmaaus(i); }   /* ISA-DMA der Treiber, vor dem Neustart */
const void *kdrv_gebiet(u32 g, u32 f) { return g > KG_PLATTE ? tr_gebiet(g, f) : f != 1 ? 0 : g == KG_GERAETE ? ger_gebiet() : g == KG_GRUND || g == KG_SPEICHER || g == KG_PLATTE ? auf_gebiet(g) : 0; }   /* vorlaeufig: genau diese Fassung */
static const void *__cdecl d_schnittstelle(u32 g, u32 f) { return kdrv_gebiet(g, f); }

/* ---- Kern-API fuer RD2 und seine Module: INT 2Fh AH=D7h, CF und AX wie DOS. si, p: DS:SI und ES:DI, linear; Laengen auch in DPMI.C ---- */
int kdrv_api(FRAME *f, u8 *si, u8 *p)
{
    u32 i, n; int e = 0;
    switch (AL(f)) {
    case 0x00: AX(f) = 0x5244; BX(f) = 0x0100; CX(f) = (u16)(0x007F | (ki.wahl & 3) << 8 | start_art() << 10); DX(f) = (u16)tr_zahl(); return 0;   /* "RD", Fassung, Bits: DPMI, Treiber, Platten, Netz, Wechsellaufwerke, Besitzliste, Geraeteliste und D707h bis D70Ah; 8 bis 9: laufender Kern, 1 = RDKERN.SYS, 2 = RDKERN.ALT (KERNNEU); 10 bis 11: abgesicherter Start, wie KSTART.art */
    case 0x01: D(p) = (0x100000UL >> 10) + ki.ext; D(p + 4) = kb_frei(); D(p + 8) = pg_frei * 4; D(p + 12) = ki.conv; D(p + 16) = kd.cpu; D(p + 20) = D(0x46C); W(p + 24) = (u16)tr_zahl(); W(p + 26) = (u16)nnz; for (n = i = 0; i < MAXP; i++) if (pl[i].da) n |= 1UL << i; W(p + 28) = (u16)n; for (n = i = 0; i < MAXW; i++) if (wl[i].da) n |= 1UL << wl[i].lw; W(p + 30) = (u16)(n >> 2); break;   /* 32 Bytes, Groessen in KB */
    case 0x02: e = tr_lies(BX(f), p); break;
    case 0x03: kprintf("K32: PSP %x laedt einen Treiber\n", dos_psp()); e = dm.inluft || dm.imdienst || *(u8 *)INDOS || *(u8 *)(INDOS - 1) ? 21 : kdrv_lade((char *)si); break;
    case 0x04: kputs((char *)si); break;
    case 0x05: AX(f) = (u16)kprot(BX(f), p, CX(f)); return 0;     /* Kernprotokoll ab BX */
    case 0x06: if (!(ki.wahl & 3) || BX(f) != 1 && BX(f) != 2) { e = 1; break; } ki.wahl = ki.wahl & ~0x203UL | BX(f); probe_da &= ~1; break;   /* KERNNEU hat den laufenden Kern umbenannt */
    case 0x07: kprintf("K32: PSP %x entlaedt einen Treiber\n", dos_psp()); e = dm.inluft || dm.imdienst || *(u8 *)INDOS || *(u8 *)(INDOS - 1) ? 21 : tr_entlade((char *)si); break;   /* DS:SI Name mit Endung */
    case 0x08: e = dm.inluft || dm.imdienst || *(u8 *)INDOS || *(u8 *)(INDOS - 1) ? 21 : tr_schalter(BX(f), (char *)si); break;   /* BX Geraet, DS:SI "NAME=WERT" */
    case 0x09: e = pruef_api(f); break;
    case 0x0A: if (BX(f) != 1 && BX(f) != 2) { e = 1; break; } if (v86_frei()) start_gut(); if (BX(f) == 1) v86_neustart(); v86_schluss(KE_AUS); break;   /* 1: geordnet neu starten, kehrt nicht zurueck; 2: alles fuer das Ausschalten vorbereiten */
    case 0x0B: e = start_api(BX(f), (char *)si, p); break;
    case 0x20: case 0x21: case 0x22: e = bes_api(f, p); break;
    case 0x23: e = ger_api(BX(f), p); break;       /* Geraeteliste, Eintrag BX: KGER, 64 Bytes */
    case 0x10: if (BX(f) >= nnz || nz[BX(f)].senden == niemand) { e = 18; break; } kcpy(p, nz[BX(f)].mac, 6); break;
    case 0x11: if (BX(f) >= nnz || CX(f) > 1514) { e = 18; break; } e = nz[BX(f)].senden(nz[BX(f)].g, si, CX(f)) ? 31 : 0; break;
    case 0x12: if (BX(f) >= nnz) { e = 18; break; } i = BX(f); if (nr[i].ein == nr[i].aus) { AX(f) = 0; return 0; }
        n = nr[i].len[nr[i].aus % NRING]; if (n <= CX(f)) kcpy(p, nr[i].d + (nr[i].aus % NRING) * 1536, n); else n = 0; nr[i].aus++; AX(f) = (u16)n; return 0;
    default: e = 1;
    }
    AX(f) = (u16)e; return e != 0;
}
extern void *hziel[], *huellen[]; void zeit_dienste(KDIENST *k); void faden_dienste(KDIENST *k);
void *k_huelle(void *f) { static int n; if (n == 56) panik("zu viele Huellen", 0); hziel[n] = f; return huellen[n++]; }   /* ENTRY.ASM: der Dienst laeuft mit gesperrten Interrupts, auch aus der Nacharbeit. Nicht fuer Dienste, die selbst Interrupts zulassen */
#define HU(n) *(void **)&kd.n = k_huelle((void *)d_##n)
void kdrv_init(void)
{
    eichen(); kcpy(kd.sig, "RDKD", 4); kd.fassung = KD_FASSUNG; kd.groesse = sizeof kd; kd.cpu = k_cpu(); kd.melde = (void (__cdecl *)(const char *, ...))k_huelle((void *)kprintf); HU(hol); HU(frei);
    HU(puffer); HU(abbild); HU(irqan); HU(irqaus); HU(dmaan); HU(dmaaus); kd.warte = d_warte; kd.warteauf = d_warteauf;
    HU(pcisuche); HU(pcilies); HU(pcischr); kd.platte = d_platte; kd.netz = d_netz; HU(empfang);
    kd.luft = d_luft; kd.wechsel = d_wechselan; HU(medium); kd.lwleeren = d_lwleeren; HU(dienst2f); HU(ende); HU(takt); kd.schnittstelle = d_schnittstelle; zeit_dienste(&kd); HU(nimm); HU(gib); faden_dienste(&kd);
    v86_ffff0();
}
