/* S3V.C - Kartentreiber (Fassung 2) fuer S3 ViRGE und Trio3D, 22.12.2026 (docs/S3.md, docs/TREIBER2.md).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Eigene 2D-Einheit, nur ueber MMIO: 64-KB-Fenster bei A000h, eingeschaltet mit CR53 Bit 4 (Art der Trio64). Es liegt an der
 * Stelle des Bildspeicherfensters und ist deshalb nur waehrend eines Auftrags an (mm/bs). Register immer als DWORD schreiben.
 * 8, 15 und 16 Bit (15: fuer 3D im Fenster, sdk/RD3DS3.C); 32 Bit kann die 2D-Einheit nicht, 24 Bit kann RDFB nicht.
 * Bedeutung der Register nach X.Org xf86-video-s3virge 1.11.1 (regs3v.h, s3v_accel.c, s3v_driver.c; MIT/X11) und der
 * Nachbildung in DOSBox-X (vga_xga.cpp, vga_memory.cpp; GPL-2.0); kein Code uebernommen. Geprueft nur in DOSBox-X (ViRGE und
 * ViRGE/VX), nie auf echter Karte. Ob echte ViRGE die 2D-Register im Fenster bei A000h zeigen, ist offen: zeigen sie sie
 * nicht, merkt es der Selbsttest in RDFB und zeichnet in Software. */
#define MODI 9
#define TIEF3 15
#include "S3G.H"

#define SRC_BASE  0xA4D4
#define DST_BASE  0xA4D8
#define STRIDE    0xA4E4                           /* Ziel oben, Quelle unten */
#define PAT0      0xA4E8                           /* 8x8 Bit, Zeile 0 im untersten Byte */
#define PAT1      0xA4EC
#define PAT_BG    0xA4F0
#define PAT_FG    0xA4F4
#define SRC_BG    0xA4F8
#define SRC_FG    0xA4FC
#define BEFEHL    0xA500                           /* Schreiben startet (ohne Bit 0) */
#define GROESSE   0xA504                           /* Breite - 1 oben, Hoehe unten */
#define SRC_XY    0xA508                           /* x oben, y unten */
#define DST_XY    0xA50C
#define STATUS    0x8504                           /* Bits 8-12 freie Eintraege, 13 fertig */
#define C_AUF     0x06000020UL                     /* x und y aufwaerts, zeichnen */
#define C_MONO    0x00000100UL                     /* Muster 1 Bit */
#define C_CPU     0x000008C0UL                     /* Quelle 1 Bit von der CPU, Zeilen auf DWORD */
#define MAXB      128                              /* Bytes je Zeile bei 1024 Punkten */
#define ROP(r)    ((DWORD)(r) << 17)

void mw(WORD o, DWORD v);                          /* MMIO-Register, ein Zugriff mit 32 Bit */
#pragma aux mw = ".386" "push es" "mov cx,0A000h" "mov es,cx" "shl edx,16" "mov dx,ax" "mov es:[di],edx" "pop es" parm [di] [dx ax] modify [cx dx]
void md(const BYTE FAR *q, WORD n);                /* n DWORDs an den Datenbereich (ab A000:0000) */
#pragma aux md = ".386" "push ds" "push es" "mov ds,dx" "mov ax,0A000h" "mov es,ax" "xor di,di" "cld" "rep movsd" "pop es" "pop ds" parm [dx si] [cx] modify [ax cx si di]
#define ST (*(volatile WORD FAR *)MK_FP(0xA000, STATUS))

static BYTE vx, ohne, fehler, s53;                 /* vx: ViRGE/VX; ohne: Teile, die der Chip nicht richtig kann; fehler: Breitenfehler beim Kopieren */
static KARTE tab;

static BYTE chipart(BYTE c30, BYTE c2d, BYTE c2e)
{
    BYTE m = cr(0x36);
    vx = ohne = fehler = 0;
    if ((c30 & 0xF0) != 0xE0) return 0;
    spk = speicher();
    switch ((WORD)c2d << 8 | c2e) {
    case 0x5631: name = "S3 ViRGE"; fehler = 1; break;
    case 0x883D: name = "S3 ViRGE/VX"; fehler = vx = 1; spk = 2048 * (((m >> 5) & 3) + 1); break;
    case 0x8A01: name = "S3 ViRGE/DX,GX"; unge = KI_UNGEPRUEFT; break;
    case 0x8A10: name = "S3 ViRGE/GX2"; unge = KI_UNGEPRUEFT; ohne = KF_EXPAND; spk = (m >> 6) == 1 ? 4096 : 2048; break;   /* haengt bei 1-Bit-Ausgabe (X.Org) */
    case 0x8C01: case 0x8C02: case 0x8C03: name = "S3 ViRGE/MX"; unge = KI_UNGEPRUEFT; spk = (m >> 6) == 1 ? 4096 : 2048; break;
    case 0x8904: name = "S3 Trio3D"; unge = KI_UNGEPRUEFT; ohne = KF_FUELL; spk = (m >> 5) < 3 ? 4096 : 2048; break;
    case 0x8A13: name = "S3 Trio3D/2X"; unge = KI_UNGEPRUEFT; ohne = KF_FUELL; spk = (m >> 5) < 3 ? 4096 : 2048; break;
    }
    return (BYTE)(name != 0);
}
static void bankreg(BYTE n) { cw(0x6A, n); }

/* ---- MMIO und Warten ---------------------------------------------------------------------------------------------- */
static void mm(void) { cw(0x53, s53 | 0x10); }     /* Register statt Bildspeicher bei A000h */
static void bs(void) { cw(0x53, s53); }
static BYTE frei(BYTE n) { WORD s = ST; return (BYTE)(n ? ((s >> 8) & 0x1F) >= n : (s & 0x2000) != 0); }
static BYTE warten(BYTE n)                         /* n freie Eintraege, 0 = fertig; MMIO ist an; 1 = Zeitgrenze (gut 0,5 s) */
{
    WORD t; DWORD k; BYTE r = (BYTE)(vx ? 0x63 : 0x66), v;
    if (tot) return 1;
    if (frei(n)) return 0;
    t = TAKT;
    for (k = 0; k < 2000000UL; k++) {              /* Zaehler: auch bei gesperrten Interrupts */
        if (frei(n)) return 0;
        if ((WORD)(TAKT - t) > 10) break;
    }
    tot = 1;
    v = cr(r); cw(r, v | 2); for (k = 0; k < 1000; k++) inp(0x80); cw(r, v & ~2);   /* 2D-Einheit zuruecksetzen */
    return 1;
}
static WORD RDEXPORT k_warte(void) { BYTE r; mm(); r = warten(0); bs(); return r; }

/* ---- Modus ------------------------------------------------------------------------------------------------------ */
static void einrichten(void)
{
    BYTE r = (BYTE)(vx ? 0x63 : 0x66);
    auf();
    cw(0x35, cr(0x35) & 0xF0); cw(0x51, cr(0x51) & 0xF3); bankreg(akt);
    s53 = (BYTE)((cr(0x53) & ~0x30) | 0x08);       /* Bit 3: Register zusaetzlich ueber dem linearen Bildspeicher, RD3D braucht sie dort */
                  /* Bit 5 = 0: Fenster bei A000h, nicht B800h */
    cw(0x40, cr(0x40) | 0x01);
    cw(r, cr(r) | 0x01);                           /* erweiterte Funktionen an */
    tot = 0;
    k_warte();
}
static WORD RDEXPORT k_setmode(WORD nr)
{
    WORD e = setzen(nr);
    if (e) return e;
    einrichten();
    tab.kf = (KF_FUELL | KF_MUSTER | KF_KOPIE | KF_EXPAND | KF_ROP | KF_ZEIGER) & ~(WORD)ohne;
    return 0;
}
static void RDEXPORT k_textmode(void) { k_warte(); zurueck(); }
static void RDEXPORT k_neu(void) { einrichten(); }

/* ---- 2D-Einheit -------------------------------------------------------------------------------------------------- */
static DWORD xy(WORD a, WORD b) { return (DWORD)a << 16 | b; }
/* y hoechstens 2047: weiter unten (Ablage) die Basis verschieben. y0 = oberste Zeile; liefert die Zeile ab der Basis.
   Die Basis braucht nur ein Vielfaches von 8, das ist jede Zeile. */
static WORD basis(WORD reg, WORD y0)
{
    if (y0 < 1024) { mw(reg, 0); return y0; }
    mw(reg, (DWORD)y0 * mi.zeile); return 0;
}
static void start(DWORD c) { mw(BEFEHL, c | (pb == 2 ? 4 : 0)); }
static void flaeche(short x0, short y0, short x1, short y1, DWORD m0, DWORD m1, DWORD fg, DWORD bg, WORD rop)
{
    if (x1 < x0 || y1 < y0) return;
    mm();
    if (!warten(9)) {
        y1 -= y0; y0 = basis(DST_BASE, y0);
        mw(STRIDE, xy(mi.zeile, mi.zeile));
        mw(PAT0, m0); mw(PAT1, m1); mw(PAT_FG, fg); mw(PAT_BG, bg);
        mw(GROESSE, xy(x1 - x0, y1 + 1)); mw(DST_XY, xy(x0, y0));
        if (!warten(1)) start(C_AUF | C_MONO | ROP(rop == ROP_XOR ? 0x5A : 0xF0));   /* Muster XOR Ziel, Muster */
    }
    bs();
}
static void RDEXPORT k_expand(short x, short y, short w, short h, const BYTE FAR *b, WORD bpr, DWORD fg, DWORD bg, WORD rop);
static BYTE eins[MAXB];                            /* eine Zeile Einsen */
static void RDEXPORT k_fuell(short x0, short y0, short x1, short y1, DWORD f, WORD rop)
{
    if (rop == ROP_OR || rop == ROP_AND) {         /* selten; Muster ODER/UND Ziel (FAh, A0h) kann DOSBox-X 2026.01.02 nicht, so ist es pruefbar */
        memset(eins, 0xFF, sizeof eins); k_expand(x0, y0, x1 - x0 + 1, y1 - y0 + 1, eins, 0, f, f, rop); return;
    }
    flaeche(x0, y0, x1, y1, 0xFFFFFFFFUL, 0xFFFFFFFFUL, f, f, rop);
}
static void RDEXPORT k_muster(short x0, short y0, short x1, short y1, const BYTE FAR *m8, DWORD fg, DWORD bg, WORD rop)
{
    flaeche(x0, y0, x1, y1, *(const DWORD FAR *)m8, *(const DWORD FAR *)(m8 + 4), fg, bg, rop);   /* liegt am Schirm fest wie bei RD2 */
}
static void kopie1(short sx, short sy, short w, short h, short dx, short dy)
{
    DWORD c = 0x20 | ROP(0xCC); WORD ys, yd;
    if (warten(8)) return;
    ys = basis(SRC_BASE, sy); yd = basis(DST_BASE, dy);
    if (sx >= dx) c |= 0x02000000UL; else { sx += w - 1; dx += w - 1; }   /* Ueberlappung: rueckwaerts ab der Ecke unten rechts */
    if (sy >= dy) c |= 0x04000000UL; else { ys += h - 1; yd += h - 1; }
    mw(STRIDE, xy(mi.zeile, mi.zeile)); mw(GROESSE, xy(w - 1, h));
    mw(SRC_XY, xy(sx, ys)); mw(DST_XY, xy(dx, yd));
    start(c);
}
static void RDEXPORT k_kopie(short sx, short sy, short w, short h, short dx, short dy)
{
    short a = pb == 1 ? 51 : 26, b = pb == 1 ? 64 : 32;
    if (w <= 0 || h <= 0) return;
    mm();
    if (fehler && w >= a && w <= b) {              /* ViRGE und VX: diese Breiten kopieren sie falsch (X.Org); in zwei Streifen, bei Ueberlappung in der richtigen Folge */
        a = w >> 1;
        if (sx >= dx) { kopie1(sx, sy, a, h, dx, dy); kopie1(sx + a, sy, w - a, h, dx + a, dy); }
        else { kopie1(sx + a, sy, w - a, h, dx + a, dy); kopie1(sx, sy, a, h, dx, dy); }
    } else kopie1(sx, sy, w, h, dx, dy);
    bs();
}
/* 1 Bit je Punkt von der CPU. Durchsichtig (ROP_MASK) nicht ueber das Bit des Chips, das ist auf allen fehlerhaft (X.Org),
   sondern: Quelle 1 oder 0, Muster = Farbe, ROP E2h (Quelle ? Muster : Ziel) */
static void RDEXPORT k_expand(short x, short y, short w, short h, const BYTE FAR *b, WORD bpr, DWORD fg, DWORD bg, WORD rop)
{
    static DWORD rest; WORD nb = (WORD)(w + 7) >> 3; DWORD c = C_AUF | C_CPU;
    if (w <= 0 || h <= 0) return;
    mm();
    if (warten(8)) { bs(); return; }
    if (rop == ROP_MASK) { mw(PAT0, 0xFFFFFFFFUL); mw(PAT1, 0xFFFFFFFFUL); mw(PAT_FG, fg); fg = 0xFFFFFFFFUL; bg = 0; c |= C_MONO | ROP(0xE2); }
    else c |= ROP(rop == ROP_OR ? 0xEE : rop == ROP_AND ? 0x88 : rop == ROP_XOR ? 0x66 : 0xCC);
    mw(SRC_FG, fg); mw(SRC_BG, bg); mw(STRIDE, xy(mi.zeile, mi.zeile));
    if (!warten(4)) {
        y = basis(DST_BASE, y);
        mw(GROESSE, xy(w - 1, h)); mw(DST_XY, xy(x, y));
        start(c);
        for (; h > 0; h--, b += bpr) {             /* jede Zeile auf DWORD aufgefuellt */
            WORD k = nb & 3;
            if (warten(8)) break;
            if (nb > 3) md(b, nb >> 2);
            if (k) { rest = 0; _fmemcpy(&rest, b + (nb & ~3), k); md((const BYTE FAR *)&rest, 1); }
        }
    }
    bs();
}

static KARTE tab = {
    { { 'R', 'D', 'R', 'V' }, DRV_KARTE, 0x0200, sizeof(KARTE), "S3 ViRGE", k_init, k_done },
    k_info, k_modes, k_setmode, k_textmode, k_neu,
    0xA000, 64, k_bank,
    0,
    k_warte, k_fuell, k_muster, k_kopie, k_expand, 0,
    64, k_zform, k_zlage, k_zan, 0, 0, k_linear
};
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
/* PCI-Kennungen; der Teststand gilt je Chip (docs/S3.md) */
HWK_ANF(9)
    HWK_PCI(0x5333, 0x5631, HT_EMULATOR), HWK_PCI(0x5333, 0x883D, HT_EMULATOR), HWK_PCI(0x5333, 0x8A01, HT_UNGEPRUEFT),
    HWK_PCI(0x5333, 0x8A10, HT_UNGEPRUEFT), HWK_PCI(0x5333, 0x8C01, HT_UNGEPRUEFT), HWK_PCI(0x5333, 0x8C02, HT_UNGEPRUEFT),
    HWK_PCI(0x5333, 0x8C03, HT_UNGEPRUEFT), HWK_PCI(0x5333, 0x8904, HT_UNGEPRUEFT), HWK_PCI(0x5333, 0x8A13, HT_UNGEPRUEFT)
HWK_ENDE
HWB3(HB_GRAFIK, HE_SICHER, HF_386, "S3 ViRGE, Trio3D", "System", "Karte", "S3V.DRV", k_pruefe, HV_VGA, 0, 0)
