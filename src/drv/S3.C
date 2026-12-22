/* S3.C - Kartentreiber (Fassung 2) fuer S3-Karten der Trio-Familie, 22.12.2026 (docs/S3.md, docs/TREIBER2.md).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Modus ueber das VESA-BIOS der Karte, Bank ueber CR6A, 2D-Einheit (8514-Art) ueber Ports, Zeiger in Hardware.
 * Bedeutung der Register nach X.Org xf86-video-s3 0.7.0 (s3_reg.h, s3_accel.c, s3_cursor.c, s3_driver.c; MIT/X11), Linux
 * s3fb.c und der Nachbildung in DOSBox 0.74-3 (vga_s3.cpp, vga_xga.cpp, vga_draw.cpp; GPL-2.0); kein Code uebernommen.
 * Geprueft nur in Nachbildungen (test/s3.sh): Trio64 in DOSBox, Trio32, Trio64 und Trio64V+ in DOSBox-X. Die uebrigen
 * melden KI_UNGEPRUEFT: RDFB nimmt den Chip dann nur mit [System] Beschleunigung=2. Auf echter Karte noch nie gelaufen.
 * Jede Warteschleife hat eine Grenze (BIOS-Takt und Zaehler). Laeuft sie ab, tut der Treiber nichts mehr (tot), warte()
 * meldet es, und RDFB zeichnet in Software weiter.
 * Treiber laufen mit SS != DS (-zu): alles, was als Zeiger weitergeht, ist static; BIOS nur ueber pragma aux. */
#include <i86.h>
#include <conio.h>
#include <string.h>
#include "RD2DRV.H"
#include "HWB.H"
#pragma intrinsic(inp, outp, inpw, outpw)

#define CRT 0x3D4
#define SUBSYS   0x42E8                            /* Status lesen / Steuerung schreiben */
#define ADVFUNC  0x4AE8
#define CUR_Y    0x82E8
#define CUR_X    0x86E8
#define DEST_Y   0x8AE8
#define DEST_X   0x8EE8
#define BREITE   0x96E8                            /* Breite - 1 */
#define CMD      0x9AE8                            /* lesen: Status (Bits 0-7 Warteschlange, 0200h beschaeftigt) */
#define BKGD     0xA2E8
#define FRGD     0xA6E8
#define WMASKE   0xAAE8
#define RMASKE   0xAEE8
#define BKGDMIX  0xB6E8
#define FRGDMIX  0xBAE8
#define MULTI    0xBEE8                            /* Hoehe - 1 (0), Schere (1000h-4000h), Quelle (A000h), Verschiedenes (E000h) */
#define DATEN    0xE2E8
#define C_RECT   0x40B1                            /* Rechteck, x und y aufwaerts, zeichnen, schreiben */
#define C_CPU    0x53B3                            /* dasselbe, 1 Bit je Punkt von der CPU: 16 Bit breit, unteres Byte zuerst */
#define C_KOPIE  0xC011

WORD vbe(WORD ax, WORD cx, void *p);              /* ES:DI = ds:p */
#pragma aux vbe = "push ds" "pop es" "push bp" "int 10h" "pop bp" parm [ax] [cx] [di] value [ax] modify [bx dx si es]
WORD vmode(WORD bx);
#pragma aux vmode = "mov ax,4F02h" "push bp" "int 10h" "pop bp" parm [bx] value [ax] modify [cx dx si di es]
WORD vga(void);
#pragma aux vga = "mov ax,1A00h" "push bp" "int 10h" "pop bp" "xor ah,ah" value [ax] modify [bx cx dx si di es]
void aus(const WORD FAR *q, WORD n);              /* n Woerter an die 2D-Einheit; Paar [dx si]: Segment in DX ([ax si] legt es nach SI) */
#pragma aux aus = "push ds" "mov ds,dx" "mov dx,0E2E8h" "cld" "rep outsw" "pop ds" parm [dx si] [cx] modify [si cx dx]

static BYTE vb[256];                               /* VBE-Modusinfo */
static BYTE chip, tot, pb;                         /* chip: CR2E; tot: Zeitgrenze abgelaufen; pb: Bytes je Punkt */
static WORD rev, spk, breite;                      /* spk: Bildspeicher in KB */
static const char *name;
static BYTE alt[6]; static const BYTE altr[6] = { 0x31, 0x40, 0x50, 0x53, 0x55, 0x58 }; static BYTE altda;

static BYTE cr(BYTE i) { outp(CRT, i); return (BYTE)inp(CRT + 1); }
static void cw(BYTE i, BYTE v) { outpw(CRT, i | (WORD)v << 8); }   /* Index und Wert in einem Zugriff: sicher gegen den Maus-Interrupt */
static void auf(void) { cw(0x38, 0x48); cw(0x39, 0xA5); }          /* S3-Register entsperren */

/* ---- Erkennung ------------------------------------------------------------------------------------------------- */
static WORD erkenne(void)
{
    BYTE i, a35, a38, a39, z, ok = 0; static const WORD mb[8] = { 4096, 0, 3072, 8192, 2048, 6144, 1024, 512 };
    if (vga() != 0x1A || !(inp(0x3CC) & 1)) return 0;            /* VGA, Farbregister bei 3D4h */
    i = (BYTE)inp(CRT);
    a38 = cr(0x38); a39 = cr(0x39);
    cw(0x38, 0); a35 = cr(0x35);                                 /* gesperrt: CR35 (untere 4 Bit: Bank) nicht aenderbar, entsperrt schon */
    cw(0x35, a35 ^ 0x0F); z = cr(0x35);
    if (z == a35) {
        cw(0x38, 0x48); a35 = cr(0x35); cw(0x35, a35 ^ 0x0F); z = cr(0x35); cw(0x35, a35);
        ok = (BYTE)(((z ^ a35) & 0x0F) == 0x0F);
    } else cw(0x35, a35);
    if (ok) {
        cw(0x39, 0xA5);
        z = cr(0x30); chip = cr(0x2E); rev = cr(0x2F); name = 0;
        if ((z & 0xFE) == 0xE0) {                                /* Trio und neuer */
            z = cr(0x2D);
            if (z == 0x88 || z == 0x89) switch (chip) {
            case 0x10: name = "S3 Trio32"; break;
            case 0x11: name = (rev & 0x40) ? "S3 Trio64V+" : "S3 Trio64"; break;
            case 0x12: name = "S3 Aurora64V+"; break;
            case 0x14: name = "S3 Trio64UV+"; break;
            case 0x01: if (z == 0x89) name = "S3 Trio64V2"; break;
            }
        }
        spk = mb[cr(0x36) >> 5];
        ok = (BYTE)(name && spk);
    }
    cw(0x39, a39); cw(0x38, a38);
    outp(CRT, i);
    return ok;
}
static WORD RDEXPORT k_init(WORD param) { (void)param; return erkenne() ? 0 : RD_ERR_NOTSUP; }
static void RDEXPORT k_done(void) { }
static void RDEXPORT k_info(KARTEINFO FAR *ki)
{
    _fmemset(ki, 0, sizeof *ki);
    if (name) _fmemcpy(ki->chip, name, strlen(name) + 1);
    ki->speicher = (DWORD)spk << 10;
    if (chip != 0x10 && chip != 0x11) ki->flags = KI_UNGEPRUEFT;
}

/* ---- Modi: VBE-Nummern, Zeilenlaenge und Farblage aus dem BIOS ------------------------------------------------------ */
static const WORD vn[9] = { 0x101, 0x103, 0x105, 0x111, 0x114, 0x117, 0x112, 0x115, 0x118 };
static KMODE mi;                                   /* zuletzt gelesener bzw. gesetzter Modus */
static BYTE lies(WORD i)                           /* Modus i -> mi */
{
    static const WORD bx[3] = { 640, 800, 1024 }, hy[3] = { 480, 600, 768 };
    WORD b = i < 3 ? 8 : i < 6 ? 16 : 32;
    memset(vb, 0, sizeof vb);
    if (vbe(0x4F01, vn[i], vb) != 0x004F || !(vb[0] & 1)) return 0;
    mi.w = bx[i % 3]; mi.h = hy[i % 3]; mi.bpp = b; mi.zeile = mi.w * (b / 8); mi.nr = i;
    if (*(WORD *)(vb + 18) != mi.w || *(WORD *)(vb + 20) != mi.h || vb[25] != b || *(WORD *)(vb + 16) != mi.zeile) return 0;   /* anderes Format (24 Bit, 1555) oder andere Zeilenlaenge */
    mi.rpos = mi.rbit = mi.gpos = mi.gbit = mi.bpos = mi.bbit = 0;
    if (b == 16) { mi.rpos = 11; mi.rbit = 5; mi.gpos = 5; mi.gbit = 6; mi.bbit = 5; }
    if (b == 32) { mi.rpos = 16; mi.rbit = 8; mi.gpos = 8; mi.gbit = 8; mi.bbit = 8; }
    if (b > 8 && vb[31] && (vb[31] != mi.rbit || vb[32] != mi.rpos || vb[33] != mi.gbit || vb[34] != mi.gpos || vb[36] != 0)) return 0;
    return (BYTE)((DWORD)mi.zeile * mi.h + 1024 <= (DWORD)spk << 10);   /* 1 KB fuer den Zeiger */
}
static WORD RDEXPORT k_modes(KMODE FAR *m, WORD max)
{
    static KMODE s; WORD i, n = 0;
    s = mi;                                        /* auch waehrend der Treiber laeuft (Hardwareverwaltung) */
    for (i = 0; i < 9 && n < max; i++) if (lies(i)) m[n++] = mi;
    mi = s;
    return n;
}

/* ---- Warten ---------------------------------------------------------------------------------------------------- */
#define TAKT (*(volatile WORD FAR *)MK_FP(0x40, 0x6C))
static BYTE warten(WORD maske)                     /* bis die Bits im Status frei sind; 1 = Zeitgrenze (gut 0,5 s) */
{
    WORD t; DWORD n;
    if (tot) return 1;
    if (!(inpw(CMD) & maske)) return 0;
    t = TAKT;
    for (n = 0; n < 2000000UL; n++) {              /* Zaehler: auch bei gesperrten Interrupts */
        if (!(inpw(CMD) & maske)) return 0;
        if ((WORD)(TAKT - t) > 10) break;
    }
    tot = 1;
    outpw(SUBSYS, 0x9000); outpw(SUBSYS, 0x5000);  /* 2D-Einheit zuruecksetzen, damit der Bildspeicher wieder frei ist */
    return 1;
}
#define PLATZ(n) warten(0x0100 >> (n))             /* n freie Eintraege, hoechstens 8 */
static WORD RDEXPORT k_warte(void) { return warten(0x0200); }

/* ---- Modus ------------------------------------------------------------------------------------------------------ */
static void farbe(WORD port, DWORD v) { outpw(port, (WORD)v); if (pb == 4) outpw(port, (WORD)(v >> 16)); }   /* 32 Bit: erst unten, dann oben */
static void einrichten(void)
{
    BYTE v;
    auf();
    cw(0x35, cr(0x35) & 0xF0); cw(0x51, cr(0x51) & 0xF3); cw(0x6A, 0);   /* alte Bankbits 0, Bank ueber CR6A */
    cw(0x31, cr(0x31) | 0x09);                     /* Baenke an, Bildspeicher ueber 256 KB */
    cw(0x53, cr(0x53) & ~0x18);                    /* kein MMIO bei A000h */
    cw(0x40, cr(0x40) | 0x01);                     /* Register der 2D-Einheit an */
    v = (BYTE)(cr(0x50) & 0x0E);
    v |= pb == 1 ? 0 : pb == 2 ? 0x10 : 0x30;
    v |= breite == 640 ? 0x40 : breite == 800 ? 0x80 : 0;
    cw(0x50, v);
    outpw(ADVFUNC, breite == 1024 ? 7 : 3);
    outpw(SUBSYS, 0x9000); outpw(SUBSYS, 0x5000);
    tot = 0;
    if (warten(0x02FF)) return;
    outpw(MULTI, 0xE000);                          /* Farbregister: unteres Wort zuerst */
    outpw(MULTI, 0x1000); outpw(MULTI, 0x2000); outpw(MULTI, 0x3FFF); outpw(MULTI, 0x4000 | (breite - 1));
    if (PLATZ(5)) return;
    farbe(WMASKE, 0xFFFFFFFFUL); farbe(RMASKE, 0xFFFFFFFFUL);
}
static WORD RDEXPORT k_setmode(WORD nr)
{
    WORD i;
    if (nr >= 9 || !lies(nr)) return RD_ERR_NOTSUP;
    auf();
    if (!altda) { for (i = 0; i < 6; i++) alt[i] = cr(altr[i]); altda = 1; }
    if (vmode(vn[nr]) != 0x004F) return RD_ERR_NOTSUP;
    pb = (BYTE)(mi.bpp / 8); breite = mi.w;
    einrichten();
    cw(0x45, cr(0x45) & 0xF2);                     /* Zeiger aus */
    return 0;
}
static void RDEXPORT k_textmode(void)              /* RDFB schaltet danach mit INT 10h den Textmodus ein */
{
    WORD i;
    warten(0x0200);
    auf();
    cw(0x45, cr(0x45) & 0xFE); cw(0x6A, 0);
    outpw(ADVFUNC, 0);
    if (altda) for (i = 0; i < 6; i++) cw(altr[i], alt[i]);
}
static void RDEXPORT k_neu(void) { einrichten(); }
static void RDEXPORT k_bank(WORD n) { cw(0x6A, (BYTE)n); }

/* ---- 2D-Einheit -------------------------------------------------------------------------------------------------- */
static WORD mix(WORD rop) { return rop == ROP_OR ? 0x0B : rop == ROP_AND ? 0x0C : rop == ROP_XOR ? 5 : 7; }
static BYTE rechteck(WORD x, WORD y, WORD w, WORD h, WORD cmd)   /* Lage und Groesse, dann der Befehl */
{
    if (PLATZ(5)) return 1;
    outpw(CUR_X, x); outpw(CUR_Y, y); outpw(BREITE, w - 1); outpw(MULTI, h - 1); outpw(CMD, cmd);
    return 0;
}
static void RDEXPORT k_fuell(short x0, short y0, short x1, short y1, DWORD f, WORD rop)
{
    if (x1 < x0 || y1 < y0 || PLATZ(4)) return;
    outpw(MULTI, 0xA000); outpw(FRGDMIX, 0x20 | mix(rop)); farbe(FRGD, f);
    rechteck(x0, y0, x1 - x0 + 1, y1 - y0 + 1, C_RECT);
}
static void RDEXPORT k_kopie(short sx, short sy, short w, short h, short dx, short dy)
{
    WORD c = C_KOPIE;
    if (w <= 0 || h <= 0 || PLATZ(4)) return;
    outpw(MULTI, 0xA000); outpw(FRGDMIX, 0x67);
    if (sx >= dx) c |= 0x20; else { sx += w - 1; dx += w - 1; }       /* Ueberlappung: rueckwaerts ab der Ecke unten rechts */
    if (sy >= dy) c |= 0x80; else { sy += h - 1; dy += h - 1; }
    outpw(DEST_X, dx); outpw(DEST_Y, dy);
    rechteck(sx, sy, w, h, c);
}
/* 1 Bit je Punkt von der CPU: Farben und Verknuepfung setzen, Rechteck beginnen. ROP_MASK: Nullen lassen das Bild stehen */
static BYTE anfang(short x, short y, short w, short h, DWORD fg, DWORD bg, WORD rop)
{
    if (PLATZ(7)) return 1;
    outpw(MULTI, 0xA080);
    outpw(FRGDMIX, 0x20 | mix(rop)); outpw(BKGDMIX, rop == ROP_MASK ? 3 : mix(rop));
    farbe(FRGD, fg); farbe(BKGD, bg);
    return rechteck(x, y, w, h, C_CPU);
}
static BYTE daten(const WORD FAR *q, WORD n)       /* je 8 Woerter auf die leere Warteschlange warten */
{
    WORD k;
    while (n) { k = n > 8 ? 8 : n; if (PLATZ(8)) return 1; aus(q, k); q += k; n -= k; }
    return 0;
}
static void RDEXPORT k_expand(short x, short y, short w, short h, const BYTE FAR *b, WORD bpr, DWORD fg, DWORD bg, WORD rop)
{
    WORD nb = (WORD)(w + 7) >> 3;
    if (w <= 0 || h <= 0 || anfang(x, y, w, h, fg, bg, rop)) return;
    for (; h > 0; h--, b += bpr) {                 /* jede Zeile beginnt mit einem neuen Wort */
        if (nb > 1 && daten((const WORD FAR *)b, nb >> 1)) return;
        if (nb & 1) { if (PLATZ(1)) return; outpw(DATEN, b[nb - 1]); }
    }
}
static void RDEXPORT k_muster(short x0, short y0, short x1, short y1, const BYTE FAR *m8, DWORD fg, DWORD bg, WORD rop)
{
    static WORD z[8]; WORD i, n = (WORD)(x1 - x0 + 16) >> 4, s = x0 & 7, k; BYTE b;
    if (x1 < x0 || y1 < y0 || anfang(x0, y0, x1 - x0 + 1, y1 - y0 + 1, fg, bg, rop)) return;
    for (; y0 <= y1; y0++) {                       /* Muster liegt am Schirm fest: um x & 7 drehen */
        b = m8[y0 & 7]; b = (BYTE)(b << s | b >> (8 - s));
        for (i = 0; i < 8; i++) z[i] = b | (WORD)b << 8;
        for (i = n; i; i -= k) { k = i > 8 ? 8 : i; if (daten(z, k)) return; }
    }
}

/* ---- Zeiger in Hardware: 64x64, Form im letzten KB des Bildspeichers, je 16 Punkte ein Wort UND, ein Wort XOR ------------- */
static void RDEXPORT k_zform(WORD w, WORD h, const BYTE FAR *und, const BYTE FAR *xor_)
{
    static BYTE f[16]; WORD r, i, nb = (w + 7) >> 3, kb = spk - 1; BYTE i0 = (BYTE)inp(CRT), b = cr(0x6A); BYTE __far *p;
    BYTE hell = (BYTE)(pb == 1 ? 0x0F : 0xFF);
    cw(0x45, cr(0x45) & 0xFE);
    cw(0x6A, (BYTE)(kb >> 6)); p = (BYTE __far *)MK_FP(0xA000, (kb & 63) << 10);
    for (r = 0; r < 64; r++, p += 16) {
        for (i = 0; i < 16; i++) f[i] = (BYTE)((i & 2) ? 0 : 0xFF);   /* durchsichtig: UND 1, XOR 0 */
        if (r < h) for (i = 0; i < nb && i < 8; i++) { WORD o = (i & ~1) * 2 + (i & 1); f[o] = und[r * nb + i]; f[o + 2] = xor_[r * nb + i]; }
        _fmemcpy(p, f, 16);
    }
    cw(0x6A, b);
    cw(0x55, cr(0x55) & ~0x10);                    /* Windows-Art: UND 0 = Farbe, UND 1 XOR 1 = umkehren */
    cw(0x4C, (BYTE)(kb >> 8)); cw(0x4D, (BYTE)kb); cw(0x4E, 0); cw(0x4F, 0);
    cr(0x45); for (i = 0; i < 3; i++) cw(0x4A, hell);   /* Lesen von CR45 setzt den Farbzaehler zurueck */
    cr(0x45); for (i = 0; i < 3; i++) cw(0x4B, 0);
    outp(CRT, i0);
}
static void RDEXPORT k_zlage(short x, short y)
{
    BYTE i0 = (BYTE)inp(CRT);
    cw(0x46, (BYTE)(x >> 8)); cw(0x47, (BYTE)x); cw(0x49, (BYTE)y); cw(0x48, (BYTE)(y >> 8));   /* CR48 zuletzt: gilt ab dann */
    outp(CRT, i0);
}
static void RDEXPORT k_zan(BOOL an)
{
    BYTE i0 = (BYTE)inp(CRT), v = cr(0x45);
    cw(0x45, (BYTE)(an ? v | 1 : v & 0xFE));
    outp(CRT, i0);
}

static KARTE tab = {
    { { 'R', 'D', 'R', 'V' }, DRV_KARTE, 0x0200, sizeof(KARTE), "S3 Trio", k_init, k_done },
    k_info, k_modes, k_setmode, k_textmode, k_neu,
    0xA000, 64, k_bank,
    KF_FUELL | KF_MUSTER | KF_KOPIE | KF_EXPAND | KF_ZEIGER | KF_ROP,
    k_warte, k_fuell, k_muster, k_kopie, k_expand, 0,
    64, k_zform, k_zlage, k_zan, 0
};
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
static WORD RDEXPORT k_pruefe(char FAR *t, WORD n)
{
    if (n) *t = 0;
    if (!erkenne()) return RD_ERR_NOTFOUND;
    if (n > 24) { WORD k = strlen(name); _fmemcpy(t, name, k); t += k; *t++ = ' ';
        k = spk >> 10; if (k) { *t++ = (char)('0' + k); _fmemcpy(t, " MB", 4); } else _fmemcpy(t, "512 KB", 7); }
    return 0;
}
HWB(HB_GRAFIK, HE_SICHER, HF_386, "S3 Trio32, Trio64", "System", "Karte", "S3.DRV", k_pruefe, HV_VGA, 0, 0)
