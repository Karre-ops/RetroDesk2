/* TREIB32.C - Testprogramm zu test/treiber32.sh: Treiberschicht des Kerns. Ergebnisse auf COM1. Aufruf mit einem Buchstaben, siehe main(). GPL v2 oder spaeter. */
#include <dos.h>
#include <conio.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <process.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
static union REGS r; static struct SREGS s; static u8 buf[32768], bild[1600]; static char o[160]; static u8 __far *indos;
#define TAKT (*(volatile u32 __far *)MK_FP(0x40, 0x6C))
#ifdef ORT                                         /* echter Rechner: -dORT="C:\\A2\\", Ausgabe nach stdout, laedt TESTE.K32 selbst */
static void aus(const char *z) { unsigned n; _dos_write(1, z, strlen(z), &n); }
#else
#define ORT "A:\\"
static void aus(const char *z) { for (; *z; z++) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *z); } }
#endif
static void ok(const char *t, int g) { aus(g ? "ok     " : "FEHLER "); aus(t); aus("\r\n"); }
static void okz(const char *t, int g, u32 a, u32 b) { sprintf(o, "%s (%lu, %lu)", t, a, b); ok(o, g); }
static void wert(const char *t, long v) { sprintf(o, "%s = %ld\r\n", t, v); aus(o); }
static u16 de(u8 al) { r.x.ax = 0xDE00 | al; int86(0x2F, &r, &r); return r.x.ax; }
static u16 d7(u8 al, const void *ds, void *es, u16 bx, u16 cx) { segread(&s); s.es = s.ds; r.x.ax = 0xD700 | al; r.x.bx = bx; r.x.cx = cx; r.x.si = FP_OFF(ds); r.x.di = FP_OFF(es); int86x(0x2F, &r, &r, &s); return r.x.ax; }
static void pause(u16 t) { u32 a = TAKT; while (TAKT - a < t) ; }
static u16 rtc(u8 x) { u8 v; do { outp(0x70, 10); } while (inp(0x71) & 0x80); outp(0x70, x); v = (u8)inp(0x71); return (u16)((v >> 4) * 10 + (v & 15)); }
static u32 sek1(void) { return rtc(4) * 3600UL + rtc(2) * 60 + rtc(0); }
static u32 sek(void) { u32 a, b = sek1(); do { a = b; b = sek1(); } while (a != b); return a; }   /* sonst verfaelscht ein Minutenwechsel mitten im Lesen */
static void taste(void) { while (kbhit()) getch(); getch(); }

/* ---- a: Vertrag ---- */
static volatile u16 n3;
static void __interrupt __far isr3(void) { n3++; outp(0x20, 0x20); }
static void irq3(u16 n) { while (n--) { outp(0x2F9, 2); outp(0x2F9, 0); } }   /* COM2 meldet "Sender leer" */
static void api(void)
{
    u16 a, b, e; u32 v, n; void (__interrupt __far *alt)(void); static u8 info[32]; int h;
    ok("Testtreiber da", de(0) == 0x5445); a = r.x.bx; b = r.x.cx; pause(182); de(0); a = r.x.bx - a; b = r.x.cx - b;
    okz("Zeitgeberdienst: 55 ms und 1 s in 10 s", a >= 175 && a <= 190 && b >= 8 && b <= 10, a, b);
    ok("Zeitgeberdienst abgemeldet", !de(5)); de(0); b = r.x.cx; pause(40); de(0); ok("er ruft nicht mehr, der andere weiter", r.x.cx == b && r.x.bx > a);
    d7(1, "", info, 0, 0); v = *(u32 *)(info + 4); e = de(1); okz("ISA-Puffer bis 64 KB, keine 64-KB-Grenze darin", !e, e, 0); e = de(2); okz("DMA nie begonnen: ganze Laenge fehlt, auch bei 64 KB", !e, e, 0);
    d7(1, "", info, 0, 0); n = *(u32 *)(info + 4); okz("Speicher wieder frei", v == n, v, n);
    outp(0x2FB, 3); outp(0x2FC, 8); outp(0x2F9, 0); ok("Leitung 3 angemeldet", de(3) != 0); irq3(1100); de(0); a = r.x.dx; okz("niemand quittiert: nach 1000 gesperrt", a == 1000 && inp(0x21) & 8, a, inp(0x21));
    alt = _dos_getvect(0x0B); _dos_setvect(0x0B, isr3); outp(0x21, inp(0x21) & ~8); pause(2); a = n3; irq3(10); okz("spaeter eingehaengtes Programm bekommt seine Interrupts", a <= 1 && n3 - a == 10, n3 - a, a);   /* einer kann seit dem Sperren im Interruptbaustein stehen */
    outp(0x21, inp(0x21) | 8); _dos_setvect(0x0B, alt); de(4);
    e = d7(3, "A:\\TESTE.K32", info, 0, 0); okz("zweites Laden abgelehnt", r.x.cflag && e == 5, e, 0);
    ++*indos; e = d7(3, "A:\\K0.K32", info, 0, 0); --*indos; okz("Laden, waehrend DOS beschaeftigt ist, abgelehnt", r.x.cflag && e == 21, e, 0);
    for (h = 1; h <= 6; h++) { sprintf(o, "A:\\K%d.K32", h); e = d7(3, o, info, 0, 0); sprintf(o, "beschaedigte Treiberdatei %d abgelehnt", h); { static char t[60]; strcpy(t, o); okz(t, r.x.cflag && e == 11, e, 0); } }
    e = d7(3, "A:\\K0.K32", info, 0, 0); okz("dieselbe Datei unbeschaedigt: gestartet, INT 2Fh belegt", r.x.cflag && e == 31, e, 0);
}
/* ---- z: Uhr, Nacharbeit, Zeitgeber, kleine Stuecke (Fassung 1.3) ---- */
static u32 z[16]; static u16 neu(u8 al) { segread(&s); s.es = s.ds; r.x.ax = 0xDE00 | al; r.x.di = FP_OFF(z); int86x(0x2F, &r, &r, &s); return r.x.cflag; }
static void pitw(u8 m, u16 t) { _disable(); outp(0x43, m); outp(0x40, t & 255); outp(0x40, t >> 8); _enable(); }
static void (__interrupt __far *alt8)(void); static volatile u32 n8; static u16 je8, z8, stumm8;
static void __interrupt __far neu8(void) { n8++; if (!stumm8 && ++z8 >= je8) { z8 = 0; _chain_intr(alt8); } outp(0x20, 0x20); }
static void gegenrtc(const char *t, u16 sekunden)  /* Uhr des Kerns gegen die Echtzeituhr */
{
    u32 a, m, n, lese = 0; n = sek(); while ((a = sek()) == n) ; neu(0x10); m = z[0]; while (sek() - a < sekunden) if (!(++lese & 7)) { outp(0x43, 0); inp(0x40); inp(0x40); } neu(0x10); n = z[0] - m;
    okz(t, n > sekunden * 990UL && n < sekunden * 1010UL, n, sekunden * 1000UL);
}
static void zeiten(void)
{
    u16 i; u32 m, n; static u8 info[32]; if (neu(0x10)) { ok("Dienste der Fassung 1.3", 0); return; }
    z[1] = 0; neu(0x11); okz("Uhr laeuft nie rueckwaerts, 20000 Mal gelesen", !z[0], z[0], z[1]);
    gegenrtc("Uhr gegen Echtzeituhr, BIOS-Takt", 5);
    alt8 = _dos_getvect(8); je8 = 8; _dos_setvect(8, neu8); pitw(0x34, 8192); gegenrtc("Uhr, Zeitgeber auf 145,6 Hz, Art 2", 5); neu(0x11); ok("dabei nie rueckwaerts", !z[0]);
    pitw(0x36, 8192); gegenrtc("Uhr, Zeitgeber auf 145,6 Hz, Art 3", 5); neu(0x11); ok("dabei nie rueckwaerts", !z[0]);
    je8 = 55; pitw(0x36, 1193); gegenrtc("Uhr, Zeitgeber auf 1000 Hz", 5);
    outp(0x40, 2386 & 255); outp(0x40, 2386 >> 8); je8 = 27; gegenrtc("Uhr, neuer Teiler ohne Steuerwort", 5);
    stumm8 = 1; gegenrtc("Uhr, Programm haelt die BIOS-Uhr an", 5); neu(0x11); ok("dabei nie rueckwaerts", !z[0]); stumm8 = 0;
    pitw(0x36, 0); _dos_setvect(8, alt8); gegenrtc("Uhr, wieder BIOS-Takt", 5);
    memset(z, 0, sizeof z); neu(0x12); okz("Nacharbeit laeuft nach dem IRQ, nie verschachtelt", z[0] >= 40 && z[1] == 1, z[0], z[1]); okz("darin sind Interrupts offen, der IRQ kommt hinein", z[2] == z[0] && z[3] && !z[4], z[3], z[4]); ok("eigener Stapel", !z[5]);
    neu(0x13); okz("einreihen ausserhalb eines IRQ: sofort", z[0] == 1, z[0], 0); okz("aufgehalten, auch geschachtelt, doppelt einreihen abgelehnt", z[2] == 1 && z[3] == 1 && z[4] == 2, z[3], z[4]); okz("herausgenommen: kommt nicht mehr", z[5] == 1 && z[6] == 2, z[5], z[6]);
    neu(0x14); ok("Zeitgeber geloescht, bevor er kam", z[0] == 1 && z[1] == 0); pause(37); neu(0x15); okz("einmal nach 500 ms, nie zu frueh, hoechstens einen Takt zu spaet (us)", z[0] >= 500000UL && z[0] < 560000UL, z[0], 0); okz("alle 100 ms, loescht sich selbst beim zehnten Mal", z[1] == 10, z[1], 0);
    okz("stellt sich viermal selbst neu", z[2] == 5, z[2], 0); okz("Kontexte richtig, Geloeschter kam nicht", !z[3] && !z[4] && !z[5], z[3], z[4]);
    d7(1, "", info, 0, 0); m = *(u32 *)(info + 4); neu(0x16); okz("kleine Stuecke: genullt, ausgerichtet, ohne Ueberschneidung", !z[0], z[0], 0); d7(1, "", info, 0, 0); n = *(u32 *)(info + 4); okz("Speicher wieder frei", m == n, m, n);
    neu(0x17); okz("wer sich ewig einreiht, blockiert nichts", z[0] == 1 && z[1] > 5 && z[1] < 5000 && z[2] == 1, z[1], z[2]);
    for (i = 0; i < 3; i++) { d7(3, ORT "TESTF.K32 F", info, 0, 0); if (r.x.ax != 31) break; } okz("Treiber mit laufendem Zeitgeber und Nacharbeit scheitert dreimal", i == 3, i, r.x.ax); pause(20);
    d7(1, "", info, 0, 0); n = *(u32 *)(info + 4); okz("danach Speicher wie vorher", m == n, m, n); neu(0x13); ok("Nacharbeit danach nicht mehr aufgehalten", z[0] == 1);
}
/* ---- b: Besitzliste (Fassung 1.4); NE2000.K32 ist geladen ---- */
static struct { u16 art, flags; u32 ab, n; u16 wer, frei; char name[16]; } be;
static u16 bs(u8 al, u16 art, u32 ab, u32 n, const char *wer) { memset(&be, 0, sizeof be); be.art = art; be.ab = ab; be.n = n; strcpy(be.name, wer); return d7(al, "", &be, 0, 0); }
static u16 tn(u8 al, u16 art, u16 ab, u16 n) { r.x.ax = 0xDE00 | al; r.x.cx = art; r.x.bx = ab; r.x.dx = n; int86(0x2F, &r, &r); return r.x.ax; }   /* der Testtreiber */
static void besitz(void)
{
    u16 e, i, k = 0, ne = 0; d7(0, "", &be, 0, 0); ok("Kern meldet die Besitzliste", r.x.ax == 0x5244 && r.x.cx & 0x20);
    e = tn(0x20, 0, 0, 0); okz("nehmen, geben, Ueberschneidung, Rechner, Unsinn", !e, e, 0);
    e = tn(0x21, 1, 0x310, 4); okz("Port der NE2000 fuer den Testtreiber abgelehnt", e == 1, e, 0);
    e = bs(0x20, 1, 0x300, 32, "PROG"); okz("und fuer ein Programm, mit Namen", e == 5 && !strcmp(be.name, "NE2000.K32"), e, be.wer);
    e = bs(0x20, 1, 0x2C0, 8, "PROG"); i = tn(0x21, 1, 0x2C4, 1); okz("was ein Programm hat, bekommt kein Treiber", !e && i == 1, e, i);
    e = bs(0x21, 1, 0x300, 0, ""); i = bs(0x21, 1, 0x2C0, 0, ""); okz("nur Eigenes laesst sich zurueckgeben", e == 18 && !i, e, i);
    e = tn(0x21, 1, 0x2C4, 1); i = tn(0x22, 1, 0x2C4, 0); okz("zurueckgegeben: der Treiber bekommt es", !e && !i, e, i);
    e = bs(0x20, 2, 5, 1, "PROG"); i = bs(0x20, 2, 3, 1, "PROG"); okz("Leitung: 5 frei, 3 gehoert der NE2000", !e && i == 5 && !strcmp(be.name, "NE2000.K32"), e, i); bs(0x21, 2, 5, 0, "");
    e = bs(0x20, 3, 1, 1, "PROG"); i = tn(0x23, 0, 0, 0); okz("DMA-Kanal des Programms: dmaan abgelehnt", !e && i == 1, e, i); bs(0x21, 3, 1, 0, "");
    e = tn(0x23, 0, 0, 0); i = bs(0x20, 3, 1, 1, "PROG"); okz("dmaan nimmt den Kanal", !e && i == 5 && !strcmp(be.name, "TESTE.K32"), e, i); tn(0x24, 0, 0, 0); e = bs(0x20, 3, 1, 1, "PROG"); okz("dmaaus gibt ihn zurueck", !e, e, 0);
    e = d7(3, ORT "TESTF.K32 F", &be, 0, 0); i = bs(0x20, 1, 0x2D0, 8, "PROG"); okz("gescheiterter Treiberstart hinterlaesst nichts", e == 31 && !i, e, i);
    e = spawnl(P_WAIT, ORT "TREIB32.EXE", "TREIB32", "B", NULL); i = bs(0x20, 1, 0x2E0, 8, "PROG"); okz("Programm zu Ende: seine Eintraege sind weg", e == 7 && !i, e, i);
    for (i = 0; !d7(0x22, "", &be, i, 0) && i < 200; i++) { if (!strcmp(be.name, "PROG")) k++; if (!strcmp(be.name, "NE2000.K32") && be.wer && be.wer <= 16) ne++; } okz("Liste lesen: NE2000 mit Ports und Leitung, das Programm mit dreien", ne == 2 && k == 3 && r.x.ax == 18, ne, k);
}
/* ---- f: Faeden, Wecken, Sperren (Fassung 1.5). d: Dauerlauf mit Dateien daneben ---- */
static u32 xms(void) { static u8 info[32]; d7(1, "", info, 0, 0); return *(u32 *)(info + 4); }
static void rechne(u16 t) { u32 a = TAKT; volatile u16 x = 0; while (TAKT - a < t) x++; }   /* kein INT, kein Port */
static void ruhe(u16 t) { u32 a = TAKT; while (TAKT - a < t) { r.x.ax = 0x1680; int86(0x2F, &r, &r); } }   /* Leerlauf */
static void (__interrupt __far *alt1cf)(void); static u16 nf;
static void __interrupt __far ende1c(void) { if (++nf == 5) { _dos_setvect(0x1C, alt1cf); _asm { mov ax, 4C07h
        int 21h } } _chain_intr(alt1cf); }
static void faeden(void)
{
    u32 a, b; u16 e;
    if (de(0) != 0x5445) d7(3, ORT "TESTE.K32", buf, 0, 0);
    if (neu(0x30)) { ok("Dienste der Fassung 1.5", 0); return; }
    okz("Faden wartet, fuenfmal geweckt: fuenf Durchgaenge, nicht im Wecken selbst", !z[0] && !z[1] && !z[2] && z[3] == 5, z[2], z[3]); okz("darin Interrupts offen, eigener Stapel", z[4] == 5 && !z[5], z[4], z[5]);
    neu(0x31); okz("aus dem IRQ geweckt, Faden danach zu Ende", z[0] == 6 && z[1] == 1, z[0], z[1]); wert("us vom IRQ zum Faden", z[2]);
    neu(0x32); rechne(12); neu(0x33); okz("harre mit Frist 300 ms, waehrend das Programm rechnet", z[0] == 1 && !z[1] && z[2] >= 300000UL && z[2] < 420000UL, z[1], z[2]);
    neu(0x34); okz("Sperre: genommen, kein zweites Mal, vom Faden belegt", z[0] == 1 && !z[1] && !z[2], z[1], z[2]); okz("und nach dem Freigeben bekommen", z[3] == 1 && z[4] >= 5 && z[4] < 300 && z[6] == 1 && !z[5], z[3], z[4]);
    neu(0x35); ruhe(110); neu(0x36); okz("drei Faeden an einer Sperre: nie zwei darin, jeder 30 Mal", z[0] == 3 && !z[1] && z[2] == 30 && z[3] == 30 && z[4] == 30, z[0], z[1]);
    neu(0x37); rechne(36); neu(0x38); okz("Faden kommt dran, waehrend das Programm nur rechnet (2 s)", z[0] >= 30, z[0], 0); a = z[0]; pause(4);
    neu(0x37); ruhe(36); neu(0x38); okz("im Leerlauf laeuft er jede Millisekunde", z[0] >= 1000, z[0], a); pause(4);
    a = xms(); neu(0x39); b = xms(); okz("60 kurze Faeden, alle gelaufen", z[0] == 60 && !z[1], z[0], z[1]); okz("ihr Speicher ist zurueck", a == b, a, b); neu(0x39); b = xms(); okz("auch beim zweiten Mal", a == b, a, b);
    neu(0x3A); okz("platte() im Faden abgelehnt", z[0] == 0xFFFFFFFFUL && z[1] == 1, z[0], z[1]);
    a = xms(); e = d7(3, ORT "TESTF.K32 F", buf, 0, 0); pause(6); b = xms(); okz("gescheiterter Treiberstart: seine Faeden sind weg, Speicher zurueck", e == 31 && a == b, e, a - b);
    e = spawnl(P_WAIT, ORT "TREIB32.EXE", "TREIB32", "E", NULL); neu(0x3C); okz("Programm endet, waehrend der Treiber mit Sperre wartet: er rechnet zu Ende, Sperre frei", e == 7 && z[0] == 1 && z[1] == 1, z[0], z[1]);
}
static void dauer(void)                           /* 40 s: Dateien auf Diskette und Platte, INT 21h, INT 10h, Rechnen; daneben vier Faeden */
{
    u32 a = xms(), t, i, n = 0, f = 0; int h; unsigned k, g; neu(0x3E); t = TAKT;
    while (TAKT - t < 728) {
        for (i = 0; i < sizeof buf; i++) buf[i] = (u8)(i * 7 + n); sprintf(o, "C:\\D%lu.BIN", n % 5);
        if (_dos_creat(o, 0, &h)) { f++; n++; continue; } for (k = 0; k < 6; k++) if (_dos_write(h, buf, sizeof buf, &g) || g != sizeof buf) f++; _dos_close(h);
        if (_dos_open(o, 0, &h)) { f++; n++; continue; } for (k = 0; k < 6; k++) { memset(buf, 0, sizeof buf); if (_dos_read(h, buf, sizeof buf, &g) || g != sizeof buf) f++; for (i = 0; i < sizeof buf; i++) if (buf[i] != (u8)(i * 7 + n)) { f += 100; break; } } _dos_close(h);
        if (n % 4 == 3) { remove(o); r.h.ah = 3; r.h.bh = 0; int86(0x10, &r, &r); rechne(3); } n++;
    }
    neu(0x3F); okz("Dauerlauf: Dateien richtig", !f && n > 10, f, n); okz("Faeden: Speicher heil, alle vier beendet", !z[0] && z[1] == 4, z[0], z[1]);
    okz("jeder Faden kam dran", z[2] > 100 && z[3] > 100 && z[4] > 100 && z[5] > 100, z[2], z[3]); okz("ebenso der dritte und vierte", z[4] > 100 && z[5] > 100, z[4], z[5]); pause(4); i = xms(); okz("Speicher zurueck", a == i, a, i); bdos(0x0D, 0, 0); ruhe(60);
}
/* ---- v: Pruefen (INT 13h 04h, 44h, 440Dh/0862h); Sektor 5000 ist defekt ---- */
static u16 spt, koepfe;
static u16 i13(u8 ah, u32 lba, u8 n, void *p) { u16 z = (u16)(lba / spt / koepfe); segread(&s); s.es = s.ds; r.h.ah = ah; r.h.al = n; r.x.bx = FP_OFF(p); r.h.dl = 0x80; r.h.dh = (u8)(lba / spt % koepfe); r.h.ch = (u8)z; r.h.cl = (u8)(lba % spt + 1 | z >> 2 & 0xC0); int86x(0x13, &r, &r, &s); return r.x.cflag ? r.h.ah : 0; }
static u16 i13e(u8 ah, u32 lba, u16 n) { static struct { u16 g, n; void __far *p; u32 l, h; } k; k.g = 16; k.n = n; k.p = buf; k.l = lba; k.h = 0; segread(&s); r.h.ah = ah; r.h.dl = 0x80; r.x.si = FP_OFF(&k); int86x(0x13, &r, &r, &s); return r.x.cflag ? r.h.ah : 0; }
static u16 spur(u32 lba) { static u8 p[16]; p[0] = 0; *(u16 *)(p + 1) = (u16)(lba / spt % koepfe); *(u16 *)(p + 3) = (u16)(lba / spt / koepfe); segread(&s); r.x.ax = 0x440D; r.x.bx = 3; r.x.cx = 0x0862; r.x.dx = FP_OFF(p); intdosx(&r, &r, &s); return r.x.cflag ? r.x.ax : 0; }
static void pruef(int bios)
{
    u16 a, b, c; int i; r.h.ah = 8; r.h.dl = 0x80; int86(0x13, &r, &r); spt = r.h.cl & 63; koepfe = r.h.dh + 1; memset(buf, 0xA5, sizeof buf);
    if (!bios) {   /* SeaBIOS selbst liest bei 04h und 44h nicht */
    a = i13(4, 4999 / spt * spt, (u8)spt, buf); b = i13(4, 2000 / spt * spt, (u8)spt, buf); okz("INT 13h 04h: defekter Sektor gemeldet, heile Spur gut", a && !b, a, b);
    a = i13e(0x44, 4990, 20); b = i13e(0x44, 4980, 20); okz("INT 13h 44h: ebenso", a && !b, a, b); for (i = c = 0; i < 1024; i++) if (buf[i] != 0xA5) c++; ok("Puffer des Aufrufers unberuehrt", !c); }
    a = spur(5000); b = spur(2000); okz("440Dh/0862h: defekte Spur Fehler 23, heile gut", a == 23 && !b, a, b);
}
/* ---- h: Platte antwortet lange oder gar nicht mehr ---- */
static volatile u16 ruf, belegt, durch; static void (__interrupt __far *alt1c)(void); static u8 wbuf[512];
static void __interrupt __far neu1c(void)         /* residentes Programm, das mitten im Warten auf die Platte zugreift */
{
    static u8 drin; if (!drin && *indos && ++ruf % 9 == 8) { drin = 1;
        _asm { push es
            push ds
            pop es
            mov ax, 0201h
            mov bx, offset wbuf
            mov cx, 1
            mov dx, 80h
            int 13h
            jnc gut
            inc belegt
            jmp short ende
            gut: inc durch
            ende: pop es }
        drin = 0; }
    _chain_intr(alt1c);
}
static void entf(void)                            /* k: Strg+Alt+Entf, waehrend der Kern Gesammeltes auf eine langsame Platte schreibt */
{
    int h, i; unsigned k, e; static char n[] = "C:\\NEU\\Q0.DAT"; memset(buf, 0x5A, 1000); r.h.ah = 0x39; r.x.dx = FP_OFF("C:\\NEU"); intdos(&r, &r); bdos(0x0D, 0, 0); aus("HOST: BREMSE\r\n"); taste();
    for (e = i = 0; i < 8 && !e; i++) { n[8] = (char)('0' + i); e = _dos_creat(n, 0, &h); if (!e) { e = _dos_write(h, buf, 1000, &k); if (!e) e = _dos_close(h); } }
    wert("schreiben", e); aus("HOST: ENTF\r\n"); for (;;) ;
}
static int liesalles(u32 *n) { int h; unsigned k, i, e; *n = 0; if ((e = _dos_open("C:\\GROSS.BIN", 0, &h)) != 0) return e; while ((e = _dos_read(h, buf, 16384, &k)) == 0 && k) { for (i = 0; i < k; i++) if (buf[i] != (u8)((*n + i) * 7 + (*n + i >> 8))) { _dos_close(h); return 99; } *n += k; } _dos_close(h); return e; }
static void haenger(void)
{
    int h; unsigned k, e; u32 t, z, n; if (_dos_open("C:\\GROSS.BIN", 0, &h)) { ok("oeffnen", 0); return; }
    alt1c = _dos_getvect(0x1C); _dos_setvect(0x1C, neu1c); aus("HOST: BREMSE\r\n"); taste(); ruf = belegt = durch = 0; z = sek(); t = TAKT;
    e = _dos_read(h, buf, 16384, &k); if (!e) e = _dos_read(h, buf, 16384, &k); t = TAKT - t; z = sek() - z; _dos_setvect(0x1C, alt1c);
    wert("Fehler", e); wert("Sekunden", z); wert("Takte", t); wert("abgewiesen", belegt); wert("durchgelassen", durch); _dos_close(h);
    aus("HOST: LOS\r\n"); taste(); e = liesalles(&n); wert("danach lesen", e); wert("Bytes", n);
    memset(buf, 0x5A, 20000); e = _dos_creat("C:\\NEU.BIN", 0, &h); if (!e) { e = _dos_write(h, buf, 20000, &k); if (!e) e = _dos_close(h); } bdos(0x0D, 0, 0); wert("danach schreiben", e);
}
/* ---- n: Netz ueber D710h bis D712h: ARP-Frage nach 10.0.2.2, vorher ein langer Rahmen voller AAh ---- */
static void ip(const char *z, u8 *p) { int i; for (i = 0; i < 4; i++) { p[i] = (u8)atoi(z); while (*z && *z != '.') z++; if (*z) z++; } }
static void netz(void)                            /* am echten Rechner: SET ARPVON=eigene Adresse, SET ARPNACH=eine, die antwortet */
{
    const char *von = getenv("ARPVON"), *nach = getenv("ARPNACH");
    static u8 mac[6]; static const u8 f[] = { 8, 6, 0, 1, 8, 0, 6, 4, 0, 1 }; u16 i, n, e; u32 t; e = d7(0x10, "", mac, 0, 0); okz("Karte da", !e, e, 0); if (e) return;
    memset(buf, 0xAA, 1024); e = d7(0x11, buf, mac, 0, 1024); okz("langer Rahmen gesendet", !e, e, 0); pause(4);
    memset(buf, 0, 600); memset(buf, 0xFF, 6); memcpy(buf + 6, mac, 6); memcpy(buf + 12, f, 10); memcpy(buf + 22, mac, 6); buf[28] = 10; buf[30] = 2; buf[31] = 15; buf[38] = 10; buf[40] = 2; buf[41] = 2; if (von && nach) { ip(von, buf + 28); ip(nach, buf + 38); } memset(buf + 42, 0x55, 100);
    for (i = 0, n = 0; i < 10 && !n; i++) for (e = d7(0x11, buf, mac, 0, 42), t = TAKT; TAKT - t < 18; ) if ((n = d7(0x12, "", bild, 0, 1514)) != 0 && (n < 42 || bild[13] != 6 || memcmp(bild + 28, buf + 38, 4))) n = 0; else if (n) break;   /* eine echte Karte handelt die Verbindung erst aus */
    okz("ARP-Antwort kommt an", !e && n >= 42 && bild[12] == 8 && bild[13] == 6 && bild[21] == 2 && !memcmp(bild + 28, buf + 38, 4), i, n);
}
/* ---- L, K, T: Kopf RDK2, Geraeteliste, Lebenslauf, Pruefmodus (Fassung 1.6). TESTL.K32 ---- */
static struct { u16 groesse, fassung, nr, eltern; u8 bus, zustand, irq, frei1; u32 ort; u16 hst, ger, uhst, uger; u32 klasse; u16 treiber, frei2; char name[32]; } kg;
static u32 freikb(void) { static u8 i[32]; d7(1, "", i, 0, 0); return *(u32 *)(i + 4); }
static u16 eintraege(void) { u16 n; for (n = 0; !d7(0x22, "", &be, n, 0); n++) ; return n; }
static u16 geraet(u32 ort, u8 bus) { u16 i; for (i = 0; !d7(0x23, "", &kg, i, 0); i++) if (kg.ort == ort && kg.bus == bus) return kg.nr; memset(&kg, 0, sizeof kg); return 0; }
static u16 pci(u16 h, u16 g) { u16 i; for (i = 0; !d7(0x23, "", &kg, i, 0); i++) if (kg.bus == 1 && kg.hst == h && kg.ger == g) return kg.nr; memset(&kg, 0, sizeof kg); return 0; }
static u16 lade(const char *p) { return d7(3, p, buf, 0, 0); }
static u16 entl(void) { return d7(7, "TESTL.K32", buf, 0, 0); }
static u16 sch(u16 g, const char *t) { return d7(8, t, buf, g, 0); }
/* N NAME: Netztreiber entladen und neu laden (A4b3). Danach ist alles wieder frei, das Netz hat dieselbe Nummer und arbeitet */
static void netzneu(const char *name, const char *par)
{
    u32 f, f2; u16 e, n, k; static u8 mac[6]; static char voll[40]; netz(); f = freikb(); n = eintraege(); strcpy(voll, ORT); strcat(voll, name); if (par) { strcat(voll, " "); strcat(voll, par); }
    e = d7(3, voll, buf, 0, 0); okz("zweites Laden abgelehnt", e == 5, e, 0); f2 = f;
    for (k = 0; k < 3; k++) {
        e = d7(7, name, buf, 0, 0); okz("entladen", !e, e, 0); if (e) return; okz("Speicher und Besitzliste kleiner", freikb() > f && eintraege() < n, freikb(), eintraege()); if (k) okz("frei wie beim ersten Mal", freikb() == f2, f2, freikb()); f2 = freikb();
        memset(buf, 0, 60); e = d7(0x10, "", mac, 0, 0); ok("ohne Treiber keine Karte", e == 18); ok("Senden abgelehnt", d7(0x11, buf, mac, 0, 60) != 0);
        e = d7(3, voll, buf, 0, 0); okz("neu geladen", !e, e, 0); if (e) return; netz(); okz("Besitzliste wie vorher", eintraege() == n, n, eintraege());
    }
}
/* S: USB.K32 nach A4b3: Suche im Faden, Zugriff waehrend der Suche, Entladen mit und ohne laufende Suche, neu laden */
static u16 d5(u8 al, u16 bx) { segread(&s); s.es = s.ds; r.x.ax = 0xD500 | al; r.x.bx = bx; r.x.cx = 0; r.x.di = FP_OFF(buf); int86x(0x2F, &r, &r, &s); return r.x.ax; }
static u16 usbliest(u32 *n) { int h; unsigned k; u16 e; *n = 0; if ((e = _dos_open("F:\\EINS.BIN", 0, &h)) != 0) return e; while (!(e = _dos_read(h, buf, 16384, &k)) && k) { u16 i; for (i = 0; i < k; i++) { u32 p = *n + i; if (buf[i] != (u8)(p * 13 + (p >> 8) * 5 + (p >> 16))) return 99; } *n += k; } _dos_close(h); return e; }
static void usbneu(void)
{
    u32 f, f2 = 0, n, t, z, k; u16 e, i; static const char pfad[] = ORT "USB.K32 /U:2 /L:F";
    f = freikb(); e = lade(pfad); okz("USB.K32 geladen", !e, e, 0);
    for (i = 0; i < 3; i++) {
        e = d5(1, 0) & 255; okz("D501h findet den Speicher", e == 1, e, 0); e = usbliest(&n); okz("Datei richtig", !e && n == 200000UL, e, n);
        d5(3, 0); t = TAKT; e = d5(7, 0) & 255; k = TAKT - t; for (z = 0; d5(7, 1) & 1; z++) pause(1); n = TAKT - t; okz("Suche im Hintergrund, das Programm laeuft weiter", e == 1 && z >= 3 && k <= 2, z, k); okz("  gefunden", r.x.dx == 1 && n < 200, r.x.dx, n);
        d5(3, 0); d5(7, 0); e = usbliest(&n); okz("Zugriff waehrend der Suche wartet und stimmt", !e && n == 200000UL, e, n);
        if (i) { d5(3, 0); d5(7, 0); if (i == 1) pause(2); t = TAKT; }   /* einmal mitten darin, einmal bevor der Faden ueberhaupt laeuft */
        e = d7(7, "USB.K32", buf, 0, 0); if (i) okz("mitten in der Suche entladen", !e && TAKT - t < 60, e, TAKT - t); else okz("entladen", !e, e, 0);
        okz("Speicher zurueck", freikb() + 8 >= f && (!i || freikb() == f2), f, freikb()); f2 = freikb(); r.x.cx = 0; d5(0, 0); ok("INT 2Fh AH=D5h ist wieder frei", (r.x.ax & 255) != 255); ok("Laufwerk ist weg", _dos_open("F:\\EINS.BIN", 0, (int *)&e) != 0);
        e = lade(pfad); okz("neu geladen", !e, e, 0);
    }
    e = d5(1, 0) & 255; okz("danach wieder da", e == 1, e, 0); e = usbliest(&n); okz("Datei richtig", !e && n == 200000UL, e, n);
}
static void leben(void)
{
    u32 f, t; u16 e, g, h, p, n; d7(0, "", &be, 0, 0); ok("Kern meldet die Geraeteliste", r.x.cx & 0x40); p = pci(0x1B36, 5); okz("PCI-Geraet in der Liste, frei", p && kg.zustand == 1 && kg.groesse == 64, p, kg.zustand);
    f = freikb(); n = eintraege(); e = lade(ORT "TESTL.K32 G=2"); g = geraet(0x2A0, 2); h = geraet(0x2A8, 2); okz("geladen, zwei ISA-Geraete laufen", !e && g && h && kg.zustand == 3 && !strcmp(kg.name, "Testgeraet"), e, kg.zustand);
    pci(0x1B36, 5); okz("PCI-Geraet laeuft, gehoert dem Treiber", kg.zustand == 3 && kg.treiber, kg.zustand, kg.treiber); { u16 i, z = 0; for (i = 0; !d7(0x22, "", &be, i, 0); i++) if (be.ab == 0x2A8 && be.frei == h) z = 1; ok("Besitzliste nennt das Geraet", z); }
    pause(20); ok("Schalter", !sch(g, "TAKTE=1")); okz("unbekannter Schalter, unbekanntes Geraet", sch(g, "XX=1") == 31 && sch(999, "T=1") == 18, 0, 0);
    e = lade(ORT "TESTL.K32"); okz("zweites Laden abgelehnt", e == 5, e, 0);
    sch(g, "STUR=1"); e = entl(); geraet(0x2A8, 2); okz("ein Geraet will nicht: bleibt geladen, das andere laeuft weiter", e == 5 && kg.zustand == 3, e, kg.zustand); sch(g, "STUR=0");
    e = entl(); okz("entladen", !e, e, 0); okz("Speicher wie vorher", freikb() + 4 >= f, f, freikb()); okz("Besitzliste wie vorher", eintraege() == n, n, eintraege()); pci(0x1B36, 5); okz("PCI-Geraet wieder frei, ISA-Geraete weg", kg.zustand == 1 && !kg.treiber && !geraet(0x2A0, 2), kg.zustand, 0); f = freikb();
    lade(ORT "TESTL.K32 G=1"); g = geraet(0x2A0, 2); sch(g, "LECK=1"); e = entl(); okz("Treiber mit Resten entladen, Speicher trotzdem frei", !e && freikb() == f && eintraege() == n, f, freikb());
    e = lade(ORT "TESTL.K32 BG=1"); okz("TreiberStart scheitert: alles zurueck", e == 31 && freikb() == f && eintraege() == n, e, freikb());
    e = lade(ORT "TESTL.K32 SG=2"); g = geraet(0x2A0, 2); p = kg.zustand; geraet(0x2A8, 2); okz("ein Geraet scheitert, das andere laeuft", !e && p == 3 && kg.zustand == 7, p, kg.zustand);
    e = sch(g, "WEG=1"); pause(10); okz("abgezogen: Geraet verschwindet", !e && !geraet(0x2A0, 2), e, kg.zustand); e = entl(); okz("danach entladen", !e && freikb() == f && eintraege() == n, e, freikb());
    e = lade(ORT "TESTL.K32 PG=1"); okz("platte() aus start erlaubt", !e, e, 0); e = entl(); okz("entladen", !e && freikb() == f, e, freikb());
    lade(ORT "TESTL.K32 G=1"); g = geraet(0x2A0, 2); sch(g, "HAENGT=1"); t = TAKT; e = entl(); t = TAKT - t; okz("ruhe haengt: nach der Frist geht es weiter, Treiber bleibt", e == 5 && t > 85 && t < 130, e, t); e = entl(); okz("solange es haengt, kein zweiter Aufruf", e == 21, e, 0);
}
static u8 mu(u32 p) { return (u8)(p * 13 + (p >> 8) * 5 + (p >> 16)); }
static u16 schreib(const char *n, u32 z) { int h; u32 p; unsigned k, i, g; u16 e = 0; if (_dos_creat(n, 0, &h)) return 100; for (p = 0; p < z && !e; p += k) { k = z - p > 30000 ? 30000 : (unsigned)(z - p); for (i = 0; i < k; i++) buf[i + 1] = mu(p + i); if ((e = (u16)_dos_write(h, buf + 1, k, &g)) == 0 && g != k) e = 101; } i = _dos_close(h); return e ? e : (u16)i; }
static u16 vergl(const char *n, u32 z) { int h; u32 p = 0; unsigned k = 1, i; u16 e; if ((e = (u16)_dos_open(n, 0, &h)) != 0) return e; while ((e = (u16)_dos_read(h, buf + 2, 32000, &k)) == 0 && k) { for (i = 0; i < k; i++) if (buf[i + 2] != mu(p + i)) { _dos_close(h); return 102; } p += k; } _dos_close(h); return e ? e : p == z ? 0 : 103; }
static void leere(void) { r.h.ah = 0x0D; intdos(&r, &r); }
static void auftrag(char b)                       /* Platte ueber TESTA.K32: b = 0 nur schreiben und lesen, sonst dazwischen Fehler Nummer b */
{
    static char s[] = "B=0"; u16 g = pci(0x8086, 0x7010), e, i; u32 t; okz("Platte laeuft ueber den Testtreiber", kg.zustand == 3, kg.zustand, g); sch(g, "TAKTE=1");
    e = schreib("C:\\EINS.BIN", 200000UL); okz("schreiben", !e, e, 0); e = vergl("C:\\EINS.BIN", 200000UL); okz("lesen, Inhalt richtig", !e, e, 0); sch(g, "TAKTE=1"); leere(); if (b == '0') return;
    s[2] = b; sch(g, s); t = sek(); e = vergl("C:\\EINS.BIN", 200000UL); t = sek() - t; okz(b == '4' ? "lesen: Fehler nach begrenzter Zeit" : "lesen trotz Fehler, Inhalt richtig", b == '4' ? e && e < 100 && t < 60 : !e && t < 60, e, t);
    if (b == '4') { t = sek(); e = schreib("C:\\ZWEI.BIN", 1000); t = sek() - t; okz("danach sofort Fehler", e && t < 3, e, t); pause(400); ok("der Rechner laeuft weiter", 1); return; }
    for (i = 0; i < 3; i++) { sch(g, s); if (b < '5') i = 3; t = sek(); e = schreib("C:\\ZWEI.BIN", 100000UL); t = sek() - t; okz("schreiben trotz Fehler", !e && t < 60, e, t); }
    e = vergl("C:\\ZWEI.BIN", 100000UL); okz("Inhalt richtig", !e, e, 0); leere(); sch(g, "TAKTE=1");
}
static void kopftest(void)
{
    u32 f = freikb(); int i; u16 e; static const char *const was[] = { "ein Bit im Code", "Bedarf riesig", "Fassung 1.9", "Fassung 2.0", "unbekanntes Gebiet", "Lebenslauf laenger, Rest nicht null", "TreiberInfo laenger, Rest null", "Lebenslauf zu kurz", "abgeschnitten", "Name ohne Ende", "ohne start", "Rueckruf ausserhalb", "kein Kopf" };
    static char n[] = ORT "L00.K32"; for (i = 0; i < 13; i++) { n[sizeof n - 7] = (char)('0' + i / 10); n[sizeof n - 6] = (char)('0' + i % 10); e = lade(n); okz(was[i], i == 6 ? e == 0 || e == 31 : e == 11, e, i); }
    d7(7, "L06.K32", buf, 0, 0); okz("Speicher wie vorher (eine Seite fuer die Geraeteliste)", freikb() + 4 >= f, f, freikb()); lade(ORT "TESTL.K32"); ok("der alte Treiber daneben antwortet", de(0) == 0x5445);
}
static void pruefmod(void)
{
    u16 g; ok("Pruefmodus an", !d7(9, "", buf, 0, 0)); lade(ORT "TESTL.K32 G=1"); g = geraet(0x2A0, 2); sch(g, "FALSCH=1"); pause(10); sch(g, "FALSCH=0"); sch(g, "REIHE=1"); ok("entladen", !entl());
}
static void t4(const char *zeile, u16 ab)          /* die n-te Anforderung scheitert, bis keine mehr uebrig ist; danach muss alles wie vorher sein */
{
    static char pfad[60], nur[14]; u32 f, h; u16 n, k, e, z, l, fehl = 0; strcpy(pfad, ORT); strcat(pfad, zeile); for (e = 0; pfad[e] && pfad[e] != '_'; e++) ; if (pfad[e]) pfad[e] = ' '; for (e = 0; zeile[e] && zeile[e] != '_' && e < 12; e++) nur[e] = zeile[e]; nur[e] = 0;
    d7(0x23, "", &kg, 0, 0); d7(9, "", buf, 9999, 0); f = freikb(); l = eintraege();
    for (n = ab; n < 400; n++) {
        d7(9, "", buf, n, 0); e = lade(pfad); d7(9, "", buf, 0, 0); k = r.x.dx; if (!e && d7(7, nur, buf, 0, 0)) { wert("geladen", n); wert("Anforderungen", k); break; }
        h = freikb(); z = eintraege(); if (h + (n == ab ? 8 : 0) < f || z != l) { okz("nach dem Fehler fehlt etwas", 0, n, f - h); fehl++; } if (n == ab) f = h; if (k < n) { wert("Anforderungen", k); break; }
    }
    okz("jede Anforderung einmal gescheitert, nichts bleibt zurueck", !fehl && n < 400, n, fehl);
}
static void __interrupt __far neustart1c(void) { static u16 n; if (++n == 3) { aus("\r\nJETZT\r\n"); _asm { int 19h } } _chain_intr(alt1c); }
static void schichten(char b)                     /* Y: ein Treiber laedt die Schicht nach (SCSI.K32), der Kern startet, was sie nennt; Y0: die Schicht fehlt */
{
    u32 f; u16 e, n, i, z = 0, l = 0; pci(0, 0); f = freikb(); n = eintraege(); e = lade(ORT "KARTE.K32"); for (i = 0; !d7(0x23, "", &kg, i, 0); i++) if (kg.bus == 4) { z++; l += kg.zustand == 3; }
    if (b == '0') { okz("ohne Schicht: Karte nicht geladen, alles zurueck", e == 31 && !z && freikb() == f && eintraege() == n, e, freikb()); e = lade(ORT "KARTE.K32"); okz("noch einmal ebenso", e == 31 && freikb() == f, e, freikb()); return; }
    okz("Karte geladen", !e, e, 0); okz("Bus, zwei Laufwerke und das fremde Geraet laufen", z == 4 && l == 4, z, l);
    e = d7(7, "SCSI.K32", buf, 0, 0); okz("Schicht wird gebraucht, bleibt", e == 5, e, 0); e = d7(7, "KARTE.K32", buf, 0, 0); okz("an der Karte haengt etwas, sie bleibt", e == 5, e, 0);
}
static u16 bmp; static char dweg;
static void __interrupt __far dma1c(void)         /* Neustart, waehrend der Busmaster uebertraegt (T13) */
{
    static u16 n; if (++n >= 12 && inp(bmp + 2) & 1) { n = 0; aus("\r\nJETZT, DMA laeuft\r\n"); if (dweg == '1') { _asm { int 19h } } else if (dweg == '2') outp(0x64, 0xFE); else if (dweg == '3') outp(0x92, inp(0x92) | 1); else { _asm { db 0EAh, 0, 0, 0FFh, 0FFh } } }
    _chain_intr(alt1c);
}
static void dmaneu(char b)                        /* D: eine fertige Datei, dann laufend schreiben auf eine gebremste Platte */
{
    int h; unsigned k, i; dweg = b; wert("ALT.DAT", schreib("C:\\ALT.DAT", 200000UL)); bdos(0x0D, 0, 0);
    r.x.ax = 0xB102; r.x.dx = 0x8086; r.x.cx = 0x7010; r.x.si = 0; int86(0x1A, &r, &r); r.x.ax = 0xB109; r.x.di = 0x20; int86(0x1A, &r, &r); bmp = r.x.cx & 0xFFF0; wert("Busmaster", bmp);
    aus("HOST: BREMSE\r\n"); taste(); for (i = 0; i < sizeof buf; i++) buf[i] = 0x33; alt1c = _dos_getvect(0x1C); _dos_setvect(0x1C, dma1c);
    for (;;) { if (_dos_creat("C:\\NEU.DAT", 0, &h)) aus("creat\r\n"); else { for (i = 0; i < 40; i++) _dos_write(h, buf, 32768U, &k); _dos_close(h); } }
}
int main(int c, char **v)
{
    char a = c > 1 ? v[1][0] : 'a', b = c > 1 ? v[1][1] : 0; u32 n; u16 e; r.h.ah = 0x34; intdosx(&r, &r, &s); segread(&s); { u16 sg, of; _asm { mov ah, 34h
        int 21h
        mov sg, es
        mov of, bx } indos = (u8 __far *)MK_FP(sg, of); }
    if (a == 'B') return bs(0x20, 1, 0x2E0, 8, "KIND") ? 1 : 7;   /* nimmt etwas und gibt es nicht zurueck */
    if (a == 'E') { alt1cf = _dos_getvect(0x1C); _dos_setvect(0x1C, ende1c); neu(0x3B); return 1; }   /* endet aus dem Zeitgeber, waehrend der Treiber harrt */
    aus("TREIB32 START\r\n");
    switch (a) {
    case 'a': api(); break;
    case 'z': zeiten(); break;
    case 'b': besitz(); break;
    case 'L': leben(); break;
    case 'K': kopftest(); break;
    case 'A': auftrag(b); break;
    case 'P': pruefmod(); break;
    case 'T': t4(v[2], (u16)atoi(v[3])); break;
    case 'f': faeden(); break;
    case 'd': dauer(); break;
    case 'U': neu(0x3D); aus("kein Halt\r\n"); break;
    case 'Z': aus("HOST: TSC\r\n"); taste(); pause(38 * 18); neu(0x11); ok("Uhr nie rueckwaerts", !z[0]); gegenrtc("Uhr geht wieder richtig", 5); break;   /* der Host laesst den TSC zu langsam erscheinen */
    case 'v': pruef(b == 'b'); break;
    case 'h': haenger(); break;
    case 'l': e = liesalles(&n); okz("berichtigte Lesefehler: Datei vollstaendig und richtig", !e && n == 300000UL, e, n); break;
    case 'n': netz(); break;
    case 'S': usbneu(); break;
    case 'V': { u32 k, t; d5(1, 0); usbliest(&n); t = TAKT; while (TAKT == t) ; t = TAKT; for (k = 0; k < 40; k++) { d7(0, "", buf, 0, 0); e = usbliest(&n); if (e) break; } okz("40mal gelesen", !e && n == 200000UL, e, n); wert("Takte", TAKT - t); } break;
    case 'N': netzneu(v[2], c > 3 ? v[3] : 0); break;
    case 'k': entf(); break;
    case 'D': dmaneu(b); break;
    case 'Y': schichten(b); break;
    case 'w': alt1c = _dos_getvect(0x1C); _dos_setvect(0x1C, neustart1c); r.x.ax = 0xD501; int86(0x2F, &r, &r); _dos_setvect(0x1C, alt1c); aus("Suche zu kurz\r\n"); break;   /* Neustart mitten in der Suche */
    case 'u': r.x.ax = 0xD501; int86(0x2F, &r, &r); wert("Sticks", r.h.al); b = '1';   /* und weiter */
    case 'e': if (c > 2) sch(geraet(0x2A0, 2), v[2]); aus("JETZT\r\n");
        switch (b) {
        case '1': _asm { int 19h } break;
        case '2': outp(0x64, 0xFE); break;
        case '3': outp(0x92, inp(0x92) | 1); break;
        case '6': _asm { db 0EAh, 0, 0, 0FFh, 0FFh } break;
        case '7': d7(0x0A, "", buf, 1, 0); break;
        case '8': d7(0x0A, "", buf, 2, 0); pause(80); aus("weiter\r\n"); break;
        case '4': case '5': r.x.ax = 0x5301; r.x.bx = 0; int86(0x15, &r, &r); r.x.ax = 0x530E; r.x.bx = 0; r.x.cx = 0x0102; int86(0x15, &r, &r); r.x.ax = 0x5307; r.x.bx = 1; r.x.cx = b == '4' ? 3 : 1; int86(0x15, &r, &r); break;
        }
        pause(20); if (b == '5') { *(volatile u16 __far *)MK_FP(0x40, 0x72) = 0; aus("weiter\r\n"); }
    }
    aus("TREIB32 ENDE\r\n"); outp(0xF4, 0); return 0;
}
