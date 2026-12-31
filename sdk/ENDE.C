/* ENDE.C - SysReset, SysAus in RD2.LIB (30.12.2026): laden RDENDE.MOD erst, wenn ein Programm neu startet oder ausschaltet.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
static WORD ende(WORD nr)
{
    HMOD m = ModLoad("RDENDE.MOD"); FARPROC f; WORD r = RD_ERR_NOTFOUND;
    if (m) { if ((f = ModProc(m, nr)) != 0) r = ((WORD (RDAPI *)(void))f)(); ModFree(m); }
    return r;                                     /* nur, wenn es nicht ging */
}
WORD RDAPI SysReset(void) { return ende(2); }
WORD RDAPI SysAus(void) { return ende(3); }
