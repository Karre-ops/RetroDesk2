/* V86.C - V86-Monitor: Ausnahmen, Interrupts, privilegierte Befehle, BIOS-Aufrufe des Kerns (docs/KERN32.md)
 *
 * Die erste V86-Aufgabe laeuft mit IOPL 3: CLI, STI, PUSHF, POPF und IRET kosten nichts und wirken wirklich. INT n, HLT und
 * die Systembefehle loesen #GP aus. Ein Interrupt trifft daher nur dann ein, wenn die Aufgabe ihn zulaesst, und kann sofort an ihren
 * Vektor weitergereicht werden; EOI gibt wie immer der Behandler im unteren Speicher. */
#include "K.H"
u16 bioscs[256], biosip[256];
u32 irq0;                                         /* Zeitgeberinterrupts seit dem Start: laufen weiter, auch wenn ein Programm die Uhr des BIOS anhaelt */

static const u8 snr[S_ZAHL] = { 0, 0x20, 0x21, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2F, 0x15, 0x13, 0, 0x19, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x24, 0, 0x1B, 0 };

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
u8 irqvek(int i) { return (u8)(dm.pbas[i >> 3] + (i & 7)); }

static void zutief(u16 cs, u16 ip, FRAME *r) { FRAME f = *r; f.fl = F_VM; f.cs = cs; f.eip = ip; f.ss = 0; f.esp = 0; dos_sturz(&f, "Aufrufe zu tief geschachtelt", 0); }
/* BIOS- oder Treiberfunktion im V86-Modus rufen; r: Register hin und zurueck (fl: Flags zurueck, ds/es Segmente) */
void v86_ruf(u16 cs, u16 ip, FRAME *r, int mitfl, u8 *kop, u32 n)
{
    FRAME f; int cd = mitfl == 1 && AH(r) == 0x15 && ip == W(0x2F * 4) && cs == W(0x2F * 4 + 2);   /* CD-Dienst, den ein Schutzmodusprogramm ruft */
    if (dm.stufe >= VSTUFEN) zutief(cs, ip, r);
    f = *r;
    f.kgs = f.kfs = f.kes = f.kds = 0;
    if (!(u16)r->ss && !(u16)r->esp) { f.ss = VSTAPEL >> 4; f.esp = (u32)(dm.stufe + 1) * VSTGR; }
    while (n) { n--; push(&f, W(kop + n * 2)); }
    if (mitfl) push(&f, (u16)(F_IF | 0x3002 | r->fl & F_STAT));
    push(&f, STUBS >> 4); push(&f, S_RET * 4);
    f.fl = F_VM | 0x3002 | r->fl & F_STAT; f.cs = cs; f.eip = ip; dpmi_em(&f);
    dm.rueck[dm.stufe++] = r; if (cd) dm.im2f++;
    v86_go(&f); if (cd && dm.im2f) dm.im2f--;
}
#define ruf(cs, ip, r) v86_ruf(cs, ip, r, 1, 0, 0)
int v86_stufe(void) { return dm.stufe; }
void k_ebene(EBENE *e) { e->stufe = (u8)dm.stufe; e->tief = (u8)dpmi_tief(&e->pmsp); e->esp0 = tss[1]; e->go = go_esp; e->eigen = dm.d_eigen; e->wechsel = dm.d_wechsel; e->ohnel = dm.ohneleeren; e->fest = dm.v86_fest; e->i13 = dm.i13da; e->fs = dm.fs; e->indos = *(u8 *)INDOS; e->krit = *(u8 *)(INDOS - 1); }
int k_tiefer(const EBENE *e) { return tss[1] != e->esp0; }
void k_basis(FRAME *f, const EBENE *e)            /* geschachtelte Aufrufe oberhalb von e verwerfen (0: alle), f dort fortsetzen */
{
    FRAME k = *f, *z; u32 sp = e ? e->esp0 : dm.basesp0, go = e ? e->go : dm.basgo;
    z = (FRAME *)(sp - 76);                       /* dort legt der Prozessor den Rahmen selbst ab; darueber 16 Bytes fuer V86-Segmente */
    dm.stufe = e ? e->stufe : 0; dpmi_setz(e ? e->tief : 0, e ? e->pmsp : 0); dm.d_eigen = e ? e->eigen : 0; dm.d_wechsel = e ? e->wechsel : 0; dm.ohneleeren = e ? e->ohnel : 0; dm.v86_fest = e ? e->fest : 0; dm.i13da = (u8)(e ? e->i13 : 0); dm.fs = (u8)(e ? e->fs : 0); dm.im2f = 0;
    *(u8 *)(INDOS - 1) = 0; *(u8 *)INDOS = e ? e->indos : 0; dm.fest_ = 0; tss[1] = sp; go_esp = go; dpmi_em(&k); *z = k; k_ret(z);
}
void k_abbruch(const EBENE *e)                    /* als waere der Behandler fertig, den der wartende Treiber (Ebene e) zugelassen hat */
{
    while (D(go_esp + 4) != e->go) go_esp = D(go_esp + 4);   /* so legt v86_go den Stapel an */
    dm.stufe = e->stufe; dpmi_setz(e->tief, e->pmsp); dm.d_eigen = e->eigen; dm.d_wechsel = e->wechsel; dm.ohneleeren = e->ohnel; dm.v86_fest = e->fest; dm.i13da = e->i13; dm.fs = e->fs;
    *(u8 *)INDOS = e->indos; *(u8 *)(INDOS - 1) = e->krit; dm.abgebr = 1; v86_exit();
}
static void eoi(int i)                            /* nur, wenn der PIC noch darauf wartet */
{
    u16 p = (u16)(i < 8 ? 0x20 : 0xA0); u8 r; k_outb(p, 0x0B); r = k_inb(p); k_outb(p, 0x0A);
    if (r >> (i & 7) & 1) k_outb(p, (u8)(0x60 | i & 7)); if (i > 7) eoi(2);
}
static void liefern(void)                         /* aufgelaufene IRQs jetzt abarbeiten */
{
    int i, vor = dm.v86_irq; FRAME r;
    while (dm.offen) {
        for (i = 0; !(dm.offen >> i & 1); i++) ;
        dm.offen &= ~(1UL << i); fclr(&r); dm.v86_irq = i;
        r.fl = F_VM; if (!dpmi_irq(&r, irqvek(i))) { fclr(&r); ruf(W(irqvek(i) * 4UL + 2), W(irqvek(i) * 4UL), &r); }
        if (dm.abgebr) { dm.abgebr = 0; eoi(i); }
    }
    dm.v86_irq = vor;
}
void v86_int(u8 nr, FRAME *r)
{
    EBENE s; const EBENE *alt = dm.fest_; int i; if (dm.stufe >= VSTUFEN) zutief(W(nr * 4UL + 2), W(nr * 4UL), r);   /* bevor fest_ auf eine Ebene zeigt, von der es noch keinen Aufruf gibt */
    if (dm.d_eigen || dm.v86_fest) { k_ebene(&s); dm.fest_ = &s; }
    liefern(); ruf(W(nr * 4UL + 2), W(nr * 4UL), r); dm.fest_ = alt;
    if (dm.abgebr) { dm.abgebr = 0; for (i = 0; i < 16; i++) eoi(i); r->fl |= F_CF; AH(r) = 0x20; }   /* das Programm endete mitten im Aufruf: gescheitert */
}
void v86_wait(void) { if (!faden_lauf() && !dm.offen) k_idle(); liefern(); if (fat_wart) v86_sammeln(1); if (ki.wahl & 0x200) dos_probe(); }   /* Leerlauf im Kern */
void v86_luft(void) { k_fenster(); faden_lauf(); if (dm.stufe < VSTUFEN - 1) liefern(); }   /* nur zustellen, was schon wartet */

/* Gesammeltes auf die Festplatten schreiben (FAT.C). Platten mit Treiber brauchen dafuer keinen Aufruf im V86-Modus und gehen darum fast immer; ueber
 * das BIOS nur, wenn es nicht selbst unterbrochen wurde und kein IRQ in Arbeit ist. Nie, waehrend das Dateisystem, ein INT 13h, ein Treiber
 * oder ein CD-Dienst mitten in der Arbeit ist, nicht beim Aufraeumen nach einem Absturz (das endet selbst mit Leeren) und nicht mehr nach panik() */
static u32 inarbeit(void) { u32 r; k_outb(0x20, 0x0B); r = k_inb(0x20); k_outb(0x20, 0x0A); k_outb(0xA0, 0x0B); r |= (u32)k_inb(0xA0) << 8; k_outb(0xA0, 0x0A); return r & ~4UL; }
static int ruhig(int tief) { return !k_halt && !dm.dos_raeumt && *(u8 *)INDOS <= tief && !*(u8 *)(INDOS - 1) && !dm.i13da && !dm.d_eigen && !dm.im2f && !dm.fs && !kdrv_wartet(0); }
static int frei_(int tief) { return ruhig(tief) && fat_reif(); }
int v86_frei(void) { return ruhig(1) && dm.stufe < VSTUFEN - 2 && !inarbeit(); }   /* das Dateisystem darf jetzt arbeiten, auch ueber das BIOS */
void v86_sammeln(int tief)                        /* tief: so hoch darf InDOS stehen */
{
    if (!frei_(tief)) return;
    if (!fs_sperr(-1)) return; ++*(u8 *)INDOS; fat_faellig(1); if (fat_reif() && dm.stufe < VSTUFEN - 2 && !inarbeit()) fat_faellig(0); --*(u8 *)INDOS; fs_frei();
}
static void takt(FRAME *f)                        /* IRQ 0 oder 1 wartet auf Zustellung an das Programm f: so kommt auch dran, wer nur rechnet */
{
    u32 o; if (!ruhig(0) || !fat_reif() && !dm.lebt || inarbeit() & ~dm.offen) return; /* in einem Behandler des Programms: spaeter */
    if (fat_reif() && fs_sperr(-1)) { ++*(u8 *)INDOS; fat_faellig(1); --*(u8 *)INDOS; fs_frei(); }
    if (!fat_reif() && !dm.lebt || f->fl & F_VM && (u16)f->cs >= 0xC000 && dm.lint != 0x16 || dm.stufe >= VSTUFEN - 2) return;   /* im BIOS nur beim Warten auf eine Taste */
    if (dm.offen & ~3UL) return;                     /* der Takt bekommt sein EOI hier, sonst erreichte das BIOS kein Platteninterrupt. Zugestellt wird er danach auf dem
                                                   * gewoehnlichen Weg: ein Behandler, der die Aufgabe wechselt, darf nicht geschachtelt im Kern laufen */
    o = dm.offen; dm.offen = 0; eoi(0); if (o & 2) eoi(1); v86_sammeln(0); if (dm.lebt) { dos_probe(); dm.lebt = 0; } dm.offen |= o;
}
void v86_sichern(void)                            /* Neustart, Ausschalten, Halt */
{
    static u8 drin; int i; if (!fat_wart || drin || k_halt) return;
    drin = 1; for (i = 0; i < 8; i++) { k_outb(0xA0, 0x20); k_outb(0x20, 0x20); } ++*(u8 *)INDOS; fat_ende(); --*(u8 *)INDOS; drin = 0;
}

static void weiter(FRAME *f, u8 nr) { f->cs = bioscs[nr]; f->eip = biosip[nr]; }   /* an den vorherigen Vektor */
void v86_eoi(void) { int i; for (i = 0; i < 16; i++) if (dm.offen >> i & 1) eoi(i); }   /* was auf ein Programm wartet, haelt die Interrupts der Treiber nicht auf; zugestellt wird es spaeter */
void v86_schluss(u32 art)                         /* jeder Weg zu Neustart und Ausschalten: Dateisysteme, dann die Geraete */
{
    int i; v86_sichern(); if (k_halt) return; for (i = 0; i < 8; i++) { k_outb(0xA0, 0x20); k_outb(0x20, 0x20); } tr_schluss(art);
}
void v86_neustart(void) { dm.i13da = 0; v86_schluss(1); kputs("K32: Neustart\n"); W(0x472) = 0x1234; for (;;) { k_outb(0x64, 0xFE); k_idle(); } }
/* Viele Programme starten mit einem Sprung nach FFFF:0 neu. Das BIOS begaenne dann mitten im V86-Modus von vorn, ohne dass Dateien geschrieben und Geraete angehalten
 * waeren. Die letzte Seite des BIOS bekommt darum eine Kopie im RAM, darin steht an dieser Stelle HLT. Ein Haltepunkt im Prozessor taete es auch, aber QEMU 10.2.1 stuerzt daran ab */
void v86_ffff0(void)
{
    u8 *b = (u8 *)kdrv_hol(4096, 0); u32 *t; if (!b) return; kcpy(b, (void *)0xFF000UL, 4096); if (b[0xFFE] == 0xFF && b[0xFF0] == 0xFF) { kb_free1(V2P(b)); return; }
    b[0xFF0] = 0xF4; t = (u32 *)P2V(((u32 *)P2V(k_cr3()))[0] & ~4095UL) + 0xFF; *t = *t & 4095 | V2P(b); k_flush();
}
static void dienst(FRAME *f, u32 n)
{
    u8 *indos = (u8 *)INDOS;
    switch (n) {
    case S_RET: {
        const EBENE *e = dos_ebene(dos_psp()); FRAME *r; u32 fl = f->fl; if (!dm.stufe || e && dm.stufe <= e->stufe) break;   /* hierher fuehrte kein Aufruf des Kerns */
        r = dm.rueck[--dm.stufe];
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
    case S_15: if (AX(f) == 0x5307 && BX(f) == 1 && !dm.d_eigen) { if (CX(f) == 3) v86_schluss(2); else v86_sichern(); }   /* APM: Rechner aus oder schlafen */
        if (int15(f)) f->eip++; else weiter(f, 0x15); return;
    case S_13: {
        int b = DL(f), a = AH(f), art = a == 3 || a == 5 || a == 0x43 || a == 0x0B ? 1 : a == 2 || a == 4 || a == 0x42 ? 2 : 0; u8 *s = LIN(f->ss, f->esp); u16 fl;
        if (kdrv_platte(b)) { fs_bios13(b, art == 1 ? 3 : art); f->eip++; kdrv_13(f); if (art == 1) fs_bios13(b, 1); return; }   /* wartet der Treiber gerade, lehnt kdrv_13() ab */
        if (dm.i13da) {                              /* das BIOS ist nicht wiedereintrittsfaehig: Behandler, die dazwischenkommen, abweisen; nicht, wenn es sich selbst ruft */
            if (W(s + 2) >= 0xC000) { weiter(f, 0x13); return; }
            f->eip++; AX(f) = 0x8000; setcf(f, 1); return;
        }
        if (!d_erwartet(f)) fs_bios13(b, art);
        fl = W(s + 4); push(f, fl); push(f, STUBS >> 4); push(f, S_13R * 4); dm.i13da = 1; weiter(f, 0x13); return; }
    case S_13R: { u8 *s; if (!dm.i13da) break; s = LIN(f->ss, f->esp); dm.i13da = 0; f->eip = W(s); f->cs = W(s + 2); *(u16 *)&f->esp += 6; return; }   /* wie RETF 2: Flags vom BIOS */
    case S_2FR: { u8 *s = LIN(f->ss, f->esp); if (dm.im2f) dm.im2f--; f->eip = W(s); f->cs = W(s + 2); *(u16 *)&f->esp += 6; return; }
    case S_XMS: f->eip++; xms_ruf(f); return;
    case S_NEXT: if (dos_next(f)) return; break;
    case S_STURZ: dos_sturzende(f); return;
    case S_REST: { u8 *s; if (!dm.reste) break; dm.reste--; s = LIN(f->ss, f->esp); f->eip = W(s); f->cs = W(s + 2); f->fl = (W(s + 4) & 0xCFFF) | F_VM | 0x3002; *(u16 *)&f->esp += 6; return; }   /* wie IRET; trap() stellt jetzt den naechsten IRQ zu */
    case S_23R: ++*indos; dos_23(f); if (*indos) --*indos; return;   /* INT 23h kam zurueck */
    case S_24: f->eip++; AL(f) = 3; return;       /* INT 24h ohne Behandler: Fehler melden */
    case S_24R: ++*indos; dos_24(f); if (*indos) --*indos; return;
    case S_1B: f->eip++; dm.pause = 1; return;
    case S_C5: dos_c5(f); return;
    case S_LAND: f->eip++; landruf(f); return;
    case S_DPMI: dpmi_start(f); return;
    case S_R2P: dpmi_roh(f); return;
    case S_RMSAVE: f->eip++; return;
    case S_19: v86_neustart();
    }
    dos_sturz(f, "Sprung in den Kern", 0);
}

/* A20 bleibt in Wirklichkeit an, das Programm bekommt es vorgespielt (k_a20). Gesperrt sind in der Port-Tabelle nur 92h und 64h, der Rest geht
 * direkt. Am Tastaturcontroller schalten A20: D1h mit dem naechsten Byte an 60h (nur so lange ist auch 60h gesperrt), DDh und DFh sowie
 * F0h bis FFh als Impuls auf Bit 1. FEh (Neustart) bleibt, wie es ist */
static void sperre60(int an) { u8 *t = (u8 *)tss + 104 + 0x60 / 8; dm.k60 = (u8)an; *t = (u8)(an ? *t | 1 : *t & ~1); }
static void aus64(u8 v)
{
    if (dm.k60) sperre60(0); if ((v & 0xFD) == 0xDD) { k_a20(v & 2); return; }
    if (v == 0xFE) v86_schluss(1); if (v >= 0xF0) v |= 2; if (v == 0xD1) sperre60(1); k_outb(0x64, v);
}
static void port(u32 p, int n, int aus, u8 *a)
{
    int i;
    for (i = 0; i < n; i++, p++) {
        if (aus && p == 0x64) aus64(a[i]);
        else if (aus && p == 0x60 && dm.k60) { sperre60(0); k_a20(a[i] & 2); k_outb(0x60, (u8)(a[i] | 2)); }
        else if (p == 0x40 || p == 0x43) { u8 b = zeit_port(p, aus, a[i]); if (!aus) a[i] = b; }   /* nur ohne TSC gesperrt */
        else if (p != 0x92) { if (aus) k_outb((u16)p, a[i]); else a[i] = k_inb((u16)p); }
        else if (aus) { if (a[i] & 1) v86_schluss(1); k_a20(a[i] & 2); k_outb(0x92, (u8)(a[i] | 2)); }
        else a[i] = (u8)(k_inb(0x92) & ~2 | k_a20da << 1);
    }
}
/* Befehle hinter 0F, die nur der Kern darf (p zeigt auf 0F). Schreiben auf CRn wirkt nicht; DRn behaelt den Wert, haelt aber nichts an; MSR nur lesen */
static u32 mlen(const u8 *p, int a32)             /* Laenge von ModRM, SIB und Versatz */
{
    u32 m = p[0] >> 6, r = p[0] & 7, n = 1; if (m == 3) return 1; if (!a32) return m == 1 ? 2 : m == 2 || r == 6 ? 3 : 1;
    if (r == 4) { n = 2; if (!m && (p[1] & 7) == 5) n = 6; } else if (!m && r == 5) n = 5; return n + (m == 1 ? 1 : m == 2 ? 4 : 0);
}
extern int k_msr(u32 nr, u32 *wert); extern u8 msr_f, msr_e;
int v86_0f(FRAME *f, u8 *p, int a32)
{
    static const u8 lage[8] = { 11, 10, 9, 8, 7, 6, 5, 4 }; static u32 dr_[8] = { 0, 0, 0, 0, 0, 0, 0xFFFF0FF0UL, 0x400 }; u32 *r = (u32 *)f + lage[p[2] & 7], n = p[2] >> 3 & 7, w[2];   /* eax ecx edx ebx esp ebp esi edi im FRAME */
    if (p[1] >= 0x20 && p[1] <= 0x23 && (p[2] & 7) == 4) r = &f->esp;
    switch (p[1]) {
    case 0x01: return n == 6 ? (int)(2 + mlen(p + 2, a32)) : 0;   /* LMSW */
    case 0x06: k_clts(); return 2;
    case 0x08: case 0x09: return 2;               /* INVD, WBINVD */
    case 0x20: *r = n ? 0 : f->fl & F_VM ? k_cr0() & 0x7FFFFFFEUL : k_cr0(); return 3;   /* dem V86-Modus Realmodus vorspielen */
    case 0x22: return 3;
    case 0x21: *r = dr_[n < 4 || n > 5 ? n : n + 2]; return 3;
    case 0x23: if (n > 3 && n < 6) n += 2; dr_[n] = n == 6 ? *r | 0xFFFF0FF0UL : n == 7 ? *r | 0x400 : *r; return 3;
    case 0x30: return 2;
    case 0x31: k_tsc(w); f->eax = w[0]; f->edx = w[1]; return 2;   /* RDTSC: der Pentium MMX laesst es im V86-Modus nicht zu, auch mit CR4.TSD = 0 (Familie 5 Modell 8, ASUS SP97-V, Award 4.51PG, 29.12.2026); QEMU und 86Box schon */
    case 0x32: w[0] = w[1] = 0; k_msr(f->ecx, w); f->eax = w[0]; f->edx = w[1]; return 2;
    }
    return 0;
}
static int befehl(FRAME *f)                       /* #GP aus dem V86-Modus; 0 = unbekannt, 2 = nachgebildet, danach ist ein Einzelschritt faellig */
{
    u8 *p = LIN(f->cs, f->eip), *a = p; u32 lin = (u32)p, i, z, m = 0xFFFF; int gross = 0, rep = 0, n; u16 seg = (u16)f->ds;
    if (*p == 0xF4) {
        if (lin >= STUBS && lin < STUBS + S_ZAHL * 4) { dienst(f, (lin - STUBS) >> 2); return 1; }
        if (lin >= CBSTUB && lin < CBSTUB + 16) { dpmi_cb(f, lin - CBSTUB); return 1; }
    }
    for (;; p++) switch (*p) {
        case 0x66: gross = 1; break; case 0x67: m = 0xFFFFFFFFUL; break; case 0xF2: case 0xF3: rep = 1; break; case 0xF0: break;
        case 0x2E: seg = (u16)f->cs; break; case 0x36: seg = (u16)f->ss; break; case 0x3E: seg = (u16)f->ds; break; case 0x26: seg = (u16)f->es; break; case 0x64: seg = (u16)f->fs; break; case 0x65: seg = (u16)f->gs; break;
        default: goto da_;
    }
da_: n = *p & 1 ? gross ? 4 : 2 : 1;
    switch (*p) {
    case 0xCD: *(u16 *)&f->eip += (u16)(p + 2 - a); if ((p[1] == 0x1C || p[1] == 0x23 || p[1] == 0x24) && dpmi_irq(f, p[1])) return 1;
        if (f->fl & F_IF && p[1] != 0x1C && !(p[1] == 0x15 && (AH(f) & 0xFE) == 0x90)) dm.lint = p[1];
        if (ki.wahl & 0x200 && (p[1] == 0x16 || p[1] == 0x28 || p[1] == 0x2F || p[1] == 0x33)) dm.lebt = (u8)dos_bewaehrt();   /* wartet die Oberflaeche ohne DOS, raeumt der naechste Takt den Vermerk weg */
        if (p[1] == 0x2F && AH(f) == 0x15) { push(f, (u16)f->fl); push(f, (u16)f->cs); push(f, (u16)f->eip); f->cs = STUBS >> 4; f->eip = S_2FR * 4; dm.im2f++; }   /* kommt ueber S_2FR zurueck */
        springe(f, p[1]);
        /* Steht dort gleich der Einsprung des Kerns, ohne zweite Ausnahme weiter (INT 21h, 2Fh, 13h ...); hat jemand den Vektor verbogen, laeuft es wie sonst */
        lin = (u32)LIN(f->cs, f->eip); if (lin >= STUBS && lin < STUBS + S_ZAHL * 4 && !(lin & 3) && *(u8 *)lin == 0xF4) dienst(f, (lin - STUBS) >> 2);
        return 1;
    case 0xF4:
        if (p == (u8 *)0xFFFF0UL && !k_halt) v86_neustart();   /* Sprung nach FFFF:0, siehe v86_ffff0() */
        if (!(f->fl & F_IF)) { if (fat_wart && !dm.d_eigen && !dm.i13da && !kdrv_wartet(0)) v86_sichern(); k_idle(); return 1; }   /* CLI und HLT: der Rechner steht, wie ohne Kern. Kein IRQ gilt als zugestellt */
        *(u16 *)&f->eip += (u16)(p + 1 - a); if (ki.wahl & 0x200) dm.lebt = (u8)dos_bewaehrt(); if (!dm.offen) k_idle(); return 2;
    case 0xE4: case 0xE5: case 0xE6: case 0xE7: port(p[1], n, *p & 2, (u8 *)&f->eax); f->eip += p + 2 - a; return 2;
    case 0xEC: case 0xED: case 0xEE: case 0xEF: port(DX(f), n, *p & 2, (u8 *)&f->eax); f->eip += p + 1 - a; return 2;
    case 0x6C: case 0x6D: case 0x6E: case 0x6F:   /* INS, OUTS */
        for (z = rep ? f->ecx & m : 1; z; z--) {
            u32 *r = *p & 2 ? &f->esi : &f->edi; port(DX(f), n, *p & 2, LIN(*p & 2 ? seg : (u16)f->es, *r)); i = *r + (f->fl & F_DF ? 0 - (u32)n : (u32)n); *r = (*r & ~m) | (i & m);
        }
        if (rep) f->ecx &= ~m; f->eip += p + 1 - a; return 2;
    case 0xCC: f->eip += p + 1 - a; springe(f, 3); return 1;
    case 0xCE: f->eip += p + 1 - a; springe(f, 4); return 1;
    case 0xCF: {                                  /* IRETD */
        u8 *s = LIN(f->ss, f->esp); if (!gross) return 0;
        f->eip = D(s) & 0xFFFF; f->cs = W(s + 4); f->fl = (D(s + 8) & 0xCFFF) | F_VM | 0x3002; *(u16 *)&f->esp += 12; return 1;
    }
    case 0x0F: if ((n = v86_0f(f, p, m != 0xFFFF)) == 0) return 0; f->eip += p + n - a; return 2;
    }
    return 0;
}

/* Interruptcontroller auf anderen Vektoren. Im IDT liegt der PIC auf 50h und 70h; die Ports 20h und 21h bleiben frei, sonst kostete jedes EOI eine
 * Ausnahme. Stellt ein Programm ihn um, etwa auf 08h wie bei DOS, kommt der naechste IRQ auf einem falschen Vektor an. Daran erkennt ihn der
 * Kern, stellt den PIC zurueck und fuehrt die IRQs von da an zu den Vektoren, die das Programm wollte. Nur 50h selbst bleibt unerkannt */
static void pic1(u8 m) { k_outb(0x20, 0x11); k_outb(0x21, 0x50); k_outb(0x21, 4); k_outb(0x21, 1); k_outb(0x21, m); }
static void pic2(u8 m) { k_outb(0xA0, 0x11); k_outb(0xA1, 0x70); k_outb(0xA1, 2); k_outb(0xA1, 1); k_outb(0xA1, m); }
int v86_fremdirq(u32 n)
{
    u32 r; int i, k; k_outb(0x20, 0x0B); r = k_inb(0x20); k_outb(0x20, 0x0A); for (i = 0; i < 8 && !(r >> i & 1); i++) ;
    if (i == 2) { k_outb(0xA0, 0x0B); r = k_inb(0xA0); k_outb(0xA0, 0x0A); for (k = 0; k < 8 && !(r >> k & 1); k++) ; if (k < 8) i = 8 + k; else if (n & 7) return -1; }
    if (i == 8 && !(r & 1) || (n & 7) != (u32)(i & 7)) return -1;
    dm.pbas[i >> 3] = (u8)(n & ~7UL); if (i < 8) pic1(k_inb(0x21)); else pic2(k_inb(0xA1)); return i;
}
static int programmint(FRAME *f)                  /* #GP mit Vektornummer aus dem V86-Modus: steht dort wirklich INT n? Sonst war es ein IRQ */
{
    u8 *p = LIN(f->cs, f->eip); u32 n = f->err >> 3; if (*p == 0xCD && p[1] == n) return 1;
    while (*p == 0x66 || *p == 0x67 || *p == 0x2E || *p == 0x36 || *p == 0x3E || *p == 0x26 || *p == 0x64 || *p == 0x65 || *p == 0xF0 || *p == 0xF2 || *p == 0xF3) p++;
    return *p == 0xCD && p[1] == n || *p == 0xCC && n == 3 || *p == 0xCE && n == 4;
}
void trap(FRAME *f)
{
    u32 v = f->vec, d = tss[1] - (u32)f, tf = f->fl & F_TF; int i, prog, schief = 0;
    if (v > 8 && v < 16) {                        /* Rahmen: 92 Bytes aus dem V86-Modus, 76 aus Ring 3; sonst aus dem Kern */
        i = -1;
        if (v == 9 || v == 15) { if ((i = v86_fremdirq(v)) < 0 && v == 15) return; }
        else if (d == 88 || d == 72 || d != 92 && d != 76 && f->eip == 8) {   /* der Fehlercode fehlt: IRQ 2 bis 6 auf 0Ah bis 0Eh. Rahmen geraderuecken, er ueberschreibt die Ruecksprungadresse */
            i = v86_fremdirq(v); f = (FRAME *)((u8 *)f - 4); kcpy(f, (u8 *)f + 4, 52); f->err = 0; schief = 1; tf = f->fl & F_TF;
        } else if (v == 13 && f->err & 2 && (f->fl & F_VM ? !programmint(f) : !(f->cs & 3) || !dpmi_istint(f))) i = v86_fremdirq(f->err >> 3);
        if (i >= 0) v = i < 8 ? 0x50 + i : 0x68 + i;
    }
    if (v == 13 && f->eip == (u32)&msr_f) { f->eip = (u32)&msr_e; return; }
    prog = f->cs & 3 || f->fl & F_VM;
    if (!dm.basesp0) { dm.basesp0 = tss[1]; dm.basgo = go_esp; } if (f->cs & 3 && !(f->fl & F_VM)) dpmi_stand(f);
    if (v >= 0x50) {
        i = v < 0x58 ? (int)v - 0x50 : (int)v - 0x68;
        if (!i) { irq0++; zeit_irq0(f->cs & 3 && !(f->fl & F_VM)); } if (!kdrv_irq(i)) dm.offen |= 1UL << i;
        if (dm.offen == 1 && !i && (zeit_will() || prog && faden_reif)) eoi(0);   /* der Takt steht noch in Arbeit und hielte waehrend der Nacharbeit alle anderen IRQs auf; das EOI des BIOS trifft dann ins Leere, wie in takt() */
        zeit_nach(); faden_irq();
    } else if (v == 7 && (k_cr0() & 12) == 8) k_clts();   /* der Wechsel ueber das Task-Gate setzt TS */
    else if (v == 1 && dpmi_wacht(f)) ;
    else if (f->fl & F_VM) {                      /* Fehler, fuer die niemand einen Behandler hat, beenden das Programm */
        if (v == 13 ? !(i = befehl(f)) : v >= 8 && v != 16 || (!v || v == 6 || v == 7) && W(v * 4) == biosip[v] && W(v * 4 + 2) == bioscs[v]) {
            if (v == 6 && *LIN(f->cs, f->eip) == 0xF0) { *(u16 *)&f->eip += 1; return; }   /* LOCK vor einem Befehl, zu dem es nicht passt: der 8088 kennt da keinen Fehler (Moonwalker: LOCK MOVSB) */
            if ((u16)f->cs == 0xF000 && W(0x472) == 0x1234 && !k_halt) v86_neustart();   /* Strg+Alt+Entf: das BIOS faengt von vorn an, im V86-Modus kommt es nicht weit */
            dos_sturz(f, v == 13 ? "verbotener Befehl oder Zugriff" : !v ? "Division durch 0" : v == 6 ? "unbekannter Befehl" : v == 7 ? "kein Koprozessor" : v == 12 ? "Stapelfehler" : "Ausnahme", 0);
        } else if (v != 13) springe(f, (u8)v);
        else if (i == 2 && tf) springe(f, 1);
    } else if (f->cs & 3) dpmi_trap(f);
    else panik(v == 14 ? "Seitenfehler im Kern" : "Ausnahme im Kern", f);
    if (faden_reif && prog && f->fl & F_IF) faden_lauf();
    if (prog) dos_faellig(f);
    if (dm.offen & 3 && (fat_wart || dm.lebt) && prog && f->fl & F_IF) { takt(f); dos_faellig(f); }   /* das Leeren kann ein Absturz beendet haben */
    while (dm.offen && prog && (f->fl & F_IF)) {
        u8 n; for (i = 0; !(dm.offen >> i & 1); i++) ;
        dm.offen &= ~(1UL << i); n = irqvek(i);
        if (dpmi_irq(f, n)) continue;             /* Behandler im DPMI-Programm hat alles erledigt */
        if (f->fl & F_VM) {                       /* wartet noch einer, kommt dieser Behandler ueber S_REST zurueck. Sonst stuende beim naechsten Eintritt oft schon wieder der Takt an, */
            if (dm.offen) { push(f, (u16)f->fl); push(f, (u16)f->cs); push(f, (u16)f->eip); f->cs = STUBS >> 4; f->eip = S_REST * 4; f->fl &= ~(u32)(F_IF | F_TF); dm.reste++; }
            springe(f, n); break;                 /* und wer nur mit HLT wartet, bekaeme den anderen nie */
        }
        { FRAME r; fclr(&r); ruf(W(n * 4UL + 2), W(n * 4UL), &r); }
    }
    if (prog && !(f->fl & F_VM)) dpmi_pruef(f);   /* auch CS mit Ring 0, das ein Programm auf den Stapel gelegt hat */
    if (prog) dpmi_em(f); if (schief) k_ret(f);
}

void v86_unten(void)
{
    u32 i; u8 *s = (u8 *)STUBS; kset(s, 0xF4, 0x100);
    for (i = 0; i < S_ZAHL; i++) s[i * 4 + 1] = (u8)(i == S_25 || i == S_26 || i == S_LAND || i >= S_DPMI && i != S_2FR && i != S_24 && i != S_1B ? 0xCB : 0xCF);
    s[S_IRET * 4] = 0xCF;
    s[0x80] = 0xEB; s[0x81] = 3; s[0x82] = s[0x83] = s[0x84] = 0x90;   /* XMS-Einsprung 0060:0080, einhakbar nach XMS 3.0 */
    s[0x85] = 0xEA; W(s + 0x86) = S_XMS * 4; W(s + 0x88) = STUBS >> 4; s[S_XMS * 4 + 1] = 0xCB;
}
static void pic(u8 m1, u8 m2)                     /* PIC 1 auf 50h, PIC 2 bleibt auf 70h */
{
    dm.pbas[0] = 8; dm.pbas[1] = 0x70; pic1(m1); pic2(m2);
}
static int kbd(void) { u32 i; for (i = 0; i < 50000 && k_inb(0x64) & 2; i++) k_inb(0x61); return i < 50000; }   /* Tastaturcontroller nimmt etwas an */
void v86_stand(u8 m1, u8 m2)
{
    u32 i, d = kdrv_stand(); int c = -1; u8 s;
    pic((u8)(m1 & ~d & (d >> 8 ? 0xFB : 0xFF)), (u8)(m2 & ~(d >> 8))); k_outb(0x43, 0x36); k_outb(0x40, 0); k_outb(0x40, 0); zeit_stand(); k_outb(0x61, (u8)(k_inb(0x61) & ~3));
    if (dm.k60) sperre60(0); if (!kbd()) return;
    for (i = 0; i < 64 && k_inb(0x64) & 1; i++) k_inb(0x60);
    k_outb(0x64, 0x20); for (i = 0; i < 50000 && c < 0; i++) { s = k_inb(0x64); if (s & 1) { u8 b = k_inb(0x60); if (!(s & 0x20)) c = b; } else k_inb(0x61); }
    if (c >= 0 && kbd()) { k_outb(0x64, 0x60); if (kbd()) k_outb(0x60, (u8)(c & ~0x10 | 0x41)); kbd(); }   /* Tastatur an, IRQ 1 und Umsetzung an, Maus wie sie war */
}
void v86_text(void)
{
    FRAME r; if (!bioscs[0x10]) return; fclr(&r); dm.stufe = 0; r.eax = (*(u8 *)0x410 & 0x30) == 0x30 ? 7 : 3; ruf(bioscs[0x10], biosip[0x10], &r);
}
static void vekt(void)                            /* Vektoren des Kerns */
{
    u32 i; for (i = 0; i < S_ZAHL; i++) if (snr[i]) ivt(snr[i], STUBS >> 4, (u16)(i * 4));
    ivt(0x22, STUBS >> 4, S_IRET * 4); ivt(0x23, STUBS >> 4, S_IRET * 4);
    for (i = 0x2A; i < 0x40; i++) if (i != 0x2F) ivt((u8)i, STUBS >> 4, S_IRET * 4);
}
void v86_not(void)                                /* vor dem letzten Speichern in panik(): ohne die Haken der Programme, und kein IRQ gilt mehr als in Arbeit */
{
    u32 i; if (!bioscs[0x13]) return; for (i = 0; i < 0x20; i++) ivt((u8)i, bioscs[i], biosip[i]); for (i = 0x70; i < 0x78; i++) ivt((u8)i, bioscs[i], biosip[i]);
    v86_unten(); vekt(); dm.stufe = 0; dm.offen = 0; dm.i13da = dm.im2f = dm.fs = 0; pic((u8)(k_inb(0x21) & ~0x45), (u8)(k_inb(0xA1) & ~0xC0));   /* Takt, Diskette und Platten sind frei */
}
void v86_init(void)
{
    u32 i;
    for (i = 0; i < 256; i++) { biosip[i] = W(i * 4); bioscs[i] = W(i * 4 + 2); }
    v86_unten(); vekt(); W(0x472) = 0;            /* 40:72 vom letzten Warmstart */
    pic(k_inb(0x21), k_inb(0xA1));
    k_outb(0x70, 0); k_inb(0x71);                 /* NMI wieder an */
}
