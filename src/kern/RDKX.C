/* RDKX.C - Kern-Zusatz: Uhrzeit, Sprache, Ressourcen, Texte, Debugger.
 *
 * Verwerfbares Systemmodul (PF_DISCARD): der Kern traegt die Exporte in die API-Tabelle ein,
 * geladen wird bei Bedarf. So bleibt der Kern unter 44 KB.
 *
 * Ressourcen (SPEC.md 2.2, 6): das Verzeichnis steht im RD2-Block der Programmdatei. Gesucht wird
 * zuerst in LangGet(), dann Englisch, dann Sprache 0. Texte (RT_STRING Nr. 1) werden je Programm
 * einmal geladen und bleiben gesperrt im Speicher des Programms (endet es, gibt der Kern sie frei).
 * HINST 0 = Systemtexte aus DE.LNG bzw. EN.LNG im RD2-Verzeichnis ("RDL1", WORD Sprache, Tabelle).
 * Ressourcen von Modulen gehen noch nicht (HINST von Modulen und Tasks sind noch nicht getrennt).
 */
#include "RD2.H"
#include "RD2ORD.H"

#pragma pack(push, 1)
typedef struct { WORD typ, nr, lang, flags; DWORD off, len; } RESDIR;
#pragma pack(pop)

extern FARPROC FAR *_rd2api;
/* Vorrat, der das Verwerfen dieses Moduls ueberlebt: Block gehoert RD2 (MEM_SYSTEM), Zeiger steht im Kern (RDENDE.kx).
   Eintraege gelten, solange der Zaehler der Task (RDENDE.zahl) stimmt; endet sie, zaehlt der Kern ihn hoch. */
typedef struct {
    struct { BYTE FAR *p; WORD z, von, vz; } sc[RD_TASKS];   /* Texte je Programm; 0 = Systemtexte. von: wem der Block gehoert */
    WORD icn, ics;                                /* naechster Platz; Plaetze: 8, ab 286 24 (28.12.2026). Die Bilder sind verwerfbar */
    struct { HINST i; WORD id, cga, z; HBMP w, s; } ic[24];   /* Symbole; nur ics Plaetze sind angelegt */
} VORRAT;
#define ENDE ((RDENDE FAR *)_rd2api[RDO_TASKENDE])
static VORRAT FAR *vorrat(void)
{
    HMEM h; static SYSINFO si; WORD n;
    if (!ENDE->kx) {
        KernInfo(&si); n = si.cpu < CPU_286 ? 8 : 24;
        if ((h = MemAlloc(sizeof(VORRAT) - (24 - n) * sizeof(((VORRAT *)0)->ic[0]), MEM_MOVABLE | MEM_ZEROINIT)) != 0) { MemRealloc(h, 0, MEM_SYSTEM); ENDE->kx = MemLock(h); ((VORRAT FAR *)ENDE->kx)->ics = n; }
    }
    return (VORRAT FAR *)ENDE->kx;
}
static WORD lang;                                 /* 0 = noch nicht gelesen */
static char pfad[80];
static char sbuf[128];                            /* StrGet ohne Tabelle */

/* ---- Uhrzeit ------------------------------------------------------------------- */
static void RDEXPORT k_TimeGet(RDTIME FAR *t)
{
    WORD j = 0, md = 0, wt = 0, hm = 0, sh = 0;
    _asm {
        mov  ah, 2Ah
        int  21h
        mov  j, cx
        mov  md, dx
        xor  ah, ah
        mov  wt, ax
        mov  ah, 2Ch
        int  21h
        mov  hm, cx
        mov  sh, dx
    }
    t->jahr = j; t->monat = (BYTE)(md >> 8); t->tag = (BYTE)md; t->wtag = (BYTE)wt;
    t->std = (BYTE)(hm >> 8); t->min = (BYTE)hm; t->sek = (BYTE)(sh >> 8); t->hsek = (BYTE)sh;
}
static BYTE bcd(WORD v) { return (BYTE)(((v / 10) << 4) | (v % 10)); }
/* bios = 1: auch die Echtzeituhr (AT, INT 1Ah 03h/05h; auf dem XT ohne Uhr tut das nichts) */
static WORD RDEXPORT k_TimeSet(const RDTIME FAR *t, WORD bios)
{
    WORD j = t->jahr, md = ((WORD)t->monat << 8) | t->tag, hm = ((WORD)t->std << 8) | t->min, sh = ((WORD)t->sek << 8) | t->hsek;
    BYTE e1 = 0, e2 = 0;
    _asm {
        mov  ah, 2Bh
        mov  cx, j
        mov  dx, md
        int  21h
        mov  e1, al
        mov  ah, 2Dh
        mov  cx, hm
        mov  dx, sh
        int  21h
        mov  e2, al
    }
    if (e1 || e2) { SetLastError(RD_ERR_FORMAT); return RD_ERR_FORMAT; }
    if (bios) {
        WORD c = ((WORD)bcd(t->std) << 8) | bcd(t->min), d = (WORD)bcd(t->sek) << 8;
        WORD c2 = ((WORD)bcd(j / 100) << 8) | bcd(j % 100), d2 = ((WORD)bcd(t->monat) << 8) | bcd(t->tag);
        _asm {
            mov  ah, 03h
            mov  cx, c
            mov  dx, d
            int  1Ah
            mov  ah, 05h
            mov  cx, c2
            mov  dx, d2
            int  1Ah
        }
    }
    return 0;
}

/* ---- Sprache ------------------------------------------------------------------- */
/* RD2.INI [System] Sprache=DE|EN, sonst Deutsch */
static WORD RDEXPORT k_LangGet(void)
{
    char s[4];
    if (!lang) {
        ProfileGetStr("RD2.INI", "System", "Sprache", "DE", s, sizeof s);
        lang = ((s[0] | 0x20) == 'e' && (s[1] | 0x20) == 'n') ? RD_LANG_EN : RD_LANG_DE;
    }
    return lang;
}

/* ---- Ressourcen ---------------------------------------------------------------- */
/* Symbol aus einer Programmdatei (IconDrawFile): Pfad in xf, Block aus der Kennung "RD2!" am Dateiende */
#define XFILE ((HINST)0xFFFE)
static LPCSTR xf;
static DWORD ires(HINST i, LPSTR p, WORD len)
{
    struct { char k[4]; DWORD off; } t; short f; WORD n;
    if (i != XFILE) return InstRes(i, p, len);
    for (n = 0; n + 1 < len && xf[n]; n++) p[n] = xf[n];
    p[n] = 0;
    if ((f = FileOpen(p, FO_READ | FO_DENYNONE)) < 0) return 0;
    n = FileSeek(f, -16L, 2) >= 0 && FileRead(f, &t, sizeof t) == sizeof t && t.k[0] == 'R' && t.k[1] == 'D' && t.k[2] == '2' && t.k[3] == '!';
    FileClose(f);
    return n ? t.off : 0;
}
/* Eintrag suchen: Datei offen lassen (f), Position und Laenge zurueck. 0 = nicht gefunden. */
static short rfind(HINST i, WORD typ, WORD nr, DWORD FAR *pos, WORD FAR *len)
{
    DWORD blk = ires(i, pfad, sizeof pfad);
    static struct { char sig[4]; WORD api, flags, stack, kb; char name[16]; WORD ver, nexp, nres, oexp, ores; } rb;
    RESDIR d; WORD k, best = 0, w, l = k_LangGet(); short f;
    if (!blk) return -1;
    if ((f = FileOpen(pfad, FO_READ | FO_DENYNONE)) < 0) return -1;
    if (FileSeek(f, (long)blk, 0) < 0 || FileRead(f, &rb, sizeof rb) != sizeof rb) goto weg;
    FileSeek(f, (long)(blk + rb.ores), 0);
    for (k = 0; k < rb.nres; k++) {
        if (FileRead(f, &d, sizeof d) != sizeof d) break;
        if (d.typ != typ || d.nr != nr || d.len > 0xFFF0UL) continue;
        w = d.lang == l ? 3 : d.lang == RD_LANG_EN ? 2 : d.lang == 0 ? 1 : 0;
        if (w > best) { best = w; *pos = blk + d.off; *len = (WORD)d.len; }
    }
    if (best) return f;
weg:
    FileClose(f);
    return -1;
}
static HMEM rload(short f, DWORD pos, WORD len, WORD vor, WORD fl)  /* vor: Bytes frei am Anfang */
{
    HMEM h = MemAlloc((DWORD)len + vor, MEM_MOVABLE | fl); BYTE FAR *p;
    if (h && (p = (BYTE FAR *)MemLock(h)) != 0) {
        if (FileSeek(f, (long)pos, 0) >= 0 && FileRead(f, p + vor, len) == len) { MemUnlock(h); FileClose(f); return h; }
        MemUnlock(h);
    }
    if (h) MemFree(h);
    FileClose(f);
    SetLastError(h ? RD_ERR_DISK : RD_ERR_NOMEM);
    return 0;
}
static HMEM RDEXPORT k_ResLoad(HINST i, WORD typ, WORD nr)
{
    DWORD pos; WORD len; short f = rfind(i, typ, nr, &pos, &len);
    if (f < 0) { SetLastError(RD_ERR_NOTFOUND); return 0; }
    return rload(f, pos, len, 0, 0);
}
static void RDEXPORT k_ResFree(HMEM r) { if (r) MemFree(r); }

/* Datei im RD2-Verzeichnis oeffnen (DE.LNG, FARBSYM.DAT, APPS2SYM.DAT) */
static short hopen(const char *name)
{
    SYSINFO si; WORD n;                           /* auf dem Stapel: spart Modulspeicher */
    KernInfo(&si);
    for (n = 0; n < 66 && si.home[n]; n++) pfad[n] = si.home[n];
    if (n && pfad[n - 1] != '\\') pfad[n++] = '\\';
    while ((pfad[n++] = *name++) != 0) ;
    return FileOpen(pfad, FO_READ | FO_DENYNONE);
}
/* ---- Texte --------------------------------------------------------------------- */
/* Zwischenspeicher je Programm: WORD anzahl, je Text WORD id, WORD offset ab Tabellenanfang, Texte mit 0 */
static BYTE FAR *stab(HINST i)
{
    WORD len, k = i ? TaskSelf() : 0; DWORD pos; short f; HMEM h; BYTE FAR *p; VORRAT FAR *v; WORD FAR *z = ENDE->zahl;
    if (i >= RD_TASKS || (v = vorrat()) == 0) return 0;
    if ((p = v->sc[i].p) != 0 && (!i || (v->sc[i].z == z[i] && v->sc[i].vz == z[v->sc[i].von]))) return p;
    if (i) {
        if ((f = rfind(i, RT_STRING, 1, &pos, &len)) < 0) return 0;
    } else {                                      /* Systemtexte: <home>\DE.LNG */
        static BYTE kopf[6];
        if ((f = hopen(k_LangGet() == RD_LANG_EN ? "EN.LNG" : "DE.LNG")) < 0) return 0;
        pos = FileSeek(f, 0, 2);
        if (pos < 6 || pos > 0xFFF0UL || (FileSeek(f, 0, 0), FileRead(f, kopf, 6)) != 6 || kopf[0] != 'R' || kopf[3] != '1') { FileClose(f); return 0; }
        len = (WORD)pos - 6; pos = 6;
    }
    if (!(h = rload(f, pos, len, 0, 0))) return 0;   /* gehoert dem Programm: endet es, ist der Block weg */
    p = (BYTE FAR *)MemLock(h);                   /* bleibt gesperrt: StrGet-Zeiger gelten weiter */
    if (!i) MemRealloc(h, 0, MEM_SYSTEM);         /* Systemtexte fuer alle */
    v->sc[i].p = p; v->sc[i].z = z[i]; v->sc[i].von = k; v->sc[i].vz = z[k];
    return p;
}
static LPCSTR sfind(HINST i, WORD id)
{
    BYTE FAR *t = stab(i); WORD n, k;
    if (!t) return 0;
    n = *(WORD FAR *)t;
    for (k = 0; k < n; k++)
        if (((WORD FAR *)t)[1 + 2 * k] == id) return (LPCSTR)(t + ((WORD FAR *)t)[2 + 2 * k]);
    return 0;
}
static WORD RDEXPORT k_StrLoad(HINST i, WORD id, LPSTR buf, WORD len)
{
    LPCSTR s = sfind(i, id); WORD n = 0;
    if (!len) return 0;
    if (s) while (n + 1 < len && s[n]) { buf[n] = s[n]; n++; }
    else SetLastError(RD_ERR_NOTFOUND);
    buf[n] = 0;
    return n;
}
/* Zeiger direkt in die gesperrte Tabelle; fehlt der Text: "" */
static LPCSTR RDEXPORT k_StrGet(HINST i, WORD id)
{
    LPCSTR s = sfind(i, id);
    if (!s) { SetLastError(RD_ERR_NOTFOUND); sbuf[0] = 0; return sbuf; }
    return s;
}

/* ---- Debugger ------------------------------------------------------------------ */
/* INT 3 nur, wenn der Vektor nicht auf ein IRET zeigt (sonst ist kein Debugger da) */
static void RDEXPORT k_DbgBreak(void)
{
    BYTE FAR * FAR *v = (BYTE FAR * FAR *)0x0000000CUL;
    if (*v && **v != 0xCF) { _asm { int 3 } }
}

/* ---- Bilder (.RDB, SPEC.md 7) -------------------------------------------------------
   "RDB1", WORD w, h, bpp (1/4/8), flags (1 = mit Maske, 4 = CGA-Fassung), Palette bei bpp > 1
   (n x RGB), Zeilen von oben auf ganze Bytes, danach die Maske (1 Bit, 1 = deckend).
   Ein Symbol (RT_ICON) darf zwei Bilder hintereinander enthalten: normal und CGA (32x16).
   Bit 1 = hell (wie der Bildspeicher). Mehr Bit pro Punkt: hell ab Helligkeit 128.
   */
typedef struct { char sig[4]; WORD w, h, bpp, flags; } RDBH;
static DWORD rdblen(const RDBH FAR *k)            /* Laenge eines Bildes in Bytes (32 Bit: kein Ueberlauf bei grossen w/h, Audit 24.11.) */
{
    DWORD z = ((DWORD)k->w * k->bpp + 7) >> 3, m = ((DWORD)k->w + 7) >> 3;
    return sizeof(RDBH) + (k->bpp > 1 ? 3UL << k->bpp : 0) + z * k->h + (k->flags & 1 ? m * k->h : 0);
}
/* Bild Nr. "cga" (0/1) suchen, sonst das erste. weiss/schwarz: Punkte, die hell bzw. dunkel
   gezeichnet werden (ohne Maske ist alles deckend). schwarz = 0: nur das Bild (BmpLoad). */
/* Farbe (RGB) -> Geraetefarbe: eine der 16 Standardfarben (Stufen 00/55/AA/FF), bei 8-Bit-Bildern
   auf 8-Bit-Schirm (VESA) der Wuerfel 6x6x6 ab Index 16 */
static BYTE gfarbe(const BYTE FAR *c, WORD wuerfel)
{
    BYTE r = c[0], g = c[1], b = c[2], t, i;
    if (wuerfel) return (BYTE)(16 + (r + 25) / 51 * 36 + (g + 25) / 51 * 6 + (b + 25) / 51);
    if (r < 0x80 && g < 0x80 && b < 0x80 && r >= 0x40 && g >= 0x40 && b >= 0x40) return 8;   /* dunkelgrau */
    i = (BYTE)(r > 0xC0 || g > 0xC0 || b > 0xC0 ? 8 : 0); t = (BYTE)(i ? 0xAA : 0x55);
    return (BYTE)(i | (r >= t ? 4 : 0) | (g >= t ? 2 : 0) | (b >= t ? 1 : 0));
}
/* Bild aus einer Folge waehlen: CGA-Fassung wie der Schirm zaehlt doppelt, Farbe bzw. Schwarz-Weiss einfach, sonst das erste */
static const RDBH FAR *rdbwahl(const BYTE FAR *q, WORD len, WORD cga, WORD bunt)
{
    const RDBH FAR *k = 0, FAR *x; WORD n, g, best = 0; DWORD nl;
    while (len >= sizeof(RDBH)) {
        x = (const RDBH FAR *)q;
        if (x->sig[0] != 'R' || x->sig[3] != '1' || !x->w || !x->h || x->w > 2048 || x->h > 2048 || (x->bpp != 1 && x->bpp != 4 && x->bpp != 8)) break;
        if ((nl = rdblen(x)) > len) break;
        n = (WORD)nl;
        g = 1 + (((x->flags >> 2) & 1) == cga) * 2 + ((x->bpp > 1) == (bunt != 0));
        if (g > best) { best = g; k = x; }
        q += n; len -= n;
    }
    return k;
}
static WORD rdbmake(const BYTE FAR *p, WORD len, WORD cga, HBMP FAR *weiss, HBMP FAR *schwarz, WORD bunt)
{
    const RDBH FAR *k = rdbwahl(p, len, cga, bunt); const BYTE FAR *pal, FAR *z, FAR *mk; WORD y, c, sb, db, v, b, im; BYTE FAR *w, FAR *s;
    if (!k) { SetLastError(RD_ERR_FORMAT); return 0; }
    pal = (const BYTE FAR *)(k + 1); z = pal + (k->bpp > 1 ? 3 << k->bpp : 0);
    sb = (WORD)(((DWORD)k->w * k->bpp + 7) >> 3); mk = z + sb * k->h; db = (k->w + 7) >> 3;
    if (k->bpp == 1 || !schwarz) bunt = 0;       /* bunt: Bit pro Punkt des Schirms (4/8), weiss = Geraeteformat, schwarz = Maske */
    *weiss = BmpCreate(k->w, k->h, bunt ? bunt | BMP_MASKE : 1);   /* bunt: Maske hinter den Punkten, wenn der Treiber sie kann */
    w = *weiss ? (BYTE FAR *)MemLock(*weiss) : 0;
    im = bunt && w && (((WORD FAR *)w)[2] & BMP_MASKE);   /* im: Maske steckt im Bild */
    if (w) MemUnlock(*weiss);
    if (schwarz) *schwarz = im ? 0 : BmpCreate(k->w, k->h, 1);
    if (!*weiss || (schwarz && !im && !*schwarz)) { if (*weiss) BmpFree(*weiss); if (schwarz && *schwarz) BmpFree(*schwarz); return 0; }
    w = (BYTE FAR *)MemLock(*weiss) + 8;
    s = im ? w + ((k->w * bunt + 7) >> 3) * k->h : schwarz ? (BYTE FAR *)MemLock(*schwarz) + 8 : 0;
    for (y = 0; y < k->h; y++, z += sb, mk += db, w += bunt ? (k->w * bunt + 7) >> 3 : db, s += schwarz ? db : 0)
        for (c = 0; c < k->w; c++) {
            if (k->bpp == 1) v = (z[c >> 3] >> (7 - (c & 7))) & 1;
            else {
                b = k->bpp == 8 ? z[c] : (z[c >> 1] >> (c & 1 ? 0 : 4)) & 15;
                v = (pal[3 * b] * 3 + pal[3 * b + 1] * 6 + pal[3 * b + 2]) >= 1280;
            }
            b = !(k->flags & 1) || ((mk[c >> 3] >> (7 - (c & 7))) & 1);
            if (bunt) {
                v = gfarbe(pal + 3 * (k->bpp == 8 ? z[c] : (z[c >> 1] >> (c & 1 ? 0 : 4)) & 15), bunt == 8 && k->bpp == 8);
                if (bunt == 8) w[c] = (BYTE)v; else w[c >> 1] |= (BYTE)(v << (c & 1 ? 0 : 4));
                if (b) s[c >> 3] |= (BYTE)(0x80 >> (c & 7));
            } else if (!schwarz) { if (v || !b) w[c >> 3] |= (BYTE)(0x80 >> (c & 7)); }   /* durchsichtig = hell */
            else if (b) { if (v) w[c >> 3] |= (BYTE)(0x80 >> (c & 7)); else s[c >> 3] |= (BYTE)(0x80 >> (c & 7)); }
        }
    MemUnlock(*weiss); if (schwarz && *schwarz) MemUnlock(*schwarz);
    return 1;
}
static HBMP RDEXPORT x_BmpLoad(HINST i, WORD id)
{
    HMEM r = ResLoad(i, RT_BITMAP, id); BYTE FAR *p; HBMP b = 0;
    if (!r) return 0;
    if ((p = (BYTE FAR *)MemLock(r)) != 0) { rdbmake(p, (WORD)MemSize(r), 0, &b, 0, 0); MemUnlock(r); }
    ResFree(r);
    return b;
}
static HBMP RDEXPORT x_BmpLoadFile(LPCSTR name)
{
    short f = FileOpen(name, FO_READ | FO_DENYNONE); long n; HMEM m = 0; BYTE FAR *p; HBMP b = 0;
    if (f < 0) return 0;
    n = FileSeek(f, 0, 2);
    if (n <= 0 || n > 0xFFF0L) SetLastError(RD_ERR_FORMAT);
    else if ((m = MemAlloc(n, MEM_MOVABLE)) != 0 && (p = (BYTE FAR *)MemLock(m)) != 0) {
        FileSeek(f, 0, 0);
        if (FileRead(f, p, (WORD)n) == (WORD)n) rdbmake(p, (WORD)n, 0, &b, 0, 0);
        MemUnlock(m);
    }
    if (m) MemFree(m);
    FileClose(f);
    return b;
}
/* Symbole bleiben nach dem ersten Zeichnen geladen (8 Stueck, ab 286 24, danach das aelteste weg). CGA-Fassung,
   wenn der Schirm hoechstens 200 Zeilen hat. */
/* Symbolsaetze im RD2-Verzeichnis: char name[8] (Programmdatei ohne Endung), WORD nr, WORD laenge, RDB1.
   FARBSYM.DAT: farbige Symbole der mitgelieferten Programme, nur bei buntem Schirm.
   APPS2SYM.DAT (Softwareverwaltung RD2AVERW, 08.12.2026): Symbole installierter Anwendungen, gilt auf jedem Schirm. */
static WORD farbsym(const char *satz, HINST i, WORD id, WORD bunt, WORD cga, HBMP FAR *a, HBMP FAR *b)
{
    struct { char n[8]; WORD nr, len; } e; char nm[8]; WORD k = 0; short f; long pos = 0; HMEM h; const char *q, *p;
    if (!ires(i, pfad, sizeof pfad)) return 0;
    for (q = p = pfad; *p; ) if (*p++ == '\\' || p[-1] == ':') q = p;
    for (; k < 8; k++) nm[k] = *q && *q != '.' ? *q++ : 0;
    if ((f = hopen(satz)) < 0) return 0;
    while (FileRead(f, &e, sizeof e) == sizeof e) {
        pos += sizeof e;
        for (k = 0; k < 8 && e.n[k] == nm[k]; k++) ;
        if (e.nr == id && k == 8) {
            if (!(h = rload(f, pos, e.len, 0, 0))) return 0;   /* schliesst f */
            k = rdbmake((BYTE FAR *)MemLock(h), e.len, cga, a, b, bunt); MemUnlock(h); MemFree(h);
            return k;
        }
        pos += e.len; FileSeek(f, pos, 0);
    }
    FileClose(f);
    return 0;
}
/* Symbol eines Programms. Vorrang: installiertes Paket, farbiges Bild im Programm (nur bunter Schirm), FARBSYM.DAT,
   Bild im Programm in Schwarz-Weiss. So bekommt ein fremdes Programm mit gleichem Namen nicht unser Symbol (17.12.2026) */
static WORD symhol(HINST i, WORD id, WORD bpp, WORD cga, HBMP FAR *a, HBMP FAR *b)
{
    HMEM r; BYTE FAR *p = 0; const RDBH FAR *k; WORD ok, n, bunt = bpp < 4 ? 0 : bpp > 8 ? 8 : bpp;   /* 16/32 Bit: Symbole als 8 Bit (VESA-Farben, RDFB rechnet um) */
    if (farbsym("APPS2SYM.DAT", i, id, bunt, cga, a, b)) return 1;
    if ((r = ResLoad(i, RT_ICON, id)) != 0) p = (BYTE FAR *)MemLock(r);
    k = p ? rdbwahl(p, n = (WORD)MemSize(r), cga, bunt) : 0;
    ok = bunt && (!k || k->bpp == 1) && farbsym("FARBSYM.DAT", i, id, bunt, cga, a, b);
    if (!ok && k) ok = rdbmake(p, n, cga, a, b, bunt);
    MemUnlock(r);                                 /* 0 schadet nicht */
    ResFree(r);
    return ok;
}
static WORD xkey, neg[16], negn;                   /* xkey: Pruefsumme des Pfads (Ablage), neg: ohne Symbol */
static WORD RDEXPORT x_IconDraw(HDC dc, short x, short y, HINST i, WORD id)
{
    VORRAT FAR *v = vorrat(); WORD k, z = i < RD_TASKS ? ENDE->zahl[i] : 0, r = 0, cga = GetCaps(dc, CAPS_TEXTH) < 10, bpp = GetCaps(dc, CAPS_BPP);   /* TEXTH: gilt auch in einer Bitmap */ HDC s; COLOR alt; WORD FAR *bh, bw, bhh, fb;   /* fb: Bit pro Punkt des Bildes */
    WORD key = i == XFILE ? id ^ xkey : id;
    HBMP w, m; BYTE FAR *l;
    if (!v) return 0;
    for (k = 0; k < v->ics; k++)
        if (v->ic[k].w && v->ic[k].i == i && v->ic[k].id == key && v->ic[k].cga == cga && v->ic[k].z == z && !((MemFlags(v->ic[k].w) | MemFlags(v->ic[k].s)) & 0x4000)) break;   /* 4000h: verworfen */
    if (k == v->ics) {
        if (i == XFILE) for (k = 0; k < 16; k++) if (neg[k] == key) return 0;
        for (k = 0; k < v->ics && v->ic[k].w; k++) ;
        if (k == v->ics) { k = v->icn; if (++v->icn >= v->ics) v->icn = 0; }
        if (v->ic[k].w) BmpFree(v->ic[k].w);
        if (v->ic[k].s) BmpFree(v->ic[k].s);
        v->ic[k].w = v->ic[k].s = 0;
        if (!symhol(i, id, bpp, cga, &v->ic[k].w, &v->ic[k].s)) { v->ic[k].w = v->ic[k].s = 0; if (i == XFILE) neg[negn++ & 15] = key; return 0; }
        MemRealloc(v->ic[k].w, 0, MEM_SYSTEM | MEM_DISCARDABLE); MemRealloc(v->ic[k].s, 0, MEM_SYSTEM | MEM_DISCARDABLE);   /* bei Speichermangel verwerfbar */
        v->ic[k].i = i; v->ic[k].id = key; v->ic[k].cga = cga; v->ic[k].z = z;
    }
    w = v->ic[k].w; m = v->ic[k].s;
    if (!(bh = (WORD FAR *)MemLock(w))) return 0;
    l = (BYTE FAR *)MemLock(m);                   /* bleiben bis zum Ende des Zeichnens gesperrt */
    bw = bh[0]; bhh = bh[1]; fb = bh[2];          /* Kopf: w, h, bpp, bpr */
    if (fb > 1 && (fb & BMP_MASKE)) {             /* farbig mit Maske im Bild: der Treiber setzt nur deckende Punkte */
        if ((s = BmpDC(w)) != 0) { BitBlt(dc, x, y, bw, bhh, s, 0, 0, ROP_COPY); DCFree(s); }
        r = 1;
    } else if (fb > 1) {                                 /* farbig: zeichnet RDGDIX (Nr. 5), Bild im Geraeteformat + Maske */
        HMOD gx = ModLoad("RDGDIX.MOD"); FARPROC f;   /* je Aufruf laden und freigeben (wie RDPRN) */
        if (gx) {
            if ((f = ModProc(gx, 5)) != 0) ((void (RDAPI *)(HDC, short, short, HBMP, HBMP))f)(dc, x, y, w, m);
            ModFree(gx); r = 1;
        }
    } else {
        alt = SetTextColor(dc, C_WHITE);
        if ((s = BmpDC(w)) != 0) { BitBlt(dc, x, y, bw, bhh, s, 0, 0, ROP_MASK); DCFree(s); }
        SetTextColor(dc, C_BLACK);
        if ((s = BmpDC(m)) != 0) { BitBlt(dc, x, y, bw, bhh, s, 0, 0, ROP_MASK); DCFree(s); }
        SetTextColor(dc, alt); r = 1;
    }
    MemUnlock(w); if (l) MemUnlock(m);
    return r;
}

/* Symbol id aus einer RD2-Programmdatei (Ordner, Schreibtisch); 0 = keins, dann zeichnet der Aufrufer sein eigenes */
static WORD RDEXPORT x_IconDrawFile(HDC dc, short x, short y, LPCSTR d, WORD id)
{
    WORD h = 0; LPCSTR q;
    for (q = d; *q; q++) h = (h << 3 | h >> 13) ^ (BYTE)(*q & 0xDF);
    xf = d; xkey = h | 1;
    return x_IconDraw(dc, x, y, XFILE, id);
}

/* ---- Dateitypen (FileType): je Satz Typ SYM_*, Programme (mit Komma, das erste vorhandene gilt), Endungen zu je 3 Zeichen.
 * Eigene Zuordnung: RD2.INI [Dateitypen] MOD=MUSIK.EXE (ohne Pfad: RD2-Verzeichnis), geht vor. ---- */
static const char typen[] =
    "\x0E" "RDEDIT.EXE,NOTIZ.EXE\0" "TXTINIDOCNFODIZLOG\0"
    "\x0F" "RDBILD.EXE\0" "BMPPCXGIFJPG\0"
    "\x10" "RDZIP.EXE\0" "ZIP\0"
    "\x10" "RD2AVERW.EXE\0" "RDP\0"
    "\x13" "RDSETUP.EXE\0" "INF\0"
    "\x11" "\0" "WAVIMFDRO\0"
    "\x12" "\0" "HLP\0"
    "\x13" "\0" "SYSMODDRV\0"
    "\x14" "\0" "BAT\0"
    "\x03" "\0" "EXECOM\0";
static WORD prgda(LPCSTR s, LPSTR d, WORD len)    /* erstes vorhandenes Programm der Liste s, voller Pfad nach d */
{
    SYSINFO si; short f; WORD n, k;
    KernInfo(&si);
    while (*s) {
        for (k = 0; s[k] && s[k] != ','; k++) if (s[k] == ':' || s[k] == '\\') break;
        n = 0;
        if (s[k] != ':' && s[k] != '\\') { for (; n + 2 < len && si.home[n]; n++) d[n] = si.home[n]; if (n && d[n - 1] != '\\') d[n++] = '\\'; }
        while (*s && *s != ',') { if (n + 1 < len) d[n++] = *s; s++; }
        d[n] = 0; if (*s) s++;
        if ((f = FileOpen(d, FO_READ)) >= 0) { FileClose(f); return 1; }   /* findet auch <RD2>\PROG */
    }
    d[0] = 0; return 0;
}
static WORD RDEXPORT k_FileType(LPCSTR name, WORD attr, LPSTR prog, WORD len)
{
    char e[4], w[80]; WORD k = 0, typ = SYM_DATEI; LPCSTR p, q = 0, s;
    if (prog && len) prog[0] = 0;
    if (attr & FA_DIR) return SYM_ORDNER;
    for (p = name; *p; p++) if (*p == '.') q = p + 1; else if (*p == '\\' || *p == '/' || *p == ':') q = 0;
    if (q) for (; k < 4 && q[k]; k++) if (k < 3) e[k] = (char)(q[k] >= 'a' && q[k] <= 'z' ? q[k] - 32 : q[k]);
    if (!k || k > 3) return typ;                  /* keine Endung oder laenger (Server) */
    e[k] = 0;
    for (s = typen; *s; s = p + 1) {
        q = s + 1; for (p = q; *p; p++) ;
        for (p++; *p; p += 3) if (k == 3 && p[0] == e[0] && p[1] == e[1] && p[2] == e[2]) goto da;
    }
    q = "";
da: if (*s) typ = (BYTE)*s;
    if (prog && len && typ != SYM_PROG && typ != SYM_STAPEL) {
        ProfileGetStr("RD2.INI", "Dateitypen", e, "", w, sizeof w);
        if (!w[0] || !prgda(w, prog, len)) prgda(q, prog, len);
    }
    return typ;
}

/* Nur fuer RDSYMB.MOD (Export 21): Symbol id der Programmdatei als Bitmaps wie in x_IconDraw, gehoeren dem Aufrufer; 0 = keins */
static WORD RDEXPORT x_symlesen(LPCSTR d, WORD bpp, WORD cga, HBMP FAR *a, HBMP FAR *b)
{
    xf = d; return symhol(XFILE, 1, bpp, cga, a, b);
}
static WORD RDEXPORT k_FileIcon(HDC dc, short x, short y, LPCSTR d, WORD attr, WORD fl)   /* macht RDSYMB.MOD Nr. 4 */
{
    HMOD m = ModLoad("RDSYMB.MOD"); FARPROC f; WORD r = 0;
    if (m) { if ((f = ModProc(m, 4)) != 0) r = ((WORD (RDAPI *)(HDC, short, short, LPCSTR, WORD, WORD))f)(dc, x, y, d, attr, fl); ModFree(m); }
    return r;
}
static void RDEXPORT k_ende(void) { }
/* ---- Netz: erst beim ersten NetStart RDTCP.MOD laden; es traegt sich selbst in die API-Tabelle ein ---- */
static WORD RDEXPORT k_NetStart(HWND w)
{
    FARPROC f = _rd2api[RDO_NetStart];
    if (!ModLoad("RDTCP.MOD") || _rd2api[RDO_NetStart] == f) { SetLastError(RD_ERR_NOTSUP); return RD_ERR_NOTSUP; }
    return ((WORD (RDAPI *)(HWND))_rd2api[RDO_NetStart])(w);
}
/* ---- Drucken: RDPRN.MOD je Aufruf laden (haelt sich selbst von PrnOpen bis PrnClose/PrnAbort) ---- */
static WORD prn(WORD nr, HWND w, PRNJOB FAR *j)    /* RDPRN-Exporte nehmen alle (HWND bzw. HDC, PRNJOB FAR *) */
{
    HMOD m = ModLoad("RDPRN.MOD"); FARPROC f; WORD r = 0;
    if (!m) return 0;                             /* LastError von ModLoad */
    if ((f = ModProc(m, nr)) != 0) r = ((WORD (RDAPI *)(HWND, PRNJOB FAR *))f)(w, j);
    ModFree(m);
    return r;
}
static HDC  RDEXPORT k_PrnOpen(HWND w, PRNJOB FAR *j) { return prn(2, w, j); }
static WORD RDEXPORT k_PrnPage(HDC dc) { return prn(3, dc, 0); }
static WORD RDEXPORT k_PrnClose(HDC dc) { return prn(4, dc, 0); }
static void RDEXPORT k_PrnAbort(HDC dc) { prn(5, dc, 0); }
/* F1-Hilfe: RDPRN.MOD Nr. 6 startet HILFE.EXE (eigenes Modul passte nicht mehr in RDKX). pascal: t liegt vor d auf
 * dem Stapel, &t zeigt also auf { WORD t; LPCSTR d; } (HARG in RDPRN) */
static BOOL RDEXPORT k_HelpShow(HWND w, LPCSTR d, WORD t) { (void)d; return (BOOL)prn(6, w, (PRNJOB FAR *)&t); }
static struct { WORD n; FARPROC f[22]; } ext = { 22, {
    (FARPROC)k_ende, (FARPROC)k_TimeGet, (FARPROC)k_TimeSet, (FARPROC)k_LangGet, (FARPROC)k_ResLoad,
    (FARPROC)k_ResFree, (FARPROC)k_StrLoad, (FARPROC)k_StrGet, (FARPROC)k_DbgBreak,
    (FARPROC)x_BmpLoad, (FARPROC)x_BmpLoadFile, (FARPROC)x_IconDraw, (FARPROC)k_NetStart,
    (FARPROC)k_PrnOpen, (FARPROC)k_PrnPage, (FARPROC)k_PrnClose, (FARPROC)k_PrnAbort, (FARPROC)k_HelpShow, (FARPROC)x_IconDrawFile, (FARPROC)k_FileType, (FARPROC)x_symlesen, (FARPROC)k_FileIcon } };
void FAR * RDAPI RdModInit(void) { return &ext; }
