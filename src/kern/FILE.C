/* FILE.C - Dateien, Laufwerke, Diskettenwechsel, INT 24h, Profile (INI), Zwischenablage
 *
 * Alle DOS-Aufrufe gehen ueber dos21(): INT 24h ist auf "Fail" gestellt
 * (KASM.ASM), der Kern fragt selbst nach ("Bitte Diskette einlegen") und
 * wiederholt. So erscheint nie "Abort, Retry, Fail". Die Abfrage ist bis
 * Phase 4 ein Text ueber das BIOS, danach ein Dialog. */
#include "KERN.H"

static KREGS kin;
static WORD clipown;                              /* Task, der die Zwischenablage offen hat */
static BYTE fown[64];                             /* DOS-Handle -> Task */
static char msg[64];                              /* "Bitte Diskette <11> in Laufwerk A: einlegen" */

/* ---- Abfrage an den Benutzer -------------------------------------------- */
static void bios_out(LPCSTR s)
{
    for (; *s; s++) { kr.ax = 0x0E00 | (BYTE)*s; kr.bx = 0x0007; rd_int(0x10, &kr); }
}
static WORD mn;
static void put(LPCSTR s) { while (*s && mn < sizeof msg - 1) msg[mn++] = *s++; msg[mn] = 0; }
/* "Bitte Diskette einlegen": Text auf COM1 (Tests) und im Bild, dann auf Eingabe (1) oder Esc (0)
   warten. Laeuft mitten in einem Kernaufruf: BIOS-Tastatur, keine Nachrichtenschleife, kein
   Taskwechsel. Laeuft die Grafik, zeichnet RDUSER einen Kasten (k_wnd Art 4, in der eingestellten
   Sprache), sonst Text ueber das BIOS. */
static int ask_insert(WORD drive, LPCSTR label)  /* drive 0 = A: */
{
    static char lw[] = "A:";
    int g; WORD t = 0;
    if (k_ende.zahl[k_cur] & RDENDE_STILL) return 0;   /* DiskAsk(FALSE): dieses Programm will den Fehler, keine Frage */
    lw[0] = (char)('A' + drive);
    mn = 0;
    if (drive == FR_INI) { put(label); put(" nicht gespeichert (Schreibschutz, voll?)"); }
    else if (drive == FR_MODUL) { put(label); put(": Modul nicht ladbar"); }
    else {
        put("Bitte Diskette "); if (label && *label) { put(label); put(" "); }
        put("in Laufwerk "); put(lw); put(" einlegen");
    }
    k_out(msg, 0);
    if (!(g = k_wnd && k_wnd(4, drive, 0, 1, (DWORD)label) != 0)) { bios_out("\r\n"); bios_out(msg); bios_out(" [Enter/Esc]\r\n"); }
    for (;;) {
        kr.ax = 0x0100; rd_int(0x16, &kr);
        if (!(kr.flags & 0x40)) {                 /* ZF = 0: Taste da */
            kr.ax = 0x0000; rd_int(0x16, &kr);
            if ((BYTE)kr.ax == 13 || (BYTE)kr.ax == 27) break;
        } else rd_idle();
        if (drive == FR_INI && ++t > 400) break;  /* nur ein Hinweis: haelt nichts auf */
    }
    if (g) k_wnd(4, 0, 0, 0, 0);
    g = (BYTE)kr.ax == 13;
    k_out(g ? "Enter" : "Esc", 2);
    return g;
}

/* RD2 auf der Festplatte ist gegliedert (24.12.2026): <RD2>\SYSTEM, TREIBER, PROG, DEMO. HomePath baut den Pfad im n-ten Ordner
 * (0 = RD2-Ordner selbst). Steht <RD2>\NAME beim Lesen nicht direkt im Ordner, sucht dos21 in den Unterordnern: <RD2>\NAME gilt
 * ueberall weiter, eine Datei direkt im RD2-Ordner geht vor. Anlegen, Schreiben, Loeschen und Suchen nehmen den Pfad, wie er ist. */
WORD RDK HomePath(WORD n, LPCSTR name, LPSTR ziel, WORD len)
{
    const char *o = "\0SYSTEM\\\0TREIBER\\\0PROG\\\0DEMO\\"; LPSTR e = ziel + len; WORD i = 0;
    if (n > 4 || (n && (k_home[0] | 0x20) < 'c') || len < 13 + sizeof k_home + 8) return 0;
    while (n--) while (*o++) ;
    while (k_home[i]) *ziel++ = k_home[i++];
    while (*o) *ziel++ = *o++;
    while ((*ziel = *name++) != 0) if (++ziel == e) return 0;
    return 1;
}
static int unter(WORD n)                          /* kin auf den n-ten Unterordner stellen, 0 = kein Pfad <RD2>\NAME oder keiner mehr */
{
    static char p[96]; static LPCSTR r; WORD i;
    if (n == 1) {
        r = (LPCSTR)MK_FP(kin.ds, kin.dx);
        for (i = 0; k_home[i]; i++) if ((*r++ | 0x20) != (k_home[i] | 0x20)) return 0;
        for (i = 0; r[i]; i++) if (r[i] == '\\' || i > 11) return 0;
    }
    kin.dx = (WORD)p; kin.ds = FP_SEG((void __far *)&kr);
    return HomePath(n, r, p, sizeof p);
}
static BYTE nein;                                 /* Esc in der Frage, die DOS selbst ausgeloest hat: nicht gleich noch einmal */
WORD __cdecl k_einlegen(WORD lw) { return !(nein = (BYTE)!ask_insert(lw & 0xFF, 0)); }   /* INT 2Fh AX=4A00h (KASM.ASM) */
/* ---- DOS-Aufruf mit Fehlerbehandlung --------------------------------------- */
static int dos21(void)
{
    WORD u = 0;
    kin = kr; if (nein == 2) goto leer; nein = 0;   /* prep: abgelehnt */
    for (;;) {
        kr = kin;
        k_crit = 0;
        rd_int(0x21, &kr);
        if (!CARRY) return 1;
        if (k_crit) {
            WORD code = k_crit - 1, drv = k_critdrv & 0xFF;
            if (code == 0) { k_lasterr = RD_ERR_WPROT; return 0; }
            if (code == 2 && drv < 2) {           /* Laufwerk nicht bereit */
                if (!nein && ask_insert(drv, 0)) continue;
            leer:
                nein = 0; k_lasterr = RD_ERR_NODISK; return 0;
            }
            k_lasterr = RD_ERR_DISK; return 0;
        }
        switch (kr.ax) {
        case 2: case 3: case 18: if ((kin.ax & 0xFF03) == 0x3D00 && unter(++u)) continue; k_lasterr = RD_ERR_NOTFOUND; break;
        case 4: k_lasterr = RD_ERR_FULL; break;
        case 5: k_lasterr = RD_ERR_WPROT; break;
        case 8: k_lasterr = RD_ERR_NOMEM; break;
        default: k_lasterr = RD_ERR_DISK;
        }
        return 0;
    }
}

int k_dos(void) { return dos21(); }
int k_askdisk(WORD drive, LPCSTR label) { return ask_insert(drive, label); }

/* 440Eh: 1 = im einzigen Diskettenlaufwerk gilt der andere Buchstabe; 440Fh: umschalten (d 1 = A:) */
static int gilt(WORD ax, WORD d) { kr.ax = ax; kr.bx = d; rd_int(0x21, &kr); return !CARRY && (BYTE)kr.ax && (BYTE)kr.ax != d; }
/* Ein Laufwerk fuer A: und B:? Dann selbst fragen, bevor DOS es tut. Esc oder DiskAsk(FALSE): nicht umschalten, der folgende dos21()
   meldet RD_ERR_NODISK ohne zweite Frage (29.12.2026; vorher lief der Zugriff trotzdem, und A: blieb danach gesperrt). */
static void prep(LPCSTR path)
{
    WORD d;
    if (path && path[0] && path[1] == ':') d = (WORD)((path[0] | 0x20) - 'a');
    else { kr.ax = 0x1900; rd_int(0x21, &kr); d = kr.ax & 0xFF; }
    if (d > 1) return;
    if (!gilt(0x440E, d + 1)) return;
    if (ask_insert(d, 0)) gilt(0x440F, d + 1); else nein = 2;
}
#define SETNAME(p) (kr.dx = FP_OFF(p), kr.ds = FP_SEG(p))

/* ---- Dateien ---------------------------------------------------------------- */
WORD profile_flush(void); static BYTE pin2(void);
#define PFL0() if (!pin2()) profile_flush()   /* INI-Zwischenspeicher vorher schreiben (Profile unten) */
short RDK FileOpen(LPCSTR name, WORD mode)
{
    PFL0(); prep(name);
    kr.ax = 0x3D00 | (mode & 0x73); SETNAME(name);
    if (!dos21()) return -1;
    if (kr.ax < 64) fown[kr.ax] = (BYTE)k_cur;
    return (short)kr.ax;
}
short RDK FileCreate(LPCSTR name, WORD attr)
{
    PFL0(); prep(name);
    kr.ax = 0x3C00; kr.cx = attr; SETNAME(name);
    if (!dos21()) return -1;
    if (kr.ax < 64) fown[kr.ax] = (BYTE)k_cur;
    return (short)kr.ax;
}
WORD RDK FileRead(short f, void FAR *buf, WORD n)
{
    kr.ax = 0x3F00; kr.bx = f; kr.cx = n; SETNAME(buf); k_lasterr = 0;   /* 0 Bytes: LastError 0 = Dateiende, sonst Lesefehler */
    return dos21() ? kr.ax : 0;
}
WORD RDK FileWrite(short f, const void FAR *buf, WORD n)
{
    kr.ax = 0x4000; kr.bx = f; kr.cx = n; SETNAME(buf);
    if (!dos21()) return 0;
    if (kr.ax < n) k_lasterr = RD_ERR_FULL;
    return kr.ax;
}
long RDK FileSeek(short f, long pos, WORD art)
{
    kr.ax = 0x4200 | (art & 3); kr.bx = f; kr.cx = (WORD)((DWORD)pos >> 16); kr.dx = (WORD)pos;
    return dos21() ? (long)(((DWORD)kr.dx << 16) | kr.ax) : -1L;
}
WORD RDK FileClose(short f)
{
    kr.ax = 0x3E00; kr.bx = f;
    if (f >= 0 && f < 64) fown[f] = 0;
    return dos21() ? 0 : k_lasterr;
}
static WORD mitname(LPCSTR n, WORD ax) { prep(n); kr.ax = ax; SETNAME(n); return dos21() ? 0 : k_lasterr; }
WORD RDK FileDelete(LPCSTR name)  { PFL0(); return mitname(name, 0x4100); }
WORD RDK FileRename(LPCSTR a, LPCSTR b)
{
    PFL0(); prep(a); kr.ax = 0x5600; SETNAME(a); kr.di = FP_OFF(b); kr.es = FP_SEG(b);
    return dos21() ? 0 : k_lasterr;
}
static void setdta(FINDDATA FAR *fd) { kr.ax = 0x1A00; SETNAME(fd); rd_int(0x21, &kr); }
WORD RDK FileFindFirst(LPCSTR muster, WORD attr, FINDDATA FAR *fd)
{
    PFL0(); prep(muster); setdta(fd);
    kr.ax = 0x4E00; kr.cx = attr; SETNAME(muster);
    return dos21() ? 0 : k_lasterr;
}
WORD RDK FileFindNext(FINDDATA FAR *fd) { setdta(fd); kr.ax = 0x4F00; return dos21() ? 0 : k_lasterr; }
WORD RDK FileAttr(LPCSTR name, WORD neu, WORD setzen)
{
    PFL0();
    prep(name); kr.ax = setzen ? 0x4301 : 0x4300; kr.cx = neu; SETNAME(name);
    return dos21() ? kr.cx : 0xFFFF;
}
WORD RDK DirMake(LPCSTR n)   { return mitname(n, 0x3900); }
WORD RDK DirRemove(LPCSTR n) { return mitname(n, 0x3A00); }
WORD RDK DirChange(LPCSTR n)
{
    if (n[0] && n[1] == ':') { kr.ax = 0x0E00; kr.dx = (WORD)((n[0] | 0x20) - 'a'); rd_int(0x21, &kr); }
    return mitname(n, 0x3B00);
}
WORD RDK DirGet(WORD drive, LPSTR buf)
{
    WORD d = drive;
    if (!d) { kr.ax = 0x1900; rd_int(0x21, &kr); d = (kr.ax & 0xFF) + 1; }
    buf[0] = (char)('A' + d - 1); buf[1] = ':'; buf[2] = '\\';
    kr.ax = 0x4700; kr.dx = d; kr.si = FP_OFF(buf) + 3; kr.ds = FP_SEG(buf);
    return dos21() ? 0 : k_lasterr;
}

/* Seriennummer und Name des Datentraegers (INT 21h 6900h). 0 = ok */
static int strncmp_k(const char *a, const char *b) { while (*b && *a == *b) a++, b++; return *b || *a; }
/* Seriennummer/Name der eingelegten Diskette aus dem Bootsektor (INT 25h: der Treiber
   prueft dabei den Wechsel; 6900h lieferte unter FreeDOS manchmal die alte Diskette). */
static BYTE bootsek[512];
static DWORD ms; static char mlab[12];           /* DriveInfo, DiskRequest, ProfileGetInt (nie gleichzeitig) */
static WORD media(WORD drive, DWORD *serial, char *label)
{
    WORD i, e;
    if (gilt(0x440E, drive + 1)) gilt(0x440F, drive + 1);          /* Phantomlaufwerk ohne DOS-Text umschalten */
    for (i = 0; i < 3; i++) if (!(e = rd_absread(drive, bootsek))) break;   /* Motor anlaufen lassen */
    if (e) return k_lasterr = ((e & 0xFF) == 2) ? RD_ERR_NODISK : RD_ERR_DISK;
    *serial = bootsek[0x26] == 0x29 ? *(DWORD *)(bootsek + 0x27) : 0;
    if (label) {
        for (i = 0; i < 11; i++) label[i] = bootsek[0x26] == 0x29 ? bootsek[0x2B + i] : ' ';
        label[11] = 0;
        for (i = 11; i > 0 && label[i - 1] == ' '; i--) label[i - 1] = 0;
        if (!strncmp_k(label, "NO NAME")) label[0] = 0;
    }
    return 0;
}
WORD k_media(WORD drive, DWORD *serial, char *label) { return media(drive, serial, label); }

WORD RDK DriveInfo(WORD drive, DRIVEINFO FAR *di)       /* drive 1 = A: */
{
    WORD i, d = drive & 0xFF;
    BYTE FAR *p = (BYTE FAR *)di;
    for (i = 0; i < sizeof(DRIVEINFO); i++) p[i] = 0;
    if (!d) { kr.ax = 0x1900; rd_int(0x21, &kr); d = (kr.ax & 0xFF) + 1; }
    kr.ax = 0x4408; kr.bx = d; rd_int(0x21, &kr);
    di->typ = CARRY ? DT_NONE : (kr.ax == 0 && d <= 2 ? DT_FLOPPY : DT_HARD);   /* Wechselmedium ab C: (USB-Stick, RDUSB.SYS): kein INT 13h, keine Wechselleitung (09.12.2026) */
    kr.ax = 0x4409; kr.bx = d; rd_int(0x21, &kr);
    if (!CARRY && (kr.dx & 0x1000)) di->typ = DT_NET;
    else if (!CARRY && d <= 2 && !(kr.dx & 0x8000) && di->typ == DT_HARD) di->typ = DT_FLOPPY;   /* A: und B: sind bei DOS immer Disketten, ausser mit SUBST; FreeDOS 2046 nennt das Startlaufwerk A: fest (27.12.2026) */
    if (di->typ == DT_NET) { kr.ax = 0x150B; kr.bx = 0; kr.cx = d - 1; rd_int(0x2F, &kr); if (kr.bx == 0xADAD && kr.ax) di->typ = DT_CDROM; }   /* RDCD.COM oder MSCDEX (22.12.2026) */
    if (gilt(0x440E, d)) di->flags |= DI_PHANTOM;
    if (di->typ == DT_FLOPPY) {
        if (di->flags & DI_PHANTOM) return 0;     /* nicht nachfragen */
        kr.ax = 0x1600; kr.dx = d - 1; rd_int(0x13, &kr);   /* Wechselleitung (AT), ohne Zugriff */
        if ((kr.ax >> 8) == 6) { di->flags |= DI_CHANGE; kr.ax = 0x0D00; rd_int(0x21, &kr); }   /* DOS-Puffer verwerfen */
    }
    if (drive & DI_NURTYP) return 0;
    kr.ax = 0x3600; kr.dx = d;
    if (!dos21() || kr.ax == 0xFFFF) return k_lasterr ? k_lasterr : RD_ERR_NOTFOUND;
    di->frei = (DWORD)kr.ax * kr.cx * kr.bx;
    di->gesamt = (DWORD)kr.ax * kr.cx * kr.dx;
    if (di->typ == DT_HARD) {                     /* FAT32 ueber 2 GB: 36h kappt, 7303h (FAT32-Kern) zaehlt richtig (PLAN_FS) */
        static char w[4] = "?:\\"; static DWORD x[11]; WORD sh, i;
        w[0] = (char)('@' + d); kr.ax = 0x7303; SETNAME(w); kr.di = FP_OFF(x); kr.es = FP_SEG(x); kr.cx = sizeof x; rd_int(0x21, &kr);
        if (!CARRY && kr.ax != 0x7300) {          /* Clustergroesse ist eine Zweierpotenz: schieben statt rechnen */
            WORD a = (WORD)x[1], b = (WORD)x[2];
            for (sh = 0; a > 1; a >>= 1) sh++;
            for (; b > 1; b >>= 1) sh++;
            for (i = 3; i <= 4; i++) { DWORD v = x[i]; WORD k; for (k = 0; k < sh && !(v & 0x80000000UL); k++) v <<= 1; if (k < sh) v = 0xFFFFFFFFUL; x[i] = v; }
            di->frei = x[3]; di->gesamt = x[4];   /* ueber 4 GB: Hoechstwert */
        }
    }
    if (di->typ == DT_FLOPPY) {
        DWORD kb = di->gesamt >> 10;
        di->format_kb = kb > 2000 ? 2880 : kb > 1300 ? 1440 : kb > 1000 ? 1200 : kb > 600 ? 720 : kb > 300 ? 360 : 180;
    }
    if (!media(d - 1, &ms, mlab)) { di->serial = ms; for (i = 0; i < 12; i++) di->label[i] = mlab[i]; }
    return 0;
}

WORD RDK DiskRequest(WORD drive, DWORD serial, LPCSTR label)   /* drive 1 = A: */
{
    WORD i;
    for (;;) {
        /* Seriennummer UND Name vergleichen: zwei im selben Moment formatierte Disketten
           koennen dieselbe Seriennummer haben */
        if (!media(drive - 1, &ms, mlab) && ms == serial) {
            kr.ax = 0x0D00; rd_int(0x21, &kr);    /* DOS haelt sonst das Verzeichnis der vorigen Diskette (INT 25h liest daran vorbei): Datei nicht gefunden */
            if (!label || !*label) return 0;
            for (i = 0; i < 11 && label[i] == mlab[i] && mlab[i]; i++) ;
            if (label[i] == mlab[i] || (i == 11)) return 0;
        }
        if (!ask_insert(drive - 1, label)) return k_lasterr = RD_ERR_NODISK;
    }
}

static int pgleich(LPCSTR a, LPCSTR b);
WORD RDK FileBeside(LPCSTR name, LPSTR d)         /* name mit .$$$, .$$0 .. .$$9: der erste, den es noch nicht gibt; nie name selbst */
{
    WORD i, j; char c;
    for (i = 0; i < 76 && name[i]; i++) d[i] = name[i];
    if (name[i]) return k_lasterr = RD_ERR_HANDLE;   /* zu lang: nicht abschneiden (anderer Name) */
    for (j = i; j > 0 && d[j - 1] != '.' && d[j - 1] != '\\' && d[j - 1] != ':'; j--) ;
    if (j > 0 && d[j - 1] == '.') i = j - 1;
    if (i > 75) return k_lasterr = RD_ERR_HANDLE;   /* d hat 80 Bytes */
    d += i; d[0] = '.'; d[1] = d[2] = d[3] = '$'; d[4] = 0;
    for (c = '0'; ; d[3] = c++) {
        if (!pgleich(d - i, name) && FileAttr(d - i, 0, 0) == 0xFFFF) return k_lasterr == RD_ERR_NOTFOUND ? 0 : k_lasterr;
        if (c > '9') return k_lasterr = RD_ERR_FULL;
    }
}
/* Nach einem Ausfall mittendrin liegt mindestens eine ganze Fassung da (alt als .$$0) */
WORD RDK FileReplace(LPCSTR neu, LPCSTR name)
{
    char *alt = (char *)bootsek + 80; WORD at, i;   /* bootsek ist hier frei (kein media) */
    alt[0] = 0;
    if ((at = FileAttr(name, 0, 0)) == 0xFFFF) { if (k_lasterr != RD_ERR_NOTFOUND) return k_lasterr; }   /* darf fehlen */
    else if (at & 0x11) return k_lasterr = RD_ERR_WPROT;   /* schreibgeschuetzt, Ordner */
    else if (FileBeside(name, alt) || FileRename(name, alt)) return k_lasterr;
    if (FileRename(neu, name)) { i = k_lasterr; if (alt[0]) FileRename(alt, name); return k_lasterr = i; }
    if (alt[0]) { FileDelete(alt); if (at & 6) FileAttr(name, at, 1); }   /* versteckt, System wie vorher */
    return 0;
}
WORD RDK FileSaveSafe(LPCSTR name, const void FAR *buf, DWORD n)
{
    char *tmp = (char *)bootsek; WORD i; short f; const BYTE FAR *p = (const BYTE FAR *)buf;
    PFL0();                                       /* Audit 24.11.: INI vorher schreiben, sonst belegt deren FileSaveSafe tmp mit */
    if (FileBeside(name, tmp) || (f = FileCreate(tmp, 0)) < 0) return k_lasterr;   /* fremde Dateien .$$$ nie anfassen */
    while (n) {
        WORD k = n > 32768UL ? 32768U : (WORD)n;
        if (FileWrite(f, p, k) != k) { i = k_lasterr; FileClose(f); goto weg; }
        p = (const BYTE FAR *)((const BYTE __huge *)p + k);
        n -= k;
    }
    if (FileClose(f)) i = k_lasterr ? k_lasterr : RD_ERR_FULL;   /* Fehler erst beim Schliessen: Original behalten */
    else if (!FileReplace(tmp, name)) return 0;
    else i = k_lasterr;
weg:
    FileDelete(tmp); return k_lasterr = i;
}

void file_owner_close(WORD task)
{
    WORD i;
    if (clipown == task) clipown = 0;             /* sonst bliebe die Ablage fuer alle gesperrt */
    for (i = 5; i < 64; i++) if (fown[i] == task && task) { kr.ax = 0x3E00; kr.bx = i; rd_int(0x21, &kr); fown[i] = 0; }
}

/* ---- Profile (INI) --------------------------------------------------------- */
#define PMAX 16384
static BYTE __far *pb; static WORD pn, pbig;      /* geladene Datei; pbig = groesser als PMAX */
/* Zwischenspeicher (29.10.2026, Karsten: Speichern in RDNET ratterte auf der Platte): die Datei bleibt bis zum
 * naechsten GetMessage/TaskYield (schedule ruft profile_flush) oder bis eine andere Datei kommt geladen,
 * Aenderungen werden dann einmal geschrieben. Unveraenderte Werte schreiben gar nicht. */
static char pname[80]; static BYTE pdirty, pin;
static BYTE lc(BYTE c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static void pfree(void);
static LPCSTR ppfad(LPCSTR f)                     /* nur Dateiname (ohne X: und \\): im RD2-Verzeichnis, nicht im aktuellen */
{
    return f[1] == ':' || *f == '\\' ? f : k_hpath(f);
}
static int pgleich(LPCSTR a, LPCSTR b) { while (lc((BYTE)*a) == lc((BYTE)*b)) { if (!*a) return 1; a++; b++; } return 0; }
static BYTE imram(void) { return (BYTE)(INIRAM[0] == INIRAM_DA && pgleich(pname, k_hpath(k_ini))); }   /* RD2.INI der Einrichtung im Speicher (INIRAM.H) */
static WORD perr;                                 /* letzter Schreibfehler, bis ProfileSave ihn abholt */
WORD profile_flush(void)
{
    WORD r = 0;
    if (!pb || pin) return 0;
    pin = 1; if (pdirty) r = FileSaveSafe(pname, pb, pn); pin = 0;
    if (pdirty && !r && imram()) INIRAM[0] = 0;   /* ausdruecklich auf Diskette gespeichert: gilt ab jetzt */
    pdirty = 0; pfree();
    if (r) { LPCSTR q, n; perr = r; for (n = q = pname; *q; q++) if (*q == '\\') n = q + 1; ask_insert(FR_INI, n); k_lasterr = r; }   /* nicht still verlieren (Schreibschutz, voll) */
    return r;
}
static BYTE pin2(void) { return (BYTE)(pin || !pb); }
static int pload(LPCSTR file)
{
    short f; void FAR *m; LPCSTR fp = ppfad(file); WORD i;
    if (pb && pgleich(pname, fp)) return 1;
    profile_flush(); fp = ppfad(file);            /* neu: das Schreiben benutzt den Puffer von k_hpath */
    for (i = 0; i < sizeof pname - 1 && fp[i]; i++) pname[i] = fp[i];
    pname[i] = 0;
    pn = 0; pb = 0;
    if (!(m = MemFixed(PMAX + 512))) return 0;
    pb = (BYTE __far *)m;
    pbig = 0;
    if (imram()) { BYTE __far *q = (BYTE __far *)MK_FP(INIRAM[1], 0); for (; pn < INIRAM[2]; pn++) pb[pn] = q[pn]; return 1; }
    pin = 1;
    if ((f = FileOpen(pname, FO_READ)) >= 0) { k_lasterr = 0; pn = FileRead(f, pb, PMAX); if (pn == PMAX && FileRead(f, pb + PMAX, 1)) pbig = 1; FileClose(f); }
    else if (k_lasterr == RD_ERR_NOTFOUND) k_lasterr = 0;   /* nur "gibt es nicht" heisst leer */
    pin = 0;
    if (k_lasterr) { pfree(); return 0; }         /* sonst nie mit halbem Inhalt neu schreiben */
    return 1;
}
static void pfree(void) { if (pb) mem_put(FP_SEG(pb)); pb = 0; }   /* Kernpuffer: ohne Besitzerpruefung */
/* Zeile ab Position i: Ende (ohne CR/LF) und Anfang der naechsten */
static WORD eol(WORD i) { while (i < pn && pb[i] != '\r' && pb[i] != '\n') i++; return i; }
static WORD nextl(WORD i) { i = eol(i); if (i < pn && pb[i] == '\r') i++; if (i < pn && pb[i] == '\n') i++; return i; }
static WORD skipsp(WORD i, WORD e) { while (i < e && (pb[i] == ' ' || pb[i] == '\t')) i++; return i; }
static int match(WORD i, WORD e, LPCSTR s, BYTE term)  /* pb[i..] == s (ohne Gross/Klein), dann term */
{
    while (*s) { if (i >= e || lc(pb[i]) != lc((BYTE)*s)) return 0; i++; s++; }
    i = skipsp(i, e);
    return i < e && pb[i] == term;
}
/* Sucht Abschnitt und Schluessel. *sec_end = hinter der letzten nicht leeren Zeile des
   Abschnitts (Einfuegestelle) oder 0xFFFF; Rueckgabe Zeilenanfang des Schluessels oder 0xFFFF */
static WORD pfind(LPCSTR sec, LPCSTR key, WORD *sec_end, WORD *val)
{
    WORD i = 0, e, a, nl, insec = 0, found = 0xFFFF;
    *sec_end = 0xFFFF;
    while (i < pn) {
        e = eol(i); a = skipsp(i, e); nl = nextl(i);
        if (a < e && pb[a] == '[') {
            insec = match(a + 1, e, sec, ']');
            if (insec) *sec_end = nl;
        } else if (insec && a < e) {
            *sec_end = nl;
            if (pb[a] != ';' && found == 0xFFFF && match(a, e, key, '=')) {
                found = i;
                while (pb[a] != '=') a++;
                *val = skipsp(a + 1, e);
            }
        }
        i = nl;
    }
    return found;
}
WORD RDK ProfileGetStr(LPCSTR file, LPCSTR sec, LPCSTR key, LPCSTR def, LPSTR buf, WORD len)
{
    static WORD se, v; WORD n = 0, e, l;
    if (!len) return 0;
    if (pload(file) && pfind(sec, key, &se, &v) != 0xFFFF) {
        e = eol(v);
        while (e > v && (pb[e - 1] == ' ' || pb[e - 1] == '\t')) e--;
        while (v < e && n + 1 < len) buf[n++] = pb[v++];
    } else if (def) while (def[n] && n + 1 < len) { buf[n] = def[n]; n++; }
    buf[n] = 0; l = n;
    return l;
}
short RDK ProfileGetInt(LPCSTR file, LPCSTR sec, LPCSTR key, short def)
{
    char *b = mlab; WORD i = 0, neg = 0; short v = 0;
    if (!ProfileGetStr(file, sec, key, "", b, sizeof mlab)) return def;
    if (b[0] == '-') { neg = 1; i = 1; }
    if (b[i] < '0' || b[i] > '9') return def;
    for (; b[i] >= '0' && b[i] <= '9'; i++) { if (v > 3275) return def; v = v * 10 + (b[i] - '0'); }   /* kein Ueberlauf (Audit 24.11.) */
    return neg ? -v : v;
}
/* Bytes in pb ab Stelle at durch s ersetzen (del Bytes entfernen); passt es nicht: pvoll = 1 */
static WORD pvoll;
static int pput(WORD at, WORD del, LPCSTR s1, LPCSTR s2, LPCSTR s3)
{
    WORD n = 0, i; LPCSTR p;
    for (p = s1; p && *p; p++) n++;
    for (p = s2; p && *p; p++) n++;
    for (p = s3; p && *p; p++) n++;
    if ((DWORD)pn - del + n > PMAX + 500) { pvoll = 1; return 0; }   /* DWORD: kein Ueberlauf bei langen Werten */
    if (n > del) for (i = pn; i > at + del; i--) pb[i - 1 + n - del] = pb[i - 1];
    else if (n < del) for (i = at + del; i < pn; i++) pb[i - del + n] = pb[i];
    pn = pn - del + n;
    for (p = s1; p && *p; p++) pb[at++] = *p;
    for (p = s2; p && *p; p++) pb[at++] = *p;
    for (p = s3; p && *p; p++) pb[at++] = *p;
    return 1;
}
WORD RDK ProfileSave(void) { WORD r; profile_flush(); r = perr; perr = 0; return r; }   /* auch, was unterwegs schon geschrieben wurde */
WORD RDK ProfileSetStr(LPCSTR file, LPCSTR sec, LPCSTR key, LPCSTR val)
{
    static WORD se, v; WORD line, r;
    if (!pload(file)) return k_lasterr ? k_lasterr : (k_lasterr = RD_ERR_NOMEM);
    if (pbig) { profile_flush(); return k_lasterr = RD_ERR_FULL; }   /* nie abgeschnitten zurueckschreiben */
    pvoll = 0;
    { LPCSTR q; DWORD m = 16; for (q = sec; *q; q++) m++; for (q = key; *q; q++) m++; for (q = val; q && *q; q++) m++;
      if (pn + m > PMAX + 500) { if (!pdirty) pfree(); return k_lasterr = RD_ERR_FULL; } }   /* vorher pruefen: kein halber Eintrag */
    line = pfind(sec, key, &se, &v);
    if (line != 0xFFFF) {
        WORD nl = nextl(line);
        if (val) { WORD e = eol(v), i = 0; while (v + i < e && val[i] && pb[v + i] == (BYTE)val[i]) i++;
                   if (v + i == e && !val[i]) return 0;   /* gleicher Wert: nichts schreiben */
                   pput(v, e - v, val, 0, 0); }
        else pput(line, nl - line, 0, 0, 0);    /* Schluessel loeschen */
    } else if (val) {
        if (se != 0xFFFF) {
            if (se > 0 && pb[se - 1] != '\n') { pput(se, 0, "\r\n", 0, 0); se += 2; }
            pput(se, 0, "\r\n", 0, 0);
            pput(se, 0, key, "=", val);           /* vor das CR/LF: "key=val\r\n" */
        } else {
            if (pn && pb[pn - 1] != '\n') pput(pn, 0, "\r\n", 0, 0);
            pput(pn, 0, "[", sec, "]\r\n");
            pput(pn, 0, key, "=", val);
            pput(pn, 0, "\r\n", 0, 0);
        }
    } else pvoll = 2;                             /* nichts zu loeschen: Datei nicht anfassen */
    if (pvoll) { r = pvoll == 1 ? (k_lasterr = RD_ERR_FULL) : 0; if (!pdirty) pfree(); return r; }   /* passt nicht: Datei unveraendert */
    pdirty = 1; (void)r;
    return 0;
}

/* ---- Zwischenablage -------------------------------------------------------- */
static HMEM clip[4];
BOOL RDK ClipOpen(HWND owner) { if (clipown && clipown != k_cur) return FALSE; clipown = k_cur; (void)owner; return TRUE; }
void RDK ClipClose(void)      { if (clipown == k_cur) clipown = 0; }
void RDK ClipEmpty(void)      { WORD i; for (i = 1; i < 4; i++) if (clip[i]) { MemFree(clip[i]); clip[i] = 0; } }
BOOL RDK ClipSet(WORD fmt, HMEM h)
{
    if (fmt < 1 || fmt > 3 || clipown != k_cur) return FALSE;
    if (clip[fmt] && clip[fmt] != h) MemFree(clip[fmt]);
    clip[fmt] = h;
    mem_share(h);                                 /* gehoert jetzt der Ablage */
    return TRUE;
}
void clip_done(void) { WORD c = clipown; clipown = 0; ClipEmpty(); clipown = c; }
HMEM RDK ClipGet(WORD fmt) { return (fmt >= 1 && fmt <= 3) ? clip[fmt] : 0; }

void file_api(void)
{
    kr.ax = 0x6700; kr.bx = 40; rd_int(0x21, &kr);      /* bis zu 40 Dateien gleichzeitig */
    KAPI(HomePath, HomePath); KAPI(FileOpen, FileOpen); KAPI(FileCreate, FileCreate); KAPI(FileRead, FileRead); KAPI(FileWrite, FileWrite);
    KAPI(FileSeek, FileSeek); KAPI(FileClose, FileClose); KAPI(FileDelete, FileDelete); KAPI(FileRename, FileRename);
    KAPI(FileFindFirst, FileFindFirst); KAPI(FileFindNext, FileFindNext); KAPI(FileAttr, FileAttr);
    KAPI(DirMake, DirMake); KAPI(DirRemove, DirRemove); KAPI(DirChange, DirChange); KAPI(DirGet, DirGet);
    KAPI(DriveInfo, DriveInfo); KAPI(DiskRequest, DiskRequest); KAPI(FileSaveSafe, FileSaveSafe); KAPI(FileBeside, FileBeside); KAPI(FileReplace, FileReplace);
    KAPI(ProfileGetStr, ProfileGetStr); KAPI(ProfileGetInt, ProfileGetInt); KAPI(ProfileSetStr, ProfileSetStr); KAPI(ProfileSave, ProfileSave);
    KAPI(ClipOpen, ClipOpen); KAPI(ClipClose, ClipClose); KAPI(ClipEmpty, ClipEmpty); KAPI(ClipSet, ClipSet); KAPI(ClipGet, ClipGet);
}
