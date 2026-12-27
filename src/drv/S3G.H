/* S3G.H - gemeinsamer Teil der S3-Kartentreiber S3.C (805 bis Trio) und S3V.C (ViRGE), 22.12.2026 (docs/S3.md).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Entsperren, Erkennung, Modi ueber das VESA-BIOS, Zeiger in Hardware. Der Treiber liefert chipart() (Name, Kennzeichen)
 * und bankreg() (Bank umschalten) und legt vorher MODI fest (Anzahl Modi aus vn[]: 6 = nur 8 und 16 Bit).
 * Treiber laufen mit SS != DS (-zu): alles, was als Zeiger weitergeht, ist static; BIOS nur ueber pragma aux. */
#include <i86.h>
#include <conio.h>
#include <string.h>
#include "RD2DRV.H"
#include "HWB.H"
#pragma intrinsic(inp, outp, inpw, outpw)

#define CRT 0x3D4
WORD vbe(WORD ax, WORD cx, void *p);              /* ES:DI = ds:p */
#pragma aux vbe = "push ds" "pop es" "push bp" "int 10h" "pop bp" parm [ax] [cx] [di] value [ax] modify [bx dx si es]
WORD vmode(WORD bx);
#pragma aux vmode = "mov ax,4F02h" "push bp" "int 10h" "pop bp" parm [bx] value [ax] modify [cx dx si di es]
WORD vga(void);
#pragma aux vga = "mov ax,1A00h" "push bp" "int 10h" "pop bp" "xor ah,ah" value [ax] modify [bx cx dx si di es]

static BYTE vb[256];                               /* VBE-Infoblock, Modusinfo */
static BYTE tot, pb, akt;                          /* tot: Zeitgrenze abgelaufen; pb: Bytes je Punkt; akt: eingestellte Bank */
static WORD spk, breite, unge;                     /* spk: Bildspeicher in KB; unge: KI_UNGEPRUEFT oder 0 */
static const char *name;
#define NALT 10
static BYTE alt[NALT]; static const BYTE altr[NALT] = { 0x31, 0x35, 0x40, 0x50, 0x51, 0x53, 0x55, 0x58, 0x59, 0x5A }; static BYTE altda;

static BYTE cr(BYTE i) { outp(CRT, i); return (BYTE)inp(CRT + 1); }
static void cw(BYTE i, BYTE v) { outpw(CRT, i | (WORD)v << 8); }   /* Index und Wert in einem Zugriff: sicher gegen den Maus-Interrupt */
static void auf(void) { cw(0x38, 0x48); cw(0x39, 0xA5); }          /* S3-Register entsperren */
static BYTE chipart(BYTE c30, BYTE c2d, BYTE c2e);  /* 1 = gehoert zu diesem Treiber: setzt name, unge, spk */
static void bankreg(BYTE n);

WORD pciw(WORD bx, WORD reg);                     /* Konfigurationswort: BX Bus/Geraet, DI Register; 0xFFFF = nichts */
#pragma aux pciw = "mov ax,0B109h" "int 1Ah" "jnc g" "mov cx,0FFFFh" "g:" parm [bx] [di] value [cx] modify [ax bx dx si di]
WORD pcida(void);                                 /* 1 = PCI-BIOS vorhanden */
#pragma aux pcida = "mov ax,0B101h" "int 1Ah" "jc n" "or ah,ah" "jnz n" "cmp dx,4350h" "jnz n" "mov ax,1" "jmp short e" "n: xor ax,ax" "e:" value [ax] modify [bx cx dx si di]
static BYTE fremd(void)                           /* 1 = PCI-Rechner, dessen Grafikkarten alle von anderen Herstellern sind */
{
    WORD x, k; BYTE da = 0;
    if (!pcida()) return 0;
    for (x = 0; x < 0x300; x += 8) {              /* Bus 0 bis 2 */
        if ((k = pciw(x, 0)) == 0xFFFF) continue;
        if (k == 0x5333) return 0;
        k = pciw(x, 10); if (k == 0x0300 || k == 0x0001) da = 1;
    }
    return da;                                    /* keine Grafikkarte am PCI: VLB oder ISA, dann entscheidet CR38 */
}
WORD aus_(void);
#pragma aux aus_ = "pushf" "pop ax" "cli" value [ax]
void an_(WORD f);
#pragma aux an_ = "push ax" "popf" parm [ax]

/* ---- Erkennung ------------------------------------------------------------------------------------------------- */
static WORD erkenne(void)
{
    BYTE i, a35, a38, a39, z, ok = 0; WORD f;
    if (vga() != 0x1A || !(inp(0x3CC) & 1)) return 0;            /* VGA, Farbregister bei 3D4h */
    if (vbe(0x4F00, 0, vb) != 0x004F || fremd()) return 0;       /* die Modi kommen aus dem VESA-BIOS; an fremden Karten nichts schreiben */
    f = aus_();                                                  /* CR35 schaltet die Bank: kein Zeiger dazwischen */
    i = (BYTE)inp(CRT);
    a38 = cr(0x38); a39 = cr(0x39);
    cw(0x38, 0); a35 = cr(0x35);                                 /* gesperrt: CR35 (untere 4 Bit: Bank) nicht aenderbar, entsperrt schon */
    cw(0x35, a35 ^ 0x0F); z = cr(0x35);
    if (z == a35) {
        cw(0x38, 0x48); a35 = cr(0x35); cw(0x35, a35 ^ 0x0F); z = cr(0x35); cw(0x35, a35);
        ok = (BYTE)(((z ^ a35) & 0x0F) == 0x0F);
    } else cw(0x35, a35);
    if (ok) {
        cw(0x39, 0xA5); name = 0; unge = 0; spk = 0; z = cr(0x30);
        ok = (BYTE)(chipart(z, cr(0x2D), cr(0x2E)) && name && spk);
    }
    cw(0x39, a39); cw(0x38, a38);
    outp(CRT, i); an_(f);
    if (ok && *(WORD *)(vb + 4) >= 0x0102) {
        WORD v = *(WORD *)(vb + 18);                             /* Bildspeicher laut BIOS (64 KB): der kleinere Wert gilt */
        if (v && v < 1024 && v * 64 < spk) spk = v * 64;
    }
    return ok;
}
static WORD speicher(void) { static const WORD mb[8] = { 4096, 0, 3072, 8192, 2048, 6144, 1024, 512 }; return mb[cr(0x36) >> 5]; }
static WORD RDEXPORT k_init(WORD param) { (void)param; return erkenne() ? 0 : RD_ERR_NOTSUP; }
static void RDEXPORT k_done(void) { }
/* PCI: Adresse des Bildspeichers aus dem Konfigurationsraum (INT 1Ah B1h), 0 = kein PCI (VLB, ISA) */
static DWORD bilda(void)
{
    WORD b, d;
    if (!pcida()) return 0;
    for (b = 0; b < 3; b++) for (d = 0; d < 32; d++) {
        WORD x = b << 8 | d << 3;
        if (pciw(x, 0) == 0x5333 && pciw(x, 10) == 0x0300 && !(pciw(x, 16) & 1)) return (DWORD)(pciw(x, 18) & 0xFF80) << 16;
    }
    return 0;
}
/* Fenster des linearen Bildspeichers: CR59/5A Adresse, CR58 Groesse (3 = 4 MB) und Bit 4 an. Wer es benutzt, prueft nach (RDVOLL) */
static DWORD RDEXPORT k_linear(void)
{
    DWORD a = bilda();
    if (!a) return 0;
    auf();
    cw(0x59, (BYTE)(a >> 24)); cw(0x5A, (BYTE)(a >> 16));
    cw(0x58, (cr(0x58) & 0xFC) | 0x10 | (spk >= 4096 ? 3 : spk >= 2048 ? 2 : 1));
    return a;
}
static void RDEXPORT k_info(KARTEINFO FAR *ki)
{
    _fmemset(ki, 0, sizeof *ki);
    if (name) _fmemcpy(ki->chip, name, strlen(name) + 1);
    ki->speicher = (DWORD)spk << 10; ki->flags = unge; ki->fbphys = bilda();
}
static WORD RDEXPORT k_pruefe(char FAR *t, WORD n)
{
    if (n) *t = 0;
    if (!erkenne()) return RD_ERR_NOTFOUND;
    if (n > 24) { WORD k = strlen(name); _fmemcpy(t, name, k); t += k; *t++ = ' ';
        k = (spk + 128) >> 10; if (k) {   /* das BIOS zieht oft 64 KB ab */ *t++ = (char)('0' + k); _fmemcpy(t, " MB", 4); } else _fmemcpy(t, "512 KB", 7); }
    return 0;
}

/* ---- Modi: VBE-Nummern, Zeilenlaenge und Farblage aus dem BIOS ------------------------------------------------------ */
#ifndef TIEF3                                      /* dritte Farbtiefe: 32, bei ViRGE 15 (1555: das einzige 16-Bit-Format ihrer 3D-Einheit) */
#define TIEF3 32
#endif
#if TIEF3 == 15
static const WORD vn[9] = { 0x101, 0x103, 0x105, 0x111, 0x114, 0x117, 0x110, 0x113, 0x116 };
#else
static const WORD vn[9] = { 0x101, 0x103, 0x105, 0x111, 0x114, 0x117, 0x112, 0x115, 0x118 };
#endif
static KMODE mi;                                   /* zuletzt gelesener bzw. gesetzter Modus */
static BYTE lies(WORD i)                           /* Modus i -> mi */
{
    static const WORD bx[3] = { 640, 800, 1024 }, hy[3] = { 480, 600, 768 };
    WORD b = i < 3 ? 8 : i < 6 ? 16 : TIEF3;
    memset(vb, 0, sizeof vb);
    if (vbe(0x4F01, vn[i], vb) != 0x004F || !(vb[0] & 1)) return 0;
    mi.w = bx[i % 3]; mi.h = hy[i % 3]; mi.bpp = b; mi.zeile = mi.w * ((b + 7) / 8); mi.nr = i;
    if (*(WORD *)(vb + 18) != mi.w || *(WORD *)(vb + 20) != mi.h || (vb[25] != b && !(b == 15 && vb[25] == 16)) || *(WORD *)(vb + 16) != mi.zeile) return 0;   /* anderes Format (24 Bit, 1555) oder andere Zeilenlaenge */
    mi.rpos = mi.rbit = mi.gpos = mi.gbit = mi.bpos = mi.bbit = 0;
    if (b == 16) { mi.rpos = 11; mi.rbit = 5; mi.gpos = 5; mi.gbit = 6; mi.bbit = 5; }
    if (b == 15) { mi.rpos = 10; mi.rbit = 5; mi.gpos = 5; mi.gbit = 5; mi.bbit = 5; }
    if (b == 32) { mi.rpos = 16; mi.rbit = 8; mi.gpos = 8; mi.gbit = 8; mi.bbit = 8; }
    if (b == 15 && vb[33] != 5) return 0;
    if (b > 8 && vb[31] && (vb[31] != mi.rbit || vb[32] != mi.rpos || vb[33] != mi.gbit || vb[34] != mi.gpos || vb[36] != 0)) return 0;
    return (BYTE)((DWORD)mi.zeile * mi.h + 1024 <= (DWORD)spk << 10);   /* 1 KB fuer den Zeiger */
}
static WORD RDEXPORT k_modes(KMODE FAR *m, WORD max)
{
    static KMODE s; WORD i, n = 0;
    s = mi;                                        /* auch waehrend der Treiber laeuft (Hardwareverwaltung) */
    for (i = 0; i < MODI && n < max; i++) if (lies(i)) m[n++] = mi;
    mi = s;
    return n;
}

/* ---- Zeiger in Hardware: 64x64, Form im letzten KB des Bildspeichers, je 16 Punkte ein Wort UND, ein Wort XOR ------------- */
static void RDEXPORT k_zform(WORD w, WORD h, const BYTE FAR *und, const BYTE FAR *xor_)
{
    static BYTE f[16]; WORD r, i, nb = (w + 7) >> 3, kb = spk - 1; BYTE i0 = (BYTE)inp(CRT); BYTE __far *p;
    BYTE hell = (BYTE)(pb == 1 ? 0x0F : 0xFF);
    cw(0x45, cr(0x45) & 0xFE);
    bankreg((BYTE)(kb >> 6)); p = (BYTE __far *)MK_FP(0xA000, (kb & 63) << 10);
    for (r = 0; r < 64; r++, p += 16) {
        for (i = 0; i < 16; i++) f[i] = (BYTE)((i & 2) ? 0 : 0xFF);   /* durchsichtig: UND 1, XOR 0 */
        if (r < h) for (i = 0; i < nb && i < 8; i++) { WORD o = (i & ~1) * 2 + (i & 1); f[o] = und[r * nb + i]; f[o + 2] = xor_[r * nb + i]; }
        _fmemcpy(p, f, 16);
    }
    bankreg(akt);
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


/* Modus setzen: gemeinsamer Anfang (danach richtet der Treiber den Chip ein) und Ende */
static WORD setzen(WORD nr)
{
    WORD i;
    if (nr >= MODI || !lies(nr)) return RD_ERR_NOTSUP;
    auf();
    if (!altda) { for (i = 0; i < NALT; i++) alt[i] = cr(altr[i]); altda = 1; }
    if (vmode(vn[nr]) != 0x004F) return RD_ERR_NOTSUP;
    pb = (BYTE)((mi.bpp + 7) / 8); breite = mi.w; akt = 0;
    auf();
    cw(0x31, cr(0x31) | 0x09);                     /* Baenke an, Bildspeicher ueber 256 KB */
    cw(0x45, cr(0x45) & 0xF2);                     /* Zeiger aus */
    return 0;
}
static void zurueck(void)                          /* RDFB schaltet danach mit INT 10h den Textmodus ein */
{
    WORD i;
    auf();
    cw(0x45, cr(0x45) & 0xFE); bankreg(0);
    if (altda) for (i = 0; i < NALT; i++) cw(altr[i], alt[i]);
}
static void RDEXPORT k_bank(WORD n) { akt = (BYTE)n; bankreg(akt); }
#define TAKT (*(volatile WORD FAR *)MK_FP(0x40, 0x6C))
