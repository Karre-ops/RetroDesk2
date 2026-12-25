/* TSRPROBE.C - Testprogramm fuer test/tsr13.sh (mit TSR13.COM im Hintergrund) und test/platten.sh. GPL v2 oder spaeter.
 *   TSRPROBE T Sektor    Sektor: LBA von C:\KLEIN.DAT          TSRPROBE P K S K S ...    je Platte ab 80h Koepfe und Sektoren je Spur */
#include <dos.h>
#include <io.h>
#include <fcntl.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <direct.h>
#include <conio.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
typedef struct { volatile u8 b1a, b8; volatile u16 vers, indos, abgew, gelang, n13, n1a, frei; u32 ziel; u8 neu[512], puffer[512]; } BLOCK;
static u8 buf[8192]; static char t[120]; static BLOCK __far *b;
static void aus(const char *s) { for (; *s; s++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *s); } }
static void ok(const char *s, int gut) { aus(gut ? "ok     " : "FEHLER "); aus(s); aus("\r\n"); }
static int __far fehler24(unsigned a, unsigned c, unsigned __far *d) { (void)a; (void)c; (void)d; return _HARDERR_FAIL; }
static u32 laenge(const char *n) { struct find_t f; return _dos_findfirst(n, _A_SUBDIR, &f) ? 0xFFFFFFFFUL : f.size; }
static int kopie(const char *q, const char *z)
{
    int h, g, e = 0; unsigned n, w; if (_dos_open(q, 0, &h)) return 1; if (_dos_creat(z, 0, &g)) return 2;
    do { if (_dos_read(h, buf, 8192, &n)) e = 3; else if (n && (_dos_write(g, buf, n, &w) || n != w)) e = 4; } while (n && !e);
    _dos_close(h); return _dos_close(g) ? 5 : e;
}
static int lies(const char *n) { int h; unsigned w; if (_dos_open(n, 0, &h)) return -1; if (_dos_read(h, buf, 512, &w)) w = 0; _dos_close(h); return w; }
static void warte(int n) { u16 a = *(u16 __far *)MK_FP(0x40, 0x6C); while (*(u16 __far *)MK_FP(0x40, 0x6C) - a < n) ; }
static void takt(u16 n) { _disable(); outp(0x43, 0x36); outp(0x40, n & 255); outp(0x40, n >> 8); _enable(); }   /* 0 = 18,2 Hz */
static void uhr(const char *was) { sprintf(t, "%s: die Uhr wurde dabei gelesen", was); ok(t, b->n1a != 0); b->n1a = 0; b->b1a = 0; }
static void tsr(u32 ziel)
{
    int h, i, e; unsigned w; memset(buf, 'x', 8192); b = (BLOCK __far *)_dos_getvect(0x61);
    /* F4: waehrend der Zeitabfrage schreibt jemand per INT 13h */
    _dos_open("C:\\ANHANG.DAT", 2, &h); lseek(h, 0, 2); _dos_write(h, buf, 500, &w); b->b1a = 1; e = _dos_close(h);
    uhr("Schliessen"); ok("Schliessen: Laenge 1500", !e && laenge("C:\\ANHANG.DAT") == 1500);
    b->b1a = 1; e = _dos_creat("C:\\NEU.DAT", 0, &h); uhr("Anlegen"); _dos_write(h, buf, 700, &w); e |= _dos_close(h); ok("Anlegen: Laenge 700", !e && laenge("C:\\NEU.DAT") == 700);
    b->b1a = 1; e = mkdir("C:\\ORDNER"); uhr("Ordner"); ok("Ordner angelegt", !e && laenge("C:\\ORDNER") == 0); e = _dos_creat("C:\\ORDNER\\X.DAT", 0, &h); _dos_write(h, buf, 900, &w); ok("Datei darin", !e && !_dos_close(h) && laenge("C:\\ORDNER\\X.DAT") == 900);
    /* F19: aus INT 8 ein Schreiben auf C:, waehrend der Kern eine Diskette liest */
    lies("C:\\KLEIN.DAT"); ok("vorher alter Inhalt", buf[0] == 'A'); _fmemset(b->neu, 'N', 512); b->ziel = ziel; b->vers = b->indos = b->abgew = b->gelang = 0; b->b8 = 1; takt(2386);
    e = kopie("A:\\GROSS1.DAT", "NUL"); if (b->b8) b->b8 = 3; sprintf(t, "GROSS1.DAT gelesen (%d)", e); ok(t, !e); for (i = 0; i < 40 && b->b8; i++) warte(1);
    sprintf(t, "info   %u Versuche, %u waehrend DOS, %u abgewiesen, %u gelungen\r\n", b->vers, b->indos, b->abgew, b->gelang); aus(t);
    ok("Schreiben aus INT 8 gelungen, der erste Versuch kam waehrend DOS", b->gelang == 1 && b->indos); lies("C:\\KLEIN.DAT"); ok("KLEIN.DAT zeigt den neuen Inhalt", buf[0] == 'N' && buf[511] == 'N');
    /* Dauerfeuer aus INT 8 waehrend Kopien in beide Richtungen */
    b->vers = b->indos = b->abgew = b->gelang = 0; b->b8 = 2; e = kopie("A:\\GROSS2.DAT", "C:\\KOPIE.DAT"); e = e * 10 + kopie("C:\\KOPIE.DAT", "A:\\ZURUECK.DAT"); e = e * 10 + kopie("C:\\KOPIE.DAT", "C:\\ORDNER\\DRITTE.DAT"); b->b8 = 0; takt(0);
    sprintf(t, "info   %u Versuche, %u waehrend DOS, %u abgewiesen, %u gelungen, %u INT 13h durchgereicht\r\n", b->vers, b->indos, b->abgew, b->gelang, b->n13); aus(t);
    sprintf(t, "drei Kopien bei Dauerfeuer (%d)", e); ok(t, !e);
}
static void platten(int n, char **a)              /* CHS 1/0/1 mit der wirklichen Einteilung schreiben, wie ein Programm, das sie aus der Partitionstabelle hat */
{
    int d, k, s, z; union REGS r; struct SREGS g; segread(&g);
    for (d = 0; d < n; d++) {
        k = atoi(a[d * 2]); s = atoi(a[d * 2 + 1]); r.x.ax = 0x0800; r.x.dx = 0x80 | d; r.x.di = 0; int86(0x13, &r, &r);
        sprintf(t, "Platte %d: %d Koepfe, %d Sektoren (gemeldet %d, %d)", d + 1, k, s, r.h.dh + 1, r.h.cl & 63); ok(t, !r.x.cflag && r.h.dh + 1 == k && (r.h.cl & 63) == s);
        sprintf((char *)buf, "PLATTE%d", d + 1); segread(&g); r.x.ax = 0x0301; r.x.bx = (u16)buf; r.x.cx = 0x0101; r.x.dx = 0x80 | d; g.es = g.ds; z = int86x(0x13, &r, &r, &g); (void)z; sprintf(t, "Platte %d: Schreiben meldet Erfolg", d + 1); ok(t, !r.x.cflag);
        r.x.ax = 0x0D00; r.x.dx = 0x80 | d; int86(0x13, &r, &r);
    }
}
int main(int n, char **a)
{
    _harderr(fehler24); if (n > 2 && a[1][0] == 'T') tsr(atol(a[2])); else if (n > 3) platten((n - 2) / 2, a + 2);
    aus("PROBE ENDE\r\n"); return 0;
}
