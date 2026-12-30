/* LISTE.C - Kerntreiber nach der Treiberliste laden (docs/KERN32.md, Abschnitt Treiber von selbst laden), GPL v2 oder spaeter.
 * Nach der letzten Zeile aus CONFIG.SYS sucht der Kern zu jedem PCI-Geraet, das noch niemand bedient, in \RD2\TREIBER\TREIBER.LST (Abschnitt RDTK, tools/mktlst.py)
 * den besten Treiber und laedt ihn aus demselben Ordner. Was in einer Zeile DEVICE= steht, laedt nie von selbst: weder ein zweites Mal noch, wenn es gesperrt ist
 * oder dort scheiterte. Von selbst kommt nur, was an dieser Kennung auf echter Hardware lief; RDKERN=TREIBER nimmt auch im Emulator Geprueftes. */
#include "K.H"
#include "RD2K32.H"
typedef struct { char k[4]; u16 fassung, ndat, ldat, npass, lpass, frei; u32 summe; } LK;   /* "RDTK", 0100h; summe: CRC-32 des Abschnitts, das Feld selbst als 0 */
typedef struct { char datei[13]; u8 art; u16 version; } LD;                                 /* art Bit 0: nur auf Wunsch */
typedef struct { u16 dat, stand; KPASS p; } LP;
typedef char lk_20[sizeof(LK) == 20 && sizeof(LD) == 16 && sizeof(LP) == 20 ? 1 : -1];
#define NN 24
static char nn[NN][12]; static u32 n_; u8 liste_mehr;    /* Namen aus DEVICE= und schon Versuchtes; RDKERN=TREIBER */
static int bekannt(const char *z) { u32 i, k; for (i = 0; i < n_; i++) { for (k = 0; k < 12 && z[k] && (z[k] & 0xDF) == (nn[i][k] & 0xDF); k++) ; if (k == 12 || !z[k] && !nn[i][k]) return 1; } return 0; }
void liste_nenn(const char *z, u32 n) { u32 i; if (n > 12 || n_ == NN) return; for (i = 0; i < 12; i++) nn[n_][i] = i < n ? z[i] : 0; n_++; }
static u8 *lies(char *pfad, u32 *n)               /* die ganze Liste; 0 = keine */
{
    static SFT s; u8 *b = 0; u32 g = 0; int e; kset(&s, 0, sizeof s); if ((e = fs_open(pfad, &s)) != 0) { if (e != 2 && e != 3) kprintf("K32: TREIBER.LST: Fehler %d\n", e); return 0; }
    *n = s.size; if (*n >= 10 && *n <= 0x10000UL && (b = (u8 *)kdrv_hol(*n, 0)) != 0 && (fs_read(&s, b, *n, &g) || g != *n)) { kb_free1(V2P(b)); b = 0; }
    if (drv[s.drv].offen) drv[s.drv].offen--; if (!b) kputs("K32: TREIBER.LST nicht lesbar\n"); return b;
}
static LK *suche(u8 *b, u32 n)                    /* hinter RDTL (Kopf 10) und RDTX (Kopf 20) */
{
    u32 a, s, l; LK *k; if (kcmp(b, "RDTL", 4)) return 0; a = 10 + (u32)W(b + 6) * W(b + 8); if (a + 20 > n || kcmp(b + a, "RDTX", 4)) return 0;
    a += 20 + (u32)W(b + a + 6) * W(b + a + 8) + (u32)W(b + a + 10) * W(b + a + 12); if (a + sizeof(LK) > n || kcmp(b + a, "RDTK", 4)) return 0;
    k = (LK *)(b + a); if (k->fassung != 0x100 || k->ldat < sizeof(LD) || k->lpass < sizeof(LP)) return 0; l = sizeof(LK) + (u32)k->ndat * k->ldat + (u32)k->npass * k->lpass; if (l > n - a) return 0;
    s = k->summe; k->summe = 0; return k_crc32(0xFFFFFFFFUL, (u8 *)k, l) == ~s ? k : 0;
}
void liste_lade(void)
{
    static char pf[40]; char *z; u8 *b, *d, *p; LK *k; LP *q; LD *t, *best; u32 n, g, bg, i, w, bw, da; KGER *x; int e;
    if (start_art()) return; kcpy(pf, "C:\\RD2\\TREIBER\\TREIBER.LST", 27); pf[0] = (char)('A' + bootdrv); z = pf + 15; if (!(b = lies(pf, &n))) return;
    if (!(k = suche(b, n))) { kputs("K32: TREIBER.LST ohne gueltige Liste der Kerntreiber\n"); kb_free1(V2P(b)); return; }
    d = (u8 *)(k + 1); p = d + (u32)k->ndat * k->ldat; ger_suche();
    /* Ein Treiber nimmt gleich jedes Geraet, das zu ihm passt. Darum entscheidet der beste Treffer ueber alle Geraete, sonst naehme einer fuer die ganze Klasse
     * auch die Karte, fuer die es einen eigenen gibt: genaue Kennung vor Klasse, dann Teststand, dann Version, sonst der erste */
    do {
        best = 0; bw = bg = 0;
        for (g = 1; (x = ger(g)) != 0; g++) {
            if (x->bus != KBUS_PCI || x->zustand != KZ_FREI || x->treiber) continue;
            for (i = 0; i < k->npass; i++) {
                q = (LP *)(p + i * k->lpass); if (q->dat >= k->ndat || !ger_passt(x, &q->p, 1)) continue; t = (LD *)(d + q->dat * k->ldat);
                if (t->art & 1 || t->datei[12] || !t->datei[0] || q->stand < (liste_mehr ? KP_EMULATOR : KP_HARDWARE) || bekannt(t->datei) || kdrv_geladen(t->datei)) continue;
                w = (u32)(q->p.ger != 0xFFFF) << 31 | (u32)(q->stand & 3) << 16 | t->version; if (!best || w > bw) { best = t; bw = w; bg = g; }
            }
        }
        if (best) {
            kcpy(z, best->datei, 13); liste_nenn(z, kslen(z)); if (!bekannt(z)) break;   /* Merkliste voll */
            kprintf("K32: Geraet %u: %s aus TREIBER.LST\n", bg, z); if ((e = kdrv_lade(pf)) != 0 && e != 100) kprintf("K32: %s: Fehler %d\n", pf, e);   /* dann vielleicht der naechstbeste */
        }
    } while (best);
    for (g = 1; !liste_mehr && (x = ger(g)) != 0; g++) if (x->bus == KBUS_PCI && x->zustand == KZ_FREI && !x->treiber) {
        for (da = i = 0; i < k->npass && !da; i++) { q = (LP *)(p + i * k->lpass); if (q->dat >= k->ndat || !ger_passt(x, &q->p, 1)) continue; t = (LD *)(d + q->dat * k->ldat); da = !(t->art & 1) && !t->datei[12] && q->stand == KP_EMULATOR && !bekannt(t->datei); }
        if (da) kprintf("K32: Geraet %u: %s in der Liste, noch nicht auf echter Hardware geprueft\n", g, t->datei);
    }
    kb_free1(V2P(b));
}
