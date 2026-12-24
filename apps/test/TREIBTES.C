/* TREIBTES.C - laedt TREIBTST.DRV ueber RDTREIB.MOD und fuehrt die Tests aus der Befehlszeile aus, z. B. "12345" (test/treibdienst.sh)
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2DRV.H"
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    HMOD m = ModLoad("RDTREIB.MOD"); DRVHEAD FAR *t; char z[24]; WORD i; const char *s = "TREIBTES: Test ? ";
    (void)inst; (void)show;
    if (!m) { DbgPrint("TREIBTES: RDTREIB laedt nicht"); return 1; }
    if (((TRLADEN)ModProc(m, 2))("TREIBTST.DRV", DRV_NET) || LastError() != RD_ERR_FORMAT) DbgPrint("TREIBTES: falsche Art angenommen");
    if (((TRLADEN)ModProc(m, 2))("?FEHLT.DRV", 99)) DbgPrint("TREIBTES: fehlender Treiber geladen");
    t = ((TRLADEN)ModProc(m, 2))("TREIBTST.DRV", 99);
    if (!t) { DbgHex("TREIBTES: Treiber laedt nicht", LastError()); return 1; }
    for (; cmd && *cmd; cmd++) if (*cmd >= '1' && *cmd <= '9') {
        for (i = 0; s[i]; i++) z[i] = s[i];
        z[i] = 0; z[15] = *cmd; DbgHex(z, t->init((WORD)(*cmd - '0')));
    }
    t->done(); ((TRFREI)ModProc(m, 3))(t); ModFree(m);
    DbgPrint("TREIBTES: Ende");
    return 0;
}
