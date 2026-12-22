/* CDSPIEL.C - Musik-CDs abspielen und auswerfen (CDSPIEL.EXE, 22.12.2026). Alles ueber sdk/CD.C, geht mit RDCD.COM und MSCDEX.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Kleines Fenster wie ein Geraet: Anzeige (Zustand, Zeit, Titel) und fuenf Tasten mit Symbolen (Wunsch Karsten: kompakt wie Winamp).
 * Tasten: Leertaste/Eingabe Abspielen und Pause, S Stopp, Pfeile Zurueck und Vor, A Auswerfen, Esc Schliessen.
 * RD-Menue "CD-Spieler" (nur mit CD-Laufwerk). Laufwerksmenue "Auswerfen": Befehlszeile "A X:", ohne Fenster.
 * Die Musik laeuft nach dem Schliessen weiter. "T": spielt eine feste Folge und meldet sie auf COM1 (test/cdmusik.sh). */
#include "RD2.H"
enum { ZUR, PLAY, STOP, VOR, AUS, NT };            /* Tasten von links */
static HINST hi; static HWND fe; static WORD lw; static BYTE test, neu = 1, druck = 0xFF; static CDSTAND s, l; static DWORD an[101]; static BYTE art[101];
static WORD wahl;                                  /* Titel, der laeuft oder als naechster kommt (ab 0) */
static short kh, dw, dh, sd, bw, bh, by, ah, sx; static COLOR hell; static char alt[6], az[2][14]; static BYTE as;

static char *kopie(char *q, LPCSTR t) { while (*t) *q++ = *t++; *q = 0; return q; }
static char *zeit(char *q, DWORD f)                /* 1/75 s -> M:SS */
{
    WORD k = (WORD)(f / 75), m = k / 60; k %= 60;
    if (m > 9) *q++ = (char)('0' + m / 10); *q++ = (char)('0' + m % 10); *q++ = ':'; *q++ = (char)('0' + k / 10); *q++ = (char)('0' + k % 10); *q = 0; return q;
}
static char *zwei(char *q, WORD n) { *q++ = (char)(n > 9 ? '0' + n / 10 : ' '); *q++ = (char)('0' + n % 10); *q = 0; return q; }
static void box(HDC d, short x, short y, short b, short h, COLOR c)
{
    RECT q; q.l = x; q.t = y; q.r = (short)(x + b); q.b = (short)(y + h); SetBrush(d, c, PAT_SOLID); FillRect(d, &q);
}
static void keil(HDC d, short x, short y, short b, short h, BYTE links, COLOR c)   /* Dreieck, Spitze rechts oder links */
{
    short i, k; for (i = 0; i < b; i++) { k = (short)((long)(links ? i + 1 : b - i) * h / b); if (k < 1) k = 1; box(d, (short)(x + i), (short)(y + (h - k) / 2), 1, k, c); }
}
static void symbol(HDC d, BYTE n, short x, short y, short h, COLOR c)   /* n Taste, 5 = Pause; x = Mitte */
{
    short b = (short)(kh < 12 ? h * 3 / 2 : h), e = (short)(b / 4 > 2 ? b / 4 : 2), i;
    x -= b / 2;
    switch (n) {
    case PLAY: keil(d, x, y, b, h, 0, c); return;
    case 5: box(d, x, y, (short)(b / 3), h, c); box(d, (short)(x + b - b / 3), y, (short)(b / 3), h, c); return;
    case STOP: box(d, x, y, b, h, c); return;
    case ZUR: box(d, x, y, 2, h, c); keil(d, (short)(x + 2), y, (short)(b - 2), h, 1, c); return;
    case VOR: keil(d, x, y, (short)(b - 2), h, 0, c); box(d, (short)(x + b - 2), y, 2, h, c); return;
    case AUS: { short g = (short)(h - e - 1); if (kh < 12) g = (short)(h - 3); for (i = 0; i < g; i++) { short k = (short)((long)(i + 1) * b / g); box(d, (short)(x + (b - k) / 2), (short)(y + i), k, 1, c); }
                box(d, x, (short)(y + g + 1), b, (short)(h - g - 1), c); } return;
    }
}
static void taste(HDC d, BYTE n)
{
    short x = (short)(6 + n * (bw + 3)), h = (short)(bh / 2); BYTE u = (BYTE)(druck == n);
    box(d, x, by, bw, bh, C_BLACK); box(d, (short)(x + 1), (short)(by + 1), (short)(bw - 2), (short)(bh - 2), u ? C_BLACK : C_WHITE);
    symbol(d, (BYTE)(n == PLAY && s.zustand == CD_SPIELT ? 5 : n), (short)(x + bw / 2), (short)(by + (bh - h) / 2), h, u ? C_WHITE : C_BLACK);
}
static const BYTE seg[11] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x40 };   /* a b c d e f g; 10 = Strich */
static void ziffer(HDC d, short x, short y, char z)
{
    BYTE m = z == ' ' ? 0 : seg[z == '-' ? 10 : z - '0']; short h = (short)(dh / 2);
    box(d, x, y, dw, dh, C_BLACK);
    if (m & 1)  box(d, x, y, dw, sd, hell);
    if (m & 2)  box(d, (short)(x + dw - sd), y, sd, h, hell);
    if (m & 4)  box(d, (short)(x + dw - sd), (short)(y + h), sd, (short)(dh - h), hell);
    if (m & 8)  box(d, x, (short)(y + dh - sd), dw, sd, hell);
    if (m & 16) box(d, x, (short)(y + h), sd, (short)(dh - h), hell);
    if (m & 32) box(d, x, y, sd, h, hell);
    if (m & 64) box(d, x, (short)(y + (dh - sd) / 2), dw, sd, hell);
}
static void anzeige(HDC d, BOOL alles)             /* nur, was sich geaendert hat */
{
    char z[8], t[2][14], *p; short i, x = (short)(sx + 24), y = (short)(4 + (ah - dh) / 2), k; WORD m = (WORD)(s.imtitel / 75);
    if (alles) { RECT r; GetClientRect(fe, &r); box(d, 6, 4, (short)(r.r - 12), ah, C_BLACK); }
    if (s.zustand >= CD_SPIELT) { z[0] = (char)(m / 600 ? '0' + m / 600 % 10 : ' '); z[1] = (char)('0' + m / 60 % 10); z[2] = (char)('0' + m % 60 / 10); z[3] = (char)('0' + m % 10); }
    else z[0] = ' ', z[1] = z[2] = z[3] = '-';
    if (alles || as != s.zustand) {
        box(d, sx, (short)(y + dh / 4), 16, (short)(dh / 2), C_BLACK);
        if (s.zustand) symbol(d, (BYTE)(s.zustand == CD_SPIELT ? PLAY : s.zustand == CD_PAUSE ? 5 : STOP), (short)(sx + 8), (short)(y + dh / 3), (short)(dh / 3), hell);
    }
    for (i = 0; i < 4; i++) {
        if (alles || z[i] != alt[i]) ziffer(d, x, y, z[i]);
        alt[i] = z[i]; x += (short)(dw + sd + 1);
        if (i == 1) { if (alles) { box(d, x, (short)(y + dh / 3 - sd / 2), sd, sd, hell); box(d, x, (short)(y + dh * 2 / 3), sd, sd, hell); } x += (short)(2 * sd + 1); }
    }
    t[1][0] = 0;                                   /* rechts: "Titel 2/14", darunter die Laenge */
    if (!s.zustand) kopie(t[0], StrGet(hi, 5));
    else {
        p = kopie(t[0], StrGet(hi, 2)); m = s.erst + wahl; if (m > 9) *p++ = (char)('0' + m / 10); *p++ = (char)('0' + m % 10); *p++ = '/';
        m = s.letzt; if (m > 9) *p++ = (char)('0' + m / 10); *p++ = (char)('0' + m % 10); *p = 0;
        if (art[wahl] == 1) zeit(t[1], an[wahl + 1] - an[wahl]); else kopie(t[1], StrGet(hi, 3));
    }
    SetBkMode(d, BK_TRANSPARENT); SetTextColor(d, hell);
    for (k = 0; k < 2; k++) {
        for (i = 0; t[k][i] && t[k][i] == az[k][i]; i++) ;
        if (alles || t[k][i] != az[k][i]) { y = (short)(4 + (ah - 2 * kh - 2) / 2 + k * (kh + 2)); box(d, (short)(x + 8), y, (short)(5 * bw + 10 - x), kh, C_BLACK); TextOut(d, (short)(x + 8), y, t[k], -1); }
        kopie(az[k], t[k]);
    }
    if (as != s.zustand && !alles) taste(d, PLAY);
    as = s.zustand;
}
static void malen(void) { HDC d = GetDC(fe); if (d) { anzeige(d, FALSE); ReleaseDC(fe, d); } }
static short musik(short i, short r)               /* naechster Musiktitel ab i in Richtung r, -1 = keiner */
{
    short n = (short)(s.letzt - s.erst + 1);
    for (; i >= 0 && i < n; i += r) if (art[i] == 1) return i;
    return -1;
}
static void stand(void)
{
    char z[40], *p; WORD i, n = 0;
    CdState(lw, &s);
    if (neu || !s.zustand != !l.zustand || s.laenge != l.laenge || s.letzt != l.letzt) {   /* andere CD: Titel lesen */
        neu = 0; wahl = 0;
        if (s.zustand) {
            for (i = s.erst; i <= s.letzt && i < 100; i++, n++) art[n] = (BYTE)CdTrack(lw, i, &an[n]);
            an[n] = s.laenge; if (musik(0, 1) > 0) wahl = musik(0, 1);
            for (i = 0; test && i < n; i++) { p = kopie(z, StrGet(hi, 2)); p = zwei(p, s.erst + i); p = kopie(p, "   "); if (art[i] == 1) zeit(p, an[i + 1] - an[i]); else kopie(p, StrGet(hi, 3)); DbgPrint(z); }
        }
    }
    if (s.zustand >= CD_SPIELT && s.titel >= s.erst && s.titel <= s.letzt) wahl = s.titel - s.erst;
    if (test && (s.zustand != l.zustand || s.imtitel / 75 != l.imtitel / 75)) {
        if (s.zustand < CD_SPIELT) DbgPrint(StrGet(hi, s.zustand ? 6 : 5));
        else { p = kopie(z, StrGet(hi, 2)); p = zwei(p, s.titel); p = kopie(p, "   "); p = zeit(p, s.imtitel); if (s.zustand == CD_PAUSE) kopie(p, StrGet(hi, 7)); DbgPrint(z); }
    }
    l = s; malen();
}
static void spiel(short i)                         /* ab Titel i bis zum Ende der CD */
{
    if (i < 0) { MsgBox(fe, StrGet(hi, 4), StrGet(hi, 1), MB_OK | MB_INFO); return; }
    if (!CdPlay(lw, an[i], s.laenge)) MsgBox(fe, StrGet(hi, 10), StrGet(hi, 1), MB_OK | MB_WARN);
}
static void tun(BYTE n)
{
    short i;
    if (n == AUS) CdEject(lw, s.zustand != CD_KEINE);
    else if (!s.zustand) return;
    else switch (n) {
    case PLAY: if (s.zustand == CD_STEHT) spiel(musik(wahl, 1)); else CdPause(lw, s.zustand == CD_SPIELT); break;
    case STOP: CdStop(lw); break;
    default:                                       /* steht: nur waehlen; spielt: springen. Zurueck nach 3 s: an den Anfang */
        i = n == VOR ? musik(wahl + 1, 1) : s.zustand >= CD_SPIELT && s.imtitel > 225 ? (short)wahl : musik((short)(wahl - 1), -1);
        if (i < 0) { if (n == VOR || s.zustand < CD_SPIELT) return; i = (short)wahl; }
        if (s.zustand >= CD_SPIELT) spiel(i); else wahl = i;
    }
    stand();
}
static BYTE wo(DWORD p2)                           /* Taste unter der Maus */
{
    short x = (short)(LOWORD(p2) - 6), y = (short)HIWORD(p2);
    return (BYTE)(x < 0 || y < by || y >= by + bh || x % (bw + 3) >= bw || x / (bw + 3) >= NT ? 0xFF : x / (bw + 3));
}
static void drueck(BYTE n) { HDC d; BYTE a = druck; if (n == a) return; druck = n; if ((d = GetDC(fe)) != 0) { if (a < NT) taste(d, a); if (n < NT) taste(d, n); ReleaseDC(fe, d); } }
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    PAINT ps; BYTE n;
    switch (msg) {
    case M_PAINT: BeginPaint(w, &ps); for (n = 0; n < NT; n++) taste(ps.dc, n); anzeige(ps.dc, TRUE); EndPaint(w, &ps); return 0;
    case M_TIMER: {
        static const char ablauf[] = "p....p..p....v...z...s..a..x"; static const char kz[] = "zpsva"; static WORD nr; WORD i; char c;   /* Test */
        stand(); if (!test || nr >= sizeof ablauf - 1) return 0;
        c = ablauf[nr++]; if (c == 'x') DestroyWindow(w); for (i = 0; i < NT; i++) if (kz[i] == c) tun((BYTE)i);
        return 0; }
    case M_BUTTONDOWN: case M_DBLCLK: if ((p1 & 0xFF) == 1) drueck(wo(p2)); return 0;
    case M_MOUSEMOVE: if (druck < NT && (!(p1 & 1) || wo(p2) != druck)) drueck(0xFF); return 0;
    case M_BUTTONUP: n = druck; drueck(0xFF); if (n < NT && n == wo(p2)) tun(n); return 0;
    case M_CHAR: p1 |= 0x20; if (p1 == 's') tun(STOP); else if (p1 == 'a' || p1 == 'e') tun(AUS); else if (p1 == ' ') tun(PLAY); return 0;
    case M_KEY:
        if (p1 == K_ESC) { DestroyWindow(w); return 0; }
        if (p1 == K_ENTER) { tun(PLAY); return 0; }
        if (p1 == K_LEFT || p1 == K_RIGHT) { tun((BYTE)(p1 == K_LEFT ? ZUR : VOR)); return 0; }
        break;
    case M_DESTROY: PostQuit(0); return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; MSG m; HDC d; RECT r; short W, H, b, h;
    (void)show; hi = inst;
    if (!CdDrives(&lw)) { MsgBox(0, StrGet(inst, 11), StrGet(inst, 1), MB_OK | MB_INFO); return 1; }
    while (cmd && *cmd == ' ') cmd++;
    if (cmd && *cmd == 'A') {
        cmd++; while (*cmd == ' ') cmd++;
        if (*cmd) lw = (WORD)((*cmd | 0x20) - 'a');
        if (!CdEject(lw, TRUE)) MsgBox(0, StrGet(inst, 12), StrGet(inst, 1), MB_OK | MB_WARN);
        DbgPrint("CDSPIEL: ausgeworfen"); return 0;
    }
    if (cmd && *cmd == 'T') test = 1;
    wc.name = "RdCdSpiel"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    RegisterClass(&wc);
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); kh = GetCaps(d, CAPS_TEXTH); hell = GetCaps(d, CAPS_FARBEN) > 4 ? RGB(0, 255, 0) : C_WHITE; ReleaseDC(0, d);
    dh = (short)(H < 300 ? 16 : 30); dw = (short)(H < 300 ? 12 : 15); sd = (short)(H < 300 ? 2 : 3); sx = 14;
    ah = (short)((dh > 2 * kh + 2 ? dh : 2 * kh + 2) + 8); by = (short)(ah + 9); bh = (short)(H < 300 ? 15 : 24); bw = 42;
    b = (short)(5 * bw + 24); h = (short)(by + bh + 6);
    fe = CreateWindow("RdCdSpiel", StrGet(inst, 1), WS_TITLE | WS_CLOSE | WS_MIN | WS_BORDER | WS_TOOL, (short)((W - b) / 2), (short)(H / 4), b, (short)(h + 30), 0, 1, inst);
    if (!fe) return 1;
    GetClientRect(fe, &r); MoveWindow(fe, (short)((W - b) / 2), (short)(H / 4), (short)(2 * b - r.r), (short)(2 * h + 30 - r.b), FALSE); ShowWindow(fe, SW_SHOW);
    stand(); TimerSet(fe, 1, 500);
    while (GetMessage(&m)) DispatchMessage(&m);
    return 0;
}
