/* STROM.C - Testprogramm fuer test/strom.sh: arbeitet A:\PLAN.TXT ab und schreibt nach jedem Befehl per INT 13h eine Marke auf die Platte,
 * damit der Host im Mitschnitt sieht, was bis dahin fertig gemeldet war. GPL v2 oder spaeter.
 *   N Datei Kennung Fassung Laenge Stueck    anlegen oder ueberschreiben      A Datei Kennung Fassung Laenge Stueck    auf Laenge anhaengen
 *   Y wie N, mit AH=68h vor dem Schliessen   G Pfad Attribut lesen   F AH=0Dh   W Takte  nur rechnen, kein INT 21h   T Takte Art  auf eine Taste warten
 *   C Takte  CD lesen ohne DOS   L Datei Laenge Takte  oeffnen, so lange rechnen, dann lesen: alles oder ein Fehler
 *   (16, 21 = INT 16h, INT 21h AH=08h; 2F = Leerlauf mit 1680h)   H Zahl  alle 5 Takte eine Datei Hn.DAT   X Art  ohne Umschweife Neustart, Aus, Absturz
 * Aufruf: S = nach jedem Befehl AH=0Dh, Fehler meldet der naechste Aufruf; weiter nach Fehlern. U = wie S ohne AH=0Dh.
 *         M = Marken mit Takt ueber DOS in die vorhandene Datei C:\MARKE.DAT: anders als INT 13h loesen sie kein Leeren aus
 *   Z wie N, zwei Dateien abwechselnd        K Datei Laenge  kuerzen          D Datei   M alt neu   O Ordner   R Ordner */
#include <dos.h>
#include <io.h>
#include <fcntl.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <direct.h>
#include <conio.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
static u8 buf[8192 + 512], mk[512]; static char zeile[160], *w[16]; static int nw, nr, mh = -1;
static void aus(const char *s) { for (; *s; s++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *s); } }
static int __far fehler24(unsigned a, unsigned b, unsigned __far *c) { (void)a; (void)b; (void)c; return _HARDERR_FAIL; }
static void sektor(u8 *p, const char *id, u16 ver, u32 blk) { int i, n; n = sprintf((char *)p, "%-8s %04u %08lu ", id, ver, blk); for (i = n; i < 512; i++) p[i] = (u8)(blk * 7 + i + ver); }
static void fuelle(const char *id, u16 ver, u32 ab, unsigned n)   /* n Bytes ab Dateistelle ab, nach buf + ab % 512 */
{
    u32 b; unsigned k = 0; for (b = ab >> 9; b <= (ab + n - 1) >> 9; b++, k += 512) sektor(buf + k, id, ver, b);
}
static int teil(int h, char **a, u32 *p) /* ein Stueck; 1 = fertig, -1 Fehler */
{
    u32 ende = atol(a[3]); unsigned n = atoi(a[4]), g; if (*p >= ende) return 1; if (n > ende - *p) n = (unsigned)(ende - *p);
    fuelle(a[1], atoi(a[2]), *p, n); if (_dos_write(h, buf + (unsigned)(*p & 511), n, &g) || g != n) return -1; *p += n; return 0;
}
static u16 uhr(void) { return *(volatile u16 __far *)MK_FP(0x40, 0x6C); }
static volatile int rest; static void (__interrupt __far *alt1c)();
static void __interrupt __far neu1c(void) { if (rest > 0 && !--rest) { _asm { mov ah, 5
        mov cx, 1C0Dh
        int 16h } } _chain_intr(alt1c); }
static int marke(void)
{
    unsigned w;
    static struct { u8 n, r; u16 z; void __far *p; u32 lba, hoch; } pk; union REGS r; struct SREGS s;
    memset(mk, 0, 512); sprintf((char *)mk, "RDMARKE %d %u ", nr, uhr()); if (mh >= 0) { lseek(mh, 0, 0); return _dos_write(mh, mk, 512, &w) || w != 512; } pk.n = 16; pk.z = 1; pk.p = mk; pk.lba = 1 + nr % 60; segread(&s);
    r.x.ax = 0x4300; r.x.dx = 0x80; r.x.si = (u16)&pk; int86x(0x13, &r, &r, &s); return r.x.cflag;
}
static void (__interrupt __far *alt8)(); static void __interrupt __far neu8(void) { outp(0x20, 0x20); }   /* ruft das BIOS nicht: dessen Uhr steht */
static u32 pmein; static u8 cdp[16384]; static unsigned cdzahl;
static u16 rmds; static struct { u16 di, dih, si, sih, bp, bph, n, nh, bx, bxh, dx, dxh, cx, cxh, ax, axh, fl, es, ds, fs, gs, ip, cs, sp, ss; } rm;
static void rmint(u8 n)                           /* Interrupt im Realmodus aus dem Schutzmodus */
{
    rm.es = rm.ds = rmds; rm.fl = 0; rm.sp = rm.ss = 0;
    _asm { push es
        push di
        push ds
        pop es
        mov di, offset rm
        mov ax, 0300h
        mov bl, n
        xor bh, bh
        xor cx, cx
        int 31h
        pop di
        pop es }
}
static void dpmi(int cd)
{
    union REGS r; struct SREGS s; unsigned g, da = 0; segread(&s); rmds = s.ds; r.x.ax = 0x1687; int86x(0x2F, &r, &r, &s); if (r.x.ax) { aus("FEHL kein DPMI\r\n"); return; }
    pmein = (u32)s.es << 16 | r.x.di; if (_dos_allocmem(r.x.si ? r.x.si : 1, &g)) { aus("FEHL Speicher\r\n"); return; }
    _asm { mov es, g
        xor ax, ax
        call dword ptr pmein
        jc nein
        mov da, 1
        nein: }
    if (da && cd) {                               /* CD ueber INT 31h AX=0300h lesen, waehrend Gesammeltes faellig wird */
        u16 t1 = 0, t; aus("SCHUTZMODUS\r\n");
        for (;;) {
            rm.ax = 0; rmint(0x1A); t = rm.dx;
            if (!t1 || t - t1 > 21) { rm.ax = 0x3C00; rm.cx = 0; rm.dx = (u16)"C:\\PM.DAT"; rmint(0x21); if (!(rm.fl & 1)) { rm.bx = rm.ax; rm.ax = 0x3E00; rmint(0x21); } if (rm.fl & 1) aus("FEHL PM.DAT\r\n"); t1 = t; aus("NEU\r\n"); }
            rm.ax = 0x1508; rm.bx = (u16)cdp; rm.cx = 3; rm.dx = 8; rm.si = 0; rm.di = 16; rmint(0x2F); if (rm.fl & 1) aus("FEHL CD\r\n"); else if (!(++cdzahl & 63)) aus("CD\r\n");
        }
    }
    aus(da ? "SCHUTZMODUS\r\n" : "FEHL DPMI\r\n"); for (;;) ;
}
static int tu(void)
{
    int h, g, e = 0, e2 = 0; u32 p = 0, q = 0; union REGS r; unsigned x; u16 t0 = uhr(); static char n[24], kn[8]; char *a[5];
    switch (w[0][0]) {
    case 'N': if (_dos_creat(w[1], 0, &h)) return 1; do e = teil(h, w + 1, &p); while (!e); return _dos_close(h) || e < 0;
    case 'Y': if (_dos_creat(w[1], 0, &h)) return 1; do e = teil(h, w + 1, &p); while (!e); r.h.ah = 0x68; r.x.bx = h; intdos(&r, &r); if (r.x.cflag) e = -1; return _dos_close(h) || e < 0;
    case 'C': {                                   /* C Takte: Sektoren 16 bis 23 der CD D: ueber INT 2Fh AX=1508h lesen und vergleichen */
        static u8 cd[16384]; struct SREGS s; u32 su, erst = 0; long n = 0, schlecht = 0; segread(&s); s.es = s.ds;
        while ((u16)(uhr() - t0) < atoi(w[1])) {
            r.x.ax = 0x1508; r.x.bx = (u16)cd; r.x.cx = 3; r.x.si = 0; r.x.di = 16; r.x.dx = 8; cd[0] = 0; int86x(0x2F, &r, &r, &s);
            for (su = 0, x = 0; x < 16384; x += 2) su = su * 3 + *(u16 *)(cd + x); if (r.x.cflag || n && su != erst) schlecht++; if (!n++) erst = su;
        }
        sprintf(zeile, "CD %ld mal gelesen, %ld schlecht\r\n", n, schlecht); aus(zeile); return schlecht || n < 20; }
    case 'G': return _dos_getfileattr(w[1], &x);
    case 'L': {                                   /* L Datei Laenge Takte: oeffnen, abwarten, Fehlermeldung abholen lassen, dann lesen: alles oder ein Fehler */
        u32 l = 0; if (_dos_open(w[1], 0, &h)) return 1; while ((u16)(uhr() - t0) < atoi(w[3])) ;
        _dos_getfileattr("C:\\EINS", &x); do { x = 0; e = _dos_read(h, buf, 512, &x); l += x; } while (!e && x); _dos_close(h);
        sprintf(zeile, "GELESEN %lu Fehler %d\r\n", l, e); aus(zeile); return !e && l != (u32)atol(w[2]); }
    case 'W': while ((u16)(uhr() - t0) < atoi(w[1])) ; return 0;
    case 'T':
        if (w[2][1] == 'F') { while ((u16)(uhr() - t0) < atoi(w[1])) { r.x.ax = 0x1680; int86(0x2F, &r, &r); } return 0; }
        alt1c = _dos_getvect(0x1C); rest = atoi(w[1]); _dos_setvect(0x1C, neu1c); r.h.ah = w[2][0] == '1' ? 0 : 8; int86(w[2][0] == '1' ? 0x16 : 0x21, &r, &r); _dos_setvect(0x1C, alt1c); return 0;
    case 'H':
        for (g = 0; g < atoi(w[1]); g++) {
            sprintf(n, "C:\\H%d.DAT", g); sprintf(kn, "H%d", g); a[1] = kn; a[2] = "1"; a[3] = a[4] = "2000"; p = 0; if (_dos_creat(n, 0, &h) || teil(h, a, &p)) return 1;
            if (_dos_close(h) || marke()) return 1; while ((u16)(uhr() - t0) < 5 * (g + 1)) ;
        } return 0;
    case 'X':
        switch (w[1][0]) {
        case '6': outp(0x64, 0xFE); break; case '9': outp(0x92, inp(0x92) | 1); break; case 'I': int86(0x19, &r, &r); break;
        case 'A': r.x.ax = 0x5301; r.x.bx = 0; int86(0x15, &r, &r); r.x.ax = 0x530E; r.x.bx = 0; r.x.cx = 0x0102; int86(0x15, &r, &r); r.x.ax = 0x5307; r.x.bx = 1; r.x.cx = 3; int86(0x15, &r, &r); break;
        case 'R': dpmi(0); break; case 'Q': dpmi(1); break;   /* im Schutzmodus nur noch rechnen; CD lesen und schreiben */
        case 'B': _disable(); alt8 = _dos_getvect(8); _dos_setvect(8, neu8); outp(0x43, 0x36); outp(0x40, 0xA9); outp(0x40, 4); _enable(); break;   /* 1000 Hz, eigener Takt ohne BIOS */
        case 'M': _disable(); *(volatile u32 __far *)MK_FP(0x40, 0x6C) = 0x1800A8UL; _enable(); break;   /* gleich Mitternacht */
        case 'V': break;                          /* dasselbe im V86-Modus */
        case 'P': _asm { db 0Fh, 01h, 16h, 0, 0 } break;   /* LGDT: der Kern beendet das Programm */
        case 'H': { static char *o[] = { "", "OFFEN", "5", "3000", "3000" }; if (_dos_creat("C:\\OFFEN.DAT", 0, &h) || teil(h, o, &p)) return 1; } *(u8 __far *)MK_FP(0x40, 0xF0) = 0x5A; break;   /* BOESE RF stuerzt ab jetzt bei jedem Takt ab */
        case 'K': r.x.ax = 0xDE03; int86(0x2F, &r, &r); break; case 'S': r.x.ax = 0xDE01; int86(0x2F, &r, &r); break;   /* Fehler im Kern, Kernstapel laeuft ueber (TESTB.K32) */
        } for (;;) ;
    case 'Z': if (_dos_creat(w[1], 0, &h) || _dos_creat(w[6], 0, &g)) return 1; do { if (!e) e = teil(h, w + 1, &p); if (!e2) e2 = teil(g, w + 6, &q); } while (!e || !e2); return _dos_close(h) | _dos_close(g) || e < 0 || e2 < 0;
    case 'A': if (_dos_open(w[1], 2, &h)) return 1; p = lseek(h, 0, 2); do e = teil(h, w + 1, &p); while (!e); return _dos_close(h) || e < 0;
    case 'K': if (_dos_open(w[1], 2, &h)) return 1; lseek(h, atol(w[2]), 0); e = _dos_write(h, buf, 0, &x); return _dos_close(h) || e;
    case 'D': return unlink(w[1]); case 'M': return rename(w[1], w[2]); case 'O': return mkdir(w[1]); case 'R': return rmdir(w[1]);
    case 'F': r.h.ah = 0x0D; intdos(&r, &r); return 0;
    }
    return 1;
}
int main(int argc, char **argv)
{
    FILE *f = fopen("A:\\PLAN.TXT", "r"); static char t[80]; char *p; int e, art = argc > 1 ? argv[1][0] : 0, stur = art == 'S' || art == 'U'; unsigned x; union REGS r;
    _harderr(fehler24); if (art == 'M' && _dos_open("C:\\MARKE.DAT", 2, &mh)) aus("FEHL MARKE.DAT\r\n"); marke();
    while (fgets(zeile, sizeof zeile, f)) {
        for (nw = 0, p = strtok(zeile, " \r\n"); p && nw < 16; p = strtok(0, " \r\n")) w[nw++] = p; if (!nw) continue;
        nr++; e = tu(); if (!e && art == 'S') { r.h.ah = 0x0D; intdos(&r, &r); e = _dos_getfileattr("C:\\EINS", &x); }
        if (e) { sprintf(t, "FEHL %d %s %s\r\n", nr, w[0], w[1]); aus(t); if (!stur) break; } else if (stur) { sprintf(t, "GUT %d\r\n", nr); aus(t); }
        if (!stur && marke()) { aus("FEHL Marke\r\n"); break; }
    }
    aus("STROM ENDE\r\n"); return 0;
}
