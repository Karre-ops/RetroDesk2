/* CDKOPF.C - RDCD.COM ueber den Geraetekopf rufen (test/cdfehler.sh). CDKOPF H: lesen, waehrend gesammelte Schreibzugriffe des Kerns auf C: faellig
 * werden; CDKOPF M: dasselbe ueber INT 2Fh AX=1510h; CDKOPF B: der Zeitgeberinterrupt ruft den Kopf mitten in einem Auftrag. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include <i86.h>
#include <fcntl.h>
#pragma pack(1)
typedef struct { unsigned char len, unit, cmd; unsigned status; unsigned char res[8]; unsigned char mode; void __far *buf; unsigned n; unsigned long lba; unsigned char rm, il, sk; } REQ;
static REQ q, q2; static unsigned __far *kopf; static unsigned char lw[8]; static char far puf[16 * 2048u + 16]; static char puf2[2048];
static void (__far *strat)(void); static void (__far *einspr)(void);
void ruf(void __far *f, void __far *r);
#pragma aux ruf = "push bp" "push dx" "push ax" "mov bp,sp" "call dword ptr ss:[bp]" "add sp,4" "pop bp" parm [dx ax] [es bx] modify [ax bx cx dx si di es]
static void kopfruf(REQ *r) { ruf((void __far *)strat, r); ruf((void __far *)einspr, r); }
static unsigned cd; static unsigned volatile drin, abgew, andere, wert;
static void auf(REQ *r, void __far *z, int n, unsigned long lba) { memset(r, 0, sizeof *r); r->len = sizeof *r; r->cmd = 128; r->buf = z; r->n = n; r->lba = lba; r->status = 0x1234; }
static void (__interrupt __far *alt1c)(void);
static void __interrupt __far takt(void)
{
    if (!drin) { drin = 1; auf(&q2, puf2, 1, 16); kopfruf(&q2); if (q2.status == 0x8102) abgew++; else if (q2.status != 0x0100) { andere++; wert = q2.status; } drin = 0; }
    _chain_intr(alt1c);
}
static void ueber2f(REQ *r) { union REGS x; struct SREGS s; segread(&s); x.x.ax = 0x1510; x.x.cx = cd; x.x.bx = FP_OFF(r); s.es = FP_SEG((void __far *)r); int86x(0x2F, &x, &x, &s); }
static unsigned tick(void) { return *(volatile unsigned __far *)MK_FP(0x40, 0x6C); }
int main(int c, char **v)
{
    union REGS r; struct SREGS s; int art = c > 1 ? v[1][0] : 'H', h, i, k; unsigned t, g, gut = 0, schl = 0, falsch = 0; char z[20];
    segread(&s); r.x.ax = 0x1501; r.x.bx = FP_OFF(lw); s.es = FP_SEG((void __far *)lw); int86x(0x2F, &r, &r, &s);
    kopf = (unsigned __far *)MK_FP(*(unsigned *)(lw + 3), *(unsigned *)(lw + 1)); r.x.ax = 0x1500; r.x.bx = 0; int86(0x2F, &r, &r); cd = r.x.cx;
    strat = (void (__far *)(void))MK_FP(FP_SEG(kopf), kopf[3]); einspr = (void (__far *)(void))MK_FP(FP_SEG(kopf), kopf[4]);
    if (art == 'B') { alt1c = _dos_getvect(0x1C); _dos_setvect(0x1C, takt); }
    for (i = 0; i < (art == 'B' ? 4 : 12); i++) {
        if (art != 'B') { sprintf(z, "C:\\Q%d.DAT", i); if (_dos_creat(z, 0, &h)) { printf("FEHL creat\n"); break; } _dos_write(h, puf, 3000, &g); _dos_close(h); }
        for (t = tick(); tick() - t < 40; ) {
            auf(&q, puf, 16, 16 + (gut & 63)); puf[0] = puf[1] = 0;
            if (art == 'M') ueber2f(&q); else kopfruf(&q);
            if (q.status & 0x8000u) schl++; else { gut++; if (q.lba == 16) { for (k = 0; k < 5; k++) if (puf[1 + k] != "CD001"[k]) { falsch++; break; } } }
        }
    }
    if (art == 'B') _dos_setvect(0x1C, alt1c);
    printf("CDKOPF %c: gut %u schlecht %u falsch %u\n", art, gut, schl, falsch);
    if (art == 'B') printf("abgewiesen %s, andere %u %04X\n", abgew ? "ja" : "nein", andere, wert);
    return 0;
}
