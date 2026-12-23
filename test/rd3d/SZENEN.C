/* SZENEN.C - Pruefbilder fuer RD3D (test/rd3d.sh), 23.12.2026: jedes Feld eine Funktion, auf dem Entwicklungsrechner und in RD2 gleich.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD3D.H"
#include <math.h>
#define NSZENE 24
static const char *const szname[NSZENE] = { "Verlauf", "Tiefe", "Textur", "Perspektive", "Glatt", "Mip", "Trilin", "Alpha", "Addieren", "Alphatest", "Schluessel", "Nebel linear",
    "Nebel exp2", "Lightmap", "Glanz", "Lichter", "Kegel", "Stencil", "Spiegelung", "DOT3", "Kanten", "Abschneiden", "Rueckseiten", "Linien" };
static R3TEX *tkaro, *tlicht, *tloch, *tkugel, *tnorm; static WORD SW_, SH_;
static R3TEX *neu_(WORD n, WORD mip, int art)
{
    static DWORD b[64 * 64]; R3TEX *t = R3TexNeu(n, n, R3X_8888, mip); WORD x, y; if (!t) return 0;
    for (y = 0; y < n; y++) for (x = 0; x < n; x++) {
        float u = (x + 0.5f) / n * 2 - 1, v = (y + 0.5f) / n * 2 - 1, r = (float)sqrt(u * u + v * v); DWORD c = 0;
        switch (art) {
        case 0: c = (x / 8 + y / 8) & 1 ? 0xFFF0F0F0UL : 0xFF000000UL | (DWORD)(x * 4) << 16 | (DWORD)(y * 4) << 8 | 160; break;
        case 1: r = r > 1 ? 0 : 1 - r; c = 0xFF000000UL | (DWORD)(r * 255) << 16 | (DWORD)(r * 220) << 8 | (DWORD)(r * 160); break;
        case 2: c = r < 0.8f && r > 0.4f ? 0xFFFFC020UL : 0xFFFF00FFUL; break;
        case 3: c = v < 0 ? 0xFF000000UL | (DWORD)(120 - v * 100) << 16 | (DWORD)(160 - v * 90) << 8 | 255 : 0xFF000000UL | (DWORD)(120 - v * 80) << 16 | (DWORD)(80 - v * 50) << 8 | 20; break;
        case 4: { float a = (float)sin(x * 0.7854f) * 0.6f, e = (float)sin(y * 0.7854f) * 0.6f, l = 1 / (float)sqrt(a * a + e * e + 1);
            c = 0xFF000000UL | (DWORD)(128 + a * l * 127) << 16 | (DWORD)(128 + e * l * 127) << 8 | (DWORD)(128 + l * 127); } break;
        }
        b[y * n + x] = c;
    }
    if (art == 2) R3TexSchluessel(t, 0xFF00FFUL);
    R3TexLaden(t, b, 0); return t;
}
static void tl(R3TL *e, float x, float y, float z, float w, DWORD c, float u, float v) { e->x = x * SW_ / 320; e->y = y * SH_ / 240; e->z = z; e->rhw = 1 / w; e->farbe = c; e->glanz = 0xFF000000UL; e->u0 = e->u1 = u; e->v0 = e->v1 = v; }
static void blatt(float x, float y, float b, float h, float z, DWORD c, float n)   /* Rechteck, Textur n-mal */
{
    R3TL e[4]; tl(&e[0], x, y, z, 1, c, 0, 0); tl(&e[1], x + b, y, z, 1, c, n, 0); tl(&e[2], x + b, y + h, z, 1, c, n, n); tl(&e[3], x, y + h, z, 1, c, 0, n); R3Draw(R3P_FAECHER, e, 4);
}
static void boden(float n)                         /* Flaeche nach hinten, w 1 .. 10 */
{
    R3TL e[4]; tl(&e[0], 0, 240, 0, 1, 0xFFFFFFFFUL, 0, 0); tl(&e[1], 320, 240, 0, 1, 0xFFFFFFFFUL, 1, 0); tl(&e[2], 176, 40, 0.98f, 10, 0xFFFFFFFFUL, 1, n); tl(&e[3], 144, 40, 0.98f, 10, 0xFFFFFFFFUL, 0, n); R3Draw(R3P_FAECHER, e, 4);
}
#define KU 24
#define KV 12
static R3ECKE kue[(KU + 1) * (KV + 1)]; static WORD kui[KU * KV * 6];
static void kugel(void)
{
    WORD i, j, n = 0; float p = 3.14159265f;
    for (j = 0; j <= KV; j++) for (i = 0; i <= KU; i++) { R3ECKE *e = &kue[j * (KU + 1) + i]; float a = i * 2 * p / KU, b = j * p / KV;
        e->nx = e->x = (float)(sin(b) * cos(a)); e->ny = e->y = (float)cos(b); e->nz = e->z = (float)(sin(b) * sin(a)); e->farbe = 0xFFFFFFFFUL; e->u0 = (float)i / KU * 4; e->v0 = (float)j / KV * 2; e->u1 = e->u0; e->v1 = e->v0; }
    for (j = 0; j < KV; j++) for (i = 0; i < KU; i++) { WORD a = (WORD)(j * (KU + 1) + i), b = (WORD)(a + KU + 1); kui[n++] = a; kui[n++] = (WORD)(a + 1); kui[n++] = b; kui[n++] = (WORD)(a + 1); kui[n++] = (WORD)(b + 1); kui[n++] = b; }
    R3Draw3Index(R3P_DREIECKE, kue, (KU + 1) * (KV + 1), kui, n);
}
static void wuerfel(void)
{
    static const signed char f[6][3] = { { 0, 0, -1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } }; static const DWORD fb[6] = { 0xFFFF4040UL, 0xFF40FF40UL, 0xFF4040FFUL, 0xFFFFFF40UL, 0xFFFF40FFUL, 0xFF40FFFFUL }; int i, k;
    for (i = 0; i < 6; i++) {
        R3ECKE e[4]; float n[3], a[3], b[3]; n[0] = f[i][0]; n[1] = f[i][1]; n[2] = f[i][2]; a[0] = n[1]; a[1] = n[2]; a[2] = n[0]; b[0] = n[1] * a[2] - n[2] * a[1]; b[1] = n[2] * a[0] - n[0] * a[2]; b[2] = n[0] * a[1] - n[1] * a[0];
        for (k = 0; k < 4; k++) { float s = k == 1 || k == 2 ? 1.0f : -1.0f, t = k > 1 ? 1.0f : -1.0f; e[k].x = n[0] + a[0] * s + b[0] * t; e[k].y = n[1] + a[1] * s + b[1] * t; e[k].z = n[2] + a[2] * s + b[2] * t; e[k].nx = n[0]; e[k].ny = n[1]; e[k].nz = n[2]; e[k].farbe = fb[i]; e[k].u0 = e[k].u1 = (s + 1) / 2; e[k].v0 = e[k].v1 = (t + 1) / 2; }
        R3Draw3(R3P_FAECHER, e, 4);
    }
}
static void kamera(float w, float ax, float ay, float z) { R3MAT m, d; R3Blick(&m, 0, 0, 0, 0, 0, 1); R3Matrix(R3M_KAMERA, &m); R3Proj(&m, 0.9f, 4.0f / 3, 0.5f, 50); R3Matrix(R3M_PROJ, &m); R3Dreh(&m, ax, ay, 0); R3Gross(&d, w, w, w); R3Mal(&m, &d, &m); R3Versch(&d, 0, 0, z); R3Mal(&m, &m, &d); R3Matrix(R3M_WELT, &m); }
static void lampe(WORD n, WORD art, float x, float y, float z, float r, float g, float b, float gl)
{
    R3LICHT l; memset(&l, 0, sizeof l); l.art = art; l.x = x; l.y = y; l.z = z; l.rx = -x; l.ry = -y; l.rz = 4 - z; l.diffus.r = r; l.diffus.g = g; l.diffus.b = b; l.glanz.r = l.glanz.g = l.glanz.b = gl; l.a0 = 1; l.innen = 0.12f; l.aussen = 0.22f; l.abfall = 1; R3Licht(n, &l);
}
static void grundstand(void)                       /* alle Zustaende wie nach R3Open */
{
    static const WORD z[] = { R3Z_TIEFE, 1, R3Z_TIEFE_SCHREIBEN, 1, R3Z_TIEFE_VGL, R3V_KLEINERGL, R3Z_ATEST, 0, R3Z_MISCHEN, 0, R3Z_QUELLE, R3F_QALPHA, R3Z_ZIEL, R3F_1_QALPHA, R3Z_VERLAUF, 1, R3Z_GLANZ, 0, R3Z_NEBEL, 0, R3Z_WEG, 0,
        R3Z_OP0, R3O_MAL, R3Z_AOP0, R3O_MAL, R3Z_FILTER0, R3T_GLATT, R3Z_RAND0, 0, R3Z_OP1, 0, R3Z_AOP1, 0, R3Z_FILTER1, R3T_GLATT, R3Z_RAND1, 0, R3Z_ERZEUGE1, 0, R3Z_STENCIL, 0, R3Z_FARBE_SCHREIBEN, 1, R3Z_LICHT, 0, R3Z_UMGEBUNG, 0, R3Z_ECKFARBE, 1 }; WORD i;
    for (i = 0; i < sizeof z / 2; i += 2) R3Set(z[i], z[i + 1]); R3Tex(0, 0); R3Tex(1, 0); for (i = 0; i < 8; i++) R3Licht(i, 0);
}
static void vorbereiten(WORD w, WORD h) { SW_ = w; SH_ = h; tkaro = neu_(64, 1, 0); tlicht = neu_(64, 1, 1); tloch = neu_(64, 0, 2); tkugel = neu_(64, 0, 3); tnorm = neu_(64, 0, 4); }
static void szene(WORD n)
{
    R3TL e[8]; WORD i; R3MATERIAL m; grundstand(); R3Clear(R3C_FARBE | R3C_TIEFE | R3C_STENCIL, 0xFF203040UL, 1, 0);
    switch (n) {
    case 0: tl(&e[0], 160, 20, 0.5f, 1, 0xFFFF0000UL, 0, 0); tl(&e[1], 300, 220, 0.5f, 1, 0xFF00FF00UL, 0, 0); tl(&e[2], 20, 220, 0.5f, 1, 0xFF0000FFUL, 0, 0); R3Draw(R3P_DREIECKE, e, 3); break;
    case 1: tl(&e[0], 40, 40, 0.1f, 1, 0xFFFF8000UL, 0, 0); tl(&e[1], 280, 100, 0.9f, 1, 0xFFFF8000UL, 0, 0); tl(&e[2], 60, 200, 0.5f, 1, 0xFFFF8000UL, 0, 0); R3Draw(R3P_DREIECKE, e, 3); blatt(80, 60, 160, 120, 0.5f, 0xFF40A0FFUL, 1); break;
    case 2: R3Tex(0, tkaro); R3Set(R3Z_FILTER0, R3T_PUNKT); blatt(60, 20, 200, 200, 0.5f, 0xFFFFFFFFUL, 1); break;
    case 3: R3Tex(0, tkaro); R3Set(R3Z_FILTER0, R3T_PUNKT); boden(8); break;
    case 4: R3Tex(0, tkaro); boden(8); break;
    case 5: R3Tex(0, tkaro); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_MIP); boden(8); break;
    case 6: R3Tex(0, tkaro); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_TRILIN); boden(8); break;
    case 7: R3Tex(0, tkaro); blatt(20, 20, 180, 180, 0.6f, 0xFFFFFFFFUL, 1); R3Tex(0, 0); R3Set(R3Z_MISCHEN, 1); blatt(100, 60, 180, 80, 0.5f, 0x80FF0000UL, 1); blatt(140, 100, 100, 120, 0.4f, 0x4000FF00UL, 1); break;
    case 8: R3Tex(0, tlicht); R3Set(R3Z_MISCHEN, 1); R3Set(R3Z_QUELLE, R3F_EINS); R3Set(R3Z_ZIEL, R3F_EINS); R3Set(R3Z_TIEFE, 0); blatt(20, 20, 160, 160, 0, 0xFFFF4040UL, 1); blatt(120, 20, 160, 160, 0, 0xFF40FF40UL, 1); blatt(70, 80, 160, 160, 0, 0xFF4040FFUL, 1); break;
    case 9: tl(&e[0], 20, 20, 0.5f, 1, 0x00FFFFFFUL, 0, 0); tl(&e[1], 300, 20, 0.5f, 1, 0xFFFFFFFFUL, 0, 0); tl(&e[2], 300, 220, 0.5f, 1, 0xFFFF0000UL, 0, 0); tl(&e[3], 20, 220, 0.5f, 1, 0x00FF0000UL, 0, 0); R3Set(R3Z_ATEST, 1); R3Set(R3Z_ATEST_WERT, 128); R3Draw(R3P_FAECHER, e, 4); break;
    case 10: blatt(0, 100, 320, 40, 0.9f, 0xFF00A000UL, 1); R3Tex(0, tloch); blatt(60, 20, 200, 200, 0.5f, 0xFFFFFFFFUL, 2); break;
    case 11: R3Tex(0, tkaro); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_MIP); R3Set(R3Z_NEBEL, R3N_LINEAR); R3Set(R3Z_NEBELFARBE, 0x203040UL); R3SetF(R3Z_NEBEL_NAH, 1); R3SetF(R3Z_NEBEL_FERN, 8); boden(8); break;
    case 12: R3Tex(0, tkaro); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_MIP); R3Set(R3Z_NEBEL, R3N_EXP2); R3Set(R3Z_NEBELFARBE, 0x203040UL); R3SetF(R3Z_NEBEL_DICHTE, 0.3f); boden(8); break;
    case 13: R3Tex(0, tkaro); R3Tex(1, tlicht); R3Set(R3Z_OP1, R3O_MAL); blatt(60, 20, 200, 200, 0.5f, 0xFFFFFFFFUL, 1); break;
    case 14: memset(&m, 0, sizeof m); m.diffus.r = 0.7f; m.diffus.g = 0.1f; m.diffus.b = 0.1f; m.diffus.a = 1; m.umgebung = m.diffus; m.glanz.r = m.glanz.g = m.glanz.b = 1; m.haerte = 20; R3Material(&m);
        kamera(1.5f, 0, 0, 4); R3Set(R3Z_LICHT, 1); R3Set(R3Z_ECKFARBE, 0); R3Set(R3Z_GLANZ, 1); R3Set(R3Z_UMGEBUNG, 0x303030UL); R3Set(R3Z_WEG, R3W_LINKS); lampe(0, R3L_PUNKT, -3, 3, 0, 1, 1, 1, 1); kugel(); break;
    case 15: memset(&m, 0, sizeof m); m.diffus.r = m.diffus.g = m.diffus.b = m.diffus.a = 1; m.umgebung = m.diffus; R3Material(&m); kamera(1.5f, 0, 0, 4); R3Set(R3Z_LICHT, 1); R3Set(R3Z_WEG, R3W_LINKS); lampe(0, R3L_PUNKT, -4, 0, 2, 1, 0, 0, 0); lampe(1, R3L_PUNKT, 4, 0, 2, 0, 1, 0, 0); lampe(2, R3L_RICHTUNG, 0, 4, 4, 0, 0, 1, 0); kugel(); break;
    case 16: { static R3ECKE g[21 * 21]; WORD x, y; memset(&m, 0, sizeof m); m.diffus.r = m.diffus.g = m.diffus.b = m.diffus.a = 1; m.umgebung = m.diffus; R3Material(&m); kamera(1, 0, 0, 4); R3Set(R3Z_LICHT, 1); R3Set(R3Z_UMGEBUNG, 0x202020UL); lampe(0, R3L_KEGEL, 0, 0, -4, 1, 1, 0.6f, 0);
        for (y = 0; y < 21; y++) for (x = 0; x < 21; x++) { R3ECKE *p = &g[y * 21 + x]; memset(p, 0, sizeof *p); p->x = (x - 10) * 0.25f; p->y = (10 - y) * 0.18f; p->nz = -1; p->farbe = 0xFFFFFFFFUL; }
        for (y = 0; y < 20; y++) for (x = 0; x < 20; x++) { R3ECKE q[4]; q[0] = g[y * 21 + x]; q[1] = g[y * 21 + x + 1]; q[2] = g[(y + 1) * 21 + x + 1]; q[3] = g[(y + 1) * 21 + x]; R3Draw3(R3P_FAECHER, q, 4); } } break;
    case 17: R3Set(R3Z_STENCIL, 1); R3Set(R3Z_ST_VGL, R3V_IMMER); R3Set(R3Z_ST_WERT, 1); R3Set(R3Z_ST_GUT, R3S_WERT); R3Set(R3Z_FARBE_SCHREIBEN, 0); R3Set(R3Z_TIEFE_SCHREIBEN, 0);
        tl(&e[0], 160, 20, 0.5f, 1, 0xFFFFFFFFUL, 0, 0); tl(&e[1], 280, 200, 0.5f, 1, 0xFFFFFFFFUL, 0, 0); tl(&e[2], 40, 200, 0.5f, 1, 0xFFFFFFFFUL, 0, 0); R3Draw(R3P_DREIECKE, e, 3);
        R3Set(R3Z_FARBE_SCHREIBEN, 1); R3Set(R3Z_TIEFE_SCHREIBEN, 1); R3Set(R3Z_ST_VGL, R3V_GLEICH); R3Set(R3Z_ST_GUT, R3S_LASSEN); R3Tex(0, tkaro); blatt(0, 0, 320, 240, 0.5f, 0xFFFFFFFFUL, 2); break;
    case 18: kamera(1.5f, 0.4f, 0, 4); R3Tex(0, tkaro); R3Tex(1, tkugel); R3Set(R3Z_OP0, R3O_NIMM); R3Set(R3Z_OP1, R3O_NIMM); R3Set(R3Z_ERZEUGE1, 1); R3Set(R3Z_WEG, R3W_LINKS); kugel(); break;
    case 19: R3Tex(0, tnorm); R3Set(R3Z_OP0, R3O_DOT3); blatt(60, 20, 200, 200, 0.5f, 0xFFC040D0UL, 1); break;
    case 20: R3Set(R3Z_MISCHEN, 1); for (i = 0; i < 16; i++) { float a = i * 0.3927f, b = a + 0.3927f; tl(&e[0], 160.3f, 120.7f, 0.5f, 1, 0x80FFFFFFUL, 0, 0); tl(&e[1], 160.3f + 110 * (float)cos(a), 120.7f + 110 * (float)sin(a), 0.5f, 1, 0x80FFFFFFUL, 0, 0); tl(&e[2], 160.3f + 110 * (float)cos(b), 120.7f + 110 * (float)sin(b), 0.5f, 1, 0x80FFFFFFUL, 0, 0); R3Draw(R3P_DREIECKE, e, 3); } break;   /* keine Kante doppelt oder leer */
    case 21: kamera(1, 0.5f, 0.6f, 1.6f); R3Tex(0, tkaro); wuerfel(); break;   /* schneidet die nahe Ebene */
    case 22: kamera(1, 0.5f, 0.6f, 4); R3Set(R3Z_WEG, R3W_LINKS); R3Set(R3Z_TIEFE, 0); wuerfel(); break;
    case 23: for (i = 0; i < 12; i++) { float a = i * 0.5236f; tl(&e[0], 160, 120, 0.5f, 1, 0xFFFFFFFFUL, 0, 0); tl(&e[1], 160 + 150 * (float)cos(a), 120 + 110 * (float)sin(a), 0.5f, 1, 0xFFFF8000UL, 0, 0); R3Draw(R3P_LINIEN, e, 2); } for (i = 0; i < 8; i++) { tl(&e[0], 20 + i * 10.0f, 20, 0.5f, 1, 0xFF00FF00UL, 0, 0); R3Draw(R3P_PUNKTE, e, 1); } break;
    }
}
