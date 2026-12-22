/* VOLL2D.C - Vorfuehrung und Pruefprogramm fuer das Zeichnen im Vollbild (ScreenOpen usw., docs/VOLLBILD.md, test/voll2d.sh).
 * Rollender Boden aus Kacheln, Kugeln mit durchsichtigem Rand (auch ueber den Bildrand), Balken. Laeuft als 16- und als RD2/32-Programm.
 * Befehlszeile: Ziffer 0..8 = Modus (640, 800, 1024 mit 8, 16, 32 Bit), T = nach 40 Bildern stehen bleiben (Test), A = danach Ende, W = nach 20 Bildern zum Schreibtisch und zurueck. Esc beendet. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#ifdef __386__
#include "RD2_32.H"
#else
#include "RD2.H"
#endif
#define KACH 32
#define KUG 24
static SCREEN2D s; static BYTE puf[KACH * 4 * KACH]; static WORD pb, bild; static BYTE ende, park, test, autom, wechsel; static DWORD zuf;
static DWORD farbe(WORD r, WORD g, WORD b)        /* 0..255 */
{
    if (s.bpp == 8) return 16 + ((r * 5 >> 8) * 36 + (g * 5 >> 8) * 6 + (b * 5 >> 8));   /* irgendeine, aber fest */
    return ((DWORD)(r >> (8 - s.rbit)) << s.rpos) | ((DWORD)(g >> (8 - s.gbit)) << s.gpos) | ((DWORD)(b >> (8 - s.bbit)) << s.bpos);
}
static void punkt(WORD x, WORD y, DWORD f) { BYTE *p = puf + y * KACH * pb + x * pb; if (pb == 1) *p = (BYTE)f; else if (pb == 2) *(WORD *)p = (WORD)f; else *(DWORD *)p = f; }
static DWORD durch(void) { return farbe(255, 0, 255); }
static void ablegen(void)                         /* 2 Kacheln, 4 Kugeln in die Ablage */
{
    WORD k, x, y; short a, b, q;
    for (k = 0; k < 6; k++) {
        for (y = 0; y < KACH; y++) for (x = 0; x < KACH; x++) {
            if (k < 2) punkt(x, y, ((x ^ y) & 8) ? farbe(40 + k * 40, 90, 60) : farbe(30 + k * 40, 70 + x, 50));
            else { a = (short)x * 2 - 31; b = (short)y * 2 - 31; q = a * a + b * b;
                punkt(x, y, q > 31 * 31 ? durch() : farbe((k & 1) ? 255 - q / 8 : 60, (k & 2) ? 255 - q / 8 : 60, 200 - q / 10)); }
        }
        ScreenLoad((short)(k * KACH), S2_ABLAGE, KACH, KACH, puf, KACH * pb, KACH * KACH * pb);
    }
}
static WORD rnd(WORD n) { zuf = zuf * 1103515245UL + 12345; return (WORD)((zuf >> 16) & 0x7FFF) % n; }
static void malen(void)
{
    short x, y; WORD k, sch = bild * 2 % KACH;
    for (y = -(short)sch; y < (short)s.h; y += KACH) for (x = 0; x < (short)s.w; x += KACH)
        ScreenCopy((short)((((x + y + sch) / KACH) & 1) * KACH), S2_ABLAGE, KACH, KACH, x, y);
    zuf = 4711;
    for (k = 0; k < KUG; k++) { short bx = rnd(s.w + 64), by = rnd(s.h + 64); ScreenSprite((short)((2 + (k & 3)) * KACH), S2_ABLAGE, KACH, KACH, (short)((bx + bild * (k % 5 + 1)) % (s.w + 64) - 32), (short)(by - 32), durch()); }
    ScreenFill(20, 20, 200, 12, farbe(0, 0, 0)); ScreenFill(22, 22, (short)(bild * 4 % 196), 8, farbe(255, 200, 0));
    ScreenCopy(20, 20, 200, 12, 60, 26);          /* ueberlappt nach unten rechts */
    ScreenFill(-10, (short)(s.h - 8), (short)(s.w + 50), 30, farbe(200, 30, 30));   /* unten abgeschnitten: darf nicht in die Ablage laufen */
    ScreenFlip(!test); bild++;
}
static WORD oeffnen(HWND w) { if (!ScreenOpen(w, &s)) return 0; pb = s.bpp / 8; ablegen(); return 1; }
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    switch (msg) {
    case M_SCREENLOST: DbgPrint("VOLL2D: geparkt"); park = 1; return 0;
    case M_SCREENBACK: DbgPrint("VOLL2D: zurueck"); park = 0; if (!oeffnen(w)) ende = 1; else if (test) { bild--; malen(); bild--; malen(); } return 0;
    case M_KEY: if (p1 == K_ESC) { ende = 1; return 0; } break;
    case M_DESTROY: PostQuit(0); return 0;
    case M_PAINT: { PAINT ps; BeginPaint(w, &ps); EndPaint(w, &ps); } return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static const WORD br[3] = { 640, 800, 1024 }, ho[3] = { 480, 600, 768 }, ti[3] = { 8, 16, 32 }; WNDCLASS wc; MSG m; HWND w; WORD i = 9; DWORD t = 0;
    (void)show;
    for (; *cmd; cmd++) { if (*cmd >= '0' && *cmd <= '8') i = *cmd - '0'; if (*cmd == 'T') test = 1; if (*cmd == 'A') autom = 1; if (*cmd == 'W') wechsel = 1; }
    wc.name = "Voll2D"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    if (!RegisterClass(&wc) || !(w = CreateWindow("Voll2D", "Vollbild 2D", WS_TITLE | WS_VISIBLE, 0, 0, 200, 60, 0, 0, inst))) return 1;
    s.groesse = sizeof s; m.p1 = i; if (i == 9) i = 3;   /* ohne Ziffer: 640x480 mit 16 Bit, sonst 256 Farben */
    s.w = br[i % 3]; s.h = ho[i % 3]; s.bpp = ti[i / 3];
    if (!oeffnen(w) && (m.p1 != 9 || (s.bpp = 8, !oeffnen(w)))) { DbgPrint("VOLL2D: Modus fehlt"); DestroyWindow(w); return 2; }
    DbgPrint(s.karte); DbgHex("VOLL2D: Chip", s.chip); DbgHex("VOLL2D: Seiten", s.seiten); DbgHex("VOLL2D: Ablage", s.ablage); DbgHex("VOLL2D: Adresse", s.fbphys);
    t = TickCount();
    while (!ende) {
        while (PeekMessage(&m, 1)) { if (m.msg == M_QUIT) { ende = 1; break; } DispatchMessage(&m); }
        if (ende) break;
        if (park || (test && bild >= 40)) {
            if (t && !park) { DbgHex("VOLL2D: 40 Bilder in ms", TickCount() - t); t = 0; if (autom) { ende = 1; continue; } }
            WaitMessage(); continue;
        }
        malen(); TaskYield();
        if (wechsel && bild == 20) {              /* wie Alt+Tab: Schreibtisch zeichnen lassen, dann wieder in den Vollbildmodus */
            wechsel = 0; ScreenRelease(w); for (i = 0; i < 50; i++) { while (PeekMessage(&m, 1)) DispatchMessage(&m); TaskYield(); }
            if (!oeffnen(w)) break;
            DbgPrint("VOLL2D: gewechselt");
        }
    }
    ScreenClose(w); DestroyWindow(w); while (GetMessage(&m)) DispatchMessage(&m);
    DbgPrint("VOLL2D: Ende");
    return 0;
}
