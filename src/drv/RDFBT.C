/* RDFBT.C - RDFB.MOD: 16 und 32 Bit (T4, 21.12.2026). Wird von VESA.C mit -dRDFB eingebunden.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 *
 * RDGDI rechnet bei Treibern bis Fassung 1 mit Farbnummern in einem WORD (Muster: zwei Nummern je 8 Bit).
 * RDFB bleibt dabei: Farbe = Nummer 0..255, dahinter eine Tabelle Nummer -> Punktwert im Format des Schirms.
 *   0..15   fest die 16 Standardfarben (0 schwarz, 15 weiss; RDGDI nimmt 0 und 15 ohne Umrechnung)
 *   16..255 werden nach Bedarf vergeben; nie neu vergeben werden die lebenden Nummern von RDGDI
 *           (Stift, Text, Hintergrund, Pinsel, Musterfarben), deren Lage RDGDI mit palette(0xFFFF, n, p) meldet.
 * Bitmaps im Geraeteformat (put/get mit srcbpp 16 oder 32) sind echte Punktwerte, ohne Nummern.
 * 8-Bit-Quellen (srcbpp 8) werden ueber die VESA-Farbtabelle (d_rgb) umgerechnet, 4-Bit-Quellen ueber 0..15.
 * Umkehren (ROP_NOT, XOR mit Nummer 15) = Punktwert XOR weiss (alle Farbbits).
 * Alles zeilenweise ueber Puffer: lesen, verknuepfen, schreiben. Schnell wird es mit dem Chip, nicht hier. */

/* pb (Bytes je Punkt) steht in VESA.C */
static DWORD pix[256], pweiss;                     /* Nummer -> Punktwert; 0xFFFFFFFF = frei */
static DWORD pal8[256];                            /* 8-Bit-Quelle (VESA-Farbtabelle) -> Punktwert */
static const PKTF FAR *leb; static WORD nleb;      /* lebende Nummern in RDGDI */
static BYTE naechst = 16;
static BYTE kz2[KZ];                               /* zweiter Zeilenpuffer (Quelle beim Verknuepfen) */

static DWORD pack(COLOR c)
{
    return ((DWORD)((BYTE)c >> (8 - km.rbit)) << km.rpos) | ((DWORD)((BYTE)(c >> 8) >> (8 - km.gbit)) << km.gpos)
         | ((DWORD)((BYTE)(c >> 16) >> (8 - km.bbit)) << km.bpos);
}
static BYTE teil(DWORD v, BYTE pos, BYTE bit) { BYTE x = (BYTE)((WORD)(BYTE)(v >> pos) << (8 - bit)); return (BYTE)(x | x >> bit); }
static COLOR unpack(DWORD v) { return RGB(teil(v, km.rpos, km.rbit), teil(v, km.gpos, km.gbit), teil(v, km.bpos, km.bbit)); }

static COLOR std16(WORD i);
static COLOR vrgb(WORD i);
static void t_farben(void)                         /* nach setmode: feste Nummern, Tabellen */
{
    WORD i;
    for (i = 0; i < 256; i++) { pix[i] = i < 16 ? pack(std16(i)) : 0xFFFFFFFFUL; pal8[i] = pack(vrgb(i)); }
    pweiss = pack(RGB(255, 255, 255)); naechst = 16;
}
static int lebt(WORD s)
{
    WORD k;
    for (k = 0; k < nleb; k++) if ((BYTE)leb[k] == s) return 1;
    return 0;
}
static WORD nummer(DWORD v)                        /* Punktwert -> Nummer (vorhandene oder neue) */
{
    WORD i, n;
    for (i = 0; i < 256; i++) if (pix[i] == v) return i;
    for (n = 0; n < 240; n++) {
        i = naechst; naechst = (BYTE)(naechst == 255 ? 16 : naechst + 1);
        if (!lebt(i)) break;
    }
    pix[i] = v; return i;
}
static WORD t_farbe(COLOR c) { return nummer(pack(c)); }
static COLOR t_rgb(WORD i) { DWORD v = pix[i & 0xFF]; return v == 0xFFFFFFFFUL ? 0 : unpack(v); }

/* Punkt k im Puffer */
static DWORD holv(const BYTE *b, WORD k) { return pb == 2 ? ((const WORD *)b)[k] : ((const DWORD *)b)[k]; }
static void setv(BYTE *b, WORD k, DWORD v) { if (pb == 2) ((WORD *)b)[k] = (WORD)v; else ((DWORD *)b)[k] = v; }
static DWORD verk(DWORD a, DWORD v, WORD rop)
{
    switch (rop) {
    case ROP_OR:  return a | v;
    case ROP_AND: return a & v;
    case ROP_XOR: return a ^ v;
    case ROP_NOT: return a ^ pweiss;
    default:      return v;
    }
}
/* n Bytes am Schirm ab Byte xb, Zeile y lesen / schreiben (Stuecke bis zum Bankende) */
static void lies(WORD xb, WORD y, BYTE FAR *z, WORD n)
{
    BYTE __far *p = va(xb, y);
    while (n) { DWORD r = REST(p); WORD k = n > r ? (WORD)r : n; _fmemcpy(z, p, k); z += k; xb += k; n -= k; if (n) p = va(xb, y); }
}
static void schreibf(WORD xb, WORD y, const BYTE FAR *q, WORD n)
{
    BYTE __far *p = va(xb, y);
    while (n) { DWORD r = REST(p); WORD k = n > r ? (WORD)r : n; _fmemcpy(p, q, k); q += k; xb += k; n -= k; if (n) p = va(xb, y); }
}

/* Zeile x0..x1: Muster mu (0xFF voll), fg/bg Nummern. rop wie zeile() in VESA.C (NURFG: nur gesetzte Punkte) */
static void t_zeile(WORD y, WORD x0, WORD x1, BYTE fg, BYTE bg, BYTE mu, WORD rop)
{
    WORD n = x1 - x0 + 1, k; DWORD f = pix[fg], b = pix[bg]; int beide = rop == ROP_COPY || rop == ROP_MASK, nur = rop == NURFG;
    if (rop == ROP_MASK || nur) rop = ROP_COPY;
    if (rop == ROP_COPY && (mu == 0xFF || beide)) {   /* deckend: Zeile bauen, am Stueck schreiben */
        for (k = 0; k < n; k++) setv(kz, k, (mu & (0x80 >> ((x0 + k) & 7))) ? f : b);
        schreibf(x0 * pb, y, kz, n * pb); return;
    }
    lies(x0 * pb, y, kz, n * pb);
    for (k = 0; k < n; k++) {
        if (rop == ROP_NOT || (mu & (0x80 >> ((x0 + k) & 7)))) setv(kz, k, verk(holv(kz, k), f, rop));
        else if (beide && !nur) setv(kz, k, b);
    }
    schreibf(x0 * pb, y, kz, n * pb);
}
static WORD t_getpixel(short x, short y) { static DWORD v; v = 0; lies(x * pb, y, (BYTE FAR *)&v, pb); return nummer(v); }

/* Bitmap -> Schirm. srcbpp: 1 (fg/bg), 4 (Nummern 0..15, Bit 8: erster Punkt im unteren Halbbyte), 8 (VESA-Farben), 16/32 roh */
static void t_put(short x, short y, short w, short h, const BYTE FAR *src, WORD srcbytes, WORD srcbpp, WORD rop, WORD fg, WORD bg)
{
    WORD r, i, sb = srcbpp & 0xFF, nb = (WORD)w * pb; DWORD f = pix[(BYTE)fg], b = pix[(BYTE)bg]; int maske = rop == ROP_MASK;
    if (w <= 0 || h <= 0) return;
    if (maske) rop = ROP_COPY;
    for (r = 0; r < (WORD)h; r++, src += srcbytes) {
        if (sb == pb * 8 && rop == ROP_COPY) { schreibf(x * pb, y + r, src, nb); continue; }   /* Geraeteformat: am Stueck */
        if (rop != ROP_COPY || (sb == 1 && maske)) lies(x * pb, y + r, kz, nb);
        for (i = 0; i < (WORD)w; i++) {
            DWORD v; int setz = 1;
            if (sb == 1) { setz = (src[i >> 3] & (0x80 >> (i & 7))) != 0; v = setz ? f : b; if (!setz && !maske) setz = 1; }
            else if (sb == 4) { WORD j = i + (srcbpp >> 8 & 1); BYTE c = src[j >> 1]; v = pix[(j & 1) ? c & 15 : c >> 4]; }
            else if (sb == 8) v = pal8[src[i]];
            else v = pb == 2 ? ((const WORD FAR *)src)[i] : ((const DWORD FAR *)src)[i];
            if (setz) setv(kz, i, rop == ROP_COPY ? v : verk(holv(kz, i), v, rop));
        }
        schreibf(x * pb, y + r, kz, nb);
    }
}
static void t_get(short x, short y, short w, short h, BYTE FAR *dst, WORD dstbytes)
{
    WORD r;
    for (r = 0; r < (WORD)h; r++, dst += dstbytes) lies(x * pb, y + r, dst, (WORD)w * pb);
}
static void t_copy(short sx, short sy, short w, short h, short dx, short dy)
{
    short r, st = 1, y0 = 0; WORD nb = (WORD)w * pb;
    if (dy > sy) { st = -1; y0 = h - 1; }
    for (r = y0; r >= 0 && r < h; r += st) { lies(sx * pb, sy + r, kz2, nb); schreibf(dx * pb, dy + r, kz2, nb); }
}

/* Mauszeiger 16x16 (UND/XOR): UND 0 -> schwarz, XOR 1 -> umkehren */
static BYTE tcsv[16][64], tc_on, tc_h, tc_w;
static WORD tc_x, tc_y;
static void t_crest(void)
{
    WORD r;
    if (!tc_on) return;
    for (r = 0; r < tc_h; r++) schreibf(tc_x * pb, tc_y + r, tcsv[r], tc_w * pb);
    tc_on = 0;
}
static void t_cursor(short x, short y, const BYTE FAR *mb)
{
    WORD r, k;
    t_crest();
    tc_x = (WORD)x; tc_y = (WORD)y;
    tc_h = (BYTE)(H - y < 16 ? H - y : 16); tc_w = (BYTE)(W - x < 16 ? W - x : 16);
    for (r = 0; r < tc_h; r++) {
        lies(x * pb, y + r, tcsv[r], tc_w * pb);
        memcpy(kz2, tcsv[r], tc_w * pb);
        for (k = 0; k < tc_w; k++) {
            BYTE m = (BYTE)(0x80 >> (k & 7));
            if (!(mb[2 * r + (k >> 3)] & m)) setv(kz2, k, pix[0]);
            if (mb[32 + 2 * r + (k >> 3)] & m) setv(kz2, k, holv(kz2, k) ^ pweiss);
        }
        schreibf(x * pb, y + r, kz2, tc_w * pb);
    }
    tc_on = 1;
}

/* ---- Fassung-1-Erweiterung GFXDRVR (T4): roh retten (Menue-Hintergruende), Symbole mit Maske --------------- */
static WORD RDEXPORT d_rohgr(short x, short w) { (void)x; return (WORD)w * pb; }
static void RDEXPORT d_rohget(short x, short y, short w, short h, BYTE FAR *z, WORD bpr)
{
    WORD r;
    for (r = 0; r < (WORD)h; r++, z += bpr) lies(x * pb, y + r, z, (WORD)w * pb);
}
static void RDEXPORT d_rohput(short qx, short qy, short qw, short qh, const BYTE FAR *z, WORD bpr, short x0, short w0)
{
    WORD r;
    (void)w0; z += (WORD)(qx - x0) * pb;
    for (r = 0; r < (WORD)qh; r++, z += bpr) schreibf(qx * pb, qy + r, z, (WORD)qw * pb);
}
/* Symbol: Quelle 8 Bit (VESA-Farben, RDKX legt Symbole bei 8, 16, 32 Bit so an), nur Punkte mit Maskenbit */
static void RDEXPORT d_symput(short x, short y, short w, short h, const BYTE FAR *s, WORD sbpr, WORD unten, const BYTE FAR *m, WORD mbpr, WORD mbit)
{
    WORD r, i, b;
    (void)unten;
    for (r = 0; r < (WORD)h; r++, s += sbpr, m += mbpr) {
        lies(x * pb, y + r, kz, (WORD)w * pb);
        for (i = 0; i < (WORD)w; i++) {
            b = i + mbit;
            if (!(m[b >> 3] & (0x80 >> (b & 7)))) continue;
            if (pb == 1) kz[i] = s[i]; else setv(kz, i, pal8[s[i]]);
        }
        schreibf(x * pb, y + r, kz, (WORD)w * pb);
    }
}
