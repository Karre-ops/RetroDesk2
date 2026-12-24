/* DISK.C - Sektoren ueber INT 13h des BIOS im V86-Modus (docs/KERN32.md). Eigene Controller-Treiber setzen spaeter hier an. */
#include "K.H"
int d_eigen, d_wechsel;
static struct { u8 da, lba; u32 spt, heads; } geo[4];   /* 0, 1 Disketten, 2, 3 = 80h, 81h */
#define G(b) (&geo[(b) & 0x80 ? 2 + ((b) & 1) : (b) & 1])

static int geo_(int b, u32 *spt, u32 *heads)
{
    FRAME r;
    if (b & 0x80 && !G(b)->da) {
        fclr(&r); r.eax = 0x0800; r.edx = b; v86_int(0x13, &r);
        if (r.fl & F_CF || AH(&r)) return 1;
        G(b)->spt = CL(&r) & 63; G(b)->heads = DH(&r) + 1UL;
        if (!G(b)->spt) return 1;
        G(b)->da = 1;
        fclr(&r); r.eax = 0x4100; r.ebx = 0x55AA; r.edx = b; v86_int(0x13, &r);
        G(b)->lba = !(r.fl & F_CF) && BX(&r) == 0xAA55 && (CX(&r) & 1);
    } else if (!(b & 0x80)) { G(b)->spt = *spt; G(b)->heads = *heads; G(b)->da = 1; return 0; }
    *spt = G(b)->spt; *heads = G(b)->heads;
    return 0;
}
/* n Sektoren, hoechstens 16 (BOUNCE), bei CHS nur bis zum Ende der Spur. 0 = ok */
static int stueck(int b, u32 lba, u32 n, int wr)
{
    FRAME r; int v; u32 c, h, s;
    for (v = 0; v < 4; v++) {
        fclr(&r); r.edx = b;
        if (G(b)->lba) {
            u8 *p = (u8 *)(BOUNCE - 16);          /* Adresspaket, direkt unter dem Puffer */
            W(p) = 16; W(p + 2) = (u16)n; W(p + 4) = 0; W(p + 6) = BOUNCE >> 4; D(p + 8) = lba; D(p + 12) = 0;
            r.eax = wr ? 0x4300 : 0x4200; r.esi = 0; r.ds = (BOUNCE - 16) >> 4;
        } else {
            s = lba % G(b)->spt + 1; h = lba / G(b)->spt; c = h / G(b)->heads; h %= G(b)->heads;
            if (c > 1023) return 4;
            r.eax = (wr ? 0x0300 : 0x0200) | n; r.ecx = (c & 255) << 8 | c >> 8 << 6 | s; r.edx |= h << 8; r.es = BOUNCE >> 4;
        }
        v86_int(0x13, &r);
        if (!(r.fl & F_CF)) return 0;
        if (AH(&r) == 6 && !(b & 0x80) && !d_wechsel) return 6;
        if (AH(&r) == 3 || AH(&r) == 0x80 && v) return AH(&r);   /* schreibgeschuetzt, keine Diskette */
        c = AH(&r); fclr(&r); r.edx = b; v86_int(0x13, &r);
        AH(&r) = (u8)c;
    }
    return AH(&r) ? AH(&r) : 1;
}
int bios_geo(int b, u32 *spt, u32 *heads) { int e; d_eigen++; e = geo_(b, spt, heads); d_eigen--; return e; }
static int rw_(int b, u32 lba, u32 n, void *buf, int wr)
{
    u8 *p = buf; u32 k, m; int e;
    if (!G(b)->da) return 1;
    if (kdrv_platte(b)) return kdrv_rw(b, lba, n, buf, wr);
    while (n) {
        k = n > 16 ? 16 : n;
        if (!G(b)->lba) { m = G(b)->spt - lba % G(b)->spt; if (k > m) k = m; }
        if (wr) kcpy((u8 *)BOUNCE, p, k << 9);
        if ((e = stueck(b, lba, k, wr)) == 6 && !(b & 0x80) && !d_wechsel) {   /* Diskette gewechselt: nur weiter, wenn es dieselbe ist */
            if ((e = fat_wechsel(b)) != 0) return e < 0 ? -e : 6;
            if (wr) kcpy((u8 *)BOUNCE, p, k << 9); d_wechsel++; e = stueck(b, lba, k, wr); d_wechsel--;
        }
        if (e) return e;
        if (!wr) kcpy(p, (u8 *)BOUNCE, k << 9);
        lba += k; n -= k; p += k << 9;
    }
    return 0;
}
int bios_rw(int b, u32 lba, u32 n, void *buf, int wr) { int e; d_eigen++; e = rw_(b, lba, n, buf, wr); d_eigen--; return e; }
