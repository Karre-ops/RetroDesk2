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

/* Chip (22.12.2026): c_* geben Fuellen, Muster, 1-Bit-Ausgabe, Text und Zeiger an den Kartentreiber (kf, KF_*); liefern
 * sie 0, zeichnet die Software. Vor jedem Zugriff der CPU auf den Bildspeicher wartet va() auf den Chip (offen). */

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
    static BYTE vor[16]; WORD i, n; BYTE k = (BYTE)(((BYTE)v ^ (BYTE)(v >> 8) ^ (BYTE)(v >> 16) ^ (BYTE)(v >> 4)) & 15);   /* zuletzt gefundene Nummern, vor Gebrauch geprueft */
    if (pix[i = vor[k]] == v) return i;
    for (i = 0; i < 256; i++) if (pix[i] == v) return vor[k] = (BYTE)i;
    for (n = 0; n < 240; n++) {
        i = naechst; naechst = (BYTE)(naechst == 255 ? 16 : naechst + 1);
        if (!lebt(i)) break;
    }
    pix[i] = v; return vor[k] = (BYTE)i;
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

/* ---- Chipweg ------------------------------------------------------------------------------------------------ */
#define PW(n) (pb > 1 ? pix[(BYTE)(n)] : (DWORD)(BYTE)(n))             /* Farbnummer -> Punktwert */
#define UMK (pb > 1 ? pweiss : 0x0FUL)                                  /* umkehren = XOR damit */
static BYTE c_box(short x0, short y0, short x1, short y1, WORD farbe, const BYTE FAR *mu, WORD rop)
{
    DWORD f = PW(farbe);
    if (rop == ROP_NOT) { f = UMK; mu = 0; rop = ROP_XOR; }            /* wie zeile(): Muster zaehlt nicht */
    if (rop == ROP_MASK) rop = ROP_COPY;           /* wie zeile(): Muster deckt */
    if (rop != ROP_COPY && (mu || !(kf & KF_ROP))) return 0;
    if (!mu) { if (!(kf & KF_FUELL)) return 0; kt->fuell(x0, y0, x1, y1, f, rop); }
    else { if (!(kf & KF_MUSTER)) return 0; kt->muster(x0, y0, x1, y1, mu, f, PW(farbe >> 8), rop); }
    offen = 1; return 1;
}
static BYTE c_put(short x, short y, short w, short h, const BYTE FAR *src, WORD srcbytes, WORD srcbpp, WORD rop, WORD fg, WORD bg)
{
    if (w <= 0 || h <= 0) return 1;
    if (rop == ROP_NOT) return c_box(x, y, x + w - 1, y + h - 1, 0, 0, ROP_NOT);
    if ((srcbpp & 0xFF) != 1 || !(kf & KF_EXPAND) || (rop != ROP_COPY && rop != ROP_MASK && !(kf & KF_ROP))) return 0;
    kt->expand(x, y, w, h, src, srcbytes, PW(fg), PW(bg), rop);
    offen = 1; return 1;
}
/* Text: die Zeichen Zeile fuer Zeile nebeneinander in kz, dann in einem Auftrag */
static BYTE c_glyphs(short x, short y, const WORD FAR *offs, WORD gseg, WORD h, WORD n, WORD fg, WORD bg, WORD rop)
{
    WORD i, r, m; BYTE *z; DWORD f = PW(fg), b = PW(bg);
    if (!(kf & KF_EXPAND) || (rop == ROP_XOR && !(kf & KF_ROP)) || !h || h > KZ) return 0;
    if (rop == ROP_XOR) { f = UMK; b = 0; } else if (rop != ROP_COPY) rop = ROP_MASK;
    while (n) {
        m = KZ / h; if (m > n) m = n;
        for (i = 0; i < m; i++) { const BYTE FAR *g = (const BYTE FAR *)MK_FP(gseg, offs[i]); z = kz + i; for (r = 0; r < h; r++, z += m) *z = g[r]; }
        kt->expand(x, y, m * 8, h, (const BYTE FAR *)kz, m, f, b, rop);
        x += m * 8; offs += m; n -= m;
    }
    offen = 1; return 1;
}
/* Selbsttest nach jedem Moduswechsel (22.12.2026): der Chip zeichnet links oben ein paar Punkte, die CPU liest sie zurueck.
   Stimmt etwas nicht (falscher Chip, Register nicht erreichbar, Zeitgrenze), zeichnet RDFB alles in Software. */
static void selbsttest(void)
{
    static const BYTE b[8] = { 0xA5, 0x3C, 0x5A, 0xC3, 0x0F, 0x96, 0xF0, 0x69 }; DWORD f = pb == 1 ? 0xC3 : pb == 2 ? 0x5AC3UL : 0x00A55AC3UL, g = f >> 1, v, s; WORD x, y; BYTE ok;
    memset(kz, 0, 48 * pb);
    for (y = 0; y < 6; y++) schreib(0, y, kz, 48 * pb);
    if (kf & KF_FUELL) kt->fuell(3, 1, 20, 1, f, ROP_COPY);
    if (kf & KF_KOPIE) { kt->kopie(0, 1, 12, 1, 30, 2); kt->kopie(30, 2, 12, 1, 34, 2); }   /* zweites ueberlappt nach rechts */
    if (kf & KF_EXPAND) { kt->expand(5, 3, 13, 2, b, 2, f, g, ROP_COPY); kt->expand(21, 3, 13, 2, b, 2, f, g, ROP_MASK); }
    if (kf & KF_MUSTER) kt->muster(2, 5, 17, 5, b, f, g, ROP_COPY);
    ok = (BYTE)!kt->warte(); bank = 0xFF;
    for (y = 0; y < 6 && ok; y++) {
        lies(0, y, (BYTE FAR *)kz, 48 * pb);
        for (x = 0; x < 48; x++) {
            v = pb == 1 ? kz[x] : holv(kz, x); s = 0;
            if (y == 1 && (kf & KF_FUELL) && x >= 3 && x <= 20) s = f;
            if (y == 2 && (kf & KF_FUELL) && (kf & KF_KOPIE) && (x == 33 || (x >= 37 && x < 46))) s = f;
            if ((y == 3 || y == 4) && (kf & KF_EXPAND)) {
                if (x >= 5 && x < 18) s = (b[(y - 3) * 2 + ((x - 5) >> 3)] & (0x80 >> ((x - 5) & 7))) ? f : g;
                if (x >= 21 && x < 34) s = (b[(y - 3) * 2 + ((x - 21) >> 3)] & (0x80 >> ((x - 21) & 7))) ? f : 0;
            }
            if (y == 5 && (kf & KF_MUSTER) && x >= 2 && x <= 17) s = (b[5] & (0x80 >> (x & 7))) ? f : g;
            if (v != s) { ok = 0; break; }
        }
    }
    if (!ok) { kf &= KF_ZEIGER; DbgPrint("RDFB: Chip besteht den Selbsttest nicht, alles in Software"); }
}
static BYTE zalt[64], zda;                         /* geladene Zeigerform */
static void c_cursor(short x, short y, const BYTE FAR *mb)              /* auch im Maus-Interrupt */
{
    if (!zda || _fmemcmp(mb, zalt, 64)) {
        if (offen) fertig();
        _fmemcpy(zalt, mb, 64); zda = 1;
        kt->zform(16, 16, mb, mb + 32); bank = 0xFF;
    }
    kt->zlage(x, y); kt->zan(1);
}

/* ---- Ablage im unsichtbaren Bildspeicher unter dem Bild: Streifen ganzer Zeilen, Bloecke ab Spalte 0 ---------------- */
#define NVS 12
static struct { WORD y, h; short x0, y0; } vs[NVS]; static WORD vrend;
static void vrneuan(void)
{
    DWORD z = ki.speicher > 1024 ? (ki.speicher - 1024) / bpl : 0;       /* letztes KB: Zeiger in Hardware */
    vrend = z > 4095 ? 4095 : (WORD)z;             /* die 2D-Einheiten rechnen mit 12 Bit */
    zda = 0;                                       /* vs bleibt: Bloecke gehoeren ihren Bitmaps auch nach DOS-Programm und Vollbild, nur der Inhalt ist weg */
}
/* Block einer BMP_ROH-Bitmap im Bildspeicher (RD3D im Fenster): Lage und Format melden; BitBlt zeigt ihn danach bei x, y (Schirm) */
WORD RDEXPORT d_ablage(HBMP b, short x, short y, ABLAGE FAR *a)
{
    WORD FAR *h = (WORD FAR *)MemLock(b); WORD r = h && (h[3] & 0x8000) ? (h[3] & 0xFF) - 1 : NVS;   /* Kopf: w, h, bpp, bpr */
    if (h) MemUnlock(b);
    if (r >= NVS || !vs[r].h) return 0;
    vs[r].x0 = x; vs[r].y0 = y;
    if (a) { a->adr = mul32(vs[r].y, bpl); a->zeile = bpl; a->zeilen = vs[r].h; a->bpp = pb * 8; a->gruen = km.gbit; }
    return 1;
}
static WORD RDEXPORT d_vrneu(short w, short h)
{
    WORD i, k, y = H, frei;
    for (i = 0; i < NVS && vs[i].h; i++) ;
    if (i == NVS || w <= 0 || h <= 0 || w > W) return 0;
    do {
        if (y + h > vrend) return 0;
        for (frei = 1, k = 0; k < NVS; k++) if (vs[k].h && y < vs[k].y + vs[k].h && vs[k].y < y + h) { y = vs[k].y + vs[k].h; frei = 0; break; }
    } while (!frei);
    vs[i].y = y; vs[i].h = h; return i + 1;
}
static void RDEXPORT d_vrfrei(WORD n) { if (n >= 1 && n <= NVS) vs[n - 1].h = 0; }
static void RDEXPORT d_copy(short sx, short sy, short w, short h, short dx, short dy);

/* ---- Fassung-1-Erweiterung GFXDRVR (T4): roh retten (Menue-Hintergruende), Symbole mit Maske --------------- */
static WORD RDEXPORT d_rohgr(short x, short w) { (void)x; return (WORD)w * pb; }
static void RDEXPORT d_rohget(short x, short y, short w, short h, BYTE FAR *z, WORD bpr)
{
    WORD r;
    if (bpr & 0x8000) { r = (bpr & 0xFF) - 1; if (r < NVS && vs[r].h) { vs[r].x0 = x; vs[r].y0 = y; d_copy(x, y, w, h, 0, vs[r].y); } return; }
    for (r = 0; r < (WORD)h; r++, z += bpr) lies(x * pb, y + r, z, (WORD)w * pb);
}
static void RDEXPORT d_rohput(short qx, short qy, short qw, short qh, const BYTE FAR *z, WORD bpr, short x0, short w0)
{
    WORD r;
    if (bpr & 0x8000) { r = (bpr & 0xFF) - 1; if (r < NVS && vs[r].h) d_copy(qx - vs[r].x0, vs[r].y + (qy - vs[r].y0), qw, qh, qx, qy); return; }
    (void)w0; z += (WORD)(qx - x0) * pb;
    for (r = 0; r < (WORD)qh; r++, z += bpr) schreibf(qx * pb, qy + r, z, (WORD)qw * pb);
}
/* Symbol: Quelle 8 Bit (VESA-Farben, RDKX legt Symbole bei 8, 16, 32 Bit so an), nur Punkte mit Maskenbit */
static void RDEXPORT d_symput(short x, short y, short w, short h, const BYTE FAR *s, WORD sbpr, WORD unten, const BYTE FAR *m, WORD mbpr, WORD mbit)
{
    WORD r, i, b, n;
    (void)unten;
    for (r = 0; r < (WORD)h; r++, s += sbpr, m += mbpr) {
        for (i = n = 0; i <= (WORD)w; i++) {       /* deckende Stuecke am Stueck schreiben, nie lesen: Lesen ist auf PCI-Karten viel langsamer (22.12.2026) */
            b = i + mbit;
            if (i < (WORD)w && (m[b >> 3] & (0x80 >> (b & 7)))) { if (pb == 1) kz[n] = s[i]; else setv(kz, n, pal8[s[i]]); n++; }
            else if (n) { schreibf((x + i - n) * pb, y + r, kz, n * pb); n = 0; }
        }
    }
}
