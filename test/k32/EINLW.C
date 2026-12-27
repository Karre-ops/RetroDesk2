/* Ein Diskettenlaufwerk, zwei Buchstaben: laeuft in test/einlw.sh. Zeilen "HOST: x" auf COM1 bitten den Host, Diskette x einzulegen und eine Taste zu druecken;
 * die Aufforderungen des Kerns liest der Host vom Schirm. */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <conio.h>
static union REGS r; static struct SREGS s; static char o[160]; static unsigned char b[20000]; static int gefragt, selbst, nummer;
static void ps(const char *z) { while (*z) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *z++); } }
static void ok(const char *t, int g) { ps(g ? "ok     " : "FEHLER "); ps(t); ps("\r\n"); }
static unsigned c21(unsigned ax, unsigned bx, unsigned cx, const void *dx) { segread(&s); s.es = s.ds; r.x.ax = ax; r.x.bx = bx; r.x.cx = cx; r.x.dx = (unsigned)dx; intdosx(&r, &r, &s); return r.x.cflag ? r.x.ax : 0; }
static void host(char c) { sprintf(o, "HOST: %c\r\n", c); ps(o); r.h.ah = 0; int86(0x16, &r, &r); }
static void (__interrupt __far *alt2f)(void);
static void __interrupt __far neu2f(union INTPACK q)
{
    if (q.x.ax == 0x4A00) { gefragt++; nummer = q.h.dh; if (selbst) { static const char z[] = "HOST: "; const char *p = z; _enable(); while (*p) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *p++); } outp(0x3F8, 'A' + nummer); while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, 13); while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, 10);
        __asm { mov ah, 0
          int 16h } q.x.cx = 0xFFFF; } return; }
    _chain_intr(alt2f);
}
typedef void (__interrupt __far *VEK)(void);
static void __interrupt __far i24(union INTPACK q) { q.h.al = 3; }
static void muster(long n, unsigned l) { unsigned i; for (i = 0; i < l; i++) b[i] = (unsigned char)((n + i) * 7 + ((n + i) >> 8)); }
static int stimmt(long n, unsigned l) { unsigned i; for (i = 0; i < l; i++) if (b[i] != (unsigned char)((n + i) * 7 + ((n + i) >> 8))) return 0; return 1; }
static int inhalt(const char *z, long soll) { int h; long n = 0; unsigned e, g; if (c21(0x3D00, 0, 0, z)) return 0; h = r.x.ax; for (;;) { e = c21(0x3F00, h, sizeof b, b); g = r.x.ax; if (e || !g) break; if (!stimmt(n, g)) { c21(0x3E00, h, 0, 0); return 0; } n += g; } c21(0x3E00, h, 0, 0); return n == soll; }
int main(void)
{
    int ha, hb, g; unsigned e; long n; alt2f = _dos_getvect(0x2F); _dos_setvect(0x2F, (VEK)neu2f); _dos_setvect(0x24, (VEK)i24); ps("\r\nEINLW START\r\n");
    e = c21(0x3C00, 0, 0, "A:\\VIEL.DAT"); ha = r.x.ax; for (n = 0; n < 60000L; n += 20000) { muster(n, 20000); if (!e) e = c21(0x4000, ha, 20000, b); } if (!e) e = c21(0x3E00, ha, 0, 0); ok("Quelle auf A: angelegt", !e);
    r.x.ax = 0x440E; r.x.bx = 1; intdos(&r, &r); ok("440Eh: A: gilt", r.h.al == 1);
    /* mehrere Wechsel mit offenen Dateien auf beiden Seiten; der Kern fragt */
    e = c21(0x3D00, 0, 0, "A:\\VIEL.DAT"); ha = r.x.ax; if (!e) e = c21(0x3C00, 0, 0, "B:\\VIEL.DAT"); hb = r.x.ax; ok("zwei Dateien offen", !e); g = gefragt;
    ok("0:504h steht auf B:", *(char __far *)MK_FP(0, 0x504) == 1); ok("INT 2Fh AX=4A00h kam mit Laufwerk B:", g == 1 && nummer == 1);
    for (n = 0; n < 60000L && !e; n += 20000) { memset(b, 0, sizeof b); e = c21(0x3F00, ha, 20000, b); if (!e && !stimmt(n, 20000)) e = 99; if (!e) e = c21(0x4000, hb, 20000, b); }
    sprintf(o, "Kopieren mit offenen Dateien ueber mehrere Wechsel (Fehler %u, %d Aufforderungen)", e, gefragt); ok(o, !e && gefragt == 7);
    e = c21(0x3E00, hb, 0, 0); ok("Ziel geschlossen", !e); e = c21(0x3E00, ha, 0, 0); ok("Quelle geschlossen", !e);
    ok("Ziel auf B: stimmt", inhalt("B:\\VIEL.DAT", 60000L)); e = c21(0x4100, 0, 0, "B:\\LOESCH.TXT"); ok("Loeschen auf B:", !e);
    ok("Quelle auf A: stimmt", inhalt("A:\\VIEL.DAT", 60000L)); e = c21(0x3D00, 0, 0, "A:\\LOESCH.TXT"); ok("Datei gleichen Namens auf A: ist noch da", !e); c21(0x3E00, r.x.ax, 0, 0);
    /* Programm fragt ueber INT 2Fh selbst: kein Text des Kerns */
    selbst = 1; e = c21(0x3C00, 0, 0, "B:\\SELBST.TXT"); ha = r.x.ax; if (!e) e = c21(0x4000, ha, 10, b); if (!e) e = c21(0x3E00, ha, 0, 0); ok("INT 2Fh beantwortet: Datei auf B: angelegt", !e); selbst = 0;
    /* 440Fh: das Programm hat gefragt */
    g = gefragt; host('A'); r.x.ax = 0x440F; r.x.bx = 1; intdos(&r, &r); e = c21(0x3C00, 0, 0, "A:\\NACH440F.TXT"); ha = r.x.ax; c21(0x3E00, ha, 0, 0); ok("nach 440Fh ohne weitere Frage", !e && g == gefragt && r.h.al != 2);
    e = c21(0x3D00, 0, 0, "A:\\VIEL.DAT"); ha = r.x.ax; host('B'); r.x.ax = 0x440F; r.x.bx = 2; intdos(&r, &r); e = c21(0x3D00, 0, 0, "B:\\VIEL.DAT"); hb = r.x.ax; ok("mit 440Fh nach B:, Datei auf A: bleibt offen", !e && g == gefragt);
    host('A'); r.x.ax = 0x440F; r.x.bx = 1; intdos(&r, &r); e = c21(0x3F00, ha, 20000, b); ok("mit 440Fh zurueck, Lesen aus dem offenen Handle", !e && r.x.ax == 20000 && stimmt(0, 20000) && g == gefragt);
    host('C'); r.x.ax = 0x440F; r.x.bx = 2; intdos(&r, &r); e = c21(0x3F00, hb, 20000, b); sprintf(o, "440Fh mit falscher Diskette: Fehler %u, nichts gelesen", e); ok(o, e == 21 && g == gefragt);
    host('B'); e = c21(0x3F00, hb, 20000, b); ok("danach die richtige", !e && stimmt(0, 20000)); c21(0x3E00, hb, 0, 0); c21(0x3E00, ha, 0, 0);
    /* jetzt gilt A: oder B:, zurueck zur Startdiskette */
    r.x.ax = 0x440E; r.x.bx = 1; intdos(&r, &r); if (r.h.al != 1) { host('A'); r.x.ax = 0x440F; r.x.bx = 1; intdos(&r, &r); }
    _dos_setvect(0x2F, alt2f); ps("EINLW ENDE\r\n"); return 0;
}
