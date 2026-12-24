/* S3.C - Kartentreiber (Fassung 2) fuer S3-Karten mit 2D-Einheit der 8514-Art, 22.12.2026 (docs/S3.md, docs/TREIBER2.md).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 *   86C801/805, 86C928, Vision864/868/964/968, Trio32/64/64V+/64UV+/64V2, Aurora64V+. ViRGE: S3V.C.
 * Modus ueber das VESA-BIOS der Karte, 2D-Einheit ueber Ports. Bank: ab 864 CR6A, davor CR35 und CR51.
 * Bedeutung der Register nach X.Org xf86-video-s3 0.7.0 (s3_reg.h, s3_accel.c, s3_cursor.c, s3_driver.c; MIT/X11), Linux
 * s3fb.c und den Nachbildungen in DOSBox 0.74-3 und DOSBox-X (vga_s3.cpp, vga_xga.cpp, vga_draw.cpp; GPL-2.0); kein Code
 * uebernommen. Geprueft nur in diesen Nachbildungen (test/s3.sh), nie auf echter Karte. Was dort fehlt (805, UV+, V2, Aurora),
 * meldet KI_UNGEPRUEFT: RDFB nimmt den Chip dann nur mit [System] Beschleunigung=2.
 * Jede Warteschleife hat eine Grenze (BIOS-Takt und Zaehler). Laeuft sie ab, tut der Treiber nichts mehr (tot), warte()
 * meldet es, und RDFB zeichnet in Software weiter. */
#define MODI 9
#include "S3G.H"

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
void aus(const WORD FAR *q, WORD n);              /* n Woerter an die 2D-Einheit; Paar [dx si]: Segment in DX ([ax si] legt es nach SI) */
#pragma aux aus = "push ds" "mov ds,dx" "mov dx,0E2E8h" "cld" "rep outsw" "pop ds" parm [dx si] [cx] modify [si cx dx]


static BYTE alte;                                  /* 801/805/928: Bank ueber CR35 und CR51 */
static BYTE zok, nur8;                             /* Zeiger im Chip brauchbar; 2D-Einheit nur mit 256 Farben */
static BYTE s35, s51;

static BYTE chipart(BYTE c30, BYTE c2d, BYTE c2e)
{
    alte = nur8 = 0; zok = 1;
    if ((c30 & 0xF0) == 0xE0 || ((c30 & 0xE0) == 0xC0 && c2d == 0x88)) {   /* mit Kennung in CR2D/CR2E */
        if (c2d == 0x89) { if (c2e == 0x01) { name = "S3 Trio64V2"; unge = KI_UNGEPRUEFT; } }
        else if (c2d == 0x88) switch (c2e) {
        case 0x10: name = "S3 Trio32"; break;
        case 0x11: name = (cr(0x2F) & 0x40) ? "S3 Trio64V+" : "S3 Trio64"; break;
        case 0x12: name = "S3 Aurora64V+"; unge = KI_UNGEPRUEFT; break;
        case 0x14: name = "S3 Trio64UV+"; unge = KI_UNGEPRUEFT; break;
        case 0x80: case 0x81: name = "S3 Vision868"; break;
        case 0xC0: case 0xC1: name = "S3 Vision864"; break;
        case 0xD0: case 0xD1: case 0xD2: case 0xD3: name = "S3 Vision964"; zok = 0; break;   /* VRAM: der DAC liest am Chip vorbei */
        case 0xF0: case 0xF1: case 0xF2: case 0xF3: name = "S3 Vision968"; zok = 0; break;
        }
    } else switch (c30 & 0xF0) {
    case 0xC0: name = "S3 Vision864"; break;
    case 0xD0: name = "S3 Vision964"; zok = 0; break;
    case 0x90: case 0xB0: name = "S3 86C928"; alte = 1; zok = 0; break;
    case 0xA0: name = "S3 86C801/805"; alte = 1; zok = 0; nur8 = 1; unge = KI_UNGEPRUEFT; break;
    }
    spk = speicher();
    return (BYTE)(name != 0);
}
static void bankreg(BYTE n)
{
    if (alte) { cw(0x35, s35 | (n & 0x0F)); cw(0x51, s51 | ((n >> 2) & 0x0C)); }
    else cw(0x6A, n);
}

/* ---- Warten ---------------------------------------------------------------------------------------------------- */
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
    s35 = (BYTE)(cr(0x35) & 0xF0); s51 = (BYTE)(cr(0x51) & 0xF3);
    cw(0x35, s35); cw(0x51, s51); bankreg(akt);    /* alte Bankbits 0 */
    if (!alte) cw(0x58, cr(0x58) & ~0x10);         /* linearer Bildspeicher aus, sonst ist Fenster A tot */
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
#define FVERGL   0xB2E8                            /* Farbe, die beim Kopieren wegbleibt (MULTI E100h) */
#define KF2D (KF_FUELL | KF_MUSTER | KF_KOPIE | KF_EXPAND | KF_ROP | KF_DURCH)
static KARTE tab;
static WORD RDEXPORT k_setmode(WORD nr)
{
    WORD e = setzen(nr);
    if (e) return e;
    einrichten();
    tab.kf = (nur8 && pb > 1 ? 0 : KF2D) | (zok ? KF_ZEIGER : 0);
    return 0;
}
static void RDEXPORT k_textmode(void)
{
    warten(0x0200); auf(); cw(0x40, cr(0x40) | 0x01);   /* 4AE8h geht nur, solange CR40 die Register freigibt: erst abschalten, dann sperren (echte Karte 23.12.2026: Streifenbild) */
    outpw(ADVFUNC, 0); if (!alte) cw(0x66, cr(0x66) & ~0x01);
    zurueck();
}
static void RDEXPORT k_neu(void) { einrichten(); }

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
static void RDEXPORT k_durch(short sx, short sy, short w, short h, short dx, short dy, DWORD f)   /* Vergleich mit der Quelle; danach wieder aus */
{
    if (w <= 0 || h <= 0 || PLATZ(7)) return;
    outpw(MULTI, 0xA000); outpw(FRGDMIX, 0x67); outpw(MULTI, 0xE100); farbe(FVERGL, f);
    outpw(DEST_X, dx); outpw(DEST_Y, dy);
    rechteck(sx, sy, w, h, C_KOPIE | 0xA0);
    if (!PLATZ(1)) outpw(MULTI, 0xE000);
}
/* 1 Bit je Punkt von der CPU: Farben und Verknuepfung setzen, Rechteck beginnen. ROP_MASK: Nullen lassen das Bild stehen */
static BYTE anfang(short x, short y, short w, short h, DWORD fg, DWORD bg, WORD rop)
{
    if (PLATZ(7)) return 1;
    outpw(MULTI, 0xA080);
    outpw(FRGDMIX, 0x20 | mix(rop)); outpw(BKGDMIX, rop == ROP_MASK ? 5 : mix(rop));   /* Nullen lassen das Bild stehen: XOR mit 0 (Vision968 kann "Ziel" hier nicht) */
    farbe(FRGD, fg); farbe(BKGD, rop == ROP_MASK ? 0 : bg);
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

static KARTE tab = {
    { { 'R', 'D', 'R', 'V' }, DRV_KARTE, 0x0200, sizeof(KARTE), "S3 805 bis Trio", k_init, k_done },
    k_info, k_modes, k_setmode, k_textmode, k_neu,
    0xA000, 64, k_bank,
    KF2D,
    k_warte, k_fuell, k_muster, k_kopie, k_expand, 0,
    64, k_zform, k_zlage, k_zan, 0, k_durch, k_linear
};
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
/* PCI-Kennungen; der Teststand gilt je Chip (docs/S3.md) */
HWK_ANF(11)
    HWK_PCI(0x5333, 0x88B0, HT_EMULATOR), HWK_PCI(0x5333, 0x88C0, HT_EMULATOR), HWK_PCI(0x5333, 0x88C1, HT_EMULATOR),
    HWK_PCI(0x5333, 0x8880, HT_EMULATOR), HWK_PCI(0x5333, 0x88D0, HT_EMULATOR), HWK_PCI(0x5333, 0x88D1, HT_EMULATOR),
    HWK_PCI(0x5333, 0x88F0, HT_EMULATOR), HWK_PCI(0x5333, 0x8811, HT_HARDWARE), HWK_PCI(0x5333, 0x8812, HT_UNGEPRUEFT),
    HWK_PCI(0x5333, 0x8814, HT_UNGEPRUEFT), HWK_PCI(0x5333, 0x8901, HT_UNGEPRUEFT)
HWK_ENDE
HWB3(HB_GRAFIK, HE_SICHER, HF_386, "S3 805, 928, Vision, Trio", "System", "Karte", "S3.DRV", k_pruefe, HV_VGA, 0, 0)
