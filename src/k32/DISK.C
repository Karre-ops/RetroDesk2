/* DISK.C - Sektoren ueber INT 13h des BIOS im V86-Modus (docs/KERN32.md). Eigene Controller-Treiber setzen spaeter hier an. */
#include "K.H"
static struct { u8 da, lba; u32 spt, heads, zyl; } geo[2 + MAXBP];   /* 0, 1 Disketten, dann 80h bis 87h */
#define G(b) (&geo[(b) & 0x80 ? 2 + ((b) & MAXBP - 1) : (b) & 1])
void k_int13(FRAME *r)
{
    int e = dm.erw; u16 a = dm.eax_, c = dm.ecx_, d = dm.edx_;
    dm.d_eigen++; dm.erw = 1; dm.eax_ = AX(r); dm.ecx_ = CX(r); dm.edx_ = DX(r); ++*(u8 *)INDOS; v86_int(0x13, r); --*(u8 *)INDOS; dm.erw = e; dm.eax_ = a; dm.ecx_ = c; dm.edx_ = d; dm.d_eigen--;   /* InDOS auch bei INT 20h, 27h, 13h und beim Aufraeumen: residente Programme sollen DOS jetzt nicht rufen */
}
/* Der Zaehler d_eigen allein genuegt nicht: waehrend das BIOS wartet, laufen residente Programme. Unseren Aufruf erkennt man an der
 * Ruecksprungadresse oder, wenn ihn jemand weiterreicht, an den Registern */
int d_erwartet(FRAME *f)
{
    u8 *s = LIN(f->ss, f->esp); if (!dm.d_eigen || !dm.erw) return 0;
    if (!(W(s) == S_RET * 4 && W(s + 2) == STUBS >> 4) && !(AX(f) == dm.eax_ && CX(f) == dm.ecx_ && DX(f) == dm.edx_)) return 0;
    dm.erw = 0; return 1;
}

static int geo_(int b, u32 *spt, u32 *heads)
{
    FRAME r; if (b >= 0x80 + MAXBP) return 1;
    if (b & 0x80 && !G(b)->da) {
        fclr(&r); r.eax = 0x0800; r.edx = b; k_int13(&r);
        if (r.fl & F_CF || AH(&r)) return 1;
        G(b)->spt = CL(&r) & 63; G(b)->heads = DH(&r) + 1UL; G(b)->zyl = CH(&r) | (CL(&r) & 0xC0UL) << 2;
        if (!G(b)->spt) return 1;
        G(b)->da = 1;
        fclr(&r); r.eax = 0x4100; r.ebx = 0x55AA; r.edx = b; k_int13(&r);
        G(b)->lba = !(r.fl & F_CF) && BX(&r) == 0xAA55 && (CX(&r) & 1);
    } else if (!(b & 0x80)) { G(b)->spt = *spt; G(b)->heads = *heads; G(b)->da = 1; return 0; }
    *spt = G(b)->spt; *heads = G(b)->heads;
    return 0;
}
/* CHS, so weit es reicht, wie DOS: Ein Award-BIOS (4.51PG, Modus LRG) liefert ueber 42h ab Sektor 1008 fremde Sektoren und meldet keinen
 * Fehler, ueber CHS die richtigen. Der letzte Zylinder fehlt manchmal in der Angabe von 08h */
static int mitlba(int b, u32 lba) { u32 c = lba / G(b)->spt / G(b)->heads; return G(b)->lba && (c > 1023 || c > G(b)->zyl + 1); }
/* Liegt der Puffer so, dass BIOS und DMA ihn selbst erreichen? Unteres MB (dort ist linear gleich physisch), keine 64-KB-Grenze darin */
static int direkt(const u8 *p, u32 n) { u32 a = (u32)p; return a >= 0x10000UL && a + n <= 0xA0000UL && (a & 0xFFFF) + n <= 0x10000UL; }
/* n Sektoren von oder nach z: BOUNCE (hoechstens 16) oder ein Puffer, den direkt() erlaubt; bei CHS nur bis zum Ende der Spur. 0 = ok */
static int stueck(int b, u32 lba, u32 n, u32 z, int wr)
{
    FRAME r; int v; u32 c, h, s;
    for (v = 0; v < 4; v++) {
        fclr(&r); r.edx = b;
        if (mitlba(b, lba)) {
            u8 *p = (u8 *)(BOUNCE - 16);          /* Adresspaket, direkt unter dem Puffer */
            W(p) = 16; W(p + 2) = (u16)n; W(p + 4) = (u16)(z & 15); W(p + 6) = (u16)(z >> 4); D(p + 8) = lba; D(p + 12) = 0;
            r.eax = wr ? 0x4300 : 0x4200; r.esi = 0; r.ds = (BOUNCE - 16) >> 4;
        } else {
            s = lba % G(b)->spt + 1; h = lba / G(b)->spt; c = h / G(b)->heads; h %= G(b)->heads;
            if (c > 1023) return 4;
            r.eax = (wr ? 0x0300 : 0x0200) | n; r.ecx = (c & 255) << 8 | c >> 8 << 6 | s; r.edx |= h << 8; r.es = (u16)(z >> 4); r.ebx = z & 15;
        }
        k_int13(&r);
        if (!(r.fl & F_CF)) return 0;
        if (AH(&r) == 0x11 && !wr) return n > 1 ? 0x11 : 0;   /* Lesefehler, den die Platte berichtigt hat: die Daten gelten. Viele BIOS hoeren nach diesem Sektor aber auf */
        if (AH(&r) == 6 && !(b & 0x80) && !dm.d_wechsel) return 6;
        if (AH(&r) == 3 || AH(&r) == 0x80 && v) return AH(&r);   /* schreibgeschuetzt, keine Diskette */
        c = AH(&r); fclr(&r); r.edx = b; k_int13(&r);
        AH(&r) = (u8)c;
    }
    return AH(&r) ? AH(&r) : 1;
}
int bios_geo(int b, u32 *spt, u32 *heads) { int e; if (WL(b)) { *spt = 63; *heads = 255; return 0; } if (kdrv_fremd(b, spt, heads)) return 0; dm.d_eigen++; e = geo_(b, spt, heads); dm.d_eigen--; return e; }
static int rw_(int b, u32 lba, u32 n, void *buf, int wr)
{
    u8 *p = buf; u32 k, m, z, einz = 0; int e;    /* einz: so viele Sektoren einzeln lesen */
    if (WL(b)) return kdrv_wrw(b, lba, n, buf, wr);
    if (kdrv_platte(b)) return kdrv_rw(b, lba, n, buf, wr);
    if (b >= 0x80 + MAXBP || !G(b)->da) return 1;
    while (n) {
        k = n > 64 ? 64 : n;
        if (!mitlba(b, lba)) { m = G(b)->spt - lba % G(b)->spt; if (k > m) k = m; }
        z = (u32)p; if (!direkt(p, k << 9)) { z = BOUNCE; if (k > 16) k = 16; }   /* ohne Umweg: eine ganze Spur je Umdrehung */
        if (einz) { k = 1; einz--; }
        if (wr && z == BOUNCE) kcpy((u8 *)BOUNCE, p, k << 9);
        if ((e = stueck(b, lba, k, z, wr)) == 6 && !(b & 0x80) && !dm.d_wechsel) {   /* Diskette gewechselt: nur weiter, wenn es dieselbe ist */
            if ((e = fat_wechsel(b)) != 0) return e < 0 ? -e : 6;
            if (wr && z == BOUNCE) kcpy((u8 *)BOUNCE, p, k << 9); dm.d_wechsel++; e = stueck(b, lba, k, z, wr); dm.d_wechsel--;
        }
        if (e == 0x11 && !wr) { einz = k; continue; }
        if (e) return e;
        if (!wr && z == BOUNCE) kcpy(p, (u8 *)BOUNCE, k << 9);
        lba += k; n -= k; p += k << 9;
    }
    return 0;
}
int bios_rw(int b, u32 lba, u32 n, void *buf, int wr) { int e; if (wr && k_zu && !(k_zu == 2 && kdrv_platte(b))) return 3; dm.d_eigen++; e = rw_(b, lba, n, buf, wr); dm.d_eigen--; return e; }
