/* DPRUEF.EXE - Datentraeger pruefen (wie CHKDSK) fuer FAT12, FAT16 und FAT32 (Disketten, Festplatten-Partitionen).
 * Liest ueber RDDISK.MOD (Disketten INT 13h, sonst INT 25h/26h, FAT32 INT 21h 7305h), prueft: FAT-Kopien gleich, alle Ordner und
 * Dateiketten (ungueltige Cluster, Querverweise, Schleifen, Groesse passt nicht zur Kette), verlorene Cluster.
 * Reparieren: verlorene Cluster freigeben, FAT 1 auf die anderen Kopien schreiben. Querverweise und Groessenfehler werden nur gemeldet.
 * Freigegeben wird nur, wenn jeder Ordner ganz gelesen ist: sonst gelten lebende Dateien als verloren. Vorher prueft das Programm neu,
 * denn zwischen Pruefung und Rueckfrage laufen andere Programme. Nichts geschieht, solange auf dem Laufwerk Dateien offen sind.
 * Die Merkliste belegter Cluster deckt hoechstens 48 KB ab; groessere FAT32-Laufwerke gehen in mehreren Durchgaengen.
 * Befehlszeile: "X:" Laufwerk, "T X:" Testmodus (pruefen, reparieren, pruefen). */
#include <dos.h>
#include "RD2.H"
#include "../../src/disk/RDDISK.H"

#define ID_LISTE 40
#define ID_BALKEN 41
#define ID_TEXT 42
#define ID_REP  21
#define NC 6                                      /* FAT-Sektor-Zwischenspeicher */
#define TIEFE 64                                  /* Ordnerebenen: mehr passen in keinen DOS-Pfad */
#define KEIN 0xFFFFFFFFUL
#define SCHLECHT 0x0FFFFFF7UL                       /* auch die reservierten Werte ab ..F0: FORMAT aus FreeDOS sperrte damit */
#define ENDE 0x0FFFFFF8UL
static HINST hi; static RDD_INT_F dInt; static RDD_OFFEN_F dOffen; static BYTE lw, test, ftyp, zugriff, schmutz[NC];   /* zugriff: 0 INT 25h, 1 mit Paket, 2 INT 21h 7305h */
static WORD spc, rootn, nkop, nfund, fatgleich, quer, kette, groesse, ungueltig, infos;
static WORD unvoll, fatfehl, sfehl, kfehl;        /* Ordnerbaum nicht ganz gelesen; FAT nicht lesbar; Schreiben gescheitert; letzte Kette war fehlerhaft */
static DWORD ncl, spf, fat0, tot, data0, root0, rootcl, verloren, frei, wa, wn, wv, nord;   /* Fenster der Merkliste: Anfang, Laenge, volle Laenge */
static HMEM hmk, hsek; static BYTE FAR *mk, FAR *sek; static DWORD cs[NC]; static WORD clru;
static HWND dlg; static char z[80]; static BYTE bu[512];
typedef struct { DWORD st, cl, rest; WORD sek, ein, len; } EBENE;   /* Ordner: Anfang (0 = feste Wurzel), Cluster, noch zu lesende; Sektor, Eintrag, Laenge des Pfads */
static EBENE eb[TIEFE];

static WORD spt, kpf;                             /* Disketten: Geometrie aus dem Bootsektor */
static WORD abs(BYTE wr, DWORD s, WORD n, void FAR *p)    /* 0 = ok; Disketten ueber INT 13h, sonst DOS */
{
    union REGS r; struct SREGS sr; struct { DWORD s; WORD n; void FAR *p; } pk; WORD v, c, h, t, e = 0;
    if (lw < 2) {
        if (!spt) { c = 0; h = 0; t = 1; } else { t = (WORD)(s % spt + 1); h = (WORD)(s / spt % kpf); c = (WORD)(s / spt / kpf); }
        for (v = 0; v < 3; v++) {
            r.x.ax = (WORD)((wr ? 0x0300 : 0x0200) | 1); r.x.cx = (WORD)((c << 8) | ((c >> 2) & 0xC0) | t); r.x.dx = (WORD)((h << 8) | lw);
            r.x.bx = FP_OFF(p); sr.es = FP_SEG(p); sr.ds = 0; dInt(0x13, &r, &r, &sr);
            if (!r.x.cflag) return 0;
            e = r.x.ax >> 8; r.x.ax = 0; r.x.dx = lw; dInt(0x13, &r, &r, &sr);
        }
        return (WORD)(e | 0x100);
    }
    sr.ds = FP_SEG(p); r.x.bx = FP_OFF(p);
    if (zugriff) { pk.s = s; pk.n = n; pk.p = p; r.x.cx = 0xFFFF; sr.ds = FP_SEG((void FAR *)&pk); r.x.bx = FP_OFF((void FAR *)&pk); }
    else { r.x.cx = n; r.x.dx = (WORD)s; }
    sr.es = 0;
    if (zugriff == 2) { r.x.ax = 0x7305; r.x.dx = lw + 1; r.x.si = wr; dInt(0x21, &r, &r, &sr); }
    else { r.x.ax = lw; dInt(wr ? 0x26 : 0x25, &r, &r, &sr); }
    return r.x.cflag ? (r.x.ax ? r.x.ax : 0xFF) : 0;
}
static void dosleer(void) { union REGS r; struct SREGS sr; r.h.ah = 0x0D; sr.ds = sr.es = 0; dInt(0x21, &r, &r, &sr); }   /* DOS-Puffer schreiben und verwerfen */
static void hinaus(WORD i) { WORD k; if (!schmutz[i]) return; for (k = 0; k < nkop; k++) if (abs(1, cs[i] + (DWORD)k * spf, 1, sek + i * 512)) sfehl = 1; schmutz[i] = 0; }
static BYTE FAR *fsek(DWORD s)                    /* FAT-Sektor aus dem Zwischenspeicher */
{
    WORD i;
    for (i = 0; i < NC; i++) if (cs[i] == s) return sek + i * 512;
    i = clru; clru = (WORD)((clru + 1) % NC);
    hinaus(i); cs[i] = s; if (abs(0, s, 1, sek + i * 512)) { cs[i] = KEIN; return 0; }
    return sek + i * 512;
}
static BYTE FAR *fpos(DWORD c, WORD *o, DWORD *s) /* Lage des Eintrags c */
{
    if (ftyp == 12) { WORD w = (WORD)c + ((WORD)c >> 1); *s = fat0 + (w >> 9); *o = w & 511; }
    else if (ftyp == 16) { *s = fat0 + ((WORD)c >> 8); *o = ((WORD)c & 255) << 1; }
    else { *s = fat0 + c / 128; *o = ((WORD)c & 127) << 2; }
    return fsek(*s);
}
static DWORD norm(DWORD v) { return v >= 0x0FFFFFF0UL && v < ENDE ? SCHLECHT : v; }
static DWORD fat(DWORD c)                         /* 0 frei, SCHLECHT, ab ENDE Kettenende, KEIN = nicht lesbar */
{
    WORD o, v; DWORD s; BYTE FAR *p = fpos(c, &o, &s);
    if (!p) { fatfehl = 1; return KEIN; }
    if (ftyp == 32) return norm(*(DWORD FAR *)(p + o) & 0x0FFFFFFFUL);
    if (ftyp == 16) { v = *(WORD FAR *)(p + o); return norm(v >= 0xFFF0 ? v | 0x0FFF0000UL : v); }
    v = p[o]; if (o == 511) { if (!(p = fsek(s + 1))) { fatfehl = 1; return KEIN; } v |= (WORD)p[0] << 8; } else v |= (WORD)p[o + 1] << 8;
    v = (WORD)(c & 1 ? v >> 4 : v & 0xFFF); return norm(v >= 0xFF0 ? v | 0x0FFFF000UL : v);
}
static void dreckig(DWORD s) { WORD i; for (i = 0; i < NC; i++) if (cs[i] == s) schmutz[i] = 1; }
static void loesche(DWORD c)                      /* Eintrag c auf frei */
{
    WORD o; DWORD s; BYTE FAR *p = fpos(c, &o, &s);
    if (!p) { fatfehl = 1; return; }
    dreckig(s);
    if (ftyp == 32) { *(DWORD FAR *)(p + o) &= 0xF0000000UL; return; }
    if (ftyp == 16) { *(WORD FAR *)(p + o) = 0; return; }
    p[o] = (BYTE)(c & 1 ? p[o] & 0x0F : 0);
    if (o == 511) { if (!(p = fsek(s + 1))) { fatfehl = 1; return; } dreckig(s + 1); o = 0; } else o++;
    p[o] = (BYTE)(c & 1 ? 0 : p[o] & 0xF0);
}
static void melde(WORD t, LPCSTR a)
{
    char *p = z; LPCSTR s;
    for (s = StrGet(hi, t); *s && p < z + 40; ) *p++ = *s++;
    if (a) for (s = a; *s && p < z + 78; ) *p++ = *s++;
    *p = 0; SendMessage(DlgItem(dlg, ID_LISTE), L_ADD, 0, (DWORD)(LPCSTR)z); nfund++;
    DbgPrint("DPRUEF:"); DbgPrint(z);
}
#define ERST (wa == 2)                            /* erster Durchgang: hier meldet sich, was nicht vom Fenster abhaengt */
static DWORD folge(DWORD c, LPCSTR wo)            /* Kette ab c markieren, liefert Zahl der Cluster */
{
    DWORD n = 0, v, w, anker = 0, hoch = 1; WORD b; BYTE m;
    kfehl = 0; if (!c) return 0;
    for (;;) {
        if (c < 2 || c >= ncl + 2) { kfehl = 1; if (ERST) { melde(4, wo); ungueltig++; } break; }
        if (c == anker) { kfehl = 1; break; }     /* Kreis ausserhalb des Fensters */
        if ((w = c - wa) < wn) {
            b = (WORD)(w >> 3); m = (BYTE)(1 << ((WORD)w & 7));
            if (mk[b] & m) { kfehl = 1; melde(5, wo); quer++; break; }
            mk[b] |= m;
        }
        if (n++ == hoch) { anker = c; hoch <<= 1; }
        v = fat(c); if (v == KEIN) { kfehl = 1; unvoll = 1; break; }
        if (v >= ENDE) break;
        if (v < 2 || v == SCHLECHT) { kfehl = 1; if (ERST) { melde(6, wo); kette++; } break; }
        c = v;
    }
    return n;
}
static void baum(void)                            /* alle Ordner, ohne Rekursion; pf ist nur fuer die Anzeige und wird bei tiefen Ordnern gekuerzt */
{
    static char pf[80]; static const char pkt[] = ".          "; EBENE *e = eb; WORD t = 0, i, l; DWORD s, bs = KEIN, st, gr, q, cb = (DWORD)spc * 512; BYTE *d; char *p; BYTE a;
    pf[0] = (char)('A' + lw); pf[1] = ':'; pf[2] = '\\'; pf[3] = 0; nord = 0;
    e->st = e->cl = rootcl; e->sek = e->ein = 0; e->len = 3; e->rest = 1;
    if (rootcl) { e->rest = folge(rootcl, pf); if (kfehl) unvoll = 1; if (!e->rest) return; }
    for (;;) {
        if (e->ein == 16) {
            e->ein = 0;
            if (++e->sek == (e->st ? spc : (rootn + 15) / 16)) {
                e->sek = 0; if (!--e->rest) goto hoch;
                if ((e->cl = fat(e->cl)) == KEIN) { unvoll = 1; goto hoch; }
            }
        }
        s = (e->st ? data0 + (e->cl - 2) * spc : root0) + e->sek;
        if (s != bs) {
            bs = KEIN; if (abs(0, s, 1, (void FAR *)bu)) { unvoll = 1; pf[e->len] = 0; if (ERST) melde(7, pf); goto hoch; }
            bs = s;
        }
        d = bu + e->ein * 32; a = d[11];
        if (e->st && e->st != rootcl && !e->ein && !e->sek && e->cl == e->st) {   /* erster Eintrag "." mit dem eigenen Cluster? Sonst ist es kein Ordner oder ein anderer */
            for (i = 0; i < 11 && d[i] == pkt[i]; i++) ;
            st = *(WORD *)(d + 26); if (ftyp == 32) st |= (DWORD)(*(WORD *)(d + 20) & 0xFFF) << 16;
            if (i < 11 || !(a & 0x10) || st != e->st) { unvoll = 1; pf[e->len] = 0; if (ERST) melde(17, pf); goto hoch; }
        }
        e->ein++;
        if (!d[0]) goto hoch;
        if (d[0] == 0xE5 || d[0] == '.' || (a & 0x08)) continue;
        st = *(WORD *)(d + 26); if (ftyp == 32) st |= (DWORD)(*(WORD *)(d + 20) & 0xFFF) << 16; gr = *(DWORD *)(d + 28);
        p = pf + e->len; for (i = 0; i < 8 && d[i] != ' '; i++) *p++ = d[i];
        if (d[8] != ' ') { *p++ = '.'; for (i = 8; i < 11 && d[i] != ' '; i++) *p++ = d[i]; }
        *p = 0;
        q = folge(st, pf);
        if (!(a & 0x10)) { if (!kfehl && ERST && q != gr / cb + (gr % cb != 0)) { melde(8, pf); groesse++; } continue; }
        if (!st && ERST) { melde(4, pf); ungueltig++; }
        if (kfehl || !q) unvoll = 1;
        if (!q) continue;                         /* schon besucht oder ohne Inhalt */
        for (i = 0; i <= t && eb[i].st != st; i++) ;
        if (i <= t) { unvoll = 1; continue; }     /* zeigt auf einen Ordner darueber (ausserhalb des Fensters) */
        if (t == TIEFE - 1 || ++nord > ncl) { unvoll = 1; if (ERST) melde(7, pf); continue; }
        l = e->len;
        if (p < pf + 62) { *p++ = '\\'; *p = 0; l = (WORD)(p - pf); }
        else { if (pf[l - 2] != '.' || pf[l - 3] != '.') { pf[l++] = '.'; pf[l++] = '.'; pf[l++] = '\\'; } pf[l] = 0; }
        e = &eb[++t]; e->st = e->cl = st; e->rest = q; e->sek = e->ein = 0; e->len = l; continue;
hoch:   if (!t) return;
        e = &eb[--t];
    }
}
static void verlorene(BYTE weg)                   /* im Fenster: belegt, aber von nichts genannt */
{
    DWORD c, e = wa + wn, v, w;
    for (c = wa; c < e; c++) {
        if (!(v = fat(c))) { frei++; continue; }
        if (v == KEIN || v == SCHLECHT) continue;
        w = c - wa; if (mk[(WORD)(w >> 3)] & (1 << ((WORD)w & 7))) continue;
        if (!weg) verloren++; else if (!unvoll && !fatfehl) { loesche(c); frei++; }
    }
}
static void durchgang(DWORD ab) { WORD i, n; wa = ab; wn = ncl + 2 - ab; if (wn > wv) wn = wv; n = (WORD)((wn + 7) >> 3); for (i = 0; i < n; i++) mk[i] = 0; baum(); }
static void gleiche(void)                         /* FAT-Kopien vergleichen */
{
    WORD k, m; DWORD i;
    for (k = 1; k < nkop; k++) for (i = 0; i < spf; i++) {
        BYTE FAR *p = fsek(fat0 + i);
        if (!p) { fatfehl = 1; return; }
        if (abs(0, fat0 + (DWORD)k * spf + i, 1, (void FAR *)bu)) { fatgleich = 0; return; }
        for (m = 0; m < 512; m++) if (p[m] != bu[m]) { fatgleich = 0; return; }
    }
}
static BYTE aufbau(void)                          /* Bootsektor lesen und Lage berechnen; 0 = unbekannt */
{
    WORD nfat, res; DWORD n; BYTE *b = bu;
    spt = 0; for (zugriff = 0; abs(0, 0, 1, (void FAR *)b); ) if (lw < 2 || ++zugriff > 2) return 0;
    spt = *(WORD *)(b + 24); kpf = *(WORD *)(b + 26); if (lw < 2 && (!spt || spt > 63 || !kpf || kpf > 2)) return 0;
    spc = b[13]; res = *(WORD *)(b + 14); nfat = b[16]; rootn = *(WORD *)(b + 17);
    tot = *(WORD *)(b + 19); if (!tot) tot = *(DWORD *)(b + 32);
    ftyp = 16; spf = *(WORD *)(b + 22); if (!spf) { ftyp = 32; spf = *(DWORD *)(b + 36); }
    if (*(WORD *)(b + 11) != 512 || !spc || (spc & (spc - 1)) || !nfat || nfat > 4 || !res || !spf || spf > 0x200000UL || !tot) return 0;
    fat0 = res; root0 = res + nfat * spf; data0 = root0 + (rootn + 15) / 16; if (data0 >= tot) return 0;
    ncl = (tot - data0) / spc; nkop = nfat; rootcl = 0; infos = 0;
    if (ftyp == 32) {
        rootcl = *(DWORD *)(b + 44) & 0x0FFFFFFFUL; infos = *(WORD *)(b + 48); if (infos >= res) infos = 0;
        if (*(WORD *)(b + 42) || ncl > spf * 128 - 2 || rootcl < 2 || rootcl >= ncl + 2) return 0;   /* unbekannte Fassung oder FAT zu klein: Finger weg */
        if (b[40] & 0x80) { if ((b[40] & 15) >= nfat) return 0; fat0 += (b[40] & 15) * spf; nkop = 1; }   /* ohne Spiegelung gilt nur eine FAT */
        if (lw >= 2) zugriff = 2;
    } else {
        if (ncl < 4085) ftyp = 12;
        n = ftyp == 12 ? spf * 1024 / 3 : spf * 256; if (ncl > 65524UL || !rootn || ncl + 2 > n) return 0;
        if (tot > 65535UL && !zugriff) zugriff = 1;   /* ohne Paket reicht die Sektornummer nicht */
    }
    return ncl != 0;
}
static BYTE pruefen(void)                         /* 0 = Lesefehler/unbekannt */
{
    WORD i; DWORD c;
    SendMessage(DlgItem(dlg, ID_LISTE), L_CLEAR, 0, 0); nfund = quer = kette = groesse = ungueltig = unvoll = fatfehl = sfehl = 0; verloren = frei = 0; fatgleich = 1;
    for (i = 0; i < NC; i++) { cs[i] = KEIN; schmutz[i] = 0; }
    dosleer(); if (!aufbau()) { melde(9, 0); return 0; }
    if (hmk) MemFree(hmk); mk = 0;
    for (wv = ncl > 393216UL ? 393216UL : ncl; !(hmk = MemAlloc((WORD)((wv + 7) >> 3), MEM_MOVABLE)) && wv > 32768UL; wv >>= 1) ;
    if (!hmk || !(mk = (BYTE FAR *)MemLock(hmk))) { melde(10, 0); return 0; }
    DbgHex("DPRUEF: Cluster", ncl);
    CursorBusy(TRUE); DlgSetText(dlg, ID_TEXT, StrGet(hi, 11));
    gleiche(); if (!fatgleich) melde(3, 0);
    for (c = 2; c < ncl + 2; c += wv) {
        SendMessage(DlgItem(dlg, ID_BALKEN), C_SETPOS, 0, 20 + c / (ncl / 80 + 1));
        durchgang(c); verlorene(0);
    }
    if (fatfehl) { unvoll = 1; melde(16, 0); }
    if (verloren && !unvoll) { char t[12], *p = t; DWORD v = verloren; char r[11]; short m = 0; do r[m++] = (char)('0' + v % 10); while (v /= 10); while (m) *p++ = r[--m]; *p = 0; melde(12, t); }
    if (unvoll) DbgPrint("DPRUEF: Baum unvollstaendig");
    DbgHex("DPRUEF: verloren", verloren);
    SendMessage(DlgItem(dlg, ID_BALKEN), C_SETPOS, 0, 100); CursorBusy(FALSE);
    DlgSetText(dlg, ID_TEXT, StrGet(hi, unvoll ? 18 : nfund ? 13 : 14));
    DbgHex("DPRUEF: Funde", nfund);
    return 1;
}
static void reparieren(void)
{
    WORD k, heil; DWORD c, i;
    if (!test && MsgBox(dlg, StrGet(hi, 15), StrGet(hi, 1), MB_YESNO | MB_WARN | MB_DEFNO) != ID_YES) return;
    TaskAllein(TRUE);                             /* bis zum letzten Schreiben laeuft kein anderes Programm */
    if (dOffen && dOffen(lw)) { TaskAllein(FALSE); DbgPrint("DPRUEF: Dateien offen"); if (!test) MsgBox(dlg, StrGet(hi, 19), StrGet(hi, 1), MB_OK | MB_WARN); return; }
    if (!pruefen()) { TaskAllein(FALSE); return; }   /* der Stand von eben gilt nicht mehr */
    CursorBusy(TRUE);
    heil = !(quer || kette || ungueltig || groesse || unvoll);   /* weichen die FATs ab und ist die erste fehlerhaft, hat vielleicht die andere recht: nichts anfassen */
    if (verloren && !unvoll && (fatgleich || heil)) {
        if (wv >= ncl) { frei = 0; verlorene(1); }   /* ein Fenster: die Merkliste stimmt noch */
        else for (frei = 0, c = 2; c < ncl + 2 && !unvoll; c += wv) { durchgang(c); verlorene(1); }
        for (k = 0; k < NC; k++) hinaus(k);
        if (infos && !unvoll && !fatfehl && !abs(0, infos, 1, (void FAR *)bu) && *(DWORD *)bu == 0x41615252UL && *(DWORD *)(bu + 484) == 0x61417272UL) { *(DWORD *)(bu + 488) = frei; if (abs(1, infos, 1, (void FAR *)bu)) sfehl = 1; }
    }
    if (!fatgleich && !heil) DbgPrint("DPRUEF: FAT 1 fehlerhaft, Kopien bleiben");
    else if (!fatgleich) for (i = 0; i < spf; i++) {   /* FAT 1 (in sich stimmig) auf alle Kopien */
        if (abs(0, fat0 + i, 1, (void FAR *)bu)) break;
        for (k = 1; k < nkop; k++) if (abs(1, fat0 + (DWORD)k * spf + i, 1, (void FAR *)bu)) sfehl = 1;
    }
    dosleer();                                    /* DOS liest die FAT danach neu */
    TaskAllein(FALSE);
    CursorBusy(FALSE); k = sfehl; DbgPrint(k ? "DPRUEF: Schreibfehler" : "DPRUEF: repariert");
    pruefen(); if (k) melde(20, 0);
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    (void)p2; dlg = d;
    if (msg == M_INITDIALOG) {
        z[0] = (char)('A' + lw); z[1] = ':'; z[2] = 0; DlgSetText(d, ID_TEXT, z);
        if (test) PostMessage(d, M_COMMAND, ID_OK, 0);
        return FALSE;
    }
    if (msg == M_COMMAND && p1 == ID_OK) {
        pruefen();
        if (test) { reparieren(); DbgPrint("DPRUEF: Test fertig"); DialogEnd(d, ID_CANCEL); }
        return TRUE;
    }
    if (msg == M_COMMAND && p1 == ID_REP) { if (nfund) reparieren(); return TRUE; }
    return FALSE;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    HMOD hm;
    (void)show; hi = inst; lw = 2;
    while (cmd && *cmd == ' ') cmd++;
    if (cmd && *cmd == 'T') { test = 1; cmd++; while (*cmd == ' ') cmd++; }
    if (cmd && ((*cmd | 0x20) >= 'a' && (*cmd | 0x20) <= 'z')) lw = (BYTE)((*cmd | 0x20) - 'a');
    if (!(hm = ModLoad("RDDISK.MOD"))) { MsgBox(0, StrGet(inst, 2), StrGet(inst, 1), MB_OK | MB_ERROR); return 1; }
    dInt = (RDD_INT_F)ModProc(hm, RDD_INT); dOffen = (RDD_OFFEN_F)ModProc(hm, RDD_OFFEN);
    if (!(hsek = MemAlloc(NC * 512, MEM_MOVABLE)) || !(sek = (BYTE FAR *)MemLock(hsek))) { ModFree(hm); return 1; }
    DialogRun(inst, 10, 0, dproc, 0);
    if (hmk) MemFree(hmk); MemUnlock(hsek); MemFree(hsek); ModFree(hm);
    return 0;
}
