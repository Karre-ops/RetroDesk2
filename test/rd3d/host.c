/* host.c - Pruefbilder auf dem Entwicklungsrechner: host <Ordner> [Maske]. GPL-2.0-or-later, (c) 2026 Karsten */
#include "SZENEN.C"
const char *r3maske = ""; int r3bloecke;
int main(int c, char **v)
{
    static DWORD b[320 * 240]; R3INFO in; WORD n; if (c > 2) r3maske = v[2];
    if (!R3Open(1, 320, 240, 0, R3_FENSTER | R3_STENCIL)) return 1;
    R3Info(&in); printf("%s %ux%u kann %08X\n", in.name, in.w, in.h, in.kann); vorbereiten(320, 240);
    for (n = 0; n < NSZENE; n++) { char p[200]; FILE *f; int i; szene(n); R3Lesen(0, 0, 320, 240, b); sprintf(p, "%s/%02u.ppm", v[1], n); f = fopen(p, "wb"); fprintf(f, "P6 320 240 255\n"); for (i = 0; i < 320 * 240; i++) { fputc(b[i] >> 16 & 255, f); fputc(b[i] >> 8 & 255, f); fputc(b[i] & 255, f); } fclose(f); }
    R3Close(); return 0;
}
