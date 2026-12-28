/* RDKOPIE.C - Dateien und Ordner kopieren, verschieben, loeschen, Muell, umbenennen (RDKOPIE.MOD, API 2.6).
 * Eine Funktion fuer alle Programme: FileJob (RD2API.H), gerufen ueber RDCTL.MOD, das dieses Modul nur fuer den
 * Vorgang laedt. Beschreibung: docs/DATEIJOB.md.
 * Der Zustand j steht in den Daten des Moduls: verworfen wird es nie, solange ein Aufruf darin laeuft. Es arbeitet
 * immer nur ein Vorgang, ein zweites Programm wartet so lange.
 * Ordner laufen ohne Rekursion (Suchzustand je Ebene in JOB), die Programme haben nur kleine Stapel.
 * Muell: X:\PAPIERK\Name und Zeile "Name|alter Pfad" in X:\PAPIERK\PAPIERK.LST, nur auf Festplatten. DOS kann Ordner
 * nicht in einen anderen Ordner umbenennen: der Ordner wird im Muell neu angelegt, die Dateien ziehen einzeln um.
 * Grundregel: Erst wenn das Neue vollstaendig da ist, verschwindet das Alte. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"

#define PL   84
#define PMAX 78                                   /* Ordner + Name */
#define OMAX 66                                   /* Ordner */
#define TMAX 32                                   /* Ordnerebenen */
#define A_KOPIE 0
#define A_UM    1
#define A_WEG   2
#define E_LANG   100                              /* eigene Fehler hinter RD_ERR_* */
#define E_SELBST 101
#define E_DA     102
#define E_NAME   103
#define E_ORDNER 104
#define E_GLEICH 105
#define E_LISTE  106                              /* Eintrag im Muell nicht moeglich (nur intern) */
#define NACH  900                                 /* ms, danach erscheint das Fortschrittsfenster */

typedef struct {
    HWND w; WORD art, fl;
    char q[PL], z[PL], t[PL], heim[PL], pk[12];   /* Quelle, Ziel, Zwischendatei; pk = "X:\PAPIERK" */
    WORD lq[TMAX], lz[TMAX], sk[TMAX]; FINDDATA f[TMAX];
    BYTE alle, ab, en;                            /* Ersetzen ohne Frage, Abbruch, englisch */
    WORD ueb, n, fertig;                                  /* mit Nein uebersprungen, bearbeitet */
    BYTE ohne;                                    /* Muell geht nicht: Rest endgueltig loeschen */
    HWND dlg, txt, bar; WORD proz; DWORD t0, tz;
    HMEM hp; BYTE FAR *p; WORD pn;                /* Kopierpuffer, auch zum Lesen von PAPIERK.LST */
    WORD rn, rp;                                  /* gelesen, Stelle darin */
    MSG m[4]; BYTE mn;                            /* Nachrichten an das Programm selbst, nach dem Vorgang wieder eingereiht */
    char o[PL], ziel[PL], nm[14], za[8];           /* Quell- und Zielordner, Name, Zahl als Text */
    WORD r; DRIVEINFO di;
    char b[256], l[PL], l2[PL], l3[PL], s[104];   /* b Meldungen; l.. und s Muell-Liste (die Stapel der Programme sind klein) */
} JOB;
static JOB j; static HTASK belegt;                /* ein Vorgang zur Zeit, das naechste Programm wartet */

/* ---- Texte: nur im Speicher, solange das Modul da ist ---- */
enum { X_TITEL, X_KOPIE, X_UM, X_WEG, X_MUELL, X_FMUELL, X_FWEG, X_STUECK, X_NAME, X_ORDNER, X_NACHK, X_NACHV, X_DA, X_SYS,
       X_TROTZ, X_ANLEG, X_ABBR,
       X_NOMEM, X_FEHLT, X_DISK, X_NODISK, X_WPROT, X_VOLL, X_LANG, X_SELBST, X_GIBTS, X_FALSCH, X_ISTORD, X_GLEICH, X_SONST, X_OHNE, X_ANZ };
static const char * const tx[2][X_ANZ] = { {
    "Dateien", "Kopieren: ", "Verschieben: ", "L\x94schen: ", "M\x81ll: ",
    " in den M\x81ll legen?", " endg\x81ltig l\x94schen?", " Eintr\x84ge",
    "Neuer Name:", "Name des neuen Ordners:", "Kopieren nach:", "Verschieben nach:", "%s gibt es schon. Ersetzen?",
    "Achtung: %s geh\x94rt zum System.\nOhne sie startet der Rechner oder RD2\nvielleicht nicht mehr.\n",
    "Trotzdem weitermachen?",
    "Den Ordner %s gibt es nicht. Anlegen?", "Abbruch",
    "Zu wenig Speicher. Bitte andere Programme beenden.", "Datei oder Ordner nicht gefunden.", "Lese- oder Schreibfehler.", "Keine Diskette im Laufwerk.",
    "Zugriff verweigert oder schreibgesch\x81tzt.", "Der Datentr\x84ger ist voll.", "Der Pfad wird zu lang.", "Ein Ordner passt nicht in sich selbst.",
    "Den Namen gibt es schon.", "Ung\x81ltiger Name (h\x94""chstens 8 Zeichen, Punkt, 3 Zeichen).", "Unter diesem Namen gibt es schon einen Ordner.",
    "Quelle und Ziel sind dieselbe Datei. Sie bleibt, wo sie ist.", "Fehler.", ": der M\x81ll ist nicht beschreibbar oder voll.\nEndg\x81ltig l\x94schen?"
  }, {
    "Files", "Copying: ", "Moving: ", "Deleting: ", "Trash: ",
    ": move to the trash?", ": delete for good?", " items",
    "New name:", "Name of the new folder:", "Copy to:", "Move to:", "%s already exists. Replace?",
    "Warning: %s belongs to the system.\nWithout it the computer or RD2\nmay no longer start.\n",
    "Continue anyway?",
    "The folder %s does not exist. Create it?", "Cancel",
    "Not enough memory. Please close other programs.", "File or folder not found.", "Read or write error.", "No disk in the drive.",
    "Access denied or write-protected.", "The disk is full.", "The path gets too long.", "A folder does not fit into itself.",
    "The name already exists.", "Invalid name (at most 8 characters, dot, 3 characters).", "A folder with this name already exists.",
    "Source and target are the same file. It stays where it is.", "Error.", ": the trash is not writable or full.\nDelete for good?"
  } };
static const char *txt(WORD i) { return tx[j.en][i]; }

/* Zeiger sind nah (Modul -ms: kuerzerer Code). Alles, worauf sie zeigen, muss static sein, nie auf dem Stapel (-zu) */
static WORD slen(const char *s) { WORD n = 0; while (s[n]) n++; return n; }
static void fern(char *d, LPCSTR s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void scpy(char *d, const char *s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void kop(char *d, const char *s) { scpy(d, s, PL); }   /* Pfade */
static void an(char *d, const char *s) { WORD l = slen(d); if (l < PL) scpy(d + l, s, PL - l); }
static void dazu(const char *s) { WORD l = slen(j.b); scpy(j.b + l, s, sizeof j.b - l); }   /* an die Meldung anhaengen */
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static BYTE gleich(const char *a, const char *b) { while (*a && gr(*a) == gr(*b)) a++, b++; return (BYTE)(!*a && !*b); }
static BYTE in(const char *a, const char *b) { while (*a && gr(*a) == gr(*b)) a++, b++; return (BYTE)(!*a && (*b == '\\' || !*b)); }   /* b ist a oder liegt darin */
static char *name(char *p) { char *n = p; for (; *p; p++) if (*p == '\\') n = p + 1; return n; }
static BYTE da(const char *p) { return (BYTE)(FileAttr(p, 0, 0) != 0xFFFF); }
static char *zahl(WORD v) { char *d = j.za + 7; *d = 0; do *--d = (char)('0' + v % 10); while (v /= 10); return d; }
static void fmt(const char *t, const char *a)       /* j.b = t mit %s durch a */
{
    char *d = j.b, *e = d + sizeof j.b - 1;
    for (; *t && d < e; t++) if (t[0] == '%' && t[1] == 's') { const char *s = a; while (*s && d < e) *d++ = *s++; t++; } else *d++ = *t;
    *d = 0;
}
static BYTE haenge(char *p, const char *n)             /* "\Name" anhaengen; 0 = zu lang */
{
    WORD l = slen(p); if (l && p[l - 1] == '\\') l--;
    if (l + slen(n) + 1 > PMAX) return 0;
    p[l] = '\\'; scpy(p + l + 1, n, 13); return 1;
}
static void dbg(const char *a, const char *b) { static char t[PL + 24]; scpy(t, "KOPIE: ", PL); an(t, a); an(t, b); DbgPrint(t); }

/* ---- Fragen und Meldungen ---- */
static HWND oben(void) { return j.dlg && IsWindow(j.dlg) ? j.dlg : j.w; }
static short frage(WORD art) { short r; CursorBusy(FALSE); r = MsgBox(oben(), j.b, txt(X_TITEL), art); CursorBusy(TRUE); j.tz = TickCount(); return r; }
static WORD fehler(const char *was, WORD e)    /* melden, liefert e */
{
    WORD x = e == RD_ERR_NOMEM ? X_NOMEM : e == RD_ERR_NOTFOUND ? X_FEHLT : e == RD_ERR_DISK ? X_DISK : e == RD_ERR_NODISK ? X_NODISK : e == RD_ERR_WPROT ? X_WPROT :
             e == RD_ERR_FULL ? X_VOLL : e >= E_LANG && e <= E_GLEICH ? X_LANG + e - E_LANG : X_SONST;
    dbg("Fehler ", zahl(e));
    if (e == RD_ERR_ABORT || (j.fl & FJF_STILL)) return e;
    fmt("%s\n", was); dazu(txt(x)); frage(MB_OK | MB_ERROR);
    return e;
}
/* Systemdateien: Startdateien in der Wurzel, alles mit Attribut System, das RD2-Verzeichnis samt Inhalt und die Ordner
 * darueber. Loeschen, Ersetzen, Verschieben und Umbenennen fragen dann noch einmal (Nein vorgewaehlt). */
static const char sysn[] = "CONFIG.SYS\0AUTOEXEC.BAT\0KERNEL.SYS\0RDKERN.SYS\0RDKERN.ALT\0FDKERN.SYS\0IO.SYS\0MSDOS.SYS\0IBMBIO.COM\0IBMDOS.COM\0COMMAND.COM\0RD2.EXE\0RD2.INI\0";
static BYTE sicher(char *p, WORD attr)   /* 1 = weitermachen */
{
    const char *s; BYTE w = (BYTE)((attr & FA_SYSTEM) || (j.heim[0] && (in(j.heim, p) || in(p, j.heim))));
    if (!w && name(p) == p + 3) for (s = sysn; *s; s += slen(s) + 1) if (gleich(p + 3, s)) w = 1;
    if (!w) return 1;
    dbg("Systemwarnung ", p);
    if (j.fl & FJF_STILL) return 0;
    fmt(txt(X_SYS), name(p)); dazu(txt(X_TROTZ));
    return (BYTE)(frage(MB_YESNO | MB_WARN | MB_DEFNO) == ID_YES);
}

/* ---- Fortschritt und Abbruch ---- */
static void fenster(void)
{
    HDC d; short cw, ch, w, h, W, H;
    if (!(d = GetDC(0))) return;
    cw = TextWidth(d, "0", 1); ch = GetCaps(d, CAPS_TEXTH); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); ReleaseDC(0, d);
    w = (short)(cw * 34); h = (short)(ch * 6);
    j.dlg = CreateWindow("RDDIALOG", txt(X_TITEL), WS_TITLE | WS_BORDER | WS_POPUP, (short)((W - w) / 2), (short)((H - h) / 2), w, (short)(h + ch + 4), 0, 0, 0);
    if (!j.dlg) return;
    j.txt = CreateWindow(CL_STATIC, "", WS_CHILD | WS_VISIBLE, cw, (short)(ch / 2), (short)(w - 2 * cw), ch, j.dlg, 0xFFFE, 0);
    j.bar = CreateWindow(CL_PROGRESS, "", WS_CHILD | WS_VISIBLE, cw, (short)(ch * 2), (short)(w - 3 * cw), ch, j.dlg, 0xFFFD, 0);
    CreateWindow(CL_BUTTON, txt(X_ABBR), WS_CHILD | WS_VISIBLE | ES_DEFAULT, (short)((w - cw * 10) / 2), (short)(ch * 3 + ch / 2), (short)(cw * 10), (short)(ch + ch / 2 + 2), j.dlg, ID_CANCEL, 0);
    ShowWindow(j.dlg, SW_SHOW); SetActive(j.dlg); SendMessage(j.dlg, M_SETFOCUS, 0, 0); CursorBusy(TRUE); dbg("Fenster", "");
}
/* Nachrichten abarbeiten; 1 = abbrechen. Tasten, Maus und Befehle fuer andere Fenster des Programms verfallen, damit
 * nichts Zweites mitten in diesem Vorgang startet. Zeichnen, Zeitgeber und Netz laufen weiter. */
static BYTE esc(void)
{
    MSG m; BYTE d;
    while (!j.ab && PeekMessage(&m, 1)) {
        if (m.msg == M_QUIT) { j.ab = 1; dbg("Abbruch (Ende)", ""); break; }   /* bleibt in der Warteschlange, das Programm bekommt es danach */
        if (!m.w) { if (j.mn < 4) j.m[j.mn++] = m; continue; }
        if (m.msg == M_KEY && m.p1 == K_ESC) { j.ab = 1; dbg("Abbruch (Esc)", ""); break; }
        d = (BYTE)(j.dlg && (m.w == j.dlg || GetParent(m.w) == j.dlg));
        if (!d && ((m.msg & 0xFF00) == (M_KEY & 0xFF00) || m.msg == M_COMMAND || m.msg == M_CLOSE || (m.msg >= M_MOUSEMOVE && m.msg <= M_DBLCLK))) continue;
        DispatchMessage(&m);
    }
    if (j.dlg && (!IsWindow(j.dlg) || GetWindowData(j.dlg, 2))) j.ab = 1;   /* Knopf Abbruch: RDDIALOG merkt das Ergebnis */
    return j.ab;
}
static void balken(DWORD n, DWORD g)
{
    WORD p; if (!j.dlg) return;
    while (g > 0xFFFFFFUL) { g >>= 1; n >>= 1; }
    p = g ? (WORD)(n * 100 / g) : 100;
    if (p < j.proz || p >= j.proz + 4 || (p == 100 && j.proz != 100)) { j.proz = p; SendMessage(j.bar, C_SETPOS, 0, p); UpdateWindow(j.bar); }
}
static BYTE weiter(WORD art)              /* vor jeder Datei: Name zeigen, 1 = abbrechen */
{
    DWORD t = TickCount();
    j.n++;
    if (!j.dlg && t - j.t0 > NACH && !(j.fl & FJF_STILL)) fenster();
    if (j.dlg && t - j.tz > 150) {
        fmt(txt(art), ""); dazu(name(j.q)); dazu(" ("); dazu(zahl(j.n)); dazu(")");
        SendMessage(j.txt, C_SETTEXT, 0, (DWORD)(LPCSTR)j.b); UpdateWindow(j.txt); j.tz = t; balken(0, 100);
    }
    return esc();
}

/* ---- Eine Datei ---- */
static WORD fz, fd;                               /* Zeit und Datum der Datei */
static void zeitstempel(WORD h, WORD fn)          /* INT 21h 5700h lesen, 5701h setzen; die Datei ist offen, DOS greift dabei nicht zu */
{
    WORD t = fz, u = fd;
    _asm {
        mov  ax, fn
        mov  bx, h
        mov  cx, t
        mov  dx, u
        int  21h
        jc   ende
        mov  t, cx
        mov  u, dx
    ende:
    }
    fz = t; fd = u;
}
static WORD kopiere(char *ziel)           /* j.q -> ziel (neu); halbe Kopien verschwinden */
{
    short a, b; WORD n, e = 0; DWORD g, s = 0;
    if ((a = FileOpen(j.q, FO_READ | FO_DENYNONE)) < 0) return LastError();
    g = (DWORD)FileSeek(a, 0, FS_END); FileSeek(a, 0, FS_SET); fd = 0; zeitstempel(a, 0x5700);
    if ((b = FileCreate(ziel, 0)) < 0) { e = LastError(); FileClose(a); return e; }
    for (;;) {
        SetLastError(0); n = FileRead(a, j.p, j.pn);   /* liefert auch bei Lesefehler 0 */
        if ((e = LastError()) != 0 || !n) break;
        if (FileWrite(b, j.p, n) != n) { e = LastError() ? LastError() : RD_ERR_FULL; break; }
        s += n; balken(s, g);
        if (esc()) { e = RD_ERR_ABORT; break; }
    }
    FileClose(a);
    if (!e && s != g) e = RD_ERR_DISK;            /* weniger gelesen als die Datei lang ist */
    if (!e && fd) zeitstempel(b, 0x5701);    /* die Kopie behaelt Datum und Zeit */
    if (FileClose(b) && !e) e = LastError() ? LastError() : RD_ERR_DISK;
    if (e) FileDelete(ziel);
    return e;
}
static WORD tausche(const char *neu, const char *z, WORD alt)   /* neu an die Stelle von z (Attribute alt): das Alte verschwindet zuletzt */
{
    WORD e; FileAttr(z, 0, 1);
    if ((e = FileReplace(neu, z)) != 0) FileAttr(z, alt & 7, 1);
    return e;
}
static WORD datei(WORD attr, BYTE art)    /* j.q kopieren, verschieben oder loeschen */
{
    WORD alt, e; short a; BYTE um, mark = 0; char *z = j.z;
    if (weiter(j.art == FJ_TRASH ? X_MUELL : X_KOPIE + art)) return RD_ERR_ABORT;
    if (art == A_WEG) { if (attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM)) FileAttr(j.q, 0, 1); return FileDelete(j.q); }
    if (gleich(j.q, j.z)) return 0;
    um = (BYTE)(art == A_UM && gr(j.q[0]) == gr(j.z[0]));   /* gleiches Laufwerk: nur umhaengen */
    if ((alt = FileAttr(j.z, 0, 0)) != 0xFFFF) { /* Ziel gibt es schon */
        if (alt & FA_DIR) return E_ORDNER;
        if (!j.alle) {
            if (j.fl & FJF_STILL) { j.ueb++; return 0; }
            fmt(txt(X_DA), j.z); a = frage(MB_YESALLNOCANCEL | MB_ASK);
            if (a == ID_ALLE) j.alle = 1; else if (a == ID_NO) { j.ueb++; return 0; } else if (a != ID_YES) return RD_ERR_ABORT;
        }
        if (!sicher(j.z, alt)) { j.ueb++; return 0; }
        if (!um) {
            if (FileBeside(j.z, j.t)) return LastError();
            z = j.t;
            /* Zwei Buchstaben koennen dieselbe Datei meinen (ein Laufwerk fuer A: und B: ohne Diskettenwechsel, SUBST). Die Quelle
               verliert solange ihr Archivbit; hat sie es vor dem Loeschen wieder, ist sie schon durch die Kopie ersetzt. */
            if (art == A_UM && FileAttr(j.q, attr & 7, 1) != 0xFFFF && !(FileAttr(j.q, 0, 0) & FA_ARCH)) mark = 1;
        }
    }
    if (um) return alt != 0xFFFF ? tausche(j.q, j.z, alt) : FileRename(j.q, j.z);
    if ((e = kopiere(z)) == 0 && alt != 0xFFFF && (e = tausche(j.t, j.z, alt)) != 0) FileDelete(j.t);   /* beim Ersetzen steht das alte Ziel noch */
    if (mark && (e || (FileAttr(j.q, 0, 0) & FA_ARCH))) { FileAttr(j.q, attr & (7 | FA_ARCH), 1); return e ? e : E_GLEICH; }
    if (e) return e;
    if ((attr & FA_RDONLY) && !DriveInfo((WORD)((j.q[0] - '@') | DI_NURTYP), &j.di) && j.di.typ == DT_CDROM) attr &= ~FA_RDONLY;   /* von der CD: Kopie beschreibbar (22.12.2026) */
    if (attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM)) FileAttr(j.z, attr & 7 | FA_ARCH, 1);
    if (art == A_UM) { if (attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM)) FileAttr(j.q, 0, 1); e = FileDelete(j.q); }
    return e;
}

/* ---- Datei oder Ordner samt Inhalt: j.q nach j.z ---- */
static WORD hinein(WORD d, BYTE art)   /* Ordner betreten: Ziel anlegen, Suche beginnen */
{
    WORD e;
    j.lq[d] = slen(j.q); j.sk[d] = j.ueb;
    if (art != A_WEG) {
        j.lz[d] = slen(j.z); if (j.lz[d] > OMAX) return E_LANG;
        e = FileAttr(j.z, 0, 0);
        if (e != 0xFFFF && !(e & FA_DIR)) return E_DA;
        if (e == 0xFFFF && (e = DirMake(j.z)) != 0) return e;
    }
    if (!haenge(j.q, "*.*")) return E_LANG;
    j.r = FileFindFirst(j.q, FA_DIR | FA_HIDDEN | FA_SYSTEM, &j.f[d]); j.q[j.lq[d]] = 0;
    return 0;
}
static WORD baum(WORD attr, BYTE art)     /* bei Fehlern bleibt j.q auf dem, was nicht ging */
{
    WORD e, d = 0; FINDDATA *f;
    if (!(attr & FA_DIR)) return datei(attr, art);
    if (art != A_WEG) { if (gleich(j.q, j.z)) return 0; if (in(j.q, j.z)) return E_SELBST; }
    if ((e = hinein(0, art)) != 0) return e;
    for (;;) {
        f = &j.f[d]; j.q[j.lq[d]] = 0; if (art != A_WEG) j.z[j.lz[d]] = 0;
        if (j.r) {                                /* Ebene fertig */
            if (j.r != RD_ERR_NOTFOUND) return j.r;   /* Lesefehler: nicht fuer leer halten */
            if (art != A_KOPIE && j.ueb == j.sk[d]) {   /* Uebersprungenes liegt noch darin: Ordner bleibt */
                if (attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM)) FileAttr(j.q, 0, 1);
                if ((e = DirRemove(j.q)) != 0) return e;
            }
            if (!d) return 0;
            d--;
        } else if (f->name[0] != '.' && !(f->attr & FA_LABEL)) {
            if (!haenge(j.q, f->name) || (art != A_WEG && !haenge(j.z, f->name))) return E_LANG;
            if (f->attr & FA_DIR) {
                if (esc()) return RD_ERR_ABORT;
                if (d + 1 >= TMAX) return E_LANG;
                if ((e = hinein(++d, art)) != 0) return e;
                continue;
            }
            if ((e = datei(f->attr, art)) != 0) return e;
        }
        j.r = FileFindNext(&j.f[d]);
    }
}
static WORD anlegen(char *p, BYTE selbst)         /* alle fehlenden Ordner ueber p anlegen, selbst: auch p */
{
    WORD i, e; char c;
    for (i = 3; p[i - 1]; i++) {
        c = p[i]; if (c != '\\' && (c || !selbst)) { if (!c) break; continue; }
        p[i] = 0; e = da(p) ? 0 : DirMake(p); p[i] = c;
        if (e) return e;
        if (!c) break;
    }
    return 0;
}
static BYTE frei(char *p)                         /* Namen nehmen, den es noch nicht gibt: BRIEF.TXT, BRIEF1.TXT ... */
{
    static char e[5]; char *z, *n = name(p); WORD i, l, k;
    for (l = 0; n[l] && n[l] != '.'; l++) ;
    scpy(e, n + l, sizeof e);
    for (i = 1; da(p); i++) {
        if (i > 999) return 0;
        z = zahl(i); k = slen(z); k = l + k > 8 ? 8 - k : l;
        scpy(n + k, z, 4); scpy(n + slen(n), e, sizeof e);   /* der Anfang n[0..k) bleibt bei laengeren Zahlen erhalten */
    }
    return 1;
}

/* ---- Muell ---- */
static void lst(char *d) { kop(d, j.pk); an(d, "\\PAPIERK.LST"); }
static BYTE zeile(short f, char *s, WORD m)   /* naechste Zeile; 0 = Ende oder Lesefehler (LastError) */
{
    WORD i = 0; char c;
    for (;;) {
        if (j.rp >= j.rn) { SetLastError(0); j.rp = 0; j.rn = FileRead(f, j.p, j.pn); if (!j.rn) { s[i] = 0; return (BYTE)(i != 0 && !LastError()); } }
        c = (char)j.p[j.rp++];
        if (c == '\n') { if (!i) continue; s[i] = 0; return 1; }
        if (c != '\r' && i < m - 1) s[i++] = c;
    }
}
static void aufraeumen(void)                    /* PAPIERK.LST: Zeilen weg, deren Datei nicht mehr im Muell liegt */
{
    char *l = j.l, *n = j.l2, *p = j.l3, *s = j.s; short a, b; WORD i, e = 0, w = 0, k = 0;
    lst(l); if ((a = FileOpen(l, FO_READ)) < 0) return;
    kop(n, l); scpy(name(n), "PAPIERK.$$$", 12);
    if ((b = FileCreate(n, 0)) < 0) { FileClose(a); return; }
    j.rn = j.rp = 0;
    while (!e && zeile(a, s, sizeof j.s)) {
        for (i = 0; s[i] && s[i] != '|' && i < 12; i++) ;
        kop(p, j.pk); an(p, "\\"); w = slen(p); scpy(p + w, s, i + 1);
        if (s[i] != '|' || (!da(p) && LastError() == RD_ERR_NOTFOUND)) continue;   /* bei Lesefehler bleibt die Zeile */
        i = slen(s); k++; if (FileWrite(b, s, i) != i || FileWrite(b, "\r\n", 2) != 2) e = 1;
    }
    if (!e && LastError() && LastError() != RD_ERR_NOTFOUND) e = 1;   /* unvollstaendig gelesen: alte Liste behalten */
    FileClose(a); if (FileClose(b)) e = 1;
    if (e) { FileDelete(n); return; }
    if (!k) { FileDelete(n); FileDelete(l); return; }
    tausche(n, l, 0);
}
static WORD papier(WORD attr)             /* j.q in den Muell */
{
    char *s = j.s; short f; WORD n, e; long p;
    if (!da(j.pk) && DirMake(j.pk)) return E_LISTE;
    kop(j.z, j.pk); haenge(j.z, name(j.q)); if (!frei(j.z)) return E_LISTE;
    lst(j.l); scpy(s, name(j.z), 13); n = slen(s); s[n++] = '|'; kop(s + n, j.q); n += slen(s + n); s[n++] = '\r'; s[n++] = '\n';
    if ((f = FileOpen(j.l, FO_RW)) < 0 && (f = FileCreate(j.l, 0)) < 0) return E_LISTE;
    p = FileSeek(f, 0, FS_END); e = FileWrite(f, s, n) != n ? RD_ERR_FULL : 0;   /* erst der Eintrag, dann verschieben */
    if (e && p >= 0) { FileSeek(f, p, FS_SET); FileWrite(f, s, 0); }   /* halbe Zeile wieder abschneiden */
    if (FileClose(f) && !e) e = RD_ERR_DISK;
    if (e) return E_LISTE;
    kop(j.s, j.z); e = baum(attr, A_UM);
    if (e) { if (attr & FA_DIR) DirRemove(j.s); aufraeumen(); }   /* leerer Ordner und Eintrag wieder weg; Umgezogenes bleibt auffindbar */
    return e;
}
static WORD zurueck(void)                       /* j.q (im Muell) an den alten Ort */
{
    char *s = j.s, *n = name(j.q); short f; WORD i, a; BYTE gut = 0;
    if ((a = FileAttr(j.q, 0, 0)) == 0xFFFF) return RD_ERR_NOTFOUND;
    lst(j.l); if ((f = FileOpen(j.l, FO_READ)) < 0) return LastError();
    j.rn = j.rp = 0;
    while (zeile(f, s, sizeof j.s)) {            /* der letzte Eintrag gilt */
        for (i = 0; s[i] && s[i] != '|'; i++) ;
        if (!s[i]) continue;
        s[i] = 0; if (gleich(s, n) && s[i + 1] && s[i + 2] == ':') { scpy(j.z, s + i + 1, PL); gut = 1; }
    }
    FileClose(f);
    if (!gut) return RD_ERR_NOTFOUND;
    if ((i = anlegen(j.z, 0)) != 0) return i;    /* den Ordner gibt es vielleicht nicht mehr */
    return baum(a, A_UM);
}

/* ---- Der Auftrag ---- */
static BYTE guter_name(const char *s)                  /* 8.3 ohne Sonderzeichen */
{
    static const char v[] = "\\/:*?\"<>|+,;=[] "; WORD i, p = 0, l = 0; const char *q;
    if (!*s || *s == '.') return 0;
    for (i = 0; s[i]; i++) {
        if (s[i] == '.') { if (p++) return 0; l = 0; continue; }
        for (q = v; *q; q++) if (*q == s[i]) return 0;
        if ((BYTE)s[i] < ' ' || ++l > (p ? 3U : 8U)) return 0;
    }
    return 1;
}
static WORD einname(void)                         /* umbenennen (Name in j.nm), neuer Ordner; j.ziel = neuer Name, Ein/Aus */
{
    WORD at, e; BYTE um = (BYTE)(j.art == FJ_RENAME), fr = (BYTE)(j.fl & FJF_FRAGE);
    if (um) {
        kop(j.q, j.o); if (!haenge(j.q, j.nm)) return fehler(j.nm, E_LANG);
        if ((at = FileAttr(j.q, 0, 0)) == 0xFFFF) return fehler(j.q, RD_ERR_NOTFOUND);
        if (!sicher(j.q, at)) return RD_ERR_ABORT;
        if (!j.ziel[0]) kop(j.ziel, j.nm);
    }
    for (;;) {
        if (fr && (!InputBox(j.w, txt(um ? X_NAME : X_ORDNER), txt(X_TITEL), j.ziel, 13) || !j.ziel[0])) return RD_ERR_ABORT;
        for (e = 0; j.ziel[e]; e++) j.ziel[e] = gr(j.ziel[e]);
        kop(j.z, j.o);
        if (!guter_name(j.ziel)) e = E_NAME;
        else if (!haenge(j.z, j.ziel)) e = E_LANG;
        else if (um && gleich(j.q, j.z)) return 0;
        else if (da(j.z)) e = E_DA;
        else e = um ? FileRename(j.q, j.z) : DirMake(j.z);
        if (!e) { j.fertig = 1; return 0; }
        fehler(j.ziel, e);
        if (!fr || (e != E_NAME && e != E_DA)) return e;   /* Name passt nicht: noch einmal fragen */
    }
}
static WORD wohin(void)                           /* Zielordner j.ziel erfragen, ergaenzen, pruefen: "X:\...\" */
{
    char *t = j.l, *z = j.ziel; WORD l, e;
    if ((j.fl & FJF_FRAGE) && (!InputBox(j.w, txt(j.art == FJ_COPY ? X_NACHK : X_NACHV), txt(X_TITEL), z, 80) || !z[0])) return RD_ERR_ABORT;
    if (slen(j.o) + slen(z) > 2 * PMAX - 24) return fehler(z, E_LANG);
    if (z[1] == ':') { kop(t, z); if (z[2] != '\\') { t[2] = '\\'; kop(t + 3, z + 2); } }
    else {                                        /* "\X" auf diesem Laufwerk, "X" unter diesem Ordner */
        if (slen(j.o) + slen(z) > PMAX - 12) return fehler(z, E_LANG);
        kop(t, j.o); if (z[0] == '\\') t[2] = 0;
        an(t, z);
    }
    t[0] = gr(t[0]); l = slen(t); if (l > 3 && t[l - 1] == '\\') t[--l] = 0;
    if (l > OMAX) return fehler(t, E_LANG);
    if (l > 3) {
        if ((e = FileAttr(t, 0, 0)) == 0xFFFF) {
            fmt(txt(X_ANLEG), t);
            if (!(j.fl & FJF_STILL) && frage(MB_YESNO | MB_ASK) != ID_YES) return RD_ERR_ABORT;
            if ((e = anlegen(t, 1)) != 0) return fehler(t, e);
        } else if (!(e & FA_DIR)) return fehler(t, E_DA);
        an(t, "\\");
    }
    kop(z, t);
    return 0;
}
static LPCSTR folgt(LPCSTR n) { while (*n++) ; return n; }   /* naechster Name der Liste */
static BYTE quelle(LPCSTR n) { fern(j.nm, n, sizeof j.nm); kop(j.q, j.o); return haenge(j.q, j.nm); }
static WORD arbeite(LPCSTR namen, WORD attr)
{
    LPCSTR n; WORD k, at, e; BYTE pk, imp;
    if (j.art == FJ_RENAME || j.art == FJ_MKDIR) return einname();
    for (n = namen, k = 0; *n; n = folgt(n)) k++;
    if (!k) return 0;
    if (j.art < FJ_COPY || (j.art > FJ_RESTORE && j.art != FJ_ATTR)) return RD_ERR_NOTSUP;
    scpy(j.pk, j.o, 3); scpy(j.pk + 2, "\\PAPIERK", 10);
    imp = in(j.pk, j.o);                          /* im Muell selbst */
    if (j.art == FJ_TRASH) {
        pk = (BYTE)(!imp && !DriveInfo((WORD)((j.o[0] - '@') | DI_NURTYP), &j.di) && j.di.typ == DT_HARD);
        for (n = namen; *n; n = folgt(n)) if (quelle(n) && gleich(j.q, j.pk)) pk = 0;
        if (!pk) j.art = FJ_DELETE;               /* Diskette, Netz oder der Muell selbst: endgueltig, die Frage sagt es */
    }
    if (j.art <= FJ_MOVE) {
        if ((e = wohin()) != 0) return e;
        if (gleich(j.ziel, j.o) && (j.art == FJ_MOVE || !(j.fl & FJF_KOPIE))) return 0;
    } else if (j.art <= FJ_TRASH && (j.fl & FJF_FRAGE)) {
        fern(j.nm, namen, sizeof j.nm);
        fmt(k > 1 ? zahl(k) : j.nm, ""); if (k > 1) dazu(txt(X_STUECK));
        dazu(txt(j.art == FJ_TRASH ? X_FMUELL : X_FWEG));
        if (frage(MB_YESNO | MB_WARN) != ID_YES) return RD_ERR_ABORT;
    }
    if (j.art != FJ_COPY && j.art != FJ_RESTORE) for (n = namen; *n; n = folgt(n)) {   /* vorher alle pruefen */
        if (!quelle(n)) return fehler(j.nm, E_LANG);
        if ((at = FileAttr(j.q, 0, 0)) != 0xFFFF && (j.art != FJ_ATTR || (at & FA_SYSTEM)) && !sicher(j.q, at)) return RD_ERR_ABORT;
    }
    for (j.pn = MemAvail(MEMA_KONV) > 80000UL ? 16384 : 4096; j.pn >= 1024 && !(j.hp = MemAlloc(j.pn, MEM_MOVABLE)); j.pn >>= 1) ;   /* viel nur, wenn dafuer nichts verworfen wird */
    if (!j.hp || !(j.p = (BYTE FAR *)MemLock(j.hp))) return fehler(j.q, RD_ERR_NOMEM);
    j.t0 = TickCount(); CursorBusy(TRUE); e = 0;
    for (n = namen; *n && !e; n = folgt(n)) {
        if (!quelle(n)) e = E_LANG;
        else if ((at = FileAttr(j.q, 0, 0)) == 0xFFFF) e = LastError() == RD_ERR_NODISK ? RD_ERR_NODISK : RD_ERR_NOTFOUND;
        else if (j.art == FJ_TRASH && !j.ohne) {
            if ((e = papier(at)) == E_LISTE) {    /* z. B. Platte voll: sonst liesse sich gerade dann nichts loeschen */
                quelle(n); e = LastError() == RD_ERR_WPROT ? RD_ERR_WPROT : RD_ERR_FULL;
                if (!(j.fl & FJF_STILL)) { fmt("%s", j.q); dazu(txt(X_OHNE)); if (frage(MB_YESNO | MB_WARN | MB_DEFNO) == ID_YES) { j.ohne = 1; e = baum(at, A_WEG); } else e = RD_ERR_ABORT; }
            }
        } else if (j.art == FJ_TRASH) e = baum(at, A_WEG);
        else if (j.art == FJ_RESTORE) e = zurueck();
        else if (j.art == FJ_ATTR) { if (FileAttr(j.q, attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_ARCH), 1) == 0xFFFF) e = LastError(); }
        else if (j.art == FJ_DELETE) e = baum(at, A_WEG);
        else {
            kop(j.z, j.ziel);
            if (!haenge(j.z, j.nm)) e = E_LANG; else if (gleich(j.q, j.z) && !frei(j.z)) e = E_DA;
            else e = baum(at, (BYTE)(j.art == FJ_MOVE ? A_UM : A_KOPIE));
        }
        if (!e) j.fertig++;
    }
    if (e) fehler(j.q, e);
    if (imp && j.art != FJ_COPY) aufraeumen();
    return e;
}
static void melden(char q, char z)                /* alle anderen Programme: auf diesen Laufwerken hat sich etwas geaendert */
{
    static TASKINFO ti; HTASK k, ich = TaskSelf(); WORD m = MsgRegister(FJ_MELDUNG);
    if (m) for (k = TaskFirst(&ti); k; k = TaskNext(k, &ti)) if (k != ich) PostTask(k, m, (WORD)((BYTE)gr(q) | (BYTE)gr(z) << 8), 0);
}
static BYTE warten(void)                          /* bis der Vorgang eines anderen Programms fertig ist; 0 = abgebrochen */
{
    TASKINFO ti; HTASK k; MSG m;
    for (;;) {
        for (k = TaskFirst(&ti); k && k != belegt; k = TaskNext(k, &ti)) ;
        if (!belegt || !k) return 1;              /* frei, oder jenes Programm wurde beendet */
        if (k == TaskSelf()) { SetLastError(RD_ERR_BUSY); return 0; }
        while (PeekMessage(&m, 1)) {
            if (m.msg == M_QUIT || (m.msg == M_KEY && m.p1 == K_ESC)) { SetLastError(RD_ERR_ABORT); return 0; }
            if (m.msg == M_PAINT || m.msg == M_ERASEBKGND || m.msg == M_TIMER) DispatchMessage(&m);
        }
        TaskYield();
    }
}
BOOL RDEXPORT k_FileJob(HWND w, FILEJOB FAR *a)
{
    WORD e, i; BYTE *p; static SYSINFO si;
    if (!a || a->groesse < sizeof(FILEJOB) || !a->ordner || a->ordner[1] != ':' || (a->art != FJ_MKDIR && !a->namen)) { SetLastError(RD_ERR_HANDLE); return FALSE; }
    a->fertig = 0;
    if (!warten()) return FALSE;
    belegt = TaskSelf();
    for (p = (BYTE *)&j, i = 0; i < sizeof(JOB); i++) p[i] = 0;
    j.w = w; j.art = a->art; j.fl = a->flags; j.en = (BYTE)(LangGet() == RD_LANG_EN); if (j.fl & FJF_ALLE) j.alle = 1;
    fern(j.o, a->ordner, PL); j.o[0] = gr(j.o[0]); fern(j.ziel, a->ziel, 80); if (a->namen) fern(j.nm, a->namen, sizeof j.nm);
    KernInfo(&si); kop(j.heim, si.home); i = slen(j.heim); if (i > 3) j.heim[i - 1] = 0; else j.heim[0] = 0;
    e = arbeite(a->namen, a->attr);
    CursorBusy(FALSE);
    if (j.dlg && IsWindow(j.dlg)) { DestroyWindow(j.dlg); if (w && IsWindow(w)) SetActive(w); }
    if (j.hp) { if (j.p) MemUnlock(j.hp); MemFree(j.hp); }
    for (i = 0; i < j.mn; i++) PostTask(TaskSelf(), j.m[i].msg, j.m[i].p1, j.m[i].p2);
    dbg(e ? "Ende mit Fehler " : "fertig ", zahl(e ? e : j.fertig));
    if (j.fertig || j.n) melden(j.o[0], j.art <= FJ_MOVE ? j.ziel[0] : j.z[0]);
    for (i = 0; i < 80; i++) a->ziel[i] = j.ziel[i];
    a->fertig = j.fertig; a->art = j.art; if (j.ueb && !e) a->flags |= FJF_REST;
    belegt = 0; SetLastError(e);
    return (BOOL)!e;
}

static void RDEXPORT ende(void) { }
static struct { WORD n; FARPROC f[2]; } ext = { 2, { (FARPROC)ende, (FARPROC)k_FileJob } };
void FAR * RDAPI RdModInit(void) { return &ext; }
