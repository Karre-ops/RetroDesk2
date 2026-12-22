/* RDLISTE.C - Listen-Steuerelemente (verwerfbares Modul, API 2.6): TABELLE (Spalten, Kopf, Symbole, Mehrfachauswahl),
 * BAUM (auf- und zuklappen) und LEISTE (Knoepfe mit Symbol, Textfeld). RDCTL meldet die Klassen an, sobald ein Programm
 * eine davon anlegt. Beschreibung fuer Programme: docs/LISTEN.md, Konstanten: RD2.H (TA_*, BA_*, LE_*, SYM_*).
 * Kein Zustand im Modul: alles steht in einem Block je Fenster (Fensterdaten 0), damit es zwischen zwei Aufrufen
 * verworfen werden darf. Meldungen an die Eltern erst, wenn der Block wieder frei ist: das Programm darf das Fenster
 * dabei schliessen.
 * Tabelle: Die Zeilen gehoeren dem Programm, gefragt wird nur nach sichtbaren (M_ZEILE). Sie merkt sich je Bildschirmzeile,
 * was dort steht, und schreibt nur geaenderte Zeichen: schneller als ScrollWindow, und es flackert nicht.
 * Baum: Die Knoten stehen im Steuerelement, in Anzeigereihenfolge; aufgeklappt = hat Kinder, zugeklappte Kinder gibt es nicht. */
#include "RD2.H"

#define SYB  16                                   /* Breite eines Symbols */
#define EINR 14                                   /* Baum: Einrueckung je Ebene */
#define ZMAX 126                                  /* Tabelle: hoechstens so viele Zeichen je Zeile */
#define SPMAX 8
#define KMAX 1200
#define LEMAX 12
#define NIX  0xFFFF

typedef struct { HBMP bm, fb, eb; HMOD sm; HDC dc; short cw, th; BYTE fok, bunt; } GEM;   /* Anfang aller drei Bloecke; bm eigene Symbole (1 Bit), fb Dateitypen aus RDSYMB.MOD, eb TA_SYMBOL */

extern void leere(char FAR *d, WORD n);            /* n Leerzeichen */
#pragma aux leere = "mov al,32" "cld" "rep stosb" parm [es di] [cx] modify [ax cx di];
extern void kopie(char FAR *d, const char FAR *s, WORD n);
#pragma aux kopie = "push ds" "mov ds,dx" "cld" "rep movsb" "pop ds" parm [es di] [dx si] [cx] modify [cx si di];

/* ---------------- Gemeinsames ---------------- */
static WORD slen(LPCSTR s) { WORD i = 0; while (s[i]) i++; return i; }
static void scpy(LPSTR d, LPCSTR s, WORD m) { while (--m && *s) *d++ = *s++; *d = 0; }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static short vgl(LPCSTR a, LPCSTR b) { while (*a && gr(*a) == gr(*b)) { a++; b++; } return (short)((BYTE)gr(*a) - (BYTE)gr(*b)); }
static void melde(HWND h, WORD n) { HWND p = GetParent(h); if (p) SendMessage(p, M_COMMAND, (WORD)GetWindowData(h, WD_ID), MAKELONG(h, n)); }
static DWORD frage(HWND h, WORD msg, DWORD p2) { HWND p = GetParent(h); return p ? SendMessage(p, msg, (WORD)GetWindowData(h, WD_ID), p2) : 0; }
static DWORD taste_an(HWND h, WORD p1, DWORD p2) { HWND p = GetParent(h); return p ? SendMessage(p, M_KEY, p1, p2) : 0; }   /* unbenutzte Tasten */
static void anzeile(HWND h, TABZEILE FAR *z) { frage(h, M_ZEILE, (DWORD)z); }
static BYTE imdialog(HWND h) { HWND p = GetParent(h); return (BYTE)(p && GetWindowData(p, 3) == 0x52430007UL); }   /* RDCTL: 'RC' + T_DLG */
static void weiss(HDC d, short l, short t, short r, short b) { RECT q; if (l >= r || t >= b) return; q.l = l; q.t = t; q.r = r; q.b = b; SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &q); }
static void schrift(HDC d, BYTE inv) { SetBkMode(d, BK_OPAQUE); SetTextColor(d, inv ? C_WHITE : C_BLACK); SetBkColor(d, inv ? C_BLACK : C_WHITE); }
static void rahmen(HDC d, short x, short y, short b, short th, BYTE inv)   /* Cursor bzw. Auswahl ohne Eingabe; CGA: nur ein Strich, der Rahmen schnitte in die Buchstaben */
{
    RECT r; SetPen(d, inv ? C_WHITE : C_BLACK);
    if (th < 12) { if (!inv) Line(d, x, (short)(y + th - 1), (short)(x + b - 1), (short)(y + th - 1)); return; }
    r.l = x; r.r = (short)(x + b); r.t = y; r.b = (short)(y + th); Frame(d, &r);
}
static void grau(HWND h, HDC d)                   /* gesperrt: jedes zweite Pixel weiss */
{
    RECT r; if (!(GetWindowData(h, WD_STIL) & WS_DISABLED)) return;
    GetClientRect(h, &r); SetRop(d, ROP_OR); SetBkColor(d, C_BLACK); SetBrush(d, C_WHITE, PAT_GRAY50); FillRect(d, &r); SetRop(d, ROP_COPY);
}
/* Kleine Symbole SYM_*: einmal in eine Bitmap, danach nur noch kopieren */
static const WORD sym[SYM_ZAHL][12] = {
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
static const WORD sym8[SYM_ZAHL][8] = {               /* CGA: Zeile 8 Punkte hoch */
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
static void symbole(GEM FAR *g)
{
    WORD s, y, x, a, m; RECT r; short o = (short)(g->th >= 12 ? (g->th - 12) / 2 : 0); HDC d;
    if (!(g->bm = BmpCreate(SYM_ZAHL * SYB, (WORD)g->th, 1)) || !(d = BmpDC(g->bm))) return;
    g->dc = d; r.l = r.t = 0; r.r = SYM_ZAHL * SYB; r.b = g->th; SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r); SetPen(d, C_BLACK);
    for (s = 0; s < SYM_ZAHL; s++) for (y = 0; y < (WORD)(g->th >= 12 ? 12 : 8); y++) {
        m = g->th >= 12 ? sym[s][y] : sym8[s][y];
        for (x = 0; x < 16; x++) if (m & (0x8000u >> x)) { a = x; while (x < 15 && (m & (0x8000u >> (x + 1)))) x++; Line(d, (short)(s * SYB + a), (short)(y + o), (short)(s * SYB + x), (short)(y + o)); }
    }
}
static FARPROC symbmod(GEM FAR *g, WORD nr) { if (!g->sm) g->sm = ModLoad("RDSYMB.MOD"); return g->sm ? ModProc(g->sm, nr) : 0; }   /* bleibt bis zum Schliessen geladen, RD2 darf es verwerfen */
static void symb(GEM FAR *g, HDC d, short x, short y, WORD s)
{
    HBMP b = 0; WORD p = s - 1; HDC q;
    if (s >= SYM_EIGEN) { p = s - SYM_EIGEN; if (p < SYM_PLATZ) b = g->eb; s = SYM_PROG; }
    else if (s > SYM_ZAHL) { b = g->fb; s = s == SYM_STAPEL ? SYM_PROG : SYM_DATEI; }
    else if (s && s <= SYM_NETZ && g->bunt) b = g->fb;
    if (b && (q = BmpDC(b)) != 0) { BitBlt(d, x, y, SYB, g->th, q, (short)(p * SYB), 0, ROP_COPY); DCFree(q); return; }
    if (s && s <= SYM_ZAHL && g->dc) BitBlt(d, x, y, SYB, g->th, g->dc, (short)((s - 1) * SYB), 0, ROP_COPY); else weiss(d, x, y, (short)(x + SYB), (short)(y + g->th));
}
static HMEM anlegen(HWND h, WORD gross, BYTE typen)   /* Block eines Fensters, mit Schriftmass und Symbolen; typen: auch die aus RDSYMB.MOD */
{
    HMEM m = MemAlloc(gross, MEM_MOVABLE | MEM_ZEROINIT); GEM FAR *g; HDC d; FARPROC f;
    if (!m) return 0;
    if (!(g = (GEM FAR *)MemLock(m))) { MemFree(m); return 0; }
    SetWindowData(h, 0, m);
    if ((d = GetDC(h)) != 0) { g->th = GetCaps(d, CAPS_TEXTH); g->cw = TextWidth(d, "M", 1); g->bunt = (BYTE)GetCaps(d, CAPS_BPP); if (g->bunt == 1) g->bunt = 0; else if (g->bunt > 8) g->bunt = 8; ReleaseDC(h, d); }   /* bunt: Farbtiefe der Symbole, 0 = 1 Bit; 16/32 Bit: 8 (22.12.2026) */
    if (g->th < 1) g->th = 8; if (g->cw < 1) g->cw = 8;
    symbole(g);
    if (typen && (f = symbmod(g, 2)) != 0) g->fb = ((HBMP (RDAPI *)(short))f)(g->th);
    MemUnlock(m); return m;
}
static void frei(HMEM m) { if (m) MemFree(m); }
static void abbauen(HWND h, GEM FAR *g) { if (g->dc) DCFree(g->dc); if (g->bm) BmpFree(g->bm); if (g->fb) BmpFree(g->fb); if (g->eb) BmpFree(g->eb); if (g->sm) ModFree(g->sm); g->sm = 0; g->dc = 0; g->bm = g->fb = g->eb = 0; SetWindowData(h, 0, 0); }
static BYTE wachse(HMEM FAR *h, DWORD g)          /* Block vergroessern, waehrend er nicht gesperrt ist; 1 = ok */
{
    HMEM x = *h ? MemRealloc(*h, g, MEM_MOVABLE) : MemAlloc(g, MEM_MOVABLE | MEM_ZEROINIT);
    if (!x) return 0;
    *h = x; return 1;
}
static WORD rollziel(WORD oben, WORD zeilen, WORD n, WORD p1, DWORD p2)   /* M_SCROLL: neue oberste Zeile */
{
    switch (p1) {
    case SB_LINEUP: return oben ? oben - 1 : 0;
    case SB_LINEDOWN: return oben + 1;
    case SB_PAGEUP: return oben > zeilen ? oben - zeilen : 0;
    case SB_PAGEDOWN: return oben + zeilen;
    case SB_THUMB: return LOWORD(p2);
    case SB_TOP: return 0;
    case SB_BOTTOM: return n;
    }
    return oben;
}
static WORD radziel(WORD oben, WORD p1) { short s = (short)p1 * 3; if (s >= 0) return oben + s; s = -s; return oben > (WORD)s ? oben - s : 0; }

static BYTE zugweit(BYTE FAR *zug, short x0, short y0, short x, short y, WORD tasten)   /* 5 Punkte Weg mit gedrueckter Taste: 1 = ziehen */
{
    if (!(tasten & 1)) { *zug = 0; return 0; }
    if (x - x0 < 5 && x0 - x < 5 && y - y0 < 5 && y0 - y < 5) return 0;
    *zug = 0; return 1;
}

/* ---------------- TABELLE ---------------- */
typedef struct { char titel[16]; WORD x; BYTE breite, ab, art; } SP;
typedef struct {
    GEM g; WORD n, cur, oben, zeilen, anker, nmark, nc, scap, kopf; short tx, kh, px, py;
    WORD sort; BYTE ab, ns, kopf_an, zug; HMEM hs, hm; WORD mcap; SP sp[SPMAX];
    HWND eltern; WORD id, auf; BYTE FAR *pm; struct SZ FAR *ps;   /* auf: Bloecke hm/hs sind gesperrt, pm/ps gelten (tauf/tzu) */
} TAB;
typedef struct SZ { BYTE da, sym, mk, rahm; char t[ZMAX]; } SZEILE;   /* eine Bildschirmzeile; da = 0: unbekannt, ganz zeichnen */

static BYTE FAR *marken(TAB FAR *T) { return T->hm ? (BYTE FAR *)MemLock(T->hm) : 0; }
static BYTE mk(TAB FAR *T, WORD i) { BYTE FAR *b = marken(T); BYTE r; if (!b) return 0; r = (BYTE)(b[i >> 3] >> (i & 7) & 1); MemUnlock(T->hm); return r; }
static void zaehlen(TAB FAR *T, const BYTE FAR *b) { WORD i; BYTE c; T->nmark = 0; for (i = 0; i < (WORD)((T->n + 7) >> 3); i++) for (c = b[i]; c; c &= (BYTE)(c - 1)) T->nmark++; }
/* Waehrend gezeichnet wird, bleiben Auswahl und Schirmzeilen gesperrt: ein MemLock je Zeile kostet auf dem XT mehr als der Vergleich */
static void tauf(TAB FAR *T) { if (!T->auf++) { T->pm = marken(T); T->ps = T->hs ? (SZEILE FAR *)MemLock(T->hs) : 0; SendMessage(T->eltern, M_ZEILEN, T->id, 1); } }
static void tzu(TAB FAR *T) { if (!--T->auf) { SendMessage(T->eltern, M_ZEILEN, T->id, 0); if (T->pm) MemUnlock(T->hm); if (T->ps) MemUnlock(T->hs); } }
static void vergiss(TAB FAR *T)
{
    SZEILE FAR *s; WORD i;
    if (T->hs && (s = (SZEILE FAR *)MemLock(T->hs)) != 0) { for (i = 0; i < T->scap; i++) s[i].da = 0; MemUnlock(T->hs); }
}
static void spalten(HWND h, TAB FAR *T)           /* Aufteilung: von rechts nach links, Spalte 0 bekommt den Rest */
{
    RECT r; WORD c, p;
    GetClientRect(h, &r);
    T->tx = (short)(GetWindowData(h, WD_STIL) & TAS_SYMBOL ? SYB + 4 : 4);
    T->nc = r.r > T->tx ? (WORD)((r.r - T->tx) / T->g.cw) : 0; if (T->nc > ZMAX) T->nc = ZMAX;
    for (p = T->nc, c = T->ns; c-- > 1; ) {
        SP FAR *s = &T->sp[c];
        if (T->nc >= s->ab && p > (WORD)s->breite + 1) { p -= s->breite; s->x = p; p--; } else s->x = NIX;
    }
    T->sp[0].x = 0; T->sp[0].breite = (BYTE)p;
    T->kh = (short)(T->kopf_an ? T->g.th + 3 : 0);
    T->zeilen = r.b > T->kh ? (WORD)((r.b - T->kh) / T->g.th) : 0; if (!T->zeilen) T->zeilen = 1;
    if (T->zeilen > T->scap && wachse(&T->hs, (DWORD)T->zeilen * sizeof(SZEILE))) T->scap = T->zeilen;   /* misslingt: Zeilen darueber immer ganz */
    vergiss(T);
}
static void tbalken(HWND h, TAB FAR *T) { ScrollSet(h, SB_VERT, (short)T->oben, (short)(T->n > T->zeilen ? T->n - T->zeilen : 0), (short)T->zeilen); }
static void tgrenze(TAB FAR *T) { WORD m = T->n > T->zeilen ? T->n - T->zeilen : 0; if (T->oben > m) T->oben = m; }
static void tzeile(TAB FAR *T, HDC d, WORD i)   /* Zeile i; nur was sich gegenueber dem Schirm aendert */
{
    TABZEILE z; char t[ZMAX]; WORD k, c, a, b, e, l[SPMAX]; LPCSTR q[SPMAX], p; short y = (short)(T->kh + (i - T->oben) * T->g.th); BYTE m, r; SZEILE FAR *s = 0;
    tauf(T); z.zeile = i; z.symbol = 0; z.text[0] = 0;
    SendMessage(T->eltern, M_ZEILE, T->id, (DWORD)(TABZEILE FAR *)&z);
    z.text[sizeof z.text - 1] = 0;
    leere(t, T->nc);
    for (p = z.text, c = 0; c < T->ns; c++) { q[c] = p; while (*p && *p != '\t') p++; l[c] = (WORD)(p - q[c]); if (*p) p++; }
    for (c = 0; c < T->ns; c++) if (T->sp[c].x != NIX && l[c]) {
        SP FAR *x = &T->sp[c]; a = x->x; e = a + x->breite;
        if (x->art & TA_RECHTS) { if (l[c] > e) l[c] = e; a = e - l[c]; }
        else for (k = c + 1; k < T->ns && (T->sp[k].x == NIX || !l[k]); k++) if (T->sp[k].x != NIX) e = T->sp[k].x + T->sp[k].breite;   /* leere Nachbarn: Platz mitnutzen */
        k = e > a ? e - a : 0; b = l[c] > k ? k : l[c]; p = q[c];
        if (b < l[c] && b) { t[a + b - 1] = '~'; b--; }
        kopie(t + a, p, b);
    }
    m = (BYTE)(T->pm ? T->pm[i >> 3] >> (i & 7) & 1 : 0); r = (BYTE)(i == T->cur && T->g.fok); a = 0; b = T->nc;
    if (i - T->oben < T->scap && T->ps) s = &T->ps[i - T->oben];
    if (T->tx > SYB && (!s || !s->da || s->sym != (BYTE)z.symbol)) symb(&T->g, d, 2, y, z.symbol);
    if (s && s->da && s->mk == m && !s->rahm && !r) { while (a < b && s->t[a] == t[a]) a++; while (b > a && s->t[b - 1] == t[b - 1]) b--; }
    if (b > a) { schrift(d, m); TextOut(d, (short)(T->tx + a * T->g.cw), y, t + a, (short)(b - a)); }
    if (r) rahmen(d, T->tx, y, (short)(T->nc * T->g.cw), T->g.th, m);
    if (s) { s->da = 1; s->sym = (BYTE)z.symbol; s->mk = m; s->rahm = r; if (b > a) kopie(s->t + a, t + a, b - a); }
    tzu(T);
}
static void tkopf(TAB FAR *T, HDC d, short br)
{
    WORD c; short x, w;
    weiss(d, 0, 0, br, (short)(T->kh - 1)); SetPen(d, C_BLACK); Line(d, 0, (short)(T->kh - 1), (short)(br - 1), (short)(T->kh - 1)); schrift(d, 0);
    for (c = 0; c < T->ns; c++) if (T->sp[c].x != NIX) {
        SP FAR *s = &T->sp[c]; w = TextWidth(d, s->titel, -1);
        x = (short)(T->tx + s->x * T->g.cw); if (s->art & TA_RECHTS) x = (short)(x + s->breite * T->g.cw - w);
        if (c == T->sort) { symb(&T->g, d, (short)(s->art & TA_RECHTS ? x - 14 : x + w + 2), 1, T->ab ? SYM_AB : SYM_AUF); schrift(d, 0); }
        TextOut(d, x, 1, s->titel, -1);
        if (c) { x = (short)(T->tx + s->x * T->g.cw - T->g.cw / 2 - 1); Line(d, x, 0, x, (short)(T->kh - 2)); }
    }
}
static void tmalen(HWND h, TAB FAR *T)
{
    PAINT ps; HDC d = BeginPaint(h, &ps); RECT r; WORD i; short re = (short)(T->tx + T->nc * T->g.cw);
    GetClientRect(h, &r); vergiss(T);             /* hier kann Fremdes gestanden haben */
    if (T->kh && ps.neu.t < T->kh) { tkopf(T, d, r.r); ps.neu.t = T->kh; }
    weiss(d, 0, ps.neu.t, 2, ps.neu.b); weiss(d, (short)(T->tx > SYB ? SYB + 2 : 2), ps.neu.t, T->tx, ps.neu.b); weiss(d, re, ps.neu.t, r.r, ps.neu.b);
    tauf(T); for (i = T->oben + (WORD)((ps.neu.t - T->kh) / T->g.th); i < T->n && i < T->oben + T->zeilen && (short)(T->kh + (i - T->oben) * T->g.th) < ps.neu.b; i++) tzeile(T, d, i); tzu(T);
    i = T->n > T->oben ? T->n - T->oben : 0; if (i > T->zeilen) i = T->zeilen;
    weiss(d, 0, (short)(T->kh + i * T->g.th), r.r, r.b);
    grau(h, d); EndPaint(h, &ps);
}
static void tneu(HWND h, TAB FAR *T, WORD i)      /* eine sichtbare Zeile sofort zeichnen */
{
    HDC d; if (i < T->oben || i >= T->oben + T->zeilen || i >= T->n) return;
    if ((d = GetDC(h)) != 0) { tzeile(T, d, i); ReleaseDC(h, d); }
}
static void tsicht(HWND h, TAB FAR *T)            /* alle sichtbaren Zeilen, soweit geaendert */
{
    HDC d; WORD i; UpdateWindow(h);
    if ((d = GetDC(h)) != 0) { tauf(T); for (i = T->oben; i < T->n && i < T->oben + T->zeilen; i++) tzeile(T, d, i); tzu(T); ReleaseDC(h, d); }
}
static void trollen(HWND h, TAB FAR *T, WORD neu)
{
    WORD alt = T->oben;
    UpdateWindow(h); T->oben = neu; tgrenze(T);
    if (T->oben != alt) { tsicht(h, T); tbalken(h, T); }
}
static void tsetz(HWND h, TAB FAR *T, WORD i, WORD wie)   /* Cursor auf i; wie = TW_* */
{
    WORD j, k, a, b, o = T->oben, alt = T->cur; BYTE v[16]; BYTE FAR *m;
    if (!T->n) return;
    if (i >= T->n) i = T->n - 1;
    if (GetWindowData(h, WD_STIL) & TAS_EINZELN) wie = TW_WAHL;
    if (wie != TW_BIS) T->anker = i;
    if (i < o) o = i; else if (i >= o + T->zeilen) o = i - T->zeilen + 1;
    if (!(m = marken(T))) return;
    for (j = 0; j < sizeof v; j++) v[j] = 0;
    for (j = 0; j < T->zeilen && j < 128 && o + j < T->n; j++) if (m[(o + j) >> 3] >> ((o + j) & 7) & 1) v[j >> 3] |= 1 << (j & 7);   /* vorher */
    if (wie == TW_WAHL || wie == TW_BIS) {
        a = b = i; if (wie == TW_BIS) { a = T->anker < i ? T->anker : i; b = T->anker < i ? i : T->anker; }
        if (T->nmark == 1 && alt < T->n && m[alt >> 3] >> (alt & 7) & 1) m[alt >> 3] &= ~(1 << (alt & 7));   /* haeufigster Fall: nur eine Marke weg */
        else if (T->nmark) for (j = 0; j < (WORD)((T->n + 7) >> 3); j++) m[j] = 0;
        for (j = a; ; j++) { m[j >> 3] |= 1 << (j & 7); if (j == b) break; }
        T->nmark = b - a + 1;
    } else if (wie == TW_UM) { m[i >> 3] ^= 1 << (i & 7); if (m[i >> 3] >> (i & 7) & 1) T->nmark++; else T->nmark--; }
    T->cur = i; tauf(T);
    if (o != T->oben) { trollen(h, T, o); tzu(T); MemUnlock(T->hm); return; }
    for (j = 0; j < T->zeilen && o + j < T->n; j++) {
        k = o + j; a = m[k >> 3] >> (k & 7) & 1;
        if (k == i || k == alt || j >= 128 || a != (WORD)(v[j >> 3] >> (j & 7) & 1)) tneu(h, T, k);
    }
    tzu(T); MemUnlock(T->hm);
}
static void tmitte(TAB FAR *T) { if (T->cur < T->oben || T->cur >= T->oben + T->zeilen) { T->oben = T->cur > T->zeilen / 2 ? T->cur - T->zeilen / 2 : 0; } tgrenze(T); }
static BYTE tanzahl(TAB FAR *T, WORD n)
{
    BYTE FAR *b; WORD i, g = (WORD)(n >> 3) + 1;
    if (n == NIX) return 0;
    if (g > T->mcap) { if (!wachse(&T->hm, (DWORD)g + 32)) return 0; T->mcap = g + 32; }
    if ((b = marken(T)) != 0) { for (i = 0; i < T->mcap; i++) b[i] = 0; MemUnlock(T->hm); }
    T->n = n; T->nmark = 0; if (T->cur >= n) T->cur = n ? n - 1 : 0; T->anker = T->cur; return 1;
}
static WORD tsuchen(HWND h, TAB FAR *T, char c)   /* naechste Zeile mit diesem Anfangsbuchstaben; NIX = keine */
{
    TABZEILE z; WORD j, i = T->cur; DWORD r = frage(h, M_SUCHE, MAKELONG(i, (BYTE)c));
    if (r) return r > T->n ? NIX : (WORD)(r - 1);
    for (j = 0; j < T->n; j++) { i = i + 1 < T->n ? i + 1 : 0; z.zeile = i; z.symbol = 0; z.text[0] = 0; anzeile(h, &z); if (gr(z.text[0]) == gr(c)) return i; }
    return NIX;
}
DWORD RDEXPORT l_Tabelle(HWND h, WORD msg, WORD p1, DWORD p2)
{
    HMEM hb = (HMEM)GetWindowData(h, 0); TAB FAR *T; DWORD rc = 0; WORD mel = NIX, i, k, k0, ks = HIWORD(p2); short x = (short)LOWORD(p2), y = (short)HIWORD(p2); BYTE FAR *b;
    if (msg == M_CREATE) {
        if (!(hb = anlegen(h, sizeof(TAB), (BYTE)((GetWindowData(h, WD_STIL) & TAS_SYMBOL) != 0)))) return 0xFFFFFFFFUL;
        T = (TAB FAR *)MemLock(hb); T->ns = 1; T->sort = NIX; T->eltern = GetParent(h); T->id = (WORD)GetWindowData(h, WD_ID); spalten(h, T); if (!tanzahl(T, 0)) mel = 0; MemUnlock(hb);
        return mel ? 0 : 0xFFFFFFFFUL;
    }
    if (msg == M_CHAR) return 0;
    if (msg == M_BUTTONDOWN && GetFocus() != h) SetFocus(h);
    if (!hb || !(T = (TAB FAR *)MemLock(hb))) return DefWindowProc(h, msg, p1, p2);
    switch (msg) {
    case M_DESTROY: frei(T->hs); frei(T->hm); T->hs = T->hm = 0; abbauen(h, &T->g); MemUnlock(hb); MemFree(hb); return 0;
    case M_PAINT: tmalen(h, T); break;
    case M_SIZE: spalten(h, T); tgrenze(T); if (T->n && T->cur >= T->oben + T->zeilen) T->oben = T->cur - T->zeilen + 1; tbalken(h, T); InvalidateRect(h, 0, FALSE); break;
    case M_SETFOCUS: case M_KILLFOCUS: T->g.fok = (BYTE)(msg == M_SETFOCUS); tneu(h, T, T->cur); if (T->g.fok) mel = N_FOKUS; break;
    case M_WHEEL: trollen(h, T, radziel(T->oben, p1)); break;
    case M_SCROLL: trollen(h, T, rollziel(T->oben, T->zeilen, T->n, p1, p2)); break;
    case C_GETPOS: rc = MAKELONG(T->px, T->py); break;
    case TA_SPALTEN: {
        const TABSPALTE FAR *s = (const TABSPALTE FAR *)p2;
        if (!s || !p1 || p1 > SPMAX) break;
        for (i = 0, T->kopf_an = 0; i < p1; i++) { scpy(T->sp[i].titel, s[i].titel ? s[i].titel : "", 16); if (T->sp[i].titel[0]) T->kopf_an = 1; T->sp[i].breite = (BYTE)s[i].breite; T->sp[i].ab = (BYTE)s[i].ab; T->sp[i].art = (BYTE)s[i].art; }
        T->ns = (BYTE)p1; spalten(h, T); tgrenze(T); tbalken(h, T); InvalidateRect(h, 0, FALSE); rc = 1; break; }
    case TA_ANZAHL:
        if (!tanzahl(T, p1)) break;
        rc = 1; i = LOWORD(p2);
        if (i < T->n) { T->cur = T->anker = i; T->nmark = 1; if ((b = marken(T)) != 0) { b[i >> 3] |= 1 << (i & 7); MemUnlock(T->hm); } tmitte(T); } else tgrenze(T);
        tbalken(h, T); InvalidateRect(h, 0, FALSE); break;
    case TA_COUNT: rc = T->n; break;
    case TA_GETCUR: rc = T->n ? T->cur : NIX; break;
    case TA_SETCUR: tsetz(h, T, p1, (WORD)p2); break;
    case TA_GETTOP: rc = T->oben; break;
    case TA_SETTOP: trollen(h, T, p1); break;
    case TA_ZEILEN: rc = T->zeilen; break;
    case TA_GETWAHL: rc = p1 < T->n ? mk(T, p1) : 0; break;
    case TA_ZAHLWAHL: rc = T->nmark; break;
    case TA_NEXTWAHL:
        rc = NIX; if (p1 >= T->n || !T->nmark || !(b = marken(T))) break;
        for (i = p1; i < T->n; ) { if (!(i & 7) && !b[i >> 3]) { i += 8; continue; } if (b[i >> 3] >> (i & 7) & 1) { rc = i; break; } i++; }
        MemUnlock(T->hm); break;
    case TA_ALLE:                                 /* p1 = 0 keine, 1 alle, 2 umkehren */
        if (!(b = marken(T))) break;
        k = (WORD)((T->n + 7) >> 3); for (i = 0; i < k; i++) b[i] = (BYTE)(p1 == 0 ? 0 : p1 == 1 ? 0xFF : ~b[i]);
        if (T->n & 7) b[k - 1] &= (BYTE)((1 << (T->n & 7)) - 1);
        zaehlen(T, b); MemUnlock(T->hm); InvalidateRect(h, 0, FALSE); break;
    case TA_GETBITS: case TA_SETBITS:
        if (!p2 || !(b = marken(T))) break;
        k = (WORD)((T->n + 7) >> 3);
        if (msg == TA_GETBITS) { for (i = 0; i < k && i < p1; i++) ((BYTE FAR *)p2)[i] = b[i]; rc = i; MemUnlock(T->hm); break; }
        for (i = 0; i < k; i++) b[i] = ((const BYTE FAR *)p2)[i];
        zaehlen(T, b); MemUnlock(T->hm); if (p1 < T->n) { T->cur = T->anker = p1; tmitte(T); }
        tbalken(h, T); InvalidateRect(h, 0, FALSE); break;
    case M_ENABLE: p1 = NIX;
    case TA_NEU: if (p1 == NIX) InvalidateRect(h, 0, FALSE); else tneu(h, T, p1); break;
    case TA_SORT: T->sort = p1; T->ab = (BYTE)p2; if (T->kh) { RECT r; GetClientRect(h, &r); r.b = T->kh; InvalidateRect(h, &r, FALSE); } break;
    case TA_KOPF: rc = T->kopf; break;
    case TA_SYMBOL: {
        FARPROC f; SZEILE FAR *s;
        if (p1 >= SYM_PLATZ || !p2 || !(T->g.eb || (T->g.eb = BmpCreate(SYM_PLATZ * SYB, (WORD)T->g.th, T->g.bunt)) != 0) || !(f = symbmod(&T->g, 3))) break;
        rc = ((WORD (RDAPI *)(HBMP, WORD, LPCSTR))f)(T->g.eb, p1, (LPCSTR)p2);
        if (T->hs && (s = (SZEILE FAR *)MemLock(T->hs)) != 0) { for (i = 0; i < T->scap; i++) if (s[i].sym == SYM_EIGEN + p1) s[i].sym = 0xFF; MemUnlock(T->hs); }   /* Platz neu belegt */
        break; }
    case M_BUTTONDOWN: case M_DBLCLK:
        T->px = x; T->py = y;
        if (y < T->kh) {                          /* Spaltenkopf */
            if ((p1 & 0xFF) != 1) break;
            k = x > T->tx ? (WORD)((x - T->tx) / T->g.cw) : 0;
            for (T->kopf = 0, i = 1; i < T->ns; i++) if (T->sp[i].x != NIX && k + 1 >= T->sp[i].x) T->kopf = i;
            mel = N_KOPF; break;
        }
        k = (WORD)((y - T->kh) / T->g.th); i = k < T->zeilen && k + T->oben < T->n ? T->oben + k : NIX;
        T->zug = 0;
        if (msg == M_DBLCLK) { if ((p1 & 0xFF) == 1 && i != NIX) { tsetz(h, T, i, TW_WAHL); mel = N_DBLCLK; } break; }
        if ((p1 & 0xFF) == 2) { if (i != NIX && !mk(T, i)) { tsetz(h, T, i, TW_WAHL); MemUnlock(hb); melde(h, N_SELECT); if (IsWindow(h)) melde(h, N_RCLICK); return 0; } mel = N_RCLICK; break; }
        if ((p1 & 0xFF) == 1 && i != NIX) {       /* zug: 1 gedrueckt, 2 auf einer von mehreren markierten: die Auswahl faellt erst beim Loslassen */
            k = (p1 >> 8) & KS_SHIFT ? TW_BIS : (p1 >> 8) & KS_CTRL ? TW_UM : TW_WAHL; T->zug = 1;
            if (k == TW_WAHL && T->nmark > 1 && mk(T, i)) { k = TW_NUR; T->zug = 2; }
            tsetz(h, T, i, k); if (!mk(T, i)) T->zug = 0;
            mel = N_SELECT;
        }
        break;
    case M_MOUSEMOVE:
        if (T->zug && zugweit(&T->zug, T->px, T->py, x, y, p1)) mel = N_ZIEHEN;
        break;
    case M_BUTTONUP: if (T->zug == 2 && (p1 & 0xFF) == 1) { tsetz(h, T, T->cur, TW_WAHL); mel = N_SELECT; } T->zug = 0; break;
    case TA_ZIEHT: {
        ZIEHEN FAR *z = (ZIEHEN FAR *)p2; y = (short)(z->y - T->kh); k = y < T->g.th ? 1 : y >= (short)(T->zeilen - 1) * T->g.th ? 2 : 0;   /* am Rand: rollen */
        if (k == 1 ? !T->oben : T->oben + T->zeilen >= T->n) k = 0;
        if (z->phase == ZP_TU) { if (k) trollen(h, T, k == 1 ? T->oben - 1 : T->oben + 1); break; }
        z->tu = k != 0; i = y < 0 ? NIX : T->oben + (WORD)(y / T->g.th); if (i >= T->n || i >= T->oben + T->zeilen) { rc = NIX; break; }
        rc = i; z->feld.l = T->tx; z->feld.r = (short)(T->tx + T->nc * T->g.cw); z->feld.t = (short)(T->kh + (i - T->oben) * T->g.th); z->feld.b = (short)(z->feld.t + T->g.th); break; }
    case M_KEY:
        i = T->cur; k = ks & KS_SHIFT ? TW_BIS : ks & KS_CTRL ? TW_NUR : TW_WAHL; mel = N_SELECT;
        if (!(ks & KS_ALT)) switch (p1) {
        case K_UP: tsetz(h, T, i ? i - 1 : 0, k); goto fertig;
        case K_DOWN: tsetz(h, T, i + 1, k); goto fertig;
        case K_PGUP: k0 = T->zeilen > 1 ? T->zeilen - 1 : 1; tsetz(h, T, i > k0 ? i - k0 : 0, k); goto fertig;
        case K_PGDN: k0 = T->zeilen > 1 ? T->zeilen - 1 : 1; tsetz(h, T, i + k0, k); goto fertig;
        case K_HOME: tsetz(h, T, 0, k); goto fertig;
        case K_END: tsetz(h, T, T->n ? T->n - 1 : 0, k); goto fertig;
        case K_ENTER: if (imdialog(h)) break; mel = N_DBLCLK; if (!T->n) mel = NIX; goto fertig;
        case ' ': tsetz(h, T, i, TW_UM); goto fertig;
        case K_INS: if (ks & (KS_SHIFT | KS_CTRL)) break; tsetz(h, T, i, TW_UM); tsetz(h, T, i + 1, TW_NUR); goto fertig;
        case 1: if (!(ks & KS_CTRL) || (GetWindowData(h, WD_STIL) & TAS_EINZELN)) break; MemUnlock(hb); SendMessage(h, TA_ALLE, 1, 0); melde(h, N_SELECT); return 0;
        case K_F10: if (!(ks & KS_SHIFT)) break;
        case 0x15D: T->px = T->tx; T->py = (short)(T->kh + (T->cur - T->oben + 1) * T->g.th); mel = N_RCLICK; goto fertig;
        default:
            if (p1 > ' ' && p1 < 0x100 && !(ks & KS_CTRL)) { if (!T->n || (i = tsuchen(h, T, (char)p1)) == NIX) mel = NIX; else tsetz(h, T, i, TW_WAHL); goto fertig; }
        }
        MemUnlock(hb); return taste_an(h, p1, p2);
    default: MemUnlock(hb); return DefWindowProc(h, msg, p1, p2);
    }
fertig:
    MemUnlock(hb);
    if (mel != NIX) melde(h, mel);
    return rc;
}

/* ---------------- BAUM ---------------- */
typedef struct { BYTE tiefe, fl, sym, frei; char n[48]; } KNOTEN;
typedef struct { GEM g; WORD n, cap, cur, oben, zeilen, hit; short kh, px, py; BYTE still, zug; HMEM hk; } BAU;

static WORD kende(KNOTEN FAR *K, WORD n, WORD i) { WORD e = i + 1; while (e < n && K[e].tiefe > K[i].tiefe) e++; return e; }
static void bmass(HWND h, BAU FAR *B)
{
    RECT r; char t[2]; GetClientRect(h, &r); t[0] = 0; GetWindowText(h, t, sizeof t);
    B->kh = (short)(t[0] ? B->g.th + 3 : 0); B->zeilen = r.b > B->kh ? (WORD)((r.b - B->kh) / B->g.th) : 0; if (!B->zeilen) B->zeilen = 1;
}
static void bneualles(HWND h, BAU FAR *B)
{
    if (B->still) return;
    if (B->oben + B->zeilen > B->n) B->oben = B->n > B->zeilen ? B->n - B->zeilen : 0;
    ScrollSet(h, SB_VERT, (short)B->oben, (short)(B->n > B->zeilen ? B->n - B->zeilen : 0), (short)B->zeilen); InvalidateRect(h, 0, FALSE);
}
static void bzeile(BAU FAR *B, KNOTEN FAR *K, HDC d, WORD i, short br)
{
    KNOTEN FAR *k = &K[i]; short th = B->g.th, y = (short)(B->kh + (i - B->oben) * th), x = (short)(2 + k->tiefe * EINR), w; BYTE wahl = (BYTE)(i == B->cur);
    weiss(d, 0, y, x, (short)(y + th));
    symb(&B->g, d, x, y, k->fl & BF_LEER ? 0 : k->fl & BF_AUF ? SYM_MINUS : SYM_PLUS);
    x += EINR; symb(&B->g, d, x, y, k->sym); x += SYB + 1; weiss(d, (short)(x - 1), y, x, (short)(y + th));
    w = TextWidth(d, k->n, -1);
    schrift(d, (BYTE)(wahl && B->g.fok)); TextOut(d, x, y, k->n, -1);
    if (wahl && !B->g.fok) rahmen(d, x, y, w, th, 0);
    weiss(d, (short)(x + w), y, br, (short)(y + th));
}
static void bmalen(HWND h, BAU FAR *B, KNOTEN FAR *K)
{
    PAINT ps; HDC d = BeginPaint(h, &ps); RECT r; WORD i; char t[33];
    GetClientRect(h, &r);
    if (B->kh && ps.neu.t < B->kh) {
        weiss(d, 0, 0, r.r, (short)(B->kh - 1)); SetPen(d, C_BLACK); Line(d, 0, (short)(B->kh - 1), (short)(r.r - 1), (short)(B->kh - 1));
        GetWindowText(h, t, sizeof t); schrift(d, 0); TextOut(d, 4, 1, t, -1); ps.neu.t = B->kh;
    }
    for (i = B->oben + (WORD)((ps.neu.t - B->kh) / B->g.th); i < B->n && i < B->oben + B->zeilen && (short)(B->kh + (i - B->oben) * B->g.th) < ps.neu.b; i++) bzeile(B, K, d, i, r.r);
    i = B->n - B->oben; if (i > B->zeilen) i = B->zeilen;
    weiss(d, 0, (short)(B->kh + i * B->g.th), r.r, r.b);
    grau(h, d); EndPaint(h, &ps);
}
static void bneu(HWND h, BAU FAR *B, KNOTEN FAR *K, WORD i)
{
    HDC d; RECT r; if (B->still || i < B->oben || i >= B->oben + B->zeilen || i >= B->n) return;
    GetClientRect(h, &r); if ((d = GetDC(h)) != 0) { bzeile(B, K, d, i, r.r); ReleaseDC(h, d); }
}
static void brollen(HWND h, BAU FAR *B, WORD neu)
{
    WORD m = B->n > B->zeilen ? B->n - B->zeilen : 0;
    if (neu > m) neu = m;
    if (neu == B->oben) return;
    B->oben = neu; if (B->still) return;
    InvalidateRect(h, 0, FALSE); ScrollSet(h, SB_VERT, (short)neu, (short)m, (short)B->zeilen);
}
static void bsetz(HWND h, BAU FAR *B, KNOTEN FAR *K, WORD i)   /* Auswahl */
{
    WORD a = B->cur;
    if (i >= B->n) return;
    B->cur = i; brollen(h, B, i < B->oben ? i : i >= B->oben + B->zeilen ? i - B->zeilen + 1 : B->oben);
    if (a != i) bneu(h, B, K, a);
    bneu(h, B, K, i);
}
static void bleer(BAU FAR *B, KNOTEN FAR *K, WORD i)   /* Kinder von i weg */
{
    WORD e = kende(K, B->n, i), m = e - i - 1;
    if (m) { for (; e < B->n; e++) K[e - m] = K[e]; B->n -= m; if (B->cur != NIX && B->cur > i) { if (B->cur <= i + m) B->cur = i; else B->cur -= m; } }
    K[i].fl &= ~BF_AUF;
}
static DWORD badd(HWND h, BAU FAR *B, WORD e, const BAUMKNOTEN FAR *q)   /* Knoten unter e, nur ohne Sperre auf hk rufen */
{
    KNOTEN FAR *K; KNOTEN x; WORD i, j, ende; BYTE t;
    if (!q || (e != NIX && e >= B->n)) return NIX;
    scpy(x.n, q->text, sizeof x.n); x.sym = (BYTE)q->symbol; x.fl = (BYTE)(q->flags & ~(BF_AUF | BF_SORT)); x.frei = 0;   /* Kopie: q kann im selben Block liegen */
    if (B->n >= B->cap) { if (B->cap >= KMAX || !wachse(&B->hk, (DWORD)(B->cap + 40) * sizeof(KNOTEN))) { SetLastError(RD_ERR_NOMEM); return NIX; } B->cap += 40; }
    if (!(K = (KNOTEN FAR *)MemLock(B->hk))) return NIX;
    t = x.tiefe = (BYTE)(e == NIX ? 0 : K[e].tiefe + 1); ende = e == NIX ? B->n : kende(K, B->n, e); i = ende;
    if (q->flags & BF_SORT) for (j = e == NIX ? 0 : e + 1; j < ende; j++) if (K[j].tiefe == t && vgl(K[j].n, x.n) > 0) { i = j; break; }
    for (j = B->n; j > i; j--) K[j] = K[j - 1];
    K[i] = x; B->n++; if (e != NIX) K[e].fl = (BYTE)((K[e].fl | BF_AUF) & ~BF_LEER);
    if (B->cur == NIX) B->cur = 0; else if (B->cur >= i && B->n > 1) B->cur++;
    MemUnlock(B->hk); bneualles(h, B); return i;
}
DWORD RDEXPORT l_Baum(HWND h, WORD msg, WORD p1, DWORD p2)
{
    HMEM hb = (HMEM)GetWindowData(h, 0); BAU FAR *B; KNOTEN FAR *K = 0; DWORD rc = 0; WORD mel = NIX, i, j; short x = (short)LOWORD(p2), y = (short)HIWORD(p2), x0; BYTE t, klapp = 0; RECT r;
    if (msg == M_CREATE) {
        if (!(hb = anlegen(h, sizeof(BAU), 1))) return 0xFFFFFFFFUL;
        B = (BAU FAR *)MemLock(hb); B->cur = NIX; bmass(h, B); if (wachse(&B->hk, 40UL * sizeof(KNOTEN))) B->cap = 40; i = B->cap; MemUnlock(hb);
        return i ? 0 : 0xFFFFFFFFUL;
    }
    if (msg == M_CHAR) return 0;
    if (msg == M_BUTTONDOWN && GetFocus() != h) SetFocus(h);
    if (!hb || !(B = (BAU FAR *)MemLock(hb))) return DefWindowProc(h, msg, p1, p2);
    if (msg == M_DESTROY) { frei(B->hk); B->hk = 0; abbauen(h, &B->g); MemUnlock(hb); MemFree(hb); return 0; }
    if (msg == BA_ADD) { rc = badd(h, B, p1, (const BAUMKNOTEN FAR *)p2); MemUnlock(hb); return rc; }   /* der Block der Knoten kann umziehen */
    if (!B->hk || !(K = (KNOTEN FAR *)MemLock(B->hk))) { MemUnlock(hb); return DefWindowProc(h, msg, p1, p2); }
    switch (msg) {
    case M_PAINT: bmalen(h, B, K); break;
    case M_SIZE: bmass(h, B); bneualles(h, B); break;
    case M_SETFOCUS: case M_KILLFOCUS: B->g.fok = (BYTE)(msg == M_SETFOCUS); bneu(h, B, K, B->cur); if (B->g.fok) mel = N_FOKUS; break;
    case M_ENABLE: InvalidateRect(h, 0, FALSE); break;
    case M_WHEEL: brollen(h, B, radziel(B->oben, p1)); break;
    case M_SCROLL: brollen(h, B, rollziel(B->oben, B->zeilen, B->n, p1, p2)); break;
    case C_GETPOS: rc = MAKELONG(B->px, B->py); break;
    case C_ZEICHNEN:                              /* schachtelbar */
        if (!p1) B->still++; else if (B->still && !--B->still) { if (B->cur < B->n) { if (B->cur < B->oben) B->oben = B->cur; else if (B->cur >= B->oben + B->zeilen) B->oben = B->cur - B->zeilen + 1; } bneualles(h, B); } break;
    case BA_LEER: if (p1 == NIX) { B->n = 0; B->cur = NIX; B->oben = 0; } else if (p1 < B->n) bleer(B, K, p1); bneualles(h, B); break;
    case BA_COUNT: rc = B->n; break;
    case BA_GET: {
        BAUMKNOTEN FAR *q = (BAUMKNOTEN FAR *)p2; if (p1 >= B->n || !q) break;
        q->symbol = K[p1].sym; q->flags = K[p1].fl; q->tiefe = K[p1].tiefe; scpy(q->text, K[p1].n, sizeof q->text); rc = 1; break; }
    case BA_FLAGS: if (p1 < B->n) { t = (BYTE)(LOWORD(p2) & ~BF_AUF); t = (BYTE)((K[p1].fl & ~t) | (HIWORD(p2) & t)); if (K[p1].fl & BF_AUF) t &= ~BF_LEER; if (t != K[p1].fl) { K[p1].fl = t; bneu(h, B, K, p1); } } break;
    case BA_PARENT: rc = NIX; if (p1 < B->n && (t = K[p1].tiefe) != 0) { for (i = p1; i-- && K[i].tiefe >= t; ) ; rc = i; } break;
    case BA_FIND: case BA_KIND:                   /* Kind von p1 mit Text p2 bzw. erstes Kind */
        rc = NIX; i = p1 == NIX ? 0 : p1 + 1; if (p1 != NIX && p1 >= B->n) break;
        for (j = p1 == NIX ? B->n : kende(K, B->n, p1), t = (BYTE)(p1 == NIX ? 0 : K[p1].tiefe + 1); i < j; i++)
            if (K[i].tiefe == t && (msg == BA_KIND || !vgl(K[i].n, (LPCSTR)p2))) { rc = i; break; }
        break;
    case BA_NEXT: rc = NIX; if (p1 < B->n) { i = kende(K, B->n, p1); if (i < B->n && K[i].tiefe == K[p1].tiefe) rc = i; } break;
    case BA_GETSEL: rc = B->cur; break;
    case BA_SETSEL: bsetz(h, B, K, p1); break;
    case BA_HIT: rc = B->hit; break;
    case M_BUTTONDOWN: case M_DBLCLK:
        i = y < B->kh ? NIX : B->oben + (WORD)((y - B->kh) / B->g.th);
        if (i >= B->n || i >= B->oben + B->zeilen) break;
        if ((p1 & 0xFF) == 2) { if (msg == M_BUTTONDOWN) { bsetz(h, B, K, i); B->hit = i; B->px = x; B->py = y; mel = N_RCLICK; } break; }
        if ((p1 & 0xFF) != 1) break;
        x0 = (short)(2 + K[i].tiefe * EINR); B->hit = i;
        if (msg == M_DBLCLK || (x >= x0 && x < x0 + EINR + SYB && !(K[i].fl & BF_LEER))) { klapp = (BYTE)(K[i].fl & BF_AUF ? 2 : 1); break; }   /* +/- und Symbol klappen (20.12.2026) */
        B->px = x; B->py = y; B->zug = 1; break;   /* gewaehlt wird beim Loslassen: wer zieht, will nicht wechseln */
    case M_MOUSEMOVE: if (B->zug && zugweit(&B->zug, B->px, B->py, x, y, p1)) mel = N_ZIEHEN; break;
    case M_BUTTONUP: if (B->zug && (p1 & 0xFF) == 1 && B->hit < B->n) { bsetz(h, B, K, B->hit); mel = N_CLICKED; } B->zug = 0; break;
    case BA_ZIEHT: {
        ZIEHEN FAR *z = (ZIEHEN FAR *)p2; y = (short)(z->y - B->kh); j = y < B->g.th ? 1 : y >= (short)(B->zeilen - 1) * B->g.th ? 2 : 0;
        if (j == 1 ? !B->oben : B->oben + B->zeilen >= B->n) j = 0;
        i = y < 0 ? NIX : B->oben + (WORD)(y / B->g.th); if (i >= B->n || i >= B->oben + B->zeilen) i = NIX;
        t = (BYTE)(i != NIX && !(K[i].fl & (BF_AUF | BF_LEER)) && z->ruhe >= 1000);   /* eine Sekunde auf einem Ordner: aufklappen */
        if (z->phase == ZP_TU) { if (j) brollen(h, B, j == 1 ? B->oben - 1 : B->oben + 1); else if (t) { B->hit = i; klapp = 1; } break; }
        z->tu = j || t; if ((rc = i) == NIX) break;
        z->feld.l = (short)(3 + (K[i].tiefe + 1) * EINR + SYB); GetClientRect(h, &r); z->feld.r = r.r; z->feld.t = (short)(B->kh + (i - B->oben) * B->g.th); z->feld.b = (short)(z->feld.t + B->g.th); break; }
    case M_KEY:
        if ((HIWORD(p2) & (KS_ALT | KS_CTRL)) || !B->n) goto weiter;
        i = B->cur < B->n ? B->cur : 0; B->hit = i;
        switch (p1) {
        case K_UP: if (i) i--; break;
        case K_DOWN: i++; break;
        case K_PGUP: i = i > B->zeilen ? i - B->zeilen : 0; break;
        case K_PGDN: i += B->zeilen; break;
        case K_HOME: i = 0; break;
        case K_END: i = B->n - 1; break;
        case K_RIGHT: case '+': if (K[i].fl & BF_AUF) i++; else { klapp = 1; goto raus; } break;
        case K_LEFT: case '-': if (K[i].fl & BF_AUF) { klapp = 2; goto raus; } t = K[i].tiefe; if (t) while (i && K[i].tiefe >= t) i--; break;
        case K_ENTER: if (imdialog(h)) goto weiter; mel = N_ENTER; goto raus;
        default: goto weiter;
        }
        if (i >= B->n) i = B->n - 1;
        if (i != B->cur) { bsetz(h, B, K, i); mel = N_SELECT; }
        break;
    weiter: MemUnlock(B->hk); MemUnlock(hb); return taste_an(h, p1, p2);
    default: MemUnlock(B->hk); MemUnlock(hb); return DefWindowProc(h, msg, p1, p2);
    }
raus:
    if (klapp == 1) { if (!(K[B->hit].fl & BF_LEER)) mel = N_AUF; }   /* das Programm haengt die Kinder ein (BA_ADD) oder setzt BF_LEER */
    else if (klapp == 2) { bleer(B, K, B->hit); bneualles(h, B); mel = N_ZU; }
    MemUnlock(B->hk); MemUnlock(hb);
    if (mel != NIX) melde(h, mel);
    return rc;
}

/* ---------------- LEISTE ---------------- */
typedef struct { GEM g; WORD n, druck; BYTE feld; short fx; struct { WORD id, sym; short x; BYTE an; } k[LEMAX]; char t[128]; } LEI;   /* druck: 0 keiner, sonst Knopf + 1 */

static void knopf(LEI FAR *L, HDC d, WORD i, short hoch)
{
    RECT r; BYTE unten = (BYTE)(L->druck == i + 1);
    if (!L->k[i].sym) return;
    r.l = L->k[i].x; r.r = (short)(r.l + 26); r.t = 3; r.b = (short)(hoch - 4);
    SetPen(d, C_BLACK); Frame(d, &r); Line(d, (short)(r.l + 1), r.b, r.r, r.b); Line(d, r.r, (short)(r.t + 1), r.r, r.b);
    r.l++; r.t++; r.r--; r.b--; SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r);
    if (L->k[i].an) symb(&L->g, d, (short)(r.l + 7), (short)((r.t + r.b - L->g.th) / 2 + 1), L->k[i].sym);
    if (unten) InvertRect(d, &r);
}
static void lmalen(HWND h, LEI FAR *L)
{
    PAINT ps; HDC d = BeginPaint(h, &ps); RECT r, c; WORD i; short x = 0, y, w; LPCSTR p;
    GetClientRect(h, &c); weiss(d, 0, 0, c.r, 3); weiss(d, 0, (short)(c.b - 3), c.r, (short)(c.b - 1));
    for (i = 0; i < L->n; i++) if (L->k[i].sym) { weiss(d, x, 3, L->k[i].x, (short)(c.b - 3)); x = (short)(L->k[i].x + 27); knopf(L, d, i, c.b); weiss(d, (short)(x - 1), 3, x, 4); weiss(d, L->k[i].x, (short)(c.b - 4), (short)(L->k[i].x + 1), (short)(c.b - 3)); }
    if (!L->feld || c.r - 4 < L->fx + 8) weiss(d, x, 3, c.r, (short)(c.b - 3));
    else {
        weiss(d, x, 3, L->fx, (short)(c.b - 3)); weiss(d, (short)(c.r - 4), 3, c.r, (short)(c.b - 3));
        r.l = L->fx; r.r = (short)(c.r - 4); r.t = 3; r.b = (short)(c.b - 3); SetPen(d, C_BLACK); Frame(d, &r); r.l++; r.t++; r.r--; r.b--;
        w = (short)((r.r - r.l - 8) / L->g.cw); if (w < 0) w = 0; p = L->t; if ((short)slen(p) > w) p += slen(p) - w;   /* zu lang: das Ende zeigen */
        y = (short)((r.t + r.b - L->g.th) / 2); schrift(d, 0); TextOut(d, (short)(r.l + 4), y, p, -1);
        w = (short)(r.l + 4 + slen(p) * L->g.cw); weiss(d, r.l, r.t, (short)(r.l + 4), r.b); weiss(d, w, r.t, r.r, r.b); weiss(d, (short)(r.l + 4), r.t, w, y); weiss(d, (short)(r.l + 4), (short)(y + L->g.th), w, r.b);
    }
    SetPen(d, C_BLACK); Line(d, 0, (short)(c.b - 1), (short)(c.r - 1), (short)(c.b - 1));
    grau(h, d); EndPaint(h, &ps);
}
static void lknopf(HWND h, LEI FAR *L, WORD i) { RECT r; HDC d; if (i >= L->n) return; GetClientRect(h, &r); if ((d = GetDC(h)) != 0) { knopf(L, d, i, r.b); ReleaseDC(h, d); } }
static WORD ltreffer(LEI FAR *L, short x) { WORD i; for (i = 0; i < L->n; i++) if (L->k[i].sym && x >= L->k[i].x && x < L->k[i].x + 27) return i; return NIX; }
DWORD RDEXPORT l_Leiste(HWND h, WORD msg, WORD p1, DWORD p2)
{
    HMEM hb = (HMEM)GetWindowData(h, 0); LEI FAR *L; DWORD rc = 0; WORD i, id = 0; short x = (short)LOWORD(p2), y = (short)HIWORD(p2);
    if (msg == M_CREATE) return anlegen(h, sizeof(LEI), 0) ? 0 : 0xFFFFFFFFUL;
    if (!hb || !(L = (LEI FAR *)MemLock(hb))) return DefWindowProc(h, msg, p1, p2);
    switch (msg) {
    case M_DESTROY: abbauen(h, &L->g); MemUnlock(hb); MemFree(hb); return 0;
    case M_PAINT: lmalen(h, L); break;
    case M_SIZE: case M_ENABLE: InvalidateRect(h, 0, FALSE); break;
    case LE_KNOEPFE: {
        const LEISTENKNOPF FAR *q = (const LEISTENKNOPF FAR *)p2; x = 4;
        if (p1 > LEMAX || (p1 && !q)) break;
        for (i = 0; i < p1; i++) { L->k[i].id = q[i].id; L->k[i].sym = q[i].symbol; L->k[i].an = 1; L->k[i].x = x; x += q[i].symbol ? 30 : 8; }   /* Symbol 0: Luecke */
        L->n = p1; L->fx = (short)(x + 4); L->druck = 0; InvalidateRect(h, 0, FALSE); rc = 1; break; }
    case LE_AKTIV: for (i = 0; i < L->n; i++) if (L->k[i].id == p1 && L->k[i].sym && L->k[i].an != (BYTE)(p2 != 0)) { L->k[i].an = (BYTE)(p2 != 0); lknopf(h, L, i); } break;
    case LE_HOEHE: rc = L->g.th + 14; break;
    case C_SETTEXT: scpy(L->t, p2 ? (LPCSTR)p2 : "", sizeof L->t); L->feld = 1; { RECT r; GetClientRect(h, &r); r.l = L->fx; InvalidateRect(h, &r, FALSE); } break;
    case C_GETTEXT: if (p1 && p2) { scpy((LPSTR)p2, L->t, p1); rc = slen((LPCSTR)p2); } break;
    case M_BUTTONDOWN: case M_DBLCLK:
        if ((p1 & 0xFF) != 1 || (GetWindowData(h, WD_STIL) & WS_DISABLED)) break;
        if ((i = ltreffer(L, x)) != NIX) { if (L->k[i].an) { L->druck = i + 1; CaptureMouse(h); lknopf(h, L, i); } }
        else if (L->feld && x >= L->fx) id = (WORD)GetWindowData(h, WD_ID);
        break;
    case M_BUTTONUP:
        if (!L->druck) break;
        i = L->druck - 1; L->druck = 0; ReleaseMouse(); lknopf(h, L, i);
        { RECT r; GetClientRect(h, &r); if (ltreffer(L, x) == i && y >= 0 && y < r.b && L->k[i].an) id = L->k[i].id; }
        break;
    default: MemUnlock(hb); return DefWindowProc(h, msg, p1, p2);
    }
    MemUnlock(hb);
    if (id) { HWND p = GetParent(h); if (p) SendMessage(p, M_COMMAND, id, MAKELONG(h, N_CLICKED)); }
    return rc;
}

static void RDEXPORT l_ende(void) { }
static struct { WORD n; FARPROC f[4]; } ext = { 4, { (FARPROC)l_ende, (FARPROC)l_Tabelle, (FARPROC)l_Baum, (FARPROC)l_Leiste } };
void FAR * RDAPI RdModInit(void) { return &ext; }
