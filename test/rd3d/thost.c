/* thost.c - Bilder der 3D-Testtafel unter Linux: thost <Ordner> <SYS8.FNT> [Maske]. GPL-2.0-or-later, (c) 2026 Karsten */
#include "BILDER.C"
const char *r3maske = ""; int r3bloecke;
static void schreib(const char *o, const char *n) { static DWORD b[640 * 480]; char p[200]; FILE *f; int i; R3Lesen(0, 0, 640, 480, b); sprintf(p, "%s/%s.ppm", o, n); f = fopen(p, "wb"); fprintf(f, "P6 640 480 255\n"); for (i = 0; i < 640 * 480; i++) { fputc(b[i] >> 16 & 255, f); fputc(b[i] >> 8 & 255, f); fputc(b[i] & 255, f); } fclose(f); }
int main(int c, char **v)
{
    static BYTE f[3000]; FILE *g = fopen(v[2], "rb"); WORD n = (WORD)fread(f, 1, sizeof f, g), i; char t[20]; fclose(g); if (c > 3) r3maske = v[3];
    if (!R3Open(1, 640, 480, 0, R3_FENSTER | R3_STENCIL) || !laden(640, 480, f, n)) return 1;
    R3Clear(7, 0xFF101222UL, 1, 0); for (i = 0; i < 19; i++) { float x = 6 + (i % 6) * 106.0f, y = 24 + (i / 6) * 114.0f; voll(x - 2, y - 2, 100, 80, 0xFF282C3CUL); voll(x, y, 96, 76, 0xFF000000UL); R3Clear(R3C_TIEFE, 0, 1, 0); phase = 0.13f; zeichne(i, x, y); text(x, y + 82, "Feld", 0xFFFFFFFFUL); } schreib(v[1], "tafel");
    R3Clear(7, 0xFF101222UL, 1, 0); sicht(320, 240, 1); pc(0.5f); schreib(v[1], "pc1");
    for (i = 1; i <= 8; i++) { R3Clear(7, 0xFF101222UL, 1, 0); sicht(320, 240, 1); pc2(0.5f, (BYTE)i); sprintf(t, "e%u", i); schreib(v[1], t); }
    {                                              /* viele Texturen: die 32 Bloecke von rd32_alloc duerfen keine Grenze sein */
        static R3TEX *v_[200]; int k, r; static BYTE q[16 * 16];
        for (r = 0; r < 3; r++) { for (k = 0; k < 200; k++) if (!v_[k] && (!(v_[k] = R3TexNeu(16, 16, R3X_A8, 1)) || !R3TexLaden(v_[k], q, 0))) { printf("ERROR: Textur %d\n", k); return 1; } for (k = r; k < 200; k += 3 - r) { R3TexWeg(v_[k]); v_[k] = 0; } }
        R3Clear(7, 0xFF101222UL, 1, 0); sicht(320, 240, 1); pc2(0.5f, 8); schreib(v[1], "e8b");
    }
    R3Close(); if (r3bloecke) printf("ERROR: %d Bloecke uebrig\n", r3bloecke); return 0;
}
