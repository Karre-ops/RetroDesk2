/* EINGABE.C - InputSend, SysReset, DiskAsk in RD2.LIB (API 2.8, 28.12.2026, docs/FERN.md): laden RDEIN.MOD nur fuer Programme, die es brauchen.
 * Der Kern kennt das Modul nicht und waechst dafuer nicht. SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2ORD.H"

extern FARPROC FAR *_rd2api;
void RDAPI DiskAsk(BOOL an)                       /* Merker im Kern, endet mit dem Programm */
{
    WORD FAR *z = &((RDENDE FAR *)_rd2api[RDO_TASKENDE])->zahl[TaskSelf()];
    if (an) *z &= ~RDENDE_STILL; else *z |= RDENDE_STILL;
}

typedef WORD (RDAPI *EINF)(WORD, WORD, WORD, WORD);
static HMOD ein_m; static EINF ein_f;
WORD RDAPI InputSend(WORD art, WORD a, WORD b, WORD c)
{
    if (art == IS_ENDE) { if (ein_m) ModFree(ein_m); ein_m = 0; ein_f = 0; return 0; }
    if (!ein_f) {
        if (!(ein_m = ModLoad("RDEIN.MOD"))) return RD_ERR_NOTFOUND;
        if (!(ein_f = (EINF)ModProc(ein_m, 2))) { ModFree(ein_m); ein_m = 0; return RD_ERR_NOTSUP; }
    }
    return ein_f(art, a, b, c);
}
WORD RDAPI SysReset(void)
{
    HMOD m = ModLoad("RDEIN.MOD"); FARPROC f; WORD r = RD_ERR_NOTFOUND;
    if (m) { if ((f = ModProc(m, 3)) != 0) r = ((WORD (RDAPI *)(void))f)(); ModFree(m); }
    return r;                                     /* nur, wenn es nicht ging */
}
