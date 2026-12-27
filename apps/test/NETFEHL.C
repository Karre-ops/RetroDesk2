/* NETFEHL.C - RDTCP gegen eine Gegenstelle, die Pakete verliert, faelscht oder schweigt (test/netzfehler.sh, test/netzfehler.py).
 * a: 100 + 1024 Bytes, die Sammelbestaetigung geht verloren.  f: 1200 Bytes, Fenster 0, Meldung "wieder offen" fehlt.
 * z: wie f, dann NetClose: der Platz muss frei werden.  v: Verbindung ruht 14 s, die Gegenstelle prueft oder will trennen.
 * d: DNS mit gefaelschten Antworten.  u: UDP mit grossem Empfangspuffer und fremdem Absender.  l: Lauscher unter SYN-Flut.
 * h: Netz mit DHCP 80 s halten. */
#include "RD2.H"
static HWND fe; static HSOCK t, li; static BYTE buf[1600]; static char art; static WORD aus, fehler, gesamt, meld, nu; static DWORD t0;
static void pruef(LPCSTR was, int ok) { DbgPrint(was); if (!ok) { fehler++; DbgPrint("NETFEHL: ^^^ FALSCH"); } }
static WORD plaetze(void) { HSOCK s[10]; WORD n = 0, i; while (n < 10 && (s[n] = NetOpen(fe, 0x0202000AUL, 9, NO_UDP)) != 0) n++; for (i = 0; i < n; i++) NetClose(s[i]); return n; }
static void warten(DWORD ms) { DWORD a = TickCount(); MSG m; while (TickCount() - a < ms) { while (PeekMessage(&m, 1)) DispatchMessage(&m); TaskYield(); } }
static BYTE bis(WORD FAR *w, WORD soll, DWORD ms) { DWORD a = TickCount(); while (*w != soll && TickCount() - a < ms) warten(50); return (BYTE)(*w == soll); }
static DWORD RDAPI proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    WORD n;
    switch (msg) {
    case M_NETSTATE: DbgHex("NETFEHL: Netz", p1); DbgHex("NETFEHL: Fehler", p2); DbgHex("NETFEHL: IP", NetLocalIP()); aus = p1 == NS_OPEN ? 1 : 9; return 0;
    case M_NETCONNECT: if (p1 == t) { meld = p2 ? 2 : 1; DbgHex("NETFEHL: verbunden, Fehler", p2); } return 0;
    case M_NETCLOSED: if (p1 == t) { meld = 3; DbgHex("NETFEHL: getrennt, Fehler", p2); } return 0;
    case M_NETACCEPT: DbgPrint("NETFEHL: angenommen"); nu++; NetClose(p1); return 0;
    case M_NETRESOLVED: DbgHex("NETFEHL: DNS Fehler", p1); DbgHex("NETFEHL: DNS Adresse", p2); meld = p1 ? 2 : 1; t0 = p2; return 0;
    case M_NETDATA: while ((n = NetRecv(p1, buf, sizeof buf)) != 0) { gesamt += n; nu++; if (art == 'u' && buf[0] != 'R') fehler++; } return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
static void auf(void) { meld = 0; t = NetOpen(fe, 0x0202000AUL, 7007, NO_TCP); pruef("NETFEHL: verbunden", bis(&meld, 1, 8000)); }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; WORD i, v;
    (void)show; while (*cmd == ' ') cmd++; art = *cmd;
    wc.name = "NetFehl"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    RegisterClass(&wc); fe = CreateWindow("NetFehl", "N", WS_NORMAL | WS_VISIBLE, 20, 20, 300, 100, 0, 1, inst);
    DbgHex("NETFEHL: NetStart", NetStart(fe));
    while (!aus) warten(100);
    if (art == 'x') { pruef("NETFEHL: vergebene Adresse nicht genommen", aus == 9); goto ende; }
    pruef("NETFEHL: Netz da", aus == 1);
    v = plaetze(); DbgHex("NETFEHL: Plaetze", v);
    if (art == 'a') {
        auf(); NetSend(t, buf, 100); NetSend(t, buf, 1024);
        pruef("NETFEHL: bleibt trotz verlorener Bestaetigung verbunden", !bis(&meld, 3, 40000UL)); NetClose(t);
    } else if (art == 'f') {
        auf(); NetSend(t, buf, 600); NetSend(t, buf, 600); warten(20000);
        pruef("NETFEHL: Fenster 0: alles angekommen, Sendepuffer wieder leer", NetSend(t, buf, 2048) == 2048); NetClose(t);
    } else if (art == 'z') {
        auf(); NetSend(t, buf, 600); NetSend(t, buf, 600); warten(3000); NetClose(t);
        for (i = 0; i < 16 && plaetze() < v; i++) warten(5000);
        DbgHex("NETFEHL: Platz frei nach 5 s x", i); pruef("NETFEHL: Platz wird wieder frei", plaetze() == v);
    } else if (art == 'v') {
        auf(); pruef("NETFEHL: 14 s Ruhe, Verbindung bleibt", !bis(&meld, 3, 14000)); NetClose(t);
    } else if (art == 'r') {
        auf(); pruef("NETFEHL: echtes RST trennt", bis(&meld, 3, 8000)); NetClose(t);
    } else if (art == 'd') {
        meld = 0; NetResolve(fe, "gut.Beispiel.de"); pruef("NETFEHL: DNS Antwort", bis(&meld, 1, 9000));
        pruef("NETFEHL: richtige Adresse trotz Faelschungen", t0 == 0x04030201UL);
    } else if (art == 'u') {
        t = NetOpen(fe, 0x0202000AUL, 7008, NO_UDP | NO_GROSS); warten(500); pruef("NETFEHL: 1473 Bytes: hoechstens 1472 gesendet", NetSend(t, buf, 1473) == 1472);
        warten(6000); DbgHex("NETFEHL: Datagramme", nu); DbgHex("NETFEHL: Bytes", gesamt);
        pruef("NETFEHL: 12 Datagramme zu 1000 Bytes, keins vom Fremden", nu == 12 && gesamt == 12000 && !fehler); NetClose(t);
    } else if (art == 'l') {
        li = NetListen(fe, 2121, 0); DbgPrint("NETFEHL: lauscht"); warten(4000); i = plaetze(); DbgHex("NETFEHL: Plaetze unter SYN-Flut", i);
        pruef("NETFEHL: SYN-Flut belegt hoechstens drei Plaetze", i + 4 >= v);
        warten(26000); pruef("NETFEHL: danach alle wieder frei", plaetze() + 1 == v); pruef("NETFEHL: echte Verbindung angenommen", nu == 1); NetClose(li);
    } else if (art == 'h') { auf(); pruef("NETFEHL: 80 s, Verbindung bleibt beim Verlaengern", !bis(&meld, 3, 80000UL)); pruef("NETFEHL: Adresse gilt", NetLocalIP() == 0x0F02000AUL); NetClose(t); }
    else if (art == 'n') { auf(); pruef("NETFEHL: Adresse zurueckgenommen: Verbindung endet", bis(&meld, 3, 80000UL)); NetClose(t); warten(4000); pruef("NETFEHL: neue Adresse", NetLocalIP() == 0x1002000AUL); }
ende:
    DbgHex("NETFEHL: Fehler", fehler); DbgPrint("NETFEHL: fertig"); return 0;
}
