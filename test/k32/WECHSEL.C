/* WECHSEL.C - Testprogramm fuer test/k32wechsel.sh: Wechsellaufwerk eines Kerntreibers (TESTW.C). Ergebnisse auf COM1. GPL v2 oder spaeter. */
#include <dos.h>
#include <conio.h>
#include <direct.h>
#include <string.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
static u8 buf[8192], b2[8192]; static union REGS r; static struct SREGS sg; static int n24, art24; static volatile u16 ticks, belegt, abgewiesen, dosda;
static u8 __far *indos;
static void aus(const char *s) { for (; *s; s++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *s); } }
static void zahl(u32 v) { static char t[12]; ultoa(v, t, 10); aus(t); }
static void ok(const char *s, int gut) { aus(gut ? "ok     " : "FEHLER "); aus(s); aus("\r\n"); }
static void okz(const char *s, int gut, u32 v) { aus(gut ? "ok     " : "FEHLER "); aus(s); aus(" ("); zahl(v); aus(")\r\n"); }
static int t2f(u8 al, u16 bx, u16 cx, u16 dx) { r.x.ax = 0xDE00 | al; r.x.bx = bx; r.x.cx = cx; r.x.dx = dx; int86(0x2F, &r, &r); return r.x.cflag ? -1 : (int)r.x.ax; }
#define TAKT (*(volatile u16 __far *)MK_FP(0x40, 0x6C))
static void medium(u16 m, u16 ruf) { u16 t; t2f(1, m, ruf, 0); if (!(ruf & 1)) for (t = TAKT; TAKT - t < 3; ) ; }   /* ohne medium() fragt der Kern bereit() hoechstens alle 2 Takte */
static u16 leerz(void) { t2f(2, 0, 0, 0); return r.x.bx; }
static u16 nachz(void) { t2f(2, 0, 0, 0); return r.x.di; }
static int __far fehler24(unsigned a, unsigned b, unsigned __far *c)
{
    (void)a; (void)b; (void)c; n24++;
    if (art24 >= 0) { _asm { mov ax, 0DE01h
        mov bx, art24
        xor cx, cx
        int 2Fh } art24 = -1; return _HARDERR_RETRY; }
    return _HARDERR_FAIL;
}
static void (__interrupt __far *alt1c)(void);
static void __interrupt __far neu1c(void)         /* laeuft auch, waehrend der Treiber mit luft() wartet */
{
    static u8 drin; ticks++;
    if (!drin) { drin = 1; if (*indos) { belegt++; _asm { mov ax, 0DE00h
        int 2Fh
        jnc weiter
        cmp ax, 21
        jne weiter
        inc abgewiesen
        weiter: } } drin = 0; }
    _chain_intr(alt1c);
}
static int neu(const char *n) { int h; return (dosda = _dos_creat(n, 0, &h)) != 0 ? -1 : h; }
static int auf(const char *n) { int h; return (dosda = _dos_open(n, 2, &h)) != 0 ? -1 : h; }
static int zu(int h) { return _dos_close(h); }
static int schreib(int h, u32 n) { unsigned w, k; int e; while (n) { k = n > 8192 ? 8192 : (unsigned)n; if ((e = _dos_write(h, buf, k, &w)) != 0) return e; if (w != k) return -1; n -= k; } return 0; }
static int gleich(const char *n, u32 l)
{
    unsigned k; int h = auf(n), g = 1; if (h < 0) return 0;
    while (l) { if (_dos_read(h, b2, 8192, &k) || !k || k > l || memcmp(b2, buf, k)) { g = 0; break; } l -= k; } zu(h); return g;
}
static int finde(const char *n) { struct find_t t; return _dos_findfirst(n, 0x10, &t); }
static u32 laenge(const char *n) { struct find_t t; return _dos_findfirst(n, 0, &t) ? 0xFFFFFFFFUL : t.size; }
static int text(int m) { unsigned k; int h = auf("F:\\HALLO.TXT"); if (h < 0) return 0; _dos_read(h, b2, 64, &k); zu(h); return k == 8 && !memcmp(b2, "MEDIUM ", 7) && b2[7] == '0' + m; }
static struct { u32 s; u16 n; void __far *p; } pk;
extern int lies25(int d, void *pk);
#pragma aux lies25 = "push bp" "push si" "push di" "mov cx,0FFFFh" "int 25h" "sbb ax,ax" "pop cx" "pop di" "pop si" "pop bp" parm [ax] [bx] value [ax] modify [bx cx dx];
static int absolut(u32 s) { pk.s = s; pk.n = 1; pk.p = b2; return lies25(5, &pk); }
static int ioctl(u8 al, u8 bl, u16 cx) { r.x.ax = 0x4400 | al; r.x.bx = bl; r.x.cx = cx; r.x.dx = FP_OFF(b2); intdos(&r, &r); return r.x.cflag ? -(int)r.x.ax : 0; }
/* DPMI, 16 Bit: INT 2Fh im Schutzmodus mit Selektoren; danach geht es nur noch mit 4Ch weiter */
static u32 dpmi; static u16 dpgr;
static char p1[] = "HAL", p2[8]; static u16 perg; static u8 pcf; static u16 rmds;
static void schutz(void)
{
    unsigned dseg, x = 1; segread(&sg); rmds = sg.ds;
    r.x.ax = 0x1687; int86x(0x2F, &r, &r, &sg); if (r.x.ax) { ok("DPMI da", 0); return; } dpmi = (u32)sg.es << 16 | r.x.di; dpgr = r.x.si;
    if (_dos_allocmem(dpgr ? dpgr : 1, &dseg)) { ok("Speicher fuer DPMI", 0); return; }
    _asm { mov es, dseg
        xor ax, ax
        call dword ptr dpmi
        jc nein
        mov x, 0
        push ds
        pop es
        mov dx, offset p1
        mov di, offset p2
        mov si, offset p1
        mov ax, 0DE06h
        clc
        int 2Fh
        mov perg, ax
        sbb al, al
        mov pcf, al
        nein: }
    ok("in den Schutzmodus", !x); ok("INT 2Fh im Schutzmodus: Zeiger ueber Selektoren", !x && !pcf && perg == 'H' && p2[0] == 'I' && p2[1] == 'B' && p2[2] == 'M' && !p2[3]);
    _asm { mov ax, 0DE55h
        int 2Fh
        sbb al, al
        mov pcf, al }
    ok("INT 2Fh im Schutzmodus: CF kommt zurueck", pcf != 0);
    p2[0] = 0; memset(b2, 0, 50); *(u16 *)b2 = (u16)p2; *(u16 *)(b2 + 4) = (u16)p1; *(u16 *)(b2 + 20) = (u16)p1; *(u16 *)(b2 + 28) = 0xDE06; *(u16 *)(b2 + 34) = *(u16 *)(b2 + 36) = rmds;
    _asm { push ds
        pop es
        mov ax, 300h
        mov bx, 2Fh
        xor cx, cx
        mov di, offset b2
        int 31h
        sbb al, al
        mov pcf, al }
    ok("INT 2Fh ueber DPMI 0300h", !pcf && !(b2[32] & 1) && *(u16 *)(b2 + 28) == 'H' && !strcmp(p2, "IBM"));
}
int main(void)
{
    static const u8 fat[] = { 0, 1, 2, 3, 4, 5, 6, 9 }; static char n[32]; int i, h, h2, e; u32 t; u16 a; struct diskfree_t df;
    for (i = 0; i < 8192; i++) buf[i] = (u8)(i * 7 + (i >> 8)); art24 = -1; _harderr(fehler24);
    r.h.ah = 0x34; intdosx(&r, &r, &sg); indos = (u8 __far *)MK_FP(sg.es, r.x.bx);
    okz("Treiber meldet sich, Laufwerk F:", t2f(0, 0, 0, 0) == 0x5457 && r.x.bx == 5, r.x.bx);
    ok("Luecke E: ist kein Laufwerk", ioctl(8, 5, 0) == -15 && finde("E:\\*.*") != 0 && n24 == 0);
    ok("4408h: wechselbar", !ioctl(8, 6, 0) && r.x.ax == 0); ok("4409h: oertlich", !ioctl(9, 6, 0) && !(r.x.dx & 0x9000)); ok("440Eh: ein Buchstabe", !ioctl(14, 6, 0) && r.h.al == 0);
    r.x.ax = 0xD701; r.x.di = FP_OFF(b2); segread(&sg); sg.es = sg.ds; int86x(0x2F, &r, &r, &sg); okz("Kern-API nennt das Laufwerk", *(u16 *)(b2 + 30) == 8, *(u16 *)(b2 + 30));
    /* leer */
    n24 = 0; a = ticks; ok("leer: Suchen meldet nicht bereit, INT 24h gefragt", finde("F:\\*.*") != 0 && n24 == 1); ok("leer: 36h", _dos_getdiskfree(6, &df) != 0);
    art24 = 3; n24 = 0; ok("leer: eingelegt und wiederholt", !finde("F:\\HALLO.TXT") && n24 == 1 && text(3));
    /* alle Dateisysteme */
    for (i = 0; i < sizeof fat; i++) {
        medium(fat[i], i & 1); strcpy(n, "Medium 0: Inhalt"); n[7] = (char)('0' + fat[i]); ok(n, text(fat[i])); n24 = 0;
        _dos_getdiskfree(6, &df); t = df.avail_clusters; h = neu("F:\\GROSS.BIN"); e = schreib(h, 300000UL); e |= zu(h); mkdir("F:\\ORDNER"); h = neu("F:\\ORDNER\\KLEIN.BIN"); e |= schreib(h, 777); e |= zu(h);
        strcpy(n + 9, " schreiben, lesen"); ok(n, !e && gleich("F:\\GROSS.BIN", 300000UL) && gleich("F:\\ORDNER\\KLEIN.BIN", 777) && !n24);
        h = neu("F:\\WEG.BIN"); schreib(h, 50000UL); zu(h); strcpy(n + 9, " loeschen, umbenennen"); ok(n, !unlink("F:\\WEG.BIN") && !rename("F:\\ORDNER\\KLEIN.BIN", "F:\\KLEIN.BIN") && !rmdir("F:\\ORDNER"));
        _dos_getdiskfree(6, &df); strcpy(n + 9, " frei hat abgenommen"); okz(n, df.avail_clusters < (u16)t || t > 0xFFF0UL, df.avail_clusters);
        r.x.ax = 0x440D; r.x.bx = 6; r.x.cx = 0x0860; r.x.dx = FP_OFF(b2); b2[0] = 1; intdos(&r, &r); strcpy(n + 9, " 440Dh/60h"); ok(n, !r.x.cflag && b2[1] == 7 && !(b2[2] & 1) && *(u16 *)(b2 + 7) == 512);
    }
    /* Wechsel mit offener Datei: 8 darf sich nie aendern */
    for (i = 0; i < 2; i++) {
        medium(0, 0); h = neu(i ? "F:\\OFFEN2.DAT" : "F:\\OFFEN1.DAT"); schreib(h, 5000); h2 = auf("F:\\HALLO.TXT"); medium(8, i); n24 = 0;
        e = schreib(h, 5000); okz("offene Datei, Datentraeger getauscht: Schreiben abgewiesen", e == 34, e);
        { unsigned k; e = _dos_read(h2, b2, 10, &k); } okz("offene Datei: Lesen abgewiesen", e == 34, e);
        ok("neuer Datentraeger lesbar", text(8)); medium(0, 0); ok("zurueckgetauscht: alter Inhalt", text(0)); e = schreib(h, 100); okz("altes Handle bleibt ungueltig", e == 34, e); zu(h); zu(h2);
    }
    h = neu("F:\\MITTEN.BIN"); t2f(4, 0, 100, 8); e = schreib(h, 100000UL); okz("Tausch mitten im Schreiben", e == 34, e); zu(h); ok("danach der andere lesbar", text(8));
    medium(3, 0); text(3); t2f(4, 0, 20, 8); ok("Tausch mitten im Lesen", !gleich("F:\\GROSS.BIN", 300000UL)); ok("danach der andere lesbar", text(8));
    /* Schreibschutz */
    medium(0x0108, 0); n24 = 0; h = neu("F:\\VERBOT.TXT"); e = h < 0 ? dosda : schreib(h, 10); if (h >= 0) zu(h); okz("schreibgeschuetzt: Anlegen", e == 19 && n24, e);
    n24 = 0; e = unlink("F:\\HALLO.TXT"); ok("schreibgeschuetzt: Loeschen", e != 0 && n24 && text(8)); medium(1, 0); ok("nichts davon auf dem naechsten", text(1) && finde("F:\\VERBOT.TXT") != 0);
    /* lwleeren, leeren */
    a = leerz(); h = neu("F:\\LEER.BIN"); schreib(h, 3000); ok("vor lwleeren: Laenge steht nicht im Ordner", laenge("F:\\LEER.BIN") == 0); e = t2f(3, 0, 0, 0); okz("lwleeren", e == 0, e);
    ok("lwleeren traegt offene Dateien ein, ohne leeren()", laenge("F:\\LEER.BIN") == 3000 && leerz() == a); { unsigned w; e = _dos_write(h, buf + 3000, 1000, &w); e |= zu(h); } a = leerz() - a; okz("Schliessen leert den Schreibcache", !e && a >= 1, a);
    ok("nach dem letzten Leeren schreibt niemand mehr", nachz() == 0); okz("nicht mehr Leerbefehle als noetig: Daten und FAT, Eintrag, Ende", a <= 3, a);
    a = leerz(); h = neu("F:\\LEER.BIN"); schreib(h, 4000); e = zu(h); a = leerz() - a; okz("Ueberschreiben: hoechstens einer mehr fuer das Freigeben, danach kein Schreiben", !e && a >= 1 && a <= 4 && nachz() == 0, a);
    ok("Inhalt danach", gleich("F:\\LEER.BIN", 4000)); a = leerz(); gleich("F:\\LEER.BIN", 4000); ok("Lesen leert nicht", leerz() == a);
    t2f(8, 1, 0, 0); h = neu("F:\\L1.BIN"); schreib(h, 10); ok("leeren() unbekannt (1): kein Fehler", !zu(h)); t2f(8, 4, 0, 0); n24 = 0; h = neu("F:\\L2.BIN"); schreib(h, 10); e = zu(h); okz("leeren() scheitert (4): Fehler beim Schliessen", e != 0 && n24, e); t2f(8, 0, 0, 0);
    /* roh und unformatiert */
    medium(7, 0); n24 = 0; ok("unformatiert: Suchen scheitert", finde("F:\\*.*") != 0); ok("unformatiert: INT 25h liest", !absolut(0) && !absolut(4095)); ok("INT 25h hinter dem Ende", absolut(4096) != 0);
    medium(0, 0); ok("Partition: INT 25h Sektor 0 ist der Bootsektor", !absolut(0) && b2[510] == 0x55 && *(u16 *)(b2 + 11) == 512); ok("hinter der Partition", absolut(40257UL) != 0 && !absolut(40256UL));
    /* INT 2Fh und luft */
    r.x.ax = 0xD703; r.x.si = FP_OFF("A:\\U\\USB.K32 /L:H"); int86(0x2F, &r, &r); ok("dieselbe Datei noch einmal: Fehler 5", r.x.cflag && r.x.ax == 5);
    r.x.ax = 0xD703; r.x.si = FP_OFF("A:\\U\\ZWEI.K32 /L:H"); int86(0x2F, &r, &r); ok("zweites Laden scheitert (INT 2Fh belegt), Laufwerk H: wieder weg", r.x.cflag && ioctl(8, 8, 0) == -15 && t2f(0, 0, 0, 0) == 0x5457 && text(0));
    memset(b2, 0, 16); segread(&sg); sg.es = sg.ds; r.x.ax = 0xDE06; r.x.dx = FP_OFF("ABC"); r.x.si = FP_OFF("Xy"); r.x.di = FP_OFF(b2); int86x(0x2F, &r, &r, &sg); ok("INT 2Fh: Zeiger", !r.x.cflag && r.x.ax == 'X' && !strcmp((char *)b2, "BCD"));
    ok("INT 2Fh: CF aus dem Treiber", t2f(0x55, 0, 0, 0) == -1 && r.x.ax == 1);
    alt1c = _dos_getvect(0x1C); _dos_setvect(0x1C, neu1c); ticks = belegt = abgewiesen = 0; t2f(7, 1000, 0, 0); a = ticks;
    okz("luft(1 s): der Takt laeuft weiter", a >= 17 && a < 30, a); okz("InDOS dabei gesetzt", belegt >= 17, belegt); okz("INT 2Fh von innen abgewiesen", abgewiesen >= 17, abgewiesen); ok("InDOS danach 0", !*indos);
    t2f(5, 60, 0, 0); medium(3, 0); ticks = belegt = abgewiesen = 0; ok("langsames Laufwerk: Inhalt", text(3) && gleich("F:\\KLEIN.BIN", 777)); okz("Takt laeuft im Treiber weiter", ticks > 2 && belegt > 2 && abgewiesen, ticks); t2f(5, 0, 0, 0);
    _dos_setvect(0x1C, alt1c); aus("WECHSEL ENDE\r\n"); schutz(); aus("DPMI ENDE\r\n"); r.x.ax = 0x4C00; intdos(&r, &r); return 0;
}
