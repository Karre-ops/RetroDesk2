/* RDUSB.C - USB-Speicher (Sticks, Festplatten) suchen und auswerfen (RDUSB.EXE, 09.12.2026). Gegenstueck zum Treiber RDUSB.SYS
 * (CONFIG.SYS), Aufruf ueber INT 2Fh AH=D5h. Die Shell startet es aus dem RD-Menue "USB-Sticks suchen" (ohne
 * Befehlszeile: Dialog, sucht sofort) und aus dem Laufwerksmenue "USB-Stick auswerfen" (Befehlszeile "A X:").
 * RD2 fragt die USB-Ports nie von selbst ab: erst der Benutzer stoesst die Suche an (Wunsch Micha 09.12.2026).
 * Vor Suche und Auswerfen schreibt DOS seine Puffer (INT 21h AH=0Dh). Danach geht "RD2_USB" an alle Tasks,
 * die Shell liest ihre Laufwerke neu (leere USB-Laufwerke zeigt sie nicht).
 * Bei der ersten Suche uebernimmt RDUSB.SYS die USB-Controller vom BIOS: eine USB-Tastatur oder -Maus, die nur
 * ueber die BIOS-Emulation lief, geht danach bis zum Neustart nicht mehr. Davor fragt RDUSB.EXE einmal nach. */
#include <dos.h>
#include "RD2.H"

#define ID_LISTE 40
#define ID_TEXT  41
#define ID_AUS   21
typedef struct { WORD ax, bx, cx, dx, di, es; } UR;
extern void u2f(UR *r);
#pragma aux u2f = "push bp" "push si" "mov ax,[si]" "mov bx,[si+2]" "mov cx,[si+4]" "mov dx,[si+6]" "mov di,[si+8]" "mov es,[si+10]" \
                  "int 2Fh" "pop si" "mov [si],ax" "mov [si+2],bx" "mov [si+4],cx" "mov [si+6],dx" "pop bp" parm [si] modify [ax bx cx dx di es];
extern DWORD extdpb(WORD dl, void *buf);       /* INT 21h AX=7302h: CF -> DX = FFFFh */
#pragma aux extdpb = "push ds" "pop es" "mov ax,7302h" "mov cx,40h" "mov word ptr [di],40h" "int 21h" "sbb dx,dx" parm [dx] [di] value [dx ax] modify [bx cx es];
extern void dospuffer(void);
#pragma aux dospuffer = "mov ah,0Dh" "int 21h" modify [ax];

static HINST hi; static HWND dlg; static BYTE erst, anz, gesucht, test;
static BYTE info[32], f32, belegt; static UR r;

static void ruf(WORD ax, WORD bx, void *p) { r.ax = ax; r.bx = bx; r.cx = 0; r.dx = 0; r.di = (WORD)p; { void FAR *f = (void FAR *)p; r.es = FP_SEG(f); } u2f(&r); }
static char *zahl(char *p, DWORD n) { char t[11]; short i = 0; do t[i++] = (char)('0' + n % 10); while (n /= 10); while (i) *p++ = t[--i]; *p = 0; return p; }
static char *kopie(char *p, LPCSTR s) { while (*s) *p++ = *s++; *p = 0; return p; }
static BOOL treiber(void)                         /* RDUSB.SYS da? erst, anz, gesucht */
{
    ruf(0xD500, 0, 0);
    if ((r.ax & 0xFF) != 0xFF || r.bx != 0x5552) return FALSE;
    erst = (BYTE)r.dx; anz = (BYTE)(r.dx >> 8); gesucht = (BYTE)(r.cx & 1);
    return TRUE;
}
static void melden(void)                          /* Shell: Laufwerke neu lesen */
{
    TASKINFO ti; HTASK k; WORD m = MsgRegister("RD2_USB");
    for (k = TaskFirst(&ti); k; k = TaskNext(k, &ti)) PostTask(k, m, 0, 0);
}
static void liste(void)                           /* je Laufwerk: "D: 7,5 GB Hersteller Produkt" oder "E: (leer)" */
{
    HWND l = DlgItem(dlg, ID_LISTE); BYTE i; char z[48], *p;
    SendMessage(l, L_CLEAR, 0, 0); f32 = 0; belegt = 0;
    for (i = 0; i < anz; i++) {
        ruf(0xD502, i, info);
        p = z; *p++ = (char)('A' + erst + i); *p++ = ':'; *p++ = ' ';
        if (!info[2]) p = kopie(p, StrGet(hi, 4));
        else {
            DWORD mb = *(DWORD *)(info + 4) >> 11;
            belegt++;
            if (info[0] == 2) { p = kopie(p, StrGet(hi, 13)); f32++; info[8] = 0; }   /* FAT32, das DOS kann es nicht */
            else if (!info[0]) p = kopie(p, StrGet(hi, 5));
            else if (mb >= 1000) { DWORD g = mb * 10 / 1024; p = zahl(p, g / 10); *p++ = ','; *p++ = (char)('0' + g % 10); p = kopie(p, " GB"); }
            else { p = zahl(p, mb); p = kopie(p, " MB"); }
            *p++ = ' '; info[31] = 0; p = kopie(p, (char *)info + 8);
        }
        SendMessage(l, L_ADD, 0, (DWORD)(LPCSTR)z);
    }
}
static void suchen(void)
{
    BYTE n, k[32]; WORD i, c[5] = { 0 }; char z[128], *p;
    if (!gesucht && !test && MsgBox(dlg, StrGet(hi, 6), StrGet(hi, 1), MB_OKCANCEL | MB_INFO) != ID_OK) return;
    DlgSetText(dlg, ID_TEXT, StrGet(hi, 7)); CursorBusy(TRUE);
    { SYSINFO si; static BYTE b[64]; DWORD v;   /* static: DOS schreibt nach DS:DI, Stapel liegt in SS (-zu) */ KernInfo(&si); v = extdpb((WORD)((si.home[0] | 0x20) - 'a' + 1), b);   /* DOS mit FAT32? */
      if (!(v >> 16) && (WORD)v != 0x7300) ruf(0xD505, 1, 0); }   /* nur freischalten, nie sperren: der Test kann unter RD2 scheitern, dann gilt die DOS-Version im Treiber (Micha 09.12.2026) */
    dospuffer();
    ruf(0xD501, 0, 0); n = (BYTE)r.ax; gesucht = 1;
    ruf(0xD504, 0, k); for (i = 0; i < r.cx && i < 8; i++) if (k[i * 4] <= 4) c[k[i * 4]]++;
    CursorBusy(FALSE);
    p = zahl(z, n); p = kopie(p, StrGet(hi, 8));
    { static const char *t[5] = { "", " UHCI", " OHCI", " EHCI", " xHCI" }; BYTE e = 1;
      for (i = 1; i <= 4; i++) if (c[i]) { if (!e) *p++ = ','; e = 0; *p++ = ' '; p = zahl(p, c[i]); p = kopie(p, t[i]); }
      if (e) p = kopie(p, StrGet(hi, 9)); }
    liste(); if (f32) { p = kopie(p, " "); kopie(p, StrGet(hi, 14)); }
    DlgSetText(dlg, ID_TEXT, z);
    DbgPrint(z);
    melden();
}
static void auswerfen(BYTE u)                     /* u = Einheit (0 = erstes USB-Laufwerk) */
{
    char z[112], *p; BYTE f;
    dospuffer(); ruf(0xD503, u, 0); f = (BYTE)((r.ax & 0xFF) == 1); melden();   /* 1: Speicher hat das Leeren seines Caches nicht bestaetigt */
    p = kopie(z, StrGet(hi, 10)); *p++ = (char)('A' + erst + u); *p++ = ':'; kopie(p, StrGet(hi, f ? 16 : 11));
    DbgPrint(z);
    if (dlg) { liste(); DlgSetText(dlg, ID_TEXT, z); }
    else if (!test) MsgBox(0, z, StrGet(hi, 1), MB_OK | (f ? MB_WARN : MB_INFO));
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    (void)p2;
    if (msg == M_INITDIALOG) {                    /* schon verbunden: nicht neu suchen, nur zeigen (Micha 09.12.2026) */
        dlg = d; liste();
        if (gesucht && belegt) { char z[80], *p = zahl(z, belegt); kopie(p, StrGet(hi, 15)); DlgSetText(d, ID_TEXT, z); DbgPrint(z); }
        else PostMessage(d, M_COMMAND, ID_OK, 0);
        return FALSE;
    }
    if (msg == M_COMMAND && p1 == ID_OK) { suchen(); if (test) DialogEnd(d, ID_CANCEL); return TRUE; }
    if (msg == M_COMMAND && p1 == ID_AUS) {
        WORD s = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0);
        if (s < anz) auswerfen((BYTE)s); else MsgBox(d, StrGet(hi, 12), StrGet(hi, 1), MB_OK | MB_INFO);
        return TRUE;
    }
    return FALSE;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    (void)show; hi = inst;
    while (cmd && *cmd == ' ') cmd++;
    if (cmd && *cmd == 'T') { test = 1; cmd++; while (*cmd == ' ') cmd++; }   /* Test: ohne Rueckfragen */
    if (!treiber()) { MsgBox(0, StrGet(inst, 2), StrGet(inst, 1), MB_OK | MB_ERROR); return 1; }
    if (cmd && (*cmd | 0x20) == 'a') {            /* "A X:" auswerfen */
        BYTE l; cmd++; while (*cmd == ' ') cmd++;
        l = (BYTE)((*cmd | 0x20) - 'a');
        if (l >= erst && l < erst + anz) auswerfen((BYTE)(l - erst));
        return 0;
    }
    DialogRun(inst, 10, 0, dproc, 0);
    return 0;
}
