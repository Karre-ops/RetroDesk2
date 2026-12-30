/* BESITZ.C - wem gehoeren Ports, Leitungen, DMA-Kanaele und Geraetespeicher? (docs/KERN32.md, Etappe A3b). Eine flache Liste fuer Kerntreiber
 * (nimm, gib in sdk/RD2K32.H) und Programme (INT 2Fh AX=D720h bis D722h, RDTREIB.MOD). Was einer hat, bekommt kein zweiter; das Protokoll nennt beide.
 * Die Liste sperrt nichts: wer ein Geraet anspricht, ohne es zu nehmen, faellt nicht auf.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "K.H"
#include "RD2K32.H"
#define MAXB 96
#define FEST 0xFFFF                               /* Besitzer: der Rechner selbst; 1..16 Kerntreiber; ab 100h die PSP eines Programms */
typedef struct { u16 art, flags; u32 ab, n; u16 wer, ger; char name[16]; } BES;   /* so auch nach aussen (D720h bis D722h) */
static BES l[MAXB]; static int nl;                /* art 0: frei */
static const struct { u16 art; u32 ab, n; } fest[] = {
    { KN_PORT, 0x00, 0x22 }, { KN_PORT, 0x40, 4 }, { KN_PORT, 0x60, 5 }, { KN_PORT, 0x70, 2 }, { KN_PORT, 0x80, 0x20 }, { KN_PORT, 0xA0, 2 }, { KN_PORT, 0xC0, 0x20 }, { KN_PORT, 0xCF8, 8 },
    { KN_IRQ, 0, 3 }, { KN_IRQ, 8, 1 }, { KN_IRQ, 13, 1 }, { KN_DMA, 2, 1 }, { KN_DMA, 4, 1 } };   /* DMA 2: Diskette */
static BES rechner = { 0, 0, 0, 0, FEST, 0, "Rechner" };

static int fremd(u32 art, u32 ab, u32 n)          /* gehoert es dem Rechner? */
{
    u32 i; if (art == KN_SPEICHER) return ab < ramende && (ab < 0xA0000UL || ab + n > 0x100000UL);
    for (i = 0; i < sizeof fest / sizeof fest[0]; i++) if (fest[i].art == art && ab < fest[i].ab + fest[i].n && fest[i].ab < ab + n) return 1;
    return 0;
}
static void sag(u32 art, u32 ab, u32 n, const char *neu, const BES *b)
{
    static u32 a_, b_; static const BES *c_; if (a_ == art && b_ == ab && c_ == b) return; a_ = art; b_ = ab; c_ = b;   /* wer es immer wieder versucht, fuellt das Protokoll nicht */
    if (art == KN_IRQ || art == KN_DMA) kprintf("K32: %s %u", art == KN_IRQ ? "IRQ" : "DMA", ab); else kprintf("K32: %s %x-%x", art == KN_PORT ? "Port" : "Speicher", ab, ab + n - 1);
    kprintf(" fuer %s abgelehnt, gehoert %s\n", neu, b->name);
}
/* 0 = ok, 1 = belegt (hat: von wem), 2 = unsinnig oder Liste voll. Dasselbe noch einmal vom selben Besitzer ist kein Fehler, eine Leitung zaehlt aber je Anmeldung */
int bes_nimm(u32 art, u32 ab, u32 n, u32 flags, u16 wer, const char *name, const void **hat)
{
    int i, k = -1; BES *b; u32 max = art == KN_PORT ? 0x10000UL : art == KN_IRQ ? 16 : art == KN_DMA ? 8 : 0;
    if (art < KN_PORT || art > KN_SPEICHER || !n || ab + n < ab || max && (ab >= max || n > max - ab)) return 2;
    if (fremd(art, ab, n)) { if (hat) *hat = &rechner; sag(art, ab, n, name, &rechner); return 1; }
    for (i = 0; i < nl; i++) {
        b = &l[i]; if (!b->art) { if (k < 0) k = i; continue; } if (b->art != art || ab >= b->ab + b->n || b->ab >= ab + n) continue;
        if (b->wer >= 0x100 && !dos_da(b->wer)) { b->art = 0; if (k < 0) k = i; continue; }   /* residentes Programm, das sich selbst entfernt hat */
        if (b->wer == wer && b->ab == ab && b->n == n && art != KN_IRQ) { if (!(flags & KN_STILL)) b->flags = (u16)flags; return 0; }
        if (b->flags & flags & KN_TEILEN) continue;
        if (hat) *hat = b; sag(art, ab, n, name, b); return 1;
    }
    if (k < 0) { if (nl == MAXB) { kprintf("K32: Besitzliste voll\n"); return 2; } k = nl++; }
    b = &l[k]; b->ger = (u16)ger_fuer(art, ab, wer); ger_nimm(b->ger, wer); b->ab = ab; b->n = n; b->flags = (u16)flags; b->wer = wer; for (i = 0; i < 15 && name[i]; i++) b->name[i] = name[i]; while (i < 16) b->name[i++] = 0; b->art = (u16)art; return 0;
}
static void aus(BES *b)                            /* Eintrag weg; war es der letzte fuer sein Geraet, ist das wieder frei (bei RDK2 bestimmt das der Lebenslauf) */
{
    int i; u16 g = b->ger; b->art = 0; if (!g || tr_zwei(b->wer)) return; for (i = 0; i < nl; i++) if (l[i].art && l[i].ger == g) return; ger_frei(g);
}
int bes_gib(u32 art, u32 ab, u16 wer)             /* wer 0: nur stillschweigend Genommenes (d_dmaan), egal von wem; 0 = ok */
{
    int i; for (i = 0; i < nl; i++) if (l[i].art == art && l[i].ab == ab && (wer ? l[i].wer == wer : l[i].flags & KN_STILL)) { aus(&l[i]); return 0; } return 1;
}
int bes_weg(u16 wer) { int i, k = 0; for (i = 0; i < nl; i++) if (l[i].art && l[i].wer == wer) { aus(&l[i]); k++; } return k; }   /* Programm zu Ende, Treiberstart gescheitert */
int bes_menge(u16 wer) { int i, k = 0; for (i = 0; i < nl; i++) k += l[i].art && l[i].wer == wer; return k; }
int bes_geraet(u16 wer, u32 g) { int i, k = 0; for (i = 0; i < nl; i++) if (l[i].art && l[i].wer == wer && l[i].ger == g) { l[i].art = 0; k++; } return k; }   /* alles zu einem abgezogenen Geraet */
int bes_api(FRAME *f, u8 *p)                      /* D720h nehmen, D721h zurueckgeben, D722h Eintrag BX lesen; p: BES, 32 Bytes. DOS-Fehler: 5 belegt (dann steht dort der andere), 13 unsinnig oder voll, 18 */
{
    BES *b = (BES *)p; const void *h; int i, k; char n[16];
    if (AL(f) == 0x22) { for (k = BX(f), i = 0; i < nl; i++) if (l[i].art && !k--) { *b = l[i]; return 0; } return 18; }
    if (AL(f) == 0x21) return bes_gib(b->art, b->ab, dos_psp()) ? 18 : 0;
    for (i = 0; i < 15 && b->name[i]; i++) n[i] = b->name[i]; n[i] = 0; if (!i) kcpy(n, "Programm", 9);
    i = bes_nimm(b->art, b->ab, b->n, b->flags & KN_TEILEN, dos_psp(), n, &h); if (i == 1) *b = *(const BES *)h; return i == 1 ? 5 : i ? 13 : 0;
}
