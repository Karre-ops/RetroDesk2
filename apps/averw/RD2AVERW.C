/* RD2AVERW.C - Softwareverwaltung (08.12.2026): RD2-Anwendungen aus RDP-Paketen installieren, auflisten,
 * verschieben und deinstallieren. Format und Ablauf: docs/SOFTWAREVERWALTUNG.md
 *
 *   RD2AVERW                    Liste der installierten Anwendungen (RD-Menue "Softwareverwaltung")
 *   RD2AVERW pfad\NAME.RDP      Paket installieren (die Shell ruft es beim Oeffnen einer .RDP-Datei)
 *   RD2AVERW /D KURZNAME        Anwendung deinstallieren
 *   RD2AVERW /M KURZNAME ZIEL   Anwendung in den Ordner ZIEL verschieben
 * Vorangestelltes "T ": Testmodus fuer test/averw.sh (keine Rueckfragen, Vorgabeziel, Meldungen auf COM1).
 *
 * RDP = ZIP (gespeichert oder Deflate, Kern von RDZIP) mit INSTALL.INI:
 *   [Paket]   Name=Burgenkampf  Kurzname=BURGEN  Version=1.2  Hersteller=Karsten
 *             Programm=BURGEN.EXE  Symbol=BURGEN.RDB  Platz=850 KB (oder 2 MB; fehlt es: aus dem Paket berechnet)
 *   [Voraussetzungen] CPU=386  FPU=1  32Bit=1  Grafik=VGA  Farben=16  RAM=400  XMS=1024  Klang=1  Netz=1  Maus=1
 *             (alles freiwillig; nicht Erfuelltes wird angezeigt und gewarnt, installieren geht trotzdem)
 *   [Dateien] 1=BURGEN.EXE  2=DATEN\  (Ordner mit allem darin)  oder  1=*  (alles im Paket)
 * Ergebnis: Dateien in <Ziel> (Vorgabe <RD2>\RD2APPS\<Kurzname>), Eintrag in <RD2>\RD2AVERW.INI
 *   ([Anwendungen] 1=KURZNAME ..., [KURZNAME] Name, Version, Hersteller, Ordner, Programm, Symbol, Paket, Dateien),
 *   Symbol in <RD2>\APPS2SYM.DAT (wie FARBSYM.DAT: char name[8], WORD nr, WORD laenge, RDB1; der Kern zeichnet
 *   es fuer das Startprogramm). Die Shell liest das Menue RD2-Programme neu (Nachricht "RD2_PROGRAMME").
 */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "ZK.H"

#define MAXE   160                                /* Eintraege im Paket */
#define MAXA   12                                 /* Anwendungen (Menue RD2-Programme der Shell) */
#define SYMMAX 8192                               /* Symboldatei im Paket hoechstens */
#define ID_LISTE 40
#define ID_INFO  41
#define ID_INST  21
#define ID_DEINST 22
#define ID_VERSCH 23
#define ID_NAME  42
#define ID_ZIEL  20
#define ID_PLATZ 43

typedef struct { char n[64]; BYTE meth; WORD flags; DWORD crc, cs, us, off; } ZE;
static HINST hi; static BYTE test;
static char home[68], arch[80], ziel[80], tini[80], t[240], kurz[10], prog[68], symb[16], name[32], vers[16], herst[32];
static char pfad[132];                            /* Baum loeschen/kopieren: wird je Ebene verlaengert */
static HMEM hze, hio, hfe, hein; static ZE FAR *ze; static BYTE FAR *io; static WORD nz;
static short qf, zf; static DWORD rest, crc, anz; static BYTE FAR *mz; static WORD mmax;   /* mz: in den Speicher entpacken */
static char kl[MAXA][10]; static WORD nk;         /* Liste [Anwendungen] */
static const char ini[] = "RD2AVERW.INI", pk[] = "Paket", da[] = "Dateien", an[] = "Anwendungen", sdat[] = "APPS2SYM.DAT";

/* ---------------- kleine Helfer ---------------- */
static WORD slen(LPCSTR s) { WORD n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, LPCSTR s, WORD n) { WORD i = 0; while (i + 1 < n && s[i]) { d[i] = s[i]; i++; } d[i] = 0; }
static void scat(char *d, LPCSTR s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, (WORD)(n - l)); }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static int gleich(LPCSTR a, LPCSTR b) { while (*a && gr(*a) == gr(*b)) { a++; b++; } return !*a && !*b; }
static int vorn(LPCSTR a, LPCSTR v) { while (*v && gr(*a) == gr(*v)) { a++; v++; } return !*v; }   /* a beginnt mit v */
static void zahl(char *d, WORD v) { char b[6]; WORD i = 0; do b[i++] = (char)('0' + v % 10); while ((v /= 10) && i < 5); while (i) *d++ = b[--i]; *d = 0; }
static WORD rw(const BYTE FAR *p) { return (WORD)(p[0] | (p[1] << 8)); }
static DWORD rl(const BYTE FAR *p) { return rw(p) | ((DWORD)rw(p + 2) << 16); }
static void fmt(char *d, LPCSTR f, LPCSTR a, LPCSTR b, LPCSTR c, WORD n)   /* %s nacheinander durch a, b, c */
{
    WORD i = 0; LPCSTR q;
    while (*f && i + 1 < n) {
        if (f[0] == '%' && f[1] == 's') { for (q = a ? a : ""; *q && i + 1 < n; q++) d[i++] = *q; a = b; b = c; c = 0; f += 2; }
        else d[i++] = *f++;
    }
    d[i] = 0;
}
static void pr(LPCSTR a, LPCSTR b) { char z[120]; scpy(z, "RD2AVERW: ", sizeof z); scat(z, a, sizeof z); if (b) scat(z, b, sizeof z); DbgPrint(z); }
static short frage(HWND o, WORD id, LPCSTR a, LPCSTR b, LPCSTR c, WORD flags)
{
    fmt(t, StrGet(hi, id), a, b, c, sizeof t);
    if (test) { pr("Meldung ", t); return (flags & 0x0F) == MB_YESNO || (flags & 0x0F) == MB_YESNOCANCEL ? ID_YES : ID_OK; }
    return MsgBox(o, t, StrGet(hi, 1), flags);
}
static void hpfad(char *d, LPCSTR n) { scpy(d, home, 80); scat(d, n, 80); }   /* <RD2>\n */
static void melden(void)                          /* Shell liest das Menue RD2-Programme neu */
{
    TASKINFO ti; HTASK k; WORD m = MsgRegister("RD2_PROGRAMME");
    for (k = TaskFirst(&ti); k; k = TaskNext(k, &ti)) PostTask(k, m, 0, 0);
}
static int ordner(const char *p)                  /* Ordner samt Zwischenordnern anlegen */
{
    char b[80]; WORD i; FINDDATA fd;
    for (i = 0; p[i] && i < 79; i++) {
        b[i] = p[i];
        if ((p[i] == '\\' && i > 2) || !p[i + 1]) {
            b[p[i] == '\\' ? i : i + 1] = 0;
            if (FileFindFirst(b, FA_DIR, &fd) || !(fd.attr & FA_DIR)) DirMake(b);
            b[i] = p[i];
        }
    }
    return !FileFindFirst(p, FA_DIR, &fd) && (fd.attr & FA_DIR);
}
static int voll(LPCSTR o)                         /* Ordner o gibt es und er ist nicht leer */
{
    FINDDATA fd; WORD w; char p[80];
    scpy(p, o, sizeof p); scat(p, "\\*.*", sizeof p);
    w = FileFindFirst(p, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | FA_ARCH, &fd);
    while (!w && fd.name[0] == '.') w = FileFindNext(&fd);
    return !w;
}
static void schraeg(char *p, WORD n) { WORD l = slen(p); if (l && p[l - 1] != '\\' && l + 1 < n) { p[l] = '\\'; p[l + 1] = 0; } }
static void ohne_schraeg(char *p) { WORD l = slen(p); if (l > 3 && p[l - 1] == '\\') p[l - 1] = 0; }
/* Ordner darf geloescht werden: X:\..., nicht die Wurzel, nicht RD2 selbst und kein Ordner ueber RD2 */
static int loeschbar(LPCSTR o)
{
    char h[68]; WORD l = slen(o);
    if (l <= 3 || o[1] != ':' || o[2] != '\\') return 0;
    scpy(h, home, sizeof h); ohne_schraeg(h);
    if (gleich(o, h)) return 0;
    return !(vorn(h, o) && (h[l] == '\\' || !h[l]));
}

/* ---------------- Liste der Anwendungen (RD2AVERW.INI) ---------------- */
static void liste_lesen(void)
{
    char z[4];
    for (nk = 0; nk < MAXA; nk++) { zahl(z, nk + 1); if (!ProfileGetStr(ini, an, z, "", kl[nk], 9) || !kl[nk][0]) break; }
}
static WORD ifeh;                                 /* Fehler seit ini_neu() */
static void ini_neu(void) { ProfileSave(); ifeh = 0; }   /* fremde Fehler von vorher zaehlen nicht */
static void iset(LPCSTR sec, LPCSTR k, LPCSTR v) { ifeh |= ProfileSetStr(ini, sec, k, v); }
static BOOL ini_ok(void) { ifeh |= ProfileSave(); if (ifeh) pr("nicht geschrieben ", ini); return (BOOL)!ifeh; }
static void liste_schreiben(WORD alt)             /* alt: bisherige Anzahl (ueberzaehlige Schluessel weg) */
{
    char z[4]; WORD i;
    for (i = 0; i < nk; i++) { zahl(z, i + 1); iset(an, z, kl[i]); }
    for (; i < alt; i++) { zahl(z, i + 1); iset(an, z, 0); }
}
static WORD finde(LPCSTR k) { WORD i; for (i = 0; i < nk && !gleich(kl[i], k); i++) ; return i; }
static void abschnitt_weg(LPCSTR sec)             /* [sec] samt Inhalt aus RD2AVERW.INI (Profile kennt das nicht) */
{
    char p[80]; short f; long n; HMEM h; char FAR *b; WORD i, a = 0xFFFF, e, l = slen(sec), k;
    TaskYield();                                  /* INI-Zwischenspeicher des Kerns schreiben */
    hpfad(p, ini);
    if ((f = FileOpen(p, FO_READ)) < 0) return;
    n = FileSeek(f, 0, FS_END); FileSeek(f, 0, FS_SET);
    if (n <= 0 || n > 16000L || !(h = MemAlloc(n + 1, MEM_MOVABLE))) { FileClose(f); return; }
    b = (char FAR *)MemLock(h);
    if (FileRead(f, b, (WORD)n) != (WORD)n) { FileClose(f); MemUnlock(h); MemFree(h); return; }
    FileClose(f);
    for (i = 0; i < (WORD)n; ) {                  /* Zeile "[sec]" suchen */
        if (b[i] == '[') { for (k = 0; k < l && gr(b[i + 1 + k]) == gr(sec[k]); k++) ; if (k == l && b[i + 1 + l] == ']') { a = i; break; } }
        while (i < (WORD)n && b[i] != '\n') i++;
        i++;
    }
    if (a != 0xFFFF) {
        for (e = a; e < (WORD)n; ) { while (e < (WORD)n && b[e] != '\n') e++; e++; if (e < (WORD)n && b[e] == '[') break; }
        if (e > (WORD)n) e = (WORD)n;
        for (i = 0; e + i < (WORD)n; i++) b[a + i] = b[e + i];
        FileSaveSafe(p, b, (DWORD)n - (e - a));
    }
    MemUnlock(h); MemFree(h);
}

/* ---------------- Symbole (APPS2SYM.DAT) ---------------- */
static void symname(char *d, LPCSTR prg)          /* Startprogramm -> Schluessel (Dateiname ohne Endung, gross) */
{
    LPCSTR q = prg, s; WORD i;
    for (s = prg; *s; s++) if (*s == '\\' || *s == '/' || *s == ':') q = s + 1;
    for (i = 0; i < 8 && q[i] && q[i] != '.'; i++) d[i] = gr(q[i]);
    d[i] = 0;
}
/* Eintraege mit Schluessel k entfernen und (neu != 0) den neuen anhaengen; 0 = ok */
static WORD sym_setzen(LPCSTR k, const BYTE FAR *neu, WORD nl)
{
    char p[80], n8[8]; short f; long n = 0; HMEM h; BYTE FAR *b; WORD i, j = 0, l, r; BYTE treffer;
    hpfad(p, sdat);
    for (i = 0; i < 8; i++) n8[i] = (char)(i < slen(k) ? k[i] : 0);
    if ((f = FileOpen(p, FO_READ)) >= 0) { n = FileSeek(f, 0, FS_END); FileSeek(f, 0, FS_SET); }
    if (n < 0 || n + nl + 12 > 60000L) { if (f >= 0) FileClose(f); return 1; }
    if (!(h = MemAlloc(n + nl + 12, MEM_MOVABLE))) { if (f >= 0) FileClose(f); return 1; }
    b = (BYTE FAR *)MemLock(h);
    if (f >= 0) { if (n && FileRead(f, b, (WORD)n) != (WORD)n) n = 0; FileClose(f); }
    for (i = 0; i + 12 <= (WORD)n; ) {            /* behalten, was nicht k ist */
        l = rw(b + i + 10);
        if ((DWORD)i + 12 + l > (DWORD)n) break;
        for (treffer = 1, r = 0; r < 8; r++) if (b[i + r] != (BYTE)n8[r]) treffer = 0;
        if (!treffer) { if (j != i) for (r = 0; r < 12 + l; r++) b[j + r] = b[i + r]; j += 12 + l; }
        i += 12 + l;
    }
    if (neu) {
        for (r = 0; r < 8; r++) b[j + r] = (BYTE)n8[r];
        b[j + 8] = 1; b[j + 9] = 0; b[j + 10] = (BYTE)nl; b[j + 11] = (BYTE)(nl >> 8);
        for (r = 0; r < nl; r++) b[j + 12 + r] = neu[r];
        j += 12 + nl;
    }
    r = j ? FileSaveSafe(p, b, j) : (FileDelete(p), 0);
    MemUnlock(h); MemFree(h);
    return r;
}

static void symweg(LPCSTR s)                      /* Symbol s entfernen, wenn es keine Anwendung der Liste mehr nutzt */
{
    char w[10]; WORD j;
    for (j = 0; j < nk; j++) if (ProfileGetStr(ini, kl[j], "Symbol", "", w, 9) && gleich(w, s)) return;
    sym_setzen(s, 0, 0); pr("Symbol weg ", s);
}

/* ---------------- Paket lesen (ZIP-Inhaltsverzeichnis) ---------------- */
static BYTE speicher(void)
{
    if (!hze && (!(hze = MemAlloc((DWORD)MAXE * sizeof(ZE), MEM_MOVABLE)) || !(hio = MemAlloc(4096, MEM_MOVABLE)))) return 0;
    if (!hfe && (!(hfe = MemAlloc(32768UL, MEM_MOVABLE)) || !(hein = MemAlloc(2048, MEM_MOVABLE)))) return 0;
    ze = (ZE FAR *)MemLock(hze); io = (BYTE FAR *)MemLock(hio);
    return ze && io;
}
static void frei(void)
{
    if (hze) { MemUnlock(hze); MemFree(hze); hze = 0; }
    if (hio) { MemUnlock(hio); MemFree(hio); hio = 0; }
    if (hfe) { MemFree(hfe); hfe = 0; }
    if (hein) { MemFree(hein); hein = 0; }
}
static WORD laden(void)                           /* 0 = ok, sonst Text-Nr. */
{
    short f; long g, p; WORD n, i, k, j, ne, bn = 0, bp = 0;
    nz = 0;
    if ((f = FileOpen(arch, FO_READ)) < 0) return 20;
    g = FileSeek(f, 0, FS_END);
    p = g > 4096 ? g - 4096 : 0;
    FileSeek(f, p, FS_SET); n = FileRead(f, io, 4096);
    for (k = n >= 22 ? n - 22 + 1 : 0; k-- > 0; ) if (io[k] == 'P' && io[k + 1] == 'K' && io[k + 2] == 5 && io[k + 3] == 6) break;
    if (n < 22 || k == 0xFFFF) { FileClose(f); return 21; }
    ne = rw(io + k + 10);
    if (rl(io + k + 16) + rl(io + k + 12) > (DWORD)g) { FileClose(f); return 21; }
    FileSeek(f, (long)rl(io + k + 16), FS_SET);
    for (i = 0; i < ne; i++) {
        WORD ln, lx, lk; const BYTE FAR *h; ZE FAR *e;
        if (bn - bp < 46 + 255) {
            for (j = 0; bp + j < bn; j++) io[j] = io[bp + j];
            bn = (WORD)(bn - bp); bp = 0;
            bn += FileRead(f, io + bn, (WORD)(4096 - bn));
        }
        if (bn - bp < 46 || rl(io + bp) != 0x02014B50UL) { FileClose(f); return 21; }
        if (nz >= MAXE) { FileClose(f); return 22; }
        h = io + bp; e = &ze[nz];
        e->flags = rw(h + 8); e->meth = (BYTE)rw(h + 10); e->crc = rl(h + 16); e->cs = rl(h + 20); e->us = rl(h + 24);
        ln = rw(h + 28); lx = rw(h + 30); lk = rw(h + 32); e->off = rl(h + 42);
        for (j = 0; j < ln && j < 63 && bp + 46 + j < bn; j++) { char c = (char)h[46 + j]; e->n[j] = c == '/' ? '\\' : gr(c); }
        e->n[j] = 0;
        bp += 46 + ln;
        if (bp > bn) { FileClose(f); return 21; }
        if ((DWORD)lx + lk <= (DWORD)(bn - bp)) bp += lx + lk;
        else { long s = (long)lx + lk - (bn - bp); bn = bp = 0; FileSeek(f, s, FS_CUR); }
        nz++;
    }
    FileClose(f);
    return 0;
}
static WORD eintrag(LPCSTR n)                     /* Eintrag im Paket (Name gross, \), 0xFFFF = fehlt */
{
    WORD i; for (i = 0; i < nz; i++) if (gleich(ze[i].n, n)) return i;
    return 0xFFFF;
}
static void normal(char *d, LPCSTR s, WORD n)     /* Angabe aus INSTALL.INI: gross, \ statt /, ohne fuehrendes \ */
{
    WORD i = 0;
    while (*s == ' ' || *s == '\\' || *s == '/') s++;
    for (; *s && i + 1 < n; s++) d[i++] = *s == '/' ? '\\' : gr(*s);
    while (i && d[i - 1] == ' ') i--;
    d[i] = 0;
}

/* ---------------- Entpacken ---------------- */
static WORD lies(void *u, BYTE FAR *b, WORD n)
{
    WORD r; (void)u;
    if ((DWORD)n > rest) n = (WORD)rest;
    if (!n) return 0;
    r = FileRead(qf, b, n);
    rest -= r;
    return r;
}
static WORD schreib(void *u, const BYTE FAR *b, WORD n)
{
    WORD i; (void)u;
    crc = CrcRechne(crc, b, n);
    if (zf >= 0) { if (FileWrite(zf, b, n) != n) return 0; }
    else if (mz) { if (anz + n > mmax) return 0; for (i = 0; i < n; i++) mz[(WORD)anz + i] = b[i]; }
    anz += n;
    return n;
}
static void dosname(char *d, LPCSTR s, WORD sl)   /* ein Namensteil -> 8.3 (wie RDZIP) */
{
    WORD i = 0, k = 0, p = 0xFFFF, j, e;
    for (j = 0; j < sl; j++) if (s[j] == '.') p = j;
    while (k < sl && s[k] == '.') k++;
    for (j = k; j < (p == 0xFFFF || p < k ? sl : p) && i < 8; j++) {
        char c = gr(s[j]);
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '!' || c == '#' || c == '$' || c == '%' || c == '&' || c == '@' || c == '~' || (BYTE)c >= 128)) c = '_';
        d[i++] = c;
    }
    if (!i) d[i++] = '_';
    if (p != 0xFFFF && p >= k) {
        d[i++] = '.';
        for (e = 0, j = p + 1; j < sl && e < 3; j++, e++) { char c = gr(s[j]); if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) c = '_'; d[i++] = c; }
        if (!e) i--;
    }
    d[i] = 0;
}
static BYTE zielpfad(char *p, WORD n, LPCSTR zn)  /* ziel + Name (8.3), Ordner anlegen; 0 = nur Ordner */
{
    WORD a = 0, b; char c[13];
    scpy(p, ziel, n);
    for (;;) {
        for (b = a; zn[b] && zn[b] != '\\'; b++) ;
        if (b > a && !(b - a == 1 && zn[a] == '.') && !(b - a == 2 && zn[a] == '.' && zn[a + 1] == '.')) {
            dosname(c, zn + a, (WORD)(b - a)); scat(p, c, n);
            if (zn[b]) { DirMake(p); scat(p, "\\", n); }
        }
        if (!zn[b]) return (BYTE)(b > 0 && zn[b - 1] != '\\');
        a = (WORD)(b + 1);
        if (!zn[a]) return 0;
    }
}
#include "../../src/ctl/GERAET.H"
/* Eintrag i entpacken: nach Datei p (p != 0) oder in den Speicher m (hoechstens mx Bytes). 0 = ok, sonst Text-Nr. */
static WORD eine(WORD i, LPCSTR p, BYTE FAR *m, WORD mx)
{
    ZE FAR *e = &ze[i]; WORD r = 0, lh, n;
    if (e->flags & 1) return 31;
    if (e->meth != 0 && e->meth != 8) return 32;
    zf = -1; mz = m; mmax = mx;
    if (p) for (n = 0; p[n]; n++) if (p[n] == '\\' && geraet(p + n + 1)) return 34;   /* AUX.C ...: nie ins Geraet schreiben */
    if (p && (zf = FileCreate(p, 0)) < 0) return 34;
    FileSeek(qf, (long)e->off, FS_SET);
    if (FileRead(qf, io, 30) != 30 || rl(io) != 0x04034B50UL) r = ZE_DATEN;
    else {
        lh = rw(io + 26) + rw(io + 28);
        FileSeek(qf, (long)(e->off + 30 + lh), FS_SET);
        rest = e->cs; crc = 0xFFFFFFFFUL; anz = 0; zk_abbruch = 0;
        if (e->meth == 0) { while ((n = lies(0, io, 4096)) != 0) if (schreib(0, io, n) != n) { r = ZE_SCHREIB; break; } }
        else {
            BYTE FAR *fw = (BYTE FAR *)MemLock(hfe), FAR *eb = (BYTE FAR *)MemLock(hein);
            r = fw && eb ? Inflate(lies, schreib, 0, fw, eb, 2048) : ZE_DATEN;
            MemUnlock(hfe); MemUnlock(hein);
        }
        crc ^= 0xFFFFFFFFUL;
        if (!r && (crc != e->crc || anz != e->us)) r = ZE_DATEN;
    }
    if (zf >= 0) { if (FileClose(zf)) r = ZE_SCHREIB; if (r) FileDelete(p); }
    return r ? (r == ZE_SCHREIB ? 36 : 37) : 0;
}
static WORD gehoert(LPCSTR n)                     /* Eintrag n steht in [Dateien] von tini */
{
    char key[4], w[68], s[68]; WORD k, l;
    for (k = 1; k < 100; k++) {
        zahl(key, k);
        if (!ProfileGetStr(tini, da, key, "", w, sizeof w) || !w[0]) break;
        normal(s, w, sizeof s); l = slen(s);
        if (!l) continue;
        if (s[0] == '*' && !s[1]) return 1;
        if (gleich(n, s)) return 1;
        if (s[l - 1] == '\\' ? vorn(n, s) : (vorn(n, s) && n[l] == '\\')) return 1;
    }
    return 0;
}

/* ---------------- Baum loeschen / kopieren (pfad wird je Ebene verlaengert) ---------------- */
static WORD loeschen(void)                        /* Inhalt von pfad (endet mit \) und den Ordner selbst; 0 = ok */
{
    FINDDATA fd; WORD l = slen(pfad), r = 0, w;
    if (l + 14 >= sizeof pfad) return 1;
    for (;;) {                                    /* immer wieder von vorn: Loeschen stoert das Weitersuchen nicht */
        pfad[l] = 0; scat(pfad, "*.*", sizeof pfad);
        w = FileFindFirst(pfad, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | FA_ARCH, &fd);
        while (!w && fd.name[0] == '.') w = FileFindNext(&fd);
        if (w) break;
        pfad[l] = 0; scat(pfad, fd.name, sizeof pfad);
        if (fd.attr & FA_DIR) { scat(pfad, "\\", sizeof pfad); if (loeschen()) { r = 1; break; } }
        else { if (fd.attr & FA_RDONLY) FileAttr(pfad, 0, 1); if (FileDelete(pfad)) { r = 1; break; } }
    }
    pfad[l] = 0;
    if (l > 3) { pfad[l - 1] = 0; if (DirRemove(pfad)) r = 1; pfad[l - 1] = '\\'; }
    return r;
}
static char nach[132];
static WORD kopieren(void)                        /* pfad\* nach nach\* (beide enden mit \); 0 = ok */
{
    FINDDATA fd; WORD l = slen(pfad), m = slen(nach), w, n; short a, b; WORD r = 0;
    if (l + 14 >= sizeof pfad || m + 14 >= 67) return 1;
    scat(pfad, "*.*", sizeof pfad);
    for (w = FileFindFirst(pfad, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | FA_ARCH, &fd); !w && !r; w = FileFindNext(&fd)) {
        if (fd.name[0] == '.') continue;
        pfad[l] = 0; scat(pfad, fd.name, sizeof pfad); nach[m] = 0; scat(nach, fd.name, sizeof nach);
        if (fd.attr & FA_DIR) {
            DirMake(nach); scat(pfad, "\\", sizeof pfad); scat(nach, "\\", sizeof nach);
            r = kopieren();
        } else {
            if ((a = FileOpen(pfad, FO_READ)) < 0) { r = 1; break; }
            if ((b = FileCreate(nach, 0)) < 0) { FileClose(a); r = 1; break; }
            while ((n = FileRead(a, io, 4096)) != 0) if (FileWrite(b, io, n) != n) { r = 1; break; }
            if (!n && LastError()) r = 1;         /* Lesefehler ist kein Dateiende */
            FileClose(a); if (FileClose(b)) r = 1;
        }
    }
    if (w && w != RD_ERR_NOTFOUND) r = 1;         /* Lesefehler im Ordner */
    pfad[l] = 0; nach[m] = 0;
    return r;
}
static WORD baum_weg(LPCSTR o) { if (!loeschbar(o)) return 1; scpy(pfad, o, sizeof pfad); schraeg(pfad, sizeof pfad); return loeschen(); }

/* ---------------- Platzbedarf und Voraussetzungen (09.12.2026) ---------------- */
static DWORD platz; static BYTE geschaetzt;       /* KB */
static char vtext[100], vfehlt[100]; static RDSYSDATA sd;
static DWORD kbwert(LPCSTR s)                     /* "850", "850 KB", "1,5 MB", "2mb" -> KB */
{
    DWORD v = 0; WORD n = 0, z = 0;
    while (*s == ' ') s++;
    for (; *s >= '0' && *s <= '9'; s++, n++) v = v * 10 + (DWORD)(*s - '0');
    if ((*s == ',' || *s == '.') && s[1] >= '0' && s[1] <= '9') { z = (WORD)(s[1] - '0'); s += 2; while (*s >= '0' && *s <= '9') s++; }
    while (*s == ' ') s++;
    if (!n) return 0;
    return gr(*s) == 'M' ? v * 1024 + z * 1024UL / 10 : v + (z >= 5);
}
static void kbtext(char *d, DWORD kb)             /* 850 KB, 1,5 MB, 120 MB */
{
    char z[12]; DWORD m;
    if (kb < 1024) { zahl(d, (WORD)kb); scat(d, " KB", 16); return; }
    m = (kb * 10 + 512) / 1024;
    if (m >= 650000UL) { m /= 1024; zahl(d, (WORD)(m / 10)); scat(d, " GB", 16); return; }
    zahl(d, (WORD)(m / 10));
    if (m < 1000) { z[0] = ','; z[1] = (char)('0' + m % 10); z[2] = 0; scat(d, z, 16); }
    scat(d, " MB", 16);
}
static void vneu(char *d, LPCSTR a, LPCSTR b, LPCSTR c)   /* Eintrag an Liste d anhaengen (", ") */
{
    if (d[0]) scat(d, ", ", 100);
    scat(d, a, 100); if (b) scat(d, b, 100); if (c) scat(d, c, 100);
}
static WORD gstufe(WORD g)                        /* Grafikklasse: 1 CGA/HGC, 2 EGA, 3 VGA, 4 SVGA, 5 VESA */
{
    if (g == GFX_EGA || g == GFX_EGA320 || g == GFX_EGAMONO || g == GFX_EGA4 || g == GFX_EGA200) return 2;
    if (g == GFX_VGAMONO || g == GFX_VGA16 || g == GFX_VGA4 || g == GFX_MCGA) return 3;
    if (g == GFX_SVGA16) return 4;
    if (g == GFX_VESA || g == GFX_VESA800 || g == GFX_VESA1024) return 5;
    return 1;
}
static WORD farben(WORD g)
{
    if (g == GFX_MCGA || g == GFX_VESA || g == GFX_VESA800 || g == GFX_VESA1024) return 256;
    if (g == GFX_CGA4 || g == GFX_EGA4 || g == GFX_VGA4) return 4;
    if (g == GFX_CGA || g == GFX_HGC || g == GFX_VGAMONO || g == GFX_EGAMONO) return 2;
    return 16;
}
static void voraussetzungen(void)                 /* vtext: was verlangt wird, vfehlt: was hier fehlt */
{
    static const char vs[] = "Voraussetzungen", gn[] = "CGA\0HGC\0EGA\0VGA\0SVGA\0VESA\0";
    static const char cn[] = "8088\0" "8086\0" "V20\0" "186\0" "286\0" "386\0" "486\0" "586\0";
    char w[12], z[8]; WORD i, k, v; LPCSTR q;
    vtext[0] = vfehlt[0] = 0;
    sd.groesse = sizeof sd; SysInfo(&sd);
    if (ProfileGetStr(tini, vs, "CPU", "", w, sizeof w) && w[0]) {
        if (gleich(w, "PENTIUM")) scpy(w, "586", sizeof w);
        for (q = cn, i = 0; *q && !gleich(q, w); q += slen(q) + 1) i++;
        if (*q) { vneu(vtext, StrGet(hi, 71), w, 0); if (sd.cpu < i) vneu(vfehlt, StrGet(hi, 71), w, 0); }
    }
    if (ProfileGetInt(tini, vs, "FPU", 0)) { vneu(vtext, StrGet(hi, 72), 0, 0); if (!sd.fpu) vneu(vfehlt, StrGet(hi, 72), 0, 0); }
    if (ProfileGetInt(tini, vs, "32Bit", 0)) {
        short f; char p[80]; hpfad(p, "RD32.MOD"); if ((f = FileOpen(p, FO_READ)) >= 0) FileClose(f);   /* auch in SYSTEM */
        vneu(vtext, StrGet(hi, 73), 0, 0);
        if (sd.cpu < CPU_386 || f < 0) vneu(vfehlt, StrGet(hi, 73), 0, 0);
    }
    if (ProfileGetStr(tini, vs, "Grafik", "", w, sizeof w) && w[0]) {
        for (q = gn, i = 0; *q && !gleich(q, w); q += slen(q) + 1) i++;
        if (*q) { k = i < 2 ? 1 : i; vneu(vtext, StrGet(hi, 74), q, 0); if (sd.grafik && gstufe(sd.grafik) < k) vneu(vfehlt, StrGet(hi, 74), q, 0); }
    }
    if ((v = (WORD)ProfileGetInt(tini, vs, "Farben", 0)) > 2) { zahl(z, v); vneu(vtext, z, StrGet(hi, 75), 0); if (sd.grafik && farben(sd.grafik) < v) vneu(vfehlt, z, StrGet(hi, 75), 0); }
    if ((v = (WORD)ProfileGetInt(tini, vs, "RAM", 0)) != 0) { zahl(z, v); vneu(vtext, StrGet(hi, 76), z, " KB"); if (sd.kb_frei < v) vneu(vfehlt, StrGet(hi, 76), z, " KB"); }
    if ((v = (WORD)ProfileGetInt(tini, vs, "XMS", 0)) != 0) { zahl(z, v); vneu(vtext, StrGet(hi, 77), z, " KB"); if (sd.kb_xms < v) vneu(vfehlt, StrGet(hi, 77), z, " KB"); }
    if (ProfileGetInt(tini, vs, "Klang", 0)) { vneu(vtext, StrGet(hi, 78), 0, 0); if (!(sd.sound & ~SC_SPEAKER)) vneu(vfehlt, StrGet(hi, 78), 0, 0); }
    if (ProfileGetInt(tini, vs, "Netz", 0)) { vneu(vtext, StrGet(hi, 79), 0, 0); if (!sd.netz) vneu(vfehlt, StrGet(hi, 79), 0, 0); }
    if (ProfileGetInt(tini, vs, "Maus", 0)) { vneu(vtext, StrGet(hi, 80), 0, 0); if (!(sd.maus & 0xFF)) vneu(vfehlt, StrGet(hi, 80), 0, 0); }
}
static DWORD frei_kb(char lw)                     /* freier Platz auf Laufwerk lw in KB, 0xFFFFFFFF = unbekannt */
{
    DRIVEINFO di; lw = gr(lw);
    if (lw < 'A' || lw > 'Z' || DriveInfo((WORD)(lw - 'A' + 1), &di)) return 0xFFFFFFFFUL;
    return di.frei >> 10;
}
static char plw;                                  /* Laufwerk der Zeile Platzbedarf */
static void platzzeile(HWND d, char lw)           /* Platzbedarf, frei, Voraussetzungen */
{
    char a[32], b[16], l[3]; DWORD f;             /* a: Zahl + " (geschaetzt)" */
    plw = gr(lw); kbtext(a, platz); if (geschaetzt) scat(a, StrGet(hi, 70), sizeof a);
    f = frei_kb(lw);
    if (f == 0xFFFFFFFFUL) fmt(t, StrGet(hi, 63), a, 0, 0, sizeof t);
    else { kbtext(b, f); l[0] = plw; l[1] = ':'; l[2] = 0; fmt(t, StrGet(hi, 62), a, l, b, sizeof t); }
    scat(t, "\n", sizeof t);
    fmt(t + slen(t), StrGet(hi, 64), vtext[0] ? vtext : StrGet(hi, 65), 0, 0, (WORD)(sizeof t - slen(t)));
    if (vtext[0]) { scat(t, "\n", sizeof t); fmt(t + slen(t), StrGet(hi, vfehlt[0] ? 67 : 66), vfehlt, 0, 0, (WORD)(sizeof t - slen(t))); }
    DlgSetText(d, ID_PLATZ, t);
}

/* ---------------- Installieren ---------------- */
static BOOL RDCALLBACK zproc(HWND d, WORD msg, WORD p1, DWORD p2)   /* Dialog "installieren nach" */
{
    if (msg == M_INITDIALOG) {
        fmt(t, StrGet(hi, 40), name, vers, herst, sizeof t); DlgSetText(d, ID_NAME, t);
        platzzeile(d, ziel[0]);
        SendMessage(DlgItem(d, ID_ZIEL), C_SETLIMIT, 66, 0);
        DlgSetText(d, ID_ZIEL, ziel); SetFocus(DlgItem(d, ID_ZIEL)); return TRUE;
    }
    if (msg != M_COMMAND) return FALSE;
    if (p1 == ID_ZIEL && HIWORD(p2) == N_CHANGE) {   /* anderes Laufwerk: freien Platz neu */
        char z[4]; DlgGetText(d, ID_ZIEL, z, sizeof z);
        if (z[1] == ':' && gr(z[0]) != plw && gr(z[0]) >= 'A' && gr(z[0]) <= 'Z') platzzeile(d, z[0]);
        return TRUE;
    }
    if (p1 == ID_OK) { DlgGetText(d, ID_ZIEL, ziel, 67); DialogEnd(d, 1); return TRUE; }
    if (p1 == ID_CANCEL) { DialogEnd(d, 0); return TRUE; }
    return FALSE;
}
static BOOL RDCALLBACK vproc(HWND d, WORD msg, WORD p1, DWORD p2)   /* Dialog "verschieben nach" (Text in t) */
{
    (void)p2;
    if (msg == M_INITDIALOG) {
        DlgSetText(d, ID_NAME, t); SendMessage(DlgItem(d, ID_ZIEL), C_SETLIMIT, 52, 0);
        DlgSetText(d, ID_ZIEL, ziel); SetFocus(DlgItem(d, ID_ZIEL)); return TRUE;
    }
    if (msg != M_COMMAND) return FALSE;
    if (p1 == ID_OK) { DlgGetText(d, ID_ZIEL, ziel, 53); DialogEnd(d, 1); return TRUE; }
    if (p1 == ID_CANCEL) { DialogEnd(d, 0); return TRUE; }
    return FALSE;
}
static WORD lesen_ini(void)                       /* INSTALL.INI pruefen; 0 = ok, sonst Text-Nr. */
{
    char w[68]; WORD i;
    ProfileGetStr(tini, pk, "Name", "", name, sizeof name);
    ProfileGetStr(tini, pk, "Kurzname", "", w, 10);
    ProfileGetStr(tini, pk, "Version", "", vers, sizeof vers);
    ProfileGetStr(tini, pk, "Hersteller", "", herst, sizeof herst);
    ProfileGetStr(tini, pk, "Programm", "", w + 10, 58); normal(prog, w + 10, sizeof prog);
    ProfileGetStr(tini, pk, "Symbol", "", w + 10, 16); normal(symb, w + 10, sizeof symb);
    for (i = 0; w[i] && i < 8; i++) {             /* Kurzname: 1..8 Zeichen, DOS-tauglich */
        char c = gr(w[i]);
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 24;
        kurz[i] = c;
    }
    kurz[i] = 0;
    if (!name[0] || !kurz[0] || w[i] || !prog[0]) return 24;
    if (!ProfileGetStr(tini, da, "1", "", w, sizeof w) || !w[0]) return 24;
    if (eintrag(prog) == 0xFFFF || !gehoert(prog)) return 25;   /* Startprogramm muss im Paket stehen und mitkommen */
    if (symb[0] && eintrag(symb) == 0xFFFF) return 26;
    ProfileGetStr(tini, pk, "Platz", "", w, 20);  /* Platzbedarf; fehlt er: Summe der Dateien */
    geschaetzt = !(platz = kbwert(w));
    if (geschaetzt) { DWORD b = 0; for (i = 0; i < nz; i++) if (gehoert(ze[i].n)) b += (ze[i].us + 1023) & ~1023UL; platz = b >> 10; if (!platz) platz = 1; }
    voraussetzungen();
    return 0;
}
/* Ersetzen: Der Ordner der alten Fassung (altd) heisst waehrend des Entpackens altn (NAME.ALT, gleicher Ort) und wird erst
   nach dem Eintragen der neuen geloescht; bei einem Fehler bekommt er seinen Namen zurueck. altd leer: nichts umzubenennen */
static char altd[68], altn[72];
static void altname(void)                         /* altn aus altd: Endung des letzten Teils (8.3) durch .ALT ersetzen */
{
    WORD i, p = 0;
    scpy(altn, altd, 68);
    for (i = 0; altn[i]; i++) if (altn[i] == '\\') p = 0; else if (altn[i] == '.') p = i;
    if (p) altn[p] = 0;
    scat(altn, ".ALT", sizeof altn);
    if (gleich(altn, altd)) altn[slen(altn) - 1] = '_';   /* heisst selbst schon NAME.ALT: NAME.AL_ */
}
static void zurueck(HWND o)                       /* alte Fassung wieder an ihren Platz */
{
    if (!altd[0]) return;
    if (FileRename(altn, altd)) frage(o, 58, altn, 0, 0, MB_OK | MB_ERROR); else pr("alte Fassung zurueck ", altd);
}
static WORD installieren(HWND o)
{
    BYTE ers = 0; char as[10];
    WORD i, r, nd = 0, ni; char p[80], z[8]; HMEM hs = 0; BYTE FAR *sb; WORD sl = 0;
    pr("Paket ", arch);
    if (!speicher()) { frage(o, 39, 0, 0, 0, MB_OK | MB_ERROR); return 1; }
    if ((r = laden()) != 0 || (ni = eintrag("INSTALL.INI")) == 0xFFFF) { frage(o, r ? r : 23, arch, 0, 0, MB_OK | MB_ERROR); return 1; }
    if ((qf = FileOpen(arch, FO_READ)) < 0) { frage(o, 20, arch, 0, 0, MB_OK | MB_ERROR); return 1; }
    hpfad(tini, "RD2AVTMP.INI");
    if ((r = eine(ni, tini, 0, 0)) != 0 || (r = lesen_ini()) != 0) { FileClose(qf); FileDelete(tini); frage(o, r, r == 25 ? prog : r == 26 ? symb : arch, 0, 0, MB_OK | MB_ERROR); return 1; }
    pr("Anwendung ", kurz);
    { char a[16]; kbtext(a, platz); pr(geschaetzt ? "Platz geschaetzt " : "Platz ", a); pr("Voraussetzungen ", vtext); }
    liste_lesen(); altd[0] = as[0] = 0;
    if (finde(kurz) < nk) {                       /* schon da: ersetzen? */
        char v[16]; FINDDATA fd; ProfileGetStr(ini, kurz, "Version", "", v, sizeof v);
        ers = 1; ProfileGetStr(ini, kurz, "Symbol", "", as, 9);
        ProfileGetStr(ini, kurz, "Ordner", "", altd, sizeof altd); altname();
        r = !loeschbar(altd) ? 43 : !FileFindFirst(altn, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | FA_ARCH, &fd) ? 48 : 0;
        if (r) frage(o, r, r == 43 ? altd : altn, 0, 0, MB_OK | MB_WARN);
        if (r || frage(o, 41, name, v, vers, MB_YESNO | MB_ASK) != ID_YES) { FileClose(qf); FileDelete(tini); return 1; }
        if (FileFindFirst(altd, FA_DIR, &fd)) altd[0] = 0;   /* Ordner von Hand geloescht */
    }
    if (!ers && nk >= MAXA) { FileClose(qf); FileDelete(tini); zahl(z, MAXA); frage(o, 42, z, 0, 0, MB_OK | MB_WARN); return 1; }
    if (vfehlt[0]) { pr("Voraussetzungen fehlen: ", vfehlt); if (frage(o, 68, name, vfehlt, 0, MB_YESNO | MB_WARN) != ID_YES) { FileClose(qf); FileDelete(tini); return 1; } }
    ProfileGetStr(ini, "Einstellungen", "Basis", "", ziel, 60);   /* Vorgabe: <RD2>\RD2APPS\<Kurzname> */
    if (!ziel[0]) hpfad(ziel, "RD2APPS");
    schraeg(ziel, sizeof ziel); scat(ziel, kurz, sizeof ziel);
    for (;;) {
        if (!test && DialogRun(hi, 10, o, zproc, 0) != 1) { FileClose(qf); FileDelete(tini); pr("abgebrochen", 0); return 1; }
        for (i = 0; ziel[i]; i++) ziel[i] = gr(ziel[i]);
        ohne_schraeg(ziel);
        if (!loeschbar(ziel) || slen(ziel) > 52 || (altd[0] && ((vorn(ziel, altd) && ziel[slen(altd)] == '\\') || vorn(ziel, altn)))) { frage(o, 43, ziel, 0, 0, MB_OK | MB_WARN); if (test) { FileClose(qf); FileDelete(tini); return 1; } continue; }
        {   DWORD f = frei_kb(ziel[0]); char a[16], b[16], l[3];   /* Platz reicht? sonst warnen */
            if (f != 0xFFFFFFFFUL && f < platz) {
                kbtext(a, f); kbtext(b, platz); l[0] = ziel[0]; l[1] = ':'; l[2] = 0;
                pr("zu wenig Platz", 0);
                if (frage(o, 69, l, a, b, MB_YESNO | MB_WARN | MB_DEFNO) != ID_YES) { if (test) { FileClose(qf); FileDelete(tini); return 1; } continue; }
            } }
        /* nur neue oder leere Ordner: Aufraeumen nach einem Fehler und Deinstallieren loeschen den ganzen Ordner.
           Der Ordner der alten Fassung ist erlaubt: er ist hier schon umbenannt */
        if (altd[0] && FileRename(altd, altn)) { FileClose(qf); FileDelete(tini); frage(o, 49, altd, 0, 0, MB_OK | MB_ERROR); return 1; }
        if (voll(ziel)) { zurueck(o); frage(o, 44, ziel, 0, 0, MB_OK | MB_WARN); if (test) { FileClose(qf); FileDelete(tini); return 1; } continue; }
        if (ordner(ziel)) break;
        zurueck(o); frage(o, 45, ziel, 0, 0, MB_OK | MB_ERROR); if (test) { FileClose(qf); FileDelete(tini); return 1; }
    }
    schraeg(ziel, sizeof ziel);
    CursorBusy(1);
    for (i = 0, r = 0; i < nz && !r; i++) {      /* Dateien laut [Dateien], INSTALL.INI immer */
        if (i != ni && !gehoert(ze[i].n)) continue;
        if (!zielpfad(p, sizeof p, ze[i].n)) continue;
        if (slen(p) > 66) { r = 34; break; }
        if ((r = eine(i, p, 0, 0)) == 0) { nd++; pr("entpackt ", p); }
    }
    if (!r && symb[0]) {                          /* Symbol in den Speicher, dann nach APPS2SYM.DAT */
        i = eintrag(symb);
        if (ze[i].us > SYMMAX || ze[i].us < 16 || !(hs = MemAlloc(SYMMAX, MEM_MOVABLE))) r = 26;
        else {
            sb = (BYTE FAR *)MemLock(hs);
            if ((r = eine(i, 0, sb, SYMMAX)) == 0) { sl = (WORD)anz; if (sb[0] != 'R' || sb[1] != 'D' || sb[2] != 'B' || sb[3] != '1') r = 26; }
            if (!r) { symname(p, prog); if (sym_setzen(p, sb, sl)) r = 46; else pr("Symbol ", p); }
            MemUnlock(hs);
        }
        if (hs) MemFree(hs);
    }
    FileClose(qf); CursorBusy(0);
    if (r) {                                      /* Fehler: alles wieder weg */
        frage(o, r, p, symb, 0, MB_OK | MB_ERROR);
        FileDelete(tini); ohne_schraeg(ziel); baum_weg(ziel); zurueck(o);
        return 1;
    }
    FileDelete(tini);
    ohne_schraeg(ziel); ini_neu();
    iset(kurz, "Name", name);
    iset(kurz, "Kurzname", kurz);
    iset(kurz, "Version", vers);
    iset(kurz, "Hersteller", herst);
    iset(kurz, "Ordner", ziel);
    scpy(p, ziel, sizeof p); schraeg(p, sizeof p); scat(p, prog, sizeof p);
    iset(kurz, "Programm", p);
    symname(p, prog); iset(kurz, "Symbol", symb[0] ? p : "");
    iset(kurz, "Paket", arch);
    zahl(z, nd); iset(kurz, "Dateien", z);
    if (!ers) scpy(kl[nk++], kurz, 9);            /* ersetzt: Platz in der Liste bleibt */
    liste_schreiben(nk);
    if (!ini_ok()) {                              /* die Liste nennt noch den alten Stand: alles wieder weg, eine alte Fassung zurueck */
        frage(o, 36, ini, 0, 0, MB_OK | MB_ERROR);
        baum_weg(ziel); zurueck(o); if (symb[0]) { symname(p, prog); symweg(p); }
        return 1;
    }
    if (as[0]) symweg(as);                        /* Symbol der alten Fassung, wenn das neue anders heisst */
    if (altd[0]) { pr("alte Fassung loeschen ", altn); if (baum_weg(altn)) frage(o, 52, altn, 0, 0, MB_OK | MB_WARN); }
    melden();
    DbgHex("RD2AVERW: installiert", nd);
    frage(o, 47, name, ziel, 0, MB_OK | MB_INFO);
    return 0;
}

/* ---------------- Deinstallieren / Verschieben ---------------- */
static WORD deinst(HWND o, LPCSTR k)
{
    char o_[68], s[10], n[32], k2[10]; WORD i, j, alt;
    scpy(k2, k, sizeof k2);
    liste_lesen();
    if ((i = finde(k2)) >= nk || !ProfileGetStr(ini, k2, "Ordner", "", o_, sizeof o_)) { frage(o, 50, k2, 0, 0, MB_OK | MB_ERROR); return 1; }
    ProfileGetStr(ini, k2, "Name", k2, n, sizeof n);
    ProfileGetStr(ini, k2, "Symbol", "", s, 9);
    pr("deinstallieren ", k2);
    if (frage(o, 51, n, o_, 0, MB_YESNO | MB_WARN | MB_DEFNO) != ID_YES) return 1;
    if (!loeschbar(o_)) { frage(o, 43, o_, 0, 0, MB_OK | MB_ERROR); return 1; }
    CursorBusy(1);
    if (baum_weg(o_)) { CursorBusy(0); frage(o, 52, o_, 0, 0, MB_OK | MB_WARN); }   /* Rest bleibt: trotzdem austragen */
    CursorBusy(0);
    alt = nk;
    for (j = i; j + 1 < nk; j++) scpy(kl[j], kl[j + 1], 10);
    nk--;
    ini_neu(); liste_schreiben(alt);
    if (!ini_ok()) { frage(o, 36, ini, 0, 0, MB_OK | MB_ERROR); melden(); return 1; }   /* der Eintrag bleibt: noch einmal deinstallieren geht */
    if (s[0]) symweg(s);
    abschnitt_weg(k2);
    melden();
    pr("deinstalliert ", k2);
    frage(o, 53, n, 0, 0, MB_OK | MB_INFO);
    return 0;
}
static WORD verschieben(HWND o, LPCSTR k, LPCSTR wohin)   /* wohin = 0: fragen */
{
    char alt[68], n[32], p[80], k2[10]; WORD i, l;
    scpy(k2, k, sizeof k2);
    liste_lesen();
    if (finde(k2) >= nk || !ProfileGetStr(ini, k2, "Ordner", "", alt, sizeof alt)) { frage(o, 50, k2, 0, 0, MB_OK | MB_ERROR); return 1; }
    ProfileGetStr(ini, k2, "Name", k2, n, sizeof n);
    scpy(ziel, wohin ? wohin : alt, 53);
    if (!wohin) { fmt(t, StrGet(hi, 54), n, alt, 0, sizeof t); if (DialogRun(hi, 12, o, vproc, 0) != 1) return 1; }
    for (i = 0; ziel[i]; i++) ziel[i] = gr(ziel[i]);
    ohne_schraeg(ziel);
    if (gleich(ziel, alt)) return 1;
    l = slen(alt);
    if (!loeschbar(ziel) || (vorn(ziel, alt) && ziel[l] == '\\')) { frage(o, 43, ziel, 0, 0, MB_OK | MB_WARN); return 1; }
    { FINDDATA fd; if (!FileFindFirst(ziel, FA_DIR, &fd)) { frage(o, 55, ziel, 0, 0, MB_OK | MB_WARN); return 1; } }
    if (!ordner(ziel) || !(hio || (hio = MemAlloc(4096, MEM_MOVABLE)) != 0)) { frage(o, 45, ziel, 0, 0, MB_OK | MB_ERROR); return 1; }
    io = (BYTE FAR *)MemLock(hio);
    CursorBusy(1);
    scpy(pfad, alt, sizeof pfad); schraeg(pfad, sizeof pfad);
    scpy(nach, ziel, sizeof nach); schraeg(nach, sizeof nach);
    if (kopieren()) { CursorBusy(0); MemUnlock(hio); baum_weg(ziel); frage(o, 56, ziel, 0, 0, MB_OK | MB_ERROR); return 1; }
    MemUnlock(hio);
    ini_neu(); ProfileGetStr(ini, k2, "Programm", "", p, sizeof p);   /* Programm = Ordner\Rest */
    if (vorn(p, alt) && p[l] == '\\') { scpy(t, ziel, sizeof t); scat(t, p + l, sizeof t); iset(k2, "Programm", t); }
    iset(k2, "Ordner", ziel);
    if (!ini_ok()) { CursorBusy(0); baum_weg(ziel); frage(o, 56, ziel, 0, 0, MB_OK | MB_ERROR); return 1; }   /* erst wenn die Liste stimmt, den alten Ordner loeschen */
    baum_weg(alt);
    CursorBusy(0);
    melden();
    pr("verschoben ", ziel);
    frage(o, 57, n, ziel, 0, MB_OK | MB_INFO);
    return 0;
}

/* ---------------- Liste (Hauptdialog) ---------------- */
static void fuellen(HWND d, WORD sel)
{
    HWND l = DlgItem(d, ID_LISTE); WORD i, k; char z[34], v[12];
    liste_lesen();
    SendMessage(l, L_CLEAR, 0, 0);
    for (i = 0; i < nk; i++) {
        ProfileGetStr(ini, kl[i], "Name", kl[i], z, 22);
        for (k = slen(z); k < 22; k++) z[k] = ' ';
        z[22] = 0; ProfileGetStr(ini, kl[i], "Version", "", v, sizeof v); scat(z, v, sizeof z);
        SendMessage(l, L_ADD, 0, (DWORD)(LPCSTR)z);
    }
    if (nk) SendMessage(l, L_SETSEL, sel < nk ? sel : nk - 1, 0);
    EnableWindow(DlgItem(d, ID_DEINST), nk != 0); EnableWindow(DlgItem(d, ID_VERSCH), nk != 0);
    DbgHex("RD2AVERW: Liste", nk);
}
static void info(HWND d)
{
    WORD i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0); char h[32], o[68], v[16];
    if (i >= nk) { DlgSetText(d, ID_INFO, nk ? "" : StrGet(hi, 60)); return; }
    ProfileGetStr(ini, kl[i], "Hersteller", "", h, sizeof h); ProfileGetStr(ini, kl[i], "Ordner", "", o, sizeof o);
    ProfileGetStr(ini, kl[i], "Version", "", v, sizeof v);
    fmt(t, StrGet(hi, 61), h, v, o, sizeof t); DlgSetText(d, ID_INFO, t);
}
static BOOL RDCALLBACK lproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    WORD i;
    if (msg == M_INITDIALOG) { fuellen(d, 0); info(d); SetFocus(DlgItem(d, ID_LISTE)); return TRUE; }
    if (msg != M_COMMAND) return FALSE;
    i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0);
    if (p1 == ID_LISTE) { if (HIWORD(p2) == N_SELECT) info(d); return TRUE; }
    if (p1 == ID_DEINST && i < nk) { char k[10]; scpy(k, kl[i], sizeof k); deinst(d, k); fuellen(d, i); info(d); return TRUE; }
    if (p1 == ID_VERSCH && i < nk) { char k[10]; scpy(k, kl[i], sizeof k); verschieben(d, k, 0); fuellen(d, i); info(d); return TRUE; }
    if (p1 == ID_INST) {
        FILEDLG f; arch[0] = 0;
        f.groesse = sizeof f; f.flags = FD_OPEN | FD_MUSTEXIST; f.titel = StrGet(hi, 2); f.filter = StrGet(hi, 3); f.datei = arch; f.len = sizeof arch;
        if (FileDialog(d, &f)) { installieren(d); frei(); fuellen(d, nk); info(d); }
        return TRUE;
    }
    if (p1 == ID_CANCEL) { DialogEnd(d, 0); return TRUE; }
    return FALSE;
}

static LPCSTR wort(LPCSTR c, char *d, WORD n)     /* naechstes Wort der Befehlszeile */
{
    WORD i = 0;
    while (*c == ' ') c++;
    while (*c && *c != ' ') { if (i + 1 < n) d[i++] = *c; c++; }
    d[i] = 0;
    return c;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    SYSINFO si; char a[80]; short r = 0;
    (void)show; hi = inst;
    KernInfo(&si); scpy(home, si.home, sizeof home); schraeg(home, sizeof home);
    CrcInit();
    while (*cmd == ' ') cmd++;
    if (cmd[0] == 'T' && (cmd[1] == ' ' || !cmd[1])) { test = 1; cmd++; }
    cmd = wort(cmd, a, sizeof a);
    if (a[0] == '/' && (a[1] | 0x20) == 'd') { wort(cmd, a, 10); r = (short)deinst(0, a); }
    else if (a[0] == '/' && (a[1] | 0x20) == 'm') { char k[10]; cmd = wort(cmd, k, sizeof k); wort(cmd, a, 53); r = (short)verschieben(0, k, a[0] ? a : 0); }
    else if (a[0]) { scpy(arch, a, sizeof arch); r = (short)installieren(0); }
    else DialogRun(inst, 11, 0, lproc, 0);
    frei();
    pr("Ende", 0);
    return r;
}
