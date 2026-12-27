/* RDZIEH.C - Dateien mit der Maus ziehen (RDZIEH.MOD, API 2.6). Eine Funktion fuer alle Programme: DragFiles (RD2API.H),
 * gerufen ueber RDCTL.MOD, das dieses Modul nur fuer das Ziehen laedt. Beschreibung: docs/ZIEHEN.md.
 * Das Fenster unter dem Zeiger wird mit M_ZIEHT gefragt. Es kann einem anderen Programm gehoeren, und RD2 stellt
 * Nachrichten ueber Programmgrenzen nur ein: die Frage steht darum in einem gemeinsamen Block (ZIEHEN), die Antwort
 * traegt DispatchMessage (RDUSER) dort ein. Das gilt auch fuer Fenster des eigenen Programms.
 * Gezogen wird mit einem unsichtbaren Fenster ueber den ganzen Schirm, das die Maus festhaelt: so gilt die eigene
 * Zeigerform ueberall (RDUSER zeigt sie nur innerhalb des Fensters).
 * Was mitwandert (RD2.INI [System] Ziehen=): 0 Hand, 1 Zeiger mit Zeichen, 2 dazu Umriss, 3 dazu das Symbol selbst.
 * Bevor jemand zeichnet, kommt alles vom Schirm. Nur was ein anderes Programm von sich aus unter das Bild malt (Uhr),
 * kann einen Rest hinterlassen, wie beim Verschieben eines Fensters. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2ORD.H"

#define OFFEN 0xFFFF                              /* Antwort steht noch aus */
#define GB 44                                     /* groesstes Bild: Symbol 32, zweiter Rahmen versetzt */
#define GH 44
#define UB (GB + 24)                              /* Arbeitsbild fuer einen Schritt bis 24 Punkte */
#define UH (GH + 24)
#define NNACH 8
typedef struct { WORD w, h, bpp, bpr; } BMPH;     /* Kopf einer Bitmap (RDGDI.C), danach die Zeilen */

static ZIEHEN FAR *z; static const ZIEHEN FAR *q; static HWND ziel, fang;
static short W, H, gb, gh, mx, my, gx, gy, sx, sy;   /* Schirm, Bild, Maus, Bild auf dem Schirm, Start */
static BYTE stufe, form, an, hell; static WORD art, zahl_; static HTASK belegt;
extern FARPROC FAR *_rd2api;
#define ENDE ((RDENDE FAR *)_rd2api[RDO_TASKENDE])
static WORD bzahl; static HMEM block;             /* Stand des Zaehlers von belegt, sein Fragenblock */
static HWND hw; static RECT hr;
static HDC ds; static HBMP bs, bm, bh, bu; static HDC ss, sm, sh, su;   /* Schirm; Symbol, Maske, Hintergrund, Arbeitsbild */
static MSG mg[NNACH], spaet; static BYTE nm, hat;   /* zurueckgestellt; spaet: Maus oder Taste, die waehrend einer Frage kam */

/* Zeiger: Pfeil mit Blatt (verschieben), mit Plus (kopieren), durchgestrichener Kreis (geht nicht). X schwarz, . weiss */
static const char * const zg[3][16] = { {
    "X               ", "XX              ", "X.X             ", "X..X            ", "X...X           ", "X....X          ", "X.....X         ", "X......X        ",
    "X...XXXXX       ", "X.X..X          ", "XX X..X XXXXXX  ", "X  X..X X....XX ", "    X..XX.....X ", "    X..XX.....X ", "     XX X.....X ", "        XXXXXXX " }, {
    "X               ", "XX              ", "X.X             ", "X..X            ", "X...X           ", "X....X          ", "X.....X         ", "X......X        ",
    "X...XXXXXXXXXXX ", "X.X..X X......X ", "XX X..XX..XX..X ", "X  X..XX..XX..X ", "    X..XXXXXXXX ", "    X..XXXXXXXX ", "     XXX..XX..X ", "       XXXXXXXX " }, {
    "    .......     ", "  ..XXXXXXX..   ", " .XXXXXXXXXXX.  ", " .XXX.....XXXX. ", ".XXX.    .XXXX. ", ".XX.    .XXXXXX.", ".XX.   .XXX..XX.", ".XX.  .XXX. .XX.",
    ".XX. .XXX.  .XX.", ".XX..XXX.   .XX.", ".XXXXXX.    .XX.", " .XXXX.    .XXX.", " .XXXX.....XXX. ", "  .XXXXXXXXXXX. ", "   ..XXXXXXX..  ", "     .......    " } };

static WORD slen(LPCSTR s) { WORD i = 0; while (s[i]) i++; return i; }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c == '/' ? '\\' : c); }
static void dbg(LPCSTR a, WORD v, LPCSTR b)       /* Testmeldung "ZIEHEN: a v b" */
{
    static char t[110]; WORD k = 0; LPCSTR p = "ZIEHEN: ";
    while (*p) t[k++] = *p++;
    while (*a) t[k++] = *a++;
    t[k++] = (char)('0' + v % 10); t[k++] = ' '; while (*b && k < sizeof t - 1) t[k++] = *b++;
    t[k] = 0; DbgPrint(t);
}
static void zeiger(BYTE f)                        /* 1 verschieben, 2 kopieren, 3 geht nicht */
{
    HMEM h; BYTE FAR *p; WORD y, x, u, o; char c;
    if (f == form) return;
    form = f;
    if (!stufe) { CursorSet(0, f == 3 ? CUR_ARROW : CUR_HAND); return; }
    if (!(h = MemAlloc(66, MEM_MOVABLE)) || !(p = (BYTE FAR *)MemLock(h))) return;
    p[0] = p[1] = (BYTE)(f == 3 ? 7 : 0);
    for (y = 0; y < 16; y++) {
        for (x = 0, u = 0xFFFF, o = 0; x < 16; x++) { c = zg[f - 1][y][x]; if (c != ' ') u &= ~(0x8000u >> x); if (c == '.') o |= 0x8000u >> x; }
        p[2 + y * 2] = (BYTE)(u >> 8); p[3 + y * 2] = (BYTE)u; p[34 + y * 2] = (BYTE)(o >> 8); p[35 + y * 2] = (BYTE)o;
    }
    MemUnlock(h); CursorSet(CUR_BLOCK, h);
}

/* ---- Was mitwandert ---- */
static short vx, vy;                              /* Versatz beim Zeichnen des Bildes (bunt: auf dem Schirm) */
static void fl(HDC d, short l, short t, short r, short b, COLOR c) { RECT e; e.l = vx + l; e.t = vy + t; e.r = vx + r; e.b = vy + b; SetBrush(d, c, PAT_SOLID); FillRect(d, &e); }
static void ra(HDC d, short l, short t, short r, short b, COLOR c) { RECT e; e.l = vx + l; e.t = vy + t; e.r = vx + r; e.b = vy + b; SetPen(d, c); Frame(d, &e); }
static char zt[7]; static WORD zl;
static void nummer(HDC d, BYTE strich)            /* Zahl der Objekte, rechts unten im Bild */
{
    short w = (short)(TextWidth(d, zt, zl) + 4), th = GetCaps(d, CAPS_TEXTH), x, y;
    if (w > gb) return;
    x = (short)(gb - w); y = (short)(gh - th - 2);
    if (strich) { fl(d, x, y, gb, gh, C_BLACK); ra(d, x, y, gb, gh, C_WHITE); SetTextColor(d, C_WHITE); }
    else { fl(d, x, y, gb, gh, C_WHITE); ra(d, x, y, gb, gh, C_BLACK); SetTextColor(d, C_BLACK); }
    SetBkMode(d, BK_TRANSPARENT); TextOut(d, (short)(vx + x + 2), (short)(vy + y + 1), zt, (short)zl);
}
static char pf[84];
static void symbol(HDC d)                         /* Symbol des ersten Namens nach links oben */
{
    short th;
    if (FileIcon(d, vx, vy, pf, q->attr, q->symbol ? 0 : FI_BLATT)) return;
    if (q->symbol) { IconDraw(d, vx, vy, q->inst, q->symbol); return; }
    th = GetCaps(d, CAPS_TEXTH);                  /* sonst das kleine auf einem Kaertchen */
    fl(d, 0, 0, 22, (short)(th + 6), C_WHITE); ra(d, 0, 0, 22, (short)(th + 6), C_BLACK);
    FileIcon(d, (short)(vx + 3), (short)(vy + 3), pf, q->attr, FI_KLEIN);
}
static BYTE bild(HBMP *b, HDC *d, WORD w, WORD h, WORD bpp, COLOR c)
{
    if (!(*b = BmpCreate(w, h, bpp)) || !(*d = BmpDC(*b))) return 0;
    fl(*d, 0, 0, (short)w, (short)h, c); return 1;
}
/* Bunte Bitmaps kennt BitBlt nur zum und vom Schirm (4, 8, 16 oder 32 Bit je Punkt). Hier von Bitmap zu Bitmap;
 * mit m nur die Punkte, die in q und m gleich sind (Symbol auf Schwarz und auf Weiss: gleich = deckend). */
static BYTE farb;
static void punkte(HBMP zb, short x, short y, HBMP qb, short ax, short ay, short w, short h, HBMP m)
{
    BMPH FAR *d = (BMPH FAR *)MemLock(zb), FAR *e = (BMPH FAR *)MemLock(qb), FAR *g = m ? (BMPH FAR *)MemLock(m) : e; short i; BYTE v, u;
    if (d && e && g) for (; h > 0; h--, y++, ay++) {
        BYTE FAR *a = (BYTE FAR *)(d + 1) + (WORD)y * d->bpr; const BYTE FAR *b = (const BYTE FAR *)(e + 1) + (WORD)ay * e->bpr, FAR *c = (const BYTE FAR *)(g + 1) + (WORD)ay * g->bpr;
        if (farb == 8) { for (i = 0; i < w; i++) if ((v = b[ax + i]) == c[ax + i]) a[x + i] = v; }
        else if (farb > 8) {                      /* 16/32 Bit (Kartentreiber): Punkt gleich, wenn alle Bytes gleich sind (22.12.2026) */
            WORD n = farb >> 3, k, o = (WORD)ax * n, t = (WORD)x * n;
            for (i = 0; i < w; i++, o += n, t += n) {
                for (k = 0; k < n && b[o + k] == c[o + k]; k++) ;
                if (k == n) for (k = 0; k < n; k++) a[t + k] = b[o + k];
            }
        }
        else for (i = 0; i < w; i++) {
            v = b[(ax + i) >> 1]; u = c[(ax + i) >> 1]; if ((ax + i) & 1) { v <<= 4; u <<= 4; }
            if ((v ^ u) & 0xF0) continue;
            v &= 0xF0; if ((x + i) & 1) a[(x + i) >> 1] = (BYTE)((a[(x + i) >> 1] & 0xF0) | (v >> 4)); else a[(x + i) >> 1] = (BYTE)((a[(x + i) >> 1] & 0x0F) | v);
        }
    }
    if (m) MemUnlock(m); MemUnlock(qb); MemUnlock(zb);
}
static void bunt(void)                            /* Symbol auf Schwarz und auf Weiss: kurz auf dem Schirm, dort wo es gleich erscheint */
{
    BMPH FAR *k = (BMPH FAR *)MemLock(bs); WORD b = k ? k->bpp & 0xFF : 0; BYTE i;
    if (k) MemUnlock(bs);
    farb = (BYTE)b; if (b != 4 && b != 8 && b != 16 && b != 32) { stufe = 2; return; }
    vx = sx + GB > W ? W - GB : sx; vy = sy + GH > H ? H - GH : sy;
    BitBlt(sh, 0, 0, GB, GH, ds, vx, vy, ROP_COPY);
    for (i = 0; i < 2; i++) {
        fl(ds, 0, 0, GB, GH, i ? C_WHITE : C_BLACK); symbol(ds); if (zahl_ > 1) nummer(ds, 0);
        BitBlt(i ? sm : ss, 0, 0, GB, GH, ds, vx, vy, ROP_COPY);
    }
    BitBlt(ds, vx, vy, GB, GH, sh, 0, 0, ROP_COPY); vx = vy = 0;
}
static void bilder(void)
{
    short ih = (short)(H > 200 ? 32 : 16), v = (short)(zahl_ > 1 ? 4 : 0); 
    gb = (short)(32 + 2 * v); gh = (short)(ih + 2 * v); if (v && H <= 200) gh = (short)(gh + 2);
    if (stufe == 3) {
        if (!bild(&bs, &ss, GB, GH, 0, C_BLACK) || !bild(&bm, &sm, GB, GH, 0, C_WHITE) || !bild(&bh, &sh, GB, GH, 0, C_BLACK) || !bild(&bu, &su, UB, UH, 0, C_BLACK)) stufe = 2;
        else if (GetCaps(ds, CAPS_BPP) > 1) bunt();
        else {
            symbol(ss); symbol(sm); if (v) { nummer(ss, 0); nummer(sm, 0); }
            SetRop(sm, ROP_XOR); BitBlt(sm, 0, 0, GB, GH, ss, 0, 0, ROP_XOR); SetRop(sm, ROP_COPY);   /* was sich unterscheidet, ist durchsichtig */
        }
    }
    if (stufe == 2) {
        if (bs) { if (ss) DCFree(ss); BmpFree(bs); bs = 0; ss = 0; }
        if (!bild(&bs, &ss, GB, GH, 1, C_BLACK)) { stufe = 1; return; }
        ra(ss, 0, 0, 32, ih, C_WHITE);
        if (v) { ra(ss, 4, 4, 36, (short)(ih + 4), C_WHITE); fl(ss, 1, 1, 31, (short)(ih - 1), C_BLACK); nummer(ss, 1); }
    }
}
static void weg_(HBMP *b, HDC *d) { if (*d) DCFree(*d); if (*b) BmpFree(*b); *b = 0; *d = 0; }
static short cw(void) { return (short)(gx + gb > W ? W - gx : gb); }   /* sichtbarer Teil */
static short ch(void) { return (short)(gy + gh > H ? H - gy : gh); }
static void aus(void)
{
    if (!an) return;
    an = 0;
    if (stufe == 2) BitBlt(ds, gx, gy, cw(), ch(), ss, 0, 0, ROP_XOR); else BitBlt(ds, gx, gy, cw(), ch(), sh, 0, 0, ROP_COPY);
}
static void auf(short x, short y)
{
    if (an || stufe < 2) return;
    gx = x; gy = y; if (gx < 0) gx = 0; if (gy < 0) gy = 0;
    if (cw() < 1 || ch() < 1) return;
    an = 1;
    if (stufe == 2) { BitBlt(ds, gx, gy, cw(), ch(), ss, 0, 0, ROP_XOR); return; }
    BitBlt(sh, 0, 0, cw(), ch(), ds, gx, gy, ROP_COPY);
    if (farb) { punkte(bu, 0, 0, bh, 0, 0, cw(), ch(), 0); punkte(bu, 0, 0, bs, 0, 0, cw(), ch(), bm); }
    else {
        BitBlt(su, 0, 0, cw(), ch(), sh, 0, 0, ROP_COPY);
        BitBlt(su, 0, 0, cw(), ch(), sm, 0, 0, ROP_AND); BitBlt(su, 0, 0, cw(), ch(), ss, 0, 0, ROP_OR);
    }
    BitBlt(ds, gx, gy, cw(), ch(), su, 0, 0, ROP_COPY);
}
static void nach(short x, short y)                /* Bild wandert; kleine Schritte in einem Zug, ohne Flackern */
{
    short l, t, r, b, ox = gx, oy = gy;
    if (x < 0) x = 0; if (y < 0) y = 0;
    if (an && x == gx && y == gy) return;
    if (!an || stufe != 3 || x - gx > UB - GB || gx - x > UB - GB || y - gy > UH - GH || gy - y > UH - GH || x + gb > W || y + gh > H || gx + gb > W || gy + gh > H) { aus(); auf(x, y); return; }
    l = x < gx ? x : gx; t = y < gy ? y : gy; r = (short)((x > gx ? x : gx) + gb - l); b = (short)((y > gy ? y : gy) + gh - t);
    BitBlt(su, 0, 0, r, b, ds, l, t, ROP_COPY);
    gx = x; gy = y; ox -= l; oy -= t; x -= l; y -= t;
    if (farb) { punkte(bu, ox, oy, bh, 0, 0, gb, gh, 0); punkte(bh, 0, 0, bu, x, y, gb, gh, 0); punkte(bu, x, y, bs, 0, 0, gb, gh, bm); }
    else {
        BitBlt(su, ox, oy, gb, gh, sh, 0, 0, ROP_COPY); BitBlt(sh, 0, 0, gb, gh, su, x, y, ROP_COPY);
        BitBlt(su, x, y, gb, gh, sm, 0, 0, ROP_AND); BitBlt(su, x, y, gb, gh, ss, 0, 0, ROP_OR);
    }
    BitBlt(ds, l, t, r, b, su, 0, 0, ROP_COPY);
}
#define BX (short)(mx + 14)                       /* Bild rechts unter dem Zeiger */
#define BY (short)(my + (H > 200 ? 14 : 8))
static void umkehr(void) { HDC d; if (IsWindow(hw) && (d = GetDC(hw)) != 0) { InvertRect(d, &hr); ReleaseDC(hw, d); } }
static void dunkel(void) { if (hell) { hell = 0; umkehr(); } }
static void allesweg(void) { aus(); dunkel(); }

/* ---- Frage und Antwort ---- */
static BYTE wie(LPCSTR a, LPCSTR b, WORD n)       /* Anfang gleich, ohne Gross/klein */
{
    while (n && gr(*a) == gr(*b)) { a++; b++; n--; }
    return (BYTE)!n;
}
static WORD regel(void)                           /* FJ_* fuer den genannten Ordner, 0 = nicht dorthin */
{
    LPCSTR o = z->liste, p, r; WORD lo = slen(o), lz = slen(z->ziel), ks = KeyState(0), a, i;
    if (lo > 1 && (o[lo - 1] == '\\' || o[lo - 1] == '/')) lo--;
    if (lz > 1 && (z->ziel[lz - 1] == '\\' || z->ziel[lz - 1] == '/')) lz--;
    a = gr(o[0]) == gr(z->ziel[0]) ? FJ_MOVE : FJ_COPY;
    if (ks & KS_CTRL) a = FJ_COPY; else if (ks & KS_SHIFT) a = FJ_MOVE;
    if (gr(o[0]) != gr(z->ziel[0]) || lz < lo || !wie(o, z->ziel, lo)) return a;
    if (lz == lo) return a == FJ_MOVE ? 0 : a;    /* schon dort; Kopie unter neuem Namen geht */
    r = z->ziel + lo; if (gr(*r) == '\\') r++; else if (lo > 1) return a;   /* "C:\AB" liegt nicht in "C:\A" */
    for (p = o + slen(o) + 1; *p; p += slen(p) + 1) {   /* in sich selbst? */
        for (i = slen(p); i && gr(p[i - 1]) == '\\'; ) i--;
        if (wie(p, r, i) && (!r[i] || gr(r[i]) == '\\')) return 0;
    }
    return a;
}
static void pruefe(void)                          /* Antwort auswerten: Zeigerform, Hervorhebung */
{
    WORD e = z->antwort; RECT r; BYTE neu;
    art = 0; if (e == OFFEN) return;
    if (!IsWindow(ziel)) e = ZI_NEIN;
    if (e == ZI_MUELL || e == ZI_NIMMT) art = z->liste[0] == '/' ? 0 : FJ_TRASH;
    else if (e == ZI_ZIEL || e == ZI_SELBST) art = z->ziel[0] ? regel() : e == ZI_SELBST ? FJ_COPY : 0;
    r = z->feld; neu = (BYTE)(art && stufe && r.r > r.l && r.b > r.t);
    if (hell && (!neu || hw != z->fenster || r.l != hr.l || r.t != hr.t || r.r != hr.r || r.b != hr.b)) { short x = gx, y = gy; BYTE a = an; aus(); dunkel(); if (a && !neu) auf(x, y); }
    if (neu && !hell) { aus(); hw = z->fenster; hr = r; hell = 1; umkehr(); }
    zeiger((BYTE)(!art ? 3 : art == FJ_COPY ? 2 : 1));
}
static void frage(WORD phase, WORD ruhe)
{
    POINT p; HWND f = WindowFromPoint(mx, my), t = f, e;
    while (t && (e = GetParent(t)) != 0) t = e;
    z->antwort = ZI_NEIN; z->phase = phase; z->ruhe = ruhe; z->tu = 0; z->ziel[0] = 0; z->feld.l = z->feld.r = z->feld.t = z->feld.b = 0; z->fenster = f; ziel = t;
    if (!t || (GetWindowData(t, WD_STIL) & WS_DISABLED)) return;   /* Menueleiste, oder dort steht ein Dialog offen */
    p.x = mx; p.y = my; ScreenToClient(f, &p); z->x = p.x; z->y = p.y;
    z->antwort = OFFEN; if (!PostMessage(t, M_ZIEHT, phase, (DWORD)z)) z->antwort = ZI_NEIN;
}
/* Nachricht, die nicht zum Ziehen gehoert: zustellen. Solche ohne Fenster gehoeren der Hauptschleife des Programms */
static void fremd(MSG FAR *m)
{
    if (!m->w) { if (nm < NNACH) mg[nm++] = *m; return; }
    if ((m->msg >= M_MOUSEMOVE && m->msg <= M_WHEEL) || m->msg == M_KEY) { if (!hat || spaet.msg == M_MOUSEMOVE) { spaet = *m; hat = 1; } return; }
    if (m->msg == M_CHAR || m->w == fang) return;
    if (m->msg != M_ZIEHT) { BYTE a = an; aus(); if (hell) { dunkel(); DispatchMessage(m); hell = 1; umkehr(); } else DispatchMessage(m); if (a) auf(BX, BY); }
    else DispatchMessage(m);
}
static BYTE warte(WORD ms)                        /* auf die Antwort, hoechstens ms; 0 = Programm soll enden */
{
    static MSG m; DWORD t = TickCount();
    while (z->antwort == OFFEN && IsWindow(ziel) && TickCount() - t < ms)
        if (PeekMessage(&m, 1)) { if (m.msg == M_QUIT) return 0; fremd(&m); } else TaskYield();
    if (z->antwort == OFFEN && !IsWindow(ziel)) z->antwort = ZI_NEIN;
    return 1;
}
static void zurueck(void)                         /* Abbruch: das Bild gleitet zum Anfang, etwa 0,2 s */
{
    short i, x = gx, y = gy; DWORD t = TickCount();
    if (stufe < 2 || !an) return;
    for (i = 1; i <= 8; i++) {
        nach((short)(x + (long)(sx - x) * i / 8), (short)(y + (long)(sy - y) * i / 8));
        while (TickCount() - t < (DWORD)i * 28) TaskYield();
    }
}

WORD RDEXPORT z_DragFiles(HWND w, ZIEHEN FAR *a)
{
    static SYSINFO si; static MSG m; static char ini[84]; HMEM h, hd; WORD i, k, ruhe = 0, r = 0; BYTE ende = 0, frisch = 1; LPCSTR p; char FAR *o; DWORD t = 0;
    if (!a || a->groesse < sizeof(ZIEHEN) || !a->liste || !a->liste[slen(a->liste) + 1]) { SetLastError(RD_ERR_HANDLE); return 0; }
    if (belegt && ENDE->zahl[belegt] != bzahl) { MemFree(block); belegt = 0; bs = bm = bh = bu = 0; ss = sm = sh = su = 0; }   /* Programm beim Ziehen beendet */
    if (belegt) { SetLastError(RD_ERR_ABORT); return 0; }
    if (!(h = MemAlloc(sizeof(ZIEHEN), MEM_MOVABLE | MEM_SHARE)) || !(z = (ZIEHEN FAR *)MemLock(h))) { if (h) MemFree(h); SetLastError(RD_ERR_NOMEM); return 0; }
    belegt = TaskSelf(); bzahl = ENDE->zahl[belegt]; block = h; q = a; *z = *a; z->quelle = w; z->antwort = ZI_NEIN; nm = hat = an = hell = form = 0; art = 0;
    KernInfo(&si); for (i = 0; si.home[i] && i < 66; i++) ini[i] = si.home[i]; if (i && ini[i - 1] != '\\') ini[i++] = '\\'; for (p = "RD2.INI"; (ini[i] = *p) != 0; p++) i++;
    i = ProfileGetInt(ini, "System", "Ziehen", -1); stufe = (BYTE)(i <= 3 ? i : si.cpu >= CPU_386 ? 3 : si.cpu >= CPU_286 ? 2 : 1);
    for (zahl_ = 0, p = a->liste + slen(a->liste) + 1; *p; p += slen(p) + 1) zahl_++;
    for (zl = 0, i = zahl_, k = 10000; k; k /= 10) if (i / k || zl || k == 1) { zt[zl++] = (char)('0' + i / k); i %= k; }
    zt[zl] = 0;
    for (i = 0, p = a->liste; *p && i < 69; ) pf[i++] = *p++;
    if (pf[0] == '/') pf[i++] = '/'; for (p = a->liste + slen(a->liste) + 1; *p && *p != '/' && i < 83; ) pf[i++] = *p++;
    pf[i] = 0;
    ds = GetDC(0); W = GetCaps(ds, CAPS_W); H = GetCaps(ds, CAPS_H);
    fang = CreateWindow(CL_STATIC, "", WS_POPUP, 0, 0, W, H, 0, 0, TaskSelf());
    if (!ds || !fang) { ende = 2; goto raus; }
    { POINT m0; CursorPos(&m0); mx = m0.x; my = m0.y; } sx = BX; sy = BY; farb = 0;
    if (stufe >= 2) bilder();
    CaptureMouse(fang); TimerSet(fang, 1, 110);
    zeiger(1); auf(sx, sy);
    while (!ende) {
        if (z->antwort == OFFEN) { if (!warte(150)) { ende = 3; break; } }
        if (hat) { m = spaet; hat = 0; } else if (!GetMessage(&m)) { ende = 3; break; }
        if (!IsWindow(w)) { ende = 2; break; }    /* die Quelle ist zu */
        if (m.w == fang && m.msg == M_TIMER) {
            ruhe += 110; if (ruhe > 60000U) ruhe = 60000U;
            if (z->antwort == OFFEN) continue;
            if (z->tu && ruhe >= 400) {           /* das Ziel will rollen oder aufklappen: dazu muss das Bild weg */
                allesweg(); frage(ZP_TU, ruhe); if (!warte(1000)) { ende = 3; break; }
                for (i = 0; i < 20 && PeekMessage(&m, 1); i++) if (m.msg == M_QUIT) { ende = 3; break; } else fremd(&m);   /* eigene Fenster zeichnen lassen */
                if (ende) break;
                frisch = 1;
            }
            if (z->antwort != OFFEN) { frage(ZP_ZIEL, ruhe); if (!warte(150)) { ende = 3; break; } pruefe(); auf(BX, BY); }
            continue;
        }
        if (m.msg == M_KEY && m.p1 == K_ESC) ende = 2;
        else if (m.msg == M_BUTTONDOWN && m.w == fang && (m.p1 & 0xFF) != 1) ende = 2;
        else if (m.w == fang && (m.msg == M_MOUSEMOVE || m.msg == M_BUTTONUP)) {
            BYTE los = (BYTE)(m.msg == M_BUTTONUP);
            if (los && (m.p1 & 0xFF) != 1) continue;
            if (!los && !(m.p1 & 1)) { ende = 2; break; }   /* Loslassen verpasst */
            if (m.pt.x != mx || m.pt.y != my) {
                ruhe = 0; mx = m.pt.x; my = m.pt.y; 
                nach(BX, BY); frisch = 1;
            }
            if (los) {                            /* am Ort des Loslassens gilt nur eine frische Antwort */
                if (!warte(1000)) { ende = 3; break; }
                if (z->antwort == OFFEN) { ende = 2; break; }
                frage(ZP_ZIEL, 0); if (!warte(1000)) { ende = 3; break; }
                pruefe(); ende = (BYTE)(art ? 1 : 2); break;
            }
        } else fremd(&m);
        if (!ende && frisch && z->antwort != OFFEN) { frisch = 0; frage(ZP_ZIEL, 0); if (!warte(150)) { ende = 3; break; } }
        if (!ende && z->antwort != OFFEN) pruefe();
        if (!ende && !an) auf(BX, BY);
    }
raus:
    if (ende == 2) { dunkel(); zurueck(); }
    allesweg();
    if (fang) { TimerKill(fang, 1); ReleaseMouse(); DestroyWindow(fang); }
    CursorSet(0, CUR_ARROW);
    weg_(&bs, &ss); weg_(&bm, &sm); weg_(&bh, &sh); weg_(&bu, &su); if (ds) ReleaseDC(0, ds); ds = 0;
    if (ende == 1) {
        if (z->antwort == ZI_SELBST || z->antwort == ZI_NIMMT) {            /* das Ziel arbeitet: eigene Kopie der Namen, es gibt sie frei */
            for (t = 0, p = a->liste; *p || p == a->liste; ) { k = slen(p) + 1; t += k; p += k; }
            t++;
            if ((hd = MemAlloc(sizeof(FALLDATEN) + t, MEM_MOVABLE | MEM_SHARE)) != 0 && (o = (char FAR *)MemLock(hd)) != 0) {
                FALLDATEN FAR *f = (FALLDATEN FAR *)o;
                f->art = art; p = z->ziel[0] ? (LPCSTR)z->ziel : (LPCSTR)pf; for (i = 0; i < 79 && p[i]; i++) f->ziel[i] = p[i]; f->ziel[i] = 0;
                for (i = 0; i < (WORD)t; i++) f->liste[i] = a->liste[i];
                MemUnlock(hd); SetActive(ziel);
                if (PostMessage(ziel, M_DROPFILES, art, hd)) r = ZI_UEBER; else MemFree(hd);
            }
        } else { r = art; for (i = 0; i < 80; i++) a->ziel[i] = z->ziel[i]; }
    }
    if (ende == 3) PostQuit(0);
    for (i = 0; i < nm; i++) PostTask(TaskSelf(), mg[i].msg, mg[i].p1, mg[i].p2);
    dbg(r ? "Ziel " : "nichts ", r == ZI_UEBER ? 9 : r, r ? (LPCSTR)z->ziel : (LPCSTR)"");
    if (z->antwort != OFFEN) { MemUnlock(h); MemFree(h); }   /* sonst schreibt ein haengendes Programm noch hinein: der Block bleibt stehen */
    belegt = 0; SetLastError(r ? 0 : RD_ERR_ABORT); return r;
}

static void RDEXPORT ende_(void) { }
static struct { WORD n; FARPROC f[2]; } ext = { 2, { (FARPROC)ende_, (FARPROC)z_DragFiles } };
void FAR * RDAPI RdModInit(void) { return &ext; }
