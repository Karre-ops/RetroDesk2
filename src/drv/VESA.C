/* VESA.C - Grafiktreiber 256 Farben ueber VBE (VESA BIOS Extension), 640x480 (Modus 101h).
 * Bildspeicher in 64-KB-Fenstern bei A000h, Bankumschaltung ueber INT 10h 4F05h.
 * Treiber kennen kein Clipping. Farbe = Index 0..255:
 *   0..15    Standardfarben wie VGA16 (0 schwarz, 7 hellgrau, 8 dunkelgrau, 15 weiss)
 *   16..231  Farbwuerfel 6x6x6 (Stufen 0, 51, 102, 153, 204, 255), Index 16 + 36 r + 6 g + b
 *   232..255 24 Graustufen
 * Mit Muster (span/box): Bit 1 = Farbe (Bits 0-7), Bit 0 = Hintergrund (Bits 8-15).
 * Bitmaps im Geraeteformat: 8 Bit je Punkt (put/get mit srcbpp 8), 1-Bit-Quellen mit fg/bg.
 * Umkehren (ROP_NOT, Text/Zeiger XOR) = Index XOR 0Fh wie bei 16 Farben (weiss <-> schwarz).
 * Profil Komfort (386+): mit -3 uebersetzt. */
#include <i86.h>
#include <conio.h>
#include <string.h>
#include "RD2DRV.H"
#include "RD2ORD.H"
#include "HWB.H"

#if defined(RDFB)                                 /* RDFB.MOD: Software-Weg fuer Kartentreiber (Fassung 2, 21.12.2026); Groesse aus KMODE */
#  define W fbw
#  define H fbh
#  define WMAX 1024
#elif defined(MCGA)                                 /* 320x200 256 Farben (Modus 13h, MCGA/VGA, ohne VBE und ohne Baenke) */
#  define W 320
#  define H 200
#  define ASPY 120
#elif defined(V800)
#  define W 800
#  define H 600
#  define MODUS 0x103
#elif defined(V1024)
#  define W 1024
#  define H 768
#  define MODUS 0x105
#else
#  define W 640
#  define H 480
#  define MODUS 0x101
#endif
#ifndef ASPY
#  define ASPY 100
#endif
#ifndef WMAX
#  define WMAX W
#endif
#if defined(RDFB)
#  define NAME "Kartentreiber"
#elif defined(MCGA)
#  define NAME "MCGA 320x200 256"
#elif defined(V800)
#  define NAME "VESA 800x600 256"
#elif defined(V1024)
#  define NAME "VESA 1024x768 256"
#else
#  define NAME "VESA 640x480 256"
#endif
#pragma intrinsic(inp, outp, _fmemcpy)

static BYTE altmodus, bank = 0xFF, schritt = 1;    /* schritt: Fensterschritte je 64 KB */
static WORD bpl = WMAX, seg = 0xA000;
#if defined(RDFB)
static WORD fbw = 640, fbh = 480;
static KARTE FAR *kt;                              /* Tabelle des Kartentreibers */
static HMOD kmod;
static KMODE km;
static BYTE pb = 1;                                /* Bytes je Punkt: 1, 2 (16 Bit), 4 (32 Bit) */
static void t_farben(void);
static WORD kf;                                    /* Chipteile (KF_*), 0 = alles in Software */
static BYTE offen;                                 /* der Chip arbeitet vielleicht noch */
static KARTEINFO ki;
static void fertig(void) { offen = 0; if (kt->warte()) kf &= KF_ZEIGER; }   /* Zeitgrenze: Rest der Sitzung in Software (der Zeiger braucht die 2D-Einheit nicht) */
static void vrneuan(void);
extern FARPROC FAR *_rd2api;
WORD RDEXPORT d_ablage(HBMP b, short x, short y, ABLAGE FAR *a);
static void selbsttest(void);
#elif !defined(MCGA)
static BYTE vb[512];                               /* VBE-Infoblock / Modusinfo */
#endif

WORD int10(WORD ax);
#pragma aux int10 = "push bp" "int 10h" "pop bp" parm [ax] value [ax] modify [bx cx dx si di es]
#if !defined(RDFB)
WORD vbe(WORD ax, WORD cx, void *p);              /* ES:DI = ds:p */
#pragma aux vbe = "push ds" "pop es" "push bp" "int 10h" "pop bp" parm [ax] [cx] [di] value [ax] modify [bx dx si es]
WORD vmode(WORD bx);
#pragma aux vmode = "mov ax,4F02h" "push bp" "int 10h" "pop bp" parm [bx] value [ax] modify [cx dx si di es]
static void (__far *vfkt)(void);                  /* Bankwechsel direkt im BIOS (Modusinfo 0Ch): ein INT 10h kostet unter dem RD2-Kern das Mehrfache */
void vruf(WORD dx);
#pragma aux vruf = "xor bx,bx" "push bp" "call dword ptr vfkt" "pop bp" parm [dx] modify [ax bx cx dx si di es]
void vint(WORD dx);
#pragma aux vint = "mov ax,4F05h" "xor bx,bx" "push bp" "int 10h" "pop bp" parm [dx] modify [ax bx cx si di es]
static void vbank_(WORD dx) { if (vfkt) vruf(dx); else vint(dx); }
#endif

#if defined(RDFB)
#  define vbank(n) kt->bank(n)
#else
#  define vbank(n) vbank_(n)
#endif
/* Adresse x,y: Bank schalten, Zeiger im Fenster */
DWORD mul32(WORD a, WORD b);                       /* ein MUL 16x16 -> 32 statt Bibliotheksaufruf __U4M */
#pragma aux mul32 = "mul dx" parm [ax] [dx] value [dx ax] modify exact [ax dx]
static BYTE __far *va(WORD x, WORD y)
{
    DWORD a = mul32(y, bpl) + x; BYTE b = (BYTE)(a >> 16);
#if defined(RDFB)
    if (offen) fertig();                           /* erst der Chip, dann die CPU */
#endif
    if (b != bank) { bank = b; vbank((WORD)b * schritt); }
    return (BYTE __far *)MK_FP(seg, (WORD)a);
}
/* Rest bis Bankende ab dem Zeiger (1..65536 als DWORD) */
#define REST(p) (0x10000UL - FP_OFF(p))

static void setz(BYTE __far *p, BYTE c, WORD rop)
{
    switch (rop) {
    case ROP_OR:  *p |= c; break;
    case ROP_AND: *p &= c; break;
    case ROP_XOR: *p ^= c; break;
    case ROP_NOT: *p ^= 0x0F; break;
    default:      *p = c;
    }
}

#if defined(RDFB)
/* Kartentreiber laden ([System] Karte=), Modus waehlen ([System] Modus=BxHxT, Vorgabe 640x480x8; in T3 nur 8 Bit) */
static WORD zahl(const char **p) { WORD v = 0; while (**p >= '0' && **p <= '9') v = v * 10 + (WORD)(*(*p)++ - '0'); if (**p) (*p)++; return v; }
static void RDEXPORT d_done(void) { if (kt) { kt->h.done(); kt = 0; } if (kmod) { ModFree(kmod); kmod = 0; } }
static WORD RDEXPORT d_init(WORD param)
{
    static char n[14], m[16]; static KMODE km2[16]; static const char *q; FARPROC f; WORD i, k, w, h, b;
    (void)param;
    ProfileGetStr("RD2.INI", "System", "Karte", "", n, sizeof n);
    ProfileGetStr("RD2.INI", "System", "Modus", "640x480x8", m, sizeof m);
    q = m; w = zahl(&q); h = zahl(&q); b = zahl(&q);
    if (!n[0] || !(kmod = ModLoad(n))) return RD_ERR_NOTFOUND;
    f = ModProc(kmod, 1);
    kt = f ? (KARTE FAR *)((void FAR * (RDAPI *)(void))f)() : 0;
    if (!kt || kt->h.typ != DRV_KARTE || kt->h.version < 0x0200 || kt->h.groesse < sizeof(KARTE) || !kt->bank || kt->h.init(0)) { kt = 0; d_done(); return RD_ERR_NOTSUP; }
    k = kt->modes((KMODE FAR *)km2, 16);
    for (i = 0; i < k && i < 16; i++)
        if (km2[i].w <= WMAX && (km2[i].bpp == 8 || km2[i].bpp == 15 || km2[i].bpp == 16 || km2[i].bpp == 32)) {
            if (!km.w && km2[i].bpp == 8) km = km2[i];               /* sonst der erste 8-Bit-Modus */
            if (km2[i].w == w && km2[i].h == h && km2[i].bpp == b) { km = km2[i]; break; }
        }
    if (!km.w || !kt->schritt || kt->schritt > 64) { d_done(); return RD_ERR_NOTSUP; }
    fbw = km.w; fbh = km.h; bpl = km.zeile; pb = (BYTE)((km.bpp + 7) / 8); seg = kt->fenster; schritt = (BYTE)(64 / kt->schritt);
    altmodus = (BYTE)(int10(0x0F00) & 0x7F);
    if (altmodus > 3 && altmodus != 7) altmodus = 3;
    _rd2api[RDO_VollAblage] = (FARPROC)d_ablage;   /* RD3D im Fenster (22.12.2026) */
    return 0;
}
#else
static WORD RDEXPORT d_init(WORD param)
{
    (void)param;
    altmodus = (BYTE)(int10(0x0F00) & 0x7F);
    if (altmodus > 3 && altmodus != 7) altmodus = 3;
#if defined(MCGA)
    if ((BYTE)int10(0x1A00) != 0x1A) return RD_ERR_NOTSUP;   /* VGA oder MCGA */
    return 0;
#else
    if (vbe(0x4F00, 0, vb) != 0x004F || memcmp(vb, "VESA", 4)) return RD_ERR_NOTSUP;
    if (vbe(0x4F01, MODUS, vb) != 0x004F || !(vb[0] & 1)) return RD_ERR_NOTSUP;   /* Modus unterstuetzt */
    {   WORD g = *(WORD *)(vb + 4);               /* Fensterschritt in KB */
        if (!g || g > 64 || *(WORD *)(vb + 6) < 64) return RD_ERR_NOTSUP;   /* Fenster kleiner als 64 KB: va() rechnet mit ganzen Banken */
        schritt = (BYTE)(64 / g); *(DWORD *)&vfkt = *(DWORD *)(vb + 12);
        if (*(WORD *)(vb + 8)) seg = *(WORD *)(vb + 8);   /* Segment Fenster A */
        if (*(WORD *)(vb + 16)) bpl = *(WORD *)(vb + 16); /* Bytes je Zeile */
    }
    return 0;
#endif
}
static void RDEXPORT d_done(void) { }
#endif
static WORD RDEXPORT d_modes(GFXMODE FAR *m, WORD max)
{
    if (max) { m->w = W; m->h = H; m->bpp = 8; m->farben = 256; m->aspx = 100; m->aspy = ASPY; m->zeilenbytes = W; m->flags = GD_PALETTE | GD_KOPIE1; }
#if defined(RDFB)
    if (max && pb > 1) { m->bpp = pb * 8; m->farben = 32767; m->zeilenbytes = W * pb; m->flags = GD_KOPIE1; }   /* GetCaps liefert short */
#endif
    return 1;
}
static void RDEXPORT d_palette(WORD first, WORD n, const COLOR FAR *c);
static COLOR RDEXPORT d_rgb(WORD i);
static WORD RDEXPORT d_setmode(WORD nr)
{
    WORD i;
    (void)nr;
#if defined(RDFB)
    if (kt->setmode(km.nr)) return RD_ERR_NOTSUP;
    bank = 0xFF; offen = 0; kt->info((KARTEINFO FAR *)&ki);
    i = (WORD)ProfileGetInt("RD2.INI", "System", "Beschleunigung", 1);   /* 0 aus, 1 nur gepruefte Chips, 2 auch ungepruefte */
    kf = !i || !kt->warte || ((ki.flags & KI_UNGEPRUEFT) && i < 2) ? 0 : kt->kf;
    if (kf & ~KF_ZEIGER) selbsttest();
    DbgHex("RDFB: Chipteile", kf);
    vrneuan();
    if (pb > 1) { t_farben(); return 0; }
#elif defined(MCGA)
    int10(0x13); bank = 0;                        /* 64000 Bytes: ein Fenster, nie umschalten */
#else
    if (vmode(MODUS) != 0x004F) return RD_ERR_NOTSUP;
    bank = 0xFF;
#endif
    outp(0x3C8, 0);
    for (i = 0; i < 256; i++) { COLOR v = d_rgb(i); outp(0x3C9, (BYTE)v >> 2); outp(0x3C9, (BYTE)(v >> 8) >> 2); outp(0x3C9, (BYTE)(v >> 16) >> 2); }
    return 0;
}
#if defined(RDFB)
static void RDEXPORT d_textmode(void) { kt->textmode(); int10(altmodus); bank = 0xFF; }
#elif defined(MCGA)
static void RDEXPORT d_textmode(void) { int10(altmodus); }
#else
static void RDEXPORT d_textmode(void) { int10(altmodus); bank = 0xFF; }
#endif

/* ---- Fuellen ---------------------------------------------------------------- */
#define NURFG 0x80
#if defined(RDFB)
#  define KZ (WMAX * 4 + 8)
#  define TIEF(x) if (pb > 1) { x; return; }
#else
#  define KZ (WMAX + 8)
#  define TIEF(x)
#endif
static BYTE kz[KZ];                                /* Zeilenpuffer (Muster, 1-Bit-Quellen, Rollen) */
/* n Bytes aus q an Schirm x,y: Stuecke bis zum Bankende */
static void schreib(WORD x, WORD y, const BYTE *q, WORD n)
{
    BYTE __far *p = va(x, y);
    while (n) { DWORD r = REST(p); WORD k = n > r ? (WORD)r : n; _fmemcpy(p, q, k); q += k; x += k; n -= k; if (n) p = va(x, y); }
}
#if defined(RDFB)
typedef DWORD PKTF;
#include "RDFBT.C"
#endif
/* Verknuepfen n Bytes ab x,y mit v (XOR/OR/AND), wortweise in Assembler */
void vxor(BYTE __far *p, WORD n, WORD v);
#pragma aux vxor = "shr cx,1" "jnc w" "xor es:[di],al" "inc di" "w: jcxz e" "l: xor es:[di],ax" "add di,2" "loop l" "e:" parm [es di] [cx] [ax] modify [cx di]
void vor(BYTE __far *p, WORD n, WORD v);
#pragma aux vor = "shr cx,1" "jnc w" "or es:[di],al" "inc di" "w: jcxz e" "l: or es:[di],ax" "add di,2" "loop l" "e:" parm [es di] [cx] [ax] modify [cx di]
void vand(BYTE __far *p, WORD n, WORD v);
#pragma aux vand = "shr cx,1" "jnc w" "and es:[di],al" "inc di" "w: jcxz e" "l: and es:[di],ax" "add di,2" "loop l" "e:" parm [es di] [cx] [ax] modify [cx di]
static void verkn(WORD x, WORD y, WORD n, BYTE c, WORD rop)
{
    BYTE __far *p = va(x, y); WORD v = (WORD)(c | (WORD)c << 8);
    while (n) {
        DWORD r = REST(p); WORD k = n > r ? (WORD)r : n;
        if (rop == ROP_XOR) vxor(p, k, v); else if (rop == ROP_OR) vor(p, k, v); else vand(p, k, v);
        x += k; n -= k; if (n) p = va(x, y);
    }
}
static void zeile(WORD y, WORD x0, WORD x1, BYTE fg, BYTE bg, BYTE mu, WORD rop)   /* mu: Musterzeile, 0xFF = voll */
{
    BYTE __far *p; WORD x = x0, n = x1 - x0 + 1, k; int beide = rop == ROP_COPY || rop == ROP_MASK;
    TIEF(t_zeile(y, x0, x1, fg, bg, mu, rop))
    if (rop == NURFG) beide = 0;                  /* Text deckungslos: nur gesetzte Punkte */
    if (rop == ROP_NOT) { verkn(x0, y, n, 0x0F, ROP_XOR); return; }   /* umkehren: Index XOR 0Fh */
    if (rop == ROP_MASK || rop == NURFG) rop = ROP_COPY;
    if (mu == 0xFF && rop == ROP_COPY) {           /* voll: Stuecke bis zum Bankende */
        p = va(x0, y);
        while (x <= x1) {
            DWORD r = REST(p); WORD m = x1 - x + 1;
            if (m > r) m = (WORD)r;
            _fmemset(p, fg, m); x += m;
            if (x <= x1) p = va(x, y);
        }
        return;
    }
    if (mu == 0xFF) { verkn(x0, y, n, fg, rop); return; }
    if (beide && rop == ROP_COPY) {                /* Muster deckend: 8 Punkte bauen, verdoppeln, am Stueck schreiben */
        for (k = 0; k < 8; k++) kz[k] = (mu & (0x80 >> ((x0 + k) & 7))) ? fg : bg;
        for (k = 8; k < n; k <<= 1) memcpy(kz + k, kz, n - k < k ? n - k : k);
        schreib(x0, y, kz, n); return;
    }
    p = va(x0, y);
    for (; x <= x1; x++) {
        if (mu & (0x80 >> (x & 7))) setz(p, fg, rop); else if (beide) setz(p, bg, ROP_COPY);
        if (!FP_OFF(++p) && x < x1) p = va(x + 1, y);
    }
}
static void RDEXPORT d_box(short x0, short y0, short x1, short y1, WORD farbe, const BYTE FAR *mu, WORD rop)
{
    short y;
#if defined(RDFB)
    if (kf && c_box(x0, y0, x1, y1, farbe, mu, rop)) return;
#endif
    for (y = y0; y <= y1; y++) zeile(y, x0, x1, (BYTE)farbe, (BYTE)(farbe >> 8), mu ? mu[y & 7] : (BYTE)0xFF, rop);
}
static void RDEXPORT d_span(short y, short x0, short x1, WORD farbe, const BYTE FAR *mu, WORD rop) { d_box(x0, y, x1, y, farbe, mu, rop); }
static void RDEXPORT d_pixel(short x, short y, WORD farbe, WORD rop) { TIEF(t_zeile(y, x, x, (BYTE)farbe, 0, 0xFF, rop == ROP_MASK ? ROP_COPY : rop)) setz(va(x, y), (BYTE)farbe, rop == ROP_MASK ? ROP_COPY : rop); }
static WORD RDEXPORT d_getpixel(short x, short y)
{
#if defined(RDFB)
    if (pb > 1) return t_getpixel(x, y);
#endif
    return *va(x, y);
}

/* ---- Bitmaps ------------------------------------------------------------------ */
static void RDEXPORT d_put(short x, short y, short w, short h, const BYTE FAR *src, WORD srcbytes,
                           WORD srcbpp, WORD rop, WORD fg, WORD bg)
{
    WORD r, i;
#if defined(RDFB)
    if (kf && c_put(x, y, w, h, src, srcbytes, srcbpp, rop, fg, bg)) return;
#endif
    TIEF(t_put(x, y, w, h, src, srcbytes, srcbpp, rop, fg, bg))
    if (w <= 0 || h <= 0) return;
    if (rop == ROP_NOT) { d_box(x, y, x + w - 1, y + h - 1, 0x0F, 0, ROP_XOR); return; }
    for (r = 0; r < (WORD)h; r++, src += srcbytes) {
        BYTE __far *p = va(x, y + r);
        if ((srcbpp & 0xFF) == 8 && (rop == ROP_COPY || rop == ROP_MASK)) { if (REST(p) >= (WORD)w) _fmemcpy(p, src, w); else { _fmemcpy(kz, src, w); schreib(x, y + r, kz, w); } continue; }
        if ((srcbpp & 0xFF) == 1 && rop == ROP_COPY) {   /* 1 Bit deckend: Zeile im Puffer bauen, am Stueck */
            for (i = 0; i < (WORD)w; i++) kz[i] = (src[i >> 3] & (0x80 >> (i & 7))) ? (BYTE)fg : (BYTE)bg;
            schreib(x, y + r, kz, w); continue;
        }
        if ((srcbpp & 0xFF) == 1 && rop == ROP_MASK) {   /* 1 Bit Maske (Text): leere Quellbytes ueberspringen */
            for (i = 0; i < (WORD)w; i += 8) {
                BYTE b = src[i >> 3], k;
                if (!b) continue;
                for (k = 0; k < 8 && i + k < (WORD)w; k++) if (b & (0x80 >> k)) *va(x + i + k, y + r) = (BYTE)fg;
            }
            continue;
        }
        for (i = 0; i < (WORD)w; i++) {
            if ((srcbpp & 0xFF) == 8) setz(p, src[i], rop == ROP_MASK ? ROP_COPY : rop);
            else if (src[i >> 3] & (0x80 >> (i & 7))) setz(p, (BYTE)fg, rop == ROP_MASK ? ROP_COPY : rop);
            else if (rop != ROP_MASK) setz(p, (BYTE)bg, rop);
            if (!FP_OFF(++p)) p = va(x + i + 1, y + r);
        }
    }
}
static void RDEXPORT d_get(short x, short y, short w, short h, BYTE FAR *dst, WORD dstbytes)
{
    WORD r, i;
    TIEF(t_get(x, y, w, h, dst, dstbytes))
    for (r = 0; r < (WORD)h; r++, dst += dstbytes) {
        BYTE __far *p = va(x, y + r);
        if (REST(p) >= (WORD)w) { _fmemcpy(dst, p, w); continue; }
        for (i = 0; i < (WORD)w; i++) { dst[i] = *p; if (!FP_OFF(++p)) p = va(x + i + 1, y + r); }
    }
}
/* Schirm -> Schirm (Rollen) zeilenweise ueber einen Puffer */
static void RDEXPORT d_copy(short sx, short sy, short w, short h, short dx, short dy)
{
    short r, st = 1, y0 = 0;
#if defined(RDFB)
    if (kf & KF_KOPIE) { kt->kopie(sx, sy, w, h, dx, dy); offen = 1; return; }
#endif
    TIEF(t_copy(sx, sy, w, h, dx, dy))
    if (dy > sy) { st = -1; y0 = h - 1; }
    for (r = y0; r >= 0 && r < h; r += st) { d_get(sx, sy + r, w, 1, kz, sizeof kz); d_put(dx, dy + r, w, 1, kz, sizeof kz, 8, ROP_COPY, 0, 0); }
}

/* ---- Text: Zeichen 8 Punkte breit, Zeile i = Byte seg:offs[i]+r ------------------------ */
static void RDEXPORT d_glyphs(short x, short y, const WORD FAR *offs, WORD gseg, WORD h, WORD n, WORD fg, WORD bg, WORD rop)
{
    WORD i, r;
#if defined(RDFB)
    if (kf && c_glyphs(x, y, offs, gseg, h, n, fg, bg, rop)) return;
#endif
    for (i = 0; i < n; i++) {
        const BYTE FAR *g = (const BYTE FAR *)MK_FP(gseg, offs[i]);
        for (r = 0; r < h; r++) {
            BYTE b = g[r], sh = (BYTE)(x & 7);
            b = (BYTE)(b >> sh | b << (8 - sh));      /* zeile zaehlt Musterbits ab x & 7 */
            if (rop == ROP_COPY) zeile(y + r, x + 8 * i, x + 8 * i + 7, (BYTE)fg, (BYTE)bg, b, ROP_COPY);
            else if (b) zeile(y + r, x + 8 * i, x + 8 * i + 7, (BYTE)(rop == ROP_XOR ? 0x0F : fg), 0, b, rop == ROP_XOR ? ROP_XOR : NURFG);
        }
    }
}

/* ---- Farbtabelle (DAC) ------------------------------------------------------------------ */
static void RDEXPORT d_palette(WORD first, WORD n, const COLOR FAR *c)
{
    WORD i;
#if defined(RDFB)
    if (first == 0xFFFF) { leb = (const PKTF FAR *)c; nleb = n; return; }   /* RDGDI: Lage der lebenden Farbnummern */
    if (pb > 1) return;                            /* 16/32 Bit: keine Farbtabelle */
#endif
    outp(0x3C8, (BYTE)first);
    for (i = 0; i < n && first + i < 256; i++) { COLOR v = c[i]; outp(0x3C9, (BYTE)v >> 2); outp(0x3C9, (BYTE)(v >> 8) >> 2); outp(0x3C9, (BYTE)(v >> 16) >> 2); }
}

/* ---- Mauszeiger 16x16 (UND/XOR wie GFX1); Hintergrund 16x16 Bytes ------------------------ */
static BYTE csv[16][16], c_on, c_h, c_w;
static WORD c_x, c_y;
static void crest(void)
{
    WORD r, k;
    if (!c_on) return;
    for (r = 0; r < c_h; r++) {                   /* Zeiger je Zeile einmal, dann weiterzaehlen (Bankgrenze beachten) */
        BYTE __far *p = va(c_x, c_y + r);
        if (FP_OFF(p) <= (WORD)(0 - c_w)) { _fmemcpy(p, csv[r], c_w); continue; }   /* Zeile in einer Bank: am Stueck (18.12.2026) */
        for (k = 0; k < c_w; k++) { *p = csv[r][k]; if (!FP_OFF(++p) && k + 1 < c_w) p = va(c_x + k + 1, c_y + r); }
    }
    c_on = 0;
}
static void RDEXPORT d_cursorhide(BOOL aus)
{
#if defined(RDFB)
    if (kf & KF_ZEIGER) { if (aus == 1) kt->zan(0); return; }   /* 2 = nur wegen Zeichnen: der Zeiger im Chip bleibt stehen */
#endif
    TIEF(if (aus) t_crest())
    if (aus) crest();
}
static void RDEXPORT d_cursor(short x, short y, const BYTE FAR *mb)
{
    WORD r, k;
#if defined(RDFB)
    if (kf & KF_ZEIGER) { c_cursor(x, y, mb); return; }
#endif
    TIEF(t_cursor(x, y, mb))
    crest();
    c_x = (WORD)x; c_y = (WORD)y;
    c_h = (BYTE)(H - y < 16 ? H - y : 16); c_w = (BYTE)(W - x < 16 ? W - x : 16);
    for (r = 0; r < c_h; r++) {
        BYTE __far *p = va(x, y + r);
        if (FP_OFF(p) <= (WORD)(0 - c_w)) _fmemcpy(csv[r], p, c_w);   /* Zeile in einer Bank: am Stueck sichern */
        else for (k = 0; k < c_w; k++) { csv[r][k] = *p; if (!FP_OFF(++p) && k + 1 < c_w) p = va(x + k + 1, y + r); }
        p = va(x, y + r);
        for (k = 0; k < c_w; k++) {
            BYTE m = (BYTE)(0x80 >> (k & 7));
            if (!(mb[2 * r + (k >> 3)] & m)) *p = 0;              /* UND 0 -> schwarz */
            if (mb[32 + 2 * r + (k >> 3)] & m) *p ^= 0x0F;        /* XOR 1 -> umkehren */
            if (!FP_OFF(++p) && k + 1 < c_w) p = va(x + k + 1, y + r);
        }
    }
    c_on = 1;
}

/* ---- Farben: RGB <-> Index ----------------------------------------------------------------- */
static COLOR std16(WORD i)
{
    BYTE v = (BYTE)((i & 8) ? 85 : 0), r = (BYTE)((i & 4) ? 170 + v : v), g = (BYTE)((i & 2) ? 170 + v : v), b = (BYTE)((i & 1) ? 170 + v : v);
    if ((i & 15) == 6) g = 85;
    return RGB(r, g, b);
}
static BYTE nah(BYTE a, BYTE b) { return (BYTE)((a > b ? a - b : b - a) <= 48); }
static WORD RDEXPORT d_farbe(COLOR c)
{
#if defined(RDFB)
    if (pb > 1) return t_farbe(c);
#endif
    {
    BYTE r = (BYTE)c, g = (BYTE)(c >> 8), b = (BYTE)(c >> 16), m; WORD i; COLOR s;
    if (r == g && g == b) { int k = ((int)r - 3) / 10; if (!r) return 0; if (r == 255) return 15; if (k < 0) k = 0; if (k > 23) k = 23; return (WORD)(232 + k); }
    m = r > g ? r : g; if (b > m) m = b;          /* wie VGA16, wenn die Standardfarbe nahe genug ist */
    i = (r > 128 && g > 32 && g < 128 && b < 64) ? 6 : (WORD)((b > 64) | ((g > 64) << 1) | ((r > 64) << 2) | (m > 191 ? 8 : 0));
    s = std16(i);
    if (nah(r, (BYTE)s) && nah(g, (BYTE)(s >> 8)) && nah(b, (BYTE)(s >> 16))) return i;
    return (WORD)(16 + 36 * ((r + 25) / 51) + 6 * ((g + 25) / 51) + (b + 25) / 51);
    }
}
static COLOR vrgb(WORD i);
static COLOR RDEXPORT d_rgb(WORD i)
{
#if defined(RDFB)
    if (pb > 1) return t_rgb(i);
#endif
    return vrgb(i);
}
static COLOR vrgb(WORD i)
{
    i &= 0xFF;
    if (i < 16) return std16(i);
    if (i >= 232) { BYTE v = (BYTE)(8 + (i - 232) * 10); return RGB(v, v, v); }
    i -= 16;
    return RGB((i / 36) * 51, (i / 6 % 6) * 51, (i % 6) * 51);
}

#if defined(RDFB)
static GFXDRVV tab = { { { {
    { { 'R', 'D', 'R', 'V' }, DRV_GFX, 0x0100, sizeof(GFXDRVV), NAME, d_init, d_done },
    d_modes, d_setmode, d_textmode,
    d_span, d_pixel, d_getpixel, d_put, d_get,
    0, 0, d_copy, d_glyphs, d_palette, d_cursor, d_cursorhide, 0, d_box }, d_farbe, d_rgb },
    d_rohgr, d_rohget, d_rohput, d_symput }, d_vrneu, d_vrfrei
};
#else
static GFXDRVF tab = { {
    { { 'R', 'D', 'R', 'V' }, DRV_GFX, 0x0100, sizeof(GFXDRVF), NAME, d_init, d_done },
    d_modes, d_setmode, d_textmode,
    d_span, d_pixel, d_getpixel, d_put, d_get,
    0, 0, d_copy, d_glyphs, d_palette, d_cursor, d_cursorhide, 0, d_box }, d_farbe, d_rgb
};
#endif
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
#if defined(RDFB)
static struct { WORD n; FARPROC f[1]; } ex = { 1, { (FARPROC)DrvTab } };   /* kein eigenes Geraet: ohne HWBESCHR */
void FAR * RDAPI RdModInit(void) { return &ex; }
#else
#if defined(MCGA)
#  define HWW "MCGA"
#  define HWV HV_VGA
#  define HWF 0
#elif defined(V800)
#  define HWW "VESA800"
#  define HWV HV_VBE
#elif defined(V1024)
#  define HWW "VESA1024"
#  define HWV HV_VBE
#else
#  define HWW "VESA"
#  define HWV HV_VBE
#endif
#if !defined(HWF)
#  define HWF HF_386                              /* mit 386-Befehlen uebersetzt (build.sh) */
#endif
HWB_GRAFIK_PRUEFE
HWB(HB_GRAFIK, HE_SICHER, HWF, NAME, "System", "Grafik", HWW, d_pruefe, HWV, 0, 0)
#endif
