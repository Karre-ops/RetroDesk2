/* SETLIB.H - kleine Laufzeit fuer RD2SETUP.EXE statt stdio, getenv, spawn und Startcode der Watcom-Bibliothek: rund 15 KB weniger
 * auf der vollen Systemdiskette. Start in SETASM.ASM. SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
static union REGS lr; static struct SREGS ls;     /* alles hat DS = SS */
static int dosn(unsigned ax, const char *n)       /* INT 21h mit einem Namen in DX, 1 = ok */
{
    lr.x.ax = ax; lr.x.dx = (unsigned)n; lr.x.cx = 0; intdos(&lr, &lr); return !lr.x.cflag;
}
#define mkdir(n)  dosn(0x3900, n)
#define remove(n) dosn(0x4100, n)
static int umbenennen(const char *a, const char *b)
{
    segread(&ls); ls.es = ls.ds; lr.x.ax = 0x5600; lr.x.dx = (unsigned)a; lr.x.di = (unsigned)b; intdosx(&lr, &lr, &ls); return !lr.x.cflag;
}
static int auf(const char *n) { return dosn(0x3D00, n) ? lr.x.ax : -1; }
static int neue(const char *n) { return dosn(0x3C00, n) ? lr.x.ax : -1; }
static int zu(int f) { return _dos_close(f) == 0; }
static int lies(int f, void *b, unsigned n)       /* gelesene Bytes, -1 = Fehler */
{
    lr.x.ax = 0x3F00; lr.x.bx = f; lr.x.cx = n; lr.x.dx = (unsigned)b; intdos(&lr, &lr); return lr.x.cflag ? -1 : (int)lr.x.ax;
}
static int schreib(int f, const void *b, unsigned n)   /* 1 = alles geschrieben */
{
    lr.x.ax = 0x4000; lr.x.bx = f; lr.x.cx = n; lr.x.dx = (unsigned)b; intdos(&lr, &lr); return !lr.x.cflag && lr.x.ax == n;
}
static unsigned long ort(int f, long pos, unsigned char art)   /* Dateizeiger, neue Stelle; 0xFFFFFFFF = Fehler */
{
    lr.h.ah = 0x42; lr.h.al = art; lr.x.bx = f; lr.x.cx = (unsigned)((unsigned long)pos >> 16); lr.x.dx = (unsigned)pos; intdos(&lr, &lr);
    return lr.x.cflag ? 0xFFFFFFFFUL : ((unsigned long)lr.x.dx << 16) | lr.x.ax;
}
/* %s %c %u %d %X mit Breite, fuehrender 0, '-' (linksbuendig) und .n (nur %s); liefert die Laenge */
static int sprintf(char *d, const char *f, ...)
{
    unsigned *a = (unsigned *)(&f + 1); char *o = d, z[8]; const char *s; int br, gen, links, null, n; unsigned v, b;
    for (; *f; f++) {
        if (*f != '%') { *d++ = *f; continue; }
        links = null = br = 0; gen = 0x7FFF;
        if (*++f == '-') { links = 1; f++; }
        if (*f == '0') null = 1;
        while (*f >= '0' && *f <= '9') br = br * 10 + *f++ - '0';
        if (*f == '.') for (gen = 0, f++; *f >= '0' && *f <= '9'; ) gen = gen * 10 + *f++ - '0';
        z[7] = 0; s = z + 7; v = *a++;
        if (*f == 's') s = (const char *)v;
        else if (*f == 'c') { z[6] = (char)v; s = z + 6; }
        else for (b = *f == 'X' ? 16 : 10; ; v /= b) { *(char *)--s = "0123456789ABCDEF"[v % b]; if (v < b) break; }
        for (n = 0; s[n] && n < gen; n++) ;
        br -= n;
        if (!links) while (br-- > 0) *d++ = null ? '0' : ' ';
        while (n--) *d++ = *s++;
        while (br-- > 0) *d++ = ' ';
    }
    *d = 0; return (int)(d - o);
}
extern unsigned _psp;
static const char far *umgebung(const char *n)    /* Wert der Umgebungsvariable NAME= (mit =), 0 = fehlt; n = 0: Programmname dahinter */
{
    const char far *p = (const char far *)MK_FP(*(unsigned far *)MK_FP(_psp, 0x2C), 0); int l = n ? strlen(n) : 0;
    if (!FP_SEG(p)) return 0;
    while (*p) { if (n && !_fmemcmp(p, n, l)) return p + l; while (*p++) ; }
    return n ? 0 : p + 3;
}
static unsigned zahl(const char far **e, unsigned basis)
{
    unsigned v = 0, z;
    for (;; (*e)++) {
        z = (unsigned char)**e; z = z >= '0' && z <= '9' ? z - '0' : (z |= 0x20) >= 'a' && z <= 'f' ? z - 'a' + 10 : 99;
        if (z >= basis) return v;
        v = v * basis + z;
    }
}
static int starte(const char *p, const char *zeile)   /* Programm p mit Befehlszeile (beginnt mit ' '), Ausgabe nach NUL; Errorlevel, -1 = nicht gestartet */
{
    static char t[128]; static struct { unsigned env; char far *cmd; char far *f1; char far *f2; } pb; int h, alt, e = -1;
    t[0] = (char)strlen(zeile); strcpy(t + 1, zeile); strcat(t, "\r");
    pb.env = 0; pb.cmd = t; pb.f1 = pb.f2 = (char far *)MK_FP(_psp, 0x5C);
    lr.x.ax = 0x4500; lr.x.bx = 1; intdos(&lr, &lr); alt = lr.x.cflag ? -1 : lr.x.ax;
    if (dosn(0x3D01, "NUL")) { h = lr.x.ax; lr.x.ax = 0x4600; lr.x.bx = h; lr.x.cx = 1; intdos(&lr, &lr); zu(h); }
    segread(&ls); ls.es = ls.ds; lr.x.ax = 0x4B00; lr.x.dx = (unsigned)p; lr.x.bx = (unsigned)&pb; intdosx(&lr, &lr, &ls);
    if (!lr.x.cflag) { lr.x.ax = 0x4D00; intdos(&lr, &lr); e = lr.x.ax; }
    if (alt >= 0) { lr.x.ax = 0x4600; lr.x.bx = alt; lr.x.cx = 1; intdos(&lr, &lr); zu(alt); }
    return e;
}
