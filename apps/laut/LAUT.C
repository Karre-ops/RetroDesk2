/* LAUT.C - Lautstaerkeregler (09.12.2026). Die Shell startet ihn mit einem Klick auf den Lautsprecher links
 * neben der Uhr; Befehlszeile = x-Mitte des Lautsprechers. Kleines Fenster unter der Menueleiste mit einem
 * senkrechten Schieberegler 0..100 %. Maus (ziehen, klicken), Mausrad, Pfeile, Bild auf/ab, Pos1/Ende;
 * Esc, Eingabe oder ein Klick daneben schliessen ihn. Ein zweiter Klick auf den Lautsprecher schliesst ihn
 * ebenfalls (die Shell schickt M_CLOSE an den Task).
 * Wirkung: RD2.INI [System] Lautstaerke= (Prozent; RDSND liest sie beim Laden), SndVolume 0 (Noten/FM,
 * auch AdLib) und 2 (Gesamtlautstaerke im Mischer ab Sound Blaster Pro). Der Schreibtisch bekommt M_TRAY 1
 * und zeichnet den Lautsprecher neu (Balken je nach Lautstaerke, bei 0 ein Kreuz). */
#include "RD2.H"

static HINST inst; static HWND fe, desk; static short v = 100, th; static BYTE zieh; static char ini[80];

static char *zahl(char *p, WORD n) { char t[6]; short i = 0; do t[i++] = (char)('0' + n % 10); while (n /= 10); while (i) *p++ = t[--i]; *p = 0; return p; }
static short spur(short *b) { RECT r; GetClientRect(fe, &r); *b = r.b - 6; return th + 8; }   /* Regler: oben, unten (Mitte des Knopfs) */
static void setz(short n)
{
    char z[6]; WORD l;
    if (n < 0) n = 0; if (n > 100) n = 100;
    if (n == v) return;
    v = n; l = (WORD)n * 127 / 100;
    zahl(z, (WORD)n); ProfileSetStr(ini, "System", "Lautstaerke", z);
    SndVolume(0, l); SndVolume(2, l);
    InvalidateRect(fe, 0, FALSE);
    if (desk) PostMessage(desk, M_TRAY, 1, MAKELONG(n, 1));
}
static void maus(short y) { short b, t = spur(&b); setz(y >= b ? 0 : y <= t ? 100 : (short)((WORD)(b - y) * 100U / (WORD)(b - t))); }
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    PAINT ps; HDC d; RECT r; short b, t, y; char z[6];
    switch (msg) {
    case M_PAINT:
        d = BeginPaint(w, &ps); GetClientRect(w, &r);
        SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r);
        t = spur(&b); y = b - (short)((WORD)(b - t) * (WORD)v / 100U);
        { char *q = zahl(z, (WORD)v); q[0] = '%'; q[1] = 0; }
        SetBkMode(d, BK_TRANSPARENT); SetTextColor(d, C_BLACK); TextOut(d, (r.r - TextWidth(d, z, -1)) / 2, 3, z, -1);
        SetPen(d, C_BLACK); r.l = r.r / 2 - 2; r.r = r.l + 4; r.t = t; r.b = b + 1; Frame(d, &r);   /* Spur */
        r.l -= 6; r.r += 6; r.t = y - 3; r.b = y + 4; SetBrush(d, C_BLACK, PAT_SOLID); FillRect(d, &r);   /* Knopf */
        EndPaint(w, &ps); return 0;
    case M_BUTTONDOWN: zieh = 1; CaptureMouse(w); maus((short)HIWORD(p2)); return 0;
    case M_MOUSEMOVE: if (zieh) maus((short)HIWORD(p2)); return 0;
    case M_BUTTONUP: if (zieh) { zieh = 0; ReleaseMouse(); } return 0;
    case M_WHEEL: setz(v - (short)p1 * 5); return 0;   /* Rad zum Benutzer hin: leiser */
    case M_KEY:
        if (p1 == K_UP) setz(v + 5); else if (p1 == K_DOWN) setz(v - 5);
        else if (p1 == K_PGUP) setz(v + 20); else if (p1 == K_PGDN) setz(v - 20);
        else if (p1 == K_HOME) setz(100); else if (p1 == K_END) setz(0);
        else if (p1 == K_ESC || p1 == K_ENTER) DestroyWindow(w);
        else return DefWindowProc(w, msg, p1, p2);
        return 0;
    case M_ACTIVATE: if (!p1) PostMessage(w, M_CLOSE, 0, 0); return 0;   /* woanders hingeklickt: zu */
    case M_DESTROY: if (zieh) ReleaseMouse(); PostQuit(0); return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
short RDAPI RdMain(HINST i, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; MSG m; HDC d; SYSINFO si; HWND k; short W, H, b, h, x = 0, mh; WORD n;
    (void)show; inst = i;
    KernInfo(&si); for (n = 0; si.home[n] && n < 66; n++) ini[n] = si.home[n];
    if (n && ini[n - 1] != '\\') ini[n++] = '\\';
    ini[n] = 0; { const char *r = "RD2.INI"; while (*r) ini[n++] = *r++; ini[n] = 0; }
    v = ProfileGetInt(ini, "System", "Lautstaerke", 100); if (v < 0 || v > 100) v = 100;
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); th = GetCaps(d, CAPS_TEXTH); ReleaseDC(0, d);
    mh = th + 4;
    while (*cmd == ' ') cmd++;
    while (*cmd >= '0' && *cmd <= '9') x = x * 10 + (*cmd++ - '0');
    if (!x) x = W - 60;
    for (k = GetChild(0, 0); k; k = GetChild(0, k)) if (GetWindowData(k, WD_STIL) & WS_DESKTOP) desk = k;
    wc.name = "RDLaut"; wc.proc = proc; wc.stil = CS_SAVEBITS; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = C_WHITE;
    RegisterClass(&wc);
    b = th * 2 + 10; h = H <= 200 ? 90 : 130; x -= b / 2;
    if (x + b > W) x = W - b; if (x < 0) x = 0;
    if (!(fe = CreateWindow("RDLaut", "", WS_POPUP | WS_BORDER | WS_VISIBLE, x, mh, b, h, 0, 0, inst))) return 1;
    SetActive(fe);
    while (GetMessage(&m)) {
        if (!m.w && m.msg == M_CLOSE) { DestroyWindow(fe); continue; }   /* von der Shell: zweiter Klick auf den Lautsprecher */
        DispatchMessage(&m);
    }
    return 0;
}
