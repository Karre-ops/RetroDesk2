/* FEHLTEST.C - Test zu test/datenfehler.sh: Dateiauftraege mit Lesefehler, gleiche Datei unter zwei Buchstaben, sicheres Speichern,
 * Geraetenamen im Archiv, Reste beendeter Programme, grosse Flaechen und weite Linien. Meldungen "FT ..." auf COM1. */
#include "RD2.H"
static char z[200]; static WORD pos; static HWND w; static HMEM hm[90];
static void an(LPCSTR s) { while (*s && pos < sizeof z - 1) z[pos++] = *s++; z[pos] = 0; }
static void zahl(DWORD v) { char b[12]; WORD i = 11; b[11] = 0; do b[--i] = (char)('0' + (WORD)(v % 10)); while (v /= 10); an(" "); an(b + i); }
static void sag(LPCSTR s, DWORD a, DWORD b) { pos = 0; an("FT "); an(s); zahl(a); zahl(b); DbgPrint(z); }
static void warte(DWORD ms) { DWORD t = TickCount(); while (TickCount() - t < ms) TaskYield(); }
static void malen(DWORD ms) { DWORD t = TickCount(); MSG m; while (TickCount() - t < ms) { while (PeekMessage(&m, 1)) DispatchMessage(&m); TaskYield(); } }
static DWORD gr(LPCSTR n)                         /* Groesse, 999999 = fehlt */
{
    short f = FileOpen(n, FO_READ); DWORD g;
    if (f < 0) return 999999UL;
    g = FileSeek(f, 0, FS_END); FileClose(f); return g;
}
static void job(LPCSTR t, WORD art, WORD fl, LPCSTR o, LPCSTR n, LPCSTR ziel)
{
    static FILEJOB a; WORD i, r;
    a.groesse = sizeof a; a.art = art; a.flags = fl; a.ordner = o; a.namen = n; a.attr = 0; a.fertig = 0;
    for (i = 0; (a.ziel[i] = ziel[i]) != 0; i++) ;
    SetLastError(0); r = FileJob(0, &a) != 0; sag(t, r && !(a.flags & FJF_REST), LastError());
}
static DWORD RDCALLBACK wp(HWND h, WORD m, WORD a, DWORD b) { return DefWindowProc(h, m, a, b); }
static void fenster(HINST i)
{
    static WNDCLASS c; c.proc = wp; c.inst = i; c.name = "FEHLT"; c.hinter = C_WHITE; RegisterClass(&c);
    w = CreateWindow("FEHLT", "Test", WS_POPUP | WS_VISIBLE, 0, 0, 1024, 768, 0, 0, i); UpdateWindow(w);
}
static void selbst(LPCSTR a) { TaskExec("A:\\RD2\\FEHLTEST.EXE", a, SW_SHOW); warte(2500); }
static void bilder(WORD von, WORD bis)            /* viele Symbole in die Ablage von RDKX */
{
    static char *p[] = { "NOTIZ", "UHR", "RECHNER", "TASKMAN", "RDEDIT", "HILFE", "OPTIONEN", "LAUT", "RDZIP", "PAPIERK", "JOYSTICK", "DKOPIE", "RDSHELL", "HWVERW", "RDSETUP", "RDDATEI" };
    char n[40]; WORD k = 0; HDC d = GetDC(w);
    for (; von < bis; von++) { pos = 0; an("A:\\RD2\\"); an(p[von]); an(".EXE"); for (k = 0; (n[k] = z[k]) != 0; k++) ; IconDrawFile(d, (short)(20 + 40 * (von & 7)), 40, n, 1); }
    ReleaseDC(w, d);
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WORD i, k, n; HDC d; short x, y, f; HFONT s[8];
    (void)show; while (*cmd == ' ') cmd++;
    switch (*cmd) {
    case 'K': job("kopieren", FJ_COPY, FJF_ALLE | FJF_STILL, "A:\\PAKET\\", "DATEN.DAT\0", "C:\\"); sag("Ziel", gr("C:\\DATEN.DAT"), 0); break;
    case 'L': job("verschieben", FJ_MOVE, FJF_ALLE | FJF_STILL, "A:\\PAKET\\", "DATEN.DAT\0", "C:\\ZIEL"); sag("Quelle, Ziel", gr("A:\\PAKET\\DATEN.DAT"), gr("C:\\ZIEL\\DATEN.DAT")); break;
    case 'Z': job("packen", FJ_ZIP, FJF_ALLE | FJF_STILL, "A:\\PAKET\\", "DATEN.DAT\0", "C:\\P.ZIP"); break;
    case 'V': job("auf sich selbst", FJ_MOVE, FJF_ALLE | FJF_STILL, "A:\\", "ALT.TXT\0", "B:\\"); sag("Original", gr("A:\\ALT.TXT"), 0); break;
    case 'E':
        k = FileSaveSafe("C:\\TEST.$$$", "wichtig", 7); sag("SaveSafe TEST.$$$", k, gr("C:\\TEST.$$$"));
        f = FileCreate("C:\\BRIEF.$$$", 0); FileWrite(f, "fremd", 5); FileClose(f);
        k = FileSaveSafe("C:\\BRIEF.TXT", "neu", 3); sag("SaveSafe BRIEF.TXT", k, gr("C:\\BRIEF.TXT")); sag("fremde Datei", gr("C:\\BRIEF.$$$"), 0);
        f = FileOpen("C:\\BRIEF.TXT", FO_READ); SetLastError(9); FileRead(f, z, 10); k = FileRead(f, z, 10); sag("Dateiende, LastError", k, LastError()); FileClose(f); break;
    case 'G': job("entpacken", FJ_UNZIP, FJF_ALLE | FJF_STILL, "A:\\", "GERAET.ZIP\0", "C:\\AUS"); break;
    case 'I':                                     /* Symbole laden, Programm endet: danach eigene Bloecke anlegen, wieder Symbole laden */
        fenster(inst);
        if (cmd[1] == 'K') { bilder(0, 8); return 0; }
        selbst("IK"); warte(6000);
        for (i = 0; i < 90; i++) if ((hm[i] = MemAlloc(64, MEM_MOVABLE)) != 0) { *(WORD FAR *)MemLock(hm[i]) = i; MemUnlock(hm[i]); }
        for (k = i = 0; i < 90; i++) if (hm[i] && MemSize(hm[i])) k++;
        bilder(8, 16);
        for (n = i = 0; i < 90; i++) if (hm[i] && MemSize(hm[i])) n++;
        sag("Bloecke vorher, nachher", k, n); break;
    case 'N':                                     /* Schriften: Kind laedt acht und endet, ohne sie freizugeben */
        for (n = i = 0; i < 8; i++) if ((s[i] = FontLoad("SYS", cmd[1] == 'K' ? 8 : 14, i)) != 0) n++;
        if (cmd[1] == 'K') return 0;
        if (cmd[1] == '2') { sag("Schriften", n, 0); break; }
        for (i = 0; i < 8; i++) FontFree(s[i]);
        selbst("NK"); selbst("N2"); break;
    case 'F':                                     /* Fuellen, Linien, Vieleck */
        fenster(inst); warte(500); d = GetDC(w); SetBrush(d, C_WHITE, PAT_SOLID);
        { RECT r; GetClientRect(w, &r); FillRect(d, &r); SetBrush(d, C_BLACK, PAT_SOLID); FloodFill(d, 500, 300);
          for (n = k = 0, y = 36; y < r.b; y += 16) for (x = 4; x < r.r; x += 16) { n++; if (GetPixel(d, x, y) != C_BLACK) k++; }
          sag("Fuellen: Punkte, leer", n, k);
          SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r); SetPen(d, C_BLACK);
          Line(d, -30000, -30000, 30000, 30000); for (n = 0, x = 40; x < 460; x += 10) if (GetPixel(d, x, x) == C_BLACK || GetPixel(d, x, (short)(x + 1)) == C_BLACK || GetPixel(d, x, (short)(x - 1)) == C_BLACK) n++;
          sag("Linie: Punkte", n, 0);
          { POINT p[4]; p[0].x = -100; p[0].y = -32000; p[1].x = 200; p[1].y = -32000; p[2].x = 200; p[2].y = 32767; p[3].x = -100; p[3].y = 32767;
            FillRect(d, &r); SetBrush(d, C_BLACK, PAT_SOLID); Polygon(d, p, 4, 1); sag("Vieleck innen, aussen", GetPixel(d, 100, 100) == C_BLACK, GetPixel(d, 300, 100) == C_BLACK); }
          ReleaseDC(w, d); } break;
    case 'P':                                     /* Muell bei voller Platte: still ein Fehler, sonst Rueckfrage */
        job("muell still", FJ_TRASH, FJF_STILL, "C:\\", "WEG.TXT\0", ""); sag("Datei", gr("C:\\WEG.TXT"), 0);
        fenster(inst); job("muell", FJ_TRASH, 0, "C:\\", "WEG.TXT\0", ""); sag("Datei", gr("C:\\WEG.TXT"), 0); break;
    case 'B':                                     /* zwei Programme zeigen zugleich eine Meldung */
        if (cmd[1] == 'K') { MsgBox(0, "Kindtext, der stehen bleiben soll", "Kind", MB_OK); return 0; }
        selbst("BK"); sag("Kind", 0, 0); warte(2500); MsgBox(0, "Elterntext: ganz\netwas\nanderes", "Eltern", MB_OK); sag("zu", 0, 0); warte(6000); break;
    case 'D':                                     /* Programm endet mit offenem Dialog: sein gemerkter Hintergrund darf nicht zurueckkommen */
        fenster(inst); warte(500);
        for (i = 0; i < 2; i++) { k = TaskExec("A:\\RD2\\FEHLTEST.EXE", "BK", SW_SHOW); warte(2000); TaskKill(k, 0); warte(1000); }
        malen(1000); sag("Bild", 0, 0); malen(4000); MsgBox(0, "Elterntext", "Eltern", MB_OK); sag("zu", 0, 0); malen(5000); break;
    case 'A': job("dazu", FJ_ZIP, FJF_ALLE | FJF_STILL, "C:\\", "GROSS.DAT\0", "C:\\ALT.ZIP"); break;
    case 'Q':                                     /* RD2 beenden, waehrend eine Kopie laeuft */
        if (cmd[1] == 'K') { warte(700); sag("ExitRD", 0, 0); ExitRD(0); return 0; }
        TaskExec("A:\\RD2\\FEHLTEST.EXE", "QK", SW_SHOW); job("beendet", FJ_COPY, FJF_ALLE, "C:\\", "GROSS.DAT\0", "C:\\ZIEL"); break;
    }
    sag("Ende", 0, 0); return 0;
}
