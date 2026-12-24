/* FAT.C - FAT12, FAT16 und FAT32 mit Zwischenspeicher (docs/KERN32.md)
 * Schreibreihenfolge: Daten sofort, beim Schliessen und Leeren erst die FATs, dann die Verzeichnisse. */
#include "K.H"
DRV drv[MAXDRV]; int ndrv, bootdrv; SFT sft[MAXSFT];
#define NWEG 4
typedef struct { u32 lba, zeit; u8 bios, da, schmutz, d; } SEKT;   /* schmutz: 1 Verzeichnis, 2 FAT */
static SEKT *sk; static u8 *sd; static u32 nset, uhr_; static u8 *lauf;   /* lauf: 8 KB Vorauslesen */
static u8 dreckig[MAXDRV];
#define TICKS D(0x46C)

static int fehl(int e) { return e == 3 ? 19 : e == 0x80 ? 21 : e == 4 ? 27 : e == 0x10 ? 23 : e == 6 ? 34 : 31; }   /* BIOS -> DOS */
static SEKT *finde(int b, u32 lba)
{
    u32 i, s = (lba ^ (lba >> 7) ^ b) % nset * NWEG;
    for (i = 0; i < NWEG; i++) if (sk[s + i].da && sk[s + i].lba == lba && sk[s + i].bios == b) { sk[s + i].zeit = ++uhr_; return &sk[s + i]; }
    return 0;
}
static u8 *dat(SEKT *s) { return sd + ((u32)(s - sk) << 9); }
static int raus(SEKT *s)                          /* schmutzigen Sektor schreiben; FAT auch in die Kopien */
{
    DRV *v = &drv[s->d]; u32 i; int e;
    if (!s->schmutz) return 0;
    if ((e = bios_rw(s->bios, s->lba, 1, dat(s), 1)) != 0) return fehl(e);
    if (s->schmutz == 2) for (i = 1; i < v->nfat; i++) if ((e = bios_rw(s->bios, s->lba + i * v->fatsz, 1, dat(s), 1)) != 0) return fehl(e);
    s->schmutz = 0; return 0;
}
static SEKT *platz(int b, u32 lba, int *e)
{
    u32 i, k, s = (lba ^ (lba >> 7) ^ b) % nset * NWEG, weg = 0; SEKT *x;
    for (;;) {                                    /* den aeltesten; laesst er sich nicht schreiben, den naechsten */
        for (k = NWEG, i = 0; i < NWEG; i++) { if (!sk[s + i].da) { k = i; break; } if (!(weg >> i & 1) && (k == NWEG || sk[s + i].zeit < sk[s + k].zeit)) k = i; }
        if (k == NWEG) return 0;
        x = &sk[s + k]; if (!x->da || !(*e = raus(x))) break; weg |= 1UL << k;
    }
    *e = 0; x->da = 1; x->lba = lba; x->bios = (u8)b; x->zeit = ++uhr_; x->schmutz = 0; return x;
}
/* Sektor sek des Laufwerks d; vor = so viele Sektoren duerfen vorausgelesen werden */
static u8 *hole(int d, u32 sek, u32 vor, int *e)
{
    DRV *v = &drv[d]; u32 lba = v->lba0 + sek, n, i; SEKT *s = finde(v->bios, lba);
    *e = 0; if (!v->da) { *e = 34; return 0; }    /* mitten in der Arbeit gewechselt */
    if (s) return dat(s);
    n = vor > 16 ? 16 : vor ? vor : 1;
    if (sek + n > v->nsec) n = v->nsec > sek ? v->nsec - sek : 1;
    if (v->ft != 32 && !(v->bios & 0x80)) { i = v->spt - lba % v->spt; if (n > i) n = i; }
    if (bios_rw(v->bios, lba, n, lauf, 0)) { n = 1; if ((*e = bios_rw(v->bios, lba, 1, lauf, 0)) != 0) { *e = fehl(*e); return 0; } }
    for (i = n; i-- > 0; ) {                      /* der gewuenschte Sektor zuletzt, damit ihn keiner verdraengt */
        if (finde(v->bios, lba + i)) continue;
        if (!(s = platz(v->bios, lba + i, e))) return 0;
        s->d = (u8)d; kcpy(dat(s), lauf + (i << 9), 512);
    }
    return dat(finde(v->bios, lba));
}
static void schmutzig(int d, u32 sek, int art) { SEKT *s = finde(drv[d].bios, drv[d].lba0 + sek); if (s) { s->schmutz = (u8)art; s->d = (u8)d; dreckig[d] = 1; } }
static void verwerfen(int b)                      /* anderer Datentraeger: auch Ungeschriebenes gehoert nicht mehr hierher, offene Dateien sind ungueltig */
{
    u32 i; int d;
    for (i = 0; i < nset * NWEG; i++) if (sk[i].bios == b) sk[i].da = sk[i].schmutz = 0;
    for (d = 0; d < ndrv; d++) if (drv[d].bios == b) { drv[d].da = drv[d].prf = 0; drv[d].gen++; drv[d].summe = 0; drv[d].spt = 0; dreckig[d] = 0; }
}
int fat_flush(int d)                              /* 0 oder der erste Fehler; Ungeschriebenes bleibt dann vorgemerkt */
{
    u32 i; int a, k, e, r, erg = 0; u8 *p;
    for (k = 0; k < ndrv; k++) {
        if ((d >= 0 && k != d) || !dreckig[k]) continue;
        e = 0;
        if (drv[k].ft == 32 && drv[k].infos && (p = hole(k, drv[k].infos, 1, &a)) != 0) { D(p + 488) = drv[k].frei; D(p + 492) = drv[k].such; schmutzig(k, drv[k].infos, 1); }
        for (a = 2; a; a--) for (i = 0; i < nset * NWEG; i++) if (sk[i].da && sk[i].schmutz == a && sk[i].d == k && !(e && drv[k].bios < 0x80)) { r = raus(&sk[i]); if (r && !e) e = r; }
        if (!e) dreckig[k] = 0;
        else if (e == 19 && drv[k].bios < 0x80) verwerfen(drv[k].bios);   /* schreibgeschuetzt: nichts davon darf auf die naechste Diskette */
        if (!erg) erg = e;
    }
    return erg;
}
void fat_weg(int d)                               /* Gelesenes verwerfen (fremdes Schreiben) */
{
    u32 i; for (i = 0; i < nset * NWEG; i++) if (sk[i].bios == drv[d].bios && !sk[i].schmutz) sk[i].da = 0;
}
void fat_bios13(int b, int art)
{
    int d;
    for (d = 0; d < ndrv; d++) if (drv[d].bios == b) { if (dreckig[d]) fat_flush(d); if (art == 1) { fat_weg(d); drv[d].da = 0; } else if (art == 2 && b < 0x80) drv[d].prf = 1; }
}
static u32 summe(const u8 *p) { u32 i, s = 0x52443253UL; for (i = 0; i < 512; i++) s = (s << 5 | s >> 27) + p[i]; return s ? s : 1; }
int fat_wechsel(int b)                            /* Wechsel gemeldet oder moeglich. Ist etwas offen oder ungeschrieben, entscheidet der Bootsektor: manche Laufwerke melden immer einen Wechsel */
{
    static u8 t[512]; int d, i, e, ref = -1, nutz = 0;
    for (d = 0; d < ndrv; d++) if (drv[d].bios == b && drv[d].da) { if (ref < 0) ref = d; if (dreckig[d]) nutz = 1; }
    if (ref < 0) return 1;
    for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && drv[sft[i].drv].bios == b && sft[i].gen == drv[sft[i].drv].gen) nutz = 1;
    if (nutz) {
        d_wechsel++; e = bios_rw(b, 0, 1, t, 0); d_wechsel--; if (e) return -e;
        if (summe(t) == drv[ref].summe) { fat_weg(ref); for (d = 0; d < ndrv; d++) if (drv[d].bios == b) drv[d].prf = 0; return 0; }
        kprintf("K32: andere Diskette in %x, offene Dateien ungueltig\n", b);
    }
    verwerfen(b); return 1;
}

/* ---- FAT ---- */
static u32 clsek(DRV *v, u32 c) { return v->data0 + (c - 2) * v->spc; }
static u32 fatget(int d, u32 c, int *e)           /* 0 frei, >= 0FFFFFF8h Ende */
{
    DRV *v = &drv[d]; u8 *p; u32 o, w;
    if (v->ft == 12) {
        o = c + c / 2; if (!(p = hole(d, v->fat0 + (o >> 9), 8, e))) return 0;
        w = p[o & 511]; o++; if (!(p = hole(d, v->fat0 + (o >> 9), 8, e))) return 0;
        w |= (u32)p[o & 511] << 8; w = c & 1 ? w >> 4 : w & 0xFFF; return w >= 0xFF7 ? w | 0x0FFFF000UL : w;
    }
    o = v->ft == 16 ? c * 2 : c * 4;
    if (!(p = hole(d, v->fat0 + (o >> 9), 8, e))) return 0;
    if (v->ft == 16) { w = W(p + (o & 511)); return w >= 0xFFF7 ? w | 0x0FFF0000UL : w; }
    return D(p + (o & 511)) & 0x0FFFFFFFUL;
}
static int fatset(int d, u32 c, u32 w)
{
    DRV *v = &drv[d]; u8 *p; u32 o; int e;
    if (v->ft == 12) {
        o = c + c / 2; if (!(p = hole(d, v->fat0 + (o >> 9), 8, &e))) return e;
        p[o & 511] = (u8)(c & 1 ? (p[o & 511] & 15) | (w << 4) : w); schmutzig(d, v->fat0 + (o >> 9), 2);
        o++; if (!(p = hole(d, v->fat0 + (o >> 9), 8, &e))) return e;
        p[o & 511] = (u8)(c & 1 ? w >> 4 : (p[o & 511] & 0xF0) | ((w >> 8) & 15)); schmutzig(d, v->fat0 + (o >> 9), 2);
        return 0;
    }
    o = v->ft == 16 ? c * 2 : c * 4;
    if (!(p = hole(d, v->fat0 + (o >> 9), 8, &e))) return e;
    if (v->ft == 16) W(p + (o & 511)) = (u16)w; else D(p + (o & 511)) = (D(p + (o & 511)) & 0xF0000000UL) | (w & 0x0FFFFFFFUL);
    schmutzig(d, v->fat0 + (o >> 9), 2); return 0;
}
static u32 neucl(int d, u32 nach, int *e)         /* freien Cluster suchen, als Ende eintragen, an nach haengen */
{
    DRV *v = &drv[d]; u32 i, c = nach ? nach + 1 : v->such;
    for (i = 0; i < v->ncl; i++, c++) {
        if (c < 2 || c >= v->ncl + 2) c = 2;
        if (!fatget(d, c, e)) {
            if (*e) return 0;
            if ((*e = fatset(d, c, 0x0FFFFFFFUL)) != 0) return 0;
            if (nach && (*e = fatset(d, nach, c)) != 0) return 0;
            v->such = c + 1; if (v->frei != 0xFFFFFFFFUL && v->frei) v->frei--;
            return c;
        }
    }
    *e = 39; return 0;                            /* Datentraeger voll */
}
static int freikette(int d, u32 c)
{
    u32 n; int e = 0; DRV *v = &drv[d]; u32 z = 0;
    while (c >= 2 && c < v->ncl + 2 && z++ <= v->ncl) {
        n = fatget(d, c, &e); if (e) return e;
        if ((e = fatset(d, c, 0)) != 0) return e;
        if (v->frei != 0xFFFFFFFFUL) v->frei++;
        if (c < v->such) v->such = c;
        c = n;
    }
    return 0;
}
u32 fat_frei(int d)
{
    DRV *v = &drv[d]; u32 c, n = 0; int e = 0;
    if (v->frei == 0xFFFFFFFFUL) { for (c = 2; c < v->ncl + 2; c++) { if (!fatget(d, c, &e)) n++; if (e) return 0; } v->frei = n; }
    return v->frei;
}

/* ---- Laufwerke ---- */
static int bpb(int d)
{
    static const u8 std[6] = { 9, 9, 15, 9, 18, 36 };
    DRV *v = &drv[d]; u8 *b = lauf; u32 s = 9, h = 2, n; int e;
    if (bios_geo(v->bios, &s, &h)) return 21;
    d_wechsel++; e = bios_rw(v->bios, v->lba0, 1, b, 0); d_wechsel--; if (e) return fehl(e);
    if (v->bios < 0x80) { n = summe(b); if (v->summe && v->summe != n) { h = v->spt; s = v->heads; verwerfen(v->bios); v->spt = h; v->heads = s; } v->summe = n; }
    if (W(b + 11) != 512 || !b[13] || !b[16] || (b[0] != 0xEB && b[0] != 0xE9)) {   /* auch DOS-1.x-Disketten ohne BPB */
        if (v->bios < 0x80) { s = v->spt ? v->spt : std[v->pt > 5 ? 5 : v->pt]; h = v->spt && v->heads ? v->heads : 2; bios_geo(v->bios, &s, &h); }   /* fuer rohe Zugriffe: wie mit 440Dh eingestellt oder nach der Laufwerksart */
        return 26;
    }
    v->spc = b[13]; v->nfat = b[16]; v->rootn = W(b + 17); v->media = b[21];
    v->nsec = W(b + 19) ? W(b + 19) : D(b + 32); v->fatsz = W(b + 22) ? W(b + 22) : D(b + 36);
    v->fat0 = W(b + 14); v->root0 = v->fat0 + v->nfat * v->fatsz; v->data0 = v->root0 + (v->rootn + 15) / 16;
    v->ncl = (v->nsec - v->data0) / v->spc; v->ft = (u8)(v->ncl < 4085 ? 12 : v->ncl < 65525UL ? 16 : 32);
    if (!W(b + 22)) v->ft = 32;
    n = v->ft == 32 ? 64 : 36;
    v->rootcl = v->ft == 32 ? D(b + 44) : 0; v->infos = v->ft == 32 ? W(b + 48) : 0;
    v->serial = b[n + 2] == 0x29 || b[n + 2] == 0x28 ? D(b + n + 3) : 0;
    if (!(v->bios & 0x80)) { v->spt = W(b + 24) ? W(b + 24) : 9; v->heads = W(b + 26) ? W(b + 26) : 2; bios_geo(v->bios, &v->spt, &v->heads); }
    else { v->spt = s; v->heads = h; }
    v->frei = 0xFFFFFFFFUL; v->such = 2; v->da = 1;
    if (v->infos && v->infos < v->fat0 && !bios_rw(v->bios, v->lba0 + v->infos, 1, b, 0) && D(b) == 0x41615252UL && D(b + 484) == 0x61417272UL) {
        if (D(b + 488) <= v->ncl) v->frei = D(b + 488);
        if (D(b + 492) >= 2 && D(b + 492) < v->ncl + 2) v->such = D(b + 492);
    } else v->infos = 0;
    return 0;
}
int drv_bereit(int d)
{
    DRV *v; FRAME r; int e;
    if (d < 0 || d >= ndrv) return 15;
    v = &drv[d]; letztlw = d;
    if (!(v->bios & 0x80) && v->da && (v->prf || TICKS - v->zeit > 18)) {   /* Wechselleitung fragen, wenn laenger nichts war; Laufwerke ohne sie melden auch CF */
        fclr(&r); r.eax = 0x1600; r.edx = v->bios; d_eigen++; v86_int(0x13, &r); d_eigen--;
        if ((v->prf || r.fl & F_CF) && (e = fat_wechsel(v->bios)) < 0) { v->prf = 1; return fehl(-e); }
    }
    if (!v->da) { if ((e = bpb(d)) != 0) return e; v->wechsel = 1; }
    v->zeit = TICKS; return 0;
}
static int neudrv(int bios, u32 lba0, u8 pt, u32 pn) { DRV *v = &drv[ndrv]; kset(v, 0, sizeof *v); v->pt = pt; v->pn = pn; v->bios = (u8)bios; v->lba0 = lba0; v->frei = 0xFFFFFFFFUL; return ndrv++; }
static u8 diskart(int b) { FRAME r; fclr(&r); r.eax = 0x0800; r.edx = b; d_eigen++; v86_int(0x13, &r); d_eigen--; return (u8)(r.fl & F_CF ? 0 : BL(&r)); }
static int fattyp(u8 t) { return t == 1 || t == 4 || t == 6 || t == 0xB || t == 0xC || t == 0xE; }
void fat_init(void)
{
    nset = ki.ext > 7168 ? 256 : 128;             /* 512 bzw. 256 KB */
    sk = (SEKT *)kalloc(nset * NWEG * sizeof(SEKT)); sd = kalloc(nset * NWEG * 512); lauf = kalloc(8192);
}
void lw_suchen(void)                              /* nach v86_init: Disketten, dann Partitionen wie DOS (primaer je Platte, dann logische) */
{
    int b, i, nf, nh; u32 s, h, basis, ext; u8 *p = lauf; u8 mbr[2][64]; u8 gut[2];
    nf = W(0x410) & 1 ? ((W(0x410) >> 6) & 3) + 1 : 0; nh = *(u8 *)0x475; if (nh > 2) nh = 2; if (nf > 2) nf = 2;
    neudrv(0, 0, diskart(0), 0); neudrv(nf > 1 ? 1 : 0, 0, diskart(nf > 1), 0);
    if (!nf) drv[0].bios = drv[1].bios = 0x7F;
    for (b = 0; b < nh; b++) {
        gut[b] = 0; if (bios_geo(0x80 + b, &s, &h) || bios_rw(0x80 + b, 0, 1, p, 0) || W(p + 510) != 0xAA55) continue;
        kcpy(mbr[b], p + 446, 64); gut[b] = 1;
        for (i = 0; i < 4; i++) if (fattyp(mbr[b][i * 16 + 4])) { neudrv(0x80 + b, D(mbr[b] + i * 16 + 8), mbr[b][i * 16 + 4], D(mbr[b] + i * 16 + 12)); break; }
    }
    for (b = 0; b < nh; b++) if (gut[b]) {
        for (i = 0; i < 4; i++) {
            u8 t = mbr[b][i * 16 + 4]; if (t != 5 && t != 0xF) continue;
            basis = ext = D(mbr[b] + i * 16 + 8);
            for (s = 0; s < 24 && ndrv < MAXDRV; s++) {
                if (bios_rw(0x80 + b, ext, 1, p, 0) || W(p + 510) != 0xAA55) break;
                if (fattyp(p[446 + 4])) neudrv(0x80 + b, ext + D(p + 446 + 8), p[446 + 4], D(p + 446 + 12));
                if (p[462 + 4] != 5 && p[462 + 4] != 0xF) break;
                ext = basis + D(p + 462 + 8);
            }
        }
    }
    for (b = 0; b < nh; b++) if (gut[b]) {        /* weitere primaere */
        int erst = 1; for (i = 0; i < 4 && ndrv < MAXDRV; i++) if (fattyp(mbr[b][i * 16 + 4])) { if (!erst) neudrv(0x80 + b, D(mbr[b] + i * 16 + 8), mbr[b][i * 16 + 4], D(mbr[b] + i * 16 + 12)); erst = 0; }
    }
    bootdrv = 0; for (i = 0; i < ndrv; i++) if (drv[i].bios == ki.boot) { bootdrv = i; break; }
    for (i = 2; i < ndrv; i++) kprintf("K32: %c: BIOS %x ab %u\n", 'A' + i, drv[i].bios, drv[i].lba0);
}

/* ---- Namen und Verzeichnisse ---- */
static u8 gr(u8 c) { return (u8)(c >= 'a' && c <= 'z' ? c - 32 : c == 0x84 ? 0x8E : c == 0x94 ? 0x99 : c == 0x81 ? 0x9A : c == 0x82 ? 0x90 : c == 0x87 ? 0x80 : c == 0x86 ? 0x8F : c == 0x91 ? 0x92 : c == 0xA4 ? 0xA5 : c); }
void fat_fcb(const char *n, u8 *f)                /* "NAME.EXT" -> 11 Zeichen, * wird zu ? */
{
    int i; kset(f, ' ', 11);
    if (n[0] == '.') { f[0] = '.'; if (n[1] == '.') f[1] = '.'; return; }
    for (i = 0; *n && *n != '.' && *n != '\\'; n++) { if (*n == '*') { while (i < 8) f[i++] = '?'; } else if (i < 8) f[i++] = gr(*n); }
    while (*n && *n != '.' && *n != '\\') n++;
    if (*n == '.') for (n++, i = 8; *n && *n != '\\' && *n != '.'; n++) { if (*n == '*') { while (i < 11) f[i++] = '?'; } else if (i < 11) f[i++] = gr(*n); }
}
static int schlecht(u8 c) { return c <= 32 || c == '"' || c == '/' || c == '[' || c == ']' || c == ':' || c == '|' || c == '<' || c == '>' || c == '+' || c == '=' || c == ';' || c == ','; }
int fat_pfad(const char *p, char *z)              /* z: 128 Zeichen */
{
    int d, n, k; char t[13];
    if (p[0] && p[1] == ':') { d = gr(p[0]) - 'A'; p += 2; } else { d = aktlw; }
    if (!lw_da(d)) return 15;
    z[0] = (char)('A' + d); z[1] = ':'; z[2] = '\\'; n = 3;
    if (*p == '\\' || *p == '/') p++; else { const char *c = drv[d].cwd; while (*c) z[n++] = *c++; if (n > 3) z[n++] = '\\'; }
    while (*p) {
        const char *s = p; int pk = 0, vor = 0, nach = 0;
        while (*p && *p != '\\' && *p != '/') p++;
        if (p == s) { if (!*p) break; return 3; }
        if (p - s == 1 && s[0] == '.') { if (*p) p++; continue; }
        if (p - s == 2 && s[0] == '.' && s[1] == '.') {
            if (n <= 3) return 3;
            n--; while (n > 3 && z[n - 1] != '\\') n--;
            if (*p) p++; continue;
        }
        for (k = 0; s < p; s++) {
            u8 c = gr(*s); if (schlecht(c) && c != ' ') return 3;
            if (c == ' ') continue;
            if (c == '.') { if (pk) return 3; pk = 1; t[k++] = '.'; continue; }
            if (pk ? nach++ < 3 : vor++ < 8) t[k++] = (char)c;
        }
        if (!vor) return 3;
        if (k && t[k - 1] == '.') k--;
        if (n + k > 126) return 3;
        for (d = 0; d < k; d++) z[n++] = t[d];
        if (*p) { p++; if (*p) z[n++] = '\\'; else { z[n] = 0; z[n + 1] = 0; return 0; } }
    }
    if (n > 3 && z[n - 1] == '\\') n--;
    z[n] = 0; return 0;
}
/* Sektor eines Verzeichnisses: pos = Eintrag (32 Bytes); cl 0 = Wurzel. Ergebnis Zeiger, lba im Laufwerk */
static u8 *deint(int d, u32 cl, u32 pos, u32 *lba, int *e, int neu)
{
    DRV *v = &drv[d]; u32 s = pos >> 4, k, c; u8 *p;
    if (!cl && v->ft != 32) { if (pos >= v->rootn) { *e = 18; return 0; } *lba = v->root0 + s; }
    else {
        c = cl ? cl : v->rootcl; k = s / v->spc;
        while (k--) {
            u32 n = fatget(d, c, e); if (*e) return 0;
            if (n < 2 || n >= v->ncl + 2) {
                if (!neu) { *e = 18; return 0; }
                if (!(n = neucl(d, c, e))) return 0;
                for (k = 0; k < v->spc; k++) { if (!(p = hole(d, clsek(v, n) + k, 1, e))) return 0; kset(p, 0, 512); schmutzig(d, clsek(v, n) + k, 1); }
                k = 0;
            }
            c = n;
        }
        *lba = clsek(v, c) + s % v->spc;
    }
    if (!(p = hole(d, *lba, v->spc, e))) return 0;
    return p + ((pos & 15) << 5);
}
static void lies(DENT *t, u32 lba, u32 pos, u8 *p, int ft)
{
    t->lba = lba; t->off = (u16)((pos & 15) << 5); t->attr = p[11]; t->zeit = W(p + 22); t->datum = W(p + 24);
    t->start = W(p + 26) | (ft == 32 ? (u32)(W(p + 20) & 0xFFF) << 16 : 0); t->size = D(p + 28); kcpy(t->name, p, 11);
    if (t->name[0] == 5) t->name[0] = 0xE5;
}
int fat_next(int d, u32 cl, u32 *pos, const u8 *m, u8 attr, DENT *t)
{
    u8 *p; u32 lba; int e = 0, i;
    for (;; ++*pos) {
        if (!(p = deint(d, cl, *pos, &lba, &e, 0))) return e;
        if (!p[0]) return 18;
        if (p[0] == 0xE5 || p[11] == 15) continue;
        if (attr == 8) { if ((p[11] & 0x18) != 8) continue; }
        else if (p[11] & ~attr & 0x1E) continue;
        for (i = 0; i < 11 && (m[i] == '?' || m[i] == (i || p[0] != 5 ? p[i] : 0xE5)); i++) ;
        if (i < 11) continue;
        lies(t, lba, *pos, p, drv[d].ft); ++*pos; return 0;
    }
}
static int eltern(const char *z, u32 *cl, const char **name)   /* Ordner von z oeffnen, letzten Namen liefern */
{
    int d = z[0] - 'A', e; const char *s = z + 3, *q; u8 f[11]; DENT t; u32 pos;
    if ((e = drv_bereit(d)) != 0) return e;
    *cl = 0;
    for (;;) {
        for (q = s; *q && *q != '\\'; q++) ;
        if (!*q) { *name = s; return 0; }
        fat_fcb(s, f); pos = 0; e = fat_next(d, *cl, &pos, f, 0x16, &t);
        if (e) return e == 18 ? 3 : e;
        if (!(t.attr & 0x10)) return 3;
        *cl = t.start; s = q + 1;
    }
}
int fat_such(const char *z, DENT *t)
{
    u32 cl, pos = 0; const char *n; u8 f[11]; int e = eltern(z, &cl, &n);
    if (e) return e;
    if (!*n) { kset(t, 0, sizeof *t); t->attr = 0x10; return 0; }
    fat_fcb(n, f); if ((e = fat_next(z[0] - 'A', cl, &pos, f, 0x16, t)) == 18) e = 2;
    return e;
}
int fat_dir(const char *z, u32 *cl)
{
    DENT t; int e = fat_such(z, &t);
    if (e) return e == 2 ? 3 : e;
    if (!(t.attr & 0x10)) return 3;
    *cl = t.start; return 0;
}
static void setze(u8 *p, const u8 *n, u8 attr, u32 cl, u32 size)
{
    kset(p, 0, 32); kcpy(p, n, 11); if (p[0] == 0xE5) p[0] = 5;
    p[11] = attr; W(p + 22) = (u16)k_zeit(); W(p + 24) = (u16)k_datum(); W(p + 18) = W(p + 24); W(p + 26) = (u16)cl; W(p + 20) = (u16)(cl >> 16); D(p + 28) = size;
}
static int anlegen(int d, u32 cl, const u8 *n, u8 attr, u32 start, DENT *t)
{
    u32 pos, lba; u8 *p; int e = 0;
    for (pos = 0; ; pos++) {
        if (!(p = deint(d, cl, pos, &lba, &e, 1))) return e == 18 ? 5 : e;
        if (!p[0] || p[0] == 0xE5) break;
    }
    setze(p, n, attr, start, 0); schmutzig(d, lba, 1); lies(t, lba, pos, p, drv[d].ft); return 0;
}
static int eintrag(int d, u32 lba, u16 off, u8 **p) { int e; u8 *q = hole(d, lba, 1, &e); if (!q) return e; *p = q + off; return 0; }
static void lnweg(int d, u32 cl, u32 lba, u16 off)   /* lange Namen vor dem Eintrag loeschen */
{
    u32 pos, l; u8 *p; int e = 0;
    for (pos = 0; (p = deint(d, cl, pos, &l, &e, 0)) != 0 && !(l == lba && ((pos & 15) << 5) == off); pos++) if (!p[0]) return;
    while (p && pos--) { p = deint(d, cl, pos, &l, &e, 0); if (!p || p[11] != 15 || p[0] == 0xE5) return; p[0] = 0xE5; schmutzig(d, l, 1); }
}
static SFT *offen(int d, u32 lba, u16 off, SFT *ausser)
{
    int i; for (i = 0; i < MAXSFT; i++) if (&sft[i] != ausser && sft[i].ref && !sft[i].art && sft[i].drv == d && sft[i].lba == lba && sft[i].off == off && sft[i].gen == drv[d].gen) return &sft[i];
    return 0;
}

/* ---- Dateien ---- */
static void fuell(SFT *s, int d, DENT *t)
{
    s->art = 0; s->drv = (u8)d; s->attr = t->attr; s->lba = t->lba; s->off = t->off; s->start = t->start; s->size = t->size;
    s->zeit = t->zeit; s->datum = t->datum; s->pos = 0; s->cl = 0; s->cli = 0; s->neu = 0; s->gen = drv[d].gen; kcpy(s->name, t->name, 11); drv[d].offen++;
}
int fat_open(const char *z, SFT *s)
{
    DENT t; int e = fat_such(z, &t); SFT *o;
    if (e) return e;
    if (t.attr & 0x18 || !z[3]) return 5;
    if ((s->mode & 3) && (t.attr & 1)) return 5;
    fuell(s, z[0] - 'A', &t);
    if ((o = offen(s->drv, s->lba, s->off, s)) != 0) { s->size = o->size; s->start = o->start; }   /* schon offen: Laenge steht noch nicht auf der Platte */
    return 0;
}
int fat_neu(const char *z, u8 attr, SFT *s, int nurneu)
{
    DENT t; u32 cl, pos = 0; const char *n; u8 f[11], *p; int e = eltern(z, &cl, &n), d = z[0] - 'A', i;
    if (e) return e;
    if (!*n) return 5;
    fat_fcb(n, f); for (i = 0; i < 11; i++) if (f[i] == '?') return 3;
    e = fat_next(d, cl, &pos, f, 0x16, &t);
    if (!e) {
        if (nurneu) return 80;
        if (t.attr & 0x11) return 5;
        if (offen(d, t.lba, t.off, s)) return 32;
        if (t.start && (e = freikette(d, t.start)) != 0) return e;
        if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e;
        setze(p, f, (u8)(attr | 0x20), 0, 0); schmutzig(d, t.lba, 1); lies(&t, t.lba, t.off >> 5, p, drv[d].ft);
    } else { if (e != 18) return e; if ((e = anlegen(d, cl, f, (u8)(attr | 0x20), 0, &t)) != 0) return e; }
    fuell(s, d, &t); s->neu = 1; return 0;
}
static int zucl(SFT *s, u32 k, int neu)           /* Cluster Nummer k der Datei nach s->cl */
{
    u32 n; int e = 0; DRV *v = &drv[s->drv]; int i;
    if (!s->start) {
        if (!neu) return 38;
        if (!(n = neucl(s->drv, 0, &e))) return e;
        s->start = n; s->cl = 0; for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && sft[i].drv == s->drv && sft[i].lba == s->lba && sft[i].off == s->off) sft[i].start = n;
    }
    if (!s->cl || k < s->cli) { s->cl = s->start; s->cli = 0; }
    while (s->cli < k) {
        n = fatget(s->drv, s->cl, &e); if (e) return e;
        if (n < 2 || n >= v->ncl + 2) { if (!neu) return 38; if (!(n = neucl(s->drv, s->cl, &e))) return e; }
        s->cl = n; s->cli++;
    }
    return 0;
}
int fat_read(SFT *s, u8 *b, u32 n, u32 *got)
{
    DRV *v = &drv[s->drv]; u32 bpc, o, k; u8 *p; int e = drv_bereit(s->drv);
    *got = 0; if (e) return e; if (s->gen != v->gen) return 34;
    bpc = v->spc << 9;
    if (s->pos >= s->size) return 0;
    if (n > s->size - s->pos) n = s->size - s->pos;
    while (n) {
        if ((e = zucl(s, s->pos / bpc, 0)) != 0) return e == 38 ? 0 : e;
        o = s->pos % bpc;
        if (!(o & 511) && n >= 4096) {            /* grosse Stuecke ohne Umweg, auch ueber zusammenhaengende Cluster */
            u32 sek = clsek(v, s->cl) + (o >> 9), c = s->cl, m;
            for (k = v->spc - (o >> 9); k < 16 && k < n >> 9; k += v->spc) { m = fatget(s->drv, c, &e); if (e) return e; if (m != c + 1) break; c = m; }
            if (k > 16) k = 16; if (k > n >> 9) k = n >> 9;
            if ((e = bios_rw(v->bios, v->lba0 + sek, k, b, 0)) != 0) return fehl(e);
            k <<= 9; b += k; n -= k; s->pos += k; *got += k; continue;
        }
        k = 512 - (o & 511); if (k > n) k = n;
        if (!(p = hole(s->drv, clsek(v, s->cl) + (o >> 9), v->spc - (o >> 9) > 1 ? v->spc - (o >> 9) : (n + 511) >> 9, &e))) return e;
        kcpy(b, p + (o & 511), k); b += k; n -= k; s->pos += k; *got += k;
    }
    return 0;
}
/* Hinter dem Dateiende angesetzt: reicht der Platz bis pos samt dem Cluster dort? Sonst wuerde alles Freie belegt, bevor es auffaellt */
static int zuweit(SFT *s, u32 pos)
{
    DRV *v = &drv[s->drv]; u32 bpc = v->spc << 9, hat = s->size ? (s->size - 1) / bpc + 1 : 0, soll = pos / bpc + 1;
    if (pos <= s->size || soll <= hat || soll - hat <= fat_frei(s->drv)) return 0;
    if (v->ft != 32) return 1; v->frei = 0xFFFFFFFFUL; return soll - hat > fat_frei(s->drv);   /* FSINFO kann falsch sein: zaehlen */
}
static int schreib(SFT *s, const u8 *b, u32 n, u32 *got)
{
    DRV *v = &drv[s->drv]; u32 bpc, o, k, sek, i; u8 *p; int e = drv_bereit(s->drv);
    *got = 0; if (e) return e; if (s->gen != v->gen) return 34;
    if (n && n > 0xFFFFFFFFUL - s->pos && !(n = 0xFFFFFFFFUL - s->pos)) return 0;   /* 4 GB - 1 ist das Ende */
    if (zuweit(s, n ? s->pos : s->pos ? s->pos - 1 : 0)) return n ? 0 : 39;
    bpc = v->spc << 9; s->neu = 1;
    if (!n) {                                     /* auf pos kuerzen oder verlaengern */
        if (s->pos < s->size) {
            if (!s->pos) { if (s->start) e = freikette(s->drv, s->start); s->start = s->size = 0; }
            else { u32 c; if ((e = zucl(s, (s->pos - 1) / bpc, 0)) != 0) return e; c = fatget(s->drv, s->cl, &e); if (e) return e;
                if (c >= 2 && c < v->ncl + 2) { e = fatset(s->drv, s->cl, 0x0FFFFFFFUL); if (!e) e = freikette(s->drv, c); } }
            s->cl = 0;
        } else if (s->pos > s->size && (e = zucl(s, (s->pos - 1) / bpc, 1)) != 0) return e;
        if (!e) s->size = s->pos;
        return e;
    }
    while (n) {
        if ((e = zucl(s, s->pos / bpc, 1)) != 0) return e == 39 ? 0 : e;   /* voll: kuerzer geschrieben, kein Fehler */
        o = s->pos % bpc; sek = clsek(v, s->cl) + (o >> 9);
        if (!(o & 511) && n >= 512) {             /* ganze Sektoren am Stueck */
            k = (bpc - o) >> 9; if (k > n >> 9) k = n >> 9; if (k > 16) k = 16;
            if ((e = bios_rw(v->bios, v->lba0 + sek, k, (void *)b, 1)) != 0) return fehl(e);
            for (i = 0; i < k; i++) { SEKT *x = finde(v->bios, v->lba0 + sek + i); if (x) kcpy(dat(x), b + (i << 9), 512); }
            k <<= 9;
        } else {
            k = 512 - (o & 511); if (k > n) k = n;
            if (!(p = hole(s->drv, sek, 1, &e))) return e;
            kcpy(p + (o & 511), b, k); if ((e = bios_rw(v->bios, v->lba0 + sek, 1, p, 1)) != 0) return fehl(e);
        }
        b += k; n -= k; s->pos += k; *got += k; if (s->pos > s->size) s->size = s->pos;
    }
    return 0;
}
int fat_write(SFT *s, const u8 *b, u32 n, u32 *got)
{
    int i, e = schreib(s, b, n, got); SFT *x;     /* dieselbe Datei nochmals offen: Laenge und Anfang gelten fuer alle */
    if (e != 34) for (i = 0; i < MAXSFT; i++) { x = &sft[i]; if (x != s && x->ref && !x->art && x->drv == s->drv && x->lba == s->lba && x->off == s->off && x->gen == s->gen) { x->size = s->size; x->start = s->start; if (!n) x->cl = 0; } }
    return e;
}
int fat_close(SFT *s)                             /* Laenge und Start eintragen, Zwischenspeicher leeren */
{
    u8 *p; int e;
    if (!s->neu) return 0;
    if ((e = drv_bereit(s->drv)) != 0) return e; if (s->gen != drv[s->drv].gen) { s->neu = 0; return 34; }
    if ((e = eintrag(s->drv, s->lba, s->off, &p)) != 0) return e;
    D(p + 28) = s->size; W(p + 26) = (u16)s->start; if (drv[s->drv].ft == 32) W(p + 20) = (u16)(s->start >> 16);
    if (s->neu == 2) { W(p + 22) = s->zeit; W(p + 24) = s->datum; } else { W(p + 22) = (u16)k_zeit(); W(p + 24) = (u16)k_datum(); p[11] |= 0x20; }
    schmutzig(s->drv, s->lba, 1); if ((e = fat_flush(s->drv)) == 0) s->neu = 0; return e;
}
int fat_del(const char *z)
{
    DENT t; u32 cl; const char *n; u8 *p; int e = fat_such(z, &t), d = z[0] - 'A', k;
    if (e) return e;
    if (t.attr & 0x19 || !z[3]) return 5;
    if (offen(d, t.lba, t.off, 0)) return 32;
    eltern(z, &cl, &n); lnweg(d, cl, t.lba, t.off);
    if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e;
    p[0] = 0xE5; schmutzig(d, t.lba, 1); e = freikette(d, t.start); k = fat_flush(d); return e ? e : k;
}
int fat_attr(const char *z, int neu)              /* neu < 0: lesen; Ergebnis Attribut oder -Fehler */
{
    DENT t; u8 *p; int e = fat_such(z, &t);
    if (e) return -e;
    if (neu < 0) return t.attr;
    if (!z[3] || neu & 0xD8) return -5;
    if ((e = eintrag(z[0] - 'A', t.lba, t.off, &p)) != 0) return -e;
    p[11] = (u8)((p[11] & 0x18) | (neu & 0x27)); neu = p[11]; schmutzig(z[0] - 'A', t.lba, 1); e = fat_flush(z[0] - 'A'); return e ? -e : neu;
}
int fat_ren(const char *a, const char *b)
{
    DENT t, u; u32 ca, cb; const char *n; u8 f[11], alt[32], *p; int e, d = a[0] - 'A'; SFT *o;
    if (a[0] != b[0]) return 17;
    if ((e = fat_such(a, &t)) != 0) return e;
    if (!a[3]) return 5;
    e = fat_such(b, &u); if (!e && !(u.lba == t.lba && u.off == t.off)) return 5; if (e && e != 2) return e;
    if ((e = eltern(a, &ca, &n)) != 0 || (e = eltern(b, &cb, &n)) != 0) return e;
    if (ca != cb && t.attr & 0x10) return 5;      /* Ordner nur umbenennen */
    fat_fcb(n, f); lnweg(d, ca, t.lba, t.off);
    if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e;
    if (ca == cb) { kcpy(p, f, 11); if (p[0] == 0xE5) p[0] = 5; schmutzig(d, t.lba, 1); }
    else {
        kcpy(alt, p, 32); if ((e = anlegen(d, cb, f, alt[11], 0, &u)) != 0) return e;
        if ((e = eintrag(d, u.lba, u.off, &p)) != 0) return e; kcpy(p + 11, alt + 11, 21); schmutzig(d, u.lba, 1);
        if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e; p[0] = 0xE5; schmutzig(d, t.lba, 1);
        while ((o = offen(d, t.lba, t.off, 0)) != 0) { o->lba = u.lba; o->off = u.off; }   /* offen: der Eintrag ist umgezogen */
    }
    return fat_flush(d);
}
int fat_mk(const char *z)
{
    DENT t; u32 cl, c, k; const char *n; u8 f[11], *p; int e, d = z[0] - 'A'; DRV *v = &drv[d];
    if (!(e = fat_such(z, &t))) return 5; if (e != 2) return e;
    if ((e = eltern(z, &cl, &n)) != 0) return e;
    fat_fcb(n, f); for (k = 0; k < 11; k++) if (f[k] == '?') return 3;
    if (!(c = neucl(d, 0, &e))) return e == 39 ? 5 : e;
    for (k = 0; k < v->spc; k++) {
        if (!(p = hole(d, clsek(v, c) + k, 1, &e))) return e;
        kset(p, 0, 512);
        if (!k) { setze(p, (const u8 *)".          ", 0x10, c, 0); setze(p + 32, (const u8 *)"..         ", 0x10, cl, 0); }
        schmutzig(d, clsek(v, c) + k, 1);
    }
    if ((e = anlegen(d, cl, f, 0x10, c, &t)) != 0) freikette(d, c);
    k = fat_flush(d); return e ? e : (int)k;
}
int fat_rm(const char *z)
{
    DENT t, u; u32 pos = 2, cl; const char *n; u8 *p; int e = fat_such(z, &t), d = z[0] - 'A', i, k;
    if (e) return e == 2 ? 3 : e;
    if (!(t.attr & 0x10)) return 3; if (!z[3]) return 16;
    for (i = 0; drv[d].cwd[i] && drv[d].cwd[i] == z[3 + i]; i++) ; if (!drv[d].cwd[i] && !z[3 + i]) return 16;
    if ((e = fat_next(d, t.start, &pos, (const u8 *)"???????????", 0x16, &u)) != 18) return e ? e : 5;
    eltern(z, &cl, &n); lnweg(d, cl, t.lba, t.off);
    if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e;
    p[0] = 0xE5; schmutzig(d, t.lba, 1); e = freikette(d, t.start); k = fat_flush(d); return e ? e : k;
}
