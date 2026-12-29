/* EL90X.C - Netztreiber fuer 3Com 3C905B-TX und gleich zu bedienende PCI-Karten (EL90X.DRV, docs/HARDWARE.md), 28.12.2026.
 * NETDRV, Dienste von RDTREIB.MOD, kein DOS, kein BIOS, kein Interrupt: die Karte legt Rahmen selbst in den DMA-Puffer, RDTCP holt sie mit
 * recv() ab. Alles zum Chip und die Quellen stehen in EL90X.H. Laeuft ab 386 (PCI); das wird geprueft, bevor 32-Bit-Befehle kommen.
 * Module laufen mit SS != DS: Zeiger nur auf static. SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <conio.h>
#pragma intrinsic(inp, outp, inpw, outpw)
#include "RD2.H"
#include "RD2DRV.H"
#include "HWB.H"

static const RDDIENST FAR *d; static WORD io;
#ifdef EL_PROBE                                   /* test/net/EL90PROB.C: Ports eines Registermodells */
#include "EL90PORT.H"
#else
/* Die Abfrage kommt auch aus dem Zeitgeber-Interrupt (TASK.C, task_tick -> input_poll), solange ein Programm rechnet: die oberen Haelften der 32-Bit-Register gehoeren dem unterbrochenen Programm */
DWORD ein32(WORD p);
#pragma aux ein32 = ".386" "push eax" "in eax,dx" "push eax" "pop cx" "pop dx" "pop eax" "mov ax,cx" parm [dx] value [dx ax] modify [cx]
void aus32(WORD p, DWORD v);
#pragma aux aus32 = ".386" "push eax" "push cx" "push ax" "pop eax" "out dx,eax" "pop eax" parm [dx] [cx ax]
#define e8(r) ((BYTE)inp(io + (r)))
#define e16(r) ((WORD)inpw(io + (r)))
#define e32(r) ein32((WORD)(io + (r)))
#define a8(r, v) outp(io + (r), (BYTE)(v))
#define a16(r, v) outpw(io + (r), (WORD)(v))
#define a32(r, v) aus32((WORD)(io + (r)), (v))
#endif
void kop(BYTE FAR *z, const BYTE FAR *q, WORD n);
#pragma aux kop = ".386" "push ds" "mov ds,dx" "mov ax,cx" "shr cx,2" "cld" "rep movsd" "mov cx,ax" "and cx,3" "rep movsb" "pop ds" parm [es di] [dx si] [cx] modify [ax]
#define FERN FAR
#define WARTE(us) d->warte(us)
#define PLIES(o, r) d->pcilies(o, r)
#define PSCHR(o, r, w) d->pcischr(o, r, w)
#include "EL90X.H"

static RDPUFFER pu; static BYTE an; static WORD irq, ger, ea;
static const HWID FAR *kenn(WORD FAR *n);
static void ablassen(void) { halt(); d->gib(KN_PORT, io); }
static void RDEXPORT n_done(void) { if (an) { ablassen(); d->pufrei(&pu); an = 0; } }
static WORD RDEXPORT n_init(WORD param)           /* die Karte wird ueber PCI gesucht, param gilt nur fuer ISA-Karten */
{
    static RDPCI g; const HWID FAR *k; WORD n, j, nr; BYTE da = 0;
    (void)param;
    if (!d) return RD_ERR_VERSION;                /* ohne RDTREIB geladen */
    n_done(); schritt = NZ_KEINE; kaputt = 1; host = 0; verb = voll = 0; mbit = 0; fehlt = 0;
    if (!(d->bus & RDB_PCI)) return RD_ERR_NOTFOUND;   /* gibt es erst ab 386 */
    for (k = kenn(&n), j = 0; j < n && !da; j++) for (nr = 0; nr < 4 && !da && !d->pcisuche(k[j].hst, k[j].ger, nr, &g); nr++) {
        ort = g.ort; irq = g.irq; ger = g.ger; ea = io = (WORD)g.bar[0] & 0xFF80;   /* 128 Ports (REF 73) */
        if (!(g.bar[0] & 1) || !io) { schritt = NZ_PORT; continue; }
        if (d->nimm("EL90X.DRV", KN_PORT, io, 128, 0)) continue;
        strom(); if (!(da = karte())) d->gib(KN_PORT, io);
    }
    if (!da) return RD_ERR_NOTFOUND;
    busan();
    for (nrx = 12; d->puffer(&pu, ELPLATZ(nrx)); nrx >>= 1) if (nrx <= 3) { ablassen(); schritt = NZ_SPEICHER; return RD_ERR_NOMEM; }   /* 20 KB, notfalls 11 oder 6 */
    dpd = (volatile ELD FAR *)pu.p; upd = dpd + 1; sp = (BYTE FAR *)pu.p + 16 + 16 * nrx; ep = sp + PUFG; bbus = pu.bus; dpd->len = 0;
    leitung(); for (j = 0; j < 25 && verb == 1; j++) { d->warte(20000); leitung(); }   /* hoechstens eine halbe Sekunde; kommt die Verbindung spaeter, merkt es pflege() */
    if (!einrichten()) { ablassen(); d->pufrei(&pu); return RD_ERR_TIMEOUT; }
    an = 1; return 0;
}
static WORD RDEXPORT n_mac(BYTE FAR *m) { WORD k; for (k = 0; k < 6; k++) m[k] = mac[k]; return an ? 0 : RD_ERR_NOTSUP; }
static WORD RDEXPORT n_send(const BYTE FAR *f, WORD n)
{
    if (!an || n > 1514) return RD_ERR_NOTSUP;
    if (!txfrei()) return kaputt ? RD_ERR_TIMEOUT : RD_ERR_BUSY;
    kop(sp, f, n); while (n < 60) sp[n++] = 0;    /* mit Nullen auffuellen, nicht mit dem vorigen Rahmen */
    txlos(n); return 0;
}
static WORD RDEXPORT n_recv(BYTE FAR *z, WORD max)
{
    WORD n;
    if (!an || kaputt) return 0;
    pflege(); if (kaputt) return 0;
    while ((n = rxda()) != 0) { if (n <= max) { kop(z, rxpuf(), n); rxfrei(); return n; } frx++; rxfrei(); }
    return 0;
}
static DWORD stz[8];
static void zaehler(void)                         /* Statistik der Karte abholen, Lesen loescht */
{
    WORD k;
    if (kaputt) return;
    fen(6); for (k = 0; k < 10; k++) { BYTE b = e8(k); if (k < 6) stz[k] += b; if (k == 8) stz[6] += b; }
    e16(10); e16(12); fen(4); stz[7] += e8(12);
}
static NETSTAND FAR *aus;
static void reg(const char *t, WORD v) { WORD i, k = aus->nreg; if (k >= 20) return; for (i = 0; i < 11 && t[i]; i++) aus->reg[k].name[i] = t[i]; aus->reg[k].name[i] = 0; aus->reg[k].wert = v; aus->nreg = k + 1; }
static WORD RDEXPORT n_stand(NETSTAND FAR *s)
{
    static const char *const zn[8] = { "Traegerverl", "SQE", "Mehrfachkol", "Einzelkol", "SpaeteKol", "RxUeberlauf", "Verzoegert", "BadSSD" };
    const char *t; WORD k;
    if (!d || s->groesse < sizeof(NETSTAND)) return RD_ERR_VERSION;
    aus = s; s->schritt = schritt; s->nreg = 0; s->ort = ort; s->ea = ea; s->irq = irq;
    t = ger == 0x9200 ? "3Com 3C905C-TX" : ger == 0x9055 ? "3Com 3C905B-TX" : ger ? "3Com (EtherLink XL)" : ""; for (k = 0; (s->karte[k] = t[k]) != 0; k++) ;
    if (an && !kaputt) leitung();
    s->verb = verb; s->voll = voll; s->mbit = verb == 2 ? mbit : 0; s->gesendet = ntx; s->empfangen = nrxg; s->sfehler = ftx; s->efehler = frx; s->neu = neu;
    if (!an) return 0;
    zaehler();
    reg("ASIC", asic); reg("EEPROM ok", summe); reg("IntStatus", e16(R_BEF)); reg("TxFehler", txletzt); reg("RxFehler", rxletzt);
    reg("DmaCtrl", (WORD)e32(R_DMA)); reg("DmaCtrl hi", (WORD)(e32(R_DMA) >> 16)); reg("UpStatus", (WORD)e32(R_UPST));
    if (!kaputt) { fen(3); reg("MacControl", e16(6)); reg("Xcvr", (WORD)(e32(0) >> 20 & 15)); fen(4); reg("NetDiag", e16(6)); reg("Medium", e16(10)); reg("PHY Status", ml(1)); reg("PHY Partner", ml(5)); }
    for (k = 2; k < 8; k++) reg(zn[k], stz[k] > 0xFFFF ? 0xFFFF : (WORD)stz[k]);
    return 0;
}
static NETDRVS tab = { { { { 'R', 'D', 'R', 'V' }, DRV_NET, 0x0100, sizeof(NETDRVS), "3C905B", n_init, n_done }, n_mac, n_send, n_recv }, n_stand };
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
static WORD RDEXPORT DrvDienst(const RDDIENST FAR *x)
{
    if (x->version >> 8 != 1 || x->groesse < sizeof(RDDIENST)) return RD_ERR_VERSION;
    d = x; return 0;
}
/* 905C-TX, 980-TX und SOHO100-TX bedienen Linux, FreeBSD und iPXE genauso; T4, Glasfaser, Notebook-Karten und die alte 905 (ohne B) nicht */
HWK_ANF(4)
    HWK_PCI(0x10B7, 0x9055, HT_UNGEPRUEFT), HWK_PCI(0x10B7, 0x9200, HT_UNGEPRUEFT), HWK_PCI(0x10B7, 0x9800, HT_UNGEPRUEFT), HWK_PCI(0x10B7, 0x7646, HT_UNGEPRUEFT)
HWK_ENDE
static const HWID FAR *kenn(WORD FAR *n) { *n = hwk.n; return hwk.id; }
#ifndef EL_MODELL
HWB4(HB_NETZ, HE_HAND, 0, "3Com 3C905B/C (PCI)", "Netz", "Adapter", "EL90X.DRV", 0, HV_KEINE, 0, 0)
#endif
