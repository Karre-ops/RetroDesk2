/* RD2-Programm fuer test/einlw.sh: Dateien auf A: und B: bei nur einem Laufwerk. RD2 fragt selbst (COM1: "Bitte Diskette ..."), der Kern darf nicht noch einmal fragen. */
#include "RD2.H"
static char b[64];
static void leg(LPCSTR n, LPCSTR t) { short h = FileCreate(n, 0); if (h >= 0) { FileWrite(h, t, 8); FileClose(h); } DbgHex("EINLWRD: angelegt", (DWORD)(h >= 0)); }
static void hol(LPCSTR n, char c) { short h = FileOpen(n, 0); b[0] = 0; if (h >= 0) { FileRead(h, b, 8); FileClose(h); } DbgHex("EINLWRD: gelesen", (DWORD)(b[0] == c)); }
/* Dateien auf A: und B: zugleich offen: beim Lesen aus dem Handle muss RD2 fragen, nicht der Kern mit Text im Bild */
static void beide(void)
{
    short a, z; WORD i, gut = 0;
    a = FileOpen("A:\\RDA.TXT", 0); z = FileOpen("B:\\RDB.TXT", 0); DbgHex("EINLWRD: beide offen", (DWORD)(a >= 0 && z >= 0));
    for (i = 0; i < 2; i++) {
        b[0] = 0; FileSeek(a, 0L, 0); FileRead(a, b, 8); if (b[0] == 'A') gut++;
        b[0] = 0; FileSeek(z, 0L, 0); FileRead(z, b, 8); if (b[0] == 'Z') gut++;
    }
    FileClose(a); FileClose(z); DbgHex("EINLWRD: abwechselnd", (DWORD)gut);
}
/* Dasselbe mit eigenen INT-21h-Aufrufen am RD2-Kern vorbei, bevor RD2 je mit 440Fh umgestellt hat: der DOS-Kern ruft INT 2Fh AX=4A00h, RD2 zeigt seinen Kasten */
static WORD cf;
static WORD d21(WORD ax, WORD bx, WORD cx, LPCSTR p);
#pragma aux d21 = "push ds" "mov ds, dx" "mov dx, si" "int 21h" "pop ds" "sbb si, si" "mov cf, si" parm [ax] [bx] [cx] [dx si] value [ax] modify [dx si]
static BYTE __far *stapel(WORD i) { return (BYTE __far *)(((DWORD)0x0100 << 16) + i); }   /* VSTAPEL des Kerns: 6 Ebenen zu 1280 Bytes */
static void roh(void)
{
    WORD a, z, i, gut = 0, ax;
    for (i = 0; i < 7680; i++) *stapel(i) = 0xA5;
    a = d21(0x3C00, 0, 0, "A:\\ROHA.TXT"); gut += !cf; z = d21(0x3C00, 0, 0, "B:\\ROHB.TXT"); gut += !cf;
    for (i = 0; i < 2; i++) { gut += d21(0x4000, a, 4, "Auf ") == 4; d21(0x6800, a, 0, ""); gut += !cf; gut += d21(0x4000, z, 4, "Zu B") == 4; d21(0x6800, z, 0, ""); gut += !cf; }
    d21(0x3E00, a, 0, ""); gut += !cf; d21(0x3E00, z, 0, ""); gut += !cf; DbgHex("EINLWRD: roh", (DWORD)gut);
    DbgPrint("EINLWRD: jetzt Esc"); d21(0x4300, 0, 0, "A:\\ROHA.TXT"); ax = cf; DbgPrint("EINLWRD: Esc vorbei"); d21(0x4300, 0, 0, "A:\\ROHA.TXT"); DbgHex("EINLWRD: Esc Fehler, danach gut", (DWORD)((ax != 0) * 2 + !cf));
    for (a = 1280, z = 0; z < 6; z++) { for (i = 0; i < 1280 && *stapel(z * 1280 + i) == 0xA5; i++) ; if (i < a) a = i; } DbgHex("EINLWRD: Kernstapel frei", (DWORD)a);   /* kleinster Rest aller Ebenen */
}
static DWORD RDCALLBACK wp(HWND h, WORD m, WORD a, DWORD c) { return DefWindowProc(h, m, a, c); }
short RDAPI RdMain(HINST inst, LPCSTR cl, WORD show)
{
    static WNDCLASS c; HWND w; MSG m; WORD i;
    (void)show; c.proc = wp; c.inst = inst; c.name = "EINLWRD"; c.hinter = C_WHITE; RegisterClass(&c);   /* Fenster: ab hier Grafikbetrieb */
    w = CreateWindow("EINLWRD", "Test", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, 0, 0, inst); UpdateWindow(w); for (i = 0; i < 20; i++) { while (PeekMessage(&m, 1)) DispatchMessage(&m); TaskYield(); }
    if (cl[0] == 'R') { roh(); DbgPrint("EINLWRD: Ende"); return 0; }
    leg("A:\\RDA.TXT", "Auf A..."); leg("B:\\RDB.TXT", "Zu B:..."); hol("B:\\RDB.TXT", 'Z'); hol("A:\\RDA.TXT", 'A'); hol("B:\\RDB.TXT", 'Z'); hol("A:\\RDA.TXT", 'A');
    beide();
    DbgPrint("EINLWRD: Ende"); return 0;
}
