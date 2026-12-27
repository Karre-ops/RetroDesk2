/* RDZIP.C - ZIP-Archive ansehen, entpacken, pruefen und packen (PKZIP 2.x: gespeichert und Deflate).
 * Befehlszeile: [T] [/X | /A | /P] [Archiv] [Ziel bzw. Quelle]
 *   Archiv        oeffnen (Liste)       /X Archiv Ziel\   alles entpacken, Ende
 *   /A Archiv Q   Datei oder Ordner Q dazupacken, Ende   /P Archiv   alles pruefen (CRC), Ende
 * "T": Meldungen fuer test/rdzip.sh. Lange Namen im Archiv werden beim Entpacken zu 8.3.
 * Das Programm zeigt nur die Liste. Packen, Entpacken und Pruefen macht RD2 selbst: FileJob mit FJ_ZIP und FJ_UNZIP
 * (RDPACK.MOD, docs/DATEIJOB.md), genauso fuer Schreibtisch und Dateimanager. */
#include "RD2.H"

#define MAXE 256                                  /* so viele zeigt die Liste; FileJob kennt keine Grenze */
#define ZN   100
#define ID_LISTE 10
#define ID_STAT  11
#define CM_NEU     101
#define CM_OEFFNEN 102
#define CM_ENDE    109
#define CM_ALLE    111
#define CM_AUSWAHL 112
#define CM_DATEI   113
#define CM_ORDNER  114
#define CM_PRUEFEN 115
#define CM_MARK    116

typedef struct { char n[ZN]; BYTE meth, mk; WORD flags, zeit, datum; DWORD crc, cs, us, off; } ZE;
static HINST hi; static HWND fe, li, sl; static HMENU mn; static BYTE test, busy, offen, fragen = 1;
static char arch[80], ziel[80], tx[120];
static HMEM hze; static ZE FAR *ze; static WORD nz; static DWORD cdoff;
static HMEM hio; static BYTE FAR *io;              /* 4 KB Puffer */

static WORD slen(LPCSTR s) { WORD n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, LPCSTR s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void fcpy(char FAR *d, LPCSTR s) { while ((*d++ = *s++) != 0) ; }
static void scat(char *d, LPCSTR s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, (WORD)(n - l)); }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static void zahl(char *d, DWORD v) { char t[12]; WORD i = 0; do t[i++] = (char)('0' + v % 10); while ((v /= 10) && i < 11); while (i) *d++ = t[--i]; *d = 0; }
static void zcat(char *d, DWORD v, WORD n) { char z[12]; zahl(z, v); scat(d, z, n); }
static void pr(LPCSTR a, LPCSTR b) { if (test) { char t[120]; scpy(t, "RDZIP: ", sizeof t); scat(t, a, sizeof t); if (b) scat(t, b, sizeof t); DbgPrint(t); } }
static WORD rw(const BYTE FAR *p) { return (WORD)(p[0] | (p[1] << 8)); }
static DWORD rl(const BYTE FAR *p) { return rw(p) | ((DWORD)rw(p + 2) << 16); }
static void status(LPCSTR s) { SetWindowText(sl, s); UpdateWindow(sl); }
static void meldung(WORD id, LPCSTR a)
{
    scpy(tx, StrGet(hi, id), sizeof tx); if (a) scat(tx, a, sizeof tx);
    pr("Meldung: ", tx);
    if (!test) MsgBox(fe, tx, StrGet(hi, 1), MB_OK | MB_ERROR);
}
static void titel(void)
{
    scpy(tx, StrGet(hi, 1), sizeof tx);
    if (offen) { scat(tx, " - ", sizeof tx); scat(tx, arch, sizeof tx); }
    SetWindowText(fe, tx);
}
static void summe(void)                           /* Statuszeile: n Dateien, Bytes, gepackt */
{
    DWORD u = 0, c = 0; WORD i;
    for (i = 0; i < nz; i++) { u += ze[i].us; c += ze[i].cs; }
    tx[0] = 0; zcat(tx, nz, sizeof tx); scat(tx, StrGet(hi, 10), sizeof tx); zcat(tx, u, sizeof tx);
    scat(tx, StrGet(hi, 11), sizeof tx); zcat(tx, c, sizeof tx); scat(tx, StrGet(hi, 12), sizeof tx);
    status(offen ? tx : "");
}
static void zeile(char *t, WORD i)                /* hoechstens 32 Zeichen: [*]Name  Groesse  Quote */
{
    WORD k = 0, j, l; char z[12]; LPCSTR n = ze[i].n;
    if (ze[i].mk) t[k++] = '\xFE';
    for (j = 0; n[j] && k < 18; j++) t[k++] = n[j];
    if (n[j]) t[k - 1] = '~';
    zahl(z, ze[i].us); l = slen(z); while (k < 27 - l) t[k++] = ' '; for (j = 0; j < l; j++) t[k++] = z[j];
    t[k++] = ' ';
    { DWORD q = ze[i].us ? (ze[i].us > 0x00FFFFFFUL ? ze[i].cs / (ze[i].us / 100) : ze[i].cs * 100 / ze[i].us) : 100; if (q > 999) q = 999; zahl(z, q); }
    l = slen(z); while (l < 3) { t[k++] = ' '; l++; } for (j = 0; z[j]; j++) t[k++] = z[j];
    t[k++] = '%'; t[k] = 0;
}
static void anzeigen(WORD sel)
{
    char t[34]; WORD i;
    SendMessage(li, L_CLEAR, 0, 0);
    for (i = 0; i < nz; i++) { zeile(t, i); SendMessage(li, L_ADD, 0, (DWORD)(LPCSTR)t); }
    if (nz) SendMessage(li, L_SETSEL, sel < nz ? sel : nz - 1, 0);
    summe(); titel();
}
static BYTE speicher(void)
{
    if (!hze && (!(hze = MemAlloc((DWORD)MAXE * sizeof(ZE), MEM_MOVABLE)) || !(hio = MemAlloc(4096, MEM_MOVABLE)))) return 0;
    ze = (ZE FAR *)MemLock(hze); io = (BYTE FAR *)MemLock(hio);
    return ze && io;
}
/* ---------------- Archiv lesen ---------------- */
static WORD laden(void)                           /* 0 = ok, sonst Text-Nr. */
{
    short f; long gr_, p; WORD n, i, k, j, ne; DWORD cdgr;
    nz = 0; cdoff = 0; offen = 0;
    if ((f = FileOpen(arch, FO_READ)) < 0) return 20;
    gr_ = FileSeek(f, 0, FS_END);
    p = gr_ > 4096 ? gr_ - 4096 : 0;
    FileSeek(f, p, FS_SET); n = FileRead(f, io, 4096); if (LastError()) { FileClose(f); return 20; }
    for (k = n >= 22 ? n - 22 + 1 : 0; k-- > 0; ) if (io[k] == 'P' && io[k + 1] == 'K' && io[k + 2] == 5 && io[k + 3] == 6) break;
    if (!gr_) { FileClose(f); offen = 1; return 0; }   /* leere Datei: neues Archiv */
    if (n < 22 || k == 0xFFFF) { FileClose(f); return 21; }
    ne = rw(io + k + 10); cdgr = rl(io + k + 12); cdoff = rl(io + k + 16);
    if (cdoff + cdgr > (DWORD)gr_) { FileClose(f); return 21; }
    FileSeek(f, (long)cdoff, FS_SET);
    {   WORD bn = 0, bp = 0;                      /* gepuffert lesen */
        for (i = 0; i < ne; i++) {
            WORD ln, lx, lk;
            if (bn - bp < 46 + 255) {             /* Rest nach vorn, nachladen */
                for (j = 0; bp + j < bn; j++) io[j] = io[bp + j];
                bn = (WORD)(bn - bp); bp = 0;
                bn += k = FileRead(f, io + bn, (WORD)(4096 - bn)); if (!k && LastError()) { FileClose(f); return 20; }
            }
            if (bn - bp < 46 || rl(io + bp) != 0x02014B50UL) { FileClose(f); return 21; }
            if (nz >= MAXE) { FileClose(f); meldung(22, 0); break; }
            {   const BYTE FAR *h = io + bp; ZE FAR *e = &ze[nz];
                e->flags = rw(h + 8); e->meth = (BYTE)rw(h + 10); e->zeit = rw(h + 12); e->datum = rw(h + 14);
                e->crc = rl(h + 16); e->cs = rl(h + 20); e->us = rl(h + 24); ln = rw(h + 28); lx = rw(h + 30); lk = rw(h + 32);
                e->off = rl(h + 42); e->mk = 0;
                for (j = 0; j < ln && j < ZN - 1 && bp + 46 + j < bn; j++) e->n[j] = (char)h[46 + j];
                e->n[j] = 0;
            }
            bp += 46 + ln;
            if (bp > bn) { FileClose(f); return 21; }
            {   DWORD skip = (DWORD)lx + lk;     /* Zusatz und Kommentar ueberspringen */
                if (skip <= (DWORD)(bn - bp)) bp += (WORD)skip;
                else { skip -= bn - bp; bn = bp = 0; FileSeek(f, (long)skip, FS_CUR); }
            }
            nz++;
        }
    }
    FileClose(f);
    offen = 1;
    return 0;
}
/* ---------------- Packen und Entpacken: FileJob ---------------- */
static void oeffnen(LPCSTR n);
static WORD ordner_von(LPCSTR p, char *o, WORD n) /* Pfad teilen: o = Ordner mit \, Rueckgabe = Stelle des Namens */
{
    WORD i, k = 0; char d[RD_DIRMAX];
    for (i = slen(p); i && p[i - 1] != '\\' && p[i - 1] != ':'; i--) ;
    if (p[0] && p[1] == ':' && p[2] == '\\') { scpy(o, p, n); o[i] = 0; return i; }
    if (p[0] && p[1] == ':') k = (WORD)(gr(p[0]) - '@');
    if (!DirGet(k, d)) scpy(o, d, n); else o[0] = 0;   /* ohne Laufwerk oder Wurzel: ab dem aktuellen Ordner */
    if (p[k ? 2 : 0] == '\\') o[2] = 0; else if (o[0] && o[slen(o) - 1] != '\\') scat(o, "\\", n);
    if (i > (WORD)(k ? 2 : 0)) { WORD l = slen(o); scat(o, p + (k ? 2 : 0), n); l += i - (k ? 2 : 0); if (l < n) o[l] = 0; }
    return i;
}
static void voll(char *p, WORD n)                 /* p mit Laufwerk und Ordner */
{
    char o[80], t[14]; scpy(t, p + ordner_von(p, o, sizeof o), sizeof t); scpy(p, o, n); scat(p, t, n);
}
static WORD lauf(WORD art, WORD fl, LPCSTR ordner, LPCSTR namen, LPSTR z, WORD nr)   /* 0 = ok; nr = Text "... entpackt" */
{
    static FILEJOB a; WORD e, i;
    a.groesse = sizeof a; a.art = art; a.flags = fl | (test ? FJF_STILL | FJF_ALLE : fragen ? FJF_FRAGE : 0);
    a.ordner = ordner; a.namen = namen; scpy(a.ziel, z, sizeof a.ziel); a.attr = 0; a.fertig = 0;
    busy = 1; e = FileJob(fe, &a) ? 0 : LastError(); busy = 0;
    for (i = 0; (z[i] = a.ziel[i]) != 0; i++) ;
    if (e == RD_ERR_ABORT) { status(StrGet(hi, 40)); pr(StrGet(hi, 40), 0); return e; }
    if (e) { if (test) { char t[8]; zahl(t, e); pr("Meldung: ", t); } else if (e == RD_ERR_NOTFOUND && !a.fertig) pr("RDPACK.MOD ", "?"); }
    tx[0] = 0; zcat(tx, a.fertig, sizeof tx); scat(tx, StrGet(hi, nr), sizeof tx); if (nr == 57) scat(tx, z, sizeof tx);
    if (a.flags & FJF_REST) scat(tx, StrGet(hi, 43), sizeof tx);
    status(tx); pr(tx, 0);
    if (!test && !e && !(a.flags & FJF_REST)) MsgBox(fe, tx, StrGet(hi, 1), MB_OK | MB_INFO);
    return e;
}
static void entpacken(BYTE auswahl, BYTE nurpruefen)   /* auswahl: markierte, sonst die gewaehlte; 0 = alle */
{
    WORD i, k, sel = (WORD)SendMessage(li, L_GETSEL, 0, 0), mk = 0, g = 16; char o[80]; HMEM h; char FAR *p;
    if (!offen || !nz) return;
    for (i = 0; i < nz; i++) if (ze[i].mk) mk++;
    if (auswahl) for (i = 0; i < nz; i++) if (mk ? ze[i].mk : i == sel) g += slen(ze[i].n) + 1;   /* hoechstens 256 * 100 */
    if (!(h = MemAlloc(g, MEM_MOVABLE)) || !(p = (char FAR *)MemLock(h))) { if (h) MemFree(h); meldung(39, 0); return; }
    i = ordner_von(arch, o, sizeof o); fcpy(p, arch + i); k = slen(p) + 1;
    if (auswahl) for (i = 0; i < nz; i++) if (mk ? ze[i].mk : i == sel) { fcpy(p + k, ze[i].n); k += slen(p + k) + 1; }
    p[k] = 0;
    lauf(FJ_UNZIP, nurpruefen ? FJF_PRUEF : 0, o, p, ziel, nurpruefen ? 41 : 42);
    MemUnlock(h); MemFree(h);
}
static void neu_laden(void) { WORD n; if (laden()) nz = 0; n = nz; anzeigen(n ? n - 1 : 0); }
static void hinzu(LPCSTR q)                       /* Datei oder Ordner dazupacken */
{
    char p[80], o[80], z[80], n[16]; WORD i; BYTE f = fragen;
    if (!speicher()) { meldung(39, 0); return; }
    scpy(p, q, sizeof p); i = slen(p); if (i > 3 && p[i - 1] == '\\') p[i - 1] = 0;
    i = ordner_von(p, o, sizeof o); scpy(n, p + i, sizeof n - 1); n[slen(n) + 1] = 0;
    scpy(z, arch, sizeof z); fragen = 0; lauf(FJ_ZIP, 0, o, n, z, 57); fragen = f;
    neu_laden();
}
/* ---------------- Oberflaeche ---------------- */
static void oeffnen(LPCSTR n)
{
    WORD r;
    scpy(arch, n, sizeof arch);
    for (r = 0; arch[r]; r++) arch[r] = gr(arch[r]);
    voll(arch, sizeof arch);
    if (!speicher()) { meldung(39, 0); return; }
    r = laden();
    if (r) { meldung(r, arch); nz = 0; offen = 0; }
    else pr("geladen ", arch);
    anzeigen(0);
    if (test) { char z[12]; zahl(z, nz); pr("Eintraege ", z); }
}
static void dialog(BYTE neu)
{
    FILEDLG d; char p[80];
    scpy(p, neu ? "NEU.ZIP" : arch, sizeof p);
    d.groesse = sizeof d; d.flags = neu ? FD_SAVE | FD_ASKOVER : FD_OPEN | FD_MUSTEXIST;
    d.titel = StrGet(hi, neu ? 50 : 51); d.filter = StrGet(hi, 52); d.datei = p; d.len = sizeof p;
    if (!FileDialog(fe, &d)) return;
    if (neu) { short f = FileCreate(p, 0); if (f < 0) { meldung(34, p); return; } FileClose(f); }
    ziel[0] = 0;
    oeffnen(p);
}
static void gefallen(HMEM h)                      /* hineingezogen: ohne Archiv ein .ZIP oeffnen, sonst alles dazupacken */
{
    FALLDATEN FAR *f = (FALLDATEN FAR *)MemLock(h); WORD l; BYTE m = fragen; char z[80];
    if (f && !busy) {
        l = slen(f->ziel); scpy(z, f->ziel, sizeof z);
        if (!offen && l > 4 && gr(z[l - 3]) == 'Z' && gr(z[l - 2]) == 'I' && gr(z[l - 1]) == 'P' && z[l - 4] == '.') { ziel[0] = 0; oeffnen(z); }
        else {
            if (!offen) dialog(1);
            if (offen && speicher()) { scpy(z, arch, sizeof z); fragen = 0; lauf(FJ_ZIP, 0, f->liste, f->liste + slen(f->liste) + 1, z, 57); fragen = m; neu_laden(); }
        }
    }
    if (f) MemUnlock(h);
    MemFree(h);
}
static void dazu(BYTE ordner)
{
    char p[80];
    if (!offen) { dialog(1); if (!offen) return; }
    p[0] = 0;
    if (ordner) { ordner_von(arch, p, sizeof p); if (!InputBox(fe, StrGet(hi, 53), StrGet(hi, 1), p, sizeof p - 1) || !p[0]) return; }
    else {
        FILEDLG d;
        d.groesse = sizeof d; d.flags = FD_OPEN | FD_MUSTEXIST; d.titel = StrGet(hi, 54); d.filter = StrGet(hi, 55); d.datei = p; d.len = sizeof p;
        if (!FileDialog(fe, &d)) return;
    }
    hinzu(p);
}
static void markieren(WORD i, BYTE alle)
{
    WORD k; char t[34];
    if (!nz) return;
    if (alle) { BYTE v = 0; for (k = 0; k < nz; k++) if (!ze[k].mk) v = 1; for (k = 0; k < nz; k++) ze[k].mk = v; anzeigen(i); return; }
    if (i >= nz) return;
    ze[i].mk ^= 1;
    (void)t;
    anzeigen(i + 1 < nz ? i + 1 : i);
}
static DWORD RDAPI proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    RECT r; short h;
    switch (msg) {
    case M_SIZE:
        GetClientRect(w, &r); h = 0;
        if (sl) { HDC d = GetDC(w); h = (short)(GetCaps(d, CAPS_TEXTH) + 4); ReleaseDC(w, d); MoveWindow(sl, 2, (short)(r.b - h + 2), (short)(r.r - 4), (short)(h - 4), TRUE); }
        if (li) MoveWindow(li, 0, 0, r.r, (short)(r.b - h), TRUE);
        return 0;
    case M_ACTIVATE: if (p1 && li) SetFocus(li); return 0;
    case M_SETFOCUS: if (li) SetFocus(li); return 0;
    case M_KEY:
        if (busy) return 0;
        if (p1 == 0x0F && (HIWORD(p2) & KS_CTRL)) dialog(0);
        else if (p1 == 0x0E && (HIWORD(p2) & KS_CTRL)) dialog(1);
        else if (p1 == 0x01 && (HIWORD(p2) & KS_CTRL)) markieren(0, 1);
        else if (p1 == ' ' || p1 == K_INS) markieren((WORD)SendMessage(li, L_GETSEL, 0, 0), 0);
        else if (p1 == K_F5 || p1 == K_ENTER) entpacken(1, 0);
        else if (p1 == K_ESC) PostMessage(w, M_CLOSE, 0, 0);
        else break;
        return 0;
    case M_COMMAND:
        if (busy) return 0;
        if (p1 == ID_LISTE) { if (HIWORD(p2) == N_DBLCLK || HIWORD(p2) == N_ENTER) entpacken(1, 0); return 0; }
        if (p1 == CM_NEU) dialog(1);
        else if (p1 == CM_OEFFNEN) dialog(0);
        else if (p1 == CM_ALLE) entpacken(0, 0);
        else if (p1 == CM_AUSWAHL) entpacken(1, 0);
        else if (p1 == CM_PRUEFEN) entpacken(0, 1);
        else if (p1 == CM_DATEI) dazu(0);
        else if (p1 == CM_ORDNER) dazu(1);
        else if (p1 == CM_MARK) markieren(0, 1);
        else if (p1 == CM_ENDE) PostMessage(w, M_CLOSE, 0, 0);
        if (li) SetFocus(li);
        return 0;
    case M_ZIEHT: return busy || ((ZIEHEN FAR *)p2)->liste[0] == '/' ? ZI_NEIN : ZI_SELBST;
    case M_DROPFILES: gefallen((HMEM)p2); return 0;
    case M_CLOSE: if (busy) return 0; DestroyWindow(w); return 0;
    case M_DESTROY: PostQuit(0); return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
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
    WNDCLASS wc; MSG m; HDC d; short W, H, cw, fw, fh; char a1[80], a2[80], op = 0;
    (void)show; hi = inst;
    if (!cmd) cmd = "";
    if (cmd[0] == 'T' && (cmd[1] == ' ' || !cmd[1])) { test = 1; cmd++; }
    cmd = wort(cmd, a1, sizeof a1);
    if (a1[0] == '/' && a1[1]) { op = gr(a1[1]); cmd = wort(cmd, a1, sizeof a1); }
    cmd = wort(cmd, a2, sizeof a2);
    wc.name = "RdZip"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    RegisterClass(&wc);
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); cw = TextWidth(d, "M", 1); ReleaseDC(0, d);
    fw = (short)(34 * cw + 30); if (fw > W) fw = W;
    fh = (short)(H * 2 / 3);
    fe = CreateWindow("RdZip", StrGet(inst, 1), WS_NORMAL | WS_VISIBLE, (short)((W - fw) / 2), (short)(H / 8), fw, fh, 0, 1, inst);
    if (!fe) return 1;
    mn = MenuLoad(inst, 1); MenuSet(fe, mn);
    li = CreateWindow(CL_LIST, "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_BORDER, 0, 0, 10, 10, fe, ID_LISTE, inst);
    sl = CreateWindow(CL_STATIC, "", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, fe, ID_STAT, inst);
    if (!li || !sl) { DestroyWindow(fe); return 1; }
    SendMessage(fe, M_SIZE, 0, 0);
    if (a1[0] && op == 'A') {                     /* Packen: Archiv darf fehlen (wird angelegt) */
        FINDDATA fd; WORD i;
        if (FileFindFirst(a1, FA_RDONLY | FA_ARCH, &fd) == 0) oeffnen(a1);
        else { scpy(arch, a1, sizeof arch); for (i = 0; arch[i]; i++) arch[i] = gr(arch[i]); voll(arch, sizeof arch); offen = 0; nz = 0; titel(); }
    } else if (a1[0] && op != 'N') oeffnen(a1); else titel();
    SetFocus(li);
    if (test) DbgPrint("RDZIP: bereit");
    if (op == 'X' && offen) { if (a2[0]) { scpy(ziel, a2, sizeof ziel); fragen = 0; } entpacken(0, 0); PostMessage(fe, M_CLOSE, 0, 0); }
    else if (op == 'N' && a1[0] && a2[0]) {        /* Shell: Ordner a1, Namen a2 ...: Archivname erfragen, alles packen */
        char q[128], z[80]; WORD k = 0;
        while (a2[0] && k + 14 < sizeof q) { scpy(q + k, a2, 13); k += slen(q + k) + 1; cmd = wort(cmd, a2, sizeof a2); }
        q[k] = 0; z[0] = 0; lauf(FJ_ZIP, 0, a1, q, z, 57);
        PostMessage(fe, M_CLOSE, 0, 0);
    }
    else if (op == 'P' && offen) { entpacken(0, 1); PostMessage(fe, M_CLOSE, 0, 0); }
    else if (op == 'A' && a1[0] && a2[0]) { hinzu(a2); while (*cmd) { cmd = wort(cmd, a2, sizeof a2); if (a2[0]) hinzu(a2); } PostMessage(fe, M_CLOSE, 0, 0); }
    while (GetMessage(&m)) DispatchMessage(&m);
    MenuFree(mn);
    if (hze) { MemUnlock(hze); MemFree(hze); }
    if (hio) { MemUnlock(hio); MemFree(hio); }
    if (test) DbgPrint("RDZIP: Ende");
    return 0;
}
