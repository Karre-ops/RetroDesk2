/* R3TEST.C - Pruefprogramm RD3D (test/rd3d.sh, 23.12.2026): zeichnet die Szenen aus test/rd3d/SZENEN.C und schreibt sie als C:\Rnn.RAW (RGB).
 * Befehlszeile: V = Vollbild 640x480 16 Bit, sonst Fenster 320x240; B = ohne Dateien, zeigt jede Szene 1 s.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <string.h>
#include "SZENEN.C"
static DWORD bild[640]; static BYTE zeile[1920];
static DWORD RDAPI proc(HWND w, WORD msg, WORD p1, DWORD p2) { if (msg == M_PAINT) { PAINT p; BeginPaint(w, &p); EndPaint(w, &p); return 0; } return DefWindowProc(w, msg, p1, p2); }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; HWND w; R3INFO in; WORD n, x, y, voll = 0, blatt_ = 0; DWORD t; short f; (void)show;
    for (; cmd && *cmd; cmd++) { if (*cmd == 'V') voll = 1; if (*cmd == 'B') blatt_ = 1; }
    memset(&wc, 0, sizeof wc); wc.name = "R3Test"; wc.proc = proc; wc.inst = inst; wc.hinter = RGB(0, 0, 0); RegisterClass(&wc);
    w = CreateWindow("R3Test", "R3Test", WS_TITLE | WS_BORDER | WS_VISIBLE, 20, 40, 340, 270, 0, 0, inst); if (!w) return 1;
    if (voll && !ScreenAcquire(w)) return 1;
    t = TickCount();
    if (!R3Open(w, voll ? 640 : 320, voll ? 480 : 240, 16, (WORD)((voll ? R3_VOLL : R3_FENSTER) | R3_STENCIL))) { if (voll) ScreenRelease(w); DbgHex("R3TEST: R3Open Fehler", LastError()); return 1; }
    R3Info(&in); if (!voll) { DbgPrint(in.name); DbgHex("R3TEST: kann", in.kann); DbgHex("R3TEST: Bild", ((DWORD)in.w << 16) | in.h); DbgHex("R3TEST: Oeffnen ms", TickCount() - t); }
    vorbereiten(in.w, in.h);
    for (n = 0; n < NSZENE; n++) {
        char p[12]; t = TickCount(); szene(n); t = TickCount() - t; if (!voll) DbgHex(szname[n], t);
        if (!blatt_ && (!voll || n % 6 == 3)) {   /* Vollbild: nur vier Bilder, je 900 KB */
            strcpy(p, "C:\\R00.RAW"); p[4] = (char)('0' + n / 10); p[5] = (char)('0' + n % 10); f = FileCreate(p, 0); if (f < 0) { DbgPrint("R3TEST: Datei"); break; }
            for (y = 0; y < in.h; y++) { if (!R3Lesen(0, y, in.w, 1, bild)) break; for (x = 0; x < in.w; x++) { zeile[x * 3] = (BYTE)(bild[x] >> 16); zeile[x * 3 + 1] = (BYTE)(bild[x] >> 8); zeile[x * 3 + 2] = (BYTE)bild[x]; } FileWrite(f, zeile, (WORD)(in.w * 3)); }
            FileClose(f);
        }
        t = TickCount(); R3Flip(0); if (!n && !voll) DbgHex("R3TEST: Zeigen ms", TickCount() - t);
        if (blatt_) { t = TickCount(); while (TickCount() - t < 1000) TaskYield(); }
    }
    R3Close(); if (voll) ScreenRelease(w);
    DbgPrint("R3TEST: Ende"); return 0;
}
