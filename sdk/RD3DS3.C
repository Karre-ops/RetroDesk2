/* RD3DS3.C - RD3D-Treiber fuer S3 ViRGE (3D-Einheit "S3d"), 22.12.2026 (docs/S3.md, Stufe S6).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Vollbild und Fenster (Schreibtisch mit S3V.DRV in 15 Bit), linearer Bildspeicher in 15 Bit (1555, die einzige Tiefe mit Nebel, Mischen und eigener Z-Pruefung, die der
 * Chip und VESA gemeinsam haben). Bildspeicher: sichtbares Bild, Rueckpuffer, Z-Puffer (je zeile * h), dahinter Texturen.
 * Farbregel von RD3D: Farbe = Nebelfarbe + (Rampe - Nebelfarbe) * hell * s * nebel. Das ist genau die Nebelrechnung des
 * Chips: Texel = Rampenfarbe mit hell, Alpha der Ecke = s * nebel, Nebelfarbe im Register. Ohne Textur: Farbe je Ecke.
 * R3S_ALPHA mischt echt zu etwa 50 % (die Software rastert). Nebel und Licht gelten je Ecke, nicht je Bildpunkt.
 * Bedeutung der Register nach X.Org xf86-video-s3virge (MIT/X11), Mesa 6.5 s3v (nur Fakten) und DOSBox-X 2026.12.01
 * (vga_s3d.cpp, GPL-2.0); kein Code uebernommen. Geprueft nur in DOSBox-X, nie auf echter Karte.
 * Selbsttest beim Oeffnen und Zeitgrenze beim Warten: geht etwas schief, zeichnet RD3D in Software. */
#include "RD3D.H"
#include "RD32INT.H"
void r3d_stufen(const R3DVERT *a, const R3DVERT *b, const R3DVERT *c, int persp, FIX *lv);   /* RD3D.C */

static void outw(WORD p, WORD v);
#pragma aux outw = "out dx, ax" parm [dx] [ax];
static void outb(WORD p, BYTE v);
#pragma aux outb = "out dx, al" parm [dx] [al];
static BYTE inb(WORD p);
#pragma aux inb = "in al, dx" parm [dx] value [al];
static BYTE cr(BYTE i) { outb(0x3D4, i); return inb(0x3D5); }
static void cw(BYTE i, BYTE v) { outw(0x3D4, (WORD)(i | (WORD)v << 8)); }

/* ---- Speicher: eigene Selektoren fuer Register und Bildspeicher (geht auch in Modulen und mit Speicherschutz) ---------- */
typedef struct { DWORD edi, esi, ebp, res, ebx, edx, ecx, eax; WORD fl, es, ds, fs, gs, ip, cs, sp, ss; } RMR;
static WORD selm, selv; static DWORD vlen;         /* Register (64 KB), Bildspeicher */
static BYTE vx, tot, a53, a66; static DWORD back, zpuf, texan, texend;
/* Fenster (22.12.2026): Rueckpuffer, Z und Texturen liegen in einem Block der Ablage von RDFB (BMP_ROH), der Schreibtisch laeuft in
   15 Bit. Der Chip zeichnet abwechselnd fuer den Schreibtisch; beide teilen sich die Basisregister, deshalb vor jedem Dreieck neu
   setzen und dabei nicht umschalten lassen (aus_, an_). */
static BYTE fen, still; static HBMP blk; static short bx, by;
DWORD aus_(void);
#pragma aux aus_ = "pushfd" "cli" "pop eax" value [eax];
void an_(DWORD f);
#pragma aux an_ = "push eax" "popfd" parm [eax];
static WORD zeile, hoehe, breite;
#define MM(o) (*(volatile DWORD __far *)(selm :> (void __near *)(DWORD)(o)))
#define VW(o) (*(volatile WORD __far *)(selv :> (void __near *)(DWORD)(o)))
#define TAKT (*(volatile WORD __far *)LOWP(0x46CUL))

static WORD selneu(DWORD phys, DWORD n)
{
    R32 r; DWORD lin; WORD s;
    r.eax = 0x0800; r.ebx = phys >> 16; r.ecx = phys & 0xFFFF; r.esi = n >> 16; r.edi = n & 0xFFFF; rd32_int31(&r);
    if (r.cf) return 0;
    lin = ((r.ebx & 0xFFFF) << 16) | (r.ecx & 0xFFFF);
    r.eax = 0x0000; r.ecx = 1; rd32_int31(&r); if (r.cf) return 0;
    s = (WORD)r.eax;
    r.eax = 0x0007; r.ebx = s; r.ecx = lin >> 16; r.edx = lin & 0xFFFF; rd32_int31(&r);
    if (!r.cf) { r.eax = 0x0008; r.ebx = s; r.ecx = (n - 1) >> 16; r.edx = (n - 1) & 0xFFFF; rd32_int31(&r); }
    if (r.cf) { r.eax = 0x0001; r.ebx = s; rd32_int31(&r); return 0; }
    return s;
}
static void selweg(WORD *s) { R32 r; if (*s) { r.eax = 0x0001; r.ebx = *s; rd32_int31(&r); *s = 0; } }
static DWORD lfbadr(WORD w, WORD h)                /* physische Adresse aus den Angaben zum 15-Bit-Modus */
{
    static VESAMODE l[64]; static RMR m; R32 r; WORD n = ScreenVesaList(l, 64), i; BYTE *z = (BYTE *)&m; BYTE __far *mi = TB + TB_XBUF + rd32_xp;
    for (i = 0; i < n; i++) if (l[i].w == w && l[i].h == h && l[i].bpp == 15) break;
    if (i == n) return 0;
    n = i; for (i = 0; i < sizeof m; i++) z[i] = 0;
    m.eax = 0x4F01; m.ecx = l[n].nr; m.es = (WORD)(rd32_tlin >> 4); m.edi = TB_XBUF + rd32_xp;
    r.eax = 0x0300; r.ebx = 0x10; r.ecx = 0; r.edi = (DWORD)&m; rd32_int31(&r);
    return r.cf || (WORD)m.eax != 0x004F ? 0 : *(DWORD __far *)(mi + 0x28);
}

/* ---- Erkennung und Warten ----------------------------------------------------------------------------------------------- */
static DWORD vram;                                 /* Bildspeicher in Bytes */
int r3ds3_da(void)                                 /* 1 = ViRGE gefunden (nur gepruefte Arten: ViRGE, ViRGE/VX) */
{
    BYTE a38, a39, a35, i, ok = 0; WORD id;
    if (!(inb(0x3CC) & 1)) return 0;
    i = inb(0x3D4); a38 = cr(0x38); a39 = cr(0x39);
    cw(0x38, 0); a35 = cr(0x35); cw(0x35, (BYTE)(a35 ^ 15));
    if (cr(0x35) == a35) {                         /* gesperrt nicht aenderbar, entsperrt schon: S3 */
        cw(0x38, 0x48); a35 = cr(0x35); cw(0x35, (BYTE)(a35 ^ 15)); ok = (BYTE)(((cr(0x35) ^ a35) & 15) == 15);
    }
    cw(0x35, a35);
    if (ok) {
        static const BYTE mb[8] = { 4, 0, 0, 0, 2, 0, 1, 0 };
        cw(0x39, 0xA5); id = (WORD)(cr(0x2D) << 8 | cr(0x2E)); ok = (BYTE)((cr(0x30) & 0xF0) == 0xE0 && (id == 0x5631 || id == 0x883D));
        vx = (BYTE)(id == 0x883D); vram = vx ? (DWORD)(((cr(0x36) >> 5) & 3) + 1) << 21 : (DWORD)mb[cr(0x36) >> 5] << 20;
        if (vram > 0x400000UL) vram = 0x400000UL;  /* Basisregister reichen bis 4 MB */
        if (!vram) ok = 0;
    }
    cw(0x39, a39); cw(0x38, a38); outb(0x3D4, i);
    return ok;
}
static int warten(BYTE n)                          /* n freie Eintraege, 0 = fertig; 1 = Zeitgrenze (gut 0,5 s) */
{
    WORD t, s; DWORD k; BYTE reg = (BYTE)(vx ? 0x63 : 0x66), v;
    if (tot) return 1;
    t = TAKT;
    for (k = 0; k < (fen ? 2000000UL : 20000000UL); k++) {   /* Fenster: Interrupts sind aus, der Takt steht */
        s = (WORD)MM(0x8504); if (n ? ((s >> 8) & 31) >= n : (s & 0x2000)) return 0;
        if ((WORD)(TAKT - t) > 10) break;
    }
    tot = 1; v = cr(reg); cw(reg, (BYTE)(v | 2)); for (k = 0; k < 1000; k++) inb(0x80); cw(reg, (BYTE)(v & ~2));
    return 1;
}
static void an(void)                               /* Register einschalten (auch nach jedem Moduswechsel) */
{
    BYTE reg = (BYTE)(vx ? 0x63 : 0x66);
    cw(0x38, 0x48); cw(0x39, 0xA5);
    cw(0x53, (BYTE)(cr(0x53) | 0x08)); cw(0x40, (BYTE)(cr(0x40) | 1)); cw(reg, (BYTE)(cr(reg) | 1));
}

/* ---- 2D-Einheit: Flaeche fuellen, kopieren (16 Bit je Punkt) ------------------------------------------------------------ */
static void fuell(DWORD basis, DWORD f)
{
    DWORD i = aus_();
    if (warten(9)) { an_(i); return; }
    MM(0xA4D8) = basis; MM(0xA4E4) = (DWORD)zeile << 16 | zeile; MM(0xA4E8) = 0xFFFFFFFFUL; MM(0xA4EC) = 0xFFFFFFFFUL;
    MM(0xA4F4) = f; MM(0xA504) = (DWORD)(breite - 1) << 16 | hoehe; MM(0xA50C) = 0;
    if (!warten(1)) MM(0xA500) = 0x06000124UL | 0xF0UL << 17;
    an_(i);
}
static void kopiere(DWORD von, DWORD nach)
{
    if (warten(8)) return;
    MM(0xA4D4) = von; MM(0xA4D8) = nach; MM(0xA4E4) = (DWORD)zeile << 16 | zeile;
    MM(0xA504) = (DWORD)(breite - 1) << 16 | hoehe; MM(0xA508) = 0; MM(0xA50C) = 0;
    if (!warten(1)) MM(0xA500) = 0x06000024UL | 0xCCUL << 17;
}

/* ---- Texturen: nach 1555 (deckend) oder 4444 (halb durchsichtig) umgerechnet im Bildspeicher ------------------------------- */
#define NTEX 32
typedef struct { const BYTE *t; DWORD sum, off; BYTE lg, halb; } TEXT_;   /* halb: Bit 0 4444 halb durchsichtig, 1 Kette, 2 mit Loch */
static TEXT_ tx[NTEX]; static WORD ntx; static DWORD texfrei; static WORD texnr; static int aktt = -1; static BYTE akth;
static void texweg(void) { ntx = 0; texfrei = texan; aktt = -1; }
static int textur(R3D *r, BYTE halb)               /* Platz der Textur, -1 = passt nicht */
{
    DWORD n = 1UL << (2 * r->tl), i, s = r->loch; const DWORD *q = (const DWORD *)r->tex; TEXT_ *t;
    if (aktt >= 0 && texnr == r->texnr && akth == halb) return aktt;
    if (r->tl > 9 || !r->tex) return -1;
    if (halb & 2) for (i = n >> 2; i; i >>= 2) n += i;   /* Kette: 4^n + ... + 1 */
    for (i = 0; i < n / 4; i++) s = (s << 1 | s >> 31) + q[i];   /* Inhalt kann sich unter derselben Adresse aendern */
    for (i = 0; i < ntx; i++) if (tx[i].t == r->tex && tx[i].lg == r->tl && tx[i].sum == s && tx[i].halb == halb) break;
    if (i == ntx) {
        if (ntx == NTEX || texfrei + 2 * n > texend) { texweg(); i = 0; }
        if (texfrei + 2 * n > texend || warten(0)) return -1;
        t = &tx[ntx]; t->t = r->tex; t->lg = r->tl; t->sum = s; t->halb = halb; t->off = texfrei; texfrei += (2 * n + 7) & ~7UL; ntx++;
        for (s = 0; s < n; s++) { WORD c = (WORD)r->tc[r->tex[s]];
            VW(t->off + s * 2) = (halb & 4) && r->tex[s] == r->loch ? 0 : (halb & 1) ? (WORD)(0x8000 | (c >> 3 & 0xF00) | (c >> 2 & 0xF0) | (c >> 1 & 15)) : (WORD)(0x8000 | c); }
    }
    aktt = (int)i; akth = halb; texnr = r->texnr;
    return aktt;
}

/* ---- Dreieck ---------------------------------------------------------------------------------------------------------------- */
#define NA 9
typedef struct { FIX x, y; long a[NA]; } ECKE;     /* a: B, G, R, Alpha (S8.7), Z (8 Nachkomma), U, V, W, Stufe */
typedef struct { ECKE e; } ECK;
#define HOCH(f) (((f) + 0xFFFF) >> 16)             /* aufrunden */
static long begrenzt(__int64 w, long g) { return w > g ? g : w < -g ? -g : (long)w; }
static void dreieck(const ECK *p, const ECK *q, const ECK *s, DWORD cmd, BYTE lg, DWORD tex)
{
    const ECK *t; long dx[NA], dy[NA], st[NA], x02, m02, m01, m12, x01, x12, ys, yb, yc, n01, n12, k, ri; __int64 d; DWORD o; WORD i;
    if (q->e.y > p->e.y) { t = p; p = q; q = t; }
    if (s->e.y > q->e.y) { t = q; q = s; s = t; }
    if (q->e.y > p->e.y) { t = p; p = q; q = t; }  /* p unten, q Mitte, s oben: der Chip zeichnet von unten nach oben */
    ys = HOCH(p->e.y) - 1; yb = HOCH(q->e.y); yc = HOCH(s->e.y);
    if (yc < 0) yc = 0;
    if (yb < yc) yb = yc;
    if (ys > hoehe - 1) ys = hoehe - 1;
    if (yb > ys + 1) yb = ys + 1;
    n01 = ys + 1 - yb; n12 = yb - yc;
    if (n01 + n12 <= 0) return;
    d = ((__int64)(q->e.x - p->e.x) * (s->e.y - p->e.y) - (__int64)(s->e.x - p->e.x) * (q->e.y - p->e.y)) >> 16;
    if (!d) return;
    /* Kanten: Steigung je Zeile nach oben in 11.20 */
#define STEIG(a, b) (a->e.y - b->e.y > 0 ? begrenzt(((__int64)(b->e.x - a->e.x) << 20) / (a->e.y - b->e.y), 0x7FFFFFFFL) : 0)
#define BEI(a, m, zl) ((long)((__int64)a->e.x * 16 + (((__int64)(m) * (a->e.y - ((zl) << 16))) >> 16)))
    m02 = STEIG(p, s); m01 = STEIG(p, q); m12 = STEIG(q, s);
    x02 = BEI(p, m02, ys); x01 = BEI(p, m01, ys); k = yb - 1; x12 = BEI(q, m12, k);
    ri = d < 0 ? 1 : -1;                           /* Mitte rechts der langen Kante: nach rechts zeichnen (y waechst nach unten, p unten) */
    for (i = 0; i < NA; i++) {
        long a0 = p->e.a[i], a1 = q->e.a[i], a2 = s->e.a[i]; __int64 gx, gy;
        gx = ((__int64)(a1 - a0) * (s->e.y - p->e.y) - (__int64)(a2 - a0) * (q->e.y - p->e.y)) / d;
        gy = ((__int64)(a2 - a0) * (q->e.x - p->e.x) - (__int64)(a1 - a0) * (s->e.x - p->e.x)) / d;
        /* Startwert auf der langen Kante in Zeile ys; je Zeile nach oben: -dy + Steigung * dx */
        st[i] = (long)(a0 + ((gx * ((x02 >> 4) - p->e.x) + gy * ((ys << 16) - p->e.y)) >> 16));
        dy[i] = (long)(((gx * m02) >> 20) - gy); dx[i] = (long)(gx * ri);
    }
    for (i = 0; i < 4; i++) { st[i] = st[i] < 0 ? 0 : st[i] > 0x7FFF ? 0x7FFF : st[i]; dx[i] = begrenzt(dx[i], 0x7FFF); dy[i] = begrenzt(dy[i], 0x7FFF); }
    if (warten(15)) return;
    MM(0xB53C) = (DWORD)(WORD)dx[1] << 16 | (WORD)dx[0]; MM(0xB540) = (DWORD)(WORD)dx[3] << 16 | (WORD)dx[2];
    MM(0xB544) = (DWORD)(WORD)dy[1] << 16 | (WORD)dy[0]; MM(0xB548) = (DWORD)(WORD)dy[3] << 16 | (WORD)dy[2];
    MM(0xB54C) = (DWORD)st[1] << 16 | (WORD)st[0]; MM(0xB550) = (DWORD)st[3] << 16 | (WORD)st[2];
    MM(0xB554) = (DWORD)dx[4] << 7; MM(0xB558) = (DWORD)dy[4] << 7; MM(0xB55C) = st[4] < 0 ? 0 : (DWORD)st[4] << 7;
    if (lg != 0xFF) {
        o = (cmd >> 27 & 15) == 6 ? 0 : 11 - lg;   /* U, V: 2^27 = ganze Textur; perspektivisch schon mit W malgenommen */
        if (warten(15)) return;
        MM(0xB4EC) = tex; MM(0xB504) = 0; MM(0xB508) = 0;
        MM(0xB51C) = (DWORD)dx[6] << o; MM(0xB520) = (DWORD)dx[5] << o; MM(0xB528) = (DWORD)dy[6] << o; MM(0xB52C) = (DWORD)dy[5] << o;
        MM(0xB534) = (DWORD)st[6] << o; MM(0xB538) = (DWORD)st[5] << o;
        MM(0xB50C) = dx[7]; MM(0xB510) = dy[7]; MM(0xB514) = st[7];
        MM(0xB518) = dx[8]; MM(0xB524) = dy[8]; MM(0xB530) = st[8] < 0 ? 0 : st[8];
    }
    if (warten(11)) return;
    MM(0xB4E4) = (DWORD)zeile << 16 | (lg != 0xFF ? 2UL << lg : zeile);
    MM(0xB560) = m12; MM(0xB564) = x12; MM(0xB568) = m01; MM(0xB56C) = x01; MM(0xB570) = m02; MM(0xB574) = x02;
    MM(0xB578) = ys; MM(0xB57C) = (ri > 0 ? 0x80000000UL : 0) | (DWORD)n01 << 16 | n12;
    MM(0xB500) = cmd;
}
static void basis(R3D *r)
{
    MM(0xB4D4) = zpuf; MM(0xB4D8) = back; MM(0xB4DC) = breite - 1; MM(0xB4E0) = hoehe - 1; MM(0xB4E8) = zeile;
    MM(0xB4F4) = (DWORD)r->nf[0] << 16 | (DWORD)r->nf[1] << 8 | r->nf[2];
}
static long faktor(R3D *r, const R3DVERT *v, FIX s)   /* Helligkeit mal Nebel: 0..32640 (255 in S8.7) */
{
    __int64 f = s < 0 ? 0 : s > FX(15) ? FX(15) : s;
    if (r->zustand & R3S_NEBEL) f = v->z <= r->nah ? f : v->z >= r->fern ? 0 : f * (r->fern - v->z) / (r->fern - r->nah);
    return (long)(f * 32640 / FX(15));
}
static void misch(const ECK *a, const ECK *b, FIX x, ECK *e)   /* Punkt auf der Kante a-b bei x */
{
    __int64 n = x - a->e.x, d = b->e.x - a->e.x; WORD i;
    e->e.x = x; e->e.y = a->e.y + (FIX)((__int64)(b->e.y - a->e.y) * n / d);
    for (i = 0; i < NA; i++) e->e.a[i] = a->e.a[i] + (long)((__int64)(b->e.a[i] - a->e.a[i]) * n / d);
}
static WORD schneide(const ECK *q, WORD n, ECK *z, FIX x, int links)   /* Vieleck an der Senkrechten x abschneiden */
{
    WORD i, m = 0;
    for (i = 0; i < n; i++) {
        const ECK *a = &q[i], *b = &q[i + 1 == n ? 0 : i + 1]; int ia = links ? a->e.x >= x : a->e.x <= x, ib = links ? b->e.x >= x : b->e.x <= x;
        if (ia) z[m++] = *a;
        if (ia != ib) misch(a, b, x, &z[m++]);
    }
    return m;
}
static void s3_tri(R3D *r, const R3DVERT *a, const R3DVERT *b, const R3DVERT *c)
{
    static ECK e[8], g[8]; const R3DVERT *v[3]; WORD i, k, n = 3, z = r->zustand; int t = -1; DWORD cmd; FIX um, vm, lv[3]; BYTE lg = 0xFF, per = (BYTE)((z & R3S_TEXTUR) && (z & R3S_PERSP)), ta = (BYTE)(((z & R3S_ALPHA) ? 1 : 0) | ((z & R3S_MIP) ? 2 : 0) | ((z & R3S_LOCH) ? 4 : 0));
    if (tot || still) return;
    v[0] = a; v[1] = b; v[2] = c;
    if ((z & R3S_TEXTUR) && (t = textur(r, ta)) < 0) return;
    cmd = 0x80000000UL | 1UL << 2 | 2;             /* 3D, 16 Bit je Punkt, am Bild abschneiden */
    if (z & R3S_ZTEST) cmd |= 4UL << 20; else if (z & R3S_ZWRITE) cmd |= 7UL << 20; else cmd |= 3UL << 24;   /* naeher gewinnt; immer; ohne Z */
    if ((z & R3S_ZWRITE) && !(t >= 0 && (z & R3S_LOCH))) cmd |= 1UL << 23;
    if ((z & R3S_ALPHA) || (t >= 0 && (z & R3S_LOCH))) cmd |= 2UL << 18;           /* mischen mit dem Alpha von Texel bzw. Ecke */
    if (t >= 0) { lg = r->tl; cmd |= (per ? 6UL : 2UL) << 27 | 1UL << 26 | 1UL << 17 | ((z & R3S_MIP) ? ((z & R3S_GLATT) ? 3UL : 0UL) : (z & R3S_GLATT) ? 6UL : 4UL) << 12 | (DWORD)lg << 8 | ((z & R3S_ALPHA) ? 1UL : 2UL) << 5; }
    um = a->u < b->u ? a->u : b->u; if (c->u < um) um = c->u;
    vm = a->v < b->v ? a->v : b->v; if (c->v < vm) vm = c->v;
    if (t >= 0 && (z & R3S_MIP)) r3d_stufen(a, b, c, per, lv);
    um &= ~((0x10000L << r->tl) - 1); vm &= ~((0x10000L << r->tl) - 1);   /* ganze Wiederholungen abziehen */
    for (i = 0; i < 3; i++) {
        long f = faktor(r, v[i], (z & R3S_GOURAUD) ? v[i]->s : a->s), h; const BYTE *p = r->rampe[r->farbe >> 4]; FIX tz = v[i]->z;
        e[i].e.x = v[i]->x - 0x8000; e[i].e.y = v[i]->y - 0x8000;   /* Bildpunkte in ihrer Mitte treffen */
        h = t >= 0 ? f : f * (r->farbe & 15) / 15;
        for (k = 0; k < 3; k++) e[i].e.a[2 - k] = ((long)r->nf[k] << 7) + ((long)p[k] - r->nf[k]) * h / 255;
        e[i].e.a[3] = t >= 0 ? f : 128 << 7;
        e[i].e.a[4] = (tz < 0 ? 0 : tz > 65535 ? 65535 : tz) << 8;
        e[i].e.a[5] = v[i]->u - um; e[i].e.a[6] = v[i]->v - vm; e[i].e.a[7] = 0; e[i].e.a[8] = 0;
        if (per) { e[i].e.a[5] = (long)((__int64)e[i].e.a[5] * v[i]->w >> 13); e[i].e.a[6] = (long)((__int64)e[i].e.a[6] * v[i]->w >> 13); e[i].e.a[7] = v[i]->w << 10; }   /* W 2^26, U und V 2^(19 + lg): so teilen ViRGE und VX */
        if (t >= 0 && (z & R3S_MIP)) { FIX l = lv[i] < 0 ? 0 : lv[i] > (FIX)r->tl << 16 ? (FIX)r->tl << 16 : lv[i]; e[i].e.a[8] = l << 11; }   /* Stufe S4.27 */
    }
    for (i = 0, k = 0; i < 3; i++) if (e[i].e.x < FX(-1900) || e[i].e.x > FX(1900)) k = 1;
    if (k) { n = schneide(e, n, g, FX(-8), 1); n = schneide(g, n, e, (FIX)(breite + 8) << 16, 0); }   /* x hat nur 11 Bit vor dem Komma */
    for (i = 2; i < n; i++) {
        DWORD fl = 0; if (fen) { if (warten(15)) return; fl = aus_(); if (!warten(15)) basis(r); }
        dreieck(&e[0], &e[i - 1], &e[i], cmd, lg, t >= 0 ? tx[t].off : 0);
        if (fen) an_(fl);
    }
}

static void s3_linie(R3D *r, const R3DVERT *a, const R3DVERT *b)   /* zwei schmale Dreiecke: der Linienbefehl kennt weniger Zustaende */
{
    R3DVERT q[4]; FIX x = b->x - a->x, y = b->y - a->y; int flach = (x < 0 ? -x : x) > (y < 0 ? -y : y); WORD i, z = r->zustand;
    for (i = 0; i < 4; i++) { q[i] = i == 0 || i == 3 ? *a : *b; if (flach) q[i].y += i < 2 ? -0x8000 : 0x8000; else q[i].x += i < 2 ? -0x8000 : 0x8000; }
    r->zustand = z & ~(R3S_TEXTUR | R3S_ALPHA); s3_tri(r, &q[0], &q[1], &q[2]); s3_tri(r, &q[0], &q[2], &q[3]); r->zustand = z;
}
void r3ds3_neu(R3D *r);
/* ---- Oeffnen, Selbsttest, Zeigen ---------------------------------------------------------------------------------------------- */
static void s3_clear(R3D *r, BYTE farbe)
{
    if (fen) {                                     /* gehoert der Schirm gerade RD2? Ist der Block noch heil? */
        HDC d = GetDC(r->fenster); still = (BYTE)!d; if (d) ReleaseDC(r->fenster, d);
        if (still) return;
        if (VW(texend) != 0x5A3C) r3ds3_neu(r);
    }
    fuell(back, r->tc[farbe] & 0x7FFF); fuell(zpuf, 0xFFFF); }
void r3ds3_neu(R3D *r)                             /* nach R3dPalette: Farben und Texturen neu, Register wieder an (M_SCREENBACK) */
{
    DWORD fl; int w;
    if (tot) return;
    fl = aus_(); an(); w = warten(8); an_(fl); if (w) return;
    basis(r);
    texweg();
    if (fen) VW(texend) = 0x5A3C;                  /* Merkzeichen: nach DOS-Programm oder Vollbild ist der Block leer */
}
static int nah15(WORD a, WORD b)                   /* gleich bis auf eine Stufe je Farbe */
{
    WORD i; for (i = 0; i < 15; i += 5) { int d = (int)(a >> i & 31) - (int)(b >> i & 31); if (d > 1 || d < -1) return 0; } return 1;
}
static int selbsttest(R3D *r)
{
    static BYTE probe[64]; static const FIX xy[3][2] = { { FX(8), FX(8) }, { FX(40), FX(8) }, { FX(8), FX(40) } }; R3DVERT v[3]; WORD i, ok; const BYTE *tex = r->tex; BYTE tl = r->tl, tm = r->tm, f = r->farbe; WORD z = r->zustand;
#define P15(x, y) (VW(back + (DWORD)(y) * zeile + (x) * 2) & 0x7FFF)
    for (i = 0; i < 64; i++) probe[i] = (BYTE)(i & 4 ? 0xAF : 0xCF);
    for (i = 0; i < 3; i++) { v[i].x = xy[i][0]; v[i].y = xy[i][1]; v[i].z = 1000; v[i].u = (xy[i][0] - FX(8)) / 4; v[i].v = (xy[i][1] - FX(8)) / 4; v[i].s = FX(15); }
    s3_clear(r, 0); r->zustand = R3S_ZTEST | R3S_ZWRITE; r->farbe = 0xEF; s3_tri(r, &v[0], &v[1], &v[2]);
    for (i = 0; i < 3; i++) v[i].z = 2000;
    r->farbe = 0x9F; s3_tri(r, &v[0], &v[1], &v[2]);   /* weiter hinten: darf nichts aendern */
    ok = !warten(0) && nah15(P15(12, 12), (WORD)r->tc[0xEF]) && nah15(P15(8, 8), (WORD)r->tc[0xEF]) && nah15(P15(7, 12), (WORD)r->tc[0]) && nah15(P15(30, 30), (WORD)r->tc[0])
        && VW(zpuf + 12UL * zeile + 24) == 1000 && VW(zpuf + 30UL * zeile + 60) == 0xFFFF;
    for (i = 0; i < 3; i++) v[i].z = 500;
    r->tex = probe; r->tl = 3; r->tm = 7; r->texnr++; r->zustand = R3S_ZTEST | R3S_TEXTUR; s3_tri(r, &v[0], &v[1], &v[2]);
    ok = ok && !warten(0) && nah15(P15(12, 12), (WORD)r->tc[0xCF]) && nah15(P15(28, 10), (WORD)r->tc[0xAF]) && VW(zpuf + 12UL * zeile + 24) == 1000;
    r->tex = tex; r->tl = tl; r->tm = tm; r->texnr++; r->farbe = f; r->zustand = z; texweg();
    return ok;
}
static void s3_close(R3D *r)
{
    (void)r;
    if (selm && fen) warten(0);                    /* die uebrigen Einstellungen gehoeren dem Schreibtisch */
    else if (selm) { warten(0); cw(0x53, a53); cw((BYTE)(vx ? 0x63 : 0x66), a66); }
    selweg(&selm); selweg(&selv);
    if (blk) { BmpFree(blk); blk = 0; }
    fen = still = 0;
}
static int s3_open(R3D *r)                         /* Modus ist gesetzt; r->zeile, w, h, tc gelten */
{
    DWORD phys = fen ? lfbadr(640, 480) : lfbadr(r->w, r->h);
    tot = 0; selm = selv = 0; zeile = r->zeile; hoehe = r->h; breite = r->w; aktt = -1;
    if (!fen) { back = ((DWORD)zeile * hoehe + 7) & ~7UL; zpuf = back * 2; texan = back * 3; texend = vram; }
    vlen = vram;
    if (!phys || (zeile & 7) || zeile > 0xFF8 || texan + 32768UL > texend) { if (fen) s3_close(r); return 0; }   /* zu wenig Bildspeicher */
    cw(0x38, 0x48); cw(0x39, 0xA5); a53 = cr(0x53); a66 = cr((BYTE)(vx ? 0x63 : 0x66)); an();
    if (!(selm = selneu(phys + 0x1000000UL, 0x10000UL)) || !(selv = selneu(phys, vram))) { s3_close(r); return 0; }
    r3ds3_neu(r);
    if (tot || !selbsttest(r)) { s3_close(r); return 0; }
    if (!fen) fuell(0, 0);
    return 1;
}
/* Vor s3_open: Block in der Ablage holen; 0 = kein 15-Bit-Schreibtisch ueber den Kartentreiber oder kein Platz */
int r3ds3_fenster(R3D *r)
{
    ABLAGE a; WORD k, t; WORD gr = 0; HDC d = GetDC(r->fenster);
    if (d) { if (GetCaps(d, CAPS_FARBEN) > 256) gr = GetCaps(d, CAPS_W); ReleaseDC(r->fenster, d); }
    if (!gr || r->w > gr) return 0;
    for (k = 0; k < 4 && !blk; k++) { t = (WORD)((262144UL >> k) / (gr * 2UL)) + 2; if ((DWORD)r->h * 2 + t < 4000) blk = BmpCreate(r->w, (WORD)(r->h * 2 + t), BMP_ROH | BMP_NURVR); }
    if (!blk) return 0;
    bx = by = 0;
    if (!VollAblage(blk, 0, 0, &a) || a.bpp != 16 || a.gruen != 5) { BmpFree(blk); blk = 0; return 0; }
    r->zeile = a.zeile; back = a.adr; zpuf = back + (DWORD)a.zeile * r->h; texan = zpuf + (DWORD)a.zeile * r->h; texend = back + (DWORD)a.zeile * (a.zeilen - 1);
    fen = 1; still = 0; return 1;
}
static void s3_flip(R3D *r)
{
    HDC d, s; POINT p;
    if (!fen) { kopiere(back, 0); warten(0); return; }
    if (still || warten(0)) return;
    p.x = r->fx; p.y = r->fy; ClientToScreen(r->fenster, &p);
    if (p.x != bx || p.y != by) { if (!VollAblage(blk, p.x, p.y, 0)) return; bx = p.x; by = p.y; }   /* Fenster verschoben */
    if (!(d = GetDC(r->fenster))) return;
    if ((s = BmpDC(blk)) != 0) { BitBlt(d, r->fx, r->fy, r->w, r->h, s, 0, 0, ROP_COPY); DCFree(s); }   /* RDGDI schneidet an verdeckten Teilen ab, der Chip kopiert */
    ReleaseDC(r->fenster, d);
}
int r3ds3_tot(void) { return tot; }
BYTE r3ds3_punkt(R3D *r, WORD x, WORD y)           /* naechste Farbnummer (Tests) */
{
    WORD c, i; DWORD b = 0xFFFFFFFFUL; BYTE n = 0;
    if (warten(0)) return 0;
    c = P15(x, y);
    for (i = 0; i < 256; i++) { long R = (long)(c >> 10 & 31) - (long)(r->tc[i] >> 10 & 31), G = (long)(c >> 5 & 31) - (long)(r->tc[i] >> 5 & 31), B = (long)(c & 31) - (long)(r->tc[i] & 31); DWORD d = R * R + G * G + B * B; if (d < b) { b = d; n = (BYTE)i; } }
    return n;
}
const R3DDRV r3ds3 = { "S3 ViRGE", s3_open, s3_close, s3_clear, s3_tri, s3_flip, s3_linie };
