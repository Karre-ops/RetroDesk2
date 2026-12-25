/* USBFALL.C - einzelne Fehlerfaelle fuer test/usbk32.sh (Teil fall) und test/k32.sh (a20) am DOS-freien Kern, gesteuert von
 * test/k32/fall.py. Der Buchstabe in der Befehlszeile waehlt den Fall, Ergebnisse als "Name = Zahl" auf COM1. "HOST: x" bittet das Skript
 * um eine Handlung und wartet auf eine Taste. GPL v2 oder spaeter. */
#include <dos.h>
#include <conio.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#include <bios.h>
#include <process.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
static u8 buf[8192], info[64]; static union REGS r; static struct SREGS sg; static volatile int n24; static struct find_t ft;
#define TAKT (*(volatile u32 __far *)MK_FP(0x40, 0x6C))
static void aus(const char *s) { for (; *s; s++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *s); } }
static void z(const char *s, long v) { static char t[14]; aus(s); aus(" = "); ltoa(v, t, 10); aus(t); aus("\r\n"); }
static void warte(u16 n) { u32 t = TAKT; while (TAKT - t < n) ; }
static void host(const char *s) { aus("HOST: "); aus(s); aus("\r\n"); _bios_keybrd(_KEYBRD_READ); warte(4); }
static int __far f24(unsigned a, unsigned b, unsigned __far *c) { (void)a; (void)b; (void)c; n24++; return _HARDERR_FAIL; }
static u16 d5(u8 al, u8 bl) { segread(&sg); sg.es = sg.ds; r.x.ax = 0xD500 | al; r.x.bx = bl; r.x.cx = 0; r.x.di = FP_OFF(info); int86x(0x2F, &r, &r, &sg); return r.x.ax & 0xFF; }
static int finde(const char *n) { return _dos_findfirst(n, 0x16, &ft); }
static int schreib(const char *n, u32 l, int zu)  /* Fehler oder Handle (zu = 0) */
{
    int h, e; unsigned w, k; if ((e = _dos_creat(n, 0, &h)) != 0) return -e;
    while (l) { k = l > 8192 ? 8192 : (unsigned)l; if ((e = _dos_write(h, buf, k, &w)) != 0) break; l -= k; }
    if (!zu) return h; k = _dos_close(h); return -(e ? e : (int)k);
}

/* ---- Programmende aus dem Takt ---- */
static void (__interrupt __far *alt8)(void); static volatile int cnt, grenze_ = 3;
static void __interrupt __far neu8(void)
{
    if (++cnt == grenze_) { _dos_setvect(8, alt8); outp(0x20, 0x20); _asm { mov ax,4C07h
 int 21h } }
    _chain_intr(alt8);
}
static void __interrupt __far neu8b(void)         /* ohne EOI, Vektor zeigt schon wieder auf den alten */
{
    if (++cnt == 3) { _dos_setvect(8, alt8); _asm { mov ax,4C08h
 int 21h } }
    _chain_intr(alt8);
}
/* ---- 16-Bit-DPMI ---- */
static u32 dpmi; static unsigned dpgr, dseg, cntp = 3;
static int schutz(void)                           /* 1 = im Schutzmodus */
{
    int x = 0; r.x.ax = 0x1687; int86x(0x2F, &r, &r, &sg); if (r.x.ax) return 0; dpmi = (u32)sg.es << 16 | r.x.di; dpgr = r.x.si;
    if (_dos_allocmem(dpgr ? dpgr : 1, &dseg)) return 0;
    _asm { mov es, dseg
        xor ax, ax
        call dword ptr dpmi
        jc nein
        mov x, 1
        nein: }
    return x;
}
void __declspec(naked) pm8(void)                  /* Takt im Schutzmodus; Selektor 7Fh zeigt auf die Daten */
{
    _asm { push ax
        push ds
        mov ax, 7Fh
        mov ds, ax
        dec cntp
        jnz raus
        mov al, 20h
        out 20h, al
        mov ax, 4C09h
        int 21h
        raus: mov al, 20h
        out 20h, al
        pop ds
        pop ax
        iret }
}
static u16 i31(u16 ax, u16 bx, u16 cx, u16 dx, u16 si, u16 di) { static union REGS q; q.x.ax = ax; q.x.bx = bx; q.x.cx = cx; q.x.dx = dx; q.x.si = si; q.x.di = di; int86(0x31, &q, &q); r = q; return q.x.cflag ? 0xFFFF : q.x.ax; }
extern u32 ruf2f(u16 ax, u16 bx, u16 cx, u16 es, u16 di);
#pragma aux ruf2f = "push es" "mov es,dx" "clc" "int 2Fh" "sbb dx,dx" "pop es" parm [ax] [bx] [cx] [dx] [di] value [dx ax] modify [bx cx si di];
extern u32 ruf2fs(u16 ax, u16 ds, u16 si);
#pragma aux ruf2fs = "push ds" "mov ds,dx" "clc" "int 2Fh" "sbb dx,dx" "pop ds" parm [ax] [dx] [si] value [dx ax] modify [bx cx di es];
static void erg(const char *n, u32 v) { aus(n); aus(v >> 16 ? " CF" : " --"); z("", (long)(u16)v); }
static u16 sel(u32 bas, u16 gr) { u16 s = i31(0, 0, 1, 0, 0, 0); i31(7, s, (u16)(bas >> 16), (u16)bas, 0, 0); i31(8, s, 0, gr, 0, 0); return s; }
static u32 dsbas(void) { segread(&sg); i31(6, sg.ds, 0, 0, 0, 0); return (u32)r.x.cx << 16 | r.x.dx; }

/* ---- PCI: dem Controller den Speicherzugriff nehmen. Am Port bleibt der Stick verbunden, jede Uebertragung laeuft in die Zeitgrenze ---- */
static u32 pciadr; static u16 pcibef; static volatile u16 anin;
static void bme(int an) { u32 a = pciadr; u16 v = (u16)(an ? pcibef : pcibef & ~4); _asm { mov eax, a
        mov dx, 0CF8h
        out dx, eax
        mov ax, v
        mov dx, 0CFCh
        out dx, ax } }
static void pcihol(void) { u32 a; u16 v; d5(4, 0); a = pciadr = 0x80000004UL | (u32)info[1] << 16 | (u32)info[2] << 8; _asm { mov eax, a
        mov dx, 0CF8h
        out dx, eax
        mov dx, 0CFCh
        in ax, dx
        mov v, ax } pcibef = v; }
static void (__interrupt __far *alt1c)(void);
static void __interrupt __far neu1c(void) { if (anin && !--anin) bme(1); _chain_intr(alt1c); }

static void kind(const char *art) { char t[40]; u32 t0; strcpy(t, "Kind "); strcat(t, art); z(t, spawnl(P_WAIT, "A:\\USBFALL.EXE", "USBFALL", art, 0)); t0 = TAKT; strcpy(t, "Suche nach "); strcat(t, art); z(t, d5(1, 0)); warte(5); strcpy(t, "Inhalt nach "); strcat(t, art); z(t, finde("F:\\*.*")); }

int main(int c, char **v)
{
    char m = c > 1 ? v[1][0] : 0, m2 = m ? v[1][1] : 0; int h, e, i; unsigned w; u32 t, n; u16 s;
    for (i = 0; i < 8192; i++) buf[i] = (u8)(i * 7); _harderr(f24);
    if (m == 'K') {                               /* Kindprogramm: endet aus dem Taktbehandler mit 7, 8 oder 9 */
        if (m2 == 'P') { if (!schutz()) return 1; t = dsbas(); if (i31(0x0D, 0x7F, 0, 0, 0, 0) == 0xFFFF) return 2; i31(7, 0x7F, (u16)(t >> 16), (u16)t, 0, 0); i31(8, 0x7F, 0, 0xFFFF, 0, 0);
            segread(&sg); i31(0x205, 8, sg.cs, FP_OFF(pm8), 0, 0); if (v[1][2] == 'S') { ruf2f(0xD503, 0, 0, sg.ds, FP_OFF(info)); ruf2f(0xD501, 0, 0, sg.ds, FP_OFF(info)); aus("SUCHE ZU KURZ\r\n"); } for (;;) ; }
        alt8 = _dos_getvect(8); _dos_setvect(8, m2 == 'E' ? neu8b : neu8);
        if (m2 == 'S' || m2 == 'E') { d5(3, 0); d5(1, 0); aus("SUCHE ZU KURZ\r\n"); }   /* erst auswerfen: sonst laeuft der Controller durch, und die Suche ist vor dem dritten Takt fertig */
        if (m2 == 'W') { grenze_ = 12; for (;;) schreib("F:\\KIND.BIN", 60000UL, 1); }   /* Ende mitten im Schreiben */
        for (;;) ;
    }
    switch (m) {
    case 'F':                                     /* der Speicher bestaetigt SYNCHRONIZE CACHE nie */
        z("Suche", d5(1, 0)); z("Schreiben", -schreib("F:\\X.BIN", 8192, 1)); z("D503h", d5(3, 0));
        z("Suche", d5(1, 0)); z("Schreiben", -schreib("F:\\Y.BIN", 8192, 1)); z("Suche", d5(1, 0)); z("D503h nach Suche", d5(3, 0)); break;
    case 'C':                                     /* zwei gleiche Sticks oder Tausch waehrend der Suche */
        z("Suche", d5(1, 0)); z("F: HALLOA", finde("F:\\HALLOA.TXT")); z("G: HALLOB", finde("G:\\HALLOB.TXT")); h = -1; if (m2 == 'O') h = schreib("F:\\OFFEN.BIN", 5000, 0);
        r.x.ax = 0xD700; int86(0x2F, &r, &r); if (r.x.ax != 0x5244 && m2 != 'N') { r.h.ah = 0x0D; intdos(&r, &r); }   /* unter DOS schreibt das Programm die Puffer vor der Suche, der Kern tut es selbst; N: ohne */
        aus("JETZT\r\n"); t = TAKT; z("Suche", d5(1, 0)); z("Suche Takte", TAKT - t); host("GETAUSCHT");   /* erst weiter, wenn der Tausch vorbei ist, auch wenn er nach der Suche kam */
        if (h > 0) { z("offenes Handle", _dos_write(h, buf, 100, &w)); _dos_close(h); } warte(5); z("F: HALLOA danach", finde("F:\\HALLOA.TXT")); z("F: HALLOB danach", finde("F:\\HALLOB.TXT")); z("G: HALLOB danach", finde("G:\\HALLOB.TXT"));
        z("Schreiben", -schreib("F:\\NEU.BIN", 8192, 1)); break;
    case 'P':                                     /* pausenlos fragen, waehrend der Stick abgezogen (P) oder die Diskette in B: gewechselt wird (PB) */
        if (m2 == 'B') { z("B: HALLOA", finde("B:\\HALLOA.TXT")); } else { host("AN A"); z("Suche", d5(1, 0)); z("F: HALLOA", finde("F:\\HALLOA.TXT")); }
        aus("JETZT\r\n"); t = TAKT; n = 0; do { e = finde(m2 == 'B' ? "B:\\HALLOA.TXT" : "F:\\HALLOA.TXT"); n++; } while (!e && TAKT - t < 200);
        z("Schleife Fehler", e); z("Takte", TAKT - t); z("Aufrufe", n); if (m2 == 'B') z("B: HALLOB", finde("B:\\HALLOB.TXT")); break;
    case 'L':                                     /* der Stick geht, waehrend eine Uebertragung laeuft (das Skript bremst ihn auf 4 KB/s) */
        z("Suche", d5(1, 0)); z("Oeffnen", e = _dos_open("F:\\GROSS.BIN", 0, &h)); host("BREMSE"); aus("JETZT\r\n"); t = TAKT; n = 0; e = 0;
        while (!e && TAKT - t < 300) { w = 0; e = _dos_read(h, buf, 8192, &w); if (!w) break; n++; }
        z("Lesen Fehler", e); z("Takte", TAKT - t); z("Bloecke", n); break;
    case 'E':                                     /* Programmende, waehrend der Treiber wartet */
        z("Suche", d5(1, 0)); z("Inhalt", finde("F:\\*.*")); if (m2) kind(v[1] + 1); else { kind("K"); kind("KS"); kind("KE"); kind("KP"); kind("KPS"); host("BREMSE"); kind("KW"); host("LOS"); } z("Schreiben", -schreib("F:\\NACH.BIN", 8192, 1)); z("D503h", d5(3, 0)); z("InDOS", *(u8 __far *)MK_FP(0, 0x4E21)); break;
    case 'Z':                                     /* Zeitueberschreitung bei verbundenem Port */
        z("Suche", d5(1, 0)); h = schreib("F:\\ZEIT.BIN", 5000, 0); pcihol(); alt1c = _dos_getvect(0x1C); _dos_setvect(0x1C, neu1c); warte(3);
        anin = 70; bme(0); t = TAKT; z("gestoert", finde("F:\\HALLOA.TXT")); z("Takte", TAKT - t); while (anin) ; warte(4);
        z("danach", finde("F:\\HALLOA.TXT")); z("Rest schreiben", _dos_write(h, buf + 5000, 3192, &w)); z("Schliessen", _dos_close(h));
        for (i = 0; i < 4; i++) { bme(0); anin = 0; warte(3); z("aus", finde("F:\\HALLOA.TXT")); } t = TAKT; z("aus", finde("F:\\HALLOA.TXT")); z("abgemeldet, Takte", TAKT - t); bme(1);
        _dos_setvect(0x1C, alt1c); z("Suche danach", d5(1, 0)); z("Inhalt", finde("F:\\HALLOA.TXT")); break;
    case 'D':                                     /* Puffer aus dem Schutzmodus */
        z("Suche", d5(1, 0)); if (!schutz()) { aus("kein DPMI\r\n"); break; } segread(&sg); t = dsbas();
        if (m2 == 'S') { i31(0x501, 0, 4096, 0, 0, 0); t = (u32)r.x.bx << 16 | r.x.cx; s = sel(t + 4080, 0xFFFF); erg("D502 Seite", ruf2f(0xD502, 0, 0, s, 0)); goto ende; }   /* der Puffer reicht in eine Seite, die es nicht gibt */
        memset(info, 0xAA, 64); erg("D502 gut", ruf2f(0xD502, 0, 0, sg.ds, FP_OFF(info))); z("Byte 0", info[0]); z("Byte 31", info[31]); z("Byte 32", info[32]);
        s = sel(t + FP_OFF(info), 15); memset(info, 0xAA, 64); erg("D502 Grenze 15", ruf2f(0xD502, 0, 0, s, 0)); z("Byte 16", info[16]);
        erg("D502 Selektor 0", ruf2f(0xD502, 0, 0, 0, 0));
        s = sel(t + FP_OFF(info), 31); memset(info, 0xAA, 64); erg("D502 Grenze 31", ruf2f(0xD502, 0, 0, s, 0)); z("Byte 0", info[0]);
        memset(buf, 0, 64); erg("D701 gut", ruf2f(0xD701, 0, 0, sg.ds, FP_OFF(buf))); z("Prozessor", buf[16]);
        erg("D704 gut", ruf2fs(0xD704, sg.ds, FP_OFF("Text aus dem Schutzmodus\n")));
        i31(0x501, 0, 4096, 0, 0, 0); t = (u32)r.x.bx << 16 | r.x.cx; s = sel(t + 4080, 0xFFFF);
        aus("Seitengrenze\r\n"); erg("D506 lang", ruf2f(0xD506, 0, 8000, s, 0)); erg("D705 lang", ruf2f(0xD705, 0, 8000, s, 0)); { u8 __far *q = (u8 __far *)MK_FP(s, 0); for (i = 0; i < 16; i++) q[i] = 'x'; } erg("D704 ohne Ende", ruf2fs(0xD704, s, 0));
        erg("D502 Seite", ruf2f(0xD502, 0, 0, s, 0)); ende: aus("ENDE\r\n"); r.x.ax = 0x4C00; intdos(&r, &r);
    case 'A':                                     /* A20 ueber den Tastaturcontroller; 1 D1h, 2 DDh, 3 D1h an und aus, 4 FDh */
#define FREI() while (inp(0x64) & 2)
        aus("A20\r\n"); _disable(); FREI(); if (m2 == '1' || m2 == '3') { outp(0x64, 0xD1); FREI(); outp(0x60, 0xDD); } if (m2 == '2') outp(0x64, 0xDD); if (m2 == '4') outp(0x64, 0xFD); if (m2 == '3') { FREI(); outp(0x64, 0xD1); FREI(); outp(0x60, 0xDF); } FREI(); _enable();
        warte(3); r.x.ax = 0x3000; intdos(&r, &r); z("DOS", r.h.al); z("92h", inp(0x92) & 2);
        t = TAKT; while (TAKT == t) ; t = TAKT; for (n = 0; TAKT - t < 9; n++) inp(0x64); z("Lesen von 64h je Takt", n / 9); t = TAKT; for (n = 0; TAKT - t < 9; n++) inp(0x61); z("Lesen von 61h je Takt", n / 9);
        host("TASTE"); outp(0x60, 0xED); FREI(); warte(1); outp(0x60, 0); warte(1); host("TASTE"); aus("NEUSTART\r\n"); FREI(); outp(0x64, 0xFE); warte(18); aus("kein Neustart\r\n"); break;
    }
    aus("ENDE\r\n"); return 0;
}
