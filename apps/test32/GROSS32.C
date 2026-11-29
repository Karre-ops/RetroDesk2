/* GROSS32.C - Testprogramm fuer test/speicher32.sh: grosses 32-Bit-Bild (4 MB BSS wie ein Spiel mit Testpuffern),
 * danach malloc in 512-KB-Schritten bis NULL. Ergebnis im RD2-Protokoll (COM1). */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <stdio.h>
#include <stdlib.h>
#include "RD2_32.H"
#include "RD32INT.H"
static DWORD inf[12];
static long frei(void) { R32 r; inf[5] = 0; r.eax = 0x0500; r.edi = (DWORD)inf; rd32_int31(&r); return r.cf ? -1L : (long)inf[5]; }

static char gross[4UL << 20];

short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    long i, n = 0; char *p;
    (void)inst; (void)cmd; (void)show;
    printf("GROSS32: Start\n");
    for (i = 0; i < (long)sizeof gross; i += 4096) gross[i] = (char)i;
    printf("GROSS32: 4 MB BSS beschrieben\n");
    while ((p = malloc(512UL << 10)) != 0) { p[0] = 1; p[(512L << 10) - 1] = 2; n++; if (n > 400) break; }
    printf("GROSS32: malloc NULL nach %ld KB, frei %ld Seiten\n", n * 512, frei());
    printf("GROSS32: Ende\n");
    return 3;
}
