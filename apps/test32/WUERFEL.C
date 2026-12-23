/* WUERFEL.C - Beispiel fuer RD3D (docs/RD3D.md): ein drehender Wuerfel mit Textur und Licht im Fenster, 23.12.2026.
 * Welche Karte zeichnet, ist dem Programm egal. Esc oder Schliessen beendet. Befehlszeile T: 20 Bilder, dann Ende (test/tafel3d.sh).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <string.h>
#include "RD3D.H"
static BYTE ende;
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    switch (msg) {
    case M_KEY: if (p1 == K_ESC) { ende = 1; return 0; } break;
    case M_CLOSE: ende = 1; return 0;
    case M_DESTROY: PostQuit(0); return 0;
    case M_PAINT: { PAINT ps; BeginPaint(w, &ps); EndPaint(w, &ps); } return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
static void wuerfel(void)                          /* sechs Seiten: Normale n, dazu zwei Achsen in der Flaeche */
{
    static const signed char n[6][3] = { { 0, 0, -1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } }; WORD i, k;
    for (i = 0; i < 6; i++) {
        R3ECKE e[4]; float a[3], b[3], f[3]; for (k = 0; k < 3; k++) { f[k] = n[i][k]; a[k] = n[i][(k + 1) % 3]; }
        b[0] = f[1] * a[2] - f[2] * a[1]; b[1] = f[2] * a[0] - f[0] * a[2]; b[2] = f[0] * a[1] - f[1] * a[0];
        for (k = 0; k < 4; k++) { float s = k == 1 || k == 2 ? 1.0f : -1.0f, t = k > 1 ? 1.0f : -1.0f;
            e[k].x = f[0] + a[0] * s + b[0] * t; e[k].y = f[1] + a[1] * s + b[1] * t; e[k].z = f[2] + a[2] * s + b[2] * t; e[k].nx = f[0]; e[k].ny = f[1]; e[k].nz = f[2]; e[k].farbe = 0xFFFFFFFFUL; e[k].u0 = e[k].u1 = (s + 1) / 2; e[k].v0 = e[k].v1 = (t + 1) / 2; }
        R3Draw3(R3P_FAECHER, e, 4);
    }
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static WORD bild[64 * 64]; WNDCLASS wc; MSG g; HWND w; R3INFO in; R3TEX *t; R3LICHT l; R3MAT m, v; WORD x, y, n = 0, test = (WORD)(cmd && *cmd == 'T'); (void)show;
    memset(&wc, 0, sizeof wc); wc.name = "Wuerfel"; wc.proc = proc; wc.inst = inst; wc.hinter = RGB(0, 0, 0); RegisterClass(&wc);
    if (!(w = CreateWindow("Wuerfel", "RD3D", WS_TITLE | WS_CLOSE | WS_BORDER | WS_VISIBLE, 60, 50, 328, 270, 0, 0, inst))) return 1;
    if (!R3Open(w, 320, 240, 0, R3_FENSTER)) { MsgBox(0, "RD3D.M32?", "Wuerfel", MB_OK | MB_ERROR); return 1; }
    R3Info(&in); DbgPrint(in.name);
    for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) bild[y * 64 + x] = (WORD)((x / 8 + y / 8) & 1 ? 0xFFFF : (x / 2) << 11 | y << 5 | 10);   /* Schachbrett, 565 */
    t = R3TexNeu(64, 64, R3X_565, 1); R3TexLaden(t, bild, 0); R3Tex(0, t); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_MIP);
    R3Proj(&m, 0.9f, 4.0f / 3, 0.5f, 50); R3Matrix(R3M_PROJ, &m);
    memset(&l, 0, sizeof l); l.art = R3L_RICHTUNG; l.rx = 0.4f; l.ry = -0.6f; l.rz = 1; l.diffus.r = l.diffus.g = l.diffus.b = 0.9f; R3Licht(0, &l);
    R3Set(R3Z_LICHT, 1); R3Set(R3Z_UMGEBUNG, 0x404040UL); R3Set(R3Z_WEG, R3W_LINKS);
    while (!ende) {
        float a = (float)(TickCount() % 60000) / 1000;
        while (PeekMessage(&g, 1)) DispatchMessage(&g);
        R3Clear(R3C_FARBE | R3C_TIEFE, 0xFF202838UL, 1, 0); R3Dreh(&m, a * 0.7f, a, 0); R3Versch(&v, 0, 0, 5); R3Mal(&m, &m, &v); R3Matrix(R3M_WELT, &m);
        wuerfel(); R3Flip(1); if (test && ++n == 20) ende = 1; TaskYield();
    }
    R3Close(); DestroyWindow(w); DbgPrint("WUERFEL: Ende"); return 0;
}
