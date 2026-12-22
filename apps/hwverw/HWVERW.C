/* HWVERW.C - Hardwareverwaltung (HWVERW.EXE, docs/HARDWARE.md, H4, 21.12.2026). Optionen > System > Hardware erkennen.
 * Zeigt, was RDHW.MOD aus TREIBER.LST erkennt: Grafik, Klang, Drucker, je mit Zustand (gefunden, installiert, gewaehlt).
 * Installieren kopiert den Treiber aus der Quelle (Treiberdiskette, CD, Ordner) und traegt ihn in RD2.INI ein; bei Grafik
 * startet RD2 neu und fragt danach "Behalten?" (OPTIONEN.EXE B). Modus... waehlt den Modus eines Kartentreibers
 * (16 und 32 Bit gibt es nur so). Entfernen loescht einen Treiber, der nicht gewaehlt und kein Grundtreiber ist.
 * Befehlszeile fuer Tests: "T": erkennen und alles auf COM1, "I<DATEI>": installieren, "E<DATEI>": entfernen,
 * "M<DATEI>": Modi zeigen, "S<DATEI> <WxHxB>": Modus setzen; jeweils optional " Q<quelle>" dahinter.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2DRV.H"

#define ID_QUELLE 50
#define ID_SUCHEN 51
#define ID_INST   52
#define ID_WEG    53
#define ID_MODUS  54
#define ID_ZALLE   55
#define ID_LISTE  41
#define ID_TEXT   42
#define NMAX      40
#define MMAX      16

static HINST hi; static HMOD hm; static HWSUCHE suche; static HWINST inst; static HWWEG weg; static HWMODI modi;
static HWFUND fu[NMAX]; static WORD nf, zu[NMAX], nz; static BYTE alle, test;
static KMODE km[MMAX]; static WORD nk;
static char ini[80], quelle[66], z[96], arg[16], arg2[16];

static char *kopie(char *p, LPCSTR s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *zahl(char *p, WORD n) { char t[6]; short i = 0; do t[i++] = (char)('0' + n % 10); while (n /= 10); while (i) *p++ = t[--i]; *p = 0; return p; }
static BYTE gleich(const char FAR *a, const char FAR *b) { while (*a && (*a | 32) == (*b | 32)) a++, b++; return (BYTE)(!*a && !*b); }
static char *wxh(char *p, WORD i) { p = zahl(p, km[i].w); *p++ = 'x'; p = zahl(p, km[i].h); *p++ = 'x'; return zahl(p, km[i].bpp); }
static WORD finde(const char *d) { WORD i; for (i = 0; i < nf; i++) if (gleich(fu[i].datei, d)) return i; return 0xFFFF; }

static BYTE laden(HWND d)                         /* TREIBER.LST lesen; auf Diskette um die Treiberdiskette bitten */
{
    for (;;) {
        CursorBusy(TRUE); nf = suche(quelle, fu, NMAX, 0); CursorBusy(FALSE);
        if (nf) { ProfileSetStr(ini, "Hardware", "Quelle", quelle); return 1; }
        if (test) return 0;
        if (!(quelle[1] == ':' && (quelle[0] | 32) <= 'b') || MsgBox(d, StrGet(hi, 10), StrGet(hi, 1), MB_OKCANCEL | MB_INFO) != ID_OK) {
            nf = suche(quelle, fu, NMAX, HA_GRUND); return 0; }   /* ohne Liste wenigstens die Grundtreiber (22.12.2026) */
    }
}
static void zeile(char *t, WORD i)                /* Liste: hoechstens 32 Zeichen */
{
    HWFUND *f = &fu[i];
    *t++ = (char)((f->inst & HI_GEWAEHLT) ? '*' : (f->inst & HI_DATEI) ? '+' : f->status == HS_DA ? '>' : ' ');
    *t++ = ' ';
    t = kopie(t, StrGet(hi, (WORD)(20 + (f->bereich < 7 ? f->bereich : 0)))); *t++ = ':'; *t++ = ' ';
    kopie(t, f->name);
}
static void fuellen(HWND d)
{
    HWND l = DlgItem(d, ID_LISTE); WORD i; char t[48];
    BYTE b;
    SendMessage(l, L_CLEAR, 0, 0); nz = 0;
    for (b = 1; b < 8; b++)                       /* nach Bereich, darin wie in TREIBER.LST (nach Dateiname) */
        for (i = 0; i < nf; i++)
            if (fu[i].bereich == b && (alle || fu[i].status == HS_DA || fu[i].inst || fu[i].erkennung == HE_HAND))
                { zeile(t, i); SendMessage(l, L_ADD, 0, (DWORD)(LPSTR)t); zu[nz++] = i; }
    DlgSetText(d, ID_TEXT, StrGet(hi, (WORD)(nf ? 11 : 12)));
    if (nz) SendMessage(l, L_SETSEL, 0, 0);
}
static WORD gewaehlt(HWND d) { WORD i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0); return i < nz ? zu[i] : 0xFFFF; }
static void zeige(HWND d, WORD i)                 /* Zustand des gewaehlten Eintrags */
{
    char *p = z; HWFUND *f;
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
/* Modus in km, der vorausgewaehlt wird: der eingestellte, sonst der erste mit 15 Bit (ViRGE: 3D auch im Fenster im Chip), sonst der erste */
static WORD vorwahl(void)
{
    char t[16], a[16]; WORD k, v = 0xFFFF;
    ProfileGetStr(ini, "System", "Modus", "", a, sizeof a);
    for (k = 0; k < nk; k++) { wxh(t, k); if (gleich(t, a)) return k; if (v == 0xFFFF && km[k].bpp == 15) v = k; }
    return v == 0xFFFF ? 0 : v;
}
static void installieren(HWND d, WORD i)
{
    WORD e; HWFUND *f; BYTE neu;
    if (i >= nf) return;
    f = &fu[i];
    if (!test && f->bereich == HB_GRAFIK && MsgBox(d, StrGet(hi, 6), StrGet(hi, 1), MB_OKCANCEL | MB_INFO) != ID_OK) return;
    if (!test && f->status != HS_DA && MsgBox(d, StrGet(hi, 9), StrGet(hi, 1), MB_OKCANCEL | MB_WARN) != ID_OK) return;
    neu = (BYTE)!(f->inst & HI_GEWAEHLT);
    e = inst(quelle, f);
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
    if (e) { if (!test) MsgBox(d, StrGet(hi, 7), StrGet(hi, 1), MB_OK | MB_ERROR); return; }
    if (f->bereich == HB_GRAFIK) { neustart(); return; }
    if (!test) { MsgBox(d, StrGet(hi, 8), StrGet(hi, 1), MB_OK | MB_INFO); fuellen(d); }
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
static BOOL RDCALLBACK mproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    WORD i; char t[40], *p; HWND l;
    if (msg == M_INITDIALOG) {
        l = DlgItem(d, ID_LISTE);
        for (i = 0; i < nk; i++) {
            p = zahl(t, km[i].w); *p++ = 'x'; p = zahl(p, km[i].h); p = kopie(p, ", ");
            kopie(p, StrGet(hi, (WORD)(km[i].bpp == 8 ? 3 : km[i].bpp == 15 ? 28 : km[i].bpp == 16 ? 4 : 2)));
            SendMessage(l, L_ADD, 0, (DWORD)(LPSTR)t);
        }
        if (nk) SendMessage(l, L_SETSEL, vorwahl(), 0);
        return FALSE;
    }
    if (msg != M_COMMAND) return FALSE;
    i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0);
    if ((p1 == ID_LISTE && (HIWORD(p2) == N_DBLCLK || HIWORD(p2) == N_ENTER)) || p1 == ID_OK) { modus_setzen(d, i); DialogEnd(d, ID_OK); return TRUE; }
    return FALSE;
}
static void modus(HWND d, WORD i)
{
    if (i >= nf || !gleich(fu[i].schluessel, "Karte") || !(fu[i].inst & HI_DATEI)) { if (!test) MsgBox(d, StrGet(hi, 27), StrGet(hi, 1), MB_OK | MB_INFO); return; }
    nk = modi(fu[i].datei, km, MMAX);
    if (test) { WORD k; for (k = 0; k < nk; k++) { wxh(kopie(z, "HWVERW: Modus da "), k); DbgPrint(z); } return; }
    DialogRun(hi, 11, d, mproc, 0);
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    if (msg == M_INITDIALOG) { DlgSetText(d, ID_QUELLE, quelle); { BYTE ok = laden(d); fuellen(d); if (nz) zeige(d, zu[0]); if (!ok) DlgSetText(d, ID_TEXT, StrGet(hi, 12)); } return FALSE; }
    if (msg != M_COMMAND) return FALSE;
    switch (p1) {
    case ID_LISTE: if (HIWORD(p2) == N_DBLCLK || HIWORD(p2) == N_ENTER) installieren(d, gewaehlt(d)); else zeige(d, gewaehlt(d)); return TRUE;
    case ID_SUCHEN: DlgGetText(d, ID_QUELLE, quelle, sizeof quelle); { BYTE ok = laden(d); fuellen(d); if (!ok) DlgSetText(d, ID_TEXT, StrGet(hi, 12)); } return TRUE;
    case ID_INST: installieren(d, gewaehlt(d)); return TRUE;
    case ID_WEG: entfernen(d, gewaehlt(d)); return TRUE;
    case ID_MODUS: modus(d, gewaehlt(d)); return TRUE;
    case ID_ZALLE: alle = (BYTE)!alle; DlgCheck(d, ID_ZALLE, alle); fuellen(d); return TRUE;
    }
    return FALSE;
}
static void testlauf(LPCSTR cmd)
{
    WORD i, k; char *p; BYTE op = (BYTE)(*cmd++ & 0xDF);
    for (k = 0; *cmd > ' ' && k < 15; ) arg[k++] = *cmd++;
    arg[k] = 0; while (*cmd == ' ') cmd++;
    if (op == 'S') { for (k = 0; *cmd > ' ' && k < 15; ) arg2[k++] = *cmd++; arg2[k] = 0; while (*cmd == ' ') cmd++; }
    if ((*cmd & 0xDF) == 'Q') { for (k = 0, cmd++; *cmd > ' ' && k < 65; ) quelle[k++] = *cmd++; quelle[k] = 0; }
    if (!laden(0)) { DbgPrint("HWVERW: keine Liste"); return; }
    if (op == 'T') for (i = 0; i < nf; i++) {
        p = kopie(z, "HWVERW: "); p = kopie(p, fu[i].datei); p = kopie(p, " s="); p = zahl(p, fu[i].status);
        p = kopie(p, " i="); p = zahl(p, fu[i].inst); p = kopie(p, " text="); kopie(p, fu[i].text); DbgPrint(z);
    }
    i = finde(arg);
    if (op == 'I') installieren(0, i);
    if (op == 'E') entfernen(0, i);
    if (op == 'M') modus(0, i);
    if (op == 'S') { nk = i < nf ? modi(fu[i].datei, km, MMAX) : 0; for (k = 0; k < nk; k++) { wxh(z, k); if (gleich(z, arg2)) break; } if (k < nk) modus_setzen(0, k); else DbgPrint("HWVERW: Modus fehlt"); }
    DbgPrint("HWVERW: Ende");
}
short RDAPI RdMain(HINST inst_, LPCSTR cmd, WORD show)
{
    SYSINFO si; char *p;
    (void)show; hi = inst_;
    KernInfo(&si); p = kopie(ini, si.home); if (p > ini && p[-1] != '\\') p = kopie(p, "\\"); kopie(p, "RD2.INI");
    ProfileGetStr(ini, "Hardware", "Quelle", "A:\\TREIBER", quelle, sizeof quelle);
    if (!(hm = ModLoad("RDHW.MOD"))) { MsgBox(0, StrGet(hi, 7), StrGet(hi, 1), MB_OK | MB_ERROR); return 1; }
    suche = (HWSUCHE)ModProc(hm, 1); inst = (HWINST)ModProc(hm, 2); weg = (HWWEG)ModProc(hm, 3); modi = (HWMODI)ModProc(hm, 4);
    if (cmd && *cmd > ' ') { test = 1; testlauf(cmd); }
    else DialogRun(hi, 10, 0, dproc, 0);
    ModFree(hm);
    return 0;
}
