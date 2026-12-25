/* V86.C - V86-Monitor: Ausnahmen, Interrupts, privilegierte Befehle, BIOS-Aufrufe des Kerns (docs/KERN32.md)
 *
 * Die erste V86-Aufgabe laeuft mit IOPL 3: CLI, STI, PUSHF, POPF und IRET kosten nichts und wirken wirklich. INT n, HLT und
 * die Systembefehle loesen #GP aus. Ein Interrupt trifft daher nur dann ein, wenn die Aufgabe ihn zulaesst, und kann sofort an ihren
 * Vektor weitergereicht werden; EOI gibt wie immer der Behandler im unteren Speicher. */
#include "K.H"
u16 bioscs[256], biosip[256];
static u32 offen;                                 /* waehrend des Kerns eingetroffene IRQs, Bit = Nummer */
static FRAME *rueck[VSTUFEN]; static int stufe; int v86_fest; const EBENE *fest_;
u8 im2f; static u8 lint;                          /* CD-Dienste (INT 2Fh AH=15h) laufen gerade: RDCD spricht selbst mit dem Anschluss; lint: letzter Softwareinterrupt des Programms */
u32 irq0;                                         /* Zeitgeberinterrupts seit dem Start: laufen weiter, auch wenn ein Programm die Uhr des BIOS anhaelt */
u8 i13da;                                         /* ein INT 13h ist im BIOS und noch nicht zurueck */
static u32 basesp0, basgo;                        /* unterste Ebene: tss.esp0 und go_esp */

static const u8 snr[S_ZAHL] = { 0, 0x20, 0x21, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2F, 0x15, 0x13, 0, 0x19, 0, 0, 0, 0, 0, 0, 0 };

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
static u32 reste;                                 /* Behandler, die ueber S_REST zurueckkommen */
static u8 irqvek(int i) { return (u8)(i < 8 ? 8 + i : 0x68 + i); }

static void zutief(u16 cs, u16 ip, FRAME *r) { FRAME f = *r; f.fl = F_VM; f.cs = cs; f.eip = ip; f.ss = 0; f.esp = 0; dos_sturz(&f, "Aufrufe zu tief geschachtelt", 0); }
/* BIOS- oder Treiberfunktion im V86-Modus rufen; r: Register hin und zurueck (fl: Flags zurueck, ds/es Segmente) */
void v86_ruf(u16 cs, u16 ip, FRAME *r, int mitfl, u8 *kop, u32 n)
{
    FRAME f; int cd = mitfl == 1 && AH(r) == 0x15 && ip == W(0x2F * 4) && cs == W(0x2F * 4 + 2);   /* CD-Dienst, den ein Schutzmodusprogramm ruft */
    if (stufe >= VSTUFEN) zutief(cs, ip, r);
    f = *r;
    f.kgs = f.kfs = f.kes = f.kds = 0;
    if (!(u16)r->ss && !(u16)r->esp) { f.ss = VSTAPEL >> 4; f.esp = (u32)(stufe + 1) * VSTGR; }
    while (n) { n--; push(&f, W(kop + n * 2)); }
    f.fl = F_VM | 0x3002 | F_IF;
    if (mitfl) push(&f, F_IF | 0x3002);
    push(&f, STUBS >> 4); push(&f, S_RET * 4);
    f.fl &= ~(u32)F_IF; f.cs = cs; f.eip = ip;
    rueck[stufe++] = r; if (cd) im2f++;
    v86_go(&f); if (cd && im2f) im2f--;
}
#define ruf(cs, ip, r) v86_ruf(cs, ip, r, 1, 0, 0)
int v86_stufe(void) { return stufe; }
void k_ebene(EBENE *e) { e->stufe = (u8)stufe; e->tief = (u8)dpmi_tief(&e->pmsp); e->esp0 = tss[1]; e->go = go_esp; e->eigen = d_eigen; e->wechsel = d_wechsel; e->ohnel = ohneleeren; e->fest = v86_fest; e->i24 = in24; e->i13 = i13da; e->indos = *(u8 *)INDOS; e->krit = *(u8 *)(INDOS - 1); }
int k_tiefer(const EBENE *e) { return tss[1] != e->esp0; }
void k_basis(FRAME *f, const EBENE *e)            /* geschachtelte Aufrufe oberhalb von e verwerfen (0: alle), f dort fortsetzen */
{
    FRAME k = *f, *z; u32 sp = e ? e->esp0 : basesp0, go = e ? e->go : basgo;
    z = (FRAME *)(sp - 76);                       /* dort legt der Prozessor den Rahmen selbst ab; darueber 16 Bytes fuer V86-Segmente */
    stufe = e ? e->stufe : 0; dpmi_setz(e ? e->tief : 0, e ? e->pmsp : 0); d_eigen = e ? e->eigen : 0; d_wechsel = e ? e->wechsel : 0; ohneleeren = e ? e->ohnel : 0; v86_fest = e ? e->fest : 0; in24 = 0; i13da = (u8)(e ? e->i13 : 0); im2f = 0;
    *(u8 *)(INDOS - 1) = 0; *(u8 *)INDOS = e ? e->indos : 0; fest_ = 0; tss[1] = sp; go_esp = go; *z = k; k_ret(z);
}
static int abgebr;                                /* der Behandler kam nicht zurueck, das EOI fehlt vielleicht */
void k_abbruch(const EBENE *e)                    /* als waere der Behandler fertig, den der wartende Treiber (Ebene e) zugelassen hat */
{
    while (D(go_esp + 4) != e->go) go_esp = D(go_esp + 4);   /* so legt v86_go den Stapel an */
    stufe = e->stufe; dpmi_setz(e->tief, e->pmsp); d_eigen = e->eigen; d_wechsel = e->wechsel; ohneleeren = e->ohnel; v86_fest = e->fest; in24 = e->i24; i13da = e->i13;
    *(u8 *)INDOS = e->indos; *(u8 *)(INDOS - 1) = e->krit; abgebr = 1; v86_exit();
}
static void eoi(int i)                            /* nur, wenn der PIC noch darauf wartet */
{
    u16 p = (u16)(i < 8 ? 0x20 : 0xA0); u8 r; k_outb(p, 0x0B); r = k_inb(p); k_outb(p, 0x0A);
    if (r >> (i & 7) & 1) k_outb(p, (u8)(0x60 | i & 7)); if (i > 7) eoi(2);
}
static void liefern(void)                         /* aufgelaufene IRQs jetzt abarbeiten */
{
    int i; FRAME r;
    while (offen) {
        for (i = 0; !(offen >> i & 1); i++) ;
        offen &= ~(1UL << i); fclr(&r);
        r.fl = F_VM; if (!dpmi_irq(&r, irqvek(i))) { fclr(&r); ruf(W(irqvek(i) * 4UL + 2), W(irqvek(i) * 4UL), &r); }
        if (abgebr) { abgebr = 0; eoi(i); }
    }
}
void v86_int(u8 nr, FRAME *r)
{
    EBENE s; const EBENE *alt = fest_; int i; if (stufe >= VSTUFEN) zutief(W(nr * 4UL + 2), W(nr * 4UL), r);   /* bevor fest_ auf eine Ebene zeigt, von der es noch keinen Aufruf gibt */
    if (d_eigen || v86_fest) { k_ebene(&s); fest_ = &s; }
    liefern(); ruf(W(nr * 4UL + 2), W(nr * 4UL), r); fest_ = alt;
    if (abgebr) { abgebr = 0; for (i = 0; i < 16; i++) eoi(i); r->fl |= F_CF; AH(r) = 0x20; }   /* das Programm endete mitten im Aufruf: gescheitert */
}
void v86_wait(void) { if (!offen) k_idle(); liefern(); if (fat_wart) v86_sammeln(1); }   /* Leerlauf im Kern */
void v86_luft(void) { k_fenster(); if (stufe < VSTUFEN - 1) liefern(); }   /* nur zustellen, was schon wartet */

/* Gesammeltes auf die Festplatten schreiben (FAT.C). Platten mit Treiber brauchen dafuer keinen Aufruf im V86-Modus und gehen darum fast immer; ueber
 * das BIOS nur, wenn es nicht selbst unterbrochen wurde und kein IRQ in Arbeit ist. Nie, waehrend das Dateisystem, ein INT 13h, ein Treiber
 * oder ein CD-Dienst mitten in der Arbeit ist, nicht beim Aufraeumen nach einem Absturz (das endet selbst mit Leeren) und nicht mehr nach panik() */
static u32 inarbeit(void) { u32 r; k_outb(0x20, 0x0B); r = k_inb(0x20); k_outb(0x20, 0x0A); k_outb(0xA0, 0x0B); r |= (u32)k_inb(0xA0) << 8; k_outb(0xA0, 0x0A); return r & ~4UL; }
static int frei_(int tief) { return !k_halt && !dos_raeumt && *(u8 *)INDOS <= tief && !*(u8 *)(INDOS - 1) && !i13da && !d_eigen && !im2f && !kdrv_wartet(0) && fat_reif(); }
void v86_sammeln(int tief)                        /* tief: so hoch darf InDOS stehen */
{
    if (!frei_(tief)) return;
    ++*(u8 *)INDOS; fat_faellig(1); if (fat_reif() && stufe < VSTUFEN - 2 && !inarbeit()) fat_faellig(0); --*(u8 *)INDOS;
}
static void takt(FRAME *f)                        /* IRQ 0 oder 1 wartet auf Zustellung an das Programm f: so kommt auch dran, wer nur rechnet */
{
    u32 o; if (!frei_(0) || inarbeit() & ~offen) return; /* in einem Behandler des Programms: spaeter */
    ++*(u8 *)INDOS; fat_faellig(1); --*(u8 *)INDOS;
    if (!fat_reif() || f->fl & F_VM && (u16)f->cs >= 0xC000 && lint != 0x16 || stufe >= VSTUFEN - 2) return;   /* im BIOS nur beim Warten auf eine Taste */
    if (offen & ~3UL) return;                     /* der Takt bekommt sein EOI hier, sonst erreichte das BIOS kein Platteninterrupt. Zugestellt wird er danach auf dem
                                                   * gewoehnlichen Weg: ein Behandler, der die Aufgabe wechselt, darf nicht geschachtelt im Kern laufen */
    o = offen; offen = 0; eoi(0); if (o & 2) eoi(1); v86_sammeln(0); offen |= o;
}
void v86_sichern(void)                            /* Neustart, Ausschalten, Halt */
{
    static u8 drin; int i; if (!fat_wart || drin || k_halt) return;
    drin = 1; for (i = 0; i < 8; i++) { k_outb(0xA0, 0x20); k_outb(0x20, 0x20); } ++*(u8 *)INDOS; fat_ende(); --*(u8 *)INDOS; drin = 0;
}

static void weiter(FRAME *f, u8 nr) { f->cs = bioscs[nr]; f->eip = biosip[nr]; }   /* an den vorherigen Vektor */
static void neustart(void) { i13da = 0; v86_sichern(); kputs("K32: Neustart\n"); W(0x472) = 0x1234; for (;;) { k_outb(0x64, 0xFE); k_idle(); } }
static void dienst(FRAME *f, u32 n)
{
    u8 *indos = (u8 *)INDOS;
    switch (n) {
    case S_RET: {
        const EBENE *e = dos_ebene(dos_psp()); FRAME *r; u32 fl = f->fl; if (!stufe || e && stufe <= e->stufe) break;   /* hierher fuehrte kein Aufruf des Kerns */
        r = rueck[--stufe];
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
    case S_15: if (AX(f) == 0x5307 && BX(f) == 1 && !d_eigen) v86_sichern();   /* APM: Rechner aus oder schlafen */
        if (int15(f)) f->eip++; else weiter(f, 0x15); return;
    case S_13: {
        int b = DL(f), a = AH(f), art = a == 3 || a == 5 || a == 0x43 || a == 0x0B ? 1 : a == 2 || a == 4 ? 2 : 0; u8 *s = LIN(f->ss, f->esp); u16 fl;
        if (kdrv_platte(b)) { fat_bios13(b, 0); f->eip++; kdrv_13(f); if (art == 1) fat_bios13(b, 1); return; }   /* der Treiber wartet nie mitten in einem Befehl */
        if (i13da) {                              /* das BIOS ist nicht wiedereintrittsfaehig: Behandler, die dazwischenkommen, abweisen; nicht, wenn es sich selbst ruft */
            if (W(s + 2) >= 0xC000) { weiter(f, 0x13); return; }
            f->eip++; AX(f) = 0x8000; setcf(f, 1); return;
        }
        if (!d_erwartet(f)) fat_bios13(b, art);
        fl = W(s + 4); push(f, fl); push(f, STUBS >> 4); push(f, S_13R * 4); i13da = 1; weiter(f, 0x13); return; }
    case S_13R: { u8 *s; if (!i13da) break; s = LIN(f->ss, f->esp); i13da = 0; f->eip = W(s); f->cs = W(s + 2); *(u16 *)&f->esp += 6; return; }   /* wie RETF 2: Flags vom BIOS */
    case S_2FR: { u8 *s = LIN(f->ss, f->esp); if (im2f) im2f--; f->eip = W(s); f->cs = W(s + 2); *(u16 *)&f->esp += 6; return; }
    case S_XMS: f->eip++; xms_ruf(f); return;
    case S_NEXT: if (dos_next(f)) return; break;
    case S_STURZ: dos_sturzende(f); return;
    case S_REST: { u8 *s; if (!reste) break; reste--; s = LIN(f->ss, f->esp); f->eip = W(s); f->cs = W(s + 2); f->fl = (W(s + 4) & 0xCFFF) | F_VM | 0x3002; *(u16 *)&f->esp += 6; return; }   /* wie IRET; trap() stellt jetzt den naechsten IRQ zu */
    case S_LAND: f->eip++; landruf(f); return;
    case S_DPMI: dpmi_start(f); return;
    case S_R2P: dpmi_roh(f); return;
    case S_RMSAVE: f->eip++; return;
    case S_19: neustart();
    }
    dos_sturz(f, "Sprung in den Kern", 0);
}

/* A20 bleibt fuer den Kern an. Gesperrt sind in der Port-Tabelle nur 92h (das Programm sieht seinen eigenen Wert) und 64h, der Rest geht
 * direkt. Am Tastaturcontroller schalten A20: D1h mit dem naechsten Byte an 60h (nur so lange ist auch 60h gesperrt), DDh und DFh sowie
 * F0h bis FFh als Impuls auf Bit 1. FEh (Neustart) bleibt, wie es ist */
static u8 p92 = 2, k60;
static void sperre60(int an) { u8 *t = (u8 *)tss + 104 + 0x60 / 8; k60 = (u8)an; *t = (u8)(an ? *t | 1 : *t & ~1); }
static void aus64(u8 v)
{
    if (k60) sperre60(0); if ((v & 0xFD) == 0xDD) { p92 = (u8)(v & 2); return; }
    if (v == 0xFE) v86_sichern(); if (v >= 0xF0) v |= 2; if (v == 0xD1) sperre60(1); k_outb(0x64, v);
}
static void port(FRAME *f, u32 p, int n, int aus)
{
    u8 *a = (u8 *)&f->eax; int i;
    for (i = 0; i < n; i++, p++) {
        if (aus && p == 0x64) aus64(a[i]);
        else if (aus && p == 0x60 && k60) { sperre60(0); p92 = (u8)(a[i] & 2); k_outb(0x60, (u8)(a[i] | 2)); }
        else if (p != 0x92) { if (aus) k_outb((u16)p, a[i]); else a[i] = k_inb((u16)p); }
        else if (aus) { if (a[i] & 1) v86_sichern(); p92 = (u8)(a[i] & 2); k_outb(0x92, (u8)(a[i] | 2)); }
        else a[i] = (u8)(k_inb(0x92) & ~2 | p92);
    }
}
static int befehl(FRAME *f)                       /* #GP aus dem V86-Modus; 0 = unbekannt */
{
    u8 *p = LIN(f->cs, f->eip), *a = p; u32 lin = (u32)p; int gross = 0; u32 *r;
    if (*p == 0xCD) { *(u16 *)&f->eip += 2; if ((p[1] == 0x1C || p[1] == 0x23 || p[1] == 0x24) && dpmi_irq(f, p[1])) return 1;
        if (f->fl & F_IF && p[1] != 0x1C && !(p[1] == 0x15 && (AH(f) & 0xFE) == 0x90)) lint = p[1];
        if (p[1] == 0x2F && AH(f) == 0x15) { push(f, (u16)f->fl); push(f, (u16)f->cs); push(f, (u16)f->eip); f->cs = STUBS >> 4; f->eip = S_2FR * 4; im2f++; }   /* kommt ueber S_2FR zurueck */
        springe(f, p[1]); return 1; }
    if (*p == 0xF4) {
        if (lin >= STUBS && lin < STUBS + S_ZAHL * 4) { dienst(f, (lin - STUBS) >> 2); return 1; }
        if (lin >= CBSTUB && lin < CBSTUB + 16) { dpmi_cb(f, lin - CBSTUB); return 1; }
        *(u16 *)&f->eip += 1; if (!offen || !(f->fl & F_IF)) k_idle(); return 1;
    }
    for (;; p++) { if (*p == 0x66) gross = 1; else if (*p != 0x67 && *p != 0x2E && *p != 0x36 && *p != 0x3E && *p != 0x26 && *p != 0x64 && *p != 0x65 && *p != 0xF2 && *p != 0xF3) break; }
    switch (*p) {
    case 0xE4: case 0xE5: case 0xE6: case 0xE7: port(f, p[1], *p & 1 ? gross ? 4 : 2 : 1, *p & 2); f->eip += p + 2 - a; return 1;
    case 0xEC: case 0xED: case 0xEE: case 0xEF: port(f, DX(f), *p & 1 ? gross ? 4 : 2 : 1, *p & 2); f->eip += p + 1 - a; return 1;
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
    u32 v = f->vec; int i, prog = f->cs & 3 || f->fl & F_VM;
    if (!basesp0) { basesp0 = tss[1]; basgo = go_esp; } if (f->cs & 3 && !(f->fl & F_VM)) dpmi_stand(f);
    if (v >= 0x50) {
        i = v < 0x58 ? (int)v - 0x50 : (int)v - 0x68;
        if (!i) irq0++; if (!kdrv_irq(i)) offen |= 1UL << i;
    } else if (f->fl & F_VM) {                    /* Fehler, fuer die niemand einen Behandler hat, beenden das Programm */
        if (v == 13 ? !befehl(f) : v >= 8 && v != 16 || (!v || v == 6 || v == 7) && W(v * 4) == biosip[v] && W(v * 4 + 2) == bioscs[v]) {
            if ((u16)f->cs == 0xF000 && W(0x472) == 0x1234 && !k_halt) neustart();   /* Strg+Alt+Entf: das BIOS faengt von vorn an, im V86-Modus kommt es nicht weit */
            dos_sturz(f, v == 13 ? "verbotener Befehl oder Zugriff" : !v ? "Division durch 0" : v == 6 ? "unbekannter Befehl" : v == 7 ? "kein Koprozessor" : v == 12 ? "Stapelfehler" : "Ausnahme", 0);
        } else if (v != 13) springe(f, (u8)v);
    } else if (f->cs & 3) dpmi_trap(f);
    else panik(v == 14 ? "Seitenfehler im Kern" : "Ausnahme im Kern", f);
    if (prog) dos_faellig(f);
    if (offen & 3 && fat_wart && prog && f->fl & F_IF) { takt(f); dos_faellig(f); }   /* das Leeren kann ein Absturz beendet haben */
    while (offen && prog && (f->fl & F_IF)) {
        u8 n; for (i = 0; !(offen >> i & 1); i++) ;
        offen &= ~(1UL << i); n = irqvek(i);
        if (dpmi_irq(f, n)) continue;             /* Behandler im DPMI-Programm hat alles erledigt */
        if (f->fl & F_VM) {                       /* wartet noch einer, kommt dieser Behandler ueber S_REST zurueck. Sonst stuende beim naechsten Eintritt oft schon wieder der Takt an, */
            if (offen) { push(f, (u16)f->fl); push(f, (u16)f->cs); push(f, (u16)f->eip); f->cs = STUBS >> 4; f->eip = S_REST * 4; f->fl &= ~(u32)(F_IF | F_TF); reste++; }
            springe(f, n); break;                 /* und wer nur mit HLT wartet, bekaeme den anderen nie */
        }
        { FRAME r; fclr(&r); ruf(W(n * 4UL + 2), W(n * 4UL), &r); }
    }
    if (prog && !(f->fl & F_VM)) dpmi_pruef(f);   /* auch CS mit Ring 0, das ein Programm auf den Stapel gelegt hat */
}

void v86_unten(void)
{
    u32 i; u8 *s = (u8 *)STUBS; kset(s, 0xF4, 0x100);
    for (i = 0; i < S_ZAHL; i++) s[i * 4 + 1] = (u8)(i == S_25 || i == S_26 || i == S_LAND || i >= S_DPMI && i != S_2FR ? 0xCB : 0xCF);
    s[S_IRET * 4] = 0xCF;
    s[0x80] = 0xEB; s[0x81] = 3; s[0x82] = s[0x83] = s[0x84] = 0x90;   /* XMS-Einsprung 0060:0080, einhakbar nach XMS 3.0 */
    s[0x85] = 0xEA; W(s + 0x86) = S_XMS * 4; W(s + 0x88) = STUBS >> 4; s[S_XMS * 4 + 1] = 0xCB;
}
static void pic(u8 m1, u8 m2)                     /* PIC 1 auf 50h, PIC 2 bleibt auf 70h */
{
    k_outb(0x20, 0x11); k_outb(0x21, 0x50); k_outb(0x21, 4); k_outb(0x21, 1); k_outb(0x21, m1);
    k_outb(0xA0, 0x11); k_outb(0xA1, 0x70); k_outb(0xA1, 2); k_outb(0xA1, 1); k_outb(0xA1, m2);
}
static int kbd(void) { u32 i; for (i = 0; i < 50000 && k_inb(0x64) & 2; i++) k_inb(0x61); return i < 50000; }   /* Tastaturcontroller nimmt etwas an */
void v86_stand(u8 m1, u8 m2)
{
    u32 i, d = kdrv_stand(); int c = -1; u8 s;
    pic((u8)(m1 & ~d & (d >> 8 ? 0xFB : 0xFF)), (u8)(m2 & ~(d >> 8))); k_outb(0x43, 0x36); k_outb(0x40, 0); k_outb(0x40, 0); k_outb(0x61, (u8)(k_inb(0x61) & ~3));
    if (k60) sperre60(0); p92 = 2; if (!kbd()) return;
    for (i = 0; i < 64 && k_inb(0x64) & 1; i++) k_inb(0x60);
    k_outb(0x64, 0x20); for (i = 0; i < 50000 && c < 0; i++) { s = k_inb(0x64); if (s & 1) { u8 b = k_inb(0x60); if (!(s & 0x20)) c = b; } else k_inb(0x61); }
    if (c >= 0 && kbd()) { k_outb(0x64, 0x60); if (kbd()) k_outb(0x60, (u8)(c & ~0x10 | 0x41)); kbd(); }   /* Tastatur an, IRQ 1 und Umsetzung an, Maus wie sie war */
}
void v86_text(void)
{
    FRAME r; if (!bioscs[0x10]) return; fclr(&r); stufe = 0; r.eax = (*(u8 *)0x410 & 0x30) == 0x30 ? 7 : 3; ruf(bioscs[0x10], biosip[0x10], &r);
}
static void vekt(void)                            /* Vektoren des Kerns */
{
    u32 i; for (i = 0; i < S_ZAHL; i++) if (snr[i]) ivt(snr[i], STUBS >> 4, (u16)(i * 4));
    ivt(0x22, STUBS >> 4, S_IRET * 4); ivt(0x23, STUBS >> 4, S_IRET * 4); ivt(0x24, STUBS >> 4, S_IRET * 4);
    for (i = 0x2A; i < 0x40; i++) if (i != 0x2F) ivt((u8)i, STUBS >> 4, S_IRET * 4);
}
void v86_not(void)                                /* vor dem letzten Speichern in panik(): ohne die Haken der Programme, und kein IRQ gilt mehr als in Arbeit */
{
    u32 i; if (!bioscs[0x13]) return; for (i = 0; i < 0x20; i++) ivt((u8)i, bioscs[i], biosip[i]); for (i = 0x70; i < 0x78; i++) ivt((u8)i, bioscs[i], biosip[i]);
    v86_unten(); vekt(); stufe = 0; offen = 0; i13da = im2f = 0; pic((u8)(k_inb(0x21) & ~0x45), (u8)(k_inb(0xA1) & ~0xC0));   /* Takt, Diskette und Platten sind frei */
}
void v86_init(void)
{
    u32 i;
    for (i = 0; i < 256; i++) { biosip[i] = W(i * 4); bioscs[i] = W(i * 4 + 2); }
    v86_unten(); vekt(); W(0x472) = 0;            /* 40:72 vom letzten Warmstart */
    pic(k_inb(0x21), k_inb(0xA1));
    k_outb(0x70, 0); k_inb(0x71);                 /* NMI wieder an */
}
