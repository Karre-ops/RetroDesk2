/* GERPAR.C - Blockgeraete fuer FORMAT und SYS: INT 21h 440Dh/4411h, DPB (1Fh, 32h, 7302h), Datentraegerkennung (docs/KERN32.md). GPL v2 oder spaeter. */
#include "K.H"
u8 *ger_sek;                                      /* ein Sektor, dos_vor() */
#define sek ger_sek

static void bpb_standard(int d, u8 *q)            /* q: BPB ab Bootsektor+11, 53 Bytes: so wird ein leerer Datentraeger eingeteilt */
{
    DRV *v = &drv[d]; u32 n, sp, t, spt = 9, h = 2;
    kset(q, 0, 53); W(q) = 512; q[5] = 2;
    if (!(v->bios & 0x80)) {
        static const u8 tab[5][6] = { { 9, 2, 112, 0xFD, 2, 40 }, { 15, 1, 224, 0xF9, 7, 80 }, { 9, 2, 112, 0xF9, 3, 80 }, { 18, 1, 224, 0xF0, 9, 80 }, { 36, 2, 240, 0xF0, 9, 80 } };
        const u8 *z = tab[v->pt < 1 ? 0 : v->pt > 4 ? 4 : v->pt - 1];
        q[2] = z[1]; W(q + 3) = 1; W(q + 6) = z[2]; W(q + 8) = (u16)(z[0] * 2 * z[5]); q[10] = z[3]; W(q + 11) = z[4]; W(q + 13) = z[0]; W(q + 15) = 2; return;
    }
    bios_geo(v->bios, &spt, &h); n = v->pn; q[10] = 0xF8; W(q + 13) = (u16)spt; W(q + 15) = (u16)h; D(q + 17) = v->lba0;
    if (v->pt == 0x0B || v->pt == 0x0C) {
        sp = n <= 532480UL ? 1 : n <= 16777216UL ? 8 : n <= 33554432UL ? 16 : n <= 67108864UL ? 32 : 64;
        W(q + 3) = 32; t = 128 * sp + 1; D(q + 25) = (n - 32 + t - 1) / t; D(q + 33) = 2; W(q + 37) = 1; W(q + 39) = 6; D(q + 21) = n;
    } else {
        W(q + 3) = 1; W(q + 6) = 512; if (n > 0xFFFF) D(q + 21) = n; else W(q + 8) = (u16)n;
        if (n < 32680) { sp = 8; W(q + 11) = (u16)((n / sp + 2) * 3 / 1024 + 1); }   /* FAT12 */
        else { if (n > 4194144UL) D(q + 21) = n = 4194144UL; for (sp = 4; sp < 64 && n / sp > 65000UL; sp <<= 1) ; t = 256 * sp + 2; W(q + 11) = (u16)((n - 33 + t - 1) / t); }
    }
    q[2] = (u8)sp;
}
static int boot(int d)                            /* Bootsektor nach sek */
{
    u32 s = drv[d].spt ? drv[d].spt : 9, h = drv[d].heads ? drv[d].heads : 2; int e;
    fat_flush(d); e = bios_geo(drv[d].bios, &s, &h); if (!e) e = bios_rw(drv[d].bios, drv[d].lba0, 1, sek, 0);
    return e ? e == 0x80 ? 21 : 31 : 0;
}
static void neu(int d) { fat_ruhe(d); fat_weg(d); drv[d].da = drv[d].nurles = 0; drv[d].summe = 0; }

void dpb_bau(int d, u8 *p)                        /* 61 Bytes; das Laufwerk ist bereit */
{
    DRV *v = &drv[d]; u8 s = 0; while (1UL << s < v->spc) s++;
    kset(p, 0, 61); p[0] = (u8)d; p[1] = (u8)(v->bios & 0x7F); W(p + 2) = 512; p[4] = (u8)(v->spc - 1); p[5] = s; W(p + 6) = (u16)v->fat0; p[8] = (u8)v->nfat; W(p + 9) = (u16)v->rootn;
    if (v->ft != 32) { W(p + 0x0B) = (u16)v->data0; W(p + 0x0D) = (u16)(v->ncl + 1); W(p + 0x0F) = (u16)v->fatsz; W(p + 0x11) = (u16)v->root0; }
    W(p + 0x13) = (SYSV & 15) + 0x22; W(p + 0x15) = SYSV >> 4; p[0x17] = v->media; D(p + 0x19) = 0xFFFFFFFFUL; W(p + 0x1D) = (u16)(v->such > 0xFFFF ? 0 : v->such);
    D(p + 0x1F) = v->frei; W(p + 0x25) = (u16)(v->infos ? v->infos : 0xFFFF); W(p + 0x27) = (u16)(v->ft == 32 ? 6 : 0xFFFF);
    D(p + 0x29) = v->data0; D(p + 0x2D) = v->ncl + 1; D(p + 0x31) = v->fatsz; D(p + 0x35) = v->rootcl; D(p + 0x39) = v->such;
}
static int spur(int d, u8 *p, int wr)             /* Paket: Fkt, Kopf, Zylinder, erster Sektor, Anzahl, Puffer */
{
    DRV *v = &drv[d]; u32 s = v->spt ? v->spt : 9, h = v->heads ? v->heads : 2; int e;
    if (bios_geo(v->bios, &s, &h)) return 21;
    fat_ruhe(d); e = bios_rw(v->bios, ((u32)W(p + 3) * h + W(p + 1)) * s + W(p + 5), W(p + 7), LIN(W(p + 11), W(p + 9)), wr);
    if (wr) neu(d);
    return e ? e == 3 ? 19 : e == 0x80 ? 21 : 31 : 0;
}
static int spurpruef(int d, u8 *p)                /* Paket: Fkt (Bit 0: mehrere Spuren), Kopf, Zylinder, Zahl der Spuren */
{
    u8 *b = pruefpuf; DRV *v = &drv[d]; u32 s = v->spt ? v->spt : 9, h = v->heads ? v->heads : 2, a, n, k; int e;
    if (bios_geo(v->bios, &s, &h)) return 21; fat_flush(d);
    a = ((u32)W(p + 3) * h + W(p + 1)) * s; n = s * (p[0] & 1 && W(p + 5) ? W(p + 5) : 1);
    for (; n; n -= k, a += k) { k = n > 8 ? 8 : n; if ((e = bios_rw(v->bios, a, k, b, 0)) != 0) return e == 0x80 ? 21 : e == 6 ? 34 : e == 4 ? 27 : 23; }
    return 0;
}
static int spurformat(int d, u8 *p)
{
    DRV *v = &drv[d]; FRAME r; u32 i, s = v->spt ? v->spt : 9; u8 *t = (u8 *)BOUNCE;
    if (WL(v->bios)) { int e = drv_bereit(d); return e == 26 ? 0 : e; }
    if (v->bios & 0x80) return 0;                 /* Platten sind ab Werk eingeteilt */
    neu(d);
    for (i = 0; i < s; i++) { t[i * 4] = p[3]; t[i * 4 + 1] = p[1]; t[i * 4 + 2] = (u8)(i + 1); t[i * 4 + 3] = 2; }
    fclr(&r); r.eax = 0x0500 | s; r.ecx = (u32)p[3] << 8 | 1; r.edx = (u32)p[1] << 8 | v->bios; r.es = BOUNCE >> 4; k_int13(&r);
    return r.fl & F_CF ? AH(&r) == 3 ? 19 : AH(&r) == 0x80 ? 21 : 31 : 0;
}
int ioctl_blk(int d, u8 fkt, int fat32, u8 *p)    /* 440Dh, CL = fkt; 0 oder DOS-Fehler */
{
    DRV *v = &drv[d]; FRAME r; u32 s, h; int e; u8 b[53];
    static const u8 art[5] = { 0, 1, 2, 7, 9 };
    if ((fkt == 0x40 || fkt == 0x41 || fkt == 0x42 || fkt == 0x61 || fkt == 0x62) && (e = fat_waehl(d)) != 0) return e;
    switch (fkt) {
    case 0x60:
        bpb_standard(d, b);
        if (p[0] & 1 && !(e = drv_bereit(d)) && !(e = boot(d))) { kset(b, 0, 53); kcpy(b, sek + 11, v->ft == 32 ? 53 : 25); }
        kset(p + 1, 0, 37);
        p[1] = (u8)(WL(v->bios) ? 7 : v->bios & 0x80 ? 5 : art[v->pt < 1 ? 0 : v->pt > 4 ? 4 : v->pt - 1]); W(p + 2) = (u16)(WL(v->bios) ? 2 : v->bios & 0x80 ? 1 : v->pt > 1 ? 2 : 0);
        s = W(b + 8) ? W(b + 8) : D(b + 21); h = (u32)W(b + 13) * W(b + 15); W(p + 4) = (u16)(h ? (s + h - 1) / h : 0); p[6] = 0;
        kcpy(p + 7, b, fat32 ? 53 : 25); return 0;
    case 0x40:
        if (v->bios & 0x80) return 0;
        neu(d); s = W(p + 7 + 13); if (!s || s > 63) return 0; v->spt = s; v->heads = W(p + 7 + 15) ? W(p + 7 + 15) : 2; bios_geo(v->bios, &v->spt, &v->heads);
        h = W(p + 4) ? W(p + 4) : 80; fclr(&r); r.eax = 0x1800; r.ecx = (h - 1) << 8 | s; r.edx = v->bios; k_int13(&r);
        if (!(r.fl & F_CF) && !AH(&r)) { W(0x78) = DI(&r); W(0x7A) = (u16)r.es; }
        return 0;
    case 0x41: return spur(d, p, 1);
    case 0x61: return spur(d, p, 0);
    case 0x42: return spurformat(d, p);
    case 0x62: return spurpruef(d, p);
    case 0x66: case 0x46:
        if ((e = drv_bereit(d)) != 0 || (e = boot(d)) != 0) return e;
        s = v->ft == 32 ? 66 : 38; if (sek[s] != 0x29 && sek[s] != 0x28) return 1;
        if (fkt == 0x66) { W(p) = 0; kcpy(p + 2, sek + s + 1, 23); return 0; }
        kcpy(sek + s + 1, p + 2, 15); e = bios_rw(v->bios, v->lba0, 1, sek, 1); s = W(sek + 50);
        if (!e && v->ft == 32 && s && s < W(sek + 14)) e = bios_rw(v->bios, v->lba0 + s, 1, sek, 1);   /* Sicherung des Startsektors */
        neu(d); return e ? e == 3 ? 19 : 31 : 0;
    case 0x67: p[1] = 1; return 0;
    case 0x68: if (v->bios & 0x80) return 1; p[0] = 1; p[1] = art[v->pt < 1 ? 0 : v->pt > 4 ? 4 : v->pt - 1]; return 0;
    case 0x4A: case 0x4B: return fat_hat(d) ? 5 : 0;   /* Sperren zum Formatieren und Reparieren: nicht, solange dort Dateien offen sind */
    case 0x47: case 0x48: return 0;
    case 0x6A: case 0x6B: neu(d); return 0;
    }
    return 1;
}
