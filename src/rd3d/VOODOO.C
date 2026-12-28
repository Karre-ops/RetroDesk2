/* VOODOO.C - RD3D-Treiber VOODOO.3DT fuer 3dfx Voodoo Graphics (SST-1, "Voodoo 1", PCI 121A:0001), docs/RD3D.md Schritt A5, 23.12.2026.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Reine 3D-Karte: Der Monitor haengt an ihr, das Bild der VGA-Karte schleift sie durch. Nur Vollbild, 640x480 oder (4 MB Bildspeicher)
 * 800x600, 16 Bit mit Streuraster, Tiefe 16 Bit, eine Textur je Durchgang, bis 256x256.
 * Register nach dem Datenblatt "SST-1 Graphics Engine" r1.60. Was dort offen ist (Startfolge, Taktgeber, Verzoegerungen), als Fakten aus dem
 * Linux-Treiber sstfb und den Glide-Quellen; kein Code uebernommen. Geprueft in DOSBox-X und auf Karstens Karte (28.12.2026).
 * Sicherheitsnetz: Zeitgrenze bei jedem Warten, Selbsttest beim Oeffnen; bei jedem Programmende (auch Absturz) schaltet RD32.MOD den
 * Monitor zurueck (TB_RUECK). */
#include "RD3DDRV.H"
#include "RD32INT.H"
#include "KARTE.H"

static WORD sel, bdf; static DWORD phys, lin_; static BYTE rev, tot, passinv;   /* Selektor auf 16 MB; Bus/Geraet/Funktion */
static WORD breite, hoehe; static DWORD texmem; static R3BILD *bl;
static R3ZUST zu; static DWORD fbz, txm, tlod; static BYTE per, mal2, nebtab, nebecke, mitalpha, mip; static float nebk; static short vers;   /* vers: LOD-Versatz in Vierteln, wie er im Chip steht */
#define Z(n) zu.w[n]
#define M(o) (*(volatile DWORD __far *)(sel :> (void __near *)(DWORD)(o)))
static DWORD lies32(WORD s, DWORD o);              /* immer ein ganzes Doppelwort: Bytezugriffe (die der Compiler sonst gern daraus macht) kennt die Karte nicht */
#pragma aux lies32 = "push ds" "mov ds, ax" "mov eax, [edx]" "pop ds" parm [ax] [edx] value [eax];
#define L(o) lies32(sel, o)
#define MF(o) (*(volatile float __far *)(sel :> (void __near *)(DWORD)(o)))
#define LFB(x, y) (*(volatile WORD __far *)(sel :> (void __near *)(0x400000UL + (DWORD)(y) * 2048 + (DWORD)(x) * 2)))
enum { STATUS = 0, FBZCOLOR = 0x104, FOGMODE = 0x108, ALPHAMODE = 0x10C, FBZMODE = 0x110, LFBMODE = 0x114, CLIPLR = 0x118, CLIPY = 0x11C, NOPCMD = 0x120, FASTFILL = 0x124, SWAP = 0x128,
    FOGCOLOR = 0x12C, ZACOLOR = 0x130, COLOR1 = 0x148, FOGTABLE = 0x160, INIT4 = 0x200, BACKPORCH = 0x208, DIMENS = 0x20C, INIT0 = 0x210, INIT1 = 0x214, INIT2 = 0x218, INIT3 = 0x21C,
    HSYNC = 0x220, VSYNC = 0x224, CLUT = 0x228, DAC = 0x22C, TEXMODE = 0x300, TLOD = 0x304, TDETAIL = 0x308, TEXBASE = 0x30C, TREX0 = 0x31C, TREX1 = 0x320 };

/* ---- PCI ueber das BIOS, Rueckschaltung bei RD32.MOD hinterlegen --------------------------------------------------------------------- */
static int pcib(DWORD ax, DWORD bx, DWORD cx, DWORD dx, DWORD si, DWORD di, RMR *m)
{
    WORD i; R32 r; for (i = 0; i < sizeof *m; i++) ((BYTE *)m)[i] = 0;
    m->eax = ax; m->ebx = bx; m->ecx = cx; m->edx = dx; m->esi = si; m->edi = di; BSTAPEL(m);
    r.eax = 0x0300; r.ebx = 0x1A; r.ecx = 0; r.edx = 0; r.esi = 0; r.edi = (DWORD)m; rd32_int31(&r);
    return !r.cf && !(m->fl & 1) && !(m->eax & 0xFF00);
}
static DWORD plies(WORD reg) { static RMR m; return pcib(0xB10A, bdf, 0, 0, 0, reg, &m) ? m.ecx : 0xFFFFFFFFUL; }
static void psetz(WORD reg, DWORD w) { static RMR m; pcib(0xB10D, bdf, w, 0, 0, reg, &m); }
#define EIN(n) psetz(0x40, n)                      /* initEnable: 1 = fbiInit schreibbar, 2 = Register-FIFO an, 4 = fbiInit2/3 zeigen den DAC */
static void rueck(WORD n, WORD art, DWORD adr, DWORD wert)   /* Eintrag n: art 1 = PCI-Konfiguration (Geraet << 16 | Register), 2 = Doppelwort an linearer Adresse */
{
    WORD o = (WORD)(TB_RUECK + 4 + n * 10); TW(o) = art; TD(o + 2) = adr; TD(o + 6) = wert;
}
static void ruecklage(int ein)
{
    TW(TB_RUECK) = 0; if (!ein) return;
    rueck(0, 1, (DWORD)bdf << 16 | 0x40, 1); rueck(1, 2, lin_ + INIT0, 0x410UL | (passinv ? 1 : 0)); rueck(2, 1, (DWORD)bdf << 16 | 0x40, 0); TW(TB_RUECK) = 3;
}

/* ---- Protokoll RD3D.LOG im RD2-Ordner: nach jedem Schritt geschlossen, damit es auch einen Haenger uebersteht ------------------------------- */
static BYTE logneu;
static void log_(const char *s, DWORD w)
{
    static char p[96], z[80]; SYSINFO si; WORD i = 0, n = 0; short f; DbgHex(s, w);
    KernInfo(&si); while (si.home[i] && i < 80) { p[i] = si.home[i]; i++; } if (i && p[i - 1] != '\\') p[i++] = '\\'; for (n = 0; (p[i + n] = "RD3D.LOG"[n]) != 0; n++) ;
    for (n = 0; s[n] && n < 60; n++) z[n] = s[n]; z[n++] = ' '; for (i = 0; i < 8; i++) z[n++] = "0123456789ABCDEF"[w >> (28 - 4 * i) & 15]; z[n++] = 13; z[n++] = 10;
    f = logneu ? FileCreate(p, 0) : FileOpen(p, FO_RW); logneu = 0; if (f < 0) return;
    FileSeek(f, 0, 2); FileWrite(f, z, n); FileClose(f);
}

/* ---- Warten --------------------------------------------------------------------------------------------------------------------------------- */
static void lesen0(WORD n) { DWORD s = 0; while (n--) s += L(STATUS); (void)s; }   /* Status lesen haelt den Bus auf, bis Geschriebenes angekommen ist */
static void kurz(WORD us) { while (us--) inb(0x80); }
static int platz(BYTE n)                           /* n freie Eintraege im FIFO; 1 = Zeitgrenze (gut 0,5 s) */
{
    DWORD k; WORD t; if (tot) return 1; if ((L(STATUS) & 63) >= n) return 0;
    for (t = TAKT, k = 0; k < 20000000UL; k++) { if ((L(STATUS) & 63) >= n) return 0; if ((WORD)(TAKT - t) > 10) break; }
    tot = 1; return 1;
}
static int ruhe(void)                              /* alles fertig gezeichnet */
{
    DWORD k; WORD t = TAKT; BYTE n = 0; if (tot) return 1;
    M(NOPCMD) = 0;
    for (k = 0; k < 20000000UL; k++) { if (L(STATUS) & 0x380) n = 0; else if (++n == 3) return 0; if ((WORD)(TAKT - t) > 10) break; }
    tot = 1; return 1;
}
static void ruhe0(void) { DWORD k; WORD t = TAKT; BYTE n = 0; for (k = 0; k < 20000000UL; k++) { if (L(STATUS) & 0x380) n = 0; else if (++n == 3) return; if ((WORD)(TAKT - t) > 4) return; } }   /* waehrend der Startfolge, ohne Befehl */

/* ---- Taktgeber und DAC ------------------------------------------------------------------------------------------------------------------- */
static void dsetz(BYTE r, BYTE w) { M(DAC) = (DWORD)r << 8 | w; ruhe0(); }
static BYTE dlies(BYTE r) { M(DAC) = 0x800UL | (DWORD)r << 8; ruhe0(); return (BYTE)L(INIT2); }
static BYTE verdeckt(BYTE n) { BYTE w = 0; dsetz(0, 0); while (n--) w = dlies(2); return w; }   /* AT&T, TI: wiederholtes Lesen der Maske fuehrt zu den verdeckten Registern */
static BYTE dacart;                                /* 1 = AT&T 20C409 oder TI TVP3409, 2 = ICS 5342 */
static int dacsuche(void)
{
    BYTE i, a, b, c;
    for (i = 0; i < 3; i++) { a = verdeckt(6); b = dlies(2); if ((a == 0x84 || a == 0x97) && b == 9) { dacart = 1; return 1; } }
    for (i = 0; i < 5; i++) {                      /* ICS: feste Vorgaben der Frequenzen 1, 7 und B */
        dsetz(7, 1); a = dlies(5); dlies(5); dsetz(7, 7); b = dlies(5); dlies(5); dsetz(7, 11); c = dlies(5); dlies(5);
        if (a == 0x55 && b == 0x71 && c == 0x79) { dacart = 2; return 1; }
    }
    return 0;
}
static void takt(DWORD khz, BYTE bildtakt)         /* f = 14318 * (m + 2) / ((n + 2) << p) */
{
    DWORD best = 0xFFFFFFFFUL, f, d; BYTE m = 0, n = 0, p = 3, j; WORD i;
    while (p && (khz << p) > 250000UL) p--;
    for (j = 1; j < 32; j++) {
        i = (WORD)(((khz << p) * (j + 2) + 7159) / 14318); if (i < 3 || i > 129) continue;
        f = 14318UL * i / ((DWORD)(j + 2) << p); d = f > khz ? f - khz : khz - f; if (d < best) { best = d; m = (BYTE)(i - 2); n = j; }
    }
    if (dacart == 1) {
        BYTE c0 = verdeckt(5), cc; verdeckt(4); dsetz(2, (BYTE)(c0 & 0xF0 | 0x0B)); kurz(300);   /* Index an, DAC aus */
#define ISETZ(r, w) (dsetz(0, r), dsetz(2, w))
        dsetz(0, 6); cc = dlies(2);
        if (bildtakt) { ISETZ(0x48, m); ISETZ(0x49, (BYTE)(p << 6 | n)); ISETZ(6, (BYTE)(cc & 15 | 0xA0)); } else { ISETZ(0x6C, m); ISETZ(0x6D, (BYTE)(p << 6 | n)); ISETZ(6, (BYTE)(cc & 0xF0 | 0x0B)); }
        kurz(300); ISETZ(1, (BYTE)(c0 & ~9));
    } else {
        BYTE s; dsetz(7, 14); s = dlies(5); dsetz(4, (BYTE)(bildtakt ? 0 : 10)); dsetz(5, m); dsetz(5, (BYTE)(p << 5 | n)); dsetz(4, 14); dsetz(5, (BYTE)(bildtakt ? s & 0xD8 | 0x20 : s & 0xEF)); kurz(300);
    }
}
static void dac16(void) { if (dacart == 1) { BYTE c0 = verdeckt(5); verdeckt(4); dsetz(2, (BYTE)(c0 & 15 | 0x30)); } else dsetz(6, 0x50); }

/* ---- Startfolge ------------------------------------------------------------------------------------------------------------------------------- */
static void durch(int karte) { DWORD w = L(INIT0) & ~1UL; EIN(3); M(INIT0) = w | (DWORD)(karte ? !passinv : passinv); ruhe0(); EIN(2); }   /* wer den Monitor bekommt */
static int start(WORD w, WORD h, BYTE verz, BYTE bank)   /* verz: Verzoegerung zwischen den Chips, falls die Vorgabe nicht passt; bank: Bildspeicher in zwei Baenken (4 MB) */
{
    DWORD i1, i2, i3; WORD i; BYTE ft = (BYTE)(verz ? 10 : rev == 2 ? 5 : 10), tf = (BYTE)(verz ? 15 : rev == 2 ? 5 : 6); int gr = w == 800;
    tot = 0; psetz(0xE0, 0); EIN(1); lesen0(4);
    passinv = (BYTE)((L(INIT3) & 0x1000) && rev > 0);
    i3 = 8UL << 17 | (DWORD)(rev == 2 ? 8 : 10) << 13; M(INIT3) = i3; lesen0(4);
    M(INIT1) = L(INIT1) | 0x100; lesen0(4);   /* erst das Bild, dann das Zeichnen zuruecksetzen */
    M(INIT0) = L(INIT0) | 6; ruhe0(); M(INIT0) = L(INIT0) & ~4UL; ruhe0(); M(INIT0) = L(INIT0) & ~2UL; ruhe0();
    M(INIT0) = 0x410UL | passinv; M(INIT1) = 0x00201102UL; M(INIT2) = 0x80000040UL; M(INIT3) = i3; M(INIT4) = 1; ruhe0();
    M(INIT1) = 0x0020110AUL; M(INIT4) = 3; ruhe0();   /* Bildspeicher lesbar */
    EIN(5); i = (WORD)dacsuche(); if (!i) { EIN(3); log_("Taktgeber unbekannt, INIT2", L(INIT2)); return 0; }   /* 5 statt 7: der DAC darf nicht ueber den FIFO gehen (wie Glide und sstfb) */
    log_("Taktgeber", dacart); takt(50000UL, 0); EIN(3); log_("Chiptakt gesetzt, Status", L(STATUS));
    M(TREX0) = 0x5441UL; ruhe0(); M(TREX1) = (DWORD)tf << 12 | 8UL << 7 | 8UL << 2; lesen0(100);
    i3 = 8UL << 17 | (DWORD)ft << 13 | (gr ? 14UL : 23UL) << 1 | (DWORD)(h - 1) << 22; M(INIT3) = i3; ruhe0();
    M(BACKPORCH) = gr ? 23UL << 16 | 86 : 33UL << 16 | 38; M(DIMENS) = (DWORD)h << 16 | (w - 1);
    M(HSYNC) = gr ? 927UL << 16 | 127 : 704UL << 16 | 96; M(VSYNC) = gr ? 624UL << 16 | 4 : 523UL << 16 | 2;
    i2 = 0x18000040UL | (gr ? 247UL : 150UL) << 11 | 0xA0UL | 1UL << 21 | (bank ? 1UL << 20 | 2 : 0); M(INIT2) = i2; ruhe0();   /* 16 ms Auffrischung, schnelle Zugriffe */
    i1 = 0x0020E10AUL | 1UL << 16 | (DWORD)(gr ? 13 : 10) << 4; M(INIT1) = i1; ruhe0();
    EIN(5); dac16(); takt(gr ? 40000UL : 25175UL, 1); EIN(3); log_("Bildtakt gesetzt, Status", L(STATUS));
    psetz(0xC0, 0); kurz(20000);
    M(INIT2) = i2 | 1UL << 22; ruhe0(); M(INIT1) = i1 & ~0x100UL; ruhe0();
    for (i = 0; i < 33; i++) M(CLUT) = (DWORD)i << 24 | (DWORD)(i == 32 ? 255 : i * 8) * 0x10101UL;   /* gerade Kennlinie */
    EIN(2); breite = w; hoehe = h;
    M(FBZCOLOR) = M(FOGMODE) = M(ALPHAMODE) = 0; M(FBZMODE) = 0; M(LFBMODE) = 0; M(0x140) = 0; M(0x144) = 0; M(TEXMODE) = 0; M(TLOD) = 0; M(TDETAIL) = 0; M(TEXBASE) = 0;
    M(NOPCMD) = 1; return !ruhe();
}

/* ---- Texturen: immer mit 256 als gedachter laengster Seite, 565, 1555 (Loch) oder 4444 ----------------------------------------------- */
#define NTEX 256
typedef struct { R3TEX *t; DWORD off, n, basis; BYTE lg, l0, st, form, asp, breit; } PLATZ;   /* lg: laengste Seite; l0: erste Stufe im Chip (256 >> l0); st: Zahl der Stufen */
static PLATZ tx[NTEX]; static WORD ntx;            /* nach off sortiert */
static DWORD stgr(BYTE l, BYTE asp) { WORD a = (WORD)(256 >> l), b = (WORD)(a >> asp); DWORD n; if (!b) b = 1; n = (DWORD)a * b * 2; return n < 8 ? 8 : n; }
static void hoch_(const PLATZ *q)                  /* Bilddaten schreiben; Register dafuer muessen stimmen */
{
    R3TEX *t = q->t; BYTE s, k0 = (BYTE)(q->lg > 8 ? q->lg - 8 : 0);
    if (platz(8)) return; M(TEXMODE) = 1UL << 12 | 1UL << 18 | 1UL << 21 | 1UL << 27 | (DWORD)q->form << 8; M(TLOD) = (DWORD)(q->l0 << 2) | (DWORD)((q->l0 + q->st - 1) << 2) << 6 | (DWORD)q->breit << 20 | (DWORD)q->asp << 21; M(TEXBASE) = q->basis;
    for (s = 0; s < q->st; s++) {
        BYTE qs = (BYTE)(k0 + s < t->stufen ? k0 + s : t->stufen - 1), l = (BYTE)(q->l0 + s); WORD a = (WORD)(256 >> l), b = (WORD)(a >> q->asp), w, h, x, y, qw = (WORD)(t->w >> qs), qh = (WORD)(t->h >> qs); const DWORD *d = t->bild[qs];
        if (!b) b = 1; w = q->breit ? a : b; h = q->breit ? b : a; if (!qw) qw = 1; if (!qh) qh = 1;
        for (y = 0; y < h; y++) {
            DWORD o = 0x800000UL | (DWORD)l << 17 | (DWORD)y << 9; const DWORD *z = d + (DWORD)(y * (DWORD)qh / h) * qw;
            for (x = 0; x < w; x += 2, o += 4) {
                DWORD c, e[2]; WORD k;
                for (k = 0; k < 2; k++) {
                    c = z[(DWORD)(x + (w > 1 ? k : 0)) * qw / w];
                    e[k] = q->form == 10 ? c >> 8 & 0xF800 | c >> 5 & 0x7E0 | c >> 3 & 31 : q->form == 11 ? c >> 16 & 0x8000 | c >> 9 & 0x7C00 | c >> 6 & 0x3E0 | c >> 3 & 31 : c >> 16 & 0xF000 | c >> 12 & 0xF00 | c >> 8 & 0xF0 | c >> 4 & 15;
                }
                if (!(x & 31) && platz(20)) return;
                M(o) = e[1] << 16 | e[0];
            }
        }
    }
}
static int v_texladen(R3TEX *t)
{
    WORD i, k; DWORD n = 0, p = 0, vor = 0; BYTE lg = t->lw > t->lh ? t->lw : t->lh, kl = t->lw > t->lh ? t->lh : t->lw, asp = (BYTE)(lg - kl), l0 = (BYTE)(lg > 8 ? 0 : 8 - lg), st, form = 10, l; PLATZ *q; const DWORD *b = t->bild[0];
    if (tot || ntx == NTEX) return 0;
    if (asp > 3) asp = 3;
    for (n = 0; n < (DWORD)t->w * t->h; n++) { BYTE a = (BYTE)(b[n] >> 24); if (a != 255) { if (a) { form = 12; break; } form = 11; } }
    st = 1; if (t->stufen > 1) { st = (BYTE)(9 - l0); l = (BYTE)(asp == 3 ? 4 : asp == 2 ? 5 : 8); if (st > l - l0 + 1) st = (BYTE)(l >= l0 ? l - l0 + 1 : 1); }   /* ganz kleine Stufen schmaler Texturen: Datenblatt widerspruechlich, weglassen */
    for (l = 0; l < l0; l++) vor += stgr(l, asp);
    for (n = 0; l < l0 + st; l++) n += stgr(l, asp);
#define BANK(a) (((a) ^ ((a) + n - 1)) & 0x200000UL ? ((a) | 0x1FFFFFUL) + 1 : (a))   /* eine Textur darf nicht ueber die 2-MB-Grenze reichen */
    for (i = 0, p = 0; i < ntx && tx[i].off < BANK(p) + n; i++) p = tx[i].off + tx[i].n;
    p = BANK(p); if (p + n > texmem) return 0;
    for (k = ntx++; k > i; k--) { tx[k] = tx[k - 1]; tx[k].t->platz = k + 1; }
    q = &tx[i]; q->t = t; q->off = p; q->n = n; q->basis = (p - vor) >> 3 & 0x7FFFFUL; q->lg = lg; q->l0 = l0; q->st = st; q->form = form; q->asp = asp; q->breit = (BYTE)(t->lw >= t->lh); t->platz = i + 1;
    if (ruhe()) return 0;                          /* der Texturchip darf nicht mehr aus alten Daten zeichnen */
    hoch_(q); return !ruhe();
}
static void v_texweg(R3TEX *t) { WORD i; if (!t->platz || t->platz > ntx) return; for (i = (WORD)(t->platz - 1), ntx--; i < ntx; i++) { tx[i] = tx[i + 1]; tx[i].t->platz = i + 1; } t->platz = 0; }

/* ---- Zustand ----------------------------------------------------------------------------------------------------------------------------------- */
static float ff(DWORD d) { return *(float *)&d; }
static BYTE nebel(float w)                         /* 0 klar .. 255 ganz Nebel */
{
    float f;
    if (Z(R3Z_NEBEL) == R3N_LINEAR) { float a = ff(Z(R3Z_NEBEL_NAH)), b = ff(Z(R3Z_NEBEL_FERN)); f = b > a ? (w - a) / (b - a) : 0; }
    else {
        float x = ff(Z(R3Z_NEBEL_DICHTE)) * w; int k = 0; if (Z(R3Z_NEBEL) == R3N_EXP2) x *= x; if (x > 12) return 255;
        while (x > 0.25f) { x *= 0.5f; k++; } f = 1 - x + x * x * 0.5f - x * x * x * (1.0f / 6); while (k--) f *= f; f = 1 - f;
    }
    return (BYTE)(f <= 0 ? 0 : f >= 1 ? 255 : (int)(f * 255 + 0.5f));
}
static int nebeltafel(void)                        /* 64 Eintraege nach w = 2^(i/4) * (1 + (i & 3) / 4); nebk streckt den Bereich passend */
{
    BYTE a[65]; WORD i; float fern = Z(R3Z_NEBEL) == R3N_LINEAR ? ff(Z(R3Z_NEBEL_FERN)) : 4 / (ff(Z(R3Z_NEBEL_DICHTE)) + 1e-9f);
    if (!(fern > 1e-6f)) return 0; nebk = 2048 / fern;
    for (i = 0; i < 65; i++) { float w = (float)(1UL << (i >> 2)) * (1 + (i & 3) * 0.25f); a[i] = nebel(w / nebk); }
    if (platz(40)) return 0;
    for (i = 0; i < 64; i += 2) { WORD d0 = (WORD)(a[i + 1] - a[i]), d1 = (WORD)(a[i + 2] - a[i + 1]); if (d0 > 63) d0 = 63; if (d1 > 63) d1 = 63; M(FOGTABLE + i * 2) = (DWORD)a[i + 1] << 24 | (DWORD)d1 << 18 | (DWORD)a[i] << 8 | d0 << 2; }
    return 1;
}
static int v_zustand(const R3ZUST *z)
{
    static const BYTE qf[11] = { 0, 4, 255, 255, 1, 5, 4, 0, 2, 6, 0 }, zf[11] = { 0, 4, 2, 6, 1, 5, 4, 0, 255, 255, 255 };   /* Alpha im Bild gilt als 1; 255 = kann der Chip nicht */
    DWORD cp, am = 0, fm = 0, op, aop; R3TEX *t = z->tex[0]; PLATZ *p = 0; BYTE f;
    if (tot) return 1; zu = *z; op = Z(R3Z_OP0); aop = Z(R3Z_AOP0); mal2 = 0;
    if (t) { if (op != R3O_NIMM && op != R3O_MAL && op != R3O_MAL2 && op != R3O_PLUS || !t->platz) return 0; p = &tx[t->platz - 1]; }
    fbz = 1UL | 1UL << 14 | (Z(R3Z_RASTER) ? 1UL << 8 : 0) | (Z(R3Z_FARBE_SCHREIBEN) ? 1UL << 9 : 0);
    if (Z(R3Z_TIEFE)) fbz |= 1UL << 4 | Z(R3Z_TIEFE_VGL) << 5 | (Z(R3Z_TIEFE_SCHREIBEN) ? 1UL << 10 : 0);
    mitalpha = 0;
    if (Z(R3Z_ATEST)) { am |= 1UL | Z(R3Z_ATEST_VGL) << 1 | (Z(R3Z_ATEST_WERT) & 255) << 24; mitalpha = 1; }
    if (Z(R3Z_MISCHEN)) {
        DWORD a = Z(R3Z_QUELLE), b = Z(R3Z_ZIEL); if (a > 10 || b > 10 || qf[a] == 255 || zf[b] == 255) return 0;
        if (!(qf[a] == 4 && zf[b] == 0)) { am |= 1UL << 4 | (DWORD)qf[a] << 8 | (DWORD)zf[b] << 12 | 4UL << 16; if (Z(R3Z_RASTER)) fbz |= 1UL << 19; }
        if (a == R3F_QALPHA || a == R3F_1_QALPHA || b == R3F_QALPHA || b == R3F_1_QALPHA) mitalpha = 1;
    }
    /* Farbe: Textur (c_other) mal Ecke (c_local) oder dazu; Rechenwerk: (other - sub) * faktor + add */
    cp = 1UL << 26;                                /* Werte auf die Bildpunktmitte rechnen */
    if (t) {
        cp |= 1UL << 27 | 1; mal2 = (BYTE)(op == R3O_MAL2);
        if (op == R3O_MAL || op == R3O_MAL2) cp |= 1UL << 10 | 1UL << 13; else if (op == R3O_PLUS) cp |= 1UL << 14;
        if (aop == R3O_NIMM) cp |= 1UL << 2; else if (aop == R3O_MAL) cp |= 1UL << 2 | 1UL << 19 | 1UL << 22;
        else if (aop == R3O_PLUS) cp |= 1UL << 2 | 1UL << 23;
    }
    nebtab = nebecke = 0;
    if (Z(R3Z_NEBEL) == R3N_ECKE) { if (!mitalpha) { nebecke = 1; fm = 1 | 8; cp &= ~(3UL << 2 | 7UL << 19 | 1UL << 22 | 1UL << 23); } }   /* Nebel der Ecke reist im Alpha, wenn es frei ist */
    else if (Z(R3Z_NEBEL) && nebeltafel()) { nebtab = 1; fm = 1; }
    if (platz(16)) return 1;
    M(FBZCOLOR) = cp; M(FOGMODE) = fm; M(ALPHAMODE) = am; M(FBZMODE) = fbz; M(FOGCOLOR) = Z(R3Z_NEBELFARBE) & 0xFFFFFFUL; M(CLIPLR) = breite; M(CLIPY) = hoehe;
    if (t) {
        f = (BYTE)Z(R3Z_FILTER0); mip = (BYTE)((f & (R3T_MIP | R3T_TRILIN)) && p->st > 1); vers = (short)(f & R3T_TRILIN ? 0 : 2);
        txm = 1UL | 1UL << 12 | 1UL << 18 | 1UL << 21 | 1UL << 27 | (DWORD)p->form << 8 | (f & R3T_GLATT ? 6 : 0) | (Z(R3Z_RAND0) == R3R_KLEMMEN ? 0xC0 : 0) | (f & R3T_TRILIN && p->st > 1 ? 1UL << 4 : 0);
        tlod = (DWORD)(p->l0 << 2) | (DWORD)((p->l0 + (f & (R3T_MIP | R3T_TRILIN) ? p->st - 1 : 0)) << 2) << 6 | (DWORD)vers << 12 | (DWORD)p->breit << 20 | (DWORD)p->asp << 21;   /* + 0,5: naechste Stufe */
        M(TEXMODE) = txm; M(TLOD) = tlod; M(TEXBASE) = p->basis;
    }
    per = (BYTE)(t != 0); return 1;
}

/* ---- Dreiecke ------------------------------------------------------------------------------------------------------------------------------------ */
#define NW 8
typedef struct { float x, y, a[NW]; } ECKE;        /* a: R, G, B, Z, A, S/W, T/W, 1/W; im Bild linear */
static long log2_(float f)                         /* 2 * log2, auf halbe genau genug: aus dem Exponenten, dazwischen gerade */
{
    long b = *(long *)&f; return ((b - 0x3F800000L) + 0x200000L) >> 22;
}
static float gr_(float a, float b, float c, float d) { float x = a * a + b * b, y = c * c + d * d; return x > y ? x : y; }
static void dreieck(const ECKE *p, const ECKE *q, const ECKE *s)
{
    static const WORD reg[NW] = { 0xA0, 0xA4, 0xA8, 0xAC, 0xB0, 0xB4, 0xB8, 0xBC }; static float gx[NW], gy[NW]; const ECKE *t; long px, py, qx, qy, sx, sy; __int64 fl; float d, x1, y1, x2, y2; WORD i, n = (WORD)(per ? 8 : nebtab ? 8 : 5);
    if (q->y < p->y) { t = p; p = q; q = t; } if (s->y < q->y) { t = q; q = s; s = t; } if (q->y < p->y) { t = p; p = q; q = t; }   /* A oben, C unten */
#define RAST(v) ((long)((v) * 16 + 32768.5f) - 32768)   /* 12.4, wie der Chip: Flaeche und Steigungen aus genau diesen Ecken, sonst haengt er bei falschem Vorzeichen */
    px = RAST(p->x); py = RAST(p->y); qx = RAST(q->x); qy = RAST(q->y); sx = RAST(s->x); sy = RAST(s->y);
    fl = (__int64)(px - qx) * (qy - sy) - (__int64)(qx - sx) * (py - qy); if (!fl) return;
    x1 = (float)(qx - px) * 0.0625f; y1 = (float)(qy - py) * 0.0625f; x2 = (float)(sx - px) * 0.0625f; y2 = (float)(sy - py) * 0.0625f; d = 1 / (x1 * y2 - x2 * y1);
    if (platz(36)) return;
    MF(0x88) = (float)px * 0.0625f; MF(0x8C) = (float)py * 0.0625f; MF(0x90) = (float)qx * 0.0625f; MF(0x94) = (float)qy * 0.0625f; MF(0x98) = (float)sx * 0.0625f; MF(0x9C) = (float)sy * 0.0625f;
    for (i = 0; i < n; i++) {
        float a = q->a[i] - p->a[i], b = s->a[i] - p->a[i];
        MF(reg[i]) = p->a[i]; MF(reg[i] + 0x20) = gx[i] = (a * y2 - b * y1) * d; MF(reg[i] + 0x40) = gy[i] = (b * x1 - a * x2) * d;
    }
    if (per && mip) {                              /* der Chip nimmt fuer die Mip-Stufe die Steigung von S/W statt S: schraege Flaechen wuerden unscharf. Unterschied in der Mitte ausgleichen */
        float w = 1 / (p->a[7] + q->a[7] + s->a[7]), u = (p->a[5] + q->a[5] + s->a[5]) * w, v = (p->a[6] + q->a[6] + s->a[6]) * w, ch = gr_(gx[5], gx[6], gy[5], gy[6]), ri = gr_(gx[5] - u * gx[7], gx[6] - v * gx[7], gy[5] - u * gy[7], gy[6] - v * gy[7]);
        short b = (short)(Z(R3Z_FILTER0) & R3T_TRILIN ? 0 : 2);
        if (ch > 1e-20f && ri > 1e-20f) { long l = log2_(ri) - log2_(ch); b = (short)(b + (l < -30 ? -30 : l > 28 ? 28 : l)); }
        if (b != vers) { vers = b; M(TLOD) = tlod & ~0x3F000UL | (DWORD)(b & 63) << 12; }
    }
    M(0x100) = fl < 0 ? 0x80000000UL : 0;
}
static WORD schneide(const ECKE *q, WORD n, ECKE *z, WORD ka)   /* Vieleck am Rand: 0 links, 1 rechts, 2 oben, 3 unten */
{
    WORD i, k, m = 0; float g = ka == 0 ? 0 : ka == 1 ? breite : ka == 2 ? 0 : hoehe;
    for (i = 0; i < n; i++) {
        const ECKE *a = &q[i], *b = &q[i + 1 == n ? 0 : i + 1]; float u = ka < 2 ? a->x : a->y, v = ka < 2 ? b->x : b->y; int ia = ka & 1 ? u <= g : u >= g, ib = ka & 1 ? v <= g : v >= g;
        if (ia) z[m++] = *a;
        if (ia != ib) { ECKE *e = &z[m++]; float f = (g - u) / (v - u); e->x = a->x + (b->x - a->x) * f; e->y = a->y + (b->y - a->y) * f; if (ka < 2) e->x = g; else e->y = g; for (k = 0; k < NW; k++) e->a[k] = a->a[k] + (b->a[k] - a->a[k]) * f; }
    }
    return m;
}
static long ganz(float f) { long i = (long)f; return f < i ? i - 1 : i; }
static void v_dreiecke(const R3TL *e, const WORD *ix, WORD n)
{
    static ECKE a[8], b[8]; WORD i, k, m; if (tot) return;
    for (; n; n--, ix += 3) {
        float um = 0, vm = 0, su = 0, sv = 0, k1 = 1, wm = 0; BYTE aus = 0;
        for (i = 0; i < 3; i++) { const R3TL *v = &e[ix[i]]; if (!(v->x > -30000 && v->x < 30000 && v->y > -30000 && v->y < 30000)) break; aus |= (BYTE)((v->x < 0) | (v->x > breite) << 1 | (v->y < 0) << 2 | (v->y > hoehe) << 3); if (v->rhw > wm) wm = v->rhw; }
        if (i < 3 || wm <= 0) continue;
        if (per) {
            const PLATZ *p = &tx[zu.tex[0]->platz - 1]; su = p->breit ? 256 : (float)(256 >> p->asp); sv = p->breit ? (float)(256 >> p->asp) : 256;
            if (Z(R3Z_RAND0) != R3R_KLEMMEN) { um = e[ix[0]].u0; vm = e[ix[0]].v0; for (i = 1; i < 3; i++) { if (e[ix[i]].u0 < um) um = e[ix[i]].u0; if (e[ix[i]].v0 < vm) vm = e[ix[i]].v0; } um = (float)ganz(um); vm = (float)ganz(vm); }   /* ganze Wiederholungen abziehen */
        }
        k1 = nebtab ? 1 / nebk : 1 / wm; if (nebtab && wm * k1 > 1.9f) k1 = 1.9f / wm;   /* 1/W hat nur zwei Bit vor dem Komma */
        for (i = 0; i < 3; i++) {
            const R3TL *v = &e[ix[i]]; ECKE *z = &a[i]; DWORD c = v->farbe; float w = v->rhw * k1, zt = v->z;
            z->x = v->x; z->y = v->y; for (k = 0; k < 3; k++) { DWORD g = c >> (16 - 8 * k) & 255; if (mal2) { g *= 2; if (g > 255) g = 255; } z->a[k] = (float)(long)g; }
            z->a[3] = (zt < 0 ? 0 : zt > 1 ? 1 : zt) * 65535; z->a[4] = (float)(long)(nebecke ? 255 - (v->glanz >> 24) : c >> 24);
            z->a[5] = (v->u0 - um) * su * w; z->a[6] = (v->v0 - vm) * sv * w; z->a[7] = w;
        }
        m = 3; if (aus) { ECKE *q = a, *z = b, *t; for (k = 0; k < 4 && m; k++) if (aus >> k & 1) { m = schneide(q, m, z, k); t = q; q = z; z = t; } for (i = 2; i < m; i++) dreieck(&q[0], &q[i - 1], &q[i]); }
        else dreieck(&a[0], &a[1], &a[2]);
    }
}

/* ---- Loeschen, Zeigen, Lesen --------------------------------------------------------------------------------------------------------------------- */
static void v_clear(WORD was, DWORD farbe, DWORD tiefe, BYTE st)
{
    (void)st; if (tot || !(was & (R3C_FARBE | R3C_TIEFE)) || platz(12)) return;
    M(CLIPLR) = breite; M(CLIPY) = hoehe; M(COLOR1) = farbe & 0xFFFFFFUL; M(ZACOLOR) = tiefe >> 16;
    M(FBZMODE) = 1UL << 14 | 1UL << 8 | (was & R3C_FARBE ? 1UL << 9 : 0) | (was & R3C_TIEFE ? 1UL << 10 : 0); M(FASTFILL) = 0; M(FBZMODE) = fbz;
}
static void v_flip(WORD w)
{
    DWORD k; WORD t = TAKT; if (tot) return;
    for (k = 0; k < 20000000UL && (L(STATUS) >> 28 & 7) > 1; k++) if ((WORD)(TAKT - t) > 10) { tot = 1; return; }   /* hoechstens zwei Wechsel im Voraus */
    if (!platz(4)) M(SWAP) = w ? 1 : 0;
}
static int v_lesen(WORD x, WORD y, WORD w, WORD h, DWORD *z)
{
    WORD i; if (x + w > breite || y + h > hoehe || ruhe()) return 0;
    M(LFBMODE) = 1UL << 6 | 1UL << 4; if (ruhe()) return 0;
    for (; h; h--, y++) for (i = 0; i < w; i++) { DWORD c = LFB(x + i, y); *z++ = 0xFF000000UL | (c >> 11) * 255 / 31 << 16 | (c >> 5 & 63) * 255 / 63 << 8 | (c & 31) * 255 / 31; }
    return 1;
}
static int v_tot(void) { return tot; }
static void v_park(void) { if (sel) { if (!tot) ruhe(); durch(0); } }   /* Alt+Tab: Monitor an die VGA-Karte */
static int v_neu(void) { WORD i; for (i = 0; i < ntx; i++) tx[i].t->platz = 0; ntx = 0; durch(1); return !tot; }

/* ---- Selbsttest und Oeffnen ---------------------------------------------------------------------------------------------------------------------- */
static int nah(DWORD a, DWORD b) { WORD i; for (i = 0; i < 24; i += 8) { int d = (int)(a >> i & 255) - (int)(b >> i & 255); if (d > 20 || d < -20) return 0; } return 1; }
static DWORD punkt(WORD x, WORD y) { DWORD c = 0; return v_lesen(x, y, 1, 1, &c) ? c & 0xFFFFFFUL : 0x01010101UL; }
static R3ZUST tz; static R3TL tv[3]; static DWORD probe[64]; static R3TEX tt;
static void probedreieck(float z, DWORD farbe)
{
    static const WORD ix[3] = { 0, 1, 2 }; static const float xy[3][2] = { { 8, 8 }, { 40, 8 }, { 8, 40 } }; WORD i;
    for (i = 0; i < 3; i++) { tv[i].x = xy[i][0]; tv[i].y = xy[i][1]; tv[i].z = z; tv[i].rhw = 1; tv[i].farbe = farbe; tv[i].glanz = 0xFF000000UL; tv[i].u0 = (xy[i][0] - 8) / 32; tv[i].v0 = (xy[i][1] - 8) / 32; }
    v_dreiecke(tv, ix, 1);
}
static int einfarbig(DWORD off, DWORD farbe, int nurlesen)   /* Texturspeicher bei off: 8x8 Punkte schreiben bzw. damit zeichnen und pruefen */
{
    WORD i; for (i = 0; i < 64; i++) probe[i] = farbe; tx[0].t = &tt; tx[0].off = off; tx[0].basis = (off - (stgr(0, 0) + stgr(1, 0) + stgr(2, 0) + stgr(3, 0) + stgr(4, 0))) >> 3 & 0x7FFFFUL; tx[0].l0 = 5; tx[0].lg = 3; tx[0].st = 1; tx[0].form = 10; tx[0].asp = 0; tx[0].breit = 1; tt.platz = 1; ntx = 1;
    if (!nurlesen) { ruhe(); hoch_(&tx[0]); ruhe(); return 1; }
    tz.tex[0] = &tt; if (!v_zustand(&tz)) return 0; v_clear(R3C_FARBE | R3C_TIEFE, 0, 0xFFFFFFFFUL, 0); probedreieck(0.1f, 0xFFFFFFFFUL); return nah(punkt(12, 12), farbe & 0xFFFFFFUL);
}
/* Jede Kachel (64x16) in Vorder-, Rueck- und Tiefenspeicher einzeln beschreiben und zuruecklesen. Mit falscher Aufteilung in Baenke liegen alle
   Speicherzeilen aufeinander (Karstens Karte, 28.12.2026: 298 von 300 Kacheln falsch), mit zu wenig Speicher die drei Bilder. */
static int kacheln(void)
{
    WORD p, x, y, n, k = 0; static const WORD schr[3] = { 0, 1 << 4, 15 };   /* Rueckspeicher; 15 = Tiefe */
    for (p = 0; p < 3; p++) { M(LFBMODE) = schr[p]; if (ruhe()) return 0; for (n = p * 5000 + 1, y = 4; y < hoehe; y += 16) for (x = 6; x < breite; x += 64, n++) { if (!(k++ & 7) && platz(16)) return 0; LFB(x, y) = n; } }
    if (ruhe()) return 0;
    for (k = 0, p = 0; p < 3; p++) { M(LFBMODE) = (DWORD)p << 6; if (ruhe()) return 0; for (n = p * 5000 + 1, y = 4; y < hoehe; y += 16) for (x = 6; x < breite; x += 64, n++) if (LFB(x, y) != n) k++; }
    M(LFBMODE) = 0; if (k) log_("Selbsttest Bildspeicher, falsche Kacheln", k); return !k && !ruhe();
}
static int selbsttest(void)
{
    WORD i; int ok; DWORD f = R3C_FARBE | R3C_TIEFE;
    for (i = 0; i < R3Z_ANZ; i++) tz.w[i] = 0; tz.tex[0] = tz.tex[1] = 0; tz.w[R3Z_TIEFE] = tz.w[R3Z_TIEFE_SCHREIBEN] = tz.w[R3Z_VERLAUF] = tz.w[R3Z_FARBE_SCHREIBEN] = 1; tz.w[R3Z_TIEFE_VGL] = R3V_KLEINERGL; tz.w[R3Z_OP0] = R3O_NIMM; tz.w[R3Z_AOP0] = R3O_NIMM;
    for (i = 0; i < sizeof tt; i++) ((BYTE *)&tt)[i] = 0; tt.w = tt.h = 8; tt.lw = tt.lh = 3; tt.stufen = 1; tt.bild[0] = probe;
    if (!v_zustand(&tz)) return 0; v_clear(f, 0, 0xFFFFFFFFUL, 0); probedreieck(0.2f, 0xFF20F840UL); probedreieck(0.4f, 0xFFF80000UL);   /* das zweite liegt dahinter */
    ok = nah(punkt(12, 12), 0x20F840UL) && nah(punkt(8, 8), 0x20F840UL) && !punkt(7, 12) && !punkt(30, 30) && !punkt(breite - 1, hoehe - 1);
    if (!ok || tot) { log_("Selbsttest Dreieck falsch, Punkt", punkt(12, 12)); return 0; }
    /* Bildspeicher gross genug? Vorder-, Rueck- und Tiefenspeicher duerfen sich nicht ueberschreiben */
    v_clear(f, 0x2040F8UL, 0x12341234UL, 0); platz(8); M(FBZMODE) = 1UL << 9; M(COLOR1) = 0xF80000UL; M(FASTFILL) = 0; if (ruhe()) return 0;
    M(LFBMODE) = 2UL << 6; ruhe(); if (LFB(3, 3) != 0x1234 || LFB(breite - 2, hoehe - 2) != 0x1234 || LFB(breite / 2, 0) != 0x1234) return 0;
    if (!nah(punkt(3, 3), 0x2040F8UL) || !nah(punkt(breite - 2, hoehe - 2), 0x2040F8UL)) return 0;
    M(LFBMODE) = 0; ruhe(); if ((LFB(3, 3) & 0xF81F) != 0xF800 || (LFB(breite - 2, hoehe - 2) & 0xF81F) != 0xF800) return 0;
    /* Texturspeicher: oben anfangen; fehlt er, ueberschreiben ihn die unteren Bloecke */
    einfarbig(0x200000UL, 0xFFF8F800UL, 0); einfarbig(0x100000UL, 0xFFF800F8UL, 0); einfarbig(0, 0xFF00F8F8UL, 0);
    texmem = einfarbig(0x200000UL, 0xFFF8F800UL, 1) ? 0x400000UL : 0;
    if (!texmem) {                                 /* 2 MB: andere Speicheraufteilung */
        ruhe(); M(TREX0) = 0x2441UL; ruhe(); einfarbig(0x100000UL, 0xFFF800F8UL, 0); einfarbig(0, 0xFF00F8F8UL, 0); texmem = einfarbig(0x100000UL, 0xFFF800F8UL, 1) ? 0x200000UL : 0x100000UL;
    }
    ok = einfarbig(0, 0xFF00F8F8UL, 1) && !tot; ntx = 0; tt.platz = 0; if (!ok) log_("Selbsttest Textur falsch", 0); return ok;
}
static int v_da(void)
{
    static RMR m; SYSINFO si; KernInfo(&si); if (!si.fpu || !pcib(0xB102, 0, 0x0001, 0x121A, 0, 0, &m)) return 0;
    bdf = (WORD)m.ebx; phys = plies(0x10) & 0xFFFFFFF0UL; rev = (BYTE)plies(8); return phys != 0 && phys != 0xFFFFFFF0UL;
}
static void v_close(void)
{
    if (sel) {                                     /* Monitor zurueck, Bild und Zeichnen anhalten */
        ruhe0(); durch(0); EIN(1); M(INIT1) = L(INIT1) | 0x1100; M(INIT0) = L(INIT0) | 6; ruhe0(); M(INIT0) = L(INIT0) & ~6UL; ruhe0(); psetz(0xE0, 0); EIN(0); ruecklage(0);
    }
    selweg(&sel); ntx = 0;
}
static int v_open(R3BILD *b)
{
    DWORD c; WORD w, h, v; bl = b; tot = 0; ntx = 0; sel = 0;
    if (!(b->art & R3_VOLL)) return 0;             /* Fenster kann die Karte nicht */
    logneu = 1; log_("Karte, Revision", rev); log_("Adresse", phys);
    c = plies(4); if (!(c & 2)) psetz(4, c & 0xFFFF | 2);
    if (!(sel = selneu(phys, 0x1000000UL))) return 0;
    { R32 r; r.eax = 0x0006; r.ebx = sel; rd32_int31(&r); lin_ = (r.ecx & 0xFFFF) << 16 | (r.edx & 0xFFFF); } ruecklage(1); log_("Zugriff frei, Status", L(STATUS));
    for (w = (WORD)(b->w > 640 ? 800 : 640); w >= 640; w -= 160) {
        h = (WORD)(w == 800 ? 600 : 480);
        for (v = 0; v < 4; v++) {                   /* erst mit Baenken, dann ohne; stimmt schon der Bildspeicher nicht, hilft die andere Verzoegerung nicht */
            if (!start(w, h, (BYTE)(v & 1), (BYTE)(v < 2))) continue; if (!kacheln()) { v |= 1; continue; } if (!selbsttest()) continue;
            log_("Speicher in Baenken", v < 2); log_("Texturspeicher", texmem); log_("laeuft, Breite", w);
            b->w = w; b->h = h; b->bpp = 16; v_clear(R3C_FARBE | R3C_TIEFE, 0, 0xFFFFFFFFUL, 0); v_flip(0); v_clear(R3C_FARBE, 0, 0, 0); durch(1); return 1; }
    }
    return 0;
}
static const R3TREIBER tr = { sizeof tr, R3FASSUNG, "3dfx Voodoo", R3K_TEXTUR | R3K_GLATT | R3K_MIP | R3K_MISCHEN | R3K_MISCHF | R3K_ATEST | R3K_NEBEL | R3K_NEBELP, 256, 8, 1, 0, 50, 0,
    v_da, v_open, v_close, v_clear, v_zustand, v_texladen, v_texweg, v_dreiecke, v_flip, v_lesen, v_tot, v_neu, v_park, { 0 } };
int RdMod32Init(void) { return 0; }
const R3TREIBER *R3Treiber(void) { return &tr; }
/* PCI-Kennungen fuer TREIBER.LST (tools/mktlst.py liest sie aus der Datei, HWKENN in sdk/RD2DRV.H, 24.12.2026) */
const struct { char sig[4]; unsigned short version, groesse; unsigned char n, frei; struct { unsigned char bus, stand; unsigned short w[5]; } id[1]; } r3_kenn = { { 'R', 'D', 'K', 'N' }, 0x0100, 10, 1, 0, {
    { 1, 2, { 0x121A, 0x0001, 0xFFFF, 0xFFFF, 0xFFFF } } } };
