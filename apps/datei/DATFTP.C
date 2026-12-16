/* DATFTP.C - FTP-Teil des Dateimanagers als Modul (DATFTP.MOD), geladen erst beim Verbinden.
 * Aus apps/net/RDFTP.C uebernommen: RDTCP, Steuerverbindung zeilenweise, Daten passiv (PASV, immer an die Adresse
 * der Steuerverbindung). Server, Port, Benutzer, Kennwort aus RD2.INI [FTP].
 * Nicht verwerfbar (Flag 0): der Zustand der Verbindung liegt in den Daten des Moduls. */
#include "RD2.H"
#include "DATEI.H"

enum { F_AUS, F_NETZ, F_DNS, F_VERB, F_GRUSS, F_USER, F_PASS, F_TYPE, F_PWD, F_BEREIT, F_CWD, F_PASV, F_DATEN, F_XFER };

static HWND hw; static BYTE test, phase, z226, dzu, tlad; static WORD nw, leer, zl, rzl, sport;
static HSOCK hc, hd; static DWORD sip;
static char srv[40], user[24], pass[24], rp[128], ziel[128], zb[260], rzeile[160], cmdb[160], b[256], ini[80];
static RDTIME heute;

static WORD slen(LPCSTR s) { WORD n = 0; while (s[n]) n++; return n; }
static void scpy(LPSTR d, LPCSTR s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void scat(LPSTR d, LPCSTR s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, (WORD)(n - l)); }
static void pr(LPCSTR a, LPCSTR c) { static char t[120]; if (!test) return; scpy(t, "DATFTP: ", sizeof t); scat(t, a, sizeof t); scat(t, c, sizeof t); DbgPrint(t); }
static void melde(WORD art, WORD nr, LPCSTR t) { static FSTAND s; s.nr = nr; s.text = t; SendMessage(hw, M_FTP, art, (DWORD)(void FAR *)&s); }

/* ---------------- Verzeichniszeilen ---------------- */
static LPSTR weiter(LPSTR p) { while (*p && *p != ' ') p++; while (*p == ' ') p++; return p; }
static DWORD zahlvon(LPCSTR p) { DWORD g = 0; while (*p >= '0' && *p <= '9') g = g * 10 + (BYTE)(*p++ - '0'); return g; }
static BYTE monat(LPCSTR p)                       /* "Oct", "Okt": 1..12, 0 = unbekannt */
{
    static const char m[] = "janfebmaraprmayjunjulaugsepoctnovdecjanfebm\x84raprmaijunjulaugsepoktnovdez"; WORD i;
    for (i = 0; i < 24; i++) if ((p[0] | 0x20) == m[i * 3] && (p[1] | 0x20) == (m[i * 3 + 1] | 0x20) && (p[2] | 0x20) == m[i * 3 + 2]) return (BYTE)(i % 12 + 1);
    return 0;
}
static WORD uhr(LPCSTR p)                         /* "10:05", "10:05AM" -> DOS-Zeit */
{
    WORD h = (WORD)zahlvon(p), m; while (*p >= '0' && *p <= '9') p++;
    if (*p != ':') return 0;
    m = (WORD)zahlvon(++p); while (*p >= '0' && *p <= '9') p++;
    if ((*p | 0x20) == 'p' && h < 12) h += 12; else if ((*p | 0x20) == 'a' && h == 12) h = 0;
    return (WORD)((h & 31) << 11 | (m & 63) << 5);
}
static WORD datum(WORD j, WORD m, WORD t) { if (j < 80) j += 2000; else if (j < 100) j += 1900; return j < 1980 || !m ? 0 : (WORD)((j - 1980) << 9 | m << 5 | t); }
static void listzeile(LPSTR s)                    /* Unix "drwxr-xr-x 2 u g 4096 Okt 26 10:00 Name" oder DOS "10-26-26 10:00AM <DIR> Name" */
{
    LPSTR p = s, g = 0, d = 0, q; BYTE dir; WORD i, m, t; static FDATEI f;
    f.dat = f.zeit = 0;
    if (s[0] == 'd' || s[0] == '-' || s[0] == 'l') {
        for (i = 0; i < 8 && *p; i++) { if (i == 4) g = p; if (i == 5) d = p; p = weiter(p); }
        if (i < 8 || !*p) return;
        dir = (BYTE)(s[0] == 'd');
        if (s[0] == 'l') for (q = p; *q; q++) if (q[0] == ' ' && q[1] == '-' && q[2] == '>') { *q = 0; break; }
        m = monat(d); d = weiter(d); t = (WORD)zahlvon(d); d = weiter(d);
        for (q = d; *q >= '0' && *q <= '9'; q++) ;
        if (*q == ':') { f.zeit = uhr(d); f.dat = datum((WORD)(heute.jahr - (m > heute.monat)), m, t); }   /* ohne Jahr: die letzten zwoelf Monate */
        else f.dat = datum((WORD)zahlvon(d), m, t);
    } else if (s[0] >= '0' && s[0] <= '9') {
        m = (WORD)zahlvon(p); if (p[2] == '-' && p[5] == '-') f.dat = datum((WORD)zahlvon(p + 6), m, (WORD)zahlvon(p + 3));
        p = weiter(p); f.zeit = uhr(p); p = weiter(p); g = p; dir = (BYTE)(*p == '<'); p = weiter(p);
        if (!*p) return;
    } else return;
    if ((p[0] == '.' && !p[1]) || (p[0] == '.' && p[1] == '.' && !p[2])) return;
    for (q = p; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') return;   /* Servername mit Pfadteilen: nie annehmen (Audit 24.11.) */
    if (slen(p) >= FN) { pr("Name zu lang ", p); return; }
    f.name = p; f.attr = (BYTE)(dir ? FA_DIR : 0); f.gr = dir ? 0 : zahlvon(g);
    SendMessage(hw, M_FTP, FM_DATEI, (DWORD)(void FAR *)&f);
}

/* ---------------- Steuerverbindung ---------------- */
static void senden(LPCSTR a, LPCSTR c)
{
    scpy(cmdb, a, sizeof cmdb); if (c) { scat(cmdb, " ", sizeof cmdb); scat(cmdb, c, sizeof cmdb); }
    if (!(a[0] == 'P' && a[1] == 'A' && a[2] == 'S' && a[3] == 'S')) pr("> ", cmdb);
    scat(cmdb, "\r\n", sizeof cmdb);
    NetSend(hc, cmdb, slen(cmdb)); nw = 0; leer = 0;
}
static void trennen(WORD nr, LPCSTR t)
{
    BYTE war = phase;
    if (hd) { NetClose(hd); hd = 0; }
    if (hc) { if (phase >= F_BEREIT) NetSend(hc, "QUIT\r\n", 6); NetClose(hc); hc = 0; }
    phase = F_AUS; tlad = 0; TimerKill(hw, FT_UHR);
    pr("getrennt ", t);
    if (war != F_AUS) melde(FM_WEG, nr, t);
}
static void cwd(void) { phase = F_CWD; senden("CWD", ziel); ziel[0] = 0; }
static void liste(void) { rzl = 0; TimeGet(&heute); SendMessage(hw, M_FTP, FM_ANFANG, (DWORD)(LPCSTR)rp); phase = F_PASV; senden("PASV", 0); }
static void datenende(void)                       /* 226 da und Datenkanal zu */
{
    if (!z226 || !dzu) return;
    phase = F_BEREIT; SendMessage(hw, M_FTP, FM_LISTE, (DWORD)(LPCSTR)rp);
}
static void daten_lesen(void)
{
    WORD n, i;
    while (hd && (n = NetRecv(hd, b, sizeof b)) != 0 && n != 0xFFFF) {
        nw = 0;
        for (i = 0; i < n; i++) {
            if (b[i] == '\n') { rzeile[rzl] = 0; listzeile(rzeile); rzl = 0; }
            else if (b[i] != '\r' && rzl < sizeof rzeile - 1) rzeile[rzl++] = b[i];
        }
    }
}
static void daten_zu(void)
{
    daten_lesen(); if (!hd) return;
    if (rzl) { rzeile[rzl] = 0; listzeile(rzeile); rzl = 0; }
    NetClose(hd); hd = 0; dzu = 1; datenende();
}
static void abgelehnt(LPCSTR z) { if (hd) { NetClose(hd); hd = 0; } phase = F_BEREIT; pr("Fehler ", z); melde(FM_FEHLER, T_ABGEL, z); }
static void antwort(WORD code, LPSTR z)
{
    LPSTR p; WORD i, v[6];
    pr("< ", z);
    switch (phase) {
    case F_GRUSS: if (code != 220) break; phase = F_USER; senden("USER", user[0] ? (LPCSTR)user : (LPCSTR)"anonymous"); return;
    case F_USER:
        if (code == 230) { phase = F_TYPE; senden("TYPE", "I"); return; }
        if (code != 331) break; phase = F_PASS; senden("PASS", pass[0] ? (LPCSTR)pass : (LPCSTR)"rd2@"); return;
    case F_PASS: if (code != 230 && code != 202) break; phase = F_TYPE; senden("TYPE", "I"); return;
    case F_TYPE: if (code != 200) break; if (ziel[0]) { cwd(); return; } phase = F_PWD; senden("PWD", 0); return;
    case F_PWD:
        if (code != 257) break;
        for (p = z + 4; *p && *p != '"'; p++) ;
        rp[0] = 0;
        if (*p) { for (p++, i = 0; *p && i < sizeof rp - 1; p++) { if (*p == '"') { if (p[1] != '"') break; p++; } rp[i++] = *p; } rp[i] = 0; }
        if (rp[0] != '/') { rp[0] = '/'; rp[1] = 0; }
        liste(); return;
    case F_CWD: if (code != 250 && code != 200) { abgelehnt(z); return; } phase = F_PWD; senden("PWD", 0); return;
    case F_PASV:
        if (code != 227) { abgelehnt(z); return; }
        for (p = z + 4; *p && (*p < '0' || *p > '9'); p++) ;
        for (i = 0; i < 6; i++) { v[i] = 0; while (*p >= '0' && *p <= '9') v[i] = (WORD)(v[i] * 10 + *p++ - '0'); if (*p == ',') p++; }
        z226 = 0; dzu = 0;
        if (!(hd = NetOpen(hw, sip, (WORD)((v[4] << 8) | v[5]), NO_TCP))) { trennen(T_KEINEV, ""); return; }
        phase = F_DATEN; return;
    case F_DATEN: case F_XFER:
        if (code == 226 || code == 250) { z226 = 1; datenende(); return; }
        if (code >= 400) abgelehnt(z);
        return;
    default: return;                              /* NOOP */
    }
    trennen(T_ABGEL, z);                          /* unerwartete Antwort beim Anmelden */
}
static void steuer_daten(void)
{
    static char s[128]; WORD n, i;
    while (hc && (n = NetRecv(hc, s, sizeof s)) != 0 && n != 0xFFFF) {
        nw = 0;
        for (i = 0; i < n; i++) {
            if (s[i] == '\n') {
                zb[zl] = 0;
                if (zl >= 4 && zb[0] >= '1' && zb[0] <= '5' && zb[3] == ' ') antwort((WORD)((zb[0] - '0') * 100 + (zb[1] - '0') * 10 + zb[2] - '0'), zb);
                zl = 0; if (!hc) return;
            } else if (s[i] != '\r' && zl < sizeof zb - 1) zb[zl++] = s[i];
        }
    }
}

/* ---------------- Funktionen fuer RDDATEI ---------------- */
WORD RDEXPORT FtpStart(HWND w, LPCSTR inidatei, LPCSTR wohin, WORD t)
{
    char z[8]; WORD i;
    if (phase != F_AUS) return 1;
    hw = w; test = (BYTE)t; scpy(ini, inidatei, sizeof ini); scpy(ziel, wohin, sizeof ziel);
    ProfileGetStr(ini, "FTP", "Server", "", srv, sizeof srv);
    ProfileGetStr(ini, "FTP", "Port", "21", z, sizeof z); if (!(sport = (WORD)zahlvon(z))) sport = 21;
    ProfileGetStr(ini, "FTP", "Benutzer", "anonymous", user, sizeof user);
    ProfileGetStr(ini, "FTP", "Kennwort", "", pass, sizeof pass);
    if (!srv[0]) { melde(FM_WEG, T_KEINSRV, ""); return 2; }
    phase = F_NETZ; nw = 0; zl = 0; tlad = 0; TimerSet(w, FT_UHR, 1000); melde(FM_STAND, T_VERB, srv);
    if ((i = NetStart(w)) == 0) return 0;
    if (i == RD_ERR_NOTFOUND) {                   /* kein Paketreiber: RDNET laedt ihn, der Zeitgeber versucht NetStart erneut */
        for (i = slen(ini); i && ini[i - 1] != '\\'; i--) ;
        ini[i] = 0; scat(ini, "RDNET.EXE", sizeof ini);
        if (TaskExec(ini, "L", SW_SHOW)) { tlad = 1; return 0; }
    }
    trennen(T_KEINNETZ, "");
    return 2;
}
WORD RDEXPORT FtpMsg(HWND w, WORD msg, WORD p1, DWORD p2)
{
    if (phase == F_AUS) return 0;
    switch (msg) {
    case M_TIMER:
        if (p1 != FT_UHR) return 0;
        if (tlad && phase == F_NETZ && !NetStart(w)) { tlad = 0; nw = 0; }
        if (hd && phase == F_XFER) {              /* verlorene M_NETDATA/M_NETCLOSED (volle Warteschlange): nachsehen */
            WORD z; daten_lesen();
            if (hd && ((z = NetState(hd)) == NS_CLOSING || z == NS_CLOSED || z == NS_ERROR)) daten_zu();
        }
        if (phase == F_BEREIT && ++leer >= 60) senden("NOOP", 0);   /* Server trennen sonst untaetige Verbindungen */
        if (phase != F_AUS && phase != F_BEREIT && ++nw > (phase == F_NETZ ? (tlad ? 90 : 30) : 20)) trennen(phase == F_NETZ ? T_KEINNETZ : T_KEINEV, "");
        return 1;
    case M_NETSTATE:
        if (phase != F_NETZ) return 1;
        if (p1 != NS_OPEN) { trennen(T_KEINNETZ, ""); return 1; }
        phase = F_DNS; nw = 0; if (NetResolve(w, srv)) trennen(T_DNS, srv);
        return 1;
    case M_NETRESOLVED:
        if (phase != F_DNS) return 1;
        if (p1) { trennen(T_DNS, srv); return 1; }
        sip = p2; phase = F_VERB; nw = 0;
        if (!(hc = NetOpen(w, sip, sport, NO_TCP))) trennen(T_KEINEV, "");
        return 1;
    case M_NETCONNECT:
        if (p1 == hc && phase == F_VERB) { if (p2) { hc = 0; trennen(T_KEINEV, ""); } else { phase = F_GRUSS; nw = 0; } }
        else if (p1 == hd && phase == F_DATEN) {
            if (p2) { hd = 0; abgelehnt(""); return 1; }
            phase = F_XFER; senden("LIST", 0);
        }
        return 1;
    case M_NETDATA:
        if (hc && p1 == hc) steuer_daten(); else if (hd && p1 == hd) daten_lesen();
        return 1;
    case M_NETCLOSED:
        if (hc && p1 == hc) { steuer_daten(); if (hc) { NetClose(hc); hc = 0; trennen(T_SRVWEG, ""); } }
        else if (hd && p1 == hd) daten_zu();
        return 1;
    }
    return 0;
}
WORD RDEXPORT FtpOrdner(LPCSTR wohin)             /* Ordner wechseln und auflisten; derselbe Pfad = neu lesen */
{
    if (phase == F_AUS) return 2;
    if (phase != F_BEREIT) return 1;
    scpy(ziel, wohin, sizeof ziel); cwd();
    return 0;
}
WORD RDEXPORT FtpEnde(void) { trennen(0, ""); return 0; }

static struct { WORD n; FARPROC f[4]; } ex = { 4, { (FARPROC)FtpStart, (FARPROC)FtpMsg, (FARPROC)FtpOrdner, (FARPROC)FtpEnde } };
void FAR * RDAPI RdModInit(void) { return &ex; }
