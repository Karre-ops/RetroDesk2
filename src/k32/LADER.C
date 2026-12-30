/* LADER.C - Lader des RD2-Kerns (RDLADER.SYS, installiert als KERNEL.SYS; docs/KERN32.md), GPL v2 oder spaeter. 386, Realmodus, ein Segment.
 * Sucht im Wurzelverzeichnis des Startlaufwerks RDKERN.SYS, RDKERN.ALT (voriger Kern) und FDKERN.SYS (FreeDOS), laedt den gewaehlten Kern
 * und prueft ihn. Fehlt er oder ist er beschaedigt, kommt der naechste an die Reihe. Er schreibt nur einen Sektor, und nur, solange ein neuer
 * Kern auf Probe ist: den Vermerk "versucht" in RDKERN.TST (KERNNEU legt die Datei an, der Kern loescht sie, wenn er laeuft). */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#define PUF 0x6000                                /* Lesepuffer bis DFFFh (LADER.ASM) */
#define PSEK 64
#define KPHYS 0x110000UL
#define DOSLIN 0x600UL                            /* 0060:0000 */
#define DOSMAX 0x20000UL                          /* so viel laedt auch der Startsektor */
#define BPBLIN 0x27A00UL                          /* 1FE0:7C00 */
#define W(p) (*(u16 *)(p))
#define D(p) (*(u32 *)(p))
#define EOC 0x0FFFFFF8UL
extern u32 i_boot, i_ext, i_len, i_wahl, crc;
extern u16 r_cx, r_dx;
int __cdecl bios13(u16 ax, u16 bx, u16 cx, u16 dx, void *si);
int __cdecl a20an(void);
void __cdecl dpt(u16 spt);
u16 __cdecl fern(u32 lin);
void __cdecl tief(u32 lin, u16 von, u16 n);
void __cdecl hoch(u32 phys, u16 von, u16 n);
void __cdecl startkern(void);
void __cdecl startdos(void);
void zeichen(u8 c);
#pragma aux zeichen = "mov ah, 0Eh" "mov bx, 7" "push bp" "int 10h" "pop bp" __parm [__al] __modify [__ax __bx];
u16 taste(void);                                  /* 0 = keine */
#pragma aux taste = "mov ah, 1" "int 16h" "mov ax, 0" "jz nix" "int 16h" "nix:" __value [__ax] __modify [__bx __cx __dx];
u16 takt(void);
#pragma aux takt = "push es" "xor ax, ax" "mov es, ax" "mov ax, es:[46Ch]" "pop es" __value [__ax];

u16 segment(void);
#pragma aux segment = "mov ax, ds" __value [__ax] __modify [];

u32 crctab[256];
static u8 bpb[512], fsek[512], dsek[512];
static u8 lw, spc, fats, ft, lba;                 /* ft: 12, 16, 32 */
static u16 spt, koepfe, wurzn, zylm = 1023;      /* zylm: hoechster Zylinder laut BIOS */
static u32 fsekn, teil, fat0, spf, wurz0, daten0, ncl, wurzcl;
typedef struct { u32 cl, len; u8 da; } DATEI;     /* da: 0 = fehlt oder ging nicht */
static DATEI dat[4];                              /* 3: Vermerk */
static const char dname[4][12] = { "RDKERN  SYS", "RDKERN  ALT", "FDKERN  SYS", "RDKERN  TST" };
static u8 wr, probe;                              /* wr: lies() schreibt; probe: 0 = kein Vermerk, 1 = neuer Kern, 2 = schon einmal versucht */
static u32 psek;
static const char *const aname[3] = { "RDKERN.SYS", "RDKERN.ALT", "FDKERN.SYS" };
static struct { u32 cl; u8 sek; } ort;            /* Leseort: Cluster, Sektor darin */

static void text(const char *s) { while (*s) zeichen(*s++); }
static void zahl(u32 n) { char z[11]; u8 i = 10; z[10] = 0; do z[--i] = (char)('0' + n % 10); while (n /= 10); text(z + i); }
static u8 gleich(const void *a, const void *b, u16 n) { const u8 *p = a, *q = b; while (n--) if (*p++ != *q++) return 0; return 1; }

/* n Sektoren (bis PSEK, ab Pufferanfang) ab Sektor s des Datentraegers. 0 = gut */
static int lies(u32 s, u16 n, u16 ziel)
{
    static struct { u8 gr, null; u16 n, off, seg; u32 lo, hi; } dap;
    u16 k, i, c, h; u32 z; int e;
    while (n) {
        e = 1; k = spt - (u16)(s % spt); if (k > n) k = n;
        z = s / spt; h = (u16)(z % koepfe); z /= koepfe;
        /* CHS, so weit es reicht (siehe mitlba in DISK.C): manches BIOS liest ueber 42h falsche Sektoren und meldet keinen Fehler */
        if (z < 1024 && (!lba || z <= zylm + 1)) {
            c = (u16)z;
            for (i = 0; i < 5 && e; i++) {        /* Disketten: der Motor laeuft vielleicht erst an */
                if (i) bios13(0, 0, 0, lw, 0);
                if (i > 2) k = 1;                 /* zuletzt einzeln */
                e = bios13((wr ? 0x300 : 0x200) | k, ziel, c << 8 | (c >> 2 & 0xC0) | (u16)(s % spt + 1), h << 8 | lw, 0);
            }
        } else if (!lba) return 1;
        else for (i = 0; i < 3 && e; i++) {
            if (i) bios13(0, 0, 0, lw, 0);
            dap.gr = 16; dap.null = 0; dap.n = k = n; dap.off = ziel; dap.seg = segment(); dap.lo = s; dap.hi = 0;
            e = bios13(wr ? 0x4300 : 0x4200, 0, 0, lw, &dap);
        }
        if (e) return e;
        s += k; n -= k; ziel += k << 9;
    }
    return 0;
}
static u8 zwei(u16 n) { return n && !(n & (n - 1)); }
/* Startsektor in bpb auswerten, Datentraeger-Sektor des Dateisystems in teil */
static int dateisystem(void)
{
    u32 n, w;
    if (W(bpb + 510) != 0xAA55 || W(bpb + 11) != 512 || !zwei(bpb[13]) || !bpb[16] || !W(bpb + 14)) return 1;
    spc = bpb[13]; fats = bpb[16]; wurzn = W(bpb + 17);
    n = W(bpb + 19); if (!n) n = D(bpb + 32);
    spf = W(bpb + 22); if (!spf) spf = D(bpb + 36);
    fat0 = W(bpb + 14); wurz0 = fat0 + fats * spf; w = (wurzn + 15) / 16; daten0 = wurz0 + w;
    if (!spf || n <= daten0) return 1;
    ncl = (n - daten0) / spc;
    if (!W(bpb + 22)) {
        ft = 32; wurzcl = D(bpb + 44);
        if (bpb[40] & 0x80) { fat0 += (bpb[40] & 15) * spf; fats = 1; }   /* ohne Spiegelung gilt nur eine FAT */
    } else { ft = ncl < 4085 ? 12 : 16; wurzcl = 0; if (!wurzn) return 1; }
    if (ncl + 2 > (ft == 12 ? spf * 1024 / 3 : ft == 16 ? spf * 256 : spf * 128)) return 1;
    fsekn = 0; return 0;
}
/* Das Dateisystem, von dem der Startsektor kam: Stelle aus seinem BPB, sonst die aktive Partition. Sektoren je Spur und Koepfe (24 bis 27)
 * vergleicht er nicht: dort traegt der Startsektor ein, was das BIOS meldet */
static int suche_teil(void)
{
    u16 i; u32 t;
    for (i = 0; i < 512; i += 2) W(bpb + i) = fern(BPBLIN + i);
    if (lw < 0x80) { spt = W(bpb + 24); koepfe = W(bpb + 26); if (!spt || spt > 63 || !koepfe || koepfe > 255) { spt = 18; koepfe = 2; } dpt(spt); bios13(0, 0, 0, lw, 0); }
    else {
        spt = 63; koepfe = 255;
        if (!bios13(0x800, 0, 0, lw, 0) && (r_cx & 63)) { spt = r_cx & 63; koepfe = (r_dx >> 8) + 1; zylm = r_cx >> 8 | (r_cx & 0xC0) << 2; }
        lba = !bios13(0x4100, 0x55AA, 0, lw, 0) && (r_cx & 1);
    }
    teil = lw < 0x80 ? 0 : D(bpb + 28);
    if (!lies(teil, 1, (u16)dsek) && gleich(dsek + 11, bpb + 11, 13) && gleich(dsek + 28, bpb + 28, 8) && !dateisystem()) return 0;
    if (lies(0, 1, (u16)dsek)) return 1;
    if (lw >= 0x80 && W(dsek + 510) == 0xAA55) for (i = 446; i < 510; i += 16) if (dsek[i] == 0x80) {
        t = D(dsek + i + 8); if (lies(t, 1, (u16)bpb)) return 1;
        teil = t; return dateisystem();
    }
    if (lw >= 0x80) return 2;
    for (i = 0; i < 512; i++) bpb[i] = dsek[i];
    teil = 0; return dateisystem();
}
static int fatb(u32 o)                            /* Byte der FAT, -1 = nicht lesbar */
{
    u32 s = fat0 + (o >> 9); u8 i;
    if (s != fsekn) {
        for (i = 0; i < fats; i++) if (!lies(teil + s + i * spf, 1, (u16)fsek)) break;
        if (i == fats) { fsekn = 0; return -1; }
        fsekn = s;
    }
    return fsek[(u16)o & 511];
}
static u32 folge(u32 c)                           /* naechster Cluster, EOC = Ende, 0 = Fehler */
{
    u32 o = ft == 12 ? c + (c >> 1) : ft == 16 ? c << 1 : c << 2, w = 0; int b; u8 i, n = ft == 32 ? 4 : 2;
    for (i = 0; i < n; i++) { if ((b = fatb(o + i)) < 0) return 0; w |= (u32)b << (i << 3); }
    if (ft == 12) { w = c & 1 ? w >> 4 : w & 0xFFF; if (w >= 0xFF8) w = EOC; }
    else if (ft == 16) { if (w >= 0xFFF8U) w = EOC; }
    else { w &= 0x0FFFFFFFUL; if (w >= EOC) w = EOC; }
    if (w != EOC && (w < 2 || w >= ncl + 2)) return 0;
    return w;
}
/* max Sektoren ab ort nach PUF; benachbarte Cluster in einem Zug. Rueckgabe: gelesene Sektoren (weniger am Ende der Kette), -1 = Fehler */
static int lieskette(u16 max)
{
    u16 da = 0, n, k; u32 s, f;
    while (da < max && ort.cl != EOC) {
        if (ort.cl < 2 || ort.cl >= ncl + 2) return -1;
        s = teil + daten0 + (ort.cl - 2) * spc + ort.sek; n = 0;
        for (;;) {
            k = spc - ort.sek; if (k > max - da - n) k = max - da - n;
            n += k; ort.sek += (u8)k;
            if (ort.sek < spc) break;
            f = folge(ort.cl); if (!f) return -1;
            ort.sek = 0;
            if (f != ort.cl + 1 || da + n == max) { ort.cl = f; break; }
            ort.cl = f;
        }
        if (lies(s, n, PUF + (da << 9))) return -1;
        da += n;
    }
    return da;
}
static int suche(void)                            /* Wurzelverzeichnis; 0 = gelesen */
{
    u16 i, j, n = 0, rest = (wurzn + 15) / 16; int k; u8 *e; u32 s = teil + wurz0, max = 4096;   /* FAT32: hoechstens 65536 Eintraege */
    ort.cl = wurzcl; ort.sek = 0;
    for (;;) {
        if (ft == 32) { if (!max || (k = lieskette(8)) < 0) return 1; max -= 8; }
        else { k = rest > 8 ? 8 : rest; if (k && lies(s, k, PUF)) return 1; s += k; rest -= k; }
        if (!k) return 0;
        for (i = 0, e = (u8 *)PUF; i < k * 16; i++, e += 32) {
            if (!*e) return 0;
            if (e[11] & 0x18) continue;           /* Ordner, Datentraegername, langer Name */
            for (j = 0; j < 4; j++) if (!dat[j].da && gleich(e, dname[j], 11)) {
                dat[j].da = 1; dat[j].cl = W(e + 26) | (ft == 32 ? (u32)W(e + 20) << 16 : 0); dat[j].len = D(e + 28); n++;
            }
            if (n == 4) return 0;
        }
    }
}
/* Vermerk lesen (neu = 0) oder auf "versucht" setzen: nur, wenn an der Stelle wirklich der Vermerk steht */
static void vermerk(u8 neu)
{
    if (!neu) {
        if (!dat[3].da || dat[3].len < 512 || dat[3].cl < 2 || dat[3].cl >= ncl + 2) return;
        psek = teil + daten0 + (dat[3].cl - 2) * spc;
    }
    if (lies(psek, 1, PUF) || !gleich((u8 *)PUF, "RD2PROBE", 8)) return;
    if (!neu) { probe = ((u8 *)PUF)[8] == '2' ? 2 : 1; return; }
    ((u8 *)PUF)[8] = '2'; wr = 1; lies(psek, 1, PUF); wr = 0;
}
static u8 kopf(void) { u8 *p = (u8 *)PUF; return gleich(p + 2, "RD2K", 4) && gleich(p + 28, "KOPF", 4); }   /* K16.ASM */
static void meld(u8 nr, const char *s) { text("\r\nRD2: "); text(aname[nr]); text(" "); text(s); text(".\r\n"); }
/* Kern nr laden und starten; kehrt nur bei einem Fehler zurueck */
static void starte(u8 nr)
{
    u32 off = 0, len = dat[nr].len, z, max; u16 v, n; int k; u8 neu = 0;
    static u32 k_off, k_len, k_crc;
    ort.cl = dat[nr].cl; ort.sek = 0; crc = 0xFFFFFFFFUL;
    if (len < 512) { meld(nr, "ist leer"); return; }
    while (off < len) {
        k = lieskette(PSEK);
        if (k < 0) { meld(nr, "l\x84\xE1t sich nicht lesen"); return; }
        if (!k) { meld(nr, "ist unvollst\x84ndig"); return; }
        n = (u16)k << 9; v = 0; if (len - off < n) n = (u16)(len - off);
        if (!off) {
            neu = nr < 2 && kopf();
            if (nr < 2 && !gleich((u8 *)PUF + 2, "RD2K", 4)) { meld(nr, "ist kein RD2-Kern"); return; }
            if (nr < 2 && i_ext < 2048) { meld(nr, "braucht mindestens 3 MB Speicher"); return; }
            if (neu) {
                k_off = D(PUF + 32); k_len = D(PUF + 36); k_crc = D(PUF + 40);
                max = (i_ext > 0xFFFFUL ? 0xFFFFUL : i_ext) - 1088;   /* KB fuer den Kern: 64 KB HMA, 1 MB zum Arbeiten */
                if (k_off < 80 || k_off >= n || (k_off & 3) || !k_len || (k_len & 3) || k_len > len || k_off + k_len > len) { meld(nr, "ist besch\x84" "digt"); return; }
                if (k_len > max << 10) { meld(nr, "braucht mehr Speicher"); return; }
            } else if (len > DOSMAX) { meld(nr, "ist zu gro\xE1"); return; }
        }
        if (neu) {
            z = off;
            if (!off) v = (u16)k_off;
            if (z + n > k_off + k_len) n = (u16)(k_off + k_len - z);
            if (!a20an()) { meld(nr, "l\x84\xE1t sich nicht laden: A20 geht nicht an"); return; }
            hoch(KPHYS + z + v - k_off, PUF + v, n - v);
            off += n; if (off >= k_off + k_len) break;
        } else { tief(DOSLIN + off, PUF, n); off += n; }
    }
    if (neu) {
        if (~crc != k_crc) { meld(nr, "ist besch\x84" "digt (Pr\x81" "fsumme)"); return; }
        i_len = k_len; i_wahl |= k_crc << 16; startkern();
    }
    startdos();
}
static u16 sicher;                                /* 400h: ohne Treiber starten (START.C) */
static void menue(u8 *wahl)
{
    u8 i, j; u16 t;
    text("\r\n\r\nWelcher Kern soll starten?\r\n\r\n");
    for (i = 0; i < 3; i++) if (dat[i].da) {
        text("  "); zeichen('1' + i); text("  "); text(aname[i]); text("  ");
        ort.cl = dat[i].cl; ort.sek = 0;
        if (i == 2) text("FreeDOS");
        else if (lieskette(1) != 1) text("nicht lesbar");
        else if (kopf()) for (j = 0; j < 32 && ((u8 *)PUF)[44 + j]; j++) zeichen(((u8 *)PUF)[44 + j]);
        else text("RD2-Kern");
        text(", "); zahl(dat[i].len + 1023 >> 10); text(" KB\r\n");
    }
    if (dat[0].da) text("  4  RDKERN.SYS  abgesichert, ohne Treiber\r\n");
    text("\r\nZiffer dr\x81" "cken, Eingabetaste = ");
    zeichen('1' + *wahl); text(": ");
    for (;;) {
        t = taste() & 0xFF;
        if (t == 13) break;
        if (t == '4' && dat[0].da) { *wahl = 0; sicher = 0x400; zeichen('4'); text("\r\n"); return; }
        if (t >= '1' && t <= '3' && dat[t - '1'].da) { *wahl = (u8)(t - '1'); break; }
    }
    zeichen('1' + *wahl); text("\r\n");
}
void __cdecl lader(void)
{
    u16 i, j, t, n; u32 c; u8 wahl, rueck = 0, hing = 0;
    lw = (u8)i_boot;
    for (i = 0; i < 256; i++) { for (c = i, j = 0; j < 8; j++) c = c & 1 ? c >> 1 ^ 0xEDB88320UL : c >> 1; crctab[i] = c; }
    if (suche_teil() || suche()) { text("\r\nRD2: Das Startlaufwerk l\x84\xE1t sich nicht lesen.\r\n"); return; }
    n = dat[0].da + dat[1].da + dat[2].da; vermerk(0);
    for (wahl = 0; wahl < 2 && !dat[wahl].da; wahl++) ;
    if (probe == 2 && !wahl && n > 1) { wahl = dat[1].da ? 1 : 2; hing = 1; }
    if (n > 1) {
        text("\r\nF8 = Startauswahl");
        for (t = takt(); (u16)(takt() - t) < 18;) {
            i = taste();
            if (i == 0x4200) { menue(&wahl); hing = 0; break; }
            if ((i & 0xFF) == 13) break;
        }
        text("\r\n");
    } else if (n) while ((i = taste()) != 0) if (i == 0x4200) { menue(&wahl); break; }   /* schon vorher gedrueckt; gewartet wird bei nur einem Kern nicht */
    if (!dat[0].da && n) { meld(0, "fehlt"); rueck = wahl != 0; }
    if (hing) { meld(0, "kam beim letzten Start nicht bis zum Ende"); rueck = 1; }
    while (n) {
        if (rueck) { text("Es startet "); text(aname[wahl]); text(".\r\n"); for (t = takt(); (u16)(takt() - t) < 55 && !taste();) ; }
        i_wahl = wahl + 1 | (rueck ? 0x100 : 0) | (!wahl && probe ? 0x200 : 0) | (wahl < 2 ? sicher : 0);
        if (!wahl && probe == 1) { vermerk(1); probe = 2; }
        starte(wahl);
        dat[wahl].da = 0; rueck = 1; n--;
        for (wahl = 0; wahl < 2 && !dat[wahl].da; wahl++) ;
    }
    text("\r\nRD2: Kein startf\x84higer Kern auf dem Startlaufwerk (RDKERN.SYS).\r\nBitte von einer Startdiskette starten.\r\n");
}
