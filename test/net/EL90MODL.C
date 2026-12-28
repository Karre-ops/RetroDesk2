/* EL90MODL.C - EL90X.DRV mit eingebautem Registermodell statt der Karte, als ladbarer Treiber: laeuft in RD2 mit den echten Diensten von RDTREIB.MOD
 * (DMA-Puffer, SS != DS). So laesst sich NETPRUEF.EXE mit der Auskunft des Treibers ansehen (test/el90x.sh pruef). Die Gegenstelle bleibt stumm.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#define EL_PROBE
#define EL_MODELL                                 /* die Ausfuhrtabelle steht unten */
#define DrvDienst dienst_
#include "../../src/drv/EL90X.C"
#undef DrvDienst
static RDDIENST my; static const RDDIENST FAR *echt;
static void leitungaus(const BYTE *f, WORD n) { (void)f; (void)n; }
static WORD RDEXPORT x_puffer(RDPUFFER FAR *b, WORD n) { WORD e = echt->puffer(b, n); if (!e) { dma_von = b->bus; dma_bis = dma_von + n; dma_z = b->p; dma_verboten = 0; } return e; }
static void RDEXPORT x_warte(WORD us) { zeit((DWORD)us * 10); }
static WORD RDEXPORT x_suche(WORD h, WORD ge, WORD nr, RDPCI FAR *g) { if (h != 0x10B7 || ge != 0x9055 || nr) return RD_ERR_NOTFOUND; g->ort = GORT; g->hst = h; g->ger = ge; g->irq = cfg[0x3C]; g->bar[0] = cw(0x10) | (DWORD)cw(0x12) << 16; return 0; }
static WORD RDEXPORT x_pl(WORD o, WORD r) { return pl(o, r); }
static void RDEXPORT x_ps(WORD o, WORD r, WORD v)   /* Bus-Master dazu an einer echten PCI-Karte schalten: Strg+Alt+Entf muss ihn ausschalten (RDTREIB) */
{
    static RDPCI g; ps(o, r, v);
    if (r == 4 && !echt->pcisuche(0x10EC, 0x8029, 0, &g)) echt->pcischr(g.ort, 4, (WORD)(echt->pcilies(g.ort, 4) & ~4 | v & 4));
}
static WORD RDEXPORT DrvDienst(const RDDIENST FAR *x)
{
    WORD k; echt = x; for (k = 0; k < sizeof my; k++) ((BYTE *)&my)[k] = ((const BYTE FAR *)x)[k];
    grund_(); my.bus |= RDB_PCI; my.puffer = x_puffer; my.warte = x_warte; my.pcisuche = x_suche; my.pcilies = x_pl; my.pcischr = x_ps;
    return dienst_(&my);
}
static struct { WORD n; FARPROC f[4]; } ex = { 4, { (FARPROC)DrvTab, 0, 0, (FARPROC)DrvDienst } };
void FAR * RDAPI RdModInit(void) { return &ex; }
