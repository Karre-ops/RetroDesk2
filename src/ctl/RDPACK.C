/* RDPACK.C - ZIP packen, entpacken und pruefen fuer alle Programme (RDPACK.MOD, API 2.6): FileJob mit FJ_ZIP und FJ_UNZIP.
 * RDCTL.MOD laedt das Modul nur fuer den Vorgang. Kern (Deflate, Inflate, CRC): apps/zip. Beschreibung: docs/DATEIJOB.md.
 * Es arbeitet immer nur ein Vorgang (Zustand in den Daten des Moduls), ein zweites Programm wartet, wie in RDKOPIE.
 * Entpacken liest das Inhaltsverzeichnis satzweise, beliebig viele Eintraege. Packen haelt es als Rohdaten im Speicher (hoechstens
 * CDMAX Bytes), fremde Zusatzfelder bleiben also erhalten. Beim Entpacken verschwindet das Alte erst, wenn das Neue vollstaendig da
 * ist. Beim Hinzufuegen ist vor jeder Datei sicher, dass das Verzeichnis danach noch auf den Datentraeger passt; Neues kommt hinter
 * das alte Verzeichnis, das bis zum Schliessen der Datei gueltig bleibt (Stromausfall). */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "ZK.H"

#define PL    84
#define PMAX  78
#define NL    128                                 /* Name im Archiv */
#define TMAX  12                                  /* Ordnerebenen */
#define PUF   4096
#define CDMAX 60000U
#define NACH  900                                 /* ms bis zum Fortschrittsfenster */
#define E_KAPUTT 110                              /* eigene Fehler hinter RD_ERR_* */
#define E_KEINZIP 111
#define E_VIELE  112
#define E_LANG   113
#define E_ART    114
typedef struct { WORD flags, meth, zeit, dat; DWORD crc, cs, us, off; char n[NL]; BYTE kurz; } EINTR;   /* kurz: Name abgeschnitten */

enum { X_TITEL, X_PACK, X_ENTP, X_PRUEF, X_FZIP, X_FZIEL, X_DAZU, X_DA, X_ABBR, X_NOMEM, X_FEHLT, X_DISK, X_NODISK, X_WPROT, X_VOLL,
       X_KAPUTT, X_KEINZIP, X_VIELE, X_LANG, X_ART, X_SONST, X_ANZ };
static const char * const tx[2][X_ANZ] = { {
    "ZIP", "Packe: ", "Entpacke: ", "Pr\x81""fe: ", "Packen in Archiv:", "Entpacken nach:", "%s gibt es schon. Dateien hinzuf\x81gen?", "%s gibt es schon. Ersetzen?", "Abbruch",
    "Zu wenig Speicher. Bitte andere Programme beenden.", "Datei oder Ordner nicht gefunden.", "Lese- oder Schreibfehler.", "Keine Diskette im Laufwerk.",
    "Zugriff verweigert oder schreibgesch\x81tzt.", "Der Datentr\x84ger ist voll.", "Daten fehlerhaft (Pr\x81""fsumme).", "Kein ZIP-Archiv oder Archiv besch\x84""digt.",
    "Das Archiv hat zu viele Eintr\x84ge.", "Der Pfad wird zu lang.", "Verschl\x81sselt oder unbekannte Packart.", "Fehler."
  }, {
    "ZIP", "Packing: ", "Extracting: ", "Testing: ", "Pack into archive:", "Extract to:", "%s already exists. Add files to it?", "%s already exists. Replace?", "Cancel",
    "Not enough memory. Please close other programs.", "File or folder not found.", "Read or write error.", "No disk in the drive.",
    "Access denied or write-protected.", "The disk is full.", "Data damaged (checksum).", "Not a ZIP archive, or archive damaged.",
    "The archive has too many entries.", "The path gets too long.", "Encrypted or unknown method.", "Error."
  } };
static struct {
    HWND w; WORD art, fl; BYTE en, alle;
    char o[PL], arch[PL], ziel[PL], p[PL], t[PL], zn[NL], b[220], b2[PL], z8[8];
    HWND dlg, txt, bar; WORD proz, n, fertig, fehl; DWORD t0, tz, ges, ist;
    HMEM hio, hcd, hb[4]; BYTE FAR *io; WORD cdn, cdg; /* Packen: cdn Bytes im Verzeichnis, cdg Blockgroesse */
    DWORD cdoff; WORD anz;                        /* Archiv: Ort des Verzeichnisses, Eintraege */
    short af, f; DWORD rest, crc, out, apos; BYTE gross; WORD lf;   /* lf: Lesefehler (FileRead liefert dann 0 wie am Dateiende) */
    WORD hs[256], hn; BYTE umb;                   /* Entpacken: Pruefsummen der geschriebenen Namen; umb: Name dafuer auf 8.3 gekuerzt */
    DRIVEINFO di; DWORD g0;                       /* Packen: freier Platz und Groesse des Archivs am Anfang */
    EINTR e; FINDDATA fd[TMAX]; WORD lp[TMAX], lz[TMAX];
    MSG m[4]; BYTE mn;
} j;
static HTASK belegt;
#define txt(i) tx[j.en][i]

static WORD slen(const char *s) { WORD n = 0; while (s[n]) n++; return n; }
static void fern(char *d, LPCSTR s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void scpy(char *d, const char *s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void an(char *d, const char *s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, (WORD)(n - l)); }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static BYTE gleich(const char *a, const char *b) { while (*a && gr(*a) == gr(*b)) a++, b++; return (BYTE)(!*a && !*b); }
static char *name(char *p) { char *n = p; for (; *p; p++) if (*p == '\\' || *p == '/') n = p + 1; return n; }
static WORD rw(const BYTE FAR *p) { return *(const WORD FAR *)p; }
static DWORD rl(const BYTE FAR *p) { return *(const DWORD FAR *)p; }
static void ww(BYTE FAR *p, WORD v) { *(WORD FAR *)p = v; }
static void wl(BYTE FAR *p, DWORD v) { *(DWORD FAR *)p = v; }
static char *zahl(WORD v) { char *d = j.z8 + 7; *d = 0; do *--d = (char)('0' + v % 10); while (v /= 10); return d; }
static void fmt(const char *t, const char *a) { char *d = j.b, *e = d + sizeof j.b - 1; for (; *t && d < e; t++) if (t[0] == '%' && t[1] == 's') { const char *s = a; while (*s && d < e) *d++ = *s++; t++; } else *d++ = *t; *d = 0; }
static void dbg(const char *a, const char *b) { static char t[NL + 30]; scpy(t, "PACK: ", sizeof t); an(t, a, sizeof t); an(t, b, sizeof t); DbgPrint(t); }
static WORD lesen(short f, BYTE FAR *b, WORD n) { WORD r = FileRead(f, b, n); if (!r && LastError()) j.lf = LastError(); return r; }
static WORD le(void) { WORD e = LastError(); return e ? e : RD_ERR_DISK; }

/* ---- Fragen, Fortschritt, Abbruch (wie RDKOPIE) ---- */
static short frage(WORD art) { short r; CursorBusy(FALSE); r = MsgBox(j.dlg && IsWindow(j.dlg) ? j.dlg : j.w, j.b, txt(X_TITEL), art); CursorBusy(TRUE); j.tz = TickCount(); return r; }
static WORD fehler(const char *was, WORD e)
{
    WORD x = e == RD_ERR_NOMEM ? X_NOMEM : e == RD_ERR_NOTFOUND ? X_FEHLT : e == RD_ERR_DISK ? X_DISK : e == RD_ERR_NODISK ? X_NODISK : e == RD_ERR_WPROT ? X_WPROT :
             e == RD_ERR_FULL ? X_VOLL : e >= E_KAPUTT && e <= E_ART ? X_KAPUTT + e - E_KAPUTT : X_SONST;
    dbg("Fehler ", zahl(e)); dbg("  ", was);
    if (e == RD_ERR_ABORT || (j.fl & FJF_STILL)) return e;
    fmt("%s\n", was); an(j.b, txt(x), sizeof j.b); frage(MB_OK | MB_ERROR);
    return e;
}
static void fenster(void)
{
    HDC d; short cw, ch, w, h, W, H;
    if (!(d = GetDC(0))) return;
    cw = TextWidth(d, "0", 1); ch = GetCaps(d, CAPS_TEXTH); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); ReleaseDC(0, d);
    w = (short)(cw * 34); h = (short)(ch * 6);
    if (!(j.dlg = CreateWindow("RDDIALOG", txt(X_TITEL), WS_TITLE | WS_BORDER | WS_POPUP, (short)((W - w) / 2), (short)((H - h) / 2), w, (short)(h + ch + 4), 0, 0, 0))) return;
    j.txt = CreateWindow(CL_STATIC, "", WS_CHILD | WS_VISIBLE, cw, (short)(ch / 2), (short)(w - 2 * cw), ch, j.dlg, 0xFFFE, 0);
    j.bar = CreateWindow(CL_PROGRESS, "", WS_CHILD | WS_VISIBLE, cw, (short)(ch * 2), (short)(w - 3 * cw), ch, j.dlg, 0xFFFD, 0);
    CreateWindow(CL_BUTTON, txt(X_ABBR), WS_CHILD | WS_VISIBLE | ES_DEFAULT, (short)((w - cw * 10) / 2), (short)(ch * 3 + ch / 2), (short)(cw * 10), (short)(ch + ch / 2 + 2), j.dlg, ID_CANCEL, 0);
    ShowWindow(j.dlg, SW_SHOW); SetActive(j.dlg); SendMessage(j.dlg, M_SETFOCUS, 0, 0); CursorBusy(TRUE);
}
static BYTE esc(void)                             /* 1 = abbrechen; Tasten, Maus und Befehle fuer andere Fenster verfallen */
{
    MSG m; BYTE d;
    while (!zk_abbruch && PeekMessage(&m, 1)) {
        if (m.msg == M_QUIT) { zk_abbruch = 1; break; }   /* bleibt in der Warteschlange, das Programm bekommt es danach */
        if (!m.w) { if (j.mn < 4) j.m[j.mn++] = m; continue; }
        if (m.msg == M_KEY && m.p1 == K_ESC) { zk_abbruch = 1; break; }
        d = (BYTE)(j.dlg && (m.w == j.dlg || GetParent(m.w) == j.dlg));
        if (!d && ((m.msg & 0xFF00) == (M_KEY & 0xFF00) || m.msg == M_COMMAND || m.msg == M_CLOSE || (m.msg >= M_MOUSEMOVE && m.msg <= M_DBLCLK))) continue;
        DispatchMessage(&m);
    }
    if (j.dlg && (!IsWindow(j.dlg) || GetWindowData(j.dlg, 2))) zk_abbruch = 1;
    return zk_abbruch;
}
static void balken(void)
{
    DWORD n = j.ist, g = j.ges; WORD p;
    if (!j.dlg) return;
    while (g > 0xFFFFFFUL) { g >>= 1; n >>= 1; }
    p = g ? (WORD)(n * 100 / g) : 100;
    if (p != j.proz) { j.proz = p; SendMessage(j.bar, C_SETPOS, 0, p); UpdateWindow(j.bar); }
}
static BYTE weiter(WORD x, const char *n)         /* vor und waehrend jeder Datei */
{
    DWORD t = TickCount();
    if (!j.dlg && t - j.t0 > NACH && !(j.fl & FJF_STILL)) fenster();
    if (j.dlg && (t - j.tz > 150 || !j.tz)) {
        const char *q = n, *s; for (s = n; *s; s++) if (*s == '/' && s[1]) q = s + 1;
        fmt(txt(x), ""); an(j.b, q, sizeof j.b); SendMessage(j.txt, C_SETTEXT, 0, (DWORD)(LPCSTR)j.b); UpdateWindow(j.txt); balken(); j.tz = t;
    }
    return esc();
}
static void stempel(WORD h, WORD zeit, WORD dat)  /* INT 21h 5701h */
{
    if (dat) _asm {
        mov  ax, 5701h
        mov  bx, h
        mov  cx, zeit
        mov  dx, dat
        int  21h
    }
}

/* ---- Archiv ---- */
static WORD kopf(void)                            /* Ende-Satz suchen; 0 = ok */
{
    long g = FileSeek(j.af, 0, FS_END), p = g; WORD n, k; DWORD cg;
    j.cdoff = 0; j.anz = 0; j.cdn = 0;
    if (!g) return 0;                             /* leere Datei: neues Archiv */
    do {                                          /* von hinten, der Kommentar dahinter darf 64 KB lang sein */
        p = p > PUF - 22 ? p - (PUF - 22) : 0;
        FileSeek(j.af, p, FS_SET); n = lesen(j.af, j.io, PUF); if (j.lf) return j.lf;
        for (k = n >= 22 ? n - 21 : 0; k-- > 0; ) if (j.io[k] == 'P' && rl(j.io + k) == 0x06054B50UL && p + k + 22 + rw(j.io + k + 20) <= g) break;
    } while (k == 0xFFFF && p && g - p < 65557L);
    if (k == 0xFFFF) return E_KEINZIP;
    j.anz = rw(j.io + k + 10); cg = rl(j.io + k + 12); j.cdoff = rl(j.io + k + 16);
    if (j.cdoff + cg > (DWORD)g) return E_KEINZIP;
    if (j.art == FJ_ZIP) { if (cg > CDMAX) return E_VIELE; j.cdn = (WORD)cg; }
    return 0;
}
static WORD satz(DWORD *pos)                      /* Eintrag des Verzeichnisses ab *pos nach j.e, *pos weiter; 0 = ok */
{
    BYTE FAR *h = j.io; WORD n, i, l;
    FileSeek(j.af, (long)*pos, FS_SET); n = lesen(j.af, h, 46 + NL);
    if (j.lf) return j.lf;
    if (n < 46 || rl(h) != 0x02014B50UL) return E_KEINZIP;
    j.e.flags = rw(h + 8); j.e.meth = rw(h + 10); j.e.zeit = rw(h + 12); j.e.dat = rw(h + 14); j.e.crc = rl(h + 16); j.e.cs = rl(h + 20); j.e.us = rl(h + 24); j.e.off = rl(h + 42);
    l = rw(h + 28); for (i = 0; i < l && i < NL - 1 && 46 + i < n; i++) j.e.n[i] = (char)h[46 + i];
    j.e.n[i] = 0; j.e.kurz = (BYTE)(i < l); *pos += 46 + (DWORD)l + rw(h + 30) + rw(h + 32);
    return 0;
}

/* ---- Entpacken ---- */
static WORD lies(void *u, BYTE FAR *b, WORD n)
{
    WORD r; (void)u;
    if ((DWORD)n > j.rest) n = (WORD)j.rest;
    if (!n) return 0;
    r = lesen(j.af, b, n); j.rest -= r; j.ist += r;
    weiter(j.fl & FJF_PRUEF ? X_PRUEF : X_ENTP, j.e.n); return r;
}
static WORD schreib(void *u, const BYTE FAR *b, WORD n) { (void)u; j.crc = CrcRechne(j.crc, b, n); j.out += n; return j.f < 0 || FileWrite(j.f, b, n) == n ? n : 0; }
static BYTE erlaubt(char c) { const char *s = "-_!#$%&@~"; if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (BYTE)c >= 128) return 1; while (*s) if (*s++ == c) return 1; return 0; }
#include "GERAET.H"
static WORD dosteil(char *d, const char *s, WORD l)   /* ein Namensteil -> 8.3; liefert die Laenge, 0 = "." oder ".." */
{
    WORD i, k = 0, p = l, m = 0;
    if (l && s[0] == '.' && (l == 1 || (l == 2 && s[1] == '.'))) return 0;
    while (k < l && s[k] == '.') k++;
    for (i = k; i < l; i++) if (s[i] == '.') p = i;
    for (i = k; i < p && m < 8; i++) d[m++] = erlaubt(gr(s[i])) ? gr(s[i]) : '_';
    if (!m) d[m++] = '_';
    if (p + 1 < l) { d[m++] = '.'; for (k = 0, i = p + 1; i < l && k < 3; i++, k++) d[m++] = erlaubt(gr(s[i])) ? gr(s[i]) : '_'; }
    d[m] = 0;
    if (geraet(d)) {                              /* _AUX.C, der Stamm hat hoechstens 6 Zeichen */
        for (i = ++m; i; i--) d[i] = d[i - 1];
        d[0] = '_';
    }
    for (i = 0; i < l && gr(s[i]) == d[i]; i++) ;
    if (i < l || d[i]) j.umb = 1;
    return m;
}
static WORD psum(void) { const char *s = j.p; WORD h = 5381; while (*s) h = h * 33 + (BYTE)*s++; return h; }
static BYTE schon(void) { WORD h = psum(), i; for (i = 0; i < j.hn && i < 256; i++) if (j.hs[i] == h) return 1; return 0; }
static BYTE anders(void)                          /* LANGERNAME1 und LANGERNAME2 werden beide LANGERNA: der zweite heisst LANGER~1 */
{
    static char e[5]; char *q = name(j.p), *z; WORD i, l, k;
    for (l = 0; q[l] && q[l] != '.'; l++) ;
    scpy(e, q + l, sizeof e);
    for (i = 1; i < 1000; i++) {
        z = zahl(i); k = 7 - slen(z); if (k > l) k = l;
        q[k] = '~'; scpy(q + k + 1, z, 5); an(q, e, 13);
        if (FileAttr(j.p, 0, 0) == 0xFFFF) return 1;
    }
    return 0;
}
static WORD zielpfad(void)                        /* j.p = Ziel + Name, Ordner anlegen; j.p leer = nur ein Ordner */
{
    const char *s = j.e.n; static char d[16]; WORD l, at;
    scpy(j.p, j.ziel, PL); j.umb = 0;             /* endet mit \ */
    for (;;) {
        for (l = 0; s[l] && s[l] != '/' && s[l] != '\\'; l++) ;
        if (l && dosteil(d, s, l)) {
            if (slen(j.p) + slen(d) + 1 > PMAX || (s[l] && slen(j.p) + slen(d) + 1 > 66)) return E_LANG;
            an(j.p, d, PL);
            if (s[l]) { if ((at = FileAttr(j.p, 0, 0)) == 0xFFFF) { if (DirMake(j.p)) return le(); } else if (!(at & FA_DIR)) return RD_ERR_WPROT; an(j.p, "\\", PL); }
        }
        s += l; if (!*s) break;
        if (!*++s) { j.p[0] = 0; break; }
    }
    if (j.p[0] && j.p[slen(j.p) - 1] == '\\') j.p[0] = 0;
    return 0;
}
static WORD eine(void)                            /* j.e auspacken oder pruefen; 0 = ok */
{
    WORD r, alt = 0xFFFF, n;
    if ((j.e.flags & 1) || (j.e.meth && j.e.meth != 8)) return E_ART;
    j.f = -1; j.t[0] = 0; j.lf = 0;
    if (!(j.fl & FJF_PRUEF)) {
        if (j.e.kurz) return E_LANG;
        if ((r = zielpfad()) != 0) return r;
        if (!j.p[0]) return 0;
        if ((alt = FileAttr(j.p, 0, 0)) != 0xFFFF && j.umb && schon()) { if (!anders()) return RD_ERR_FULL; alt = 0xFFFF; }   /* in diesem Vorgang schon geschrieben */
        if (alt != 0xFFFF) {
            if (alt & FA_DIR) return RD_ERR_WPROT;
            if (gleich(j.p, j.arch)) return RD_ERR_WPROT;   /* das Archiv ersetzt sich nicht selbst */
            if (!j.alle || (alt & FA_SYSTEM)) {       /* Systemdateien fragen immer */
                if (j.fl & FJF_STILL) { j.ist += j.e.cs; j.fehl++; return 0; }
                fmt(txt(X_DA), j.p); r = frage(MB_YESALLNOCANCEL | MB_ASK);
                if (r == ID_ALLE) j.alle = 1; else if (r == ID_NO) { j.ist += j.e.cs; j.fehl++; return 0; } else if (r != ID_YES) return RD_ERR_ABORT;
            }
        }
        scpy(j.t, j.p, PL);
        if (alt != 0xFFFF) {                      /* erst daneben schreiben */
            if (FileBeside(j.p, j.t)) return le();
        }
    }
    FileSeek(j.af, (long)j.e.off, FS_SET);
    if (lesen(j.af, j.io, 30) != 30 || rl(j.io) != 0x04034B50UL) return j.lf ? j.lf : E_KEINZIP;
    FileSeek(j.af, (long)(j.e.off + 30 + rw(j.io + 26) + rw(j.io + 28)), FS_SET);
    if (j.t[0] && (j.f = FileCreate(j.t, 0)) < 0) return le();
    j.rest = j.e.cs; j.crc = 0xFFFFFFFFUL; j.out = 0; SetLastError(0); r = 0;
    if (!j.e.meth) { while ((n = lies(0, j.io, PUF)) != 0) if (schreib(0, j.io, n) != n) { r = ZE_SCHREIB; break; } else if (zk_abbruch) break; }
    else { BYTE FAR *fe = (BYTE FAR *)MemLock(j.hb[0]), FAR *ei = (BYTE FAR *)MemLock(j.hb[1]); r = fe && ei ? Inflate(lies, schreib, 0, fe, ei, 2048) : ZE_DATEN; MemUnlock(j.hb[0]); MemUnlock(j.hb[1]); }
    if (zk_abbruch) r = RD_ERR_ABORT; else if (j.lf) r = j.lf; else if (r == ZE_SCHREIB) r = LastError() ? LastError() : RD_ERR_FULL;
    else if (r || (j.crc ^ 0xFFFFFFFFUL) != j.e.crc || j.out != j.e.us) r = E_KAPUTT;
    if (j.f >= 0) {
        if (!r) stempel(j.f, j.e.zeit, j.e.dat);
        if (FileClose(j.f) && !r) r = le();
        if (!r && alt != 0xFFFF) {                /* das Alte verschwindet zuletzt */
            FileAttr(j.p, 0, 1);
            if ((r = FileReplace(j.t, j.p)) != 0) FileAttr(j.p, alt & 7, 1);
        }
        if (r) FileDelete(j.t); else j.hs[j.hn++ & 255] = psum();
    }
    if (!r) j.n++, dbg(j.fl & FJF_PRUEF ? "ok " : "entpackt ", j.fl & FJF_PRUEF ? j.e.n : j.p);
    return r;
}
static WORD gewollt(LPCSTR n)                     /* n = Auswahl (Namen im Archiv) oder leer: alle; "ORDNER/" meint alles darin */
{
    LPCSTR a; const char *b;
    if (!*n) return 1;
    for (; *n; ) { for (a = n, b = j.e.n; *a && *a == *b; a++, b++) ; if (!*a && (!*b || a[-1] == '/')) return 1; while (*n++) ; }
    return 0;
}
static WORD entpacken(LPCSTR aus)
{
    DWORD pos; WORD i, e, l;
    if ((j.af = FileOpen(j.arch, FO_READ | FO_DENYNONE)) < 0) return fehler(j.arch, le());
    if ((e = kopf()) != 0) return fehler(j.arch, e);
    if (!(j.fl & FJF_PRUEF)) {
        if (!j.ziel[0]) { scpy(j.ziel, j.arch, PL); for (i = slen(j.ziel); i && j.ziel[i - 1] != '.' && j.ziel[i - 1] != '\\'; i--) ; if (i && j.ziel[i - 1] == '.') j.ziel[i - 1] = 0; }   /* ordner\ARCHIV */
        if ((j.fl & FJF_FRAGE) && (!InputBox(j.w, txt(X_FZIEL), txt(X_TITEL), j.ziel, 67) || !j.ziel[0])) return RD_ERR_ABORT;
        for (i = 0; j.ziel[i]; i++) j.ziel[i] = gr(j.ziel[i]);
        if (j.ziel[1] != ':') { scpy(j.b2, j.ziel, PL); if (j.b2[0] == '\\') { j.ziel[0] = j.o[0]; j.ziel[1] = ':'; j.ziel[2] = 0; } else scpy(j.ziel, j.o, PL); an(j.ziel, j.b2, PL); }
        if (j.ziel[slen(j.ziel) - 1] != '\\') an(j.ziel, "\\", PL);
        for (i = 3; j.ziel[i - 1]; i++) if (j.ziel[i] == '\\') { j.ziel[i] = 0; e = FileAttr(j.ziel, 0, 0) == 0xFFFF ? DirMake(j.ziel) : 0; if (e) return fehler(j.ziel, e); j.ziel[i] = '\\'; }
    }
    if (!(j.hb[0] = MemAlloc(32768UL, MEM_MOVABLE)) || !(j.hb[1] = MemAlloc(2048, MEM_MOVABLE))) return fehler(j.arch, RD_ERR_NOMEM);
    CursorBusy(TRUE);
    for (pos = j.cdoff, i = 0; i < j.anz; i++) { if ((e = satz(&pos)) != 0) return fehler(j.arch, e); if (gewollt(aus)) j.ges += j.e.cs; }
    j.t0 = TickCount();
    for (pos = j.cdoff, i = 0; i < j.anz; i++) {
        if ((e = satz(&pos)) != 0) return fehler(j.arch, e);
        if (!gewollt(aus)) continue;
        l = slen(j.e.n); if ((j.fl & FJF_PRUEF) && l && j.e.n[l - 1] == '/') continue;
        if (weiter(j.fl & FJF_PRUEF ? X_PRUEF : X_ENTP, j.e.n)) return RD_ERR_ABORT;
        if ((e = eine()) != 0) {
            if (e == RD_ERR_ABORT) return e;
            scpy(j.b2, j.e.n, PL); fehler(j.b2, e); j.fehl++;
            if (e == RD_ERR_FULL || e == RD_ERR_NODISK) return e;
        }
    }
    return 0;
}

/* ---- Packen ---- */
static WORD qlies(void *u, BYTE FAR *b, WORD n) { WORD r; (void)u; r = lesen(j.f, b, n); j.crc = CrcRechne(j.crc, b, r); j.rest += r; j.ist += r; weiter(X_PACK, j.zn); return r; }
static WORD aschreib(void *u, const BYTE FAR *b, WORD n)
{
    (void)u; j.out += n;
    if (j.rest > 1024 && j.out > j.rest + 1024) { j.gross = 1; return 0; }   /* waechst: aufhoeren, wird gespeichert */
    return FileWrite(j.af, b, n) == n ? n : 0;
}
static WORD eintragen(WORD meth, const FINDDATA *fd)   /* Verzeichnissatz anhaengen, gleichnamigen alten entfernen */
{
    BYTE FAR *c, FAR *h; WORD p, l = slen(j.zn), k, g; HMEM x;
    if (j.cdn + 46 + l > CDMAX || j.cdn + 46 + l < j.cdn) return E_VIELE;
    if (j.cdn + 46 + l > j.cdg) { if (!(x = MemRealloc(j.hcd, (DWORD)j.cdg + 4096, MEM_MOVABLE))) return RD_ERR_NOMEM; j.hcd = x; j.cdg += 4096; }
    if (!(c = (BYTE FAR *)MemLock(j.hcd))) return RD_ERR_NOMEM;
    for (p = 0; p + 46 <= j.cdn; p += g) {
        h = c + p; g = 46 + rw(h + 28) + rw(h + 30) + rw(h + 32); if (rl(h) != 0x02014B50UL || g > j.cdn - p) break;
        if (rw(h + 28) != l) continue;
        for (k = 0; k < l && gr((char)h[46 + k]) == gr(j.zn[k]); k++) ;
        if (k == l) { for (k = p; k + g < j.cdn; k++) c[k] = c[k + g]; j.cdn -= g; j.anz--; break; }
    }
    h = c + j.cdn; for (k = 0; k < 46; k++) h[k] = 0;
    wl(h, 0x02014B50UL); ww(h + 4, 20); ww(h + 6, meth ? 20 : 10); ww(h + 10, meth); ww(h + 12, fd->zeit); ww(h + 14, fd->datum);
    wl(h + 16, j.crc ^ 0xFFFFFFFFUL); wl(h + 20, j.out); wl(h + 24, j.rest); ww(h + 28, l); ww(h + 38, fd->attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_DIR | FA_ARCH)); wl(h + 42, j.apos);
    for (k = 0; k < l; k++) h[46 + k] = (BYTE)j.zn[k];
    j.cdn += 46 + l; j.anz++; MemUnlock(j.hcd); return 0;
}
static BYTE platz(DWORD ende)                     /* passt ab ende noch das Verzeichnis mit dem neuen Eintrag hin? */
{
    ende += (DWORD)j.cdn + 46 + slen(j.zn) + 22;
    return (BYTE)(ende <= j.g0 || ende - j.g0 <= j.di.frei);
}
static WORD eindatei(const FINDDATA *fd)          /* j.p als j.zn ab j.apos; 0 = ok */
{
    WORD l = slen(j.zn), r, meth = 8, i, n; DWORD ds, aus = 0;
    if (gleich(j.p, j.arch)) return 0;            /* das Archiv selbst nicht */
    if ((j.f = FileOpen(j.p, FO_READ | FO_DENYNONE)) < 0) return le();
    FileSeek(j.af, (long)j.apos, FS_SET); for (i = 0; i < 30; i++) j.io[i] = 0;
    wl(j.io, 0x04034B50UL); ww(j.io + 4, 20); ww(j.io + 8, 8); ww(j.io + 10, fd->zeit); ww(j.io + 12, fd->datum); ww(j.io + 26, l);
    for (i = 0; i < l; i++) j.io[30 + i] = (BYTE)j.zn[i];
    ds = j.apos + 30 + l; j.lf = 0; SetLastError(0);
    if (FileWrite(j.af, j.io, (WORD)(30 + l)) != (WORD)(30 + l)) { FileClose(j.f); return RD_ERR_FULL; }
    j.crc = 0xFFFFFFFFUL; j.rest = j.out = 0; j.gross = 0;
    {   BYTE FAR *b0 = (BYTE FAR *)MemLock(j.hb[0]), FAR *b3 = (BYTE FAR *)MemLock(j.hb[3]); WORD FAR *b1 = (WORD FAR *)MemLock(j.hb[1]), FAR *b2 = (WORD FAR *)MemLock(j.hb[2]);
        r = Deflate(qlies, aschreib, 0, b0, b1, b2, b3, &aus); for (i = 0; i < 4; i++) MemUnlock(j.hb[i]); }
    if (!zk_abbruch && ((r == ZE_SCHREIB && j.gross) || (!r && j.out >= j.rest))) {   /* nicht kleiner geworden: gespeichert ablegen */
        meth = 0; r = 0; j.ist -= j.rest; FileSeek(j.f, 0, FS_SET); FileSeek(j.af, (long)ds, FS_SET); j.rest = j.out = 0; j.crc = 0xFFFFFFFFUL;
        while ((n = qlies(0, j.io, PUF)) != 0 && !zk_abbruch) { if (FileWrite(j.af, j.io, n) != n) { r = ZE_SCHREIB; break; } j.out += n; }
    }
    FileClose(j.f);
    if (zk_abbruch) return RD_ERR_ABORT;
    if (!r && (j.lf || j.rest != fd->groesse)) { fehler(j.p, j.lf ? j.lf : RD_ERR_DISK); j.fehl++; return 0; }   /* nicht ganz gelesen: kommt nicht ins Archiv, weiter mit der naechsten */
    if (r) return r == ZE_SCHREIB ? RD_ERR_FULL : RD_ERR_DISK;
    FileSeek(j.af, (long)(j.apos + 8), FS_SET); ww(j.io, meth); FileWrite(j.af, j.io, 2);
    FileSeek(j.af, (long)(j.apos + 14), FS_SET); wl(j.io, j.crc ^ 0xFFFFFFFFUL); wl(j.io + 4, j.out); wl(j.io + 8, j.rest); if (FileWrite(j.af, j.io, 12) != 12) return RD_ERR_FULL;
    if (!platz(ds + j.out)) return RD_ERR_FULL;
    if ((r = eintragen(meth, fd)) != 0) return r;
    j.apos = ds + j.out; j.n++; dbg("gepackt ", j.zn); return 0;
}
static WORD hinein(const FINDDATA *fd, BYTE zaehlen)   /* j.p (Datei) */
{
    WORD e;
    if (zaehlen) { j.ges += fd->groesse; return 0; }
    if (weiter(X_PACK, j.zn)) return RD_ERR_ABORT;
    if ((e = eindatei(fd)) != 0 && e != RD_ERR_ABORT && e != RD_ERR_FULL && e != RD_ERR_NOMEM && e != E_VIELE && e != RD_ERR_DISK) { fehler(j.p, e); j.fehl++; e = 0; }   /* nicht lesbar: weiter mit der naechsten */
    return e;
}
static WORD baum(BYTE zaehlen)                    /* Ordner j.p samt Inhalt, Name im Archiv j.zn (ohne /) */
{
    WORD d = 0, r, e; FINDDATA *f; BYTE neu = 1;
    for (;;) {
        f = &j.fd[d];
        if (neu) {
            j.lp[d] = slen(j.p); j.lz[d] = slen(j.zn); if (j.lp[d] > 66 || j.lz[d] + 14 >= NL) return E_LANG;
            an(j.p, "\\*.*", PL); r = FileFindFirst(j.p, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | FA_ARCH, f); neu = 0;
        }
        j.p[j.lp[d]] = 0; j.zn[j.lz[d]] = 0;
        if (r) { if (r != RD_ERR_NOTFOUND) return r; if (!d) return 0; d--; }   /* Lesefehler: nicht fuer leer halten */
        else if (f->name[0] != '.' && !(f->attr & FA_LABEL)) {
            an(j.p, "\\", PL); an(j.p, f->name, PL); an(j.zn, "/", NL); an(j.zn, f->name, NL);
            if (f->attr & FA_DIR) { if (++d >= TMAX) return E_LANG; neu = 1; continue; }
            if ((e = hinein(f, zaehlen)) != 0) return e;
        }
        if (zaehlen && esc()) return RD_ERR_ABORT;
        r = FileFindNext(&j.fd[d]);
    }
}
static WORD alles(LPCSTR nam, BYTE zaehlen)
{
    static FINDDATA fd; static char n[14]; WORD e; LPCSTR s;
    for (s = nam; *s; ) {
        fern(n, s, sizeof n); while (*s++) ;
        scpy(j.p, j.o, PL); if (slen(j.p) + slen(n) > PMAX) return E_LANG;
        an(j.p, n, PL); scpy(j.zn, n, NL);
        if ((e = FileFindFirst(j.p, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | FA_ARCH, &fd)) != 0) return e;
        if ((e = fd.attr & FA_DIR ? baum(zaehlen) : hinein(&fd, zaehlen)) != 0) return e;
    }
    return 0;
}
static WORD packen(LPCSTR nam)
{
    static const WORD gr4[4] = { DEF_PUF0, DEF_PUF1, DEF_PUF2, DEF_PUF3 }; WORD i, e, e2 = 0, neu; BYTE FAR *c;
    if (!j.ziel[0]) {                             /* Vorschlag: Name des ersten Eintrags */
        scpy(j.ziel, j.o, PL); fern(j.b2, nam, 14); for (i = slen(j.b2); i && j.b2[i - 1] != '.'; i--) ; if (i > 1) j.b2[i - 1] = 0;
        an(j.ziel, j.b2, PL); an(j.ziel, ".ZIP", PL);
    }
    if ((j.fl & FJF_FRAGE) && (!InputBox(j.w, txt(X_FZIP), txt(X_TITEL), j.ziel, 79) || !j.ziel[0])) return RD_ERR_ABORT;
    for (i = 0; j.ziel[i]; i++) j.ziel[i] = gr(j.ziel[i]);
    if (j.ziel[1] != ':') { scpy(j.b2, j.ziel, PL); if (j.b2[0] == '\\') { j.ziel[0] = j.o[0]; j.ziel[1] = ':'; j.ziel[2] = 0; } else scpy(j.ziel, j.o, PL); an(j.ziel, j.b2, PL); }
    { char *q = name(j.ziel); while (*q && *q != '.') q++; if (!*q) an(j.ziel, ".ZIP", PL); }
    scpy(j.arch, j.ziel, PL); neu = FileAttr(j.arch, 0, 0) == 0xFFFF;
    if (!neu && (j.fl & FJF_FRAGE)) { fmt(txt(X_DAZU), j.arch); if (frage(MB_OKCANCEL | MB_ASK) != ID_OK) return RD_ERR_ABORT; }
    CursorBusy(TRUE);
    if ((e = alles(nam, 1)) != 0) return fehler(j.p, e);   /* Groesse fuer den Fortschritt, dabei faellt Fehlendes auf */
    for (i = 0; i < 4; i++) if (!(j.hb[i] = MemAlloc(gr4[i], MEM_MOVABLE))) return fehler(j.arch, RD_ERR_NOMEM);
    if ((j.af = neu ? FileCreate(j.arch, 0) : FileOpen(j.arch, FO_RW)) < 0) return fehler(j.arch, le());
    if (DriveInfo((WORD)(j.arch[0] - '@'), &j.di)) return fehler(j.arch, le());
    j.g0 = (DWORD)FileSeek(j.af, 0, FS_END);
    if ((e = kopf()) != 0) return fehler(j.arch, e);
    j.cdg = j.cdn > CDMAX - 4096 ? CDMAX : j.cdn + 4096;
    if (!(j.hcd = MemAlloc(j.cdg, MEM_MOVABLE)) || !(c = (BYTE FAR *)MemLock(j.hcd))) return fehler(j.arch, RD_ERR_NOMEM);
    if (j.cdn) { FileSeek(j.af, (long)j.cdoff, FS_SET); i = lesen(j.af, c, j.cdn); } else i = 0;
    MemUnlock(j.hcd); if (i != j.cdn || (i && j.anz == 0)) return fehler(j.arch, E_KEINZIP);
    j.apos = neu ? 0 : j.g0; j.t0 = TickCount();   /* hinter das alte Verzeichnis: bis zum Schliessen steht im Ordner die alte Laenge */
    e = alles(nam, 0);
    if (e && e != RD_ERR_ABORT) fehler(j.p, e);
    if (neu && (!j.n || e)) {                     /* abgebrochen oder voll: kein halbes Archiv liegen lassen */
        j.n = 0; FileClose(j.af); j.af = -1; FileDelete(j.arch); return e ? e : j.lf ? j.lf : RD_ERR_NOTFOUND; }
    /* Verzeichnis neu schreiben, auch nach Abbruch: was bis dahin gepackt ist, bleibt brauchbar. Nichts gepackt: nur wieder abschneiden */
    if (!j.n) { FileSeek(j.af, (long)j.g0, FS_SET); FileWrite(j.af, j.io, 0); }
    else if ((c = (BYTE FAR *)MemLock(j.hcd)) == 0) e2 = RD_ERR_NOMEM;
    else {
        FileSeek(j.af, (long)j.apos, FS_SET); if (FileWrite(j.af, c, j.cdn) != j.cdn) e2 = RD_ERR_FULL; MemUnlock(j.hcd);
        for (i = 0; i < 22; i++) j.io[i] = 0;
        wl(j.io, 0x06054B50UL); ww(j.io + 8, j.anz); ww(j.io + 10, j.anz); wl(j.io + 12, j.cdn); wl(j.io + 16, j.apos);
        if (FileWrite(j.af, j.io, 22) != 22) e2 = RD_ERR_FULL;
        FileWrite(j.af, j.io, 0);                 /* DOS: Laenge 0 schneidet die Datei hier ab */
    }
    if (e2 && !neu) { FileSeek(j.af, (long)j.g0, FS_SET); FileWrite(j.af, j.io, 0); j.n = 0; }   /* Verzeichnis passt nicht: das alte Archiv, wie es war */
    if (FileClose(j.af) && !e2) e2 = le();
    j.af = -1;
    if (e2 && !e) e = fehler(j.arch, e2);
    return e;
}

static void melden(char q, char z)                /* alle anderen Programme: auf diesen Laufwerken hat sich etwas geaendert */
{
    static TASKINFO ti; HTASK k, ich = TaskSelf(); WORD m = MsgRegister(FJ_MELDUNG);
    if (m) for (k = TaskFirst(&ti); k; k = TaskNext(k, &ti)) if (k != ich) PostTask(k, m, (WORD)((BYTE)gr(q) | (BYTE)gr(z) << 8), 0);
}
static BYTE warten(void)                          /* bis der Vorgang eines anderen Programms fertig ist; 0 = abgebrochen */
{
    TASKINFO ti; HTASK k; MSG m;
    for (;;) {
        for (k = TaskFirst(&ti); k && k != belegt; k = TaskNext(k, &ti)) ;
        if (!belegt || !k) return 1;
        if (k == TaskSelf()) { SetLastError(RD_ERR_BUSY); return 0; }
        while (PeekMessage(&m, 1)) {
            if (m.msg == M_QUIT || (m.msg == M_KEY && m.p1 == K_ESC)) { SetLastError(RD_ERR_ABORT); return 0; }
            if (m.msg == M_PAINT || m.msg == M_ERASEBKGND || m.msg == M_TIMER) DispatchMessage(&m);
        }
        TaskYield();
    }
}
BOOL RDEXPORT p_FileJob(HWND w, FILEJOB FAR *a)
{
    WORD e, i; BYTE *p; LPCSTR n;
    if (!a || a->groesse < sizeof(FILEJOB) || !a->ordner || a->ordner[1] != ':' || !a->namen || !a->namen[0]) { SetLastError(RD_ERR_HANDLE); return FALSE; }
    a->fertig = 0;
    if (!warten()) return FALSE;
    belegt = TaskSelf(); CrcInit(); zk_abbruch = 0;
    for (p = (BYTE *)&j, i = 0; i < sizeof j; i++) p[i] = 0;
    j.w = w; j.art = a->art; j.fl = a->flags; j.en = (BYTE)(LangGet() == RD_LANG_EN); j.alle = (BYTE)((j.fl & FJF_ALLE) != 0); j.af = -1;
    fern(j.o, a->ordner, PL); for (i = 0; j.o[i]; i++) j.o[i] = gr(j.o[i]); if (j.o[i - 1] != '\\') an(j.o, "\\", PL);
    fern(j.ziel, a->ziel, 80); n = a->namen;
    if (!(j.hio = MemAlloc(PUF, MEM_MOVABLE)) || !(j.io = (BYTE FAR *)MemLock(j.hio))) e = fehler(j.o, RD_ERR_NOMEM);
    else if (j.art == FJ_ZIP) e = packen(n);
    else { scpy(j.arch, j.o, PL); fern(j.b2, n, 14); an(j.arch, j.b2, PL); for (i = 0; j.arch[i]; i++) j.arch[i] = gr(j.arch[i]); while (*n++) ; e = entpacken(n); }
    CursorBusy(FALSE);
    if (j.af >= 0) FileClose(j.af);
    if (j.dlg && IsWindow(j.dlg)) { DestroyWindow(j.dlg); if (w && IsWindow(w)) SetActive(w); }
    for (i = 0; i < 4; i++) if (j.hb[i]) MemFree(j.hb[i]);
    if (j.hcd) MemFree(j.hcd); if (j.hio) { if (j.io) MemUnlock(j.hio); MemFree(j.hio); }
    for (i = 0; i < j.mn; i++) PostTask(TaskSelf(), j.m[i].msg, j.m[i].p1, j.m[i].p2);
    dbg(e ? "Ende mit Fehler " : "fertig ", zahl(e ? e : j.n));
    if (!(j.fl & FJF_PRUEF) && (j.n || j.fehl)) melden(j.o[0], j.ziel[0]);
    for (i = 0; i < 80; i++) a->ziel[i] = j.ziel[i];
    a->fertig = j.n; if (j.fehl) a->flags |= FJF_REST;
    belegt = 0; SetLastError(e);
    return (BOOL)!e;
}
static void RDEXPORT ende(void) { }
static struct { WORD n; FARPROC f[2]; } ext = { 2, { (FARPROC)ende, (FARPROC)p_FileJob } };
void FAR * RDAPI RdModInit(void) { return &ext; }
