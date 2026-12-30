/* INSTALL.EXE - RetroDesk 2 grafisch auf die Festplatte installieren (Variante B, 29.10.2026).
 * Die Werte (Grafik, Maus, Klang ...) kommen aus RD2SETUP und liegen im Speicher (src/setup/INIRAM.H) oder in RD2.INI der Startdiskette. Auf die Disketten schreibt INSTALL nie.
 * Ablauf: Zielordner (Ebene fuer Ebene anlegen), Dateien der Disketten 1 bis 3 mit Fortschrittsbalken,
 * Diskettenwechsel per Meldung, RD2.INI, CONFIG.SYS (RD2 als Shell, Programme aus AUTOEXEC.BAT einzeln
 * abfragen, Sicherung CONFIG.RDA), Papierkorb, zuletzt Festplatte startfaehig (RDSYS.EXE per RunDos).
 * Gleiche Regeln wie die Text-Installation in RD2SETUP (Notweg, Taste T).
 * Befehlszeile "T": Testmodus (Ziel C:\RD2, alle Fragen mit Ja, meldet ueber DbgPrint, test/install.sh). */
#include <string.h>
#include <i86.h>
#include "RD2.H"
#include "../../src/setup/ORDNER.H"
#include "../../src/setup/INIRAM.H"

#define ID_ZIEL   21
#define ID_SYS    22
#define ID_CFG    23
#define ID_FMT    24                              /* C: vorher formatieren (31.10.2026, Karsten) */
#define ID_F16    25                              /* Dateisystem beim Formatieren (ab 386, PLAN_FS 5) */
#define ID_F32    26
#define ID_BALKEN 41
#define ID_TEXT   42
#define PUF 32768U                                /* 30.10.: 32 KB statt 8 KB, weniger Umdrehungen je KB auf der Diskette; sonst 16/8 KB */
#define TEIL 1000                                 /* Balken: je Diskette 1000 Schritte */

static HINST hi; static BYTE test, cmd_f, weiter, k32m; static HWND dl;
static char quelle[80], ziel[64], pfad[96], z2[96];
static char FAR *pu; static HMEM hpu; static WORD puf;
static DWORD gesamt, fertig; static WORD dnr, ndat, nfehl, verloren;
static char buf[6144], neu[6144], pathz[128];

static const char *const muster[] = { "*.EXE", "*.MOD", "*.DRV", "*.FNT", "*.LNG", "*.BIN", "*.DAT", "*.HLP", "*.COM", "*.TXT", "*.K*", "COPYING", "*.M32", "*.3DT", "*.SYS", 0 };   /* die letzten drei nur ab 386; K*: KBD, dazu K32 und KLS von den 386-Medien */
static const char *const nicht[] = { "REM", "ECHO", "SET", "PATH", "PROMPT", "CLS", "GOTO", "IF", "CALL", "PAUSE", "FOR",
                                     "SHIFT", "VER", "CD", "CHDIR", "COMMAND", "WIN", "DOSSHELL", "EXIT", 0 };

/* ---- kleine Hilfen (kein sprintf: kein DOS aus der clib) ---------------------- */
static char *cat(char *d, const char FAR *s) { char *e = d + strlen(d); while (*s) *e++ = *s++; *e = 0; return d; }
static char *cpy(char *d, const char FAR *s) { *d = 0; return cat(d, s); }
static char *zahl(char *d, DWORD v) { char t[12]; int i = 11; t[i] = 0; do t[--i] = (char)('0' + v % 10); while (v /= 10); return cat(d, t + i); }
static int gibts(const char *p) { FINDDATA fd; return !FileFindFirst(p, FA_HIDDEN | FA_SYSTEM | FA_RDONLY, &fd); }
static void text(LPCSTR s) { DlgSetText(dl, ID_TEXT, s); UpdateWindow(DlgItem(dl, ID_TEXT)); if (test) DbgPrint(s); }   /* sofort zeichnen: beim Kopieren laeuft keine Nachrichtenschleife */
static void textn(WORD n) { text(StrGet(hi, n)); }
static void balken(void)
{
    DWORD p = (DWORD)dnr * TEIL + (gesamt ? fertig * TEIL / gesamt : 0);
    HWND b = DlgItem(dl, ID_BALKEN);
    SendMessage(b, C_SETPOS, 0, p); UpdateWindow(b);
}
static BOOL frage(LPCSTR s)                  /* Ja/Nein; Testmodus: Ja */
{
    DbgPrint("INSTALL: Frage"); DbgPrint(s);
    if (test) return TRUE;
    return MsgBox(dl, s, StrGet(hi, 1), MB_YESNO | MB_INFO) == ID_YES;
}
static BOOL malen(void) { MSG m; while (PeekMessage(&m, 1)) { if (m.msg == M_QUIT) return TRUE; DispatchMessage(&m); } return FALSE; }   /* z. B. Rest der Meldung weg; TRUE = RD2 soll enden (M_QUIT bleibt in der Warteschlange) */
static void neustart(void)                        /* INI und DOS-Puffer schreiben, dann Warmstart (wie RDFDISK) */
{
    void (__far *reset)(void) = (void (__far *)(void))0xFFFF0000UL;
    TaskYield();                                  /* Kern schreibt den RD2.INI-Zwischenspeicher */
    DbgPrint("INSTALL: Neustart");
    _asm { mov ah, 0Dh
           int 21h }
    *(WORD __far *)0x00400072UL = 0x1234;         /* Warmstart: kein Speichertest */
    _asm { cli
           mov al, 0FEh
           out 64h, al }                          /* AT: Reset ueber den Tastaturcontroller; XT: Port frei */
    { WORD i; for (i = 0; i < 0xFFFF; i++) ; }
    reset();
}
static void meldung(WORD n, WORD art) { DbgPrint(StrGet(hi, n)); if (test) return; MsgBox(dl, StrGet(hi, n), StrGet(hi, 1), MB_OK | art); }

/* Zielordner gegliedert (ORDNER.H, 24.12.2026): <ziel>\SYSTEM, TREIBER, PROG, DEMO */
static char *zpfad(char *d, const char *n) { cpy(d, ziel); cat(d, od_n[od_nr(n)]); return cat(d, n); }
static BOOL quelle_g(void) { cpy(pfad, quelle); cat(pfad, "SYSTEM"); return FileAttr(pfad, 0, 0) != 0xFFFF; }   /* Quelle ist selbst eine gegliederte Installation */
/* ---- Dateien -------------------------------------------------------------------- */
static BOOL kopieren(const char *von, const char *nach)   /* erst daneben: die alte Fassung verschwindet nur, wenn die neue ganz da ist */
{
    static char t[80]; short a, b; WORD n; DWORD gr, s = 0; BOOL ok = TRUE;
    if (FileBeside(nach, t) || (a = FileOpen(von, FO_READ)) < 0) return FALSE;
    gr = (DWORD)FileSeek(a, 0, FS_END); FileSeek(a, 0, FS_SET);
    if ((b = FileCreate(t, 0)) < 0) { FileClose(a); return FALSE; }
    while ((n = FileRead(a, pu, puf)) != 0) {
        if (FileWrite(b, pu, n) != n) { ok = FALSE; break; }
        s += n; fertig += n; if (fertig > gesamt) fertig = gesamt; balken();
    }
    if (LastError() || s != gr) ok = FALSE;       /* FileRead liefert auch bei Lesefehler 0 */
    FileClose(a); if (FileClose(b)) ok = FALSE;
    if (ok) { FileAttr(nach, 0, 1); ok = !FileReplace(t, nach); }   /* schreibgeschuetzte alte Fassung: ein alter Kern faende die Module in den Ordnern nicht */
    if (!ok) FileDelete(t);
    return ok;
}
static char *mit(WORD id, const char *name)       /* Text id, %s = name */
{
    static char t[120]; LPCSTR q = StrGet(hi, id); WORD n = 0;
    while (*q && n < sizeof t - 1) if (q[0] == '%') { const char *a = name; while (*a && n < sizeof t - 1) t[n++] = *a++; q += 2; } else t[n++] = *q++;
    t[n] = 0; return t;
}
static BOOL nochmal(const char *name)             /* name ging nicht: auf Wunsch noch einmal, sonst zaehlen */
{
    BOOL j;
    DbgPrint("INSTALL: Fehler"); DbgPrint(name);
    if (!(j = (BOOL)(!test && MsgBox(dl, mit(27, name), StrGet(hi, 1), MB_YESNO | MB_WARN) == ID_YES))) nfehl++;
    malen(); return j;
}
static char tn[6][13]; static WORD tk;            /* gebrauchte Treiber */
static BYTE td[6], leerp, kbleibt;                /* td: in diesem Lauf kopiert; leerp: Platte frisch formatiert; kbleibt: Kartentreiber behalten */
static BOOL kop(const char *von, const char *nach, const char *name)   /* kopieren, bei Fehler auf Wunsch noch einmal; zaehlt */
{
    DWORD f = fertig;
    while (!kopieren(von, nach)) { fertig = f; if (!nochmal(name)) return FALSE; }
    { WORD i; for (i = 0; i < tk; i++) if (!stricmp(name, tn[i])) td[i] = 1; }
    ndat++; return TRUE;
}
static void suchfehler(WORD e) { if (e != RD_ERR_NOTFOUND) { nfehl++; DbgHex("INSTALL: Lesefehler im Ordner", e); } }   /* nicht fuer leer halten */
static void altweg(const char *n)                 /* alte flache Fassung geht sonst der neuen vor; Startdateien macht RDORDNER.MOD am Schluss */
{
    char p[80];
    if (!od_nr(n) || od_start(n)) return;
    cpy(p, ziel); cat(p, n);
    if (FileAttr(p, 0, 1) != 0xFFFF && FileDelete(p)) nfehl++;
}
static BYTE ohne;                                 /* ohne CPU-Pruefung (BedarfCheck): RDINFO.MOD laege auf Diskette 1; auf Diskette 2 laeuft alles ab 8088 */
static BYTE alt;                                  /* Rechner unter 386: fremde 32-Bit-Teile (CWSDPMI) auch weglassen */
static void diskette(void)                        /* alle RD2-Dateien aus quelle nach ziel, Balken dnr */
{
    FINDDATA fd; WORD i, pass, o, e, no = quelle_g() ? 5 : 1;
    gesamt = fertig = 0;
    for (pass = 0; pass < 2; pass++)              /* 1. Groesse zaehlen, 2. kopieren */
        for (o = no; o-- > 0; ) for (i = 0; i < 15 - 3 * alt; i++) {
            cpy(pfad, quelle); cat(pfad, od_n[o]); cat(pfad, muster[i]);
            if ((e = FileFindFirst(pfad, 0, &fd)) != 0) { if (pass) suchfehler(e); continue; }
            do {
                cpy(pfad, quelle); cat(pfad, od_n[o]); cat(pfad, fd.name);
                if (i < 3 && !ohne && ((BedarfCheck(pfad) & BD_CPU) || (alt && fd.name[0] == 'C' && fd.name[1] == 'W' && fd.name[2] == 'S'))) {   /* EXE/MOD/DRV fuer neuere CPU (32-Bit-Teile unter 386) nicht mitkopieren */
                    if (pass) { DbgPrint("INSTALL: weggelassen"); DbgPrint(fd.name); }
                    continue;
                }
                if (!pass) { gesamt += fd.groesse; continue; }
                zpfad(z2, fd.name);
                { char t[48]; cpy(t, StrGet(hi, 3)); cat(t, fd.name); text(t); }
                if (kop(pfad, z2, fd.name)) altweg(fd.name);
            } while (!(e = FileFindNext(&fd)));
            if (pass) suchfehler(e);
        }
    fertig = gesamt; balken();
}
/* Universalpaket (alles in einem Festplattenordner): Unterordner samt Inhalt, z. B. das SDK.
   q und z (pfad, z2) enden mit '\', werden erweitert und am Ende wieder hergestellt */
static void baum(char *q, char *z)
{
    FINDDATA fd; WORD e, lq = strlen(q), lz = strlen(z);
    z[lz - 1] = 0; DirMake(z); z[lz - 1] = '\\';
    cat(q, "*.*");
    if (!(e = FileFindFirst(q, FA_DIR, &fd))) do {
        q[lq] = 0;
        if (fd.name[0] == '.') continue;
        cat(q, fd.name); cat(z, fd.name);
        if (fd.attr & FA_DIR) { cat(q, "\\"); cat(z, "\\"); baum(q, z); }
        else kop(q, z, fd.name);
        q[lq] = 0; z[lz] = 0;
    } while (!(e = FileFindNext(&fd)));
    suchfehler(e);
    q[lq] = 0;
}
static void sdk(void)                             /* SDK und (ab 386) SDK32 mitnehmen: Festplattenordner quelle\SDK, Diskette X:\SDK */
{
    static const char *const n[2] = { "SDK", "SDK32" }; WORD i;
    for (i = 0; i < 2 - alt; i++) {
        if ((quelle[0] & 0xDF) > 'B') cpy(pfad, quelle); else { pfad[0] = quelle[0]; pfad[1] = ':'; pfad[2] = '\\'; pfad[3] = 0; }
        cat(pfad, n[i]);
        if (FileAttr(pfad, 0, 0) == 0xFFFF) continue;
        DbgPrint("INSTALL: SDK"); DbgPrint(n[i]); text(n[i]);
        cat(pfad, "\\"); cpy(z2, ziel); cat(z2, n[i]); cat(z2, "\\"); baum(pfad, z2);
    }
}
/* Reihenfolge (Karsten, 22.12.2026): 360 KB 1 System, 2 Programme, 3 Netz, 4 Treiber, 5 RD2/32, 6 SDK; 720 KB und 1,44 MB haben Programme
   schon auf A und Netz mit Treibern auf B. Nach Diskette 1 zieht RD2 auf die Festplatte um (KernHome): sie wird nicht noch einmal gebraucht. */
static BOOL gr;                                   /* Satz mit Programmen auf der ersten Diskette (720 KB, 1,44 MB) */
static const char *const dn[2][4] = { { "2 (RD2 PROG)", "3 (RD2 NETZ)", "5 (RD2 32)", "4 (RD2 TREIBER)" }, { "A (RD2SYSTEM)", "B (RD2 TREIBER)", "C (RD2 32)", "B (RD2 TREIBER)" } };
static BOOL bitte(const char *name)               /* "Bitte Diskette %s einlegen"; FALSE = Abbrechen */
{
    const char *t = mit(4, name); BOOL n; DbgPrint(t);
    n = MsgBox(dl, t, StrGet(hi, 1), MB_OKCANCEL | MB_INFO) == ID_OK;
    malen();                                      /* Meldung weg, Balken wieder sichtbar */
    return n;
}
static BOOL einlegen(const char *marke, const char *name)   /* Diskette mit der Datei marke in quelle; FALSE = auslassen */
{   /* RD2 soll enden: MsgBox kommt sofort mit Abbruch zurueck, nicht endlos fragen */
    cpy(pfad, quelle); cat(pfad, marke);
    while (!gibts(pfad))
        if (malen()) { nfehl++; return FALSE; }
        else if (!bitte(name) && MsgBox(dl, StrGet(hi, 17), StrGet(hi, 1), MB_YESNO | MB_WARN) == ID_YES) { malen(); return FALSE; }
    return TRUE;
}
/* Nur gebrauchte Treiber (docs/HARDWARE.md, 21.12.2026): RD2.INI der Quelle sagt, welche. Sie liegen in quelle\TREIBER\
   (Festplattenordner) oder X:\TREIBER\ (CD-Abzug, Treiberdiskette "RD2 TREIBER", nach der gefragt wird). */
/* RD2SETUP kennt die Kartentreiber nicht und schlaegt bei jeder VGA-Karte VGA16 vor. Ist auf der Platte einer eingestellt: fragen, statt ihn
   stillschweigend abzuschalten und in der alten Fassung liegen zu lassen (Karstens Pentium, 28.12.2026) */
static char kt[13];                               /* Kartentreiber auf der Platte */
static BOOL kk(const char *o)                     /* Grafik=KARTE in o\RD2.INI? */
{
    cpy(z2, o); cat(z2, "RD2.INI"); ProfileGetStr(z2, "System", "Grafik", "", kt, 9); return (BOOL)!stricmp(kt, "KARTE");
}
static void kartefrage(void)
{
    if (kk(quelle) || !kk(ziel)) return;
    ProfileGetStr(z2, "System", "Karte", "", kt, 13);
    DbgPrint("Karte?");
    kbleibt = (BYTE)(kt[0] && (test || MsgBox(dl, mit(29, kt), StrGet(hi, 1), MB_YESNO | MB_ASK) == ID_YES));   /* diskette() malt gleich neu */
}
static void treibernamen(void)                    /* gleich am Anfang lesen, solange Diskette 1 mit RD2.INI eingelegt ist */
{
    static const char *const grund[] = { "AUTO", "CGA", "HGC", "VGA", "VGA16", "EGA", "SPEAKER", "EPSON9", 0 };
    char w[13]; WORD i, k = 0, j;
    cpy(z2, quelle); cat(z2, "RD2.INI");
    memset(td, 0, 6);
    for (i = 0; i < 3; i++) {
        if (!i && kbleibt) { cpy(tn[k++], "RDFB.MOD"); cpy(tn[k++], kt); continue; }
        ProfileGetStr(z2, i == 2 ? "Drucker" : "System", i == 0 ? "Grafik" : i == 1 ? "Sound" : "Treiber", i == 0 ? "AUTO" : i == 1 ? "SPEAKER" : "EPSON9", w, 9);
        strupr(w);
        if (i == 0 && !strcmp(w, "KARTE")) { cpy(tn[k++], "RDFB.MOD"); ProfileGetStr(z2, "System", "Karte", "", tn[k], 13); if (tn[k][0]) k++; continue; }
        for (j = 0; grund[j] && strcmp(w, grund[j]); j++) ;
        if (!grund[j] && w[0]) { cpy(tn[k], w); cat(tn[k++], ".DRV"); if (i == 1 && w[0] == 'S') cpy(tn[k++], "RDAWE.MOD"); }
    }
    ProfileGetStr(z2, "Netz", "Adapter", "", w, 13); strupr(w);   /* Netztreiber: ganzer Dateiname; KNETZ.DRV kommt mit dem DOS-freien Kern */
    if (w[0] && strcmp(w, "KNETZ.DRV")) cpy(tn[k++], w);
    tk = k;
}
static void treiber(void)
{
    char q[80]; WORD i; BOOL frag = TRUE;
    for (i = 0; i < tk; i++) {
        if (gibts(zpfad(z2, tn[i])) && (td[i] || leerp)) continue;   /* aus einer frueheren Installation: erneuern */
        cpy(q, quelle); cat(q, "TREIBER");
        if (FileAttr(q, 0, 0) == 0xFFFF) { q[0] = quelle[0]; q[1] = ':'; q[2] = 0; cat(q, "\\TREIBER"); }
        cat(q, "\\"); cat(q, tn[i]);
        while (!gibts(q) && (quelle[0] & 0xDF) <= 'B' && frag) frag = bitte(dn[gr][3]);
        { char a[80]; cpy(a, ziel); cat(a, tn[i]); if (!gibts(q) && (gibts(a) || gibts(z2))) continue; }   /* Diskette ausgelassen: der alte Treiber wandert mit (RDORDNER.MOD) */
        DbgPrint("INSTALL: Treiber"); DbgPrint(tn[i]);
        if (kop(q, z2, tn[i])) altweg(tn[i]);
    }
}
static BOOL ordner(void)                          /* Ebene fuer Ebene; ziel endet mit '\' */
{
    char d[80]; WORD i; FINDDATA fd;
    for (i = 3; ziel[i]; i++) if (ziel[i] == '\\') { memcpy(d, ziel, i); d[i] = 0; DirMake(d); }
    if (FileFindFirst(d, FA_DIR, &fd) || !(fd.attr & FA_DIR)) return FALSE;
    for (i = 1; i < 5; i++) { cpy(d, ziel); cat(d, od_n[i]); d[strlen(d) - 1] = 0; DirMake(d); }
    return !FileFindFirst(d, FA_DIR, &fd) && (fd.attr & FA_DIR);
}
static WORD lesen(const char *name)               /* Datei nach buf, 0-terminiert; 0xFFFF = zu gross */
{
    short f; WORD n;
    buf[0] = 0;
    if ((f = FileOpen(name, FO_READ)) < 0) return LastError() == RD_ERR_NOTFOUND ? 0 : 0xFFFE;
    n = FileRead(f, (char FAR *)buf, sizeof buf - 1);
    if (LastError()) { FileClose(f); buf[0] = 0; return 0xFFFE; }   /* Lesefehler: nicht als leer behandeln */
    FileClose(f); buf[n] = 0;
    return n == sizeof buf - 1 ? 0xFFFF : n;
}

/* ---- RD2.INI ---------------------------------------------------------------------- */
static BOOL mische1(const char *b, const char FAR *q, WORD n)   /* Installation ueber eine vorhandene: neue Werte hinein, alle uebrigen Einstellungen bleiben */
{
    static char sec[40], key[40], val[200]; WORD i = 0, k;
    #define HOLE(d, ende) do { for (k = 0; i < n && q[i] != (ende) && q[i] != '\r' && q[i] != '\n'; i++) if (k < sizeof d - 1) d[k++] = q[i]; d[k] = 0; } while (0)
    sec[0] = 0;
    while (i < n) {
        if (q[i] == '\r' || q[i] == '\n' || q[i] == ' ') { i++; continue; }
        if (q[i] == '[') { i++; HOLE(sec, ']'); }
        else if (q[i] != ';' && sec[0]) { HOLE(key, '='); if (i < n && q[i] == '=') { i++; HOLE(val, 0); if (kbleibt && !stricmp(key, "Grafik")) cpy(val, "KARTE"); if (ProfileSetStr(b, sec, key, val)) return FALSE; } }
        while (i < n && q[i] != '\n') i++;
    }
    return TRUE;
}
static BOOL mische(const char *b, const char FAR *q, WORD n) { BOOL r; ProfileSave(); r = mische1(b, q, n); return (BOOL)(ProfileSave() == 0 && r); }   /* auch geschrieben */
static BOOL ini(void)                             /* FALSE = nicht gelesen oder nicht geschrieben */
{
    char a[80], b[80]; short f; WORD n; BOOL da;
    cpy(a, quelle); cat(a, "RD2.INI"); cpy(b, ziel); cat(b, "RD2.INI");
    da = gibts(b);
    if (da) {
        DbgPrint("INSTALL: RD2.INI ergaenzt");
        if (INIRAM[0] == INIRAM_DA) return mische(b, MK_FP(INIRAM[1], 0), INIRAM[2]);
        if (!gibts(a)) return TRUE;
        if ((f = FileOpen(a, FO_READ)) < 0) return FALSE;
        n = FileRead(f, pu, puf); if (LastError() || n == puf) n = 0;
        FileClose(f); return (BOOL)(n && mische(b, pu, n));
    }
    if (INIRAM[0] == INIRAM_DA) return (BOOL)!FileSaveSafe(b, MK_FP(INIRAM[1], 0), INIRAM[2]);
    if (!gibts(a)) { DbgPrint("INSTALL: ohne RD2.INI"); return TRUE; }
    return kopieren(a, b);
}
static BOOL erst;                                 /* PROGRAMM.LST ist neu; vor dem ersten Versuch bestimmt, der legt sie vielleicht schon halb an */
static WORD ein(const char *sec, const char *key, const char *val)   /* eine volle Liste ist kein Grund, die Installation abzubrechen: der Eintrag laesst sich nachholen */
{
    WORD e = ProfileSetStr(z2, sec, key, val); if (e != RD_ERR_FULL) return e;
    DbgPrint("INSTALL: PROGRAMM.LST ist voll"); return 0;
}
static BOOL liste(void)                           /* PROGRAMM.LST: Optionen eintragen, auf einer neuen Liste auch Papierkorb und Schreibtisch */
{
    static const char sch[] = "Schreibtisch"; WORD e = 0;
    ProfileSave(); cpy(z2, ziel); cat(z2, "PROGRAMM.LST");   /* fremde Fehler von vorher zaehlen nicht */
    zpfad(pfad, "PAPIERK.EXE"); if (erst && gibts(pfad)) { e = ein("Papierk", "Datei", pfad); e |= ein("Papierk", sch, "1"); }
    zpfad(pfad, "OPTIONEN.EXE"); if (gibts(pfad)) { e |= ein("Optionen", "Datei", pfad); if (erst) e |= ein("Optionen", sch, "1"); }
    return (BOOL)!(ProfileSave() | e);
}

#include "../../src/cd/CDDA.H"
/* ---- CONFIG.SYS (wie shell_eintragen in RD2SETUP) --------------------------------- */
static BOOL finden(const char *w, char *aus)      /* Programm: direkt, Wurzel, PATH der AUTOEXEC.BAT */
{
    static const char *const ext[] = { "", ".COM", ".EXE" };
    const char *pa = pathz; char d[64]; WORD i, l; BOOL pf = strchr(w, '\\') || strchr(w, ':');
    d[0] = 'C'; d[1] = ':'; d[2] = 0;
    for (;;) {
        for (i = 0; i < 3 && !(i && strchr(w, '.')); i++) {
            if (strlen(d) + strlen(w) + 6 > 79) break;   /* passt nicht in aus[80] */
            if (!pf) { cpy(aus, d); cat(aus, "\\"); cat(aus, w); }
            else if (w[1] == ':') cpy(aus, w); else { aus[0] = 'C'; aus[1] = ':'; aus[2] = 0; cat(aus, w); }
            cat(aus, ext[i]);
            if (gibts(aus)) { strupr(aus); return TRUE; }
        }
        if (pf || !*pa) return FALSE;
        l = (WORD)strcspn(pa, ";"); if (l > 60) l = 60;
        memcpy(d, pa, l); d[l] = 0; if (l && d[l - 1] == '\\') d[l - 1] = 0;
        pa += l; if (*pa) pa++;
    }
}
static BOOL drin(const char *s)                   /* steht s in neu (Grossbuchstaben), nicht nur hinter REM? */
{
    const char *p, *z;
    for (p = neu; (p = strstr(p, s)) != 0; p++) {
        for (z = p; z > neu && z[-1] != '\n'; z--) ;
        while (*z == ' ' || *z == '\t') z++;
        if (strncmp(z, "REM", 3) && *z != ';') return TRUE;
    }
    return FALSE;
}
static short config(void)                         /* 1 eingetragen (alt gesichert), 3 neu, 2 schon da, -2 nein, -1 zu gross, 0 Fehler */
{
    char cs[16], ab[16], z[160], w[64], pf[80], mw[24]; WORD n, o = 0, m, i; char *a, *e, *q; BOOL vor, mausda = 0, kbda;   /* vor: CONFIG.SYS oder AUTOEXEC.BAT war schon da */
    cpy(cs, "C:\\CONFIG.SYS"); cpy(ab, "C:\\AUTOEXEC.BAT");   /* gestartet wird immer von C:, auch wenn RD2 auf D: liegt */
    vor = gibts(cs) || gibts(ab); verloren = 0;
    if ((n = lesen(cs)) >= 0xFFFE) return n == 0xFFFF ? -1 : 0;   /* zu gross / Lesefehler: CONFIG.SYS nicht anfassen */
    strcpy(neu, buf); strupr(neu); kbda = strstr(neu, "KEYB") != 0;
    cpy(z, ziel); cat(z, "RD2.EXE"); if (drin(z)) return 2;
    if (vor && !frage(StrGet(hi, 9))) return -2;
    if (gibts(cs)) { cpy(z, cs); z[strlen(z) - 3] = 0; cat(z, "RDA");
        if (!(gibts(z) && strstr(neu, "RD2.EXE")) && (!kopieren(cs, z) || lesen(cs) >= 0xFFFE)) return 0; }   /* Sicherung, aber nie die urspruengliche durch eine schon von RD2 geaenderte ersetzen */
    #define NEU(t) do { m = (WORD)strlen(t); if (o + m >= sizeof neu) return -1; memcpy(neu + o, t, m); o += m; } while (0)
    for (a = buf; *a; a = e) {                    /* alte SHELL=-Zeile bleibt als REM stehen */
        char c;
        for (e = a; *e && *e != '\n'; e++) ;
        if (*e) e++;
        for (q = a; *q == ' ' || *q == '\t'; q++) ;
        if (!strnicmp(q, "SHELL", 5) && (q[5] == '=' || q[5] == ' ')) NEU("REM ");
        c = *e; *e = 0; NEU(a); *e = c;
    }
    if (o && neu[o - 1] != '\n') NEU("\r\n");
    cpy(z, "SHELL="); cat(z, ziel); cat(z, "RD2.EXE /P "); cat(z, ziel); cat(z, "SHELL.EXE\r\n"); NEU(z);
    if (vor) {                                    /* Programme aus AUTOEXEC.BAT uebernehmen? */
        if (lesen(ab) == 0xFFFE) return 0;
        pathz[0] = 0;
        for (a = buf; *a; a = e) {
            for (e = a; *e && *e != '\n'; e++) ;
            q = a; if (*e) *e++ = 0;
            q[strcspn(q, "\r")] = 0;
            while (*q == ' ' || *q == '\t' || *q == '@') q++;
            if (!*q || *q == ':' || *q == ';') continue;
            if (!strnicmp(q, "PATH", 4) && (q[4] == '=' || q[4] == ' ')) {   /* PATH fuer die Suche merken */
                char *p = q + 4; while (*p == ' ' || *p == '=') p++;
                strncpy(pathz, p, sizeof pathz - 1); pathz[sizeof pathz - 1] = 0;
            }
            for (i = 0; i < 2; i++) {             /* LH / LOADHIGH samt /L:-Schaltern ueberspringen */
                if (!strnicmp(q, "LH ", 3)) q += 3; else if (!strnicmp(q, "LOADHIGH ", 9)) q += 9; else break;
                while (*q == ' ' || *q == '/') { if (*q == '/') q += strcspn(q, " "); else q++; }
            }
            m = (WORD)strcspn(q, " \t="); if (!m || m >= sizeof w) continue;
            memcpy(w, q, m); w[m] = 0; strupr(w);
            for (i = 0; nicht[i] && stricmp(w, nicht[i]); i++) ;
            if (nicht[i]) { if (i == 3 || i == 2) verloren = 1; continue; }   /* SET/PATH gelten ohne COMMAND.COM nicht */
            if (strstr(w, "RD2.EXE") || strstr(w, "RD.EXE") || strstr(w, "RD2SETUP")) continue;
            if (!finden(w, pf)) continue;
            cpy(z, StrGet(hi, 10)); strncat(z, q, 60);
            if (!frage(z)) continue;
            if (strstr(pf, "MOUSE")) mausda = 1;
            if (strstr(pf, "KEYB")) kbda = 1;       /* eigener Treiber bleibt, kein RDKEYB */
            cpy(z, "INSTALL="); cat(z, pf); strncat(z, q + m, 60); cat(z, "\r\n"); NEU(z);
        }
    }
    cpy(z2, ziel); cat(z2, "RD2.INI");
    zpfad(pf, "RDKEYB.COM");         /* Tastatur DE/US, gilt auch in DOS-Programmen */
    if (!kbda && gibts(pf)) { ProfileGetStr(z2, "System", "Tastatur", (!(*(unsigned char __far *)0x00400096UL & 0x10) && (*(unsigned char __far *)0xF000FFFEUL == 0xFF || *(unsigned char __far *)0xF000FFFEUL == 0xFE || *(unsigned char __far *)0xF000FFFEUL == 0xFB)) ? "PC10" : "DE", w, 8);   /* ohne Einstellung: XT-Rechner -> XT-Belegung (31.10.) */ cpy(z, "INSTALL="); cat(z, pf); cat(z, " ");
        if (stricmp(w, "DE") && stricmp(w, "US")) { cat(w, ".KBD"); cat(z, zpfad(pf, w)); w[0] = 0; }   /* Belegungsdatei, z. B. PC10 (31.10.) */
        cat(z, w); cat(z, "\r\n"); NEU(z); }
    ProfileGetStr(z2, "System", "Maus", "", mw, sizeof mw);
    if (!stricmp(mw, "DOS") || !mw[0]) ProfileGetStr(z2, "System", "MausHW", "", mw, sizeof mw);
    if (!mausda && stricmp(mw, "KEINE")) {        /* eigener Maustreiber RDMAUS mit dem Schalter der Auswahl */
        zpfad(pf, "RDMAUS.COM"); w[0] = 0;
        if (!strnicmp(mw, "SERIELL:COM", 11)) { cpy(w, " /S"); w[3] = mw[11]; w[4] = 0; }
        else if (!strnicmp(mw, "MSYS:COM", 8)) { cpy(w, " /M"); w[3] = mw[8]; w[4] = 0; }
        else if (!stricmp(mw, "PS2")) cpy(w, " /P");
        else if (!strnicmp(mw, "BUS", 3)) cpy(w, " /B");
        else if (!stricmp(mw, "INPORT:238")) cpy(w, " /I2");
        else if (!strnicmp(mw, "INPORT", 6)) cpy(w, " /I1");
        if ((w[0] || !vor) && gibts(pf)) { cpy(z, "INSTALL="); cat(z, pf); cat(z, w); cat(z, "\r\n"); NEU(z); }
    }
    zpfad(pf, "RDCD.COM");           /* CD-Laufwerk da und kein anderer CD-Treiber uebernommen (22.12.2026) */
    neu[o] = 0;                                   /* MSCDEX, SHSUCDX: Name steht in Grossbuchstaben (finden) */
    if (!strstr(neu, "CDEX") && !strstr(neu, "UCDX") && gibts(pf) && cd_da()) { cpy(z, "INSTALL="); cat(z, pf); cat(z, "\r\n"); NEU(z); }
    zpfad(pf, "CWSDPMI.EXE");         /* ab 386: DPMI-Host resident (RD2/32, DJGPP ohne PATH), ohne Auslagerdatei */
    if (!alt && gibts(pf)) { cpy(z, "INSTALL="); cat(z, pf); cat(z, " -p -s-\r\n"); NEU(z); }
    return FileSaveSafe(cs, (char FAR *)neu, o) ? 0 : (vor ? 1 : 3);   /* erst CONFIG.$$$, dann umbenennen: volle Platte laesst die alte stehen */
}

/* ---- Festplatte startfaehig: nur wenn C: kein System hat und KERNEL.SYS auf der Diskette liegt ---- */
static BOOL sys_moeglich(BOOL leer)               /* leer: C: wird vorher formatiert, altes System zaehlt nicht */
{
    char p[20];
    if ((ziel[0] & 0xDF) != 'C' || (quelle[0] & 0xDF) > 'B') return FALSE;
    if (!leer) {
    cpy(p, "C:\\KERNEL.SYS"); if (gibts(p)) return FALSE;
    cpy(p, "C:\\IO.SYS"); if (gibts(p)) return FALSE;
    cpy(p, "C:\\IBMBIO.COM"); if (gibts(p)) return FALSE;
    }
    p[0] = quelle[0]; p[1] = ':'; p[2] = '\\'; p[3] = 0; cat(p, "KERNEL.SYS");
    return gibts(p);                              /* RDSYS.EXE kommt mit Diskette 3 in den Zielordner */
}

static BOOL lebt(HTASK t) { TASKINFO ti; HTASK h; for (h = TaskFirst(&ti); h; h = TaskNext(h, &ti)) if (h == t) return TRUE; return FALSE; }
static BOOL formatieren(void)                     /* C: mit RDFORMAT (Diskette 2) formatieren; TRUE = C: ist danach leer */
{
    HTASK t; FINDDATA fd;
    DbgPrint("INSTALL: Frage"); DbgPrint(StrGet(hi, 25));
    if (!test && MsgBox(dl, StrGet(hi, 25), StrGet(hi, 1), MB_YESNO | MB_WARN | MB_DEFNO) != ID_YES) return FALSE;   /* Formatieren: Nein vorgewaehlt */
    if (!einlegen("RDFORMAT.EXE", dn[0][0])) return FALSE;
    DbgPrint("INSTALL: RDFORMAT");
    cpy(z2, "C:");                                /* ab 386 mit FAT32-Startkern: Wunsch FAT16/FAT32; bei Wechsel startet RDFORMAT neu */
    if (k32m) { cat(z2, DlgChecked(dl, ID_F32) ? " /FS:32 /I:" : " /FS:16 /I:"); cat(z2, quelle); cat(z2, "INSTALL.EXE W"); cat(z2, ziel); }
    if (!(t = TaskExec(pfad, z2, SW_SHOW))) return FALSE;
    ShowWindow(dl, SW_HIDE);                       /* Tasten gehen an RDFORMAT, nicht an diesen Dialog */
    while (lebt(t)) {                              /* RDFORMAT fragt selbst noch einmal und zeigt den Fortschritt */
        MSG m;
        while (PeekMessage(&m, 1)) if (m.msg == M_QUIT) break; else if ((m.msg & 0xFF00) != M_KEY && m.msg != M_COMMAND && (m.msg < M_MOUSEMOVE || m.msg > M_DBLCLK)) DispatchMessage(&m);
        TaskYield();
    }
    ShowWindow(dl, SW_SHOW); SetActive(dl); malen();
    return FileFindFirst("C:\\*.*", FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY, &fd) != 0;   /* nichts mehr auf C: */
}
typedef WORD (RDAPI *DINT)(WORD nr, union REGS FAR *ein, union REGS FAR *aus, struct SREGS FAR *s);
static BOOL ziel_fat32(void)                      /* Ziellaufwerk FAT32? Startsektor ueber RDDISK (INT 25h, sonst 7305h): FAT-Groesse 16 Bit = 0 */
{
    static struct { DWORD s; WORD n; void FAR *p; } pk; static union REGS r; static struct SREGS sr; static BYTE b[512];
    HMOD h; DINT f; BOOL e = FALSE;
    if (alt || !(h = ModLoad("RDDISK.MOD"))) return FALSE;
    if ((f = (DINT)ModProc(h, 2)) != 0) {
        pk.s = 0; pk.n = 1; pk.p = (void FAR *)b; segread(&sr);
        r.x.ax = (ziel[0] & 0xDF) - 'A'; r.x.cx = 0xFFFF; r.x.bx = FP_OFF((void FAR *)&pk);
        f(0x25, (union REGS FAR *)&r, (union REGS FAR *)&r, (struct SREGS FAR *)&sr);
        if (r.x.cflag) { r.x.ax = 0x7305; r.x.cx = 0xFFFF; r.h.dl = (BYTE)((ziel[0] & 0xDF) - 'A' + 1); r.x.si = 0; r.x.bx = FP_OFF((void FAR *)&pk); segread(&sr);
                         f(0x21, (union REGS FAR *)&r, (union REGS FAR *)&r, (struct SREGS FAR *)&sr); }
        e = !r.x.cflag && b[510] == 0x55 && b[511] == 0xAA && !b[0x16] && !b[0x17];
    }
    ModFree(h);
    return e;
}
static void kern(void)                            /* passenden DOS-Kern von Diskette 1 nach ziel, RDSYS nimmt ihn am Schluss von dort */
{
    static char k[] = "A:\\RDKERN.SYS"; BOOL k32; WORD i;   /* DOS-freier Kern: KERNEL.SYS ist nur der Lader. Der Kern kommt gleich nach C:\, RDSYS kennt ihn nicht */
    for (i = 0; i < 2; i++) {                     /* zuerst FDKERN.SYS (FreeDOS): den nimmt der Lader, wenn RDKERN.SYS nicht geht oder der Speicher nicht reicht */
        k[3] = "FR"[i]; k[0] = quelle[0]; cpy(pfad, k); k[0] = 'C';
        if ((k32 = gibts(pfad)) != 0) kop(pfad, k, k + 3);
    }
    cpy(pfad, quelle); cat(pfad, "K16\\KERNEL.SYS");   /* 386-Medien: Startkern FAT32, FAT16-Kern in RD2\K16 (Vorgabe auf der Platte) */
    if (!k32 && gibts(pfad) && !ziel_fat32()) DbgPrint("INSTALL: Kern FAT16");
    else { if (gibts(pfad)) DbgPrint("INSTALL: Kern FAT32"); cpy(pfad, "A:\\KERNEL.SYS"); pfad[0] = quelle[0]; }
    cpy(z2, ziel); cat(z2, "KERNEL.SYS");
    if (!kop(pfad, z2, "KERNEL.SYS")) DbgPrint("INSTALL: Fehler Kern");
}
static void install2(void)
{
    WORD n; short c; char t[100]; BOOL sys, umgezogen = FALSE, zwei = FALSE;
    DlgGetText(dl, ID_ZIEL, ziel, sizeof ziel - 1); strupr(ziel);
    n = (WORD)strlen(ziel); if (n && ziel[n - 1] != '\\') cat(ziel, "\\");
    if (strlen(ziel) < 4 || ziel[1] != ':' || (ziel[0] & 0xDF) < 'C') { meldung(16, MB_ERROR); return; }
    if (!stricmp(ziel, quelle)) { meldung(8, MB_ERROR); return; }
    if (DlgChecked(dl, ID_FMT)) {
        EnableWindow(DlgItem(dl, ID_OK), FALSE); EnableWindow(DlgItem(dl, ID_CANCEL), FALSE);
        n = formatieren();
        EnableWindow(DlgItem(dl, ID_OK), TRUE); EnableWindow(DlgItem(dl, ID_CANCEL), TRUE);
        if (!n) { DbgPrint("INSTALL: nicht formatiert"); meldung(26, MB_WARN); return; }
        DbgPrint("INSTALL: formatiert"); leerp = 1; DlgCheck(dl, ID_SYS, 1);   /* leere Platte: FreeDOS-Kern drauf */
    }
    if (!ordner()) { meldung(7, MB_ERROR); return; }
    EnableWindow(DlgItem(dl, ID_OK), FALSE); EnableWindow(DlgItem(dl, ID_CANCEL), FALSE);
    CursorBusy(TRUE);
    ndat = nfehl = 0; dnr = 0;
    cpy(pfad, quelle); cat(pfad, "RD2.EXE");      /* nach dem Formatieren liegt noch Diskette 2 im Laufwerk: gleich kopieren */
    if ((quelle[0] & 0xDF) <= 'B' && !gibts(pfad)) { dnr = 1; ohne = 1; diskette(); ohne = 0; dnr = 0; zwei = !nfehl; CursorBusy(FALSE); einlegen("RD2.EXE", "1 (RD2SYSTEM)"); CursorBusy(TRUE); }
    sys = DlgChecked(dl, ID_SYS) && sys_moeglich(FALSE);
    kartefrage(); treibernamen();
    diskette();                                   /* Diskette 1 (oder alles, wenn die Quelle eine Festplatte ist) */
    sdk();                                        /* Festplattenordner, 2,88-MB-Abzug (CD): SDK und SDK32 liegen schon da */
    while (!ini() && nochmal("RD2.INI")) ;
    if ((quelle[0] & 0xDF) <= 'B') {
        static const char *const mk[] = { "RDFDISK.EXE", "RDNET.EXE", "RD32.MOD" };   /* RD2 32 nur ab 386 */
        BOOL da32;                                /* 1,44-MB-Satz: RD32.MOD schon auf Diskette A */
        cpy(pfad, quelle); cat(pfad, mk[0]); gr = gibts(pfad);
        cpy(pfad, quelle); cat(pfad, mk[2]); da32 = gibts(pfad);
        if (sys) kern();                          /* DOS-Kern jetzt mitnehmen */
        umgezogen = !nfehl && !KernHome(ziel);    /* RD2 laeuft ab hier von der Festplatte */
        CursorBusy(FALSE);
        for (n = 0; n < 3; n++) {
            dnr = n + 1; balken();
            if (n == 2) { treiber(); if (alt) break; }   /* Treiber vor RD2/32: XT und 286 brauchen nur die ersten Disketten */
            cpy(pfad, quelle); cat(pfad, mk[n]);
            if (gibts(pfad) || (n == 2 && da32) || (!n && zwei)) continue;   /* lag schon auf einer frueheren Diskette */
            if (einlegen(mk[n], dn[gr][n])) { CursorBusy(TRUE); diskette(); sdk(); CursorBusy(FALSE); }
        }
        if (!umgezogen) einlegen("RD2.EXE", gr ? dn[1][0] : "1 (RD2SYSTEM)");   /* Umzug ging nicht: RD2 braucht Diskette 1 noch */
        CursorBusy(TRUE);
    }
    else treiber();                               /* Festplattenordner: quelle\TREIBER\ */
    dnr = 3; gesamt = fertig = 0; balken();
    cpy(z2, ziel); cat(z2, "PROGRAMM.LST"); erst = !gibts(z2);
    while (!liste() && nochmal("PROGRAMM.LST")) ;   /* vor der CONFIG.SYS: die bleibt bei einem Fehler, wie sie ist */
    c = nfehl ? -3 : DlgChecked(dl, ID_CFG) ? config() : -2;   /* unvollstaendig: der Rechner muss mit der alten CONFIG.SYS starten koennen */
    CursorBusy(FALSE);
    SendMessage(DlgItem(dl, ID_BALKEN), C_SETPOS, 0, 4L * TEIL);   /* fertig: Balken ganz voll */
    cpy(t, StrGet(hi, 11)); zahl(t, ndat); cat(t, StrGet(hi, nfehl ? 12 : 20));
    if (c == 1) cat(t, StrGet(hi, 19)); else if (c == 3) cat(t, StrGet(hi, 21)); else if (c == 0 || c == -1) cat(t, StrGet(hi, 22));
    text(t);
    DbgHex("INSTALL: Dateien", ndat); DbgHex("INSTALL: Fehler", nfehl); DbgHex("INSTALL: CONFIG", (WORD)c);
    if (verloren) meldung(15, MB_INFO);
    if (nfehl) {
        EnableWindow(DlgItem(dl, ID_OK), TRUE); EnableWindow(DlgItem(dl, ID_CANCEL), TRUE);   /* gleich noch einmal moeglich */
        meldung(28, MB_ERROR); return;
    }
    zpfad(pfad, "RDORDNER.MOD");                 /* alte flache Installation: Startzeilen und Programmliste anpassen, Rest verschieben */
    { HMOD m = ModLoad(pfad); if (m) { ((WORD (RDAPI *)(LPCSTR))ModProc(m, 1))(ziel); ModFree(m); } else nfehl++; }
    zpfad(pfad, "RDSYS.EXE");      /* von Diskette 3 bzw. B kopiert; KERNEL.SYS liegt schon in ziel (kern) */
    if (sys && !gibts(pfad)) { DbgPrint("INSTALL: RDSYS fehlt"); sys = FALSE; }
    if (sys) {                                    /* zuletzt: RD2 verlaesst kurz die Grafik (ohne XMS: Neustart von RD2) */
        char a[8];
        meldung(13, MB_INFO); malen();
        cpy(t, ziel);                             /* sys gibt es nur von Diskette (sys_moeglich): der Kern liegt schon in ziel (kern) */
        a[0] = ' '; a[1] = ziel[0]; a[2] = ':'; a[3] = 0; cat(t, a); cat(t, " /UPDATE");
        DbgPrint("INSTALL: RDSYS");
        if (RunDos(pfad, t, RD_DOS_KEEP) == 0xFFFF && LastError() == RD_ERR_NOTSUP) {
            meldung(14, MB_INFO);                 /* ohne XMS: RD2 endet, RDSYS laeuft, RD2 startet neu */
            DbgPrint("INSTALL: fertig, Neustart");
            RunDos(pfad, t, 0);
        }
        cpy(z2, ziel); cat(z2, "KERNEL.SYS"); FileDelete(z2);   /* nur fuer RDSYS gebraucht */
    }
    DbgPrint("INSTALL: fertig");
    DbgPrint(StrGet(hi, 24));
    if (!test && MsgBox(dl, StrGet(hi, 24), StrGet(hi, 1), MB_YESNO | MB_ASK) == ID_YES) neustart();
    EnableWindow(DlgItem(dl, ID_CANCEL), TRUE);
    DlgSetText(dl, ID_CANCEL, StrGet(hi, 23));
}

static void installieren(void) { static BYTE laeuft; if (laeuft) return; laeuft = 1; install2(); laeuft = 0; }   /* nicht doppelt (Enter waehrend RDFORMAT) */
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    (void)p2;
    if (msg == M_INITDIALOG) {
        dl = d;
        if (!weiter) cpy(ziel, "C:\\RD2");
        DlgSetText(d, ID_ZIEL, ziel);
        DlgCheck(d, ID_SYS, 1); DlgCheck(d, ID_CFG, 1);
        SendMessage(DlgItem(d, ID_BALKEN), C_SETRANGE, 0, 4 * TEIL);
        if (!weiter) cpy(ziel, "C:\\RD2\\");
        if (!sys_moeglich(FALSE)) { DlgCheck(d, ID_SYS, 0); EnableWindow(DlgItem(d, ID_SYS), FALSE); }
        if ((quelle[0] & 0xDF) > 'B') EnableWindow(DlgItem(d, ID_FMT), FALSE);   /* nur beim Start von Diskette: C: ist dann frei */
        if (test && cmd_f) DlgCheck(d, ID_FMT, 1);
        cpy(z2, quelle); cat(z2, "K16\\KERNEL.SYS"); k32m = (BYTE)(!alt && gibts(z2));   /* FAT32 nur ab 386 und vom 386-Medium (FAT32-Startkern) */
        if (!k32m) { ShowWindow(DlgItem(d, ID_F16), SW_HIDE); ShowWindow(DlgItem(d, ID_F32), SW_HIDE); }
        else { DlgCheck(d, ID_F16, 1); EnableWindow(DlgItem(d, ID_F16), DlgChecked(d, ID_FMT)); EnableWindow(DlgItem(d, ID_F32), DlgChecked(d, ID_FMT)); }
        if (weiter) {                             /* nach Typwechsel und Neustart: C: ist formatiert, gleich weiter installieren */
            DbgPrint("INSTALL: fortgesetzt"); DlgSetText(d, ID_ZIEL, ziel);
            DlgCheck(d, ID_FMT, 0); EnableWindow(DlgItem(d, ID_FMT), FALSE);
            if (sys_moeglich(FALSE)) { EnableWindow(DlgItem(d, ID_SYS), TRUE); DlgCheck(d, ID_SYS, 1); }
            PostMessage(d, M_COMMAND, ID_OK, 0);
        }
        textn(2);
        if (test) PostMessage(d, M_COMMAND, ID_OK, 0);
        return FALSE;
    }
    if (msg == M_COMMAND && p1 == ID_FMT) {        /* Formatieren an: altes System auf C: ist danach weg, Kern wieder waehlbar */
        BOOL m = sys_moeglich((BOOL)DlgChecked(d, ID_FMT));
        EnableWindow(DlgItem(d, ID_SYS), m); DlgCheck(d, ID_SYS, m);
        if (k32m) { EnableWindow(DlgItem(d, ID_F16), DlgChecked(d, ID_FMT)); EnableWindow(DlgItem(d, ID_F32), DlgChecked(d, ID_FMT)); }
        return TRUE;
    }
    if (msg == M_COMMAND && p1 == ID_OK) { installieren(); if (test) DialogEnd(d, ID_CANCEL); return TRUE; }
    return FALSE;
}

short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    SYSINFO si; WORD i;
    (void)show; hi = inst; test = (BYTE)(cmd && cmd[0] == 'T'); cmd_f = (BYTE)(test && cmd[1] == 'F');   /* Test "TF": mit Formatieren */
    KernInfo(&si); alt = (BYTE)(si.cpu < CPU_386);
    for (i = 0; si.home[i] && i < 66; i++) quelle[i] = si.home[i];
    quelle[i] = 0; if (i && quelle[i - 1] != '\\') cat(quelle, "\\");
    for (puf = PUF; puf >= 8192 && !(hpu = MemAlloc(puf, 0)); puf >>= 1) ;
    if (!hpu || !(pu = (char FAR *)MemLock(hpu))) { MsgBox(0, StrGet(inst, 18), StrGet(inst, 1), MB_OK | MB_ERROR); return 1; }
    if (cmd && cmd[0] == 'W') {                   /* RDFORMAT nach Typwechsel FAT16/FAT32: Ziel steht dahinter */
        weiter = 1; for (i = 0; cmd[1 + i] && cmd[1 + i] != ' ' && i < sizeof ziel - 2; i++) ziel[i] = cmd[1 + i];
        ziel[i] = 0; if (i && ziel[i - 1] != '\\') cat(ziel, "\\");
    }
    DbgPrint("INSTALL: Start"); DbgPrint(quelle);
    DialogRun(inst, 10, 0, dproc, 0);
    MemUnlock(hpu); MemFree(hpu);
    return 0;
}
