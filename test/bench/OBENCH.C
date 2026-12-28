/* OBENCH.C - Tempo der Oberflaeche mit laufendem Schreibtisch (28.12.2026). Startet SHELL.EXE selbst, misst danach Fensterwechsel,
 * Symbole, Muster, Farbwechsel und Protokollzeilen und schreibt das Ergebnis unmittelbar auf COM1 (auch wenn RD2 dort nichts ausgibt).
 * Aufruf: RD2.EXE /NOMAUS OBENCH.EXE, Auswertung test/obench.sh */
#include <conio.h>
#include "RD2.H"

static void ser(LPCSTR s) { for (; *s; s++) { WORD n = 0; while (!(inp(0x3FD) & 0x20) && ++n) ; outp(0x3F8, *s); } }
static void leeren(void) { MSG m; WORD k; for (k = 0; k < 4; k++) { while (PeekMessage(&m, TRUE)) DispatchMessage(&m); TaskYield(); } }
static char erg[600]; static WORD en;
static void txt(LPCSTR s) { while (*s && en < sizeof erg - 1) erg[en++] = *s++; }
static void raus(LPCSTR n, DWORD ms, WORD mal)     /* Hundertstel ms je Vorgang */
{
    char z[12]; WORD k = 0; DWORD v = ms * 100 / mal;
    txt("OBENCH: "); txt(n); txt(" ");
    z[11] = 0; for (k = 11; v || k > 8; v /= 10) { z[--k] = (char)('0' + (WORD)(v % 10)); if (k == 9) z[--k] = ','; }
    txt(z + k); txt(" ms\r\n");
}
static DWORD RDCALLBACK wproc(HWND w, WORD m, WORD p1, DWORD p2) { return m == M_CREATE ? 0 : DefWindowProc(w, m, p1, p2); }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static const char *prg[] = { "HALLO.EXE", "UHR.EXE", "RECHNER.EXE", "NOTIZ.EXE", "OPTIONEN.EXE", "TASKMAN.EXE", "PAPIERK.EXE", "HILFE.EXE", "DPRUEF.EXE", "DKOPIE.EXE", "CDSPIEL.EXE", "SHELL.EXE", "SHELL.EXE", "SHELL.EXE", "SHELL.EXE", "SHELL.EXE" };
    static const COLOR f[3] = { C_BLACK, C_WHITE, RGB(0, 0, 170) };
    WNDCLASS wc; HWND w, w2; WORD i, k, da; DWORD t; HDC d; RECT r; char p[80]; SYSINFO si;
    (void)cmd; (void)show; KernInfo(&si);
    TaskExec("SHELL.EXE", "", SW_SHOW);
    for (t = TickCount(); TickCount() - t < 8000; ) leeren();
    wc.name = "OBENCH"; wc.proc = wproc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = C_WHITE; RegisterClass(&wc);
    w2 = CreateWindow("OBENCH", "Hinten", WS_NORMAL | WS_VISIBLE, 40, 60, 200, 100, 0, 0, inst);
    w = CreateWindow("OBENCH", "Vorn", WS_NORMAL | WS_VISIBLE, 260, 60, 340, 200, 0, 0, inst); leeren();
    for (t = TickCount(), i = 0; i < 20; i++) { SetActive(i & 1 ? w : w2); leeren(); }
    raus("Fenster wechseln", TickCount() - t, 20);
    d = GetDC(w); GetClientRect(w, &r);
    for (da = 0, t = TickCount(), k = 0; k < 6; k++) {   /* erste Runde laedt von der Diskette, die uebrigen sollten aus dem Vorrat kommen */
        if (k == 1) { raus("Symbole, erste Runde (16 Aufrufe)", TickCount() - t, 1); da = 0; t = TickCount(); }
        for (i = 0; i < 16; i++) {
            WORD a = 0, b = 0; while (si.home[a]) { p[a] = si.home[a]; a++; } while ((p[a++] = prg[i][b++]) != 0) ;
            if (IconDrawFile(d, (short)(8 + i % 6 * 48), (short)(8 + i / 6 * 48), p, (WORD)(i < 11 ? 1 : i - 9))) da++;
        }
    }
    raus("Symbole, weitere Runde (16 Aufrufe)", TickCount() - t, 5);
    raus("  gezeichnet je Runde (Anzahl)", da, 5);
    SetBkColor(d, RGB(0, 128, 128)); SetBrush(d, RGB(0, 128, 128), PAT_GRAY50);
    for (t = TickCount(), i = 0; i < 100; i++) FillRect(d, &r);
    raus("Flaeche Schreibtischpinsel", TickCount() - t, 100);
    for (t = TickCount(), i = 0; i < 1000; i++) { SetTextColor(d, f[i % 3]); TextOut(d, 8, 120, "A", 1); }
    raus("Farbwechsel und Zeichen", TickCount() - t, 1000);
    for (t = TickCount(), i = 0; i < 20; i++) DbgPrint("OBENCH: eine Protokollzeile ueblicher Laenge");
    raus("Protokollzeile", TickCount() - t, 20);
    ReleaseDC(w, d); DestroyWindow(w); DestroyWindow(w2);
    ser("\r\n"); ser(erg); ser("OBENCH: LAEUFT NICHT MEHR, fertig\r\n");
    return 0;
}
