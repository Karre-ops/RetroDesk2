/* USBPROBE.C - prueft Teile von RDUSB.C ohne Controller (test/usbprobe.sh): Wartezeit bei stehendem Port 61h, Angaben eines defekten Geraets.
 * Aufruf: USBPROBE NR; je Fall eine Zeile "FALL n: ..." auf die Standardausgabe. */
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
static jmp_buf jb; static unsigned long lesen_, grenze = 30000000UL; static unsigned kipp;   /* kipp: Bit 4 wechselt nach so vielen Abfragen, 0 = nie */
#include "RDUSBT.C"                                /* RDUSB.C mit USBT.H, ctrl, ulauf_ und msc_an umgeleitet */
BYTE m_inb(WORD p)
{
    static BYTE b; static unsigned k;
    if (++lesen_ > grenze) longjmp(jb, 1);
    if (p == 0x61 && kipp && ++k >= kipp) { k = 0; b ^= 0x10; }
    return b;
}
BYTE kopf[64], anzahl, bss_ende[1], stapel_ende[1], lwneu, gdt[16], u_anf[1], u_end[1], o_anf[1], o_end[1], e_anf[1], e_end[1], x_anf[1], x_end[1], i_anf[1], i_end[1];
void FAR *rhp; WORD treiberseg; void (__interrupt FAR *alt2f)(void); void int2f(void) { } void unreal(void) { }
static BYTE mps0, ifn; static WORD mein, maus; static DEV fest; static WORD wix = 0xFFFF, laeufe, geraete;
static int ctrl(DEV *d, BYTE rt, BYTE rq, WORD wv, WORD wi, WORD len)   /* ein Speicher; Schnittstelle ifn */
{
    static BYTE k[32]; BYTE *p = k; WORD i; (void)d;
    if (rq == 0xFF && rt == 0x21) wix = wi;
    if (rq != 6) return len;
    for (i = 0; i < sizeof k; i++) k[i] = 0;
    if (wv == 0x100) { k[0] = 18; k[1] = 1; k[7] = mps0; }
    else { k[0] = 9; k[1] = 2; k[2] = 32; k[4] = 1; k[5] = 1; p += 9; p[0] = 9; p[1] = 4; p[2] = ifn; p[4] = 2; p[5] = 8; p[6] = 6; p[7] = 0x50;
        p += 9; p[0] = 7; p[1] = 5; p[2] = 0x81; p[3] = 2; p[4] = (BYTE)mein; p[5] = (BYTE)(mein >> 8); p += 7; p[0] = 7; p[1] = 5; p[2] = 2; p[3] = 2; p[4] = (BYTE)maus; p[5] = (BYTE)(maus >> 8); }
    for (i = 0; i < len; i++) kb[i] = i < 32 ? k[i] : 0;
    return len;
}
static int msc_an(DEV *d) { fest = *d; geraete++; return 0; }
static int ulauf_(HC *h, WORD n) { WORD i; int b = 0; (void)h; if (++laeufe > 1000) longjmp(jb, 1); for (i = 0; i < n; i++) b += (WORD)(((W32(utd + 32 * i, 8) >> 21) + 1) & 0x7FF); return b; }
static BYTE puf[256 + 16 + 64], tds[70 * 32], daten_[4096];
static void auf(BYTE typ, BYTE sp, WORD in, WORD aus, BYTE m0)
{
    WORD i; static HC h; nfill(&h, 0, sizeof h); h.typ = typ; kb = puf; utd = tds; bb = daten_;
    for (i = 0; i < MAXDEV; i++) dev[i].frei = 1;
    mein = in; maus = aus; mps0 = m0; geraete = 0; nfill(&fest, 0, sizeof fest); kipp = 1; geraet(&h, sp, 0, 0, 0);
}
int main(int n, char **v)
{
    int f = n > 1 ? atoi(v[1]) : 0, r;
    printf("FALL %d: ", f);
    if (setjmp(jb)) { printf("HAENGT\n"); return 1; }
    switch (f) {
    case 1: kipp = 0; udelay(1000); lesen_ = 0; udelay(1000); printf("Port 61h steht: %lu Abfragen je ms", lesen_); break;
    case 2: kipp = 15; udelay(1000); printf("Port 61h kippt: %lu Abfragen je ms", lesen_); break;
    case 3: auf(T_EHCI, S_HS, 0, 0, 64); printf("EHCI, Paketgroesse 0: %u %u %u", geraete, fest.mpsin, fest.mpsout); break;
    case 4: auf(T_UHCI, S_FS, 1024, 1024, 8); printf("UHCI, Paketgroesse 1024: %u %u %u, ", geraete, fest.mpsin, fest.mpsout); r = bulk(&fest, 1, daten_, 4096); printf("gelesen %d", r); break;
    case 5: auf(T_UHCI, S_FS, 64, 32, 16); printf("Full Speed: %u %u %u %u; ", geraete, fest.mpsin, fest.mpsout, fest.mps0); auf(T_EHCI, S_HS, 512, 512, 64); printf("High Speed: %u %u %u %u", geraete, fest.mpsin, fest.mpsout, fest.mps0); break;
    case 6: ifn = 2; auf(T_OHCI, S_FS, 64, 64, 64); reset_rec(&fest); printf("Ruecksetzen an Schnittstelle %u", wix); break;
    case 7: auf(T_UHCI, S_FS, 64, 64, 255); printf("Steuerpaket 255: %u", fest.mps0); break;
    }
    printf("\n"); return 0;
}
