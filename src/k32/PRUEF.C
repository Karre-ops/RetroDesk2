/* PRUEF.C - Pruefmodus des Kerns, RDKERN=PRUEF in CONFIG.SYS (docs/KERN32.md, Etappe A4a). Findet Fehler in Treibern, die sonst lange unbemerkt bleiben:
 * freigegebener Speicher wird mit CCh gefuellt, Dienste im falschen Zusammenhang, zu lange Interrupts, Nacharbeit und Faeden, vertauschte Reihenfolge von Sperren
 * stehen im Protokoll, und mit INT 2Fh AX=D709h scheitert beim naechsten Laden die n-te Anforderung. Ohne den Schalter kostet jeder Haken eine Abfrage.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "K.H"
#include "RD2K32.H"
u8 k_pruef; static u32 soll, zahl;
void pruef_start(void) { zahl = 0; }
int pruef_scheitert(const char *was) { if (!k_pruef || !tr_laed()) return 0; if (++zahl != soll) return 0; kprintf("K32: Pruefmodus: Anforderung %u (%s) scheitert\n", zahl, was); return 1; }
int pruef_api(FRAME *f) { DX(f) = (u16)zahl; if (!k_pruef) return 1; soll = BX(f); return 0; }   /* BX: die wievielte Anforderung beim naechsten Laden scheitert, 0 = keine; DX: wie viele es beim letzten waren */

static struct { const char *was; u16 wer; } schon[32]; static int ns;
static int neu(const char *was, u16 wer) { int i; for (i = 0; i < ns; i++) if (schon[i].was == was && schon[i].wer == wer) return 0; if (ns == 32) return 0; schon[ns].was = was; schon[ns].wer = wer; ns++; return 1; }
void pruef_kontext(const char *was, u32 rueck) { u16 w = tr_wer(rueck); if (imirq && w && neu(was, w)) kprintf("K32: Pruefmodus: %s ruft %s im Interrupt oder in der Nacharbeit\n", tr_name(w), was); }
void pruef_dauer(const char *was, u32 f, u32 us, u32 grenze) { u16 w; if (us > grenze && (w = tr_wer(f)) != 0 && neu(was, w)) kprintf("K32: Pruefmodus: %s: %s dauerte %u us\n", tr_name(w), was, us); }

/* Wer A haelt und B nimmt, waehrend ein anderer B haelt und A nimmt, wartet irgendwann ewig. Gemerkt wird jede Folge, gemeldet die umgekehrte */
static struct { const void *w; const KSPERRE *s; } an[16]; static struct { const KSPERRE *a, *b; } folge[64]; static int nf;
void pruef_sperre(const void *w, const KSPERRE *s, int nimmt)
{
    int i, k, frei = -1; if (!nimmt) { for (i = 0; i < 16; i++) if (an[i].s == s) an[i].s = 0; return; }
    for (i = 0; i < 16; i++) { if (!an[i].s) { frei = i; continue; } if (an[i].w != w || an[i].s == s) continue;
        for (k = 0; k < nf; k++) { if (folge[k].a == an[i].s && folge[k].b == s) break; if (folge[k].a == s && folge[k].b == an[i].s) { u16 t = tr_wer((u32)s); if (neu("sperr", t)) kprintf("K32: Pruefmodus: %s nimmt zwei Sperren in wechselnder Reihenfolge (%x, %x)\n", tr_name(t), (u32)an[i].s, (u32)s); break; } }
        if (k == nf && nf < 64) { folge[nf].a = an[i].s; folge[nf].b = s; nf++; } }
    if (frei >= 0) { an[frei].w = w; an[frei].s = s; }
}
void pruef_weg(void) { ns = nf = 0; kset(an, 0, sizeof an); }   /* ein Treiber ist weg: seine Adressen vergibt der Kern neu */
