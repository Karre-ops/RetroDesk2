/* VOLL2D.C - ScreenOpen/ScreenClose in RD2.LIB und RD32LIB.OBJ-Programmen (22.12.2026, docs/VOLLBILD.md): laedt RDVOLL.MOD nur fuer
 * die Dauer des Vollbilds. Das Modul traegt sich beim Laden in die API-Tabelle ein und beim Schliessen wieder aus.
 * Liegt im Programm: Kern und Systemdiskette wachsen nicht. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#ifdef __386__
#include "RD2_32.H"
#else
#include "RD2.H"
#endif
WORD RDAPI ScreenOpen(HWND w, SCREEN2D FAR *s)
{
    HMOD m = ModLoad("RDVOLL.MOD"); WORD r, e;
    if (!m) return 0;
    r = VollOpen(w, s); e = LastError();
    if (r != 1) ModFree(m);                       /* 0: Fehler, 2: war schon offen und bleibt es */
    SetLastError(e); return r != 0;
}
void RDAPI ScreenClose(HWND w)
{
    HMOD m;
    if (VollClose(w) && (m = ModLoad("RDVOLL.MOD")) != 0) { ModFree(m); ModFree(m); }
}
