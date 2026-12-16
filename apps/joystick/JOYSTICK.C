/* JOYSTICK.C - Joystick anzeigen, kalibrieren, Protokoll schreiben (JOYSTICK.EXE, 16.12.2026; Optionen > Maus > Joystick...).
 * Zeigt Modell, Fadenkreuz, Ruder, Schub, Rundblick und Tasten mit JoyReadEx (sdk/JOY.C).
 * Kalibrieren (nur analog): Mitte, dann alle Ecken; RD2.INI [Joystick] A0=..A3= "klein,mitte,gross", Vier=1.
 * Protokoll: JOYSTICK.TXT im RD2-Ordner mit Erkennung, Paketen und einer Aufnahme des Gameports. Damit laesst sich
 * aus der Ferne sehen, was ein Joystick schickt.
 * Befehlszeile T: Test, schreibt das Protokoll nach 20 Abfragen und endet. T3: Bildtest mit festen Werten (test/joystick.sh).
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <conio.h>
#include <i86.h>
#include "RD2.H"
#pragma intrinsic(inp, outp)

#define ID_FELD  40
#define ID_MODELL 41
#define ID_TEXT  42
#define ID_B     43
#define ID_VIER  44
#define ID_KAL   20
#define ID_PROT  21
#define NAUF     3000                             /* Aufnahme: Abfragen des Ports */
extern BYTE rd2_jpak[200]; extern WORD rd2_jdiag[8]; extern BYTE *rd2_jkenn; extern void rd2_jini(void);   /* sdk/JOY.C */

static HINST hi; static HWND dlg, feld; static char ini[80], home[70]; static BYTE test, nr, kst, neuz = 1;
static JOYEX e, a; static WORD fehler, lo[4], mi[4], ho[4], runde, such; static BYTE kenn[200];
static short W, H, th, qb, qh, rx, rw;        /* Feld: Quadrat, rechte Spalte */

static char *kopie(char *p, LPCSTR s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *zahl(char *p, long n) { char t[12]; short i = 0; if (n < 0) { *p++ = '-'; n = -n; } do t[i++] = (char)('0' + n % 10); while (n /= 10); while (i) *p++ = t[--i]; *p = 0; return p; }
static char *hx(char *p, BYTE v) { *p++ = "0123456789ABCDEF"[v >> 4]; *p++ = "0123456789ABCDEF"[v & 15]; *p = 0; return p; }

/* ---- Anzeige ---------------------------------------------------------------------------------------------------------- */
static void kasten(HDC d, short l, short t, short r, short b, BYTE voll)
{
    RECT k; k.l = l; k.t = t; k.r = r; k.b = b;
    SetBrush(d, voll ? C_BLACK : C_WHITE, PAT_SOLID); FillRect(d, &k); SetPen(d, C_BLACK); Frame(d, &k);
}
static void kreuz(HDC d, const JOYEX *j, COLOR c)
{
    short x = (short)(qb / 2 + (long)j->x * (qb / 2 - 5) / 1000), y = (short)(qh / 2 + (long)j->y * (qh / 2 - 4) / 1000);
    SetPen(d, c); Line(d, (short)(x - 4), y, (short)(x + 4), y); Line(d, x, (short)(y - 3), x, (short)(y + 3));
}
static void balken(HDC d, short y, short v, BYTE da)  /* v 0..1000 */
{
    RECT k; short m = (short)(rx + 1 + (long)v * (rw - 2) / 1000);
    kasten(d, rx, y, (short)(rx + rw), (short)(y + th), 0);
    if (!da) return;
    k.l = (short)(rx + 1); k.t = (short)(y + 1); k.r = m; k.b = (short)(y + th - 1); SetBrush(d, C_BLACK, PAT_GRAY50); if (m > k.l) FillRect(d, &k);
}
#define ZEILE(n) ((short)((n) * (H - th) / 3))
static void hut(HDC d)
{
    static const BYTE o[9] = { 4, 1, 2, 5, 8, 7, 6, 3, 0 }; short i, b = (short)(th + 2), z = (short)(th / 3 + 1), y = (short)(ZEILE(2) - z);
    for (i = 0; i < 9; i++) { short x = (short)(rx + i % 3 * b), t = (short)(y + i / 3 * z); kasten(d, x, t, (short)(x + b - 1), (short)(t + z - 1), (BYTE)((e.achsen & JX_HUT) && o[e.hut <= 8 ? e.hut : 0] == i)); }
}
static void tasten(HDC d)
{
    short i, n = e.art > JA_ANALOG ? 9 : (e.achsen & (JX_RUDER | JX_SCHUB)) ? 4 : 2, b = (short)(rw / 9); char t[2]; t[1] = 0;
    for (i = 0; i < n; i++) {
        BYTE an = (BYTE)((e.tasten >> i) & 1); short x = (short)(rx + i * b);
        kasten(d, x, ZEILE(3), (short)(x + b - 1), H, an); t[0] = (char)('1' + i);
        SetTextColor(d, an ? C_WHITE : C_BLACK); SetBkColor(d, an ? C_BLACK : C_WHITE); TextOut(d, (short)(x + (b - TextWidth(d, t, 1)) / 2), (short)(ZEILE(3) + 1), t, 1);
    }
}
static void malen(HDC d)
{
    short i, l = (short)(qb + th);
    { RECT r; r.l = r.t = 0; r.r = W; r.b = H; SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r); }
    kasten(d, 0, 0, qb, qh, 0);
    SetTextColor(d, C_BLACK); SetBkColor(d, C_WHITE);
    for (i = 0; i < 4; i++) TextOut(d, l, (short)(ZEILE(i) + (i == 3)), StrGet(hi, (WORD)(20 + i)), -1);
    if (fehler) return;
    kreuz(d, &e, C_BLACK); balken(d, ZEILE(0), (short)((e.ruder + 1000) / 2), (BYTE)(e.achsen & JX_RUDER)); balken(d, ZEILE(1), e.schub, (BYTE)(e.achsen & JX_SCHUB)); hut(d); tasten(d);
}
static DWORD RDCALLBACK fproc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    PAINT ps; HDC d;
    if (msg == M_PAINT) { d = BeginPaint(w, &ps); malen(d); EndPaint(w, &ps); return 0; }
    return DefWindowProc(w, msg, p1, p2);
}
static void feld_an(void)                         /* Zeichenflaeche an die Stelle des Platzhalters */
{
    RECT r; POINT p; HDC d; HWND h = DlgItem(dlg, ID_FELD); short i, m = 0;
    GetWindowRect(h, &r); p.x = r.l; p.y = r.t; ScreenToClient(dlg, &p);
    W = (short)(r.r - r.l); H = (short)(r.b - r.t);
    d = GetDC(dlg); th = (short)(GetCaps(d, CAPS_TEXTH) + 2);
    for (i = 0; i < 4; i++) { short b = TextWidth(d, StrGet(hi, (WORD)(20 + i)), -1); if (b > m) m = b; }
    ReleaseDC(dlg, d);
    qh = H; qb = (short)(W * 2 / 5); rx = (short)(qb + th + m + 8); rw = (short)(W - rx);
    DestroyWindow(h);
    feld = CreateWindow("RdJoyFeld", "", WS_CHILD | WS_VISIBLE, p.x, p.y, W, H, dlg, ID_FELD, hi);
}
static void text(WORD n) { DlgSetText(dlg, ID_TEXT, StrGet(hi, n)); }
static void lesen(void)
{
    HDC d; WORD f, k; char z[64];
    a = e;
    if (test == 3) {                              /* Bildtest: feste Werte, nach 20 Abfragen andere (nur Geaendertes wird gezeichnet) */
        BYTE z2 = (BYTE)(++runde > 20);
        f = 0; e.art = JA_3DPRO; e.achsen = 31; e.x = z2 ? 400 : -700; e.y = z2 ? -500 : 900; e.ruder = z2 ? -300 : 800; e.schub = z2 ? 700 : 100; e.hut = z2 ? 2 : 6; e.tasten = z2 ? 0x105 : 0x0F0;
        if (runde == 21) DbgPrint("JOYSTICK: Werte 2");
    } else {
        if (fehler && !(++such & 15) && !JoyCalibrate(0)) rd2_jini();   /* etwa jede Sekunde neu suchen; gespeicherte Kalibrierung behalten */
        f = JoyReadEx(nr, &e);
    }
    if (f != fehler || (!f && (e.art != a.art || e.achsen != a.achsen)) || neuz) {
        fehler = f; neuz = 0;
        DlgSetText(dlg, ID_MODELL, StrGet(hi, (WORD)(f ? 2 : 2 + e.art)));
        if (!kst) text((WORD)(f ? 10 : e.art == JA_ANALOG ? 11 : 12));
        EnableWindow(DlgItem(dlg, ID_KAL), (BOOL)(!f && e.art == JA_ANALOG));
        EnableWindow(DlgItem(dlg, ID_VIER), (BOOL)(f || e.art == JA_ANALOG));
        InvalidateRect(feld, 0, FALSE);
        kopie(zahl(kopie(z, "JOYSTICK: Art "), f ? 0 : e.art), ""); DbgPrint(z);
        return;
    }
    if (f) return;
    if (kst == 2) for (k = 0; k < 4; k++) if (e.roh[k]) { if (e.roh[k] < lo[k]) lo[k] = e.roh[k]; if (e.roh[k] > ho[k]) ho[k] = e.roh[k]; }
    d = GetDC(feld);                              /* nur Geaendertes neu, kein Loeschen der Flaeche */
    if (e.x != a.x || e.y != a.y) { kreuz(d, &a, C_WHITE); kreuz(d, &e, C_BLACK); }
    if (e.ruder != a.ruder) balken(d, ZEILE(0), (short)((e.ruder + 1000) / 2), 1);
    if (e.schub != a.schub) balken(d, ZEILE(1), e.schub, 1);
    if (e.hut != a.hut) hut(d);
    if (e.tasten != a.tasten) tasten(d);
    ReleaseDC(feld, d);
}

/* ---- Kalibrieren ------------------------------------------------------------------------------------------------------ */
static void weiter(void)
{
    WORD k, f = 0; char z[24], n[3], *p;
    if (!kst) { kst = 1; text(13); DlgSetText(dlg, ID_KAL, StrGet(hi, 16)); return; }
    if (fehler || e.art != JA_ANALOG) goto ende;
    if (kst == 1) { for (k = 0; k < 4; k++) lo[k] = ho[k] = mi[k] = e.roh[k]; kst = 2; text(14); return; }
    for (k = 0; k < 2; k++) if (lo[k] >= mi[k] - mi[k] / 4 || ho[k] <= mi[k] + mi[k] / 4) { text(15); return; }   /* zu wenig bewegt */
    for (k = 0; k < 4; k++) if (mi[k]) {
        if (k > 1) { if (lo[k] >= mi[k]) lo[k] = (WORD)(mi[k] - 1); if (ho[k] <= mi[k]) ho[k] = (WORD)(mi[k] + 1); }
        p = zahl(z, lo[k]); *p++ = ','; p = zahl(p, mi[k]); *p++ = ','; zahl(p, ho[k]);
        n[0] = 'A'; n[1] = (char)('0' + k + (nr ? 2 : 0)); n[2] = 0;
        f |= ProfileSetStr(ini, "Joystick", n, z);
    }
    rd2_jini();
    kst = 0; text((WORD)(f ? 18 : 17)); DlgSetText(dlg, ID_KAL, StrGet(hi, 19)); return;
ende:
    kst = 0; neuz = 1; DlgSetText(dlg, ID_KAL, StrGet(hi, 19));
}

/* ---- Protokoll -------------------------------------------------------------------------------------------------------- */
static short pf; static BYTE pe; static char pz[120], *pp;
static void zl(void) { WORD n; pp = kopie(pp, "\r\n"); n = (WORD)(pp - pz); if (FileWrite(pf, pz, n) != n) pe = 1; pp = pz; *pp = 0; }
static void pt(LPCSTR t, long v) { pp = zahl(kopie(pp, t), v); }
static void pak(LPCSTR t, const BYTE *b, WORD n)  /* ein Zeichen je Takt */
{
    WORD i; pp = kopie(pp, t);
    for (i = 0; i < n && i < 200; i++) { if (pp - pz > 90) zl(); *pp++ = (char)('0' + (b[i] & 7)); }
    *pp = 0; zl();
}
static WORD pit(void) { WORD l; outp(0x43, 0); l = inp(0x40); return l | ((WORD)inp(0x40) << 8); }
static void aufnahme(WORD zweiter)                /* Port nach einem Start mitschreiben, zweiter: nach so vielen Abfragen noch ein Start */
{
    HMEM h = MemAlloc(NAUF, MEM_MOVABLE); BYTE FAR *b; WORD i, k, t;
    if (!h || !(b = (BYTE FAR *)MemLock(h))) { if (h) MemFree(h); pe = 1; return; }
    _disable();
    t = pit(); for (i = 0; i < 200; i++) b[i] = (BYTE)inp(0x201); t = (WORD)((t - pit()) & 0x1FFF);
    outp(0x201, 0xFF);
    for (i = 0; i < NAUF; i++) { b[i] = (BYTE)inp(0x201); if (i == zweiter) outp(0x201, 0xFF); }
    _enable();
    pt("Aufnahme, 200 Abfragen dauern PIT-Schritte ", t); pt(", zweiter Start nach ", zweiter); pp = kopie(pp, " (Wert*Anzahl):"); zl();
    for (i = 0; i < NAUF; i += k) {
        for (k = 1; i + k < NAUF && b[i + k] == b[i]; k++) ;
        if (pp - pz > 90) zl();
        pp = hx(pp, b[i]); if (k > 1) { *pp++ = '*'; pp = zahl(pp, k); } *pp++ = ' '; *pp = 0;
    }
    zl(); MemUnlock(h); MemFree(h);
}
static void warte(void) { DWORD t = TickCount(); while (TickCount() - t < 55) TaskYield(); }
static void protokoll(void)
{
    char n[84]; WORD i; SYSINFO si; JOYEX j; WORD r;
    kopie(kopie(n, home), "JOYSTICK.TXT"); pp = pz; pe = 0;
    if ((pf = FileCreate(n, 0)) < 0) { text(18); return; }
    CursorBusy(TRUE); KernInfo(&si);
    pp = kopie(pp, "RetroDesk 2 Joystick-Protokoll"); zl();
    pt("CPU ", si.cpu); pt(", Takt (0,1 MHz) ", si.mhz10); pt(", DOS ", si.dos >> 8); pt(".", si.dos & 255); zl();
    for (i = 0; i < sizeof kenn; i++) kenn[i] = 0;
    JoyCalibrate(0); r = JoyReadEx(0, &j);        /* neu erkennen */
    pt("JoyReadEx ", r); pt(", Art ", r ? 0 : j.art); pt(", Achsen ", r ? 0 : j.achsen); zl();
    pt("Takte je Paket ", rd2_jdiag[0]); pt(", Bits je Takt ", rd2_jdiag[1]); pt(", Kennung ", rd2_jdiag[2]); pt(", 200 Abfragen ", rd2_jdiag[3]); pt(", umgeschaltet ", rd2_jdiag[6]); zl();
    pak("Kennung ", kenn, rd2_jdiag[2]);
    for (i = 0; i < 10; i++) {
        warte(); r = JoyReadEx(0, &j);
        if (r) { pt("Fehler ", r); zl(); continue; }
        if (j.art != JA_ANALOG) pak("Paket ", rd2_jpak, rd2_jdiag[0]);
        pt("x ", j.x); pt(" y ", j.y); pt(" ruder ", j.ruder); pt(" schub ", j.schub); pt(" rundblick ", j.hut); pt(" tasten ", j.tasten);
        pt(" roh ", j.roh[0]); pt(" ", j.roh[1]); pt(" ", j.roh[2]); pt(" ", j.roh[3]); zl();
    }
    pt("Pakete gut ", rd2_jdiag[4]); pt(", schlecht ", rd2_jdiag[5]); pt(", neu gesucht ", rd2_jdiag[7]); zl();
    warte(); aufnahme(0xFFFF); warte(); aufnahme(600);
    pp = kopie(pp, "Ende"); zl();
    if (FileClose(pf)) pe = 1;
    CursorBusy(FALSE); neuz = 1; lesen(); text((WORD)(pe ? 18 : 9));
    DbgPrint(pe ? "JOYSTICK: Protokoll Fehler" : "JOYSTICK: Protokoll ok");
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    (void)p2;
    if (msg == M_INITDIALOG) {
        dlg = d; feld_an(); DlgCheck(d, ID_VIER, (WORD)(ProfileGetInt(ini, "Joystick", "Vier", 0) == 1));
        TimerSet(d, 1, 55); return FALSE;
    }
    if (msg == M_TIMER) { lesen(); if (test == 1 && ++runde == 20) { protokoll(); DialogEnd(d, ID_CANCEL); } return TRUE; }
    if (msg != M_COMMAND) return FALSE;
    if (p1 == ID_KAL) { weiter(); return TRUE; }
    if (p1 == ID_PROT) { kst = 0; DlgSetText(d, ID_KAL, StrGet(hi, 19)); protokoll(); return TRUE; }
    if (p1 == ID_B) { nr = (BYTE)DlgChecked(d, ID_B); if (kst) weiter(); kst = 0; neuz = 1; DlgSetText(d, ID_KAL, StrGet(hi, 19)); return TRUE; }
    if (p1 == ID_VIER) { if (ProfileSetStr(ini, "Joystick", "Vier", DlgChecked(d, ID_VIER) ? "1" : "0")) text(18); rd2_jini(); neuz = 1; return TRUE; }
    return FALSE;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; SYSINFO si; char *p;
    (void)show; hi = inst;
    if (cmd && *cmd == 'T') test = (BYTE)(cmd[1] == '3' ? 3 : 1);
    KernInfo(&si); p = kopie(home, si.home); if (p > home && p[-1] != '\\') kopie(p, "\\");
    kopie(kopie(ini, home), "RD2.INI"); rd2_jkenn = kenn;
    wc.name = "RdJoyFeld"; wc.proc = fproc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = C_WHITE;
    RegisterClass(&wc);
    DialogRun(inst, 10, 0, dproc, 0);
    return 0;
}
