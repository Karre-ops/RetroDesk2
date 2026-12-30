/* USBTEST.C - Testprogramm fuer test/usbk32.sh: USB-Speicher am DOS-freien Kern mit USB.K32, Laufwerke F: und G:. GPL v2 oder spaeter.
 * Meldet auf COM1; bei "HOST: AN x", "HOST: WEG x" steckt das Skript den Speicher x an oder ab und drueckt eine Taste. */
#include <dos.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#include <bios.h>
#include <conio.h>
#include <direct.h>
#include <errno.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
static u8 buf[8192], b2[8192], info[40]; static int n24; static u16 dosf; static union REGS r; static struct SREGS sg;
#define TAKT (*(volatile u32 __far *)MK_FP(0x40, 0x6C))
static void aus(const char *s) { for (; *s; s++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *s); } }
static void zahl(u32 v) { static char t[12]; ultoa(v, t, 10); aus(t); }
static void ok(const char *s, int gut) { aus(gut ? "ok     " : "FEHLER "); aus(s); aus("\r\n"); }
static void okz(const char *s, int gut, u32 v) { aus(gut ? "ok     " : "FEHLER "); aus(s); aus(" ("); zahl(v); aus(")\r\n"); }
static void warte(u16 n) { u32 t = TAKT; while (TAKT - t < n) ; }
static void host(const char *s) { aus("HOST: "); aus(s); aus("\r\n"); _bios_keybrd(_KEYBRD_READ); warte(4); }
static int __far fehler24(unsigned a, unsigned b, unsigned __far *c) { (void)a; (void)b; (void)c; n24++; return _HARDERR_FAIL; }
static u16 d5(u8 al, u8 bl) { segread(&sg); sg.es = sg.ds; r.x.ax = 0xD500 | al; r.x.bx = bl; r.x.cx = 0; r.x.di = FP_OFF(info); int86x(0x2F, &r, &r, &sg); return r.x.ax & 0xFF; }
static u16 suche(void) { return d5(1, 0); }
static int neu(const char *n) { int h; return (dosf = _dos_creat(n, 0, &h)) != 0 ? -1 : h; }
static int auf(const char *n) { int h; return (dosf = _dos_open(n, 2, &h)) != 0 ? -1 : h; }
static int schreib(int h, u32 n) { unsigned w, k; int e; while (n) { k = n > 8192 ? 8192 : (unsigned)n; if ((e = _dos_write(h, buf, k, &w)) != 0) return e; if (w != k) return -1; n -= k; } return 0; }
static int gleich(const char *n, u32 l)
{
    unsigned k; int h = auf(n), g = 1; if (h < 0) return 0;
    while (l) { if (_dos_read(h, b2, 8192, &k) || !k || k > l || memcmp(b2, buf, k)) { g = 0; break; } l -= k; } _dos_close(h); return g;
}
static int text(char lw, char m)                  /* steckt in lw: der Speicher m? */
{
    static char n[] = "F:\\HALLO.TXT"; unsigned k; int h; n[0] = lw; if ((h = auf(n)) < 0) return 0;
    k = 0; _dos_read(h, b2, 64, &k); _dos_close(h); return k == 7 && !memcmp(b2, "STICK ", 6) && b2[6] == m;
}
static void nurlesen(int h, unsigned *e) { unsigned k; *e = _dos_read(h, b2, 10, &k); }
static int schlecht;
static void wo(char c, int e) { static char t[] = "  Schritt ?: "; if (!e) return; schlecht = 1; t[10] = c; aus(t); zahl((u32)(u16)e); aus(", INT 24h "); zahl(n24); aus(", Takt "); zahl(TAKT); aus("\r\n"); }   /* nennt den Schritt, der scheitert */
static void inhalt(char m)                        /* m ist gerade neu in F: */
{
    static char s[40] = "Speicher ?:"; int h, e; u16 i = d5(2, 0);
    s[9] = m; strcpy(s + 11, " D502h lesbar"); ok(s, !i && info[0] == 1 && info[1] == 5 && info[2] && *(u32 *)(info + 4) > 1000); strcpy(s + 11, " Inhalt"); ok(s, text('F', m)); n24 = 0;
    h = neu("F:\\GROSS.BIN"); e = dosf; if (!e) e = schreib(h, 300000UL); wo('a', e); e = _dos_close(h); wo('b', e); wo('c', mkdir("F:\\ORDNER") ? errno + 100 : 0);
    h = neu("F:\\ORDNER\\KLEIN.BIN"); e = dosf; if (!e) e = schreib(h, 777); wo('d', e); wo('e', _dos_close(h));
    h = neu("F:\\WEG.BIN"); e = dosf; if (!e) e = schreib(h, 50000UL); wo('f', e); wo('g', _dos_close(h)); wo('h', unlink("F:\\WEG.BIN") ? errno + 100 : 0);
    wo('i', n24); wo('j', !gleich("F:\\GROSS.BIN", 300000UL)); wo('k', !gleich("F:\\ORDNER\\KLEIN.BIN", 777)); wo('l', auf("F:\\WEG.BIN") >= 0);
    strcpy(s + 11, " schreiben, lesen, loeschen"); ok(s, !schlecht); schlecht = 0;
}
int main(void)
{
    static const char folge[] = "BLCDK"; static char z[] = "WEG ?"; int h, h2, e, i; unsigned k, m; u32 t;
    for (i = 0; i < 8192; i++) buf[i] = (u8)(i * 7 + (i >> 8)); _harderr(fehler24);
    ok("D500h: Kennung, Laufwerke F: und G:, noch nicht gesucht", d5(0, 0) == 0xFF && r.x.bx == 0x5552 && r.x.dx == 0x0205 && !(r.x.cx & 1));
    ok("vor der Suche nicht bereit", auf("F:\\HALLO.TXT") < 0 && n24 == 1); k = suche(); okz("Suche ohne Speicher", k == 0, k); d5(4, 0); okz("D504h: ein Controller", r.x.cx == 1 && info[3], info[0]);
    /* anstecken, offene Datei ueber eine neue Suche */
    host("AN A"); ok("angesteckt, noch nicht gesucht: nicht bereit", auf("F:\\HALLO.TXT") < 0); k = suche(); okz("Suche", k == 1, k); inhalt('A');
    h = neu("F:\\OFFEN.BIN"); e = schreib(h, 5000); k = suche(); okz("neue Suche bei offener Datei", !e && k == 1, k); e = _dos_write(h, buf + 5000, 3192, &m); okz("Handle gilt weiter", !e && m == 3192, e); ok("Laenge stimmt", !_dos_close(h) && gleich("F:\\OFFEN.BIN", 8192));
    /* abziehen und tauschen mit offenen Dateien */
    h = neu("F:\\REST.BIN"); schreib(h, 100); _dos_commit(h); h2 = auf("F:\\HALLO.TXT"); host("WEG A"); e = schreib(h, 5000); okz("abgezogen: Schreiben scheitert", e != 0, e); nurlesen(h2, &k); okz("abgezogen: Lesen scheitert", k != 0, k);
    host("AN B"); e = schreib(h, 5000); okz("anderer Speicher, nicht gesucht: Schreiben scheitert", e != 0, e); ok("und F: ist nicht bereit", auf("F:\\HALLO.TXT") < 0);
    k = suche(); okz("Suche findet den anderen", k == 1, k); e = schreib(h, 5000); okz("altes Handle ungueltig: Schreiben", e == 34, e); nurlesen(h2, &k); okz("altes Handle ungueltig: Lesen", k == 34, k); _dos_close(h); _dos_close(h2);
    /* alle Einteilungen */
    for (i = 0; folge[i]; i++) { if (i) { z[4] = folge[i - 1]; host(z); z[0] = 'A'; z[1] = 'N'; z[2] = ' '; z[3] = folge[i]; z[4] = 0; host(z); memcpy(z, "WEG ", 4); k = suche(); if (k != 1) okz("Suche", 0, k); } inhalt(folge[i]); }
    /* Schreibschutz */
    host("WEG K"); host("AN R"); suche(); ok("schreibgeschuetzt: lesbar", text('F', 'R')); n24 = 0; h = neu("F:\\VERBOT.TXT"); e = h < 0 ? dosf : schreib(h, 10); if (h >= 0) { m = _dos_close(h); if (!e) e = m; } okz("schreibgeschuetzt: Anlegen", e == 19 && n24, e);
    n24 = 0; e = unlink("F:\\HALLO.TXT"); ok("schreibgeschuetzt: Loeschen", e && n24 && text('F', 'R'));
    /* zwei Speicher, Auswerfen mit offener Datei; A zeigt, ob das Abziehen mit offener Datei etwas zerstoert hat */
    host("WEG R"); host("AN A"); suche(); ok("wieder da: Inhalt", text('F', 'A') && gleich("F:\\GROSS.BIN", 300000UL) && gleich("F:\\OFFEN.BIN", 8192)); host("AN K"); k = suche(); okz("zweiter Speicher dazu", k == 2, k);
    i = text('F', 'A') && text('G', 'K'); ok("der erste behaelt F:, der zweite ist G:", i);
    h = auf("G:\\GROSS.BIN"); h2 = neu("F:\\VONG.BIN"); for (e = 0;;) { unsigned w; if ((e = _dos_read(h, b2, 8192, &k)) != 0 || !k) break; if ((e = _dos_write(h2, b2, k, &w)) != 0 || w != k) { e |= 256; break; } } _dos_close(h); e |= _dos_close(h2); ok("von G: nach F: kopiert", !e && gleich("F:\\VONG.BIN", 300000UL));
    h = neu("F:\\AUSWURF.BIN"); e = schreib(h, 5000); k = d5(3, 0); okz("D503h: Auswerfen mit offener Datei", !e && !k, k); e = schreib(h, 100); okz("danach ist das Handle ungueltig", e != 0, e); _dos_close(h); ok("F: leer, G: geht weiter", !text('F', 'A') && text('G', 'K') && !d5(2, 0) && !info[2]);
    host("WEG A"); ok("G: auch nach dem Abziehen von F:", gleich("G:\\GROSS.BIN", 300000UL)); d5(3, 1); host("WEG K");
    /* mitten im Schreiben */
    host("AN M"); suche(); ok("Speicher M", text('F', 'M')); h = neu("F:\\LANG.BIN"); aus("HOST: MITTEN M\r\n"); t = TAKT;
    for (e = 0, i = 0; !e && TAKT - t < 400; i++) { if (i == 128) { i = 0; r.x.ax = 0x4200; r.x.bx = h; r.x.cx = r.x.dx = 0; intdos(&r, &r); } e = schreib(h, 8192); if (!e && !(i & 15)) e = _dos_commit(h); } t = TAKT - t; okz("mitten im Schreiben abgezogen: Fehler, kein Haenger, Takte", e != 0 && t < 400, t); _dos_close(h);
    _bios_keybrd(_KEYBRD_READ); host("AN K"); k = suche(); okz("danach geht ein anderer, wieder als G:", k == 1 && gleich("G:\\GROSS.BIN", 300000UL), k); ok("Auswerfen", !d5(3, 1));
    aus("USB ENDE\r\n"); return 0;
}
