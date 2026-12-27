/* USBBELEG.C - RDUSB.SYS suchen lassen (INT 2Fh AX=D501h), waehrend der Zeitgeberinterrupt den Treiber am Geraetekopf und ueber INT 2Fh ruft
 * (test/usbprobe.sh): so greift ein residentes Programm auf das USB-Laufwerk zu. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include <i86.h>
#pragma pack(1)
typedef struct { unsigned char len, unit, cmd; unsigned status; unsigned char res[8], md; void __far *adr; unsigned n, sek; void __far *vol; unsigned long sek32; } REQ;
static REQ q; static char puf[512]; static unsigned char __far *kopf; static unsigned volatile drin, ab, andere, wert, kenn, kennf;
void ruf(void __far *f, void __far *r);
#pragma aux ruf = "push bp" "push dx" "push ax" "mov bp,sp" "call dword ptr ss:[bp]" "add sp,4" "pop bp" parm [dx ax] [es bx] modify [ax bx cx dx si di es]
unsigned d500(void);                               /* 1 = Antwort wie sonst */
#pragma aux d500 = "mov ax,0D500h" "xor bx,bx" "int 2Fh" "xor cx,cx" "cmp al,0FFh" "jne w1" "cmp bx,5552h" "jne w1" "inc cx" "w1:" value [cx] modify [ax bx dx]
static void (__interrupt __far *alt1c)(void);
static void __interrupt __far takt(void)
{
    if (!drin && kopf) {
        drin = 1; memset(&q, 0, sizeof q); q.len = sizeof q; q.cmd = 4; q.adr = puf; q.n = 1; q.status = 0x1234;
        ruf(MK_FP(FP_SEG(kopf), *(unsigned __far *)(kopf + 6)), &q); ruf(MK_FP(FP_SEG(kopf), *(unsigned __far *)(kopf + 8)), &q);
        if (q.status == 0x8102) ab++; else { andere++; wert = q.status; }
        if (d500()) kenn++; else kennf++;
        drin = 0;
    }
    _chain_intr(alt1c);
}
int main(void)
{
    union REGS r; struct SREGS s; unsigned char __far *p; int i;
    r.h.ah = 0x52; intdosx(&r, &r, &s); p = (unsigned char __far *)MK_FP(s.es, r.x.bx + 0x22);
    for (i = 0; i < 40 && FP_OFF(p) != 0xFFFF; i++) { if (!_fmemcmp(p + 11, "RDUSB", 5)) break; p = *(unsigned char __far * __far *)p; }
    if (_fmemcmp(p + 11, "RDUSB", 5)) { printf("kein RDUSB\n"); return 1; }
    alt1c = _dos_getvect(0x1C); kopf = p; _dos_setvect(0x1C, takt);
    r.x.ax = 0xD501; int86(0x2F, &r, &r); i = r.h.al;
    _dos_setvect(0x1C, alt1c);
    printf("Sticks %d, abgewiesen %s, andere %u %04X, Kennung %s %u\n", i, ab ? "ja" : "nein", andere, wert, kenn ? "ja" : "nein", kennf); return 0;
}
