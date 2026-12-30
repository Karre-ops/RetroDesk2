/* USB.C - USB-Speicher (Mass Storage, Bulk-Only) an UHCI, OHCI, EHCI und xHCI, Kerntreiber USB.K32 (sdk/RD2K32.H, docs/USB.md)
 * CONFIG.SYS: DEVICE=C:\RD2\TREIBER\USB.K32 [/U:n] [/L:x] [/D] [/DS]   n Laufwerke (1..4, Vorgabe 2) ab Buchstabe x; /D Protokoll fuer
 * USBLOG.COM, /DS auch ins Kernprotokoll. Bis zur ersten Suche (INT 2Fh AX=D501h, RDUSB.EXE) bleibt die Hardware unberuehrt und kein
 * Speicher belegt. Die Schnittstelle INT 2Fh AH=D5h ist dieselbe wie bei RDUSB.SYS (src/usb/RDUSB.C).
 * Kein Interrupt: alle Uebertragungen werden abgefragt, ab 2 ms Wartezeit ueber luft(). LUN 0, Sektoren zu 512 Bytes.
 * Kopf RDK2 (30.12.2026): jeder Controller ist ein Geraet, das der Kern startet, beim Entladen und vor dem Neustart ruhen laesst. Jeder Auftrag (Lesen, Schreiben,
 * Leeren, Suche) hat eine Gesamtfrist und laesst sich abbrechen (auftrag, vorbei); wer den Controller benutzt, haelt die Sperre sp. Die Suche laeuft in einem
 * Faden: AX=D501h wartet darauf, AX=D507h nicht. Greift ein Programm waehrend der Suche zu, wartet es; ruft es aus einem Behandler mitten in einem Auftrag, bekommt es einen Fehler.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
#define MAXHC  8
#define MAXDEV 16
#define MAXU   4
#define BB     32768UL                            /* Datenpuffer */
#define NTD    512                                /* UHCI: ein TD je Paket */
#define NEV    64                                 /* xHCI: Ereignisring */
enum { T_UHCI = 1, T_OHCI, T_EHCI, T_XHCI };
enum { S_FS, S_LS, S_HS, S_SS };
#define E_FEHL   (-1)
#define E_STALL  (-2)
#define E_ZEIT   (-3)
#define E_KURZ   (-4)                             /* weniger Daten als verlangt */
#define E_BEGL   (-5)                             /* EHCI: Geraet gehoert dem Begleiter */

typedef struct {
    GERNR g; u8 *splroh; u8 typ, an, nports, naddr, tot, lief, x64, csz, maxslot, cc, ec, halt; u32 ort, phys, bar0, bar1, io;   /* tot: antwortet auch nach dem Wecken nicht; halt: laeuft seit vorher weiter, nicht zurueckgesetzt */
    u8 *mm, *op, *rt, *db;                        /* Speicherregister; op Betriebs-, rt Laufzeit-, db Klingelregister */
    u8 *a, *b, *c, *erst;                         /* UHCI Rahmenliste/QH; OHCI HCCA/ED Steuerung/ED Bulk; EHCI QH; xHCI DCBAA/Befehle/Ereignisse */
    u32 ci, ei, nsp, spl;                         /* xHCI: Ringstellen, Scratchpads (Zahl, Busadresse der Liste) */
} HC;
typedef struct DEV {
    u8 da, addr, speed, port, ttaddr, ttport, slot, tief, epin, epout, tin, tout, hub, hports, msc, cfg, resf, rc[3];   /* port: am Wurzelhub, ab 1; tt*: HS-Hub (Split); resf: Rest im CSW unbrauchbar */
    HC *hc; struct DEV *eltern; u32 mps0, mpsin, mpsout, route, ri[3]; u8 *ring[3], *ctx;   /* xHCI: Ringe EP0, ein, aus; Kontext */
} DEV;
typedef struct {                                  /* Laufwerk */
    DEV *d; u8 da, med, wech, schr, lesb, hctyp, port, aus, fest;   /* da: Speicher antwortet; med: Datentraeger da, Groesse bekannt; wech: Wechsel noch melden; schr: beschrieben und nicht bestaetigt geleert */
    u32 sek, bs, ken, merk; char name[25]; int lw;          /* lesb: FAT gefunden; ken: Kennung zum Wiedererkennen; sek zaehlt in Bloecken zu bs Bytes; merk: ken des letzten Speichers unter diesem Buchstaben; aus: Zeitueberschreitungen in Folge; fest: blieb bei der Suche durchgehend unter seiner Adresse */
} EINHEIT;

static const KDIENST *k_;
static HC hc[MAXHC]; static u32 nhc; static DEV dev[MAXDEV]; static EINHEIT ein[MAXU]; static u32 nein = 2, erstlw;
static const KGERAETE *gt; static KSPERRE sp; static KWARTE sfertig; static volatile u8 sucht, abbruch, hart, ruht; static u32 beginn, gesamt; static u8 da2f, bereitlw; static int wunsch = -1; static u8 *bbroh;
static u8 gesucht, suchlauf, dbgan, dbgmeld; static u32 zeitgr = 5000;   /* ms je Uebertragung */
static u8 *bb; static u32 bbus;                   /* Datenpuffer */
static u8 *arena, *ap, *aend; static u32 dm;      /* Strukturen fuer die Controller; Busadresse = Adresse + dm */
static u8 *utd, *kb, *cbw, *xin;                  /* TD-Vorrat; Deskriptoren (256) + SETUP; CBW 0, CSW 32, kleine Daten 64; xHCI-Eingabekontext */
#define PHYS(p) ((u32)(p) + dm)
#define W32(p, o) (*(volatile u32 *)((u8 *)(p) + (o)))
u32 in32(u32 p); void out32(u32 p, u32 v);
#pragma aux in32 = "in eax,dx" parm [edx] value [eax];
#pragma aux out32 = "out dx,eax" parm [edx] [eax];
void kop32(void *z, const void *q, u32 n);
#pragma aux kop32 = "cld" "rep movsd" parm [edi] [esi] [ecx] modify [edi esi ecx];
static void null(void *p, u32 n) { u8 *z = (u8 *)p; while (n--) *z++ = 0; }

/* ---- Protokoll: /D, die ersten 8 KB, jede Zeile mit dem BIOS-Takt ---- */
#define LOGN 8192
static u8 *logb; static u32 logp;
static void dz(char c) { if (logb && logp < LOGN) logb[logp++] = (u8)c; }
static void hex(u32 v, int n) { while (n--) dz("0123456789ABCDEF"[v >> 4 * n & 15]); }
static void dbg(const char *t, u32 v)
{
    const char *s = t; if (!dbgan) return;
    hex(*(volatile u16 *)0x46C, 4); dz(' '); while (*s) dz(*s++); dz(' '); hex(v, 8); dz('\r'); dz('\n'); if (dbgmeld) k_->melde("USB: %s %x\n", t, v);
}

/* ---- Warten ---- */
#define SUCHZEIT 120000UL                         /* ms: laengste Suche */
#define RWZEIT   30000UL                          /* ein Block bis 32 KB mit allen Wiederholungen, dazu das Anlaufen einer Platte */
static void auftrag(u32 ms) { beginn = k_->ms(); gesamt = ms; }
static int vorbei(void) { return abbruch || k_->ms() - beginn >= gesamt; }
static void ms(u32 n) { if (!abbruch) k_->luft(n * 1000); }
static int nimm(u32 ms) { return k_->sperr(&sp, ms); }
#define lass() k_->entsperr(&sp)
static int wartesuche(void) { while (sucht && k_->harre(&sfertig, 2 * SUCHZEIT)) ; return !sucht; }   /* auf ihr Ende, nicht auf die Sperre: der Faden hat sie am Anfang noch nicht */
static int dranne(void) { return wartesuche() && nimm(0); }
static int steckt(DEV *d); static int dran(DEV *d);
static DEV *wart;                                 /* mit wem die laufende Uebertragung spricht */
static int pause(u32 *t, DEV *d)                  /* zwischen zwei Abfragen; *t zaehlt us; 1 = Zeit um oder Geraet d abgezogen (EHCI laesst den qTD dann einfach aktiv) */
{
    u32 a; if (*t < 2000) { k_->warte(20); *t += 20; }
    else {                                        /* nach der Uhr: im Faden kann luft() bis zum naechsten Systemtakt dauern. Hoechstens 60 ms je Mal, falls der Rechner selbst stand */
        a = k_->us(); k_->luft(1000); a = k_->us() - a; *t += a < 1000 ? 1000 : a > 60000 ? 60000 : a; if (vorbei()) { dbg(abbruch ? "Abbruch, nach us" : "Gesamtfrist um, nach us", *t); return 1; }
        if (d && !steckt(d)) { dbg("abgezogen, nach us", *t); return 1; } }
    return *t >= zeitgr * 1000;
}

/* ---- Speicher fuer die Controller; ein Block bis 4 KB ueberquert keine Seite (EHCI, xHCI) ---- */
static u8 *dma(u32 n, u32 ausr)
{
    u32 a = (PHYS(ap) + ausr - 1) & ~(ausr - 1); u8 *p;
    if (n <= 4096 && a >> 12 != (a + n - 1) >> 12) a = (a + 4095) & ~4095UL;
    p = (u8 *)(a - dm); if (p + n > aend) { dbg("Speicher zu knapp", n); return 0; }
    ap = p + n; return p;
}

/* ---- PCI ---- */
static void wecken(HC *h)                         /* D3 -> D0, Adressen zurueck, Controller am Bus an */
{
    u32 p, i, c;
    if (k_->pcilies(h->ort, 4) & 0x100000UL)
        for (p = k_->pcilies(h->ort, 0x34) & 0xFC, i = 0; p >= 0x40 && i < 16; i++, p = c >> 8 & 0xFC)
            if (((c = k_->pcilies(h->ort, p)) & 0xFF) == 1) { c = k_->pcilies(h->ort, p + 4); if (c & 3) { dbg("PCI: D3, wecken", c); k_->pcischr(h->ort, p + 4, c & ~0x8003UL); ms(10); } break; }
    if (h->typ == T_UHCI) { if ((k_->pcilies(h->ort, 0x20) & ~3UL) != h->io) k_->pcischr(h->ort, 0x20, h->io); }
    else {
        if ((k_->pcilies(h->ort, 0x10) & ~15UL) != h->phys) k_->pcischr(h->ort, 0x10, h->bar0);
        if ((h->bar0 & 6) == 4 && k_->pcilies(h->ort, 0x14)) k_->pcischr(h->ort, 0x14, 0);
    }
    c = k_->pcilies(h->ort, 4) & 0xFFFF; i = h->typ == T_UHCI ? 5 : 6; if ((c & i) != i) k_->pcischr(h->ort, 4, c | i);
}
static u32 rd(HC *h, u8 *a)                       /* FFFFFFFFh: jemand (BIOS im SMM) hat den Controller am PCI-Bus abgeschaltet */
{
    u32 v = *(volatile u32 *)a; if (v != 0xFFFFFFFFUL || h->tot) return v;
    dbg("PCI weg? Kennung", k_->pcilies(h->ort, 0)); dbg("PCI weg? Befehl", k_->pcilies(h->ort, 4)); dbg("PCI weg? BAR0", k_->pcilies(h->ort, 0x10));
    wecken(h); v = *(volatile u32 *)a; if (v == 0xFFFFFFFFUL) { h->tot = 1; dbg("Controller antwortet nicht", h->ort); }
    return v;
}
#define wr(a, v) (*(volatile u32 *)(a) = (u32)(v))
#define RD(h, o) rd((h), (h)->op + (o))
#define WR(h, o, v) wr((h)->op + (o), v)

/* ======================================================================== UHCI: jeder Controller hat eigene Rahmenliste (a) und QH (b)
 * TD: Link, Status (23 aktiv, 22 Stall, 21, 20, 18, 17 Fehler, 19 NAK, 26 LS, 29 Kurzpaket haelt an, 10:0 Laenge-1), Token, Puffer */
#define U_AKTIV 0x00800000UL
#define UP(h, p) ((h)->io + 0x10 + 2 * (p))
static int uinit(HC *h)
{
    u32 io = h->io, i;
    k_->pcischr(h->ort, 0xC0, k_->pcilies(h->ort, 0xC0) & 0xFFFF0000UL | 0x8F00);   /* LEGSUP: SMI und BIOS-Emulation aus */
    kd_out16(io + 4, 0); kd_out16(io, 4); ms(50); kd_out16(io, 0); k_->warte(100);  /* GRESET */
    kd_out16(io, 2); for (i = 0; i < 100 && kd_in16(io) & 2; i++) k_->warte(100);   /* HCRESET */
    if (kd_in16(io) & 2 || !h->b) return 0;
    for (h->nports = 2, i = 2; i < 8 && kd_in16(UP(h, i)) & 0x80 && kd_in16(UP(h, i)) != 0xFFFF; i++) h->nports++;   /* Bit 7 ist bei Ports immer 1 */
    W32(h->b, 0) = W32(h->b, 4) = 1; for (i = 0; i < 1024; i++) W32(h->a, 4 * i) = PHYS(h->b) | 2;
    kd_out16(io + 4, 0); out32(io + 8, PHYS(h->a)); kd_out16(io + 6, 0); kd_out16(io + 2, 0xFFFF); kd_out16(io, 0xC1);   /* MAXP 64, CF, RS */
    return 1;
}
static int ureset(HC *h, u32 p)
{
    u32 r = UP(h, p), i;
    kd_out16(r, 0x0200); ms(50); kd_out16(r, 0); k_->warte(50);
    for (i = 0; i < 10; i++) { kd_out16(r, 0x000E); ms(10); if (kd_in16(r) & 4) break; }   /* PE setzen, CSC/PEC loeschen */
    if (!(kd_in16(r) & 4)) return E_FEHL;
    return kd_in16(r) & 0x100 ? S_LS : S_FS;
}
static void td_u(u32 i, DEV *d, u32 ep, int pid, u32 tog, u32 bus, u32 len, int letzt)   /* pid 0 OUT, 1 IN, 2 SETUP */
{
    u8 *t = utd + 32 * i;
    W32(t, 0) = letzt ? 1 : PHYS(t + 32) | 4;     /* in die Tiefe: so viele TDs je Rahmen, wie passen */
    W32(t, 4) = U_AKTIV | 3UL << 27 | (d->speed == S_LS ? 0x04000000UL : 0) | (pid == 1 ? 0x20000000UL : 0);
    W32(t, 8) = ((len - 1) & 0x7FF) << 21 | tog << 19 | ep << 15 | (u32)d->addr << 8 | (pid == 2 ? 0x2D : pid ? 0x69 : 0xE1); W32(t, 12) = len ? bus : 0;
}
static int ukurz(u32 s, u32 t) { return (t & 0xFF) == 0x69 && (s + 1 & 0x7FF) < ((t >> 21) + 1 & 0x7FF); }
static int ulauf(DEV *d, u32 n)                   /* n TDs ab utd; Bytes der Datenpakete (ohne SETUP) oder Fehler */
{
    HC *h = d->hc; u32 i = 0, s = 0, t, z = 0, f; int b = 0, um = 0, sauber = 0;
    W32(h->b, 0) = d->speed == S_FS ? PHYS(h->b) | 2 : 1;   /* Kreis: nach einem NAK noch im selben Rahmen wieder versuchen */
    W32(h->b, 4) = PHYS(utd);
    for (;;) {
        for (; i < n; i++) { s = W32(utd + 32 * i, 4); if (s & (U_AKTIV | 0x760000UL) || ukurz(s, W32(utd + 32 * i, 8))) break; }
        if (i == n || !(s & U_AKTIV) || um) break;
        um = pause(&z, d);
    }
    if (i == n) for (z = 0; z < 200 && !(sauber = W32(h->b, 4) & 1); z++) k_->warte(5);   /* der Controller schreibt die QH nach dem letzten TD noch fort */
    W32(h->b, 4) = 1; W32(h->b, 0) = 1;
    if (!sauber) { f = kd_in16(h->io + 6); for (z = 0; z < 150 && kd_in16(h->io + 6) == f; z++) k_->warte(20); }   /* laufenden Rahmen abwarten */
    for (i = 0; i < n; i++) {
        s = W32(utd + 32 * i, 4); t = W32(utd + 32 * i, 8);
        if (s & U_AKTIV) return E_ZEIT;
        if (s & 0x360000UL) return E_FEHL; if (s & 0x400000UL) return E_STALL;   /* Stall allein kommt vom Geraet, sonst sind die Versuche aufgebraucht */
        if ((t & 0xFF) != 0x2D) b += s + 1 & 0x7FF;
        if (ukurz(s, t)) break;
    }
    return b;
}
static int uctrl(DEV *d, u8 *su, u8 *data, u32 len)
{
    u32 n = 0, mp = d->mps0, k, tog = 1; int in = su[0] >> 7, r;
    td_u(n++, d, 0, 2, 0, PHYS(su), 8, 0);
    for (k = 0; k < len; k += mp, tog ^= 1) td_u(n++, d, 0, in, tog, PHYS(data + k), len - k < mp ? len - k : mp, 0);
    td_u(n++, d, 0, !in || !len, 1, 0, 0, 1);
    r = ulauf(d, n);
    if (r >= 0 && in && r < (int)len) { td_u(0, d, 0, 0, 1, 0, 0, 1); if (ulauf(d, 1) < 0) return E_FEHL; }   /* kurze Daten: Statusphase eigens */
    return r;
}
static int ubulk(DEV *d, int in, u32 bus, u32 len)
{
    u32 n, k, w, mp = in ? d->mpsin : d->mpsout; u8 *tg = in ? &d->tin : &d->tout; int r, ges = 0;
    do {
        w = len > NTD * mp ? NTD * mp : len;
        for (n = k = 0; k < w; k += mp, n++) td_u(n, d, in ? d->epin : d->epout, in, *tg + n & 1, bus + k, w - k < mp ? w - k : mp, k + mp >= w);
        if ((r = ulauf(d, n)) < 0) return r;
        *tg = (u8)(*tg + (r == (int)w ? n : r / mp + 1) & 1); ges += r; bus += w; len -= w;   /* ein Kurzpaket zaehlt mit */
    } while (len && r == (int)w);
    return ges;
}

/* ======================================================================== OHCI: a HCCA (256), b ED Steuerung, c ED Bulk */
#define O_CTRL 0x04
#define O_CMD  0x08
#define O_RH(p) (0x54 + 4 * (p))
static int oinit(HC *h)
{
    u32 fi, i;
    dbg("OHCI Revision/Control", RD(h, 0) << 16 | RD(h, O_CTRL) & 0xFFFF);
    if (h->tot || !h->c) return 0;
    if (RD(h, O_CTRL) & 0x100) {                  /* SMM-Treiber (BIOS): Besitz anfordern */
        WR(h, 0x10, 0x40000000UL); WR(h, O_CMD, 8); for (i = 0; i < 1000 && RD(h, O_CTRL) & 0x100; i++) ms(1);
        dbg("OHCI BIOS-Uebergabe ms (1000 = nicht abgegeben)", i);
    }
    fi = RD(h, 0x34) & 0x3FFF; if (fi < 11000 || fi > 13000) fi = 11999;
    WR(h, 0x14, 0xC000007FUL); WR(h, O_CTRL, 0); ms(50);   /* Interrupts aus, USBRESET */
    WR(h, O_CMD, 1); for (i = 0; i < 100 && RD(h, O_CMD) & 1; i++) k_->warte(10);
    if (RD(h, O_CMD) & 1) return 0;
    WR(h, 0x14, 0xC000007FUL); null(h->a, 256); null(h->b, 16); null(h->c, 16); W32(h->b, 0) = W32(h->c, 0) = 0x4000;   /* EDs uebersprungen, bis ein Lauf sie braucht */
    WR(h, 0x34, fi | (6 * (fi - 210) / 7 & 0x7FFF) << 16 | 0x80000000UL); WR(h, 0x40, fi * 9 / 10); WR(h, 0x44, 0x628);
    WR(h, 0x18, PHYS(h->a)); WR(h, 0x20, PHYS(h->b)); WR(h, 0x28, PHYS(h->c)); WR(h, 0x24, 0); WR(h, 0x2C, 0);
    WR(h, O_CTRL, 0xB3);                          /* OPERATIONAL, CLE, BLE, CBSR 4:1 */
    i = RD(h, 0x48) & 0xFF; h->nports = (u8)(i > 15 ? 15 : i);
    WR(h, 0x50, 0x10000); for (i = 0; i < h->nports; i++) WR(h, O_RH(i), 0x100);   /* alle Ports mit Strom */
    ms((RD(h, 0x48) >> 24) * 2 + 20); return 1;
}
static int oreset(HC *h, u32 p)
{
    u32 i, s;
    WR(h, O_RH(p), 0x10); for (i = 0; i < 100 && !(RD(h, O_RH(p)) & 0x100000UL); i++) ms(1);
    WR(h, O_RH(p), 0x1F0000UL); ms(10); s = RD(h, O_RH(p));
    if (!(s & 2)) return E_FEHL;
    return s & 0x200 ? S_LS : S_FS;
}
static u32 otl[NTD / 16];                         /* OHCI, EHCI: Laenge je TD */
static void td_o(u32 i, u32 dp, u32 t, u32 bus, u32 len, int r)   /* dp 0 SETUP, 1 OUT, 2 IN; t 0 Toggle aus dem ED, 2/3 DATA0/1; r: kurze Daten sind kein Fehler */
{
    u8 *td = utd + 32 * i;
    W32(td, 0) = 0xF0000000UL | 7UL << 21 | t << 24 | dp << 19 | (r ? 0x40000UL : 0);
    W32(td, 4) = len ? bus : 0; W32(td, 8) = PHYS(td + 32); W32(td, 12) = len ? bus + len - 1 : 0; otl[i] = len;
}
static int olauf(DEV *d, u8 *ed, u32 ep, u32 mp, u32 n, u8 *tog, u32 liste)   /* n TDs ab utd; liste 2 Steuerung, 4 Bulk */
{
    HC *h = d->hc; u32 i, hp, z = 0, c, kopf = liste == 2 ? 0x20 : 0x28; int b = 0; u8 *tail = utd + 32 * n;
    null(tail, 16);
    W32(ed, 0) = 0x4000UL | d->addr | ep << 7 | (d->speed == S_LS ? 0x2000UL : 0) | mp << 16;
    W32(ed, 4) = PHYS(tail); W32(ed, 8) = PHYS(utd) | (tog && *tog ? 2 : 0); W32(ed, 12) = 0; W32(ed, 0) &= ~0x4000UL;
    c = RD(h, O_CTRL);
    if (RD(h, 0x18) != PHYS(h->a) || (c & 0xFF) != 0xB3 || RD(h, kopf) != PHYS(ed)) {   /* hat jemand (BIOS im SMM) den Controller umgestellt? */
        dbg("OHCI umgestellt! Control", c); dbg("OHCI umgestellt! HCCA", RD(h, 0x18));
        WR(h, 0x18, PHYS(h->a)); WR(h, kopf, PHYS(ed)); WR(h, O_CTRL, 0xB3);
    }
    WR(h, O_CMD, liste);                          /* Liste ist gefuellt */
    for (;;) { hp = W32(ed, 8); if ((hp & ~15UL) == PHYS(tail) || hp & 1 || pause(&z, d)) break; }
    if ((hp & ~15UL) != PHYS(tail) || hp & 1) {   /* nicht sauber fertig: ueberspringen und einen Rahmenwechsel abwarten */
        W32(ed, 0) |= 0x4000UL; c = RD(h, 0x3C) & 0xFFFF; for (i = 0; i < 100 && (RD(h, 0x3C) & 0xFFFF) == c; i++) k_->warte(20);
        hp = W32(ed, 8); dbg("OHCI Lauf Kopf", hp); dbg("OHCI Lauf TD", W32(utd, 0));
    } else for (i = 0; i < 100 && W32(utd + 32 * (n - 1), 0) >> 28 >= 14; i++) k_->warte(10);
    W32(ed, 0) |= 0x4000UL; if (tog) *tog = (u8)(hp >> 1 & 1);
    W32(ed, 8) = 0; W32(ed, 4) = 0;               /* leer, Halt aufgehoben */
    for (i = 0; i < n; i++) {
        u8 *td = utd + 32 * i; u32 cc = W32(td, 0) >> 28, cbp = W32(td, 4);
        if (cc >= 14) return hp & 1 ? E_FEHL : E_ZEIT;
        if (cc == 4) return E_STALL;
        if (cc && cc != 9) return E_FEHL;         /* 9 = Daten kuerzer */
        if (W32(td, 0) >> 19 & 3) b += cbp ? cbp - (W32(td, 12) + 1 - otl[i]) : otl[i];
        if (cbp || cc == 9) { if (liste == 4) break; }
    }
    return b;
}
static int octrl(DEV *d, u8 *su, u8 *data, u32 len)
{
    u32 n = 0; int in = su[0] >> 7;
    td_o(n++, 0, 2, PHYS(su), 8, 0); if (len) td_o(n++, in ? 2 : 1, 3, PHYS(data), len, 1);
    td_o(n++, in && len ? 1 : 2, 3, 0, 0, 1);
    return olauf(d, d->hc->b, 0, d->mps0, n, 0, 2);
}
static int obulk(DEV *d, int in, u32 bus, u32 len)
{
    u32 n = 0, k;
    for (k = 0; k < len; k += 4096) td_o(n++, in ? 2 : 1, 0, bus + k, len - k < 4096 ? len - k : 4096, k + 4096 >= len);   /* nur der letzte darf kurz sein, sonst liefe der naechste weiter */
    return olauf(d, d->hc->c, in ? d->epin : d->epout, in ? d->mpsin : d->mpsout, n, in ? &d->tin : &d->tout, 4);
}

/* ======================================================================== EHCI: a QH (Kopf der asynchronen Liste, 96 Bytes), qTDs aus utd zu 64 Bytes */
#define E_PS(p) (0x44 + 4 * (p))
#define E_PSW(h, p, v) WR(h, E_PS(p), (v) & ~0x2AUL)   /* Aenderungsbits nicht versehentlich loeschen */
#define EDUMMY (utd + 64 * 7)
static int einit(HC *h)
{
    u32 cap, i, e, c, n = 0;
    cap = rd(h, h->mm); if (h->tot || !h->a) return 0;
    dbg("EHCI", h->phys); h->op = h->mm + (cap & 0xFF); h->x64 = (u8)(rd(h, h->mm + 8) & 1);
    for (e = rd(h, h->mm + 8) >> 8 & 0xFF; e >= 0x40 && n++ < 16; e = c >> 8 & 0xFF)   /* Uebergabe vom BIOS */
        if (((c = k_->pcilies(h->ort, e)) & 0xFF) == 1) {
            k_->pcischr(h->ort, e, c | 0x01000000UL); for (i = 0; i < 1000 && k_->pcilies(h->ort, e) & 0x10000UL; i++) ms(1);
            dbg("EHCI BIOS-Uebergabe ms (1000 = nicht abgegeben)", i);
            k_->pcischr(h->ort, e, k_->pcilies(h->ort, e) & ~0x10000UL | 0x01000000UL); k_->pcischr(h->ort, e + 4, 0);   /* SMIs aus */
        }
    WR(h, 0, RD(h, 0) & ~0x31UL); for (i = 0; i < 100 && !(RD(h, 4) & 0x1000); i++) k_->warte(200);
    WR(h, 0, 2); for (i = 0; i < 250 && RD(h, 0) & 2; i++) ms(1);
    if (RD(h, 0) & 2) return 0;
    null(h->a, 96); W32(h->a, 0) = PHYS(h->a) | 2; W32(h->a, 4) = 0x8000; W32(h->a, 16) = W32(h->a, 20) = 1;   /* zeigt auf sich selbst, leer */
    if (h->x64) WR(h, 0x10, 0);
    WR(h, 8, 0); WR(h, 0x18, PHYS(h->a)); WR(h, 0, 0x080001UL); WR(h, 0x40, 1); ms(5);   /* RS, ITC 8; CONFIGFLAG: Ports zu EHCI */
    c = rd(h, h->mm + 4); h->nports = (u8)(c & 15);
    if (c & 0x10) { for (i = 0; i < h->nports; i++) WR(h, E_PS(i), 0x1000); ms(20); }   /* Strom */
    return 1;
}
static int ereset(HC *h, u32 p)
{
    u32 s = RD(h, E_PS(p)), i;
    dbg("EHCI Port", s);
    if ((s >> 10 & 3) == 1) { E_PSW(h, p, s | 0x2000); return E_BEGL; }   /* K-Zustand: Low Speed */
    E_PSW(h, p, s & ~4UL | 0x100); ms(50); E_PSW(h, p, RD(h, E_PS(p)) & ~0x100UL);
    for (i = 0; i < 20 && RD(h, E_PS(p)) & 0x100; i++) ms(1);
    ms(5); s = RD(h, E_PS(p)); dbg("EHCI nach Reset", s); WR(h, E_PS(p), s);   /* Aenderungsbits loeschen, PE bleibt 1 */
    if (s & 4) return S_HS;
    E_PSW(h, p, s | 0x2000); return E_BEGL;       /* Full Speed: an den Begleiter */
}
static void td_e(u32 i, u32 pid, u32 tog, u32 bus, u32 len, int letzt, u32 alt)   /* pid 0 OUT, 1 IN, 2 SETUP; alt: hier weiter nach einem Kurzpaket */
{
    u8 *q = utd + 64 * i; u32 k;
    null(q, 64); W32(q, 0) = letzt ? 1 : PHYS(q + 64); W32(q, 4) = alt;
    for (k = 0; k < 5; k++) W32(q, 12 + 4 * k) = k ? (bus & ~0xFFFUL) + 0x1000UL * k : bus;
    W32(q, 8) = tog << 31 | len << 16 | 3UL << 10 | pid << 8 | 0x80; otl[i] = len;
}
static int elauf(DEV *d, u32 ep, u32 mp, u32 n)
{
    HC *h = d->hc; u8 *qh = h->a; u32 i, t = 0, z = 0; int b = 0;
    W32(qh, 4) = 0xC000UL | d->addr | ep << 8 | mp << 16 | (u32)(d->speed == S_HS ? 2 : d->speed == S_LS ? 1 : 0) << 12 | (d->speed != S_HS && !ep ? 0x08000000UL : 0);
    W32(qh, 8) = 0x40000000UL | (u32)d->ttport << 23 | (u32)d->ttaddr << 16;
    W32(qh, 12) = 0; W32(qh, 20) = 1; for (i = 24; i < 96; i += 4) W32(qh, i) = 0; W32(qh, 16) = PHYS(utd);
    WR(h, 0, RD(h, 0) | 0x20);                    /* ASE */
    for (i = 0;;) {
        for (; i < n; i++) { t = W32(utd + 64 * i, 8); if (t & 0xC0 || ep && t & 0x7FFF0000UL) break; }   /* bis alle fertig, Halt oder Kurzpaket */
        if (i == n || !(t & 0x80) || pause(&z, d)) break;
    }
    WR(h, 0, RD(h, 0) & ~0x20UL); for (i = 0; i < 2000 && RD(h, 4) & 0x8000; i++) k_->warte(10);
    for (i = 0; i < n; i++) {
        t = W32(utd + 64 * i, 8);
        if (t & 0xC0) dbg("EHCI qTD", t);
        if (t & 0x80) return E_ZEIT;
        if (t & 0x40) return t & 0x10 || !(t >> 10 & 3) ? E_FEHL : E_STALL;   /* noch Versuche uebrig: Stall */
        if ((t >> 8 & 3) != 2) b += otl[i] - (t >> 16 & 0x7FFF);
        if (ep && t & 0x7FFF0000UL) break;
    }
    return b;
}
static int ectrl(DEV *d, u8 *su, u8 *data, u32 len)
{
    u32 n = 0; int in = su[0] >> 7;               /* nach kurzen Daten nimmt der Controller den naechsten qTD (Status) */
    td_e(n++, 2, 0, PHYS(su), 8, 0, 1); if (len) td_e(n++, in, 1, PHYS(data), len, 0, 1);
    td_e(n++, !in || !len, 1, 0, 0, 1, 1); return elauf(d, 0, d->mps0, n);
}
static int ebulk(DEV *d, int in, u32 bus, u32 len)
{
    u32 n = 0, k, mp = in ? d->mpsin : d->mpsout; u8 *tg = in ? &d->tin : &d->tout; int r;
    null(EDUMMY, 64); W32(EDUMMY, 0) = W32(EDUMMY, 4) = 1;   /* nicht aktiv: hier endet ein kurzer Empfang */
    for (k = 0; k < len; k += 16384) td_e(n++, in, *tg + k / mp & 1, bus + k, len - k < 16384 ? len - k : 16384, k + 16384 >= len, in ? PHYS(EDUMMY) : 1);
    r = elauf(d, in ? d->epin : d->epout, mp, n);
    if (r >= 0) *tg = (u8)(*tg + (r == (int)len ? (len + mp - 1) / mp : r / mp + 1) & 1);
    return r;
}

/* ======================================================================== xHCI: a DCBAA, b Befehlsring (16 TRBs), c Ereignisring; Ringe der Geraete 8 TRBs (letzter = Link) */
#define XPS(p) (0x400 + 0x10 * (p))
#define XPN(s) ((s) & ~(2UL | 0x10000UL | 0xFE0000UL))   /* Port-Wert ohne PED, LWS, Aenderungsbits */
static u32 xput(u8 *ring, u32 n, u32 *ix, u8 *cy, u32 p0, u32 p1, u32 st, u32 ctl)   /* Busadresse des TRB */
{
    u8 *t = ring + 16 * *ix; u32 adr = PHYS(t);
    W32(t, 0) = p0; W32(t, 4) = p1; W32(t, 8) = st; W32(t, 12) = ctl | *cy;
    if (++*ix == n - 1) { t = ring + 16 * (n - 1); W32(t, 0) = PHYS(ring); W32(t, 4) = 0; W32(t, 8) = 0; W32(t, 12) = 6UL << 10 | 2 | *cy; *ix = 0; *cy ^= 1; }   /* Link, Zyklus wechseln */
    return adr;
}
static int xereignis(HC *h, u32 *e)               /* naechstes Ereignis holen; 0 = keins da */
{
    u8 *q = h->c + 16 * h->ei; u32 i;
    if ((W32(q, 12) & 1) != h->ec) return 0;
    for (i = 0; i < 4; i++) e[i] = W32(q, 4 * i);
    if (++h->ei == NEV) { h->ei = 0; h->ec ^= 1; }
    wr(h->rt + 0x38, PHYS(h->c + 16 * h->ei) | 8); wr(h->rt + 0x3C, 0); return 1;   /* ERDP, EHB loeschen */
}
static void xleer(HC *h) { u32 e[4], i; for (i = 0; i < 4 * NEV && xereignis(h, e); i++) ; }   /* Altes (Ports, Verspaetetes) weg, sonst laeuft der Ring voll */
/* wartet auf typ 32 (Uebertragung) oder 33 (Befehl): Code, bei Befehlen | Slot << 8. Ereignisse anderer Endpunkte und TRBs (trb, 0 = jeder) verfallen */
static int xwarte(HC *h, u32 typ, u32 slot, u32 dci, u32 trb, u32 *st, u32 *wo)
{
    u32 e[4], z = 0;
    for (;;) {
        if (!xereignis(h, e)) { if (h->tot || pause(&z, typ == 32 ? wart : 0)) return E_ZEIT; continue; }
        if ((e[3] >> 10 & 63) != typ || trb && e[0] && e[0] != trb) continue;
        if (typ == 32 && (e[3] >> 24 != slot || (e[3] >> 16 & 31) != dci || e[2] >> 24 >= 26 && e[2] >> 24 <= 28)) continue;   /* 26..28: Endpunkt angehalten */
        if (st) *st = e[2] & 0xFFFFFFUL; if (wo) *wo = e[0];
        return (int)(e[2] >> 24 | (typ == 33 ? e[3] >> 24 << 8 : 0));
    }
}
static int xbef(HC *h, u32 p0, u32 ctl) { u32 t; xleer(h); t = xput(h->b, 16, &h->ci, &h->cc, p0, 0, 0, ctl); wr(h->db, 0); return xwarte(h, 33, 0, 0, t, 0, 0); }
static int xinit(HC *h)
{
    u32 i, n, o, v, p1, p2, cap;
    cap = rd(h, h->mm); if (h->tot || !h->erst || h->nsp && !h->spl) return 0;
    p1 = rd(h, h->mm + 4); p2 = rd(h, h->mm + 0x10); h->nports = (u8)(p1 >> 24); h->maxslot = (u8)((p1 & 0xFF) > MAXDEV ? MAXDEV : p1); h->csz = p2 & 4 ? 64 : 32;
    for (o = p2 >> 16 << 2, n = 0; o && o < 0x10000UL && n < 64; n++) {   /* Uebergabe vom BIOS */
        v = rd(h, h->mm + o);
        if ((v & 0xFF) == 1) {
            wr(h->mm + o, v | 0x01000000UL); for (i = 0; i < 1000 && rd(h, h->mm + o) & 0x10000UL; i++) ms(1);
            dbg("xHCI BIOS-Uebergabe ms (1000 = nicht abgegeben)", i);
            wr(h->mm + o, rd(h, h->mm + o) & ~0x10000UL | 0x01000000UL); wr(h->mm + o + 4, rd(h, h->mm + o + 4) & 0xE1FEEUL | 0xE0000000UL);   /* SMIs aus */
        }
        if (!(v >> 8 & 0xFF)) break; o += (v >> 8 & 0xFF) << 2;
    }
    WR(h, 0, RD(h, 0) & ~1UL); for (i = 0; i < 200 && !(RD(h, 4) & 1); i++) ms(1);
    WR(h, 0, 2); ms(1); for (i = 0; i < 1000 && (RD(h, 0) & 2 || RD(h, 4) & 0x800); i++) ms(1);
    if (RD(h, 0) & 2 || RD(h, 4) & 0x800) return 0;
    null(h->a, 8 * (MAXDEV + 1)); null(h->b, 256); null(h->c, 16 * NEV); h->ci = h->ei = 0; h->cc = h->ec = 1;
    WR(h, 0x38, h->maxslot); if (h->nsp) W32(h->a, 0) = h->spl;
    WR(h, 0x30, PHYS(h->a)); WR(h, 0x34, 0); WR(h, 0x18, PHYS(h->b) | 1); WR(h, 0x1C, 0);
    W32(h->erst, 0) = PHYS(h->c); W32(h->erst, 4) = 0; W32(h->erst, 8) = NEV; W32(h->erst, 12) = 0;
    wr(h->rt + 0x28, 1); wr(h->rt + 0x38, PHYS(h->c)); wr(h->rt + 0x3C, 0); wr(h->rt + 0x30, PHYS(h->erst)); wr(h->rt + 0x34, 0); wr(h->rt + 0x20, 0);   /* ohne Interrupt */
    WR(h, 0, 1); for (i = 0; i < 100 && RD(h, 4) & 1; i++) ms(1);
    for (i = 0; i < h->nports; i++) { v = RD(h, XPS(i)); if (!(v & 0x200)) WR(h, XPS(i), 0x200); }
    ms(250); return 1;                            /* USB 3: Verbindungsaufbau nach dem Zuruecksetzen */
}
static int xreset(HC *h, u32 p)
{
    u32 s = RD(h, XPS(p)), i, l = s >> 5 & 15;
    if (!(s & 2) || l || h->halt) {               /* USB 2 (oder nicht in U0, oder das Geraet hat noch eine Adresse): zuruecksetzen; nach einem Verbindungsfehler (6, 10) warm */
        WR(h, XPS(p), XPN(s) | (l == 6 || l == 10 ? 0x80000000UL : 0x10));
        for (i = 0; i < 200 && !(RD(h, XPS(p)) & 0x200000UL); i++) ms(1); ms(10);
    }
    s = RD(h, XPS(p)); WR(h, XPS(p), XPN(s) | s & 0xFE0000UL);
    if (!(s & 2)) return E_FEHL;
    l = s >> 10 & 15; return l == 1 ? S_FS : l == 2 ? S_LS : l == 3 ? S_HS : S_SS;
}
#define XTEMPO(d) ((u32)(d)->speed + 1 << 20)     /* 1 FS, 2 LS, 3 HS, 4 SS */
#define XSLOT(d) ((u32)(d)->slot << 24)
static u32 xdci(DEV *d, int k) { return k == 0 ? 1 : k == 1 ? 2UL * d->epin + 1 : 2UL * d->epout; }   /* k: 0 EP0, 1 ein, 2 aus */
static u8 *xep(DEV *d, u32 dci) { return xin + d->hc->csz * (dci + 1); }
static void xring(DEV *d, int k) { null(d->ring[k], 128); d->ri[k] = 0; d->rc[k] = 1; }
static void xepk(DEV *d, int k, u32 art, u32 mps, u32 mittel) { u8 *e = xep(d, xdci(d, k)); W32(e, 4) = 3UL << 1 | art << 3 | mps << 16; W32(e, 8) = PHYS(d->ring[k]) | 1; W32(e, 16) = mittel; }
static int xadresse(DEV *d)                       /* Slot holen, Adresse vergeben (EP0) */
{
    HC *h = d->hc; int r; u8 *s;
    r = xbef(h, 0, 9UL << 10); if (r < 0 || (r & 0xFF) != 1) return E_FEHL;
    d->slot = (u8)(r >> 8); if (!d->slot || d->slot > h->maxslot) { d->slot = 0; return E_FEHL; }
    null(d->ctx, 2048); W32(h->a, 8 * d->slot) = PHYS(d->ctx); W32(h->a, 8 * d->slot + 4) = 0;
    null(xin, 33 * 64); W32(xin, 4) = 3; s = xin + h->csz;
    W32(s, 0) = d->route | XTEMPO(d) | 1UL << 27; W32(s, 4) = (u32)d->port << 16;
    if (d->speed < S_HS && d->ttaddr) W32(s, 8) = d->ttaddr | (u32)d->ttport << 8;   /* ttaddr = Slot des HS-Hubs */
    xring(d, 0); xepk(d, 0, 4, d->mps0, 8);
    r = xbef(h, PHYS(xin), XSLOT(d) | 11UL << 10); return (r & 0xFF) == 1 ? 0 : E_FEHL;
}
static int xmps0(DEV *d, u32 mps)                 /* EP0-Paketgroesse aendern (Evaluate Context) */
{
    null(xin, 33 * 64); W32(xin, 4) = 2; W32(xep(d, 1), 4) = 3UL << 1 | 4UL << 3 | mps << 16;
    if ((xbef(d->hc, PHYS(xin), XSLOT(d) | 13UL << 10) & 0xFF) != 1) return E_FEHL;
    d->mps0 = mps; return 0;
}
static int xkonfig(DEV *d, int neu)               /* Bulk-Endpunkte oder Hub-Angaben eintragen; neu: Endpunkte ersetzen (Toggle 0, Ringe leer) */
{
    u8 *s = xin + d->hc->csz; u32 di, dout, m = 1;
    null(xin, 33 * 64); W32(xin, 4) = 1; W32(s, 4) = (u32)d->port << 16 | (d->hub ? (u32)d->hports << 24 : 0);
    if (d->speed < S_HS && d->ttaddr) W32(s, 8) = d->ttaddr | (u32)d->ttport << 8;
    if (d->msc) {
        di = xdci(d, 1); dout = xdci(d, 2); m = di > dout ? di : dout; W32(xin, 4) |= 1UL << di | 1UL << dout; if (neu) W32(xin, 0) = 1UL << di | 1UL << dout;
        xring(d, 1); xring(d, 2); xepk(d, 1, 6, d->mpsin, 3072); xepk(d, 2, 2, d->mpsout, 3072);
    }
    W32(s, 0) = d->route | XTEMPO(d) | m << 27 | (d->hub ? 0x04000000UL : 0);
    return (xbef(d->hc, PHYS(xin), XSLOT(d) | 12UL << 10) & 0xFF) == 1 ? 0 : E_FEHL;
}
/* Endpunkt wieder frei machen und den Ring hinter das Ende setzen. steht: angehalten nach Stall/Fehler (Reset Endpoint). Sonst Zeitueberschreitung:
 * erst anhalten (Stop Endpoint), sonst schreibt der Controller spaeter noch in den Puffer des naechsten Befehls */
static void xfrei(DEV *d, int k, int steht)
{
    u32 dci = xdci(d, k), w = XSLOT(d) | dci << 16;
    if (d->hc->tot) return;
    if (!steht) { int r = xbef(d->hc, 0, w | 15UL << 10); dbg("xHCI: Endpunkt anhalten, Code", r); if ((r & 0xFF) == 19) steht = 1; }   /* 19: stand schon */
    if (steht) xbef(d->hc, 0, w | 14UL << 10);
    xbef(d->hc, PHYS(d->ring[k] + 16 * d->ri[k]) | d->rc[k], w | 16UL << 10);
}
static int xende(DEV *d, int k, int r) { xfrei(d, k, r != E_ZEIT); return r == 6 ? E_STALL : r == E_ZEIT ? E_ZEIT : E_FEHL; }
static int xctrl(DEV *d, u8 *su, u8 *data, u32 len)
{
    int in = su[0] >> 7, r; u32 dt = 0, st, wo, rest = 0, *ri = &d->ri[0]; u8 *g = d->ring[0], *cy = &d->rc[0];
    xleer(d->hc);
    xput(g, 8, ri, cy, W32(su, 0), W32(su, 4), 8, 2UL << 10 | 0x40 | (len ? (in ? 3UL : 2UL) << 16 : 0));
    if (len) dt = xput(g, 8, ri, cy, PHYS(data), 0, len, 3UL << 10 | (in ? 0x10004UL : 0));   /* ISP: kurze Daten melden */
    xput(g, 8, ri, cy, 0, 0, 0, 4UL << 10 | 0x20 | (len && in ? 0 : 0x10000UL));
    wr(d->hc->db + 4 * d->slot, 1);
    r = xwarte(d->hc, 32, d->slot, 1, 0, &st, &wo);
    if (r == 13 && wo == dt) { rest = st; r = xwarte(d->hc, 32, d->slot, 1, 0, &st, &wo); }
    return r == 1 || r == 13 ? (int)(len - rest) : xende(d, 0, r);
}
static int xbulk(DEV *d, int in, u32 bus, u32 len)
{
    int k = in ? 1 : 2, r; u32 st, t;
    xleer(d->hc); t = xput(d->ring[k], 8, &d->ri[k], &d->rc[k], bus, 0, len, 1UL << 10 | 0x24);   /* IOC, ISP */
    wr(d->hc->db + 4 * d->slot, xdci(d, k)); r = xwarte(d->hc, 32, d->slot, xdci(d, k), t, &st, 0);
    return r == 1 || r == 13 ? (int)(len - st) : xende(d, k, r);
}

/* ======================================================================== gemeinsam: Uebertragungen und Ports */
static int ctrl(DEV *d, u32 rt, u32 rq, u32 wv, u32 wi, u32 len)   /* Daten in/aus kb */
{
    u8 *su = kb + 256; int r; wart = d;
    su[0] = (u8)rt; su[1] = (u8)rq; su[2] = (u8)wv; su[3] = (u8)(wv >> 8); su[4] = (u8)wi; su[5] = (u8)(wi >> 8); su[6] = (u8)len; su[7] = (u8)(len >> 8);
    r = d->hc->typ == T_UHCI ? uctrl(d, su, kb, len) : d->hc->typ == T_OHCI ? octrl(d, su, kb, len) : d->hc->typ == T_EHCI ? ectrl(d, su, kb, len) : xctrl(d, su, kb, len);
    if (r < 0) dbg("ctrl Fehler Anfrage/Wert/r", rq << 24 | (wv & 0xFFFF) << 8 | r & 0xFF);
    return r;
}
static int bulk(DEV *d, int in, u32 bus, u32 len)
{
    int r; wart = d; r = d->hc->typ == T_UHCI ? ubulk(d, in, bus, len) : d->hc->typ == T_OHCI ? obulk(d, in, bus, len) : d->hc->typ == T_EHCI ? ebulk(d, in, bus, len) : xbulk(d, in, bus, len);
    if (r != (int)len) dbg("bulk in/Laenge/r", (u32)in << 31 | len << 12 | r & 0xFFF);
    return r;
}
static int halt_weg(DEV *d, int in) { if (in) d->tin = 0; else d->tout = 0; return ctrl(d, 0x02, 1, 0, in ? d->epin | 0x80 : d->epout, 0); }   /* CLEAR_FEATURE(ENDPOINT_HALT) */
static int pstand(HC *h, u32 p)                   /* Bit 0 Geraet da, Bit 1 Port freigegeben (nach dem Umstecken nicht mehr) */
{
    u32 s;
    switch (h->typ) {
    case T_UHCI: s = kd_in16(UP(h, p)); return (int)(s & 1 | s >> 1 & 2);
    case T_OHCI: s = RD(h, O_RH(p)); return h->tot ? 0 : (int)(s & 3);
    case T_EHCI: s = RD(h, E_PS(p)); return h->tot || s & 0x2000 ? 0 : (int)(s & 1 | s >> 1 & 2);
    default: s = RD(h, XPS(p)); return h->tot ? 0 : (int)(s & (s & 0x20000 ? 1 : 3));   /* USB 3 gibt den Port nach dem Umstecken selbst wieder frei */
    }
}
static int pwechsel(HC *h, u32 p, int weg)        /* Verbindungswechsel am Port seit dem letzten Loeschen? weg: Merker loeschen */
{
    u32 s;
    switch (h->typ) {
    case T_UHCI: s = kd_in16(UP(h, p)); if (weg) kd_out16(UP(h, p), (u16)(s & ~8UL | 2)); return (int)(s >> 1 & 1);
    case T_OHCI: s = RD(h, O_RH(p)); if (weg) WR(h, O_RH(p), 0x10000); return (int)(s >> 16 & 1);
    case T_EHCI: s = RD(h, E_PS(p)); if (weg) WR(h, E_PS(p), s & ~0x2AUL | 2); return (int)(s >> 1 & 1);
    default: s = RD(h, XPS(p)); if (weg) WR(h, XPS(p), XPN(s) | 0x20000); return (int)(s >> 17 & 1);
    }
}
static int preset(HC *h, u32 p) { return h->typ == T_UHCI ? ureset(h, p) : h->typ == T_OHCI ? oreset(h, p) : h->typ == T_EHCI ? ereset(h, p) : xreset(h, p); }
static int steckt(DEV *d) { return pstand(d->hc, d->port - 1UL) == 3; }   /* am Wurzelhub (auch der Hub davor) noch verbunden? */
/* Dasselbe auch hinter Hubs, von der Wurzel her gefragt. Kostet Uebertragungen, deshalb nur nach einem Fehler: am xHCI in QEMU endet ein Auftrag an
 * ein Geraet, das hinter einem Hub abgezogen wurde, erst mit der Zeitgrenze, und ohne diese Frage kaemen vier weitere dazu. Benutzt kb */
static int dran(DEV *d)
{
    DEV *h = d->eltern; u32 z = zeitgr; int r; if (!h) return steckt(d); if (!dran(h)) return 0;
    zeitgr = 1000; r = ctrl(h, 0xA3, 0, 0, d->route >> 4 * h->tief & 15, 4); zeitgr = z;
    return r < 4 || (W32(kb, 0) & 0x10003UL) == 3;   /* keine Antwort sagt nichts ueber das Geraet; seit dem Aufzaehlen neu verbunden: ein anderes */
}

/* ======================================================================== Mass Storage (Bulk-Only, SCSI) */
static u32 tag, daten; static u8 sns, asc, ascq;  /* letzter Befehl: uebertragene Bytes; Fehlerursache (Sense Key, Zusatz) */
#define KL (cbw + 64)                             /* kleine Antworten, bis 64 Bytes */
static int reset_rec(DEV *d, int r)               /* Bulk-Only Mass Storage Reset, beide Halts weg */
{
    dbg("Reset Recovery", d->addr);
    if (!dran(d)) return r;
    if (ctrl(d, 0x21, 0xFF, 0, d->cfg, 0) != E_ZEIT) { halt_weg(d, 1); halt_weg(d, 0); }   /* antwortet gar nicht: nicht noch zweimal warten */
    if (d->hc->typ == T_XHCI) { xfrei(d, 1, 0); xfrei(d, 2, 0); xkonfig(d, 1); }
    return r;
}
static int scsi(DEV *d, const u8 *cdb, u32 cl, int in, u32 bus, u32 len)   /* 0, 1 (CHECK CONDITION) oder Fehler */
{
    u8 *csw = cbw + 32; int r, k; u32 i, rw = cdb[0] == 0x28 || cdb[0] == 0x2A;
    daten = 0; null(cbw, 48);
    W32(cbw, 0) = 0x43425355UL; W32(cbw, 4) = ++tag; W32(cbw, 8) = len; cbw[12] = (u8)(in ? 0x80 : 0); cbw[14] = (u8)cl; for (i = 0; i < cl; i++) cbw[15 + i] = cdb[i];
    r = bulk(d, 0, PHYS(cbw), 31); if (r != 31) return reset_rec(d, r < 0 ? r : E_FEHL);
    if (len) {
        r = bulk(d, in, bus, len); if (r > 0) daten = r;
        if (r == E_STALL) halt_weg(d, in); else if (r < 0) return reset_rec(d, r);
    }
    for (k = 0; k < 2; k++) { if ((r = bulk(d, 1, PHYS(csw), 13)) != E_STALL) break; halt_weg(d, 1); }
    if (r != 13 || W32(csw, 0) != 0x53425355UL || W32(csw, 4) != tag || csw[12] > 1) { dbg("SCSI CSW Befehl/r/Status", (u32)cdb[0] << 24 | (r & 0xFF) << 8 | csw[12]); return reset_rec(d, r < 0 ? r : E_FEHL); }
    if (csw[12]) { dbg("SCSI CHECK Befehl", cdb[0]); return 1; }
    if (rw && (daten != len || W32(csw, 8) && !d->resf)) { dbg("SCSI zu kurz, Daten", daten); return E_KURZ; }
    return 0;
}
static const u8 rs[6] = { 3, 0, 0, 0, 18, 0 }, tur[6] = { 0, 0, 0, 0, 0, 0 }, anl[6] = { 0x1B, 0, 0, 0, 1, 0 };   /* REQUEST SENSE, TEST UNIT READY, START UNIT */
static void ursache(DEV *d)                       /* nach CHECK CONDITION: eigener Puffer, in bb stehen beim Schreiben noch die Daten fuer die Wiederholung */
{
    sns = asc = ascq = 0;
    if (scsi(d, rs, 6, 1, PHYS(KL), 18) == 0 && daten > 2) { sns = (u8)(KL[2] & 15); if (daten > 13) { asc = KL[12]; ascq = KL[13]; } }
    dbg("Ursache Key/ASC/ASCQ", (u32)sns << 16 | (u32)asc << 8 | ascq);
}
static int getauscht(void) { return sns == 6 && (asc == 0x28 || asc == 0x2A && ascq == 9); }   /* Karte getauscht oder andere Groesse */
static void weg(EINHEIT *u) { u->da = u->med = 0; dbg("Speicher weg, Laufwerk", u->lw); }      /* bis zur naechsten Suche */
static int msc(EINHEIT *u, u32 lba, u32 n, int wr_)   /* n Sektoren (<= 64) in/aus bb: 0 oder BIOS-Fehler */
{
    u8 c[10]; int r = 0, k, um = 0, an = 0;
    c[0] = (u8)(wr_ ? 0x2A : 0x28); c[1] = 0; c[2] = (u8)(lba >> 24); c[3] = (u8)(lba >> 16); c[4] = (u8)(lba >> 8); c[5] = (u8)lba; c[6] = 0; c[7] = 0; c[8] = (u8)n; c[9] = 0;
    for (k = 0; k < 3; k++) {
        if ((r = scsi(u->d, c, 10, !wr_, bbus, n * u->bs)) == 0) { u->aus = 0; return 0; }
        if (r == 1) {
            ursache(u->d); if (wr_ && sns == 7) return 3;
            if (getauscht()) { if (u->med) { u->med = 0; return 6; } u->wech = 1; }   /* nie wiederholen, es traefe den neuen Datentraeger */
            if (sns == 2 && asc == 0x3A) { u->med = 0; u->wech = 1; return 0x80; }
            if (sns == 2 && asc == 4 && an++ < 150) { if (ascq == 2) scsi(u->d, anl, 6, 0, 0, 0); ms(100); k--; }   /* Platte laeuft an */
        } else {
            if (!dran(u->d) || r == E_ZEIT && um++) { weg(u); return 0x80; }
            ms(50);
        }
    }
    if (r == 1) return sns == 3 ? 0x10 : 0x20;
    if (r == E_KURZ) return 0x20;
    r = scsi(u->d, tur, 6, 0, 0, 0);              /* Uebertragung gescheitert: Speicher weg oder nur dieser Sektor? */
    if (r < 0) { weg(u); return 0x80; }
    if (r) { ursache(u->d); if (u->med && getauscht()) { u->med = 0; return 6; } }
    return 0x20;
}
/* FAT vorhanden? Dazu die Kennung zum Wiedererkennen: Name, Groesse, Partition, BPB mit Seriennummer */
static int ist_boot(const u8 *s, u32 bs) { return (s[0] == 0xEB || s[0] == 0xE9) && !s[11] && (s[12] == 2 || s[12] == bs >> 8) && s[13] && (s[14] || s[15]) && s[16] && s[16] <= 2; }
static void misch(u32 *k, const u8 *p, u32 n) { while (n--) *k = (*k << 5 | *k >> 27) ^ *p++; }
static int fatt(u8 t) { return t == 1 || t == 4 || t == 6 || t == 0x0E || t == 0x0B || t == 0x0C; }
static u32 partition(EINHEIT *u)                  /* in bb steht der MBR: Anfang der ersten FAT-Partition, sonst der ersten logischen (wie im Kern); 0 = keine */
{
    u32 i, a = 0, e;
    for (i = 0; i < 4; i++) if (fatt(bb[450 + 16 * i])) return W32(bb, 454 + 16 * i);
    for (i = 0; i < 4 && !a; i++) if (bb[450 + 16 * i] == 5 || bb[450 + 16 * i] == 0x0F) a = W32(bb, 454 + 16 * i);
    for (i = 0, e = a; e && e < u->sek && i < 24; i++) {
        if (msc(u, e, 1, 0) || bb[510] != 0x55 || bb[511] != 0xAA) break;
        if (fatt(bb[450])) return e + W32(bb, 454);
        if (bb[466] != 5 && bb[466] != 0x0F) break; e = a + W32(bb, 470);
    }
    return 0;
}
static void boot(EINHEIT *u)
{
    u32 i, off = 0, k = 0x5555;
    u->lesb = 0; u->ken = 0; if (msc(u, 0, 1, 0) || bb[510] != 0x55 || bb[511] != 0xAA) return;
    if (!ist_boot(bb, u->bs)) {
        off = partition(u);
        if (!off || off >= u->sek || msc(u, off, 1, 0) || !ist_boot(bb, u->bs)) return;
    }
    misch(&k, (u8 *)&u->sek, 4); misch(&k, (u8 *)&off, 4); misch(&k, bb + 11, 80); for (i = 0; u->name[i]; i++) misch(&k, (u8 *)&u->name[i], 1);
    u->lesb = 1; u->ken = k ? k : 1; dbg("FAT ab Sektor", off);
}
static int kapaz(EINHEIT *u)                      /* READ CAPACITY; 0 = ok, dann ist med gesetzt */
{
    static const u8 c[10] = { 0x25 }; DEV *d = u->d; int i;
    for (i = 0; i < 3; i++) { if (scsi(d, c, 10, 1, PHYS(KL), 8) == 0 && daten == 8) break; if (!dran(d)) return 1; ursache(d); if (getauscht()) u->wech = 1; ms(100); }
    if (i == 3) return 1;
    d->resf = (u8)(W32(cbw + 32, 8) != 0);        /* alle 8 Bytes da und trotzdem ein Rest: Angabe ist unbrauchbar */
    u->bs = (u32)KL[6] << 8 | KL[7]; if (KL[4] || KL[5] || u->bs != 512 && u->bs != 1024 && u->bs != 2048 && u->bs != 4096) { dbg("Sektorgroesse", u->bs); return 1; }
    u->sek = ((u32)KL[0] << 24 | (u32)KL[1] << 16 | (u32)KL[2] << 8 | KL[3]) + 1; if (!u->sek) u->sek = 0xFFFFFFFFUL;
    dbg("Sektoren", u->sek); boot(u); if (!u->da) return 1;
    u->med = 1; return 0;
}
static int cache(EINHEIT *u)                      /* SYNCHRONIZE CACHE; 0 = bestaetigt oder unnoetig */
{
    static const u8 sy[10] = { 0x35 }; int r = 0, k;
    if (!u->d || !u->schr) return 0;
    if (!u->da || !steckt(u->d)) return 0x80;   /* schon weg: nicht auf Antworten warten */
    for (k = 0; k < 3; k++) {
        if ((r = scsi(u->d, sy, 10, 0, 0, 0)) == 0) { u->schr = 0; return 0; }
        if (r == 1) { ursache(u->d); if (sns == 5) { u->schr = 0; return 0; } if (getauscht()) { u->schr = 0; u->med = 0; u->wech = 1; return 6; } }   /* 5 = Befehl unbekannt: kein Cache */
        else if (r == E_ZEIT) break;
    }
    dbg("Cache leeren gescheitert", r); return r == E_ZEIT ? 0x80 : 0x20;
}
static void leer(EINHEIT *u);
static int msc_an(DEV *d)
{
    static const u8 inq[6] = { 0x12, 0, 0, 0, 36, 0 }; EINHEIT *u = 0; int r, k; u32 i;
    for (i = 0; i < nein; i++) if (!ein[i].d) { u = &ein[i]; break; }
    if (!u) { dbg("kein Laufwerk mehr frei", nein); return E_FEHL; }
    if (scsi(d, inq, 6, 1, PHYS(KL), 36) && scsi(d, inq, 6, 1, PHYS(KL), 36)) return E_FEHL;
    null(u->name, sizeof u->name);
    for (i = 8, k = 0; i < 32; i++) { char z = (char)KL[i]; if (z < ' ' || z > 126) z = ' '; if (z == ' ' && (!k || u->name[k - 1] == ' ')) continue; u->name[k++] = z; }
    if (k && u->name[k - 1] == ' ') u->name[k - 1] = 0;
    for (i = 0, k = 0; i < 150; i++) {            /* bis zu 15 s auf "bereit" warten (Festplatten laufen an) */
        if ((r = scsi(d, tur, 6, 0, 0, 0)) == 0) break;
        if (r == 1) {
            ursache(d); if (sns == 2 && asc == 0x3A && i >= 5) return E_FEHL;   /* Kartenleser ohne Karte */
            if (sns == 2 && asc == 4 && ascq == 2) scsi(d, anl, 6, 0, 0, 0);    /* wartet auf den Startbefehl */
        } else if (++k == 3) return E_FEHL;       /* antwortet nicht */
        ms(100);
    }
    u->d = d; u->da = 1; u->med = u->wech = u->schr = u->aus = 0; u->hctyp = d->hc->typ; u->port = d->port;
    if (kapaz(u)) { u->d = 0; u->da = 0; return E_FEHL; }
    u->wech = 0;
    if (u->merk != u->ken) for (i = 0; i < nein; i++) if (!ein[i].d && ein[i].merk == u->ken && u->ken) {   /* war schon einmal da: wieder unter seinem Buchstaben */
        r = ein[i].lw; ein[i] = *u; ein[i].lw = r; ein[i].merk = u->ken; leer(u); dbg("wiedererkannt, Einheit", i); return 0;
    }
    u->merk = u->ken; return 0;                     /* den Neuen meldet suche() mit medium() */
}

/* ======================================================================== Aufzaehlen */
static u32 w16(const u8 *p) { return p[0] | (u32)p[1] << 8; }
static int hub_ports(DEV *h, int neu);
static u32 paket(int speed, u32 n)                /* Paketgroesse eines Bulk-Endpunkts; was das Tempo nicht erlaubt (0, zu gross, keine Zweierpotenz), wird die groesste erlaubte. 0 = Low Speed kennt kein Bulk */
{
    u32 m = speed == S_SS ? 1024 : speed == S_HS ? 512 : speed == S_FS ? 64 : 0;
    n &= 0x7FF; return n >= 8 && n <= m && !(n & n - 1) ? n : m;
}
static void geraet(HC *h, int speed, u32 port, DEV *eltern, u32 hport)
{
    DEV *d = 0; u32 tl, i, ifn = 0; u8 *p, gut = 0;
    for (i = 0; i < MAXDEV; i++) if (!dev[i].da) { d = &dev[i]; break; }
    if (!d) { dbg("zu viele Geraete", MAXDEV); return; }
    { u8 *r0 = d->ring[0], *r1 = d->ring[1], *r2 = d->ring[2], *c = d->ctx; null(d, sizeof *d); d->ring[0] = r0; d->ring[1] = r1; d->ring[2] = r2; d->ctx = c; }
    d->da = 1; d->hc = h; d->speed = (u8)speed; d->eltern = eltern; d->port = eltern ? eltern->port : (u8)(port + 1);
    if (eltern) {
        d->tief = (u8)(eltern->tief + 1); d->route = eltern->route | hport << 4 * eltern->tief;
        if (speed < S_HS) {                       /* Split: naechster HS-Hub darueber */
            if (eltern->speed == S_HS) { d->ttaddr = h->typ == T_XHCI ? eltern->slot : eltern->addr; d->ttport = (u8)hport; } else { d->ttaddr = eltern->ttaddr; d->ttport = eltern->ttport; }
        }
    }
    d->mps0 = speed == S_SS ? 512 : speed == S_HS ? 64 : 8;
    if (h->typ == T_XHCI) { if (xadresse(d) < 0) goto weg; ms(2); }
    dbg("Geraet Tempo", speed);
    if (ctrl(d, 0x80, 6, 0x100, 0, 8) < 8) { ms(100); if (ctrl(d, 0x80, 6, 0x100, 0, 8) < 8) goto weg; }   /* Geraetedeskriptor, erste 8 Bytes */
    if (speed == S_FS && kb[7] >= 8 && kb[7] <= 64 && !(kb[7] & kb[7] - 1) && kb[7] != d->mps0) { if (h->typ == T_XHCI) { if (xmps0(d, kb[7]) < 0) goto weg; } else d->mps0 = kb[7]; }
    if (h->typ != T_XHCI) {
        u8 a;                                     /* reihum, damit eine noch lebende Adresse von frueher nicht doppelt vorkommt */
        do { if (++h->naddr > 127) h->naddr = 1; a = h->naddr; for (i = 0; i < MAXDEV && !(dev[i].da && dev[i].hc == h && dev[i].addr == a); i++) ; } while (i < MAXDEV);
        if (ctrl(d, 0x00, 5, a, 0, 0) < 0) goto weg;
        d->addr = a; ms(10);
    }
    if (ctrl(d, 0x80, 6, 0x100, 0, 18) < 18) goto weg;
    if (kb[4] == 9) d->hub = 1;
    if (ctrl(d, 0x80, 6, 0x200, 0, 9) < 9) goto weg;   /* Konfiguration: erst der Kopf, dann alles (hoechstens 255) */
    tl = w16(kb + 2); if (tl > 255) tl = 255;
    if ((i = ctrl(d, 0x80, 6, 0x200, 0, tl)) < 9 || i > 255) goto weg;
    if (i < tl) tl = i; d->cfg = kb[5]; i = d->cfg;
    for (p = kb; p + 2 <= kb + tl && p[0] >= 2 && p + p[0] <= kb + tl; p += p[0]) {
        if (p[1] == 4 && p[0] >= 9) {             /* Schnittstelle: die erste mit Alternative 0 */
            if (gut) break;
            if (!p[3]) { gut = 1; ifn = p[2]; if (p[5] == 9) d->hub = 1; if (p[5] == 8 && (p[6] == 6 || p[6] == 2 || p[6] == 5) && p[7] == 0x50) d->msc = 1; }
        } else if (p[1] == 5 && p[0] >= 7 && gut && (p[3] & 3) == 2) {   /* Bulk-Endpunkt */
            if (p[2] & 0x80) { d->epin = (u8)(p[2] & 15); d->mpsin = paket(speed, w16(p + 4)); } else { d->epout = (u8)(p[2] & 15); d->mpsout = paket(speed, w16(p + 4)); }
        }
    }
    if (d->msc && (!d->epin || !d->epout || !d->mpsin || !d->mpsout)) d->msc = 0;
    if (!d->msc && !d->hub) goto weg;             /* anderes Geraet (Tastatur ...): in Ruhe lassen */
    if (ctrl(d, 0x00, 9, i, 0, 0) < 0) goto weg;
    if (d->hub) {
        d->msc = 0; if (speed == S_SS || ctrl(d, 0xA0, 6, 0x2900, 0, 9) < 7) goto weg;
        d->hports = (u8)(kb[2] > 15 ? 15 : kb[2]); i = kb[5];
        if (h->typ == T_XHCI && xkonfig(d, 0) < 0) goto weg;
        kb[5] = (u8)i; if (d->tief < 5) hub_ports(d, 1);
        return;
    }
    d->cfg = (u8)ifn;                             /* ab hier: Nummer der Schnittstelle, reset_rec braucht sie */
    if (h->typ == T_XHCI && xkonfig(d, 0) < 0) goto weg;
    if (msc_an(d) == 0) return;
weg:
    dbg("Geraet nicht verwendet", d->port);
    if (h->typ == T_XHCI && d->slot) { xbef(h, 0, XSLOT(d) | 10UL << 10); W32(h->a, 8 * d->slot) = 0; }   /* Slot freigeben */
    d->da = 0;
}
static void leer(EINHEIT *u) { u->d = 0; u->da = u->med = u->wech = u->schr = u->lesb = u->fest = 0; u->name[0] = 0; }
static void los(DEV *d)                           /* Geraet und alles dahinter vergessen */
{
    u32 i;
    for (i = 0; i < MAXDEV; i++) if (dev[i].da && dev[i].eltern == d) los(&dev[i]);
    for (i = 0; i < nein; i++) if (ein[i].d == d) leer(&ein[i]);
    if (d->hc->typ == T_XHCI && d->slot) { xbef(d->hc, 0, XSLOT(d) | 10UL << 10); W32(d->hc->a, 8 * d->slot) = 0; }
    d->da = 0;
}
static DEV *anport(HC *h, DEV *hub, u32 p)        /* bekanntes Geraet am Port p (ab 1) des Hubs, ohne Hub am Wurzelhub */
{
    u32 i; DEV *d;
    for (i = 0; i < MAXDEV; i++) { d = &dev[i]; if (d->da && d->hc == h && d->eltern == hub && (hub ? d->route >> 4 * hub->tief & 15 : d->port) == p) return d; }
    return 0;
}
static int hub_ports(DEV *h, int neu)             /* neu = 0: Hub laeuft schon, Bekanntes bleibt; 1 = Hub antwortet nicht mehr */
{
    u32 p, i, st, an = kb[5]; DEV *d;
    if (neu) { for (p = 1; p <= h->hports; p++) ctrl(h, 0x23, 3, 8, p, 0); ms(100 + 2 * an); }   /* PORT_POWER */
    for (p = 1; p <= h->hports; p++) {
        if (ctrl(h, 0xA3, 0, 0, p, 4) < 4) { if (neu) continue; return 1; }
        st = W32(kb, 0);
        if ((d = anport(h->hc, h, p)) != 0) { if ((st & 0x10003UL) == 3 && (!d->hub || !hub_ports(d, 0))) continue; los(d); }
        if (st & 0x10000UL) ctrl(h, 0x23, 1, 16, p, 0);   /* C_PORT_CONNECTION loeschen */
        if (!(st & 1)) continue;
        if (!neu) ms(100);                        /* Einschwingen */
        ctrl(h, 0x23, 3, 4, p, 0);                /* PORT_RESET */
        for (st = i = 0; i < 50; i++) { ms(10); if (ctrl(h, 0xA3, 0, 0, p, 4) == 4 && (st = W32(kb, 0)) & 0x100000UL) break; }
        ctrl(h, 0x23, 1, 20, p, 0); ms(20);       /* C_PORT_RESET loeschen */
        if (!(st & 2)) continue;                  /* nicht freigegeben */
        geraet(h->hc, st & 0x200 ? S_LS : st & 0x400 ? S_HS : S_FS, 0, h, p);
    }
    return 0;
}
static void ports(HC *h)                          /* Wurzelhub: Bekanntes bleibt, alles andere wird neu aufgezaehlt */
{
    u32 k; int w, sp; DEV *d;
    for (k = 0; k < h->nports; k++) {
        w = pwechsel(h, k, 1);
        if ((d = anport(h, 0, k + 1)) != 0) { if (!w && pstand(h, k) == 3 && (!d->hub || !hub_ports(d, 0))) continue; los(d); }
        if (!(pstand(h, k) & 1)) continue;
        dbg("Geraet an Port", h->ort << 8 | k); ms(100);   /* Einschwingen nach dem Einstecken */
        sp = preset(h, k); dbg("Port-Reset Tempo", sp); if (sp < 0) continue;
        ms(20); geraet(h, sp, k, 0, 0);
    }
    h->halt = 1;
}

/* ======================================================================== Speicher holen, Suche */
static int belegen(void)                          /* einmal, bei der ersten Suche; 1 = kein Speicher */
{
    u32 i, k, n = 12288, bus; u8 t[5] = { 0, 0, 0, 0, 0 }; HC *h;
    if (arena) return 0;
    for (i = 0; i < nhc; i++) {
        h = &hc[i]; t[h->typ]++; wecken(h); if (h->typ == T_UHCI) continue;
        if (!h->mm) h->mm = (u8 *)k_->abbild(h->phys, h->typ == T_XHCI ? 0x10000UL : 0x1000UL);
        h->op = h->mm; if (!h->mm) { h->tot = 1; continue; }
        if (h->typ != T_XHCI || (k = rd(h, h->mm)) == 0xFFFFFFFFUL) continue;
        h->op = h->mm + (k & 0xFF); k = rd(h, h->mm + 8); h->nsp = (k >> 21 & 31) << 5 | k >> 27 & 31;
        k = rd(h, h->mm + 0x18) & ~31UL; h->rt = k < 0xF000UL ? h->mm + k : (u8 *)k_->abbild(h->phys + k, 0x1000); k = rd(h, h->mm + 0x14) & ~3UL; h->db = k < 0xF000UL ? h->mm + k : (u8 *)k_->abbild(h->phys + k, 0x1000);
        if (!h->rt || !h->db) { h->tot = 1; continue; }
        if (h->nsp && !h->spl) {                  /* Scratchpads: Seiten, dahinter die Liste */
            u32 s = (RD(h, 8) & 0xFFFF) << 12, a; u8 *p; if (!s) s = 4096;
            p = h->splroh = (u8 *)k_->puffer((h->nsp + 1) * s + 8192 + 64, &bus, 0); if (!p) { dbg("xHCI: kein Speicher, Seiten", h->nsp); continue; }
            a = (bus + s - 1) & ~(s - 1); p += a - bus + h->nsp * s; h->spl = a + h->nsp * s; for (k = 0; k < h->nsp; k++) { W32(p, 8 * k) = a + k * s; W32(p, 8 * k + 4) = 0; }
        }
    }
    if (!bb) {                                    /* eine 64-KB-Grenze im Puffer: doppelt holen und dahinter anfangen */
        bb = (u8 *)k_->puffer(BB, &bbus, 0); if (bb && (bbus & 4095 || bbus >> 16 != (bbus + BB - 1) >> 16)) { k_->frei(bb); bb = (u8 *)k_->puffer(2 * BB + 4096, &bbus, 0); }
        if (!bb) return 1;
        bbroh = bb; i = (4096 - bbus) & 4095; if ((bbus + i) >> 16 != (bbus + i + BB - 1) >> 16) i = 0x10000UL - (bbus & 0xFFFF); bb += i; bbus += i;
    }
    n += t[T_UHCI] ? NTD * 32 + 4096 + t[T_UHCI] * 8192UL : 0; n += t[T_OHCI] * 512UL + t[T_EHCI] * 256UL + t[T_XHCI] * 8192UL; if (t[T_XHCI]) n += MAXDEV * 3072UL + 8192;
    if (!(arena = (u8 *)k_->puffer(n, &bus, 0))) return 1;
    ap = arena; aend = arena + n; dm = bus - (u32)arena;
    for (i = 0; i < nhc; i++) if (hc[i].typ == T_UHCI) hc[i].a = dma(4096, 4096);
    utd = dma(t[T_UHCI] ? (NTD + 4) * 32UL : 1024, 64); kb = dma(256 + 16, 16); cbw = dma(128, 64);
    for (i = 0; i < nhc; i++) {
        h = &hc[i];
        if (h->typ == T_UHCI) h->b = dma(16, 16);
        if (h->typ == T_OHCI) { h->a = dma(256, 256); h->b = dma(16, 16); h->c = dma(16, 16); }
        if (h->typ == T_EHCI) h->a = dma(96, 32);
        if (h->typ == T_XHCI) { h->a = dma(8 * (MAXDEV + 1), 64); h->b = dma(256, 64); h->c = dma(16 * NEV, 64); h->erst = dma(16, 64); }
    }
    if (t[T_XHCI]) { xin = dma(33 * 64, 64); for (i = 0; i < MAXDEV; i++) { dev[i].ctx = dma(2048, 64); for (k = 0; k < 3; k++) dev[i].ring[k] = dma(128, 64); } }
    dbg("Speicher, frei", aend - ap); return 0;
}
/* Suche. Woran erkennt der Treiber, dass ein Speicher derselbe ist? Nur daran, dass er noch unter seiner USB-Adresse antwortet: wer neu angesteckt
 * oder getauscht wird, hat keine, bis diese Suche sie vergibt. Name, Seriennummer und Inhalt koennen gleich sein. Deshalb setzt die Suche einen
 * Controller nicht zurueck, solange daran ein bekannter Speicher antwortet; wer seine Adresse verliert, gilt immer als neu (medium()) */
static int lebt(EINHEIT *u)                       /* derselbe Speicher mit demselben Datentraeger? */
{
    u32 k, ken = u->ken; int r;
    if (!u->d || !u->da || !u->med || !u->lesb || u->wech || !steckt(u->d)) return 0;
    for (zeitgr = 2000, k = 0; (r = scsi(u->d, tur, 6, 0, 0, 0)) != 0; k++) {
        if (r != 1) return 0;
        ursache(u->d); if (getauscht() || sns == 2 && asc != 4 || k == 150) return 0;
        if (sns == 2 && ascq == 2) scsi(u->d, anl, 6, 0, 0, 0);
        if (k) ms(100);                           /* Platte laeuft an */
    }
    zeitgr = 5000; return !kapaz(u) && u->lesb && !u->wech && u->ken == ken;
}
static int laeuft(HC *h) { return h->an && RD(h, 0) & 1 && !(RD(h, 4) & 0x1000) && RD(h, 0x40) & 1 && !h->tot; }   /* EHCI in Betrieb und fuer die Ports zustaendig? */
static u8 war[MAXU];                              /* Einheit hatte vor der Suche einen Speicher */
static void vorher(void)                          /* Gepuffertes noch auf die alten Speicher: ruft das Dateisystem, deshalb nicht im Faden */
{
    u32 i; EINHEIT *u;
    for (i = 0; i < nein; i++) {
        u = &ein[i]; war[i] = (u8)(u->d != 0); if (!u->d || !u->da) continue;
        if (steckt(u->d)) k_->lwleeren(u->lw);
        if (nimm(RWZEIT)) { auftrag(RWZEIT); cache(u); lass(); }
    }
}
static void suche(void)
{
    u32 i, k, n; u8 begl = 0; HC *h; EINHEIT *u;
    for (i = 0; i < nein; i++) ein[i].fest = (u8)lebt(&ein[i]);
    zeitgr = 5000; gesucht = 1; dbg("Suche, Controller", nhc);
    /* ein EHCI, der neu startet, nimmt seinen Begleitern (UHCI, OHCI) die Ports weg */
    for (i = 0; i < nhc; i++) if (hc[i].typ == T_EHCI && !laeuft(&hc[i])) for (k = 0; k < nein; k++) if (ein[k].fest && ein[k].d->hc->typ <= T_OHCI) ein[k].fest = 0;
    for (i = 0; i < nhc; i++) hc[i].halt = 0;
    for (i = 0; i < nein; i++) { u = &ein[i]; if (!u->fest) { leer(u); continue; } u->d->hc->halt = 1; if (u->d->hc->typ <= T_OHCI) begl = 1; }
    if (begl) for (i = 0; i < nhc; i++) if (hc[i].typ == T_EHCI) hc[i].halt = 1;
    for (i = 0; i < MAXDEV; i++) if (dev[i].da) {
        if (!dev[i].hc->halt) { dev[i].da = 0; continue; }
        for (k = 0; k < nein && ein[k].d != &dev[i]; k++) ;
        if (dev[i].msc && k == nein) los(&dev[i]);
    }
    if (belegen()) { k_->melde("USB: kein Speicher\n"); goto fertig; }
    for (i = 0; i < nhc; i++) {                   /* Reihenfolge: xHCI, EHCI (gibt LS/FS an die Begleiter), OHCI/UHCI */
        h = &hc[i]; if (h->halt) { dbg("Controller laeuft weiter, Nr.", i); continue; }
        h->naddr = 0; h->tot = (u8)(h->typ != T_UHCI && !h->mm || h->typ == T_XHCI && (!h->rt || !h->db)); h->an = 0; if (h->tot) continue; wecken(h); h->lief = 1;
        h->an = (u8)(h->typ == T_UHCI ? uinit(h) : h->typ == T_OHCI ? oinit(h) : h->typ == T_EHCI ? einit(h) : xinit(h)); if (!h->an) dbg("Controller startet nicht, Nr.", i);
    }
    for (n = 0; n < 3; n++) {                     /* am Ende noch einmal fragen: wer waehrend der Suche ging, macht seinem Nachfolger Platz */
        for (i = 0; i < nhc; i++) if (hc[i].an) ports(&hc[i]);
        for (k = i = 0; i < nein; i++) if (ein[i].fest && !lebt(&ein[i])) { los(ein[i].d); k = 1; }
        zeitgr = 5000;
        if (!k) break;
    }
fertig:
    suchlauf = 0;
    for (i = 0; i < nein; i++) { u = &ein[i]; if (u->d) suchlauf++; if (!u->fest && (war[i] || u->d)) k_->medium(u->lw); dbg("Einheit/durchgehend", i << 8 | u->fest); }
    dbg("Suche fertig, Speicher", suchlauf);
}
static void __cdecl sucher(void *g) { (void)g; if (nimm(2 * RWZEIT)) { auftrag(SUCHZEIT); if (!ruht) suche(); lass(); } sucht = 0; k_->wecke(&sfertig); }
static void suchan(void) { if (sucht) return; ruht = abbruch = hart = 0; vorher(); sfertig.n = 0; sucht = 1; if (k_->faden(sucher, 0, "USB-Suche")) sucher(0); }   /* kein Speicher fuer den Faden: dann gleich hier. ruht: ein Programm ruft wieder, also ging der Rechner doch nicht aus */

/* Neustart, Ausschalten, Entladen: der Controller darf nicht mehr in den Speicher schreiben. Laufende Auftraege und die Suche brechen ab. Steht das Programm mitten in einer
 * Uebertragung (nur beim Abschluss), gibt es die Sperre nie her: dann ohne sie. Geht der Rechner doch nicht aus, sind die Speicher bis zur naechsten Suche abgemeldet */
static void still(HC *h)
{
    u32 k; if (!h->lief) return;                  /* Hardware noch unberuehrt; sonst auch mitten im Anlaufen */
    switch (h->typ) {
    case T_UHCI: kd_out16(h->io, 0); for (k = 0; k < 50 && !(kd_in16(h->io + 2) & 0x20); k++) k_->warte(100); break;
    case T_OHCI: WR(h, 0x14, 0xC000007FUL); WR(h, O_CTRL, 0); k_->warte(2000); break;   /* USBRESET, Listen aus */
    case T_EHCI: WR(h, 0, RD(h, 0) & ~0x31UL); for (k = 0; k < 50 && !(RD(h, 4) & 0x1000); k++) k_->warte(100); WR(h, 0x40, 0); break;
    default: WR(h, 0, RD(h, 0) & ~1UL); for (k = 0; k < 200 && !(RD(h, 4) & 1); k++) k_->warte(100);
    }
    k_->pcischr(h->ort, 4, k_->pcilies(h->ort, 4) & 0xFFFB); h->lief = h->an = 0; h->tot = 1;   /* Busmaster aus; tot: eine unterbrochene Uebertragung endet dann mit Fehler */
}
static HC *zu(GERNR g) { u32 i; for (i = 0; i < nhc; i++) if (hc[i].g == g) return &hc[i]; return 0; }
static int __cdecl ruhe(GERNR g, u32 frist)
{
    HC *h = zu(g); u32 i; int hab; if (!h) return 0;
    ruht = 1; abbruch = 1; hab = !hart && nimm(frist > 3000 ? 1500 : frist / 2); if (!hab) hart = 1;
    for (i = 0; i < nein; i++) if (ein[i].d && ein[i].d->hc == h) {
        if (hab && ein[i].schr) { abbruch = 0; zeitgr = 1000; auftrag(frist > 4000 ? 1500 : frist / 4); cache(&ein[i]); zeitgr = 5000; abbruch = 1; }
        ein[i].da = ein[i].med = 0;
    }
    still(h); if (hab) { abbruch = 0; lass(); } return 0;
}
static int __cdecl weiter(GERNR g) { (void)g; ruht = abbruch = hart = 0; return 0; }
static void __cdecl ende(GERNR g)
{
    HC *h = zu(g); u32 i; if (!h) return;
    if (h->typ == T_UHCI) k_->gib(KN_PORT, h->io); else k_->gib(KN_SPEICHER, h->phys);
    if (h->splroh) k_->frei(h->splroh); h->splroh = 0; h->spl = 0; h->g = 0; for (i = 0; i < nhc; i++) if (hc[i].g) return;
    if (arena) k_->frei(arena); if (bbroh) k_->frei(bbroh); if (logb) k_->frei(logb); arena = bbroh = bb = logb = 0;   /* der letzte macht das Licht aus */
}

/* ======================================================================== Dienste fuer den Kern. Von innen (waehrend luft() in einer Uebertragung) abgewiesen */
static int __cdecl bereit(void *g, u32 *sekt)
{
    EINHEIT *u = (EINHEIT *)g; int k, r, e = 0x80;
    if (!dranne()) return 0x80;
    if (!u->d || !u->da) { lass(); return 0x80; }
    if (!steckt(u->d)) { weg(u); lass(); return 0x80; }
    auftrag(RWZEIT); zeitgr = 2000;
    for (k = 0; k < 4; k++) {
        r = scsi(u->d, tur, 6, 0, 0, 0);
        if (r >= 0) u->aus = 0;
        if (r == 0) { if (!u->med && kapaz(u)) break; e = u->wech ? 6 : 0; u->wech = 0; break; }
        if (r < 0) {
            if (r == E_ZEIT && u->med && k < 2 && dran(u->d)) continue;   /* lief eben noch und stockt nur (Sticks raeumen intern auf): bis zu dreimal fragen, sonst bekaeme das Programm einen Fehler */
            if (!dran(u->d) || r != E_ZEIT && k || r == E_ZEIT && ++u->aus >= 3) weg(u);   /* verbunden, antwortet aber nicht: erst beim dritten Mal in Folge aufgeben */
            if (!u->da || r == E_ZEIT) break; continue;
        }
        ursache(u->d);
        if (getauscht()) { u->wech = 1; u->med = 0; continue; }
        if (sns == 6) continue;                   /* zurueckgesetzt oder Aehnliches: Meldung ist jetzt abgeholt */
        if (sns == 2 && asc == 0x3A) { u->med = 0; u->wech = 1; break; }
        if (sns == 2 && asc == 4 && ascq == 2) scsi(u->d, anl, 6, 0, 0, 0);
        if (u->med) e = 0; break;                 /* laeuft an: der Zugriff wartet */
    }
    zeitgr = 5000; if (sekt) *sekt = u->sek; lass(); return e;
}
static int rw(EINHEIT *u, u32 lba, u32 n, u8 *p, int wr_)
{
    u32 k; int e = 0;
    if (!dranne()) return 0xAA; /* nicht bereit; 80h hiesse "weg" */
    if (!u->d || !u->da) { lass(); return 0x80; }
    auftrag(RWZEIT); if (!u->med && kapaz(u)) e = 0x80; else if (u->wech) { u->wech = 0; e = 6; } else if (lba + n < lba || lba + n > u->sek) e = 4;
    if (wr_ && u->bs != 512) e = 3;               /* der Kern liest nur */
    while (n && !e) {
        k = n > BB / u->bs ? BB / u->bs : n; auftrag(RWZEIT); if (wr_) { kop32(bb, p, k << 7); u->schr = 1; }
        if (!(e = msc(u, lba, k, wr_)) && !wr_) kop32(p, bb, k * u->bs >> 2);
        lba += k; n -= k; p += k * u->bs;
    }
    if (e) dbg(wr_ ? "Schreiben gescheitert" : "Lesen gescheitert", e);
    lass(); return e;
}
static u32 __cdecl block(void *g) { return ((EINHEIT *)g)->bs; }
static int __cdecl lesen(void *g, u32 lba, u32 n, void *z) { return rw((EINHEIT *)g, lba, n, (u8 *)z, 0); }
static int __cdecl schreiben(void *g, u32 lba, u32 n, const void *q) { return rw((EINHEIT *)g, lba, n, (u8 *)q, 1); }
static int __cdecl leeren(void *g) { int e; if (!dranne()) return 0xAA; auftrag(RWZEIT); e = cache((EINHEIT *)g); lass(); return e; }

static void __cdecl api(KREGS *r)                 /* INT 2Fh AH=D5h, wie RDUSB.SYS */
{
    u32 bl = r->bx & 0xFF, i, n; u8 *z = r->esdi; EINHEIT *u = &ein[bl < nein ? bl : 0]; u16 ah = (u16)(r->ax & 0xFF00);
    if (sucht && ((r->ax & 0xFF) == 2 || (r->ax & 0xFF) == 4)) { r->ax |= 0xFF; r->cx = 0; return; }   /* erst nach der Suche stimmt die Auskunft wieder */
    switch (r->ax & 0xFF) {
    case 0: r->ax = ah | 0xFF; r->bx = 0x5552; r->cx = (u16)(0x0100 | gesucht); r->dx = (u16)(erstlw | nein << 8); break;
    case 1: suchan(); r->ax = wartesuche() ? suchlauf : 0; break;
    case 7: if (!bl) suchan(); r->ax = (u16)(ah | sucht); r->dx = suchlauf; break;   /* BL = 0: Suche beginnen und nicht warten; sonst nur nachsehen. AL = 1: laeuft noch, DX = Zahl der Speicher */
    case 2:                                       /* Laufwerk bl: 32 Bytes */
        if (bl >= nein) { r->ax |= 0xFF; break; }
        z[0] = (u8)(u->d && u->da && u->med && u->lesb); z[1] = (u8)u->lw; z[2] = u->d ? u->hctyp : 0; z[3] = u->port; *(u32 *)(z + 4) = u->d ? u->sek * (u->bs >> 9) : 0;
        for (i = 0; i < 24; i++) z[8 + i] = (u8)u->name[i]; r->ax = ah; break;
    case 3:                                       /* auswerfen; AL = 1: nicht alles bestaetigt geschrieben */
        r->ax = ah; if (bl >= nein || !u->d) break; if (dranne()) lass(); else { r->ax = ah | 1; break; }
        i = u->da && k_->lwleeren(u->lw); if (leeren(u) || i) r->ax = ah | 1;
        u->d = 0; u->da = u->med = u->wech = u->schr = 0; k_->medium(u->lw); break;
    case 4: for (i = 0; i < nhc; i++) { z[4 * i] = hc[i].typ; z[4 * i + 1] = (u8)(hc[i].ort >> 8); z[4 * i + 2] = (u8)hc[i].ort; z[4 * i + 3] = hc[i].nports; } r->cx = (u16)nhc; break;
    case 5: break;                                /* FAT32 kann dieser Kern immer */
    case 6: n = logp < r->cx ? logp : r->cx; for (i = 0; i < n; i++) z[i] = logb[i]; r->cx = (u16)n; break;   /* Protokoll */
    }
}
static u8 art(const KGER *k) { u32 j = k->klasse & 0xFF; return (u8)(j == 0 ? T_UHCI : j == 0x10 ? T_OHCI : j == 0x20 ? T_EHCI : j == 0x30 ? T_XHCI : 0); }
static const KPASS pass[1] = { { KBUS_PCI, 0xFFFF, 0xFFFF, KP_EMULATOR, 0x0C0300, 0xFFFF00 } };
static int anmelden(void)                         /* mit dem ersten Controller: Laufwerke und INT 2Fh. 0 = ok */
{
    static KWECHSEL w; static const char nm[] = "USB-Speicher"; u32 i, n[5] = { 0, 0, 0, 0, 0 }; int l; KGER k; GERNR g;
    if (!da2f && k_->dienst2f(0xD5, api)) { k_->melde("USB: INT 2Fh AH=D5h ist belegt\n"); return 2; } da2f = 1;
    w.groesse = sizeof w; w.bereit = bereit; w.lesen = lesen; w.schreiben = schreiben; w.leeren = leeren; w.block = block; for (i = 0; nm[i]; i++) w.name[i] = nm[i];
    for (i = 0; i < nein; i++) {                  /* RDUSB.EXE rechnet mit aufeinanderfolgenden Buchstaben */
        w.g = &ein[i]; ein[i].lw = -1; l = k_->wechsel(&w, i ? (int)(erstlw + i) : wunsch);
        if (!i && wunsch >= 0 && l != wunsch) { k_->melde("USB: Laufwerk %c: nicht frei\n", 'A' + wunsch); if (l < 0) l = k_->wechsel(&w, -1); }
        if (l < 0) break;
        if (!i) erstlw = l; else if (l != (int)(erstlw + i)) break;
        ein[i].lw = l;
    }
    if (!i) { k_->melde("USB: kein Laufwerksbuchstabe frei\n"); return 3; } nein = i; bereitlw = 1;
    for (g = 0; (g = gt->naechstes(g, pass)) != 0; ) { k.groesse = sizeof k; if (!gt->lies(g, &k) && k.zustand < KZ_LAEUFT) n[art(&k)]++; }
    k_->melde("USB: Laufwerk %c-%c, Controller: %u UHCI, %u OHCI, %u EHCI, %u xHCI\n", (int)('A' + erstlw), (int)('A' + erstlw + nein - 1), n[1], n[2], n[3], n[4]); return 0;
}
static int __cdecl start(GERNR g)                 /* nur die PCI-Angaben lesen: bis zur ersten Suche bleibt der Controller, wie das BIOS ihn hinterlassen hat */
{
    HC x; KGER k; u32 i, j, b = gt->bereich(g, 0); int e; k.groesse = sizeof k; if (nhc == MAXHC || gt->lies(g, &k)) return 1;
    null(&x, sizeof x); x.g = g; x.ort = k.ort; x.bar0 = b; if (!(x.typ = art(&k))) return 2;
    if (x.typ == T_UHCI) { b = gt->bereich(g, 4); if (!(b & 1) || !(x.io = b & 0xFFFC)) return 2; }
    else { if (b & 1 || !(x.phys = b & ~15UL)) return 2; if ((b & 6) == 4 && gt->bereich(g, 1)) { k_->melde("USB: Controller %x oberhalb 4 GB, nicht erreichbar\n", k.ort); return 2; } }
    if (x.typ == T_UHCI ? k_->nimm(KN_PORT, x.io, 32, 0) : k_->nimm(KN_SPEICHER, x.phys, x.typ == T_EHCI ? 0x100UL : 0x1000UL, 0)) return 2;
    if (!bereitlw && (e = anmelden()) != 0) { if (x.typ == T_UHCI) k_->gib(KN_PORT, x.io); else k_->gib(KN_SPEICHER, x.phys); return e; }
    for (i = 0; i < nhc && hc[i].typ >= x.typ; i++) ; for (j = nhc++; j > i; j--) hc[j] = hc[j - 1]; hc[i] = x; return 0;   /* xHCI, EHCI zuerst */
}
static const KTREIBER2 leben = { sizeof(KTREIBER2), 1, 0, start, ruhe, weiter, 0, ende }; static const KGEB geb[] = { { KG_GERAETE, 1 } };
extern const KTINFO TreiberInfo; const KTINFO TreiberInfo = { sizeof(KTINFO), 1, "USB-Speicher", "RD2", 0x0200, 0, geb, 1, pass, 1, &leben };
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    k_ = k; if (!(gt = (const KGERAETE *)k->schnittstelle(KG_GERAETE, 1))) return 1;
    for (; *z; z++) if (*z == '/') {
        u8 c = (u8)(z[1] & 0xDF);
        if (c == 'U' && z[2] == ':' && z[3] >= '1' && z[3] <= '4') nein = z[3] - '0';
        if (c == 'L' && z[2] == ':' && (z[3] | 32) >= 'c' && (z[3] | 32) <= 'z') wunsch = (z[3] | 32) - 'a';
        if (c == 'D') { dbgan = 1; if ((z[2] & 0xDF) == 'S') dbgmeld = 1; }
    }
    if (dbgan) logb = (u8 *)k->hol(LOGN); return 0;
}
