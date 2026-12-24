/* VERLUST.C - Testprogramm fuer test/verlust.sh: Faelle, in denen ein DOS-Kern Daten verlieren koennte. GPL v2 oder spaeter.
 * Meldet auf COM1; bei "HOST: ..." tauscht das Skript die Diskette und drueckt eine Taste. */
#include <dos.h>
#include <io.h>
#include <fcntl.h>
#include <string.h>
#include <bios.h>
#include <conio.h>
#include <direct.h>
#include <stdio.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
static u8 buf[8192]; static int art24, n24;       /* art24: 3 = Fehler melden, 1 = Host fragen und wiederholen */
static struct { u32 s; u16 n; void __far *p; } pk;
static void aus(const char *s) { for (; *s; s++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *s); } }
static void ok(const char *s, int gut) { aus(gut ? "ok     " : "FEHLER "); aus(s); aus("\r\n"); }
static void host(const char *s) { aus("HOST: "); aus(s); aus("\r\n"); _bios_keybrd(_KEYBRD_READ); }
static int __far fehler24(unsigned a, unsigned b, unsigned __far *c)
{
    (void)a; (void)b; (void)c; n24++;
    if (art24 == 1) { art24 = 3; host("KLAPPE"); return _HARDERR_RETRY; }
    return _HARDERR_FAIL;
}
static int neu(const char *n) { int h; return _dos_creat(n, 0, &h) ? -1 : h; }
static int auf(const char *n) { int h; return _dos_open(n, 2, &h) ? -1 : h; }
static u32 schreib(int h, u32 n)
{
    u32 g = 0; unsigned k, w;
    while (n) { k = n > 8192 ? 8192 : (unsigned)n; if (_dos_write(h, buf, k, &w)) return 0xFFFFFFFFUL; g += w; if (w < k) break; n -= k; }
    return g;
}
static u32 springe(int h, long p, int art) { union REGS r; r.x.ax = 0x4200 | art; r.x.bx = h; r.x.cx = (u16)(p >> 16); r.x.dx = (u16)p; intdos(&r, &r); return (u32)r.x.dx << 16 | r.x.ax; }
static u32 laenge(const char *n) { struct find_t t; return _dos_findfirst(n, 0, &t) ? 0xFFFFFFFFUL : t.size; }
static u32 frei(int d) { struct diskfree_t t; if (_dos_getdiskfree(d, &t)) return 0; return t.avail_clusters; }
/* INT 25h/26h mit Paket: laesst die Flags auf dem Stapel */
extern int lies25(int d, void *pk);
#pragma aux lies25 = "push bp" "push si" "push di" "mov cx,0FFFFh" "int 25h" "sbb ax,ax" "pop cx" "pop di" "pop si" "pop bp" parm [ax] [bx] value [ax] modify [bx cx dx];
extern int schr26(int d, void *pk);
#pragma aux schr26 = "push bp" "push si" "push di" "mov cx,0FFFFh" "int 26h" "sbb ax,ax" "pop cx" "pop di" "pop si" "pop bp" parm [ax] [bx] value [ax] modify [bx cx dx];
static int absolut(int d, u32 s, int wr) { pk.s = s; pk.n = 1; pk.p = buf; return wr ? schr26(d, &pk) : lies25(d, &pk); }   /* 0 = gelungen */
static void muster(void) { int i; for (i = 0; i < 8192; i++) buf[i] = (u8)(i * 7 + (i >> 8)); }

int main(void)
{
    int a, b, i; unsigned w; u32 n; union REGS r; u16 t; static u8 k[32];
    muster(); _harderr(fehler24); art24 = 3;
    /* C: dieselbe Datei zweimal offen */
    a = neu("C:\\DOPP.BIN"); schreib(a, 10240); _dos_close(a); a = auf("C:\\DOPP.BIN"); b = auf("C:\\DOPP.BIN");
    springe(a, 0, 2); schreib(a, 102400UL); schreib(b, 1); _dos_close(a); _dos_close(b); ok("zweimal offen: Laenge bleibt 112640", laenge("C:\\DOPP.BIN") == 112640UL);
    a = auf("C:\\DOPP.BIN"); b = auf("C:\\DOPP.BIN"); springe(b, 50000L, 0); schreib(b, 1); _dos_write(a, buf, 0, &w);
    ok("gekuerzt: das andere Handle sieht Laenge 0", springe(b, 0, 2) == 0);
    schreib(b, 5000); _dos_close(b); _dos_close(a); ok("danach 5000 Bytes", laenge("C:\\DOPP.BIN") == 5000);
    /* offene Datei in einen anderen Ordner */
    mkdir("C:\\TMP"); mkdir("C:\\DATEN"); a = neu("C:\\TMP\\X"); schreib(a, 51200UL); ok("offene Datei verschoben", !rename("C:\\TMP\\X", "C:\\DATEN\\X"));
    b = neu("C:\\TMP\\Y"); _dos_close(b); schreib(a, 100); _dos_close(a);
    ok("verschobene Datei hat 51300 Bytes, die neue 0", laenge("C:\\DATEN\\X") == 51300UL && laenge("C:\\TMP\\Y") == 0);
    /* kurz vor 4 GB */
    n = frei(3); a = neu("C:\\WEIT.BIN"); springe(a, -128L, 2); ok("Schreiben kurz vor 4 GB: 0 Bytes", schreib(a, 128) == 0); _dos_close(a); ok("kein Cluster verloren", frei(3) == n);
    a = neu("C:\\LUECKE.BIN"); springe(a, 100000L, 0); schreib(a, 10); _dos_close(a); ok("Luecke von 100000 Bytes geht", laenge("C:\\LUECKE.BIN") == 100010UL);
    /* absolute Zugriffe: C: hat 40000 Sektoren, dahinter liegt D: */
    ok("INT 25h letzter Sektor von C:", !absolut(2, 39999UL, 0)); muster();
    ok("INT 25h dahinter abgelehnt", absolut(2, 40000UL, 0)); ok("INT 26h dahinter abgelehnt", absolut(2, 40000UL, 1));
    /* 1680h im Wechsel mit INT 16h */
    t = *(u16 __far *)MK_FP(0x40, 0x6C); for (i = 0; i < 40; i++) { _bios_keybrd(_KEYBRD_READY); r.x.ax = 0x1680; int86(0x2F, &r, &r); }
    ok("INT 2Fh/1680h haelt die Uhr nicht an", *(u16 __far *)MK_FP(0x40, 0x6C) != t);
    /* Diskette: Kennung lesen, danach stimmt die Einteilung noch */
    host("D1"); r.x.ax = 0x440D; r.x.bx = 1; r.x.cx = 0x0866; r.x.dx = (u16)k; intdos(&r, &r); ok("Kennung gelesen", !r.x.cflag);
    a = neu("A:\\NACH66.BIN"); schreib(a, 40000UL); _dos_close(a); ok("danach 40000 Bytes auf A:", laenge("A:\\NACH66.BIN") == 40000UL);
    /* schreibgeschuetzt, dann eine andere */
    host("D2"); n24 = 0; r.h.ah = 0x39; r.x.dx = (u16)"A:\\GESCH"; intdos(&r, &r); ok("MD auf schreibgeschuetzter Diskette meldet Fehler", r.x.cflag && n24);
    host("D3"); a = neu("A:\\GUT.BIN"); schreib(a, 20000); _dos_close(a); ok("naechste Diskette beschreibbar", laenge("A:\\GUT.BIN") == 20000);
    /* Wechsel bei offener Datei: dieselbe wieder da, dann eine andere */
    a = neu("A:\\OFFEN.BIN"); schreib(a, 3000); host("D3W"); ok("dieselbe Diskette wieder da: weiter", schreib(a, 3000) == 3000);
    ok("und schliessen", !_dos_close(a) && laenge("A:\\OFFEN.BIN") == 6000);
    a = auf("A:\\OFFEN.BIN"); springe(a, 0, 2); schreib(a, 3000); host("D4"); ok("andere Diskette: Schreiben abgelehnt", schreib(a, 3000) == 0xFFFFFFFFUL);
    ok("Schliessen meldet Fehler", _dos_close(a) != 0); ok("Dateien der neuen Diskette sichtbar", laenge("A:\\VIER.TXT") == 6);
    /* Klappe offen, INT 24h wiederholt */
    host("D5"); a = neu("A:\\KLAPPE.BIN"); schreib(a, 20000); host("LEER"); art24 = 1; n24 = 0; ok("Schliessen nach Wiederholen", !_dos_close(a));
    ok("INT 24h wurde gefragt", n24 > 0); ok("Laenge 20000", laenge("A:\\KLAPPE.BIN") == 20000);
    aus("VERLUST ENDE\r\n"); return 0;
}
