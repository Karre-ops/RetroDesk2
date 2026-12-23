/* TAFEL3D.C - 3D-Testtafel und Demo (22.12.2026, auf der neuen API seit 23.12.2026, docs/RD3D.md). Gezeichnet wird in BILDER.C.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Ablauf: jede Funktion einzeln gross (je 3 s), der drehende Retro-PC (8 s), derselbe PC mit allen Effekten, einer nach dem anderen
 * zugeschaltet (je 4 s), am Ende bleibt die Tafel als Uebersicht. Unter jedem Bild steht, wer es zeichnet: Chip, Ersatz, Software, fehlt.
 * Tasten: Leertaste = weiter (auf der Tafel: von vorn), Esc = Ende.
 * Befehlszeile: G = 800x600, K = 320x200, F = im Fenster, T = gleich die Tafel, P = nur der PC, E1..E9 = nur Stufe 2 mit den Effekten bis n, S = steht still,
 * Z = Ende, sobald der Bildzaehler steht, A = Ende, sobald die Tafel steht, L = Bild als C:\TAFEL.RAW ablegen und Ende (Tests). */
#include "BILDER.C"
#define S_PC   19                                  /* Seite 0..18 = Funktion, 19 = PC, 20..28 = Effekte, 29 = Tafel */
#define S_EFF  20
#define S_TAFEL 29
static HINST hi; static BYTE ende, geparkt, steh, fest, autom, ablegen, zaehl, absturz, parken; static WORD seite; static DWORD tseite, bilder; static R3INFO in; static HWND fe;

static WORD wer(DWORD m)                           /* Textnummer: 2 Chip, 8 Ersatz, 3 Software, 4 fehlt */
{
    WORD k = m ? R3Kann(m) : (WORD)(in.chip ? R3_CHIP : R3_SOFTWARE);
    return (WORD)(k == R3_CHIP ? 2 : k == R3_ERSATZ ? 8 : k == R3_SOFTWARE ? 3 : 4);
}
static WORD weff(WORD i) { WORD t = wer(meff[i]); return (WORD)(i == 5 && t == 4 ? 8 : t); }   /* Schatten geht auch ohne Stencil */
static DWORD wfarbe(WORD t) { return t == 4 ? 0xFFFF6040UL : t == 8 ? 0xFFFFD040UL : 0xFF80FF90UL; }
static void kopf(void)
{
    R3Set(R3Z_TIEFE, 0); voll(0, 0, MW, 18, 0xFF0000AAUL); text(8, 5, StrGet(hi, 1), 0xFFFFFFFFUL); text(400, 5, in.name, 0xFFFFFFFFUL);
}
static void tafel(float w)
{
    WORD n, t; float x, y; kopf();
    for (n = 0; n < NFELD; n++) {
        x = 6 + (n % 6) * 106.0f; y = 24 + (n / 6) * 114.0f; t = wer(merk[n]); if (n > 18) t = 4;
        R3Set(R3Z_TIEFE, 0); voll(x - 2, y - 2, 100, 80, 0xFF606878UL); voll(x, y, 96, 76, 0xFF000000UL);
        if (t != 4) { R3Clear(R3C_TIEFE, 0, 1, 0); phase = 0.13f; zeichne(n, x, y); }
        else { R3TL e[2]; eck(&e[0], x + 30, y + 20, 0, 1, 0xFF904030UL, 0, 0); eck(&e[1], x + 66, y + 56, 0, 1, 0xFF904030UL, 0, 0); R3Draw(R3P_LINIEN, e, 2); eck(&e[0], x + 66, y + 20, 0, 1, 0xFF904030UL, 0, 0); eck(&e[1], x + 30, y + 56, 0, 1, 0xFF904030UL, 0, 0); R3Draw(R3P_LINIEN, e, 2); }
        text(x, y + 82, StrGet(hi, (WORD)(10 + n)), 0xFFFFFFFFUL); text(x, y + 92, StrGet(hi, t), wfarbe(t));
    }
    text(6 + 3 * 106, 24 + 3 * 114 + 92, StrGet(hi, 5), 0xFFB0B8C8UL);
    R3Clear(R3C_TIEFE, 0, 1, 0); sicht(6 + 3 * 106 + 151, 24 + 3 * 114 + 34, 0.25f); pc(w);
}
static void bps(void)                             /* Bilder je Sekunde, ueber mindestens 1 s gemittelt (Wunsch Karsten 23.12.2026) */
{
    static DWORD t0, n0; static WORD wert; static BYTE da; char z[24], *p = z; DWORD t = TickCount(); WORD s; LPCSTR q = StrGet(hi, 9);
    if (!t0 || bilder < n0) { t0 = t; n0 = bilder; return; }
    if (t - t0 >= 1000) { wert = (WORD)((bilder - n0) * 10000 / (t - t0)); t0 = t; n0 = bilder; if (!da) DbgHex("TAFEL3D: Zehntelbilder je s", wert); da = 1; if (zaehl) ende = 1; }
    if (!da) return;
    s = wert / 10; if (s > 99) *p++ = (char)('0' + s / 100 % 10); if (s > 9) *p++ = (char)('0' + s / 10 % 10); *p++ = (char)('0' + s % 10); *p++ = ','; *p++ = (char)('0' + wert % 10); *p++ = ' ';
    while (*q) *p++ = *q++; *p = 0; text(500, 30, z, 0xFFFFD040UL);
}
static void bild(float w)
{
    R3Clear(R3C_FARBE | R3C_TIEFE | R3C_STENCIL, 0xFF101222UL, 1, 0); grund(); zo = 1; ox = oy = 0;
    if (seite < S_PC) {
        WORD t = wer(merk[seite]); kopf(); R3Set(R3Z_TIEFE, 0); voll(78, 28, 484, 384, 0xFF606878UL); voll(80, 30, 480, 380, 0xFF000000UL); R3Clear(R3C_TIEFE, 0, 1, 0);
        zo = 5; ox = 80; oy = 30; phase = steh ? 0.13f : (float)((TickCount() - tseite) % 6000) / 6000; if (t != 4) zeichne(seite, 0, 0);
        zo = 2; ox = 80; oy = 420; text(0, 0, StrGet(hi, (WORD)(10 + seite)), 0xFFFFFFFFUL); zo = 1; ox = oy = 0; text(80, 442, StrGet(hi, t), wfarbe(t));
    } else if (seite == S_PC) { sicht(320, 250, 1); pc(w); kopf(); }
    else if (seite < S_TAFEL) {
        WORD n = (WORD)(seite - S_EFF), i, t; sicht(320, 240, 1); pc2(w, (BYTE)(n + 1)); kopf();
        for (i = 0; i <= n; i++) { t = weff(i); text(12, 30 + i * 12.0f, StrGet(hi, (WORD)(40 + i)), i == n ? 0xFFFFFFFFUL : 0xFFA0A8B8UL); if (t == 4 || t == 8) text(120, 30 + i * 12.0f, StrGet(hi, t), wfarbe(t)); }
        bps();
    } else tafel(w);
    if (seite != S_TAFEL) text(80, 464, StrGet(hi, 7), 0xFFB0B8C8UL);
    if (ablegen && bilder == 1) {
        static DWORD b[800]; static BYTE q[2400]; WORD x, y; short f = FileCreate("C:\\TAFEL.RAW", 0);
        for (y = 0; f >= 0 && y < in.h; y++) { R3Lesen(0, y, in.w, 1, b); for (x = 0; x < in.w; x++) { q[x * 3] = (BYTE)(b[x] >> 16); q[x * 3 + 1] = (BYTE)(b[x] >> 8); q[x * 3 + 2] = (BYTE)b[x]; } FileWrite(f, q, (WORD)(in.w * 3)); }
        if (f >= 0) FileClose(f); ende = 1; DbgPrint("TAFEL3D: abgelegt");
    }
    R3Flip(1); bilder++;
}
static void weiter(void) { seite = (WORD)(seite == S_TAFEL ? 0 : seite + 1); tseite = TickCount(); }
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    switch (msg) {
    case M_SCREENLOST: R3Park(); geparkt = 1; return 0;
    case M_SCREENBACK: if (!R3Neu()) ende = 1; geparkt = 0; return 0;
    case M_KEY: if (p1 == K_ESC) { ende = 1; return 0; } if (p1 == ' ') { weiter(); return 0; } break;
    case M_CLOSE: ende = 1; return 0;
    case M_DESTROY: PostQuit(0); return 0;
    case M_PAINT: { PAINT ps; BeginPaint(w, &ps); EndPaint(w, &ps); } return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static BYTE f[2600]; WNDCLASS wc; MSG g; WORD bw = 640, bh = 480, n = 0, i = 0, fen = 0; const char *c; DWORD t0; char p[84]; SYSINFO si; short h;
    (void)show; hi = inst;
    for (c = cmd; c && *c; c++) switch (*c) {
        case 'S': steh = 1; break; case 'G': bw = 800; bh = 600; break; case 'K': bw = 320; bh = 200; break; case 'F': fen = 1; bw = 320; bh = 240; break; case 'T': seite = S_TAFEL; break; case 'P': seite = S_PC; fest = 1; break;
        case 'E': if (c[1] >= '1' && c[1] <= '9') { seite = (WORD)(S_EFF + *++c - '1'); fest = 1; } break; case 'A': autom = 1; break; case 'L': ablegen = 1; break; case 'Z': zaehl = 1; break; case 'X': absturz = 1; break; case 'N': parken = 1; break; }
    memset(&wc, 0, sizeof wc); wc.name = "Tafel3d"; wc.proc = proc; wc.inst = inst; wc.hinter = RGB(0, 0, 0); if (!RegisterClass(&wc)) return 1;
    fe = CreateWindow("Tafel3d", StrGet(inst, 1), WS_TITLE | WS_CLOSE | WS_BORDER | WS_VISIBLE, 40, 40, (WORD)(fen ? bw + 8 : 240), (WORD)(fen ? bh + 30 : 60), 0, 0, inst);
    if (!fe || !fen && !ScreenAcquire(fe)) return 2;
    if (!R3Open(fe, bw, bh, 16, (WORD)((fen ? R3_FENSTER : R3_VOLL) | R3_STENCIL | R3_AA))) { if (!fen) ScreenRelease(fe); MsgBox(0, StrGet(inst, 6), StrGet(inst, 1), MB_OK | MB_WARN); DestroyWindow(fe); return 3; }
    R3Info(&in); KernInfo(&si); while (si.home[i]) { p[i] = si.home[i]; i++; } if (i && p[i - 1] != '\\') p[i++] = '\\'; strcpy(p + i, "SYS8.FNT");
    if ((h = FileOpen(p, FO_READ)) >= 0) { n = FileRead(h, f, sizeof f); FileClose(h); }
    if (laden(in.w, in.h, f, n)) {
        DbgPrint(in.chip ? "TAFEL3D: Chip" : "TAFEL3D: Software"); DbgPrint(in.name); t0 = tseite = TickCount();
        if (parken) { bild(0.5f); bilder = 0; R3Park(); if (!R3Neu()) ende = 1; }   /* Test: wie Alt+Tab hin und zurueck */
        while (!ende) {
            float a = 0.5f;
            while (PeekMessage(&g, 1)) { if (g.msg == M_QUIT) { ende = 1; break; } DispatchMessage(&g); }
            if (ende) break;
            if (geparkt) { WaitMessage(); continue; }
            if (!fest && seite != S_TAFEL && TickCount() - tseite > (seite == S_PC ? 8000UL : seite >= S_EFF ? 4000UL : 3000UL)) weiter();
            if (!steh) a += (float)(TickCount() % 12000) / 12000 * 2 * PI;
            bild(a); if (absturz && bilder == 3) *(volatile DWORD *)0xFFF00000UL = 0;   /* Test: Absturz mit eingeschalteter Karte */
            if (bilder == 2) { DbgHex("TAFEL3D: 2 Bilder in ms", TickCount() - t0); DbgPrint("TAFEL3D: bereit"); }
            if (autom && seite == S_TAFEL && bilder >= 5) ende = 1;
            TaskYield();
        }
    }
    R3Close(); if (!fen) ScreenRelease(fe); DestroyWindow(fe); while (GetMessage(&g)) DispatchMessage(&g);
    return 0;
}
