/* DATFTP.C - FTP-Teil des Dateimanagers als Modul (DATFTP.MOD), geladen erst beim Verbinden.
 * Aus dem frueheren RDFTP.EXE uebernommen: RDTCP, Steuerverbindung zeilenweise, Daten passiv (PASV, immer an die Adresse
 * der Steuerverbindung). Server, Port, Benutzer, Kennwort aus RD2.INI [FTP].
 * Nicht verwerfbar (Flag 0): der Zustand der Verbindung liegt in den Daten des Moduls.
 * Auftraege (FtpAuftrag, Stufe 2): Laden, Senden, Loeschen, Umhaengen samt Ordnern. Warteschlange J aus Saetzen
 * 'F' (Nummer des Ordners, Name) und 'D' (Serverpfad, lokaler Pfad). Ein Ordner haengt seinen Inhalt hinten an;
 * beim Loeschen und Verschieben kommen die Ordner zuletzt dran, rueckwaerts, also immer erst die inneren.
 * Laden schreibt nach RD2FTP.$$$ und benennt erst nach vollstaendigem Empfang um. */
#include "RD2.H"
#include "DATEI.H"

enum { F_AUS, F_NETZ, F_DNS, F_VERB, F_GRUSS, F_USER, F_PASS, F_TYPE, F_PWD, F_BEREIT, F_CWD, F_PASV, F_DATEN, F_XFER,
       F_FRAGE, F_SIZE, F_BEF, F_MKD, F_RMD, F_RNFR, F_JCWD, F_HALT, F_REST };   /* ab hier nur in Auftraegen */
enum { O_ZEIG, O_LIST, O_RETR, O_STOR };

static HWND hw; static BYTE test, phase, z226, dzu, tlad; static WORD nw, leer, zl, rzl, sport;
static HSOCK hc, hd; static DWORD sip;
static char srv[40], user[24], pass[24], rp[128], ziel[128], zb[260], rzeile[160], cmdb[160], b[256], ini[80];
static RDTIME heute;

#define JMAX 60000U
#define VOLL 0xFFFFFFFFUL                         /* Groesse unbekannt */
static BYTE op, jart, jweg, jab, jvoll, jrest, ualle, gefragt, jofen, ende_f, pumpt; static WORD jzahl, jn, jc, jp, jd, jdn;
static HMEM hj, hw4; static BYTE FAR *wb; static WORD wn, wo; static short fh = -1; static DWORD ist, soll, tz;
static char dr[128], dl[80], fr[128], fl[80], tmp[80], jnm[FN], neu[FN], jtext[128]; static WORD jnr;   /* Ordner, Datei, Zwischendatei */
static FSTAND jend;
static void naechster(void); static void stopp(WORD nr, LPCSTR t); static void jlosgeraeumt(void); static void neuer(LPCSTR n, BYTE dir);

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
    for (q = p; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') { if (op == O_LIST) jvoll = 1; return; }   /* Servername mit Pfadteilen: nie annehmen (Audit 24.11.) */
    if (slen(p) >= FN) { pr("Name zu lang ", p); if (op == O_LIST) jvoll = 1; return; }
    if (op == O_LIST) { neuer(p, dir); return; }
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
    jlosgeraeumt(); jart = 0; op = O_ZEIG;
    phase = F_AUS; tlad = 0; TimerKill(hw, FT_UHR);
    pr("getrennt ", t);
    if (war != F_AUS) melde(FM_WEG, nr, t);
}
static void cwd(void) { phase = F_CWD; senden("CWD", ziel); ziel[0] = 0; }
static void liste(void) { rzl = 0; TimeGet(&heute); SendMessage(hw, M_FTP, FM_ANFANG, (DWORD)(LPCSTR)rp); op = O_ZEIG; phase = F_PASV; senden("PASV", 0); }

/* ---------------- Auftraege ---------------- */
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static BYTE gleich(LPCSTR a, LPCSTR c) { while (*a && gr(*a) == gr(*c)) { a++; c++; } return (BYTE)(!*a && !*c); }
static BYTE da(LPCSTR p) { return (BYTE)(FileAttr(p, 0, 0) != 0xFFFF); }
static BYTE verb(LPSTR d, WORD m, LPCSTR a, char t, LPCSTR c)   /* d = a t c, das Trennzeichen nie doppelt; 0 = zu lang */
{
    WORD l = slen(a), k = slen(c); if (l + k + 2 > m) return 0;
    scpy(d, a, m); if (l && d[l - 1] != t) d[l++] = t;
    scpy(d + l, c, (WORD)(m - l)); return 1;
}
static void dosname(LPSTR d, LPCSTR s)            /* Servername -> 8.3 */
{
    static const char ger[] = "CON AUX PRN NUL COM1COM2COM3COM4LPT1LPT2LPT3"; WORD i = 0, k = 0, g; LPCSTR p = 0, q;
    for (q = s; *q; q++) if (*q == '.') p = q;
    if (p == s) p = 0;                            /* ".profile": ganz als Name */
    for (q = s; *q && q != p && k < 8; q++) { char c = gr(*q); if (c == '.' || c == ' ') continue; d[i++] = (char)((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '!' || c == '~' ? c : '_'); k++; }
    if (!i) d[i++] = '_';
    for (g = 0; g < 44; g += 4) { for (k = 0; k < 4 && (k < i ? d[k] : ' ') == ger[g + k]; k++) ; if (k == 4 && i <= 4) d[0] = '_'; }   /* Geraetenamen */
    if (p && p[1]) { d[i++] = '.'; for (q = p + 1, k = 0; *q && k < 3; q++, k++) { char c = gr(*q); d[i++] = (char)((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ? c : '_'); } }
    d[i] = 0;
}
static void frei(LPSTR p)                         /* gekuerzter Name schon vergeben: LANGERNA.TXT -> LANGERN1.TXT ... */
{
    char e[5], z[4]; LPSTR q, a = p; WORD i, k, l, v;
    for (q = p; *q; q++) if (*q == '\\') a = q + 1;
    for (l = 0; a[l] && a[l] != '.'; l++) ;
    scpy(e, a + l, sizeof e);
    for (i = 1; i < 1000 && da(p); i++) {
        for (k = 0, v = i; v; v /= 10) k++;
        z[k] = 0; for (v = i; v; v /= 10) z[--k] = (char)('0' + v % 10);
        k = (WORD)(8 - slen(z)); if (k > l) k = l;
        scpy(a + k, z, 4); scpy(a + slen(a), e, sizeof e);
    }
}
static void satz(char typ, WORD o, LPCSTR a, LPCSTR c)   /* 'F': Ordner o, Name a; 'D': Serverpfad a, lokal c */
{
    WORD la = slen(a) + 1, lc = typ == 'D' ? slen(c) + 1 : 0, l = la + lc + 5, i, k, n; BYTE FAR *p; HMEM h;
    if ((DWORD)jn + l > jc && jp) {               /* erledigte Dateien hinauswerfen, Ordner bleiben */
        p = (BYTE FAR *)MemLock(hj);
        for (i = k = 0; i < jn; i += n) { n = *(WORD FAR *)(p + i + 1); if (i == jp) jp = k; if (i < jp && p[i] == 'F') continue; if (i != k) { WORD x; for (x = 0; x < n; x++) p[k + x] = p[i + x]; } k += n; }
        if (jp == jn) jp = k;
        jn = k; MemUnlock(hj);
    }
    if ((DWORD)jn + l > jc) {
        if (jc >= JMAX || !(h = MemRealloc(hj, (DWORD)jc + 4000, MEM_MOVABLE))) { jvoll = 1; return; }
        hj = h; jc += 4000;
    }
    p = (BYTE FAR *)MemLock(hj) + jn; p[0] = typ; *(WORD FAR *)(p + 1) = l; *(WORD FAR *)(p + 3) = o;
    scpy((LPSTR)p + 5, a, la); if (lc) scpy((LPSTR)p + 5 + la, c, lc);
    jn += l; MemUnlock(hj); if (typ == 'D') jdn++;
}
static BYTE ordner(WORD nr)                       /* dr, dl = Pfade des Ordners nr */
{
    BYTE FAR *p = (BYTE FAR *)MemLock(hj); WORD i, k = 0; BYTE ok = 0;
    for (i = 0; i < jn; i += *(WORD FAR *)(p + i + 1)) if (p[i] == 'D' && k++ == nr) { scpy(dr, (LPSTR)p + i + 5, sizeof dr); scpy(dl, (LPSTR)p + i + 5 + slen((LPSTR)p + i + 5) + 1, sizeof dl); ok = 1; break; }
    MemUnlock(hj); return ok;
}
static void lokalname(LPCSTR n)                   /* fl = Ziel im Ordner dl; ein gekuerzter Name ersetzt nie etwas */
{
    static char k[14]; dosname(k, n);
    if (!verb(fl, sizeof fl, dl, '\\', k)) { fl[0] = 0; return; }
    if (!gleich(k, n) && da(fl)) frei(fl);
}
static void neuer(LPCSTR n, BYTE dir)             /* Eintrag des Ordners jd (dr, dl) in die Warteschlange */
{
    if (jnr) return;
    if (!dir) { satz('F', jd, n, 0); return; }
    fl[0] = 0;
    if (jart == FA_LADEN) {                       /* Ordner sofort anlegen: so bekommt der naechste gekuerzte Name eine Nummer */
        WORD a; lokalname(n); a = fl[0] ? FileAttr(fl, 0, 0) : 0;
        if (a == 0xFFFF ? DirMake(fl) != 0 : !(a & FA_DIR)) { jnr = T_LOKAL; scpy(jtext, fl[0] ? (LPCSTR)fl : n, sizeof jtext); return; }
    } else if (jart == FA_SENDEN && !verb(fl, sizeof fl, dl, '\\', n)) { jvoll = 1; return; }
    if (!verb(fr, sizeof fr, dr, '/', n)) { jvoll = 1; return; }
    satz('D', 0, fr, fl);
}
static void lauf(BYTE sofort)                     /* Fortschritt, hoechstens alle 0,5 s */
{
    static FLAUF f; DWORD t = TickCount();
    if (!sofort && t - tz < 500) return;
    tz = t; f.nr = jart == FA_SENDEN ? T_SENDE : jart == FA_LADEN ? T_LADE : 0; f.name = jnm; f.ist = ist; f.soll = soll; f.zahl = jzahl;
    SendMessage(hw, M_FTP, FM_LAUF, (DWORD)(void FAR *)&f);
}
static void jlosgeraeumt(void)                    /* Datei zu, Speicher frei */
{
    if (pumpt) { TimerKill(hw, FT_PUMPE); pumpt = 0; }
    if (fh >= 0) { FileClose(fh); fh = -1; if (op == O_RETR) FileDelete(tmp); }   /* halbe Datei nicht liegen lassen */
    if (hw4) { MemUnlock(hw4); MemFree(hw4); hw4 = 0; } if (hj) { MemFree(hj); hj = 0; }
}
static void schluss(void)                         /* Auftrag zu Ende, Fehler in jnr/jtext */
{
    if (hd) { NetClose(hd); hd = 0; }
    jlosgeraeumt(); jart = 0; op = O_ZEIG; phase = F_BEREIT; leer = 0;
    if (!jnr && (jvoll || jrest)) { jnr = jvoll ? T_ZUVIEL : 0; jtext[0] = 0; }
    jend.nr = jnr; jend.text = jtext; pr("Auftrag fertig ", jnr ? (LPCSTR)"mit Fehler" : (LPCSTR)"ok");
    jofen = (BYTE)!PostMessage(hw, M_FTP, FM_FERTIG, (DWORD)(void FAR *)&jend);
}
static void stopp(WORD nr, LPCSTR t)              /* Fehler oder Abbruch mitten in einem Auftrag */
{
    if (!jart) return;
    if (!jnr) { jnr = nr; scpy(jtext, t, sizeof jtext); }
    jab = 1;
    if (phase == F_HALT || phase == F_REST) return;
    if (pumpt) { TimerKill(hw, FT_PUMPE); pumpt = 0; }
    if (hd) { NetClose(hd); hd = 0; }
    if (phase == F_XFER) { phase = F_HALT; nw = 0; return; }   /* die Antwort des Servers abwarten */
    if (phase == F_DATEN || phase == F_BEREIT || phase == F_FRAGE) schluss();   /* sonst: antwort() */
}
static void aktion(void)                          /* fr/fl sind geklaert: uebertragen */
{
    if (jart == FA_UM) { phase = F_RNFR; senden("RNFR", fr); return; }
    if (jart == FA_LADEN && phase != F_SIZE) { phase = F_SIZE; senden("SIZE", fr); return; }
    wn = wo = 0; ende_f = 0; ist = 0; tz = 0;
    if (jart == FA_LADEN) {
        scpy(tmp, dl, sizeof tmp); if (!verb(tmp, sizeof tmp, dl, '\\', "RD2FTP.$$$") || (fh = FileCreate(tmp, 0)) < 0) { phase = F_BEREIT; stopp(T_LOKAL, fl); return; }
        op = O_RETR;
    } else {
        if ((fh = FileOpen(fl, FO_READ | FO_DENYNONE)) < 0) { phase = F_BEREIT; stopp(T_LOKAL, fl); return; }
        soll = (DWORD)FileSeek(fh, 0, FS_END); FileSeek(fh, 0, FS_SET); op = O_STOR;
    }
    lauf(1); phase = F_PASV; senden("PASV", 0);
}
static void fragen(LPCSTR p)                      /* Ziel gibt es schon: das Hauptprogramm fragt, FtpAntwort geht weiter */
{
    static char f[128]; if (ualle) { aktion(); return; }
    scpy(f, p, sizeof f); phase = F_FRAGE; gefragt = (BYTE)PostMessage(hw, M_FTP, FM_FRAGE, (DWORD)(LPCSTR)f);
}
static void naechster(void)                       /* naechster Satz der Warteschlange */
{
    BYTE FAR *p; BYTE t; WORD o, i, k;
    op = O_ZEIG; phase = F_BEREIT;
    for (;;) {
        if (jab || jnr) { schluss(); return; }
        if (jp >= jn) break;
        p = (BYTE FAR *)MemLock(hj); t = p[jp]; o = *(WORD FAR *)(p + jp + 3);
        if (t == 'F') scpy(jnm, (LPSTR)p + jp + 5, sizeof jnm);
        else for (i = o = 0; i < jp; i += *(WORD FAR *)(p + i + 1)) if (p[i] == 'D') o++;
        jp += *(WORD FAR *)(p + jp + 1); MemUnlock(hj);
        if (o != jd) { jd = o; ordner(o); }
        if (t == 'D') {
            if (jart == FA_SENDEN) { phase = F_MKD; senden("MKD", dr); return; }
            phase = F_JCWD; senden("CWD", dr); return;
        }
        if (!verb(fr, sizeof fr, dr, '/', jnm)) { jvoll = 1; continue; }
        if (jart == FA_LOESCH) { lauf(0); phase = F_BEF; senden("DELE", fr); return; }
        if (jart == FA_LADEN) {
            lokalname(jnm); if (!fl[0]) { jvoll = 1; continue; }
            k = FileAttr(fl, 0, 0); if (k == 0xFFFF) aktion(); else if (k & FA_DIR) { jnr = T_LOKAL; scpy(jtext, fl, sizeof jtext); continue; } else fragen(fl);
            return;
        }
        if (jart == FA_UM) { if (!verb(fl, sizeof fl, dl, '/', neu[0] ? (LPCSTR)neu : (LPCSTR)jnm)) { jvoll = 1; continue; } }
        else if (!verb(fl, sizeof fl, dl, '\\', jnm)) { jvoll = 1; continue; }
        phase = F_SIZE; senden("SIZE", jart == FA_UM ? fl : fr); return;   /* gibt es das Ziel schon? */
    }
    if (jart == FA_LOESCH || (jweg && jart != FA_UM)) while (jdn > 1) {   /* leere Ordner weg, die inneren zuerst */
        ordner(--jdn); if (jart != FA_SENDEN) { phase = F_RMD; senden("RMD", dr); return; }
        if (DirRemove(dl) && !jrest && !jvoll) { jnr = T_LOKAL; scpy(jtext, dl, sizeof jtext); break; }
    }
    schluss();
}
static void inhalt(void)                          /* Senden: Inhalt des Ordners dl anhaengen */
{
    static FINDDATA f; static char m[84]; WORD r;
    if (!verb(m, sizeof m, dl, '\\', "*.*")) { jvoll = 1; return; }
    r = FileFindFirst(m, FA_DIR | FA_HIDDEN | FA_SYSTEM, &f);
    for (; !r; r = FileFindNext(&f)) if (f.name[0] != '.' && !(f.attr & FA_LABEL)) neuer(f.name, (BYTE)((f.attr & FA_DIR) != 0));
    if (r != RD_ERR_NOTFOUND && !jnr) { jnr = T_LOKAL; scpy(jtext, dl, sizeof jtext); }
}
static BYTE wflush(void) { WORD n = wn; wn = 0; return (BYTE)(n && FileWrite(fh, wb, n) != n); }   /* 1 = Schreibfehler */
static void geladen(void)                         /* 226 und Datenkanal zu: RD2FTP.$$$ wird zur Datei */
{
    WORD a; BYTE f = wflush(); if (FileClose(fh)) f = 1;
    fh = -1; op = O_ZEIG;
    if (!f && soll != VOLL && ist != soll) { FileDelete(tmp); jnr = T_UNVOLL; scpy(jtext, fl, sizeof jtext); naechster(); return; }
    if (!f && (a = FileAttr(fl, 0, 0)) != 0xFFFF) FileAttr(fl, 0, 1);
    if (!f && FileReplace(tmp, fl)) { f = 1; if (a != 0xFFFF) FileAttr(fl, a & 7, 1); }   /* die alte Fassung verschwindet zuletzt */
    if (f) { FileDelete(tmp); jnr = T_LOKAL; scpy(jtext, fl, sizeof jtext); naechster(); return; }
    jzahl++; pr("geladen ", fl);
    if (jweg) { phase = F_BEF; senden("DELE", fr); } else naechster();
}
static void gesendet(void)
{
    if (pumpt) { TimerKill(hw, FT_PUMPE); pumpt = 0; }
    FileClose(fh); fh = -1; op = O_ZEIG;
    if (ist != soll) { jnr = T_UNVOLL; scpy(jtext, fr, sizeof jtext); naechster(); return; }
    jzahl++; pr("gesendet ", fr);
    if (jweg) { FileAttr(fl, 0, 1); if (FileDelete(fl)) { jnr = T_LOKAL; scpy(jtext, fl, sizeof jtext); } }
    naechster();
}
static void pumpe(void)                           /* STOR: Datei in den Sendepuffer, am Ende Verbindung schliessen */
{
    WORD k;
    while (pumpt && hd) {
        if (wo >= wn) {
            if (ende_f) { TimerKill(hw, FT_PUMPE); pumpt = 0; NetClose(hd); hd = 0; dzu = 1; return; }   /* jetzt fehlt nur noch die 226 */
            SetLastError(0); wn = FileRead(fh, wb, 4096); wo = 0;
            if (wn == 0xFFFF || (!wn && LastError())) { stopp(T_LOKAL, fl); return; }
            if (!wn) { ende_f = 1; continue; }
        }
        k = NetSend(hd, wb + wo, (WORD)(wn - wo));
        if (k == 0xFFFF) { stopp(T_UNVOLL, fr); return; }
        if (k) { wo += k; ist += k; nw = 0; lauf(0); }
        if (wo < wn) return;                      /* Puffer voll: M_NETSEND, der Zeitgeber ist nur Reserve */
    }
}

static void datenende(void)                       /* 226 da und Datenkanal zu */
{
    if (!z226 || !dzu) return;
    if (op == O_RETR) { geladen(); return; }
    if (op == O_STOR) { gesendet(); return; }
    if (op == O_LIST) { naechster(); return; }
    phase = F_BEREIT; SendMessage(hw, M_FTP, FM_LISTE, (DWORD)(LPCSTR)rp);
}
static void daten_lesen(void)
{
    WORD n, i;
    if (op == O_STOR) return;
    while (op == O_RETR && hd && (n = NetRecv(hd, wb + wn, (WORD)(4096 - wn))) != 0 && n != 0xFFFF) {
        nw = 0; ist += n; wn += n; lauf(0);
        if (wn == 4096 && wflush()) { stopp(T_LOKAL, fl); return; }
    }
    if (op == O_RETR) return;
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
static void abgelehnt(LPCSTR z) { if (jart) { phase = F_BEREIT; pr("Fehler ", z); stopp(T_ABGEL, z); return; } if (hd) { NetClose(hd); hd = 0; } phase = F_BEREIT; pr("Fehler ", z); melde(FM_FEHLER, T_ABGEL, z); }
static void antwort(WORD code, LPSTR z)
{
    LPSTR p; WORD i, v[6];
    pr("< ", z);
    if (phase == F_HALT && code >= 200) {         /* abgebrochene Uebertragung ist zu Ende: halbe Datei auf dem Server weg */
        if (op == O_STOR) { phase = F_REST; senden("DELE", fr); } else schluss();
        return;
    }
    if (phase == F_REST) { schluss(); return; }
    if (jab && jart && code >= 200) { schluss(); return; }
    switch (phase) {
    case F_JCWD:
        if (code != 250 && code != 200) { abgelehnt(z); return; }
        op = O_LIST; rzl = 0; TimeGet(&heute); phase = F_PASV; senden("PASV", 0); return;
    case F_SIZE:
        if (jart == FA_LADEN) { soll = code == 213 ? zahlvon(z + 4) : VOLL; aktion(); return; }
        if (code == 550) aktion(); else fragen(jart == FA_UM ? fl : fr);   /* 213 = gibt es, sonst kennt der Server den Befehl nicht: lieber fragen */
        return;
    case F_MKD: inhalt(); naechster(); return;    /* gibt es den Ordner schon, ist es auch recht */
    case F_RNFR: if (code != 350) { abgelehnt(z); return; } phase = F_BEF; senden("RNTO", fl); return;
    case F_BEF: if (code / 100 != 2) { abgelehnt(z); return; } if (jart != FA_LADEN) jzahl++; naechster(); return;
    case F_RMD: if (code / 100 != 2 && !jrest && !jvoll) { abgelehnt(z); return; } naechster(); return;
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
        if (!(hd = NetOpen(hw, sip, (WORD)((v[4] << 8) | v[5]), op == O_RETR ? NO_GROSS : op == O_STOR ? NO_SENDEN : NO_TCP))) { trennen(T_KEINEV, ""); return; }
        phase = F_DATEN; return;
    case F_DATEN: case F_XFER:
        if (code == 150 || code == 125) { if (op == O_STOR && !pumpt && !dzu) { pumpt = 1; TimerSet(hw, FT_PUMPE, 250); pumpe(); } return; }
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
        if (p1 == FT_PUMPE) { pumpe(); return 1; }
        if (p1 != FT_UHR) return 0;
        if (jofen) jofen = (BYTE)!PostMessage(hw, M_FTP, FM_FERTIG, (DWORD)(void FAR *)&jend);   /* Warteschlange war voll */
        if (phase == F_FRAGE) { nw = 0; if (!gefragt) fragen(jart == FA_SENDEN ? fr : fl); return 1; }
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
            phase = F_XFER; if (op == O_RETR) senden("RETR", fr); else if (op == O_STOR) senden("STOR", fr); else senden("LIST", 0);
        }
        return 1;
    case M_NETDATA:
        if (hc && p1 == hc) steuer_daten(); else if (hd && p1 == hd) daten_lesen();
        return 1;
    case M_NETSEND: if (p1 == hd) pumpe(); return 1;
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

WORD RDEXPORT FtpAuftrag(WORD art, LPCSTR lokal, LPCSTR server, LPCSTR namen, LPCSTR neuname)
{
    WORD l; BYTE o; static char n[FN + 1];
    if (phase == F_AUS) return 2;
    if (phase != F_BEREIT) return 1;
    hw4 = 0; jc = 4000; jn = jp = jd = jdn = 0; jart = (BYTE)(art & 0x7F); jweg = (BYTE)(art & FA_WEG);
    if (!(hj = MemAlloc(jc, MEM_MOVABLE)) || (jart <= FA_SENDEN && (!(hw4 = MemAlloc(4096, MEM_MOVABLE)) || !(wb = (BYTE FAR *)MemLock(hw4))))) { jlosgeraeumt(); jart = 0; return 3; }
    jab = jvoll = jrest = ualle = 0; jzahl = jnr = 0; jtext[0] = 0; ist = 0; soll = VOLL; tz = 0;
    scpy(dr, server, sizeof dr); scpy(dl, lokal, sizeof dl); scpy(neu, neuname, sizeof neu);
    satz('D', 0, dr, dl); jp = jn;
    if (jart == FA_NEU) { verb(fr, sizeof fr, dr, '/', namen); phase = F_BEF; senden("MKD", fr); return 0; }
    for (; *namen; namen += slen(namen) + 1) {
        scpy(n, namen, sizeof n); l = slen(n); o = (BYTE)(l && n[l - 1] == '/'); if (o) n[l - 1] = 0;
        if (jart == FA_SENDEN) { if (!verb(fl, sizeof fl, dl, '\\', n) || (l = FileAttr(fl, 0, 0)) == 0xFFFF) { jnr = T_LOKAL; scpy(jtext, fl, sizeof jtext); break; } o = (BYTE)((l & FA_DIR) != 0); }
        neuer(n, (BYTE)(o && jart != FA_UM));
    }
    naechster();
    return 0;
}
WORD RDEXPORT FtpAntwort(WORD id)                 /* auf FM_FRAGE */
{
    if (phase != F_FRAGE) return 1;
    if (id == ID_ALLE) ualle = 1;
    if (id == ID_YES || id == ID_ALLE) aktion();
    else if (id == ID_NO) { jrest = 1; naechster(); }
    else stopp(T_ABBR, "");
    return 0;
}
WORD RDEXPORT FtpAbbruch(void) { stopp(T_ABBR, ""); return 0; }

static void RDEXPORT ftpnichts(void) { }           /* Export 1 ruft der Kern beim Ende von RD2, ohne Parameter (23.12.2026) */
static struct { WORD n; FARPROC f[8]; } ex = { 8, { (FARPROC)ftpnichts, (FARPROC)FtpStart, (FARPROC)FtpMsg, (FARPROC)FtpOrdner, (FARPROC)FtpEnde, (FARPROC)FtpAuftrag, (FARPROC)FtpAntwort, (FARPROC)FtpAbbruch } };
void FAR * RDAPI RdModInit(void) { return &ex; }
