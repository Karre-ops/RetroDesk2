/* RDVOLL.C - RDVOLL.MOD: Zeichnen im Vollbild ueber die 2D-Einheit der Karte, sonst in Software (22.12.2026, docs/VOLLBILD.md).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Fuer Spiele: ScreenOpen, ScreenFill, ScreenCopy, ScreenSprite, ScreenLoad, ScreenFlip, ScreenClose (RD2.H). Geladen wird es erst
 * von ScreenOpen (sdk/VOLL2D.C im Programm), ScreenClose gibt es wieder frei; solange steht es in der API-Tabelle.
 * Karte: [System] Karte= (Kartentreiber, auch wenn der Schreibtisch mit einer anderen Grafikart laeuft), Beschleunigung= wie RDFB.
 * Koordinaten: 0..h-1 ist das Bild, das gerade gezeichnet wird (bei zwei Seiten das unsichtbare); ab S2_ABLAGE liegt die Ablage fuer Figuren und
 * Hintergruende, sie bleibt beim Bildwechsel stehen. Ziele werden am Bild bzw. an der Ablage abgeschnitten, Quellen muessen passen. */
#include <i86.h>
#include <conio.h>
#include <string.h>
#include "RD2.H"
#include "RD2ORD.H"
#include "RD2DRV.H"
#pragma intrinsic(inp, outp)

extern FARPROC FAR *_rd2api;
WORD vbe(WORD ax, WORD cx, void *p);              /* ES:DI = ds:p */
#pragma aux vbe = "push ds" "pop es" "push bp" "int 10h" "pop bp" parm [ax] [cx] [di] value [ax] modify [bx dx si es]
WORD vmode(WORD bx);
#pragma aux vmode = "mov ax,4F02h" "push bp" "int 10h" "pop bp" parm [bx] value [ax] modify [cx dx si di es]
static void (__far *vfkt)(void);                  /* Bankwechsel direkt im BIOS (Modusinfo 0Ch): ein INT 10h kostet unter dem RD2-Kern das Mehrfache */
void vruf(WORD dx);
#pragma aux vruf = "xor bx,bx" "push bp" "call dword ptr vfkt" "pop bp" parm [dx] modify [ax bx cx dx si di es]
void vint(WORD dx);
#pragma aux vint = "mov ax,4F05h" "xor bx,bx" "push bp" "int 10h" "pop bp" parm [dx] modify [ax bx cx si di es]
static void vbank(WORD dx) { if (vfkt) vruf(dx); else vint(dx); }
WORD vstart(WORD dx);                             /* erste sichtbare Zeile */
#pragma aux vstart = "mov ax,4F07h" "xor bx,bx" "xor cx,cx" "push bp" "int 10h" "pop bp" parm [dx] value [ax] modify [bx cx dx si di es]
DWORD mul32(WORD a, WORD b);
#pragma aux mul32 = "mul dx" parm [ax] [dx] value [dx ax] modify exact [ax dx]

#define PUF 4096                                  /* eine Zeile: 1024 Punkte mit 32 Bit */
static BYTE vb[512], z1[PUF];
static KARTE FAR *kt; static HMOD kmod; static KARTEINFO ki; static KMODE km;
static HWND wer; static BYTE offen, laeuft, pb; static WORD kf, seg, schritt, bank, H, vh, seiten, hinten, abl;   /* laeuft: Chip arbeitet; hinten: erste Zeile der Zeichenseite; abl: erste Zeile der Ablage */
static FARPROC alt[8]; static BYTE drin;

static void fertig(void) { laeuft = 0; if (kt->warte()) kf = 0; }
static BYTE __far *va(DWORD a)                    /* Adresse im Bildspeicher: Bank schalten */
{
    WORD b = (WORD)(a >> 16);
    if (laeuft) fertig();                         /* erst der Chip, dann die CPU */
    if (b != bank) { bank = b; if (kt) kt->bank(b * schritt); else vbank(b * schritt); }
    return (BYTE __far *)MK_FP(seg, (WORD)a);
}
static void lies(DWORD a, BYTE FAR *z, WORD n) { while (n) { BYTE __far *p = va(a); DWORD r = 0x10000UL - FP_OFF(p); WORD k = n > r ? (WORD)r : n; _fmemcpy(z, p, k); z += k; a += k; n -= k; } }
static void schreib(DWORD a, const BYTE FAR *q, WORD n) { while (n) { BYTE __far *p = va(a); DWORD r = 0x10000UL - FP_OFF(p); WORD k = n > r ? (WORD)r : n; _fmemcpy(p, q, k); q += k; a += k; n -= k; } }
static DWORD adr(short x, WORD zeile) { return mul32(zeile, km.zeile) + (WORD)x * pb; }   /* zeile: im Bildspeicher */
static WORD lage(short y) { return y < S2_ABLAGE ? hinten + y : abl + (y - S2_ABLAGE); }
/* Ziel abschneiden: 1 = etwas bleibt. sx, sy (Quelle) wandern mit. y0..y1 = Bild oder Ablage, je nachdem, wo y liegt */
static BYTE schnitt(short FAR *x, short FAR *y, short FAR *w, short FAR *h, short FAR *sx, short FAR *sy)
{
    short oben = *y < S2_ABLAGE ? 0 : S2_ABLAGE, unten = *y < S2_ABLAGE ? H : S2_ABLAGE + (vh - abl);   /* unter dem Bild ist nichts: Figuren duerfen hinauslaufen */
    if (*x < 0) { *w += *x; *sx -= *x; *x = 0; }
    if (*y < oben) { *h += *y - oben; *sy -= *y - oben; *y = oben; }
    if (*w > (short)km.w - *x) *w = km.w - *x;
    if (*h > unten - *y) *h = unten - *y;
    return (BYTE)(*w > 0 && *h > 0);
}
static BYTE quelle(short x, short y, short w, short h) { return (BYTE)(x >= 0 && y >= 0 && x + w <= (short)km.w && (y < S2_ABLAGE ? y + h <= (short)H : y - S2_ABLAGE + h <= (short)(vh - abl))); }
static void setv(BYTE *b, WORD k, DWORD v) { if (pb == 1) b[k] = (BYTE)v; else if (pb == 2) ((WORD *)b)[k] = (WORD)v; else ((DWORD *)b)[k] = v; }
static BYTE gleich(const BYTE *b, WORD k, DWORD v) { return (BYTE)(pb == 1 ? b[k] == (BYTE)v : pb == 2 ? ((const WORD *)b)[k] == (WORD)v : ((((const DWORD *)b)[k] ^ v) & 0xFFFFFFUL) == 0); }

/* ---- Aufrufe ------------------------------------------------------------------------------------------------------ */
static void fuell(short x, WORD y, short w, short h, DWORD f)     /* y ab hier: Zeile im Bildspeicher */
{
    WORD i;
    if (kf & KF_FUELL) { kt->fuell(x, y, x + w - 1, y + h - 1, f, ROP_COPY); laeuft = 1; return; }
    for (i = 0; i < (WORD)w; i++) setv(z1, i, f);
    for (; h; h--, y++) schreib(adr(x, y), z1, w * pb);
}
static void kopie(short sx, WORD sy, short w, short h, short dx, WORD dy)
{
    short i;
    if (kf & KF_KOPIE) { kt->kopie(sx, sy, w, h, dx, dy); laeuft = 1; return; }
    for (i = 0; i < h; i++) { WORD k = sy >= dy ? i : h - 1 - i; lies(adr(sx, sy + k), z1, w * pb); schreib(adr(dx, dy + k), z1, w * pb); }
}
static void figur(short sx, WORD sy, short w, short h, short dx, WORD dy, DWORD durch)
{
    WORD a, e;
    if (kf & KF_DURCH) { kt->durch(sx, sy, w, h, dx, dy, durch); laeuft = 1; return; }
    for (; h; h--, sy++, dy++) {                  /* nur die sichtbaren Laeufe schreiben, das Ziel nie lesen */
        lies(adr(sx, sy), z1, w * pb);
        for (a = 0; a < (WORD)w; a = e) {
            while (a < (WORD)w && gleich(z1, a, durch)) a++;
            for (e = a; e < (WORD)w && !gleich(z1, e, durch); e++) ;
            if (e > a) schreib(adr(dx + a, dy), z1 + a * pb, (e - a) * pb);
        }
    }
}
void RDEXPORT v_Fill(short x, short y, short w, short h, DWORD f) { short sx = 0, sy = 0; if (offen && schnitt(&x, &y, &w, &h, &sx, &sy)) fuell(x, lage(y), w, h, f); }
void RDEXPORT v_Copy(short sx, short sy, short w, short h, short dx, short dy) { if (offen && schnitt(&dx, &dy, &w, &h, &sx, &sy) && quelle(sx, sy, w, h)) kopie(sx, lage(sy), w, h, dx, lage(dy)); }
void RDEXPORT v_Sprite(short sx, short sy, short w, short h, short dx, short dy, DWORD durch) { if (offen && schnitt(&dx, &dy, &w, &h, &sx, &sy) && quelle(sx, sy, w, h)) figur(sx, lage(sy), w, h, dx, lage(dy), durch); }
void RDEXPORT v_Load(short x, short y, short w, short h, const BYTE FAR *q, WORD zeile, WORD n)
{
    short sx = 0, sy = 0; WORD o;
    if (!offen || !q || !schnitt(&x, &y, &w, &h, &sx, &sy)) return;
    y = lage(y); o = sy * zeile + sx * pb;
    for (; h && o <= n && w * pb <= n - o; h--, y++, o += zeile) { schreib(adr(x, y), q + o, w * pb); if (o + zeile < o) break; }
}
WORD RDEXPORT v_Flip(WORD warten)                 /* gezeichnetes Bild zeigen; 1 = jetzt wird die andere Seite gezeichnet */
{
    WORD t = 0;
    if (!offen) return 0;
    if (laeuft) fertig();
    if (warten) while ((inp(0x3DA) & 8) && --t) ;   /* laufenden Ruecklauf abwarten: die neue Startzeile gilt ab dem naechsten */
    if (seiten == 2) vstart(hinten);
    if (warten) { for (t = 0; !(inp(0x3DA) & 8) && --t; ) ; }
    if (seiten != 2) return 0;
    hinten = hinten ? 0 : H;
    return 1;
}

/* ---- Oeffnen und Schliessen ------------------------------------------------------------------------------------------ */
static WORD farben(void)                          /* Modusinfo vb: 8, 16 oder 32 Bit mit beschreibbarem Fenster A; 0 = passt nicht */
{
    if ((vb[0] & 0x1B) != 0x1B || (vb[2] & 5) != 5 || !*(WORD *)(vb + 4) || *(WORD *)(vb + 4) > 64 || *(WORD *)(vb + 6) < 64) return 0;
    if (vb[0x19] == 8 && vb[0x1B] == 4) return 8;
    return vb[0x1B] == 6 && ((vb[0x19] == 16 && vb[0x21] != 5) || vb[0x19] == 32) ? vb[0x19] : 0;
}
static BYTE bios(WORD w, WORD h, WORD bpp)        /* Modus ueber das VESA-BIOS, ohne Kartentreiber */
{
    static WORD l[96]; WORD FAR *q; WORD n = 0, i, gr;
    _fmemcpy(vb, "VBE2", 4);
    if (vbe(0x4F00, 0, vb) != 0x004F || vb[5] < 1) return 0;
    gr = *(WORD *)(vb + 18); q = *(WORD FAR **)(vb + 14);
    while (n < 96 && *q != 0xFFFF) l[n++] = *q++;
    for (i = 0; i < n; i++) if (vbe(0x4F01, l[i], vb) == 0x004F && *(WORD *)(vb + 0x12) == w && *(WORD *)(vb + 0x14) == h && farben() == bpp) break;
    if (i == n) return 0;
    km.w = w; km.h = h; km.bpp = bpp; km.zeile = *(WORD *)(vb + 0x10); km.nr = l[i];
    km.rbit = vb[0x1F]; km.rpos = vb[0x20]; km.gbit = vb[0x21]; km.gpos = vb[0x22]; km.bbit = vb[0x23]; km.bpos = vb[0x24];
    schritt = 64 / *(WORD *)(vb + 4); seg = *(WORD *)(vb + 8); if (!seg) seg = 0xA000;
    ki.speicher = (DWORD)gr << 16; *(DWORD *)&vfkt = *(DWORD *)(vb + 12);
    return (BYTE)(vmode(l[i]) == 0x004F);
}
static void karteweg(void) { if (kt) { kt->textmode(); kt->h.done(); kt = 0; } if (kmod) { ModFree(kmod); kmod = 0; } }
static BYTE laden(void)                           /* Kartentreiber laden; kt, kmod */
{
    static char n[14]; FARPROC f;
    ProfileGetStr("RD2.INI", "System", "Karte", "", n, sizeof n);
    if (!n[0] || !(kmod = ModLoad(n))) return 0;
    f = ModProc(kmod, 1); kt = f ? (KARTE FAR *)((void FAR * (RDAPI *)(void))f)() : 0;
    if (!kt || kt->h.typ != DRV_KARTE || kt->h.version < 0x0200 || kt->h.groesse < sizeof(KARTE) || !kt->bank || !kt->schritt || kt->schritt > 64 || kt->h.init(0)) { kt = 0; karteweg(); return 0; }
    return 1;
}
static BYTE karte(WORD w, WORD h, WORD bpp)       /* Modus ueber den Kartentreiber */
{
    static KMODE l[16]; WORD i, k, b = (WORD)ProfileGetInt("RD2.INI", "System", "Beschleunigung", 1);
    if (!b || !laden()) return 0;
    k = kt->modes((KMODE FAR *)l, 16);
    for (i = 0; i < k && !(l[i].w == w && l[i].h == h && l[i].bpp == bpp); i++) ;
    if (i == k || kt->setmode(l[i].nr)) { karteweg(); return 0; }
    km = l[i]; schritt = 64 / kt->schritt; seg = kt->fenster;
    kt->info((KARTEINFO FAR *)&ki); if (ki.speicher > 1024) ki.speicher -= 1024;   /* letztes KB: Zeiger in Hardware */
    if (kt->zan) kt->zan(0);
    kf = !kt->warte || ((ki.flags & KI_UNGEPRUEFT) && b < 2) ? 0 : kt->kf;
    return 1;
}
static void test(void)                            /* Selbsttest in der Ablage: jeder Teil des Chips gegen die erwarteten Bytes, sonst Software */
{
    static BYTE s[16 * 4]; WORD y = abl, i, nb = 16 * pb; DWORD a = pb == 1 ? 0x35 : pb == 2 ? 0x1235UL : 0x00123456UL, b = pb == 1 ? 0xCA : pb == 2 ? 0xEDCAUL : 0x00EDCBA9UL;
    if (vh < abl + 4) { kf = 0; return; }
    memset(z1, 0, nb); for (i = 0; i < 4; i++) schreib(adr(0, y + i), z1, nb);
    if (kf & KF_FUELL) {
        fuell(4, y, 8, 2, a); lies(adr(0, y + 1), s, nb);
        for (i = 0; i < 16; i++) setv(z1, i, i >= 4 && i < 12 ? a : 0);
        if (!kf || memcmp(s, z1, nb)) kf &= ~KF_FUELL;
    }
    for (i = 0; i < 16; i++) setv(z1, i, i & 1 ? a : b);
    schreib(adr(0, y), z1, nb);
    if (kf & KF_KOPIE) { kopie(0, y, 16, 1, 0, y + 2); lies(adr(0, y + 2), s, nb); if (!kf || memcmp(s, z1, nb)) kf &= ~KF_KOPIE; }
    if (kf & KF_DURCH) {
        memset(z1, 0, nb); schreib(adr(0, y + 3), z1, nb);
        figur(0, y, 16, 1, 0, y + 3, b); lies(adr(0, y + 3), s, nb);
        for (i = 0; i < 16; i++) setv(z1, i, i & 1 ? a : 0);
        if (!kf || memcmp(s, z1, nb)) kf &= ~KF_DURCH;
    }
}
WORD RDEXPORT v_Open(HWND w, SCREEN2D FAR *s); WORD RDEXPORT v_Close(HWND w); DWORD RDEXPORT v_Linear(void);
static void eintragen(BYTE an)                     /* beim Laden des Moduls ein, beim Schliessen aus */
{
    static const WORD nr[8] = { RDO_VollOpen, RDO_VollClose, RDO_ScreenFill, RDO_ScreenCopy, RDO_ScreenSprite, RDO_ScreenLoad, RDO_ScreenFlip, RDO_VollLinear }; WORD i;
    static const FARPROC f[8] = { (FARPROC)v_Open, (FARPROC)v_Close, (FARPROC)v_Fill, (FARPROC)v_Copy, (FARPROC)v_Sprite, (FARPROC)v_Load, (FARPROC)v_Flip, (FARPROC)v_Linear };
    if (drin == an) return;
    drin = an;
    for (i = 0; i < 8; i++) if (an) { alt[i] = _rd2api[nr[i]]; _rd2api[nr[i]] = f[i]; } else _rd2api[nr[i]] = alt[i];
}
/* 0 = geht nicht (LastError), 1 = offen, 2 = war schon offen und ist neu eingerichtet (nach M_SCREENBACK) */
WORD RDEXPORT v_Open(HWND w, SCREEN2D FAR *s)
{
    WORD war = offen, i; DWORD z;
    if (!s || s->groesse < sizeof(SCREEN2D)) { if (!offen) eintragen(0); SetLastError(RD_ERR_HANDLE); return 0; }
    if (!ScreenAcquire(w)) { if (!offen) eintragen(0); return 0; }
    offen = 0; laeuft = 0; kf = 0; karteweg(); bank = 0xFFFF; memset(&ki, 0, sizeof ki);
    if (!karte(s->w, s->h, s->bpp) && !bios(s->w, s->h, s->bpp)) {
        if (!war) eintragen(0);                   /* sonst raeumt ScreenClose auf */
        ScreenRelease(w); SetLastError(RD_ERR_NOTSUP); return 0;
    }
    bank = 0xFFFF; pb = (BYTE)((km.bpp + 7) / 8); H = km.h; wer = w;
    z = ki.speicher / km.zeile; vh = z > 4095 ? 4095 : (WORD)z;   /* die 2D-Einheiten rechnen mit 12 Bit */
    if (vh < H) vh = H;
    seiten = vh >= 2 * H && vstart(0) == 0x004F ? 2 : 1; hinten = seiten == 2 ? H : 0; abl = seiten * H;
    test();
    if (vh > abl) fuell(0, abl, km.w, vh - abl, 0);
    fuell(0, 0, km.w, abl, 0);
    s->zeile = km.zeile; s->seiten = seiten; s->ablage = vh - abl; s->chip = kf & (KF_FUELL | KF_KOPIE | KF_DURCH);
    s->speicher = ki.speicher; s->fbphys = ki.fbphys;
    s->rpos = km.rpos; s->rbit = km.rbit; s->gpos = km.gpos; s->gbit = km.gbit; s->bpos = km.bpos; s->bbit = km.bbit;
    for (i = 0; i < 23 && ki.chip[i]; i++) s->karte[i] = ki.chip[i];
    s->karte[i] = 0;
    DbgHex("RDVOLL: Chipteile", s->chip);
    offen = 1;
    return war ? 2 : 1;
}
WORD RDEXPORT v_Close(HWND w)                     /* 1 = war offen */
{
    if (w != wer) return 0;
    if (offen) { if (laeuft) fertig(); if (seiten == 2) vstart(0); karteweg(); ScreenRelease(w); }
    offen = 0; wer = 0; eintragen(0); return 1;
}
/* Fuer Programme, die selbst in den Bildspeicher zeichnen (RD2/32): Modus ist schon gesetzt, das BIOS bietet ihn nur mit Baenken an */
DWORD RDEXPORT v_Linear(void)
{
    DWORD a = 0;
    if (!offen) {
        if (ProfileGetInt("RD2.INI", "System", "Beschleunigung", 1) && laden()) { if (kt->linear) a = kt->linear(); kt->h.done(); kt = 0; ModFree(kmod); kmod = 0; }
        eintragen(0);
    }
    return a;
}
static void RDEXPORT ende(void) { offen = 0; eintragen(0); karteweg(); }
static struct { WORD n; FARPROC f[3]; } ext = { 3, { (FARPROC)ende, (FARPROC)v_Open, (FARPROC)v_Close } };
void FAR * RDAPI RdModInit(void) { eintragen(1); return &ext; }
