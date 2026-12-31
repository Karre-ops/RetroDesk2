/* BILDER.C - alles, was die 3D-Testtafel zeichnet (TAFEL3D.C, test/tafel3d.sh; laeuft auch unter Linux), 23.12.2026.
 * Felder der Tafel, Retro-PC (Stufe 1) und derselbe PC mit allen Effekten (Stufe 2, Wunsch Karsten). Logos A und B2 aus TEXTUR.H.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <math.h>
#include <string.h>
#include "RD3D.H"
#include "TEXTUR.H"
#define MW 640
#define PI 3.14159265f
#define NFELD 21
#define NEFF 9                                     /* Effekte der Stufe 2 */
static const DWORD merk[NFELD] = { 0, 0, 0, R3K_TEXTUR, R3K_MISCHEN, R3K_NEBELP, R3K_TEXTUR, R3K_GLATT, R3K_MIP, R3K_ATEST, R3K_TEXTUR, 0, R3K_TEX2, R3K_MISCHF, R3K_GLANZ, R3K_STENCIL, R3K_TUL, R3K_TEXTUR, R3K_DOT3, R3K_DXT, R3K_AA };
static const DWORD meff[NEFF] = { R3K_TUL, R3K_TEX2, R3K_GLANZ, R3K_MISCHF, R3K_MISCHF, R3K_STENCIL, R3K_DOT3, R3K_NEBELP, R3K_AA };
static R3TEX *x_schirm, *x_front, *x_seite, *x_tasten, *x_logo, *x_karo, *x_schrift, *x_holz, *x_licht, *x_raum, *x_rau, *x_schein, *x_beige;
static WORD BW, BH; static float zo = 1, ox, oy, sk; static float phase;   /* zo, ox, oy: Feld vergroessert; phase 0..1 */

/* ---- Texturen ------------------------------------------------------------------------------------------------------------ */
static R3TEX *aus8(const BYTE *p, int loch)        /* gepackte Farbnummern (Rampe * 16 + Helligkeit) */
{
    static BYTE t[16384]; static DWORD pal[256]; R3TEX *x = R3TexNeu(128, 128, R3X_P8, 1); WORD n, k, i; if (!x) return 0;
    for (n = 0; n < 16384; p += 2) for (k = p[0]; k; k--) t[n++] = p[1];
    for (k = 0; k < 16; k++) for (i = 0; i < 16; i++) pal[k * 16 + i] = 0xFF000000UL | (DWORD)(rampen[k][0] * i / 15) << 16 | (DWORD)(rampen[k][1] * i / 15) << 8 | (DWORD)(rampen[k][2] * i / 15);
    if (loch) { pal[255] = 0xFFFF00FFUL; R3TexSchluessel(x, 0xFF00FFUL); }
    R3TexPal(x, pal); R3TexLaden(x, t, 0); return x;
}
static DWORD rgb_(float r, float g, float b) { r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b; return 0xFF000000UL | (DWORD)r << 16 | (DWORD)g << 8 | (DWORD)b; }
static float rausch(int x, int y) { DWORD h = (DWORD)((x & 63) * 374761393UL + (y & 63) * 668265263UL); h = (h ^ h >> 13) * 1274126177UL; return (float)((h ^ h >> 16) & 255) / 255; }
static R3TEX *gerechnet(int art)
{
    static DWORD b[64 * 64]; R3TEX *t = R3TexNeu(64, 64, R3X_8888, 1); int x, y; if (!t) return 0;
    for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) {
        float u = (x + 0.5f) / 32 - 1, v = (y + 0.5f) / 32 - 1, r = (float)sqrt(u * u + v * v), h; DWORD c = 0;
        switch (art) {
        case 0: h = (float)sin(y * 0.785f + 1.2f * sin(x * 0.0982f)) * 14 + (rausch(x / 6, y) - 0.5f) * 26; if (!(y & 15)) h -= 45; c = rgb_(150 + h, 96 + h * 0.8f, 52 + h * 0.5f); break;   /* Holz mit Fugen */
        case 1: h = r > 1 ? 0 : 1 - r; h = h * h * (3 - 2 * h); c = rgb_(50 + 205 * h, 44 + 196 * h, 52 + 130 * h); break;                       /* Lichtkegel der Lampe */
        case 2: h = v < 0 ? 0.75f - v * 0.25f : 0.35f - v * 0.3f; c = v < 0 ? rgb_(120 * h, 150 * h, 200 * h) : rgb_(200 * h, 130 * h, 70 * h); if (u > -0.55f && u < -0.15f && v > -0.65f && v < -0.2f) c = u > -0.37f && u < -0.33f || v > -0.45f && v < -0.41f ? rgb_(90, 90, 100) : rgb_(255, 255, 240); break;   /* Raum mit Fenster */
        case 4: h = r > 1 ? 0 : 1 - r; h *= h; c = rgb_(255 * h, 255 * h, 255 * h); break;
        case 5: c = 0xFFCEC4AAUL; break;
        }
        b[y * 64 + x] = c;
    }
    R3TexLaden(t, b, 0); return t;
}
static R3TEX *rauheit(void)                        /* Hoehenbild: daraus DOT3 oder Emboss, je nach Karte */
{
    static BYTE h[64 * 64]; R3TEX *t = R3TexNeu(64, 64, R3X_8888, 1); int x, y; if (!t) return 0;
    for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) h[y * 64 + x] = (BYTE)(rausch(x, y) * 255);
    R3TexHoehe(t, h, 0.45f); return t;
}
static void schrift(const BYTE *f, WORD n)         /* SYS8.FNT -> 16 x 16 Zeichen */
{
    static BYTE s[16384]; WORD c, x, y; const BYTE *d; memset(s, 0, sizeof s);
    if (n > 1000) { d = f + 27 + (f[13] ? 1 : 3) * (f[12] - f[11] + 1); for (c = 32; c < 256; c++) for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) if (d[(c - f[11]) * 8 + y] & (0x80 >> x)) s[(((c >> 4) * 8 + y) << 7) + (c & 15) * 8 + x] = 255; }
    if ((x_schrift = R3TexNeu(128, 128, R3X_A8, 0)) != 0) R3TexLaden(x_schrift, s, 0);
}
static int laden(WORD w, WORD h, const BYTE *font, WORD n)
{
    BW = w; BH = h; sk = w / 640.0f; schrift(font, n);
    x_schirm = aus8(p_schirm, 0); x_front = aus8(p_front, 0); x_seite = aus8(p_seite, 0); x_tasten = aus8(p_tasten, 0); x_logo = aus8(p_logo, 1); x_karo = aus8(p_karo, 0);
    x_holz = gerechnet(0); x_licht = gerechnet(1); x_raum = gerechnet(2); x_rau = rauheit(); x_schein = gerechnet(4); x_beige = gerechnet(5);
    return x_schein && x_raum && x_karo && x_schrift;
}
static void grund(void)                            /* Zustaende wie nach R3Open */
{
    static const WORD z[] = { R3Z_TIEFE, 1, R3Z_TIEFE_SCHREIBEN, 1, R3Z_TIEFE_VGL, R3V_KLEINERGL, R3Z_ATEST, 0, R3Z_MISCHEN, 0, R3Z_QUELLE, R3F_QALPHA, R3Z_ZIEL, R3F_1_QALPHA, R3Z_VERLAUF, 1, R3Z_GLANZ, 0, R3Z_NEBEL, 0, R3Z_WEG, 0,
        R3Z_OP0, R3O_MAL, R3Z_AOP0, R3O_MAL, R3Z_FILTER0, R3T_GLATT, R3Z_RAND0, 0, R3Z_OP1, 0, R3Z_AOP1, 0, R3Z_FILTER1, R3T_GLATT, R3Z_RAND1, 0, R3Z_ERZEUGE1, 0, R3Z_STENCIL, 0, R3Z_FARBE_SCHREIBEN, 1, R3Z_LICHT, 0, R3Z_UMGEBUNG, 0, R3Z_ECKFARBE, 1 }; WORD i;
    for (i = 0; i < sizeof z / 2; i += 2) R3Set(z[i], z[i + 1]); R3Tex(0, 0); R3Tex(1, 0);
}

/* ---- Flach (Koordinaten der 640er-Tafel) ------------------------------------------------------------------------------------ */
static void eck(R3TL *e, float x, float y, float z, float w, DWORD c, float u, float v) { e->x = (ox + x * zo) * sk; e->y = (oy + y * zo) * sk; e->z = z; e->rhw = 1 / w; e->farbe = c; e->glanz = 0xFF000000UL; e->u0 = e->u1 = u; e->v0 = e->v1 = v; }
static void flaeche(float x, float y, float b, float h, float z, DWORD c, float u0, float v0, float u1, float v1)
{
    R3TL q[4]; eck(&q[0], x, y, z, 1, c, u0, v0); eck(&q[1], x + b, y, z, 1, c, u1, v0); eck(&q[2], x + b, y + h, z, 1, c, u1, v1); eck(&q[3], x, y + h, z, 1, c, u0, v1); R3Draw(R3P_FAECHER, q, 4);
}
static void voll(float x, float y, float b, float h, DWORD c) { R3Tex(0, 0); flaeche(x, y, b, h, 0, c, 0, 0, 0, 0); }
static void text(float x, float y, LPCSTR t, DWORD c)
{
    R3Set(R3Z_TIEFE, 0); R3Set(R3Z_ATEST, 1); R3Set(R3Z_ATEST_WERT, 128); R3Set(R3Z_FILTER0, zo * sk == 1 ? R3T_PUNKT : R3T_GLATT); R3Tex(0, x_schrift);
    for (; *t; t++, x += 8) { BYTE z = (BYTE)*t; if (z > 32) flaeche(x, y, 8, 8, 0, c, (z & 15) / 16.0f, (z >> 4) / 16.0f, ((z & 15) + 1) / 16.0f, ((z >> 4) + 1) / 16.0f); }
    grund();
}
static void sicht(float x, float y, float gross)   /* 3D-Bild: Mitte x, y in Tafelpunkten, Groesse 1 = ganzes Bild (Blickwinkel waagrecht 90 Grad) */
{
    R3MAT p, s; R3Proj(&p, 2 * (float)atan(0.75f), 4.0f / 3, 0.5f, 60); R3Eins(&s); gross *= zo;
    s.m[0][0] = s.m[1][1] = gross; s.m[3][0] = (ox + x * zo) / 320 - 1; s.m[3][1] = 1 - (oy + y * zo) / 240; R3Mal(&p, &p, &s); R3Matrix(R3M_PROJ, &p); R3Eins(&p); R3Matrix(R3M_KAMERA, &p);
}
static void lampe(WORD n, float x, float y, float z, float r, float g, float b) { R3LICHT l; memset(&l, 0, sizeof l); l.art = R3L_PUNKT; l.x = x; l.y = y; l.z = z; l.diffus.r = r; l.diffus.g = g; l.diffus.b = b; l.glanz = l.diffus; l.a0 = 1; R3Licht(n, &l); }
static void stoff(float r, float g, float b, float gl, float haerte) { R3MATERIAL m; memset(&m, 0, sizeof m); m.diffus.r = r; m.diffus.g = g; m.diffus.b = b; m.diffus.a = 1; m.umgebung = m.diffus; m.glanz.r = m.glanz.g = m.glanz.b = gl; m.haerte = haerte; R3Material(&m); }
#define KU 20
#define KV 12
static void kugel(void)
{
    static R3ECKE e[(KU + 1) * (KV + 1)]; static WORD x[KU * KV * 6], n; WORD i, j;
    if (!n) {
        for (j = 0; j <= KV; j++) for (i = 0; i <= KU; i++) { R3ECKE *p = &e[j * (KU + 1) + i]; float a = i * 2 * PI / KU, b = j * PI / KV; p->nx = p->x = (float)(sin(b) * cos(a)); p->ny = p->y = (float)cos(b); p->nz = p->z = (float)(sin(b) * sin(a)); p->farbe = 0xFFFFFFFFUL; p->u0 = p->u1 = (float)i / KU * 4; p->v0 = p->v1 = (float)j / KV * 2; }
        for (j = 0; j < KV; j++) for (i = 0; i < KU; i++) { WORD a = (WORD)(j * (KU + 1) + i), b = (WORD)(a + KU + 1); x[n++] = a; x[n++] = (WORD)(a + 1); x[n++] = b; x[n++] = (WORD)(a + 1); x[n++] = (WORD)(b + 1); x[n++] = b; }
    }
    R3Set(R3Z_WEG, R3W_LINKS); R3Draw3Index(R3P_DREIECKE, e, (KU + 1) * (KV + 1), x, n);
}

/* ---- Retro-PC ------------------------------------------------------------------------------------------------------------------ */
#define T_GEH 0                                    /* Art der Flaeche: Gehaeuse, Schirm (Glas), Tasten */
#define T_GLAS 1
#define T_TAST 2
static BYTE eff, nurform, spiegel; static float lx, ly, lz; static R3MAT wm;   /* eff: Effekte bis zu dieser Nummer; nurform: Schatten; Licht im Raum; Lage des PCs */
#define TEILE 4                                    /* je Flaeche 4 x 4 Vierecke: Licht wird je Ecke gerechnet */
static void feld(const float *a, const float *b, const float *c, const float *d, R3TEX *tex, BYTE art)   /* a links oben, b rechts oben, c rechts unten, d links unten; auch Trapeze (Monitorgehaeuse) */
{
    static R3ECKE e[(TEILE + 1) * (TEILE + 1)]; static WORD ix[TEILE * TEILE * 6]; float p[3], q[3], o[3], n[3], l; int i, j, k, m = 0, bump = eff >= 7 && art == T_GEH && !nurform && R3Kann(R3K_DOT3) != R3_FEHLT;
    for (i = 0; i < 3; i++) { p[i] = b[i] - a[i]; q[i] = d[i] - a[i]; o[i] = c[i] - b[i] - q[i]; }
    n[0] = p[1] * q[2] - p[2] * q[1]; n[1] = p[2] * q[0] - p[0] * q[2]; n[2] = p[0] * q[1] - p[1] * q[0]; l = 1 / (float)sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); for (i = 0; i < 3; i++) n[i] *= l;
    for (j = 0; j <= TEILE; j++) for (i = 0; i <= TEILE; i++) { R3ECKE *z = &e[j * (TEILE + 1) + i]; float s = (float)i / TEILE, t = (float)j / TEILE;
        z->x = a[0] + p[0] * s + q[0] * t + o[0] * s * t; z->y = a[1] + p[1] * s + q[1] * t + o[1] * s * t; z->z = a[2] + p[2] * s + q[2] * t + o[2] * s * t; z->nx = n[0]; z->ny = n[1]; z->nz = n[2]; z->farbe = nurform ? 0x80000000UL : (tex ? 0xFFFFFFFFUL : 0xFFCEC4AAUL) & (spiegel ? 0x40FFFFFFUL : 0xFFFFFFFFUL); z->u0 = z->u1 = s; z->v0 = z->v1 = t; }
    for (j = 0; j < TEILE; j++) for (i = 0; i < TEILE; i++) { k = j * (TEILE + 1) + i; ix[m++] = (WORD)k; ix[m++] = (WORD)(k + 1); ix[m++] = (WORD)(k + TEILE + 1); ix[m++] = (WORD)(k + 1); ix[m++] = (WORD)(k + TEILE + 2); ix[m++] = (WORD)(k + TEILE + 1); }
    if (nurform) { R3Draw3Index(R3P_DREIECKE, e, (TEILE + 1) * (TEILE + 1), ix, m); return; }
    R3Tex(0, tex);
    if (bump) {                                    /* Licht je Ecke in das System der Flaeche drehen, als Farbe ablegen: DOT3 mit der Normalentextur, mal Textur */
        float pl = 1 / (float)sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]), ql = 1 / (float)sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        for (i = 0; i < (TEILE + 1) * (TEILE + 1); i++) { R3ECKE *z = &e[i]; float v[3], w[3], r[3], g; const R3MAT *M = &wm;
            for (k = 0; k < 3; k++) w[k] = z->x * M->m[0][k] + z->y * M->m[1][k] + z->z * M->m[2][k] + M->m[3][k];
            v[0] = lx - w[0]; v[1] = ly - w[1]; v[2] = lz - w[2]; g = 1 / (float)sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            for (k = 0; k < 3; k++) w[k] = (v[0] * M->m[k][0] + v[1] * M->m[k][1] + v[2] * M->m[k][2]) * g;   /* zurueck in den Raum des PCs (Drehung) */
            r[0] = (w[0] * p[0] + w[1] * p[1] + w[2] * p[2]) * pl; r[1] = (w[0] * q[0] + w[1] * q[1] + w[2] * q[2]) * ql; r[2] = -(w[0] * n[0] + w[1] * n[1] + w[2] * n[2]) * -1; if (r[2] < 0.12f) r[2] = 0.12f;
            z->farbe = rgb_(128 + r[0] * 127, 128 + r[1] * 127, 128 + r[2] * 127); z->u0 = z->u1 * 2; z->v0 = z->v1 * 2; }
        R3Set(R3Z_LICHT, 0); R3Tex(0, x_rau); R3Set(R3Z_OP0, R3O_DOT3); R3Set(R3Z_AOP0, R3O_AUS);
        R3Tex(1, tex ? tex : x_beige); R3Set(R3Z_OP1, R3O_MAL);
    }
    R3Draw3Index(R3P_DREIECKE, e, (TEILE + 1) * (TEILE + 1), ix, m);
    if (bump) { R3Set(R3Z_LICHT, 1); R3Set(R3Z_OP0, R3O_MAL); R3Set(R3Z_AOP0, R3O_MAL); }
    R3Tex(1, 0); R3Set(R3Z_OP1, 0); R3Set(R3Z_ERZEUGE1, 0);
}
static void kasten(float x0, float x1, float y0, float y1, float z0, float z1, float ein, R3TEX *vorn, R3TEX *oben, R3TEX *seite, BYTE av, BYTE ao)
{
    float v[4][3], h[4][3]; int i;
    for (i = 0; i < 4; i++) { float x = i == 0 || i == 3 ? x0 : x1, y = i < 2 ? y1 : y0; v[i][0] = x; v[i][1] = y; v[i][2] = z0; h[i][0] = x + (i == 0 || i == 3 ? ein : -ein); h[i][1] = y + (i > 1 ? ein : -ein); h[i][2] = z1; }
    feld(v[0], v[1], v[2], v[3], vorn, av); feld(h[1], h[0], h[3], h[2], 0, T_GEH); feld(h[0], h[1], v[1], v[0], oben, ao); feld(v[3], v[2], h[2], h[3], 0, T_GEH); feld(h[0], v[0], v[3], h[3], seite, T_GEH); feld(v[1], h[1], h[2], v[2], seite, T_GEH);
}
static void glas(void)                             /* Bildroehre: gewoelbte Normalen, der Raum spiegelt sich (Kugeltextur, addiert) */
{
    static R3ECKE e[25]; static WORD ix[96]; WORD i, j, k, m = 0;
    for (j = 0; j < 5; j++) for (i = 0; i < 5; i++) { R3ECKE *z = &e[j * 5 + i]; float s = i / 4.0f, t = j / 4.0f, l; z->x = -1.155f + 2.311f * s; z->y = 2.13f - 1.69f * t; z->z = -1.206f; z->nx = (s - 0.5f) * 1.3f; z->ny = (0.5f - t) * 1.1f; z->nz = -1; l = 1 / (float)sqrt(z->nx * z->nx + z->ny * z->ny + 1); z->nx *= l; z->ny *= l; z->nz *= l; z->farbe = 0xFFFFFFFFUL; }
    for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) { k = (WORD)(j * 5 + i); ix[m++] = k; ix[m++] = (WORD)(k + 1); ix[m++] = (WORD)(k + 5); ix[m++] = (WORD)(k + 1); ix[m++] = (WORD)(k + 6); ix[m++] = (WORD)(k + 5); }
    R3Set(R3Z_LICHT, 0); R3Set(R3Z_MISCHEN, 1); R3Set(R3Z_QUELLE, R3F_EINS); R3Set(R3Z_ZIEL, R3F_1_QFARBE); R3Tex(0, 0); R3Tex(1, x_raum); R3Set(R3Z_OP1, R3O_NIMM); R3Set(R3Z_ERZEUGE1, 1);
    R3Draw3Index(R3P_DREIECKE, e, 25, ix, m);
    R3Set(R3Z_LICHT, 1); R3Set(R3Z_MISCHEN, 0); R3Set(R3Z_QUELLE, R3F_QALPHA); R3Set(R3Z_ZIEL, R3F_1_QALPHA); R3Tex(1, 0); R3Set(R3Z_OP1, 0); R3Set(R3Z_ERZEUGE1, 0);
}
static void pcteile(void)
{
    kasten(-2.0f, 2.0f, -1.0f, -0.2f, -1.4f, 1.6f, 0, x_front, 0, x_seite, T_GEH, T_GEH);
    kasten(-0.6f, 0.6f, -0.2f, 0.0f, -0.6f, 0.8f, 0, 0, 0, 0, T_GEH, T_GEH);
    kasten(-1.45f, 1.45f, 0.0f, 2.35f, -1.2f, -0.5f, 0, x_schirm, 0, 0, T_GLAS, T_GEH); if (eff >= 4 && !nurform) glas();
    kasten(-1.35f, 1.35f, 0.1f, 2.25f, -0.5f, 1.1f, 0.45f, 0, 0, x_seite, T_GEH, T_GEH);
    kasten(-1.9f, 1.9f, -1.0f, -0.82f, -3.0f, -1.75f, 0, 0, x_tasten, 0, T_GEH, T_TAST);
}
static void pc(float w)                            /* Stufe 1: w Drehung im Bogenmass */
{
    R3MAT t; grund(); eff = nurform = 0; lx = -3; ly = 5; lz = -1;
    R3Dreh(&wm, 0, w, 0); R3Dreh(&t, -0.38f, 0, 0); R3Mal(&wm, &wm, &t); R3Versch(&t, 0, -0.25f, 6.4f); R3Mal(&wm, &wm, &t); R3Matrix(R3M_WELT, &wm);
    R3Set(R3Z_LICHT, 1); R3Set(R3Z_WEG, R3W_LINKS); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_MIP); R3Set(R3Z_UMGEBUNG, 0x585858UL); stoff(1, 1, 1, 0, 0); lampe(0, lx, ly, lz, 0.75f, 0.75f, 0.7f); pcteile(); grund();
}
/* Stufe 2: Raum mit Tisch und Wand. Welt: Tischplatte y = -1, Kamera schaut von vorn oben */
static void platte(const float *a, const float *p, const float *q, float nx, float ny, float nz, float wu, float wv, float lu, float lv, float lg, DWORD c)
{
    static R3ECKE e[81]; static WORD ix[384]; int i, j, m = 0;
    for (j = 0; j < 9; j++) for (i = 0; i < 9; i++) { R3ECKE *z = &e[j * 9 + i]; float s = i / 8.0f, t = j / 8.0f; z->x = a[0] + p[0] * s + q[0] * t; z->y = a[1] + p[1] * s + q[1] * t; z->z = a[2] + p[2] * s + q[2] * t; z->nx = nx; z->ny = ny; z->nz = nz; z->farbe = c; z->u0 = s * wu; z->v0 = t * wv; z->u1 = (s - lu) * lg + 0.5f; z->v1 = (t - lv) * lg + 0.5f; }
    for (j = 0; j < 8; j++) for (i = 0; i < 8; i++) { int k = j * 9 + i; ix[m++] = (WORD)k; ix[m++] = (WORD)(k + 1); ix[m++] = (WORD)(k + 9); ix[m++] = (WORD)(k + 1); ix[m++] = (WORD)(k + 10); ix[m++] = (WORD)(k + 9); }
    R3Draw3Index(R3P_DREIECKE, e, 81, ix, m);
}
static void tisch(DWORD c) { static const float a[3] = { -17, -1, 6 }, p[3] = { 34, 0, 0 }, q[3] = { 0, 0, -12 }; platte(a, p, q, 0, 1, 0, 14, 5, 0.44f, 0.6f, 2.4f, c); }
static void pc2(float w, BYTE e)                   /* e 1..9: Effekte 1 bis e sind an */
{
    static const float wa[3] = { -17, 8, 6 }, wp[3] = { 34, 0, 0 }, wq[3] = { 0, -9, 0 }; R3MAT k, dreh, t, s; int sten = e >= 6 && R3Kann(R3K_STENCIL) != R3_FEHLT; WORD i;
    grund(); eff = e; nurform = 0; lx = -2.6f; ly = 4.6f; lz = -2.6f; R3Blick(&k, 0, 2.4f, -7.2f, 0, 0.35f, 0); R3Matrix(R3M_KAMERA, &k); R3Dreh(&dreh, 0, w, 0); wm = dreh;
    R3Set(R3Z_FILTER0, R3T_GLATT | R3T_MIP); R3Set(R3Z_UMGEBUNG, 0x484850UL); lampe(0, lx, ly, lz, 0.9f, 0.85f, 0.7f); stoff(1, 1, 1, e >= 3 ? 0.9f : 0, 10);
    if (e >= 8) { R3Set(R3Z_NEBEL, R3N_LINEAR); R3Set(R3Z_NEBELFARBE, 0x6A7080UL); R3SetF(R3Z_NEBEL_NAH, 6); R3SetF(R3Z_NEBEL_FERN, 17); }
#define RAUM_AN() do { R3Eins(&t); R3Matrix(R3M_WELT, &t); R3Set(R3Z_LICHT, e < 2); R3Set(R3Z_GLANZ, 0); R3Tex(0, x_holz); if (e >= 2) { R3Tex(1, x_licht); R3Set(R3Z_OP1, R3O_MAL2); R3Set(R3Z_RAND1, R3R_KLEMMEN); } } while (0)
#define RAUM_AUS() do { R3Tex(1, 0); R3Set(R3Z_OP1, 0); R3Set(R3Z_RAND1, 0); R3Set(R3Z_LICHT, 1); R3Set(R3Z_GLANZ, e >= 3); R3Matrix(R3M_WELT, &wm); R3Set(R3Z_WEG, R3W_LINKS); } while (0)
    RAUM_AN(); R3Tex(0, 0); platte(wa, wp, wq, 0, 0, -1, 1, 1, 0.44f, 0.62f, 2.2f, 0xFF8890A0UL);
    if (e >= 6) {                                  /* Spiegelbild und Schatten; ohne Stencil sorgt die Tiefe dafuer, dass jeder Punkt nur einmal dunkler wird */
        if (sten) {                                /* Tischplatte in den Stencil, Spiegelbild hinein, Platte halb durchsichtig darueber */
            R3Tex(0, 0); R3Tex(1, 0); R3Set(R3Z_FARBE_SCHREIBEN, 0); R3Set(R3Z_TIEFE_SCHREIBEN, 0); R3Set(R3Z_STENCIL, 1); R3Set(R3Z_ST_VGL, R3V_IMMER); R3Set(R3Z_ST_WERT, 1); R3Set(R3Z_ST_GUT, R3S_WERT); tisch(0xFFFFFFFFUL);
            R3Set(R3Z_FARBE_SCHREIBEN, 1); R3Set(R3Z_TIEFE_SCHREIBEN, 1); R3Set(R3Z_ST_VGL, R3V_GLEICH); R3Set(R3Z_ST_GUT, R3S_LASSEN);
        }
        else { RAUM_AN(); tisch(0xFFFFFFFFUL); R3Clear(R3C_TIEFE, 0, 1, 0); }   /* Platte zuerst, das Spiegelbild kommt durchscheinend darauf: so bleibt der Lichtkegel in zwei Durchgaengen moeglich */
        R3Gross(&s, 1, -1, 1); s.m[3][1] = -2; R3Mal(&wm, &dreh, &s); RAUM_AUS(); R3Set(R3Z_WEG, R3W_RECHTS); lampe(0, lx, -2 - ly, lz, 0.9f, 0.85f, 0.7f); eff = 4;
        if (sten) pcteile();
        else {                                     /* erst nur die Tiefe, dann mischen, wo sie gleich ist: man sieht nicht in den PC hinein */
            eff = 0; R3Set(R3Z_NEBEL, 0); R3Set(R3Z_GLANZ, 0); nurform = 1; R3Set(R3Z_FARBE_SCHREIBEN, 0); pcteile(); R3Set(R3Z_FARBE_SCHREIBEN, 1); nurform = 0;
            spiegel = 1; R3Set(R3Z_MISCHEN, 1); R3Set(R3Z_TIEFE_SCHREIBEN, 0); R3Set(R3Z_TIEFE_VGL, R3V_GLEICH); pcteile(); spiegel = 0; R3Set(R3Z_TIEFE_SCHREIBEN, 1); R3Set(R3Z_TIEFE_VGL, R3V_KLEINERGL); R3Clear(R3C_TIEFE, 0, 1, 0);
        }
        eff = e; lampe(0, lx, ly, lz, 0.9f, 0.85f, 0.7f); wm = dreh; R3Set(R3Z_WEG, 0);
        RAUM_AN(); R3Set(R3Z_MISCHEN, 1); if (sten) tisch(0xC8FFFFFFUL);
        R3Eins(&s); s.m[1][0] = -lx; s.m[1][1] = 0; s.m[1][2] = -lz; s.m[1][3] = -1; s.m[0][0] = s.m[2][2] = s.m[3][3] = ly + 1;   /* Schatten: Projektion von der Lampe auf y = 0 */
        R3Versch(&t, 0, 1, 0); R3Mal(&t, &dreh, &t); R3Mal(&t, &t, &s); R3Versch(&s, 0, sten ? -0.995f : -0.94f, 0);
        { R3MAT z = t; for (i = 0; i < 4; i++) { z.m[i][1] = z.m[i][1] * s.m[1][1] + z.m[i][3] * s.m[3][1]; } R3Matrix(R3M_WELT, &z); }
        R3Tex(0, 0); R3Tex(1, 0); R3Set(R3Z_LICHT, 0); R3Set(R3Z_NEBEL, 0); nurform = 1;
        if (sten) { R3Set(R3Z_ST_GUT, R3S_PLUS); R3Set(R3Z_TIEFE_SCHREIBEN, 0); pcteile(); R3Set(R3Z_STENCIL, 0); }
        else {                                     /* Schattenform nur in die Tiefe, dicht ueber dem Tisch; dann eine dunkle Platte dazwischen, die nur dahinter sichtbar ist */
            static const float a[3] = { -17, -0.97f, 6 }, p[3] = { 34, 0, 0 }, q[3] = { 0, 0, -12 };
            R3Set(R3Z_FARBE_SCHREIBEN, 0); R3Set(R3Z_MISCHEN, 0); pcteile(); R3Set(R3Z_FARBE_SCHREIBEN, 1); R3Set(R3Z_MISCHEN, 1);
            R3Eins(&t); R3Matrix(R3M_WELT, &t); R3Set(R3Z_TIEFE_VGL, R3V_GROESSER); R3Set(R3Z_TIEFE_SCHREIBEN, 0); platte(a, p, q, 0, 1, 0, 1, 1, 0, 0, 1, 0x80000000UL); R3Set(R3Z_TIEFE_VGL, R3V_KLEINERGL);
            R3Clear(R3C_TIEFE, 0, 1, 0);           /* der PC steht vor allem, was bisher da ist */
        }
        nurform = 0; R3Set(R3Z_TIEFE_SCHREIBEN, 1); R3Set(R3Z_MISCHEN, 0); if (e >= 8) R3Set(R3Z_NEBEL, R3N_LINEAR);
    } else { R3Tex(0, x_holz); tisch(0xFFFFFFFFUL); }
    RAUM_AUS(); pcteile();
    if (e >= 5 && R3Kann(R3K_MISCHF) != R3_FEHLT) {    /* Schein: vor dem Schirm und an der Leuchtdiode */
        static const float sf[2][5] = { { 0, 1.2f, -1.6f, 2.6f, 0 }, { 1.53f, -0.71f, -1.46f, 0.3f, 1 } }; static const DWORD fa[2] = { 0xFF205048UL, 0xFF40FF60UL }; R3ECKE q[4];
        R3Set(R3Z_LICHT, 0); R3Set(R3Z_GLANZ, 0); R3Set(R3Z_WEG, R3W_LINKS); R3Set(R3Z_MISCHEN, 1); R3Set(R3Z_QUELLE, R3F_EINS); R3Set(R3Z_ZIEL, R3F_EINS); R3Set(R3Z_TIEFE_SCHREIBEN, 0); R3Set(R3Z_NEBEL, 0); R3Tex(0, x_schein);
        for (i = 0; i < 2; i++) { WORD j; for (j = 0; j < 4; j++) { float u = j == 1 || j == 2 ? 1.0f : 0.0f, v = j > 1 ? 1.0f : 0.0f; memset(&q[j], 0, sizeof q[j]); q[j].x = sf[i][0] + (u * 2 - 1) * sf[i][3]; q[j].y = sf[i][1] + (1 - v * 2) * sf[i][3] * 0.85f; q[j].z = sf[i][2]; q[j].farbe = fa[i]; q[j].u0 = u; q[j].v0 = v; } R3Draw3(R3P_FAECHER, q, 4); }
    }
    grund();
}

/* ---- Die Felder (x, y = linke obere Ecke, 96 x 76) --------------------------------------------------------------------------------- */
static void drei(float x, float y, float z, DWORD a, DWORD b, DWORD c) { R3TL e[3]; eck(&e[0], x + 48, y + 6, z, 1, a, 0, 0); eck(&e[1], x + 88, y + 70, z, 1, b, 0, 0); eck(&e[2], x + 8, y + 70, z, 1, c, 0, 0); R3Draw(R3P_DREIECKE, e, 3); }
static void boden(float x, float y, float n)       /* Flaeche bis zum Horizont, vorn w = 1, hinten 10 */
{
    R3TL q[4]; float l = -phase * 2; eck(&q[0], x + 36, y + 14, 0.5f, 10, 0xFFFFFFFFUL, 0, l); eck(&q[1], x + 60, y + 14, 0.5f, 10, 0xFFFFFFFFUL, n, l); eck(&q[2], x + 96, y + 76, 0.5f, 1, 0xFFFFFFFFUL, n, l + 2 * n); eck(&q[3], x, y + 76, 0.5f, 1, 0xFFFFFFFFUL, 0, l + 2 * n); R3Draw(R3P_FAECHER, q, 4);
}
static void ball(float x, float y, float kipp) { R3MAT m, t; sicht(x + 48, y + 38, 0.15f); R3Dreh(&m, kipp, phase * 2 * PI, 0); R3Versch(&t, 0, 0, 1.75f); R3Mal(&m, &m, &t); R3Matrix(R3M_WELT, &m); }
static void zeichne(WORD n, float x, float y)
{
    WORD i; R3TL e[4]; float d = (float)sin(phase * 2 * PI); grund();
    switch (n) {
    case 0: R3Set(R3Z_VERLAUF, 0); drei(x, y, 0, 0xFFD6462CUL, 0, 0); break;
    case 1: drei(x, y, 0, 0xFFFF0000UL, 0xFF00FF00UL, 0xFF0000FFUL); break;
    case 2: drei(x, y, 0.5f, 0xFFFFB000UL, 0xFFFFB000UL, 0xFFFFB000UL); eck(&e[0], x + 4, y + 26, 0.3f + 0.12f * d, 1, 0xFF4060FFUL, 0, 0); eck(&e[1], x + 92, y + 26, 0.7f, 1, 0xFF4060FFUL, 0, 0); eck(&e[2], x + 92, y + 52, 0.7f, 1, 0xFF4060FFUL, 0, 0); eck(&e[3], x + 4, y + 52, 0.3f + 0.12f * d, 1, 0xFF4060FFUL, 0, 0); R3Draw(R3P_FAECHER, e, 4); break;
    case 3: R3Tex(0, x_schirm); R3Set(R3Z_FILTER0, zo > 1 ? R3T_GLATT : R3T_GLATT | R3T_MIP); flaeche(x + 12, y + 2, 72, 72, 0, 0xFFFFFFFFUL, 0, 0, 1, 1); break;
    case 4: voll(x + 8, y + 8, 50, 40, 0xFFD6462CUL); R3Set(R3Z_MISCHEN, 1); voll(x + 34 - 14 * (d > 0 ? d : -d), y + 26, 54, 42, 0x80FFB000UL); break;
    case 5: R3Tex(0, x_karo); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_MIP); R3Set(R3Z_NEBEL, R3N_LINEAR); R3Set(R3Z_NEBELFARBE, 0); R3SetF(R3Z_NEBEL_NAH, 1); R3SetF(R3Z_NEBEL_FERN, 7); boden(x, y, 2); break;
    case 6: R3Tex(0, x_karo); R3Set(R3Z_FILTER0, R3T_PUNKT); boden(x, y, 1); break;
    case 7: R3Tex(0, x_schirm); R3Set(R3Z_FILTER0, R3T_PUNKT); flaeche(x, y + 8, 46, 60, 0, 0xFFFFFFFFUL, 0.27f, 0.31f, 0.375f, 0.45f); R3Set(R3Z_FILTER0, R3T_GLATT); flaeche(x + 50, y + 8, 46, 60, 0, 0xFFFFFFFFUL, 0.27f, 0.31f, 0.375f, 0.45f); break;
    case 8: R3Tex(0, x_karo); R3Set(R3Z_FILTER0, R3T_GLATT | R3T_TRILIN); boden(x, y, 2); break;
    case 9: eck(&e[0], x, y, 0.5f, 1, 0xFFFFB000UL, 0, 0); eck(&e[1], x + 96, y, 0.5f, 1, 0xFFFFB000UL, 0, 0); eck(&e[2], x + 96, y + 76, 0.5f, 1, 0xFF402000UL, 0, 0); eck(&e[3], x, y + 76, 0.5f, 1, 0xFF402000UL, 0, 0); R3Draw(R3P_FAECHER, e, 4); R3Tex(0, x_logo); flaeche(x + 16, y + 6, 64, 64, 0, 0xFFFFFFFFUL, 0, 0, 1, 1); break;
    case 10: R3Tex(0, x_logo); R3Set(R3Z_FILTER0, zo > 1 ? R3T_GLATT : R3T_GLATT | R3T_MIP); flaeche(x, y, 96, 76, 0, 0xFFFFFFFFUL, phase, phase, 3 + phase, 2.375f + phase); break;
    case 11: for (i = 0; i < 16; i++) { float a = (i / 16.0f + phase) * 2 * PI; DWORD c = i & 1 ? 0xFFFFB000UL : 0xFF00C8C8UL; eck(&e[0], x + 48, y + 38, 0, 1, c, 0, 0); eck(&e[1], x + 48 + 44 * (float)cos(a), y + 38 + 34 * (float)sin(a), 0, 1, c, 0, 0); R3Draw(R3P_LINIEN, e, 2); } break;
    case 12: R3Tex(0, x_holz); R3Tex(1, x_licht); R3Set(R3Z_OP1, R3O_MAL2); R3Set(R3Z_RAND1, R3R_KLEMMEN); eck(&e[0], x + 4, y + 4, 0, 1, 0xFFFFFFFFUL, 0, 0); eck(&e[1], x + 92, y + 4, 0, 1, 0xFFFFFFFFUL, 1, 0); eck(&e[2], x + 92, y + 72, 0, 1, 0xFFFFFFFFUL, 1, 1); eck(&e[3], x + 4, y + 72, 0, 1, 0xFFFFFFFFUL, 0, 1); for (i = 0; i < 4; i++) { e[i].u1 += 0.25f * d; } R3Draw(R3P_FAECHER, e, 4); break;
    case 13: R3Tex(0, x_schein); R3Set(R3Z_MISCHEN, 1); R3Set(R3Z_QUELLE, R3F_EINS); R3Set(R3Z_ZIEL, R3F_EINS); R3Set(R3Z_TIEFE, 0); for (i = 0; i < 3; i++) { float a = (i / 3.0f + phase) * 2 * PI; static const DWORD c[3] = { 0xFFFF2020UL, 0xFF20FF20UL, 0xFF2020FFUL }; flaeche(x + 18 + 14 * (float)cos(a), y + 8 + 10 * (float)sin(a), 60, 60, 0, c[i], 0, 0, 1, 1); } break;
    case 14: ball(x, y, 0); R3Set(R3Z_LICHT, 1); R3Set(R3Z_GLANZ, 1); R3Set(R3Z_ECKFARBE, 0); R3Set(R3Z_UMGEBUNG, 0x303030UL); stoff(0.1f, 0.25f, 0.8f, 1, 18); lampe(0, 2 * d - 1, 2, 0, 1, 1, 1); kugel(); break;
    case 15: R3Set(R3Z_STENCIL, 1); R3Set(R3Z_ST_VGL, R3V_IMMER); R3Set(R3Z_ST_WERT, (WORD)1); R3Set(R3Z_ST_GUT, R3S_WERT); R3Set(R3Z_FARBE_SCHREIBEN, 0); R3Set(R3Z_TIEFE, 0); drei(x, y, 0, 0xFFFFFFFFUL, 0xFFFFFFFFUL, 0xFFFFFFFFUL);
        R3Set(R3Z_FARBE_SCHREIBEN, 1); R3Set(R3Z_ST_VGL, R3V_GLEICH); R3Set(R3Z_ST_GUT, R3S_LASSEN); R3Tex(0, x_logo); R3Tex(0, x_karo); flaeche(x, y, 96, 76, 0, 0xFFFFFFFFUL, phase, 0, 1.5f + phase, 1.2f);
        R3Set(R3Z_FARBE_SCHREIBEN, 0); R3Set(R3Z_ST_VGL, R3V_IMMER); R3Set(R3Z_ST_GUT, R3S_NULL); voll(x, y, 96, 76, 0xFFFFFFFFUL); break;   /* wieder leer: die Tafel hat viele Felder */
    case 16: ball(x, y, 0); R3Set(R3Z_LICHT, 1); R3Set(R3Z_ECKFARBE, 0); stoff(1, 1, 1, 0, 0); lampe(0, -3, 0.5f, 1, 1, 0.1f, 0.1f); lampe(1, 3, 0.5f, 1, 0.1f, 1, 0.1f); lampe(2, 0, 3, 0, 0.1f, 0.2f, 1); kugel(); R3Licht(1, 0); R3Licht(2, 0); break;
    case 17: ball(x, y, 0.3f); R3Tex(0, x_logo); R3Tex(1, x_raum); R3Set(R3Z_OP0, R3O_NIMM); R3Set(R3Z_OP1, R3O_NIMM); R3Set(R3Z_ERZEUGE1, 1); R3Tex(0, x_karo); kugel(); break;
    case 18: R3Tex(0, x_rau); R3Set(R3Z_OP0, R3O_DOT3); R3Set(R3Z_AOP0, R3O_AUS); { DWORD c = rgb_(128 + 100 * d, 128 + 100 * (float)cos(phase * 2 * PI), 210); flaeche(x + 12, y + 2, 72, 72, 0, c, 0, 0, 1, 1); } break;
    }
    grund();
}
