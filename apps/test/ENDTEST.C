/* ENDTEST.C - Programmende mit laufendem Klang und offenem Druckauftrag, Joystick neben Klang (test/progende.sh).
 * M / P / U: Mischerkanal, Einzelsample bzw. Musik in Schleife und ein offener Druckauftrag; endet ohne aufzuraeumen und startet "2".
 * 2: prueft als naechstes Programm, dass nichts mehr laeuft, kein fremder Speicher ueberschrieben wird und Drucken geht.
 * J: JoyRead waehrend eines Samples ueber den Zeitgeber.  R: RunDos meldet das Ende laufender Klaenge.
 * A: TaskAllein (ein zweites Programm "a" meldet sich staendig) und ProfileSave.
 * D: Abtastraten (auch ueber dem, was ein langsamer Rechner schafft): Dauer stimmt oder NOTSUP. */
#include "RD2.H"
static WORD fehler; static short df = -1;
static void aus(LPCSTR z) { WORD n = 0; DbgPrint(z); if (df < 0) return; while (z[n]) n++; FileWrite(df, z, n); FileWrite(df, "\r\n", 2); }
static void pruef(LPCSTR was, int ok) { aus(was); if (!ok) { fehler++; aus("ENDTEST: ^^^ FALSCH"); } }
static void hex(LPCSTR z, DWORD v)
{
    static char b[64]; WORD n = 0, i; DbgHex(z, v); if (df < 0) return;
    while (z[n] && n < 50) { b[n] = z[n]; n++; }
    b[n++] = ' '; for (i = 0; i < 8; i++) b[n++] = "0123456789ABCDEF"[(WORD)(v >> (28 - 4 * i)) & 15];
    b[n] = 0; FileWrite(df, b, n); FileWrite(df, "\r\n", 2);
}
static void warte(WORD ms) { DWORD t = TickCount(); while (TickCount() - t < ms) TaskYield(); }
static DWORD ende(WORD max, WORD art)              /* ms bis M_SOUNDDONE mit p1 = art */
{
    MSG m; DWORD t = TickCount();
    while (TickCount() - t < max) { if (PeekMessage(&m, 1) && m.msg == M_SOUNDDONE && m.p1 == art) return TickCount() - t; TaskYield(); }
    return 0xFFFFFFFFUL;
}
static WORD post(WORD ms, BYTE yield)              /* so lange warten, M_USER zaehlen */
{
    MSG m; DWORD t = TickCount(); WORD n = 0;
    do { if (yield) TaskYield(); } while (TickCount() - t < ms);
    for (t = 0; t < 100 && PeekMessage(&m, 1); t++) if (m.msg == M_USER) n++;   /* das andere fuellt nach */
    return n;
}
static HMEM ton(WORD n) { HMEM h = MemAlloc(n, MEM_MOVABLE); BYTE FAR *p = (BYTE FAR *)MemLock(h); WORD i; for (i = 0; i < n; i++) p[i] = (BYTE)(i & 16 ? 0xA0 : 0x60); MemUnlock(h); return h; }
static HMEM h[100]; static PRNJOB j;
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    char c = cmd ? cmd[0] : 0; WORD i, n, k, schlecht = 0; HDC dc; HMEM a; DWORD t; JOYSTATE js;
    (void)inst; (void)show;
    j.groesse = sizeof j; j.name = "Ende"; j.kopien = 1;
    if (c == 'M' || c == 'P' || c == 'U') {
        dc = PrnOpen(0, &j); pruef("ENDTEST: Druckauftrag offen", dc != 0);
        a = ton(11025);
        if (c == 'M') pruef("ENDTEST: Mischer laeuft", SndMixPlay(0, a, 11025, SM_LOOP) == 1);
        else if (c == 'P') pruef("ENDTEST: Sample laeuft", SndSamplePlay(0, a, 11025, SM_LOOP) == 0);
        else pruef("ENDTEST: Musik laeuft", SndMusicPlay(0, "A:\\RD2\\T1.IMF", SM_LOOP) == 0);
        warte(200);
        pruef("ENDTEST: naechstes Programm", TaskExec("A:\\RD2\\ENDTEST.EXE", "2", 1) != 0);
        return 0;
    }
    if (c == 'a') { for (;;) { MSG m; PostTask((HTASK)(cmd[1] - '0'), M_USER, 0, 0); if (PeekMessage(&m, 1) && m.msg == M_QUIT) return 0; for (i = 0; i < 1000; i++) ; } }
    if (c == '2') {
        warte(300);
        pruef("ENDTEST: Mischer still", SndMixState(0) == 0);
        for (n = 0; n < 100; n++) { BYTE FAR *p; if (!(h[n] = MemAlloc(2000, MEM_FIXED))) break; p = (BYTE FAR *)MemLock(h[n]); for (i = 0; i < 2000; i++) p[i] = 0x5A; }
        warte(1500);
        for (k = 0; k < n; k++) { BYTE FAR *p = (BYTE FAR *)MemLock(h[k]); for (i = 0; i < 2000 && p[i] == 0x5A; i++) ; if (i < 2000) schlecht++; MemUnlock(h[k]); MemUnlock(h[k]); MemFree(h[k]); }
        hex("ENDTEST: Bloecke", n); hex("ENDTEST: beschaedigt", schlecht);
        pruef("ENDTEST: kein fremder Speicher ueberschrieben", n > 20 && !schlecht);
        SetLastError(0); dc = PrnOpen(0, &j); hex("ENDTEST: PrnOpen Fehler", LastError());
        pruef("ENDTEST: Drucken nicht gesperrt", dc != 0); if (dc) PrnAbort(dc);
        pruef("ENDTEST: keine fremde Klangmeldung", ende(200, 4) == 0xFFFFFFFFUL);
    } else if (c == 'J') {
        a = ton(11025);
        k = JoyRead(0, &js); hex("ENDTEST: JoyRead ohne Klang", k);
        pruef("ENDTEST: Sample 11025 Hz", SndSamplePlay(0, a, 11025, SM_LOOP) == 0);
        for (i = 0, n = 0; i < 2000; i++) { WORD r = JoyRead(0, &js); if (r != 0 && r != RD_ERR_BUSY) n++; if (!(i & 63)) JoyCalibrate(0); TaskYield(); }
        hex("ENDTEST: andere Antworten", n); pruef("ENDTEST: 2000 x JoyRead neben dem Klang", 1);
        SndSampleStop(); warte(100);
        pruef("ENDTEST: JoyRead danach wie vorher", JoyRead(0, &js) == k);
        MemFree(a);
    } else if (c == 'R') {
        a = ton(11025);
        pruef("ENDTEST: Sample laeuft", SndSamplePlay(0, a, 11025, SM_LOOP) == 0); warte(100);
        RunDos("A:\\COMMAND.COM", "/C VER", RD_DOS_KEEP); pruef("ENDTEST: RunDos: Sample-Ende gemeldet", ende(1000, 2) != 0xFFFFFFFFUL);
        if (SndCaps() & SC_STREAM) {
            pruef("ENDTEST: Mischer laeuft", SndMixPlay(0, a, 11025, SM_LOOP) == 1); warte(100);
            RunDos("A:\\COMMAND.COM", "/C VER", RD_DOS_KEEP); pruef("ENDTEST: RunDos: Mischer-Ende gemeldet", ende(1000, 4) != 0xFFFFFFFFUL);
        }
        pruef("ENDTEST: Klang geht danach wieder", SndSamplePlay(0, a, 11025, 0) == 0 && ende(3000, 2) != 0xFFFFFFFFUL);
        MemFree(a);
    } else if (c == 'A') {
        static char z[3] = "a?"; HTASK b;
        z[1] = (char)('0' + TaskSelf()); b = TaskExec("A:\\RD2\\ENDTEST.EXE", z, 1);
        pruef("ENDTEST: zweites Programm laeuft und meldet sich", b != 0 && post(500, 1) != 0);
        TaskAllein(TRUE); post(0, 0);
        n = post(500, 0); hex("ENDTEST: gesperrt, rechnend", n); pruef("ENDTEST: TaskAllein haelt Zeitscheiben an", !n);
        n = post(500, 1); hex("ENDTEST: gesperrt, TaskYield", n); pruef("ENDTEST: TaskAllein haelt auch bei TaskYield", !n);
        TaskAllein(FALSE);
        n = post(500, 0); hex("ENDTEST: frei, rechnend", n); pruef("ENDTEST: danach laeuft es wieder", post(500, 1) != 0);
        TaskKill(b, 0); post(300, 1);
        ProfileSave();
        pruef("ENDTEST: ProfileSave schreibt", ProfileSetStr("A:\\RD2\\ENDE.INI", "A", "b", "c") == 0 && ProfileSave() == 0 && FileAttr("A:\\RD2\\ENDE.INI", 0, 0) != 0xFFFF);
        k = ProfileSetStr("A:\\FEHLT\\ENDE.INI", "A", "b", "c"); TaskYield();   /* geschrieben wird schon beim Umschalten */
        n = ProfileSave(); hex("ENDTEST: ProfileSetStr", k); hex("ENDTEST: ProfileSave", n);
        pruef("ENDTEST: ProfileSave meldet den Fehler", n != 0); pruef("ENDTEST: nur einmal", ProfileSave() == 0);
    } else if (c == 'D') {
        static const WORD ra[4] = { 22050, 11025, 8000, 4000 };
        if (cmd[1] == 'F') df = FileCreate("ENDE.TXT", 0);
        for (i = 0; i < 4; i++) {
            a = ton(ra[i] >> 1); k = SndSamplePlay(0, a, ra[i], 0); hex("ENDTEST: Rate", ra[i]); hex("ENDTEST:   Antwort", k);
            t = k ? 0 : ende(3000, 2); hex("ENDTEST:   Dauer ms", t);
            pruef("ENDTEST:   500 ms oder NOTSUP", k == RD_ERR_NOTSUP || (!k && t > 380 && t < 620));
            MemFree(a);
        }
    }
    hex("ENDTEST: Fehler", fehler); aus("ENDTEST: fertig"); if (df >= 0) FileClose(df);
    return 0;
}
