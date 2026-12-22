/* TAFEL3D.C - 3D-Testtafel (22.12.2026, Karsten): ein festes Bild fuer alle 3D-Funktionen bis DirectX 7, dazu ein Retro-PC.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * 21 Felder in vier Stufen. Unter jedem Feld steht, wer es gezeichnet hat (Chip, Software) oder "fehlt". Stufe 1 und 2 kann
 * RD3D; Stufe 3 und 4 kommen mit den Karten, die sie koennen. test/tafel3d.sh vergleicht jedes Feld Chip gegen Software.
 * Ablauf: jede Funktion einzeln gross (je 3 s), dann der drehende PC (8 s), am Ende bleibt die Tafel als Uebersicht stehen.
 * Tasten: Leertaste = weiter (auf der Tafel: von vorn), Esc = Ende. Befehlszeile: G = 800x600, T = gleich die Tafel, P = nur der PC, S = PC steht still, A = Ende, sobald die Tafel steht (Test). */
#include "RD3D.H"
#include "TEXTUR.H"
#define M(x) ((FIX)((x) * 65536.0))
#define MW 640
static R3D *r; static HINST hi; static BYTE ende, geparkt, steh, chip, autom; static R3DMAT m;
#define S_PC 12                                    /* Seite 0..11 = Funktion, 12 = PC, 13 = Tafel */
#define S_TAFEL 13
static WORD seite; static DWORD tseite; static BYTE fest; static WORD phase;   /* phase 0..1023: Bewegung im Einzelbild, auf der Tafel 0 */ static double zo = 1, ox, oy;   /* zo, ox, oy: Feld vergroessert */
static BYTE schrift[16384], kette[21848]; static FIX sk;   /* sk: Bildpunkte je Punkt der 640er-Tafel */
static FIX vx, vy, vs;                              /* Lage und Groesse des PCs im Bild */

/* ---- Hilfen im Bild (Koordinaten der 640er-Tafel) ---- */
static void eck(R3DVERT *e, double x, double y, FIX z, FIX u, FIX v, FIX s, double w) { e->x = FXMUL(M(ox + x * zo), sk); e->y = FXMUL(M(oy + y * zo), sk); e->z = z; e->u = u; e->v = v; e->s = s; e->w = M(w); }
static void viereck(const R3DVERT *q) { R3dTri(r, &q[0], &q[1], &q[2]); R3dTri(r, &q[0], &q[2], &q[3]); }
static void flaeche(double x, double y, double b, double h, FIX z, double u0, double v0, double u1, double v1, double s)
{
    R3DVERT q[4]; eck(&q[0], x, y, z, M(u0), M(v0), M(s), 1); eck(&q[1], x + b, y, z, M(u1), M(v0), M(s), 1); eck(&q[2], x + b, y + h, z, M(u1), M(v1), M(s), 1); eck(&q[3], x, y + h, z, M(u0), M(v1), M(s), 1); viereck(q);
}
static void entpacke(void) { WORD i, n, k; for (i = 0; i < sizeof texturen / sizeof texturen[0]; i++) { const BYTE *q = texturen[i].p; for (n = 0; n < 16384; q += 2) for (k = q[0]; k; k--) texturen[i].t[n++] = q[1]; } }
static void ladeschrift(void)                     /* SYS8.FNT -> Textur 16 x 16 Zeichen (32..255) */
{
    static BYTE f[2600]; char p[84]; SYSINFO si; WORD i = 0, c, y, x, n; short h; const BYTE *d;
    KernInfo(&si); while (si.home[i]) { p[i] = si.home[i]; i++; } if (i && p[i - 1] != '\\') p[i++] = '\\'; { const char *q = "SYS8.FNT"; while ((p[i++] = *q++) != 0) ; }
    for (i = 0; i < 16384; i++) schrift[i] = 0xFF;
    if ((h = FileOpen(p, 0)) < 0) return;
    n = FileRead(h, f, sizeof f); FileClose(h); if (n < 1000) return;
    n = f[12] - f[11] + 1; d = f + 27 + 3 * n;     /* Kopf 27, Breiten, Offsets */
    for (c = 32; c < 256; c++) for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) if (d[(c - f[11]) * 8 + y] & (0x80 >> x)) schrift[(((c >> 4) * 8 + y) << 7) + (c & 15) * 8 + x] = 0xAF;
}
static void text(double x, double y, LPCSTR t, BYTE hell)
{
    R3dZustand(r, R3S_TEXTUR | R3S_LOCH); R3dLoch(r, 0xFF); R3dTextur(r, schrift, 7);
    for (; *t; t++, x += 8) { BYTE c = (BYTE)*t; if (c > 32) flaeche(x, y, 8, 8, 0, (c & 15) * 8, (c >> 4) * 8, (c & 15) * 8 + 8, (c >> 4) * 8 + 8, hell); }
}
/* ---- Retro-PC ---- */
static void ecke(const R3DVEC *p, FIX u, FIX v, FIX s, R3DVERT *e) { R3DVEC t; R3dXform(&m, p, &t); R3dProj(r, &t, e, FX(14)); e->x = vx + FXMUL(e->x - ((FIX)r->w << 15), vs); e->y = vy + FXMUL(e->y - ((FIX)r->h << 15), vs); e->u = u; e->v = v; e->s = s; }
static void feld(const R3DVEC *a, const R3DVEC *b, const R3DVEC *c, const R3DVEC *d, const BYTE *tex)   /* a links oben, b rechts oben, c rechts unten, d links unten */
{
    R3DVERT v[4]; R3DVEC n, p, q, t; FIX s, l; __int64 k;
    p.x = b->x - a->x; p.y = b->y - a->y; p.z = b->z - a->z; q.x = d->x - a->x; q.y = d->y - a->y; q.z = d->z - a->z;
    n.x = FXMUL(p.y, q.z) - FXMUL(p.z, q.y); n.y = FXMUL(p.z, q.x) - FXMUL(p.x, q.z); n.z = FXMUL(p.x, q.y) - FXMUL(p.y, q.x);
    { R3DMAT o = m; o.m[0][3] = o.m[1][3] = o.m[2][3] = 0; R3dXform(&o, &n, &t); }
    l = (t.x < 0 ? -t.x : t.x) + (t.y < 0 ? -t.y : t.y) + (t.z < 0 ? -t.z : t.z); if (!l) return;
    s = FXDIV(FXMUL(t.z, M(-0.75)) + FXMUL(t.y, M(0.7)) + FXMUL(t.x, M(-0.3)), l);   /* Licht von vorn, oben, links */
    s = M(7) + FXMUL(s, FX(15)); if (s < FX(4)) s = FX(4); if (s > FX(15)) s = FX(15);
    ecke(a, 0, 0, s, &v[0]); ecke(b, FX(128), 0, s, &v[1]); ecke(c, FX(128), FX(128), s, &v[2]); ecke(d, 0, FX(128), s, &v[3]);
    k = (__int64)(v[1].x - v[0].x) * (v[2].y - v[0].y) - (__int64)(v[2].x - v[0].x) * (v[1].y - v[0].y); if (k <= 0) return;   /* Rueckseite */
    R3dZustand(r, R3S_ZTEST | R3S_ZWRITE | (tex ? R3S_TEXTUR | R3S_PERSP | R3S_GLATT : 0)); if (tex) R3dTextur(r, tex, 7); else R3dFarbe(r, 0x0F);
    viereck(v);
}
static void kasten(double x0, double x1, double y0, double y1, double z0, double z1, double ein, const BYTE *vorn, const BYTE *oben, const BYTE *seite)
{
    R3DVEC v[4], h[4]; int i; double X[4], Y[4]; X[0] = X[3] = x0; X[1] = X[2] = x1; Y[0] = Y[1] = y1; Y[2] = Y[3] = y0;
    for (i = 0; i < 4; i++) { v[i].x = M(X[i]); v[i].y = M(Y[i]); v[i].z = M(z0); h[i].x = M(X[i] + (i == 0 || i == 3 ? ein : -ein)); h[i].y = M(Y[i] + (i > 1 ? ein : -ein)); h[i].z = M(z1); }
    feld(&v[0], &v[1], &v[2], &v[3], vorn); feld(&h[1], &h[0], &h[3], &h[2], 0);
    feld(&h[0], &h[1], &v[1], &v[0], oben); feld(&v[3], &v[2], &h[2], &h[3], 0);
    feld(&h[0], &v[0], &v[3], &h[3], seite); feld(&v[1], &h[1], &h[2], &v[2], seite);
}
static void pc(WORD w)
{
    R3DMAT k; R3dDreh(&m, 0, w, 0); R3dDreh(&k, (WORD)(1024 - 62), 0, 0); R3dMal(&m, &k, &m); R3dVersch(&m, 0, M(-0.25), M(6.4));
    kasten(-2.0, 2.0, -1.0, -0.2, -1.4, 1.6, 0, t_front, 0, t_seite);
    kasten(-0.6, 0.6, -0.2, 0.0, -0.6, 0.8, 0, 0, 0, 0);
    kasten(-1.45, 1.45, 0.0, 2.35, -1.2, -0.5, 0, t_schirm, 0, 0);
    kasten(-1.35, 1.35, 0.1, 2.25, -0.5, 1.1, 0.45, 0, 0, t_seite);
    kasten(-1.9, 1.9, -1.0, -0.82, -3.0, -1.75, 0, 0, t_tasten, 0);
}
/* ---- Die Felder (x, y = linke obere Ecke, 96 x 76) ---- */
static void dreieck3(double x, double y, FIX z, FIX z2, BYTE f, double s0, double s1, double s2) { R3DVERT a, b, c; R3dFarbe(r, f); eck(&a, x + 48, y + 6, z2, 0, 0, M(s0), 1); eck(&b, x + 88, y + 70, z, 0, 0, M(s1), 1); eck(&c, x + 8, y + 70, z, 0, 0, M(s2), 1); R3dTri(r, &a, &b, &c); }
static double wiege(double w) { return (double)R3dSin(phase) / 65536.0 * w; }
static void boden(double x, double y, WORD zust, double wh)   /* Flaeche bis zum Horizont, vorn w = 1, hinten 0,1 */
{
    R3DVERT q[4]; double l = 128.0 - phase / 4.0, t = 128 * wh * 2 + l; if (!phase) l = 0, t = 128 * wh * 2; R3dZustand(r, (WORD)(R3S_TEXTUR | R3S_PERSP | zust));
    eck(&q[0], x + 36, y + 14, 500, 0, M(l), FX(15), 0.1); eck(&q[1], x + 60, y + 14, 500, M(128 * wh), M(l), FX(15), 0.1); eck(&q[2], x + 96, y + 76, 500, M(128 * wh), M(t), FX(15), 1); eck(&q[3], x, y + 76, 500, 0, M(t), FX(15), 1); viereck(q);
}
static void zeichne(WORD n, double x, double y)
{
    WORD i; R3DVERT a, b; double d = wiege(14);
    switch (n) {
    case 0: R3dZustand(r, 0); dreieck3(x, y, 0, 0, 0x5F, 15, 15, 15); break;
    case 1: R3dZustand(r, R3S_GOURAUD); dreieck3(x, y, 0, 0, 0xCF, 15, 0, 8); break;
    case 2: R3dZustand(r, R3S_ZTEST | R3S_ZWRITE); dreieck3(x, y, 9000, 9000, 0x4F, 15, 15, 15); R3dFarbe(r, 0x3F); { R3DVERT q[4]; { FIX z0 = 4000 + (FIX)(d * 250), z1 = 14000; eck(&q[0], x + 4, y + 26, z0, 0, 0, FX(15), 1); eck(&q[1], x + 92, y + 26, z1, 0, 0, FX(15), 1); eck(&q[2], x + 92, y + 52, z1, 0, 0, FX(15), 1); eck(&q[3], x + 4, y + 52, z0, 0, 0, FX(15), 1); viereck(q); } } break;
    case 3: R3dZustand(r, R3S_TEXTUR); R3dTextur(r, t_schirm, 7); flaeche(x + 12, y + 2, 72, 72, 0, 0, 0, 128, 128, 15); break;
    case 4: R3dZustand(r, 0); R3dFarbe(r, 0x5F); flaeche(x + 8, y + 8, 50, 40, 0, 0, 0, 0, 0, 15); R3dZustand(r, R3S_ALPHA); R3dFarbe(r, 0x4F); flaeche(x + 34 - (d > 0 ? d : -d), y + 26, 54, 42, 0, 0, 0, 0, 0, 15); break;
    case 5: R3dZustand(r, R3S_NEBEL); R3dFarbe(r, 0x4F); for (i = 0; i < 6; i++) flaeche(x + 4 + i * 15, y + 8, 13, 60, 8000 + i * 9000, 0, 0, 0, 0, 15); break;
    case 6: R3dTextur(r, t_karo, 7); boden(x, y, 0, 1); break;
    case 7: R3dZustand(r, R3S_TEXTUR); R3dTextur(r, t_schirm, 7); flaeche(x, y + 8, 46, 60, 0, 34, 40, 48, 58, 15); R3dZustand(r, R3S_TEXTUR | R3S_GLATT); flaeche(x + 50, y + 8, 46, 60, 0, 34, 40, 48, 58, 15); break;
    case 8: R3dTextur(r, kette, 7); boden(x, y, R3S_MIP | R3S_GLATT, 2); break;
    case 9: R3dZustand(r, R3S_GOURAUD); R3dFarbe(r, 0x4F); { R3DVERT q[4]; eck(&q[0], x, y, 0, 0, 0, FX(15), 1); eck(&q[1], x + 96, y, 0, 0, 0, FX(15), 1); eck(&q[2], x + 96, y + 76, 0, 0, 0, FX(3), 1); eck(&q[3], x, y + 76, 0, 0, 0, FX(3), 1); viereck(q); }
        R3dZustand(r, R3S_TEXTUR | R3S_LOCH); R3dLoch(r, 0xFF); R3dTextur(r, schrift, 7); flaeche(x + 20, y + 10, 56, 56, 0, 16, 40, 24, 48, 15); break;   /* "R" aus der Schrift */
    case 10: R3dZustand(r, R3S_TEXTUR); R3dTextur(r, t_logo, 7); flaeche(x, y, 96, 76, 0, phase / 8.0, phase / 8.0, 384 + phase / 8.0, 304 + phase / 8.0, 15); break;
    case 11: R3dZustand(r, 0); for (i = 0; i < 16; i++) { R3dFarbe(r, (BYTE)(i & 1 ? 0x4F : 0x2F)); eck(&a, x + 48, y + 38, 0, 0, 0, FX(15), 1); b = a; b.x += FXMUL(FXMUL(R3dCos((WORD)(i * 64 + phase)), M(44 * zo)), sk); b.y += FXMUL(FXMUL(R3dSin((WORD)(i * 64 + phase)), M(34 * zo)), sk); R3dLinie(r, &a, &b); } break;
    }
}
static void tafel(void)
{
    WORD n; double x, y; R3dZustand(r, 0); R3dFarbe(r, 0x3F); flaeche(0, 0, MW, 18, 0, 0, 0, 0, 0, 15);
    text(8, 5, StrGet(hi, 1), 15); text(400, 5, R3dTreiber(r), 15);
    for (n = 0; n < 21; n++) {
        x = 6 + (n % 6) * 106; y = 24 + (n / 6) * 114;
        R3dZustand(r, 0); R3dFarbe(r, 0x9F); flaeche(x - 2, y - 2, 100, 80, 0, 0, 0, 0, 0, 15); R3dFarbe(r, 0); flaeche(x, y, 96, 76, 0, 0, 0, 0, 0, 0);
        if (n < 12) zeichne(n, x, y); else { R3DVERT a, b; R3dZustand(r, 0); R3dFarbe(r, 0x6F); eck(&a, x + 30, y + 20, 0, 0, 0, FX(15), 1); eck(&b, x + 66, y + 56, 0, 0, 0, FX(15), 1); R3dLinie(r, &a, &b); eck(&a, x + 66, y + 20, 0, 0, 0, FX(15), 1); eck(&b, x + 30, y + 56, 0, 0, 0, FX(15), 1); R3dLinie(r, &a, &b); }
        text(x, y + 82, StrGet(hi, (WORD)(10 + n)), 15); text(x, y + 92, StrGet(hi, (WORD)(n >= 12 ? 4 : chip ? 2 : 3)), (BYTE)(n >= 12 ? 6 : 10));
    }
    text(6 + 3 * 106, 24 + 3 * 114 + 92, StrGet(hi, 5), 10);
}
static void kopf(LPCSTR t) { R3dZustand(r, 0); R3dFarbe(r, 0x3F); flaeche(0, 0, MW, 18, 0, 0, 0, 0, 0, 15); text(8, 5, StrGet(hi, 1), 15); text(400, 5, t, 15); text(80, 464, StrGet(hi, 7), 8); }
static void bild(WORD w)
{
    R3dClear(r, 0); vx = (FIX)r->w << 15; vy = (FIX)r->h << 15; vs = FX(1);
    if (seite < S_PC) {
        kopf(R3dTreiber(r)); R3dZustand(r, 0); R3dFarbe(r, 0x9F); flaeche(78, 28, 484, 384, 0, 0, 0, 0, 0, 15); R3dFarbe(r, 0); flaeche(80, 30, 480, 380, 0, 0, 0, 0, 0, 0);
        zo = 5; ox = 80; oy = 30; phase = steh ? 0 : (WORD)((TickCount() - tseite) * 1024 / 6000 & 1023); zeichne(seite, 0, 0); phase = 0; zo = 2; ox = 80; oy = 420; text(0, 0, StrGet(hi, (WORD)(10 + seite)), 15); zo = 1; ox = oy = 0; text(80, 442, StrGet(hi, (WORD)(chip ? 2 : 3)), 11);
    } else if (seite == S_PC) { kopf(R3dTreiber(r)); pc(w); }
    else { tafel(); vx = FXMUL(M(6 + 3 * 106 + 151), sk); vy = FXMUL(M(24 + 3 * 114 + 31), sk); vs = M(0.25); pc(w); }
    R3dFlip(r);
}
static void weiter(void) { seite = (WORD)(seite == S_TAFEL ? 0 : seite + 1); tseite = TickCount(); }
static DWORD RDCALLBACK proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    switch (msg) {
    case M_SCREENLOST: geparkt = 1; return 0;
    case M_SCREENBACK: ScreenRestore(); R3dPalette(r); geparkt = 0; return 0;
    case M_KEY: if (p1 == K_ESC) { ende = 1; return 0; } if (p1 == ' ') { weiter(); return 0; } break;
    case M_DESTROY: PostQuit(0); return 0;
    case M_PAINT: { PAINT ps; BeginPaint(w, &ps); EndPaint(w, &ps); } return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; MSG g; HWND w; WORD i, a = 90, bw = 640, bh = 480; const char *c; DWORD t0;
    (void)show; hi = inst; for (c = cmd; *c; c++) { if (*c == 'S') steh = 1; if (*c == 'G') bw = 800, bh = 600; if (*c == 'T') seite = S_TAFEL; if (*c == 'P') seite = S_PC, fest = 1; if (*c == 'A') autom = 1; }
    wc.name = "Tafel3d"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RGB(0, 0, 0);
    if (!RegisterClass(&wc)) return 1;
    w = CreateWindow("Tafel3d", StrGet(inst, 1), WS_TITLE | WS_BORDER | WS_VISIBLE, 40, 40, 240, 60, 0, 0, inst);
    if (!w || !ScreenAcquire(w)) return 2;
    if (!(r = R3dOpenVesa(w, bw, bh, 16)) && !(r = R3dOpenVesa(w, bw, bh, 8))) { ScreenRelease(w); MsgBox(0, StrGet(inst, 6), StrGet(inst, 1), MB_OK | MB_WARN); DestroyWindow(w); return 3; }
    chip = (BYTE)(R3dTreiber(r)[0] != 'S' || R3dTreiber(r)[1] != 'o'); sk = FXDIV(FX(r->w), FX(640));
    for (i = 0; i < 16; i++) R3dRampe(r, i, rampen[i][0], rampen[i][1], rampen[i][2]);
    R3dNebel(r, 16, 18, 34, 8000, 58000); R3dPalette(r); entpacke(); ladeschrift(); R3dMip(r, t_karo, 7, kette);
    DbgPrint(chip ? "TAFEL3D: Chip" : "TAFEL3D: Software"); t0 = tseite = TickCount();
    while (!ende) {
        while (PeekMessage(&g, 1)) { if (g.msg == M_QUIT) { ende = 1; break; } DispatchMessage(&g); }
        if (ende) break;
        if (geparkt) { WaitMessage(); continue; }
        if (!fest && seite != S_TAFEL && TickCount() - tseite > (seite == S_PC ? 8000UL : 3000UL)) weiter();
        bild(a); if (!steh) a = (WORD)(TickCount() * 1024 / 8000 & 1023);
        if (r->bilder == 2) { DbgHex("TAFEL3D: 2 Bilder in ms", TickCount() - t0); DbgPrint("TAFEL3D: bereit"); }
        if (autom && seite == S_TAFEL && r->bilder >= 5) ende = 1;
        TaskYield();
    }
    R3dClose(r); ScreenRelease(w); DestroyWindow(w); while (GetMessage(&g)) DispatchMessage(&g);
    return 0;
}
