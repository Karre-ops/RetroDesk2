/* RDDISK.C - Laufwerkszugriff fuer RDFORMAT/RD2SETUP (verwerfbar, Diskette 2).
 * RD2-Programme rufen DOS und BIOS nie direkt auf. Die Werkzeuge aus FreeDOS (FORMAT, spaeter FDISK)
 * brauchen aber INT 13h, INT 25h/26h und einige INT-21h-Funktionen. Dieses Modul fuehrt genau
 * diese Aufrufe aus (Positivliste) und lehnt alles andere ab (Carry, AX = 1, Eintrag im Debug-Log).
 * Module laufen nicht im Programmcode: der Kern schaltet waehrend eines Aufrufs nicht um.
 * Export 1: Ende. Export 2: WORD RddInt(WORD nr, union REGS FAR *ein, union REGS FAR *aus, struct SREGS FAR *s)
 *   wie int86x; liefert aus->x.ax, aus->x.cflag = Carry.
 * Export 3: WORD RddMerker(void): 1 = RDFORMAT soll nach einem Typwechsel weiterformatieren (PLAN_FS 4).
 * Export 4: WORD RddOffen(WORD lw): Zahl der offenen Dateien auf dem Laufwerk (0 = A:), vor dem Formatieren und Reparieren.
 * Export 5: WORD RddXms(WORD was, DWORD ab, void FAR *p, WORD n): ein Zwischenlager in XMS fuer DKOPIE, siehe RDDISK.H.
 * Export 6: WORD RddStart(void): Startvermerk des 32-Bit-Kerns lesen (INT 2Fh, D70Bh), nach einem Haenger fragen; 1 = es gab etwas zu melden. */
#include <i86.h>
#include "RD2.H"
#include "RDDISK.H"

static union REGS r; static struct SREGS sr;      /* statisch: Module laufen mit SS != DS (-zu) */

/* INT 25h/26h lassen die Flags auf dem Stapel; DS:BX zeigt bei DOS 4+ auf das Paket (CX = FFFFh) */
extern unsigned long abs25(WORD ax, WORD cx, WORD dx, WORD bx, WORD ds);
extern unsigned long abs26(WORD ax, WORD cx, WORD dx, WORD bx, WORD ds);
#pragma aux abs25 = "push bp" "push ds" "mov ds, si" "int 25h" "pop si" "sbb si, si" "pop ds" "pop bp" "mov dx, si" \
    parm [ax] [cx] [dx] [bx] [si] value [dx ax] modify [bx cx di es]
#pragma aux abs26 = "push bp" "push ds" "mov ds, si" "int 26h" "pop si" "sbb si, si" "pop ds" "pop bp" "mov dx, si" \
    parm [ax] [cx] [dx] [bx] [si] value [dx ax] modify [bx cx di es]

/* Eigene Aufrufer fuer INT 13h und 21h (int86x der C-Bibliothek haengt im Modul, SS != DS).
 * Struktur: ax bx cx dx si di flags es ds (Offset 0..16). */
typedef struct { WORD ax, bx, cx, dx, si, di, fl, es, ds; } RR;
static RR rr;
extern void i13(RR *p);
extern void i21(RR *p);
#pragma aux i13 = "push bp" "push ds" "push si" "mov ax, [si+14]" "mov es, ax" "mov ax, [si]" "mov bx, [si+2]" "mov cx, [si+4]" \
    "mov dx, [si+6]" "mov di, [si+10]" "push word ptr [si+16]" "push word ptr [si+8]" "pop si" "pop ds" "int 13h" \
    "pushf" "push ds" "push si" "mov bp, sp" "mov ds, [bp+8]" "mov si, [bp+6]" "mov [si], ax" "mov [si+2], bx" \
    "mov [si+4], cx" "mov [si+6], dx" "mov [si+10], di" "mov ax, es" "mov [si+14], ax" "pop ax" "mov [si+8], ax" \
    "pop ax" "mov [si+16], ax" "pop ax" "mov [si+12], ax" "pop si" "pop ds" "pop bp" \
    parm [si] modify [ax bx cx dx di es]
#pragma aux i21 = "push bp" "push ds" "push si" "mov ax, [si+14]" "mov es, ax" "mov ax, [si]" "mov bx, [si+2]" "mov cx, [si+4]" \
    "mov dx, [si+6]" "mov di, [si+10]" "push word ptr [si+16]" "push word ptr [si+8]" "pop si" "pop ds" "int 21h" \
    "pushf" "push ds" "push si" "mov bp, sp" "mov ds, [bp+8]" "mov si, [bp+6]" "mov [si], ax" "mov [si+2], bx" \
    "mov [si+4], cx" "mov [si+6], dx" "mov [si+10], di" "mov ax, es" "mov [si+14], ax" "pop ax" "mov [si+8], ax" \
    "pop ax" "mov [si+16], ax" "pop ax" "mov [si+12], ax" "pop si" "pop ds" "pop bp" \
    parm [si] modify [ax bx cx dx di es]

static WORD erlaubt(WORD nr, WORD ax)
{
    BYTE ah = (BYTE)(ax >> 8), al = (BYTE)ax;
    if (nr == 0x13 || nr == 0x25 || nr == 0x26) return 1;
    if (nr != 0x21) return 0;
    switch (ah) {
    case 0x0D: case 0x19: case 0x2A: case 0x2C: case 0x30: case 0x32: case 0x36: case 0x44: case 0x59: return 1;
    case 0x33: return al == 0x06;                 /* echte DOS-Version */
    case 0x38: return al == 0x00;                 /* Laenderinfo lesen (Tausenderpunkt) */
    case 0x60: return 1;                          /* vollstaendiger Pfad (FORMAT prueft SUBST/Netz bei Festplatten) */
    case 0x35: case 0x25: return al == 0x1E;      /* nur Diskettentabelle (INT 1Eh) */
    case 0x73: return 1;                          /* FAT32-Funktionen (DOS 7), sonst Fehler von DOS */
    }
    return 0;
}

static DWORD xent; static WORD xh;                /* XMS: Einsprung (0 = keiner), Block (0 = keiner) */
#pragma pack(push, 1)
static struct { DWORD len; WORD sh; DWORD so; WORD dh; DWORD dof; } mv;
#pragma pack(pop)
extern DWORD xc(WORD ax, WORD dx, WORD si, WORD di);   /* wie in RDAUSL.C */
#pragma aux xc = "call dword ptr [di]" parm [ax] [dx] [si] [di] value [dx ax] modify [bx cx]
extern WORD x43(void);
#pragma aux x43 = "mov ax, 4300h" "int 2Fh" "xor ah, ah" value [ax] modify [bx cx dx si di es]
extern DWORD x4310(void);
#pragma aux x4310 = "mov ax, 4310h" "int 2Fh" "mov dx, es" "mov ax, bx" value [dx ax] modify [bx cx si di es]
static WORD RDEXPORT d_Xms(WORD was, DWORD ab, void FAR *p, WORD n)
{
    DWORD e;
    if (was == RDX_HOLEN) {
        if (xh) return 0;                         /* schon vergeben */
        if (x43() != 0x80) return 0;
        xent = x4310(); e = xc(0x0900, n, 0, (WORD)&xent);
        if ((WORD)e != 1) return 0;
        xh = (WORD)(e >> 16); return 1;
    }
    if (!xh) return 0;
    if (was == RDX_FREI) { xc(0x0A00, xh, 0, (WORD)&xent); xh = 0; return 1; }
    mv.len = n;
    if (was == RDX_HIN) { mv.sh = 0; mv.so = (DWORD)p; mv.dh = xh; mv.dof = ab; } else { mv.sh = xh; mv.so = ab; mv.dh = 0; mv.dof = (DWORD)p; }
    return (WORD)((WORD)xc(0x0B00, 0, (WORD)&mv, (WORD)&xent) == 1);
}
static void RDEXPORT d_schluss(void) { if (xh) d_Xms(RDX_FREI, 0, 0, 0); }   /* auch wenn das Programm abgebrochen wurde */
static WORD RDEXPORT d_Int(WORD nr, union REGS FAR *ein, union REGS FAR *aus, struct SREGS FAR *s)
{
    unsigned long e;
    r = *ein; sr = *s;
    if (!erlaubt(nr, r.x.ax)) {
        { static char m[] = "RDDISK: Aufruf abgelehnt INT xx AX xxxx"; static const char h[] = "0123456789ABCDEF"; WORD v = r.x.ax;
          m[29] = h[nr >> 4 & 15]; m[30] = h[nr & 15]; m[35] = h[v >> 12]; m[36] = h[v >> 8 & 15]; m[37] = h[v >> 4 & 15]; m[38] = h[v & 15]; DbgPrint(m); }
        r.x.ax = 1; r.x.cflag = 1; *aus = r; return 1;
    }
    if (nr == 0x25 || nr == 0x26) {
        e = nr == 0x25 ? abs25(r.x.ax, r.x.cx, r.x.dx, r.x.bx, sr.ds) : abs26(r.x.ax, r.x.cx, r.x.dx, r.x.bx, sr.ds);
        r.x.ax = (WORD)e; r.x.cflag = (WORD)(e >> 16) ? 1 : 0;
    } else {
        rr.ax = r.x.ax; rr.bx = r.x.bx; rr.cx = r.x.cx; rr.dx = r.x.dx; rr.si = r.x.si; rr.di = r.x.di; rr.es = sr.es; rr.ds = sr.ds;
        if (nr == 0x13) i13(&rr); else i21(&rr);
        r.x.ax = rr.ax; r.x.bx = rr.bx; r.x.cx = rr.cx; r.x.dx = rr.dx; r.x.si = rr.si; r.x.di = rr.di; r.x.cflag = rr.fl & 1; sr.es = rr.es; sr.ds = rr.ds;
    }
    *aus = r; *s = sr;
    return r.x.ax;
}

static BYTE msek[512];
static WORD RDEXPORT d_Merker(void)               /* Export 3 (PLAN_FS 4): 1 = auf einer Platte wartet RDFORMAT (Sektor 2 "RD2FMT1") */
{
    BYTE d; WORD i; static const char k[] = "RD2FMT1";
    for (d = 0x80; d < 0x84; d++) {
        rr.ax = 0x0201; rr.cx = 2; rr.dx = d; rr.bx = FP_OFF((void FAR *)msek); rr.es = FP_SEG((void FAR *)msek); rr.ds = rr.es; rr.si = rr.di = 0;
        i13(&rr);
        if (rr.fl & 1) continue;
        for (i = 0; i < 7 && msek[i] == (BYTE)k[i]; i++) ;
        if (i == 7) return 1;
    }
    return 0;
}
extern WORD kernda(void);                         /* 5244h: 32-Bit-Kern; DOS laesst AX stehen */
#pragma aux kernda = "push bp" "push ds" "mov ax, 0D700h" "int 2Fh" "pop ds" "pop bp" value [ax] modify [bx cx dx si di es]
static WORD RDEXPORT d_Offen(WORD lw)
{
    BYTE FAR *p; WORD n = 0, i, k, gr;
    rr.ds = rr.es = FP_SEG((void FAR *)msek); rr.si = rr.di = 0;
    if (kernda() == 0x5244) {                     /* der Kern verweigert die Sperre, solange etwas offen ist */
        rr.ax = 0x440D; rr.bx = lw + 1; rr.cx = 0x084A; rr.dx = 0; i21(&rr); if (rr.fl & 1) return rr.ax == 5;
        rr.ax = 0x440D; rr.bx = lw + 1; rr.cx = 0x086A; rr.dx = 0; i21(&rr); return 0;
    }
    rr.ax = 0x3000; i21(&rr); if ((BYTE)rr.ax < 3) return 0; gr = (BYTE)rr.ax == 3 ? 0x35 : 0x3B;
    rr.ax = 0x5200; i21(&rr); p = *(BYTE FAR * FAR *)MK_FP(rr.es, rr.bx + 4);
    for (k = 0; k < 32 && FP_OFF(p) != 0xFFFF; k++, p = *(BYTE FAR * FAR *)p) for (i = 0; i < *(WORD FAR *)(p + 4); i++) {   /* Tabelle der offenen Dateien */
        BYTE FAR *q = p + 6 + i * gr; WORD art = *(WORD FAR *)(q + 5);
        if (*(WORD FAR *)q && !(art & 0x8080) && (art & 0x3F) == lw) n++;
    }
    return n;
}
/* Startvermerk des 32-Bit-Kerns (docs/KERN32.md, Sicheres Laden): Ein Treiber, der haengt, bleibt weg, bis ihn jemand wieder erlaubt */
static WORD d70b(WORD bx, void FAR *si, void FAR *di);   /* 0 = gut; unter DOS bleibt AX stehen */
#pragma aux d70b = "push bp" "push ds" "mov ds,dx" "mov ax,0D70Bh" "int 2Fh" "pop ds" "pop bp" parm [bx] [dx si] [es di] value [ax] modify [cx dx es]
static WORD RDEXPORT d_Start(void)
{
    static struct { BYTE art, vermerk, gelungen, n, neu, bericht, res[2]; char zu[8][12]; } k; static char t[180]; static SYSINFO s; WORD i; char *p = t; const char *q; BYTE en;
    if (d70b(0, 0, &k)) return 0;
    KernInfo(&s); en = (BYTE)(s.sprache == RD_LANG_EN);
    if (k.bericht) {
        d70b(2, t, 0); MsgBox(0, en ? "RD2 crashed.\nReport: RDSTURZ.TXT" : "RD2 ist beim letzten Mal abgest\x81rzt.\nBericht: RDSTURZ.TXT", "RD", MB_OK | MB_WARN);
    }
    if (k.art == 2) {
        MsgBox(0, en ? "RD2 failed to start twice.\nNo drivers are loaded this time.\nThe next start loads them again."
            : "RD2 kam zweimal nicht bis hierher.\nDarum sind diesmal keine Treiber geladen.\nDer n\x84" "chste Start l\x84" "dt sie wieder.", "RD", MB_OK | MB_WARN); return 1;
    }
    if (!k.neu || k.neu > 8) return 0;
    for (i = 0; i < 12 && k.zu[k.neu - 1][i]; i++) *p++ = k.zu[k.neu - 1][i];
    for (q = en ? " hung during the last start.\nRD2 is running without this driver.\n\nTry it again at the next start?"
        : " hing beim letzten Start.\nRD2 l\x84uft diesmal ohne diesen Treiber.\n\nBeim n\x84" "chsten Start wieder versuchen?"; *q; ) *p++ = *q++;
    *p = 0; if (MsgBox(0, t, "RD", MB_YESNO | MB_ASK) == ID_YES) { for (i = 0; i < 12; i++) t[i] = k.zu[k.neu - 1][i]; t[12] = 0; d70b(1, t, 0); }
    return 1;
}
static struct { WORD n; FARPROC f[6]; } ext = { 6, { (FARPROC)d_schluss, (FARPROC)d_Int, (FARPROC)d_Merker, (FARPROC)d_Offen, (FARPROC)d_Xms, (FARPROC)d_Start } };
void FAR * RDAPI RdModInit(void) { return &ext; }
