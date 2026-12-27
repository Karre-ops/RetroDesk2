/* DOPPFMT.C - startet RDFORMAT zweimal (Audit M4): das zweite muss "Es laeuft schon eine Formatierung"
 * melden und sich beenden. Mit F: RDFDISK, dann RDFORMAT C: (Meldung 35); mit G: RDFORMAT B:, dann RDFDISK
 * (Meldung 24). Mit OPFAD PROGRAMM ZEILE: Datei oeffnen und offen halten, bis das Programm endet. test/doppfmt.sh, dpruef.sh */
#include "RD2.H"
short RDAPI RdMain(HINST inst, LPCSTR cl, WORD show)
{
    HTASK a, b; DWORD t;
    (void)inst; (void)cl; (void)show;
    if (cl[0] == 'O') {                          /* offene Datei auf dem Ziel */
        static char z[80]; char *p, *q; short f; WORD i; TASKINFO ti;
        for (i = 0; i < 79 && cl[i + 1]; i++) z[i] = cl[i + 1];
        for (p = z; *p && *p != ' '; p++) ; if (*p) *p++ = 0;
        for (q = p; *q && *q != ' '; q++) ; if (*q) *q++ = 0;
        DbgHex("DOPPFMT: Datei", f = FileOpen(z, 0)); b = TaskExec(p, q, SW_SHOW); DbgHex("DOPPFMT: Programm", b);
        do { TaskYield(); for (a = TaskFirst(&ti); a && a != b; a = TaskNext(a, &ti)) ; } while (a);
        FileClose(f); return 0;
    }
    if (cl[0] == 'F' || cl[0] == 'G') {          /* G23: RDFDISK und RDFORMAT (Festplatte) nicht zugleich */
        a = cl[0] == 'F' ? TaskExec("RDFDISK.EXE", "", SW_SHOW) : TaskExec("RDFORMAT.EXE", "B:", SW_SHOW);
        DbgHex("DOPPFMT: erstes", a);
        t = TickCount(); while (TickCount() - t < 36) TaskYield();
        b = cl[0] == 'F' ? TaskExec("RDFORMAT.EXE", "C:", SW_SHOW) : TaskExec("RDFDISK.EXE", "", SW_SHOW);
        DbgHex("DOPPFMT: zweites", b);
        return 0;
    }
    a = TaskExec("RDFORMAT.EXE", "B:", SW_SHOW);
    DbgHex("DOPPFMT: erstes", a);
    t = TickCount(); while (TickCount() - t < 36) TaskYield();   /* erstes ist sicher angelaufen */
    b = TaskExec("RDFORMAT.EXE", "B:", SW_SHOW);
    DbgHex("DOPPFMT: zweites", b);
    return 0;
}
