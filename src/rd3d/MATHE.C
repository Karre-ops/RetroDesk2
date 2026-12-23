/* MATHE.C - Matrizen fuer RD3D, im Kern und in RD3D.LIB (docs/RD3D.md). Zeilenvektoren wie Direct3D, linkshaendig: z zeigt ins Bild.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <math.h>
#include "RD3D.H"
void R3Eins(R3MAT *m) { int i, j; for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) m->m[i][j] = (float)(i == j); }
void R3Mal(R3MAT *e, const R3MAT *a, const R3MAT *b)
{
    R3MAT t; int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) t.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j] + a->m[i][3] * b->m[3][j];
    *e = t;
}
void R3Dreh(R3MAT *m, float x, float y, float z)
{
    R3MAT t; float s, c;
    R3Eins(m); s = (float)sin(x); c = (float)cos(x); m->m[1][1] = c; m->m[1][2] = s; m->m[2][1] = -s; m->m[2][2] = c;
    R3Eins(&t); s = (float)sin(y); c = (float)cos(y); t.m[0][0] = c; t.m[0][2] = -s; t.m[2][0] = s; t.m[2][2] = c; R3Mal(m, m, &t);
    R3Eins(&t); s = (float)sin(z); c = (float)cos(z); t.m[0][0] = c; t.m[0][1] = s; t.m[1][0] = -s; t.m[1][1] = c; R3Mal(m, m, &t);
}
void R3Versch(R3MAT *m, float x, float y, float z) { R3Eins(m); m->m[3][0] = x; m->m[3][1] = y; m->m[3][2] = z; }
void R3Gross(R3MAT *m, float x, float y, float z) { R3Eins(m); m->m[0][0] = x; m->m[1][1] = y; m->m[2][2] = z; }
static void n3(float *v) { float l = (float)sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; } }
void R3Blick(R3MAT *m, float vx, float vy, float vz, float nx, float ny, float nz)
{
    float z[3], x[3], y[3]; int i;
    z[0] = nx - vx; z[1] = ny - vy; z[2] = nz - vz; n3(z);
    x[0] = z[2]; x[1] = 0; x[2] = -z[0]; if (x[0] == 0 && x[2] == 0) x[0] = 1; n3(x);   /* oben x z */
    y[0] = z[1] * x[2] - z[2] * x[1]; y[1] = z[2] * x[0] - z[0] * x[2]; y[2] = z[0] * x[1] - z[1] * x[0];
    R3Eins(m); for (i = 0; i < 3; i++) { m->m[i][0] = x[i]; m->m[i][1] = y[i]; m->m[i][2] = z[i]; }
    m->m[3][0] = -(x[0] * vx + x[1] * vy + x[2] * vz); m->m[3][1] = -(y[0] * vx + y[1] * vy + y[2] * vz); m->m[3][2] = -(z[0] * vx + z[1] * vy + z[2] * vz);
}
void R3Proj(R3MAT *m, float winkel, float seiten, float nah, float fern)
{
    float h = 1 / (float)tan(winkel * 0.5f); int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) m->m[i][j] = 0;
    m->m[0][0] = h / seiten; m->m[1][1] = h; m->m[2][2] = fern / (fern - nah); m->m[2][3] = 1; m->m[3][2] = -nah * fern / (fern - nah);
}
