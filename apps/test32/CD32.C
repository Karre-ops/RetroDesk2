/* CD32.C - CD-Musik aus einem 32-Bit-Programm (Cd* ueber RD32.MOD), test/cdmusik.sh, 22.12.2026: Titel, zwei Sekunden Titel 2,
 * Pause, Titel 3, Stopp. Meldet ueber DbgHex/DbgPrint.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2_32.H"
static void warte(DWORD ms) { DWORD t = TickCount(); while (TickCount() - t < ms) TaskYield(); }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WORD lw = 99, i, n; CDSTAND s; DWORD a = 0, b = 0, t;
    (void)inst; (void)cmd; (void)show;
    n = CdDrives(&lw); DbgHex("CD32: Laufwerke", ((DWORD)n << 16) | lw); if (!n) return 1;
    DbgHex("CD32: Zustand", CdState(lw, &s)); DbgHex("CD32: Titel", ((DWORD)s.erst << 16) | s.letzt); DbgHex("CD32: Laenge", s.laenge);
    for (i = s.erst; i <= s.letzt; i++) { t = 0; n = CdTrack(lw, i, &t); DbgHex("CD32: Art und Anfang", ((DWORD)n << 24) | t); if (i == 2) a = t; if (i == 3) b = t; }
    DbgHex("CD32: Spielen", CdPlay(lw, a, b)); warte(2000);
    DbgHex("CD32: spielt", CdState(lw, &s)); DbgHex("CD32: laeuft Titel", s.titel);
    DbgHex("CD32: Pause", CdPause(lw, TRUE)); warte(1000); DbgHex("CD32: steht", CdState(lw, &s));
    DbgHex("CD32: Titel 3", CdPlay(lw, b, s.laenge)); warte(2000);
    DbgHex("CD32: Stopp", CdStop(lw)); warte(500); DbgHex("CD32: fertig", CdState(lw, &s));
    DbgPrint("CD32: Ende");
    return 0;
}
