/* RDDATEI.C - Dateimanager: links Ordnerbaum, rechts Dateiliste, fuer Laufwerke und FTP-Server (ersetzt spaeter RDFTP.EXE).
 * Stufe 1 (16.12.2026): Baum, Liste, Sortieren, Auswahl, Oeffnen, Zurueck/Vorwaerts, FTP verbinden und ansehen.
 * Aussehen und Bedienung nach Karstens DOS-Explorer, neu geschrieben.
 *
 * Pfad pf: Laufwerk "C:\ORDNER\" (immer mit \ am Ende), Server "/pub" (ohne / am Ende). Das erste Zeichen '/' heisst FTP.
 * Liste: Saetze ENT im Block hl, Namen hintereinander im Block hn, beide wachsen mit (bis LMAX Eintraege, danach Hinweis).
 * Baum: Saetze KNOTEN in Anzeigereihenfolge, tiefe 0 = Laufwerk bzw. Server; zugeklappte Unterordner sind nicht gespeichert.
 * Zeichnen: Baum und Liste loeschen nie den Hintergrund (RD_NOBG), Text wird deckend geschrieben: kein Flackern.
 * Die Liste merkt sich je Bildschirmzeile, was dort steht (hs), und schreibt beim Blaettern nur die Zeichen, die sich
 * aendern. Das ist schneller als ScrollWindow: RDGDI kopiert Schirm -> Schirm zeilenweise ueber einen Puffer.
 * Befehlszeile "[V] [T] [Ordner]": V verbindet sofort, T Testmodus (DbgPrint "DATEI: ..."), test/rddatei.sh. */
#include "RD2.H"
#include "DATEI.H"

#define CM_OEFFNEN 101
#define CM_NEU     102
#define CM_PFAD    103
#define CM_ENDE    109
#define CM_ALLE    201
#define CM_UMKEHR  202
#define CM_SORT    301                            /* 301..304 Name, Typ, Groesse, Datum */
#define CM_AB      305
#define CM_VERST   306
#define CM_BAUM    307
#define CM_ZURUECK 308
#define CM_VOR     309
#define CM_HOCH    310
#define CM_VERB    401
#define CM_TRENN   402
#define M_MODWEG   (M_USER + 2)                   /* an uns selbst: DATFTP.MOD freigeben (nie aus dem Modul heraus) */

#define PFL  128
#define LMAX 4000
#define NBYT 60000U
#define KMAX 900
#define SYB  16                                   /* Breite eines kleinen Symbols */
#define TX   (SYB + 4)                            /* Liste: Text beginnt hier */
#define EINR 14                                   /* Baum: Einrueckung je Ebene */
#define SPB  6                                    /* Trenner */
enum { SY_ORDNER, SY_DATEI, SY_PROG, SY_DISK, SY_PLATTE, SY_NETZ, SY_PLUS, SY_MINUS, SY_LINKS, SY_RECHTS, SY_HOCH, SY_AUF, SY_AB, NSYM };

typedef struct { WORD nm, dat, zeit; BYTE attr, mk; DWORD gr; } ENT;
typedef struct { BYTE tiefe, fl; char n[FN]; } KNOTEN;
#define K_AUF  1                                  /* aufgeklappt */
#define K_LEER 2                                  /* hat keine Unterordner (gelesen) */
#define K_FTP  4
#define K_DISK 8

static HINST hi; static HWND hw, wb, wl; static HMENU mn;
static short cw, th, cbr, cho;                    /* Zeichen, Fenster innen */
static short yl, bl, kopfh;                       /* Oberkante Kopfzeile, Breite des Baums, Hoehe der Knopfzeile (0 = keine) */
static BYTE test, mess, klein, baum_an = 1, zieht, inliste = 1; static short zx;
static char pf[PFL], titel[PFL + 20], st[100], buf[200];
static HBMP sbm; static HDC sdc;

static HMEM hl, hn, hk; static ENT FAR *L; static char FAR *N; static KNOTEN FAR *K; static BYTE gesp;
static WORD n, lcap, nu, ncap, cur, oben, zeilen, anker; static BYTE voll;
static WORD kn, kcap, kcur = 0xFFFF, koben, kzeilen;
static BYTE sortart, ab, verst; static DWORD frei, summe; static WORD nmark; static BYTE freida;
static char sname[FN];                            /* Cursor nach dem Lesen auf diesen Namen */

static char vl[8][PFL]; static BYTE vn, vp;       /* Verlauf: vn Eintraege, vp der jetzige */
static HMOD fm; static F_START fstart; static F_MSG fmsg; static F_ORDNER fordner; static F_ENDE fende;
static BYTE ftpda, ftpwart, vnicht; static char fziel[PFL], srvname[40];   /* ftpwart: Antwort gehoert in die Liste */

/* ---------------- Hilfen ---------------- */
static WORD slen(LPCSTR s) { WORD i = 0; while (s[i]) i++; return i; }
static void scpy(char *d, LPCSTR s, WORD m) { while (--m && *s) *d++ = *s++; *d = 0; }
static void scat(char *d, LPCSTR s, WORD m) { WORD l = slen(d); if (l < m) scpy(d + l, s, (WORD)(m - l)); }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static short vgl(LPCSTR a, LPCSTR b) { while (*a && gr(*a) == gr(*b)) { a++; b++; } return (short)((BYTE)gr(*a) - (BYTE)gr(*b)); }
static char *zahl(char *d, DWORD v)               /* mit Tausenderpunkten, liefert das Ende */
{
    char t[16]; WORD i = 0, k = 0;
    do { if (k && !(k % 3)) t[i++] = '.'; t[i++] = (char)('0' + (WORD)(v % 10)); k++; } while ((v /= 10) != 0);
    while (i) *d++ = t[--i];
    *d = 0; return d;
}
static void pr(LPCSTR a, LPCSTR b) { char t[160]; if (!test) return; scpy(t, "DATEI: ", sizeof t); scat(t, a, sizeof t); scat(t, b, sizeof t); DbgPrint(t); }
static void prz(LPCSTR a, WORD v) { char t[8]; zahl(t, v); pr(a, t); }
static BYTE istftp(void) { return (BYTE)(pf[0] == '/'); }
static LPCSTR endung(LPCSTR s) { LPCSTR p = 0; for (; *s; s++) if (*s == '.') p = s + 1; return p ? p : s; }
static void sperr(void) { if (!gesp++) { L = hl ? (ENT FAR *)MemLock(hl) : 0; N = hn ? (char FAR *)MemLock(hn) : 0; K = hk ? (KNOTEN FAR *)MemLock(hk) : 0; } }
static void los(void) { if (!--gesp) { if (hl) MemUnlock(hl); if (hn) MemUnlock(hn); if (hk) MemUnlock(hk); } }
static BYTE wachse(HMEM *h, DWORD g)              /* Block vergroessern, waehrend nichts gesperrt ist; 1 = ok */
{
    HMEM x = *h ? MemRealloc(*h, g, MEM_MOVABLE) : MemAlloc(g, MEM_MOVABLE);
    if (!x) return 0;
    *h = x; return 1;
}
static void status(LPCSTR t) { RECT r; scpy(st, t, sizeof st); r.l = 0; r.r = cbr; r.t = (short)(cho - th - 3); r.b = cho; InvalidateRect(hw, &r, FALSE); }
static void statz(WORD id, LPCSTR b) { scpy(buf, StrGet(hi, id), sizeof buf); scat(buf, b, sizeof buf); pr("Status ", buf); status(buf); }

/* ---------------- Kleine Symbole: einmal in eine Bitmap, danach nur noch kopieren ---------------- */
static const WORD sym[NSYM][12] = {
    { 0x0000, 0x3C00, 0x4200, 0x81FC, 0x8002, 0x8002, 0x8002, 0x8002, 0x8002, 0x8002, 0xFFFE, 0x0000 },
    { 0x3FC0, 0x2060, 0x2050, 0x2078, 0x2008, 0x2008, 0x2008, 0x2008, 0x2008, 0x2008, 0x2008, 0x3FF8 },
    { 0x0000, 0xFFFE, 0xFFFE, 0x8002, 0xBF02, 0x8002, 0xBFC2, 0x8002, 0xBE02, 0x8002, 0xFFFE, 0x0000 },
    { 0xFFFC, 0xA016, 0xA016, 0xA016, 0x9FE2, 0x8002, 0x9FE2, 0xA012, 0xAFD2, 0xA012, 0xA012, 0xFFFE },
    { 0x0000, 0x0000, 0x3FF8, 0x4004, 0x8002, 0xFFFE, 0x8002, 0x801A, 0x8002, 0xFFFE, 0x0000, 0x0000 },
    { 0x7F00, 0x4100, 0x4100, 0x7F00, 0x0800, 0x0FE0, 0x0020, 0x01FC, 0x0104, 0x0104, 0x01FC, 0x0000 },
    { 0x0000, 0xFF80, 0x8080, 0x8880, 0x8880, 0xBE80, 0x8880, 0x8880, 0x8080, 0xFF80, 0x0000, 0x0000 },
    { 0x0000, 0xFF80, 0x8080, 0x8080, 0x8080, 0xBE80, 0x8080, 0x8080, 0x8080, 0xFF80, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0800, 0x1800, 0x3F80, 0x7F80, 0x3F80, 0x1800, 0x0800, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0200, 0x0300, 0x3F80, 0x3FC0, 0x3F80, 0x0300, 0x0200, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0800, 0x1C00, 0x3E00, 0x7F00, 0x1C00, 0x1C00, 0x1C00, 0x1C00, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000, 0x0800, 0x1C00, 0x3E00, 0x7F00, 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000, 0x7F00, 0x3E00, 0x1C00, 0x0800, 0x0000, 0x0000, 0x0000, 0x0000 } };
static const WORD sym8[NSYM][8] = {                   /* CGA: Zeile 8 Punkte hoch */
    { 0x0000, 0x7800, 0x87F8, 0x8008, 0x8008, 0x8008, 0xFFF8, 0x0000 },
    { 0x3F80, 0x20C0, 0x2040, 0x2040, 0x2040, 0x2040, 0x3FC0, 0x0000 },
    { 0xFFF8, 0xFFF8, 0x8008, 0xBE08, 0xBF88, 0x8008, 0xFFF8, 0x0000 },
    { 0xFFF8, 0xA028, 0xBFE8, 0x8008, 0x9FC8, 0x9048, 0xFFF8, 0x0000 },
    { 0x0000, 0x7FF0, 0x8008, 0xFFF8, 0x8028, 0xFFF8, 0x0000, 0x0000 },
    { 0xFE00, 0x8200, 0xFE00, 0x1000, 0x13F8, 0x1E08, 0x03F8, 0x0000 },
    { 0xFF80, 0x8880, 0x8880, 0xBE80, 0x8880, 0x8880, 0xFF80, 0x0000 },
    { 0xFF80, 0x8080, 0x8080, 0xBE80, 0x8080, 0x8080, 0xFF80, 0x0000 },
    { 0x1000, 0x3000, 0x7F80, 0x3000, 0x1000, 0x0000, 0x0000, 0x0000 },
    { 0x0400, 0x0600, 0x7F80, 0x0600, 0x0400, 0x0000, 0x0000, 0x0000 },
    { 0x1000, 0x3800, 0x7C00, 0x1000, 0x1000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0800, 0x1C00, 0x3E00, 0x7F00, 0x0000, 0x0000 },
    { 0x0000, 0x7F00, 0x3E00, 0x1C00, 0x0800, 0x0000, 0x0000, 0x0000 } };
static void symbole(void)
{
    WORD s, y, x, a, m; RECT r; short o = (short)(th >= 12 ? (th - 12) / 2 : 0);
    if (!(sbm = BmpCreate(NSYM * SYB, (WORD)th, 1)) || !(sdc = BmpDC(sbm))) return;
    r.l = r.t = 0; r.r = NSYM * SYB; r.b = th; SetBrush(sdc, C_WHITE, PAT_SOLID); FillRect(sdc, &r); SetPen(sdc, C_BLACK);
    for (s = 0; s < NSYM; s++) for (y = 0; y < (WORD)(th >= 12 ? 12 : 8); y++) {
        m = th >= 12 ? sym[s][y] : sym8[s][y];
        for (x = 0; x < 16; x++) if (m & (0x8000u >> x)) { a = x; while (x < 15 && (m & (0x8000u >> (x + 1)))) x++; Line(sdc, (short)(s * SYB + a), (short)(y + o), (short)(s * SYB + x), (short)(y + o)); }
    }
}
static void symb(HDC d, short x, short y, WORD s) { if (sdc) BitBlt(d, x, y, SYB, th, sdc, (short)(s * SYB), 0, ROP_COPY); }
static void weiss(HDC d, short l, short t, short r, short b) { RECT q; if (l >= r || t >= b) return; q.l = l; q.t = t; q.r = r; q.b = b; SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &q); }
static void schwarz(HDC d, BYTE inv) { SetBkMode(d, BK_OPAQUE); SetTextColor(d, inv ? C_WHITE : C_BLACK); SetBkColor(d, inv ? C_BLACK : C_WHITE); }

static void rahmen(HDC d, short x, short y, short b, BYTE inv)   /* Cursor bzw. Auswahl ohne Eingabe; CGA: nur ein Strich, der Rahmen schnitte in die Buchstaben */
{
    RECT r; SetPen(d, inv ? C_WHITE : C_BLACK);
    if (th < 12) { if (!inv) Line(d, x, (short)(y + th - 1), (short)(x + b - 1), (short)(y + th - 1)); return; }
    r.l = x; r.r = (short)(x + b); r.t = y; r.b = (short)(y + th); Frame(d, &r);
}

/* ---------------- Liste ---------------- */
typedef struct { BYTE da, sym, mk, rahm; char t[92]; } SZEILE;   /* eine Bildschirmzeile der Liste; da = 0: unbekannt, ganz zeichnen */
static HMEM hs; static SZEILE FAR *S; static WORD scap;
static void alt_weg(void) { WORD i; if (hs && (S = (SZEILE FAR *)MemLock(hs)) != 0) { for (i = 0; i < scap; i++) S[i].da = 0; MemUnlock(hs); } }
static WORD sp_attr, sp_zeit, sp_dat, sp_gr, nc;  /* Spalten in Zeichen: Anfang, Groesse: Ende; 0xFFFF = kein Platz */
static void spalten(void)
{
    RECT r; GetClientRect(wl, &r);
    nc = (WORD)((r.r - TX) / cw); if (nc > 90) nc = 90;
    sp_attr = sp_zeit = sp_dat = 0xFFFF; sp_gr = nc;
    if (nc >= 24) {
        WORD p = nc;
        if (nc >= 50) { p -= 4; sp_attr = p; p--; }
        if (nc >= 45) { p -= 5; sp_zeit = p; p--; }
        if (nc >= 36) { p -= 10; sp_dat = p; p -= 2; }
        sp_gr = p;
    }
    zeilen = (WORD)(r.b / th); if (!zeilen) zeilen = 1;
    if (zeilen > scap && wachse(&hs, (DWORD)zeilen * sizeof(SZEILE))) scap = zeilen;   /* misslingt: Zeilen darueber immer ganz */
}
static void zwei(char *d, WORD v) { d[0] = (char)('0' + v / 10 % 10); d[1] = (char)('0' + v % 10); }
static void lzeile(HDC d, WORD i)                 /* Zeile i; nur was sich gegenueber dem Schirm aendert */
{
    char t[92], z[16]; WORD k, m; ENT FAR *e = &L[i]; LPCSTR s = N + e->nm; short y = (short)((i - oben) * th); BYTE o = (BYTE)(e->attr & FA_DIR);
    for (k = 0; k < nc; k++) t[k] = ' ';
    m = (WORD)(sp_gr - (o ? 1 : 11)); if (nc < 24) m = nc;
    for (k = 0; s[k] && k < m; k++) t[k] = s[k];
    if (s[k] && k) t[k - 1] = '~';
    if (!o && nc >= 24) { zahl(z, e->gr); m = slen(z); for (k = 0; k < m; k++) t[sp_gr - m + k] = z[k]; }
    if (sp_dat != 0xFFFF && e->dat) { char *q = t + sp_dat; zwei(q, e->dat & 31); q[2] = '.'; zwei(q + 3, (e->dat >> 5) & 15); q[5] = '.'; m = (WORD)(1980 + (e->dat >> 9)); zwei(q + 6, m / 100); zwei(q + 8, m % 100); }
    if (sp_zeit != 0xFFFF && e->dat) { char *q = t + sp_zeit; zwei(q, e->zeit >> 11); q[2] = ':'; zwei(q + 3, (e->zeit >> 5) & 63); }
    if (sp_attr != 0xFFFF && !istftp()) { char *q = t + sp_attr; q[0] = (char)(e->attr & FA_RDONLY ? 'R' : '-'); q[1] = (char)(e->attr & FA_HIDDEN ? 'H' : '-'); q[2] = (char)(e->attr & FA_SYSTEM ? 'S' : '-'); q[3] = (char)(e->attr & FA_ARCH ? 'A' : '-'); }
    s = endung(s);
    {   BYTE sy = (BYTE)(o ? SY_ORDNER : !vgl(s, "EXE") || !vgl(s, "COM") || !vgl(s, "BAT") ? SY_PROG : SY_DATEI), rahm = (BYTE)(i == cur && inliste && GetFocus() == wl);
        WORD a = 0, b = nc; SZEILE FAR *z = 0;
        if (i - oben < scap && (S = (SZEILE FAR *)MemLock(hs)) != 0) z = &S[i - oben];
        if (!z || !z->da || z->sym != sy) symb(d, 2, y, sy);
        if (z && z->da && z->mk == e->mk && !z->rahm && !rahm) { while (a < b && z->t[a] == t[a]) a++; while (b > a && z->t[b - 1] == t[b - 1]) b--; }
        if (b > a) { schwarz(d, e->mk); TextOut(d, (short)(TX + a * cw), y, t + a, (short)(b - a)); }
        if (rahm) rahmen(d, TX, y, (short)(nc * cw), e->mk);
        if (z) { z->da = 1; z->sym = sy; z->mk = e->mk; z->rahm = rahm; for (k = a; k < b; k++) z->t[k] = t[k]; }
        if (z) MemUnlock(hs); }
}
static void lbalken(void) { ScrollSet(wl, SB_VERT, (short)oben, (short)(n > zeilen ? n - zeilen : 0), (short)zeilen); }
static void lmalen(void)
{
    PAINT ps; HDC d = BeginPaint(wl, &ps); RECT r; WORD i;
    GetClientRect(wl, &r); sperr(); alt_weg();    /* hier kann Fremdes gestanden haben */
    if (ps.neu.l < 2) weiss(d, 0, ps.neu.t, 2, ps.neu.b);
    if (ps.neu.r > TX - 2) { weiss(d, TX - 2, ps.neu.t, TX, ps.neu.b); weiss(d, (short)(TX + nc * cw), ps.neu.t, r.r, ps.neu.b); }
    for (i = oben + (WORD)(ps.neu.t / th); i < n && i < oben + zeilen && (short)((i - oben) * th) < ps.neu.b; i++) lzeile(d, i);
    los();
    i = n > oben ? n - oben : 0; if (i > zeilen) i = zeilen;
    weiss(d, 0, (short)(i * th), r.r, r.b);
    EndPaint(wl, &ps);
}
static void lneu(WORD i)                          /* eine sichtbare Zeile sofort zeichnen */
{
    HDC d; if (i < oben || i >= oben + zeilen || i >= n) return;
    d = GetDC(wl); if (d) { sperr(); lzeile(d, i); los(); ReleaseDC(wl, d); }
}
static void lrollen(WORD neu)                     /* oberste Zeile setzen */
{
    WORD m = n > zeilen ? n - zeilen : 0, i; HDC d;
    if (neu > m) neu = m;
    if (neu == oben) return;
    oben = neu; UpdateWindow(wl);
    if ((d = GetDC(wl)) != 0) { sperr(); for (i = oben; i < n && i < oben + zeilen; i++) lzeile(d, i); los(); ReleaseDC(wl, d); }
    lbalken();
}
static BYTE L_mark(WORD i) { BYTE m; sperr(); m = L[i].mk; los(); return m; }
static void stat_neu(void) { st[0] = 0; status(""); }
static void summen(void) { WORD i; nmark = 0; summe = 0; for (i = 0; i < n; i++) if (L[i].mk) { nmark++; summe += L[i].gr; } }
static void setz(WORD i, BYTE wie)                /* Cursor auf i; wie 0 nur diesen waehlen, 1 vom Anker bis hier, 2 umschalten, 3 nur Cursor */
{
    WORD j, a, b, alt = cur; BYTE m; static BYTE neu[12]; WORD o;
    if (!n) return;
    if (i >= n) i = n - 1;
    if (wie != 1) anker = i;
    a = anker < i ? anker : i; b = anker < i ? i : anker;
    for (j = 0; j < sizeof neu; j++) neu[j] = 0;
    cur = i; o = oben;
    if (i < oben) o = i; else if (i >= oben + zeilen) o = i - zeilen + 1;
    sperr();
    if (!wie && nmark <= 1 && (!nmark || L[alt].mk)) {   /* haeufigster Fall: nur die alte und die neue Zeile, ohne die ganze Liste */
        L[alt].mk = 0; L[i].mk = 1; nmark = 1; summe = L[i].gr;
        if (o != oben) lrollen(o); lneu(alt); if (alt != i) lneu(i);
        los(); if (st[0]) stat_neu(); return;
    }
    for (j = 0; j < n; j++) {
        m = wie == 0 ? (BYTE)(j == i) : wie == 1 ? (BYTE)(j >= a && j <= b) : wie == 2 && j == i ? (BYTE)!L[j].mk : L[j].mk;
        if (m != L[j].mk || j == alt || j == i) { L[j].mk = m; if (j >= o && j - o < sizeof neu * 8) neu[(j - o) >> 3] |= 1 << ((j - o) & 7); }
    }
    summen();
    lrollen(o);
    for (j = 0; j < zeilen && j < sizeof neu * 8; j++) if (neu[j >> 3] & (1 << (j & 7))) lneu(oben + j);
    los(); stat_neu();
}
static void alle(BYTE um)                         /* alles markieren, um: Markierung umkehren */
{
    WORD i; sperr(); for (i = 0; i < n; i++) L[i].mk = (BYTE)(um ? !L[i].mk : 1);
    summen(); los(); InvalidateRect(wl, 0, FALSE); stat_neu(); prz("markiert ", nmark);
}

/* ---- Lesen und Sortieren ---- */
static void leeren(void) { n = 0; nu = 0; cur = oben = anker = 0; voll = 0; nmark = 0; summe = 0; }
static void rein(LPCSTR s, BYTE attr, WORD dat, WORD zeit, DWORD g)   /* Eintrag anhaengen */
{
    WORD l = slen(s) + 1; char t[FN];
    if (voll) return;
    scpy(t, s, sizeof t);                         /* s kann in einem Block liegen, der gleich umzieht */
    if (n >= lcap) { if (lcap >= LMAX || !wachse(&hl, (DWORD)(lcap + 128) * sizeof(ENT))) { voll = 1; return; } lcap += 128; }
    if (nu + l > ncap) { if (ncap >= NBYT || !wachse(&hn, (DWORD)ncap + 2000)) { voll = 1; return; } ncap += 2000; }
    sperr();
    { ENT FAR *e = &L[n]; char FAR *q = N + nu; WORD i; e->nm = nu; e->attr = attr; e->mk = 0; e->dat = dat; e->zeit = zeit; e->gr = g; for (i = 0; i < l && i < FN; i++) q[i] = t[i]; }
    nu += l; n++; los();
}
static BYTE vorher(const ENT *a, ENT FAR *b)      /* a vor b? Ordner immer zuerst, Ordner nur nach Namen oder Datum */
{
    LPCSTR x = N + a->nm, y = N + b->nm; short c = 0; BYTE o = (BYTE)(a->attr & FA_DIR);
    if (o != (b->attr & FA_DIR)) return (BYTE)(o != 0);
    if (sortart == 1 && !o) c = vgl(endung(x), endung(y));
    else if (sortart == 2 && a->gr != b->gr) c = (short)(a->gr < b->gr ? -1 : 1);
    else if (sortart == 3) c = (short)(a->dat != b->dat ? (a->dat < b->dat ? -1 : 1) : a->zeit != b->zeit ? (a->zeit < b->zeit ? -1 : 1) : 0);
    if (!c) c = vgl(x, y);
    return (BYTE)(ab ? c > 0 : c < 0);
}
static void sortieren(void)                       /* Shellsort, Cursor bleibt auf seinem Namen */
{
    WORD g, i, j, c; ENT t;
    sperr(); c = cur < n ? L[cur].nm : 0;
    for (g = 1; g < n / 3; ) g = g * 3 + 1;
    for (; g; g /= 3) for (i = g; i < n; i++) {
        t = L[i]; for (j = i; j >= g && vorher(&t, &L[j - g]); j -= g) L[j] = L[j - g];
        L[j] = t;
    }
    for (i = 0; i < n; i++) if (L[i].nm == c) { cur = i; break; }
    if (n) { pr("erster ", N + L[0].nm); pr("letzter ", N + L[n - 1].nm); }
    los();
}
static void platz(void)
{
    DRIVEINFO di; freida = 0;
    if (!istftp() && !DriveInfo((WORD)(pf[0] - '@'), &di)) { frei = di.frei; freida = 1; }
}
static void liste_da(void)                        /* frisch gelesen: ordnen, Cursor, anzeigen */
{
    WORD i;
    DWORD t0 = TickCount(), t1;
    cur = 0; sortieren(); cur = 0; t1 = TickCount(); sperr();
    if (sname[0]) for (i = 0; i < n; i++) if (!vgl(N + L[i].nm, sname)) { cur = i; break; }
    sname[0] = 0; if (n) L[cur].mk = 1;
    summen(); los(); anker = cur; oben = cur >= zeilen ? cur - zeilen / 2 : 0;
    if (oben + zeilen > n) oben = n > zeilen ? n - zeilen : 0;
    lbalken(); InvalidateRect(wl, 0, FALSE); stat_neu();
    if (voll) statz(8, "");
    if (mess) { prz("ms Ordnen ", (WORD)(t1 - t0)); t1 = TickCount(); UpdateWindow(wl); prz("ms Zeichnen ", (WORD)(TickCount() - t1)); }
    prz("Eintraege ", n);
}
static WORD lesen(LPCSTR p)                       /* Ordner auf einem Laufwerk; 0 = ok */
{
    FINDDATA f; WORD r; char m[PFL + 4]; DWORD t0;
    scpy(m, p, sizeof m); scat(m, "*.*", sizeof m);
    CursorBusy(TRUE);
    r = FileFindFirst(m, (WORD)(FA_DIR | (verst ? FA_HIDDEN | FA_SYSTEM : 0)), &f);
    if (r && r != RD_ERR_NOTFOUND) { CursorBusy(FALSE); return r; }   /* alte Liste bleibt stehen */
    if (r && p[3]) { scpy(m, p, sizeof m); m[slen(m) - 1] = 0; if (FileAttr(m, 0, 0) == 0xFFFF) { CursorBusy(FALSE); return r; } }   /* Ordner gibt es nicht (mehr) */
    t0 = TickCount(); leeren();
    if (!r) do {
        if ((f.attr & FA_LABEL) || f.name[0] == '.') continue;
        rein(f.name, f.attr, f.datum, f.zeit, f.groesse);
    } while (!voll && !FileFindNext(&f));
    CursorBusy(FALSE); if (mess) prz("ms Lesen ", (WORD)(TickCount() - t0));
    return 0;
}

/* ---------------- Baum ---------------- */
static void kpfad(WORD i, char *d)                /* Pfad eines Knotens */
{
    WORD kette[24], m = 0; BYTE t = K[i].tiefe, ftp; char s[FN];
    kette[m++] = i;
    while (t) { while (i && K[i].tiefe >= t) i--; t = K[i].tiefe; if (m < 24) kette[m++] = i; }
    ftp = (BYTE)(K[i].fl & K_FTP);
    if (ftp) scpy(d, "/", PFL); else { d[0] = K[i].n[0]; d[1] = ':'; d[2] = '\\'; d[3] = 0; }
    for (m--; m; m--) { scpy(s, K[kette[m - 1]].n, sizeof s); if (ftp && d[1]) scat(d, "/", PFL); scat(d, s, PFL); if (!ftp) scat(d, "\\", PFL); }
}
static BYTE kplatz(WORD i, LPCSTR s, BYTE tiefe, BYTE fl)   /* Knoten vor i einfuegen; nur mit genau einer Sperre oder ohne */
{
    WORD j; char t[FN]; BYTE g = gesp;
    scpy(t, s, sizeof t);
    if (kn >= kcap) {
        if (kcap >= KMAX) return 0;
        if (g) { gesp = 1; los(); }
        j = wachse(&hk, (DWORD)(kcap + 32) * sizeof(KNOTEN)); if (j) kcap += 32;
        if (g) { sperr(); gesp = g; }
        if (!j) return 0;
    }
    sperr();
    for (j = kn; j > i; j--) K[j] = K[j - 1];
    K[i].tiefe = tiefe; K[i].fl = fl; for (j = 0; j < FN; j++) K[i].n[j] = t[j];
    kn++; if (kcur != 0xFFFF && kcur >= i) kcur++;
    los(); return 1;
}
static void kzu(WORD i)                           /* alles unter i entfernen */
{
    WORD e = i + 1, m;
    sperr(); while (e < kn && K[e].tiefe > K[i].tiefe) e++;
    m = e - i - 1; if (m) { for (; e < kn; e++) K[e - m] = K[e]; kn -= m; }
    if (kcur != 0xFFFF && kcur > i) { if (kcur <= i + m) kcur = i; else kcur -= m; }
    K[i].fl &= ~K_AUF; los();
}
static WORD ksuche(WORD i, LPCSTR s)              /* Kind von i mit Namen s, 0xFFFF = keins */
{
    WORD j; BYTE t = K[i].tiefe;
    for (j = i + 1; j < kn && K[j].tiefe > t; j++) if (K[j].tiefe == t + 1 && !vgl(K[j].n, s)) return j;
    return 0xFFFF;
}
static void kkind(WORD i, LPCSTR s)               /* Kind alphabetisch einfuegen */
{
    WORD j; BYTE t = K[i].tiefe;
    for (j = i + 1; j < kn && K[j].tiefe > t; j++) if (K[j].tiefe == t + 1 && vgl(K[j].n, s) > 0) break;
    kplatz(j, s, (BYTE)(t + 1), (BYTE)(K[i].fl & K_FTP));
}
static void kauf(WORD i)                          /* aufklappen: Unterordner aus der Liste (gleicher Pfad) oder von der Platte */
{
    char p[PFL + 4]; FINDDATA f; WORD j, a;
    sperr(); kzu(i); kpfad(i, p); a = kn;
    if (!vgl(p, pf)) { for (j = 0; j < n; j++) if (L[j].attr & FA_DIR) kkind(i, N + L[j].nm); }
    else if (!(K[i].fl & K_FTP)) {
        scat(p, "*.*", sizeof p); CursorBusy(TRUE);
        if (!FileFindFirst(p, (WORD)(FA_DIR | (verst ? FA_HIDDEN | FA_SYSTEM : 0)), &f)) do {
            if ((f.attr & FA_DIR) && f.name[0] != '.') kkind(i, f.name);
        } while (!FileFindNext(&f));
        CursorBusy(FALSE);
    }
    K[i].fl = (BYTE)((K[i].fl & ~(K_AUF | K_LEER)) | (kn > a ? K_AUF : K_LEER));
    los();
}
static void bbalken(void) { if (koben + kzeilen > kn) koben = kn > kzeilen ? kn - kzeilen : 0; ScrollSet(wb, SB_VERT, (short)koben, (short)(kn > kzeilen ? kn - kzeilen : 0), (short)kzeilen); }
static void bzeile(HDC d, WORD i, short br)
{
    char t[FN + 20]; KNOTEN FAR *k = &K[i]; short y = (short)((i - koben) * th), x = (short)(2 + k->tiefe * EINR), w; BYTE wahl = (BYTE)(i == kcur);
    weiss(d, 0, y, x, (short)(y + th));
    if (k->fl & K_LEER) weiss(d, x, y, (short)(x + EINR), (short)(y + th)); else symb(d, x, y, k->fl & K_AUF ? SY_MINUS : SY_PLUS);
    x += EINR; symb(d, x, y, k->tiefe ? SY_ORDNER : k->fl & K_FTP ? SY_NETZ : k->fl & K_DISK ? SY_DISK : SY_PLATTE); x += SYB + 1;
    weiss(d, (short)(x - 1), y, x, (short)(y + th));
    scpy(t, k->n, FN); if (!k->tiefe) { scat(t, " ", sizeof t); scat(t, k->fl & K_FTP ? srvname : StrGet(hi, k->fl & K_DISK ? 3 : 4), sizeof t); }
    w = TextWidth(d, t, -1);
    schwarz(d, (BYTE)(wahl && !inliste)); TextOut(d, x, y, t, -1);
    if (wahl && inliste) rahmen(d, x, y, w, 0);
    weiss(d, (short)(x + w), y, br, (short)(y + th));
}
static void bmalen(void)
{
    PAINT ps; HDC d = BeginPaint(wb, &ps); RECT r; WORD i;
    GetClientRect(wb, &r); sperr();
    for (i = koben + (WORD)(ps.neu.t / th); i < kn && i < koben + kzeilen && (short)((i - koben) * th) < ps.neu.b; i++) bzeile(d, i, r.r);
    los(); i = kn - koben; if (i > kzeilen) i = kzeilen;
    weiss(d, 0, (short)(i * th), r.r, r.b);
    EndPaint(wb, &ps);
}
static void brollen(WORD neu)
{
    WORD m = kn > kzeilen ? kn - kzeilen : 0;
    if (neu > m) neu = m;
    if (neu == koben) return;
    koben = neu; InvalidateRect(wb, 0, FALSE); UpdateWindow(wb); bbalken();
}
static void bneu(WORD i)
{
    HDC d; RECT r; if (i < koben || i >= koben + kzeilen || i >= kn) return;
    GetClientRect(wb, &r); d = GetDC(wb); if (d) { sperr(); bzeile(d, i, r.r); los(); ReleaseDC(wb, d); }
}
static void bsetz(WORD i)                         /* Auswahl im Baum, ohne zu lesen */
{
    WORD a = kcur;
    if (i >= kn) return;
    kcur = i; brollen(i < koben ? i : i >= koben + kzeilen ? i - kzeilen + 1 : koben);
    if (a != i) bneu(a);
    bneu(i);
}
static void baum_zeigen(void)                     /* Knoten zu pf suchen, fehlende Ebenen aufklappen */
{
    WORD i, j, alt = kn, k; BYTE neu = 0; LPCSTR p = pf; char s[FN];
    sperr();
    for (i = 0; i < kn; i++) if (!K[i].tiefe && (istftp() ? (K[i].fl & K_FTP) : !(K[i].fl & K_FTP) && K[i].n[0] == pf[0])) break;
    if (i >= kn) { los(); return; }
    p += istftp() ? 1 : 3;
    while (*p) {
        for (j = 0; *p && *p != '\\' && *p != '/'; p++) if (j < FN - 1) s[j++] = *p;
        s[j] = 0; if (*p) p++;
        if (!(K[i].fl & K_AUF)) { kauf(i); neu = 1; }
        if ((k = ksuche(i, s)) == 0xFFFF) { kkind(i, s); neu = 1; K[i].fl = (BYTE)((K[i].fl | K_AUF) & ~K_LEER); if ((k = ksuche(i, s)) == 0xFFFF) break; }
        i = k;
    }
    for (j = k = 0; j < n; j++) if (L[j].attr & FA_DIR) { k++; if ((K[i].fl & K_AUF) && ksuche(i, N + L[j].nm) == 0xFFFF) neu |= 2; }
    if (K[i].fl & K_AUF) { for (j = i + 1; j < kn && K[j].tiefe > K[i].tiefe; j++) if (K[j].tiefe == K[i].tiefe + 1) k--; if (k) neu |= 2; }   /* Unterordner dazu oder weg */
    else { BYTE f = (BYTE)(k ? K[i].fl & ~K_LEER : K[i].fl | K_LEER); if (f != K[i].fl) { K[i].fl = f; neu |= 1; } }
    if ((neu & 2) || (((K[i].fl & K_FTP) || !K[i].tiefe) && k && !(K[i].fl & K_AUF))) { kauf(i); neu |= 1; }
    los();
    if (neu || kn != alt) { kcur = i; bbalken(); InvalidateRect(wb, 0, FALSE); }
    bsetz(i);
}
static void laufwerke(void)
{
    DRIVEINFO di; WORD i; char t[4]; kn = 0; kcur = 0xFFFF;
    t[1] = ':'; t[2] = 0;
    for (i = 1; i <= 26; i++) if (!DriveInfo((WORD)(i | DI_NURTYP), &di) && di.typ != DT_NONE && !(di.flags & DI_PHANTOM)) {
        t[0] = (char)('@' + i); kplatz(kn, t, 0, (BYTE)(di.typ == DT_HARD || di.typ == DT_RAM ? 0 : K_DISK));
    }
    kplatz(kn, "FTP", 0, K_FTP);
}

/* ---------------- Hauptfenster ---------------- */
static void titel_neu(void)
{
    scpy(titel, StrGet(hi, 1), sizeof titel); scat(titel, " - ", sizeof titel); if (istftp()) scat(titel, srvname, sizeof titel); scat(titel, pf, sizeof titel);
    SetWindowText(hw, titel);
    if (kopfh) { RECT r; r.l = 0; r.r = cbr; r.t = 0; r.b = kopfh; InvalidateRect(hw, &r, FALSE); }
}
static void knopf(HDC d, short i, BYTE an)        /* Zurueck, Vorwaerts, Ebene hoeher */
{
    RECT r;
    r.l = (short)(4 + i * 30); r.r = (short)(r.l + 26); r.t = 3; r.b = (short)(kopfh - 4);
    SetPen(d, C_BLACK); Frame(d, &r); Line(d, (short)(r.l + 1), r.b, r.r, r.b); Line(d, r.r, (short)(r.t + 1), r.r, r.b);
    r.l++; r.t++; r.r--; r.b--; SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r);
    if (!an) return;
    symb(d, (short)(r.l + 7), (short)((r.t + r.b - th) / 2 + 1), (WORD)(SY_LINKS + i));
}
static void titelspalte(HDC d, WORD p, WORD id, BYTE art, BYTE rechts)   /* Kopf ueber der Liste */
{
    char t[20]; short x, w;
    if (p == 0xFFFF) return;
    scpy(t, StrGet(hi, id), sizeof t);
    w = TextWidth(d, t, -1); x = (short)((baum_an ? bl + SPB : 0) + TX + p * cw); if (rechts) x -= w;
    if (art == sortart) { symb(d, (short)(rechts ? x - 14 : x + w + 2), (short)(yl + 1), ab ? SY_AB : SY_AUF); schwarz(d, 0); }
    TextOut(d, x, (short)(yl + 1), t, -1);
}
static void malen(void)
{
    PAINT ps; HDC d = BeginPaint(hw, &ps); RECT r; short y, x0 = (short)(baum_an ? bl + SPB : 0), w; char t[120], *p;
    SetPen(d, C_BLACK);
    if (kopfh && ps.neu.t < kopfh) {
        weiss(d, 0, 0, cbr, 3); weiss(d, 0, (short)(kopfh - 3), cbr, (short)(kopfh - 1)); weiss(d, 0, 3, 4, (short)(kopfh - 3)); weiss(d, 91, 3, 98, (short)(kopfh - 3));
        weiss(d, 31, 3, 34, (short)(kopfh - 3)); weiss(d, 61, 3, 64, (short)(kopfh - 3)); weiss(d, (short)(cbr - 4), 3, cbr, (short)(kopfh - 3));
        knopf(d, 0, (BYTE)(vp > 0)); knopf(d, 1, (BYTE)(vp + 1 < vn)); knopf(d, 2, (BYTE)(istftp() ? pf[1] != 0 : pf[3] != 0));
        r.l = 98; r.r = (short)(cbr - 4); r.t = 3; r.b = (short)(kopfh - 3); Frame(d, &r); r.l++; r.t++; r.r--; r.b--;
        t[0] = 0; if (istftp()) scat(t, srvname, sizeof t); scat(t, pf, sizeof t);
        w = (short)((r.r - r.l - 8) / cw); p = t; if ((short)slen(t) > w) p += slen(t) - w;   /* zu lang: das Ende zeigen */
        y = (short)((r.t + r.b - th) / 2); schwarz(d, 0); TextOut(d, (short)(r.l + 4), y, p, -1);
        w = (short)(r.l + 4 + slen(p) * cw); weiss(d, r.l, r.t, (short)(r.l + 4), r.b); weiss(d, w, r.t, r.r, r.b); weiss(d, (short)(r.l + 4), r.t, w, y); weiss(d, (short)(r.l + 4), (short)(y + th), w, r.b);
        Line(d, 0, (short)(kopfh - 1), (short)(cbr - 1), (short)(kopfh - 1));
    }
    if (ps.neu.b > yl && ps.neu.t < yl + th + 3) {
        weiss(d, 0, yl, cbr, (short)(yl + th + 2)); schwarz(d, 0);
        Line(d, 0, (short)(yl + th + 2), (short)(cbr - 1), (short)(yl + th + 2));
        if (baum_an) TextOut(d, 4, (short)(yl + 1), StrGet(hi, 2), -1);
        spalten();
        titelspalte(d, 0, 10, sortart == 1 ? 1 : 0, 0); if (nc >= 24) titelspalte(d, sp_gr, 11, 2, 1);
        titelspalte(d, sp_dat, 12, 3, 0); titelspalte(d, sp_zeit, 13, 9, 0); titelspalte(d, sp_attr, 14, 9, 0);
        if (sp_dat != 0xFFFF) Line(d, (short)(x0 + TX + sp_dat * cw - cw), yl, (short)(x0 + TX + sp_dat * cw - cw), (short)(yl + th + 1));
        if (nc >= 24) Line(d, (short)(x0 + TX + (sp_gr - 11) * cw), yl, (short)(x0 + TX + (sp_gr - 11) * cw), (short)(yl + th + 1));
    }
    if (baum_an) {                                /* Trenner */
        r.l = bl; r.r = (short)(bl + SPB); r.t = yl; r.b = (short)(cho - th - 4);
        SetBkColor(d, C_WHITE); SetBrush(d, C_BLACK, PAT_GRAY50); FillRect(d, &r); SetBrush(d, C_WHITE, PAT_SOLID);
        Line(d, bl, yl, bl, (short)(r.b - 1)); Line(d, (short)(r.r - 1), yl, (short)(r.r - 1), (short)(r.b - 1));
    }
    y = (short)(cho - th - 2);
    if (ps.neu.b > y - 2) {                       /* Statuszeile: deckend, mit Leerzeichen aufgefuellt */
        char z[24]; WORD k, m, q;
        Line(d, 0, (short)(y - 2), (short)(cbr - 1), (short)(y - 2)); weiss(d, 0, (short)(y - 1), cbr, y); weiss(d, 0, y, 4, cho);
        if (st[0]) scpy(t, st, sizeof t);
        else {
            zahl(t, n); scat(t, StrGet(hi, 5), sizeof t);
            if (nmark > 1) { scat(t, "  ", sizeof t); zahl(z, nmark); scat(t, z, sizeof t); scat(t, StrGet(hi, 6), sizeof t); zahl(z, summe); scat(t, z, sizeof t); scat(t, " Bytes", sizeof t); }
        }
        m = (WORD)((cbr - 4) / cw); if (m > sizeof t - 1) m = sizeof t - 1;
        for (k = slen(t); k < m; k++) t[k] = ' ';
        t[m] = 0;
        if (freida && m > 40) { scpy(z, StrGet(hi, 7), sizeof z); p = zahl(z + slen(z), frei >> 10); scpy(p, " KB", 4); q = slen(z); if (t[m - q - 2] == ' ') for (k = 0; k < q; k++) t[m - q - 1 + k] = z[k]; }
        schwarz(d, 0); TextOut(d, 4, y, t, (short)m);
        weiss(d, (short)(4 + m * cw), y, cbr, cho); weiss(d, 4, (short)(y + th), cbr, cho);
    }
    EndPaint(hw, &ps);
}
static void groesse(void)                         /* Fenster oder Trenner geaendert */
{
    RECT r; short u, x;
    GetClientRect(hw, &r); cbr = r.r; cho = r.b;
    if (cbr < 60 || cho < 40) return;
    if (bl > cbr - 120) bl = (short)(cbr - 120);
    if (bl < 60) bl = 60;
    yl = kopfh; u = (short)(cho - th - 4); x = (short)(baum_an ? bl + SPB : 0);
    MoveWindow(wb, 0, (short)(yl + th + 3), bl, (short)(u - yl - th - 3), FALSE); ShowWindow(wb, baum_an ? SW_SHOW : SW_HIDE);
    MoveWindow(wl, x, (short)(yl + th + 3), (short)(cbr - x), (short)(u - yl - th - 3), FALSE);
    spalten(); GetClientRect(wb, &r); kzeilen = (WORD)(r.b / th); if (!kzeilen) kzeilen = 1;
    if (oben + zeilen > n) oben = n > zeilen ? n - zeilen : 0;
    if (cur >= oben + zeilen) oben = cur - zeilen + 1;
    lbalken(); bbalken();
    InvalidateRect(hw, 0, FALSE); InvalidateRect(wb, 0, FALSE); InvalidateRect(wl, 0, FALSE);
}

/* ---------------- Wohin ---------------- */
static void merken(void)                          /* pf in den Verlauf */
{
    WORD i;
    if (vnicht) { vnicht = 0; return; }           /* kam von Zurueck/Vorwaerts */
    if (vn && !vgl(vl[vp], pf)) return;
    if (vn && vp + 1 < vn) vn = (BYTE)(vp + 1);
    if (vn == 8) { for (i = 1; i < 8; i++) scpy(vl[i - 1], vl[i], PFL); vn = 7; }
    scpy(vl[vn], pf, PFL); vp = vn++;
}
static void da(void) { merken(); platz(); liste_da(); titel_neu(); if (baum_an) baum_zeigen(); pr("Ordner ", pf); }
static void ini_datei(char *d, WORD m) { SYSINFO si; KernInfo(&si); scpy(d, si.home, m); if (d[0] && d[slen(d) - 1] != '\\') scat(d, "\\", m); scat(d, "RD2.INI", m); }
static void ftp_hin(LPCSTR p)                     /* Server: verbinden, sonst Ordner wechseln; die Antwort kommt als FM_* */
{
    char ini[80]; WORD r; static char z[PFL];
    scpy(z, p, sizeof z); ftpwart = 1;
    if (ftpda) {
        if ((r = fordner(z[0] ? (LPCSTR)z : (LPCSTR)"/")) == 1) { ftpwart = 0; vnicht = 0; sname[0] = 0; statz(9, ""); }
        if (r != 2) return;
        ftpda = 0;
    }
    if (!fm) {
        if (!(fm = ModLoad("DATFTP.MOD"))) { ftpwart = 0; vnicht = 0; statz(15, "DATFTP.MOD"); return; }
        fstart = (F_START)ModProc(fm, 1); fmsg = (F_MSG)ModProc(fm, 2); fordner = (F_ORDNER)ModProc(fm, 3); fende = (F_ENDE)ModProc(fm, 4);
        if (!fstart || !fmsg || !fordner || !fende) { ModFree(fm); fm = 0; ftpwart = 0; vnicht = 0; statz(15, "DATFTP.MOD"); return; }
    }
    ini_datei(ini, sizeof ini); fstart(hw, ini, z, test);
}
static void hin(LPCSTR p)                         /* Ordner anzeigen */
{
    char t[PFL]; WORD r;
    scpy(t, p, sizeof t);
    if (t[0] == '/') { ftp_hin(t); return; }
    ftpwart = 0;                                  /* eine spaete Antwort des Servers gehoert nicht mehr in die Liste */
    if (t[0] >= 'a' && t[0] <= 'z') t[0] -= 32;
    r = slen(t); if (r && t[r - 1] != '\\') scat(t, "\\", sizeof t);
    if ((r = lesen(t)) != 0) { vnicht = 0; sname[0] = 0; statz(16, t); prz("Lesefehler ", r); return; }
    scpy(pf, t, sizeof pf); da();
}
static void hoch(void)
{
    char t[PFL]; WORD l = slen(pf), a;
    if (istftp() ? !pf[1] : !pf[3]) return;
    scpy(t, pf, sizeof t);
    if (!istftp()) t[--l] = 0;
    for (a = l; a && t[a - 1] != '\\' && t[a - 1] != '/'; a--) ;
    scpy(sname, t + a, sizeof sname); t[a > 1 && istftp() ? a - 1 : a] = 0;
    hin(t);
}
static void verlauf(short r) { if (r < 0 ? !vp : vp + 1 >= vn) return; vp = (BYTE)(vp + r); vnicht = 1; hin(vl[vp]); }
static void neu_lesen(void) { sperr(); if (cur < n) scpy(sname, N + L[cur].nm, sizeof sname); los(); vnicht = 1; hin(pf); }

/* Dateien startet die Shell: sie kennt Zuordnung, Startart, Bedarf und DOS-Programme. Ohne Shell nur RD2-Programme. */
static void starten(LPCSTR p)
{
    TASKINFO ti; HTASK k; HMEM h; char FAR *q; WORD i; static char t[PFL];
    scpy(t, p, sizeof t); pr("oeffnen ", t);
    for (k = TaskFirst(&ti); k; k = TaskNext(k, &ti)) if (!vgl(ti.name, "Shell")) {
        if (!(h = MemAlloc(PFL, MEM_MOVABLE | MEM_SHARE))) return;
        if ((q = (char FAR *)MemLock(h)) != 0) { for (i = 0; t[i]; i++) q[i] = t[i]; q[i] = 0; MemUnlock(h); }
        if (!PostTask(k, MsgRegister("RD2_START"), h, 0)) MemFree(h);
        return;
    }
    if (vgl(endung(t), "EXE") || !TaskExec(t, "", SW_SHOW)) statz(17, t);
}
static void oeffnen(void)
{
    char s[FN], t[PFL]; BYTE o;
    if (cur >= n) return;
    sperr(); scpy(s, N + L[cur].nm, sizeof s); o = (BYTE)(L[cur].attr & FA_DIR); los();
    if (slen(pf) + slen(s) + 2 > (istftp() ? PFL : 80)) { statz(16, s); return; }
    scpy(t, pf, sizeof t); if (istftp() && t[1]) scat(t, "/", sizeof t); scat(t, s, sizeof t);
    if (o) hin(t); else if (istftp()) statz(18, ""); else starten(t);
}
static void baum_hin(void)                        /* gewaehlten Knoten oeffnen */
{
    char t[PFL]; if (kcur >= kn) return;
    sperr(); kpfad(kcur, t); if (!ftpda && (K[kcur].fl & K_FTP) && !K[kcur].tiefe) t[0] = 0; los();
    if (!t[0]) ftp_hin(""); else if (vgl(t, pf)) hin(t);
}
static void klappen(WORD i, BYTE auf)
{
    char t[PFL]; BYTE fl; WORD alt = kcur;
    if (i >= kn) return;
    sperr(); fl = K[i].fl; kpfad(i, t); los();
    if (auf == ((fl & K_AUF) != 0) || (auf && (fl & K_LEER))) return;
    if (auf && (fl & K_FTP) && vgl(t, pf)) { bsetz(i); baum_hin(); return; }   /* Server: Unterordner kommen mit der Liste */
    if (auf) kauf(i); else kzu(i);
    bbalken(); InvalidateRect(wb, 0, FALSE);
    if (!auf && kcur == i && alt != i) baum_hin();   /* der gezeigte Ordner lag darunter */
}
static void verbinden(void) { if (ftpda) return; ftp_hin(""); }
static void trennen(void) { if (fm && fende) fende(); }

/* ---------------- Nachrichten des FTP-Moduls ---------------- */
static void ftp_meldung(WORD art, DWORD p2)
{
    FSTAND FAR *s = (FSTAND FAR *)p2; FDATEI FAR *f = (FDATEI FAR *)p2; WORD i;
    switch (art) {
    case FM_STAND: statz(s->nr, s->text); break;
    case FM_ANFANG: ftpda = 1; if (!ftpwart) break; leeren(); scpy(pf, (LPCSTR)p2, sizeof pf); lbalken(); InvalidateRect(wl, 0, FALSE); statz(T_LISTE, pf); break;
    case FM_DATEI: if (ftpwart) rein(f->name, f->attr, f->dat, f->zeit, f->gr); break;
    case FM_LISTE: if (!ftpwart) break; ftpwart = 0; da(); break;
    case FM_FEHLER: ftpda = 1; ftpwart = 0; vnicht = 0; sname[0] = 0; statz(s->nr, s->text); break;
    case FM_WEG:
        ftpda = 0; ftpwart = 0; vnicht = 0; PostMessage(hw, M_MODWEG, 0, 0);
        sperr(); for (i = 0; i < kn && !((K[i].fl & K_FTP) && !K[i].tiefe); i++) ; los();
        if (i < kn) { kzu(i); sperr(); K[i].fl &= ~K_LEER; los(); bbalken(); InvalidateRect(wb, 0, FALSE); }
        if (istftp()) { scpy(fziel, "", 2); for (i = vn; i; i--) if (vl[i - 1][0] != '/') { scpy(fziel, vl[i - 1], sizeof fziel); break; }
            if (!fziel[0]) { SYSINFO si; KernInfo(&si); fziel[0] = (char)('@' + (si.bootlw ? si.bootlw : 3)); fziel[1] = ':'; fziel[2] = '\\'; fziel[3] = 0; }
            hin(fziel); }                         /* zurueck auf das letzte Laufwerk */
        statz(s->nr ? s->nr : 19, s->text);
        break;
    }
}

/* ---------------- Befehle ---------------- */
static void haken(void)
{
    WORD i; for (i = 0; i < 4; i++) MenuCheck(mn, (WORD)(CM_SORT + i), i == sortart);
    MenuCheck(mn, CM_AB, ab); MenuCheck(mn, CM_VERST, verst); MenuCheck(mn, CM_BAUM, baum_an);
    MenuEnable(mn, CM_OEFFNEN, n != 0); MenuEnable(mn, CM_ZURUECK, vp > 0); MenuEnable(mn, CM_VOR, vp + 1 < vn);
    MenuEnable(mn, CM_HOCH, istftp() ? pf[1] != 0 : pf[3] != 0); MenuEnable(mn, CM_VERB, !ftpda); MenuEnable(mn, CM_TRENN, fm != 0);
}
static void ordnen(BYTE art)                      /* noch einmal dieselbe Spalte: andersherum */
{
    RECT r;
    if (art == 9) ab = !ab; else if (art == sortart) ab = !ab; else { sortart = art; ab = (BYTE)(art == 3); }
    CursorBusy(TRUE); sortieren(); CursorBusy(FALSE);
    if (cur < oben || cur >= oben + zeilen) { oben = cur > zeilen / 2 ? cur - zeilen / 2 : 0; if (oben + zeilen > n) oben = n > zeilen ? n - zeilen : 0; lbalken(); }
    r.l = 0; r.r = cbr; r.t = yl; r.b = (short)(yl + th + 2); InvalidateRect(hw, &r, FALSE); InvalidateRect(wl, 0, FALSE);
    prz("Sortierung ", (WORD)(sortart + (ab ? 10 : 0)));
}
static void fokus(BYTE l) { if (!baum_an) l = 1; inliste = l; SetFocus(l ? wl : wb); lneu(cur); bneu(kcur); }
static void befehl(WORD id)
{
    switch (id) {
    case CM_OEFFNEN: if (inliste) oeffnen(); else baum_hin(); break;
    case CM_NEU: neu_lesen(); break;
    case CM_PFAD: { char t[PFL]; scpy(t, pf, sizeof t); if (InputBox(hw, StrGet(hi, 20), StrGet(hi, 1), t, 80) && t[0]) { if (t[0] != '/' && t[1] != ':') statz(16, t); else hin(t); } break; }
    case CM_ENDE: DestroyWindow(hw); break;
    case CM_ALLE: alle(0); break;
    case CM_UMKEHR: alle(1); break;
    case CM_SORT: case CM_SORT + 1: case CM_SORT + 2: case CM_SORT + 3: if ((BYTE)(id - CM_SORT) != sortart) ordnen((BYTE)(id - CM_SORT)); break;
    case CM_AB: ordnen(9); break;
    case CM_VERST: verst = !verst; neu_lesen(); break;
    case CM_BAUM: baum_an = !baum_an; groesse(); if (baum_an) baum_zeigen(); else fokus(1); break;
    case CM_ZURUECK: verlauf(-1); break;
    case CM_VOR: verlauf(1); break;
    case CM_HOCH: hoch(); break;
    case CM_VERB: verbinden(); break;
    case CM_TRENN: trennen(); break;
    }
}
static void kontext(HWND w, short x, short y) { POINT p; p.x = x; p.y = y; ClientToScreen(w, &p); befehl(MenuPopup(w, mn, 0, p.x, p.y)); }
static BYTE gemeinsam(WORD k, WORD ks)            /* Tasten in beiden Haelften; 1 = verbraucht */
{
    if (k == K_TAB) { fokus((BYTE)!inliste); return 1; }
    if (k == K_BACK) { hoch(); return 1; }
    if (k == K_F5 || (k == 18 && (ks & KS_CTRL))) { neu_lesen(); return 1; }
    if (k == 0x19B || (k == K_LEFT && (ks & KS_ALT))) { verlauf(-1); return 1; }
    if (k == 0x19D || (k == K_RIGHT && (ks & KS_ALT))) { verlauf(1); return 1; }
    if (k == 12 && (ks & KS_CTRL)) { befehl(CM_PFAD); return 1; }   /* Strg+L */
    if (k == 0x12D && (ks & KS_ALT)) { DestroyWindow(hw); return 1; }   /* Alt+X */
    return 0;
}
static DWORD RDCALLBACK lproc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    WORD i, ks = HIWORD(p2); short y = (short)HIWORD(p2);
    switch (msg) {
    case M_PAINT: if (wl) { lmalen(); return 0; } break;
    case M_SETFOCUS: case M_KILLFOCUS: if (msg == M_SETFOCUS) inliste = 1; lneu(cur); return 0;
    case M_WHEEL: i = oben; if ((short)p1 < 0) { p1 = (WORD)(-(short)p1 * 3); i = i > p1 ? i - p1 : 0; } else i += p1 * 3; lrollen(i); return 0;
    case M_SCROLL:
        switch (p1) {
        case SB_LINEUP: if (oben) lrollen(oben - 1); break;
        case SB_LINEDOWN: lrollen(oben + 1); break;
        case SB_PAGEUP: lrollen(oben > zeilen ? oben - zeilen : 0); break;
        case SB_PAGEDOWN: lrollen(oben + zeilen); break;
        case SB_THUMB: lrollen(LOWORD(p2)); break;
        case SB_TOP: lrollen(0); break;
        case SB_BOTTOM: lrollen(n); break;
        }
        return 0;
    case M_BUTTONDOWN:
        if (!inliste || GetFocus() != w) fokus(1);
        i = oben + (WORD)(y / th); if (y / th >= (short)zeilen) i = n;
        if ((p1 & 0xFF) == 2) { if (i < n && !L_mark(i)) setz(i, 0); kontext(w, (short)LOWORD(p2), y); return 0; }
        if (i < n) setz(i, (BYTE)((p1 >> 8) & KS_SHIFT ? 1 : (p1 >> 8) & KS_CTRL ? 2 : 0));
        return 0;
    case M_DBLCLK: i = oben + (WORD)(y / th); if ((p1 & 0xFF) == 1 && i < n && y / th < (short)zeilen) { setz(i, 0); oeffnen(); } return 0;
    case M_CHAR: return 0;
    case M_KEY:
        if (gemeinsam(p1, ks)) return 0;
        { BYTE wie = (BYTE)(ks & KS_SHIFT ? 1 : ks & KS_CTRL ? 3 : 0);
        switch (p1) {
        case K_UP: setz(cur ? cur - 1 : 0, wie); return 0;
        case K_DOWN: setz(cur + 1, wie); return 0;
        case K_PGUP: setz(cur > zeilen - 1 ? cur - (zeilen - 1) : 0, wie); return 0;
        case K_PGDN: setz(cur + zeilen - 1, wie); return 0;
        case K_HOME: setz(0, wie); return 0;
        case K_END: setz(n - 1, wie); return 0;
        case K_ENTER: oeffnen(); return 0;
        case ' ': case K_INS: if (ks & KS_ALT) break; i = cur; setz(i, 2); if (p1 == K_INS) setz(i + 1, 3); return 0;
        case 1: if (ks & KS_CTRL) { alle(0); return 0; } break;
        case 0x15D: kontext(w, TX, (short)((cur - oben + 1) * th)); return 0;
        case K_F10: if (ks & KS_SHIFT) { kontext(w, TX, (short)((cur - oben + 1) * th)); return 0; } break;
        }
        if (p1 > ' ' && p1 < 0x100 && !(ks & (KS_ALT | KS_CTRL)) && n) {   /* Buchstabe: naechster Name damit */
            WORD j; sperr();
            for (j = 1, i = cur; j <= n; j++) { i = i + 1 < n ? i + 1 : 0; if (gr(N[L[i].nm]) == gr((char)p1)) break; }
            los(); if (j <= n) setz(i, 0);
            return 0;
        } }
        break;
    }
    return DefWindowProc(w, msg, p1, p2);
}
static DWORD RDCALLBACK bproc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    WORD i, ks = HIWORD(p2); short x = (short)LOWORD(p2), y = (short)HIWORD(p2), x0; BYTE fl;
    switch (msg) {
    case M_PAINT: if (wb) { bmalen(); return 0; } break;
    case M_SETFOCUS: inliste = 0; bneu(kcur); return 0;
    case M_WHEEL: i = koben; if ((short)p1 < 0) { p1 = (WORD)(-(short)p1 * 3); i = i > p1 ? i - p1 : 0; } else i += p1 * 3; brollen(i); return 0;
    case M_SCROLL:
        switch (p1) {
        case SB_LINEUP: if (koben) brollen(koben - 1); break;
        case SB_LINEDOWN: brollen(koben + 1); break;
        case SB_PAGEUP: brollen(koben > kzeilen ? koben - kzeilen : 0); break;
        case SB_PAGEDOWN: brollen(koben + kzeilen); break;
        case SB_THUMB: brollen(LOWORD(p2)); break;
        }
        return 0;
    case M_BUTTONDOWN: case M_DBLCLK:
        if (inliste || GetFocus() != w) fokus(0);
        i = koben + (WORD)(y / th); if (i >= kn || y / th >= (short)kzeilen || (p1 & 0xFF) != 1) return 0;
        sperr(); x0 = (short)(2 + K[i].tiefe * EINR); fl = K[i].fl; los();
        if (x >= x0 && x < x0 + EINR && !(fl & K_LEER)) { klappen(i, (BYTE)!(fl & K_AUF)); return 0; }
        if (msg == M_DBLCLK) { klappen(i, (BYTE)!(fl & K_AUF)); return 0; }
        bsetz(i); baum_hin(); return 0;
    case M_TIMER: TimerKill(w, 1); baum_hin(); return 0;
    case M_CHAR: return 0;
    case M_KEY:
        if (gemeinsam(p1, ks)) return 0;
        i = kcur; if (i >= kn) i = 0;
        sperr(); fl = K ? K[i].fl : 0; los();
        switch (p1) {
        case K_UP: if (i) i--; break;
        case K_DOWN: i++; break;
        case K_PGUP: i = i > kzeilen ? i - kzeilen : 0; break;
        case K_PGDN: i += kzeilen; break;
        case K_HOME: i = 0; break;
        case K_END: i = kn - 1; break;
        case K_RIGHT: case '+': if (fl & K_AUF) i++; else { klappen(i, 1); return 0; } break;
        case K_LEFT: case '-': if (fl & K_AUF) { klappen(i, 0); return 0; } sperr(); { BYTE t = K[i].tiefe; if (t) while (i && K[i].tiefe >= t) i--; } los(); break;
        case K_ENTER: TimerKill(w, 1); baum_hin(); return 0;
        default: return DefWindowProc(w, msg, p1, p2);
        }
        if (i >= kn) i = kn - 1;
        bsetz(i);                                 /* gelesen wird erst nach kurzer Ruhe, Diskette und Server nur mit Eingabe */
        sperr(); fl = (BYTE)((K[i].fl & (K_FTP | K_DISK)) != 0); los();
        TimerKill(w, 1); if (!fl) TimerSet(w, 1, 500);
        return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
static void strich(void) { HDC d = GetDC(hw); RECT r; if (!d) return; r.l = zx; r.r = (short)(zx + 2); r.t = yl; r.b = (short)(cho - th - 4); InvertRect(d, &r); ReleaseDC(hw, d); }
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    short x = (short)LOWORD(p2), y = (short)HIWORD(p2);
    switch (msg) {
    case M_PAINT: if (!wl) break; malen(); return 0;
    case M_SIZE: if (wl && p1 != SIZE_MIN) groesse(); return 0;
    case M_SETFOCUS: if (wl) SetFocus(inliste ? wl : wb); return 0;
    case M_ACTIVATE: if (p1 && wl) SetFocus(inliste ? wl : wb); break;
    case M_BUTTONDOWN:
        if ((p1 & 0xFF) != 1) return 0;
        if (kopfh && y < kopfh) { if (x >= 4 && x < 94) { x = (short)((x - 4) / 30); if (x == 0) verlauf(-1); else if (x == 1) verlauf(1); else hoch(); } else if (x >= 98) befehl(CM_PFAD); return 0; }
        if (baum_an && x >= bl && x < bl + SPB && y < cho - th - 4) { zieht = 1; zx = x; strich(); CaptureMouse(w); return 0; }
        if (y >= yl && y < yl + th + 2 && x > (baum_an ? bl + SPB : 0)) {   /* Spaltenkopf: danach ordnen */
            WORD c = (WORD)((x - (baum_an ? bl + SPB : 0) - (x > TX ? TX : 0)) / cw);
            ordnen((BYTE)(sp_dat != 0xFFFF && c >= sp_dat ? 3 : nc >= 24 && c >= sp_gr - 11 ? 2 : 0));
        }
        return 0;
    case M_MOUSEMOVE: if (zieht && x != zx && x >= 60 && x < cbr - 120) { strich(); zx = x; strich(); } return 0;
    case M_BUTTONUP: if (zieht) { zieht = 0; strich(); ReleaseMouse(); bl = zx; groesse(); } return 0;
    case M_MENUOPEN: haken(); return 0;
    case M_COMMAND: befehl(p1); return 0;
    case M_TIMER: case M_NETSTATE: case M_NETRESOLVED: case M_NETCONNECT: case M_NETDATA: case M_NETCLOSED: if (fm && fmsg) fmsg(w, msg, p1, p2); return 0;
    case M_FTP: ftp_meldung(p1, p2); return 0;
    case M_MODWEG: if (fm && !ftpda && !ftpwart) { ModFree(fm); fm = 0; } return 0;
    case M_CLOSE: DestroyWindow(w); return 0;
    case M_DESTROY: wl = wb = 0; if (fm) { scpy(pf, "C:\\", 4); fende(); } pr("Ende", ""); PostQuit(0); return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
static BOOL klasse(LPCSTR s, WNDPROC p) { WNDCLASS c; c.name = s; c.proc = p; c.stil = CS_DBLCLKS; c.daten = 0; c.inst = hi; c.symbol = 1; c.hinter = RD_NOBG; return RegisterClass(&c); }

short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    MSG m; HDC d; short W, H; char start[PFL], ini[80]; BYTE autov = 0;
    (void)show; hi = inst; start[0] = 0;
    if (cmd && cmd[0] == 'V' && (BYTE)cmd[1] <= ' ') { autov = 1; cmd++; while (*cmd == ' ') cmd++; }
    if (cmd && cmd[0] == 'T' && (BYTE)cmd[1] <= ' ') { test = 1; cmd++; while (*cmd == ' ') cmd++; }
    if (cmd && cmd[0] == 'M' && (BYTE)cmd[1] <= ' ') { test = mess = 1; cmd++; while (*cmd == ' ') cmd++; }
    if (cmd && *cmd) scpy(start, cmd, sizeof start); else DirGet(0, start);
    if (start[1] != ':') { SYSINFO si; KernInfo(&si); start[0] = (char)('@' + (si.bootlw ? si.bootlw : 3)); start[1] = ':'; start[2] = '\\'; start[3] = 0; }
    ini_datei(ini, sizeof ini); ProfileGetStr(ini, "FTP", "Server", "", srvname, sizeof srvname);
    klasse("RdDatei", proc); klasse("RdDatBaum", bproc); klasse("RdDatList", lproc);
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); th = GetCaps(d, CAPS_TEXTH); cw = TextWidth(d, "M", 1); ReleaseDC(0, d);
    klein = (BYTE)(H < 300); kopfh = (short)(klein ? 0 : th + 14); if (W < 500) baum_an = 0;   /* CGA: keine Knopfzeile, der Pfad steht im Titel */
    bl = (short)(W / 100 * 27 + 10); symbole();
    hw = CreateWindow("RdDatei", StrGet(hi, 1), WS_NORMAL, (short)(W / 64), (short)(klein ? th + 4 : H / 12), (short)(W - W / 32), (short)(klein ? H - th - 8 : H - H / 12 - H / 30), 0, 1, hi);
    if (!hw) return 1;
    wb = CreateWindow("RdDatBaum", "", WS_CHILD | WS_VSCROLL, 0, 0, 100, 60, hw, 2, hi);
    wl = CreateWindow("RdDatList", "", WS_CHILD | WS_VSCROLL | WS_VISIBLE, 100, 0, 100, 60, hw, 3, hi);
    if (!wb || !wl) return 1;
    mn = MenuLoad(hi, 1); MenuSet(hw, mn);
    laufwerke(); groesse(); ShowWindow(hw, SW_SHOW); SetFocus(wl);
    hin(start); if (!pf[0]) { start[3] = 0; hin(start); }
    if (!pf[0]) { SYSINFO si; KernInfo(&si); start[0] = si.home[0]; start[1] = ':'; start[2] = '\\'; start[3] = 0; hin(start); }   /* Startordner weg: Laufwerk von RD2 */
    if (!pf[0]) { scpy(pf, start, sizeof pf); da(); }
    if (mess) {                                   /* Befehlszeile M, test/rddatei_tempo.sh: Cursor um eine Zeile, Liste um eine Zeile */
        DWORD t = TickCount(); WORD i; for (i = 1; i <= 10; i++) setz(i, 0); UpdateWindow(hw); prz("ms 10x Cursor ", (WORD)(TickCount() - t));
        t = TickCount(); for (i = 1; i <= 10; i++) lrollen(i); prz("ms 10x Blaettern ", (WORD)(TickCount() - t)); DestroyWindow(hw);
    }
    pr("bereit", "");
    if (autov) verbinden();
    while (GetMessage(&m)) DispatchMessage(&m);
    if (fm) ModFree(fm);
    MenuFree(mn); if (sdc) DCFree(sdc); if (sbm) BmpFree(sbm);
    if (hl) MemFree(hl); if (hn) MemFree(hn); if (hk) MemFree(hk);
    if (hs) MemFree(hs);
    return 0;
}
