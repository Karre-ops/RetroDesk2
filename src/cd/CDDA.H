/* CDDA.H - ist ein CD-Laufwerk (ATAPI) am ersten oder zweiten IDE-Anschluss? Fuer INSTALL.EXE und RD2SETUP.EXE, die dann RDCD.COM
 * in CONFIG.SYS eintragen (docs/CDROM.md, 22.12.2026). Festplatten lehnen den Befehl A1h ab, ohne Daten anzufassen.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
unsigned char cd_in(unsigned p);
#pragma aux cd_in = "in al,dx" parm [dx] value [al];
void cd_out(unsigned p, unsigned char w);
#pragma aux cd_out = "out dx,al" parm [dx] [al];
unsigned cd_inw(unsigned p);
#pragma aux cd_inw = "in ax,dx" parm [dx] value [ax];
#define CD_TAKT (*(volatile unsigned __far *)0x0040006CUL)
static int cd_da(void)
{
    unsigned p, i, t, w, n; unsigned long z; unsigned char s, k;
    for (p = 0x1F0; p >= 0x170; p -= 0x80) for (k = 0xA0; k <= 0xB0; k += 0x10) {
        if (cd_in(p + 0x206) & 0x80) continue;     /* belegt oder niemand da (FFh): nichts anfassen */
        cd_out(p + 6, k); cd_out(p + 0x206, 0x0A);  /* Laufwerk waehlen, ohne Interrupt */
        for (i = 9; --i; ) s = cd_in(p + 0x206);
        w = 0;
        if (!(s & 0x80)) {
            cd_out(p + 7, 0xA1); for (i = 9; --i; ) cd_in(p + 0x206);
            t = CD_TAKT; n = 0; z = 0;             /* Taktwechsel zaehlen (Mitternacht); steht der Takt, die Abfragen */
            do { s = cd_in(p + 7); if (CD_TAKT != t || ++z == 0x40000UL) { t = CD_TAKT; z = 0; n++; } } while (s & 0x80 && n < 9);
            if ((s & 0x89) == 8) { w = cd_inw(p); for (i = 256; --i; ) cd_inw(p); }
        }
        cd_out(p + 6, 0xA0); cd_in(p + 7); cd_out(p + 0x206, 8);
        if ((w & 0xDF00) == 0x8500) return 1;      /* Paketgeraet, Art 5 = CD-ROM */
    }
    return 0;
}
