/* PAPIERK.EXE - Papierkorb (Zubehoer, RD-Menue): zeigt X:\PAPIERK\PAPIERK.LST ("Name|Originalpfad" je Zeile),
 * Wiederherstellen (an den alten Ort), Loeschen (endgueltig), Leeren. Befehlszeile: Laufwerksbuchstabe, sonst C.
 * Ablegen, Wiederherstellen und Loeschen (auch ganze Ordner) macht RD2 mit FileJob (RDKOPIE.MOD), hier nur die Anzeige. */
#include "RD2.H"

#define NMAX 100
#define ZL   80
#define ID_LISTE 40
#define ID_ZURUECK 21
#define ID_WEG   22
#define ID_LEER  23
static HINST hi; static char kb[16], lst[24], z[ZL + 16]; static HMEM hm; static WORD n;
static BYTE mehr;                                 /* mehr als NMAX Eintraege: der Rest erscheint, wenn vorne etwas weg ist */

static WORD slen(LPCSTR s) { WORD k = 0; while (s[k]) k++; return k; }
static void scpy(char *d, LPCSTR s, WORD k) { while (--k && *s) *d++ = *s++; *d = 0; }
static char FAR *eintrag(WORD i) { char FAR *b = (char FAR *)MemLock(hm); return b ? b + i * ZL : 0; }
static void lesen(void)                           /* PAPIERK.LST -> Tabelle */
{
    short f; WORD k = 0, r; char c; char FAR *e;
    n = 0; mehr = 0; if ((f = FileOpen(lst, FO_READ)) < 0) return;
    if (!(e = eintrag(0))) { FileClose(f); return; }
    while (n < NMAX && (r = FileRead(f, &c, 1)) == 1) {
        if (c == '\r') continue;
        if (c == '\n') { e[n * ZL + k] = 0; if (k) n++; k = 0; continue; }
        if (k < ZL - 1) e[n * ZL + k++] = c;
    }
    if (k && n < NMAX) { e[n * ZL + k] = 0; n++; }
    mehr = (BYTE)(n == NMAX || LastError());      /* Lesefehler: Liste unvollstaendig */
    MemUnlock(hm); FileClose(f);
}
static void teile(WORD i, char *name, char *orig)  /* name = Name im Muell, orig = Originalpfad */
{
    char FAR *e = eintrag(i); WORD k = 0, j = 0;
    if (!e) { name[0] = orig[0] = 0; return; }
    while (e[k] && e[k] != '|' && j < 12) name[j++] = e[k++];
    name[j] = 0; if (e[k] == '|') k++;
    for (j = 0; e[k] && j < ZL - 1; ) orig[j++] = e[k++];
    orig[j] = 0; MemUnlock(hm);
}
static void fuellen(HWND d)
{
    HWND l = DlgItem(d, ID_LISTE); WORD i; char nm[32];
    SendMessage(l, L_CLEAR, 0, 0);
    for (i = 0; i < n; i++) { teile(i, nm, z); SendMessage(l, L_ADD, 0, (DWORD)(LPCSTR)z); }
    if (n) SendMessage(l, L_SETSEL, 0, 0);
    DbgHex("PAPIERK: Eintraege", n);
}
static BOOL auftrag(HWND d, WORD art, LPCSTR namen)
{
    FILEJOB a; a.groesse = sizeof a; a.art = art; a.flags = 0; a.ordner = kb; a.namen = namen; a.ziel[0] = 0;
    return FileJob(d, &a);                        /* pflegt auch PAPIERK.LST */
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    WORD i; char nm[16];
    if (msg == M_INITDIALOG) { fuellen(d); SetFocus(DlgItem(d, ID_LISTE)); return TRUE; }
    if (msg == M_ZIEHT) return ((ZIEHEN FAR *)p2)->liste[0] == '/' ? ZI_NEIN : ZI_NIMMT;   /* hineingezogen: in den Muell */
    if (msg == M_DROPFILES) {
        FALLDATEN FAR *f = (FALLDATEN FAR *)MemLock((HMEM)p2); static FILEJOB a;
        if (f) {
            a.groesse = sizeof a; a.art = FJ_TRASH; a.flags = FJF_FRAGE; a.ordner = f->liste; a.namen = f->liste + slen(f->liste) + 1; a.ziel[0] = 0;
            FileJob(d, &a); MemUnlock((HMEM)p2); DbgPrint("PAPIERK: hineingezogen"); lesen(); fuellen(d);
        }
        MemFree((HMEM)p2); return TRUE;
    }
    if (msg != M_COMMAND) return FALSE;
    i = (WORD)SendMessage(DlgItem(d, ID_LISTE), L_GETSEL, 0, 0);
    if (p1 == ID_ZURUECK || p1 == ID_WEG) {
        if (i >= n) return TRUE;
        teile(i, nm, z); nm[slen(nm) + 1] = 0;
        if (auftrag(d, p1 == ID_ZURUECK ? FJ_RESTORE : FJ_DELETE, nm)) { DbgPrint(p1 == ID_ZURUECK ? "PAPIERK: zurueck" : "PAPIERK: geloescht"); DbgPrint(z); }
        lesen(); fuellen(d); if (i && n) SendMessage(DlgItem(d, ID_LISTE), L_SETSEL, i < n ? i : n - 1, 0);
        return TRUE;
    }
    if (p1 == ID_LEER) {
        HMEM h; char FAR *p; WORD k, j;
        if (!n || MsgBox(d, StrGet(hi, 3), StrGet(hi, 1), MB_YESNO | MB_WARN | MB_DEFNO) != ID_YES) return TRUE;
        do {                                      /* je Runde bis NMAX Eintraege */
            if (!(h = MemAlloc((DWORD)n * 13 + 2, MEM_MOVABLE))) break;
            p = (char FAR *)MemLock(h);
            for (i = k = 0; i < n; i++) { teile(i, nm, z); for (j = 0; (p[k++] = nm[j]) != 0; j++) ; }
            p[k] = 0; i = mehr; k = auftrag(d, FJ_DELETE, p);
            MemUnlock(h); MemFree(h); lesen();
        } while (k && i && n);
        DbgPrint("PAPIERK: geleert"); fuellen(d); return TRUE;
    }
    return FALSE;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    (void)show; hi = inst;
    while (cmd && *cmd == ' ') cmd++;
    kb[0] = (char)(cmd && *cmd >= 'A' && *cmd <= 'Z' ? *cmd : cmd && *cmd >= 'a' && *cmd <= 'z' ? *cmd - 32 : 'C');
    kb[1] = ':'; kb[2] = 0; scpy(kb + 2, "\\PAPIERK\\", 12);
    scpy(lst, kb, sizeof lst); scpy(lst + slen(lst), "PAPIERK.LST", 12);
    if (!(hm = MemAlloc((DWORD)NMAX * ZL, MEM_MOVABLE))) return 1;
    lesen();
    DialogRun(inst, 10, 0, dproc, 0);
    MemFree(hm);
    return 0;
}
