/* EL90PROB.C - faehrt EL90X.DRV (16 Bit, unter DOS) und EL90X.K32 (32 Bit, mit -bt=linux auf dem Entwicklungsrechner) gegen das Registermodell
 * EL90MOD.H: test/el90x.sh. Jede Zeile "ok" oder "FEHLER"; "verstoesse" zaehlt, was die echte Karte nicht vertruege.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#define EL_PROBE
#ifdef __386__
#include "RD2K32.H"
#define start tr_start                             /* der Treiber heisst seine Rueckrufe wie diese Probe ihre Schritte */
#define ruhe tr_ruhe
#define ende tr_ende
#include "../../src/k32/drv/EL90X.C"
#undef start
#undef ruhe
#undef ende
#else
#include "../../src/drv/EL90X.C"
#endif
static int fehl, fall; static BYTE warm; static DWORD spmax = 60000UL, spbelegt; static BYTE irqtot, irqda;
static DWORD rxn, rxfalsch, rxnaechst, txgut, txnaechst; static WORD rxlang;
static BYTE FERNM dmab[41000U];
static BYTE tf_[1536];
#ifndef __386__
static BYTE rf_[1536];
#endif
static const BYTE soll[6] = { 0x00, 0x04, 0x76, 0x12, 0x34, 0xAB };

static BYTE inh(WORD s, WORD k) { return (BYTE)((s >> 8) * 7 + (s & 255) + k * 13 + (k >> 8)); }
static void rxpruef(const BYTE FERNM *p, WORD n)  /* Folge und Inhalt */
{
    WORD k, s = (WORD)(p[14] << 8 | p[15]); rxn++; rxlang = n;
    if (s < (WORD)rxnaechst) rxfalsch++; rxnaechst = s + 1; for (k = 16; k < n; k++) if (p[k] != inh(s, k)) { rxfalsch++; break; }
}
static void leitungaus(const BYTE *f, WORD n)
{
    WORD k, s = (WORD)(f[14] << 8 | f[15]), l = (WORD)(f[16] << 8 | f[17]);
    for (k = 18; k < n; k++) if (f[k] != (BYTE)(k < l ? inh(s, k) : 0)) return;          /* falscher Inhalt oder nicht mit Nullen aufgefuellt */
    if (n != (l < 60 ? 60 : l) || s < (WORD)txnaechst) return; txnaechst = s + 1; txgut++;
}
static BYTE kabel(WORD s, WORD n, BYTE f, BYTE art)   /* art: 0 an uns, 1 Rundruf, 2 fremd, 3 Gruppe */
{
    BYTE h[16]; WORD k; for (k = 0; k < 6; k++) { h[k] = (BYTE)(art == 1 ? 0xFF : soll[k]); h[k + 6] = (BYTE)(0x40 + k); } if (art == 2) h[5] ^= 1; if (art == 3) { h[0] = 1; h[1] = 0; h[2] = 0x5E; }
    h[12] = 8; h[13] = 0; h[14] = (BYTE)(s >> 8); h[15] = (BYTE)s; k = kabelein(h, n, f); motor(); return (BYTE)k;
}
static void altlast(void) { if (warm) kabel(1, 60, 0, 1); }      /* die Leitung schlaeft beim Warmstart nicht: Rundrufe */
static void warte_(DWORD us) { altlast(); zeit(us * 10); }
static WORD genommen; static BYTE besetzt;         /* Besitzliste: Anfang der Ports; besetzt: ein anderer Treiber hat die Karte */
#ifdef __386__
static KIRQ irqf; static KTAKT taktf; static KENDE endef; static u32 taktms, taktn; static int netzda; static KNETZ kn;
static void irqs(void) { WORD k; for (k = 0; k < 50 && irqf && !irqtot && ausgang(); k++) irqf(0); if (k >= 50) { printf("FEHLER Interrupt bleibt stehen\n"); fehl++; longjmp(jb, 1); } }
static void __cdecl k_melde(const char *f, ...) { va_list a; va_start(a, f); printf("       | "); vprintf(f, a); va_end(a); }
static void *__cdecl k_puffer(u32 n, u32 *bus, u32 fl) { (void)fl; if (n > spmax || spbelegt) return 0; spbelegt = n; *bus = dma_von = 0x00234560UL; dma_bis = dma_von + n; dma_z = dmab; dma_verboten = 0; return dmab; }
static void __cdecl k_frei(void *p) { (void)p; spbelegt = 0; dma_verboten = 1; }
static int __cdecl k_irqan(u32 i, KIRQ f, void *g, u32 fl) { (void)g; (void)fl; if (i != 10) return 0; irqf = f; irqda = 1; return 1; }
static void __cdecl k_irqaus(int n) { (void)n; irqf = 0; irqda = 0; }
static void __cdecl k_warte(u32 us) { warte_(us); }
static void __cdecl k_luft(u32 us) { while (us > 100) { warte_(100); us -= 100; irqs(); } warte_(us); irqs(); }
static int __cdecl k_warteauf(volatile u32 *z, u32 ms) { u32 k; for (k = 0; k < ms * 10 && !*z; k++) k_luft(100); return *z != 0; }
static int __cdecl k_pcisuche(u32 h, u32 ge, u32 nr, KPCI *g) { if (!fa.da || h != 0x10B7 || ge != cw(2) || nr) return 1; g->ort = GORT; g->hst = 0x10B7; g->ger = (u16)ge; g->irq = cfg[0x3C]; g->bar[0] = cw(0x10) | (u32)cw(0x12) << 16; return 0; }
static u32 __cdecl k_pl(u32 o, u32 r) { if ((r & 0xFC) == 0xE0) v_(V_PMCSR); return pl((WORD)o, (WORD)r) | (u32)pl((WORD)o, (WORD)(r + 2)) << 16; }
static void __cdecl k_ps(u32 o, u32 r, u32 v) { if ((r & 0xFC) == 0xE0) v_(V_PMCSR); ps((WORD)o, (WORD)r, (WORD)v); ps((WORD)o, (WORD)(r + 2), (WORD)(v >> 16)); altlast(); }
static int __cdecl k_netz(const KNETZ *n) { kn = *n; netzda = 1; return 0; }
static void __cdecl k_empfang(int n, const void *p, u32 l) { (void)n; rxpruef((const BYTE *)p, (WORD)l); }
static int __cdecl k_ende(KENDE f, void *g) { (void)g; endef = f; return 0; }
static int __cdecl k_takt(KTAKT f, void *g, u32 ms) { (void)g; taktf = ms ? f : 0; taktms = ms < 55 ? 55 : ms; return 0; }
static int __cdecl k_nimm(u32 art, u32 ab, u32 n, u32 fl) { (void)fl; if (besetzt || art != KN_PORT || n != 128) return 1; genommen = (WORD)ab; return 0; }
static void __cdecl k_gib(u32 art, u32 ab) { if (art == KN_PORT && (WORD)ab == genommen) genommen = 0; }
static KDIENST kd; static int laeuft;
/* Geraeteliste und Ablauf des Kerns nachgestellt: fuer jedes Geraet der Passliste pruefe und start, ohne Leitung abfragen mit jedem Takt, am Ende ruhe und ende */
static int __cdecl g_lies(GERNR n, KGER *z) { if (n != 1) return 1; memset(z, 0, sizeof *z); z->groesse = sizeof *z; z->nr = 1; z->bus = KBUS_PCI; z->ort = GORT; z->hst = 0x10B7; z->ger = cw(2); z->irq = cfg[0x3C]; return 0; }
static u32 __cdecl g_bereich(GERNR n, u32 i) { return n == 1 && !i ? cw(0x10) | (u32)cw(0x12) << 16 : 0; }
static KGERAETE gtab; static const void *__cdecl k_schnittstelle(u32 g, u32 f) { gtab.groesse = sizeof gtab; gtab.fassung = 1; gtab.lies = g_lies; gtab.bereich = g_bereich; return g == KG_GERAETE && f == 1 ? &gtab : 0; }
static void __cdecl frage(void *g) { (void)g; if (!irqf) leben.abfragen(1); }
static int geraete(void) { u32 i; int r = 99; for (i = 0; i < TreiberInfo.npass; i++) if (fa.da && pass[i].hst == 0x10B7 && pass[i].ger == cw(2) && leben.pruefe(1) == 1) { r = leben.start(1); laeuft = !r; break; } if (!r && !taktf) { taktf = frage; taktms = 55; } return r; }
static int start(void)
{
    int r; memset(&kd, 0, sizeof kd); kd.fassung = KD_FASSUNG; kd.groesse = sizeof kd; kd.cpu = 5; kd.melde = k_melde; kd.puffer = k_puffer; kd.frei = k_frei; kd.irqan = k_irqan; kd.irqaus = k_irqaus;
    kd.warte = k_warte; kd.warteauf = k_warteauf; kd.pcisuche = k_pcisuche; kd.pcilies = k_pl; kd.pcischr = k_ps; kd.netz = k_netz; kd.empfang = k_empfang; kd.luft = k_luft; kd.ende = k_ende; kd.takt = k_takt; kd.nimm = k_nimm; kd.gib = k_gib; kd.schnittstelle = k_schnittstelle;
    nz = -1; hirq = 0; da = 0; probe = 0; altv = 9; altd = 0; verb = voll = kaputt = phy = host = 0; ohne = angest = 0; neu = fehlt = haengt = schritt = 0; netzda = 0; zu = 1; puf = 0; haelt = 0; laeuft = 0; taktf = 0;   /* ein neu geladener Treiber faengt mit Nullen an */
    r = TreiberStart(&kd, ""); if (!r && (r = geraete()) != 0 && (irqf || taktf || spbelegt || irqda || genommen)) { printf("FEHLER start gescheitert und nicht alles zurueckgegeben\n"); fehl++; } return r;
}
static void ende(void)
{
    if (!laeuft) return; laeuft = 0; if (leben.ruhe(1, 5000)) { printf("FEHLER ruhe\n"); fehl++; } irqs(); if (!kn.senden(0, dmab, 60)) { printf("FEHLER senden nach ruhe angenommen\n"); fehl++; }
    if (taktf == frage) taktf = 0; leben.ende(1); if (irqf || taktf || spbelegt || irqda || genommen) { printf("FEHLER ende gibt nicht alles zurueck\n"); fehl++; }
}
static void lauf(DWORD ms) { while (ms--) { zeit(10000); irqs(); if (taktf && ++taktn >= taktms) { taktn = 0; taktf(0); } } }
static int send1(const BYTE *f, WORD n) { int r = kn.senden(0, f, n); irqs(); return r; }
static const BYTE *adresse(void) { return kn.mac; }
#define NAME "EL90X.K32"
#define LETZTER 26
#else
static WORD RDAPI d_puffer(RDPUFFER FAR *b, WORD n) { if (n > spmax || spbelegt) return RD_ERR_NOMEM; spbelegt = n; b->p = dmab; b->n = n; b->bus = dma_von = 0x00234560UL; dma_bis = dma_von + n; dma_z = dmab; dma_verboten = 0; return 0; }
static void RDAPI d_pufrei(RDPUFFER FAR *b) { b->p = 0; spbelegt = 0; dma_verboten = 1; }
static WORD RDAPI d_irqan(WORD i, RDIRQ f, void FAR *g, WORD fl) { (void)i; (void)f; (void)g; (void)fl; irqda = 1; return 0; }
static void RDAPI d_warte(WORD us) { warte_(us); }
static WORD RDAPI d_pcisuche(WORD h, WORD ge, WORD nr, RDPCI FAR *g) { if (!fa.da || h != 0x10B7 || ge != cw(2) || nr) return RD_ERR_NOTFOUND; g->ort = GORT; g->hst = h; g->ger = ge; g->irq = cfg[0x3C]; g->bar[0] = cw(0x10) | (DWORD)cw(0x12) << 16; return 0; }
static WORD RDAPI d_pl(WORD o, WORD r) { return pl(o, r); }
static void RDAPI d_ps(WORD o, WORD r, WORD v) { ps(o, r, v); altlast(); }
static WORD RDAPI d_nimm(LPCSTR w, WORD art, DWORD ab, DWORD n, WORD fl) { (void)w; (void)fl; if (besetzt || art != KN_PORT || n != 128) return RD_ERR_BUSY; genommen = (WORD)ab; return 0; }
static void RDAPI d_gib(WORD art, DWORD ab) { if (art == KN_PORT && (WORD)ab == genommen) genommen = 0; }
static RDDIENST rdd;
static NETSTAND ns;
static int start(void)
{
    rdd.version = 0x0100; rdd.groesse = sizeof rdd; rdd.cpu = 5; rdd.bus = RDB_AT | RDB_PCI; rdd.puffer = d_puffer; rdd.pufrei = d_pufrei; rdd.irqan = d_irqan; rdd.warte = d_warte; rdd.pcisuche = d_pcisuche; rdd.pcilies = d_pl; rdd.pcischr = d_ps;
    rdd.nimm = d_nimm; rdd.gib = d_gib; DrvDienst(&rdd); return tab.n.h.init(0);
}
static void ende(void) { tab.n.h.done(); }
static void lauf(DWORD ms) { WORD n; while (ms--) { zeit(10000); while ((n = tab.n.recv(rf_, 1514)) != 0) rxpruef(rf_, n); } }
static int send1(const BYTE *f, WORD n) { return tab.n.send(f, n); }
static const BYTE *adresse(void) { static BYTE a[6]; tab.n.mac(a); return a; }
#define NAME "EL90X.DRV"
#define LETZTER 25
#endif
static DWORD txmax;                               /* laengster send()-Aufruf in 0,1 us */
static int sende(WORD s, WORD n, WORD mal)        /* 0 = angenommen */
{
    WORD k; int r = 1; DWORD t; for (k = 0; k < n; k++) tf_[k] = (BYTE)(k < 18 ? 0x22 : inh(s, k)); tf_[14] = (BYTE)(s >> 8); tf_[15] = (BYTE)s; tf_[16] = (BYTE)(n >> 8); tf_[17] = (BYTE)n;
    while (mal-- && r) { t = t_; r = send1(tf_, n); if (t_ - t > txmax) txmax = t_ - t; if (r) lauf(1); } return r;
}
static DWORD vsum(void) { DWORD s = 0; WORD k; for (k = 0; k < VMAX; k++) s += verst[k]; return s; }
static void ok(const char *t, int gut, const char *f, ...)
{
    va_list a; WORD k; if (!gut) fehl++; printf("%-6s %2d %s: ", gut ? "ok" : "FEHLER", fall, t); va_start(a, f); vprintf(f, a); va_end(a);
    printf(", verstoesse %lu", (unsigned long)vsum()); for (k = 0; k < VMAX; k++) if (verst[k]) printf(" %s=%lu", vname[k], (unsigned long)verst[k]); printf("\n"); fflush(stdout);
}
static void neuekarte(void) { grund_(); rxn = rxfalsch = rxnaechst = txgut = txnaechst = 0; warm = irqtot = 0; spmax = 60000UL; txmax = 0; spbelegt = 0; }
static int ruhe(void) { WORD k; ende(); for (k = 0; k < 20; k++) { kabel(k, 100, 0, 0); zeit(10000); } return !spbelegt && !genommen && !(cfg[4] & 4) && !verst[V_DEINIT] && !irqda; }   /* nach dem Ende kein DMA */
#define U(x) ((unsigned long)(x))
static int geht(WORD s, WORD n)                   /* n Rahmen hin und zurueck */
{
    DWORD a = rxn, b = txgut; WORD k; for (k = 0; k < n; k++) { sende((WORD)(s + k), 200, 50); kabel((WORD)(s + k), 300, 0, 0); lauf(1); } lauf(5); return rxn - a == n && txgut - b == n && !rxfalsch;
}

#ifdef __386__
static int gehta(WORD s, WORD n) { DWORD a = rxn, b = txgut; geht(s, n); lauf(120); return rxn - a == n && txgut - b == n && !rxfalsch; }   /* wie geht(), mit Zeit fuer die Abfrage */
#endif
static void einer(int nr)
{
    int r = 0, i, g; WORD k, n; DWORD t, a; static const WORD lang[6] = { 60, 61, 62, 63, 1000, 1514 };
    neuekarte(); fall = nr; t = t_;
    switch (nr) {
    case 1:
        r = start(); t = (t_ - t) / 10000; ok("Start", !r && !memcmp(adresse(), soll, 6) && verb == 2 && mbit == 100 && voll && t < 100 && !vsum(), "Ergebnis %d, Verbindung %d, %u Mbit, voll %d, %lu ms", r, verb, mbit, voll, U(t));
        ok("Einstellung", (m.mac & 0x20) && m.filter == 5 && (m.icfg >> 20 & 15) == 8 && (m.icfg & 0xFF0FFFFFUL) == 0x01000000UL && m.maxpkt >= 1514 && !memcmp(m.sta, soll, 6) && !(m.mask[0] | m.mask[1] | m.mask[2]), "MacControl %x, Filter %x, InternalConfig %lx, MaxPkt %u", m.mac, m.filter, U(m.icfg), m.maxpkt);
#ifndef __386__
        ns.groesse = sizeof ns; i = tab.stand(&ns); ok("Auskunft", !i && !ns.schritt && ns.verb == 2 && ns.mbit == 100 && ns.voll && ns.irq == 10 && ns.ea == BASIS && ns.nreg >= 16 && !vsum(), "%s, Schritt %u, %u Register", ns.karte, ns.schritt, ns.nreg);
#endif
        break;
    case 2:
        r = start(); for (k = 0; k < 100 && !r; k++) r = sende(k, (WORD)(k % 3 == 0 ? 42 : k % 3 == 1 ? 60 : 1514), 20); lauf(5);
        ok("Senden", !r && ngesendet == 100 && txgut == 100 && !duplexfalsch && !vsum(), "%lu gesendet, %lu richtig, laengster Aufruf %lu us", U(ngesendet), U(txgut), U(txmax / 10)); break;
    case 3:
        r = start(); for (k = 0; k < 300; k++) { kabel(k, lang[k % 6], 0, (BYTE)(k % 5 == 0)); if (k % 4 == 3) lauf(1); } lauf(5);
        ok("Empfang mit Ringumlauf", !r && rxn == 300 && !rxfalsch && !vsum(), "%lu von 300, falsch %lu", U(rxn), U(rxfalsch));
        g = !r && geht(400, 100); ok("beide Richtungen zugleich", g && !vsum(), "%lu empfangen, %lu gesendet", U(rxn), U(txgut)); break;
    case 4:
        r = start(); for (i = 0; i < 5; i++) { for (k = 0; k < 60; k++) kabel((WORD)(i * 60 + k), 1000, 0, 0); lauf(3); } a = rxn; lauf(600);
        ok("Ueberlauf", !r && a >= 60 && a + rxverworfen + rxueber == 300 && frx == rxueber && !rxfalsch && !vsum(), "%lu empfangen, %lu angebrochen (gezaehlt), %lu stumm verworfen, falsch %lu", U(a), U(rxueber), U(rxverworfen), U(rxfalsch));
        g = !r && geht(400, 30); ok("danach", g && !vsum(), "%lu empfangen, %lu gesendet", U(rxn), U(txgut)); break;
    case 5:
        r = start(); kabel(1, 100, 8, 0); kabel(2, 30, 2, 0); kabel(3, 100, 4, 0); kabel(4, 100, 1, 0); kabel(5, 1600, 0, 0); kabel(6, 100, 0, 0); kabel(7, 100, 0, 2); kabel(8, 100, 0, 3); kabel(9, 100, 0, 1); lauf(5);
        ok("beschaedigte und fremde Rahmen", !r && rxn == 2 && rxnaechst == 10 && !rxfalsch && !vsum(), "%lu angenommen (2 erwartet), Fehler gezaehlt %u", U(rxn), (unsigned)frx); break;
    case 6: case 7:
        r = start(); sende(1, 500, 5); lauf(2);
        if (nr == 6) { txfehler = 0x90; sende(2, 1514, 5); lauf(300); ok("Unterlauf: Rahmen wird wiederholt", !r && txgut == 2 && !vsum(), "%lu richtig gesendet", U(txgut)); g = !r && geht(10, 30); ok("danach", g && !vsum(), "%lu gesendet", U(txgut)); break; }
        for (i = 0; i < 3; i++) { static const BYTE f[3] = { 0x88, 0xA0, 0x84 }; txfehler = f[i]; sende((WORD)(10 + 50 * i), 700, 5); lauf(300); g = !r && geht((WORD)(20 + 50 * i), 20); ok(i == 0 ? "zu viele Kollisionen" : i == 1 ? "Dauersenden" : "Statusstapel voll", !r && g && m.txan && !vsum(), "%lu gesendet, Fehler gezaehlt %u", U(txgut), (unsigned)ftx); }
        break;
    case 8:
        r = start(); phy_.kabel = 0; motor(); lauf(700); i = verb; phy_.partner = 0x4081; phy_.kabel = 1; phyneu(); lauf(3500);
        g = !r && geht(10, 30); ok("Leitung weg und mit 100 halb zurueck", !r && i == 1 && verb == 2 && !voll && mbit == 100 && !(m.mac & 0x20) && g && !duplexfalsch && !vsum(), "weg %d, jetzt %d, %u Mbit, voll %d, falscher Duplex %lu", i, verb, mbit, voll, U(duplexfalsch)); break;
    case 9:
        phy_.kabel = 0; r = start(); t = (t_ - t) / 10000; i = verb; phy_.kabel = 1; phyneu(); lauf(3000);
        g = !r && geht(1, 30); ok("Start ohne Kabel", !r && i == 1 && t < 1000 && verb == 2 && voll && g && !vsum(), "Start %lu ms, danach Verbindung %d", U(t), verb); break;
    case 10:
        phy_.partner = 0x4021; r = start(); g = !r && geht(1, 30); ok("10 Mbit halb duplex", !r && mbit == 10 && !voll && g && !duplexfalsch && !vsum(), "%u Mbit, voll %d", mbit, voll);
        ende(); neuekarte(); phy_.partner = 0x4061; r = start(); g = !r && geht(1, 30); ok("10 Mbit voll duplex", !r && mbit == 10 && voll && g && !duplexfalsch && !vsum(), "%u Mbit, voll %d", mbit, voll); break;
    case 11:
        fa.tot = 1; r = start(); t = (t_ - t) / 10000; ok("Karte antwortet nicht", r && !genommen && schritt == 3 && t < 200 && !(cfg[4] & 4), "Ergebnis %d, Schritt %u, %lu ms", r, schritt, U(t));
        neuekarte(); r = start(); fa.tot = 1; for (k = 0; k < 80; k++) sende(k, 100, 1); lauf(1500); t = txmax / 10; fa.tot = 0; for (k = 0; k < 70; k++) sende((WORD)(100 + k), 100, 1); lauf(600);
        g = !r && geht(300, 30); ok("Karte faellt im Betrieb aus und kommt wieder", !r && t < 50000UL && g, "laengster Aufruf %lu us, neu eingerichtet %u", U(t), neu); break;
    case 12:
        for (i = 0; i < 6; i++) {
            static const WORD f[6] = { 0x0000, 0x2800, 0x5800, 0x3000, 0x3002, 0xFFFF }; static const char *const w[6] = { "Ruecksetzen haengt", "RxReset haengt", "TxReset haengt", "UpStall haengt", "DnStall haengt", "EEPROM haengt" };
            neuekarte(); fa.klemmt = f[i]; if (i == 5) fa.eeklemmt = 1; t = t_; r = start(); t = (t_ - t) / 10000;
            ok(w[i], i == 4 ? !r && t < 1500 : r && !genommen && t < 1500 && !(cfg[4] & 4) && schritt == (i == 5 ? 5 : 4), "Ergebnis %d, Schritt %u, %lu ms", r, schritt, U(t)); if (!r) ende();
        }
        neuekarte(); besetzt = 1; r = start(); besetzt = 0; ok("Karte gehoert einem anderen Treiber: Finger weg", r && !(cfg[4] & 4) && !genommen, "Ergebnis %d", r);
        neuekarte(); r = start(); g = !r && geht(1, 10); ok("danach heile Karte", !r && g && !vsum(), "Ergebnis %d", r);
        fa.dnklemmt = 1; for (k = 0; k < 40; k++) sende((WORD)(50 + k), 100, 1); t = txmax / 10; fa.dnklemmt = 0; lauf(400); for (k = 0; k < 3; k++) sende((WORD)(100 + k), 100, 30); lauf(5);
        g = !r && geht(300, 20); ok("Sende-DMA steht zeitweise", t < 10000 && g && !vsum(), "laengster Aufruf %lu us, neu %u", U(t), neu); break;
    case 13:
        for (i = 0; i < 5; i++) { neuekarte(); r = start(); n = (WORD)geht(1, 15); kabel(20, 500, 0, 0); k = (WORD)ruhe(); ok("Ende und erneuter Start", !r && n && k && !vsum(), "Lauf %d, Ergebnis %d, Ruhe nach dem Ende %u", i + 1, r, k); }
        ende(); ok("zweimal Ende", !(cfg[4] & 4), "Bus aus"); break;
    case 14:
        cfg[0xE0] = 3; r = start(); lauf(3000); g = !r && geht(1, 20); ok("Karte schlaeft beim Start (D3)", !r && !(cfg[0xE0] & 3) && cw(0x10) == (BASIS | 1) && g && !vsum(), "Ergebnis %d, Ports %x, IRQ %u", r, cw(0x10), cfg[0x3C]); break;
    case 15:
        dma_von = dma_bis = 0; m.upl = 0x00345670UL; m.geschaut = 1; m.rxan = 1; m.filter = 5; m.dma = 0x20; cwe(4, 5); warm = 1; r = start(); warm = 0; lauf(5); rxn = rxfalsch = 0;
        g = !r && geht(2, 20); ok("Warmstart mit alter Pufferliste", !r && !verst[V_DMA] && g && !vsum(), "Ergebnis %d", r); break;
    case 16:
        r = start(); geht(1, 10); kaputtbus = 1; kabel(50, 200, 0, 0); lauf(300); g = !r && geht(100, 30); ok("Fehler auf dem PCI-Bus", !r && neu && g && !vsum(), "neu eingerichtet %u", neu);
        for (k = 0; k < 40; k++) { kaputtbus = 1; kabel((WORD)(200 + k), 200, 0, 0); lauf(30); } kaputtbus = 0; ok("dauernde Busfehler: gibt auf", kaputt, "neu eingerichtet %u", neu);
        for (k = 0; k < 70; k++) sende((WORD)(300 + k), 100, 1); lauf(600); g = !r && geht(400, 20); ok("spaeter wieder heil", g, "kaputt %d", kaputt); break;
    case 17:
        fa.da = 0; r = start(); ok("keine Karte", r, "Ergebnis %d", r); neuekarte(); cwe(0x10, 1); r = start(); ok("Karte ohne Ports", r, "Ergebnis %d", r);
        neuekarte(); ee_[10] = ee_[11] = ee_[12] = 0; r = start(); ok("Adresse 0", r && schritt == 6, "Ergebnis %d", r); neuekarte(); ee_[10] = ee_[11] = ee_[12] = 0xFFFF; r = start(); ok("Adresse FF", r && schritt == 6 && !(cfg[4] & 4), "Ergebnis %d", r);
        neuekarte(); ee_[5] ^= 1; r = start(); g = !r && geht(1, 5); ok("EEPROM-Pruefsumme falsch: meldet, laeuft", !r && !summe && g, "Ergebnis %d", r); break;
    case 18: fa.phyfehlt = 1; r = start(); t = (t_ - t) / 10000; g = !r && geht(1, 10); ok("PHY antwortet nicht: laeuft halb duplex", !r && !voll && verb == 0 && t < 1000 && g, "Ergebnis %d, %lu ms", r, U(t)); break;
    case 19:
        phy_.r0 = 0x2000; phy_.r4 = 0x0081; ee_[0x13] = 0x0040; iconf(); r = start(); t = (t_ - t) / 10000; lauf(3000);
        g = !r && geht(1, 20); ok("Aushandeln war aus, anderer Anschluss gewaehlt", !r && t < 1000 && phy_.r0 & 0x1000 && phy_.r4 == 0x1E1 && verb == 2 && voll && g && !vsum(), "PHY %x %x, Anschluss %u", phy_.r0, phy_.r4, (WORD)(m.icfg >> 20 & 15)); break;
    case 20:
        r = start(); geht(1, 5); for (k = 0; k < 3; k++) m.upl = d32(m.upl); m.geschaut = 0; kabel(20, 100, 0, 0); kabel(21, 100, 0, 0); a = rxn; lauf(2500); a = rxn - a; g = !r && geht(100, 30); ok("Ring aus dem Tritt", !r && a == 2 && g, "nachgeholt %lu, neu %u", U(a), neu); break;
#ifdef __386__
    case 21: irqtot = 1; r = start(); for (k = 0; k < 60; k++) { kabel(k, 100, 0, 0); lauf(10); } lauf(100); ok("kein Interrupt: Abfrage", !r && !irqda && rxn == 60 && !rxfalsch && !vsum(), "%lu von 60", U(rxn)); break;
#endif
    case 22: spmax = 0; r = start(); ok("kein Speicher", r && !(cfg[4] & 4), "Ergebnis %d", r);
        neuekarte(); spmax = 12000; r = start(); g = !r && geht(1, 40); ok("wenig Speicher: kleinerer Ring", !r && nrx == 6 && g && !vsum(), "%u Puffer", nrx);
        break;
    case 23: r = start(); lauf(20000); g = !r && geht(1, 20); ok("20 s Ruhe", !r && !neu && g && !vsum(), "neu eingerichtet %u", neu); break;
    case 24:                                      /* 40-0483: jeder TxReset kostet die Verbindung */
        for (i = 0; i < 2; i++) {
            neuekarte(); fa.asic0502 = 0; fa.vergisst = (BYTE)i; r = start(); lauf(i ? 9000 : 4000); n = nphy; g = !r && geht(1, 20);
            ok(i ? "40-0483, PHY vergisst das Aushandeln" : "40-0483: TxReset setzt den PHY zurueck", !r && verb == 2 && voll && n <= 3 && g && !neu && !vsum(), "Verbindung %d, voll %d, Aushandeln %u mal", verb, voll, n);
            txfehler = 0x90; sende(50, 1000, 5); for (k = 0; k < 60; k++) { sende((WORD)(100 + k), 100, 1); lauf(1); } lauf(i ? 9000 : 4000); k = nphy - n; g = !r && geht(300, 20);
            ok("  Unterlauf unter Last, Verbindung kommt wieder", !r && verb == 2 && k <= i + 1 && g && !vsum(), "Aushandeln %u mal", k); ende();
        }
        break;
    case 25:
        r = start(); i = voll; phy_.kabel = 0; motor(); lauf(700); phy_.partner = 0x0080; fa.lpaleer = 1; phy_.kabel = 1; phyneu(); lauf(3500);
        g = !r && geht(1, 20); ok("Gegenstelle handelt nicht aus: halb duplex", !r && i && verb == 2 && !voll && !mbit && g && !duplexfalsch && !vsum(), "vorher voll %d, jetzt %d, Tempo %u", i, voll, mbit); break;
#ifdef __386__
    case 26:                                      /* Ausschalten misslungen: ruhe, dann weiter; dazwischen kommt auf der geteilten Leitung ein fremder Interrupt */
        for (i = 0; i < 2; i++) {
            neuekarte(); irqtot = (BYTE)i; r = start(); g = !r && gehta(1, 20); leben.ruhe(1, 5000); n = (WORD)(cfg[4] & 4); if (irqf) irqf(0); if (taktf) taktf(0); for (k = 0; k < 20; k++) { kabel(k, 100, 0, 0); zeit(10000); }
            k = (WORD)leben.weiter(1); lauf(100); r = g && !n && !k && gehta(400, 20); ok(i ? "ruhe und weiter, ohne Leitung" : "ruhe und weiter", r && !vsum(), "Bus in der Ruhe %u, weiter %u", n, k); ende();
        }
        irqtot = 0; break;
#endif
    }
    if (dma_z && spbelegt) { i = ruhe(); if (!i) ok("Ruhe nach dem Ende", 0, "belegt %lu, PCI-Befehl %x", U(spbelegt), cw(4)); }
}
int main(int c, char **v)
{
    int k; int von = c > 1 ? atoi(v[1]) : 1, bis = c > 1 ? von : LETZTER;
    printf("PROBE %s\n", NAME);
    for (k = von; k <= bis; k++) { neu = 0; ftx = frx = 0; if (setjmp(jb)) { printf("FEHLER %2d haengt (zu viele Zugriffe)\n", k); fehl++; spbelegt = 0; } else einer(k); }
    printf("PROBE-ENDE %s: %d Fehler\n", NAME, fehl); return fehl != 0;
}
