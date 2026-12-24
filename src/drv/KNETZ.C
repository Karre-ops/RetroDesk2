/* KNETZ.C - Netztreiber fuer RDTCP auf dem DOS-freien RD2-Kern (docs/KERN32.md): reicht an den Kerntreiber (NAME.K32) weiter,
 * der die Karte per Interrupt bedient. Unter DOS meldet init "nicht gefunden". INT 2Fh AH=D7h, sdk/RD2K32.H.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2DRV.H"

static BYTE an;
WORD k_da(void);                                  /* 5244h, wenn der Kern da ist */
#pragma aux k_da = "mov ax,0D700h" "int 2Fh" value [ax] modify [bx cx dx];
WORD k_mac(BYTE FAR *z);                          /* 0 = ok */
#pragma aux k_mac = "xor bx,bx" "mov ax,0D710h" "int 2Fh" parm [es di] value [ax] modify [bx];
WORD k_send(const BYTE FAR *q, WORD n);
#pragma aux k_send = "push ds" "push es" "pop ds" "xor bx,bx" "mov ax,0D711h" "int 2Fh" "pop ds" parm [es si] [cx] value [ax] modify [bx];
WORD k_recv(BYTE FAR *z, WORD max);
#pragma aux k_recv = "xor bx,bx" "mov ax,0D712h" "int 2Fh" parm [es di] [cx] value [ax] modify [bx];

static WORD RDEXPORT n_init(WORD param)
{
    static BYTE m[6];
    (void)param; an = 0;
    if (k_da() != 0x5244 || k_mac(m)) return RD_ERR_NOTFOUND;
    while (k_recv(m, 0) || an++ < 40) ;           /* Altes aus der Warteschlange verwerfen: zu lange Rahmen liefern 0 und fallen weg */
    an = 1; return 0;
}
static void RDEXPORT n_done(void) { an = 0; }
static WORD RDEXPORT n_mac(BYTE FAR *m) { return an && !k_mac(m) ? 0 : RD_ERR_NOTSUP; }
static WORD RDEXPORT n_send(const BYTE FAR *f, WORD n) { return !an ? RD_ERR_NOTSUP : k_send(f, n) ? RD_ERR_BUSY : 0; }
static WORD RDEXPORT n_recv(BYTE FAR *z, WORD max) { return an ? k_recv(z, max) : 0; }
static NETDRV tab = { { { 'R', 'D', 'R', 'V' }, DRV_NET, 0x0100, sizeof(NETDRV), "KNETZ", n_init, n_done }, n_mac, n_send, n_recv };
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
static WORD RDEXPORT DrvDienst(const RDDIENST FAR *x) { return x->version >> 8 != 1 ? RD_ERR_VERSION : 0; }
static struct { WORD n; FARPROC f[4]; } ex = { 4, { (FARPROC)DrvTab, 0, 0, (FARPROC)DrvDienst } };   /* ohne Hardwarebeschreibung: von Hand */
void FAR * RDAPI RdModInit(void) { return &ex; }
