/* CDMUSIK.C - DOS-Pruefprogramm fuer die Musik-Aufrufe von MSCDEX (1510h), test/cdmusik.sh. GPL-2.0-or-later, (c) 2026 Karsten */
#include <dos.h>
#include <i86.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char B; typedef unsigned short W; typedef unsigned long D;
static B q[32], p[16]; static W lw; static int direkt; static D kopf;
static W ruf(B art)
{
    union REGS r; struct SREGS s; q[0] = 32; q[2] = art; q[3] = q[4] = 0; segread(&s); s.es = s.ds; r.x.bx = (W)q;
    if (direkt) {                                 /* ueber Strategie und Interrupt des Geraetekopfs */
        void (__far *f)(void); W __far *k = (W __far *)kopf; W a = (W)q;
        f = (void (__far *)(void))MK_FP(FP_SEG(k), k[3]); _asm { push ds
          pop es
          mov bx,a
          call dword ptr f }
        f = (void (__far *)(void))MK_FP(FP_SEG(k), k[4]); _asm { call dword ptr f }
    } else { r.x.ax = 0x1510; r.x.cx = lw; int86x(0x2F, &r, &r, &s); }
    return *(W *)(q + 3);
}
static W st(B art, B was, W n) { p[0] = was; q[13] = 0; *(void __far **)(q + 14) = (void __far *)p; *(W *)(q + 18) = n; return ruf(art); }
static void warte(W t) { W __far *z = (W __far *)MK_FP(0x40, 0x6C); W a = *z; while (*z - a < t) ; }
static void q_(const char *t) { W e = st(3, 12, 11); printf("%s: %04X Titel %02X %u:%02u.%02u\n", t, e, p[2], p[8], p[9], p[10]); }
int main(void)
{
    union REGS r; W i, e; D a, b; static B sek[2352];
    r.x.ax = 0x1500; r.x.bx = 0; int86(0x2F, &r, &r); lw = r.x.cx; printf("Laufwerke %u ab %c\n", r.x.bx, 'A' + lw);
    e = st(3, 0, 5); kopf = *(D *)(p + 1); printf("Kopf %04X %.8Fs %u\n", e, (char __far *)kopf + 10, ((B __far *)kopf)[20]);
    e = st(3, 9, 2); printf("Wechsel %02X", p[1]); st(3, 9, 2); printf(" %02X\n", p[1]);
    e = st(3, 6, 5); printf("Status %04X %08lX\n", e, *(D *)(p + 1));
    e = st(3, 8, 5); printf("Groesse %04X %lu\n", e, *(D *)(p + 1));
    e = st(3, 10, 7); printf("CD %04X Titel %u-%u Ende %u:%02u.%02u\n", e, p[1], p[2], p[5], p[4], p[3]);
    for (i = 1; i < 4; i++) { p[1] = (B)i; e = st(3, 11, 7); printf("Titel %u %04X %u:%02u.%02u Art %02X\n", i, e, p[4], p[3], p[2], p[6]); if (i == 2) a = ((D)p[4] * 60 + p[3]) * 75 + p[2] - 150; if (i == 3) b = ((D)p[4] * 60 + p[3]) * 75 + p[2] - 150; }
    q[13] = 0; *(D *)(q + 14) = a; *(D *)(q + 18) = b - a; printf("Spielen %04X\n", ruf(132)); warte(36); q_("laeuft");
    printf("Pause %04X\n", ruf(133)); warte(9); q_("steht"); st(3, 15, 11); printf("Pausenbit %u\n", p[1]); warte(9);
    printf("Weiter %04X\n", ruf(136)); warte(18); q_("weiter");
    q[13] = 0; *(void __far **)(q + 14) = (void __far *)sek; *(W *)(q + 18) = 1; *(D *)(q + 20) = 16; q[24] = 0; e = ruf(128); printf("Sektor 16 %04X %.5s\n", e, sek + 1);
    printf("Stopp %04X %04X\n", ruf(133), ruf(133));
    direkt = 1; q[13] = 0; *(D *)(q + 14) = b; *(D *)(q + 18) = 225; printf("direkt %04X\n", ruf(132)); direkt = 0; warte(27); q_("Titel 3"); warte(54); e = st(3, 6, 5); printf("fertig %04X\n", e);
    return 0;
}
