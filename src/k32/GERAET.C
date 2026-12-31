/* GERAET.C - Geraeteliste des Kerns (sdk/RD2K32.H Gebiet 3, docs/KERN32.md, Etappe A4a). Flach, 64 Bytes je Geraet, eine Seite fuer 64 Geraete, mehr nach Bedarf.
 * Gefuellt aus PCI beim ersten Gebrauch und von Treibern. Treiber und Programme sehen nur Nummern (ab 1) und Kopien.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "K.H"
#include "RD2K32.H"
#define JE 64
#define SEITEN 16
typedef char pruefe_kger[sizeof(KGER) == JE ? 1 : -1];
static KGER *l[SEITEN]; static u32 n; static u8 gesucht;

KGER *ger(GERNR g) { return g && g <= n ? &l[(g - 1) / JE][(g - 1) % JE] : 0; }
u32 ger_zahl(void) { return n; }
static KGER *platz(void)
{
    u32 g; KGER *x; for (g = 1; (x = ger(g)) != 0; g++) if (!x->zustand) break;
    if (!x) { if (n == JE * SEITEN || !(n % JE) && !l[n / JE] && !(l[n / JE] = (KGER *)kdrv_hol(4096, 0))) return 0; x = ger(g = ++n); }
    { u32 i; KGER *k; for (i = 1; (k = ger(i)) != 0; i++) if (k->eltern == g) k->eltern = 0; }   /* die Nummer gehoert jetzt einem anderen */
    kset(x, 0, sizeof *x); x->groesse = sizeof *x; x->fassung = 1; x->nr = (u16)g; return x;
}
void ger_suche(void)                              /* PCI einmal ganz durchsehen */
{
    KPCI p; KGER *x; u32 i, v; if (gesucht) return; gesucht = 1;
    for (i = 0; !kdrv_pcisuche(0xFFFF, 0xFFFFFFFFUL, i, &p) && (x = platz()) != 0; i++) {
        x->bus = KBUS_PCI; x->zustand = KZ_FREI; x->ort = p.ort; x->hst = p.hst; x->ger = p.ger; x->klasse = p.klasse; x->irq = (u8)p.irq;
        if (!(kdrv_pcilies(p.ort, 12) >> 16 & 0x7F)) { v = kdrv_pcilies(p.ort, 0x2C); x->uhst = (u16)v; x->uger = (u16)(v >> 16); }
    }
    if (n) kprintf("K32: %u PCI-Geraete\n", n);
}
int ger_passt(const KGER *x, const KPASS *p, u32 k)
{
    for (; k--; p++) if (p->bus == x->bus && (p->hst == 0xFFFF || p->hst == x->hst) && (p->ger == 0xFFFF || p->ger == x->ger) && !((x->klasse ^ p->klasse) & p->maske)) return 1;
    return 0;
}
GERNR ger_fuer(u32 art, u32 ab, u16 wer)          /* zu welchem Geraet gehoert, was jemand gerade nimmt? Ports und Speicher nach den Bereichen im PCI-Konfigurationsraum, die Leitung nach dem, was er schon hat */
{
    u32 g, i, v; KGER *x; if ((g = tr_akt(wer)) != 0) return g; if (art == KN_DMA || art != KN_IRQ && ab < 0x400) return 0; ger_suche();
    for (g = 1; (x = ger(g)) != 0; g++) {
        if (x->bus != KBUS_PCI) continue; if (art == KN_IRQ) { if (x->irq == ab && x->treiber == wer) return g; continue; }
        if (x->klasse >> 8 == 0x0604) continue;
        for (i = 0; i < 6; i++) { v = kdrv_pcilies(x->ort, 0x10 + i * 4); if (art == KN_PORT ? v & 1 && ab - (v & 0xFFFC) < 0x100 && v & 0xFFFC : !(v & 1) && v & ~15UL && (v & ~15UL) == (ab & ~15UL)) return g; if ((v & 7) == 4) i++; }
    }
    return 0;
}
void ger_nimm(GERNR g, u16 wer) { KGER *x = ger(g); if (x && !tr_zwei(wer) && x->zustand == KZ_FREI) { x->treiber = wer; x->zustand = KZ_LAEUFT; } }   /* Treiber nach 1.x und Programme: wer nimmt, hat es */
int ger_eigen(GERNR g) { KGER *x = ger(g); return x && x->bus != KBUS_PCI; }
void ger_frei(GERNR g) { KGER *x = ger(g); if (!x || !x->zustand) return; if (ger_eigen(g) && !(x->merk & KGN_FREI && x->zustand != KZ_WEG)) kset(x, 0, sizeof *x); else { x->treiber = 0; x->zustand = KZ_FREI; } }   /* fuer andere genannt: der naechste darf es versuchen */
void ger_loesch(GERNR g) { KGER *x = ger(g); if (x) x->zustand = 0; }
int ger_api(u32 nr, u8 *p) { u32 g; KGER *x; ger_suche(); for (g = 1; (x = ger(g)) != 0; g++) if (x->zustand && !nr--) { kcpy(p, x, sizeof *x); return 0; } return 18; }

/* ---- Gebiet 3 fuer Treiber ---- */
static GERNR __cdecl g_neu(const KGER *q)         /* ISA, USB: Geraete, die der Kern nicht selbst findet */
{
    KGER k, *x; u16 w = tr_rufer(), nr; if (!w || k_struktur(&k, sizeof k, q, 32) || !k.bus || k.bus == KBUS_PCI || k.eltern && !ger(k.eltern) || !(x = platz())) return 0;
    nr = x->nr; *x = k; x->nr = nr; x->fassung = 1; x->zustand = KZ_FREI; x->von = w; x->treiber = k.merk & KGN_FREI ? 0 : w; x->name[31] = 0; return nr;
}
static int __cdecl g_lies(GERNR g, KGER *z) { KGER *x = ger(g); u32 k = z->groesse; if (!x || !x->zustand || k < 32) return 1; kset(z, 0, k); kcpy(z, x, k < sizeof *x ? k : sizeof *x); z->groesse = (u16)k; return 0; }
static GERNR __cdecl g_naechstes(GERNR g, const KPASS *p) { KGER *x; ger_suche(); while ((x = ger(++g)) != 0) if (x->zustand && (!p || ger_passt(x, p, 1))) return g; return 0; }
static int __cdecl g_weg(GERNR g) { KGER *x = ger(g); u16 w = tr_rufer(); if (!x || !w || x->treiber != w && x->von != w || x->zustand == KZ_WEG) return 1; if (x->zustand == KZ_FREI && x->von == w) { kset(x, 0, sizeof *x); return 0; } if (x->zustand < KZ_LAEUFT) return 1; x->zustand = KZ_WEG; tr_abgezogen(); return 0; }
static u32 __cdecl g_bereich(GERNR g, u32 i) { KGER *x = ger(g); return x && x->bus == KBUS_PCI && i < 6 ? kdrv_pcilies(x->ort, 0x10 + i * 4) : 0; }
static KGERAETE tab;
const void *ger_gebiet(void)
{
    if (!tab.groesse) { tab.fassung = 1; tab.neu = (GERNR (__cdecl *)(const KGER *))k_huelle((void *)g_neu); tab.lies = (int (__cdecl *)(GERNR, KGER *))k_huelle((void *)g_lies); tab.naechstes = (GERNR (__cdecl *)(GERNR, const KPASS *))k_huelle((void *)g_naechstes);
        tab.weg = (int (__cdecl *)(GERNR))k_huelle((void *)g_weg); tab.bereich = (u32 (__cdecl *)(GERNR, u32))k_huelle((void *)g_bereich); tab.groesse = sizeof tab; }
    return &tab;
}
