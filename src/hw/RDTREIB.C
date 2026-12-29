/* RDTREIB.C - Dienste fuer Treiber (RDTREIB.MOD; docs/HARDWARE.md, Treiberschnittstelle, 24.12.2026): DMA-Puffer, Interrupts, ISA-DMA,
 * Wartezeit, PCI. Vertrag in sdk/RD2DRV.H (RDDIENST). Nicht verwerfbar: die Tabelle enthaelt echte Adressen, auch fuer den Interrupt.
 * Interrupts: der Treiber quittiert nur und merkt sich etwas, Interrupts bleiben dabei gesperrt. Damit reicht der Stapel des
 * unterbrochenen Programms, und nichts verschachtelt sich. Module laufen mit SS != DS: Zeiger nur auf static.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <i86.h>
#include <conio.h>
#pragma intrinsic(inp, outp, _disable, _enable)
#include "RD2.H"
#include "RD2DRV.H"
#include "PCI.H"

static RDDIENST tab;
WORD flagsaus(void);                              /* Flags holen und Interrupts sperren */
#pragma aux flagsaus = "pushf" "pop ax" "cli" value [ax]
void flagszu(WORD f);
#pragma aux flagszu = "push ax" "popf" parm [ax]

/* ---- Besitzliste des 32-Bit-Kerns (docs/KERN32.md); unter DOS und aelteren Kernen gelingt alles ---------------------- */
static BYTE liste; static struct { HMOD m; DRVHEAD FAR *t; } ge[4];
WORD d7(WORD ax, void FAR *p);
#pragma aux d7 = "push bp" "push ds" "int 2Fh" "pop ds" "pop bp" parm [ax] [es di] value [ax] modify [bx cx dx si di es]
WORD d700(void);                                  /* Faehigkeiten des Kerns, 0 = keiner */
#pragma aux d700 = "push bp" "push ds" "mov ax,0D700h" "xor cx,cx" "int 2Fh" "pop ds" "pop bp" "cmp ax,5244h" "je da" "xor cx,cx" "da:" value [cx] modify [ax bx dx si di es]
static struct { WORD art, flags; DWORD ab, n; WORD wer, frei; char name[16]; } be;
static WORD RDEXPORT t_nimm(LPCSTR wer, WORD art, DWORD ab, DWORD n, WORD flags)
{
    WORD i, r;
    if (!liste) return 0;
    be.art = art; be.flags = flags; be.ab = ab; be.n = n;
    for (i = 0; i < 15 && wer[i]; i++) be.name[i] = wer[i];
    be.name[i] = 0; r = d7(0xD720, &be);
    return !r ? 0 : r == 5 ? RD_ERR_BUSY : RD_ERR_NOTSUP;
}
static void RDEXPORT t_gib(WORD art, DWORD ab) { if (liste) { be.art = art; be.ab = ab; d7(0xD721, &be); } }
static LPCSTR name(void FAR *f) { static const char rd2[] = "RD2"; WORD i; for (i = 0; i < 4; i++) if (ge[i].m && FP_SEG(ge[i].t->init) == FP_SEG(f)) return ge[i].t->name; return rd2; }   /* welcher Treiber? */

/* ---- Speicher --------------------------------------------------------------------------------------------------- */
static void RDEXPORT t_pufrei(RDPUFFER FAR *b) { if (b->h) { MemUnlock(b->h); MemFree(b->h); } b->h = 0; b->p = 0; }
static WORD RDEXPORT t_puffer(RDPUFFER FAR *b, WORD n)
{
    HMEM v[4]; WORD i, k; DWORD a; void FAR *p; BYTE ok = 0;
    b->h = 0; b->p = 0; b->n = n;
    if (!n) return RD_ERR_NOMEM;
    for (i = 0; i < 4 && !ok; i++) {              /* liegt der Block ueber einer 64-KB-Grenze: behalten und den naechsten versuchen */
        if (!(v[i] = MemAlloc(n, MEM_FIXED | MEM_SHARE | MEM_NOEMS))) break;
        p = MemLock(v[i]); a = ((DWORD)FP_SEG(p) << 4) + FP_OFF(p);
        ok = (BYTE)(p && a + n <= 0xA0000UL && a >> 16 == (a + n - 1) >> 16);
    }
    for (k = 0; k < i; k++) if (!ok || k != i - 1) { MemUnlock(v[k]); MemFree(v[k]); }
    if (!ok) return RD_ERR_NOMEM;
    b->h = v[i - 1]; b->p = p; b->bus = a;
    return 0;
}

/* ---- Interrupts ------------------------------------------------------------------------------------------------- */
typedef void (__interrupt __far *VEK)(void);
static struct { WORD irq; VEK alt; BYTE an, frei; WORD leer; } lt[4];       /* Leitungen; frei: war vor uns schon freigegeben */
static struct { RDIRQ f; void FAR *g; BYTE l; } ha[8];                      /* angemeldete Treiber, l = Leitung */
static VEK __far *vektor(WORD irq) { return (VEK __far *)MK_FP(0, (irq < 8 ? 8 + irq : 0x68 + irq) * 4); }
static WORD maske(WORD irq) { return irq < 8 ? 0x21 : 0xA1; }
static void eoi(WORD irq) { if (irq >= 8) outp(0xA0, 0x20); outp(0x20, 0x20); }
static BYTE bedient(WORD irq) { WORD p = irq < 8 ? 0x20 : 0xA0; BYTE r; outp(p, 0x0B); r = (BYTE)inp(p); outp(p, 0x0A); return (BYTE)(r >> (irq & 7) & 1); }
static void __interrupt __far isr0(void); static void __interrupt __far isr1(void); static void __interrupt __far isr2(void); static void __interrupt __far isr3(void);
static const VEK isr[4] = { isr0, isr1, isr2, isr3 };
static void gemein(WORD l)
{
    WORD i, irq = lt[l].irq; BYTE da = 0;
    if ((irq & 7) == 7 && !bedient(irq)) { if (irq == 15) outp(0x20, 0x20); return; }   /* Stoerimpuls: der PIC wartet nicht auf ein EOI */
    for (i = 0; i < 8; i++) if (ha[i].f && ha[i].l == l && ha[i].f(ha[i].g)) da = 1;       /* alle fragen: mehrere koennen zugleich melden */
    if (da) { lt[l].leer = 0; eoi(irq); return; }
    if (lt[l].frei) { lt[l].alt(); return; }      /* gehoert dem frueheren Besitzer der Leitung, der sendet auch das EOI */
    if (*vektor(irq) != isr[l]) lt[l].leer = 0;   /* ein spaeter eingehaengtes Programm reicht weiter: seine Leitung bleibt offen */
    else if (++lt[l].leer >= 1000) { WORD m = maske(irq); outp(m, inp(m) | 1 << (irq & 7)); }   /* niemand quittiert: Leitung zu, sonst steht der Rechner */
    eoi(irq);
}
static void __interrupt __far isr0(void) { gemein(0); }
static void __interrupt __far isr1(void) { gemein(1); }
static void __interrupt __far isr2(void) { gemein(2); }
static void __interrupt __far isr3(void) { gemein(3); }
/* Leitung l wie vorgefunden zurueckgeben, wenn kein Treiber sie mehr hat (Interrupts gesperrt). Hat sich nach uns noch jemand eingehaengt,
 * bleibt sein Vektor stehen und die Leitung belegt: er reicht an isr[l] weiter, und das leitet weiter an den frueheren Besitzer.
 * hart: RDTREIB verschwindet aus dem Speicher, dann muss der Vektor in jedem Fall weg von hier. */
static void loesen(WORD l, BYTE hart)
{
    WORD i, m, irq = lt[l].irq;
    if (!lt[l].an) return;
    for (i = 0; i < 8; i++) if (ha[i].f && ha[i].l == l) return;
    if (!hart && *vektor(irq) != isr[l]) return;
    m = maske(irq); if (!lt[l].frei) outp(m, inp(m) | 1 << (irq & 7));
    *vektor(irq) = lt[l].alt; lt[l].an = 0;
}
static WORD RDEXPORT t_irqan(WORD irq, RDIRQ f, void FAR *g, WORD flags)
{
    WORD l, i, k, m, fl; BYTE belegt = 0;
    if (irq == 2 && (tab.bus & RDB_AT)) irq = 9;  /* am AT kommt IRQ 2 als 9 an */
    if (!f || irq < 2 || irq > 15 || (irq > 7 && !(tab.bus & RDB_AT))) { SetLastError(RD_ERR_NOTSUP); return 0; }
    fl = flagsaus(); for (l = 0; l < 4; l++) loesen(l, 0); flagszu(fl);   /* spaeterer Behandler inzwischen weg: Leitung frei */
    for (i = 0; i < 8 && ha[i].f; i++) ;
    for (l = 0; l < 4 && !(lt[l].an && lt[l].irq == irq); l++) ;
    if (l < 4) belegt = 1; else for (l = 0; l < 4 && lt[l].an; l++) ;
    if (i == 8 || l == 4) { SetLastError(RD_ERR_FULL); return 0; }
    m = maske(irq); k = 1 << (irq & 7);
    if ((belegt || !(inp(m) & k)) && !(flags & RDI_TEILEN)) { SetLastError(RD_ERR_BUSY); return 0; }
    if (t_nimm(name((void FAR *)f), KN_IRQ, irq, 1, flags & RDI_TEILEN)) { SetLastError(RD_ERR_BUSY); return 0; }
    fl = flagsaus();
    ha[i].g = g; ha[i].l = (BYTE)l; ha[i].f = f;
    if (!belegt) {
        lt[l].irq = irq; lt[l].leer = 0; lt[l].frei = (BYTE)!(inp(m) & k); lt[l].alt = *vektor(irq); lt[l].an = 1;
        *vektor(irq) = isr[l]; outp(m, inp(m) & ~k);
        if (irq > 7) outp(0x21, inp(0x21) & ~4);
    } else if (lt[l].leer) { lt[l].leer = 0; if (*vektor(irq) == isr[l]) outp(m, inp(m) & ~k); }   /* war vielleicht gesperrt: neuer Versuch */
    flagszu(fl);
    return i + 1;
}
static void RDEXPORT t_irqaus(WORD nr)
{
    WORD fl;
    if (!nr || nr > 8 || !ha[nr - 1].f) return;
    t_gib(KN_IRQ, lt[ha[nr - 1].l].irq);
    fl = flagsaus();
    ha[nr - 1].f = 0; loesen(ha[nr - 1].l, 0);    /* der letzte: Leitung wie vorgefunden */
    flagszu(fl);
}

/* ---- ISA-DMA ------------------------------------------------------------------------------------------------------ */
static WORD dman;                                 /* Kanaele, die wir in der Besitzliste haben */
static WORD RDEXPORT t_dmaan(WORD k, DWORD a, WORD n, WORD modus)
{
    static const BYTE pg[8] = { 0x87, 0x83, 0x81, 0x82, 0, 0x8B, 0x89, 0x8A };
    WORD b, w, fl, s;
    if (k > 7 || k == 4 || k == 0 || (k > 4 && (!(tab.bus & RDB_AT) || (n & 1) || (a & 1))) || !n || a + n > 0x1000000UL) return RD_ERR_NOTSUP;
    s = k > 4 ? 17 : 16; if (a >> s != (a + n - 1) >> s) return RD_ERR_NOTSUP;   /* Seite zu Ende: der Baustein zaehlt nicht weiter */
    if (!(dman >> k & 1)) { if (t_nimm("RD2", KN_DMA, k, 1, 0)) return RD_ERR_BUSY; dman |= 1 << k; }
    fl = flagsaus();                              /* das Byte-Flipflop teilen sich alle Kanaele */
    if (k > 4) {
        k -= 4; b = 0xC0 + (k << 2); w = (WORD)(a >> 1); n = (n >> 1) - 1;
        outp(0xD4, 4 | k); outp(0xD8, 0); outp(0xD6, modus | k);
        outp(b, (BYTE)w); outp(b, (BYTE)(w >> 8)); outp(pg[k + 4], (BYTE)(a >> 16) & 0xFE);
        outp(b + 2, (BYTE)n); outp(b + 2, (BYTE)(n >> 8)); outp(0xD4, k);
    } else {
        n--; b = k << 1;
        outp(0x0A, 4 | k); outp(0x0C, 0); outp(0x0B, modus | k);
        outp(b, (BYTE)a); outp(b, (BYTE)(a >> 8)); outp(pg[k], (BYTE)(a >> 16));
        outp(b + 1, (BYTE)n); outp(b + 1, (BYTE)(n >> 8)); outp(0x0A, k);
    }
    flagszu(fl);
    return 0;
}
static WORD RDEXPORT t_dmaaus(WORD k)
{
    WORD r, fl, p;
    if (k > 7 || k == 4 || k == 0 || (k > 4 && !(tab.bus & RDB_AT))) return 0;
    fl = flagsaus();
    if (k > 4) { outp(0xD4, k); outp(0xD8, 0); p = 0xC2 + ((k - 4) << 2); } else { outp(0x0A, 4 | k); outp(0x0C, 0); p = (k << 1) + 1; }
    r = (WORD)inp(p); r |= (WORD)inp(p) << 8;
    flagszu(fl); if (dman >> k & 1) { dman &= ~(1 << k); t_gib(KN_DMA, k); }
    r++;                                          /* fertig: der Zaehler steht auf FFFFh */
    return k > 4 ? r << 1 : r;
}

/* ---- Zeit --------------------------------------------------------------------------------------------------------- */
static WORD jems = 1000;                          /* Schleifen je Millisekunde */
void schleife(WORD n);                            /* Portzugriffe bremsen auch schnelle Rechner auf Bustakt */
#pragma aux schleife = "l1: in al,61h" "dec cx" "jnz l1" parm [cx] modify [ax]
static void RDEXPORT t_warte(WORD us)
{
    DWORD n = (DWORD)us * jems / 1000 + 1;
    while (n > 0xFFFF) { schleife(0xFFFF); n -= 0xFFFF; }
    schleife((WORD)n);
}
static void eichen(void)                          /* an zwei RD2-Takten (je 6,87 ms); der hoechste von drei Werten, dazu ein Viertel */
{
    DWORD t; WORD i, best = 0; DWORD z;
    for (i = 0; i < 3; i++) {
        t = TaktCount(); while (TaktCount() == t) ;
        t = TaktCount(); z = 0; while (TaktCount() - t < 2) { schleife(16); z += 16; }
        z = z * 10 / 137; if (z > 50000UL) z = 50000UL; if ((WORD)z > best) best = (WORD)z;
    }
    jems = best + (best >> 2) + 1;
}

/* ---- PCI ----------------------------------------------------------------------------------------------------------- */
void pcis(WORD ort, WORD reg, WORD v);
#pragma aux pcis = "push bp" "mov ax,0B10Ch" "int 1Ah" "pop bp" parm [bx] [di] [cx] modify [ax bx cx dx si di es]
static WORD RDEXPORT t_pcilies(WORD ort, WORD reg) { return (tab.bus & RDB_PCI) ? pciw(ort, reg) : 0xFFFF; }
/* Karten, die selbst in den Speicher schreiben (Befehlsregister Bit 2, 28.12.2026): Strg+Alt+Entf ruft kein done(), das BIOS faengt gleich von vorn an.
 * Solange eine Karte den Bus hat, haengt RDTREIB deshalb am INT 9 und nimmt ihn ihr vorher, sonst schreibt sie dem naechsten System in den Speicher */
static WORD mst[2]; static VEK alt9; static BYTE an9;      /* mst: ort + 1, hoechstens zwei Karten; an9: haengt am INT 9 */
#define VEK9 (*(VEK __far *)MK_FP(0, 9 * 4))
static void bus9(WORD w) { WORD i; for (i = 0; i < 2; i++) if (mst[i]) pcis(mst[i] - 1, 4, pciw(mst[i] - 1, 4) & ~4 | w); }
static void __interrupt __far isr9(void)
{
    BYTE c, k = 0;
    if ((*(BYTE FAR *)MK_FP(0x40, 0x17) & 12) == 12) { c = (BYTE)inp(0x60); k = (BYTE)(c == 0x53 || c == 0xE0); }   /* E0: manche 8042 geben beim zweiten Lesen schon das 53 dahinter heraus */
    if (k) bus9(0);
    alt9();
    if (k) bus9(4);                               /* war doch kein Neustart */
}
static void aus9(BYTE hart) { if (an9 && (hart || (!(mst[0] | mst[1]) && VEK9 == isr9))) { VEK9 = alt9; an9 = 0; } }   /* wie loesen() */
static void RDEXPORT t_pcischr(WORD ort, WORD reg, WORD v)
{
    WORD i, k = 1, fl;
    if (!(tab.bus & RDB_PCI)) return;
    fl = flagsaus();
    if (reg == 4) {
        for (i = 0; i < 2; i++) { if (mst[i] == ort + 1) mst[i] = 0; if (!mst[i]) k = i; }
        if (v & 4) { mst[k] = ort + 1; if (!an9) { alt9 = VEK9; VEK9 = isr9; an9 = 1; } }
    }
    pcis(ort, reg, v); aus9(0); flagszu(fl);
}
static WORD RDEXPORT t_pcisuche(WORD hst, WORD ger, WORD nr, RDPCI FAR *g)
{
    WORD ort = 0xFFFF, i;
    if (!(tab.bus & RDB_PCI)) return RD_ERR_NOTFOUND;
    pci_nb = pci_da();
    while ((ort = pci_weiter(ort)) != 0xFFFF) {
        if (pciw(ort, 0) != hst || pciw(ort, 2) != ger || nr--) continue;
        g->ort = ort; g->hst = hst; g->ger = ger; g->klasse = pciw(ort, 0x0A);
        i = pciw(ort, 0x3C) & 0xFF; g->irq = i < 16 ? i : 0;
        for (i = 0; i < 6; i++) g->bar[i] = pciw(ort, 0x10 + 4 * i) | (DWORD)pciw(ort, 0x12 + 4 * i) << 16;
        return 0;
    }
    return RD_ERR_NOTFOUND;
}

/* ---- Laden ------------------------------------------------------------------------------------------------------------ */
static HMOD selbst;
static DRVHEAD FAR * RDEXPORT t_Laden(LPCSTR datei, WORD typ)
{
    HMOD m; FARPROC p; DRVHEAD FAR *t; WORD i, e = 0;
    for (i = 0; i < 4 && ge[i].m; i++) ;
    if (i == 4) { SetLastError(RD_ERR_FULL); return 0; }
    if (!selbst) selbst = ModLoad("RDTREIB.MOD");   /* bis zum Ende von RD2 geladen bleiben: Treiber halten Zeiger hierher, und t_Ende muss laufen */
    if (!(m = ModLoad(datei))) return 0;
    p = ModProc(m, 1); t = p ? (DRVHEAD FAR *)((void FAR * (RDAPI *)(void))p)() : 0;
    if (!t || t->sig[0] != 'R' || t->sig[1] != 'D' || t->sig[2] != 'R' || t->sig[3] != 'V' || t->typ != typ) e = RD_ERR_FORMAT;
    else if ((p = ModProc(m, 4)) != 0) e = ((DRVDIENST)p)(&tab);
    if (e) { ModFree(m); SetLastError(e); return 0; }
    ge[i].m = m; ge[i].t = t; SetLastError(0);
    return t;
}
static void RDEXPORT t_Frei(DRVHEAD FAR *t)
{
    WORD i;
    if (!t) return;
    for (i = 0; i < 8; i++) if (ha[i].f && FP_SEG(ha[i].f) == FP_SEG(t->init)) t_irqaus(i + 1);   /* vergessene Leitungen des Treibers */
    for (i = 0; i < 4; i++) if (ge[i].m && ge[i].t == t) { ModFree(ge[i].m); ge[i].m = 0; return; }
}
static void RDEXPORT t_Ende(void)                 /* RD2 endet: vergessene Leitungen zurueck, sonst zeigt der Vektor auf freien Speicher */
{
    WORD i, fl; for (i = 1; i <= 8; i++) t_irqaus(i);
    fl = flagsaus(); for (i = 0; i < 4; i++) loesen(i, 1); aus9(1); flagszu(fl);
}
static RDDIENST tab = { { 'R', 'D', 'D', 'I' }, 0x0101, sizeof(RDDIENST), 0, 0,
    t_puffer, t_pufrei, t_irqan, t_irqaus, t_dmaan, t_dmaaus, t_warte, t_pcisuche, t_pcilies, t_pcischr, t_nimm, t_gib };
static struct { WORD n; FARPROC f[3]; } ext = { 3, { (FARPROC)t_Ende, (FARPROC)t_Laden, (FARPROC)t_Frei } };
void FAR * RDAPI RdModInit(void)
{
    static SYSINFO si; BYTE m = *(BYTE FAR *)MK_FP(0xFFFF, 0x0E);   /* Modellbyte: FFh PC, FEh/FBh XT, FDh PCjr, F9h Convertible */
    KernInfo(&si); tab.cpu = si.cpu;
    if (si.cpu >= CPU_286 && m != 0xFF && m != 0xFE && m != 0xFB && m != 0xFD && m != 0xF9) tab.bus |= RDB_AT;
    if (si.cpu >= CPU_386 && (pci_nb = pci_da()) != 0 && pci_weiter(0xFFFF) != 0xFFFF) tab.bus |= RDB_PCI;   /* manches BIOS meldet PCI auch ohne */
    if (si.cpu >= CPU_386 && d700() & 0x20) liste = 1;
    eichen();
    return &ext;
}
