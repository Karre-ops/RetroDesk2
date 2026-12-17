/* FENBENCH.C - Tempo der Oberflaeche (17.12.2026): Dialog oeffnen, Karte wechseln, Liste, Eingabe, Knopf, Fenster verschieben.
 * Jeder Vorgang n-mal samt Zeichnen (alle Nachrichten abgearbeitet), Ausgabe ms je Vorgang auf COM1: "FENBENCH: ...". test/fenbench.sh */
#include "RD2.H"

static HINST hi; static HWND lst, ed, kn; static DWORD t0; static BYTE nr;
static void leeren(void) { MSG m; while (PeekMessage(&m, TRUE)) DispatchMessage(&m); }
static void raus(LPCSTR n, DWORD ms, WORD mal)
{
    char t[60]; WORD i = 0, k = 0; char z[10]; DWORD v = ms * 10 / mal;
    while (n[i]) { t[i] = n[i]; i++; } t[i++] = ' ';
    do z[k++] = (char)('0' + (WORD)(v % 10)); while ((v /= 10) != 0 || k < 2);
    while (k) { if (k == 1) t[i++] = ','; t[i++] = z[--k]; }
    t[i++] = ' '; t[i++] = 'm'; t[i++] = 's'; t[i] = 0; DbgPrint(t);
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)   /* sofort fertig zeichnen und schliessen */
{
    WORD i; (void)p1; (void)p2;
    if (msg != M_INITDIALOG) return FALSE;
    for (i = 0; i < 6; i++) if (DlgItem(d, 101)) SendMessage(DlgItem(d, 101), L_ADD, 0, (DWORD)(LPCSTR)"CGA 640x200, S/W");
    if (DlgItem(d, 102)) DlgCheck(d, 102, 1);
    leeren();
    if (nr == 2 && DlgItem(d, 90)) {              /* Register: Karte im selben Dialog wechseln */
        DWORD t = TickCount(); WORD k;
        for (k = 0; k < 6; k++) { SendMessage(d, 0x034C, (WORD)(22 - (k & 1)), 0); leeren(); }
        raus("FENBENCH: Karte wechseln", TickCount() - t, 6);
    }
    DialogEnd(d, ID_OK); return TRUE;
}
static DWORD RDCALLBACK wproc(HWND w, WORD m, WORD p1, DWORD p2)
{
    if (m == M_CREATE) return 0;
    return DefWindowProc(w, m, p1, p2);
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; HWND w, w2; WORD i; char z[] = "Eintrag 00";
    (void)cmd; (void)show; hi = inst;
    wc.name = "FENBENCH"; wc.proc = wproc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = C_WHITE; RegisterClass(&wc);
    w2 = CreateWindow("FENBENCH", "Hinten", WS_NORMAL | WS_VISIBLE, 40, 20, 420, 150, 0, 0, inst);
    w = CreateWindow("FENBENCH", "Fenster", WS_NORMAL | WS_VISIBLE, 80, 30, 400, 140, 0, 0, inst);
    lst = CreateWindow(CL_LIST, "", WS_CHILD | WS_VISIBLE | WS_VSCROLL, 8, 6, 180, 82, w, 1, inst);
    ed = CreateWindow(CL_EDIT, "", WS_CHILD | WS_VISIBLE, 200, 6, 180, 14, w, 2, inst);
    kn = CreateWindow(CL_BUTTON, "Knopf", WS_CHILD | WS_VISIBLE, 200, 26, 80, 14, w, 3, inst);
    CreateWindow(CL_CHECK, "Kaestchen", WS_CHILD | WS_VISIBLE, 200, 46, 120, 12, w, 4, inst);
    CreateWindow(CL_RADIO, "Optionsfeld", WS_CHILD | WS_VISIBLE, 200, 62, 120, 12, w, 5, inst);
    for (i = 0; i < 30; i++) { z[8] = (char)('0' + i / 10); z[9] = (char)('0' + i % 10); SendMessage(lst, L_ADD, 0, (DWORD)(LPSTR)z); }
    SendMessage(lst, L_SETSEL, 0, 0); SetFocus(lst); leeren(); DialogRun(inst, 11, w, dproc, 0); leeren();   /* Module sind danach geladen */
    DbgPrint("FENBENCH: Anfang");
    for (nr = 1, t0 = TickCount(), i = 0; i < 4; i++) { DialogRun(inst, 11, 0, dproc, 0); leeren(); }
    raus("FENBENCH: Dialog auf und zu", TickCount() - t0, 4);
    nr = 2;
    if (DialogRun(inst, 20, 0, dproc, 0) < 0) {   /* ohne Register: Dialoge nacheinander wie in OPTIONEN bisher */
        t0 = TickCount(); for (i = 0; i < 4; i++) DialogRun(inst, (WORD)(11 + (i & 1)), 0, dproc, 0);
        leeren(); raus("FENBENCH: Karte wechseln", TickCount() - t0, 4);
    }
    SetActive(w); SetFocus(lst); leeren();
    t0 = TickCount(); for (i = 0; i < 6; i++) { SendMessage(lst, M_KEY, K_DOWN, 0); leeren(); }
    raus("FENBENCH: Liste Pfeil", TickCount() - t0, 6);
    SendMessage(lst, L_SETSEL, 12, 0); leeren();
    t0 = TickCount(); for (i = 0; i < 10; i++) { SendMessage(lst, M_KEY, K_DOWN, 0); leeren(); }
    raus("FENBENCH: Liste rollen", TickCount() - t0, 10);
    t0 = TickCount(); for (i = 0; i < 10; i++) { SetFocus(i & 1 ? lst : kn); leeren(); }
    raus("FENBENCH: Fokus wechseln", TickCount() - t0, 10);
    SetFocus(ed); leeren();
    t0 = TickCount(); for (i = 0; i < 16; i++) { SendMessage(ed, M_CHAR, (WORD)('a' + i), 0); leeren(); }
    raus("FENBENCH: Zeichen tippen", TickCount() - t0, 16);
    t0 = TickCount(); for (i = 0; i < 10; i++) { SendMessage(kn, M_BUTTONDOWN, 1, MAKELONG(5, 5)); leeren(); SendMessage(kn, M_BUTTONUP, 1, MAKELONG(5, 5)); leeren(); }
    raus("FENBENCH: Knopf druecken", TickCount() - t0, 10);
    t0 = TickCount(); for (i = 0; i < 6; i++) { MoveWindow(w, (short)(i & 1 ? 80 : 120), (short)(i & 1 ? 30 : 40), 400, 140, TRUE); leeren(); }
    raus("FENBENCH: Fenster verschieben", TickCount() - t0, 6);
    t0 = TickCount(); for (i = 0; i < 6; i++) { SetActive(i & 1 ? w : w2); leeren(); }
    raus("FENBENCH: Fenster nach vorn", TickCount() - t0, 6);
    DestroyWindow(w); DestroyWindow(w2); DbgPrint("FENBENCH: fertig");
    return 0;
}
