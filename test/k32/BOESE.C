/* BOESE.C - absichtlich fehlerhaftes Programm fuer test/boese.sh (gesteuert von test/k32/boese.py), DOS-freier Kern (docs/KERN32.md).
 * BOESE VOR und BOESE GUT schreiben den Zustand als "Name = Zahl" auf COM1, dazwischen laeuft genau ein Fehlerfall. GUT schreibt ausserdem
 * eine Datei, die der Host vergleicht. "HOST: x" bittet das Skript um eine Handlung und wartet auf eine Taste. GPL v2 oder spaeter. */
#include <dos.h>
#include <conio.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#include <process.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#pragma pack(push, 1)
typedef struct { u32 edi, esi, ebp, res, ebx, edx, ecx, eax; u16 fl, es, ds, fs, gs, ip, cs, sp, ss; } RMR;
typedef struct { u16 env, off, seg, f1o, f1s, f2o, f2s; } EXEC;
#pragma pack(pop)
static u8 buf[8192], gdt_[6], info[64]; static union REGS r; static struct SREGS sg; static RMR rm; static EXEC ex;
#define TAKT (*(volatile u32 __far *)MK_FP(0x40, 0x6C))
#define NIEDRIG(a) ((u8 __far *)MK_FP(0, a))
static void aus(const char *s) { for (; *s; s++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *s); } }
static void z(const char *s, long v) { static char t[14]; aus(s); aus(" = "); ltoa(v, t, 10); aus(t); aus("\r\n"); }
static void lgdt_(void);
#pragma aux lgdt_ = "db 0fh,01h,16h" "dw offset gdt_";
static void int0(void), int6(void), ffff(void), stapel_(void), dr7(void), null_(void), weiter_(void);
#pragma aux null_ = "db 0eah" "dw 0,60h";         /* JMP 0060:0000 */
#pragma aux weiter_ = "db 0eah" "dw 38h,60h";     /* JMP 0060:0038, naechstes Programm */
#pragma aux dr7 = "db 66h,31h,0c0h" "db 0fh,23h,0f8h" modify [ax];
#pragma aux ffff = "db 0a1h,0ffh,0ffh" modify [ax];
#pragma aux stapel_ = "cli" "mov sp,0ffffh" "pop ax" modify [ax];
#pragma aux int0 = "xor dx,dx" "xor ax,ax" "xor cx,cx" "div cx" modify [ax cx dx];
#pragma aux int6 = "db 0fh,0bh";
static void sturz(void) { *(u16 *)gdt_ = 0x17; lgdt_(); aus("LGDT ging durch\r\n"); }
static u16 de(u8 al, u16 bx) { r.x.ax = 0xDE00 | al; r.x.bx = bx; int86(0x2F, &r, &r); return r.x.ax; }
static u16 d7(u16 ax, void *p, u16 bx, u16 cx) { segread(&sg); sg.es = sg.ds; r.x.ax = ax; r.x.bx = bx; r.x.cx = cx; r.x.di = r.x.si = FP_OFF(p); int86x(0x2F, &r, &r, &sg); return r.x.ax; }
static u8 rtc(u8 n) { outp(0x70, n); return (u8)inp(0x71); }
static void (__far *xms)(void);
static u16 xmsax, xmsbx, xmsdx;
static void xm(u16 a, u16 d, void *p)
{
    if (!xms) { r.x.ax = 0x4310; int86x(0x2F, &r, &r, &sg); xms = (void (__far *)(void))MK_FP(sg.es, r.x.bx); }
    _asm { mov ax, a
        mov dx, d
        mov si, p
        call dword ptr xms
        mov xmsax, ax
        mov xmsbx, bx
        mov xmsdx, dx }
}
/* ---- residenter Dienst an INT 60h (Fall R): AH=1 meldet sich, AH=2 stuerzt mit eigener PSP ab, AH=3 schreibt auf das geerbte Handle BX und sichert (68h) ---- */
static u16 vonpsp(void) { r.x.ax = 0x5100; intdos(&r, &r); return r.x.bx; }
static void aufpsp(u16 p) { r.x.ax = 0x5000; r.x.bx = p; intdos(&r, &r); }
static void __interrupt __far neu60(union INTPACK p)
{
    u16 a, b; static unsigned w; _enable();
    switch (p.h.ah) {
    case 1: p.x.ax = 0x5245; p.x.bx = _psp; break;
    case 2: aufpsp(_psp); sturz(); break;
    case 3: b = vonpsp(); aufpsp(_psp); p.x.ax = (a = _dos_write(p.x.bx, "TSR", 3, &w)) != 0 ? 0x8000 | a : w; r.x.ax = 0x6800; r.x.bx = p.x.bx; intdos(&r, &r); aufpsp(b); break;
    }
}
static u16 i60(u8 ah, u16 bx) { r.x.ax = (u16)ah << 8; r.x.bx = bx; int86(0x60, &r, &r); return r.x.ax; }
static u16 wurzel(void) { r.x.ax = 0x5200; int86x(0x21, &r, &r, &sg); return (u16)(*(u16 __far *)MK_FP(sg.es, r.x.bx - 2) + 1); }   /* PSP des Kerns: der erste Block */
static void bleibe(void) { _dos_keep(0, (unsigned)(((u32)(FP_SEG((void __far *)buf) - _psp) << 4) + 0xC000UL >> 4)); }
static void zustand(void)
{
    unsigned s; u16 i; u32 t; u8 k; static const u8 v[] = { 0x00, 0x08, 0x09, 0x10, 0x13, 0x15, 0x1C, 0x21, 0x2F };
    _dos_allocmem(0xFFFF, &s); z("DOS frei", s); r.x.ax = 0x4800; r.x.bx = 1; intdos(&r, &r); z("48h", r.x.cflag ? r.x.ax : 0); if (!r.x.cflag) _dos_freemem(r.x.ax);
    d7(0xD701, info, 0, 0); z("XMS frei", *(u32 *)(info + 4)); z("Kernseiten KB", *(u32 *)(info + 8));
    for (i = 0; i < sizeof v; i++) { static char n[] = "Vektor 00"; n[7] = (char)('0' + (v[i] >> 4)); n[8] = "0123456789ABCDEF"[v[i] & 15]; z(n, *(u32 __far *)MK_FP(0, v[i] * 4)); }
    i = wurzel(); z("Wurzel belegt", *(u16 __far *)MK_FP(i - 1, 1) == i && *(u8 __far *)MK_FP(i - 1, 0) == 'M'); z("Bildmodus", *NIEDRIG(0x449)); z("Maske 1", inp(0x21)); z("Maske 2", inp(0xA1)); z("InDOS", *NIEDRIG(0x4E21));
    k = rtc(0); while (rtc(0) == k) ; k = rtc(0); t = TAKT; while (rtc(0) == k) ; t = TAKT - t; z("Takt stimmt", t >= 16 && t <= 20);
    z("Treiber", de(0, 0) == 0x5442); z("Treiberspeicher heil", r.x.dx);
}
static int schreib(const char *n, u32 l, int zu)
{
    int h, e; unsigned w, k; if ((e = _dos_creat(n, 0, &h)) != 0) return -e;
    while (l) { k = l > 8192 ? 8192 : (unsigned)l; if ((e = _dos_write(h, buf, k, &w)) != 0) break; l -= k; }
    if (!zu) return h; k = _dos_close(h); return -(e ? e : (int)k);
}
/* ---- Behandler, die abstuerzen ---- */
static void (__interrupt __far *alt)(void); static volatile int cnt, grenze_ = 5;
static void __interrupt __far neu8(void) { if (++cnt >= grenze_) sturz(); _chain_intr(alt); }
static void __interrupt __far neu13(void) { if (++cnt >= 4) sturz(); _chain_intr(alt); }
static void __interrupt __far neutsr(void) { if (++cnt >= grenze_) { cnt = 0; sturz(); } _chain_intr(alt); }
static void __interrupt __far neujeder(void) { if (*NIEDRIG(0x4F0) == 0x5A) int6(); _chain_intr(alt); }
static void __interrupt __far nureoi(void) { outp(0x20, 0x20); }
static void __interrupt __far neu1a(void) { r.x.ax = 0x2C00; intdos(&r, &r); _chain_intr(alt); }
/* ---- 16-Bit-DPMI ---- */
static u32 dpmi; static unsigned dpgr, dseg, rds, rcs;
static int schutz(void)                           /* 1 = im Schutzmodus */
{
    int x = 0; segread(&sg); rds = sg.ds; rcs = sg.cs; r.x.ax = 0x1687; int86x(0x2F, &r, &r, &sg); if (r.x.ax) return 0; dpmi = (u32)sg.es << 16 | r.x.di; dpgr = r.x.si;
    if (_dos_allocmem(dpgr ? dpgr : 1, &dseg)) return 0;
    _asm { mov es, dseg
        xor ax, ax
        call dword ptr dpmi
        jc nein
        mov x, 1
        nein: }
    return x;
}
static u16 i31(u16 ax, u16 bx, u16 cx, u16 dx, u16 si, u16 di) { static union REGS q; q.x.ax = ax; q.x.bx = bx; q.x.cx = cx; q.x.dx = dx; q.x.si = si; q.x.di = di; int86(0x31, &q, &q); r = q; return q.x.cflag ? 0xFFFF : q.x.ax; }
extern u32 ruf31(u16 ax, u16 bx, u16 cx, u16 es, u16 di);   /* INT 31h mit ES:DI; obere Haelfte: CF */
#pragma aux ruf31 = "push es" "mov es,dx" "int 31h" "sbb dx,dx" "pop es" parm [ax] [bx] [cx] [dx] [di] value [dx ax] modify [bx cx si di];
static void erg(const char *n, u32 v) { aus(n); aus(v >> 16 ? " CF" : " --"); z("", (long)(u16)v); }
static u16 sel(u32 bas, u16 gr) { u16 s = i31(0, 0, 1, 0, 0, 0); i31(7, s, (u16)(bas >> 16), (u16)bas, 0, 0); i31(8, s, 0, gr, 0, 0); return s; }
static u32 abb(u32 p, u32 n) { u16 e = i31(0x800, (u16)(p >> 16), (u16)p, 0, (u16)(n >> 16), (u16)n); return e == 0xFFFF ? 0 : (u32)r.x.bx << 16 | r.x.cx; }
void __declspec(naked) pm60(void) { _asm { iret } }
void __declspec(naked) rmtu(void) { _asm { retf } }
static void ring0(void);                          /* Rueckweg des Kerns mit CS = 8: PSTUBS 123h holt IP und CS vom Stapel */
#pragma aux ring0 = "push 8" "push 1234h" "db 0eah" "dw 0123h,2bh";
static void stapel60(u16 s);                      /* INT 60h mit einem Stapel im Kern */
#pragma aux stapel60 = "mov dx,ss" "mov bx,sp" "mov ss,ax" "mov sp,1000h" "int 60h" "mov ss,dx" "mov sp,bx" parm [ax] modify [bx dx];
static void fpu(void);
#pragma aux fpu = "db 0dbh,0e3h" "db 0d9h,0e8h" "db 0ddh,0d8h";

static void neupm8(void);                         /* INT 8 im Schutzmodus: stuerzt ab, sobald das Kind (Fall N) 5Ah nach 0040:00F0 geschrieben hat, sonst weiter an den Kern */
#pragma aux neupm8 = "push ds" "push ax" "mov ax,40h" "mov ds,ax" "cmp byte ptr ds:[0F0h],5Ah" "pop ax" "pop ds" "je kaputt" "db 0eah" "dw 8,2bh" "kaputt:" "db 0fh,0bh";
void __declspec(naked) pm8(void) { neupm8(); }
static void uhrpm8(void);                         /* Zeitgeber auf 1000 Hz: nur jeden 55. Takt an den Kern, sonst selbst quittieren */
#pragma aux uhrpm8 = "push ds" "push ax" "mov ax,40h" "mov ds,ax" "inc byte ptr ds:[0F1h]" "cmp byte ptr ds:[0F1h],55" "jb nur" "mov byte ptr ds:[0F1h],0" "pop ax" "pop ds" "db 0eah" "dw 8,2bh" "nur: mov al,20h" "out 20h,al" "pop ax" "pop ds" "sti" "iret";
void __declspec(naked) pmuhr(void) { uhrpm8(); }
static u32 kms(void) { de(5, 0); return (u32)r.x.bx << 16 | r.x.cx; }
static void raus(int n) { r.x.ax = 0x4C00 | n; intdos(&r, &r); }
static void rmint(u8 n) { segread(&sg); erg("0300", ruf31(0x300, n, 0, sg.ds, FP_OFF(&rm))); }
static void pm(char m)
{
    u32 a, t; u16 s; int h; u8 n; static char argn[] = "\2 N\r", arga[] = "\2 a\r", argr[] = "\3 PR\r"; static char prog[] = "A:\\BOESE.EXE", arg[] = "\5 PK\r"; volatile u8 __far *q;
    if (m == 'M') { a = 0; de(0, 0); t = (u32)r.x.bx << 16 | r.x.cx; }
    if (!schutz()) { aus("kein DPMI\r\n"); return; } segread(&sg);
    switch (m) {
    case 'M':                                     /* 0800h: Kern, Hauptspeicher, Treiber, Karte */
        z("0800 Kern", abb(0x110000UL, 4096) != 0); z("0800 ab A0000h ueber den Kern", abb(0xA0000UL, 0x100000UL) != 0); z("0800 Treiberspeicher", abb(t, 4096) != 0); z("0800 Hauptspeicher", abb(0x800000UL, 4096) != 0);
        z("0800 Geraet des Treibers", abb(0xFEC00000UL, 4096) != 0); a = abb(0xFEC00000UL - 4096, 0x4000); z("0800 ueber das Geraet hinweg", a != 0);
        z("0800 bis 4 GB ueber das Geraet", abb(0xFE000000UL, 0x2000000UL) != 0);
        a = abb(0xFD000000UL, 0x100000UL); z("0800 Bildspeicher", a != 0); if (a) { q = (u8 __far *)MK_FP(sel(a + 0x90000UL, 0xFFFF), 0); q[5] = 0xA5; q[6] = 0x5A; z("Bildspeicher lesbar", q[5] == 0xA5 && q[6] == 0x5A); }
        a = abb(0xFFFF0000UL, 0x10000UL); z("0800 BIOS vor 4 GB", a != 0); if (a) { q = (u8 __far *)MK_FP(sel(a, 0xFFFF), 0); z("BIOS lesbar", q[0xFFF0]); }   /* Sprungbefehl des Einschaltens */
        z("0800 unter 1 MB", abb(0xB8000UL, 4096) == 0xB8000UL); break;
    case 'Z':                                     /* Geraeteregister des Treibers direkt */
        q = (u8 __far *)MK_FP(sel(0x80000000UL, 0xFFFF), 0); z("Register gelesen", q[0]); break;
    case 'E':                                     /* ES:DI im Kern */
        s = sel(0xC0110000UL + 0xF000UL, 0xFFFF);
        erg("000B Kern", ruf31(0x0B, sg.ds, 0, s, 0)); memset(&rm, 0, sizeof rm); rm.eax = 0x3000; erg("0300 Kern", ruf31(0x300, 0x21, 0, s, 0x100)); erg("0500 Kern", ruf31(0x500, 0, 0, s, 0));
        s = sel(0xC0110000UL, 0xFFFF); erg("000C Kern", ruf31(0x0C, i31(0, 0, 1, 0, 0, 0), 0, s, 0)); break;
    case 'S':                                     /* ES:DI in einer Seite, die es nicht gibt */
        i31(0x501, 0, 4096, 0, 0, 0); t = (u32)r.x.bx << 16 | r.x.cx; s = sel(t + 4080, 0xFFFF); erg("0500 Seite", ruf31(0x500, 0, 0, s, 0)); s = sel(t, 15); erg("0500 Grenze 15", ruf31(0x500, 0, 0, s, 0));
        s = sel(t, 47); erg("0500 Grenze 47", ruf31(0x500, 0, 0, s, 0)); break;
    case 'T':                                     /* Programmstapel im Kern */
        i31(0x205, 0x60, sg.cs, FP_OFF(pm60), 0, 0); s = sel(0xC0110000UL + 0xF000UL, 0xFFFF); aus("INT 60h\r\n"); stapel60(s); aus("INT 60h ging durch\r\n"); break;
    case 'R': aus("Ring 0\r\n"); ring0(); break;
    case 'W': i31(0x501, 0, 4096, 0, 0, 0); break;   /* nur einmal benutzen: der Kern behaelt dabei eine Seite fuer seine Seitentabelle, der Vergleich beginnt danach */
    case 'C':                                     /* Rueckruf mit einer Struktur im Kern */
        segread(&sg); s = sel(0xC0110000UL + 0xF000UL, 0xFFFF); { u16 cs_ = sg.cs, w = 0; _asm { push ds
            push es
            mov es, s
            mov ax, cs_
            mov si, offset pm60
            mov di, 0
            mov ds, ax
            mov ax, 0303h
            int 31h
            pop es
            pop ds
            mov w, dx }
          memset(&rm, 0, sizeof rm); rm.cs = 0xC0; rm.ip = w; segread(&sg); aus("Rueckruf\r\n"); erg("0301", ruf31(0x301, 0, 0, sg.ds, FP_OFF(&rm))); } break;
    case 'L': aus("LGDT im Schutzmodus\r\n"); sturz(); break;
    case 'I': case 'A':                           /* I: Takt des Elternprogramms stuerzt ab, waehrend das Kind laeuft. A: zwei Kinder stuerzen ab (V86, Schutzmodus), das Elternprogramm laeuft weiter */
        i31(0x501, 0, 4096, 0, 0, 0); t = (u32)r.x.bx << 16 | r.x.cx; q = (u8 __far *)MK_FP(sel(t, 4095), 0); q[7] = 77; if (m == 'I') { *(u8 __far *)MK_FP(0x40, 0xF0) = 0; i31(0x205, 8, sg.cs, FP_OFF(pm8), 0, 0); }
        for (h = 0; h < 2; h++) {
            ex.env = 0; ex.off = m == 'I' ? FP_OFF(argn) : h ? FP_OFF(argr) : FP_OFF(arga); ex.seg = rds; ex.f1o = ex.f2o = 0x5C; ex.f1s = ex.f2s = _psp; memset(&rm, 0, sizeof rm); rm.eax = 0x4B00; rm.ds = rm.es = rds; rm.edx = FP_OFF(prog); rm.ebx = FP_OFF(&ex);
            rmint(0x21); z("Kind", rm.fl & 1 ? (int)(rm.eax & 0xFFFF) : 0); memset(&rm, 0, sizeof rm); rm.eax = 0x4D00; rmint(0x21); z(h ? "Code 2" : "Code 1", rm.eax & 0xFFFF);
        } z("Block", q[7]); break;
    case 'F':                                     /* fremder Block: das Kind gibt den Block des Elternprogramms frei */
        i31(0x501, 0, 4096, 0, 0, 0); t = (u32)r.x.bx << 16 | r.x.cx; h = r.x.di; z("Handle", h); q = (u8 __far *)MK_FP(sel(t, 4095), 0); q[7] = 77;
        ex.env = 0; ex.off = FP_OFF(arg); ex.seg = rds; ex.f1o = ex.f2o = 0x5C; ex.f1s = ex.f2s = _psp; memset(&rm, 0, sizeof rm); rm.eax = 0x4B00; rm.ds = rm.es = rds; rm.edx = FP_OFF(prog); rm.ebx = FP_OFF(&ex);
        rmint(0x21); z("Kind", rm.fl & 1 ? (int)(rm.eax & 0xFFFF) : 0); z("Block", q[7]); break;
    case 'K':
        for (h = 1; h < 4; h++) erg("0502 fremd", i31(0x502, 0, 0, 0, 0, h) == 0xFFFF ? 0x10000UL | r.x.ax : 0); erg("0503 fremd", i31(0x503, 0, 4096, 0, 0, 1) == 0xFFFF ? 0x10000UL | r.x.ax : 0);
        i31(0x501, 0, 4096, 0, 0, 0); erg("0502 eigen", i31(0x502, 0, 0, 0, 0, r.x.di) == 0xFFFF ? 0x10000UL : 0); break;
    case 'U':                                     /* eigener Takt mit 1000 Hz: die Uhr des Kerns gegen die Echtzeituhr */
        *(u8 __far *)MK_FP(0x40, 0xF1) = 0; i31(0x205, 8, sg.cs, FP_OFF(pmuhr), 0, 0); outp(0x43, 0x36); outp(0x40, 0xA9); outp(0x40, 4);
        n = rtc(0); while (rtc(0) == n) ; a = kms(); for (h = 0; h < 10; h++) { n = rtc(0); while (rtc(0) == n) { t = kms(); if (t < a) z("Uhr rueckwaerts", 1); } } z("Uhr 10 s", (int)(kms() - a)); outp(0x43, 0x36); outp(0x40, 0); outp(0x40, 0); break;
    case 'D':                                     /* Takt stuerzt ab, waehrend ein Treiber fuer das Programm wartet */
        i31(0x205, 8, sg.cs, FP_OFF(pm8), 0, 0); *(u8 __far *)MK_FP(0x40, 0xF0) = 0x5A; de(2, 3000); aus("nach warteauf\r\n"); break;
    case 'O': a = abb(0xF00000UL, 0x100000UL); z("0800 Karte im Speicherloch", a != 0); z("0800 dieselbe noch einmal", abb(0xF00000UL, 0x100000UL) == a); z("0800 Teil davon", abb(0xF10000UL, 0x1000) == a + 0x10000UL); z("0800 groesser", abb(0xF00000UL, 0x200000UL) != 0); z("0800 Speicher darunter", abb(0xE00000UL, 4096) != 0); break;   /* Rechner mit 15 MB */
    case 'Q':                                     /* erlaubte Randfaelle */
        i31(0x501, 0, 8192, 0, 0, 0); t = (u32)r.x.bx << 16 | r.x.cx; s = sel(t + 0x1000 - 50, 49); q = (u8 __far *)MK_FP(s, 0); for (h = 0; h < 50; h++) q[h] = 0; q[29] = 0x30;
        z("0300 genau am Segmentende", !(ruf31(0x300, 0x21, 0, s, 0) >> 16)); z("DOS-Fassung", q[28]); s = sel(t, 0xFFFF); z("000B an die Seitengrenze", !(ruf31(0x0B, sg.ds, 0, s, 0x1FF8) >> 16)); z("0800 Laenge 0", abb(0xB8000UL, 0) == 0xB8000UL);
        s = i31(0, 0, 1, 0, 0, 0); i31(7, s, (u16)(t >> 16), (u16)t, 0, 0); i31(8, s, 0, 0x0FFF, 0, 0); i31(9, s, 0xF6, 0, 0, 0); z("0500 nach unten wachsend", !(ruf31(0x500, 0, 0, s, 0x1000) >> 16)); z("0500 darunter", !(ruf31(0x500, 0, 0, s, 0xFFF) >> 16));
        z("0502 eigener Block", i31(0x502, 0, 0, 0, 0, 1) != 0xFFFF); break;
    case 'P':                                     /* Koprozessor */
        z("0E00", i31(0x0E00, 0, 0, 0, 0, 0)); aus("FNINIT\r\n"); fpu(); aus("Gleitkomma ging\r\n"); break;
    }
    aus("PM ENDE\r\n"); raus(0);
}
/* ---- Randfaelle, die ein ordentliches Programm darf: jede Zeile muss 1 sein ---- */
static u16 mv(u16 h1, u32 o1, u16 h2, u32 o2, u32 n) { *(u32 *)info = n; *(u16 *)(info + 4) = h1; *(u32 *)(info + 6) = o1; *(u16 *)(info + 10) = h2; *(u32 *)(info + 12) = o2; xm(0x0B00, 0, info); return xmsax; }
static int b87(u32 a, u32 b, u16 n)
{
    memset(info, 0, 48); *(u16 *)(info + 16) = *(u16 *)(info + 24) = 0xFFFF; *(u32 *)(info + 0x12) = a & 0xFFFFFFUL; info[0x15] = 0x93; info[0x17] = (u8)(a >> 24); *(u32 *)(info + 0x1A) = b & 0xFFFFFFUL; info[0x1D] = 0x93; info[0x1F] = (u8)(b >> 24);
    segread(&sg); sg.es = sg.ds; r.x.ax = 0x8700; r.x.cx = n; r.x.si = FP_OFF(info); int86x(0x15, &r, &r, &sg); return !r.x.cflag;
}
static u16 rw(u8 ah, int h, u16 seg, u16 off, u16 n) { r.x.ax = (u16)ah << 8; r.x.bx = h; r.x.cx = n; r.x.dx = off; sg.ds = seg; int86x(0x21, &r, &r, &sg); return r.x.cflag ? 0xFFFF : r.x.ax; }
static void erlaubt(void)
{
    int h = schreib("A:\\ERL.BIN", 200, 0), i; u16 x; u32 p, b; unsigned s, t; u8 __far *f; lseek(h, 0, 0);
    segread(&sg); b = ((u32)sg.ds << 4) + FP_OFF(buf);
    z("3Fh Laenge 0 bei FFFF:FFFF", rw(0x3F, h, 0xFFFF, 0xFFFF, 0) == 0); z("40h Laenge 0 bei FFFF:FFFF", rw(0x40, h, 0xFFFF, 0xFFFF, 0) == 0); segread(&sg); z("wieder schreiben", rw(0x40, h, sg.ds, FP_OFF(buf), 200) == 200); lseek(h, 0, 0);
    xm(0x0500, 0, 0); z("3Fh bis zum Ende der HMA", rw(0x3F, h, 0xFFFF, 0xFFF0 - 100, 100) == 100 && *(u8 __far *)MK_FP(0xFFFF, 0xFFEF) == buf[99]);
    _dos_allocmem(0x1100, &s); lseek(h, 0, 0); z("3Fh ueber die Segmentgrenze", rw(0x3F, h, s, 0xFFC0, 200) == 200); f = (u8 __far *)MK_FP(s + 0x0FFC, 0); for (i = 0; i < 200 && f[i] == buf[i]; i++) ; z("ueber die Segmentgrenze richtig", i == 200); _dos_freemem(s);
    xm(0x0900, 64, 0); x = xmsdx; z("XMS 64 KB", xmsax); xm(0x0C00, x, 0); p = (u32)xmsdx << 16 | xmsbx;
    z("0Bh Laenge 0", mv(0, 0, 0, 0, 0)); z("0Bh Laenge 0 am Blockende", mv(x, 65536UL, x, 65536UL, 0)); z("0Bh ganzer Block", mv(x, 0, x, 0, 65536UL)); z("0Bh bis zum Ende der HMA", mv(0, 0xFFFF0010UL, 0, 0xFFFF0010UL, 0xFFE0UL)); z("0Bh letztes Wort des Blocks", mv(0, b == b ? (u32)(void __far *)buf : 0, x, 65534UL, 2));
    z("87h Laenge 0", b87(b, p, 0)); z("87h ganzer Block", b87(p, p, 0x8000)); z("87h ganze HMA", b87(0x100000UL, 0x100000UL, 0x8000)); z("87h letztes Wort des Blocks", b87(b, p + 65534UL, 1)); z("87h ueber 1 MB", b87(0xFFF00UL, p, 512));
    xm(0x0D00, x, 0); xm(0x0F00, x, 0) ; xm(0x0A00, x, 0); z("0Ah", xmsax); xm(0x0900, 0, 0); z("XMS-Handle mit 0 KB", xmsax); xm(0x0A00, xmsdx, 0);
    r.x.ax = 0x6700; r.x.bx = 60; intdos(&r, &r); z("67h", !r.x.cflag); for (i = 0; i < 50; i++) if (_dos_open("A:\\ERL.BIN", 0, (int *)&t)) break; z("50 Handles", i == 50); z("Kind mit 60 Handles", spawnl(P_WAIT, "A:\\BOESE.EXE", "BOESE", "Q", NULL) == 9); while (i) close(5 + i--); close(h);
    /* eigene Verwaltung: 100 Absaetze holen, darin selbst zwei Bloecke einrichten, einer gehoert "DOS" (8) */
    _dos_allocmem(100, &s); f = (u8 __far *)MK_FP(s - 1, 0); *(u16 __far *)(f + 3) = 49; f = (u8 __far *)MK_FP(s + 49, 0); f[0] = *(u8 __far *)MK_FP(s - 1, 0); *(u8 __far *)MK_FP(s - 1, 0) = 'M'; *(u16 __far *)(f + 1) = 8; *(u16 __far *)(f + 3) = 50; _fmemcpy(f + 8, "SC\0\0\0\0\0\0", 8);
    z("eigene Bloecke: holen", !_dos_allocmem(10, &t)); z("eigene Bloecke: frei", !_dos_freemem(t)); z("eigene Bloecke: erster", !_dos_freemem(s)); z("eigene Bloecke: zweiter", !_dos_freemem(s + 50));
    aus("ERLAUBT ENDE\r\n");
}
static void ueberschreiben(void)                  /* Vektoren, Einspruenge und PSP */
{
    u16 i; _disable(); for (i = 0; i < 0x400; i++) *NIEDRIG(i) = 0xCC; for (i = 0x600; i < 0xD00; i++) *NIEDRIG(i) = 0;
    for (i = 0; i < 256; i++) *(u8 __far *)MK_FP(_psp, i) = 0; sturz();
}

int main(int c, char **v)
{
    char m = c > 1 ? v[1][0] : 0, m2 = m ? v[1][1] : 0; int h, i; u32 t; unsigned w; u16 s, __far *q;
    for (i = 0; i < 8192; i++) buf[i] = (u8)(i * 7); if (m != 'V' && m != 'G' && m != 'T') { aus("FALL "); aus(v[1]); aus("\r\n"); }
    if (m == 'P') { pm(m2); return 0; }
    switch (m) {
    case 'V': aus("VOR\r\n"); if (c > 2) { aus("HOST: SFT\r\n"); getch(); } zustand(); break;
    /* ---- residentes Programm, Kind, Erbe ---- */
    case 'R': if (m2 == 'F') { *NIEDRIG(0x4F0) = 0; alt = _dos_getvect(0x1C); _dos_setvect(0x1C, neujeder); }   /* RF: stuerzt bei jedem Takt ab, sobald das Kennzeichen steht */
        if (m2 == 'I') { outp(0x21, inp(0x21) & ~8); _dos_setvect(0x0B, nureoi); } _dos_setvect(0x60, (void (__interrupt __far *)())neu60); bleibe(); break;   /* RI: dazu IRQ 3 */
    case 'Q': r.x.ax = 0x4C09; intdos(&r, &r); break;
    case 'X': xm(0x0900, 64, 0); z("XMS-Handle", xmsdx); break;   /* endet und laesst den Block absichtlich stehen */
    case 'N': *(u8 __far *)MK_FP(0x40, 0xF0) = 0x5A; for (t = TAKT; TAKT - t < 40; ) ; aus("Kind ueberlebt\r\n"); break;
    case 'A':                                     /* Kind stuerzt ab, das Elternprogramm mit offener Datei und eigenem Vektor laeuft weiter */
        _dos_setvect(0x60, nureoi); h = schreib("A:\\KIND.BIN", 8192, 0); z("Kind Code", spawnl(P_WAIT, "A:\\BOESE.EXE", "BOESE", "a", NULL)); z("Vektor bleibt", _dos_getvect(0x60) == nureoi);
        z("Schreiben danach", _dos_write(h, buf, 8192, &w)); z("Schliessen danach", _dos_close(h)); _dos_setvect(0x60, 0); break;
    case 'B':
        if (m2 == 'P') { i60(2, 0); break; }      /* der residente Dienst stuerzt mit seiner PSP ab */
        if (m2 == 'F') { static char n[] = "A:\\HALT0.BIN"; static unsigned g; for (c = 0; c < 8; c++) { n[7] = (char)('0' + c); _dos_creat(n, 0, &h); for (i = 0; i < 20; i++) { _dos_write(h, buf, 3000, &g); if (c == 3 && i == 5) *NIEDRIG(0x4F0) = 0x5A; } if (c < 3) _dos_close(h); } break; }   /* ab der vierten Datei bleibt alles offen */
        if (m2 == 'W') { aufpsp(wurzel()); sturz(); }   /* mit der PSP des Kerns abgestuerzt */
        if (m2 == 'E') { h = schreib("A:\\ERBE.BIN", 100, 0); z("Handle", h); }   /* E: residentes Kind erbt eine offene Datei; I: residentes Kind oeffnet IRQ 3 */
        if (m2 == 'N') {                          /* selbst gebaute PSP (26h), darunter eine Datei offen */
            _dos_allocmem(16, &w); r.x.ax = 0x2600; r.x.dx = w; intdos(&r, &r); aufpsp(w); z("Handle", schreib("A:\\NEU.BIN", 100, 0)); sturz(); }
        spawnl(P_WAIT, "A:\\BOESE.EXE", "BOESE", m2 == 'I' ? "RI" : "R", NULL); z("Kind resident", i60(1, 0) == 0x5245); sturz(); break;
    case 'G':
        aus("GUT\r\n"); if (c > 2 && v[2][0] == 'S') { aus("HOST: SFT\r\n"); getch(); }
        zustand(); if (c > 2 && v[2][0] == 'R') { z("Resident da", i60(1, 0) == 0x5245); i = r.x.bx; z("Resident belegt", *(u16 __far *)MK_FP(i - 1, 1) == i && i != _psp); z("Vektor 0B", (u16)(*(u32 __far *)MK_FP(0, 0x2C) >> 16) > i);
            if (c > 3) { h = schreib("A:\\ANDERE.BIN", 0, 0); z("Resident schreibt", i60(3, (u16)atoi(v[3]))); _dos_close(h); } } z("Schreiben", -schreib("A:\\GUT.BIN", 20000UL, 1)); h = open("A:\\GUT.BIN", 0x200); i = 0; while (read(h, info, 64) == 64) { static u16 p; if (memcmp(info, buf + p, 64)) i = 1; p = (u16)((p + 64) & 8191); } close(h); z("Lesen", i);
        if (m2 == 'U' && v[1][2] == 'T' && c > 2 && v[2][0] == 'T') { aus("HOST: TASTE\r\n"); r.x.ax = 0; int86(0x16, &r, &r); z("Taste", r.h.al); z("Umschalttasten", *NIEDRIG(0x417) & 15); }
        aus("GUT ENDE\r\n"); break;
    case 'a': sturz(); break;
    case 'b': dr7(); aus("DR7 ging durch\r\n"); break;
    case 'c': ffff(); aus("FFFFh ging durch\r\n"); break;
    case 'd': stapel_(); break;
    case 'e': int6(); break;
    case 'f': int0(); break;
    case 'g':                                     /* eigener Speicherblock mit falscher Laenge */
        w = _psp; if (m2) { r.x.ax = 0x5801; r.x.bx = 2; intdos(&r, &r); r.x.ax = 0x4800; r.x.bx = 16; intdos(&r, &r); w = r.x.ax; r.x.ax = 0x5801; r.x.bx = 0; intdos(&r, &r); }   /* gH: Block ganz oben, die Laenge fuehrt hinter die HMA */
        *(u16 __far *)MK_FP(w - 1, 3) = 0xFFFF; if (m2) *(u8 __far *)MK_FP(w - 1, 0) = 'M'; r.x.ax = 0x4800; r.x.bx = 1; intdos(&r, &r); z("48h Fehler", r.x.cflag ? r.x.ax : 0); break;
    case 'h':                                     /* Kopf dahinter ueberschrieben */
        q = (u16 __far *)MK_FP(_psp + *(u16 __far *)MK_FP(_psp - 1, 3), 0); for (i = 0; i < 8; i++) q[i] = 0x3131; r.x.ax = 0x4800; r.x.bx = 1; intdos(&r, &r); z("48h Fehler", r.x.cflag ? r.x.ax : 0); break;
    case 'i':                                     /* JFT-Zeiger ins Leere */
        q = (u16 __far *)MK_FP(_psp, 0x32); q[0] = 0xFFFF; q[1] = 0xFFFF; q[2] = 0xFFFF; r.x.ax = 0x3D00; r.x.dx = FP_OFF("A:\\AUTOEXEC.BAT"); intdos(&r, &r); z("3Dh Fehler", r.x.cflag ? r.x.ax : 0); break;
    case 'j':                                     /* XMS: beide Handles 0, riesige Laenge */
        *(u32 *)info = 0xFFFFFFF0UL; *(u16 *)(info + 4) = 0; *(u32 *)(info + 6) = 0x50000000UL; *(u16 *)(info + 10) = 0; *(u32 *)(info + 12) = 0x60000000UL; xm(0x0B00, 0, info); z("0Bh", xmsax); z("Fehler", xmsbx & 0xFF); break;
    case 'k':                                     /* INT 15h/87h: Treiberspeicher, freier Speicher, eigenes XMS */
        for (i = 0; i < 4; i++) {
            static const char *n[] = { "87h in den Treiber", "87h aus dem Treiber", "87h in eigenes XMS", "87h hinter eigenes XMS" }; u32 a, b;
            if (i < 2) { de(0, 0); a = (u32)r.x.bx << 16 | r.x.cx; } else { xm(0x0900, 4, 0); h = xmsdx; xm(0x0C00, h, 0); a = (u32)xmsdx << 16 | xmsbx; if (i == 3) a += 4096; }
            segread(&sg); b = ((u32)sg.ds << 4) + FP_OFF(buf); memset(info, 0, 48); *(u16 *)(info + 16) = *(u16 *)(info + 24) = 0xFFFF; if (i == 1) { t = a; a = b; b = t; }
            *(u32 *)(info + 0x12) = b & 0xFFFFFFUL; info[0x15] = 0x93; info[0x17] = (u8)(b >> 24); *(u32 *)(info + 0x1A) = a & 0xFFFFFFUL; info[0x1D] = 0x93; info[0x1F] = (u8)(a >> 24);
            sg.es = sg.ds; r.x.ax = 0x8700; r.x.cx = 64; r.x.si = FP_OFF(info); int86x(0x15, &r, &r, &sg); z(n[i], r.x.cflag ? r.h.ah : 0); if (i > 1) { xm(0x0D00, h, 0); xm(0x0A00, h, 0); }
        } break;
    case 'l': aus("JMP 0060:0000\r\n"); null_(); break;
    case 'm': aus("JMP 0060:0038\r\n"); weiter_(); break;
    case 'n': if (m2 == 'K') { q = (u16 __far *)MK_FP(wurzel() - 1, 0); for (i = 0; i < 8; i++) q[i] = 0; sturz(); } ueberschreiben(); break;   /* nK: Kopf des ersten Speicherblocks */
    case 'o':                                     /* alles verstellt: Vektoren, Bild, Zeitgeber, Tastatur, PIC, XMS, offene Datei */
        schreib("A:\\OFFEN.BIN", 100, 0); xm(0x0900, 256, 0); xm(0x0C00, xmsdx, 0); r.x.ax = 0x13; int86(0x10, &r, &r); _disable();
        outp(0x43, 0x36); outp(0x40, 0); outp(0x40, 16); outp(0x64, 0xAD); outp(0x21, inp(0x21) | 0x02); *NIEDRIG(0x417) = 0x0F; *(u16 __far *)MK_FP(0, 0x41A) = 0x20;
        for (i = 8; i < 0x22; i++) { *(u16 __far *)MK_FP(0, i * 4) = FP_OFF(nureoi); segread(&sg); *(u16 __far *)MK_FP(0, i * 4 + 2) = sg.cs; } _enable(); sturz(); break;
    case 'D': alt = _dos_getvect(8); _dos_setvect(8, neu8); de(2, 3000); aus("nach warteauf\r\n"); break;   /* Takt stuerzt ab, waehrend ein Treiber wartet */
    case 'E': erlaubt(); break;
    case 'p':                                     /* Takt stuerzt ab, waehrend der Kern auf Diskette schreibt */
        alt = _dos_getvect(8); _dos_setvect(8, neu8); for (;;) schreib("A:\\TAKT.BIN", 30000UL, 1); break;
    case 'q': alt = _dos_getvect(0x13); _dos_setvect(0x13, neu13); schreib("A:\\DREIZ.BIN", 30000UL, 1); break;   /* Haken an INT 13h stuerzt ab */
    case 'r': alt = _dos_getvect(0x1A); _dos_setvect(0x1A, neu1a); r.x.ax = 0x2C00; intdos(&r, &r); z("2Ch", r.h.ch); break;   /* INT 1Ah ruft DOS, DOS ruft INT 1Ah */
    case 's': xm(0x0500, 0, 0); r.x.ax = 0x3F00; r.x.bx = open("A:\\RDKERN.BIN", 0x200); r.x.cx = 0xFFF0; r.x.dx = 0; sg.ds = 0xFFFF; int86x(0x21, &r, &r, &sg); z("3Fh nach FFFF:0", r.x.cflag ? -1 : 0); break;   /* Puffer reicht ueber die HMA hinaus */
    case 't':                                     /* INT 25h mit zu vielen Sektoren */
        _asm { mov al, 0
            mov cx, 1200
            mov dx, 0
            mov bx, offset buf
            push si
            push di
            push bp
            push ds
            mov si, 9000h
            mov ds, si
            int 25h
            pop ax
            pop ds
            pop bp
            pop di
            pop si
            mov ax, 0
            adc ax, 0
            mov i, ax }
        z("25h Fehler", i); break;
    case 'T':                                     /* resident: laesst das Vordergrundprogramm nach der angegebenen Zahl Takte abstuerzen */
        grenze_ = atoi(v[2]); alt = _dos_getvect(0x1C); _dos_setvect(0x1C, neutsr); bleibe(); break;
    /* ---- Kernfehler und Einzeltests ---- */
    case 'u': if (m2) { r.x.ax = 0x4F02; r.x.bx = 0x101; int86(0x10, &r, &r); } else { r.x.ax = 0x13; int86(0x10, &r, &r); } schreib("A:\\OFFEN.BIN", 100, 0); aus("KERNFEHLER\r\n"); de(3, 0); break;
    case 'v': if (m2 == 'N') { aus("TIEF\r\n"); de(4, 0); break; } if (m2) { r.x.ax = 0x13; int86(0x10, &r, &r); } aus("TIEF\r\n"); de(1, 0); z("Rekursion", r.x.bx); break;
    case 'w':                                     /* Mitternacht und stehender Takt */
        r.x.ax = 0x2A00; intdos(&r, &r); r.x.ax = 0x2B00; r.x.cx = 2026; r.x.dx = 0x0C1F; intdos(&r, &r); i = rtc(0); while (rtc(0) == i) ;
        _disable(); TAKT = 0x1800AEUL; _enable(); i = rtc(0); de(2, 3000); w = r.x.ax; s = rtc(0); h = (s >> 4) * 10 + (s & 15) - (i >> 4) * 10 - (i & 15); if (h < 0) h += 60; z("warteauf 3 s", h); z("Ergebnis", w);
        r.x.ax = 0x2A00; intdos(&r, &r); z("Jahr", r.x.cx); z("Monat", r.h.dh); z("Tag", r.h.dl); r.x.ax = 0x2A00; intdos(&r, &r); z("Tag nochmal", r.h.dl);
        alt = _dos_getvect(8); _dos_setvect(8, nureoi); i = rtc(0); aus("Takt steht\r\n"); de(2, 2000); s = rtc(0); h = (s >> 4) * 10 + (s & 15) - (i >> 4) * 10 - (i & 15); if (h < 0) h += 60; _dos_setvect(8, alt); z("warteauf 2 s", h); break;
    case 'x':                                     /* Protokollring */
        for (i = 0; i < 700; i++) { static char t[] = "Ringzeile 0000 ..............\n"; int k = i, j; for (j = 13; j > 9; j--) { t[j] = (char)('0' + k % 10); k /= 10; } d7(0xD704, t, 0, 0); }
        for (t = 0; (w = d7(0xD705, buf, (u16)t, 4096)) != 0; t += w) { static char l[32]; memcpy(info, buf + (w > 31 ? w - 31 : 0), 31); info[31] = 0; if (!t) { memcpy(l, buf, 31); z("Anfang ist Zeile 0", strstr(l, "RD2-Kern") != 0); } }
        z("Ring Bytes", t); z("Ende ist Zeile 699", strstr((char *)info, "Ringzeile 0699") != 0); break;
    case 'y':                                     /* COM1: hat der Kern die Schnittstelle angefasst? */
        z("LCR", inp(0x3FB)); z("MCR", inp(0x3FC)); w = d7(0xD705, buf, 0, 4096); buf[w] = 0; z("Protokoll lesbar", strstr((char *)buf, "RD2-Kern") != 0); break;
    case 'z':                                     /* Fehlstart eines Treibers, 20-mal */
        { u32 a, b, k1, k2; u16 p1, p2, e = 0; long cf8 = 0; de(0, 0); d7(0xD701, info, 0, 0); a = *(u32 *)(info + 4); k1 = *(u32 *)(info + 8);
          _asm { mov eax, 80000904h
            mov dx, 0CF8h
            out dx, eax
            mov dx, 0CFCh
            in ax, dx
            and ax, 0FFFBh
            out dx, ax
            mov p1, ax }
          for (i = 0; i < 20; i++) e = d7(0xD703, "A:\\TESTF.K32 FEHLER", 0, 0); d7(0xD701, info, 0, 0); b = *(u32 *)(info + 4); k2 = *(u32 *)(info + 8);
          _asm { mov eax, 80000904h
            mov dx, 0CF8h
            out dx, eax
            mov dx, 0CFCh
            in ax, dx
            mov p2, ax }
          z("D703h", e); z("KB verloren", a - b); z("Kernseiten KB verloren", k1 - k2); z("Busmaster", p2 & 4); z("DMA 1 laeuft", (outp(0x0C, 0), i = inp(3), i |= inp(3) << 8, i)); } break;
    }
    aus("FALL ENDE\r\n"); return 0;
}
