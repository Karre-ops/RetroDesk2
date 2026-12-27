/* Dateifunktionen des 32-Bit-Kerns, die FSOP.C nicht abdeckt: FCB, Geraetenamen, INT 23h, INT 21h Rest. Laeuft in test/datei32.sh als SHELL, Laufwerk C: leer; Ergebnis auf COM1.
 * Verglichen mit FreeDOS am 25.12.2026: dort finden 11h ohne Attribut auch Ordner, und nach 40 offenen FCB fehlen Handles; sonst gleich. */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <conio.h>
#include <setjmp.h>
#include <stdlib.h>
#include <process.h>
static union REGS r; static struct SREGS s; static char o[160]; static unsigned char f[48], x[48], dta[1200], b[3000], viele[40][37], sek[1024]; static jmp_buf jb; static int krit;
static void ps(const char *z) { while (*z) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *z++); } }
static void ok(const char *t, int g) { ps(g ? "ok     " : "FEHLER "); ps(t); ps("\r\n"); }
static void okz(const char *t, int g, unsigned a, unsigned c) { sprintf(o, "%s (%x %x)", t, a, c); ok(o, g); }
static unsigned c21(unsigned ax, unsigned bx, unsigned cx, const void *dx) { segread(&s); s.es = s.ds; r.x.ax = ax; r.x.bx = bx; r.x.cx = cx; r.x.dx = (unsigned)dx; intdosx(&r, &r, &s); return r.x.cflag ? r.x.ax : 0; }
static unsigned al(unsigned ah, void *p, unsigned cx) { c21(ah << 8, 0, cx, p); return r.h.al; }
static void __interrupt __far i24(union INTPACK q) { krit++; q.h.al = 3; }
static void __interrupt __far i23(void) { longjmp(jb, 1); }
static void fcb(const char *n) { memset(f, 0, sizeof f); f[0] = 3; memcpy(f + 1, n, 11); }
static void satz(unsigned n, unsigned l) { *(unsigned *)(f + 14) = l; *(unsigned long *)(f + 33) = n; }
static void muster(unsigned a, unsigned l) { unsigned i; for (i = 0; i < l; i++) dta[i] = (unsigned char)(a * 17 + i); }
static int stimmt(unsigned a, unsigned l) { unsigned i; for (i = 0; i < l; i++) if (dta[i] != (unsigned char)(a * 17 + i)) return 0; return 1; }
static int neu(const char *n, unsigned l) { unsigned e = c21(0x3C00, 0, 0, n), h = r.x.ax; if (!e) { e = c21(0x4000, h, l, b); c21(0x3E00, h, 0, 0); } return !e; }
static long gross(const char *n) { static unsigned char d[44]; unsigned e; c21(0x1A00, 0, 0, d); e = c21(0x4E00, 0, 0x16, n); c21(0x1A00, 0, 0, dta); return e ? -1L : *(long *)(d + 26); }
static void dateifcb(void)
{
    unsigned i, a, c;
    c21(0x1A00, 0, 0, dta); fcb("FCB1    DAT"); a = al(0x16, f, 0); ok("16h legt an", !a && gross("C:\\FCB1.DAT") == 0);
    *(unsigned *)(f + 14) = 100; for (i = a = 0; i < 5; i++) { muster(i, 100); a |= al(0x15, f, 0); } okz("15h: fuenf Saetze zu 100", !a && f[32] == 5, a, f[32]); a = al(0x10, f, 0); ok("10h: 500 Bytes", !a && gross("C:\\FCB1.DAT") == 500);
    fcb("FCB1    DAT"); a = al(0x0F, f, 0); okz("0Fh: Satz 128, Groesse 500", !a && *(unsigned *)(f + 14) == 128 && *(long *)(f + 16) == 500, *(unsigned *)(f + 14), *(unsigned *)(f + 16));
    satz(3, 100); a = al(0x21, f, 0); ok("21h: Satz 3", !a && stimmt(3, 100)); a = al(0x14, f, 0); ok("14h liest denselben Satz", !a && stimmt(3, 100)); a = al(0x14, f, 0); ok("14h: Satz 4", !a && stimmt(4, 100)); a = al(0x14, f, 0); okz("14h am Ende: 1", a == 1, a, 0);
    satz(1, 300); memset(dta, 0xEE, 400); a = al(0x21, f, 0); okz("21h: Teilsatz 3, Rest mit 0 gefuellt", a == 3 && stimmt(3, 100) == 1 && !dta[200] && !dta[299] && dta[300] == 0xEE, a, dta[200]);
    satz(10, 100); muster(10, 100); a = al(0x22, f, 0); al(0x10, f, 0); ok("22h: Satz 10 hinter dem Ende", !a && gross("C:\\FCB1.DAT") == 1100);
    fcb("FCB1    DAT"); satz(0, 100); a = al(0x23, f, 0); okz("23h: 11 Saetze", !a && *(unsigned *)(f + 33) == 11, a, *(unsigned *)(f + 33));
    fcb("FCB1    DAT"); al(0x0F, f, 0); *(unsigned *)(f + 14) = 100; f[12] = 1; f[32] = 2; al(0x24, f, 0); okz("24h: Block 1 Satz 2 = 130", *(unsigned *)(f + 33) == 130, *(unsigned *)(f + 33), 0);
    satz(8, 100); a = al(0x27, f, 5); c = r.x.cx; okz("27h: 3 von 5 Saetzen, Fehler 1", a == 1 && c == 3 && *(unsigned *)(f + 33) == 11, a, c); satz(0, 100); a = al(0x27, f, 2); c = r.x.cx; ok("27h: zwei Saetze am Anfang", !a && c == 2 && stimmt(0, 100) && dta[100] == 17);
    satz(11, 100); a = al(0x28, f, 3); okz("28h: drei Saetze", !a && r.x.cx == 3, a, r.x.cx); satz(7, 100); a = al(0x28, f, 0); al(0x10, f, 0); okz("28h mit CX=0 kuerzt auf 700", !a && gross("C:\\FCB1.DAT") == 700, a, (unsigned)gross("C:\\FCB1.DAT"));
    fcb("FEHLT   DAT"); a = al(0x0F, f, 0); ok("0Fh auf Fehlendes: FFh", a == 0xFF); a = al(0x11, f, 0); ok("11h auf Fehlendes: FFh", a == 0xFF); a = al(0x13, f, 0); ok("13h auf Fehlendes: FFh", a == 0xFF);
    neu("C:\\S1.XYZ", 10); neu("C:\\S2.XYZ", 20); neu("C:\\S3.XYZ", 30); fcb("S?      XYZ"); a = al(0x11, f, 0); c = 0; while (!a && c < 9) { c++; if (dta[0] != 3 || memcmp(dta + 9, "XYZ", 3) || *(long *)(dta + 29) != c * 10) break; a = al(0x12, f, 0); } okz("11h/12h: drei Treffer mit Groesse", c == 3 && a == 0xFF, a, c);
    fcb("S?      XYZ"); memcpy(f + 17, "T?      ABC", 11); a = al(0x17, f, 0); ok("17h mit Platzhaltern", !a && gross("C:\\T1.ABC") == 10 && gross("C:\\T3.ABC") == 30 && gross("C:\\S1.XYZ") < 0);
    fcb("T1      ABC"); memcpy(f + 17, "T2      ABC", 11); a = al(0x17, f, 0); ok("17h auf Vorhandenes: FFh", a == 0xFF && gross("C:\\T1.ABC") == 10 && gross("C:\\T2.ABC") == 20);
    fcb("T?      ABC"); a = al(0x13, f, 0); ok("13h mit Platzhaltern", !a && gross("C:\\T1.ABC") < 0 && gross("C:\\T3.ABC") < 0); ok("13h laesst andere stehen", gross("C:\\FCB1.DAT") == 700);
    c21(0x3900, 0, 0, "C:\\ORDNER"); memset(x, 0, sizeof x); x[0] = 0xFF; x[6] = 0x10; x[7] = 3; memcpy(x + 8, "ORDN????   ", 11); a = al(0x11, x, 0); okz("11h erweitert: Ordner", !a && dta[0] == 0xFF && dta[7] == 3 && !memcmp(dta + 8, "ORDNER  ", 8) && dta[19] == 0x10, a, dta[19]);
    fcb("ORDNER     "); a = al(0x11, f, 0); ok("11h ohne Attribut: Ordner nicht dabei", a == 0xFF); a = al(0x13, f, 0); ok("13h laesst Ordner stehen", a == 0xFF && gross("C:\\ORDNER") == 0);
    memset(x, 0, sizeof x); x[0] = 0xFF; x[6] = 8; x[7] = 3; memcpy(x + 8, "NAMEPLATTE ", 11); a = al(0x16, x, 0); memset(x + 8, '?', 11); c = al(0x11, x, 0); okz("Datentraegername ueber erweiterten FCB", !a && !c && !memcmp(dta + 8, "NAMEPLATTE ", 11), a, c); a = al(0x13, x, 0); c = al(0x11, x, 0); okz("und wieder geloescht", !a && c == 0xFF, a, c);
    { static const char z[] = " a:Text1.d?t rest"; segread(&s); s.es = s.ds; memset(f, 0, sizeof f); r.x.ax = 0x2901; r.x.si = (unsigned)z; r.x.di = (unsigned)f; intdosx(&r, &r, &s); okz("29h zerlegt Namen", r.h.al == 1 && f[0] == 1 && !memcmp(f + 1, "TEXT1   D?T", 11) && r.x.si == (unsigned)z + 12, r.h.al, r.x.si - (unsigned)z); }
    for (i = c = 0; i < 40; i++) { sprintf(o, "V%02u     DAT", i); fcb(o); a = al(0x16, f, 0); *(unsigned *)(f + 14) = 10; muster(i, 10); if (a || al(0x15, f, 0)) c++; memcpy(viele[i], f, 37); } okz("40 FCB gleichzeitig: alle angelegt", !c, c, 0);   /* FreeDOS: nur bis FILES */
    for (i = c = 0; i < 40; i++) { if (al(0x10, viele[i], 0)) c++; sprintf(o, "C:\\V%02u.DAT", i); if (gross(o) != 10) c += 100; } okz("und geschlossen, je 10 Bytes", !c, c, 0);
}
static unsigned roh(int wr, unsigned sec) { unsigned e; void *p = sek; static unsigned fl;
  if (wr) __asm { push si
   push di
   push bp
   mov al,0
   mov cx,1
   mov dx,sec
   mov bx,p
   int 26h
   pop cx
   pop bp
   pop di
   pop si
   sbb cx,cx
   mov fl,cx } else __asm { push si
   push di
   push bp
   mov al,0
   mov cx,1
   mov dx,sec
   mov bx,p
   int 25h
   pop cx
   pop bp
   pop di
   pop si
   sbb cx,cx
   mov fl,cx }
  return fl; }
static void (__interrupt __far *alt13)(void); static volatile int z13;
static void __interrupt __far i13(union INTPACK q) { if (q.h.dl == 0) z13++; _chain_intr(alt13); }
static void puffer(const unsigned *t, int n) { unsigned __far *p = (unsigned __far *)MK_FP(0x40, 0); int i; _disable(); p[13] = 0x1E; for (i = 0; i < n; i++) p[15 + i] = t[i]; p[14] = 0x1E + 2 * n; _enable(); }
static volatile int n23;
static void __interrupt __far i23iret(union INTPACK q) { union REGS x; n23++; x.h.ah = 0x30; intdos(&x, &x); q.x.ax = 0x1234; q.x.si = 7; }
static void randfall(void)                          /* Randfaelle: fremdes Schreiben bei offener Datei, FCB ohne Schliessen, Strg+C mit IRET */
{
    static const unsigned ta[] = { 0x1E61, 0x2E03, 0x3062, 0x2E63, 0x1C0D }, tb[] = { 0x2E03, 0x2D78 }; unsigned e, h, a, c; unsigned long t; unsigned char *z = x;
    e = c21(0x3C00, 0, 0, "A:\\OFFEN.DAT"); h = r.x.ax; e |= c21(0x4000, h, 700, b); e |= c21(0x6800, h, 0, 0); a = roh(0, 1); sek[511] ^= 0xFF; a |= roh(1, 1);   /* erster FAT-Sektor: den liest der Kern danach nicht von selbst neu */
    segread(&s); s.es = s.ds; r.x.ax = 0x0201; r.x.cx = 1; r.x.dx = 0; r.x.bx = (unsigned)sek; int86x(0x13, &r, &r, &s);   /* danach vergleicht der Kern die Diskette */
    e |= c21(0x4000, h, 700, b); e |= c21(0x3E00, h, 0, 0); okz("offene Datei ueberlebt INT 26h auf die FAT", !a && !e && gross("A:\\OFFEN.DAT") == 1400, a, e); c21(0x4100, 0, 0, "A:\\OFFEN.DAT"); roh(0, 1); sek[511] ^= 0xFF; roh(1, 1);
    alt13 = _dos_getvect(0x13); _dos_setvect(0x13, (void (__interrupt __far *)())i13); c21(0x1A00, 0, 0, dta); e = c21(0x4E00, 0, 0, "C:\\NUL"); t = *(unsigned long __far *)MK_FP(0x40, 0x6C); while (*(volatile unsigned long __far *)MK_FP(0x40, 0x6C) - t < 40) ; z13 = 0; a = c21(0x4F00, 0, 0, 0); _dos_setvect(0x13, alt13);
    okz("4Fh nach einem Geraet: 18, ohne A: anzufassen", !e && a == 18 && !z13, a, z13);
    neu("C:\\RO.DAT", 500); c21(0x4301, 0, 1, "C:\\RO.DAT"); fcb("RO      DAT"); al(0x0F, f, 0); satz(2, 100); a = al(0x28, f, 0); al(0x10, f, 0); okz("28h mit CX=0 kuerzt nichts Schreibgeschuetztes", gross("C:\\RO.DAT") == 500, a, 0);
    neu("C:\\DA.DAT", 500); fcb("DA      DAT"); a = al(0x0F, f, 0); fcb("DA      DAT"); a |= al(0x16, f, 0); a |= al(0x15, f, 0); a |= al(0x10, f, 0); okz("0Fh, dann 16h ohne Schliessen", !a && gross("C:\\DA.DAT") == 128, a, 0);
    fcb("DA      DAT"); a = al(0x0F, f, 0); a |= al(0x14, f, 0); a |= al(0x13, f, 0); okz("0Fh, dann 13h ohne Schliessen", !a && gross("C:\\DA.DAT") < 0, a, 0);
    fcb("klein   dat"); a = al(0x16, f, 0); a |= al(0x15, f, 0); a |= al(0x15, f, 0); a |= al(0x10, f, 0); okz("FCB mit kleingeschriebenem Namen", !a && gross("C:\\KLEIN.DAT") == 256, a, 0);
    neu("C:\\G.DAT", 3000); fcb("G       DAT"); al(0x0F, f, 0); *(unsigned *)(f + 14) = 512; c21(0x1A00, 0, 0, (void *)0xFE00); a = al(0x27, f, 3); c = r.x.cx; c21(0x1A00, 0, 0, dta); al(0x10, f, 0); okz("27h am Segmentende: 2, ein Satz", a == 2 && c == 1, a, c);
    e = c21(0x3B00, 0, 0, "C:\\ORD*"); okz("3Bh mit Platzhalter: 3", e == 3, e, 0); neu("C:\\ORDNER\\X.TXT", 5); e = c21(0x3D00, 0, 0, "C:\\ORD*\\X.TXT"); okz("3Dh mit Platzhalter im Ordner", e != 0, e, 0); c21(0x4100, 0, 0, "C:\\ORDNER\\X.TXT");
    _dos_setvect(0x23, (void (__interrupt __far *)())i23iret); z[0] = 20; puffer(ta, 5); c21(0x0A00, 0, 0, z); okz("0Ah beginnt nach Strg+C und IRET neu", n23 == 1 && z[1] == 2 && !memcmp(z + 2, "bc\r", 3), n23, z[1]);
    puffer(ta, 5); r.x.si = 0x55AA; e = c21(0x3F00, 0, 30, z); okz("3Fh ebenso, Register heil", !e && r.x.ax == 4 && !memcmp(z, "bc\r\n", 4) && r.x.si == 0x55AA, r.x.ax, r.x.si); puffer(tb, 2); r.h.ah = 8; intdos(&r, &r); okz("08h ebenso", r.h.al == 'x' && n23 == 3, r.x.ax, n23);
}
static void taste(unsigned t) { unsigned __far *p = (unsigned __far *)MK_FP(0x40, 0); _disable(); p[13] = 0x1E; p[14] = 0x20; p[15] = t; _enable(); }
static void sprung(void)
{
    static volatile int n; unsigned h, i; unsigned char __far *in; int falsch = 0; r.h.ah = 0x34; intdosx(&r, &r, &s); in = (unsigned char __far *)MK_FP(s.es, r.x.bx); _dos_setvect(0x23, (void (__interrupt __far *)())i23);
    setjmp(jb); if (*in) falsch++;
    if (n < 10) { n++; taste(0x2E03); r.h.ah = 8; intdos(&r, &r); falsch += 100; }
    okz("Strg+C: zehnmal mit longjmp aus INT 23h, InDOS bleibt 0", n == 10 && !falsch, n, falsch);
    muster(5, 1000); c21(0x3C00, 0, 0, "C:\\SPRUNG.DAT"); h = r.x.ax; for (i = 0; i < 40; i++) c21(0x4000, h, 1000, dta); c21(0x3E00, h, 0, 0); ok("danach 40000 Bytes geschrieben", gross("C:\\SPRUNG.DAT") == 40000L);
}
int main(void)
{
    unsigned e, h, h2, i; static unsigned char pk[300]; _dos_setvect(0x24, (void (__interrupt __far *)())i24); _fmemset(b, 'x', sizeof b); ps("\r\nDATEI32 START\r\n"); c21(0x0E02, 0, 0, (void *)2);
    dateifcb();
    ok("NUL in jedem Ordner zu finden", !c21(0x4E00, 0, 0, "C:\\ORDNER\\NUL")); e = c21(0x4E00, 0, 0, "C:\\FEHLT\\NUL"); okz("aber nicht in fehlenden: 3", e == 3, e, 0); e = c21(0x3C00, 0, 0, "C:\\LPT1.TXT"); h = r.x.ax; c21(0x4400, h, 0, 0); okz("LPT1.TXT ist der Drucker", !e && r.x.dx & 0x80, e, r.x.dx); c21(0x3E00, h, 0, 0); ok("keine Datei LPT1.TXT", gross("C:\\LPT1.TXT") <= 0);
    e = c21(0x3900, 0, 0, "C:\\NUL"); ok("39h NUL abgewiesen", e == 5); neu("C:\\UMB.TXT", 5); r.x.di = (unsigned)"C:\\NUL"; e = c21(0x5600, 0, 0, "C:\\UMB.TXT"); okz("56h nach NUL abgewiesen", e && gross("C:\\UMB.TXT") == 5, e, 0);
    e = c21(0x3D03, 0, 0, "C:\\UMB.TXT"); ok("3Dh Zugriffsart 3: 12", e == 12); e = c21(0x3D00, 0, 0, ""); ok("3Dh ohne Namen: 2", e == 2); e = c21(0x3B00, 0, 0, ""); ok("3Bh ohne Namen: 3", e == 3); e = c21(0x3D02, 0, 0, "C:\\ORDNER"); ok("3Dh auf Ordner: 5", e == 5);
    e = c21(0x3D02, 0, 0, "CON"); h = r.x.ax; e = c21(0x4000, h, 6, "abc\032de"); i = r.x.ax; okz("40h auf CON haelt bei Strg+Z an: 3 geschrieben", !e && i == 3, e, i); c21(0x3E00, h, 0, 0);
    r.x.ax = 0x4800; r.x.bx = 0x100; intdos(&r, &r); h = r.x.ax; r.x.ax = 0x4800; r.x.bx = 0x100; intdos(&r, &r); h2 = r.x.ax; r.x.ax = 0x4800; r.x.bx = 0x10; intdos(&r, &r); i = r.x.ax; segread(&s); s.es = h2; r.x.ax = 0x4900; intdosx(&r, &r, &s); s.es = h; r.x.ax = 0x4A00; r.x.bx = 0x900; intdosx(&r, &r, &s); e = r.x.ax; okz("4Ah: Fehler 8, Block trotzdem vergroessert", r.x.cflag && e == 8 && r.x.bx == 0x201 && *(unsigned __far *)MK_FP(h - 1, 3) == 0x201, r.x.bx, *(unsigned __far *)MK_FP(h - 1, 3));
    s.es = h; r.x.ax = 0x4900; intdosx(&r, &r, &s); s.es = i; r.x.ax = 0x4900; intdosx(&r, &r, &s);
    c21(0x2B00, 0, 1999, (void *)0x0C1F); i = r.h.al; c21(0x2D00, 0, 0x173B, (void *)0x3B63); okz("Uhr 31.12.1999 23:59:59,99", !i && !r.h.al, i, r.h.al); { unsigned long t = 40, w; for (; t; t--) { w = *(unsigned __far *)MK_FP(0x40, 0x6C); while (w == *(volatile unsigned __far *)MK_FP(0x40, 0x6C)) ; } }
    c21(0x2C00, 0, 0, 0); i = r.h.ch; c21(0x2A00, 0, 0, 0); okz("nach Mitternacht 1.1.2000", r.x.cx == 2000 && r.h.dh == 1 && r.h.dl == 1 && !i, r.x.cx, r.x.dx); c21(0x2B00, 0, 2023, (void *)0x021D); ok("29.2.2023 abgewiesen", r.h.al == 0xFF);
    segread(&s); s.es = s.ds; r.x.ax = 0x6502; r.x.bx = r.x.dx = 0xFFFF; r.x.cx = 5; r.x.di = (unsigned)pk; intdosx(&r, &r, &s); { unsigned char __far *q = *(unsigned char __far * __far *)(pk + 1); okz("6502h: Tabelle 128 Zeichen, 84h wird 8Eh", !r.x.cflag && pk[0] == 2 && *(unsigned __far *)q == 128 && q[2 + 4] == 0x8E, pk[0], q[6]); }
    h = _psp; r.x.ax = 0x5D06; segread(&s); __asm { push ds
        push si
        mov ax, 5D06h
        int 21h
        mov ax, [si+10h]
        pop si
        pop ds
        mov h2, ax }
    okz("SDA nennt die laufende PSP", h2 == h, h2, h); c21(0x6200, 0, 0, 0); ok("62h nennt die laufende PSP", r.x.bx == h);
    r.x.ax = 0x6B00; r.x.cflag = 0; intdos(&r, &r); r.h.ah = 0xB7; r.h.al = 0x55; intdos(&r, &r); okz("unbekannte Funktion: AL=0", !r.h.al, r.x.ax, 0);
    randfall(); sprung(); { unsigned long a = *(unsigned long __far *)MK_FP(0x40, 0x6C); while (*(volatile unsigned long __far *)MK_FP(0x40, 0x6C) - a < 200) { r.h.ah = 0x2C; intdos(&r, &r); } }
    ps("DATEI32 ENDE\r\n"); outp(0xF4, 0); for (;;) ;   /* ohne 0Dh: SPRUNG.DAT muss von selbst auf die Platte gekommen sein */
}
