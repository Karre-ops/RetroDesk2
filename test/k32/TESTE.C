/* TESTE.C - Kerntreiber zum Pruefen der Schnittstelle 1.4 (sdk/RD2K32.H, test/treiber32.sh): ende(), takt(), DMA-Puffer, ISA-DMA, Leitung ohne
 * Besitzer. INT 2Fh AH=DEh. Auch mit einem Kern der Fassung 1.1 ladbar, ende und takt fehlen dann.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
static const KDIENST *d; static volatile u32 takte, zweite, leer3; static int l3;
static void __cdecl takt(void *g) { ++*(volatile u32 *)g; }
static int __cdecl nie(void *g) { (void)g; leer3++; return 0; }
static void __cdecl ende(void *g, u32 art) { d->luft(1000); d->melde("TESTE: ende %u, %x\n", art, (u32)g); }
static u32 puffer(void)                           /* ISA-Puffer verschiedener Groesse, mit verschobenem Anfang; 0 = alle richtig */
{
    static const u32 gr[6] = { 40000, 65536, 61440, 33000, 65536, 4096 }; void *v[6], *f[3]; u32 i, k, bus, e = 0;
    for (k = 0; k < 3; k++) {
        f[k] = d->hol(4096 + k * 20480);
        for (i = 0; i < 6; i++) { v[i] = d->puffer(gr[i], &bus, KP_ISA); if (!v[i]) e |= 1; else if (bus >> 16 != (bus + gr[i] - 1) >> 16 || bus + gr[i] > 0x1000000UL) e |= 2; }
        for (i = 0; i < 6; i++) d->frei(v[i]);
    }
    for (k = 0; k < 3; k++) d->frei(f[k]); if (d->puffer(65537UL, &bus, KP_ISA)) e |= 4;
    return e;
}
static u32 dma(void)                              /* Kanal 1 und 5 gestellt, das Geraet beginnt nie: alles muss noch fehlen */
{
    u32 bus, e = 0; void *p = d->puffer(65536UL, &bus, KP_ISA); if (!p) return 1;
    if (d->dmaan(1, bus, 65536UL, 0x48) || d->dmaaus(1) != 65536UL) e |= 2; if (d->dmaan(1, bus, 5000, 0x48) || d->dmaaus(1) != 5000) e |= 4;
    if (d->dmaan(5, bus, 65536UL, 0x48) || d->dmaaus(5) != 65536UL) e |= 8; d->frei(p); return e;
}
/* ---- 1.3: Uhr, Nacharbeit, Zeitgeber, kleine Stuecke. Ergebnisse als Doppelworte nach ES:DI ---- */
u32 fl_(void); u32 sp_(void);
#pragma aux fl_ = "pushfd" "pop eax" value [eax];
#pragma aux sp_ = "mov eax,esp" value [eax];
static KNACH na, nb, ns; static KZEIT ze, zw, zs, zn; static volatile u32 nlauf, ndrin, nmax, nif, nirq, nsp, irqs, ein3, ze1, zwn, zsn, zerr, zwt[4], nself, kleinirq; static u32 zstart, oirq;
static int __cdecl irqn(void *g) { (void)g; irqs++; if (ndrin) nirq++; if (oirq) { oirq = 0; kleinirq = (u32)d->klein(700); } if (!d->einreihen(&na)) ein3++; return 1; }
static void __cdecl nach(void *g)                 /* loest selbst einen IRQ aus: der muss hineinkommen, sie selbst aber nicht noch einmal */
{
    u32 i = irqs; (void)g; if (++ndrin > nmax) nmax = ndrin; nlauf++; if (fl_() & 0x200) nif++; nsp = sp_();
    if (nlauf < 50) { kd_out8(0x2F9, 0); d->warte(200); kd_out8(0x2F9, 2); d->warte(300); if (irqs == i) nself++; }
    ndrin--;
}
static void __cdecl nachz(void *g) { ++*(volatile u32 *)g; }
static void __cdecl selbst(void *g) { ++*(volatile u32 *)g; d->einreihen(&ns); }
static void __cdecl zein(void *g) { (void)g; ze1 = d->us() - zstart; if (d->zeitauswarten(&zw) != -1) zerr |= 1; if (!(fl_() & 0x200)) zerr |= 2; }
static void __cdecl zwied(void *g) { (void)g; if (++zwn == 10 && d->zeitaus(&zw) != 1) zerr |= 4; }
static void __cdecl zselbst(void *g) { (void)g; if (++zsn < 5) d->zeitan(&zs, 100, 0); }
static u32 kleine(void)
{
    static u8 *p[300]; static const u16 gr[10] = { 1, 32, 33, 100, 200, 256, 440, 700, 1300, 2016 }; u32 i, j, e = 0, n; void *v;
    for (i = 0; i < 300; i++) { n = gr[i % 10]; if (!(p[i] = (u8 *)d->klein(n))) return 1; if ((u32)p[i] & 31) e |= 2; for (j = 0; j < n; j++) if (p[i][j]) e |= 4; for (j = 0; j < n; j++) p[i][j] = (u8)(i + j); }
    for (i = 0; i < 300; i++) for (n = gr[i % 10], j = 0; j < n; j++) if (p[i][j] != (u8)(i + j)) e |= 8;
    for (i = 0; i < 300; i += 2) d->frei(p[i]); for (i = 0; i < 300; i += 2) { n = gr[i % 10]; p[i] = (u8 *)d->klein(n); if (!p[i]) return 16; for (j = 0; j < n; j++) if (p[i][j]) e |= 4; }
    for (i = 1; i < 300; i += 2) for (n = gr[i % 10], j = 0; j < n; j++) if (p[i][j] != (u8)(i + j)) e |= 8;
    for (i = 0; i < 300; i++) if (i != 200) d->frei(p[i]); p[1] = (u8 *)d->klein(20); d->frei(p[1]); d->frei(p[1]); d->frei(p[200] + 8); d->frei(p[200]);   /* zweimal frei und mitten hinein: gemeldet, sonst folgenlos */
    if (d->klein(0)) e |= 32; v = d->klein(5000); if (!v || (u32)v & 4095) e |= 64; d->frei(v); return e;
}
static void neu(KREGS *r)
{
    u32 *z = (u32 *)r->esdi, i, a, b, e = 0; int l;
    switch (r->ax & 0xFF) {
    case 0x10: z[0] = d->ms(); z[1] = d->us(); break;
    case 0x11: for (a = d->us(), i = 0; i < 20000; i++) { b = d->us(); if (b - a & 0x80000000UL) e++; if (b - a > z[1] && i) z[1] = b - a; a = b; } z[0] = e; break;
    case 0x12: na.f = nach; kd_out8(0x2FB, 3); kd_out8(0x2FC, 8); kd_out8(0x2F9, 0); if (!(l = d->irqan(3, irqn, 0, 0))) { z[0] = 0; break; }
        kd_out8(0x2F9, 2); d->luft(200000UL); kd_out8(0x2F9, 0); d->irqaus(l); z[0] = nlauf; z[1] = nmax; z[2] = nif; z[3] = nirq; z[4] = nself; z[5] = nsp - sp_() + 0x4000 < 0x8000; z[6] = irqs; break;
    case 0x13: nb.f = nachz; nb.g = (void *)&z[1]; z[0] = z[1] = z[2] = z[3] = 0; d->einreihen(&nb); z[0] = z[1]; d->nachhalt(1); d->nachhalt(1); d->einreihen(&nb); z[2] = d->einreihen(&nb); d->luft(120000UL); d->nachhalt(0); z[3] = z[1]; d->nachhalt(0); z[4] = z[1];
        d->nachhalt(1); d->einreihen(&nb); z[5] = d->nachaus(&nb); d->nachhalt(0); z[6] = z[1]; break;
    case 0x14: ze.f = zein; zw.f = zwied; zs.f = zselbst; zn.f = nachz; zn.g = (void *)&zwt[0]; zstart = d->us(); d->zeitan(&ze, 500, 0); d->zeitan(&zw, 100, 100); d->zeitan(&zs, 100, 0); d->zeitan(&zn, 300, 0); z[0] = d->zeitauswarten(&zn); z[1] = d->zeitauswarten(&zn); break;
    case 0x15: z[0] = ze1; z[1] = zwn; z[2] = zsn; z[3] = zerr; z[4] = zwt[0]; z[5] = d->zeitaus(&ze); break;
    case 0x16: z[0] = kleine(); break;
    case 0x17: ns.f = selbst; ns.g = (void *)&zwt[1]; zwt[1] = 0; d->einreihen(&ns); z[0] = zwt[1]; d->luft(500000UL); z[1] = zwt[1]; z[2] = d->nachaus(&ns); break;   /* reiht sich ewig ein: einmal je Interrupt, der Rechner bleibt bedienbar */
    }
    r->cf = 0; r->ax = 0;
}
/* ---- 1.4: Besitzliste. Ergebnisse als Bitmuster (0 = alles richtig) oder wie der Dienst sie meldet ---- */
static u32 besitz(void)
{
    u32 e = 0; if (d->nimm(KN_PORT, 0x280, 16, 0)) e |= 1; if (d->nimm(KN_PORT, 0x280, 16, 0)) e |= 2; if (d->nimm(KN_PORT, 0x288, 4, 0) != 1) e |= 4;
    if (d->nimm(KN_PORT, 0x290, 1, 0) || d->nimm(KN_PORT, 0x27F, 1, 0)) e |= 8; if (d->nimm(KN_PORT, 0x60, 1, 0) != 1 || d->nimm(KN_PORT, 0xCF0, 16, 0) != 1 || d->nimm(KN_DMA, 2, 1, 0) != 1 || d->nimm(KN_IRQ, 0, 1, 0) != 1) e |= 16;
    if (d->nimm(KN_PORT, 0xFFF8, 16, 0) != 2 || d->nimm(KN_PORT, 0x280, 0, 0) != 2 || d->nimm(9, 1, 1, 0) != 2 || d->nimm(KN_IRQ, 16, 1, 0) != 2 || d->nimm(KN_SPEICHER, 0xFFFFF000UL, 0x2000, 0) != 2) e |= 32;
    if (d->nimm(KN_SPEICHER, 0x200000UL, 4096, 0) != 1 || d->nimm(KN_SPEICHER, 0x9F000UL, 0x2000, 0) != 1) e |= 64; if (d->nimm(KN_SPEICHER, 0xD0000UL, 0x1000, KN_TEILEN) || d->nimm(KN_SPEICHER, 0xFE000000UL, 0x1000, 0)) e |= 128;
    d->gib(KN_PORT, 0x280); if (d->nimm(KN_PORT, 0x288, 4, 0)) e |= 256; d->gib(KN_PORT, 0x288); d->gib(KN_PORT, 0x290); d->gib(KN_PORT, 0x27F); d->gib(KN_SPEICHER, 0xD0000UL); d->gib(KN_SPEICHER, 0xFE000000UL); d->gib(KN_PORT, 0x300);   /* 300h gehoert ihm nicht */
    return e;
}
static u32 dbus; static void *dpuf;
static void bes(KREGS *r)
{
    switch (r->ax & 0xFF) {
    case 0x20: r->ax = (u16)besitz(); break;
    case 0x21: r->ax = (u16)d->nimm(r->cx, r->bx, r->dx, 0); break;
    case 0x22: d->gib(r->cx, r->bx); r->ax = 0; break;
    case 0x23: if (!dpuf) dpuf = d->puffer(4096, &dbus, KP_ISA); r->ax = (u16)d->dmaan(1, dbus, 4096, 0x48); break;
    case 0x24: r->ax = (u16)d->dmaaus(1); break;
    }
    r->cf = 0;
}
static void __cdecl dienst(KREGS *r)
{
    if ((r->ax & 0xF0) == 0x10) { if (KD_HAT(d, klein)) neu(r); else { r->ax = 1; r->cf = 1; } return; }
    if ((r->ax & 0xF0) == 0x20) { if (KD_HAT(d, gib)) bes(r); else { r->ax = 1; r->cf = 1; } return; }
    switch (r->ax & 0xFF) {
    case 0: r->ax = 0x5445; r->bx = (u16)takte; r->cx = (u16)zweite; r->dx = (u16)leer3; break;
    case 1: r->ax = (u16)puffer(); break;
    case 2: r->ax = (u16)dma(); break;
    case 3: r->ax = (u16)(l3 = d->irqan(3, nie, 0, 0)); break;
    case 4: d->irqaus(l3); break;
    case 5: r->ax = (u16)(KD_HAT(d, takt) ? d->takt(takt, (void *)&zweite, 0) : 99); break;   /* den zweiten abmelden */
    default: r->ax = 1; r->cf = 1; return;
    }
    r->cf = 0;
}
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    int e = 0; d = k; if (d->fassung >> 8 != 1 || !KD_HAT(d, dienst2f)) return 1; d->melde("TESTE: Start\n");
    if (*z == 'F' && KD_HAT(d, klein)) {          /* meldet alles an und scheitert: der Kern muss es wieder abmelden */
        zn.f = nachz; zn.g = (void *)&zwt[0]; d->zeitan(&zn, 50, 50); d->nachhalt(1); ns.f = selbst; ns.g = (void *)&zwt[1]; d->einreihen(&ns); if (KD_NIMM(d, KN_PORT, 0x2D0, 8, 0)) return 7; if (!d->klein(100) || !d->klein(1000)) return 8; return 9;
    }
    if (d->dienst2f(0xDE, dienst)) return 2;
    if (KD_HAT(d, takt)) { e = d->ende(ende, (void *)0x1234) | d->takt(takt, (void *)&takte, 55) | d->takt(takt, (void *)&zweite, 1000); d->melde("TESTE: ende und takt angemeldet, %d\n", e); }
    return e ? 3 : 0;
}
