/* KMESS.C - Messprogramm fuer RDKERN.SYS und zum Vergleich FreeDOS oder MS-DOS auf demselben Rechner (docs/KERN32.md, "Messen"). Ab 386.
 * GPL v2 oder spaeter.
 *   KMESS [X:] [/G:MB] [/T:"Rechner, Karte, BIOS"] [/O:Datei] [/K] [/2] [/P]  haengt an KMESS.TXT an. Rueckgabe 0 gut, 1 Fehler, 2 abgebrochen
 * Zeit: ein eigener Behandler am INT 8 zaehlt die Takte (die Uhr bei 40:6Ch springt um Mitternacht), dazu kommt der Stand von Zaehler 0. Einheit ist
 * ein Zaehlerschritt (1/1193182 s), 32 Bit reichen fuer eine Stunde. Verlorene Takte: zwischen zwei Sekundenwechseln der Echtzeituhr ist die
 * wahre Zeit bekannt, was dem Zeitgeber daran fehlt, sind ganze Takte. */
#include <dos.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <conio.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32; typedef unsigned __int64 u64;
#define HZ 1193182UL
#define MAXT 6
static const u16 blk[3] = { 512, 4096, 32768U };
static char zeile[300], aus_[2048], cmd[130]; static char outn[80] = "KMESS.TXT", tmpn[] = "X:\\KMESS$$$.TMP"; static char *txt[MAXT];
static u16 naus; static int ntxt, kurz, selbst, outda, lw, th = -1, angelegt, uhrweg; static u32 mb = 4; static u8 __far *buf;
static volatile u8 abbruch;

/* ---- Befehle ab 386: als Bytes, damit das Programm auf dem 8088 bis zur Meldung kommt ---- */
u16 fl_setz(u16 f);                               /* Flags setzen, zuruecklesen, alte wiederherstellen */
#pragma aux fl_setz = "pushf" "pop dx" "push ax" "popf" "pushf" "pop ax" "push dx" "popf" parm [ax] value [ax] modify [dx];
u16 ef_ac(void);                                  /* EFLAGS Bit 18 (ab 486), Bit 21 (CPUID): laesst es sich umschalten? */
#pragma aux ef_ac = 0x66 0x9C 0x66 0x58 0x66 0x89 0xC1 0x66 0x35 0 0 4 0 0x66 0x50 0x66 0x9D 0x66 0x9C 0x66 0x58 0x66 0x33 0xC1 0x66 0x51 0x66 0x9D 0x66 0xC1 0xE8 0x10 value [ax] modify [cx];
u16 ef_id(void);
#pragma aux ef_id = 0x66 0x9C 0x66 0x58 0x66 0x89 0xC1 0x66 0x35 0 0 0x20 0 0x66 0x50 0x66 0x9D 0x66 0x9C 0x66 0x58 0x66 0x33 0xC1 0x66 0x51 0x66 0x9D 0x66 0xC1 0xE8 0x10 value [ax] modify [cx];
void cpuid(u16 n, u32 *r);                        /* EAX, EBX, ECX, EDX nach r */
#pragma aux cpuid = 0x66 0x0F 0xB7 0xC0 0x0F 0xA2 0x66 0x89 0x05 0x66 0x89 0x5D 4 0x66 0x89 0x4D 8 0x66 0x89 0x55 12 parm [ax] [di] modify [ax bx cx dx];
u32 tsc(void);
#pragma aux tsc = 0x0F 0x31 0x66 0x89 0xC2 0x66 0xC1 0xEA 0x10 value [dx ax];
u16 smsw_(void);
#pragma aux smsw_ = 0x0F 0x01 0xE0 value [ax];

/* ---- Ausgabe: Schirm sofort, Datei am Ende jedes Abschnitts ---- */
static void sichern(void)
{
    int h; if (!naus || !outda) return;
    if ((h = open(outn, O_WRONLY | O_CREAT | O_APPEND | O_BINARY, S_IREAD | S_IWRITE)) < 0 || write(h, aus_, naus) != naus) { cputs("\r\nKMESS: Ergebnisdatei nicht beschreibbar\r\n"); outda = -1; }
    if (h >= 0 && close(h)) outda = -1; naus = 0; if (outda < 0) abbruch = 3;
}
static void aus(void) { u16 n = strlen(zeile); write(1, zeile, n); if (naus + n > sizeof aus_) sichern(); memcpy(aus_ + naus, zeile, n); naus += n; }
#define SAG(x) { sprintf x; aus(); }
static void sag(const char *s) { write(1, s, strlen(s)); }   /* nur Schirm */

/* ---- Zeit ---- */
static void (__interrupt __far *alt8)(); static int hab8, um2; static u8 vorart = 0x36;    /* um2: Zaehler selbst auf Betriebsart 2 gestellt, ohne Read-back ablesen */
static volatile u32 takte, sp_sum; static volatile u16 sp_max, sp_n; static volatile u8 sp_an;
static u8 roh_st; static u16 roh_z;
void pause_(void);
#pragma aux pause_ = 0xEB 0;
static void roh(void)                             /* Stand und Zustand von Zaehler 0 im selben Augenblick festhalten; Interrupts sind gesperrt */
{
    if (um2) { outp(0x43, 0); roh_st = 0x34; } else { outp(0x43, 0xC2); roh_st = (u8)inp(0x40); }
    roh_z = (u8)inp(0x40); roh_z |= (u16)inp(0x40) << 8;
}
/* Schritte seit der letzten Flanke des Zeitgebers. Betriebsart 2 zaehlt einmal von 65536 herunter, 3 zweimal in Zweierschritten, der Ausgang
 * (Bit 7 im Zustand) sagt, welche Haelfte laeuft. Zwei Ablesungen, die nicht zusammenpassen, gelten nicht: manche Bausteine halten Stand und
 * Zustand nicht genau zugleich fest */
static u16 seit1(void) { u16 z; roh(); z = (u16)-roh_z; return (roh_st & 6) == 6 ? (z >> 1) + (roh_st & 0x80 ? 0 : 0x8000U) : z; }
static u16 seit(void) { u16 a, b, i = 0; do { a = seit1(); b = seit1(); } while ((u16)(b - a) > 3000 && ++i < 8); return a; }
static void __interrupt __far neu8(void)
{
    u16 v; if (sp_an) { v = seit(); if (v > sp_max) sp_max = v; sp_sum += v; sp_n++; }
    takte++; _chain_intr(alt8);
}
static u32 jetzt(void)                            /* nur mit erlaubten Interrupts rufen */
{
    static u32 vor; u16 v; u8 w; u32 t; _disable(); v = seit(); outp(0x20, 0x0A); w = (u8)inp(0x20); t = takte; _enable();
    if (w & 1 && v < 0x8000U) t++;                /* Flanke war schon, der Interrupt wartet noch */
    t = t << 16 | v; if ((long)(t - vor) < 0 && v < 4000) t += 65536UL;   /* Emulatoren melden den Interrupt manchmal erst nach dem Umlauf: sonst liefe die Zeit rueckwaerts */
    return vor = t;
}
static void stell(u8 art) { _disable(); outp(0x43, art); outp(0x40, 0); outp(0x40, 0); _enable(); }
static int zaehler_ok(void)                       /* Betriebsart 2 oder 3, binaer, Read-back vorhanden, laeuft vorwaerts */
{
    u16 i, a, b = 0; for (i = 0; i < 500; i++) {
        _disable(); a = seit1(); b = seit1(); _enable();
        if ((roh_st & 0x31) != 0x30 || !(roh_st & 4)) return 0; if ((u16)(b - a) > 3000 && i > 490) return 0;
    } return 1;
}
static int teiler_ok(void)                        /* faengt der Zaehler nicht bei 65536 an, laeuft der Zeitgeber schneller */
{
    u16 k = 0xFFFF, v; u16 a = *(volatile u16 __far *)MK_FP(0x40, 0x6C); u32 n = 0;
    while ((u16)(*(volatile u16 __far *)MK_FP(0x40, 0x6C) - a) < 3 && ++n < 2000000UL) { _disable(); v = seit(); _enable(); if (v < k) k = v; }
    return k < 8000;
}
static u8 cmos(u8 r) { u8 v; _disable(); outp(0x70, r); pause_(); v = (u8)inp(0x71); _enable(); return v; }
static u16 bcd(u8 v) { return cmos(0x0B) & 4 ? v : (v >> 4) * 10 + (v & 15); }
typedef struct { u32 t; u16 s; } KANTE;           /* Sekundenwechsel: Zeit nach dem Zeitgeber, Sekunde in der Stunde */
static void kante(KANTE *k)
{
    u32 t0 = jetzt(); u8 a; k->s = 0xFFFF; if (!uhrweg) {
        a = cmos(0); while (cmos(0) == a) if (jetzt() - t0 > 3 * HZ) { uhrweg = 1; break; } }
    k->t = jetzt(); if (uhrweg) return;
    while (cmos(0x0A) & 0x80) if (jetzt() - k->t > HZ) { uhrweg = 1; return; }
    k->s = bcd(cmos(2)) * 60 + bcd(cmos(0));
}
static u32 fehlen(const KANTE *a, const KANTE *b) /* Takte, die zwischen a und b nie ankamen */
{
    long d; if (uhrweg || a->s == 0xFFFF || b->s == 0xFFFF) return 0;
    d = (long)((u32)((b->s + 3600 - a->s) % 3600) * HZ - (b->t - a->t)); return d < 32768L ? 0 : (u32)(d + 32768L) >> 16;
}
static u32 nano(u32 t, u32 n) { return (u32)((u64)t * 1000000000UL / HZ / n); }

/* ---- Abbruch und Aufraeumen ---- */
static void __interrupt __far neu23(void) { abbruch = 2; }   /* IRET: DOS macht weiter, das Programm hoert an der naechsten Stelle selbst auf */
static int __far fehler24(unsigned a, unsigned c, unsigned __far *d) { (void)a; (void)c; (void)d; return _HARDERR_FAIL; }
u16 taste(void);                                  /* INT 16h AH=01h: Strg+C oder Esc wartet */
#pragma aux taste = "mov ah,1" "int 16h" "jnz da" "xor ax,ax" "da:" value [ax] modify [bx cx dx];
u16 tasteweg(void);                               /* ohne DOS: AH=08h riefe bei Strg+C INT 23h und wartete dann auf die naechste Taste */
#pragma aux tasteweg = "xor ah,ah" "int 16h" value [ax] modify [bx cx dx];
static int stopp(void) { u8 c = (u8)taste(); if (c == 3 || c == 27) { tasteweg(); abbruch = 2; } return abbruch; }
static void weg8(void) { if (hab8) { _dos_setvect(8, alt8); hab8 = 0; } if (um2) { stell(vorart); um2 = 0; } }
static void tmpweg(void) { if (th >= 0) { _dos_close(th); th = -1; } if (angelegt) { if (remove(tmpn)) { SAG((zeile, "FEHLER: %s laesst sich nicht loeschen\r\n", tmpn)) } angelegt = 0; } }
static int ende(int r)
{
    sp_an = 0; tmpweg(); weg8(); if (abbruch == 2) { SAG((zeile, "ABGEBROCHEN\r\n")) r = 2; }
    if (naus) SAG((zeile, "\r\n")) sichern(); if (outda < 0) r = 1; return r;
}
static int fehler(const char *s) { SAG((zeile, "FEHLER: %s\r\n", s)) return ende(1); }

/* ---- Angaben zum Rechner ---- */
static int klasse(void)                           /* 0 8086, 2 286, 3 386, 4 486 ohne CPUID, 5 mit CPUID */
{
    int r = 0; _disable(); if ((fl_setz(0) & 0xF000U) != 0xF000U) { r = 2; if (fl_setz(0x4000) & 0x4000) { r = 3; if (ef_ac() & 4) r = ef_id() & 0x20 ? 5 : 4; } } _enable(); return r;   /* NT: auf dem 286 im Realmodus nicht setzbar, IOPL ist im V86-Modus fest */
}
static void prozessor(int k)
{
    u32 r[4], m, a, t; char v[13]; int f; const char *art = smsw_() & 1 ? "V86-Modus" : "Realmodus";
    if (k < 5) { SAG((zeile, "Prozessor   %s, %s, Takt nicht messbar (kein TSC)\r\n", k == 3 ? "386" : "486", art)) return; }
    cpuid(0, r); m = r[0]; memcpy(v, r + 1, 4); memcpy(v + 4, r + 3, 4); memcpy(v + 8, r + 2, 4); v[12] = 0; r[0] = r[3] = 0; if (m) cpuid(1, r);
    f = (int)(r[0] >> 8 & 15); if (f == 15) f += (int)(r[0] >> 20 & 255);
    SAG((zeile, "Prozessor   %s, Familie %d Modell %d Stufe %d, %s", v, f, (int)(r[0] >> 4 & 15), (int)(r[0] & 15), art))
    if (r[3] & 16) { t = jetzt(); a = tsc(); while (jetzt() - t < HZ / 4) ; a = tsc() - a; t = jetzt() - t; SAG((zeile, ", etwa %lu MHz (TSC)\r\n", (u32)((u64)a * HZ / t / 1000000UL))) }
    else SAG((zeile, ", Takt nicht messbar (kein TSC)\r\n"))
}
static int rdk;
static int kern(void)                             /* 1: RDKERN */
{
    union REGS r; struct SREGS s; u8 d[20]; u16 n, i; int al, ah, oem; char __far *p;
    r.x.ax = 0x3000; intdos(&r, &r); al = r.h.al; ah = r.h.ah; oem = r.h.bh;
    segread(&s); r.x.ax = 0xD700; r.x.bx = r.x.dx = 0; int86x(0x2F, &r, &r, &s);
    if (r.x.ax == 0x5244 && !r.x.cflag) {
        n = r.x.dx; SAG((zeile, "Kern        RDKERN, Schnittstelle %u.%02u, meldet DOS %d.%02d, Treiber:%s", r.h.bh, r.h.bl, al, ah, n ? "" : " keine"))
        for (i = 0; i < n; i++) { segread(&s); s.es = s.ds; r.x.ax = 0xD702; r.x.bx = i; r.x.di = (u16)d; memset(d, 0, 20); int86x(0x2F, &r, &r, &s); if (!r.x.cflag) { d[13] = 0; SAG((zeile, " %s", d)) } }
        SAG((zeile, "\r\n")) return 1;
    }
    r.x.ax = 0x3306; r.x.bx = 0; intdos(&r, &r); if (r.h.al != 0xFF && r.h.bl >= 5) { al = r.h.bl; ah = r.h.bh; }
    SAG((zeile, "Kern        %s %d.%02d", oem == 0xFD ? "FreeDOS, meldet DOS" : oem == 0 ? "PC DOS" : oem == 0xFF ? "MS-DOS" : "DOS", al, ah))
    if (oem == 0xFD) { r.x.ax = 0x33FF; r.x.dx = 0; intdos(&r, &r); if (r.h.al != 0xFF && r.x.dx) { char t[80]; p = (char __far *)MK_FP(r.x.dx, r.x.ax); for (i = n = 0; i < 79 && p[i]; i++) if (p[i] >= ' ') t[n++] = p[i]; t[n] = 0; SAG((zeile, ", %s", t)) } }
    SAG((zeile, "\r\n")) return 0;
}
static void __far *xmsf;
u16 xms_v(u8 f);
#pragma aux xms_v = "call dword ptr xmsf" parm [ah] value [ax] modify [bx dx];
u32 xms_8(void);                                  /* AH=08h: AX groesster Block, DX zusammen, in KB */
#pragma aux xms_8 = "mov ah,8" "xor bl,bl" "call dword ptr xmsf" value [dx ax] modify [bx];
void xms_88(u32 *z);                              /* AH=88h: EAX, EDX; ab XMS 3.0 */
#pragma aux xms_88 = "mov ah,88h" "xor bl,bl" "call dword ptr xmsf" 0x66 0x89 0x04 0x66 0x89 0x54 4 "mov 8[si],bl" parm [si] modify [ax bx cx dx];
static void speicher(void)
{
    union REGS r; struct SREGS s; u16 g = 0, eigen; u32 x[3], k;
    r.h.ah = 0x48; r.x.bx = 0xFFFF; intdos(&r, &r); if (r.x.cflag) g = r.x.bx; eigen = *(u16 __far *)MK_FP(_psp - 1, 3);
    SAG((zeile, "\r\nSpeicher\r\nUnten frei neben KMESS (INT 21h/48h)   %6lu KB, KMESS selbst belegt %lu KB\r\n", (u32)g >> 6, (u32)eigen >> 6))
    r.x.ax = 0x4300; int86(0x2F, &r, &r);
    if (r.h.al == 0x80) {
        segread(&s); r.x.ax = 0x4310; int86x(0x2F, &r, &r, &s); xmsf = MK_FP(s.es, r.x.bx); g = xms_v(0); k = xms_8(); x[0] = k & 0xFFFF; x[1] = k >> 16;
        if (g >= 0x300) { u32 y[3]; memset(y, 0, sizeof y); xms_88(y); if (!(u8)y[2] || y[0]) { x[0] = y[0]; x[1] = y[1]; } }
        SAG((zeile, "XMS %x.%02x frei                          %6lu KB, groesster Block %lu KB\r\n", g >> 8, g & 255, x[1], x[0]))
    } else SAG((zeile, "XMS                                     nicht vorhanden\r\n"))
    segread(&s); r.x.ax = 0x1687; int86x(0x2F, &r, &r, &s);
    if (!r.x.ax) SAG((zeile, "DPMI %u.%02u, %s                      %6u Bytes unten je Programm; freier Speicher nur im Schutzmodus abfragbar\r\n", r.h.dh, r.h.dl, r.x.bx & 1 ? "32 Bit" : "16 Bit", r.x.si * 16))
    else SAG((zeile, "DPMI                                    nicht vorhanden\r\n"))
}
static void kopf(int k)
{
    struct dosdate_t d; struct dostime_t z; union REGS r; struct SREGS s; int i; u32 e, i32[8]; char b[9];
    _dos_getdate(&d); _dos_gettime(&z);
    SAG((zeile, "===== KMESS 1.0 =====\r\nDatum       %02d.%02d.%04d %02d:%02d\r\n", d.day, d.month, d.year, z.hour, z.minute))
    for (i = 0; i < ntxt; i++) SAG((zeile, "Rechner     %s\r\n", txt[i]))
    if (!ntxt) SAG((zeile, "Rechner     NICHT ANGEGEBEN - mit /T:\"Rechner, Karte, BIOS\" nachtragen, sonst ist die Messung wertlos\r\n"))
    rdk = kern(); prozessor(k);
    r.x.ax = 0xE801; r.x.bx = r.x.cx = r.x.dx = 0; int86(0x15, &r, &r); e = 0;
    if (!r.x.cflag && r.h.ah != 0x86) { if (!r.x.ax && !r.x.bx) { r.x.ax = r.x.cx; r.x.bx = r.x.dx; } e = r.x.ax + r.x.bx * 64UL; }
    if (!e) { r.h.ah = 0x88; int86(0x15, &r, &r); if (!r.x.cflag) e = r.x.ax; }
    if (rdk) { segread(&s); s.es = s.ds; r.x.ax = 0xD701; r.x.di = (u16)i32; int86x(0x2F, &r, &r, &s); if (!r.x.cflag) e = i32[0] - 1024; }   /* der Kern meldet Programmen dort nichts */
    int86(0x12, &r, &r); SAG((zeile, "Speicher    %u KB unten, %lu KB ueber 1 MB%s\r\n", r.x.ax, e, e ? "" : " (vom XMS-Treiber belegt, siehe unten)"))
    for (i = 0; i < 8; i++) { b[i] = *(char __far *)MK_FP(0xF000, 0xFFF5 + i); if (b[i] < ' ' || b[i] > '~') b[i] = '?'; } b[8] = 0;
    SAG((zeile, "BIOS-Datum  %s\r\n", b))
    _disable(); roh(); i = roh_st >> 1 & 3; _enable();
    SAG((zeile, "Zeitgeber   Zaehler 0 in Betriebsart %d%s, Aufloesung %s us\r\n", i, um2 ? " (fuer die Messung umgestellt)" : "", i == 3 ? "1,7" : "0,8"))
}

/* ---- Messungen ---- */
typedef struct { u32 w[3]; int n; } REIHE;
static void dazu(REIHE *r, u32 v) { int i = r->n++; for (; i > 0 && r->w[i - 1] > v; i--) r->w[i] = r->w[i - 1]; r->w[i] = v; }   /* sortiert: kleinster, mittlerer, groesster */
static char *komma(u32 v, int st) { static char t[4][16]; static int k; char *p = t[k = (k + 1) & 3]; u32 z = st == 1 ? 10 : 1000; sprintf(p, "%lu,%0*lu", v / z, st, v % z); return p; }
static void drucke(const char *was, const REIHE *r, int st, const char *einheit)   /* Laeufe ohne Wert: "-" */
{
    SAG((zeile, "%-34s %11s %11s %11s  %s", was, r->n ? komma(r->w[0], st) : "-", r->n > 2 ? komma(r->w[1], st) : "-", r->n > 1 ? komma(r->w[r->n - 1], st) : "-", einheit))
}
static void titel(const char *was) { SAG((zeile, "\r\n%-34s   kleinster   mittlerer   groesster\r\n", was)) }

void l_leer(u16 ax, u16 n);
#pragma aux l_leer = "nochmal: mov ax,di" "dec si" "jnz nochmal" parm [di] [si] modify [ax];
void l_21(u16 ax, u16 n);
#pragma aux l_21 = "push bp" "nochmal: mov ax,di" "int 21h" "dec si" "jnz nochmal" "pop bp" parm [di] [si] modify [ax bx cx dx es];
void l_61(u16 ax, u16 n);
#pragma aux l_61 = "nochmal: mov ax,di" "in al,61h" "in al,61h" "in al,61h" "in al,61h" "dec si" "jnz nochmal" parm [di] [si] modify [ax];
void l_64(u16 ax, u16 n);
#pragma aux l_64 = "nochmal: mov ax,di" "in al,64h" "in al,64h" "in al,64h" "in al,64h" "dec si" "jnz nochmal" parm [di] [si] modify [ax];
static u32 lauf(int art, u16 ax, u16 n, u16 m)
{
    u32 t = jetzt(); while (m--) if (art == 0) l_leer(ax, n); else if (art == 1) l_21(ax, n); else if (art == 2) l_61(ax, n); else l_64(ax, n);
    return jetzt() - t;
}
static void aufruf(const char *was, int art, u16 ax)   /* Zahl verdoppeln, bis es lang genug dauert; die leere Schleife geht ab */
{
    u16 n = 16, m = 1; u32 t, l, ziel = kurz ? HZ / 10 : HZ / 2; int i; REIHE r; r.n = 0;
    while (lauf(art, ax, n, m) < ziel && m < 0x4000) if (n < 4096) n <<= 1; else m <<= 1;
    for (i = 0; i < 3; i++) { t = lauf(art, ax, n, m); l = lauf(0, ax, n, m); t = t > l ? t - l : 0; dazu(&r, nano(t, (u32)n * m * (art > 1 ? 4 : 1))); }
    drucke(was, &r, 3, "us\r\n");
}
typedef struct { REIHE r; u32 sum, n, weg; } SPAET;
static void sp_start(void) { _disable(); sp_max = sp_n = 0; sp_sum = 0; sp_an = 1; _enable(); }
static void sp_stopp(SPAET *s, u32 weg)           /* Kam in einem kurzen Durchgang kein Takt, gibt es keinen Wert. Fehlt
 * einer, ist nur eine Untergrenze bekannt: in Betriebsart 3 faellt die Leitung nach einem halben Takt wieder, und der 8259 vergisst einen Interrupt, der
 * bis dahin nicht angenommen ist (er meldet dann IRQ 7). In Betriebsart 2 bleibt sie oben, dort geht erst nach einem ganzen Takt etwas verloren */
{
    u32 v = nano(sp_max, 1), u = um2 || !(roh_st & 2) ? 54925401UL : 27462700UL; if (weg && v < u) v = u;
    if (weg || sp_n) dazu(&s->r, v); s->sum += sp_sum; s->n += sp_n; s->weg += weg;
}
static void sp_druck(const char *was, SPAET *s)
{
    char t[20]; if (uhrweg) strcpy(t, "?"); else sprintf(t, "%lu", s->weg);
    drucke(was, &s->r, 3, "us"); SAG((zeile, ", im Mittel %s, %lu Takte, %s verloren\r\n", komma(s->n ? nano(s->sum, s->n) : 0, 3), s->n, t))
}
static void leerlauf(void)                        /* reine Schleife: kein Aufruf, keine gesperrten Interrupts */
{
    SPAET s; KANTE a, b; u32 t; int i; memset(&s, 0, sizeof s); sag("Leerlauf ...\r\n"); kante(&a);
    for (i = 0; i < 3 && !stopp(); i++) { sp_start(); t = takte; while (takte - t < (kurz ? 36 : 182)) ; sp_an = 0; kante(&b); sp_stopp(&s, fehlen(&a, &b)); a = b; }
    if (!abbruch) sp_druck("Leerlauf", &s);
}
static void selbsttest(void)                      /* sperrt Interrupts ueber drei Flanken und einen halben Takt: eine merkt sich der Interruptcontroller */
{
    KANTE a, b; u16 v, w; int i, n; kante(&a); SAG((zeile, "\r\nSoll: 2 verloren (auf echten Rechnern in Betriebsart 3 auch 3), Verspaetung etwa 27,5 ms\r\n"))
    for (i = 0; i < 3; i++) {
        sp_start(); do v = seit(); while (v < 0x1000 || v > 0x4000); _disable();   /* weit genug hinter der Flanke: ihr Interrupt ist schon da */
        for (n = 0, w = seit(); n < 3 || w < 0x8000U; w = v) if ((v = seit()) < w && w - v > 0x8000U) n++;
        _enable(); v = (u16)takte; while (v == (u16)takte) ; sp_an = 0; kante(&b); SAG((zeile, "Selbsttest: %lu verloren, Verspaetung %s us\r\n", fehlen(&a, &b), komma(nano(sp_max, 1), 3))) a = b;
    }
}
static const char *platz(void)                    /* 0 oder Fehler */
{
    struct diskfree_t f; if (_dos_getdiskfree(lw, &f)) return "Laufwerk nicht bereit";
    return (u64)f.avail_clusters * f.sectors_per_cluster * f.bytes_per_sector < (u64)(mb * 1024 + 64) * 1024 ? "zu wenig Platz auf dem Laufwerk (kleinere Datei mit /G:MB)" : 0;
}
/* Eine Datei schreiben oder lesen, z = Schritte. Schreiben zaehlt bis nach Schliessen und AH=0Dh, damit auch FAT und Verzeichnis auf der Platte sind.
 * Jeder Block traegt vorn seine Nummer: Lesen vergleicht sie */
static const char *durchgang(int schr, u16 b, u32 *z)
{
    u32 n = (mb << 20) / b, i, t; unsigned g; u16 k = 0, viele = 32768U / b; const char *e = 0;
    if (schr) { if (_dos_creatnew(tmpn, 0, &th)) { th = -1; return "Messdatei laesst sich nicht anlegen"; } angelegt = 1; } else if (_dos_open(tmpn, 0, &th)) { th = -1; return "Messdatei laesst sich nicht oeffnen"; }
    t = jetzt(); sp_start();
    for (i = 0; i < n && !e; i++) {
        if (schr) { *(u32 __far *)buf = i; if (_dos_write(th, buf, b, &g) || g != b) e = "Schreiben gescheitert"; }
        else { *(u32 __far *)buf = ~i; if (_dos_read(th, buf, b, &g) || g != b) e = "Lesen gescheitert"; else if (*(u32 __far *)buf != i) e = "falsche Daten gelesen"; }
        if (++k == viele) { k = 0; if (stopp()) break; if (jetzt() - t > 1700 * HZ) e = "Durchgang dauert ueber 28 Minuten (kleinere Datei mit /G:MB)"; }
    }
    if (_dos_close(th) && !e) e = "Schliessen gescheitert"; th = -1; if (schr) bdos(0x0D, 0, 0); *z = jetzt() - t; sp_an = 0;
    if (!schr) bdos(0x0D, 0, 0); return e;
}
static const char *dateien(void)
{
    static REIHE tempo[3][2]; static SPAET s[3][2]; KANTE a, b; u32 t, w; int i, j, k; const char *e; char t2[40];
    kante(&a);
    for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) for (k = 0; k < 2; k++) {
        if (stopp()) return 0; if (!k && (e = platz()) != 0) return e;
        sprintf(t2, "%s %u, Lauf %d ...\r\n", k ? "Lesen" : "Schreiben", blk[j], i + 1); sag(t2);
        if ((e = durchgang(!k, blk[j], &t)) != 0 || abbruch) return e; kante(&b); w = fehlen(&a, &b); a = b;
        sp_stopp(&s[j][k], w); t += w << 16; dazu(&tempo[j][k], (u32)((u64)mb * 10240 * HZ / (t ? t : 1)));
        if (k) { angelegt = 0; if (remove(tmpn)) return "Messdatei laesst sich nicht loeschen"; }
    }
    SAG((zeile, "\r\nDatei %lu MB auf %c:, Schreiben einschliesslich Schliessen und AH=0Dh", mb, 'A' - 1 + lw)) titel("");
    for (k = 0; k < 2; k++) for (j = 0; j < 3; j++) { sprintf(t2, "%s, Block %u", k ? "Lesen" : "Schreiben", blk[j]); drucke(t2, &tempo[j][k], 1, "KB/s\r\n"); }
    titel("Zeitgeberinterrupt verspaetet"); leerlauf();
    for (k = 0; k < 2; k++) for (j = 0; j < 3; j++) { sprintf(t2, "%s, Block %u", k ? "Lesen" : "Schreiben", blk[j]); sp_druck(t2, &s[j][k]); }
    return 0;
}
static void hilfe(void)
{
    sag("KMESS [X:] [/G:MB] [/T:\"Text\"] [/O:Datei] [/K] [/2] [/P]  misst Kern und Platte, ab 386\r\n\r\n"
        "  X:       Laufwerk fuer die Messdatei, sonst das aktuelle\r\n"
        "  /G:MB    Groesse der Messdatei, 1 bis 256, sonst 4\r\n"
        "  /T:Text  Rechner, Karte, BIOS fuer das Ergebnis, bis zu sechsmal\r\n"
        "  /O:Datei haengt dort an statt an KMESS.TXT\r\n"
        "  /K       kurz: 1 MB und kurze Schleifen, nur zum Pruefen\r\n"
        "  /P       nur pruefen, ob KMESS verlorene Takte erkennt\r\n"
        "  /2       Zaehler 0 fuer die Messung in Betriebsart 2 stellen\r\n\r\n"
        "Strg+C oder Esc bricht ab. Die Messdatei KMESS$$$.TMP wird danach geloescht.\r\nGibt es sie schon, misst KMESS nicht.\r\n");
}
static int zeilelesen(void)                       /* 0 gut, 1 Hilfe, 2 falsch. Eigene Zerlegung: /T:"..." enthaelt Leerzeichen und Kommas */
{
    u8 __far *p = (u8 __far *)MK_FP(_psp, 0x80); int n = p[0], i, g = 0; char *q = cmd, *z; char e, c;
    if (n > 126) n = 126; for (i = 0; i < n; i++) cmd[i] = p[i + 1]; cmd[n] = 0;
    for (;;) {
        while (*q == ' ' || *q == 9 || *q == 13) q++; if (!*q) break;
        if (q[1] == ':' && (*q & 0xDF) >= 'A' && (*q & 0xDF) <= 'Z' && (!q[2] || q[2] == ' ')) { lw = (*q & 0xDF) - 'A' + 1; q += 2; continue; }
        if (*q != '/') return 2; c = (char)(q[1] >= 'a' ? q[1] - 32 : q[1]); if (!c) return 2; q += 2;
        if (c == '?') return 1; if (c == 'K') { kurz = 1; continue; } if (c == '2') { um2 = 1; continue; } if (c == 'P') { selbst = 1; continue; }
        if (*q++ != ':') return 2; e = ' '; if (*q == '"') { e = '"'; q++; } z = q; while (*q && *q != e) q++; if (*q) *q++ = 0;
        if (c == 'G') { mb = atol(z); g = 1; if (mb < 1 || mb > 256) return 2; } else if (c == 'T') { if (ntxt == MAXT) return 2; txt[ntxt++] = z; }
        else if (c == 'O' && *z && strlen(z) < sizeof outn) strcpy(outn, z); else return 2;
    }
    if (kurz && !g) mb = 1; return 0;
}
int main(void)
{
    static const char *art[3] = { "8086/8088", "", "286" }; struct find_t f; unsigned seg, u; const char *e; int k = klasse(), r;
    if (k < 3) { sag("KMESS braucht einen 386. Dieser Rechner: "); sag(art[k]); sag("\r\n"); return 1; }
    if (_osmajor < 3) { sag("KMESS braucht DOS ab 3.0\r\n"); return 1; }
    if ((r = zeilelesen()) != 0) { hilfe(); return r == 1 ? 0 : 1; }
    if (!lw) { _dos_getdrive(&u); lw = (int)u; } tmpn[0] = (char)('A' - 1 + lw);
    _harderr(fehler24); _dos_setvect(0x23, neu23);
    if (!selbst && (e = platz()) != 0) { sag("FEHLER: "); sag(e); sag("\r\n"); return 1; }
    if (!_dos_findfirst(tmpn, _A_HIDDEN | _A_SYSTEM | _A_RDONLY | _A_SUBDIR, &f)) { sag("FEHLER: "); sag(tmpn); sag(" gibt es schon und bleibt unberuehrt. KMESS misst nicht.\r\n"); return 1; }
    if (_dos_allocmem(4096, &seg)) { sag("FEHLER: zu wenig Speicher, 64 KB noetig\r\n"); return 1; }
    buf = (u8 __far *)MK_FP(((seg + 2047) >> 11) << 11, 0); _fmemset(buf, 0x5A, 32768U);   /* 32 KB ohne 64-KB-Grenze darin: sonst teilt DOS Diskettenzugriffe */
    r = um2; um2 = 0; if (zaehler_ok()) { if (!(roh_st & 2)) vorart = 0x34; } else if (!r) { sag("Zaehler 0 laesst sich nicht mit Read-back lesen, KMESS stellt ihn auf Betriebsart 2.\r\n"); r = 1; }
    if (r) { stell(0x34); um2 = 1; } if (!teiler_ok()) { weg8(); sag("FEHLER: der Zeitgeber laeuft nicht mit 18,2 Hz (residentes Programm?)\r\n"); return 1; }
    alt8 = _dos_getvect(8); hab8 = 1; _dos_setvect(8, neu8); outda = 1;
    kopf(k); sichern(); if (abbruch) return ende(1);
    if (selbst) { selbsttest(); return ende(0); }
    titel("Aufrufe ohne Plattenzugriff");
    aufruf("INT 21h AH=30h (Fassung)", 1, 0x3000); aufruf("INT 21h AH=2Ch (Uhrzeit)", 1, 0x2C00); aufruf("INT 21h AH=19h (Laufwerk)", 1, 0x1900);
    aufruf("IN von Port 61h", 2, 0); aufruf("IN von Port 64h", 3, 0); if (stopp()) return ende(2); sichern();
    if ((e = dateien()) != 0) return fehler(e); if (abbruch) return ende(2); sichern();
    _dos_freemem(seg); speicher();
    SAG((zeile, "\r\nVerspaetung: Stichprobe 18-mal je Sekunde, also Untergrenze der laengsten Interruptsperre; enthaelt den Weg vom IRQ zum Programm.\r\n"))
    SAG((zeile, "Gingen Takte verloren, ist der groesste Wert nur eine Untergrenze: mindestens ein halber (Betriebsart 3) oder ganzer Takt (2).\r\n"))
    SAG((zeile, "Ein - heisst: in diesem kurzen Durchgang kam kein Takt.\r\n"))
    if (uhrweg) SAG((zeile, "Die Echtzeituhr steht: verlorene Takte sind nicht erkannt, Tempo dann zu hoch.\r\n"))
    SAG((zeile, "KMESS fertig\r\n")) k = ende(0); if (!k) { sag("Ergebnis in "); sag(outn); sag("\r\n"); } return k;
}
