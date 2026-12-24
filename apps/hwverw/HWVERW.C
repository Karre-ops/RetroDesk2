/* HWVERW.C - Hardwareverwaltung (HWVERW.EXE, docs/HARDWARE.md, H4, 21.12.2026). Optionen > System > Neue Hardware suchen.
 * Zeigt, was RDHW.MOD aus TREIBER.LST erkennt: Grafik, Klang, Drucker, je mit Zustand (gefunden, installiert, gewaehlt).
 * Installieren kopiert den Treiber aus der Quelle (Treiberdiskette, CD, Ordner) und traegt ihn in RD2.INI ein; bei Grafik
 * startet RD2 neu und fragt danach "Behalten?" (OPTIONEN.EXE B). Aufloesung und Farben stehen in den Optionen (24.12.2026).
 * Die Liste zeigt nur, was im Rechner steckt und einen Treiber braucht; "Alle Treiber zeigen" den Rest. Entfernen loescht einen Treiber, der nicht gewaehlt und kein Grundtreiber ist.
 * Befehlszeile fuer Tests: "T": erkennen und alles auf COM1, "I<DATEI>": installieren, "E<DATEI>": entfernen,
 * "G": PCI-Geraete und ihre Treiber, "R<DATEI>": Geraetebericht schreiben, "b<PROGRAMM>": was an 3D fehlt; "M<DATEI>": Modi zeigen, "S<DATEI> <WxHxB>": Modus setzen; jeweils optional " Q<quelle>" dahinter.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2DRV.H"

#define ID_QUELLE 50
#define ID_SUCHEN 51
#define ID_INST   52
#define ID_WEG    53
#define ID_ZALLE   55
#define ID_BERICHT 54
#define ID_LISTE  41
#define ID_TEXT   42
#define NMAX      40
#define MMAX      16
#define GMAX      32                              /* PCI-Geraete */
#define GNR       0x100                           /* zu[]: ab hier Nummern in ge[] */

static HINST hi; static HMOD hm; static HWSUCHE suche; static HWINST inst; static HWWEG weg; static HWMODI modi;
static HMOD gm; static HWGERAET FAR *ge; static WORD ng;   /* gefundene Geraete (RDGERAT.MOD), ge liegt in einem eigenen Block */
static HWFUND fu[NMAX]; static WORD nf, zu[NMAX + GMAX], nz; static BYTE alle, test, nur3d;   /* nur3d: aus der Meldung geoeffnet, keine Treiberdiskette noetig */
static KMODE km[MMAX]; static WORD nk;
static char ini[80], quelle[66], z[96], arg[16], arg2[16];

static char *kopie(char *p, LPCSTR s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *zahl(char *p, WORD n) { char t[6]; short i = 0; do t[i++] = (char)('0' + n % 10); while (n /= 10); while (i) *p++ = t[--i]; *p = 0; return p; }
static BYTE gleich(const char FAR *a, const char FAR *b) { while (*a && (*a | 32) == (*b | 32)) a++, b++; return (BYTE)(!*a && !*b); }
static char *wxh(char *p, WORD i) { p = zahl(p, km[i].w); *p++ = 'x'; p = zahl(p, km[i].h); *p++ = 'x'; return zahl(p, km[i].bpp); }
static WORD finde(const char *d) { WORD i; for (i = 0; i < nf; i++) if (gleich(fu[i].datei, d)) return i; return 0xFFFF; }

static char *hex4(char *p, WORD v) { short i; for (i = 12; i >= 0; i -= 4) *p++ = "0123456789ABCDEF"[(v >> i) & 15]; *p = 0; return p; }
static char *kennung(char *p, const HWGERAET FAR *g) { p = hex4(p, g->hst); *p++ = ':'; return hex4(p, g->ger); }
static void geraete(void)                         /* PCI-Geraete holen; ein Treiber, den die Kennung nennt, gilt als gefunden */
{
    WORD i, k;
    ng = 0; if (!gm || !ge) return;
    ng = ((GERSUCHE)ModProc(gm, 1))(quelle, ge, GMAX, sizeof *ge, 0);
    for (i = 0; i < ng; i++) for (k = 0; k < nf; k++)
        if (ge[i].status == HG_TREIBER && fu[k].status == HS_OFFEN && !ge[i].aus && gleich(fu[k].datei, ge[i].treiber)) { fu[k].status = HS_DA; if (fu[k].bereich != HB_KLANG) kennung(fu[k].text, &ge[i]); }   /* Klang: text ist SB= */
}
static BYTE laden(HWND d)                         /* TREIBER.LST lesen; auf Diskette um die Treiberdiskette bitten */
{
    if (nur3d) { nur3d = 0; return (BYTE)((nf = suche(quelle, fu, NMAX, HA_GRUND)) != 0); }   /* "Erkennen" fragt danach wie immer */
    for (;;) {
        CursorBusy(TRUE); nf = suche(quelle, fu, NMAX, 0); CursorBusy(FALSE);
        if (nf) { ProfileSetStr(ini, "Hardware", "Quelle", quelle); return 1; }
        if (test) return 0;
        if (!(quelle[1] == ':' && (quelle[0] | 32) <= 'b') || MsgBox(d, StrGet(hi, 10), StrGet(hi, 1), MB_OKCANCEL | MB_INFO) != ID_OK) {
            nf = suche(quelle, fu, NMAX, HA_GRUND); return 0; }   /* ohne Liste wenigstens die Grundtreiber (22.12.2026) */
    }
}
static BYTE lade(HWND d)                          /* Treiber und Geraete; aus der 3D-Meldung geoeffnet nur, was ohne Treiberdiskette geht */
{
    BYTE n = nur3d, ok = laden(d); if (n || (!ok && (quelle[0] | 32) <= 'b')) ng = 0; else geraete(); return ok;   /* Diskette abgelehnt: nicht noch einmal fragen */
}
static void zeile(char *t, WORD i)                /* Liste: hoechstens 32 Zeichen */
{
    HWFUND *f = &fu[i];
    *t++ = (char)((f->inst & HI_GEWAEHLT) ? '*' : (f->inst & HI_DATEI) ? '+' : f->status == HS_DA ? '>' : ' ');
    *t++ = ' ';
    t = kopie(t, StrGet(hi, (WORD)(f->bereich == HB_3D ? 29 : 20 + (f->bereich < 7 ? f->bereich : 0)))); *t++ = ':'; *t++ = ' ';
    kopie(t, f->status == HS_DA && f->text[0] && f->bereich == HB_GRAFIK ? f->text : f->name);   /* "S3 Trio64V+ 2 MB" statt der Liste aller Chips */
}
static BYTE zeigen(HWFUND *f)                     /* gehoert der Eintrag in die kurze Liste? */
{
    WORD i;
    if (alle || (f->inst & HI_GEWAEHLT)) return 1;
    if (f->status != HS_DA || ((f->flags & HF_GRUND) && f->bereich != HB_3D)) return 0;
    if (f->bereich != HB_GRAFIK || gleich(f->schluessel, "Karte")) return 1;
    for (i = 0; i < nf; i++) if (fu[i].bereich == HB_GRAFIK && fu[i].status == HS_DA && gleich(fu[i].schluessel, "Karte")) return 0;   /* Karte mit eigenem Treiber: kein EGA, VGA daneben */
    return 1;
}
static WORD klasse(WORD k)                        /* Text fuer ein Geraet: Netz, Grafik, Klang oder Geraet */
{
    k >>= 8; return k == 2 ? 25 : k == 3 ? 21 : k == 4 ? 22 : 20;
}
static void fuellen(HWND d)
{
    HWND l = DlgItem(d, ID_LISTE); WORD i; char t[48];
    BYTE b;
    SendMessage(l, L_CLEAR, 0, 0); nz = 0;
    for (b = 1; b < 8; b++)                       /* nach Bereich, darin wie in TREIBER.LST (nach Dateiname) */
        for (i = 0; i < nf; i++)
            if (fu[i].bereich == b && zeigen(&fu[i]))
                { zeile(t, i); SendMessage(l, L_ADD, 0, (DWORD)(LPSTR)t); zu[nz++] = i; }
    for (i = 0; i < ng; i++) if (ge[i].status == HG_KEIN || ge[i].status == HG_ZUNEU) {   /* gefunden, aber kein (passender) Treiber */
        char *p = kopie(t, "! "); p = kopie(p, StrGet(hi, klasse(ge[i].klasse))); p = kopie(p, ": "); kennung(p, &ge[i]);
        SendMessage(l, L_ADD, 0, (DWORD)(LPSTR)t); zu[nz++] = (WORD)(GNR + i);
    }
    DlgSetText(d, ID_TEXT, StrGet(hi, (WORD)(nf ? 11 : 12)));
    EnableWindow(DlgItem(d, ID_WEG), alle);
    if (nz) SendMessage(l, L_SETSEL, 0, 0);
}
static WORD gewaehlt(HWND d) { WORD i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0); return i < nz ? zu[i] : 0xFFFF; }
static void zeige(HWND d, WORD i)                 /* Zustand des gewaehlten Eintrags */
{
    char *p = z; HWFUND *f;
    if (i >= GNR && i < GNR + ng) { DlgSetText(d, ID_TEXT, StrGet(hi, (WORD)(ge[i - GNR].status == HG_ZUNEU ? 28 : 27))); return; }
    if (i >= nf) return;
    f = &fu[i];
    p = kopie(p, f->datei); p = kopie(p, ": ");
    p = kopie(p, StrGet(hi, (WORD)(f->status == HS_DA ? 13 : f->erkennung == HE_HAND ? 14 : f->status == HS_OFFEN ? 15 : 16)));
    if (f->text[0]) { p = kopie(p, " ("); p = kopie(p, f->text); p = kopie(p, ")"); }
    p = kopie(p, ". ");
    kopie(p, StrGet(hi, (WORD)((f->inst & HI_GEWAEHLT) ? 17 : (f->inst & HI_DATEI) ? 18 : 19)));
    DlgSetText(d, ID_TEXT, z);
}
static void neustart(void) { if (test) { DbgPrint("HWVERW: Neustart"); return; } RunDos("", "", RD_DOS_NEU); }
static void melde(const char *was, WORD e) { char *p = kopie(z, "HWVERW: "); p = kopie(p, was); p = kopie(p, " "); zahl(p, e); DbgPrint(z); }
static void installieren(HWND d, WORD i)
{
    WORD e; HWFUND *f; BYTE neu;
    if (i >= nf) { if (!test) zeige(d, i); return; }
    f = &fu[i];
    if (!test && f->bereich == HB_GRAFIK && MsgBox(d, StrGet(hi, 6), StrGet(hi, 1), MB_OKCANCEL | MB_INFO) != ID_OK) return;
    if (!test && f->status != HS_DA && MsgBox(d, StrGet(hi, 9), StrGet(hi, 1), MB_OKCANCEL | MB_WARN) != ID_OK) return;
    neu = (BYTE)!(f->inst & HI_GEWAEHLT);
    e = inst(quelle, f);
    if (!e && f->bereich == HB_3D) {               /* einen waehlen heisst: kein anderer; abgeschaltet war vielleicht alles */
        WORD k; for (k = 0; k < nf; k++) if (k != i && fu[k].bereich == HB_3D) fu[k].inst &= (BYTE)~HI_GEWAEHLT;
        if (!gleich(f->wert, "SOFT") && !ProfileGetInt(ini, "System", "Beschleunigung", 1)) ProfileSetStr(ini, "System", "Beschleunigung", "1");
    }
    if (test) melde("installiert", e);
    if (!e && neu && gleich(f->schluessel, "Karte")) {   /* neue Karte mit 15 Bit: diese Tiefe vorgeben, Aufloesung moeglichst wie bisher */
        char t[16], a[16]; WORD k, v = 0xFFFF, n;
        nk = modi(f->datei, km, MMAX); ProfileGetStr(ini, "System", "Modus", "", a, sizeof a);
        for (k = 0; k < nk; k++) if (km[k].bpp == 15) {
            wxh(t, k); for (n = 0; t[n] && t[n] == a[n]; n++) ;
            if (v == 0xFFFF || (t[n] && n > 7)) v = k;   /* gleich bis zur Farbtiefe */
        }
        if (v != 0xFFFF) { wxh(t, v); ProfileSetStr(ini, "System", "Modus", t); if (test) { kopie(kopie(z, "HWVERW: vorgewaehlt "), t); DbgPrint(z); } }
    }
    if (e) { if (!test) MsgBox(d, StrGet(hi, (WORD)(e == RD_ERR_FORMAT ? 48 : 7)), StrGet(hi, 1), MB_OK | MB_ERROR); return; }
    if (f->bereich == HB_GRAFIK) { neustart(); return; }
    if (!test) { MsgBox(d, StrGet(hi, (WORD)(f->bereich == HB_3D ? 30 : 8)), StrGet(hi, 1), MB_OK | MB_INFO); fuellen(d); }
}
static WORD bericht(LPCSTR datei) { return gm ? ((GERBERICHT)ModProc(gm, 2))(datei, quelle, 0) : RD_ERR_NOTFOUND; }
static void bericht_sichern(HWND d)               /* GERAETE.TXT im RD2-Ordner */
{
    SYSINFO si; char t[80], *p; WORD e;
    KernInfo(&si); p = kopie(t, si.home); if (p > t && p[-1] != '\\') p = kopie(p, "\\"); kopie(p, "GERAETE.TXT");
    CursorBusy(TRUE); e = bericht(t); CursorBusy(FALSE);
    p = kopie(z, StrGet(hi, (WORD)(e ? 7 : 49))); if (!e) { p = kopie(p, "\n"); kopie(p, t); }
    MsgBox(d, z, StrGet(hi, 1), e ? MB_OK | MB_ERROR : MB_OK | MB_INFO);
}
static void entfernen(HWND d, WORD i)
{
    WORD e;
    if (i >= nf) return;
    e = weg(&fu[i]);
    if (test) { melde("entfernt", e); return; }
    if (e) MsgBox(d, StrGet(hi, 5), StrGet(hi, 1), MB_OK | MB_INFO); else fuellen(d);
}
static void modus_setzen(HWND d, WORD k)          /* k: Index in km */
{
    char t[16], a[12];
    if (k >= nk) return;
    wxh(t, k);
    ProfileGetStr(ini, "System", "GrafikAlt", "", a, sizeof a);
    if (!a[0]) { ProfileGetStr(ini, "System", "Grafik", "AUTO", a, sizeof a); ProfileSetStr(ini, "System", "GrafikAlt", a);
                 ProfileGetStr(ini, "System", "Profil", "AUTO", a, sizeof a); ProfileSetStr(ini, "System", "ProfilAlt", a); }
    if (ProfileSetStr(ini, "System", "Modus", t)) { if (!test) MsgBox(d, StrGet(hi, 7), StrGet(hi, 1), MB_OK | MB_ERROR); return; }
    if (test) { kopie(kopie(z, "HWVERW: Modus "), t); DbgPrint(z); }
    neustart();
}
static void modus(WORD i)                         /* Modi eines Kartentreibers, nur Test */
{
    if (i >= nf || !gleich(fu[i].schluessel, "Karte") || !(fu[i].inst & HI_DATEI)) return;
    nk = modi(fu[i].datei, km, MMAX);
    { WORD k; for (k = 0; k < nk; k++) { wxh(kopie(z, "HWVERW: Modus da "), k); DbgPrint(z); } }
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    if (msg == M_INITDIALOG) { DlgSetText(d, ID_QUELLE, quelle); { BYTE ok = lade(d); fuellen(d); if (nz) zeige(d, zu[0]); if (!ok) DlgSetText(d, ID_TEXT, StrGet(hi, 12)); } return FALSE; }
    if (msg != M_COMMAND) return FALSE;
    switch (p1) {
    case ID_LISTE: if (HIWORD(p2) == N_DBLCLK || HIWORD(p2) == N_ENTER) installieren(d, gewaehlt(d)); else zeige(d, gewaehlt(d)); return TRUE;
    case ID_SUCHEN: DlgGetText(d, ID_QUELLE, quelle, sizeof quelle); { BYTE ok = lade(d); fuellen(d); if (!ok) DlgSetText(d, ID_TEXT, StrGet(hi, 12)); } return TRUE;
    case ID_INST: installieren(d, gewaehlt(d)); return TRUE;
    case ID_BERICHT: bericht_sichern(d); return TRUE;
    case ID_WEG: entfernen(d, gewaehlt(d)); return TRUE;
    case ID_ZALLE: alle = (BYTE)!alle; DlgCheck(d, ID_ZALLE, alle); fuellen(d); return TRUE;
    }
    return FALSE;
}
static char *mitname(char *p, LPCSTR t, LPCSTR n) { while (*t) if (t[0] == '%' && t[1] == 's') { p = kopie(p, n); t += 2; } else *p++ = *t++; *p = 0; return p; }
/* "B<Programm>": Shell und Softwareverwaltung rufen das, wenn einem Programm nur die 3D-Karte fehlt (BEDARF, docs/RD3D.md). 1 = Verwaltung oeffnen */
static BYTE bedarf3d(LPCSTR p)
{
    static char t[400]; static HWKARTE3D k; char *z1 = t; WORD m = BedarfCheck(p), e, i; LPCSTR n = p, q; BYTE erst = 1;
    for (q = p; *q; q++) if (*q == '\\' || *q == ':') n = q + 1;
    if (!(m & BD_3D)) return 0;
    e = ((HW3D)ModProc(hm, 5))((WORD)(m >> 8), &k); if (!e) return 0;
    z1 = mitname(z1, StrGet(hi, 31), n); *z1++ = '\n'; z1 = mitname(z1, StrGet(hi, (WORD)(31 + e)), k.name);
    if (e == H3_FEHLT) { for (i = 0; i < 8; i++) if (k.fehlt >> i & 1) { if (!erst) z1 = kopie(z1, ", "); z1 = kopie(z1, StrGet(hi, (WORD)(40 + i))); erst = 0; } kopie(z1, "."); }
    kopie(kopie(z, "HWVERW: 3D fehlt, Grund "), ""); { char *y = z; while (*y) y++; zahl(y, e); } DbgPrint(z); DbgPrint(t);
    if (test) return 0;
    return (BYTE)(MsgBox(0, t, StrGet(hi, 1), e == H3_AUS ? MB_YESNO | MB_WARN : MB_OK | MB_WARN) == ID_YES);
}
static void testlauf(LPCSTR cmd)
{
    WORD i, k; char *p; BYTE op = (BYTE)(*cmd++ & 0xDF);
    for (k = 0; *cmd > ' ' && k < 15; ) arg[k++] = *cmd++;
    arg[k] = 0; while (*cmd == ' ') cmd++;
    if (op == 'S') { for (k = 0; *cmd > ' ' && k < 15; ) arg2[k++] = *cmd++; arg2[k] = 0; while (*cmd == ' ') cmd++; }
    if ((*cmd & 0xDF) == 'Q') { for (k = 0, cmd++; *cmd > ' ' && k < 65; ) quelle[k++] = *cmd++; quelle[k] = 0; }
    if (!laden(0)) { DbgPrint("HWVERW: keine Liste"); nf = suche(quelle, fu, NMAX, HA_GRUND); }   /* Grundtreiber und 3D gehen auch ohne */
    if (op == 'T') for (i = 0; i < nf; i++) {
        p = kopie(z, "HWVERW: "); p = kopie(p, fu[i].datei); p = kopie(p, " s="); p = zahl(p, fu[i].status);
        p = kopie(p, " i="); p = zahl(p, fu[i].inst); p = kopie(p, " text="); kopie(p, fu[i].text); DbgPrint(z);
    }
    if (op == 'G') { geraete(); melde("Liste", LastError()); for (i = 0; i < ng; i++) {
        p = kopie(z, "HWVERW: PCI "); p = kennung(p, &ge[i]); p = kopie(p, " k="); p = hex4(p, ge[i].klasse); p = kopie(p, " s="); p = zahl(p, ge[i].status);
        p = kopie(p, " r="); p = zahl(p, ge[i].stufe); *p++ = ' '; kopie(p, ge[i].treiber); DbgPrint(z);
    } }
    if (op == 'R') melde("Bericht", bericht(arg));
    i = finde(arg);
    if (op == 'I') installieren(0, i);
    if (op == 'E') entfernen(0, i);
    if (op == 'M') modus(i);
    if (op == 'S') { nk = i < nf ? modi(fu[i].datei, km, MMAX) : 0; for (k = 0; k < nk; k++) { wxh(z, k); if (gleich(z, arg2)) break; } if (k < nk) modus_setzen(0, k); else DbgPrint("HWVERW: Modus fehlt"); }
    DbgPrint("HWVERW: Ende");
}
short RDAPI RdMain(HINST inst_, LPCSTR cmd, WORD show)
{
    SYSINFO si; char *p; HMEM gh;
    (void)show; hi = inst_;
    KernInfo(&si); p = kopie(ini, si.home); if (p > ini && p[-1] != '\\') p = kopie(p, "\\"); kopie(p, "RD2.INI");
    ProfileGetStr(ini, "Hardware", "Quelle", "A:\\TREIBER", quelle, sizeof quelle);
    if (!(hm = ModLoad("RDHW.MOD"))) { MsgBox(0, StrGet(hi, 7), StrGet(hi, 1), MB_OK | MB_ERROR); return 1; }
    gm = ModLoad("?RDGERAT.MOD"); gh = MemAlloc(GMAX * (DWORD)sizeof *ge, MEM_MOVABLE); ge = gh ? (HWGERAET FAR *)MemLock(gh) : 0;
    suche = (HWSUCHE)ModProc(hm, 1); inst = (HWINST)ModProc(hm, 2); weg = (HWWEG)ModProc(hm, 3); modi = (HWMODI)ModProc(hm, 4);
    if (cmd && (*cmd | 32) == 'b') { test = (BYTE)(*cmd == 'b');   /* b: nur auf COM1 */ if (bedarf3d(cmd + 1)) nur3d = 1, DialogRun(hi, 10, 0, dproc, 0); }
    else if (cmd && *cmd > ' ') { test = 1; testlauf(cmd); }
    else DialogRun(hi, 10, 0, dproc, 0);
    if (gh) { if (ge) MemUnlock(gh); MemFree(gh); }
    if (gm) ModFree(gm);
    ModFree(hm);
    return 0;
}
