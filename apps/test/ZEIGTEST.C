/* ZEIGTEST.C - Phase 4: Mauszeiger-Formen. test/zeiger.sh bewegt die Maus und schickt Tasten:
 *   1: Fadenkreuz ueber dem Fenster (CursorSet)         -> Bild zeig1
 *   2: Sanduhr ohne Mausbewegung (CursorBusy)          -> Bild zeig2
 *   3: Textzeiger, danach Bewegung                      -> Bild zeig3
 * Fuer test/sanduhr.sh (24.12.2026), je rund 2,5 s Arbeit ohne Nachrichten abzuholen:
 *   5: DOS-Aufrufe mit CursorBusy, 6: DOS-Aufrufe ohne, 7: nur rechnen, 8: DOS nur 250 ms, 9: Programm starten,
 *   a: PeekMessage-Schleife (holt ab, keine Sanduhr), b: dauernd zeichnen, c: dauernd unter dem Zeiger zeichnen, Ende bei jedem Druck 2 ms
 *   spaeter, rund um den Augenblick, in dem die Sanduhr kommt (24 Drucke: 490 bis 536 ms)
 * Position und Form meldet das Programm auf COM1, test/zeiger_pruef.py vergleicht die Bilder. */
#include "RD2.H"

static int fertig; static WORD spaet = 490;
static void pos(LPCSTR t, WORD form)
{
    POINT p; CursorPos(&p);
    DbgHex(t, MAKELONG(p.x, p.y)); DbgHex("ZEIGTEST: Form", form);
}
static void arbeit(HWND h, char k)
{
    DWORD t = TickCount(); WORD ms = k == '8' ? 250 : k == 'c' ? spaet : 2500, i = 0; MSG m; HDC d;
    DbgPrint("ZEIGTEST: Arbeit");
    if (k == '5') CursorBusy(TRUE);
    while (TickCount() - t < ms) {
        if (k == '7') { volatile WORD n; for (n = 0; n < 5000; n++) ; }
        else if (k == 'a') PeekMessage(&m, 0);
        else if (k == 'b') { RECT r; d = GetDC(h); r.l = 4; r.t = 4; r.r = 60; r.b = 40; SetBrush(d, ++i & 1 ? C_BLACK : C_WHITE, PAT_SOLID); FillRect(d, &r); ReleaseDC(h, d); }
        else if (k == 'c') { RECT r; short H; d = GetDC(h); H = GetCaps(d, CAPS_H); r.l = 4; r.t = H / 5; r.r = 440; r.b = H * 9 / 20; SetBrush(d, ++i & 1 ? C_BLACK : C_WHITE, PAT_SOLID); FillRect(d, &r); ReleaseDC(h, d); }
        else FileAttr("A:\\GIBTS\\NICHT.TXT", 0, 0);
    }
    if (k == 'c') spaet += 2;
    if (k == '5') CursorBusy(FALSE);
    DbgPrint("ZEIGTEST: Ende Arbeit");
}
static DWORD RDCALLBACK proc(HWND h, WORD msg, WORD p1, DWORD p2)
{
    PAINT ps;
    switch (msg) {
    case M_PAINT: BeginPaint(h, &ps); EndPaint(h, &ps); return 0;
    case M_CHAR:
        if (p1 == '1') pos("ZEIGTEST: Z1", CUR_CROSS);
        else if (p1 == '2') { CursorBusy(TRUE); pos("ZEIGTEST: Z2", CUR_WAIT); }
        else if (p1 == '3') { CursorBusy(FALSE); CursorSet(0, CUR_TEXT); DbgPrint("ZEIGTEST: text"); }
        else if (p1 == '4') pos("ZEIGTEST: Z3", CUR_TEXT);
        else if ((p1 >= '5' && p1 <= '8') || p1 == 'a' || p1 == 'b' || p1 == 'c') arbeit(h, (char)p1);
        else if (p1 == '9') { DbgPrint("ZEIGTEST: Start"); TaskExec("SHELL.EXE", "", SW_SHOW); DbgPrint("ZEIGTEST: gestartet"); }
        else if (p1 == 'p') { POINT p; CursorPos(&p); DbgHex("ZEIGTEST: Ort", MAKELONG(p.x, p.y)); }
        else if (p1 == 'q') fertig = 1;
        return 0;
    }
    return DefWindowProc(h, msg, p1, p2);
}
short RDAPI RdMain(HINST inst, LPCSTR cl, WORD show)
{
    WNDCLASS wc; HWND w; HDC d; short W, H; MSG m;
    (void)cl; (void)show;
    wc.name = "ZeigTest"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    RegisterClass(&wc);
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); ReleaseDC(0, d);
    w = CreateWindow("ZeigTest", "Zeigertest", WS_NORMAL | WS_VISIBLE, W / 8, H / 6, W * 3 / 4, H * 2 / 3, 0, 1, inst);
    CursorSet(0, CUR_CROSS);
    DbgPrint("ZEIGTEST: bereit");
    while (!fertig && GetMessage(&m)) DispatchMessage(&m);
    DestroyWindow(w);
    DbgPrint("ZEIGTEST: fertig");
    return 0;
}
