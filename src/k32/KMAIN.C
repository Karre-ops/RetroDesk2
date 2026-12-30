/* KMAIN.C - RD2-Kern: Start, Speicher, Protokoll, Anhalten (docs/KERN32.md) */
#include <stdarg.h>
#include "K.H"
u32 k_cpuid(void);                                /* 3 ohne AC-Bit, 4 ohne CPUID, sonst Familie, hoechstens 6 */
#pragma aux k_cpuid = "pushfd" "pop eax" "mov ecx,eax" "xor eax,40000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,ecx" "push ecx" "popfd" "test eax,40000h" "mov eax,3" "jz ende" \
    "mov eax,ecx" "xor eax,200000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,ecx" "push ecx" "popfd" "test eax,200000h" "mov eax,4" "jz ende" \
    "mov eax,1" "db 0fh,0a2h" "shr eax,8" "and eax,15" "cmp eax,6" "jbe ende" "mov eax,6" "ende:" value [eax] modify [ebx ecx edx];
u32 k_cr4(void);                                  /* nur mit CPUID; TSC gemeldet = CR4 vorhanden */
#pragma aux k_cr4 = "db 0fh,20h,0e0h" value [eax];
void k_cr4s(u32 v);
#pragma aux k_cr4s = "db 0fh,22h,0e0h" parm [eax];
KINFO ki; u32 pg_frei, xms0, xmsn, ramende; int k_fpu;
static u32 pd, heap, heapende, frei_kopf;         /* physisch */
#pragma pack(push, 1)
static struct { u16 lim; u32 base; } idtr;
#pragma pack(pop)
static u32 idt[512];

void kcpy_(void *d, const void *s, u32 n);
#pragma aux kcpy_ = "mov eax,ecx" "shr ecx,2" "rep movsd" "mov ecx,eax" "and ecx,3" "rep movsb" parm [edi] [esi] [ecx] modify [eax];
void kcpy(void *d, const void *s, u32 n) { kcpy_(d, s, n); }
void kset(void *d, u8 v, u32 n) { u8 *p = d; while (n--) *p++ = v; }
int kcmp(const void *a, const void *b, u32 n) { const u8 *x = a, *y = b; while (n--) if (*x++ != *y++) return 1; return 0; }
u32 kslen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }

static char prot[16384]; static u32 protn; static u8 com1;   /* Kernprotokoll: Ring, lesbar mit INT 2Fh AX=D705h */
#define PANF (protn > sizeof prot ? protn - sizeof prot : 0)
u32 kprot(u32 ab, u8 *z, u32 n) { u32 i, a = PANF; for (i = 0; i < n && ab + i < protn - a; i++) z[i] = prot[(a + ab + i) % sizeof prot]; return i; }
u32 k_cpu(void)
{
    static u32 c; if (c) return c; c = k_cpuid(); return c;
}
static void senden(char c) { u32 i; for (i = 0; i < 100000 && !(k_inb(0x3FD) & 0x20); i++) ; k_outb(0x3F8, c); }
static void com(char c) { prot[protn++ % sizeof prot] = c; if (com1) senden(c); }
void k_com1(void)
{
    u32 i; if (com1) return; com1 = 1;
    k_outb(0x3F9, 0); k_outb(0x3FB, 0x80); k_outb(0x3F8, 12); k_outb(0x3F9, 0); k_outb(0x3FB, 3); k_outb(0x3FC, 3);
    for (i = PANF; i < protn; i++) senden(prot[i % sizeof prot]);   /* was bisher kam */
}
void kputs(const char *s) { for (; *s; s++) { if (*s == '\n') com('\r'); com(*s); } }
void __cdecl kprintf(const char *f, ...)                  /* %s %d %u %x %c */
{
    va_list a; char b[12]; u32 v; int i; const char *s;
    va_start(a, f);
    for (; *f; f++) {
        if (*f != '%') { if (*f == '\n') com('\r'); com(*f); continue; }
        f++;
        if (*f == 's') { s = va_arg(a, const char *); while (*s) com(*s++); continue; }
        v = va_arg(a, u32);
        if (*f == 'c') { com((char)v); continue; }
        if (*f == 'd' && (long)v < 0) { com('-'); v = 0 - v; }
        i = 0;
        if (*f == 'x') do b[i++] = "0123456789ABCDEF"[v & 15]; while ((v >>= 4) != 0);
        else do b[i++] = (char)('0' + v % 10); while ((v /= 10) != 0);
        while (i) com(b[--i]);
    }
    va_end(a);
}
void k_register(FRAME *f)
{
    int i; u8 *p;
    kprintf("  Ausnahme %x Fehler %x CS:IP %x:%x FL %x CR2 %x\n", f->vec, f->err, f->cs, f->eip, f->fl, k_cr2()); if (dm.v86_irq >= 0) kprintf("  im Behandler von IRQ %u, Vektor %x:%x\n", dm.v86_irq, W((dm.v86_irq < 8 ? 8 + dm.v86_irq : 0x68 + dm.v86_irq) * 4UL + 2), W((dm.v86_irq < 8 ? 8 + dm.v86_irq : 0x68 + dm.v86_irq) * 4UL));
    kprintf("  AX %x BX %x CX %x DX %x SI %x DI %x BP %x\n", f->eax, f->ebx, f->ecx, f->edx, f->esi, f->edi, f->ebp);
    if (f->fl & F_VM) {
        kprintf("  SS:SP %x:%x DS %x ES %x\n  Code", f->ss, f->esp, f->ds, f->es);
        p = LIN(f->cs, f->eip); for (i = 0; i < 16; i++) kprintf(" %x", p[i]);
        kputs("\n  Stapel"); for (i = 0; i < 16; i += 2) kprintf(" %x", W(LIN(f->ss, f->esp + i))); kputs("\n");
    } else if (f->cs & 3) kprintf("  SS:ESP %x:%x DS %x ES %x\n", f->ss, f->esp, f->kds, f->kes);
}
/* Anhalten. Was noch auf die Datentraeger darf, haengt davon ab, wer den Fehler hatte (die Meldung steht danach auf dem Textschirm):
 * Kern oder Treiber: nichts mehr, der Speicher des Kerns kann beschaedigt sein. Was schon geschrieben ist, passt zusammen, dafuer sorgt FAT.C.
 * Ein Programm: der Kern ist heil, alles Gepufferte geht hinaus, auch Laenge und Anfang noch offener Dateien. Steckt das Dateisystem dabei
 * mitten in einem Aufruf des BIOS oder eines Treibers, ist der nicht wiederholbar: dann nur Gesammeltes auf Platten mit eigenem Treiber. */
int k_halt; u8 k_zu, k_auto;                              /* k_halt 1: Meldung laeuft */
static int retten(int mitten, int i13)            /* 0 = alles gespeichert */
{
    int d, e = 0; FRAME r;
    if (mitten) { k_zu = 2; for (d = 0; d < ndrv; d++) if (kdrv_platte(drv[d].bios)) fat_flush(d); return 1; }
    if (i13) { fclr(&r); r.edx = 0x80; k_int13(&r); }   /* ein Programm war selbst im BIOS: dessen angefangenen Befehl abbrechen */
    for (d = 0; d < ndrv; d++) if (drv_gibt(d) && drv[d].offen) e |= fat_alles(d); return fat_ruhe(-1) | e;
}
void panik(const char *g, FRAME *f)
{
    static u32 ab; static u8 sturz; u32 i, n; u16 *v; char c; int m, b;
    if (!k_halt) {
        k_halt = 1; ab = protn > 640 ? protn - 640 : 0; while (ab && ab < protn && prot[(ab - 1) % sizeof prot] != '\n') ab++; m = dm.d_eigen || kdrv_wartet(0); b = dm.i13da; if (!f || !(f->fl & F_VM || f->cs & 3)) k_zu = 1;
        kprintf("\nK32: HALT %s\n", g); if (faden_name()) kprintf("  im Faden %s\n", faden_name()); if (f) k_register(f); v86_not();
        kputs(k_zu ? "Fehler im Kern: nicht Gespeichertes ist verloren.\n" : retten(m, b) ? "Nicht alles liess sich speichern.\n" : "Alles Gepufferte ist gespeichert.\n");
    } else if (k_halt == 1 && k_zu != 1) kputs("Fehler beim Speichern: nicht alles ist gespeichert.\n");
    k_zu = 1;
    if (k_halt == 1) { k_halt = 2; v86_text(); }      /* scheitert das BIOS, geht es hier noch einmal durch und bleibt beim vorhandenen Bild */
    v = (u16 *)(*(u8 *)0x449 == 7 ? 0xB0000UL : 0xB8000UL);
    for (n = 0; n < 80; n++) v[n] = 0x4F20; for (n = 0; n < 22; n++) v[n] = (u16)(0x4F00 | (u8)" RD2-Kern angehalten: "[n]); for (; *g; g++) v[n++] = (u16)(0x4F00 | (u8)*g);
    for (n = 80, i = ab; i < protn && n < 1840; i++) {
        c = prot[i % sizeof prot]; if (c == '\r') continue; if (c != '\n') { v[n++] = (u16)(0x0700 | (u8)c); continue; }
        do v[n++] = 0x0720; while (n % 80);
    }
    for (g = k_auto ? "Eine Taste startet den Rechner neu, sonst geschieht es nach einer Minute von selbst." : "Eine Taste startet den Rechner neu."; *g; g++) v[n++] = (u16)(0x0F00 | (u8)*g);
    if (!sturz) {                                 /* hoechstens einmal; ein Fehler darin kommt wieder hierher */
        sturz = 1; kdrv_stumm(); tr_nenne(); if (f && !(f->fl & F_VM) && !(f->cs & 3)) { u32 *s = (u32 *)((u8 *)f + 68); kputs("  Kernstapel"); for (i = 0; i < 32 && ((u32)(s + i) & 4095 || !i); i++) kprintf(" %x", s[i]); kputs("\n"); }
        if (sturz_schreib()) for (n = 1920, g = "Bericht gespeichert: RDSTURZ.TXT"; *g; g++) v[n++] = (u16)(0x0F00 | (u8)*g);
    }
    for (m = 0; ; m++) {                          /* etwa ms, gesperrt: es laeuft nichts mehr ausser dieser Schleife. Losgelassene Tasten und die ersten 0,5 s zaehlen nicht */
        for (n = 0; n < 1000; n++) k_inb(0x80);
        if ((i = k_inb(0x64)) & 1) { c = (char)k_inb(0x60); if (!(i & 0x20) && m > 500 && c > 0) break; }
        if (k_auto && m > 60000) break;
    }
    kdrv_stumm(); W(0x472) = 0; for (;;) { k_outb(0x64, 0xFE); for (n = 0; n < 50000; n++) k_inb(0x80); }
}
/* Doppelfehler: eigener Stapel ueber ein Task-Gate. Er heisst fast immer, dass der Kernstapel in die Schutzseite lief */
static u32 dfstapel[1024], dftss[26], schutz;
extern void k_ltr(u16 s); extern void k_flags(u32 f); extern u32 k_fpuda(void);
#pragma aux k_ltr = "ltr ax" parm [ax];
#pragma aux k_flags = "push eax" "popfd" parm [eax];
#pragma aux k_fpuda = "push 5A5Ah" "db 0dbh,0e3h" "db 0ddh,3ch,24h" "pop eax" "test al,al" "jnz nein" "push 0" "db 0d9h,3ch,24h" "pop eax" "and eax,103Fh" "cmp eax,3Fh" "jnz nein" "mov eax,1" "jmp ende" "nein: xor eax,eax" "ende:" value [eax];
extern void dfein(void);
/* Vektor 8. Mit Fehlercode auf dem Stapel: Fehler des Kerns, auch wenn ihn ein Interrupt mitten in einem Programm ausgeloest hat. Ohne: IRQ 0,
 * weil ein Programm den Interruptcontroller auf 08h gestellt hat, wo er bei DOS liegt. Dann geht es weiter wie nach einem gewoehnlichen Takt */
void doppelt(u32 sp)
{
    FRAME f, *z; u32 c = k_cr2(), p; k_flags(2);
    if (sp == (u32)(dfstapel + 1024) && v86_fremdirq(8) == 0) {
        p = tss[9] & F_VM || tss[19] & 3; z = (FRAME *)(p ? tss[1] - 76 : tss[14] - 68);
        k_clts(); gdt[7] &= ~0x200UL; k_ltr(0x18); gdt[15] &= ~0x200UL; dpmi_ldt();
        z->kgs = z->kfs = z->kes = z->kds = 0; if (!p) z->kes = z->kds = 0x10; else if (!(tss[9] & F_VM)) { z->kgs = tss[23]; z->kfs = tss[22]; z->kes = tss[18]; z->kds = tss[21]; }
        z->edi = tss[17]; z->esi = tss[16]; z->ebp = tss[15]; z->ebx = tss[13]; z->edx = tss[12]; z->ecx = tss[11]; z->eax = tss[10]; z->vec = 0x50; z->err = 0; z->eip = tss[8]; z->cs = tss[19]; z->fl = tss[9];
        if (p) { z->esp = tss[14]; z->ss = tss[20]; } if (tss[9] & F_VM) { z->es = tss[18]; z->ds = tss[21]; z->fs = tss[22]; z->gs = tss[23]; }
        k_trap(z);
    }
    k_clts(); gdt[7] &= ~0x200UL; k_ltr(0x18);   /* NT weg, zurueck auf die gewoehnliche TSS: das BIOS wird noch gebraucht */
    kset(&f, 0, sizeof f); f.vec = 8; f.eip = tss[8]; f.cs = tss[19]; f.fl = tss[9]; f.eax = tss[10]; f.ecx = tss[11]; f.edx = tss[12]; f.ebx = tss[13]; f.kesp = tss[14]; f.ebp = tss[15]; f.esi = tss[16]; f.edi = tss[17];
    k_zu = 1; if (faden_stapel(c)) kprintf("K32: Stapel des Fadens %s uebergelaufen\n", faden_stapel(c)); panik(faden_stapel(c) || c - schutz < 4096 || c - zeit_grenze() < 4096 ? "Kernstapel uebergelaufen" : "Doppelfehler", &f);
}
u8 *kalloc(u32 n)
{
    static u8 *rest[4]; static u32 restn[4]; u8 *p; u32 m = (n + 4095) & ~4095UL; int i, k = 0;   /* Enden frueherer Tabellen bis zur Seitengrenze: dort liegen die naechsten kleinen */
    n = (n + 15) & ~15UL; for (i = 0; i < 4; i++) { if (n <= restn[i]) { p = rest[i]; rest[i] += n; restn[i] -= n; return p; } if (restn[i] < restn[k]) k = i; }
    p = P2V(heap); if (heap + m > heapende) panik("Speicher fuer den Kern reicht nicht", 0);
    heap += m; kset(p, 0, m); if (m - n > restn[k]) { rest[k] = p + n; restn[k] = m - n; } return p;
}
u32 pg_alloc(void)                                /* eine Seite, physisch; 0 = keine */
{
    u32 p = frei_kopf;
    if (!p) return 0;
    frei_kopf = D(P2V(p)); pg_frei--; kset(P2V(p), 0, 4096); return p;
}
void pg_free(u32 p) { D(P2V(p)) = frei_kopf; frei_kopf = p; pg_frei++; }

/* A20, wie das Programm es sieht: der echte Schalter bleibt an, bei "aus" zeigen die 16 Seiten ab 1 MB auf den Anfang des Speichers. Der Kern
 * liest und schreibt ueber dieselben Seiten, Zeiger eines Programms meinen also immer dasselbe wie bei ihm; die HMA selbst erreicht er mit P2V */
static u32 *t0; u8 k_a20da = 1;
int k_a20(int an)                                 /* liefert den alten Stand */
{
    int i, alt = k_a20da; if (!an == !alt) return alt; k_a20da = (u8)!alt;
    for (i = 0; i < 16; i++) t0[0x100 + i] = (u32)(k_a20da ? 0x100 + i : i) << 12 | 7; k_flush(); return alt;
}
DOSM dm;
void kmain(KINFO *info)                           /* info: physisch, noch ohne Paging */
{
    u32 i, n, ram, *t, *d; dm.v86_irq = -1; dm.pbas[0] = 8; dm.pbas[1] = 0x70;
    kcpy(&ki, (u8 *)info + KBASE, sizeof ki);
    ki.boot &= 0xFF; ki.conv &= 0xFFFF;
    ramende = ki.ext >= 0x3FFC00UL ? 0xFFFFF000UL : 0x100000UL + (ki.ext << 10);
    if (ki.ext > 511UL * 1024) ki.ext = 511UL * 1024;   /* Fenster ab C0000000h: 512 MB */
    ram = 0x100000UL + (ki.ext << 10);
    heap = (V2P(&end) + 4095) & ~4095UL; heapende = ram;
    kprintf("\nK32: RD2-Kern, Start von %x, %u KB unten, %u KB oben, Kern bis %x\n", ki.boot, ki.conv, ki.ext, heap);
    if (ki.wahl) kprintf("K32: Lader: %s%s\n", (ki.wahl & 0xFF) == 2 ? "RDKERN.ALT" : "RDKERN.SYS", ki.wahl & 0x100 ? ", ein anderer Kern ging nicht" : "");
    d = (u32 *)kalloc(4096); pd = V2P(d);
    t = t0 = (u32 *)kalloc(4096); d[0] = V2P(t) | 7;   /* V86: 0 bis 10FFFFh eins zu eins, Ring 3 */
    for (i = 0; i < 1024; i++) t[i] = i << 12 | (i < 0x110 ? 7 : 3);
    n = (ram + 0x3FFFFFUL) >> 22;
    for (i = 0; i < n; i++) {
        u32 j, *s = (u32 *)kalloc(4096);
        d[0x300 + i] = V2P(s) | 3;
        for (j = 0; j < 1024; j++) s[j] = ((i << 22) | (j << 12)) | 3;
    }
    kset(idt, 0, sizeof idt);
    for (i = 0; i < 48; i++) {
        u32 v = i < 32 ? i : i < 40 ? 0x50 + i - 32 : 0x70 + i - 40;
        idt[v * 2] = 0x80000UL | (isrtab[i] & 0xFFFF); idt[v * 2 + 1] = (isrtab[i] & 0xFFFF0000UL) | 0x8E00;
    }
    dftss[7] = pd; dftss[8] = (u32)dfein; dftss[9] = 2; dftss[14] = (u32)(dfstapel + 1024); dftss[18] = dftss[20] = dftss[21] = 0x10; dftss[19] = 8; dftss[25] = 104UL << 16;
    i = (u32)dftss; gdt[14] = i << 16 | 103; gdt[15] = (i & 0xFF000000UL) | 0x8900 | (i >> 16 & 0xFF); idt[16] = 0x380000UL; idt[17] = 0x8500;
    idtr.lim = sizeof idt - 1; idtr.base = (u32)idt;
    tss[2] = 0x10; tss[25] = 104UL << 16;         /* SS0; Port-Tabelle ab 104: alles erlaubt ausser 64h und 92h (A20, V86.C) */
    kset((u8 *)tss + 104 + 8192, 0xFF, 8); ((u8 *)tss)[104 + 0x92 / 8] = 1 << (0x92 & 7); ((u8 *)tss)[104 + 0x64 / 8] = 1 << (0x64 & 7);
    if (k_cpu() > 4 && k_merkm() & 16) {          /* Was das BIOS in CR4 stehen laesst, merkt unter DOS keiner: VME, PVI, TSD, DE, PAE weg */
        if ((i = k_cr4()) != 0) { kprintf("K32: CR4 vom BIOS %x\n", i); k_cr4s(i & ~0x2FUL); }
    }
    k_pgon(pd, &idtr);
    for (i = 0x110; i < 1024; i++) t[i] = 0;      /* Hilfsabbildung weg */
    n = V2P(zeit_grenze()) | 3; for (i = 0x110; i < 0x122; i++) t[i] = n;   /* Puffer eines Programms nahe FFFF:FFFF reichen im Kern ueber die HMA hinaus: dort liegt eine Seite ohne Inhalt, die Schutzseite unter dem Stapel der Nacharbeit: an ihrem eigenen Ort fehlt sie */
    schutz = ((u32)kstapel + 4095) & ~4095UL; i = V2P(schutz) >> 12; ((u32 *)P2V(d[0x300 + (i >> 10)] & ~4095UL))[i & 1023] = 0;
    i = V2P(zeit_grenze()) >> 12; ((u32 *)P2V(d[0x300 + (i >> 10)] & ~4095UL))[i & 1023] = 0;   /* ebenso unter dem Stapel der Nacharbeit */
    k_fpu = !(k_cr0() & 4) && (k_clts(), k_fpuda());
    k_flush();
    /* Aufteilung: Zwischenspeicher der Platten und feste Tabellen, dann Kernseiten, Rest XMS */
    fat_init(); i = 128 + (ram >> (ram >> 20 < 8 ? 16 : 14)); if (i > 4096) i = 4096; xms_vor(i); dpmi_vor(i); fat_vor(); dos_vor();
    n = ki.ext <= 3072 ? 60 : ram >> 20 < 8 ? 96 : 320;   /* bis 4 MB hoechstens 768 KB fuer den Kern (test/lader.py, Fall 4mb): 24 Programme, 16 DPMI-Stapel, Rest Seitentabellen. Seiten fuer Seitentabellen, DPMI-Verwaltung */
    heap = (heap + 4095) & ~4095UL;
    for (i = 0; i < n; i++, heap += 4096) pg_free(heap);
    xms0 = heap; xmsn = ram - heap;
    kprintf("K32: Paging an, %u Kernseiten, XMS %u KB\n", pg_frei, xmsn >> 10);
    v86_init();
    dpmi_init();
    xms_init();
    kdrv_init();
    dos_init();
    dos_start();
    panik("Ende der ersten Aufgabe", 0);
}
