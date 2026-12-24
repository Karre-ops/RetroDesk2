/* V86.C - V86-Monitor: Ausnahmen, Interrupts, privilegierte Befehle, BIOS-Aufrufe des Kerns (docs/KERN32.md)
 *
 * Die erste V86-Aufgabe laeuft mit IOPL 3: CLI, STI, PUSHF, POPF und IRET kosten nichts und wirken wirklich. INT n, HLT und
 * die Systembefehle loesen #GP aus. Ein Interrupt trifft daher nur dann ein, wenn die Aufgabe ihn zulaesst, und kann sofort an ihren
 * Vektor weitergereicht werden; EOI gibt wie immer der Behandler im unteren Speicher. */
#include "K.H"
u16 bioscs[256], biosip[256];
static u32 offen;                                 /* waehrend des Kerns eingetroffene IRQs, Bit = Nummer */
static FRAME *rueck[VSTUFEN]; static int stufe;
static u32 basesp0, basgo;                        /* unterste Ebene: tss.esp0 und go_esp */

static const u8 snr[S_ZAHL] = { 0, 0x20, 0x21, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2F, 0x15, 0x13, 0, 0x19, 0, 0, 0, 0, 0, 0 };

static void push(FRAME *f, u16 w) { *(u16 *)&f->esp -= 2; W(LIN(f->ss, f->esp)) = w; }
static void ivt(u8 n, u16 seg, u16 off) { W(n * 4UL) = off; W(n * 4UL + 2) = seg; }
void setcf(FRAME *f, int an) { u8 *p = LIN(f->ss, (u16)f->esp + 4); if (an) W(p) |= F_CF; else W(p) &= ~F_CF; }
void fclr(FRAME *r) { kset(r, 0, sizeof *r); }

static void springe(FRAME *f, u8 n)               /* wie der Prozessor im Realmodus */
{
    push(f, (u16)f->fl); push(f, (u16)f->cs); push(f, (u16)f->eip);
    f->fl &= ~(u32)(F_IF | F_TF);
    f->eip = W(n * 4UL); f->cs = W(n * 4UL + 2);
}
static u8 irqvek(int i) { return (u8)(i < 8 ? 8 + i : 0x68 + i); }

/* BIOS- oder Treiberfunktion im V86-Modus rufen; r: Register hin und zurueck (fl: Flags zurueck, ds/es Segmente) */
void v86_ruf(u16 cs, u16 ip, FRAME *r, int mitfl, u8 *kop, u32 n)
{
    FRAME f;
    if (stufe >= VSTUFEN) panik("BIOS-Aufrufe zu tief geschachtelt", r);
    f = *r;
    f.kgs = f.kfs = f.kes = f.kds = 0;
    if (!(u16)r->ss && !(u16)r->esp) { f.ss = VSTAPEL >> 4; f.esp = (u32)(stufe + 1) * VSTGR; }
    while (n) { n--; push(&f, W(kop + n * 2)); }
    f.fl = F_VM | 0x3002 | F_IF;
    if (mitfl) push(&f, F_IF | 0x3002);
    push(&f, STUBS >> 4); push(&f, S_RET * 4);
    f.fl &= ~(u32)F_IF; f.cs = cs; f.eip = ip;
    rueck[stufe++] = r;
    v86_go(&f);
}
#define ruf(cs, ip, r) v86_ruf(cs, ip, r, 1, 0, 0)
int v86_stufe(void) { return stufe; }
void k_ebene(EBENE *e) { e->stufe = (u8)stufe; e->tief = (u8)dpmi_tief(&e->pmsp); e->esp0 = tss[1]; e->go = go_esp; }
int k_tiefer(const EBENE *e) { return tss[1] != e->esp0; }
void k_basis(FRAME *f, const EBENE *e)            /* geschachtelte Aufrufe oberhalb von e verwerfen (0: alle), f dort fortsetzen */
{
    FRAME k = *f, *z; u32 sp = e ? e->esp0 : basesp0, go = e ? e->go : basgo;
    z = (FRAME *)(sp - 76);                       /* dort legt der Prozessor den Rahmen selbst ab; darueber 16 Bytes fuer V86-Segmente */
    stufe = e ? e->stufe : 0; dpmi_setz(e ? e->tief : 0, e ? e->pmsp : 0); d_eigen = d_wechsel = 0;
    *(u8 *)(INDOS - 1) = 0; *(u8 *)INDOS = e ? e->indos : 0; tss[1] = sp; go_esp = go; *z = k; k_ret(z);
}
static void liefern(void)                         /* aufgelaufene IRQs jetzt abarbeiten */
{
    int i; FRAME r;
    while (offen) {
        for (i = 0; !(offen >> i & 1); i++) ;
        offen &= ~(1UL << i); fclr(&r);
        r.fl = F_VM; if (dpmi_irq(&r, irqvek(i))) continue;
        fclr(&r); ruf(W(irqvek(i) * 4UL + 2), W(irqvek(i) * 4UL), &r);
    }
}
void v86_int(u8 nr, FRAME *r) { liefern(); ruf(W(nr * 4UL + 2), W(nr * 4UL), r); }
void v86_wait(void) { if (!offen) k_idle(); liefern(); }   /* Leerlauf im Kern */

static void weiter(FRAME *f, u8 nr) { f->cs = bioscs[nr]; f->eip = biosip[nr]; }   /* an den vorherigen Vektor */
static void dienst(FRAME *f, u32 n)
{
    u8 *indos = (u8 *)INDOS;
    switch (n) {
    case S_RET: {
        FRAME *r = rueck[--stufe]; u32 fl = f->fl;
        r->eax = f->eax; r->ebx = f->ebx; r->ecx = f->ecx; r->edx = f->edx; r->esi = f->esi; r->edi = f->edi; r->ebp = f->ebp;
        r->ds = f->ds; r->es = f->es; r->fl = fl; v86_exit();
    }
    case S_20: f->eip++; int20(f); return;
    case S_21: f->eip++; ++*indos; int21(f); if (*indos) --*indos; return;
    case S_25: case S_26: f->eip++; int2526(f, n == S_26); return;
    case S_27: f->eip++; int27(f); return;
    case S_28: f->eip++; return;
    case S_29: { FRAME r; f->eip++; fclr(&r); r.eax = 0x0E00 | AL(f); r.ebx = 7; v86_int(0x10, &r); return; }
    case S_2F: f->eip++; int2f(f); return;
    case S_15: if (int15(f)) f->eip++; else weiter(f, 0x15); return;
    case S_13:
        if (kdrv_platte(DL(f)) && !d_eigen) { int s = AH(f) == 3 || AH(f) == 0x43; fat_bios13(DL(f), 0); f->eip++; kdrv_13(f); if (s) fat_bios13(DL(f), 1); return; }
        if (!d_eigen) fat_bios13(DL(f), AH(f) == 3 || AH(f) == 5 || AH(f) == 0x43 || AH(f) == 0x0B ? 1 : AH(f) == 2 || AH(f) == 4 ? 2 : 0);
        weiter(f, 0x13); return;
    case S_XMS: f->eip++; xms_ruf(f); return;
    case S_NEXT: dos_next(f); return;
    case S_LAND: f->eip++; landruf(f); return;
    case S_DPMI: dpmi_start(f); return;
    case S_R2P: dpmi_roh(f); return;
    case S_RMSAVE: f->eip++; return;
    case S_19: fat_flush(-1); kputs("K32: Neustart\n"); W(0x472) = 0x1234;
        for (;;) { k_outb(0x64, 0xFE); k_idle(); }
    }
    panik("unbekannter Dienst", f);
}

static int befehl(FRAME *f)                       /* #GP aus dem V86-Modus; 0 = unbekannt */
{
    u8 *p = LIN(f->cs, f->eip), *a = p; u32 lin = (u32)p; int gross = 0; u32 *r;
    if (*p == 0xCD) { *(u16 *)&f->eip += 2; if ((p[1] == 0x1C || p[1] == 0x23 || p[1] == 0x24) && dpmi_irq(f, p[1])) return 1; springe(f, p[1]); return 1; }
    if (*p == 0xF4) {
        if (lin >= STUBS && lin < STUBS + S_ZAHL * 4) { dienst(f, (lin - STUBS) >> 2); return 1; }
        if (lin >= CBSTUB && lin < CBSTUB + 16) { dpmi_cb(f, lin - CBSTUB); return 1; }
        *(u16 *)&f->eip += 1; k_idle(); return 1;
    }
    for (;; p++) { if (*p == 0x66) gross = 1; else if (*p != 0x67 && *p != 0x2E && *p != 0x36 && *p != 0x3E && *p != 0x26 && *p != 0x64 && *p != 0x65 && *p != 0xF2 && *p != 0xF3) break; }
    switch (*p) {
    case 0xCC: f->eip += p + 1 - a; springe(f, 3); return 1;
    case 0xCE: f->eip += p + 1 - a; springe(f, 4); return 1;
    case 0xCF: {                                  /* IRETD */
        u8 *s = LIN(f->ss, f->esp); if (!gross) return 0;
        f->eip = D(s) & 0xFFFF; f->cs = W(s + 4); f->fl = (D(s + 8) & 0xCFFF) | F_VM | 0x3002; *(u16 *)&f->esp += 12; return 1;
    }
    case 0x0F:
        if (p[1] == 6) { k_clts(); f->eip += p + 2 - a; return 1; }
        if (p[1] == 8 || p[1] == 9) { f->eip += p + 2 - a; return 1; }   /* INVD, WBINVD */
        if ((p[1] == 0x20 || p[1] == 0x22) && (p[2] & 0xC0) == 0xC0) {   /* MOV Reg,CRn: Realmodus vorspielen; schreiben ohne Wirkung */
            static const u8 lage[8] = { 11, 10, 9, 8, 7, 6, 5, 4 }; u32 v = 0;   /* eax ecx edx ebx esp ebp esi edi im FRAME */
            r = (u32 *)f + lage[p[2] & 7];
            if (p[1] == 0x20) { if (!(p[2] & 0x38)) v = k_cr0() & 0x7FFFFFFEUL; *r = v; }
            f->eip += p + 3 - a; return 1;
        }
    }
    return 0;
}

void trap(FRAME *f)
{
    u32 v = f->vec; int i;
    if (!basesp0) { basesp0 = tss[1]; basgo = go_esp; }
    if (v >= 0x50) {
        i = v < 0x58 ? (int)v - 0x50 : (int)v - 0x68;
        if (!kdrv_irq(i)) offen |= 1UL << i;
    } else if (f->fl & F_VM) {
        if (v == 13) { if (!befehl(f)) panik("privilegierter Befehl", f); }
        else if (v == 14) panik("Seitenfehler", f);
        else if (v == 8 || (v >= 9 && v <= 12) || v > 16) panik("Ausnahme", f);
        else {
            if (v == 6) kprintf("K32: ungueltiger Befehl %x:%x\n", f->cs, f->eip);
            springe(f, (u8)v);
        }
    } else if (f->cs & 3) dpmi_trap(f);
    else panik("Ausnahme im Kern", f);
    while (offen && (f->cs & 3 || f->fl & F_VM) && (f->fl & F_IF)) {
        u8 n; for (i = 0; !(offen >> i & 1); i++) ;
        offen &= ~(1UL << i); n = irqvek(i);
        if (dpmi_irq(f, n)) continue;             /* Behandler im DPMI-Programm hat alles erledigt */
        if (f->fl & F_VM) { springe(f, n); break; }   /* der naechste folgt beim naechsten Eintritt */
        { FRAME r; fclr(&r); ruf(W(n * 4UL + 2), W(n * 4UL), &r); }
    }
    if (!(f->fl & F_VM) && f->cs & 3) dpmi_pruef(f);
}

void v86_init(void)
{
    u32 i; u8 *s = (u8 *)STUBS, m, m2;
    for (i = 0; i < 256; i++) { biosip[i] = W(i * 4); bioscs[i] = W(i * 4 + 2); }
    kset(s, 0xF4, 0x100);
    for (i = 0; i < S_ZAHL; i++) { s[i * 4] = 0xF4; s[i * 4 + 1] = (u8)(i == S_25 || i == S_26 || i == S_LAND || i >= S_DPMI ? 0xCB : 0xCF); }
    s[S_IRET * 4] = 0xCF;
    s[0x80] = 0xEB; s[0x81] = 3; s[0x82] = s[0x83] = s[0x84] = 0x90;   /* XMS-Einsprung 0060:0080, einhakbar nach XMS 3.0 */
    s[0x85] = 0xEA; W(s + 0x86) = S_XMS * 4; W(s + 0x88) = STUBS >> 4; s[S_XMS * 4 + 1] = 0xCB;
    for (i = 0; i < S_ZAHL; i++) if (snr[i]) ivt(snr[i], STUBS >> 4, (u16)(i * 4));
    ivt(0x22, STUBS >> 4, S_IRET * 4); ivt(0x23, STUBS >> 4, S_IRET * 4); ivt(0x24, STUBS >> 4, S_IRET * 4);
    for (i = 0x2A; i < 0x40; i++) if (i != 0x2F) ivt((u8)i, STUBS >> 4, S_IRET * 4);
    m = k_inb(0x21); m2 = k_inb(0xA1);            /* PIC 1 auf 50h, PIC 2 bleibt auf 70h */
    k_outb(0x20, 0x11); k_outb(0x21, 0x50); k_outb(0x21, 4); k_outb(0x21, 1); k_outb(0x21, m);
    k_outb(0xA0, 0x11); k_outb(0xA1, 0x70); k_outb(0xA1, 2); k_outb(0xA1, 1); k_outb(0xA1, m2);
    k_outb(0x70, 0); k_inb(0x71);                 /* NMI wieder an */
}
