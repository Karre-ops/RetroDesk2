/* ZENTRALE.C - Optionen: ein Fenster fuer alle Einstellungen und Verwaltungen (ZENTRALE.EXE, 22.12.2026, Karsten).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Links die sieben Bereiche, rechts die Eintraege des Bereichs mit Erklaerung. Jeder Eintrag startet ein vorhandenes
 * Programm; das Fenster bleibt offen. Was auf diesem Rechner nicht da ist, steht nicht in der Liste.
 * Aufruf: Symbol "Optionen" auf dem Schreibtisch, RD-Menue "Optionen..." (SHELL; fehlt ZENTRALE.EXE: OPTIONEN.EXE).
 * Befehlszeile (test/zentrale.sh): "T" = alle Bereiche und Eintraege auf COM1 melden, Ende. */
#include "RD2.H"
#define ID_BER  40
#define ID_LISTE 41
#define ID_TEXT 42
#define ID_SYM  43
#define ID_NAME 44
#define NB 7
#define NE 5
/* Texte: Bereich n -> 10 + n; Eintrag (n, k) -> 30 + 10 n + 2 k Name, + 1 Erklaerung */
typedef struct { const char *exe, *arg; BYTE art; } EINTR;   /* art 0 immer, 1 nur mit RDUSB.SYS, 2 nur von Diskette */
static const EINTR tab[NB][NE] = {
    { { "OPTIONEN.EXE", "1", 0 }, { "HWVERW.EXE", "", 0 }, { "OPTIONEN.EXE", "5", 0 } },
    { { "OPTIONEN.EXE", "2", 0 }, { "LAUT.EXE", "200", 0 } },
    { { "OPTIONEN.EXE", "3", 0 }, { "OPTIONEN.EXE", "4", 0 }, { "JOYSTICK.EXE", "", 0 } },
    { { "HWVERW.EXE", "", 0 }, { "OPTIONEN.EXE", "7", 0 }, { "RDUSB.EXE", "", 1 } },
    { { "RDNET.EXE", "", 0 } },
    { { "RD2AVERW.EXE", "", 0 }, { "RDSETUP.EXE", "", 0 } },
    { { "OPTIONEN.EXE", "6", 0 }, { "TASKMAN.EXE", "", 0 }, { "INSTALL.EXE", "", 2 } },
};
static HINST hi; static char home[70], p[84], z[100]; static BYTE ber, usb, da[NE], nd;   /* da: Zeile -> Eintrag */
WORD u2f(void);                                   /* RDUSB.SYS geladen? AL = FFh */
#pragma aux u2f = "push bp" "push si" "push di" "push es" "mov ax,0D500h" "xor bx,bx" "xor cx,cx" "xor dx,dx" "int 2Fh" "pop es" "pop di" "pop si" "pop bp" value [ax] modify [bx cx dx];

static char *kopie(char *q, LPCSTR s) { while (*s) *q++ = *s++; *q = 0; return q; }
static BYTE moeglich(const EINTR *e)
{
    FINDDATA f;
    if (!e->exe || (e->art == 1 && !usb) || (e->art == 2 && (home[0] | 32) >= 'c')) return 0;
    kopie(kopie(p, home), e->exe);
    return (BYTE)!FileFindFirst(p, 0, &f);
}
static void fuellen(HWND d)                       /* Eintraege des Bereichs */
{
    HWND l = DlgItem(d, ID_LISTE); WORD k;
    SendMessage(l, L_CLEAR, 0, 0); nd = 0;
    for (k = 0; k < NE; k++) if (moeglich(&tab[ber][k])) { SendMessage(l, L_ADD, 0, (DWORD)StrGet(hi, (WORD)(30 + 10 * ber + 2 * k))); da[nd++] = (BYTE)k; }
    if (nd) SendMessage(l, L_SETSEL, 0, 0);
    DlgSetText(d, ID_TEXT, nd ? StrGet(hi, (WORD)(31 + 10 * ber + 2 * da[0])) : StrGet(hi, 2));
    DlgSetText(d, ID_NAME, StrGet(hi, (WORD)(10 + ber)));
    InvalidateRect(DlgItem(d, ID_SYM + 100), 0, FALSE);
}
static DWORD RDCALLBACK sproc(HWND w, WORD msg, WORD p1, DWORD p2)   /* Symbol des Bereichs */
{
    PAINT ps; HDC d; RECT r;
    if (msg != M_PAINT) return DefWindowProc(w, msg, p1, p2);
    d = BeginPaint(w, &ps); GetClientRect(w, &r); SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r);
    IconDraw(d, 0, 0, hi, (WORD)(2 + ber)); EndPaint(w, &ps); return 0;
}
static void starte(HWND d)
{
    const EINTR *e; WORD i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0);
    if (i >= nd) return;
    e = &tab[ber][da[i]]; if (!moeglich(e)) return;   /* p = Pfad */
    if (!TaskExec(p, e->arg, SW_SHOW)) MsgBox(d, StrGet(hi, 3), StrGet(hi, 1), MB_OK | MB_WARN);
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    WORD i;
    if (msg == M_INITDIALOG) {
        HWND h = DlgItem(d, ID_SYM); RECT r; POINT o; HDC c = GetDC(d); short hoch = (short)(GetCaps(c, CAPS_H) > 200 ? 32 : 16); ReleaseDC(d, c);
        for (i = 0; i < NB; i++) SendMessage(DlgItem(d, ID_BER), L_ADD, 0, (DWORD)StrGet(hi, (WORD)(10 + i)));
        SendMessage(DlgItem(d, ID_BER), L_SETSEL, ber, 0);
        GetWindowRect(h, &r); o.x = r.l; o.y = r.t; ScreenToClient(d, &o);
        CreateWindow("RdZentSym", "", WS_CHILD | WS_VISIBLE, o.x, o.y, 32, hoch, d, ID_SYM + 100, hi);
        fuellen(d); DbgPrint("ZENTRALE: bereit"); return FALSE;
    }
    if (msg != M_COMMAND) return FALSE;
    if (p1 == ID_BER) {
        i = (WORD)SendMessage(DlgItem(d, ID_BER), L_GETSEL, 0, 0);
        if (i < NB && i != ber) { ber = (BYTE)i; fuellen(d); }
        if (HIWORD(p2) == N_ENTER || HIWORD(p2) == N_DBLCLK) SetFocus(DlgItem(d, ID_LISTE));
        return TRUE;
    }
    if (p1 == ID_LISTE) {
        i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0);
        if (HIWORD(p2) == N_DBLCLK || HIWORD(p2) == N_ENTER) starte(d);
        else if (i < nd) DlgSetText(d, ID_TEXT, StrGet(hi, (WORD)(31 + 10 * ber + 2 * da[i])));
        return TRUE;
    }
    if (p1 == ID_OK) { starte(d); return TRUE; }
    return FALSE;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    SYSINFO si; char *q; WNDCLASS wc; WORD b, k;
    (void)show; hi = inst; KernInfo(&si); q = kopie(home, si.home); if (q > home && q[-1] != '\\') kopie(q, "\\");
    usb = (BYTE)((u2f() & 0xFF) == 0xFF);
    if (cmd && *cmd == 'T') {
        for (b = 0; b < NB; b++) for (k = 0; k < NE; k++) if (moeglich(&tab[b][k])) { q = kopie(kopie(kopie(z, "ZENTRALE: "), StrGet(hi, (WORD)(10 + b))), " > "); q = kopie(kopie(q, StrGet(hi, (WORD)(30 + 10 * b + 2 * k))), " = "); kopie(kopie(kopie(q, tab[b][k].exe), " "), tab[b][k].arg); DbgPrint(z); }
        return 0;
    }
    wc.name = "RdZentSym"; wc.proc = sproc; wc.stil = 0; wc.daten = 0; wc.inst = hi; wc.symbol = 0; wc.hinter = RD_NOBG;
    RegisterClass(&wc);
    DialogRun(hi, 10, 0, dproc, 0);
    return 0;
}
