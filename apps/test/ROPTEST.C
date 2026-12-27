/* ROPTEST.C - Umkehren (ROP_NOT) muss auf jedem Grafiktreiber gleich wirken, auch mit gemustertem Pinsel (test/rop.sh, 27.12.2026).
 * Weisse Flaeche einmal umkehren: kein weisser Punkt mehr; noch einmal: alles weiss. Voller Pinsel und die vier Muster.
 * Ausgabe auf COM1: "ROPTEST: Art" (GFX_*) und je Pinsel "ROPTEST: Muster n" = Punkte, die nicht stimmen.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
static HDC d;
static WORD falsch(BYTE weiss)                    /* Rand mit Teilbytes: 37 x 9 Punkte ab 11,30 */
{
    WORD n = 0; short x, y;
    for (y = 30; y < 39; y++) for (x = 11; x < 48; x++) if ((GetPixel(d, x, y) == C_WHITE) != weiss) n++;
    return n;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static char z[] = "ROPTEST: Muster ?"; RECT r; WORD i, n;
    (void)inst; (void)cmd; (void)show;
    d = GetDC(0); DbgHex("ROPTEST: Art", GetCaps(d, CAPS_GFX));
    r.l = 11; r.t = 30; r.r = 48; r.b = 39;
    for (i = PAT_SOLID; i <= PAT_HATCH; i++) {
        SetRop(d, ROP_COPY); SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r); n = falsch(1);
        SetRop(d, ROP_NOT); SetBrush(d, C_BLACK, i); FillRect(d, &r); n += falsch(0);
        FillRect(d, &r); n += falsch(1);
        z[16] = (char)('0' + i); DbgHex(z, n);
    }
    ReleaseDC(0, d); DbgPrint("ROPTEST: Ende");
    return 0;
}
