/* LISTTEST.C - Beispiel und Test fuer TABELLE, BAUM und LEISTE (RDLISTE.MOD, API 2.6, docs/LISTEN.md).
 * Befehlszeile "P": erst eine Pruefung ueber Nachrichten (Meldungen "LISTTEST: ..." auf COM1), dann das Fenster.
 * Knoepfe: links/rechts = Cursor hoch/runter, hoch = Reihenfolge umdrehen. test/listen.sh */
#include "RD2.H"

#define ID_BAUM  2
#define ID_TAB   3
#define ID_LEISTE 4
#define ID_VOR   101
#define ID_RUECK 102
#define ID_DREH  103
static HWND hw, wt, wb, wl; static WORD zahl = 300; static BYTE dreh; static WORD fehler;

static void text(char FAR *d, WORD i)             /* "Eintrag 007\t49\t3" */
{
    static const char n[] = "Eintrag "; WORD k; char t[6]; DWORD q = (DWORD)i * i;
    for (k = 0; n[k]; k++) *d++ = n[k];
    *d++ = (char)('0' + i / 100); *d++ = (char)('0' + i / 10 % 10); *d++ = (char)('0' + i % 10); *d++ = '\t';
    k = 0; do t[k++] = (char)('0' + (WORD)(q % 10)); while ((q /= 10) != 0);
    while (k) *d++ = t[--k];
    *d++ = '\t'; *d++ = (char)('0' + i % 10); *d = 0;
}
static DWORD ta(WORD m, WORD p1, DWORD p2) { return SendMessage(wt, m, p1, p2); }
static DWORD ba(WORD m, WORD p1, DWORD p2) { return SendMessage(wb, m, p1, p2); }
static WORD knoten(WORD e, LPCSTR t, WORD fl) { BAUMKNOTEN k; WORD i; for (i = 0; (k.text[i] = t[i]) != 0; i++) ; k.symbol = SYM_ORDNER; k.flags = fl; k.tiefe = 0; return (WORD)ba(BA_ADD, e, (DWORD)(BAUMKNOTEN FAR *)&k); }
static void ok(LPCSTR was, BYTE gut) { if (gut) return; fehler++; DbgPrint(was); }
static BYTE typ(LPCSTR n, WORD t) { return (BYTE)(FileType(n, 0, 0, 0) == t); }
static void typen(void)                           /* FileType: Endungen, eigene Zuordnung in RD2.INI */
{
    char p[80]; WORD i; LPCSTR e = "\\LISTTEST.EXE";
    ok("LISTTEST: FEHLER Dateityp", typ("C:\\A.TXT\\BRIEF", SYM_DATEI) && typ("brief.txt", SYM_TEXT) && typ("/a/b.c/x.Gif", SYM_BILD) && typ("A.ZIP", SYM_ARCHIV) && typ("A.IMF", SYM_KLANG) && typ("A.HLP", SYM_HILFE)
        && typ("A.SYS", SYM_SYSTEM) && typ("A.BAT", SYM_STAPEL) && typ("A.COM", SYM_PROG) && typ("seite.jpeg", SYM_DATEI) && typ("A.C", SYM_DATEI) && typ("A.", SYM_DATEI) && typ("", SYM_DATEI) && FileType("A.TXT", FA_DIR, 0, 0) == SYM_ORDNER);
    ProfileSetStr("RD2.INI", "Dateitypen", "QQ", "NIXDA.EXE,LISTTEST.EXE");
    ok("LISTTEST: FEHLER eigener Typ", FileType("A:\\X.QQ", 0, p, sizeof p) == SYM_DATEI);
    for (i = 0; p[i]; i++) ; while (i && p[i - 1] != '\\') i--; ok("LISTTEST: FEHLER eigenes Programm", i > 3);
    for (; p[i] && p[i] == e[1]; i++) e++; ok("LISTTEST: FEHLER Programmname", !p[i] && !e[1]);
    FileType("A:\\X.EXE", 0, p, sizeof p); ok("LISTTEST: FEHLER Programm ohne Programm", !p[0]);
    ProfileSetStr("RD2.INI", "Dateitypen", "QQ", 0);
}
static void pruefen(void)
{
    BYTE b[40]; WORD i, n, a, c; BAUMKNOTEN k;
    ok("LISTTEST: FEHLER Anfang", ta(TA_COUNT, 0, 0) == 300 && ta(TA_GETCUR, 0, 0) == 0 && ta(TA_ZAHLWAHL, 0, 0) == 1);
    ta(TA_SETCUR, 10, TW_WAHL); ta(TA_SETCUR, 20, TW_BIS); ok("LISTTEST: FEHLER Bereich", ta(TA_ZAHLWAHL, 0, 0) == 11 && ta(TA_GETWAHL, 10, 0) && ta(TA_GETWAHL, 20, 0) && !ta(TA_GETWAHL, 21, 0));
    ta(TA_SETCUR, 5, TW_BIS); ok("LISTTEST: FEHLER Bereich rueckwaerts", ta(TA_ZAHLWAHL, 0, 0) == 6 && ta(TA_NEXTWAHL, 0, 0) == 5 && ta(TA_NEXTWAHL, 11, 0) == 0xFFFF);
    ta(TA_SETCUR, 299, TW_UM); ok("LISTTEST: FEHLER Umschalten", ta(TA_ZAHLWAHL, 0, 0) == 7 && ta(TA_NEXTWAHL, 11, 0) == 299);
    ta(TA_ALLE, 2, 0); ok("LISTTEST: FEHLER Umkehren", ta(TA_ZAHLWAHL, 0, 0) == 293);
    ta(TA_ALLE, 1, 0); ok("LISTTEST: FEHLER Alle", ta(TA_ZAHLWAHL, 0, 0) == 300);
    ok("LISTTEST: FEHLER Bits", ta(TA_GETBITS, sizeof b, (DWORD)(BYTE FAR *)b) == 38 && b[0] == 0xFF && b[37] == 0x0F);
    for (i = 0; i < sizeof b; i++) b[i] = 0; b[1] = 0x81; ta(TA_SETBITS, 15, (DWORD)(BYTE FAR *)b);
    ok("LISTTEST: FEHLER Bits setzen", ta(TA_ZAHLWAHL, 0, 0) == 2 && ta(TA_NEXTWAHL, 0, 0) == 8 && ta(TA_NEXTWAHL, 9, 0) == 15 && ta(TA_GETCUR, 0, 0) == 15);
    ta(TA_SETCUR, 9999, TW_WAHL); ok("LISTTEST: FEHLER Ende", ta(TA_GETCUR, 0, 0) == 299 && ta(TA_GETTOP, 0, 0) == 300 - ta(TA_ZEILEN, 0, 0));
    ta(TA_ANZAHL, 0, 0xFFFF); ok("LISTTEST: FEHLER leer", ta(TA_GETCUR, 0, 0) == 0xFFFF && !ta(TA_ZAHLWAHL, 0, 0)); ta(TA_SETCUR, 3, TW_WAHL); ta(TA_ALLE, 1, 0);
    ok("LISTTEST: FEHLER leer, Auswahl", !ta(TA_ZAHLWAHL, 0, 0));
    ta(TA_ANZAHL, 300, 0);
    n = (WORD)ba(BA_COUNT, 0, 0); ba(C_ZEICHNEN, 0, 0);   /* Baum: sortiert einhaengen, suchen, zuklappen */
    a = knoten(0xFFFF, "PROBE", 0); knoten(a, "ZWEI", BF_SORT); knoten(a, "DREI", BF_SORT | 0x40); c = knoten(a, "EINS", BF_SORT); knoten(c, "TIEF", BF_LEER);
    ok("LISTTEST: FEHLER Baum sortiert", a == n && c == n + 2 && ba(BA_COUNT, 0, 0) == n + 5 && ba(BA_FIND, a, (DWORD)(LPCSTR)"zwei") == n + 4);
    ok("LISTTEST: FEHLER Baum Wege", ba(BA_PARENT, n + 3, 0) == c && ba(BA_PARENT, a, 0) == 0xFFFF && ba(BA_KIND, a, 0) == n + 1 && ba(BA_NEXT, c, 0) == n + 4 && ba(BA_NEXT, n + 4, 0) == 0xFFFF);
    ok("LISTTEST: FEHLER Baum Merker", ba(BA_GET, n + 1, (DWORD)(BAUMKNOTEN FAR *)&k) && k.flags == 0x40 && k.tiefe == 1 && ba(BA_GET, c, (DWORD)(BAUMKNOTEN FAR *)&k) && k.flags == BF_AUF);
    ba(BA_SETSEL, n + 3, 0); ba(BA_LEER, a, 0); ok("LISTTEST: FEHLER Baum zu", ba(BA_COUNT, 0, 0) == n + 1 && ba(BA_GETSEL, 0, 0) == a);
    for (i = 0; knoten(a, "VIELE", 0) != 0xFFFF; i++) ; ok("LISTTEST: FEHLER Baum voll", i == 1200 - n - 1);
    ba(BA_LEER, 0xFFFF, 0); ok("LISTTEST: FEHLER Baum leer", ba(BA_COUNT, 0, 0) == 0 && ba(BA_GETSEL, 0, 0) == 0xFFFF);
    ba(C_ZEICHNEN, 1, 0);
    typen();
    DbgHex("LISTTEST: geprueft, Fehler", fehler);
}
static void fuellen(void) { WORD a = knoten(0xFFFF, "Obst", 0); knoten(a, "Apfel", BF_LEER); knoten(a, "Birne", BF_LEER); knoten(0xFFFF, "Gemuese", 0); ba(BA_SETSEL, 0, 0); }
static DWORD RDCALLBACK proc(HWND h, WORD msg, WORD p1, DWORD p2)
{
    RECT r; short o; TABZEILE FAR *z;
    switch (msg) {
    case M_SIZE:
        if (!wt || p1 == SIZE_MIN) break;
        GetClientRect(h, &r); o = (short)SendMessage(wl, LE_HOEHE, 0, 0);
        MoveWindow(wl, 0, 0, r.r, o, TRUE); MoveWindow(wb, 0, o, (short)(r.r / 3), (short)(r.b - o), TRUE); MoveWindow(wt, (short)(r.r / 3), o, (short)(r.r - r.r / 3), (short)(r.b - o), TRUE);
        return 0;
    case M_ZEILE: z = (TABZEILE FAR *)p2; z->symbol = z->zeile & 1 ? SYM_DATEI : SYM_PROG; text(z->text, dreh ? zahl - 1 - z->zeile : z->zeile); return 0;
    case M_COMMAND:
        switch (p1) {
        case ID_TAB:
            switch (HIWORD(p2)) {
            case N_SELECT: DbgHex("LISTTEST: gewaehlt", MAKELONG(ta(TA_GETCUR, 0, 0), ta(TA_ZAHLWAHL, 0, 0))); break;
            case N_DBLCLK: DbgHex("LISTTEST: geoeffnet", ta(TA_GETCUR, 0, 0)); break;
            case N_KOPF: DbgHex("LISTTEST: Kopf", ta(TA_KOPF, 0, 0)); break;
            }
            break;
        case ID_BAUM:
            if (HIWORD(p2) == N_AUF) { WORD i = (WORD)ba(BA_HIT, 0, 0); if (i) { knoten(i, "Kohl", BF_LEER); knoten(i, "Bohne", BF_LEER | BF_SORT); } else { knoten(i, "Apfel", BF_LEER); knoten(i, "Birne", BF_LEER); } DbgHex("LISTTEST: auf", i); }
            else if (HIWORD(p2) == N_ZU) DbgHex("LISTTEST: zu", ba(BA_HIT, 0, 0));
            break;
        case ID_LEISTE: DbgPrint("LISTTEST: Textfeld"); break;
        case ID_VOR: ta(TA_SETCUR, (WORD)ta(TA_GETCUR, 0, 0) + 1, TW_WAHL); DbgHex("LISTTEST: Knopf vor", ta(TA_GETCUR, 0, 0)); break;
        case ID_RUECK: DbgPrint("LISTTEST: Knopf zurueck"); break;
        case ID_DREH: dreh = !dreh; ta(TA_SORT, 0, dreh); ta(TA_NEU, 0xFFFF, 0); break;
        }
        return 0;
    case M_KEY:
        if (p1 == K_TAB) { SetFocus(GetFocus() == wt ? wb : wt); return 0; }
        if (p1 == K_ESC) { DestroyWindow(h); return 0; }
        break;
    case M_DESTROY: wt = 0; PostQuit(0); return 0;
    }
    return DefWindowProc(h, msg, p1, p2);
}
short RDAPI RdMain(HINST inst, LPCSTR cl, WORD show)
{
    static const TABSPALTE sp[3] = { { "Name", 0, 0, 0 }, { "Quadrat", 8, 20, TA_RECHTS }, { "E", 1, 26, 0 } };
    static const LEISTENKNOPF kn[4] = { { ID_RUECK, SYM_LINKS }, { ID_VOR, SYM_RECHTS }, { 0, 0 }, { ID_DREH, SYM_HOCH } };
    WNDCLASS wc; HDC d; short W, H; MSG m;
    (void)show;
    wc.name = "ListTest"; wc.proc = proc; wc.stil = CS_DBLCLKS; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    if (!RegisterClass(&wc)) return 1;
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); ReleaseDC(0, d);
    hw = CreateWindow("ListTest", "Listen", WS_NORMAL, (short)(W / 16), (short)(H / 10), (short)(W - W / 8), (short)(H - H / 6), 0, 0, inst);
    wl = CreateWindow(CL_LEISTE, "", WS_CHILD | WS_VISIBLE, 0, 0, 100, 20, hw, ID_LEISTE, inst);
    wb = CreateWindow(CL_BAUM, "Baum", WS_CHILD | WS_VISIBLE | WS_VSCROLL, 0, 20, 50, 50, hw, ID_BAUM, inst);
    wt = CreateWindow(CL_TABELLE, "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | TAS_SYMBOL, 50, 20, 50, 50, hw, ID_TAB, inst);
    if (!hw || !wl || !wb || !wt) { DbgHex("LISTTEST: Fenster", LastError()); return 1; }
    SendMessage(wl, LE_KNOEPFE, 4, (DWORD)(const LEISTENKNOPF FAR *)kn); SendMessage(wl, LE_AKTIV, ID_RUECK, 0); SendMessage(wl, C_SETTEXT, 0, (DWORD)(LPCSTR)"Textfeld der Leiste");
    ta(TA_SPALTEN, 3, (DWORD)(const TABSPALTE FAR *)sp); ta(TA_SORT, 0, 0); ta(TA_ANZAHL, zahl, 0);
    SendMessage(hw, M_SIZE, SIZE_NORMAL, 0); fuellen(); ShowWindow(hw, SW_SHOW); SetFocus(wt); UpdateWindow(hw);
    if (cl && cl[0] == 'P') { pruefen(); fuellen(); }
    DbgPrint("LISTTEST: bereit");
    while (GetMessage(&m)) DispatchMessage(&m);
    return 0;
}
