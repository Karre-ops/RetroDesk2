/* RDEIGEN.C - Eigenschaften und Dateisuche fuer alle Programme (RDEIGEN.MOD, API 2.6): FileJob mit FJ_PROPS und FJ_FIND.
 * RDCTL.MOD laedt das Modul nur fuer den Aufruf. Beschreibung: docs/DATEIJOB.md.
 * Der Zustand ZU liegt je Aufruf in einem eigenen Block, zwei Programme koennen es also zugleich benutzen.
 * Ordner laufen ohne Rekursion (Suchzustand je Ebene), die Programme haben nur kleine Stapel. Esc bricht ab. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"

#define PL   84
#define TMAX 20                                   /* Ordnerebenen */
#define HMAX 1000                                 /* Treffer */
#define OBYT 24000U                               /* Ordnernamen der Treffer */
#define ALLE (FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | FA_ARCH)
#define ID_MUST 10
#define ID_ORT  11
#define ID_AUF  12
#define ID_TAB  40
#define ID_STAT 41                                /* 41..45 Zeilen der Eigenschaften */
#define ID_ATTR 31                                /* 31..34 */
#define ID_SART 51                                /* 51..53 */
typedef struct { WORD o; char n[13]; BYTE attr; WORD dat, zeit; DWORD gr; } TREFF;   /* o = Stelle des Ordners in ho */
typedef struct {
    FILEJOB FAR *a; HWND d; BYTE en, ab, voll, such, lf;
    char p[PL + 16]; WORD l[TMAX]; FINDDATA f[TMAX];
    DWORD by; WORD dat, ord;                      /* gezaehlt: Bytes, Dateien, Ordner */
    char mu[14], me[4]; BYTE teil, jede;          /* Muster: Name, Endung; teil = Wort irgendwo im Namen, jede = Endung egal */
    HMEM hh, ho; TREFF *H; char *O; BYTE gesp; WORD n, nc, ou, oc, lo, nz;
    DWORD t0;
    char z[5][PL + 16]; WORD at, sart; BYTE dosp;
    MSG m[4]; BYTE mn;                            /* Nachrichten an das Programm selbst, danach wieder eingereiht */
    char b[200], pf[PL], ini[PL], nm[16];
    BYTE v[900];                                  /* Dialogvorlage */
} ZU;

enum { X_EIG, X_SUCH, X_NAME, X_ORT, X_TYP, X_GROSS, X_INHALT, X_GEAEND, X_DAT, X_ORD, X_BYTES, X_EINTR, X_MIT, X_OK, X_ABBR, X_ATTR,
       X_A1, X_A2, X_A3, X_A4, X_START, X_S1, X_S2, X_S3, X_LW, X_GES, X_BEL, X_FREI, X_NICHTB, X_FEHLT,
       X_MUST, X_AB, X_SUCHEN, X_OEFFNEN, X_ZU, X_LAUF, X_TREFF, X_VOLL, X_STOPP, X_LESEF, X_KEINORD, X_NOMEM, X_HINW, X_SP1, X_SP2, X_SP3, X_SP4,
       X_T0, X_T1, X_T2, X_T3, X_T4, X_T5, X_T6, X_T7, X_T8, X_T9, X_ANZ };
static const char * const tx[2][X_ANZ] = { {
    "Eigenschaften", "Dateien suchen", "Name: ", "Ort: ", "Typ: ", "Gr\x94\xE1""e: ", "Inhalt: ", "Ge\x84ndert: ", " Dateien, ", " Ordner, ", " Bytes", " Eintr\x84ge",
    ", \x94""ffnet ", "OK", "Abbruch", "Attribute", "&Schreibgesch\x81tzt", "&Versteckt", "S&ystem", "&Archiv",
    "Startart (DOS-Programm)", "Au&tomatisch", "S&chnell (RD2 wartet im Hintergrund)", "A&llein (RD2 beendet sich, Neustart)",
    "Laufwerk ", "\nGesamt: ", "\nBelegt: ", "\nFrei: ", " ist nicht bereit.", "Datei oder Ordner nicht gefunden.",
    "&Name:", "&In:", "&Suchen", "\x99&ffnen", "Schlie\xE1""en", "Suche in ", " Treffer in ", "  (mehr passen nicht)", "  (abgebrochen)", "  (Lesefehler, unvollst\x84ndig)", "Den Ordner gibt es nicht: ",
    "Zu wenig Speicher oder RDLISTE.MOD fehlt.", "Muster wie *.TXT oder ein Teil des Namens", "Name", "Ordner", "Gr\x94\xE1""e", "Datum",
    "Datei", "Ordner", "DOS-Programm", "RD2-Programm", "Text", "Bild", "Archiv", "Klang", "Hilfe", "Systemdatei"
  }, {
    "Properties", "Find files", "Name: ", "Location: ", "Type: ", "Size: ", "Contents: ", "Modified: ", " files, ", " folders, ", " bytes", " items",
    ", opens ", "OK", "Cancel", "Attributes", "&Read-only", "&Hidden", "S&ystem", "&Archive",
    "Start mode (DOS program)", "Au&tomatic", "&Fast (RD2 waits in the background)", "A&lone (RD2 exits, then restarts)",
    "Drive ", "\nTotal: ", "\nUsed: ", "\nFree: ", " is not ready.", "File or folder not found.",
    "&Name:", "&In:", "&Search", "&Open", "Close", "Searching ", " matches in ", "  (no room for more)", "  (cancelled)", "  (read error, incomplete)", "No such folder: ",
    "Not enough memory, or RDLISTE.MOD is missing.", "Pattern like *.TXT or part of the name", "Name", "Folder", "Size", "Date",
    "File", "Folder", "DOS program", "RD2 program", "Text", "Picture", "Archive", "Sound", "Help", "System file"
  } };
#define T(i) tx[z->en][i]

static WORD slen(const char *s) { WORD n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void scat(char *d, const char *s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, (WORD)(n - l)); }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static BYTE gleich(const char *a, const char *b) { while (*a && gr(*a) == gr(*b)) { a++; b++; } return (BYTE)(!*a && !*b); }
static char *zahl(char *d, DWORD v)               /* mit Tausenderpunkten, liefert das Ende */
{
    char t[16]; WORD i = 0, k = 0;
    do { if (k && !(k % 3)) t[i++] = '.'; t[i++] = (char)('0' + (WORD)(v % 10)); k++; } while ((v /= 10) != 0);
    while (i) *d++ = t[--i];
    *d = 0; return d;
}
static void zcat(char *d, DWORD v, WORD n) { char t[16]; zahl(t, v); scat(d, t, n); }
static void zwei(char *d, WORD v) { d[0] = (char)('0' + v / 10 % 10); d[1] = (char)('0' + v % 10); }
static char *datum(char *q, WORD d, WORD t, BYTE uhr)
{
    WORD j = (WORD)(1980 + (d >> 9));
    zwei(q, d & 31); q[2] = '.'; zwei(q + 3, (d >> 5) & 15); q[5] = '.'; zwei(q + 6, j / 100); zwei(q + 8, j % 100); q += 10;
    if (uhr) { *q++ = ' '; zwei(q, t >> 11); q[2] = ':'; zwei(q + 3, (t >> 5) & 63); q += 5; }
    *q = 0; return q;
}
static void dbg(const char *a, const char *b) { char t[PL + 40]; scpy(t, "EIGEN: ", sizeof t); scat(t, a, sizeof t); scat(t, b, sizeof t); DbgPrint(t); }

/* ---- Ordner durchlaufen ---- */
static BYTE esc(ZU *z)   /* 1 = abbrechen; Tasten und Maus verfallen solange, Zeichnen und Zeitgeber laufen (wie RDKOPIE) */
{
    MSG m;
    while (!z->ab && PeekMessage(&m, 1)) {
        if (m.msg == M_QUIT) { z->ab = 1; break; }   /* bleibt in der Warteschlange */
        if (!m.w) { if (z->mn < 4) z->m[z->mn++] = m; continue; }
        if (m.msg == M_KEY && m.p1 == K_ESC) { z->ab = 1; break; }
        if ((m.msg & 0xFF00) == (M_KEY & 0xFF00) || m.msg == M_COMMAND || m.msg == M_CLOSE || (m.msg >= M_MOUSEMOVE && m.msg <= M_DBLCLK)) continue;
        DispatchMessage(&m);
    }
    return z->ab;
}
static WORD erst(ZU *z, WORD d) { WORD r; scpy(z->p + z->l[d], "*.*", 4); r = FileFindFirst(z->p, ALLE, &z->f[d]); z->p[z->l[d]] = 0; return r; }
static void treffer(ZU *z, const FINDDATA *f);
static void lauf(ZU *z)                           /* alles unter z->p (mit \ am Ende) zaehlen bzw. suchen */
{
    WORD d = 0, r; FINDDATA *f;
    z->l[0] = slen(z->p); r = erst(z, 0);
    for (;;) {
        if (r) { if (r != RD_ERR_NOTFOUND) z->lf = 1; if (!d) return; d--; }
        else {
            f = &z->f[d]; z->p[z->l[d]] = 0;
            if (f->name[0] != '.' && !(f->attr & FA_LABEL)) {
                if (z->such) treffer(z, f); else if (f->attr & FA_DIR) z->ord++; else { z->dat++; z->by += f->groesse; }
                if (z->voll) return;
                if ((f->attr & FA_DIR) && d + 1 < TMAX && z->l[d] + slen(f->name) + 1 < 67) {
                    scat(z->p, f->name, PL); scat(z->p, "\\", PL); z->l[++d] = slen(z->p); r = erst(z, d); continue;
                }
            }
        }
        if (esc(z)) return;
        r = FileFindNext(&z->f[d]);
    }
}

/* ---- Dialogvorlage im Speicher (Format RT_DIALOG) ---- */
typedef struct { BYTE kl; WORD t; WORD id; short x, y, w, h; BYTE st; } VL;   /* t = X_* oder 0xFF leer; st 1 Standardknopf */
static const char * const kn[] = { CL_STATIC, CL_EDIT, CL_TABELLE, CL_BUTTON, CL_CHECK, CL_RADIO, CL_GROUP };
static BYTE *put(BYTE *p, const char *s) { do *p++ = *s; while (*s++); return p; }
static short dialog(ZU *z, HWND w, WORD titel, const VL *v, WORD n, short b, short h, DLGPROC f)
{
    BYTE *p; short *q; WORD i;
    q = (short *)z->v; q[0] = q[1] = q[2] = q[3] = 0; q[4] = b; q[5] = h; q[6] = n; p = put(z->v + 14, T(titel));
    for (i = 0; i < n; i++, v++) {
        p = put(p, kn[v->kl]); p = put(p, v->t == 0xFF ? "" : T(v->t)); q = (short *)p;
        q[0] = v->id; q[1] = v->x; q[2] = v->y; q[3] = v->w; q[4] = v->h;
        *(DWORD *)(q + 5) = v->kl == 2 ? WS_VSCROLL | TAS_SYMBOL | TAS_EINZELN : v->st ? ES_DEFAULT : 0; p = (BYTE *)(q + 7);
    }
    return DialogIndirect(0, z->v, w, f, (DWORD)z);
}
static ZU *zu(HWND d) { return (ZU *)GetWindowData(d, 1); }

/* ---- Eigenschaften ---- */
static BYTE rd2prg(const char *p)                 /* Kennung "RD2!" in den letzten 16 Bytes */
{
    char k[4]; short f = FileOpen(p, FO_READ | FO_DENYNONE); BYTE r;
    if (f < 0) return 0;
    r = (BYTE)(FileSeek(f, -16L, FS_END) >= 0 && FileRead(f, k, 4) == 4 && k[0] == 'R' && k[1] == 'D' && k[2] == '2' && k[3] == '!');
    FileClose(f); return r;
}
static BOOL FAR __pascal __loadds eproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    ZU *z = zu(d); WORD i, neu = 0;
    (void)p2;
    if (msg == M_INITDIALOG) {
        for (i = 0; i < 5; i++) DlgSetText(d, (WORD)(ID_STAT + i), z->z[i]);
        for (i = 0; i < 4; i++) DlgCheck(d, (WORD)(ID_ATTR + i), (z->at & (i == 3 ? FA_ARCH : 1 << i)) != 0);
        if (z->dosp) DlgCheck(d, (WORD)(ID_SART + z->sart), TRUE);
    }
    if (msg == M_COMMAND && p1 == ID_OK) {
        for (i = 0; i < 4; i++) if (DlgChecked(d, (WORD)(ID_ATTR + i))) neu |= i == 3 ? FA_ARCH : 1 << i;
        z->at = neu;
        if (z->dosp) for (i = 0; i < 3; i++) if (DlgChecked(d, (WORD)(ID_SART + i))) z->sart = i;
    }
    return FALSE;
}
static const VL ev[] = {
    { 0, 0xFF, 41, 8, 8, 284, 10, 0 }, { 0, 0xFF, 42, 8, 20, 284, 10, 0 }, { 0, 0xFF, 43, 8, 32, 284, 10, 0 }, { 0, 0xFF, 44, 8, 44, 284, 10, 0 }, { 0, 0xFF, 45, 8, 56, 284, 10, 0 },
    { 6, X_ATTR, 0xFFFF, 8, 70, 212, 36, 0 },
    { 4, X_A1, 31, 14, 80, 104, 10, 0 }, { 4, X_A2, 32, 124, 80, 90, 10, 0 }, { 4, X_A3, 33, 14, 92, 104, 10, 0 }, { 4, X_A4, 34, 124, 92, 90, 10, 0 },
    { 3, X_OK, ID_OK, 232, 74, 60, 14, 1 }, { 3, X_ABBR, ID_CANCEL, 232, 92, 60, 14, 0 },
    { 6, X_START, 0xFFFF, 8, 110, 212, 48, 0 }, { 5, X_S1, 51, 14, 120, 200, 10, 0 }, { 5, X_S2, 52, 14, 132, 200, 10, 0 }, { 5, X_S3, 53, 14, 144, 200, 10, 0 } };
static const char *folgt(const char *n) { return n + slen(n) + 1; }
static BYTE pfad(ZU *z, const char *n) { scpy(z->pf, z->a->ordner, PL); if (slen(z->pf) + slen(n) >= PL) return 0; scat(z->pf, n, PL); return 1; }
static void typ(ZU *z, char *d, WORD n)           /* "Text, oeffnet RDEDIT.EXE" */
{
    char prog[PL]; const char *p, *q; WORD t = FileType(z->pf, 0, prog, sizeof prog), k;
    k = t == SYM_PROG ? (rd2prg(z->pf) ? X_T3 : X_T2) : t == SYM_STAPEL ? X_T2 : t >= SYM_TEXT && t <= SYM_SYSTEM ? X_T4 + t - SYM_TEXT : X_T0;
    scat(d, T(k), n); if (k == X_T2) z->dosp = 1;
    if (prog[0]) { for (p = q = prog; *p; p++) if (*p == '\\') q = p + 1; scat(d, T(X_MIT), n); scat(d, q, n); }
}
static WORD laufwerk(ZU *z, HWND w)
{
    DRIVEINFO di; char l[4]; WORD e;
    l[0] = gr(z->a->ordner[0]); l[1] = ':'; l[2] = 0; scpy(z->b, T(X_LW), sizeof z->b); scat(z->b, l, sizeof z->b);
    CursorBusy(TRUE); e = DriveInfo((WORD)(l[0] - '@'), &di); CursorBusy(FALSE); dbg("Laufwerk ", l);
    if (e) { scat(z->b, T(X_NICHTB), sizeof z->b); MsgBox(w, z->b, T(X_EIG), MB_OK | MB_WARN); return e; }
    if (di.label[0]) { scat(z->b, "  ", sizeof z->b); scat(z->b, di.label, sizeof z->b); }
    scat(z->b, T(X_GES), sizeof z->b); zcat(z->b, di.gesamt >> 10, sizeof z->b); scat(z->b, " KB", sizeof z->b);
    scat(z->b, T(X_BEL), sizeof z->b); zcat(z->b, (di.gesamt - di.frei) >> 10, sizeof z->b); scat(z->b, " KB", sizeof z->b);
    scat(z->b, T(X_FREI), sizeof z->b); zcat(z->b, di.frei >> 10, sizeof z->b); scat(z->b, " KB", sizeof z->b);
    MsgBox(w, z->b, T(X_EIG), MB_OK | MB_INFO); return 0;
}
static WORD eigen(ZU *z, HWND w)
{
    FINDDATA fd; FILEJOB j; const char *n, *nam = z->a->namen; WORD und = 0xFFFF, i, e, neu, anders, sart; BYTE ordner = 0; char t[8];
    if (!nam || !*nam) return laufwerk(z, w);
    CursorBusy(TRUE); z->p[0] = 0;
    for (n = nam; *n; n = folgt(n)) {
        if (!pfad(z, n)) { CursorBusy(FALSE); return RD_ERR_NOTFOUND; }
        if ((e = FileFindFirst(z->pf, ALLE, &fd)) != 0) { CursorBusy(FALSE); scpy(z->b, z->pf, sizeof z->b); scat(z->b, "\n", sizeof z->b); scat(z->b, T(X_FEHLT), sizeof z->b); MsgBox(w, z->b, T(X_EIG), MB_OK | MB_ERROR); return e; }
        z->nz++; und &= fd.attr;
        if (fd.attr & FA_DIR) { ordner = 1; if (nam + slen(nam) + 1 != folgt(n) || *folgt(n)) z->ord++; if (!z->ab) { scpy(z->p, z->pf, PL); scat(z->p, "\\", PL); lauf(z); } }
        else { z->dat++; z->by += fd.groesse; }
    }
    CursorBusy(FALSE); pfad(z, nam);
    scpy(z->z[0], T(X_NAME), PL); if (z->nz > 1) { z->z[0][0] = 0; zcat(z->z[0], z->nz, PL); scat(z->z[0], T(X_EINTR), PL); } else scat(z->z[0], nam, PL);
    scpy(z->z[1], T(X_ORT), PL + 16); scat(z->z[1], z->a->ordner, PL + 16);
    i = 2;
    if (z->nz == 1) { scpy(z->z[2], T(X_TYP), PL); if (ordner) scat(z->z[2], T(X_T1), PL); else typ(z, z->z[2], PL); i = 3; }
    scpy(z->z[i], T(ordner || z->nz > 1 ? X_INHALT : X_GROSS), PL); if (z->ab || z->lf) scat(z->z[i], "> ", PL);
    if (ordner || z->nz > 1) { zcat(z->z[i], z->dat, PL); scat(z->z[i], T(X_DAT), PL); zcat(z->z[i], z->ord, PL); scat(z->z[i], T(X_ORD), PL); }
    zcat(z->z[i], z->by, PL); scat(z->z[i], T(X_BYTES), PL); i++;
    if (z->nz == 1) { scpy(z->z[4], T(X_GEAEND), PL); datum(z->z[4] + slen(z->z[4]), fd.datum, fd.zeit, 1); }
    for (i = 0; i < 5; i++) if (z->z[i][0]) dbg("", z->z[i]);
    und &= FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_ARCH; z->at = und;
    if (z->dosp) {                                /* Startart (PLAN_DOS 3): RD2.INI [Startart] Pfad=Voll/Schnell */
        SYSINFO si; KernInfo(&si); scpy(z->ini, si.home, PL); if (z->ini[0] && z->ini[slen(z->ini) - 1] != '\\') scat(z->ini, "\\", PL); scat(z->ini, "RD2.INI", PL);
        ProfileGetStr(z->ini, "Startart", z->pf, "", t, sizeof t); z->sart = (t[0] | 0x20) == 'v' ? 2 : (t[0] | 0x20) == 's' ? 1 : 0;
    }
    sart = z->sart; dbg("Eigenschaften", "");
    if (dialog(z, w, X_EIG, ev, z->dosp ? 16 : 12, 300, (short)(z->dosp ? 164 : 112), (DLGPROC)eproc) != ID_OK) return RD_ERR_ABORT;
    if (z->sart != sart) { ProfileSetStr(z->ini, "Startart", z->pf, z->sart == 2 ? "Voll" : z->sart == 1 ? "Schnell" : ""); dbg("Startart ", z->sart == 2 ? "Voll" : z->sart ? "Schnell" : "Auto"); }
    if ((anders = z->at ^ und) == 0) return 0;
    for (n = nam; *n; n = folgt(n)) {             /* nur geaenderte Haken, jede Datei behaelt ihre uebrigen */
        pfad(z, n); if ((e = FileAttr(z->pf, 0, 0)) == 0xFFFF) return LastError();
        neu = (e & ~anders) | (z->at & anders); if (neu == e) continue;
        for (i = 0; i < sizeof z->nm; i++) z->nm[i] = 0;
        scpy(z->nm, n, 14); j.groesse = sizeof j; j.art = FJ_ATTR; j.flags = z->a->flags & FJF_STILL; j.ordner = z->a->ordner; j.namen = z->nm; j.ziel[0] = 0; j.attr = neu & ~FA_DIR; j.fertig = 0;
        if (!FileJob(w, &j)) return LastError();
        z->a->fertig++;
    }
    return 0;
}

/* ---- Suchen ---- */
static BYTE passt(const char *n, const char *m)   /* * und ?; ? am Ende darf fehlen */
{
    const char *sn = 0, *sm = 0;
    for (;;) {
        if (*m == '*') { sm = ++m; sn = n; if (!*m) return 1; continue; }
        if (!*n) { while (*m == '*' || *m == '?') m++; return (BYTE)!*m; }
        if (*m && (*m == '?' || gr(*m) == gr(*n))) { m++; n++; continue; }
        if (!sm) return 0;
        m = sm; n = ++sn;
    }
}
static void muster(ZU *z, const char *s)          /* "*.TXT", "RD?.EXE", "BRIEF" (irgendwo im Namen) */
{
    WORD i = 0, k = 0; BYTE wild = 0, punkt = 0;
    while (*s == ' ') s++;
    for (; *s && *s != ' '; s++) {
        if (*s == '*' || *s == '?') wild = 1;
        if (*s == '.') { punkt = 1; continue; }
        if (!punkt) { if (i < sizeof z->mu - 1) z->mu[i++] = gr(*s); } else if (k < sizeof z->me - 1) z->me[k++] = gr(*s);
    }
    z->mu[i] = 0; z->me[k] = 0; z->jede = (BYTE)!punkt; z->teil = (BYTE)(!punkt && !wild);
    if (!i && !punkt) { scpy(z->mu, "*", 2); z->teil = 0; }
}
static void sperr(ZU *z) { if (!z->gesp++) { z->H = z->hh ? (TREFF *)MemLock(z->hh) : 0; z->O = z->ho ? (char *)MemLock(z->ho) : 0; } }
static void los(ZU *z) { if (!--z->gesp) { if (z->hh) MemUnlock(z->hh); if (z->ho) MemUnlock(z->ho); } }
static BYTE wachse(HMEM *h, DWORD g) { HMEM x = *h ? MemRealloc(*h, g, MEM_MOVABLE) : MemAlloc(g, MEM_MOVABLE); if (!x) return 0; *h = x; return 1; }
static void laufend(ZU *z)                        /* zweimal in der Sekunde: Stand und bisherige Treffer zeigen */
{
    DWORD t = TickCount(); if (t - z->t0 < 500) return;
    z->t0 = t; scpy(z->b, T(X_LAUF), sizeof z->b); scat(z->b, z->p, sizeof z->b); DlgSetText(z->d, ID_STAT, z->b); UpdateWindow(DlgItem(z->d, ID_STAT));
    if (SendMessage(DlgItem(z->d, ID_TAB), TA_COUNT, 0, 0) != z->n) SendMessage(DlgItem(z->d, ID_TAB), TA_ANZAHL, z->n, 0);
}
static void treffer(ZU *z, const FINDDATA *f)     /* f in z->p gegen das Muster */
{
    char n[13], *q; TREFF *h; WORD l, i; BYTE ja;
    laufend(z);
    scpy(n, f->name, sizeof n); for (q = n; *q && *q != '.'; q++) ; if (*q) *q++ = 0;
    if (z->teil) { l = slen(z->mu); for (ja = 0, i = 0; !ja && n[i]; i++) { for (ja = 1, l = 0; z->mu[l]; l++) if (gr(n[i + l]) != z->mu[l]) { ja = 0; break; } } }
    else ja = (BYTE)(passt(n, z->mu) && (z->jede || passt(q, z->me)));
    if (!ja) return;
    if (z->n >= HMAX) { z->voll = 1; return; }
    if (z->n >= z->nc) { if (!wachse(&z->hh, (DWORD)(z->nc + 64) * sizeof(TREFF))) { z->voll = 1; return; } z->nc += 64; }
    sperr(z); ja = (BYTE)(z->n && gleich(z->O + z->lo, z->p)); los(z);
    if (!ja) {                                    /* neuer Ordner */
        l = slen(z->p) + 1;
        if (z->ou + l > z->oc) { if (z->oc >= OBYT || !wachse(&z->ho, (DWORD)z->oc + 1000)) { z->voll = 1; return; } z->oc += 1000; }
        sperr(z); scpy(z->O + z->ou, z->p, l); los(z); z->lo = z->ou; z->ou += l;
    }
    sperr(z); h = &z->H[z->n++]; h->o = z->lo; scpy(h->n, f->name, 13); h->attr = f->attr; h->dat = f->datum; h->zeit = f->zeit; h->gr = f->groesse; los(z);
}
static void suche(ZU *z)
{
    WORD i, l; HWND t = DlgItem(z->d, ID_TAB);
    DlgGetText(z->d, ID_MUST, z->b, 40); muster(z, z->b);
    DlgGetText(z->d, ID_ORT, z->pf, 67); for (i = 0; z->pf[i]; i++) z->pf[i] = gr(z->pf[i]);
    if (i && z->pf[i - 1] != '\\') scat(z->pf, "\\", PL);
    l = slen(z->pf); scpy(z->p, z->pf, PL); if (l > 3) z->p[l - 1] = 0;
    if (l < 3 || z->pf[1] != ':' || (l > 3 ? (i = FileAttr(z->p, 0, 0)) == 0xFFFF || !(i & FA_DIR) : 0)) {
        scpy(z->b, T(X_KEINORD), sizeof z->b); scat(z->b, z->pf, sizeof z->b); MsgBox(z->d, z->b, T(X_SUCH), MB_OK | MB_WARN); SetFocus(DlgItem(z->d, ID_ORT)); return;
    }
    SendMessage(t, TA_ANZAHL, 0, 0xFFFF); z->n = z->ou = z->lo = 0; z->ab = z->voll = z->lf = 0; z->such = 1; z->t0 = TickCount() - 500;
    scpy(z->p, z->pf, PL); CursorBusy(TRUE); lauf(z); CursorBusy(FALSE); z->such = 0;
    z->b[0] = 0; zcat(z->b, z->n, sizeof z->b); scat(z->b, T(X_TREFF), sizeof z->b); scat(z->b, z->pf, sizeof z->b);
    if (z->voll) scat(z->b, T(X_VOLL), sizeof z->b); else if (z->ab) scat(z->b, T(X_STOPP), sizeof z->b); else if (z->lf) scat(z->b, T(X_LESEF), sizeof z->b);
    z->ab = z->voll = 0; DlgSetText(z->d, ID_STAT, z->b); dbg("Suche ", z->b);
    SendMessage(t, TA_ANZAHL, z->n, z->n ? 0 : 0xFFFF); EnableWindow(DlgItem(z->d, ID_AUF), z->n != 0); SetFocus(z->n ? t : DlgItem(z->d, ID_MUST));
}
static BYTE waehlen(ZU *z)                        /* gewaehlter Treffer nach a->ziel; 1 = da */
{
    WORD c = (WORD)SendMessage(DlgItem(z->d, ID_TAB), TA_GETCUR, 0, 0);
    if (c >= z->n) return 0;
    sperr(z); scpy(z->a->ziel, z->O + z->H[c].o, sizeof z->a->ziel); scat(z->a->ziel, z->H[c].n, sizeof z->a->ziel); los(z);
    return 1;
}
static BOOL FAR __pascal __loadds sproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    ZU *z = zu(d); static const WORD br[4] = { 0, 0, 10, 11 }, ab[4] = { 0, 0, 44, 58 }; TABSPALTE sp[4]; WORD i;
    switch (msg) {
    case M_INITDIALOG:
        z->d = d; DlgSetText(d, ID_MUST, z->a->namen && z->a->namen[0] ? z->a->namen : "*.*"); DlgSetText(d, ID_ORT, z->a->ordner); DlgSetText(d, ID_STAT, T(X_HINW));
        for (i = 0; i < 4; i++) { sp[i].titel = T(X_SP1 + i); sp[i].breite = br[i]; sp[i].ab = ab[i]; sp[i].art = i >= 2 ? TA_RECHTS : 0; }
        sp[1].breite = (WORD)(SendMessage(DlgItem(d, ID_TAB), TA_ZEILEN, 0, 0) ? 26 : 0);
        SendMessage(DlgItem(d, ID_TAB), TA_SPALTEN, 4, (DWORD)(TABSPALTE *)sp); SendMessage(DlgItem(d, ID_TAB), TA_ANZAHL, 0, 0xFFFF);
        EnableWindow(DlgItem(d, ID_AUF), FALSE); dbg("Suchen", ""); return FALSE;
    case M_ZEILEN: if (p2) sperr(z); else los(z); return TRUE;
    case M_ZEILE: {
        TABZEILE *q = (TABZEILE *)p2; TREFF *h; char *s;
        if (q->zeile >= z->n) return TRUE;
        sperr(z); h = &z->H[q->zeile]; scpy(q->text, h->n, 13); s = q->text + slen(q->text); *s++ = '\t'; scpy(s, z->O + h->o, 68); s += slen(s); *s++ = '\t';
        if (!(h->attr & FA_DIR)) s = zahl(s, h->gr);
        *s++ = '\t'; *s = 0; if (h->dat) datum(s, h->dat, h->zeit, 0);
        q->symbol = FileType(h->n, h->attr, 0, 0); los(z); return TRUE; }
    case M_COMMAND:
        if (z->such) return TRUE;
        if (p1 == ID_TAB && HIWORD(p2) == N_DBLCLK) { if (waehlen(z)) DialogEnd(d, ID_OK); return TRUE; }
        if (HIWORD(p2) != N_CLICKED) break;
        if (p1 == ID_AUF || (p1 == ID_OK && GetFocus() == DlgItem(d, ID_TAB))) { if (waehlen(z)) DialogEnd(d, ID_OK); return TRUE; }
        if (p1 == ID_OK) { suche(z); return TRUE; }
    }
    return FALSE;
}
static const VL sv[] = {
    { 0, X_MUST, 0xFFFF, 8, 8, 28, 10, 0 }, { 1, 0xFF, ID_MUST, 38, 6, 80, 12, 0 }, { 0, X_AB, 0xFFFF, 124, 8, 16, 10, 0 }, { 1, 0xFF, ID_ORT, 142, 6, 100, 12, 0 }, { 3, X_SUCHEN, ID_OK, 248, 5, 56, 14, 1 },
    { 2, 0xFF, ID_TAB, 8, 24, 296, 112, 0 }, { 0, 0xFF, ID_STAT, 8, 143, 172, 10, 0 }, { 3, X_OEFFNEN, ID_AUF, 188, 141, 56, 14, 0 }, { 3, X_ZU, ID_CANCEL, 248, 141, 56, 14, 0 } };

BOOL RDEXPORT e_FileJob(HWND w, FILEJOB FAR *a)
{
    HMEM h; ZU *z; WORD e, i; BYTE *p;
    if (!a || a->groesse < sizeof(FILEJOB) || !a->ordner || a->ordner[1] != ':') { SetLastError(RD_ERR_HANDLE); return FALSE; }
    a->fertig = 0;
    if (!(h = MemAlloc(sizeof(ZU), MEM_MOVABLE)) || !(z = (ZU *)MemLock(h))) { if (h) MemFree(h); SetLastError(RD_ERR_NOMEM); return FALSE; }
    for (p = (BYTE *)z, i = 0; i < sizeof(ZU); i++) p[i] = 0;
    z->a = a; z->en = (BYTE)(LangGet() == RD_LANG_EN);
    if (a->art == FJ_FIND) { a->ziel[0] = 0; e = dialog(z, w, X_SUCH, sv, 9, 312, 160, (DLGPROC)sproc) == ID_OK ? 0 : RD_ERR_ABORT; if (!e) dbg("gewaehlt ", a->ziel); }
    else e = eigen(z, w);
    if (z->hh) MemFree(z->hh); if (z->ho) MemFree(z->ho);
    for (i = 0; i < z->mn; i++) PostTask(TaskSelf(), z->m[i].msg, z->m[i].p1, z->m[i].p2);
    MemUnlock(h); MemFree(h); SetLastError(e);
    return (BOOL)!e;
}
static void RDEXPORT ende(void) { }
static struct { WORD n; FARPROC f[2]; } ext = { 2, { (FARPROC)ende, (FARPROC)e_FileJob } };
void FAR * RDAPI RdModInit(void) { return &ext; }
