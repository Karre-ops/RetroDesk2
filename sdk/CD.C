/* CD.C - CD-Laufwerke in RD2.LIB: Musik abspielen, Titel, Auswerfen (22.12.2026, docs/CDROM.md). Laeuft im Programm, Kern und
 * Module wachsen nicht. Geht ueber die MSCDEX-Schnittstelle (INT 2Fh AX=1500h, 1510h), also mit RDCD.COM wie mit MSCDEX und SHSUCDX.
 * Zeiten sind 1/75 s ab CD-Anfang; Laufwerk 0 = A:.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <i86.h>
#include "RD2.H"
typedef struct { WORD ax, bx, cx, es; } CR;
extern void cd2f(CR *r);
#pragma aux cd2f = "push bp" "push si" "mov ax,[si]" "mov bx,[si+2]" "mov cx,[si+4]" "mov es,[si+6]" "int 2Fh" "pop si" \
                   "mov [si],ax" "mov [si+2],bx" "mov [si+4],cx" "pop bp" parm [si] modify [ax bx cx dx di es];
static CR r; static BYTE q[32], p[16];            /* Auftrag, Steuerblock */
static WORD ruf(WORD lw, BYTE art)                /* Statuswort */
{
    q[0] = 32; q[1] = 0; q[2] = art; q[3] = q[4] = 0;
    r.ax = 0x1510; r.bx = (WORD)q; r.cx = lw; r.es = FP_SEG((void FAR *)q); cd2f(&r); return *(WORD *)(q + 3);
}
static WORD steuer(WORD lw, BYTE art, BYTE was, WORD n)   /* 3 fragen, 12 sagen */
{
    p[0] = was; q[13] = 0; *(void FAR **)(q + 14) = (void FAR *)p; *(WORD *)(q + 18) = n; *(WORD *)(q + 20) = 0; *(DWORD *)(q + 22) = 0;
    return ruf(lw, art);
}
static DWORD rot(const BYTE *z) { return ((DWORD)z[2] * 60 + z[1]) * 75 + z[0]; }   /* F, S, M */
WORD RDAPI CdDrives(WORD FAR *erstes)
{
    r.ax = 0x1500; r.bx = 0; r.cx = 0; cd2f(&r); if (erstes) *erstes = r.cx; return r.bx;
}
WORD RDAPI CdTrack(WORD lw, WORD nr, DWORD FAR *start)   /* 0 gibt es nicht, 1 Musik, 2 Daten */
{
    p[1] = (BYTE)nr; if (steuer(lw, 3, 11, 7) & 0x8000) return 0;
    if (start) *start = rot(p + 2);
    return p[6] & 0x40 ? 2 : 1;
}
WORD RDAPI CdState(WORD lw, CDSTAND FAR *s)       /* Zustand CD_* */
{
    WORD i, e; for (i = 0; i < sizeof *s; i++) ((BYTE FAR *)s)[i] = 0;
    if ((e = steuer(lw, 3, 6, 5)) & 0x8000 || p[2] & 8 || steuer(lw, 3, 10, 7) & 0x8000) return CD_KEINE;
    s->erst = p[1]; s->letzt = p[2]; s->laenge = rot(p + 3); s->zustand = e & 0x0200 ? CD_SPIELT : CD_STEHT;
    if (s->zustand == CD_STEHT && !(steuer(lw, 3, 15, 11) & 0x8000) && p[1] & 1) s->zustand = CD_PAUSE;
    if (s->zustand >= CD_SPIELT && !(steuer(lw, 3, 12, 11) & 0x8000)) {
        s->titel = (BYTE)((p[2] >> 4) * 10 + (p[2] & 15));
        s->imtitel = ((DWORD)p[4] * 60 + p[5]) * 75 + p[6]; s->stelle = ((DWORD)p[8] * 60 + p[9]) * 75 + p[10];
    }
    return s->zustand;
}
WORD RDAPI CdPlay(WORD lw, DWORD von, DWORD bis)  /* 1 = spielt */
{
    ruf(lw, 133); ruf(lw, 133);                    /* laufende Musik beenden, wie es MSCDEX-Treiber erwarten */
    q[13] = 0; *(DWORD *)(q + 14) = von < 150 ? 0 : von - 150; *(DWORD *)(q + 18) = bis - von;
    return !(ruf(lw, 132) & 0x8000);
}
WORD RDAPI CdPause(WORD lw, BOOL an) { return !(ruf(lw, (BYTE)(an ? 133 : 136)) & 0x8000); }
WORD RDAPI CdStop(WORD lw) { ruf(lw, 133); return !(ruf(lw, 133) & 0x8000); }
WORD RDAPI CdEject(WORD lw, BOOL auf) { return !(steuer(lw, 12, (BYTE)(auf ? 0 : 5), 1) & 0x8000); }
