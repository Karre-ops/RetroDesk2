/* ZEILEN32.C - prueft ScreenUpdateZeilen (test/zeilen32.sh): Bild A ganz zeigen, dann Bild B nur in einigen Zeilen.
 * Befehlszeile: Z = Zeilen einzeln, E = dasselbe Ergebnis im Schatten gebaut und mit ScreenUpdate gezeigt, A = nur Bild A;
 * dahinter L = Baenke nicht erzwingen (linear, wenn BIOS oder Kartentreiber es koennen);
 * dazu 1 = 800x600 16 Bit statt 640x480 8 Bit (Bankgrenze mitten in einer Zeile). Wartet danach, bis der Test abbricht. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <stdio.h>
#include "RD2_32.H"
static SCREENINFO si;
static void bild(WORD y0, WORD y1, BYTE m) { WORD y, x; for (y = y0; y <= y1 && y < si.h; y++) { BYTE *z = ScreenPtr() + (DWORD)y * si.zeilenbytes; for (x = 0; x < si.zeilenbytes; x++) z[x] = (BYTE)((x + y * 3) ^ m); } }
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2) { if (msg == M_DESTROY) { PostQuit(0); return 0; } return DefWindowProc(w, msg, p1, p2); }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static const WORD b[][2] = { { 0, 0 }, { 95, 130 }, { 300, 299 }, { 410, 410 }, { 470, 9999 }, { 9000, 9001 } }; WNDCLASS wc; MSG m; HWND f; WORD i, n = 0; DWORD t, g; char art = cmd[0], gr = cmd[1]; WORD zw = cmd[1] && cmd[2] == 'L' ? 0 : VESA_BANK;
    (void)show; wc.name = "Zeil32"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    if (!RegisterClass(&wc) || !(f = CreateWindow("Zeil32", "Zeilen", WS_TITLE | WS_VISIBLE, 0, 0, 200, 60, 0, 0, inst)) || !ScreenAcquire(f)) return 1;
    if (!(gr == '1' ? ScreenModeVesa(800, 600, 16 | zw, &si) : ScreenModeVesa(640, 480, 8 | zw, &si))) { ScreenRelease(f); return 2; }
    bild(0, 9999, 0); ScreenUpdate();
    if (art == 'E') for (i = 0; i < 6; i++) if (b[i][0] <= b[i][1]) bild(b[i][0], b[i][1], 0x5A);
    if (art == 'E') ScreenUpdate();
    if (art == 'Z') { bild(0, 9999, 0x5A); for (i = 0; i < 6; i++) ScreenUpdateZeilen(b[i][0], b[i][1]); }
    if (art == 'T') {
        t = TickCount(); for (i = 0; i < 20; i++) ScreenUpdate(); g = TickCount() - t;
        t = TickCount(); for (i = 0; i < 200; i++) ScreenUpdateZeilen(100, 115); t = TickCount() - t;
        ScreenRelease(f); DestroyWindow(f); printf("ZEILEN32: ganz %lu us, 16 Zeilen %lu us\n", g * 50, t * 5); if (t * 5 * 10 < g * 50) DbgPrint("ZEILEN32: schneller"); DbgHex("ZEILEN32: ganz us", g * 50); DbgHex("ZEILEN32: 16 Zeilen us", t * 5); return 0;
    }
    DbgPrint("ZEILEN32: bereit"); (void)n;
    while (GetMessage(&m)) DispatchMessage(&m);
    return 0;
}
