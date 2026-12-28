/* FCBNETZ.C - FCB-Aufrufe (INT 21h AH=0Fh bis 28h) auf einem Netzlaufwerk (CD ueber RDCD.COM, INT 2Fh AH=11h), test/fcbnetz.sh.
 * Aufruf: FCBNETZ D:   Der CD-Inhalt steht in fcbnetz.sh. Jede Zeile "FCB ..." vergleicht der Test, auch zwischen FreeDOS und RDKERN.SYS.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <dos.h>
#include <i86.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char B; typedef unsigned short W; typedef unsigned long D;
#pragma pack(1)
typedef struct { B lw; char name[11]; W block, satz; D gr; W datum, zeit; B res[8]; B cr; D rr; } FCB;
typedef struct { B ff, res[5], attr; FCB f; } XFCB;
#pragma pack()
static B dta[8300]; static B lw; static union REGS r;
static W ruf(B ah, void *p, W cx) { r.x.ax = (W)(ah << 8); r.x.dx = (W)p; r.x.cx = cx; int86(0x21, &r, &r); return r.h.al; }
static W fehler(void) { union REGS q; struct SREGS s; segread(&s); q.x.ax = 0x5900; q.x.bx = 0; int86x(0x21, &q, &q, &s); return q.x.ax; }
static void init(FCB *f, B l, const char *n) { memset(f, 0, sizeof *f); f->lw = l; memcpy(f->name, n, 11); }
static void setdta(void *p) { ruf(0x1A, p, 0); }
static D summe(const B *p, W n, D s) { while (n--) s = (s << 5 | s >> 27) + *p++; return s; }
static void suche(const char *was, B l, const char *n, int attr)
{
    static XFCB x; int k; B a, *z = dta; FCB *f = &x.f; void *p = attr < 0 ? (void *)f : (void *)&x;
    memset(&x, 0, sizeof x); x.ff = 0xFF; x.attr = (B)attr; init(f, l, n); memset(dta, 0xEE, 64);
    for (k = 0; k < 40; k++) {
        a = (B)ruf((B)(k ? 0x12 : 0x11), p, 0); if (a) break;
        z = attr < 0 ? dta : dta + 7; if (k < 9) printf("FCB %s: lw %d [%-11.11s] attr %02X gr %lu datum %d%s\n", was, z[0] - lw, z + 1, z[12], *(D *)(z + 29), *(W *)(z + 25) ? 1 : 0, attr >= 0 && (dta[0] != 0xFF || dta[6] != attr) ? " Kopf falsch" : "");
    }
    printf("FCB %s: %d Treffer, Ende AL %02X\n", was, k, a);
}
int main(int n, char **v)
{
    static FCB f, g, h; static XFCB x; W a, b, i, k; unsigned sg_; D s; B alt, zu;
    lw = (B)((v[1][0] & 0xDF) - 'A' + 1); (void)n; setbuf(stdout, 0); setdta(dta);
    /* oeffnen */
    init(&f, lw, "GROSS   BIN"); f.satz = 77; f.cr = 9; a = ruf(0x0F, &f, 0); printf("FCB auf: AL %02X lw %d satz %u gr %lu datum %d block %u\n", a, f.lw - lw, f.satz, f.gr, f.datum != 0, f.block);
    zu = (B)a;   /* laesst der Kern das Oeffnen nicht zu: Lesen auslassen, sonst haengt FreeDOS */
    init(&g, lw, "FEHLT   BIN"); a = ruf(0x0F, &g, 0); printf("FCB fehlt: AL %02X Fehler %u\n", a, fehler());
    init(&g, lw, "ORDNER     "); a = ruf(0x0F, &g, 0); printf("FCB Ordner auf: AL %02X\n", a);
    init(&g, lw, "GRO??   BIN"); a = ruf(0x0F, &g, 0); printf("FCB Muster auf: AL %02X\n", a); if (!a) ruf(0x10, &g, 0);
    init(&g, lw, "gross   bin"); a = ruf(0x0F, &g, 0); s = g.gr; b = a ? 0xFF : ruf(0x10, &g, 0); printf("FCB klein geschrieben: AL %02X gr %lu zu %02X\n", a, s, b);
    if (zu) goto namen;
    /* der Reihe nach */
    f.cr = 0; for (i = 0; i < 3; i++) { memset(dta, 0xEE, 256); a = ruf(0x14, &f, 0); printf("FCB lesen %u: AL %02X summe %08lX dahinter %02X block %u cr %u\n", i, a, summe(dta, 128, 0), dta[128], f.block, f.cr); }
    f.block = 2; f.cr = 85; for (i = 0; i < 4; i++) { memset(dta, 0xEE, 256); a = ruf(0x14, &f, 0); printf("FCB Ende %u: AL %02X summe %08lX dahinter %02X block %u cr %u\n", i, a, summe(dta, 128, 0), dta[128], f.block, f.cr); }
    /* wahlfrei */
    f.satz = 1000; f.rr = 17; memset(dta, 0xEE, 1100); a = ruf(0x21, &f, 0); printf("FCB wahlfrei: AL %02X summe %08lX dahinter %02X block %u cr %u rr %lu\n", a, summe(dta, 1000, 0), dta[1000], f.block, f.cr, f.rr & 0xFFFFFF);
    f.rr = 43; memset(dta, 0xEE, 1100); a = ruf(0x21, &f, 0); printf("FCB wahlfrei, letzter: AL %02X summe %08lX dahinter %02X\n", a, summe(dta, 1000, 0), dta[1000]);
    f.rr = 60; a = ruf(0x21, &f, 0); printf("FCB wahlfrei, hinter dem Ende: AL %02X\n", a);
    /* Bloecke, ganze Datei; dazwischen eine zweite */
    init(&g, lw, "ZWEI    TXT"); a = ruf(0x0F, &g, 0); printf("FCB zweite auf: AL %02X gr %lu\n", a, g.gr); g.satz = 1; g.rr = 0;
    f.satz = 512; f.rr = 0;
    for (s = 0, i = 0; i < 12; i++) {
        memset(dta, 0, sizeof dta); a = ruf(0x27, &f, 16); k = r.x.cx; s = summe(dta, k * 512, s); if (a) printf("FCB Block %u: AL %02X CX %u\n", i, a, k); if (!k) break;
        if (i == 1) { a = ruf(0x27, &g, 5); printf("FCB zweite: AL %02X CX %u [%.5s] rr %lu\n", a, r.x.cx, dta, g.rr); }
    }
    printf("FCB Bloecke: summe %08lX rr %lu\n", s, f.rr & 0xFFFFFF);
    a = ruf(0x24, &f, 0); printf("FCB 24h: rr %lu\n", f.rr & 0xFFFFFF);
    f.satz = 100; f.rr = 0; a = ruf(0x27, &f, 0); printf("FCB Block 0 Saetze: AL %02X CX %u\n", a, r.x.cx);
    /* verschobener FCB */
    h = f; memset(&f, 0, sizeof f); h.satz = 128; h.rr = 5; a = ruf(0x21, &h, 0); printf("FCB kopiert: AL %02X summe %08lX\n", a, summe(dta, 128, 0));
    /* Groesse */
    init(&f, lw, "GROSS   BIN"); f.satz = 128; a = ruf(0x23, &f, 0); printf("FCB 23h: AL %02X rr %lu\n", a, f.rr & 0xFFFFFF);
    init(&f, lw, "FEHLT   BIN"); f.satz = 128; a = ruf(0x23, &f, 0); printf("FCB 23h fehlt: AL %02X\n", a);
    /* schreiben */
    f = h; f.satz = 128; f.block = 0; f.cr = 0; memset(dta, 'X', 512); a = ruf(0x15, &f, 0); printf("FCB schreiben 15h: AL %02X\n", a);
    f.rr = 1; a = ruf(0x22, &f, 0); printf("FCB schreiben 22h: AL %02X\n", a);
    f.rr = 1; a = ruf(0x28, &f, 2); printf("FCB schreiben 28h: AL %02X CX %u\n", a, r.x.cx);
    f.rr = 1; a = ruf(0x28, &f, 0); printf("FCB kuerzen 28h: AL %02X\n", a);
    f.rr = 0; f.satz = 128; memset(dta, 0, 128); a = ruf(0x21, &f, 0); printf("FCB danach lesen: AL %02X summe %08lX gr %lu\n", a, summe(dta, 128, 0), f.gr);
    a = ruf(0x10, &f, 0); printf("FCB zu: AL %02X\n", a); a = ruf(0x10, &g, 0); printf("FCB zweite zu: AL %02X\n", a);
    /* 64 KB auf einmal: passt nicht in CX. FreeDOS meldet dafuer AL=02, der Test vergleicht diese Zeilen dort nicht */
    if (!_dos_allocmem(0x1000, &sg_)) {
        B __far *q = (B __far *)MK_FP(sg_, 0); struct SREGS sg; D j; static char t[] = "D:\\TIEF"; r.x.ax = 0x3B00; t[0] = (char)(lw + 64); r.x.dx = (W)t; int86(0x21, &r, &r);
        init(&f, 0, "LANG    BIN"); f.lw = lw; a = ruf(0x0F, &f, 0); printf("FCB 64 KB auf: AL %02X gr %lu\n", a, f.gr); f.satz = 128; f.rr = 0; segread(&sg); sg.ds = sg_; r.x.ax = 0x1A00; r.x.dx = 0; int86x(0x21, &r, &r, &sg);
        for (i = 0; i < 4; i++) { for (j = 0; j < 65536UL; j++) q[(W)j] = 0xEE; a = ruf(0x27, &f, 512); b = r.x.cx; for (s = j = 0; j < 65536UL; j++) s = (s << 5 | s >> 27) + q[(W)j]; printf("FCB 64 KB, %u: AL %02X CX %u summe %08lX rr %lu\n", i, a, b, s, f.rr & 0xFFFFFF); }
        ruf(0x10, &f, 0); setdta(dta); _dos_freemem(sg_); t[3] = 0; r.x.ax = 0x3B00; r.x.dx = (W)t; int86(0x21, &r, &r);
    } else printf("FCB 64 KB: kein Speicher\n");
namen:
    init(&g, lw, "NEU     TXT"); a = ruf(0x16, &g, 0); printf("FCB anlegen: AL %02X\n", a); if (!a) ruf(0x10, &g, 0);
    init(&g, lw, "ZWEI    TXT"); a = ruf(0x16, &g, 0); printf("FCB leeren: AL %02X\n", a); if (!a) ruf(0x10, &g, 0);
    init(&g, lw, "ZWEI    TXT"); a = ruf(0x13, &g, 0); printf("FCB loeschen: AL %02X\n", a);
    init(&g, lw, "????????TXT"); a = ruf(0x13, &g, 0); printf("FCB loeschen mit Muster: AL %02X\n", a);
    init(&g, lw, "ZWEI    TXT"); memcpy((B *)&g + 17, "DREI    TXT", 11); a = ruf(0x17, &g, 0); printf("FCB umbenennen: AL %02X\n", a);
    memset(&x, 0, sizeof x); x.ff = 0xFF; x.attr = 8; init(&x.f, lw, "NEUERNAME  "); a = ruf(0x16, &x, 0); printf("FCB Name der CD anlegen: AL %02X\n", a);
    memset(&x, 0, sizeof x); x.ff = 0xFF; x.attr = 8; init(&x.f, lw, "???????????"); a = ruf(0x13, &x, 0); printf("FCB Name der CD loeschen: AL %02X\n", a);
    init(&f, lw, "ZWEI    TXT"); a = ruf(0x0F, &f, 0); s = f.gr; b = a ? 0xFF : ruf(0x10, &f, 0); printf("FCB ZWEI.TXT noch da: AL %02X gr %lu zu %02X\n", a, s, b);
    /* suchen */
    suche("alle", lw, "???????????", -1); suche("Muster", lw, "ZW??????TXT", -1); suche("nichts", lw, "FEHLT   ???", -1); suche("mit Ordnern", lw, "???????????", 0x10); suche("Name", lw, "???????????", 8);
    init(&f, lw, "???????????"); init(&g, lw, "?????   TXT"); init(&h, 1, "???????????"); a = ruf(0x11, &f, 0); printf("FCB verschraenkt 1: %02X %.11s\n", a, dta + 1);
    a = ruf(0x11, &g, 0); printf("FCB verschraenkt 2: %02X %.11s\n", a, dta + 1); a = ruf(0x11, &h, 0); printf("FCB verschraenkt A: %02X\n", a);
    for (i = 0; i < 3; i++) {
        a = ruf(0x12, &f, 0); printf("FCB verschraenkt 1: %02X %.11s\n", a, a ? (B *)"" : dta + 1); a = ruf(0x12, &g, 0); printf("FCB verschraenkt 2: %02X %.11s\n", a, a ? (B *)"" : dta + 1);
        a = ruf(0x12, &h, 0); printf("FCB verschraenkt A: %02X\n", a);
    }
    /* aktuelles Laufwerk und aktueller Ordner */
    r.h.ah = 0x19; int86(0x21, &r, &r); alt = r.h.al; r.h.ah = 0x0E; r.h.dl = (B)(lw - 1); int86(0x21, &r, &r); r.x.ax = 0x3B00; r.x.dx = (W)"\\ORDNER"; int86(0x21, &r, &r); printf("FCB CD ORDNER: %d\n", r.x.cflag & 1);
    init(&f, 0, "INNEN   TXT"); a = ruf(0x0F, &f, 0); printf("FCB Vorgabe auf: AL %02X lw %d gr %lu\n", a, f.lw - lw, f.gr); if (!a) { memset(dta, 0, 128); a = ruf(0x14, &f, 0); printf("FCB Vorgabe lesen: AL %02X [%.5s]\n", a, dta); a = ruf(0x10, &f, 0); printf("FCB Vorgabe zu: AL %02X\n", a); }
    suche("im Ordner", 0, "???????????", 0x10); init(&f, 0, "GROSS   BIN"); a = ruf(0x0F, &f, 0); printf("FCB nur in der Wurzel: AL %02X\n", a);
    r.x.ax = 0x3B00; r.x.dx = (W)"\\"; int86(0x21, &r, &r); r.h.ah = 0x0E; r.h.dl = alt; int86(0x21, &r, &r);
    /* viele offene FCB: der aelteste weicht */
    if (!zu) { static FCB m[30];
      for (b = i = 0; i < 30; i++) { init(&m[i], lw, i & 1 ? "ZWEI    TXT" : "GROSS   BIN"); if (ruf(0x0F, &m[i], 0)) b++; } printf("FCB dreissig offen: %u gescheitert\n", b);
      for (b = i = 0; i < 30; i++) { memset(dta, 0xEE, 128); a = ruf(0x14, &m[i], 0); if (a == 1 || dta[0] != (i & 1 ? 'Z' : 0)) b++; } printf("FCB dreissig gelesen: %u gescheitert\n", b);
      for (i = 0; i < 30; i++) ruf(0x10, &m[i], 0); }
    printf("FCB ENDE\n"); return 0;
}
