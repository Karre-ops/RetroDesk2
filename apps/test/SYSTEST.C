/* SYSTEST.C - prueft SysInfo und BedarfCheck (API 2.3): gibt alle Felder ueber DbgHex aus und endet mit 0 (ok) oder 1 */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"

short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static RDSYSDATA d; WORD e;
    (void)inst; (void)show;
    if (cmd[0] == 'X') {                          /* test/bedarfxms.sh: vor, waehrend und nach einem 32-Bit-Programm */
        static const char *const n[] = { "A:\\RD2\\XG.EXE", "A:\\RD2\\XZ.EXE", "A:\\RD2\\X16.EXE" }; WORD i, k; DWORD t;
        for (k = 0; k < 3; k++) {
            for (i = 0; i < 3; i++) { DbgPrint(n[i]); DbgHex("SYSTEST: Bedarf", BedarfCheck(n[i])); }
            if (k < 2) { if (!TaskExec("A:\\RD2\\XG.EXE", "", SW_SHOW)) DbgPrint("SYSTEST: Start scheitert"); for (t = TickCount(); TickCount() - t < 8000; ) TaskYield(); }
        }
        DbgPrint("SYSTEST: Ende"); return 0;
    }
    if (cmd[0] == 'V') {                          /* test/schoner.sh: Shell, dann ein Vollbild-Programm */
        DWORD t;
        TaskExec("A:\\RD2\\SHELL.EXE", "", SW_SHOW); for (t = TickCount(); TickCount() - t < 5000; ) TaskYield();
        TaskExec("A:\\RD2\\VOLL32.EXE", "", SW_SHOW); return 0;
    }
    d.groesse = 2;                                /* zu klein: muss abgelehnt werden */
    if (SysInfo(&d) == 0) { DbgPrint("SYSTEST: zu kleine Groesse angenommen -> FEHLER"); return 1; }
    d.groesse = sizeof d;
    e = SysInfo(&d);
    DbgHex("SYSTEST: Rueckgabe", e);
    DbgHex("SYSTEST: cpu", d.cpu); DbgHex("SYSTEST: fpu", d.fpu); DbgHex("SYSTEST: dos", d.dos);
    DbgHex("SYSTEST: kb_konv", d.kb_konv); DbgHex("SYSTEST: kb_frei", d.kb_frei);
    DbgHex("SYSTEST: kb_ems", d.kb_ems); DbgHex("SYSTEST: kb_xms", d.kb_xms);
    DbgHex("SYSTEST: grafik", d.grafik); DbgHex("SYSTEST: sound", d.sound); DbgHex("SYSTEST: netz", d.netz);
    DbgHex("SYSTEST: festplatte", d.festplatte); DbgHex("SYSTEST: d3", d.d3);
    DbgHex("SYSTEST: d3_hersteller", d.d3_hersteller); DbgHex("SYSTEST: d3_geraet", d.d3_geraet);
    {   static const char *const n[] = { "A:\\RD2\\XB1.EXE", "A:\\RD2\\XB2.EXE", "A:\\RD2\\LEER.EXE", "A:\\FDAPM.COM", "A:\\GIBTSNICHT.EXE", "A:\\RD2\\XB3.EXE" };
        WORD i;
        for (i = 0; i < 6; i++) { DbgPrint(n[i]); DbgHex("SYSTEST: Bedarf", BedarfCheck(n[i])); }
    }
    DbgPrint("SYSTEST: Ende");
    return e ? 1 : 0;
}
