/* RDDATEI.C - Dateimanager: links Ordnerbaum, rechts Dateiliste, fuer Laufwerke und FTP-Server (RD > Dateimanager).
 * Stufe 1 (16.12.2026): Baum, Liste, Sortieren, Auswahl, Oeffnen, Zurueck/Vorwaerts, FTP verbinden und ansehen.
 * Stufe 2 (17.12.2026): Dateiaktionen. Auf Laufwerken macht alles FileJob (RD2), mit dem Server DATFTP.MOD (FtpAuftrag).
 * Aussehen und Bedienung nach Karstens DOS-Explorer, neu geschrieben.
 *
 * Pfad pf: Laufwerk "C:\ORDNER\" (immer mit \ am Ende), Server "/pub" (ohne / am Ende). Das erste Zeichen '/' heisst FTP.
 * Liste: Saetze ENT im Block hl, Namen hintereinander im Block hn, beide wachsen mit (bis LMAX Eintraege, danach Hinweis).
 * Fenster: Knopfleiste, Baum und Liste sind Steuerelemente von RD2 (LEISTE, BAUM, TABELLE, docs/LISTEN.md). Die Liste
 * fragt ihre Zeilen mit M_ZEILE ab, die Knoten des Baums stehen im Steuerelement (oberste Ebene = Laufwerk bzw. Server).
 * Befehlszeile "[V] [T] [Ordner]": V verbindet sofort, T Testmodus (DbgPrint "DATEI: ..."), test/rddatei.sh. */
#include "RD2.H"
#include "DATEI.H"

#define CM_OEFFNEN 101
#define CM_NEU     102
#define CM_PFAD    103
#define CM_EDIT    104
#define CM_ZEIG    105                            /* RDBILD, RDZIP ..., sonst RDEDIT nur zum Lesen */
#define CM_SUCH    106
#define CM_ENDE    109
#define CM_ORDNER  110
#define CM_NAME    111
#define CM_LOESCH  112
#define CM_WEG     113                            /* Umschalt+Entf: ohne Muell */
#define CM_EIGEN   114
#define CM_ZIP     115                            /* Auswahl packen, Datei.ZIP unter dem Cursor entpacken (FileJob, RDPACK.MOD) */
#define CM_UNZIP   116
#define CM_TEXT    117                            /* neue, leere Textdatei */
#define CM_ALLE    201
#define CM_UMKEHR  202
#define CM_AUS     203
#define CM_KOPIE   204
#define CM_EIN     205
#define CM_NACHK   206
#define CM_NACHV   207
#define CM_ABBR    403
#define CM_SORT    301                            /* 301..304 Name, Typ, Groesse, Datum */
#define CM_AB      305
#define CM_VERST   306
#define CM_BAUM    307
#define CM_ZURUECK 308
#define CM_VOR     309
#define CM_HOCH    310
#define CM_DISKSYM 311
#define CM_KNEU    312                            /* Registerkarten */
#define CM_KZU     313
#define CM_KWEITER 314
#define CM_KORDNER 315                            /* Ordner unter dem Cursor in neuer Karte */
#define CM_VERB    401
#define CM_TRENN   402
#define ID_BAUM    2                              /* Steuerelemente; die Leiste meldet CM_PFAD bei Klick ins Textfeld */
#define ID_LISTE   3
#define ID_REG     4
#define M_MODWEG   (M_USER + 2)                   /* an uns selbst: DATFTP.MOD freigeben (nie aus dem Modul heraus) */

#define PFL  128
#define LMAX 4000
#define NBYT 60000U
#define SPB  6                                    /* Trenner */
#define U_BAUM 3                                  /* Zeitgeber: Ordner im Baum erst nach kurzer Ruhe lesen */
typedef struct { WORD nm, dat, zeit; BYTE attr, mk; DWORD gr; } ENT;
#define K_FTP  0x10                               /* eigene Bits im Baumknoten (BF_NUTZER) */
#define K_DISK 0x20
static HINST hi; static HWND hw, wb, wl, wk; static HMENU mn, mk, mb;   /* mk Rechtsklick Liste, mb Baum */
static WORD dbl = 500;                            /* RD2.INI [Maus] Doppelklick: so lange wartet ein Klick im Baum, ob er nur klappt */
static short cw, th, cbr, cho;                    /* Zeichen, Fenster innen; wk Knopfleiste, wb Baum, wl Liste */
static short yl, bl, kopfh;                       /* Oberkante Kopfzeile, Breite des Baums, Hoehe der Knopfzeile (0 = keine) */
static BYTE test, mess, klein, baum_an = 1, zieht, inliste = 1; static short zx;
static char pf[PFL], titel[PFL + 20], st[100], buf[200];

static HMEM hl, hn; static ENT FAR *L; static char FAR *N; static BYTE gesp;
static WORD n, lcap, nu, ncap; static BYTE voll, luecke;   /* luecke: Lesefehler mitten im Ordner */
static BYTE sortart, ab, verst; static DWORD frei, summe; static WORD nmark; static BYTE freida;
static char sname[FN];                            /* Cursor nach dem Lesen auf diesen Namen */

static char vl[8][PFL]; static BYTE vn, vp;       /* Verlauf: vn Eintraege, vp der jetzige */
/* Registerkarten: hoechstens KMAX, die Leiste (REGISTER) erscheint erst ab der zweiten. Eine Karte merkt sich nur Pfad, Cursor,
 * Sortierung und Verlauf; beim Wechsel wird der Ordner neu gelesen. Im Speicher liegt immer nur eine Liste. */
#define KMAX 4
typedef struct { char pf[PFL], s[FN]; BYTE art, ab, vn, vp; char vl[8][PFL]; } KARTE;
static HMEM hk; static BYTE kn = 1, ka; static HWND wr; static short regh, regb;   /* kn Karten, ka die gezeigte; Hoehe und Breite der Leiste */
static HMOD fm; static F_START fstart; static F_MSG fmsg; static F_ORDNER fordner; static F_ENDE fende; static F_AUFTRAG fauf; static F_ANTWORT fantw; static F_ABBRUCH fabbr;
static WORD mdat; static BYTE farbeit; static char lwort;            /* RD2_DATEIEN; farbeit: Auftrag an den Server laeuft */
static BYTE ftpda, ftpwart, vnicht; static char fziel[PFL], srvname[40];   /* ftpwart: Antwort gehoert in die Liste */

/* ---------------- Hilfen ---------------- */
static WORD slen(LPCSTR s) { WORD i = 0; while (s[i]) i++; return i; }
static void scpy(char *d, LPCSTR s, WORD m) { while (--m && *s) *d++ = *s++; *d = 0; }
static void scat(char *d, LPCSTR s, WORD m) { WORD l = slen(d); if (l < m) scpy(d + l, s, (WORD)(m - l)); }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static short vgl(LPCSTR a, LPCSTR b) { while (*a && gr(*a) == gr(*b)) { a++; b++; } return (short)((BYTE)gr(*a) - (BYTE)gr(*b)); }
static char FAR *zahl(char FAR *d, DWORD v)               /* mit Tausenderpunkten, liefert das Ende */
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
static DWORD li(WORD m, WORD p1, DWORD p2) { return SendMessage(wl, m, p1, p2); }   /* Nachricht an die Liste bzw. den Baum */
static DWORD ba(WORD m, WORD p1, DWORD p2) { return SendMessage(wb, m, p1, p2); }
static WORD cursor(void) { return (WORD)li(TA_GETCUR, 0, 0); }   /* 0xFFFF = Liste leer */
static void sperr(void) { if (!gesp++) { L = hl ? (ENT FAR *)MemLock(hl) : 0; N = hn ? (char FAR *)MemLock(hn) : 0; } }
static void los(void) { if (!--gesp) { if (hl) MemUnlock(hl); if (hn) MemUnlock(hn); } }
static BYTE wachse(HMEM *h, DWORD g)              /* Block vergroessern, waehrend nichts gesperrt ist; 1 = ok */
{
    HMEM x = *h ? MemRealloc(*h, g, MEM_MOVABLE) : MemAlloc(g, MEM_MOVABLE);
    if (!x) return 0;
    *h = x; return 1;
}
static void status(LPCSTR t) { RECT r; scpy(st, t, sizeof st); r.l = 0; r.r = cbr; r.t = (short)(cho - th - 3); r.b = cho; InvalidateRect(hw, &r, FALSE); }
static void statz(WORD id, LPCSTR b) { scpy(buf, StrGet(hi, id), sizeof buf); scat(buf, b, sizeof buf); pr("Status ", buf); status(buf); }

/* ---------------- Liste ---------------- */
static void weiss(HDC d, short l, short t, short r, short b) { RECT q; if (l >= r || t >= b) return; q.l = l; q.t = t; q.r = r; q.b = b; SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &q); }
static void schwarz(HDC d, BYTE inv) { SetBkMode(d, BK_OPAQUE); SetTextColor(d, inv ? C_WHITE : C_BLACK); SetBkColor(d, inv ? C_BLACK : C_WHITE); }

static BYTE bit[LMAX / 8 + 1];                    /* Auswahl, ein Bit je Eintrag: nur beim Ordnen und Zusammenzaehlen */
static void zwei(char FAR *d, WORD v) { d[0] = (char)('0' + v / 10 % 10); d[1] = (char)('0' + v % 10); }
/* Symbole der RD2-Programme: 64 Plaetze in der Tabelle (TA_SYMBOL). Eine Zeile bekommt erst das allgemeine, symnach() laedt
 * das eigene nach, sobald keine Nachricht wartet. Gemerkt nach Pfad, Groesse und Datum, auch Dateien ohne Symbol. */
static struct { DWORD kenn; WORD zuletzt; BYTE da; } es[SYM_PLATZ]; static WORD euhr; static BYTE offen, disk, disksym;
static DWORD kennung(LPCSTR s, const ENT FAR *e)
{
    DWORD k = e->gr ^ ((DWORD)e->dat << 16 | e->zeit); LPCSTR p;
    for (p = pf; *p; p++) k = (k << 5 | k >> 27) ^ (BYTE)gr(*p);
    for (; *s; s++) k = (k << 5 | k >> 27) ^ (BYTE)gr(*s);
    return k ? k : 1;
}
static WORD eigen(LPCSTR s, const ENT FAR *e)     /* Symbol fuer eine .EXE: eigenes, sonst SYM_PROG und vormerken */
{
    DWORD k; WORD i;
    if (istftp() || (disk && !disksym)) return SYM_PROG;
    k = kennung(s, e);
    for (i = 0; i < SYM_PLATZ; i++) if (es[i].kenn == k) { es[i].zuletzt = euhr; return es[i].da ? SYM_EIGEN + i : SYM_PROG; }
    offen = 1; return SYM_PROG;
}
static void symnach(void)                         /* das naechste fehlende Symbol der sichtbaren Zeilen laden */
{
    WORD z = (WORD)li(TA_GETTOP, 0, 0), e = z + (WORD)li(TA_ZEILEN, 0, 0), i, j; DWORD k; char t[PFL + FN];
    offen = 0; if (istftp() || (disk && !disksym)) return;
    for (; z < e && z < n; z++) {
        sperr(); t[0] = 0; i = SYM_PLATZ;
        if (!(L[z].attr & FA_DIR) && !vgl(endung(N + L[z].nm), "EXE")) {
            k = kennung(N + L[z].nm, &L[z]); for (i = 0; i < SYM_PLATZ && es[i].kenn != k; i++) ;
            if (i == SYM_PLATZ) { scpy(t, pf, sizeof t); scat(t, N + L[z].nm, sizeof t); }
        }
        los(); if (!t[0]) continue;
        for (i = 0, j = 1; j < SYM_PLATZ; j++) if ((WORD)(euhr - es[j].zuletzt) > (WORD)(euhr - es[i].zuletzt) || (es[i].kenn && !es[j].kenn)) i = j;   /* freier oder am laengsten unbenutzter Platz */
        es[i].kenn = k; es[i].zuletzt = ++euhr; es[i].da = (BYTE)li(TA_SYMBOL, i, (DWORD)(LPCSTR)t);
        if (es[i].da) { pr("Symbol ", t); li(TA_NEU, z, 0); }
        offen = 1; return;                        /* eins je Aufruf */
    }
}
static void lzeile(TABZEILE FAR *z)               /* M_ZEILE: Name, Groesse, Datum, Zeit, Attribute */
{
    ENT FAR *e; LPCSTR s; char FAR *q = z->text; WORD l;
    if (z->zeile >= n) return;
    sperr(); e = &L[z->zeile]; s = N + e->nm; while ((*q = *s) != 0) { q++; s++; } s = N + e->nm; *q++ = '\t';
    if (!(e->attr & FA_DIR)) q = zahl(q, e->gr);
    *q++ = '\t';
    if (e->dat) { zwei(q, e->dat & 31); q[2] = '.'; zwei(q + 3, (e->dat >> 5) & 15); q[5] = '.'; l = (WORD)(1980 + (e->dat >> 9)); zwei(q + 6, l / 100); zwei(q + 8, l % 100); q += 10; }
    *q++ = '\t';
    if (e->dat) { zwei(q, e->zeit >> 11); q[2] = ':'; zwei(q + 3, (e->zeit >> 5) & 63); q += 5; }
    *q++ = '\t';
    if (!istftp()) { *q++ = (char)(e->attr & FA_RDONLY ? 'R' : '-'); *q++ = (char)(e->attr & FA_HIDDEN ? 'H' : '-'); *q++ = (char)(e->attr & FA_SYSTEM ? 'S' : '-'); *q++ = (char)(e->attr & FA_ARCH ? 'A' : '-'); }
    *q = 0; z->symbol = FileType(s, e->attr, 0, 0);
    if (z->symbol == SYM_PROG && !vgl(endung(s), "EXE")) z->symbol = eigen(s, e);
    los();
}
static WORD lsuche(WORD i, char c)                /* M_SUCHE: naechster Name mit diesem Buchstaben, + 1; 0xFFFF = keiner */
{
    WORD j; if (!n) return 0xFFFF;
    sperr(); for (j = 0, c = gr(c); j < n; j++) { i = i + 1 < n ? i + 1 : 0; if (gr(N[L[i].nm]) == c) break; } los();
    return j < n ? i + 1 : 0xFFFF;
}
static void stat_neu(void) { st[0] = 0; status(""); }
static void summen(void)                          /* Zahl und Groesse der markierten */
{
    WORD i; nmark = (WORD)li(TA_ZAHLWAHL, 0, 0); summe = 0;
    if (nmark < 50) { for (i = 0; (i = (WORD)li(TA_NEXTWAHL, i, 0)) != 0xFFFF; i++) { sperr(); if (i < n) summe += L[i].gr; los(); } return; }
    li(TA_GETBITS, (WORD)sizeof bit, (DWORD)(BYTE FAR *)bit);   /* viele: alle Bits auf einmal */
    sperr(); for (i = 0; i < n; i++) if (bit[i >> 3] >> (i & 7) & 1) summe += L[i].gr; los(); 
}

/* ---- Lesen und Sortieren ---- */
static void leeren(void) { n = 0; nu = 0; voll = luecke = 0; nmark = 0; summe = 0; }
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
static WORD sortieren(WORD c)                     /* Shellsort; c = Eintrag, dessen neuer Platz gefragt ist */
{
    WORD g, i, j; ENT t;
    sperr(); c = c < n ? L[c].nm : 0;
    for (g = 1; g < n / 3; ) g = g * 3 + 1;
    for (; g; g /= 3) for (i = g; i < n; i++) {
        t = L[i]; for (j = i; j >= g && vorher(&t, &L[j - g]); j -= g) L[j] = L[j - g];
        L[j] = t;
    }
    if (n) { pr("erster ", N + L[0].nm); pr("letzter ", N + L[n - 1].nm); }
    for (i = 0; i < n && L[i].nm != c; i++) ;
    los(); return i < n ? i : 0;
}
static void platz(void)
{
    DRIVEINFO di; freida = 0; disk = 1;
    if (!istftp() && !DriveInfo((WORD)(pf[0] - '@'), &di)) { frei = di.frei; freida = 1; disk = (BYTE)(di.typ == DT_FLOPPY); }
}
static void liste_da(void)                        /* frisch gelesen: ordnen, Cursor, anzeigen */
{
    WORD i, cur = 0; DWORD t0 = TickCount(), t1;
    sortieren(0); t1 = TickCount(); sperr();
    if (sname[0]) for (i = 0; i < n; i++) if (!vgl(N + L[i].nm, sname)) { cur = i; break; }
    sname[0] = 0; los(); li(TA_ANZAHL, n, n ? cur : 0xFFFF); summen(); stat_neu();
    if (voll || luecke) statz((WORD)(luecke ? 55 : 8), "");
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
    } while (!voll && !(r = FileFindNext(&f)));
    luecke = (BYTE)(r && r != RD_ERR_NOTFOUND);
    CursorBusy(FALSE); if (mess) prz("ms Lesen ", (WORD)(TickCount() - t0));
    return 0;
}

/* ---------------- Baum ---------------- */
static WORD kflags(WORD i) { BAUMKNOTEN k; return ba(BA_GET, i, (DWORD)(BAUMKNOTEN FAR *)&k) ? k.flags : 0; }
static WORD ktiefe(WORD i) { BAUMKNOTEN k; return ba(BA_GET, i, (DWORD)(BAUMKNOTEN FAR *)&k) ? k.tiefe : 0; }
static void kleer(WORD i, BYTE an) { ba(BA_FLAGS, i, MAKELONG(BF_LEER, an ? BF_LEER : 0)); }
static void kpfad(WORD i, char *d)                /* Pfad eines Knotens */
{
    WORD kette[24], m = 0; BAUMKNOTEN k;
    while (i != 0xFFFF && m < 24) { kette[m++] = i; i = (WORD)ba(BA_PARENT, i, 0); }
    d[0] = 0; if (!m || !ba(BA_GET, kette[--m], (DWORD)(BAUMKNOTEN FAR *)&k)) return;
    if (k.flags & K_FTP) scpy(d, "/", PFL); else { d[0] = k.text[0]; d[1] = ':'; d[2] = '\\'; d[3] = 0; }
    while (m--) { ba(BA_GET, kette[m], (DWORD)(BAUMKNOTEN FAR *)&k); if ((k.flags & K_FTP) && d[1]) scat(d, "/", PFL); scat(d, k.text, PFL); if (!(k.flags & K_FTP)) scat(d, "\\", PFL); }
}
static void kkind(WORD i, LPCSTR s, WORD fl)      /* Unterordner alphabetisch einhaengen */
{
    BAUMKNOTEN k; k.symbol = SYM_ORDNER; k.flags = (fl & K_FTP) | BF_SORT; scpy(k.text, s, sizeof k.text); ba(BA_ADD, i, (DWORD)(BAUMKNOTEN FAR *)&k);
}
static void kauf(WORD i)                          /* aufklappen: Unterordner aus der Liste (gleicher Pfad) oder von der Platte */
{
    char p[PFL + 4]; FINDDATA f; WORD j, fl = kflags(i), a;
    ba(C_ZEICHNEN, 0, 0); ba(BA_LEER, i, 0); kpfad(i, p); a = (WORD)ba(BA_COUNT, 0, 0);
    if (!vgl(p, pf)) { sperr(); for (j = 0; j < n; j++) if (L[j].attr & FA_DIR) kkind(i, N + L[j].nm, fl); los(); }
    else if (!(fl & K_FTP)) {
        scat(p, "*.*", sizeof p); CursorBusy(TRUE);
        if (!(j = FileFindFirst(p, (WORD)(FA_DIR | (verst ? FA_HIDDEN | FA_SYSTEM : 0)), &f))) do {
            if ((f.attr & FA_DIR) && f.name[0] != '.') kkind(i, f.name, fl);
        } while (!(j = FileFindNext(&f)));
        CursorBusy(FALSE); if (j != RD_ERR_NOTFOUND) statz(55, "");
    }
    if ((WORD)ba(BA_COUNT, 0, 0) == a) kleer(i, 1);
    ba(C_ZEICHNEN, 1, 0);
}
static WORD kwurzel(BYTE ftp, char lw)            /* Knoten des Servers bzw. Laufwerks, 0xFFFF = keiner */
{
    BAUMKNOTEN k; WORD i;
    for (i = (WORD)ba(BA_KIND, 0xFFFF, 0); i != 0xFFFF; i = (WORD)ba(BA_NEXT, i, 0))
        if (ba(BA_GET, i, (DWORD)(BAUMKNOTEN FAR *)&k) && (ftp ? (k.flags & K_FTP) != 0 : !(k.flags & K_FTP) && k.text[0] == lw)) break;
    return i;
}
static void baum_zeigen(void)                     /* Knoten zu pf suchen, fehlende Ebenen aufklappen */
{
    WORD i = kwurzel(istftp(), pf[0]), j, k, m; BYTE neu = 0; LPCSTR p = pf; char s[FN];
    if (i == 0xFFFF) return;
    ba(C_ZEICHNEN, 0, 0); p += istftp() ? 1 : 3;
    while (*p) {
        for (j = 0; *p && *p != '\\' && *p != '/'; p++) if (j < FN - 1) s[j++] = *p;
        s[j] = 0; if (*p) p++;
        if (!(kflags(i) & BF_AUF)) kauf(i);
        if ((k = (WORD)ba(BA_FIND, i, (DWORD)(LPCSTR)s)) == 0xFFFF) { kkind(i, s, kflags(i)); if ((k = (WORD)ba(BA_FIND, i, (DWORD)(LPCSTR)s)) == 0xFFFF) break; }
        i = k;
    }
    sperr(); m = kflags(i);
    for (j = k = 0; j < n; j++) if (L[j].attr & FA_DIR) { k++; if ((m & BF_AUF) && !neu && (WORD)ba(BA_FIND, i, (DWORD)(LPCSTR)(N + L[j].nm)) == 0xFFFF) neu = 1; }
    los();
    if (m & BF_AUF) { for (j = (WORD)ba(BA_KIND, i, 0); j != 0xFFFF; j = (WORD)ba(BA_NEXT, j, 0)) k--; if (k) neu = 1; }   /* Unterordner dazu oder weg */
    else { kleer(i, (BYTE)!k); if (k && ((m & K_FTP) || !ktiefe(i))) neu = 1; }
    if (neu) kauf(i);
    ba(BA_SETSEL, i, 0); ba(C_ZEICHNEN, 1, 0);
}
static void laufwerke(void)
{
    DRIVEINFO di; WORD i; BAUMKNOTEN k; BYTE fest;
    for (i = 1; i <= 26; i++) if (!DriveInfo((WORD)(i | DI_NURTYP), &di) && di.typ != DT_NONE && !(di.flags & DI_PHANTOM)) {
        fest = (BYTE)(di.typ == DT_HARD || di.typ == DT_RAM);
        k.text[0] = (char)('@' + i); k.text[1] = ':'; k.text[2] = ' '; scpy(k.text + 3, StrGet(hi, fest ? 4 : 3), sizeof k.text - 3);
        k.symbol = fest ? SYM_PLATTE : SYM_DISK; k.flags = fest ? 0 : K_DISK; ba(BA_ADD, 0xFFFF, (DWORD)(BAUMKNOTEN FAR *)&k);
    }
    scpy(k.text, "FTP ", sizeof k.text); scat(k.text, srvname, sizeof k.text); k.symbol = SYM_NETZ; k.flags = K_FTP; ba(BA_ADD, 0xFFFF, (DWORD)(BAUMKNOTEN FAR *)&k);
}

/* ---------------- Hauptfenster ---------------- */
static void titel_neu(void)
{
    scpy(titel, StrGet(hi, 1), sizeof titel); scat(titel, " - ", sizeof titel); if (istftp()) scat(titel, srvname, sizeof titel); scat(titel, pf, sizeof titel);
    SetWindowText(hw, titel);
    if (!wk) return;
    buf[0] = 0; if (istftp()) scat(buf, srvname, sizeof buf); scat(buf, pf, sizeof buf); SendMessage(wk, C_SETTEXT, 0, (DWORD)(LPCSTR)buf);
    SendMessage(wk, LE_AKTIV, CM_ZURUECK, vp > 0); SendMessage(wk, LE_AKTIV, CM_VOR, vp + 1 < vn); SendMessage(wk, LE_AKTIV, CM_HOCH, istftp() ? pf[1] != 0 : pf[3] != 0);
}
static void malen(void)
{
    PAINT ps; HDC d = BeginPaint(hw, &ps); RECT r; short y; char t[120];
    SetPen(d, C_BLACK);
    if (baum_an) {                                /* Trenner */
        r.l = bl; r.r = (short)(bl + SPB); r.t = yl; r.b = (short)(cho - th - 4);
        SetBkColor(d, C_WHITE); SetBrush(d, C_BLACK, PAT_GRAY50); FillRect(d, &r); SetBrush(d, C_WHITE, PAT_SOLID);
        Line(d, bl, yl, bl, (short)(r.b - 1)); Line(d, (short)(r.r - 1), yl, (short)(r.r - 1), (short)(r.b - 1));
    }
    if (wr && regb < cbr) { weiss(d, regb, kopfh, cbr, (short)(yl - 1)); Line(d, regb, (short)(yl - 1), (short)(cbr - 1), (short)(yl - 1)); }   /* neben den Karten */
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
        if (freida && m > 40) { scpy(z, StrGet(hi, 7), sizeof z); zahl(z + slen(z), frei >> 10); scat(z, " KB", sizeof z); q = slen(z); if (t[m - q - 2] == ' ') for (k = 0; k < q; k++) t[m - q - 1 + k] = z[k]; }
        schwarz(d, 0); TextOut(d, 4, y, t, (short)m);
        weiss(d, (short)(4 + m * cw), y, cbr, cho); weiss(d, 4, (short)(y + th), cbr, cho);
    }
    EndPaint(hw, &ps);
}
static void karten_text(void)                     /* Namen und Breite der Karten: letzter Ordner im Pfad */
{
    KARTE FAR *k; WORD i, m, l; LPCSTR p, q; char t[KMAX * 24]; short b;
    if (!wr || !(k = (KARTE FAR *)MemLock(hk))) return;
    b = (short)(cbr / kn); if (b > 22 * cw) b = (short)(22 * cw);
    m = (WORD)(b / cw); m = m > 22 ? 20 : m > 5 ? m - 2 : 3;
    for (l = i = 0; i < kn; i++) {
        p = i == ka ? (LPCSTR)pf : (LPCSTR)k[i].pf; if (i) t[l++] = '|';
        if (p[0] == '/') { scpy(t + l, "FTP ", 5); l += 4; }
        for (q = p; *p; p++) if ((*p == '\\' || *p == '/') && p[1] && p[1] != '\\') q = p + 1;
        if (slen(q) > m) { p = q + m - 1; for (; q < p; q++) t[l++] = (char)(*q == '|' ? '!' : *q); t[l++] = '~'; }
        else for (; *q && !(*q == '\\' && !q[1] && q[-1] != ':'); q++) t[l++] = (char)(*q == '|' ? '!' : *q);
    }
    t[l] = 0; MemUnlock(hk); regb = (short)(b * kn);
    SendMessage(wr, C_SETTEXT, 0, (DWORD)(LPCSTR)t); SendMessage(wr, L_SETSEL, ka, 0); MoveWindow(wr, 0, kopfh, regb, regh, TRUE);
}
static void groesse(void)                         /* Fenster oder Trenner geaendert */
{
    RECT r; short u, x;
    GetClientRect(hw, &r); cbr = r.r; cho = r.b;
    if (cbr < 60 || cho < 40) return;
    if (bl > cbr - 120) bl = (short)(cbr - 120);
    if (bl < 60) bl = 60;
    yl = (short)(kopfh + regh); u = (short)(cho - th - 4); x = (short)(baum_an ? bl + SPB : 0);
    if (wk) MoveWindow(wk, 0, 0, cbr, kopfh, FALSE);
    if (wr) { karten_text(); InvalidateRect(wr, 0, FALSE); }
    MoveWindow(wb, 0, yl, bl, (short)(u - yl), FALSE); ShowWindow(wb, baum_an ? SW_SHOW : SW_HIDE);
    MoveWindow(wl, x, yl, (short)(cbr - x), (short)(u - yl), FALSE);
    InvalidateRect(hw, 0, FALSE); InvalidateRect(wb, 0, FALSE); InvalidateRect(wl, 0, FALSE); if (wk) InvalidateRect(wk, 0, FALSE);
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
static void da(void) { merken(); platz(); liste_da(); titel_neu(); karten_text(); if (baum_an) baum_zeigen(); pr("Ordner ", pf); }
static void ini_datei(char *d, WORD m) { SYSINFO si; KernInfo(&si); scpy(d, si.home, m); if (d[0] && d[slen(d) - 1] != '\\') scat(d, "\\", m); scat(d, "RD2.INI", m); }
static BYTE ftp_hin(LPCSTR p)                     /* Server: verbinden, sonst Ordner wechseln; die Antwort kommt als FM_*; 0 = geht nicht */
{
    char ini[80]; WORD r; static char z[PFL];
    scpy(z, p, sizeof z); ftpwart = 1;
    if (ftpda) {
        if ((r = fordner(z[0] ? (LPCSTR)z : (LPCSTR)"/")) == 1) { ftpwart = 0; vnicht = 0; sname[0] = 0; statz(9, ""); }
        if (r != 2) return (BYTE)!r;
        ftpda = 0;
    }
    if (!fm) {
        if (!(fm = ModLoad("DATFTP.MOD"))) { ftpwart = 0; vnicht = 0; statz(15, "DATFTP.MOD"); return 0; }
        fstart = (F_START)ModProc(fm, 2); fmsg = (F_MSG)ModProc(fm, 3); fordner = (F_ORDNER)ModProc(fm, 4); fende = (F_ENDE)ModProc(fm, 5);
        fauf = (F_AUFTRAG)ModProc(fm, 6); fantw = (F_ANTWORT)ModProc(fm, 7); fabbr = (F_ABBRUCH)ModProc(fm, 8);
        if (!fstart || !fmsg || !fordner || !fende || !fauf || !fantw || !fabbr) { ModFree(fm); fm = 0; ftpwart = 0; vnicht = 0; statz(15, "DATFTP.MOD"); return 0; }
    }
    ini_datei(ini, sizeof ini); fstart(hw, ini, z, test); return 1;
}
static void pfeil(void);
static BYTE hin(LPCSTR p)                         /* Ordner anzeigen; 0 = geht nicht, die alte Liste steht noch */
{
    char t[PFL]; WORD r;
    scpy(t, p, sizeof t);
    if (t[0] == '/') return ftp_hin(t);
    ftpwart = 0;                                  /* eine spaete Antwort des Servers gehoert nicht mehr in die Liste */
    if (t[0] >= 'a' && t[0] <= 'z') t[0] -= 32;
    r = slen(t); if (r && t[r - 1] != '\\') scat(t, "\\", sizeof t);
    if ((r = lesen(t)) != 0) { vnicht = 0; sname[0] = 0; statz(16, t); prz("Lesefehler ", r); return 0; }
    scpy(pf, t, sizeof pf); da(); return 1;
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
static void neu_lesen(void) { WORD cur = cursor(); sperr(); if (cur < n) scpy(sname, N + L[cur].nm, sizeof sname); los(); vnicht = 1; hin(pf); }

/* ---------------- Registerkarten ---------------- */
static void fcpy(LPSTR d, LPCSTR s, WORD m) { while (--m && *s) *d++ = *s++; *d = 0; }
static void kcopy(KARTE FAR *k, BYTE rein)        /* die gezeigte Karte sichern (rein) bzw. holen */
{
    WORD i, c = cursor();
    if (rein) {
        fcpy(k->pf, pf, PFL); k->art = sortart; k->ab = ab; k->vn = vn; k->vp = vp; for (i = 0; i < 8; i++) fcpy(k->vl[i], vl[i], PFL);
        k->s[0] = 0; sperr(); if (c < n) fcpy(k->s, N + L[c].nm, FN); los();
    } else {
        scpy(pf, k->pf, sizeof pf); sortart = k->art; ab = k->ab; vn = k->vn; vp = k->vp; for (i = 0; i < 8; i++) scpy(vl[i], k->vl[i], PFL);
        scpy(sname, k->s, sizeof sname);
    }
}
static BYTE karte(BYTE neu)                       /* Karte neu zeigen; 0 = ihr Ordner ist nicht lesbar, alles bleibt */
{
    KARTE FAR *k; static char z[PFL]; BYTE alt = ka, r;
    if (!hk || !(k = (KARTE FAR *)MemLock(hk))) return 0;
    kcopy(&k[alt], 1); kcopy(&k[neu], 0); scpy(z, pf, sizeof z); ka = neu; vnicht = 1; pfeil();
    if (z[0] == '/') { leeren(); li(TA_ANZAHL, 0, 0xFFFF); }
    if (!(r = hin(z))) { static char st2[sizeof st]; scpy(st2, st, sizeof st2); kcopy(&k[alt], 0); ka = alt; vnicht = 1; pfeil(); if (z[0] == '/') hin(pf); sname[0] = 0; vnicht = 0; status(st2); }
    MemUnlock(hk); karten_text(); prz("Karte ", (WORD)(ka + 1)); return r;
}
static void leiste_karten(void)                   /* REGISTER ab der zweiten Karte */
{
    if (kn > 1 && !wr) { regh = (short)(th + (klein ? 5 : 8)); wr = CreateWindow(CL_REGISTER, "", WS_CHILD | WS_VISIBLE, 0, kopfh, 100, regh, hw, ID_REG, hi); }
    else if (kn < 2 && wr) { DestroyWindow(wr); wr = 0; }
    if (!wr) regh = 0;
    groesse(); SetFocus(inliste ? wl : wb);
}
static void karte_auf(LPCSTR p)                   /* neue Karte rechts daneben, zeigt Ordner p */
{
    KARTE FAR *k; WORD i, j; static char t[PFL];
    if (kn >= KMAX) { statz(35, ""); return; }
    if (!hk && !(hk = MemAlloc((DWORD)KMAX * sizeof(KARTE), MEM_MOVABLE))) { statz(32, ""); return; }
    if (!(k = (KARTE FAR *)MemLock(hk))) return;
    scpy(t, p, sizeof t);
    for (i = kn; i > (WORD)ka + 1; i--) k[i] = k[i - 1];
    kcopy(&k[ka + 1], 1); j = kn++; leiste_karten();
    if (!wr) { kn = (BYTE)j; MemUnlock(hk); statz(15, "RDCTLX.MOD"); return; }
    if (vgl(t, pf)) { fcpy(k[ka + 1].pf, t, PFL); fcpy(k[ka + 1].vl[0], t, PFL); k[ka + 1].vn = 1; k[ka + 1].vp = 0; k[ka + 1].s[0] = 0; }   /* anderer Ordner: eigener Verlauf */
    MemUnlock(hk);
    if (!karte((BYTE)(ka + 1))) { if ((k = (KARTE FAR *)MemLock(hk)) != 0) { for (i = ka + 1; i + 1 < kn; i++) k[i] = k[i + 1]; MemUnlock(hk); } kn--; leiste_karten(); }
}
static void karte_zu(void)                        /* die gezeigte schliessen, die linke daneben zeigen */
{
    KARTE FAR *k; WORD i, weg = ka;
    if (kn < 2 || !karte((BYTE)(weg ? weg - 1 : 1)) || !(k = (KARTE FAR *)MemLock(hk))) return;
    for (i = weg; i + 1 < kn; i++) k[i] = k[i + 1];
    MemUnlock(hk); kn--; if (ka > weg) ka--; leiste_karten(); prz("Karten ", kn);
}
static void karte_ordner(void)                    /* Ordner unter dem Cursor bzw. im Baum in eine neue Karte */
{
    char t[PFL]; WORD cur = cursor();
    if (!inliste) kpfad((WORD)ba(BA_GETSEL, 0, 0), t);
    else {
        if (cur >= n || slen(pf) + FN + 1 > PFL) return;
        scpy(t, pf, sizeof t); if (istftp() && t[1]) scat(t, "/", sizeof t);
        sperr(); cur = L[cur].attr & FA_DIR ? L[cur].nm : 0xFFFF; if (cur != 0xFFFF) scat(t, N + cur, sizeof t); los();
        if (cur == 0xFFFF) return; if (!istftp()) scat(t, "\\", sizeof t);
    }
    if (t[0]) karte_auf(t);
}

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
    char s[FN], t[PFL]; BYTE o; WORD cur = cursor();
    if (cur >= n) return;
    sperr(); scpy(s, N + L[cur].nm, sizeof s); o = (BYTE)(L[cur].attr & FA_DIR); los();
    if (slen(pf) + slen(s) + 2 > (istftp() ? PFL : 80)) { statz(16, s); return; }
    scpy(t, pf, sizeof t); if (istftp() && t[1]) scat(t, "/", sizeof t); scat(t, s, sizeof t);
    if (o) hin(t); else if (istftp()) statz(18, ""); else starten(t);
}
static void ansehen(WORD id)                      /* Anzeigen und Bearbeiten: die Datei unter dem Cursor */
{
    char t[PFL], prog[80], c[PFL + 4]; SYSINFO si; WORD cur = cursor(), typ;
    if (istftp()) { statz(18, ""); return; }
    if (!inliste || cur >= n) return;
    sperr(); typ = L[cur].attr & FA_DIR; scpy(t, pf, sizeof t); scat(t, N + L[cur].nm, sizeof t); los(); if (typ) return;
    typ = FileType(t, 0, prog, sizeof prog); c[0] = 0;
    if (id == CM_EDIT || !prog[0] || typ == SYM_TEXT) {
        KernInfo(&si); scpy(prog, si.home, sizeof prog); if (prog[0] && prog[slen(prog) - 1] != '\\') scat(prog, "\\", sizeof prog); scat(prog, "RDEDIT.EXE", sizeof prog);
        if (id == CM_ZEIG) scpy(c, "/L ", sizeof c);
    }
    scat(c, t, sizeof c); pr(id == CM_EDIT ? "bearbeiten " : "anzeigen ", t); if (!TaskExec(prog, c, SW_SHOW)) statz(15, prog);
}
static void baum_hin(void)                        /* gewaehlten Knoten oeffnen */
{
    char t[PFL]; WORD i = (WORD)ba(BA_GETSEL, 0, 0); if (i == 0xFFFF) return;
    TimerKill(hw, U_BAUM); kpfad(i, t);
    if (!ftpda && t[0] == '/' && !t[1]) ftp_hin(""); else if (vgl(t, pf)) hin(t);
}
static BYTE imzug;                                /* ein M_ZIEHT laeuft: klappen() darf nicht in einen Serverordner wechseln */
static void klappen(WORD i)                       /* N_AUF; Server: Unterordner kommen mit der Liste */
{
    char t[PFL];
    if (imzug && (kflags(i) & K_FTP)) return;
    if (kflags(i) & K_FTP) { kpfad(i, t); if (vgl(t, pf)) { ba(BA_SETSEL, i, 0); baum_hin(); return; } }
    kauf(i);
}
static void verbinden(void) { if (ftpda) return; ftp_hin(""); }
static void trennen(void) { if (fm && fende) fende(); }

/* ---------------- Dateiaktionen ---------------- */
static void auffrischen(void)                     /* nach einem Vorgang; den Ordner selbst gibt es vielleicht nicht mehr */
{
    char t[PFL]; WORD l;
    if (!sname[0]) { WORD c = cursor(); sperr(); if (c < n) scpy(sname, N + L[c].nm, sizeof sname); los(); }
    scpy(t, pf, sizeof t);
    if (!istftp()) while (t[3]) {
        l = slen(t) - 1; t[l] = 0; if (FileAttr(t, 0, 0) != 0xFFFF) { t[l] = '\\'; break; }
        while (t[l - 1] != '\\') l--;
        t[l] = 0;
    }
    vnicht = 1; hin(t);
}
static void baum_frisch(LPCSTR p)                 /* aufgeklappten Ordner p im Baum neu lesen, wenn er nicht der gezeigte ist */
{
    WORD i, j; char s[FN]; LPCSTR q;
    if (p[0] == '/' || !vgl(p, pf) || (i = kwurzel(0, gr(p[0]))) == 0xFFFF) return;
    for (q = p + 3; *q && i != 0xFFFF; ) { for (j = 0; *q && *q != '\\'; q++) if (j < FN - 1) s[j++] = *q; s[j] = 0; if (*q) q++; i = (WORD)ba(BA_FIND, i, (DWORD)(LPCSTR)s); }
    if (i != 0xFFFF && (kflags(i) & BF_AUF)) { kauf(i); baum_zeigen(); }
}
/* Auswahl als Block im Format CF_FILES: WORD art, Ordner, Namen. Im Baum der gewaehlte Ordner selbst. Serverordner mit / hinten. */
static WORD zugk = 0xFFFF;                        /* Knoten, der gerade gezogen wird: nicht der gewaehlte */
static HMEM sammeln(WORD art)
{
    static char o[PFL]; HMEM h; char FAR *p, FAR *q; LPCSTR s; WORD i, c, l; DWORD g; BYTE ftp;
    c = cursor(); scpy(o, pf, sizeof o); ftp = istftp();
    if (!inliste) {
        if ((i = zugk != 0xFFFF ? zugk : (WORD)ba(BA_GETSEL, 0, 0)) == 0xFFFF || !ktiefe(i)) return 0;
        kpfad(i, o); ftp = (BYTE)(o[0] == '/'); l = slen(o); if (!ftp) o[--l] = 0;
        for (i = l; o[i - 1] != '\\' && o[i - 1] != '/'; i--) ;
        if (!(h = MemAlloc(2 + l + 4, MEM_MOVABLE | MEM_SHARE)) || !(p = (char FAR *)MemLock(h))) { statz(32, ""); return 0; }
        *(WORD FAR *)p = art; q = p + 2; for (c = 0; c < i; c++) *q++ = o[c];
        if (ftp && i > 1) q--;                    /* "/pub", nicht "/pub/" */
        *q++ = 0; while (o[c]) *q++ = o[c++]; if (ftp) *q++ = '/'; *q++ = 0; *q = 0;
        MemUnlock(h); return h;
    }
    if (c >= n) return 0;
    summen(); g = 2 + slen(o) + 2; sperr();
    for (i = 0; i < n; i++) { if (nmark) { if ((i = (WORD)li(TA_NEXTWAHL, i, 0)) >= n) break; } else i = c; g += slen(N + L[i].nm) + 2; if (!nmark) break; }
    los();
    if (g > 65000UL || !(h = MemAlloc(g, MEM_MOVABLE | MEM_SHARE)) || !(p = (char FAR *)MemLock(h))) { statz(32, ""); return 0; }
    *(WORD FAR *)p = art; q = p + 2; for (s = o; *s; ) *q++ = *s++; *q++ = 0; sperr();
    for (i = 0; i < n; i++) {
        if (nmark) { if ((i = (WORD)li(TA_NEXTWAHL, i, 0)) >= n) break; } else i = c;
        for (s = N + L[i].nm; *s; ) *q++ = *s++;
        if (ftp && (L[i].attr & FA_DIR)) *q++ = '/';
        *q++ = 0; if (!nmark) break;
    }
    *q = 0; los(); MemUnlock(h); return h;
}
static void danach(void)                          /* Cursor nach dem Loeschen: naechster nicht markierter Eintrag, sonst der davor */
{
    WORD i, c = cursor(); sname[0] = 0; if (!inliste || c >= n) return;
    for (i = c; i < n && (i == c || li(TA_GETWAHL, i, 0)); i++) ;
    if (i >= n) for (i = c; i && (i == c || li(TA_GETWAHL, i, 0)); i--) ;
    sperr(); scpy(sname, N + L[i].nm, sizeof sname); los();
}
static LPCSTR namen(LPCSTR o) { return o + slen(o) + 1; }
static BYTE auftrag(WORD art, LPCSTR lokal, LPCSTR server, LPCSTR nam, LPCSTR neu)   /* an das FTP-Modul; 1 = laeuft */
{
    WORD r = ftpda && fm ? fauf(art, lokal, server, nam, neu) : 2;
    if (r) { sname[0] = 0; statz(r == 1 ? 9 : r == 3 ? 32 : T_KEINEV, ""); return 0; }
    farbeit = (BYTE)art; lwort = gr((art & 0x7F) <= FA_SENDEN ? lokal[0] : 0); return 1;
}
static void fuehre_aus(WORD art, LPCSTR o, LPCSTR nam, LPCSTR ziel, WORD fl)   /* FileJob und danach alles neu zeigen */
{
    static FILEJOB a;
    a.groesse = sizeof a; a.art = art; a.flags = fl; a.ordner = o; a.namen = nam; scpy(a.ziel, ziel, sizeof a.ziel); a.attr = 0;
    FileJob(hw, &a); if (!a.fertig) sname[0] = 0;   /* nichts geloescht: der Cursor bleibt */
    if (art == FJ_RENAME || art == FJ_MKDIR) { if (!LastError()) scpy(sname, a.ziel, sizeof sname); }
    if (art >= FJ_ZIP && a.fertig) {              /* Cursor auf das neue Archiv bzw. den neuen Ordner, wenn er hier liegt */
        WORD i = slen(a.ziel), k = slen(pf); if (i && a.ziel[i - 1] == '\\') a.ziel[--i] = 0;
        while (i && a.ziel[i - 1] != '\\') i--;
        if (i == k && k < sizeof a.ziel) { char c = a.ziel[i]; a.ziel[i] = 0; k = vgl(a.ziel, pf); a.ziel[i] = c; if (!k) scpy(sname, a.ziel + i, sizeof sname); }
    } else if (art >= FJ_ZIP && LastError() == RD_ERR_NOTFOUND && FileAttr(o, 0, 0) != 0xFFFF) statz(15, "RDPACK.MOD");
    auffrischen(); baum_frisch(o); if (art <= FJ_MOVE) baum_frisch(a.ziel);
}
static BYTE istzip(void)                          /* liegt der Cursor auf einem lokalen Archiv? */
{
    WORD i = cursor(), l; BYTE r = 0; LPCSTR s; if (!inliste || istftp() || i >= n) return 0;
    sperr(); s = N + L[i].nm; l = slen(s); r = (BYTE)(!(L[i].attr & FA_DIR) && l > 4 && !vgl(s + l - 4, ".ZIP")); los(); return r;
}
static void zip(WORD id)
{
    HMEM h; LPCSTR p; WORD i = cursor(); static char a[16]; if (istftp()) { statz(18, ""); return; }
    if (id == CM_UNZIP) {
        if (!istzip()) return;
        sperr(); scpy(a, N + L[i].nm, 14); los(); a[slen(a) + 1] = 0; fuehre_aus(FJ_UNZIP, pf, a, "", FJF_FRAGE); return;
    }
    if (!(h = sammeln(FJ_COPY))) return;
    if ((p = (LPCSTR)MemLock(h)) != 0) { p += 2; fuehre_aus(FJ_ZIP, p, namen(p), "", FJF_FRAGE); MemUnlock(h); }
    MemFree(h);
}
static void neutext(void)                         /* leere Datei anlegen, Cursor darauf; vorhandene bleiben unberuehrt */
{
    char t[PFL]; short f; WORD i; if (istftp()) { statz(18, ""); return; }
    buf[0] = 0; if (!InputBox(hw, StrGet(hi, 36), StrGet(hi, 1), buf, 12) || !buf[0]) return;
    for (i = 0; buf[i]; i++) { buf[i] = gr(buf[i]); if (buf[i] == '\\' || buf[i] == ':' || buf[i] == ' ' || buf[i] == '*' || buf[i] == '?' || (buf[i] == '.' && i > 8)) break; }
    if (buf[i]) { scpy(t, buf, sizeof t); statz(28, t); return; }
    for (i = 0; buf[i] && buf[i] != '.'; i++) ;
    if (!buf[i]) { buf[i > 8 ? 8 : i] = 0; scat(buf, ".TXT", sizeof buf); }
    scpy(t, pf, sizeof t); scat(t, buf, sizeof t);
    if (FileAttr(t, 0, 0) == 0xFFFF) { if ((f = FileCreate(t, 0)) < 0) { statz(37, t); return; } FileClose(f); }
    for (i = slen(t); t[i - 1] != '\\'; i--) ;
    scpy(sname, t + i, sizeof sname); auffrischen();
}
static void eigenschaften(void)                   /* Auswahl, Ordner im Baum oder Laufwerk */
{
    static FILEJOB a; HMEM h = 0; LPCSTR p = 0; char t[PFL];
    if (istftp()) { statz(18, ""); return; }
    kpfad((WORD)ba(BA_GETSEL, 0, 0), t); if (!inliste && t[0] == '/') return;
    if (inliste || t[3]) { if (!(h = sammeln(FJ_COPY)) || !(p = (LPCSTR)MemLock(h))) { if (h) MemFree(h); return; } p += 2; }
    a.groesse = sizeof a; a.art = FJ_PROPS; a.flags = 0; a.ordner = p ? p : (LPCSTR)t; a.namen = p ? namen(p) : (LPCSTR)""; a.ziel[0] = 0;
    if (!FileJob(hw, &a) && LastError() == RD_ERR_NOTFOUND && !a.fertig) pr("Eigenschaften ", "Fehler");
    if (a.fertig) { auffrischen(); if (p) baum_frisch(p); }
    if (p) MemUnlock(h); if (h) MemFree(h);
}
static void suchen(void)                          /* ab dem gezeigten Ordner; zeigt den Ordner des Treffers, Cursor darauf */
{
    static FILEJOB a; WORD i; if (istftp()) return;
    a.groesse = sizeof a; a.art = FJ_FIND; a.flags = 0; a.ordner = pf; a.namen = ""; a.ziel[0] = 0;
    if (!FileJob(hw, &a)) { if (LastError() != RD_ERR_ABORT) statz(15, "RDEIGEN.MOD"); return; }
    for (i = slen(a.ziel); i && a.ziel[i - 1] != '\\'; i--) ;
    scpy(sname, a.ziel + i, sizeof sname); a.ziel[i] = 0; inliste = 1; hin(a.ziel);
}
static void uebertrage(WORD art, LPCSTR o, LPCSTR ziel)   /* kopieren oder verschieben, o = Ordner und Namen aus sammeln() */
{
    char z[PFL]; WORD l; BYTE v = (BYTE)(art == FJ_MOVE ? FA_WEG : 0);
    scpy(z, ziel, sizeof z); l = slen(z);
    if (o[0] != '/' && z[0] != '/') { fuehre_aus(art, o, namen(o), z, FJF_KOPIE); return; }
    if (z[0] == '/') { if (l > 1 && z[l - 1] == '/') z[l - 1] = 0; }
    else {
        if (z[1] != ':' || z[2] != '\\') { statz(16, z); return; }
        if (l > 3) { if (z[l - 1] == '\\') z[l - 1] = 0; l = FileAttr(z, 0, 0); if (l == 0xFFFF || !(l & FA_DIR)) { statz(16, z); return; } scat(z, "\\", sizeof z); }
    }
    if (o[0] != '/') auftrag(FA_SENDEN | v, o, z, namen(o), "");
    else if (z[0] != '/') auftrag(FA_LADEN | v, z, o, namen(o), "");
    else if (art == FJ_COPY) statz(30, "");
    else if (vgl(o, z)) auftrag(FA_UM, z, o, namen(o), "");
}
/* ---- Ziehen mit der Maus (DragFiles, M_ZIEHT, docs/ZIEHEN.md) ---- */
static void ziehe(void)                           /* N_ZIEHEN: Auswahl bzw. Ordner im Baum */
{
    static ZIEHEN z; HMEM h; LPCSTR p; WORD a, i;
    if (farbeit) return;
    if (!inliste) zugk = (WORD)ba(BA_HIT, 0, 0);
    h = sammeln(FJ_COPY); zugk = 0xFFFF; if (!h) return;
    if (!(p = (LPCSTR)MemLock(h))) { MemFree(h); return; }
    p += 2; z.groesse = sizeof z; z.liste = p; z.attr = FA_DIR; z.symbol = 0;
    if (inliste) { i = nmark ? (WORD)li(TA_NEXTWAHL, 0, 0) : cursor(); sperr(); if (i < n) z.attr = L[i].attr; los(); }
    a = DragFiles(hw, &z);
    if (!wl) { MemUnlock(h); MemFree(h); return; }   /* inzwischen geschlossen */
    if (a == FJ_TRASH) { danach(); fuehre_aus(FJ_TRASH, p, namen(p), "", FJF_FRAGE); }
    else if (a == FJ_COPY || a == FJ_MOVE) uebertrage(a, p, z.ziel);
    else if (LastError() == RD_ERR_NOTFOUND) statz(15, "RDZIEH.MOD");
    MemUnlock(h); MemFree(h);
}
static WORD ziel_hier(ZIEHEN FAR *z)              /* M_ZIEHT: welcher Ordner liegt unter dem Zeiger? */
{
    char t[PFL]; WORD i; BYTE eig = (BYTE)(z->quelle == hw), o;
    if (z->fenster == wl) {
        i = (WORD)li(TA_ZIEHT, 0, (DWORD)z); if (z->phase == ZP_TU) return ZI_NEIN;
        scpy(t, pf, sizeof t); sperr(); o = (BYTE)(i < n && (L[i].attr & FA_DIR));
        if (o && slen(t) + slen(N + L[i].nm) + 2 < PFL) { if (istftp() && t[1]) scat(t, "/", sizeof t); scat(t, N + L[i].nm, sizeof t); if (!istftp()) scat(t, "\\", sizeof t); }
        else z->feld.r = z->feld.l;               /* Datei oder freie Flaeche: der gezeigte Ordner */
        los();
    } else if (z->fenster == wb) {
        imzug = 1; i = (WORD)ba(BA_ZIEHT, 0, (DWORD)z); imzug = 0; if (z->phase == ZP_TU || i == 0xFFFF) return ZI_NEIN;
        kpfad(i, t);
    } else return ZI_NEIN;
    if (!t[0] || slen(t) >= sizeof z->ziel) return ZI_NEIN;
    if (t[0] == '/' && (!ftpda || farbeit || (!eig && z->liste[0] == '/'))) return ZI_NEIN;   /* zwischen zwei Programmen nicht von Server zu Server */
    fcpy(z->ziel, t, sizeof z->ziel);
    return t[0] == '/' && !eig ? ZI_SELBST : ZI_ZIEL;   /* die Verbindung zum Server hat nur dieses Programm */
}
static void gefallen(WORD art, HMEM h)            /* M_DROPFILES: aus einem anderen Programm auf den Server */
{
    const FALLDATEN FAR *f = (const FALLDATEN FAR *)MemLock(h);
    if (f) { if (ftpda && !farbeit) uebertrage(art, f->liste, f->ziel); MemUnlock(h); }
    MemFree(h);
}
static void aktion(WORD id)
{
    HMEM h; LPCSTR p; char t[PFL]; WORD i, c = 0; BYTE ftp;
    LPCSTR wo = pf; char kn_[PFL];                /* Neuer Ordner und Einfuegen: im Baum in den gewaehlten Ordner (20.12.2026) */
    if (!inliste && (i = (WORD)ba(BA_GETSEL, 0, 0)) != 0xFFFF) { kpfad(i, kn_); wo = kn_; }
    if (id == CM_ORDNER) {
        if (wo[0] != '/') { fuehre_aus(FJ_MKDIR, wo, "", "", FJF_FRAGE); return; }
        t[0] = 0; if (!InputBox(hw, StrGet(hi, 27), StrGet(hi, 1), t, FN - 1) || !t[0]) return;
        for (i = 0; t[i]; i++) if (t[i] == '/' || t[i] == '\\') { statz(28, t); return; }
        scpy(sname, t, sizeof sname); auftrag(FA_NEU, "", wo, t, ""); return;
    }
    if (id == CM_EIN) {
        if (!(h = ClipGet(CF_FILES)) || !(p = (LPCSTR)MemLock(h))) return;
        i = *(const WORD FAR *)p; uebertrage(i, p + 2, wo); MemUnlock(h);
        if (i == FJ_MOVE && ClipOpen(hw)) { ClipEmpty(); ClipClose(); }   /* nur einmal einfuegen */
        return;
    }
    if (!(h = sammeln((WORD)(id == CM_AUS ? FJ_MOVE : FJ_COPY)))) return;
    if (id == CM_AUS || id == CM_KOPIE) {
        if (ClipOpen(hw)) { ClipEmpty(); ClipSet(CF_FILES, h); ClipClose(); h = 0; statz(id == CM_AUS ? 33 : 34, ""); }
        if (h) MemFree(h);
        return;
    }
    p = (LPCSTR)MemLock(h) + 2; ftp = (BYTE)(p[0] == '/');
    switch (id) {
    case CM_NACHK: case CM_NACHV:
        for (i = vn; i; i--) if (vgl(vl[i - 1], pf)) break;   /* Vorgabe: der zuletzt gezeigte andere Ordner */
        scpy(t, i ? vl[i - 1] : pf, sizeof t);
        if (InputBox(hw, StrGet(hi, id == CM_NACHK ? 22 : 23), StrGet(hi, 1), t, 80) && t[0]) uebertrage((WORD)(id == CM_NACHK ? FJ_COPY : FJ_MOVE), p, t);
        break;
    case CM_LOESCH: case CM_WEG:
        danach();
        if (!ftp) { fuehre_aus((WORD)(id == CM_WEG ? FJ_DELETE : FJ_TRASH), p, namen(p), "", FJF_FRAGE); break; }
        for (p = namen(p); *p; p = namen(p)) c++;
        p = (LPCSTR)MemLock(h) + 2; MemUnlock(h);
        if (c > 1) { zahl(buf, c); scat(buf, StrGet(hi, 5), sizeof buf); } else { scpy(buf, namen(p), sizeof buf); if (buf[slen(buf) - 1] == '/') buf[slen(buf) - 1] = 0; }
        scat(buf, StrGet(hi, 25), sizeof buf);
        if (MsgBox(hw, buf, StrGet(hi, 1), MB_YESNO | MB_WARN) == ID_YES) auftrag(FA_LOESCH, "", p, namen(p), ""); else sname[0] = 0;
        break;
    case CM_NAME:
        scpy(buf, namen(p), PFL); buf[slen(buf) + 1] = 0;   /* nur der erste (Cursor bzw. Auswahl) */
        if (inliste) { i = cursor(); sperr(); scpy(buf, N + L[i].nm, PFL); if (ftp && (L[i].attr & FA_DIR)) scat(buf, "/", PFL); los(); buf[slen(buf) + 1] = 0; }
        if (!ftp) { scpy(t, buf, sizeof t); t[slen(t) + 1] = 0; fuehre_aus(FJ_RENAME, p, t, t, FJF_FRAGE); break; }
        { static char alt[FN + 2]; scpy(alt, buf, FN + 1); alt[slen(alt) + 1] = 0; scpy(t, alt, sizeof t); if (t[0] && t[slen(t) - 1] == '/') t[slen(t) - 1] = 0;
          if (!InputBox(hw, StrGet(hi, 26), StrGet(hi, 1), t, FN - 1) || !t[0]) break;
          for (i = 0; t[i]; i++) if (t[i] == '/' || t[i] == '\\') break;
          if (t[i]) { statz(28, t); break; }
          for (i = 0; t[i] && t[i] == alt[i]; i++) ;
          if (!t[i] && (!alt[i] || alt[i] == '/')) break;   /* unveraendert */
          scpy(sname, t, sizeof sname); auftrag(FA_UM, p, p, alt, t); }
        break;
    }
    MemUnlock(h); MemFree(h);
}
static void andere(void)                          /* nach dem Laden vom Server: andere Programme lesen neu, wie nach FileJob */
{
    TASKINFO ti; HTASK k, ich = TaskSelf();
    for (k = TaskFirst(&ti); k; k = TaskNext(k, &ti)) if (k != ich) PostTask(k, mdat, (WORD)((BYTE)lwort | (BYTE)lwort << 8), 0);
}

/* ---------------- Nachrichten des FTP-Moduls ---------------- */
static void ftp_meldung(WORD art, DWORD p2)
{
    FSTAND FAR *s = (FSTAND FAR *)p2; FDATEI FAR *f = (FDATEI FAR *)p2; WORD i;
    if (!wl) { if (art == FM_WEG) ftpda = 0; return; }   /* das Fenster schliesst gerade: Baum und Liste gibt es nicht mehr */
    switch (art) {
    case FM_STAND: statz(s->nr, s->text); break;
    case FM_ANFANG: ftpda = 1; if (!ftpwart) break; leeren(); scpy(pf, (LPCSTR)p2, sizeof pf); li(TA_ANZAHL, 0, 0xFFFF); statz(T_LISTE, pf); break;
    case FM_DATEI: if (ftpwart) rein(f->name, f->attr, f->dat, f->zeit, f->gr); break;
    case FM_LISTE: if (!ftpwart) break; ftpwart = 0; da(); break;
    case FM_LAUF: {
        FLAUF FAR *u = (FLAUF FAR *)p2; char z[24];
        scpy(buf, StrGet(hi, u->nr ? u->nr : 29), sizeof buf); scat(buf, u->name, sizeof buf);
        if (u->nr) { scat(buf, "  ", sizeof buf); zahl(z, u->ist); scat(buf, z, sizeof buf); if (u->soll != 0xFFFFFFFFUL) { scat(buf, " / ", sizeof buf); zahl(z, u->soll); scat(buf, z, sizeof buf); } scat(buf, " Bytes", sizeof buf); }
        scat(buf, "  (", sizeof buf); zahl(z, (DWORD)u->zahl + 1); scat(buf, z, sizeof buf); scat(buf, ")  Esc", sizeof buf); status(buf); UpdateWindow(hw); break; }
    case FM_FRAGE: {
        char t[PFL + 60]; short a; LPCSTR q = (LPCSTR)p2; if (!fm) break;
        scpy(t, q, sizeof t); pr("Frage ", t); scat(t, StrGet(hi, 24), sizeof t); a = MsgBox(hw, t, StrGet(hi, 1), MB_YESALLNOCANCEL | MB_ASK);
        if (fm) fantw((WORD)a);                   /* waehrend der Frage kann die Verbindung weg sein */
        break; }
    case FM_FERTIG:
        if (!farbeit) break;
        i = farbeit; farbeit = 0; scpy(buf, s->nr ? StrGet(hi, s->nr) : (LPCSTR)"", sizeof buf); if (s->nr) scat(buf, s->text, sizeof buf);
        pr("Auftrag fertig ", buf); if (s->nr) sname[0] = 0;
        { char t[sizeof buf]; scpy(t, buf, sizeof t); auffrischen(); if ((i & 0x7F) == FA_LADEN || (i & FA_WEG)) andere();
          if (t[0]) { if (s->nr == T_ABBR) status(t); else MsgBox(hw, t, StrGet(hi, 1), MB_OK | MB_ERROR); } }
        break;
    case FM_FEHLER: ftpda = 1; ftpwart = 0; vnicht = 0; sname[0] = 0; statz(s->nr, s->text); break;
    case FM_WEG:
        ftpda = 0; ftpwart = 0; farbeit = 0; vnicht = 0; PostMessage(hw, M_MODWEG, 0, 0);
        if ((i = kwurzel(1, 0)) != 0xFFFF) { ba(BA_LEER, i, 0); kleer(i, 0); }
        if (istftp()) { scpy(fziel, "", 2); for (i = vn; i; i--) if (vl[i - 1][0] != '/') { scpy(fziel, vl[i - 1], sizeof fziel); break; }
            if (!fziel[0]) { SYSINFO si; KernInfo(&si); fziel[0] = (char)('@' + (si.bootlw ? si.bootlw : 3)); fziel[1] = ':'; fziel[2] = '\\'; fziel[3] = 0; }
            hin(fziel); }                         /* zurueck auf das letzte Laufwerk */
        statz(s->nr ? s->nr : 19, s->text);
        break;
    }
}

/* ---------------- Befehle ---------------- */
static void pfeil(void) { li(TA_SORT, sortart == 2 ? 1 : sortart == 3 ? 2 : 0, ab); }   /* Typ steht im Namen */
static void an(WORD id, WORD a) { MenuEnable(mn, id, a); if (mk) MenuEnable(mk, id, a); if (mb) MenuEnable(mb, id, a); }
static void haken(void)
{
    WORD i; BYTE da = (BYTE)(inliste ? n != 0 : ktiefe((WORD)ba(BA_GETSEL, 0, 0)) != 0); for (i = 0; i < 4; i++) MenuCheck(mn, (WORD)(CM_SORT + i), i == sortart);
    MenuCheck(mn, CM_AB, ab); MenuCheck(mn, CM_VERST, verst); MenuCheck(mn, CM_BAUM, baum_an); MenuCheck(mn, CM_DISKSYM, disksym);
    { static const WORD br[] = { CM_NAME, CM_LOESCH, CM_AUS, CM_KOPIE, CM_NACHK, CM_NACHV }; for (i = 0; i < 6; i++) an(br[i], da); }
    an(CM_EIN, ClipGet(CF_FILES) != 0);
    i = cursor(); sperr(); da = (BYTE)(inliste && !istftp() && i < n && !(L[i].attr & FA_DIR)); los(); an(CM_EDIT, da); an(CM_ZEIG, da);
    an(CM_EIGEN, !istftp() && (!inliste || n)); an(CM_ZIP, !istftp() && (!inliste || n)); an(CM_UNZIP, istzip()); an(CM_TEXT, !istftp()); MenuEnable(mn, CM_SUCH, !istftp());
    MenuEnable(mn, CM_KNEU, kn < KMAX); MenuEnable(mn, CM_KZU, kn > 1); MenuEnable(mn, CM_KWEITER, kn > 1);
    i = cursor(); sperr(); da = (BYTE)(!inliste || (i < n && (L[i].attr & FA_DIR))); los(); if (mk) MenuEnable(mk, CM_KORDNER, da && kn < KMAX); if (mb) MenuEnable(mb, CM_KORDNER, kn < KMAX);
    MenuEnable(mn, CM_ABBR, farbeit != 0);
    MenuEnable(mn, CM_OEFFNEN, n != 0); MenuEnable(mn, CM_ZURUECK, vp > 0); MenuEnable(mn, CM_VOR, vp + 1 < vn);
    MenuEnable(mn, CM_HOCH, istftp() ? pf[1] != 0 : pf[3] != 0); MenuEnable(mn, CM_VERB, !ftpda); MenuEnable(mn, CM_TRENN, fm != 0);
}
static void ordnen(BYTE art)                      /* noch einmal dieselbe Spalte: andersherum */
{
    WORD i, c = cursor();
    if (art == 9) ab = !ab; else if (art == sortart) ab = !ab; else { sortart = art; ab = (BYTE)(art == 3); }
    CursorBusy(TRUE); li(TA_GETBITS, sizeof bit, (DWORD)(BYTE FAR *)bit);
    sperr(); for (i = 0; i < n; i++) L[i].mk = (BYTE)(bit[i >> 3] >> (i & 7) & 1); los();   /* die Auswahl wandert mit */
    c = sortieren(c); for (i = 0; i < sizeof bit; i++) bit[i] = 0;
    sperr(); for (i = 0; i < n; i++) if (L[i].mk) bit[i >> 3] |= 1 << (i & 7); los();
    li(TA_SETBITS, c, (DWORD)(BYTE FAR *)bit); CursorBusy(FALSE); pfeil();
    prz("Sortierung ", (WORD)(sortart + (ab ? 10 : 0)));
}
static void alle(WORD um) { li(TA_ALLE, um, 0); summen(); stat_neu(); prz("markiert ", nmark); }   /* 1 alles, 2 umkehren */
static void fokus(BYTE l) { if (!baum_an) l = 1; inliste = l; SetFocus(l ? wl : wb); }
static void befehl(WORD id)
{
    switch (id) {
    case CM_OEFFNEN: if (inliste) oeffnen(); else baum_hin(); break;
    case CM_NEU: neu_lesen(); break;
    case CM_PFAD: { char t[PFL]; scpy(t, pf, sizeof t); if (InputBox(hw, StrGet(hi, 20), StrGet(hi, 1), t, 80) && t[0]) { if (t[0] != '/' && t[1] != ':') statz(16, t); else hin(t); } break; }
    case CM_EDIT: case CM_ZEIG: ansehen(id); break;
    case CM_SUCH: suchen(); break;
    case CM_EIGEN: eigenschaften(); break;
    case CM_ZIP: case CM_UNZIP: zip(id); break;
    case CM_TEXT: neutext(); break;
    case CM_ENDE: DestroyWindow(hw); break;
    case CM_ALLE: alle(1); break;
    case CM_UMKEHR: alle(2); break;
    case CM_SORT: case CM_SORT + 1: case CM_SORT + 2: case CM_SORT + 3: if ((BYTE)(id - CM_SORT) != sortart) ordnen((BYTE)(id - CM_SORT)); break;
    case CM_AB: ordnen(9); break;
    case CM_VERST: verst = !verst; neu_lesen(); break;
    case CM_DISKSYM: { char ini[80]; disksym = !disksym; ini_datei(ini, sizeof ini); ProfileSetStr(ini, "Dateimanager", "DiskSymbole", disksym ? "1" : "0"); li(TA_NEU, 0xFFFF, 0); break; }
    case CM_BAUM: baum_an = !baum_an; groesse(); if (baum_an) baum_zeigen(); else fokus(1); break;
    case CM_KNEU: karte_auf(pf); break;
    case CM_KZU: karte_zu(); break;
    case CM_KWEITER: if (kn > 1) karte((BYTE)((ka + 1) % kn)); break;
    case CM_KORDNER: karte_ordner(); break;
    case CM_ZURUECK: verlauf(-1); break;
    case CM_VOR: verlauf(1); break;
    case CM_HOCH: hoch(); break;
    case CM_VERB: verbinden(); break;
    case CM_TRENN: trennen(); break;
    case CM_ABBR: if (farbeit && fm) fabbr(); break;
    case CM_ORDNER: case CM_NAME: case CM_LOESCH: case CM_WEG: case CM_AUS: case CM_KOPIE: case CM_EIN: case CM_NACHK: case CM_NACHV: aktion(id); break;
    }
}
static void kontext(HWND w)                       /* Rechtsklick: Liste Menue 2, Baum Menue 3 (Ordner) */
{
    POINT p; DWORD o = SendMessage(w, C_GETPOS, 0, 0); HMENU *m = w == wb ? &mb : &mk;
    p.x = (short)LOWORD(o); p.y = (short)HIWORD(o); ClientToScreen(w, &p);
    if (!*m && !(*m = MenuLoad(hi, (WORD)(w == wb ? 3 : 2)))) return;
    haken(); befehl(MenuPopup(w, *m, 0, p.x, p.y));
}
static BYTE taste(WORD k, WORD ks)                /* was Liste und Baum nicht brauchen; 1 = verbraucht */
{
    if (k == K_TAB && !(ks & KS_CTRL)) { fokus((BYTE)!inliste); return 1; }
    if (k == K_BACK) { hoch(); return 1; }
    if (k == K_F5 || (k == 18 && (ks & KS_CTRL))) { neu_lesen(); return 1; }
    if (k == 0x19B || (k == K_LEFT && (ks & KS_ALT))) { verlauf(-1); return 1; }
    if (k == 0x19D || (k == K_RIGHT && (ks & KS_ALT))) { verlauf(1); return 1; }
    if (k == K_F1) { HelpShow(hw, "RD2.HLP", 15); return 1; }
    if (k == K_F3 || k == K_F4) { ansehen((WORD)(k == K_F3 ? CM_ZEIG : CM_EDIT)); return 1; }
    if ((k == K_ENTER || k == 0x11C) && (ks & KS_ALT)) { eigenschaften(); return 1; }   /* 11C: erweitertes BIOS */
    if (k == 6 && (ks & KS_CTRL)) { suchen(); return 1; }
    if (ks & KS_CTRL) { if (k == 20) { befehl(CM_KNEU); return 1; } if (k == 23) { befehl(CM_KZU); return 1; } if (k == 10) { karte_ordner(); return 1; } }   /* Strg+T, W, Eingabe */
    if (k == 0x194 || (k == K_TAB && (ks & KS_CTRL))) { if (kn > 1) karte((BYTE)((ka + (ks & KS_SHIFT ? kn - 1 : 1)) % kn)); return 1; }
    if ((ks & KS_ALT) && k >= 0x178 && k < (WORD)(0x178 + kn)) { if (k - 0x178 != ka) karte((BYTE)(k - 0x178)); return 1; }   /* Alt+1..4 */
    if (k == K_F2) { aktion(CM_NAME); return 1; }
    if (k == K_F7) { aktion(CM_ORDNER); return 1; }
    if (k == K_DEL) { aktion((WORD)(ks & KS_SHIFT ? CM_WEG : CM_LOESCH)); return 1; }
    if (k == K_ESC && farbeit) { befehl(CM_ABBR); return 1; }
    if (ks & KS_CTRL) { if (k == 24) { aktion(CM_AUS); return 1; } if (k == 3) { aktion(CM_KOPIE); return 1; } if (k == 22) { aktion(CM_EIN); return 1; } }
    if (k == 12 && (ks & KS_CTRL)) { befehl(CM_PFAD); return 1; }   /* Strg+L */
    if (k == 0x12D && (ks & KS_ALT)) { DestroyWindow(hw); return 1; }   /* Alt+X */
    return 0;
}
static void liste_meldet(WORD m)
{
    switch (m) {
    case N_FOKUS: inliste = 1; break;
    case N_SELECT: summen(); stat_neu(); if (nmark > 1) prz("markiert ", nmark); break;
    case N_DBLCLK: summen(); oeffnen(); break;
    case N_ZIEHEN: ziehe(); break;
    case N_RCLICK: kontext(wl); break;
    case N_KOPF: { WORD s = (WORD)li(TA_KOPF, 0, 0); ordnen((BYTE)(s == 0 ? 0 : s == 1 ? 2 : 3)); break; }
    }
}
static void baum_meldet(WORD m)
{
    WORD i = (WORD)ba(BA_HIT, 0, 0);
    switch (m) {
    case N_FOKUS: inliste = 0; break;
    case N_SELECT: TimerKill(hw, U_BAUM); break;  /* Pfeiltasten markieren nur, gezeigt wird mit Eingabe (20.12.2026) */
    case N_CLICKED: TimerKill(hw, U_BAUM); TimerSet(hw, U_BAUM, dbl); break;   /* erst zeigen, wenn kein Doppelklick (klappt nur) folgt */
    case N_ENTER: baum_hin(); break;
    case N_AUF: TimerKill(hw, U_BAUM); klappen(i); break;
    case N_ZIEHEN: TimerKill(hw, U_BAUM); ziehe(); break;
    case N_ZU: TimerKill(hw, U_BAUM); break;      /* rechts bleibt der gezeigte Ordner */
    case N_RCLICK: TimerKill(hw, U_BAUM); fokus(0); kontext(wb); break;
    }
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
        if (baum_an && x >= bl && x < bl + SPB && y < cho - th - 4) { zieht = 1; zx = x; strich(); CaptureMouse(w); return 0; }
        return 0;
    case M_MOUSEMOVE: if (zieht && x != zx && x >= 60 && x < cbr - 120) { strich(); zx = x; strich(); } return 0;
    case M_BUTTONUP: if (zieht) { zieht = 0; strich(); ReleaseMouse(); bl = zx; groesse(); } return 0;
    case M_MENUOPEN: haken(); return 0;
    case M_ZEILE: lzeile((TABZEILE FAR *)p2); return 0;
    case M_ZEILEN: if (p2) sperr(); else los(); return 0;
    case M_SUCHE: return lsuche(LOWORD(p2), (char)HIWORD(p2));
    case M_COMMAND: if (p1 == ID_LISTE) liste_meldet(HIWORD(p2)); else if (p1 == ID_BAUM) baum_meldet(HIWORD(p2));
        else if (p1 == ID_REG) { if (HIWORD(p2) == N_SELECT) { karte((BYTE)SendMessage(wr, L_GETSEL, 0, 0)); SetFocus(inliste ? wl : wb); } }
         else befehl(p1); return 0;
    case M_KEY: if (taste(p1, HIWORD(p2))) return 0; break;
    case M_TIMER: if (p1 == U_BAUM) { baum_hin(); return 0; }   /* sonst: Uhr des FTP-Moduls */
    case M_NETSTATE: case M_NETRESOLVED: case M_NETCONNECT: case M_NETDATA: case M_NETSEND: case M_NETCLOSED: if (fm && fmsg) fmsg(w, msg, p1, p2); return 0;
    case M_ZIEHT: return wl ? ziel_hier((ZIEHEN FAR *)p2) : ZI_NEIN;
    case M_DROPFILES: gefallen(p1, (HMEM)p2); return 0;
    case M_FTP: ftp_meldung(p1, p2); return 0;
    case M_MODWEG: if (fm && !ftpda && !ftpwart) { ModFree(fm); fm = 0; } return 0;
    case M_CLOSE: DestroyWindow(w); return 0;
    case M_DESTROY: wl = wb = wk = wr = 0; if (fm) { scpy(pf, "C:\\", 4); fende(); } pr("Ende", ""); PostQuit(0); return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
static BOOL klasse(LPCSTR s, WNDPROC p) { WNDCLASS c; c.name = s; c.proc = p; c.stil = CS_DBLCLKS; c.daten = 0; c.inst = hi; c.symbol = 1; c.hinter = RD_NOBG; return RegisterClass(&c); }

short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    MSG m; HDC d; short W, H; char start[PFL], ini[80]; BYTE autov = 0; TABSPALTE sp[5]; WORD i;
    static const WORD breit[5] = { 0, 10, 11, 5, 4 }, abz[5] = { 0, 24, 36, 45, 50 };   /* Name, Groesse, Datum, Zeit, Attribute */
    static const LEISTENKNOPF kn[3] = { { CM_ZURUECK, SYM_LINKS }, { CM_VOR, SYM_RECHTS }, { CM_HOCH, SYM_HOCH } };
    (void)show; hi = inst; start[0] = 0;
    if (cmd && cmd[0] == 'V' && (BYTE)cmd[1] <= ' ') { autov = 1; cmd++; while (*cmd == ' ') cmd++; }
    if (cmd && cmd[0] == 'T' && (BYTE)cmd[1] <= ' ') { test = 1; cmd++; while (*cmd == ' ') cmd++; }
    if (cmd && cmd[0] == 'M' && (BYTE)cmd[1] <= ' ') { test = mess = 1; cmd++; while (*cmd == ' ') cmd++; }
    if (cmd && *cmd) scpy(start, cmd, sizeof start); else DirGet(0, start);
    if (start[1] != ':') { SYSINFO si; KernInfo(&si); start[0] = (char)('@' + (si.bootlw ? si.bootlw : 3)); start[1] = ':'; start[2] = '\\'; start[3] = 0; }
    ini_datei(ini, sizeof ini); ProfileGetStr(ini, "FTP", "Server", "", srvname, sizeof srvname); disksym = (BYTE)ProfileGetInt(ini, "Dateimanager", "DiskSymbole", 0); dbl = (WORD)ProfileGetInt(ini, "Maus", "Doppelklick", 500);
    mdat = MsgRegister(FJ_MELDUNG); klasse("RdDatei", proc);
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); th = GetCaps(d, CAPS_TEXTH); cw = TextWidth(d, "M", 1); ReleaseDC(0, d);
    klein = (BYTE)(H < 300); if (W < 500) baum_an = 0;   /* CGA: keine Knopfzeile, der Pfad steht im Titel */
    bl = (short)(W / 100 * 27 + 10);
    hw = CreateWindow("RdDatei", StrGet(hi, 1), WS_NORMAL, (short)(W / 64), (short)(klein ? th + 4 : H / 12), (short)(W - W / 32), (short)(klein ? H - th - 8 : H - H / 12 - H / 30), 0, 1, hi);
    if (!hw) return 1;
    if (!klein && (wk = CreateWindow(CL_LEISTE, "", WS_CHILD | WS_VISIBLE, 0, 0, 100, 20, hw, CM_PFAD, hi)) != 0) { kopfh = (short)SendMessage(wk, LE_HOEHE, 0, 0); SendMessage(wk, LE_KNOEPFE, 3, (DWORD)(const LEISTENKNOPF FAR *)kn); }
    wb = CreateWindow(CL_BAUM, StrGet(hi, 2), WS_CHILD | WS_VSCROLL, 0, 0, 100, 60, hw, ID_BAUM, hi);
    wl = CreateWindow(CL_TABELLE, "", WS_CHILD | WS_VSCROLL | WS_VISIBLE | TAS_SYMBOL, 100, 0, 100, 60, hw, ID_LISTE, hi);
    if (!wb || !wl) { MsgBox(0, StrGet(hi, 21), StrGet(hi, 1), MB_OK | MB_ERROR); return 1; }
    for (i = 0; i < 5; i++) { sp[i].titel = StrGet(hi, (WORD)(10 + i)); sp[i].breite = breit[i]; sp[i].ab = abz[i]; sp[i].art = i == 1 || i == 2 ? TA_RECHTS : 0; }
    li(TA_SPALTEN, 5, (DWORD)(TABSPALTE FAR *)sp); pfeil();
    mn = MenuLoad(hi, 1); MenuSet(hw, mn);
    laufwerke(); groesse(); ShowWindow(hw, SW_SHOW); SetFocus(wl);
    hin(start); if (!pf[0]) { start[3] = 0; hin(start); }
    if (!pf[0]) { SYSINFO si; KernInfo(&si); start[0] = si.home[0]; start[1] = ':'; start[2] = '\\'; start[3] = 0; hin(start); }   /* Startordner weg: Laufwerk von RD2 */
    if (!pf[0]) { scpy(pf, start, sizeof pf); da(); }
    if (mess) {                                   /* Befehlszeile M, test/rddatei_tempo.sh: Cursor um eine Zeile, Liste um eine Zeile */
        DWORD t = TickCount(); for (i = 1; i <= 10; i++) li(TA_SETCUR, i, TW_WAHL); UpdateWindow(hw); prz("ms 10x Cursor ", (WORD)(TickCount() - t));
        t = TickCount(); for (i = 1; i <= 10; i++) li(TA_SETTOP, i, 0); prz("ms 10x Blaettern ", (WORD)(TickCount() - t)); DestroyWindow(hw);
    }
    pr("bereit", "");
    if (autov) verbinden();
    for (;;) {
        while (offen && !PeekMessage(&m, 0)) symnach();   /* nichts zu tun: fehlende Programmsymbole einzeln nachladen */
        if (!GetMessage(&m)) break;
        if (!m.w && m.msg == mdat && mdat) {      /* ein anderes Programm hat Dateien geaendert */
            if (!istftp() && !ftpwart && ((char)(m.p1 & 0xFF) == pf[0] || (char)(m.p1 >> 8) == pf[0])) { pr("Neu wegen ", pf); sname[0] = 0; auffrischen(); }
            continue;
        }
        DispatchMessage(&m);
    }
    if (fm) ModFree(fm);
    MenuFree(mn); if (mk) MenuFree(mk); if (mb) MenuFree(mb);
    if (hk) MemFree(hk); if (hl) MemFree(hl); if (hn) MemFree(hn);
    return 0;
}
