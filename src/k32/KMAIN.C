/* KMAIN.C - RD2-Kern: Start, Speicher, Ausgabe auf COM1 (docs/KERN32.md) */
#include <stdarg.h>
#include "K.H"
u32 k_cpuid(void);                                /* 3 ohne AC-Bit, 4 ohne CPUID, sonst Familie, hoechstens 6 */
#pragma aux k_cpuid = "pushfd" "pop eax" "mov ecx,eax" "xor eax,40000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,ecx" "push ecx" "popfd" "test eax,40000h" "mov eax,3" "jz ende" \
    "mov eax,ecx" "xor eax,200000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,ecx" "push ecx" "popfd" "test eax,200000h" "mov eax,4" "jz ende" \
    "mov eax,1" "db 0fh,0a2h" "shr eax,8" "and eax,15" "cmp eax,6" "jbe ende" "mov eax,6" "ende:" value [eax] modify [ebx ecx edx];
KINFO ki; u32 pg_frei, xms0, xmsn;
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

static char prot[16384]; static u32 protn;         /* Kernprotokoll: lesbar ohne COM1 (INT 2Fh AX=D705h) */
u32 kprot(u32 ab, u8 *z, u32 n) { u32 i; for (i = 0; i < n && ab + i < protn; i++) z[i] = prot[ab + i]; return i; }
u32 k_cpu(void)
{
    static u32 c; if (c) return c; c = k_cpuid(); return c;
}
static void com(char c)
{
    u32 i; if (protn < sizeof prot) prot[protn++] = c;
    for (i = 0; i < 100000 && !(k_inb(0x3FD) & 0x20); i++) ;
    k_outb(0x3F8, c);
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
void panik(const char *g, FRAME *f)
{
    int i; u8 *p;
    kprintf("\nK32: HALT %s\n", g);
    if (f) {
        kprintf("  Ausnahme %x Fehler %x CS:IP %x:%x FL %x CR2 %x\n", f->vec, f->err, f->cs, f->eip, f->fl, k_cr2());
        kprintf("  AX %x BX %x CX %x DX %x SI %x DI %x BP %x\n", f->eax, f->ebx, f->ecx, f->edx, f->esi, f->edi, f->ebp);
        if (f->fl & F_VM) {
            kprintf("  SS:SP %x:%x DS %x ES %x\n  Code", f->ss, f->esp, f->ds, f->es);
            p = LIN(f->cs, f->eip); for (i = 0; i < 16; i++) kprintf(" %x", p[i]);
            kputs("\n  Stapel"); for (i = 0; i < 16; i += 2) kprintf(" %x", W(LIN(f->ss, f->esp + i))); kputs("\n");
        }
    }
    {                                             /* Meldung auf den Textschirm, falls einer da ist */
        static const char t[] = " RD2-Kern angehalten: "; u16 *v = (u16 *)0xB8000;
        for (i = 0; t[i]; i++) v[i] = (u16)(0x4F00 | (u8)t[i]);
        for (; *g; g++) v[i++] = (u16)(0x4F00 | (u8)*g);
    }
    for (;;) k_idle();
}
u8 *kalloc(u32 n)
{
    u8 *p = P2V(heap); n = (n + 4095) & ~4095UL;
    if (heap + n > heapende) panik("Speicher fuer den Kern reicht nicht", 0);
    heap += n; kset(p, 0, n); return p;
}
u32 pg_alloc(void)                                /* eine Seite, physisch; 0 = keine */
{
    u32 p = frei_kopf;
    if (!p) return 0;
    frei_kopf = D(P2V(p)); pg_frei--; kset(P2V(p), 0, 4096); return p;
}
void pg_free(u32 p) { D(P2V(p)) = frei_kopf; frei_kopf = p; pg_frei++; }

void kmain(KINFO *info)                           /* info: physisch, noch ohne Paging */
{
    u32 i, n, ram, *t, *d;
    kcpy(&ki, (u8 *)info + KBASE, sizeof ki);
    k_outb(0x3F9, 0); k_outb(0x3FB, 0x80); k_outb(0x3F8, 12); k_outb(0x3F9, 0); k_outb(0x3FB, 3); k_outb(0x3FC, 3);
    ki.boot &= 0xFF; ki.conv &= 0xFFFF;
    if (ki.ext > 511UL * 1024) ki.ext = 511UL * 1024;   /* Fenster ab C0000000h: 512 MB */
    ram = 0x100000UL + (ki.ext << 10);
    heap = (V2P(&end) + 4095) & ~4095UL; heapende = ram;
    kprintf("\nK32: RD2-Kern, Start von %x, %u KB unten, %u KB oben, Kern bis %x\n", ki.boot, ki.conv, ki.ext, heap);
    d = (u32 *)kalloc(4096); pd = V2P(d);
    t = (u32 *)kalloc(4096); d[0] = V2P(t) | 7;   /* V86: 0 bis 10FFFFh eins zu eins, Ring 3 */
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
    idtr.lim = sizeof idt - 1; idtr.base = (u32)idt;
    tss[2] = 0x10; tss[25] = 104UL << 16;         /* SS0; Port-Tabelle ab 104: alles erlaubt */
    kset((u8 *)tss + 104 + 8192, 0xFF, 8);
    k_pgon(pd, &idtr);
    for (i = 0x110; i < 1024; i++) t[i] = 0;      /* Hilfsabbildung weg */
    k_flush();
    /* Aufteilung: Zwischenspeicher der Platten und feste Tabellen, dann Kernseiten, Rest XMS */
    fat_init(); dpmi_vor();
    n = ram >> 20 < 8 ? 96 : 320;                 /* Seiten fuer Seitentabellen, DPMI-Verwaltung */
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
