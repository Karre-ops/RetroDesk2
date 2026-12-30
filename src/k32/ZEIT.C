/* ZEIT.C - Uhr, Zeitgeber, Nacharbeit nach Interrupts und kleine Speicherstuecke des RD2-Kerns (docs/KERN32.md, PLAN_KERN2.md 5.2, 5.4 und 8)
 *
 * Uhr: laeuft nie rueckwaerts. Quelle ist der TSC, sonst Zaehler 0 des Zeitgebers. Den stellen Programme um: ohne TSC gehen darum 40h und 43h
 * durch die Portfalle (V86.C), so ist der Teiler immer bekannt. DPMI-Programme laufen an der Falle vorbei; solange eines da war, haelt sich die Uhr
 * an den Zaehler des BIOS (0046Ch) und geht eher nach als vor: eine Frist darf spaeter ablaufen, aber nicht zu frueh.
 * Nacharbeit: Interrupts offen, eigener Stapel mit Schutzseite, nie verschachtelt. Sie unterbricht den Kern nur dort, wo er selbst wartet. */
#include "K.H"
#include "RD2K32.H"
extern u8 nstapel[]; int zeit_weg(KZEIT *z); static int nweg(KNACH *n); void k_nstapel(void (*f)(void));
#pragma aux k_nstapel "*_" parm [eax] modify [eax];
u32 k_sperre(void); void k_wieder(u32 fl); void k_offen(void); void k_zugesperrt(void);
#pragma aux k_sperre = "pushfd" "cli" "pop eax" value [eax];
#pragma aux k_wieder = "push eax" "popfd" parm [eax];
#pragma aux k_offen = "sti";
#pragma aux k_zugesperrt = "cli";
void muladd(u32 n, u32 f, u32 *z);                /* z (64 Bit) += n * f */
#pragma aux muladd = "mul edx" "add [ebx],eax" "adc [ebx+4],edx" parm [eax] [edx] [ebx] modify [eax edx];
u32 mdiv(u32 hoch, u32 d);                        /* hoch * 2^32 / d, hoch < d */
#pragma aux mdiv = "xor eax,eax" "div ecx" parm [edx] [ecx] value [eax] modify [edx];
#define PITF 3599592098UL                         /* us je Takt des Zeitgebers (1/1,193182) * 2^32 */

/* ---- Zaehler 0 ---- */
static struct { u8 an, blind, acc, modus, rest, lh, wh, lo, neu; u32 per, teiler, summe; } pit;   /* rest: Bytes, die das Programm nach einem Latch noch holt; lh, wh: es steht zwischen den Bytes; neu: Steuerwort kam, Teiler folgt */
static u32 einmal(void) { return pit.modus != 2 && pit.modus != 3; }   /* zaehlt einmal herunter statt im Kreis */
static u32 lesen(void) { u32 v; k_outb(0x43, 0); v = k_inb(0x40); if (pit.acc == 3) v |= (u32)k_inb(0x40) << 8; else if (pit.acc == 2) v <<= 8; return v; }
static u32 seither(void)                          /* Takte seit dem letzten IRQ 0 oder dem Laden; 0, wenn der Baustein gerade dem Programm gehoert */
{
    u32 c, e, s = 0x80; if (pit.blind || pit.rest || pit.lh || pit.wh || pit.neu) return 0;
    if (pit.modus == 3) { k_outb(0x43, 0xC2); s = k_inb(0x40); c = k_inb(0x40); if (pit.acc == 3) c |= (u32)k_inb(0x40) << 8; else if (pit.acc == 2) c <<= 8; } else c = lesen();   /* Zustand des Ausgangs und Stand zugleich */
    if (!c) c = 0x10000UL; if (einmal()) return pit.per - c & 0xFFFF;
    if (c > pit.per) return 0; e = pit.per - c; if (pit.modus == 3) e = (e >> 1) + (s & 0x80 ? 0 : pit.per >> 1);
    if (e < pit.per >> 1) { k_outb(0x20, 0x0A); if (k_inb(0x20) & 1) e += pit.per; }   /* herumgelaufen, der IRQ steht noch an */
    return e;
}
static void falle(int an) { u8 *t = (u8 *)tss + 104 + 8; *t = (u8)(an ? *t | 9 : *t & ~9); pit.an = (u8)an; }
u8 zeit_port(u32 p, int aus, u8 v)                /* Zugriff eines Programms auf 40h oder 43h */
{
    if (p == 0x43) {
        if (!aus) return k_inb(0x43);
        if (v >> 6 == 3) { if (v & 2) pit.rest = (u8)(pit.rest + (v & 0x20 ? 0 : pit.acc == 3 ? 2 : 1) + (v & 0x10 ? 0 : 1)); }
        else if (!(v >> 6)) {
            if (!(v & 0x30)) { if (!pit.rest) pit.rest = (u8)(pit.acc == 3 ? 2 : 1); }
            else { pit.rest = pit.lh = pit.wh = 0; pit.summe += seither(); pit.acc = (u8)(v >> 4 & 3); pit.modus = (u8)(v >> 1 & 7); if (pit.modus > 5) pit.modus -= 4; pit.neu = 1; pit.blind = 0; }
        }
        k_outb(0x43, v); return 0;
    }
    if (!aus) { if (pit.rest) pit.rest--; else if (pit.acc == 3) pit.lh ^= 1; return k_inb(0x40); }
    if (pit.acc == 3 && !pit.wh) { if (einmal() && !pit.neu) { pit.summe += seither(); pit.neu = 1; } pit.lo = v; pit.wh = 1; k_outb(0x40, v); return 0; }
    if (einmal() && !pit.neu) { pit.summe += seither(); pit.neu = 1; }
    k_outb(0x40, v); pit.wh = 0; pit.teiler = pit.acc == 3 ? pit.lo | (u32)v << 8 : pit.acc == 2 ? (u32)v << 8 : v; if (!pit.teiler) pit.teiler = 0x10000UL;
    if (pit.neu) { pit.per = pit.teiler; pit.neu = 0; }   /* sonst gilt er erst nach dem laufenden Durchgang */
    return 0;
}
void zeit_stand(void) { if (pit.an) { pit.rest = pit.lh = pit.wh = pit.neu = pit.blind = 0; pit.acc = pit.modus = 3; pit.per = pit.teiler = 0x10000UL; } }   /* der Kern hat ihn auf 18,2 Hz gestellt */

/* ---- Uhr ---- */
u32 zeit_skal;   /* us je Takt des Prozessors * 2^32; sichtbar fuer test/treiber32.py (tscsteht) */
static u8 tsc; static u32 t0[2], zz[2], palt, msz, msalt; static u8 schlecht, probe; static u32 fenster, fanf, pmax;
static void lauf_uhr(void)
{
    u32 w[2], d, h;
    if (tsc) { k_tsc(w); d = w[0] - t0[0]; h = w[1] - t0[1] - (w[0] < t0[0]); if (h & 0x80000000UL) return; t0[0] = w[0]; t0[1] = w[1]; muladd(d, zeit_skal, zz); if (h) zz[1] += h * zeit_skal; }
    else { d = pit.summe + seither(); h = d - palt; if (!h || h & 0x80000000UL) return; palt = d; muladd(h, PITF, zz); }
}
static u32 __cdecl z_us(void) { lauf_uhr(); return zz[1]; }
static u32 __cdecl z_ms(void) { u32 n; lauf_uhr(); n = (zz[1] - msalt) / 1000; msz += n; msalt += n * 1000; return msz; }
u32 k_ms(void) { u32 fl = k_sperre(), n = z_ms(); k_wieder(fl); return n; }
u32 k_us(void) { u32 fl = k_sperre(), n = z_us(); k_wieder(fl); return n; }
static void aufpit(void) { tsc = 0; zeit_stand(); falle(1); zeit_stand(); pit.blind = 1; pit.summe = palt = 0; kprintf("K32: TSC steht zeitweise, Uhr nach dem Zeitgeber\n"); }
void zeit_eichen(u32 takte)                       /* Prozessortakte waehrend 11932 Takten des Zeitgebers; 0 = kein TSC */
{
    if (takte > 20000) { zeit_skal = mdiv(10000, takte); tsc = 1; k_tsc(t0); kprintf("K32: Uhr nach TSC, %u kHz\n", takte / 10); }
    else { falle(1); k_outb(0x43, 0x36); k_outb(0x40, 0); k_outb(0x40, 0); zeit_stand(); kprintf("K32: Uhr nach dem Zeitgeber\n"); }
}
/* mit jedem IRQ 0, vor dem Behandler des BIOS. pm: er unterbrach ein DPMI-Programm */
static KZEIT *zk; static u32 zfrueh; static KNACH *nk; static u8 imnach, zreif; static u32 nhalt;
void zeit_irq0(int pm)
{
    static u32 alt, still, viel, bios, eig; u32 a = D(0x46C), n = 0, d;
    if (a != alt) { n = a > alt && a - alt < 1000 ? a - alt : 1; alt = a; still = 0; } else if (++still >= 1024) { still = 0; n = 18; }
    if (tsc) {                                    /* Passt der TSC noch? Manche Prozessoren halten ihn mit HLT an */
        if (probe) { u32 c; k_outb(0x43, 0); c = k_inb(0x40); c |= (u32)k_inb(0x40) << 8; if (!c) c = 0x10000UL; if (c > pmax) pmax = c; if (!--probe && pmax > 60000UL) aufpit(); }   /* kleiner: ein Programm liess nur die BIOS-Uhr schneller laufen */
        if (n == 1 && a) { if (++fenster == 182) { d = z_us() - fanf; if (d < 8000000UL) { if (++schlecht == 3) { schlecht = 0; pmax = 0; probe = 8; } } else schlecht = 0; fenster = 0; fanf = z_us(); } }
        else if (n) { fenster = 0; fanf = z_us(); }
    } else {
        if (pm && !pit.blind) { pit.blind = 1; bios = eig = 0; }
        d = einmal() ? 0 : pit.per; pit.per = pit.teiler;
        if (pit.blind) { bios += n << 16; if (einmal()) d = 0; if ((long)(eig + d - bios) > 0x10000L) d = (long)(bios + 0x10000UL - eig) > 0 ? bios + 0x10000UL - eig : 0; if ((long)(bios - eig - d) > 0x10000L) d = bios - eig - 0x10000UL; eig += d; }
        pit.summe += d;
    }
    if (!(++viel & 255)) z_ms(); if (zk && (long)(z_ms() - zfrueh) >= 0) zreif = 1;
}

/* ---- Nacharbeit und Zeitgeber ---- */
static void frueh(void) { KZEIT *z; zfrueh = msz + 0x7FFFFFFFUL; for (z = zk; z; z = z->nx) if ((long)(z->faellig - zfrueh) < 0) zfrueh = z->faellig; }
static void rufe(KTAKT f, void *g) { u32 us = k_pruef ? k_us() : 0; k_offen(); f(g); k_zugesperrt(); if (k_pruef) pruef_dauer("Nacharbeit", (u32)f, k_us() - us, 5000); }
static void arbeit(void)                          /* auf nstapel, Interrupts gesperrt */
{
    KZEIT *z; KNACH *n; u32 jetzt, k; KTAKT f; void *g;
    if (zreif) {
        zreif = 0; jetzt = z_ms(); for (k = 0, z = zk; z; z = z->nx) k++;   /* jeder hoechstens einmal, auch wenn er sich selbst neu stellt */
        while (k--) {
            for (z = zk; z && (long)(jetzt - z->faellig) < 0; z = z->nx) ; if (!z) break;
            f = z->f; g = z->g; if (z->wieder) { z->faellig += z->wieder; if ((long)(jetzt - z->faellig) >= 0) z->faellig = jetzt + z->wieder; } else zeit_weg(z);
            rufe(f, g);                           /* danach darf es z nicht mehr geben */
        }
        frueh();
    }
    for (k = 0; k < 200; k++) {                   /* auch, was ein IRQ inzwischen eingereiht hat; bei einer Flut geht es mit dem naechsten Interrupt weiter */
        for (n = nk; n && n->da == 2; n = n->nx) ; if (!n) break;
        nweg(n); rufe(n->f, n->g);
    }
    for (n = nk; n; n = n->nx) n->da = 1;         /* wer sich aus der Nacharbeit wieder einreiht, kommt mit dem naechsten Interrupt */
}
void zeit_nach(void)                              /* am Ende jedes Interrupts und nach einreihen() im gewoehnlichen Kern */
{
    if (!zreif && !nk || imnach || nhalt || k_halt) return;
    imnach = 1; imirq++; k_nstapel(arbeit); imirq--; imnach = 0;
}
int zeit_will(void) { return imnach || (zreif || nk) && !nhalt; }   /* laeuft gerade oder gleich: dann darf der Takt die anderen IRQs nicht aufhalten */
u32 zeit_grenze(void) { return (u32)nstapel + 4095 & ~4095UL; }   /* Schutzseite darunter */
int zeit_weg(KZEIT *z) { KZEIT **p; for (p = &zk; *p; p = &(*p)->nx) if (*p == z) { *p = z->nx; z->da = 0; return 1; } return 0; }
static int __cdecl z_zeitan(KZEIT *z, u32 ms, u32 wieder)
{
    if (!z || !z->f || ms > 0x3FFFFFFFUL || wieder > 0x3FFFFFFFUL) return 1; zeit_weg(z);
    z->faellig = z_ms() + ms + 1; z->wieder = wieder; z->kenn = tr_wer((u32)z->f); z->da = 1; z->nx = zk; zk = z; frueh(); return 0;   /* + 1: die laufende Millisekunde ist angebrochen */
}
int zeit_an(KZEIT *z, u32 ms) { return z_zeitan(z, ms, 0); }
static int __cdecl z_zeitaus(KZEIT *z) { return zeit_weg(z); }
static int __cdecl z_zeitauswarten(KZEIT *z)      /* Nacharbeit laeuft immer ganz durch, bevor der gewoehnliche Kern weitermacht: nach dem Loeschen ruft ihn niemand mehr */
{
    if (imirq) { kprintf("K32: zeitauswarten() im Interrupt oder in der Nacharbeit ist verboten\n"); return -1; } return zeit_weg(z);
}
static int __cdecl z_einreihen(KNACH *n)
{
    KNACH **p; u32 fl = k_sperre(); int e = 1;
    if (n && n->f && !n->da) { n->nx = 0; n->da = imnach && imirq == 1 ? 2 : 1; n->kenn = tr_wer((u32)n->f); for (p = &nk; *p; p = &(*p)->nx) ; *p = n; e = 0; }
    if (!e && !imirq) zeit_nach(); k_wieder(fl); return e;
}
static int nweg(KNACH *n) { KNACH **p; for (p = &nk; *p; p = &(*p)->nx) if (*p == n) { *p = n->nx; n->da = 0; return 1; } return 0; }
static int __cdecl z_nachaus(KNACH *n) { return nweg(n); }
static void __cdecl z_nachhalt(int an)
{
    u32 fl = k_sperre(); if (imirq) kprintf("K32: nachhalt() im Interrupt oder in der Nacharbeit ist verboten\n");
    else if (an) nhalt++; else if (nhalt && !--nhalt) zeit_nach(); k_wieder(fl);
}

/* ---- Kleine Stuecke: eine Seite je Groesse, vorn ein Kopf. Kein Stueck beginnt an einer Seitengrenze, daran erkennt frei() sie ---- */
typedef struct SEITE_ { u32 marke; struct SEITE_ *nx; u16 gr, belegt; u32 kenn; void *frei; u32 leer[2]; } SEITE;   /* 28 Bytes, das erste Stueck ab 32 */
#define MARKE 0x4B4C4549UL
static SEITE *sk; static const u16 groessen[8] = { 32, 64, 128, 256, 448, 800, 1344, 2016 };
static void *__cdecl z_klein(u32 n)
{
    SEITE *s; u32 g, i, kenn = tr_rufer(); u8 *p; if (!n || SOLL("klein")) return 0; if (n > 2016) return imirq ? 0 : kdrv_hol(n, (u16)kenn);
    for (i = 0; groessen[i] < n; i++) ; g = groessen[i];
    for (s = sk; s; s = s->nx) if (s->gr == g && s->kenn == kenn && s->frei) break;
    if (!s) {
        if (imirq || !(s = (SEITE *)kdrv_hol(4096, (u16)kenn))) return 0;   /* im Interrupt und in der Nacharbeit nur, was schon da ist */
        s->marke = MARKE; s->gr = (u16)g; s->kenn = kenn; s->nx = sk; sk = s;
        for (i = 32; i + g <= 4096; i += g) { p = (u8 *)s + i; *(void **)p = s->frei; s->frei = p; }
    }
    p = (u8 *)s->frei; s->frei = *(void **)p; s->belegt++; kset(p, 0, g); return p;
}
int zeit_frei(void *v)                            /* aus frei(): 1 = war ein kleines Stueck */
{
    SEITE *s, **q; u32 o = (u32)v & 4095; void *p; if (!o) return 0;
    for (q = &sk; (s = *q) != 0 && (u32)s != ((u32)v & ~4095UL); q = &s->nx) ; if (!s) return 0;
    for (p = s->frei; p && p != v; p = *(void **)p) ;
    if (p || o < 32 || (o - 32) % s->gr) { kprintf("K32: frei(%x): %s\n", (u32)v, p ? "schon frei" : "kein Anfang eines Stuecks"); return 1; }
    if (k_pruef) kset(v, 0xCC, s->gr); *(void **)v = s->frei; s->frei = v; if (--s->belegt || imirq) return 1;
    *q = s->nx; s->marke = 0; kb_free1(V2P(s)); return 1;
}
u32 zeit_halt(void) { return nhalt; }
void zeit_haltauf(u32 n) { nhalt = n; if (!nhalt) zeit_nach(); }   /* gescheiterter Start: nachhalt wie vorher */
int zeit_treiber(u16 w, const u8 *b, u32 lang)    /* ein Treiber geht: was ihm gehoert, geht mit; liefert, wie viel das war. Seiten gibt kb_free() zurueck */
{
    KZEIT *z, *zn; KNACH *n, *nn; SEITE *s, **q; int k = 0;
    for (z = zk; z; z = zn) { zn = z->nx; if (z->kenn == w || (u32)z - (u32)b < lang) { zeit_weg(z); k++; } }
    for (n = nk; n; n = nn) { nn = n->nx; if (n->kenn == w || (u32)n - (u32)b < lang) { nweg(n); k++; } }
    for (q = &sk; (s = *q) != 0; ) if (s->kenn == w) { *q = s->nx; k += s->belegt; kb_free1(V2P(s)); } else q = &s->nx;
    return k;
}
void zeit_dienste(KDIENST *k)
{
    k->us = (u32 (__cdecl *)(void))k_huelle(z_us); k->ms = (u32 (__cdecl *)(void))k_huelle(z_ms); k->einreihen = z_einreihen; k->nachaus = (int (__cdecl *)(KNACH *))k_huelle(z_nachaus); k->nachhalt = z_nachhalt;
    k->zeitan = (int (__cdecl *)(KZEIT *, u32, u32))k_huelle(z_zeitan); k->zeitaus = (int (__cdecl *)(KZEIT *))k_huelle(z_zeitaus); k->zeitauswarten = z_zeitauswarten; k->klein = (void *(__cdecl *)(u32))k_huelle(z_klein);
}
