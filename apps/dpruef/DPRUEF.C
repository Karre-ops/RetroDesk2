/* DPRUEF.EXE - Datentraeger pruefen (wie CHKDSK) fuer FAT12, FAT16 und FAT32 (Disketten, Festplatten-Partitionen).
 * Liest ueber RDDISK.MOD (Disketten INT 13h, sonst INT 25h/26h, FAT32 INT 21h 7305h), prueft: FAT-Kopien gleich, alle Ordner und
 * Dateiketten (ungueltige Cluster, Querverweise, Schleifen, Groesse passt nicht zur Kette), verlorene Cluster.
 * Reparieren: verlorene Cluster freigeben, FAT 1 auf die anderen Kopien schreiben. Querverweise und Groessenfehler werden nur gemeldet.
 * Ausnahme: zwei Eintraege, die ausser Name und Attribut gleich sind und dieselbe Kette nennen. Die hinterlaesst ein Stromausfall beim Verschieben;
 * der zuerst gefundene bleibt, der andere geht weg, die Kette bleibt, wie sie ist.
 * Vermerk "sauber beendet" (FAT[1], FAT16 Bit 15, FAT32 Bit 27, nur Platten): fehlt er und ist nichts (mehr) zu finden, setzt ihn das Programm.
 * Freigegeben wird nur, wenn jeder Ordner ganz gelesen ist: sonst gelten lebende Dateien als verloren. Vorher prueft das Programm neu,
 * denn zwischen Pruefung und Rueckfrage laufen andere Programme. Nichts geschieht, solange auf dem Laufwerk Dateien offen sind.
 * Die Merkliste belegter Cluster deckt hoechstens 48 KB ab; groessere FAT32-Laufwerke gehen in mehreren Durchgaengen.
 * Befehlszeile: "X:" Laufwerk, "T X:" Testmodus (pruefen, reparieren, pruefen). */
#include <dos.h>
#include <string.h>
#include "RD2.H"
#include "../../src/disk/RDDISK.H"

#define ID_LISTE 40
#define ID_BALKEN 41
#define ID_TEXT 42
#define ID_REP  21
#define NC 24                                     /* FAT-Sektor-Zwischenspeicher */
#define NB 8                                      /* so viele Sektoren am Stueck, NC ist ein Vielfaches davon */
#define TIEFE 64                                  /* Ordnerebenen: mehr passen in keinen DOS-Pfad */
#define KEIN 0xFFFFFFFFUL
#define SCHLECHT 0x0FFFFFF7UL                       /* auch die reservierten Werte ab ..F0: FORMAT aus FreeDOS sperrte damit */
#define ENDE 0x0FFFFFF8UL
static HINST hi; static RDD_INT_F dInt; static RDD_OFFEN_F dOffen; static BYTE lw, test, ftyp, zugriff, schmutz[NC];   /* zugriff: 0 INT 25h, 1 mit Paket, 2 INT 21h 7305h */
static WORD spc, rootn, nkop, nfund, fatgleich, quer, kette, groesse, ungueltig, infos;
static WORD unvoll, fatfehl, sfehl, kfehl;        /* Ordnerbaum nicht ganz gelesen; FAT nicht lesbar; Schreiben gescheitert; letzte Kette war fehlerhaft */
static DWORD ncl, spf, fat0, tot, data0, root0, rootcl, verloren, frei, wa, wn, wv, nord;   /* Fenster der Merkliste: Anfang, Laenge, volle Laenge */
static HMEM hmk, hsek; static BYTE FAR *mk, FAR *sek, FAR *einz; static DWORD cs[NC]; static WORD clru;
static HWND dlg; static char z[80]; static BYTE bu[512];
#define NDOP 8                                    /* mehr entstehen bei einem Stromausfall nicht: der Kern ordnet jedes Verschieben einzeln */
typedef struct { DWORD sek[3], st; WORD ein; short gleich; BYTE rest[20]; char pf[64]; } DOP; static DOP dop[NDOP], *dn;   /* Eintrag, dessen Kette schon ein anderer nennt; sek: sein Sektor und die zwei davor; gleich: so viele Eintraege nennen sie, < 0: auch ein anders lautender; dn: hinter dem letzten */
static BYTE still;                                /* der Eintrag steht schon in dop[]: reicht seine Kette ueber das Fenster, ist das kein neuer Querverweis */
static BYTE nur;                                  /* bei such 2: von dieser Kette zaehlt nur der erste Cluster */
static BYTE such, zweit, unsauber, vbyte, vbit;   /* such: 1 Durchgang, der nur zu dop[] die anderen Eintraege sucht, 2 dop[] vorab fuellen; zweit: folge() traf schon den ersten Cluster belegt an; vbyte, vbit: Vermerk "sauber beendet" im ersten FAT-Sektor, vbyte 0 = keiner */
typedef struct { DWORD st, cl, rest; WORD sek, ein, len; } EBENE;   /* Ordner: Anfang (0 = feste Wurzel), Cluster, noch zu lesende; Sektor, Eintrag, Laenge des Pfads */
static EBENE eb[TIEFE];

static WORD spt, kpf;                             /* Disketten: Geometrie aus dem Bootsektor */
static WORD abs(BYTE wr, DWORD s, WORD n, void FAR *p)    /* 0 = ok; Disketten ueber INT 13h, sonst DOS */
{
    union REGS r; struct SREGS sr; struct { DWORD s; WORD n; void FAR *p; } pk; WORD v, c, h, t, e = 0;
    if (lw < 2) {
        WORD m = spt ? spt - (WORD)(s % spt) : 1; if (m < n) { if ((e = abs(wr, s, m, p)) != 0) return e; return abs(wr, s + m, n - m, (BYTE FAR *)p + m * 512); }   /* nicht ueber das Spurende */
        if (!spt) { c = 0; h = 0; t = 1; } else { t = (WORD)(s % spt + 1); h = (WORD)(s / spt % kpf); c = (WORD)(s / spt / kpf); }
        for (v = 0; v < 3; v++) {
            r.x.ax = (WORD)((wr ? 0x0300 : 0x0200) | n); r.x.cx = (WORD)((c << 8) | ((c >> 2) & 0xC0) | t); r.x.dx = (WORD)((h << 8) | lw);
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
static WORD bsek(BYTE wr, DWORD s)                /* ein Sektor von oder nach bu */
{
    WORD i, e; if (lw >= 2) return abs(wr, s, 1, (void FAR *)bu);
    if (wr) for (i = 0; i < 512; i++) einz[i] = bu[i];   /* Disketten: bu kann ueber einer 64-KB-Grenze liegen, das kann die DMA nicht */
    e = abs(wr, s, 1, einz); if (!wr && !e) for (i = 0; i < 512; i++) bu[i] = einz[i];
    return e;
}
static int box(WORD t, WORD art) { return MsgBox(dlg, StrGet(hi, t), StrGet(hi, 1), art); }
static void balken(DWORD w) { SendMessage(DlgItem(dlg, ID_BALKEN), C_SETPOS, 0, w); }
static void zeile(WORD t) { DlgSetText(dlg, ID_TEXT, StrGet(hi, t)); }
static void dosleer(void) { union REGS r; struct SREGS sr; r.h.ah = 0x0D; sr.ds = sr.es = 0; dInt(0x21, &r, &r, &sr); }   /* DOS-Puffer schreiben und verwerfen */
static void hinaus(WORD i) { WORD k; if (!schmutz[i]) return; for (k = 0; k < nkop; k++) if (abs(1, cs[i] + (DWORD)k * spf, 1, sek + i * 512)) sfehl = 1; schmutz[i] = 0; }
static BYTE FAR *fsek(DWORD s)                    /* FAT-Sektor aus dem Zwischenspeicher */
{
    WORD i, k, n = NB; DWORD b;
    for (i = 0; i < NC; i++) if (cs[i] == s) return sek + i * 512;
    b = s - ((WORD)(s - fat0) & (NB - 1)); if (b + n > fat0 + nkop * spf) n = (WORD)(fat0 + nkop * spf - b);
    i = clru; clru = (WORD)((clru + NB) % NC);
    for (k = 0; k < NC; k++) if (k - i < NB || cs[k] - b < n) { hinaus(k); cs[k] = KEIN; }   /* Platz machen; kein Sektor steht zweimal da */
    if (!abs(0, b, n, sek + i * 512)) { for (k = 0; k < n; k++) cs[i + k] = b + k; return sek + (i + (WORD)(s - b)) * 512; }
    if (abs(0, s, 1, sek + i * 512)) return 0;    /* ein schlechter Sektor im Stueck: nur den verlangten */
    cs[i] = s; return sek + i * 512;
}
static BYTE FAR *fpos(DWORD c, WORD *o, DWORD *s) /* Lage des Eintrags c */
{
    if (ftyp == 12) { WORD w = (WORD)c + ((WORD)c >> 1); *s = fat0 + (w >> 9); *o = w & 511; }
    else if (ftyp == 16) { *s = fat0 + ((WORD)c >> 8); *o = ((WORD)c & 255) << 1; }
    else { *s = fat0 + c / 128; *o = ((WORD)c & 127) << 2; }
    return fsek(*s);
}
static DWORD norm(DWORD v) { return v >= 0x0FFFFFF0UL && v < ENDE ? SCHLECHT : v; }
static DWORD klein(WORD v, WORD g) { return v >= g && v >= (WORD)ncl + 2 ? norm(v + (0x0FFFFFF0UL - g)) : v; }   /* FAT12, FAT16: auf fast vollen Groessen gibt es Cluster ab ..F0 */
static DWORD fat(DWORD c)                         /* 0 frei, SCHLECHT, ab ENDE Kettenende, KEIN = nicht lesbar */
{
    WORD o, v; DWORD s; BYTE FAR *p = fpos(c, &o, &s);
    if (!p) { fatfehl = 1; return KEIN; }
    if (ftyp == 32) return norm(*(DWORD FAR *)(p + o) & 0x0FFFFFFFUL);
    if (ftyp == 16) return klein(*(WORD FAR *)(p + o), 0xFFF0);
    v = p[o]; if (o == 511) { if (!(p = fsek(s + 1))) { fatfehl = 1; return KEIN; } v |= (WORD)p[0] << 8; } else v |= (WORD)p[o + 1] << 8;
    return klein((WORD)(c & 1 ? v >> 4 : v & 0xFFF), 0xFF0);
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
#define ERST (wa == 2 && !such)                            /* erster Durchgang: hier meldet sich, was nicht vom Fenster abhaengt */
static void querv(LPCSTR pf);
static DWORD folge(DWORD c, LPCSTR wo)            /* Kette ab c markieren, liefert Zahl der Cluster */
{
    DWORD n = 0, v, w, anker = 0, hoch = 1; WORD b; BYTE m;
    kfehl = zweit = 0; if (!c) return 0;
    for (;;) {
        if (c < 2 || c >= ncl + 2) { kfehl = 1; if (ERST) { melde(4, wo); ungueltig++; } break; }
        if ((w = c - wa) < wn) {
            b = (WORD)(w >> 3); m = (BYTE)(1 << ((WORD)w & 7));
            if (mk[b] & m) { kfehl = 1; if (!n) zweit = 1; else if (!such && !still) querv(wo); break; }
            mk[b] |= m;
        }
        if (such == 2 && nur) break;              /* nicht bei 1: reparieren() braucht danach die volle Merkliste */
        if (c == anker) { kfehl = 1; break; }     /* Kreis ausserhalb des Fensters; den im Fenster meldet die Merkliste, also muss sie zuerst kommen */
        if (n++ == hoch) { anker = c; hoch <<= 1; }
        v = fat(c); if (v == KEIN) { kfehl = 1; unvoll = 1; break; }
        if (v >= ENDE) break;
        if (v < 2 || v == SCHLECHT) { kfehl = 1; if (ERST) { melde(6, wo); kette++; } break; }
        c = v;
    }
    return n;
}
static void kop(void *z, const void *q, WORD n) { char *a = z; const char *b = q; while (n--) *a++ = *b++; }
static WORD gleich(const BYTE *a, const BYTE *b) { WORD i; for (i = 0; i < 20; i++) if (a[i] != b[i]) return 0; return 1; }
static void querv(LPCSTR pf) { melde(5, pf); quer++; }
static void merke(WORD ein, const BYTE *d, DWORD st, const DWORD *sk, const char *pf)   /* Eintrag mit schon belegtem Anfang */
{
    if ((d[11] & 0x10) || dn == dop + NDOP) { if (!such) querv(pf); return; }
    dn->st = st; dn->ein = ein; dn->gleich = 0; kop(dn->sek, sk, 12); kop(dn->rest, d + 12, 20); kop(dn->pf, pf, 63); dn++;
}
static void suche(const BYTE *d, DWORD st)        /* nennt dieser Eintrag eine Kette aus dop[]? */
{
    DOP *p; for (p = dop; p < dn; p++) if (p->st == st) if ((d[11] & 0x10) || !gleich(d + 12, p->rest)) p->gleich = -999; else p->gleich++;
}
static DWORD anfang(const BYTE *d) { return ftyp == 32 ? (DWORD)(*(WORD *)(d + 20) & 0xFFF) << 16 | *(WORD *)(d + 26) : *(WORD *)(d + 26); }
static void baum(void)                            /* alle Ordner, ohne Rekursion; pf ist nur fuer die Anzeige und wird bei tiefen Ordnern gekuerzt */
{
    static char pf[80]; EBENE *e = eb; WORD t = 0, i, l; DWORD s, bs = KEIN, sk[3], st, gr, q, cb = (DWORD)spc * 512; BYTE *d; char *p; BYTE a;
    pf[0] = (char)('A' + lw); pf[1] = ':'; pf[2] = '\\'; pf[3] = 0; nord = 0;
    sk[0] = sk[1] = KEIN; e->st = e->cl = rootcl; e->sek = e->ein = 0; e->len = 3; e->rest = 1;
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
            sk[2] = sk[1]; sk[1] = bs; sk[0] = s; if (bs == KEIN) sk[2] = KEIN;   /* nach einem Unterordner beginnt die Folge neu */
            bs = KEIN; if (bsek(0, s)) { unvoll = 1; pf[e->len] = 0; if (ERST) melde(7, pf); goto hoch; }
            bs = s;
        }
        d = bu + e->ein * 32; a = d[11];
        if (e->st && e->st != rootcl && !e->ein && !e->sek && e->cl == e->st) {   /* erster Eintrag "." mit dem eigenen Cluster? Sonst ist es kein Ordner oder ein anderer */
            for (i = 0; i < 11 && d[i] == (i ? ' ' : '.'); i++) ;
            st = anfang(d);
            if (i < 11 || !(a & 0x10) || st != e->st) { unvoll = 1; pf[e->len] = 0; if (ERST) melde(17, pf); goto hoch; }
        }
        e->ein++;
        if (!d[0]) goto hoch;
        if (d[0] == 0xE5 || d[0] == '.' || (a & 0x08)) continue;
        st = anfang(d); gr = *(DWORD *)(d + 28);
        p = pf + e->len; for (i = 0; i < 8 && d[i] != ' '; i++) *p++ = d[i];
        if (d[8] != ' ') { *p++ = '.'; for (i = 8; i < 11 && d[i] != ' '; i++) *p++ = d[i]; }
        *p = 0;
        if (such == 1) suche(d, st);
        { DOP *o; for (still = 0, o = dop; o < dn; o++) if (o->ein == e->ein - 1 && o->sek[0] == s) still = 1; }
        nur = (BYTE)!(a & 0x10); q = folge(st, pf); nur = 0; if (zweit && such != 1 && !still) merke((WORD)(e->ein - 1), d, st, sk, pf);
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
        bs = KEIN; e = &eb[++t]; e->st = e->cl = st; e->rest = q; e->sek = e->ein = 0; e->len = l; continue;
hoch:   if (!t) return;
        e = &eb[--t]; bs = KEIN;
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
        _fmemcpy((void FAR *)bu, p, 512);         /* der naechste Zugriff darf das Stueck verdraengen */
        if (!(p = fsek(fat0 + (DWORD)k * spf + i))) { fatgleich = 0; return; }
        if (!i && vbyte) bu[vbyte] = (BYTE)((bu[vbyte] & ~vbit) | (p[vbyte] & vbit));   /* der Vermerk darf abweichen */
        for (m = 0; m < 512; m++) if (p[m] != bu[m]) { fatgleich = 0; return; }
    }
}
static BYTE aufbau(void)                          /* Bootsektor lesen und Lage berechnen; 0 = unbekannt */
{
    WORD nfat, res; DWORD n; BYTE *b = bu;
    spt = 0; for (zugriff = 0; bsek(0, 0); ) if (lw < 2 || ++zugriff > 2) return 0;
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
    vbyte = 7; vbit = 8; if (ftyp == 16) { vbyte = 3; vbit = 0x80; } if (lw < 2 || ftyp == 12) vbyte = 0;
    return ncl != 0;
}
static void doppelte(void)                        /* zu jedem Eintrag aus dop[] den Partner suchen */
{
    DOP *p, *q, *e = dn; if (dn == dop) return; such = 1; durchgang(2); such = 0;
    for (p = dop; p < e; p++) for (q = dop; q < e; q++) if (q->st == p->st) p->gleich--;   /* einer ausserhalb von dop[] muss bleiben */
    for (dn = p = dop; p < e; p++) if (p->gleich < 1) querv(p->pf); else { melde(21, p->pf); *dn++ = *p; }
}
static void trenne(void)                          /* die Eintraege aus dop[] samt langen Namen davor loeschen */
{
    DOP *p; WORD n; BYTE *d;
    for (p = dop; p < dn; p++) for (n = 0; n < 3 && p->sek[n] != KEIN; n++) {
        if (bsek(0, p->sek[n])) { sfehl = 1; break; }
        d = bu + 512; if (!n) *(d = bu + p->ein * 32) = 0xE5;
        while (d > bu && d[-21] == 15 && d[-32] != 0xE5) *(d -= 32) = 0xE5;
        if (bsek(1, p->sek[n])) { sfehl = 1; break; }
        if (d > bu) break;
    }
}
static BYTE vermerk(BYTE an)                      /* an 0: 1 = der Vermerk "sauber beendet" fehlt; 1: in allen FATs setzen, 1 = gelungen */
{
    WORD k; if (!vbyte || bsek(0, fat0)) return 0; if (!an) return (BYTE)!(bu[vbyte] & vbit);
    bu[vbyte] |= vbit; for (k = 0; k < nkop; k++) if (bsek(1, fat0 + (DWORD)k * spf)) return 0;
    dosleer(); return 1;
}
static BYTE pruefen(void)                         /* 0 = Lesefehler/unbekannt */
{
    WORD i; DWORD c;
    SendMessage(DlgItem(dlg, ID_LISTE), L_CLEAR, 0, 0); dn = dop; nfund = quer = kette = groesse = ungueltig = unvoll = fatfehl = sfehl = 0; verloren = frei = 0; fatgleich = 1;
    for (i = 0; i < NC; i++) { cs[i] = KEIN; schmutz[i] = 0; }
    dosleer(); if (!aufbau()) { melde(9, 0); return 0; }
    if (hmk) MemFree(hmk); mk = 0;
    for (wv = ncl > 393216UL ? 393216UL : ncl; !(hmk = MemAlloc((WORD)((wv + 7) >> 3), MEM_MOVABLE)) && wv > 32768UL; wv >>= 1) ;
    if (!hmk || !(mk = (BYTE FAR *)MemLock(hmk))) { melde(10, 0); return 0; }
    unsauber = vermerk(0);
    CursorBusy(TRUE); zeile(11);
    gleiche(); if (!fatgleich) melde(3, 0);
    if (wv < ncl) { such = 2; for (c = 2; c < ncl + 2; c += wv) durchgang(c); such = 0; }   /* eine Kette kann hinten anfangen und vorn weitergehen */
    for (c = 2; c < ncl + 2; c += wv) {
        balken(20 + c / (ncl / 80 + 1));
        durchgang(c); verlorene(0);
    }
    doppelte();
    if (fatfehl) { unvoll = 1; melde(16, 0); }
    if (verloren && !unvoll) { char t[12], *p = t + 11; DWORD v = verloren; *p = 0; do *--p = (char)('0' + v % 10); while (v /= 10); melde(12, p); }
    if (unvoll) DbgPrint("DPRUEF: Baum unvollstaendig");
    balken(100); CursorBusy(FALSE);
    zeile(unvoll ? 18 : nfund ? 13 : 14);
    DbgHex("DPRUEF: Funde", nfund);
    return 1;
}
static void sauber(void)                          /* gleich nach pruefen(), solange kein anderes Programm laeuft */
{
    if (!unsauber || nfund || unvoll || fatfehl) return;
    if (vermerk(1)) { DbgPrint("DPRUEF: sauber vermerkt"); zeile(22); } else melde(20, 0);
}
static void erste(void)                           /* Pruefung ohne Reparatur. War das Laufwerk nicht sauber beendet, laeuft solange nichts anderes, damit das Ergebnis den Vermerk traegt */
{
    BYTE a; dosleer(); a = (BYTE)(aufbau() && vermerk(0)); if (a) TaskAllein(TRUE);
    if (a && dOffen && dOffen(lw)) { TaskAllein(FALSE); a = 0; }
    pruefen(); if (a) { sauber(); TaskAllein(FALSE); }
}
static void reparieren(void)
{
    WORD k, heil; DWORD c, i;
    if (!test && box(15, MB_YESNO | MB_WARN | MB_DEFNO) != ID_YES) return;
    TaskAllein(TRUE);                             /* bis zum letzten Schreiben laeuft kein anderes Programm */
    if (dOffen && dOffen(lw)) { TaskAllein(FALSE); DbgPrint("DPRUEF: Dateien offen"); if (!test) box(19, MB_OK | MB_WARN); return; }
    if (!pruefen()) { TaskAllein(FALSE); return; }   /* der Stand von eben gilt nicht mehr */
    CursorBusy(TRUE);
    if (!unvoll && !fatfehl) trenne();
    heil = !(quer || kette || ungueltig || groesse || unvoll);   /* weichen die FATs ab und ist die erste fehlerhaft, hat vielleicht die andere recht: nichts anfassen */
    if (verloren && !unvoll && (fatgleich || heil)) {
        if (wv >= ncl) { frei = 0; verlorene(1); }   /* ein Fenster: die Merkliste stimmt noch */
        else for (frei = 0, c = 2; c < ncl + 2 && !unvoll; c += wv) { durchgang(c); verlorene(1); }
        for (k = 0; k < NC; k++) hinaus(k);
        if (infos && !unvoll && !fatfehl && !bsek(0, infos) && *(DWORD *)bu == 0x41615252UL && *(DWORD *)(bu + 484) == 0x61417272UL) { *(DWORD *)(bu + 488) = frei; if (bsek(1, infos)) sfehl = 1; }
    }
    if (!fatgleich && !heil) DbgPrint("DPRUEF: Kopien bleiben");
    else if (!fatgleich) for (i = 0; i < spf; i++) {   /* FAT 1 (in sich stimmig) auf alle Kopien */
        if (bsek(0, fat0 + i)) break;
        for (k = 1; k < nkop; k++) if (bsek(1, fat0 + (DWORD)k * spf + i)) sfehl = 1;
    }
    dosleer();                                    /* DOS liest die FAT danach neu */
    CursorBusy(FALSE); k = sfehl; DbgPrint(k ? "DPRUEF: Schreibfehler" : "DPRUEF: repariert");
    pruefen(); if (k) melde(20, 0); sauber(); TaskAllein(FALSE);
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
        erste();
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
    if (!cmd) cmd = ""; while (*cmd == ' ') cmd++;
    if (*cmd == 'T') { test = 1; cmd++; while (*cmd == ' ') cmd++; }
    { BYTE b = (BYTE)((*cmd | 0x20) - 'a'); if (b < 26) lw = b; }
    if (!(hm = ModLoad("RDDISK.MOD"))) { box(2, MB_OK | MB_ERROR); return 1; }
    dInt = (RDD_INT_F)ModProc(hm, RDD_INT); dOffen = (RDD_OFFEN_F)ModProc(hm, RDD_OFFEN);
    if (!(hsek = MemAlloc(NC * 512 + 512 + 4096, MEM_MOVABLE)) || !(sek = (BYTE FAR *)MemLock(hsek))) { ModFree(hm); return 1; }
    sek += (WORD)(0 - (((WORD)FP_SEG(sek) << 4) + FP_OFF(sek))) & 4095; einz = sek + NC * 512;   /* auf 4 KB ausgerichtet: kein Stueck liegt ueber einer 64-KB-Grenze */
    DialogRun(inst, 10, 0, dproc, 0);
    if (hmk) MemFree(hmk); MemFree(hsek); ModFree(hm);
    return 0;
}
