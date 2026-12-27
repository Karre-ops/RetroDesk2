/* GFX1.C - Grafiktreiber fuer 1 Bit pro Pixel: CGA 640x200, Hercules 720x348, VGA 640x480 mono.
 * Eine Quelle, drei Treiber: mit -DCGA, -DHGC oder -DVGAM bauen.
 * Treiber kennen kein Clipping: RDGDI ruft nur mit gueltigen Koordinaten.
 * Farbe 0 = schwarz, 1 = weiss. Muster (8 Bytes) geben die Bits direkt vor. */
#include <i86.h>
#include <conio.h>
#include <string.h>
#include "RD2DRV.H"
#include "HWB.H"

#if defined(EGAM)                                 /* EGA 640x350 mono (Modus 10h, alle Ebenen gleich): wie VGAM */
#  define VGAM
#endif
#if defined(CGA)
#  define W 640
#  define H 200
#  define BPR 80
#  define VSEG 0xB800
#  define ROW(y) ((((WORD)(y) >> 1) * 80) + (((WORD)(y) & 1) << 13))
#  define NAME "CGA 640x200"
#  define ASPY 240
#elif defined(HGC)
#  define W 720
#  define H 348
#  define BPR 90
#  define VSEG 0xB000
#  define ROW(y) ((((WORD)(y) >> 2) * 90) + (((WORD)(y) & 3) << 13))
#  define NAME "Hercules 720x348"
#  define ASPY 155
#elif defined(VGAM)
#  define W 640
#  define BPR 80
#  define VSEG 0xA000
#  define ROW(y) ((WORD)(y) * 80)
#  if defined(EGAM)
#    define H 350
#    define NAME "EGA 640x350 mono"
#    define ASPY 137
#  else
#    define H 480
#    define NAME "VGA 640x480 mono"
#    define ASPY 100
#  endif
#else
#  error CGA, HGC oder VGAM angeben
#endif

#define VP(x, y) ((BYTE __far *)MK_FP(VSEG, ROW(y) + ((WORD)(x) >> 3)))

static BYTE altmodus;

/* INT 10h direkt: int86() der Watcom-Bibliothek legt REGS auf den Stack und braucht SS = DS,
   Treiber laufen aber mit dem Stack des Aufrufers (-zu) */
WORD int10(WORD ax);
#pragma aux int10 = "push bp" "int 10h" "pop bp" parm [ax] value [ax] modify [bx cx dx si di es]
#if defined(EGAM)
WORD egamem(void);
#pragma aux egamem = "mov ah,12h" "mov bl,10h" "push bp" "int 10h" "pop bp" value [bx] modify [ax cx dx si di es]
#endif
#if defined(CGA)
WORD int10bx(WORD ax, WORD bx);
#pragma aux int10bx = "push bp" "int 10h" "pop bp" parm [ax] [bx] value [ax] modify [bx cx dx si di es]
#endif
WORD equip(void);
#pragma aux equip = "int 11h" value [ax]
static BYTE bios_mode(void) { return (BYTE)(int10(0x0F00) & 0x7F); }
static void bios_set(BYTE m) { int10(m); }

#ifdef HGC
static void hgc(int gr)
{
    static const BYTE crt[2][12] = {
        { 0x61, 0x50, 0x52, 0x0F, 0x19, 0x06, 0x19, 0x19, 0x02, 0x0D, 0x0B, 0x0C },   /* Text */
        { 0x35, 0x2D, 0x2E, 0x07, 0x5B, 0x02, 0x57, 0x57, 0x02, 0x03, 0x00, 0x00 } }; /* 720x348 */
    WORD i;
    outp(0x3BF, gr);                              /* Grafik erlauben, nur Seite 0 */
    outp(0x3B8, gr ? 0x02 : 0x20);                /* Bild aus beim Umprogrammieren */
    for (i = 0; i < 12; i++) outpw(0x3B4, i | ((WORD)crt[gr][i] << 8));   /* Index und Wert in einem Wortzugriff */
    outp(0x3B8, gr ? 0x0A : 0x28);
    *(BYTE __far *)MK_FP(0x40, 0x49) = (BYTE)(gr ? 6 : 7);   /* Maustreiber: 6 = Hercules-Grafik */
}
#endif

static WORD RDEXPORT d_init(WORD param)
{
    (void)param;
    altmodus = bios_mode();
#if defined(HGC)
    {   /* Hercules: Monochrom-Textmodus und Bit 7 von 3BAh (Strahlruecklauf) wechselt */
        WORD i; BYTE a;
        if (altmodus != 7) return RD_ERR_NOTSUP;
        a = (BYTE)(inp(0x3BA) & 0x80);
        for (i = 0; i < 0x8000U; i++) if ((inp(0x3BA) & 0x80) != a) return 0;
    }
    return RD_ERR_NOTSUP;
#else
#if defined(EGAM)
    {   WORD m = egamem() & 0xFF; if (m == 0x10 || m == 0) return RD_ERR_NOTSUP; }   /* EGA/VGA mit 128 KB (Modus 10h) */
#elif defined(VGAM)
    if ((BYTE)int10(0x1A00) != 0x1A) return RD_ERR_NOTSUP;
#else
    /* CGA: VGA/MCGA kann Modus 6 immer; sonst Farbkarte laut BIOS und ein 6845 auf 3D4h
       (Hercules/MDA allein haben keinen) */
    if ((BYTE)int10(0x1A00) != 0x1A) {
        BYTE alt;
        if ((equip() & 0x30) == 0x30) return RD_ERR_NOTSUP;
        outp(0x3D4, 0x0F); alt = (BYTE)inp(0x3D5);
        outp(0x3D5, 0x5A); if ((BYTE)inp(0x3D5) != 0x5A) { outp(0x3D5, alt); return RD_ERR_NOTSUP; }
        outp(0x3D5, alt);
    }
#endif
    if (altmodus > 3 && altmodus != 7) altmodus = 3;
    return 0;
#endif
}
static void RDEXPORT d_done(void) { }

static WORD RDEXPORT d_modes(GFXMODE FAR *m, WORD max)
{
    if (max) {
        m->w = W; m->h = H; m->bpp = 1; m->farben = 2;
        m->aspx = 100; m->aspy = ASPY; m->zeilenbytes = BPR; m->flags = 0;
    }
    return 1;
}

#if defined(VGAM) || defined(HGC)
static void vrinit(void);
#endif
static WORD RDEXPORT d_setmode(WORD nr)
{
    (void)nr;
#if defined(HGC)
    hgc(1); vrinit();
    _fmemset(MK_FP(VSEG, 0), 0, 0x8000U);
#elif defined(EGAM)
    bios_set(0x10); vrinit();                               /* Schreibmaske aller Ebenen bleibt an: 0 schwarz, 15 weiss; gelesen wird Ebene 0 */
#elif defined(VGAM)
    bios_set(0x11);
    vrinit();                                     /* neuer Modus: Ablage leer */
#else
    bios_set(0x06);
    if (nr & 0x1000) {                            /* Vordergrundfarbe (RD2.INI [Farben] CGA=, RDGDI): CGA-Register 3D9h, */
        static const BYTE ega[16] = { 0, 1, 2, 3, 4, 5, 0x14, 7, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F };
        BYTE c = (BYTE)((nr >> 8) & 15);          /* EGA/VGA im CGA-Modus: Palettenregister 1 ueber das BIOS */
        outp(0x3D9, c);
        if ((BYTE)int10(0x1A00) == 0x1A) int10bx(0x1000, (WORD)ega[c] << 8 | 1);
    }
#endif
    return 0;
}

static void RDEXPORT d_textmode(void)
{
#ifdef HGC
    hgc(0);
    bios_set(7);
#else
    bios_set(altmodus);
#endif
}

static void RDEXPORT d_pixel(short x, short y, WORD farbe, WORD rop)
{
    BYTE __far *p = VP(x, y); BYTE m = (BYTE)(0x80 >> (x & 7)), v = (BYTE)(farbe ? m : 0);
    if (rop == ROP_NOT) { v = m; rop = ROP_XOR; }
    if (rop == ROP_COPY) *p = (BYTE)((*p & ~m) | v);
    else if (rop == ROP_OR) *p |= v;
    else if (rop == ROP_AND) *p &= (BYTE)(v | ~m);
    else if (rop == ROP_XOR) *p ^= v;
}

static WORD RDEXPORT d_getpixel(short x, short y)
{
    return (*VP(x, y) >> (7 - (x & 7))) & 1;
}


/* Mittelteil einer Zeile in Assembler: ch = Bytes, cl = Verschiebung, bl = voriges
   Quellbyte; Ziel es:di, Quelle dx:si. Je Art eine Schleife (Text, Symbole, Masken). */
void m_cpy(BYTE __far *d, const BYTE __far *s, WORD n_sh, BYTE prev, BYTE inv);
#pragma aux m_cpy = "push ds" "mov ds,dx" \
    "c1: lodsb" "mov ah,bl" "mov bl,al" "shr ax,cl" "xor al,bh" "stosb" "dec ch" "jnz c1" \
    "pop ds" parm [es di] [dx si] [cx] [bl] [bh] modify [ax bx cx si di]
void m_or(BYTE __far *d, const BYTE __far *s, WORD n_sh, BYTE prev);
#pragma aux m_or = "push ds" "mov ds,dx" \
    "o1: lodsb" "mov ah,bl" "mov bl,al" "shr ax,cl" "or es:[di],al" "inc di" "dec ch" "jnz o1" \
    "pop ds" parm [es di] [dx si] [cx] [bl] modify [ax bx cx si di]
void m_andn(BYTE __far *d, const BYTE __far *s, WORD n_sh, BYTE prev);
#pragma aux m_andn = "push ds" "mov ds,dx" \
    "a1: lodsb" "mov ah,bl" "mov bl,al" "shr ax,cl" "not al" "and es:[di],al" "inc di" "dec ch" "jnz a1" \
    "pop ds" parm [es di] [dx si] [cx] [bl] modify [ax bx cx si di]
void m_xor(BYTE __far *d, const BYTE __far *s, WORD n_sh, BYTE prev);
#pragma aux m_xor = "push ds" "mov ds,dx" \
    "x1: lodsb" "mov ah,bl" "mov bl,al" "shr ax,cl" "xor es:[di],al" "inc di" "dec ch" "jnz x1" \
    "pop ds" parm [es di] [dx si] [cx] [bl] modify [ax bx cx si di]
void m_set(BYTE __far *d, WORD n, BYTE v);
#pragma aux m_set = "rep stosb" parm [es di] [cx] [al] modify [cx di]

void m_xorb(BYTE __far *d, WORD n, BYTE v);
#pragma aux m_xorb = "jcxz e" "l: xor es:[di],al" "inc di" "loop l" "e:" parm [es di] [cx] [al] modify [cx di]
void m_orb(BYTE __far *d, WORD n, BYTE v);
#pragma aux m_orb = "jcxz e" "l: or es:[di],al" "inc di" "loop l" "e:" parm [es di] [cx] [al] modify [cx di]
void m_andb(BYTE __far *d, WORD n, BYTE v);
#pragma aux m_andb = "jcxz e" "l: and es:[di],al" "inc di" "loop l" "e:" parm [es di] [cx] [al] modify [cx di]

/* Rechteck am Stueck (wie RD1 rows()): Zeilenschleife ganz in Assembler, die Zeilenadresse
   wird weitergezaehlt (CGA/HGC: Baenke zu 2000h, VGA: linear). alle ROPs in Assembler
   (COPY wortweise mit rep stosw, XOR wortweise, OR/AND bytweise). */
/* Naechste Zeile im Assembler: dx += ZADD, ab ZLIM dx -= ZSUB. Kein #if im _asm-Block
   (Watcom nimmt dort sonst still den #else-Zweig), daher feste Zahlen je Karte. */
#if defined(VGAM)
#  define ZADD 80
#  define ZLIM 0FFFFh
#  define ZSUB 0
#elif defined(CGA)
#  define ZADD 2000h
#  define ZLIM 4000h
#  define ZSUB 3FB0h
#else
#  define ZADD 2000h
#  define ZLIM 8000h
#  define ZSUB 7FA6h
#endif
static BYTE pt[8], b_lm, b_rm, b_xor;
static WORD b_row, b_n;
static void RDEXPORT d_box(short x0, short y0, short x1, short y1, WORD farbe, const BYTE FAR *mu, WORD rop)
{
    WORD b0 = (WORD)x0 >> 3, n = ((WORD)x1 >> 3) - b0, i, mid, row, cnt;
    BYTE op, one, lm = (BYTE)(0xFF >> (x0 & 7)), rm = (BYTE)(0xFF << (7 - (x1 & 7))), v = (BYTE)(farbe ? 0xFF : 0);
    if (!n) lm &= rm;
    if (rop == ROP_NOT) { v = 0xFF; rop = ROP_XOR; mu = 0; }
    if (!n && !mu && (rop == ROP_COPY || rop == ROP_XOR)) {   /* eine Spalte (senkrechte Linie): zwei Befehle je Zeile */
        b_row = ROW(y0) + b0; b_n = (WORD)(y1 - y0 + 1);
        b_lm = (BYTE)(rop == ROP_XOR ? 0xFF : ~lm); b_rm = (BYTE)(v & lm);   /* (p UND b_lm) ODER/XOR b_rm */
        b_xor = (BYTE)(rop == ROP_XOR);
        _asm {
            push di
            push es
            mov  ax, VSEG
            mov  es, ax
            mov  di, b_row
            mov  cx, b_n
            mov  al, b_lm
            mov  ah, b_rm
            cmp  b_xor, 0
            jne  sx
        sa: and  es:[di], al
            or   es:[di], ah
            add  di, ZADD
            cmp  di, ZLIM
            jb   s1
            sub  di, ZSUB
        s1: loop sa
            jmp  se
        sx: xor  es:[di], ah
            add  di, ZADD
            cmp  di, ZLIM
            jb   s3
            sub  di, ZSUB
        s3: loop sx
        se: pop  es
            pop  di
        }
        return;
    }
    for (i = 0; i < 8; i++) pt[i] = mu ? mu[i] : v;
    if (rop > ROP_XOR) return;
    op = (BYTE)rop; one = (BYTE)!n; mid = n ? n - 1 : 0; row = ROW(y0); cnt = (WORD)(y1 - y0 + 1);
    _asm {                                        /* alle Zeilen; Randbytes ueber ed (al Wert, ah Maske) */
        push si
        push di
        push es
        cld
        mov  ax, VSEG
        mov  es, ax
        mov  dx, row
        mov  si, y0
    zl: mov  bx, si
        and  bx, 7
        mov  al, pt[bx]
        mov  di, dx
        add  di, b0
        cmp  op, 0
        je   zc
        cmp  op, 3
        je   zx
        jmp  zo
    zc: mov  ah, es:[di]         ; kopieren
        xor  ah, al
        and  ah, lm
        xor  es:[di], ah
        cmp  one, 0
        jne  zn
        inc  di
        mov  cx, mid
        mov  ah, al
        shr  cx, 1
        rep  stosw
        adc  cx, cx
        rep  stosb
        mov  ah, es:[di]
        xor  ah, al
        and  ah, rm
        xor  es:[di], ah
        jmp  zn
    zx: mov  ah, al              ; XOR
        and  ah, lm
        xor  es:[di], ah
        cmp  one, 0
        jne  zn
        inc  di
        mov  cx, mid
        mov  ah, al
        shr  cx, 1
        jnc  zq
        xor  es:[di], al
        inc  di
    zq: jcxz zr
    zm: xor  es:[di], ax
        inc  di
        inc  di
        loop zm
    zr: and  al, rm
        xor  es:[di], al
    zn: inc  si
        add  dx, ZADD
        cmp  dx, ZLIM
        jb   zw
        sub  dx, ZSUB
    zw: dec  cnt
        jz   ze
        jmp  zl
    zo: mov  ah, lm              ; ODER/UND (selten): Raender ueber ed, Mitte bytweise
        call ed
        cmp  one, 0
        jne  zn
        mov  cx, mid
        jcxz zg
        cmp  op, 2
        je   za
    zp: or   es:[di], al
        inc  di
        loop zp
        jmp  zg
    za: and  es:[di], al
        inc  di
        loop za
    zg: mov  ah, rm
        call ed
        jmp  zn
    ed: cmp  op, 2               ; Randbyte al unter Maske ah: ODER oder UND
        je   e2
        and  ah, al
        or   es:[di], ah
        inc  di
        ret
    e2: not  ah
        or   ah, al
        and  es:[di], ah
        inc  di
        ret
    ze: pop  es
        pop  di
        pop  si
    }
}

static void RDEXPORT d_span(short y, short x0, short x1, WORD farbe, const BYTE FAR *mu, WORD rop)
{
    d_box(x0, y, x1, y, farbe, mu, rop);
}

/* Mauszeiger 16x16: mb = 32 Bytes UND-Maske, dann 32 Bytes XOR (je Zeile 2 Bytes).
   Hintergrund (3 Bytes je Zeile) merkt sich der Treiber, cursorhide(1) stellt ihn wieder her. */
static BYTE csv[16][3], c_on, c_h, c_nb;
static WORD c_x, c_y;
static void crest(void)
{
    WORD r, k;
    if (!c_on) return;
    for (r = 0; r < c_h; r++) { BYTE __far *p = VP(c_x, c_y + r); for (k = 0; k < c_nb; k++) p[k] = csv[r][k]; }
    c_on = 0;
}
static void RDEXPORT d_cursorhide(BOOL aus) { if (aus) crest(); }
static void RDEXPORT d_cursor(short x, short y, const BYTE FAR *mb)
{
    WORD r, k, sh = x & 7;
    crest();
    c_x = (WORD)x; c_y = (WORD)y;
    c_h = (BYTE)(H - y < 16 ? H - y : 16);
    c_nb = (BYTE)(BPR - ((WORD)x >> 3) < 3 ? BPR - ((WORD)x >> 3) : 3);
    for (r = 0; r < c_h; r++) {
        BYTE __far *p = VP(x, y + r);
        WORD v = (mb[32] << 8) | mb[33];   /* WORD: ohne Vorzeichen, sonst links ein schwarzer Streifen */
        DWORD a = (0xFF0000FFUL | ((DWORD)((mb[0] << 8) | mb[1]) << 8)) >> sh;
        DWORD o = ((DWORD)v << 8) >> sh;
        mb += 2;
        for (k = 0; k < c_nb; k++, a <<= 8, o <<= 8) { csv[r][k] = p[k]; p[k] = (BYTE)((p[k] & (BYTE)(a >> 16)) ^ (BYTE)(o >> 16)); }
    }
    c_on = 1;
}

void m_mov(BYTE __far *d, const BYTE __far *s, WORD n);
#pragma aux m_mov = "push ds" "mov ds,dx" "rep movsb" "pop ds" parm [es di] [dx si] [cx] modify [cx si di]

/* Schirm -> Schirm (Fenster verschieben, Rollen): sx und dx gleich versetzt, in derselben Zeile nur nach links (RDGDI prueft) */
static void RDEXPORT d_copy(short sx, short sy, short w, short h, short dx, short dy)
{
    WORD n = ((dx & 7) + w + 7) >> 3, z; BYTE lm = (BYTE)(0xFF >> (dx & 7)), rm = (BYTE)(0xFF << (7 - ((dx + w - 1) & 7))), a, b;
    short st = 1; BYTE __far *d; const BYTE __far *s;
    if (n == 1) lm &= rm;
    if (dy > sy) { st = -1; sy += h - 1; dy += h - 1; }
    for (z = h; z; z--, sy += st, dy += st) {
        s = VP(sx, sy); d = VP(dx, dy); a = s[0]; b = s[n - 1];   /* Randbytes vorher merken */
        if (n > 2) m_mov(d + 1, s + 1, n - 2);
        d[0] ^= (d[0] ^ a) & lm;
        if (n > 1) { d += n - 1; *d ^= (*d ^ b) & rm; }
    }
}

/* ausgerichtete Bloecke: n Zeilen zu k Bytes zwischen Schirm (Zeilen weiterzaehlen) und
   Speicher (Abstand st). hin = 1: Speicher -> Schirm. */
static WORD k_row, k_k, k_n, k_st, k_off, k_seg; static BYTE k_hin;
static void blk(WORD x, WORD y, WORD k, WORD n, const BYTE __far *m, WORD st, BYTE hin)
{
    k_row = ROW(y) + (x >> 3); k_k = k; k_n = n; k_st = st; k_off = FP_OFF(m); k_seg = FP_SEG(m); k_hin = hin;
    if (!k || !n) return;
    _asm {
        push si
        push di
        push es
        push ds
        push bp
        cld
        mov  dx, k_row
        mov  bx, k_off
        mov  ax, k_st
        push ax
        mov  ax, k_n
        push ax
        mov  cx, k_k
        push cx
        cmp  k_hin, 0
        mov  ax, k_seg
        je   gq
        cmp  k_hin, 2            ; Flags ueberstehen mov/push/pop
        mov  es, ax              ; Speicher -> Schirm: ds:si = Speicher, es:di = Schirm
        mov  ax, VSEG
        push es
        mov  es, ax
        pop  ds
        je   il
    hl: mov  si, bx
        mov  di, dx
        pop  cx
        push cx
        shr  cx, 1
        rep  movsw
        adc  cx, cx
        rep  movsb
        call nx
        jnz  hl
        jmp  fe
    il: mov  si, bx              ; hin = 2: invertiert (schwarzer Text auf weiss)
        mov  di, dx
        pop  cx
        push cx
    i1: lodsb
        not  al
        stosb
        loop i1
        call nx
        jnz  il
        jmp  fe
    gq: mov  es, ax              ; Schirm -> Speicher: ds:si = Schirm, es:di = Speicher
        mov  ax, VSEG
        mov  ds, ax
    gl: mov  si, dx
        mov  di, bx
        pop  cx
        push cx
        shr  cx, 1
        rep  movsw
        adc  cx, cx
        rep  movsb
        call nx
        jnz  gl
        jmp  fe
    nx: mov  bp, sp              ; [bp+2] k, [bp+4] n, [bp+6] st
        add  bx, [bp+6]
        add  dx, ZADD
        cmp  dx, ZLIM
        jb   nw
        sub  dx, ZSUB
    nw:
        dec  word ptr [bp+4]
        ret
    fe: add  sp, 6
        pop  bp
        pop  ds
        pop  es
        pop  di
        pop  si
    }
}

/* Kopieren (auch invertiert) mit beliebiger Verschiebung, Raender eingeschlossen, alle Zeilen
   in Assembler. Rahmen auf dem Stapel (ds zeigt in der Schleife auf die Quelle). */
static WORD q_row, q_soff, q_sseg, q_st, q_n, q_mid, q_mask, q_ext; static BYTE q_sh, q_inv;
static void putq(void)
{
    _asm {
        push si
        push di
        push es
        push ds
        push bp
        cld
        mov  ax, q_soff
        push ax
        mov  ax, q_ext
        push ax
        mov  ax, q_mask
        push ax
        mov  ax, q_mid
        push ax
        mov  ax, q_n
        push ax
        mov  ax, q_st
        push ax
        mov  bp, sp
        mov  dx, q_row
        mov  cl, q_sh
        mov  bh, q_inv
        mov  ax, VSEG
        mov  es, ax
        mov  ax, q_sseg
        mov  ds, ax
    rl: mov  si, [bp+10]
        mov  di, dx
        push dx                  ; dx dient in der Mitte als Zwischenspeicher
        xor  bl, bl
        lodsb
        mov  ah, bl
        mov  bl, al
        shr  ax, cl
        xor  al, bh
        cmp  word ptr [bp+4], 0FFFFh
        jne  r2
        mov  ah, [bp+6]
        and  ah, [bp+7]
        call mw
        jmp  rn
    r2: mov  ah, [bp+6]
        call mw
        mov  ch, [bp+4]
        or   ch, ch
        jz   r3
        cmp  byte ptr [bp+9], 0  ; ODER/UND/XOR: eigene Schleifen
        je   rc
        jmp  rm
    rc: test ch, 1
        jz   r7
        lodsb                    ; ungerade: ein Byte vorweg
        mov  ah, bl
        mov  bl, al
        shr  ax, cl
        xor  al, bh
        stosb
        dec  ch
        jz   r3
    r7: shr  ch, 1
    r4: lodsb                    ; je zwei Bytes, als Wort in den Bildspeicher
        mov  ah, bl
        mov  bl, al
        shr  ax, cl
        xor  al, bh
        mov  dl, al
        lodsb
        mov  ah, bl
        mov  bl, al
        shr  ax, cl
        xor  al, bh
        mov  ah, al
        mov  al, dl
        stosw
        dec  ch
        jnz  r4
    r3: cmp  byte ptr [bp+8], 0
        je   r5
        xor  al, al
        jmp  r6
    r5: lodsb
    r6: mov  ah, bl
        shr  ax, cl
        xor  al, bh
        mov  ah, [bp+7]
        call mw
        jmp  rn
    mw: cmp  byte ptr [bp+9], 0  ; Randbyte al unter Maske ah schreiben
        jne  mo
        mov  ch, es:[di]
        xor  ch, al
        and  ch, ah
        xor  es:[di], ch
        inc  di
        ret
    mo: cmp  byte ptr [bp+9], 2
        jne  m1
        not  ah                  ; UND: Maske aussen mit Einsen
        or   al, ah
        and  es:[di], al
        inc  di
        ret
    m1: and  al, ah
        cmp  byte ptr [bp+9], 1
        jne  m3
        or   es:[di], al
        inc  di
        ret
    m3: xor  es:[di], al
        inc  di
        ret
    rm:
        cmp  byte ptr [bp+9], 2  ; ganze Bytes verknuepfen (auch ausgerichtet; Text geht ueber d_glyphs)
        je   ra
        jb   ro
    rz: lodsb
        mov  ah, bl
        mov  bl, al
        shr  ax, cl
        xor  al, bh
        xor  es:[di], al
        inc  di
        dec  ch
        jnz  rz
        jmp  r3
    ro: lodsb
        mov  ah, bl
        mov  bl, al
        shr  ax, cl
        xor  al, bh
        or   es:[di], al
        inc  di
        dec  ch
        jnz  ro
        jmp  r3
    ra: lodsb
        mov  ah, bl
        mov  bl, al
        shr  ax, cl
        xor  al, bh
        and  es:[di], al
        inc  di
        dec  ch
        jnz  ra
        jmp  r3
    rn: pop  dx
        mov  ax, [bp+0]
        add  [bp+10], ax
        add  dx, ZADD
        cmp  dx, ZLIM
        jb   rw
        sub  dx, ZSUB
    rw:
        dec  word ptr [bp+2]
        jz   rx
        jmp  rl
    rx: add  sp, 12
        pop  bp
        pop  ds
        pop  es
        pop  di
        pop  si
    }
}

/* 1-Bit-Quelle (Bit 7 = links) an x,y bringen. Wert v = Quelle (bg gesetzt: invertiert),
   ROP_MASK: gesetzte Bits in fg. Einfarbig und ROP_NOT gehen an d_box, alles andere an
   blk (ausgerichtet kopieren) oder putq (Assembler). */
static void RDEXPORT d_put(short x, short y, short w, short h, const BYTE FAR *src, WORD srcbytes,
                        WORD srcbpp, WORD rop, WORD fg, WORD bg)
{
    WORD sh = x & 7, nb = (sh + w + 7) >> 3, op;
    BYTE rm = (BYTE)(0xFF << (7 - ((x + w - 1) & 7))), inv = (BYTE)(bg ? 0xFF : 0);
    (void)srcbpp;
    if (h <= 0 || w <= 0) return;
    if (rop == ROP_MASK) { op = fg ? 1 : 2; inv = (BYTE)(fg ? 0 : 0xFF); }   /* ODER b / UND ~b */
    else if (rop == ROP_NOT || !fg == !bg) { d_box(x, y, x + w - 1, y + h - 1, fg, 0, rop); return; }
    else if (rop > ROP_XOR) return;
    else op = rop;                                /* ROP_COPY..ROP_XOR = 0..3 wie in putq */
    if (!op && !sh && rm == 0xFF) { blk(x, y, nb, h, src, srcbytes, (BYTE)(inv ? 2 : 1)); return; }
    q_row = ROW(y) + ((WORD)x >> 3); q_soff = FP_OFF(src); q_sseg = FP_SEG(src); q_st = srcbytes; q_n = (WORD)h;
    q_mid = nb == 1 ? 0xFFFF : nb - 2; q_mask = (BYTE)(0xFF >> sh) | ((WORD)rm << 8);
    q_ext = (nb > ((w + 7) >> 3)) | (op << 8); q_sh = (BYTE)sh; q_inv = inv;
    putq();
}

/* Zeichen direkt aus der Schrift, spaltenweise (ein Zeichen nach dem anderen, alle Zeilen).
   Durchsichtig (ODER/UND/XOR): leere Glyphenzeilen werden uebersprungen. Deckend (COPY,
   nur verschoben): Wort je Zeile, Bits ausserhalb der Zelle bleiben (Nachbarzeichen).
   ror legt die verschobene Zeile auf zwei Bytes. */
#include "GLYPHS.H"                             /* tools/mkglyphs.py */
#if defined(VGAM) || defined(HGC)
/* ---- G3/G6 (01.11.2026): rohe Hintergruende und Ablage im unsichtbaren Bildspeicher hinter Zeile H (Modus 11h/10h
   ist planar: Latch-Kopie mit Schreibmodus 1). VGA: 26 KB, EGA mono nur mit 256 KB. Sonst roh ins RAM. ---- */
#if defined(HGC)                                  /* G6: zweite Bildseite B800h (32 KB), nur ohne Farbkarte daneben */
#  define VRSEG 0xB800
#  define VRANF 0
#else
#  define VRSEG VSEG
#  define VRANF ROW(H)
#  define GC(i, v) outpw(0x3CE, (WORD)((i) | ((WORD)(v) << 8)))
#endif
#define NVS 8
typedef struct { WORD off, ps, n, h; short x, y; } VS;
static VS vs[NVS]; static WORD vrende;
static void vrinit(void)
{
#if defined(HGC)
    BYTE alt; volatile BYTE __far *a = (BYTE __far *)MK_FP(0xB800, 0), __far *b = (BYTE __far *)MK_FP(0xB000, 0x7FFF);
    vrende = 0;
    outp(0x3D4, 0x0F); alt = (BYTE)inp(0x3D5); outp(0x3D5, 0x5A);
    if ((BYTE)inp(0x3D5) == 0x5A) { outp(0x3D5, alt); _fmemset(vs, 0, sizeof vs); return; }   /* Farbkarte auf 3D4h: B800h gehoert ihr */
    outp(0x3BF, 3);                               /* Seite 1 einblenden */
    { BYTE x = *b; a[0] = 0x5A; a[1] = 0xA5; if (a[0] == 0x5A && a[1] == 0xA5 && *b == x) vrende = 0x7FFF; }   /* 64 KB da, kein Spiegel */
#elif defined(EGAM)
    vrende = (egamem() & 0xFF) == 3 ? 0xFFFE : 0;                 /* nicht FFFFh: Ende eines Blocks + 1 muss in ein WORD passen */
#else
    vrende = 0xFFFE;                              /* nicht FFFFh: Ende eines Blocks + 1 muss in ein WORD passen */
#endif
    _fmemset(vs, 0, sizeof vs);
}
static WORD RDEXPORT d_vrneu(short w, short h)
{
    WORD n = (WORD)(((w + 7) >> 3) + 1) * (WORD)h, o = VRANF, i, k, frei;
    if (!vrende || w <= 0 || h <= 0) return 0;
    for (i = 0; i < NVS && vs[i].h; i++) ;
    if (i == NVS) return 0;
    for (;;) {
        if ((DWORD)o + n - 1 > vrende) return 0;
        for (frei = 1, k = 0; k < NVS; k++) if (vs[k].h && o < vs[k].off + vs[k].n && vs[k].off < o + n) { o = vs[k].off + vs[k].n; frei = 0; break; }
        if (frei) break;
    }
    vs[i].off = o; vs[i].n = n; vs[i].h = (WORD)h;
    return i + 1;
}
static void RDEXPORT d_vrfrei(WORD n) { if (n >= 1 && n <= NVS) vs[n - 1].h = 0; }
#define VSL(bpr) (((bpr) & 0x8000) && ((bpr) & 0xFF) >= 1 && ((bpr) & 0xFF) <= NVS && vs[((bpr) & 0xFF) - 1].h ? &vs[((bpr) & 0xFF) - 1] : (VS *)0)
static WORD RDEXPORT d_rohgr(short x, short w) { return (WORD)(((x & 7) + w + 7) >> 3); }
static void RDEXPORT d_rohget(short x, short y, short w, short h, BYTE FAR *z, WORD bpr)
{
    WORD r, ps = ((x & 7) + w + 7) >> 3; VS *s = VSL(bpr);
    if (!s) { for (r = 0; r < (WORD)h; r++, z += bpr) _fmemcpy(z, VP(x, y + r), ps); return; }
    s->x = x; s->y = y; s->ps = ps;
#if defined(HGC)
    for (r = 0; r < (WORD)h; r++) _fmemcpy(MK_FP(VRSEG, s->off + r * ps), VP(x, y + r), ps);
#else
    GC(5, 1);
    for (r = 0; r < (WORD)h; r++) { BYTE __far *p = VP(x, y + r), __far *q = (BYTE __far *)MK_FP(VRSEG, s->off + r * ps); m_mov(q, p, ps); }
    GC(5, 0);
#endif
}
static void RDEXPORT d_rohput(short qx, short qy, short qw, short qh, const BYTE FAR *z, WORD bpr, short x0, short w0)
{
    WORD r, k, j, c = ((WORD)qx >> 3) - ((WORD)x0 >> 3), nb = ((qx & 7) + qw + 7) >> 3; VS *s = VSL(bpr);
    BYTE lm = (BYTE)(0xFF >> (qx & 7)), rm = (BYTE)(0xFF << (7 - ((qx + qw - 1) & 7))), m; volatile BYTE l;
    (void)w0;
    if (nb == 1) lm &= rm;
    for (r = 0; r < (WORD)qh; r++, z += bpr) {
        BYTE __far *p = VP(qx, qy + r); const BYTE FAR *q = s ? (const BYTE FAR *)MK_FP(VRSEG, s->off + (WORD)(qy + r - s->y) * s->ps + c) : z + c;
#if defined(HGC)
        if (nb > 2) _fmemcpy(p + 1, q + 1, nb - 2);
#else
        if (nb > 2) { if (s) { GC(5, 1); m_mov(p + 1, q + 1, nb - 2); GC(5, 0); } else _fmemcpy(p + 1, q + 1, nb - 2); }
#endif
        for (j = 0; j < 2 && j < nb; j++) { k = j ? nb - 1 : 0; m = j ? rm : lm; l = q[k]; p[k] = (BYTE)((p[k] & ~m) | (l & m)); }
    }
}
#endif


static void RDEXPORT d_get(short x, short y, short w, short h, BYTE FAR *dst, WORD dstbytes)
{
    WORD sh = x & 7, sb = (w + 7) >> 3, i;
    BYTE rm = (BYTE)(0xFF << ((8 - (w & 7)) & 7));
    if (!sh && rm == 0xFF) { blk(x, y, sb, h, dst, dstbytes, 0); return; }
    for (; h > 0; h--, y++, dst += dstbytes) {
        BYTE __far *p = VP(x, y);
        if (!sh) { m_mov(dst, p, sb); dst[sb - 1] &= rm; continue; }
        for (i = 0; i < sb; i++) dst[i] = (BYTE)((p[i] << sh) | (sh ? p[i + 1] >> (8 - sh) : 0));
        dst[sb - 1] &= rm;
    }
}

#if defined(VGAM) || defined(HGC)
static GFXDRVV tab = { { { {
    { { 'R', 'D', 'R', 'V' }, DRV_GFX, 0x0100, sizeof(GFXDRVV), NAME, d_init, d_done },
    d_modes, d_setmode, d_textmode,
    d_span, d_pixel, d_getpixel, d_put, d_get,
    0, 0, d_copy, d_glyphs, 0, d_cursor, d_cursorhide, 0, d_box }, 0, 0 },
    d_rohgr, d_rohget, d_rohput, 0 }, d_vrneu, d_vrfrei
};
#else
static GFXDRV tab = {
    { { 'R', 'D', 'R', 'V' }, DRV_GFX, 0x0100, sizeof(GFXDRV), NAME, d_init, d_done },
    d_modes, d_setmode, d_textmode,
    d_span, d_pixel, d_getpixel, d_put, d_get,
    0, 0, d_copy, d_glyphs, 0, d_cursor, d_cursorhide, 0, d_box
};
#endif

FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
#if defined(EGAM)                                 /* nur EGAM: CGA, HGC, VGAM liegen auf der Systemdiskette (ohne HWBESCHR, kein Platz) */
HWB_GRAFIK_PRUEFE
HWB(HB_GRAFIK, HE_SICHER, 0, NAME, "System", "Grafik", "EGAM", d_pruefe, HV_EGA, 0, 0)
#else
static struct { WORD n; FARPROC f[1]; } ex = { 1, { (FARPROC)DrvTab } };
void FAR * RDAPI RdModInit(void) { return &ex; }
#endif
