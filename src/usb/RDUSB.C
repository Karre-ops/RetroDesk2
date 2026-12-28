/* RDUSB.C - DOS-Blocktreiber fuer USB-Sticks (RDUSB.SYS), 16 Bit, ab 386, GPL v2 oder spaeter (09.12.2026).
 * CONFIG.SYS: DEVICE=C:\RD2\RDUSB.SYS [/U:n] [/K]   n = Laufwerke (1..4, Vorgabe 2), /K = Controller nie anfassen
 *   (nur Test). Die Laufwerke sind Wechselmedien ohne Datentraeger, bis RDUSB.EXE (RD2-Menue "USB-Sticks suchen")
 *   ueber INT 2Fh AH=D5h die Suche anstoesst: alle Controller zuruecksetzen und neu aufzaehlen, Sticks auf die Laufwerke
 *   verteilen, DOS meldet danach "Datentraeger gewechselt". Kein staendiges Abfragen der Ports (Wunsch Micha 09.12.2026).
 * Controller: UHCI (Ports), OHCI, EHCI, xHCI (Speicherregister; oberhalb 1 MB ueber den Unreal-Modus, unter EMM386
 *   ueber INT 15h AH=87h). Hubs (USB 2), Geraete hinter EHCI-Hubs auch mit Full Speed (Split). Mass Storage Bulk-Only
 *   mit SCSI (INQUIRY, TEST UNIT READY, READ CAPACITY, READ/WRITE 10), 512-Byte-Sektoren, MBR oder ohne Partitionen,
 *   FAT12/16 (FAT32 braucht einen FAT32-Kern, z. B. den FreeDOS-Kern von RD2).
 * Alle Strukturen fuer den Controller liegen im Treiber (konventioneller Speicher), Daten laufen ueber einen
 *   4-KB-Zwischenpuffer; Scratchpad-Seiten fuer xHCI kommen aus XMS. */
#include "USB.H"

#define MAXHC  8
#define MAXDEV 10
#define MAXU   4
#define BB     4096                               /* Zwischenpuffer */
enum { T_UHCI = 1, T_OHCI, T_EHCI, T_XHCI };
enum { S_FS = 0, S_LS = 1, S_HS = 2, S_SS = 3 };
#define E_FEHL  (-1)
#define E_STALL (-2)
#define E_ZEIT  (-3)
#define E_KURZ  (-4)                              /* weniger Daten als verlangt */
#define E_SCHUTZ (-5)                             /* schreibgeschuetzt */
#define E_WEG   (-6)                              /* Speicher antwortet nicht mehr oder hat einen anderen Datentraeger */

typedef struct HC {
    BYTE typ, bus, df, nports, an;                /* df = Geraet << 3 | Funktion */
    WORD io; DWORD mm, op;                        /* UHCI Ports; sonst Speicherregister, op = Betriebsregister */
    BYTE naddr, lauf;                             /* naechste Adresse; UHCI: lief schon einmal */
    BYTE *a, *b, *c;                              /* je Typ: UHCI -, OHCI HCCA/ED-Steuer/ED-Bulk, EHCI QH, xHCI DCBAA/Befehle/Ereignisse */
    BYTE *erst; WORD ci, ei; BYTE cc, ec;        /* xHCI: Befehlsring (Index, Zyklus), Ereignisring */
    DWORD rt, db; BYTE csz, maxslot, x64;         /* xHCI: Laufzeit-, Klingelregister, Kontextgroesse 32/64 */
    BYTE comp;                                    /* EHCI: Begleit-Controller vorhanden */
    BYTE *spl; WORD nsp; DWORD spp;               /* xHCI: Scratchpad-Liste, Zahl, Seiten (XMS, 4-KB-ausgerichtet) */
} HC;
typedef struct DEV {
    BYTE frei, addr, speed, port, ttaddr, ttport, slot, tief; /* port: Port am Wurzelhub; tt*: naechster HS-Hub (Split) */
    HC *hc; struct DEV *eltern;
    WORD mps0, mpsin, mpsout; BYTE epin, epout, tin, tout;
    BYTE hub, hports, msc, cfg, ifn, resf;        /* ifn: Nummer der Schnittstelle; resf: Restangabe im CSW unbrauchbar */
    DWORD route;                                  /* xHCI */
    BYTE *ring[3]; WORD ri[3]; BYTE rc[3];        /* xHCI: Ringe EP0, Bulk ein, Bulk aus */
    BYTE *ctx;                                    /* xHCI: Ausgabekontext (konventionell) */
    DWORD ctxp;
} DEV;
typedef struct EINHEIT {                          /* Laufwerk */
    DEV *d; BYTE da, neu, lun, schr;              /* da: Stick bereit; neu: Wechsel melden; schr: beschrieben, Leeren noch nicht bestaetigt */
    DWORD sek, off;                               /* Sektoren gesamt, Partitionsanfang */
    BYTE bpb[80];                                 /* BPB ab Offset 0Bh des Bootsektors */
    char name[25];                                /* Hersteller Produkt (INQUIRY) */
    BYTE hctyp, port, grund;                      /* grund: 2 = FAT32, das DOS kann es nicht (09.12.2026) */
} EINHEIT;

static HC hc[MAXHC]; static BYTE nhc;
static DEV dev[MAXDEV];
static EINHEIT ein[MAXU]; BYTE nein = 2, erstlw; static BYTE keinhc;   /* nein, erstlw auch in USBHDR.ASM */
static BYTE v86;                                  /* 1: Speicherregister ueber INT 15h AH=87h; modus() prueft es bei jedem Aufruf */
static DWORD physbasis;                           /* physische Adresse von Offset 0 des Treibers */
static BYTE *bb;                                  /* Zwischenpuffer BB Bytes */
static BYTE *uframes;                             /* UHCI: gemeinsame Rahmenliste (es laeuft immer nur ein UHCI) */
static BYTE *uqh, *utd; static HC *ulauf;         /* UHCI: Warteschlangenkopf, TD-Vorrat (70 x 32) */
static DWORD xms; static WORD xmskb;              /* XMS fuer xHCI: Ausgabekontexte und Scratchpads (physisch) */
static EINHEIT *cu; static DWORD clba; static WORD cn;   /* Lesepuffer bb: Laufwerk, erster Sektor, Zahl (DOS liest die FAT Sektor fuer Sektor) */
static BYTE f32ok;                                /* DOS kann FAT32: INIT nach DOS-Version >= 7.10, RDUSB.EXE setzt es mit D505h */
static BYTE suchlauf, gesucht;                    /* letzte Suche: Zahl der Sticks; schon einmal gesucht (Controller gehoeren RDUSB) */
extern BYTE kopf[], anzahl, bss_ende[], stapel_ende[];
extern BYTE lwneu; extern void FAR *rhp; extern WORD treiberseg; extern void (__interrupt FAR *alt2f)(void);
extern BYTE gdt[]; extern struct { WORD l; DWORD b; } gdtr;
extern void int2f(void);

#define PHYS(p) (physbasis + (WORD)(BYTE *)(p))
#define W32(p, o) (*(volatile DWORD *)((BYTE *)(p) + (o)))

/* ---- Fehlersuche: /D schreibt die ersten 8 KB Meldungen in einen Puffer (/DS zusaetzlich auf COM1 3F8h), den
 * USBLOG.COM (INT 2Fh AX=D506h) ausgibt; jede Zeile beginnt mit dem BIOS-Takt (18,2 je Sekunde, hex) ---- */
static BYTE dbgan; static BYTE *logb; static WORD logp;
#define LOGN 8192                                 /* die ersten 8 KB (Suche, erste Zugriffe), danach nur noch COM1 */
static BYTE dbgser;                               /* /DS: auch auf COM1 (bremst: jedes Zeichen wartet auf den UART) */
static void dz(char c) { WORD i; if (dbgser) { for (i = 0; i < 2000 && !(inb(0x3FD) & 0x20); i++) ; outb(0x3F8, c); } if (logb && logp < LOGN) logb[logp++] = c; }
static WORD takt(void) { return *(WORD volatile FAR *)MK_FP(0x40, 0x6C); }
static void hex(DWORD v, BYTE n) { while (n--) { BYTE z = (BYTE)(v >> (4 * n)) & 15; dz((char)(z < 10 ? '0' + z : 'A' + z - 10)); } }
static void dbg(const char *t, DWORD v)
{

    if (!dbgan) return;
    hex(takt(), 4); dz(' '); while (*t) dz(*t++); dz(' ');
    hex(v, 8); dz('\r'); dz('\n');
}

/* ---- Speicherregister ---- */
static BYTE gdt87[48];
void int1587(void *g, WORD n);
#pragma aux int1587 = "push es" "push ds" "pop es" "mov ah,87h" "int 15h" "pop es" parm [si] [cx] modify [ax]
static void mov87(DWORD q, DWORD z, WORD worte)  /* INT 15h AH=87h (EMM386, V86) */
{
    BYTE *g = gdt87; WORD i;
    for (i = 0; i < 48; i++) g[i] = 0;
    g[0x10] = g[0x18] = 0xFF; g[0x11] = g[0x19] = 0xFF;
    g[0x12] = (BYTE)q; g[0x13] = (BYTE)(q >> 8); g[0x14] = (BYTE)(q >> 16); g[0x15] = 0x93; g[0x17] = (BYTE)(q >> 24);
    g[0x1A] = (BYTE)z; g[0x1B] = (BYTE)(z >> 8); g[0x1C] = (BYTE)(z >> 16); g[0x1D] = 0x93; g[0x1F] = (BYTE)(z >> 24);
    int1587(g, worte);
}
/* ---- A20: Register oberhalb 1 MB (Bit 20 der Adresse) gehen mit gesperrtem A20 ins Leere (FFFFFFFF). Unter RD2
 * ist A20 beim Aufruf oft aus (Micha 09.12.2026: OHCI las nur FFFFFFFF, USBSCAN unter DOS ging). Der Treiber
 * schaltet A20 fuer die Dauer eines Aufrufs selbst ein (XMS lokal, sonst Port 92h, sonst Tastaturcontroller) und
 * stellt den alten Zustand danach wieder her. Unter V86 (INT 15h AH=87h) kuemmert sich das BIOS darum. */
static void udelay(WORD us);
BYTE a20xda(void);
#pragma aux a20xda = "mov ax,4300h" "int 2Fh" value [al] modify [ax]
void FAR *a20xein(void);
#pragma aux a20xein = "mov ax,4310h" "int 2Fh" value [es bx] modify [ax]
WORD a20xruf(WORD ax, void FAR *e);
#pragma aux a20xruf = "push bp" "push es" "push bx" "mov bp,sp" "call dword ptr ss:[bp]" "add sp,4" "pop bp" parm [ax] [es bx] value [ax] modify [bx cx dx si di]
static void FAR *a20x; static BYTE a20n, a20p92, a20gefragt, a20log;
static BYTE a20an(void)                           /* 0000:04F0 und FFFF:0500 dieselbe Stelle? Dann ist A20 aus */
{
    BYTE volatile FAR *lo = (BYTE volatile FAR *)MK_FP(0, 0x4F0);
    BYTE volatile FAR *hi = (BYTE volatile FAR *)MK_FP(0xFFFF, 0x500);
    BYTE a = *lo, e;
    if (*hi != a) return 1;
    *lo = (BYTE)~a; e = (BYTE)(*hi != *lo); *lo = a;
    return e;
}
static void kbcwarte(void) { WORD i; for (i = 0; i < 20000 && (inb(0x64) & 2); i++) ; }
static void a20ein(void)
{
    WORD i;
    if (v86 || a20an()) return;
    if (!a20gefragt) { a20gefragt = 1; if (a20xda() == 0x80) a20x = a20xein(); }
    if (a20x && a20xruf(0x0500, a20x) == 1) a20n++;                       /* XMS: lokal einschalten (zaehlt) */
    for (i = 0; i < 100 && !a20an(); i++) udelay(10);
    if (!a20an()) { BYTE b = inb(0x92); if (b != 0xFF) { outb(0x92, (BYTE)((b | 2) & ~1)); a20p92 = 1; for (i = 0; i < 100 && !a20an(); i++) udelay(10); } }
    if (!a20an()) { kbcwarte(); outb(0x64, 0xD1); kbcwarte(); outb(0x60, 0xDF); kbcwarte(); for (i = 0; i < 100 && !a20an(); i++) udelay(100); }
    if (a20log < 8) { a20log++; dbg("A20 war aus, jetzt XMS/92h/an", ((DWORD)a20n << 16) | ((WORD)a20p92 << 8) | a20an()); }
}
static void a20zu(void)                           /* alten Zustand wiederherstellen (der Tastaturcontroller-Weg bleibt an) */
{
    if (a20p92) { outb(0x92, (BYTE)(inb(0x92) & ~3)); a20p92 = 0; }
    while (a20n) { a20xruf(0x0600, a20x); a20n--; }
}
static DWORD rd(DWORD a)
{
    DWORD v;
    if (!v86) { v = fsrd(a); if (v == 0xFFFFFFFFUL) { if (!a20an()) a20ein(); else unreal(); v = fsrd(a); } return v; }   /* A20 oder die FS-Grenze kann zwischendurch wegfallen */
    mov87(a, PHYS(&v), 2); return v;
}
static void wr(DWORD a, DWORD v)
{
    if (!v86) { if (!a20an()) a20ein(); fswr(a, v); return; }
    mov87(PHYS(&v), a, 2);
}
static DWORD rdh(struct HC *h, WORD o);
#define RD(h, o)    rdh((h), (o))
#define WR(h, o, v) wr((h)->op + (o), (DWORD)(v))

/* ---- Zeit: Port 61h Bit 4 wechselt alle 15,085 us (AT-Auffrischung). In QEMU kippt es bei jedem Lesen, aus 5 s
 * wurden 35 ms: eichen() vergleicht bei INIT mit dem BIOS-Takt, zf = Faktor (echte Rechner: 1) (16.12.2026) ---- */
static WORD zf = 1; static BYTE p61steht;         /* Bit 4 kippt nicht: 64 Abfragen gelten als 15 us (je ab 0,25 us), eichen() gleicht schnellere aus */
static void udelay(WORD us)
{
    DWORD n = (DWORD)(us / 15 + 1) * zf; BYTE a = inb(0x61) & 0x10, b; WORD k = 0;
    while (n) {
        b = inb(0x61) & 0x10; k++;
        if (b == a && k < (p61steht ? 64 : 4000)) continue;
        if (b == a) p61steht = 1;
        a = b; n--; k = 0;
    }
}
static void mdelay(WORD ms) { while (ms--) udelay(1000); }

/* ---- Speicher fuer den Controller: physisch ausgerichtet, genullt ---- */
/* Freie Bereiche: Code fuer Controller-Typen, die es nicht gibt, der INIT-Code (erst nach INIT) und der Platz
 * hinter dem BSS; Luecken durch die Ausrichtung werden wieder frei (10.12.2026, Speicher sparen). Ein Block
 * ueberquert nie eine 64-KB-Grenze (xHCI). Resident bleibt alles bis zum hoechsten belegten Byte. */
#define RN 12
static WORD ra[RN], re_[RN]; static BYTE rn; static BYTE *hoch;
static void frei(WORD a, WORD e)                  /* Bereich freigeben; anliegende Bereiche verschmelzen */
{
    BYTE i;
    if (e <= a) return;
    for (i = 0; i < rn; i++)
        if (re_[i] == a) { a = ra[i]; break; }    /* links anliegend */
        else if (ra[i] == e) { e = re_[i]; break; }
    if (i < rn) { ra[i] = ra[--rn]; re_[i] = re_[rn]; frei(a, e); return; }
    if (rn < RN) { ra[rn] = a; re_[rn] = e; rn++; }
}
static void *dalloc(WORD n, WORD ausr)            /* der Block, der am weitesten unten endet: der residente Teil bleibt klein */
{
    BYTE i, b = 0xFF; WORD br = 0xFFFF, r, a;
    for (i = 0; i < rn; i++) {
        DWORD p = PHYS((BYTE *)ra[i]); WORD w = (WORD)((ausr - (p & (ausr - 1))) & (ausr - 1));
        if ((WORD)((p + w) & 0xFFFF) + (DWORD)n > 0x10000UL) w = (WORD)(0x10000UL - (p & 0xFFFF));   /* 64-KB-Grenze */
        r = ra[i] + w;
        if (r < ra[i] || r > re_[i] || re_[i] - r < n || r >= br) continue;
        br = r; b = i;
    }
    if (b == 0xFF) return 0;
    a = ra[b]; r = br; ra[b] = r + n;
    if (ra[b] >= re_[b]) { ra[b] = ra[--rn]; re_[b] = re_[rn]; }
    frei(a, r);
    if ((BYTE *)(r + n) > hoch) hoch = (BYTE *)(r + n);
    nfill((BYTE *)r, 0, n); return (BYTE *)r;
}

/* ---- PCI (Mechanismus 1) ---- */
static DWORD pcird(BYTE b, BYTE df, BYTE r) { outl(0xCF8, 0x80000000UL | ((DWORD)b << 16) | ((DWORD)df << 8) | (r & 0xFC)); return inl(0xCFC); }
static void pciwr(BYTE b, BYTE df, BYTE r, DWORD v) { outl(0xCF8, 0x80000000UL | ((DWORD)b << 16) | ((DWORD)df << 8) | (r & 0xFC)); outl(0xCFC, v); }
static void pcicmd(HC *h) { DWORD c = pcird(h->bus, h->df, 4); pciwr(h->bus, h->df, 4, c | 6); }   /* Speicher/IO und Busmaster an */
static BYTE pcilog;
static DWORD rdh(HC *h, WORD o)                   /* FFFFFFFF: hat jemand (BIOS im SMM, Micha 09.12.2026) den Controller auf dem PCI-Bus abgeschaltet? */
{
    DWORD v = rd(h->op + o), c, b; BYTE p, i;
    if (v != 0xFFFFFFFFUL || h->typ == T_UHCI) return v;
    c = pcird(h->bus, h->df, 4); b = pcird(h->bus, h->df, 0x10) & ~0xFUL;
    for (p = (BYTE)pcird(h->bus, h->df, 0x34), i = 0; p >= 0x40 && i < 16 && (BYTE)pcird(h->bus, h->df, p) != 1; i++) p = (BYTE)(pcird(h->bus, h->df, p) >> 8);
    if (p < 0x40 || i >= 16) p = 0;
    if (pcilog < 6) { pcilog++; dbg("PCI weg? Kennung", pcird(h->bus, h->df, 0)); dbg("PCI weg? Befehl", c); dbg("PCI weg? BAR0", b); if (p) dbg("PCI weg? PMCSR", pcird(h->bus, h->df, p + 4)); }
    if (p && (pcird(h->bus, h->df, p + 4) & 3)) { pciwr(h->bus, h->df, p + 4, pcird(h->bus, h->df, p + 4) & ~3UL); mdelay(10); }   /* D3 -> D0 */
    if (b != (h->mm & ~0xFUL)) pciwr(h->bus, h->df, 0x10, h->mm);
    if ((c & 6) != 6) pcicmd(h);
    return rd(h->op + o);
}

#pragma code_seg("U_TEXT", "TYP")
/* ======================================================================== UHCI */
/* TD: Link, Status (Bit 23 aktiv, 22 Stall, 21-17 Fehler, 26 LS, 29 SPD, 10:0 Laenge-1), Token, Puffer */
#define U_AKTIV 0x00800000UL
static void ustart(HC *h)                         /* diesen UHCI laufen lassen, den vorigen anhalten */
{
    WORD io;
    if (ulauf == h) return;
    if (ulauf) { io = ulauf->io; outw(io, inw(io) & ~1); udelay(2000); }
    io = h->io;
    outl(io + 8, PHYS(uframes)); outw(io + 6, 0);
    if (h->lauf) { outw(io, 0x10); mdelay(20); outw(io, 0); udelay(100); }   /* Geraete schlafen: Resume (FGR) */
    outw(io + 2, 0xFFFF); outw(io, 0xC1);         /* MAXP 64, CF, RS */
    h->lauf = 1; ulauf = h;
}
static int uinit(HC *h)
{
    WORD io = h->io, i;
    pciwr(h->bus, h->df, 0xC0, (pcird(h->bus, h->df, 0xC0) & 0xFFFF0000UL) | 0x8F00);   /* LEGSUP: SMI aus, BIOS-Emulation aus */
    outw(io + 4, 0); outw(io, 4); mdelay(50); outw(io, 0); udelay(100);   /* GRESET */
    outw(io, 2); for (i = 0; i < 100 && (inw(io) & 2); i++) udelay(100); /* HCRESET */
    if (inw(io) & 2) return 0;
    if (ulauf == h) ulauf = 0;
    h->lauf = 0; h->nports = 2;
    for (i = 2; i < 8 && (inw(io + 0x10 + 2 * i) & 0x80) && inw(io + 0x10 + 2 * i) != 0xFFFF; i++) h->nports++;   /* Bit 7 ist bei Ports immer 1 */
    ustart(h);
    return 1;
}
static BYTE uconn(HC *h, BYTE p) { return (BYTE)(inw(h->io + 0x10 + 2 * p) & 1); }
static int ureset(HC *h, BYTE p)
{
    WORD r = h->io + 0x10 + 2 * p, i;
    ustart(h);
    outw(r, 0x0200); mdelay(50); outw(r, 0); udelay(50);
    for (i = 0; i < 10; i++) { outw(r, 0x000E); mdelay(10); if (inw(r) & 4) break; }   /* PE setzen, CSC/PEC loeschen */
    if (!(inw(r) & 4)) return E_FEHL;
    return (inw(r) & 0x100) ? S_LS : S_FS;
}
static BYTE upid(BYTE pid) { return pid == 2 ? 0x2D : pid ? 0x69 : 0xE1; }   /* 0 OUT, 1 IN, 2 SETUP */
/* n TDs ab utd ausfuehren; liefert Bytes der Datenpakete (ohne SETUP) oder Fehler; *tog = Toggle danach */
#define UKURZ(s2, t2) ((t2 & 0xFF) == 0x69 && ((s2 + 1) & 0x7FF) < (((t2 >> 21) + 1) & 0x7FF))
static int ulauf_(HC *h, WORD n)
{
    WORD i, ms; DWORD s2, t2; BYTE fertig = 0; int b = 0;
    ustart(h);
    W32(uqh, 4) = PHYS(utd);
    for (ms = 0; ms < 5000 && !fertig; ms++) {
        fertig = 1;
        for (i = 0; i < n; i++) {
            s2 = W32(utd + 32 * i, 4); t2 = W32(utd + 32 * i, 8);
            if (s2 & U_AKTIV) { fertig = 0; break; }
            if ((s2 & 0x7E0000UL) || UKURZ(s2, t2)) break;   /* Fehler oder Kurzpaket: Schlange steht */
        }
        if (!fertig) udelay(1000);
    }
    W32(uqh, 4) = 1;
    udelay(1000);                                 /* laufenden Rahmen abwarten */
    for (i = 0; i < n; i++) {
        s2 = W32(utd + 32 * i, 4); t2 = W32(utd + 32 * i, 8);
        if (s2 & U_AKTIV) return E_ZEIT;
        if (s2 & 0x400000UL) return E_STALL;
        if (s2 & 0x3E0000UL) return E_FEHL;
        if ((t2 & 0xFF) != 0x2D) b += (WORD)((s2 + 1) & 0x7FF);
        if (UKURZ(s2, t2)) break;
    }
    return b;
}
static void utd_(WORD i, DEV *d, BYTE ep, BYTE pid, BYTE tog, DWORD buf, WORD len, BYTE letzt)
{
    BYTE *t = utd + 32 * i;
    W32(t, 0) = letzt ? 1 : (PHYS(t + 32) | 4);
    W32(t, 4) = U_AKTIV | (3UL << 27) | (d->speed == S_LS ? 0x04000000UL : 0) | (pid == 1 ? 0x20000000UL : 0);
    W32(t, 8) = ((DWORD)((len - 1) & 0x7FF) << 21) | ((DWORD)tog << 19) | ((DWORD)ep << 15) | ((DWORD)d->addr << 8) | upid(pid);
    W32(t, 12) = len ? buf : 0;
}
static int uctrl(DEV *d, BYTE *setup, BYTE *data, WORD len)
{
    WORD n = 0, mp = d->mps0, k; BYTE in = setup[0] & 0x80, tog = 1; int r;
    utd_(n++, d, 0, 2, 0, PHYS(setup), 8, 0);
    for (k = 0; k < len; k += mp) { utd_(n++, d, 0, in ? 1 : 0, tog, PHYS(data + k), len - k < mp ? len - k : mp, 0); tog ^= 1; }
    utd_(n, d, 0, in ? 0 : 1, 1, 0, 0, 1); n++;
    r = ulauf_(d->hc, n);
    if (r >= 0 && in && r < (int)len) {           /* kurze Daten: Statusphase eigens */
        utd_(0, d, 0, 0, 1, 0, 0, 1); if (ulauf_(d->hc, 1) < 0) return E_FEHL;
    }
    return r;
}
static int ubulk(DEV *d, BYTE in, BYTE *buf, WORD len)
{
    WORD n = 0, mp = in ? d->mpsin : d->mpsout, k, p; BYTE *tg = in ? &d->tin : &d->tout, ep = in ? d->epin : d->epout; int r;
    if (len > 64U * mp) len = 64U * mp;           /* hoechstens 64 TDs je Lauf (Aufrufer teilt) */
    for (k = 0; k < len || !n; k += mp) { utd_(n, d, ep, in, (BYTE)((*tg + n) & 1), PHYS(buf + k), len - k < mp ? len - k : mp, (WORD)(k + mp >= len)); n++; if (!len) break; }
    r = ulauf_(d->hc, n);
    if (r >= 0) { p = r == (int)len ? n : r / mp + 1; *tg = (BYTE)((*tg + p) & 1); }   /* Pakete gezaehlt, Kurzpaket zaehlt mit */
    return r;
}

static void ubelegen(void)                        /* UHCI: Rahmenliste (4 KB ausgerichtet), Warteschlangenkopf */
{
    WORD i;
    uframes = dalloc(4096, 4096); uqh = dalloc(16, 16);
    if (uframes && uqh) { W32(uqh, 0) = 1; W32(uqh, 4) = 1; for (i = 0; i < 1024; i++) W32(uframes, 4 * i) = PHYS(uqh) | 2; }
}
#pragma code_seg("O_TEXT", "TYP")
/* ======================================================================== OHCI */
/* a = HCCA (256), b = ED Steuerung, c = ED Bulk; TDs aus utd (16 Byte je TD, hier 32 Abstand) */
#define O_CTRL 0x04
#define O_CMD  0x08
#define O_RH(p) (0x54 + 4 * (p))
static int oinit(HC *h)
{
    DWORD fi; WORD i;
    h->op = h->mm;
    dbg("OHCI Revision/Control", (RD(h, 0) << 16) | (RD(h, O_CTRL) & 0xFFFF));
    if (RD(h, 0) & 0x100) dbg("OHCI HceControl (Emulation)", RD(h, 0x100));
    if (RD(h, O_CTRL) & 0x100) {                  /* SMM-Treiber (BIOS): Besitz anfordern */
        WR(h, O_CMD, 8); for (i = 0; i < 1000 && (RD(h, O_CTRL) & 0x100); i++) mdelay(1);
        dbg("OHCI BIOS-Uebergabe ms (1000 = nicht abgegeben)", i);
    }
    fi = RD(h, 0x34) & 0x3FFF; if (fi < 11000 || fi > 13000) fi = 11999;
    WR(h, 0x14, 0xC000007FUL);                    /* Interrupts aus */
    WR(h, O_CTRL, 0); mdelay(50);                 /* USBRESET */
    WR(h, O_CMD, 1); for (i = 0; i < 100 && (RD(h, O_CMD) & 1); i++) udelay(10);
    if (RD(h, O_CMD) & 1) return 0;
    if (!h->c) return 0;
    W32(h->b, 0) = W32(h->c, 0) = 0x4000;         /* uebersprungen, bis ein Lauf es braucht */
    WR(h, 0x34, fi | ((((6UL * (fi - 210)) / 7) & 0x7FFF) << 16) | 0x80000000UL);
    WR(h, 0x40, fi * 9 / 10); WR(h, 0x44, 0x628);
    WR(h, 0x18, PHYS(h->a)); WR(h, 0x20, PHYS(h->b)); WR(h, 0x28, PHYS(h->c));
    WR(h, 0x24, 0); WR(h, 0x2C, 0);
    WR(h, O_CTRL, 0x80 | 0x30 | 3);               /* OPERATIONAL, CLE, BLE, CBSR 4:1 */
    h->nports = (BYTE)(RD(h, 0x48) & 0xFF); if (h->nports > 15) h->nports = 15;
    WR(h, 0x50, 0x10000);                         /* LPSC: alle Ports mit Strom */
    for (i = 0; i < h->nports; i++) WR(h, O_RH(i), 0x100);   /* PPS je Port */
    mdelay((WORD)((RD(h, 0x48) >> 24) * 2) + 20);
    return 1;
}
static BYTE oconn(HC *h, BYTE p) { return (BYTE)(RD(h, O_RH(p)) & 1); }
static int oreset(HC *h, BYTE p)
{
    WORD i; DWORD s;
    WR(h, O_RH(p), 0x10);
    for (i = 0; i < 100 && !(RD(h, O_RH(p)) & 0x100000UL); i++) mdelay(1);
    WR(h, O_RH(p), 0x1F0000UL); mdelay(10);
    s = RD(h, O_RH(p));
    if (!(s & 2)) return E_FEHL;
    return (s & 0x200) ? S_LS : S_FS;
}
static WORD otl[4];
static void otd(WORD i, BYTE dp, BYTE t, DWORD buf, WORD len)   /* dp 0 SETUP, 1 OUT, 2 IN; t 0 = Carry, 2/3 DATA0/1 */
{
    BYTE *td = utd + 32 * i;
    W32(td, 0) = 0xF0000000UL | (7UL << 21) | ((DWORD)t << 24) | ((DWORD)dp << 19) | (dp == 2 ? 0x40000UL : 0);
    W32(td, 4) = len ? buf : 0; W32(td, 8) = PHYS(td + 32); W32(td, 12) = len ? buf + len - 1 : 0;
    otl[i] = len;
}
/* n TDs ab utd ueber das ED ed (Steuer- oder Bulkliste); liefert Bytes der Datenphase oder Fehler */
static int olauf(DEV *d, BYTE *ed, BYTE ep, WORD mp, WORD n, BYTE *tog, BYTE liste)
{
    HC *h = d->hc; WORD i, ms; DWORD hp; int b = 0; BYTE *tail = utd + 32 * n;
    nfill(tail, 0, 16);
    W32(ed, 0) = 0x4000UL | d->addr | ((DWORD)ep << 7) | (d->speed == S_LS ? 0x2000UL : 0) | ((DWORD)mp << 16);
    W32(ed, 4) = PHYS(tail); W32(ed, 8) = PHYS(utd) | (tog && *tog ? 2 : 0); W32(ed, 12) = 0;
    W32(ed, 0) &= ~0x4000UL;
    {   DWORD c = RD(h, O_CTRL), hh = RD(h, liste == 2 ? 0x20 : 0x28);   /* hat jemand (BIOS im SMM) den Controller umgestellt? */
        if (RD(h, 0x18) != PHYS(h->a) || (BYTE)c != 0xB3 || hh != PHYS(ed)) {
            dbg("OHCI umgestellt! Control", c); dbg("OHCI umgestellt! HCCA", RD(h, 0x18)); dbg("OHCI umgestellt! Liste", hh);
            WR(h, 0x18, PHYS(h->a)); WR(h, liste == 2 ? 0x20 : 0x28, PHYS(ed)); WR(h, O_CTRL, 0x80 | 0x30 | 3);
        } }
    WR(h, O_CMD, liste);                          /* CLF 2 / BLF 4 */
    for (ms = 0; ms < 5000; ms++) {
        hp = W32(ed, 8);
        if ((hp & ~0xFUL) == PHYS(tail) || (hp & 1)) break;
        udelay(ms < 20 ? 100 : 1000);
    }
    W32(ed, 0) |= 0x4000UL;                       /* ueberspringen, dann einen Rahmenwechsel (SOF) abwarten statt fest 1 ms */
    { WORD fn = (WORD)RD(h, 0x3C); for (i = 0; i < 25 && (WORD)RD(h, 0x3C) == fn; i++) udelay(50); }
    hp = W32(ed, 8);
    if (ms >= 300 || (hp & 1)) dbg("OHCI Lauf ms/Halt/CC", ((DWORD)ms << 16) | ((hp & 1) << 8) | (W32(utd, 0) >> 28) | ((W32(utd + 32 * (n - 1), 0) >> 28) << 4));
    if (tog) *tog = (BYTE)((hp >> 1) & 1);
    W32(ed, 8) = 0; W32(ed, 4) = 0;               /* leer, Halt aufgehoben */
    for (i = 0; i < n; i++) {
        BYTE *td = utd + 32 * i; DWORD c = W32(td, 0) >> 28, cbp = W32(td, 4);
        if (c >= 0xE) return (hp & 1) ? E_FEHL : E_ZEIT;
        if (c == 4) return E_STALL;
        if (c != 0 && c != 9) return E_FEHL;      /* 9 = Daten kuerzer */
        if (((W32(td, 0) >> 19) & 3) != 0) b += cbp ? (WORD)(cbp - (W32(td, 12) + 1 - otl[i])) : otl[i];
        if (cbp) break;                           /* Kurzpaket */
    }
    return b;
}
static int octrl(DEV *d, BYTE *setup, BYTE *data, WORD len)
{
    WORD n = 0; BYTE in = setup[0] & 0x80;
    otd(n++, 0, 2, PHYS(setup), 8);
    if (len) otd(n++, in ? 2 : 1, 3, PHYS(data), len);
    otd(n++, in ? 1 : 2, 3, 0, 0);
    return olauf(d, d->hc->b, 0, d->mps0, n, 0, 2);
}
static int obulk(DEV *d, BYTE in, BYTE *buf, WORD len)
{
    otd(0, in ? 2 : 1, 0, PHYS(buf), len);
    return olauf(d, d->hc->c, in ? d->epin : d->epout, in ? d->mpsin : d->mpsout, 1, in ? &d->tin : &d->tout, 4);
}

#pragma code_seg("E_TEXT", "TYP")
/* ======================================================================== EHCI */
/* a = QH (Kopf der asynchronen Liste, 96 Byte), qTDs aus utd (64 Byte je qTD wegen 64-Bit-Format) */
#define E_PS(p) (0x44 + 4 * (p))
static void ehandoff(HC *h)
{
    BYTE e = (BYTE)(rd(h->mm + 8) >> 8); WORD i, n = 0;
    while (e >= 0x40 && n++ < 16) {
        DWORD c = pcird(h->bus, h->df, e);
        if ((c & 0xFF) == 1) {                    /* USBLEGSUP */
            pciwr(h->bus, h->df, e, c | 0x01000000UL);
            for (i = 0; i < 1000 && (pcird(h->bus, h->df, e) & 0x10000UL); i++) mdelay(1);
            pciwr(h->bus, h->df, e, (pcird(h->bus, h->df, e) & ~0x10000UL) | 0x01000000UL);
            pciwr(h->bus, h->df, e + 4, 0);       /* SMIs aus */
        }
        e = (BYTE)(c >> 8);
    }
}
static int einit(HC *h)
{
    WORD i;
    dbg("EHCI init", h->mm);
    h->op = h->mm + (rd(h->mm) & 0xFF);
    h->x64 = (BYTE)(rd(h->mm + 8) & 1);
    h->comp = (BYTE)((rd(h->mm + 4) >> 12) & 0xF) != 0;
    ehandoff(h);
    WR(h, 0, RD(h, 0) & ~1UL); for (i = 0; i < 100 && !(RD(h, 4) & 0x1000); i++) udelay(200);
    WR(h, 0, 2); for (i = 0; i < 500 && (RD(h, 0) & 2); i++) udelay(200);
    if (RD(h, 0) & 2) return 0;
    if (!h->a) return 0;
    W32(h->a, 0) = PHYS(h->a) | 2; W32(h->a, 4) = 0x8000; W32(h->a, 16) = W32(h->a, 20) = 1;   /* sich selbst, H=1, leer */
    if (h->x64) WR(h, 0x10, 0);
    WR(h, 8, 0); WR(h, 0x18, PHYS(h->a));
    WR(h, 0, 0x080001UL);                         /* RS, ITC 8 */
    WR(h, 0x40, 1); mdelay(5);                    /* CONFIGFLAG: Ports zu EHCI */
    h->nports = (BYTE)(rd(h->mm + 4) & 0xF);
    if (rd(h->mm + 4) & 0x10) { for (i = 0; i < h->nports; i++) WR(h, E_PS(i), 0x1000); mdelay(20); }   /* PP */
    return 1;
}
#define E_PSW(h, p, v) WR(h, E_PS(p), ((v) & ~0x2AUL))   /* Aenderungsbits nicht versehentlich loeschen */
static BYTE econn(HC *h, BYTE p) { DWORD s = RD(h, E_PS(p)); return (BYTE)((s & 1) && !(s & 0x2000)); }
static int ereset(HC *h, BYTE p)                  /* -4: Geraet gehoert dem Begleit-Controller (LS/FS) */
{
    DWORD s = RD(h, E_PS(p)); WORD i;
    dbg("EHCI Port", s);
    if (((s >> 10) & 3) == 1) { E_PSW(h, p, s | 0x2000); return -4; }   /* K-Zustand: Low Speed */
    E_PSW(h, p, (s & ~4UL) | 0x100); mdelay(50);
    E_PSW(h, p, RD(h, E_PS(p)) & ~0x100UL);
    for (i = 0; i < 20 && (RD(h, E_PS(p)) & 0x100); i++) mdelay(1);
    mdelay(5); s = RD(h, E_PS(p));
    dbg("EHCI nach Reset", s);
    WR(h, E_PS(p), s);                            /* Aenderungsbits loeschen, PE bleibt 1 */
    if (s & 4) return S_HS;
    E_PSW(h, p, s | 0x2000); return -4;           /* Full Speed: an den Begleiter */
}
static void eqtd(WORD i, BYTE pid, BYTE tog, DWORD buf, WORD len, BYTE letzt)
{
    BYTE *q = utd + 64 * i; WORD k;
    nfill(q, 0, 64);
    W32(q, 0) = letzt ? 1 : PHYS(q + 64); W32(q, 4) = 1;
    W32(q, 8) = ((DWORD)tog << 31) | ((DWORD)len << 16) | (3UL << 10) | ((DWORD)pid << 8) | 0x80;
    for (k = 0; k < 5; k++) W32(q, 12 + 4 * k) = k ? ((buf & ~0xFFFUL) + 0x1000UL * k) : buf;
    otl[i] = len;
}
static int elauf(DEV *d, BYTE ep, WORD mp, WORD n)
{
    HC *h = d->hc; BYTE *qh = h->a; WORD i, ms; DWORD t; int b = 0;
    W32(qh, 4) = 0x8000UL | 0x4000UL | d->addr | ((DWORD)ep << 8) | ((DWORD)mp << 16) |
                 ((DWORD)(d->speed == S_HS ? 2 : d->speed == S_LS ? 1 : 0) << 12) | (d->speed != S_HS && !ep ? 0x08000000UL : 0);
    W32(qh, 8) = 0x40000000UL | ((DWORD)d->ttport << 23) | ((DWORD)d->ttaddr << 16);
    W32(qh, 12) = 0; W32(qh, 16) = PHYS(utd); W32(qh, 20) = 1; W32(qh, 24) = 0;
    for (i = 28; i < 96; i += 4) W32(qh, i) = 0;
    WR(h, 0, RD(h, 0) | 0x20);                    /* ASE */
    for (ms = 0; ms < 5000; ms++) {
        for (i = 0; i < n; i++) { t = W32(utd + 64 * i, 8); if (t & 0x80) break; if (t & 0x40) { i = n + 1; break; } }   /* bis alle fertig oder Halt */
        if (i >= n) break;
        udelay(ms < 20 ? 100 : 1000);
    }
    WR(h, 0, RD(h, 0) & ~0x20UL);
    for (i = 0; i < 100 && (RD(h, 4) & 0x8000); i++) udelay(100);
    for (i = 0; i < n; i++) {
        t = W32(utd + 64 * i, 8);
        dbg("EHCI qTD", t);
        if (t & 0x80) return E_ZEIT;
        if (t & 0x40) return (t & 0x38) ? E_FEHL : E_STALL;
        if (((t >> 8) & 3) != 2) b += otl[i] - (WORD)((t >> 16) & 0x7FFF);
        if ((t >> 16) & 0x7FFF) break;            /* kurz */
    }
    return b;
}
static int ectrl(DEV *d, BYTE *setup, BYTE *data, WORD len)
{
    WORD n = 0; BYTE in = setup[0] & 0x80; int r;
    eqtd(n++, 2, 0, PHYS(setup), 8, 0);   /* nach kurzen Daten nimmt der Controller den naechsten qTD (Status) */
    if (len) eqtd(n++, in ? 1 : 0, 1, PHYS(data), len, 0);
    eqtd(n, in ? 0 : 1, 1, 0, 0, 1); n++;
    r = elauf(d, 0, d->mps0, n);
    return r;
}
static int ebulk(DEV *d, BYTE in, BYTE *buf, WORD len)
{
    WORD mp = in ? d->mpsin : d->mpsout; BYTE *tg = in ? &d->tin : &d->tout; int r;
    eqtd(0, in ? 1 : 0, *tg, PHYS(buf), len, 1);
    r = elauf(d, in ? d->epin : d->epout, mp, 1);
    if (r >= 0) *tg = (BYTE)((*tg + (r == (int)len ? (len + mp - 1) / mp + (len == 0) : r / mp + 1)) & 1);
    return r;
}

#pragma code_seg("X_TEXT", "TYP")
/* ======================================================================== xHCI */
/* a = DCBAA, b = Befehlsring (16 TRBs), c = Ereignisring (32 TRBs), erst; Ringe der Geraete 8 TRBs (letzter = Link) */
static BYTE *xin;                                 /* Eingabekontext (gemeinsam, 33 x 64 Byte) */
#define XPS(p) (0x400 + 0x10 * (p))
static DWORD xput(BYTE *ring, WORD n, WORD *ix, BYTE *cy, DWORD p0, DWORD p1, DWORD st, DWORD ctl)   /* liefert die Adresse des TRB */
{
    BYTE *t = ring + 16 * *ix; DWORD adr = PHYS(t);
    W32(t, 0) = p0; W32(t, 4) = p1; W32(t, 8) = st; W32(t, 12) = ctl | *cy;
    if (++*ix == n - 1) {                         /* Link zurueck an den Anfang, Zyklus wechseln */
        t = ring + 16 * (n - 1); W32(t, 0) = PHYS(ring); W32(t, 4) = 0; W32(t, 8) = 0; W32(t, 12) = (6UL << 10) | 2 | *cy;
        *ix = 0; *cy ^= 1;
    }
    return adr;
}
/* naechstes Ereignis des Typs (32 Transfer, 33 Befehl): Code. Verspaetete Ereignisse anderer Endpunkte und TRBs (trb, 0 = jeder) verwerfen */
static int xwarte(HC *h, BYTE typ, BYTE slot, BYTE dci, DWORD trb, DWORD *st)
{
    WORD ms = 0, k = 0;
    while (ms < 5000) {
        BYTE *e = h->c + 16 * h->ei; DWORD ctl = W32(e, 12), s = W32(e, 8), a = W32(e, 0);
        if ((BYTE)(ctl & 1) != h->ec) { udelay(100); if (++k == 10) { k = 0; ms++; } continue; }
        if (++h->ei == 32) { h->ei = 0; h->ec ^= 1; }
        wr(h->rt + 0x38, PHYS(h->c + 16 * h->ei) | 8); wr(h->rt + 0x3C, 0);   /* ERDP, EHB loeschen */
        if ((BYTE)((ctl >> 10) & 63) == typ && (!trb || !a || a == trb) && (typ == 33 || ((BYTE)(ctl >> 24) == slot && ((BYTE)(ctl >> 16) & 31) == dci))) { if (st) *st = s; return (int)(s >> 24) | (typ == 33 ? (int)((ctl >> 24) << 8) : 0); }
    }
    return E_ZEIT;
}
static int xbef(HC *h, DWORD p0, DWORD ctl)       /* Befehl; liefert Code | Slot << 8 */
{
    DWORD t = xput(h->b, 16, &h->ci, &h->cc, p0, 0, 0, ctl);
    wr(h->db, 0);
    return xwarte(h, 33, 0, 0, t, 0);
}
static void xhandoff(HC *h)
{
    DWORD o = (rd(h->mm + 0x10) >> 16) << 2, v; WORD i, n = 0;
    while (o && n++ < 32) {
        v = rd(h->mm + o);
        if ((v & 0xFF) == 1) {
            wr(h->mm + o, v | 0x01000000UL);
            for (i = 0; i < 1000 && (rd(h->mm + o) & 0x10000UL); i++) mdelay(1);
            wr(h->mm + o, (rd(h->mm + o) & ~0x10000UL) | 0x01000000UL);
            wr(h->mm + o + 4, (rd(h->mm + o + 4) & 0xE1FEEUL) | 0xE0000000UL);   /* SMIs aus */
        }
        if (!((v >> 8) & 0xFF)) break;
        o += ((v >> 8) & 0xFF) << 2;
    }
}
static int xinit(HC *h)
{
    WORD i, ns; DWORD p1 = rd(h->mm + 4), p2 = rd(h->mm + 8);
    h->op = h->mm + (rd(h->mm) & 0xFF);
    h->rt = h->mm + (rd(h->mm + 0x18) & ~0x1FUL); h->db = h->mm + (rd(h->mm + 0x14) & ~3UL);
    h->csz = (rd(h->mm + 0x10) & 4) ? 64 : 32;
    h->nports = (BYTE)(p1 >> 24);
    h->maxslot = (BYTE)p1 > 8 ? 8 : (BYTE)p1;
    xhandoff(h);
    WR(h, 0, RD(h, 0) & ~1UL); for (i = 0; i < 200 && !(RD(h, 4) & 1); i++) mdelay(1);
    WR(h, 0, 2); mdelay(1);
    for (i = 0; i < 1000 && ((RD(h, 0) & 2) || (RD(h, 4) & 0x800)); i++) mdelay(1);
    if ((RD(h, 0) & 2) || (RD(h, 4) & 0x800)) return 0;
    if (!h->erst) return 0;
    nfill(h->a, 0, 72); nfill(h->b, 0, 256); nfill(h->c, 0, 512);
    h->ci = 0; h->cc = 1; h->ei = 0; h->ec = 1;
    WR(h, 0x38, h->maxslot);
    ns = (WORD)(((p2 >> 21) & 0x1F) << 5 | ((p2 >> 27) & 0x1F));
    if (ns) {                                     /* Scratchpad: Liste + Seiten aus XMS (Liste konventionell) */
        BYTE *l = h->spl; DWORD s = h->spp;
        if (!l || ns > h->nsp) return 0;
        for (i = 0; i < ns; i++) { W32(l, 8 * i) = s + 4096UL * i; W32(l, 8 * i + 4) = 0; }
        W32(h->a, 0) = PHYS(l);
    }
    WR(h, 0x30, PHYS(h->a)); WR(h, 0x34, 0);
    WR(h, 0x18, PHYS(h->b) | 1); WR(h, 0x1C, 0);
    W32(h->erst, 0) = PHYS(h->c); W32(h->erst, 4) = 0; W32(h->erst, 8) = 32; W32(h->erst, 12) = 0;
    wr(h->rt + 0x28, 1); wr(h->rt + 0x38, PHYS(h->c)); wr(h->rt + 0x3C, 0);
    wr(h->rt + 0x30, PHYS(h->erst)); wr(h->rt + 0x34, 0);
    wr(h->rt + 0x20, 0);
    WR(h, 0, 1); for (i = 0; i < 100 && (RD(h, 4) & 1); i++) mdelay(1);
    for (i = 0; i < h->nports; i++) { DWORD s = RD(h, XPS(i)); if (!(s & 0x200)) WR(h, XPS(i), 0x200); }
    mdelay(250);                                  /* USB 3: Verbindungsaufbau nach dem Zuruecksetzen */
    return 1;
}
#define XPN(s) ((s) & ~(2UL | 0x10000UL | 0xFE0000UL))   /* Port-Wert ohne PED, LWS, Aenderungsbits */
static BYTE xconn(HC *h, BYTE p) { return (BYTE)(RD(h, XPS(p)) & 1); }
static int xreset(HC *h, BYTE p)
{
    DWORD s = RD(h, XPS(p)); WORD i;
    if (!(s & 2) || ((s >> 5) & 15) != 0) {       /* USB 2 (oder nicht in U0): Port zuruecksetzen */
        WR(h, XPS(p), XPN(s) | 0x10);
        for (i = 0; i < 200 && !(RD(h, XPS(p)) & 0x200000UL); i++) mdelay(1);
        mdelay(10);
    }
    s = RD(h, XPS(p)); WR(h, XPS(p), XPN(s) | (s & 0xFE0000UL));
    if (!(s & 2)) return E_FEHL;
    switch ((s >> 10) & 15) { case 1: return S_FS; case 2: return S_LS; case 3: return S_HS; default: return S_SS; }
}
static BYTE xdci(BYTE ep, BYTE in) { return (BYTE)(ep ? 2 * ep + (in ? 1 : 0) : 1); }
static BYTE *xslot(DEV *d) { return xin + d->hc->csz; }
static BYTE *xep(DEV *d, BYTE dci) { return xin + (WORD)d->hc->csz * (dci + 1); }
static int xadresse(DEV *d)                       /* Slot holen, Adresse vergeben (EP0) */
{
    HC *h = d->hc; int r; BYTE *s, *e; static const BYTE xs[4] = { 1, 2, 3, 4 };
    if (!d->ctxp || !d->ring[0] || !d->ring[1] || !d->ring[2]) { dbg("xHCI: kein Speicher fuer das Geraet (HIMEM?)", 0); return E_FEHL; }   /* ohne XMS nur 4 Kontexte; Adresse 0 waere die Interrupttabelle */
    r = xbef(h, 0, 9UL << 10);
    if ((r & 0xFF) != 1) return E_FEHL;
    d->slot = (BYTE)(r >> 8);
    if (!d->slot || d->slot > h->maxslot) return E_FEHL;
    W32(h->a, 8 * d->slot) = d->ctxp; W32(h->a, 8 * d->slot + 4) = 0;
    nfill(xin, 0, 33 * 64);
    W32(xin, 4) = 3;
    s = xslot(d); e = xep(d, 1);
    W32(s, 0) = d->route | ((DWORD)xs[d->speed] << 20) | (1UL << 27);
    W32(s, 4) = (DWORD)d->port << 16;
    if (d->speed < S_HS && d->ttaddr) W32(s, 8) = d->ttaddr | ((DWORD)d->ttport << 8);   /* ttaddr = Slot des HS-Hubs */
    W32(e, 4) = (3UL << 1) | (4UL << 3) | ((DWORD)d->mps0 << 16);
    W32(e, 8) = PHYS(d->ring[0]) | 1; W32(e, 16) = 8;
    d->ri[0] = 0; d->rc[0] = 1; nfill(d->ring[0], 0, 128);
    r = xbef(h, PHYS(xin), ((DWORD)d->slot << 24) | (11UL << 10));
    return (r & 0xFF) == 1 ? 0 : E_FEHL;
}
static int xmps0(DEV *d, WORD mps)                /* EP0-Paketgroesse aendern (Evaluate Context) */
{
    BYTE *e; int r;
    nfill(xin, 0, 33 * 64); W32(xin, 4) = 2;
    e = xep(d, 1); W32(e, 4) = (3UL << 1) | (4UL << 3) | ((DWORD)mps << 16);
    r = xbef(d->hc, PHYS(xin), ((DWORD)d->slot << 24) | (13UL << 10));
    if ((r & 0xFF) != 1) return E_FEHL;
    d->mps0 = mps; return 0;
}
static int xkonfig(DEV *d, BYTE neu)              /* Bulk-Endpunkte (Stick) oder Hub-Angaben eintragen; neu: Endpunkte ersetzen (Toggle 0, Ringe leer) */
{
    static const BYTE xs[4] = { 1, 2, 3, 4 }; BYTE *s, *e, di, dout, m = 1; int r;
    nfill(xin, 0, 33 * 64);
    s = xslot(d);
    W32(s, 4) = (DWORD)d->port << 16;
    if (d->speed < S_HS && d->ttaddr) W32(s, 8) = d->ttaddr | ((DWORD)d->ttport << 8);
    W32(xin, 4) = 1;
    if (d->msc) {
        di = xdci(d->epin, 1); dout = xdci(d->epout, 0); m = di > dout ? di : dout;
        W32(xin, 4) |= (1UL << di) | (1UL << dout);
        if (neu) W32(xin, 0) = (1UL << di) | (1UL << dout);
        e = xep(d, di); W32(e, 4) = (3UL << 1) | (6UL << 3) | ((DWORD)d->mpsin << 16); W32(e, 8) = PHYS(d->ring[1]) | 1; W32(e, 16) = 3072;
        e = xep(d, dout); W32(e, 4) = (3UL << 1) | (2UL << 3) | ((DWORD)d->mpsout << 16); W32(e, 8) = PHYS(d->ring[2]) | 1; W32(e, 16) = 3072;
        d->ri[1] = d->ri[2] = 0; d->rc[1] = d->rc[2] = 1; nfill(d->ring[1], 0, 128); nfill(d->ring[2], 0, 128);
    }
    W32(s, 0) = d->route | ((DWORD)xs[d->speed] << 20) | ((DWORD)m << 27) | (d->hub ? 0x04000000UL : 0);
    if (d->hub) W32(s, 4) |= (DWORD)d->hports << 24;
    r = xbef(d->hc, PHYS(xin), ((DWORD)d->slot << 24) | (12UL << 10));
    return (r & 0xFF) == 1 ? 0 : E_FEHL;
}
static void xhalt(DEV *d, BYTE k, BYTE dci)       /* nach Stall/Fehler: Endpunkt zuruecksetzen, Ring hinter das Ende */
{
    xbef(d->hc, 0, ((DWORD)d->slot << 24) | ((DWORD)dci << 16) | (14UL << 10));
    xbef(d->hc, (PHYS(d->ring[k] + 16 * d->ri[k])) | d->rc[k], ((DWORD)d->slot << 24) | ((DWORD)dci << 16) | (16UL << 10));
}
/* nach Zeitueberschreitung: Endpunkt anhalten, sonst schreibt der Controller spaeter noch in den Puffer des naechsten Befehls (16.12.2026) */
static void xstop(DEV *d, BYTE k, BYTE dci)
{
    dbg("xHCI: Endpunkt anhalten, Code", (BYTE)xbef(d->hc, 0, ((DWORD)d->slot << 24) | ((DWORD)dci << 16) | (15UL << 10)));
    xbef(d->hc, (PHYS(d->ring[k] + 16 * d->ri[k])) | d->rc[k], ((DWORD)d->slot << 24) | ((DWORD)dci << 16) | (16UL << 10));
}
static void xneu(DEV *d)                          /* Reset Recovery: beide Bulk-Endpunkte anhalten und neu eintragen */
{
    xstop(d, 1, xdci(d->epin, 1)); xstop(d, 2, xdci(d->epout, 0));
    xkonfig(d, 1);
}
static int xctrl(DEV *d, BYTE *setup, BYTE *data, WORD len)
{
    BYTE in = setup[0] & 0x80; DWORD st; int r;
    xput(d->ring[0], 8, &d->ri[0], &d->rc[0], W32(setup, 0), W32(setup, 4), 8, (2UL << 10) | 0x40 | (len ? (in ? 3UL : 2UL) << 16 : 0));
    if (len) xput(d->ring[0], 8, &d->ri[0], &d->rc[0], PHYS(data), 0, len, (3UL << 10) | (in ? 0x10000UL : 0));
    xput(d->ring[0], 8, &d->ri[0], &d->rc[0], 0, 0, 0, (4UL << 10) | 0x20 | (len && in ? 0 : 0x10000UL));
    wr(d->hc->db + 4 * d->slot, 1);
    r = xwarte(d->hc, 32, d->slot, 1, 0, &st);
    if (r == 1 || r == 13) return len;            /* Laenge der Datenphase nicht gemeldet: Anforderung */
    if (r == E_ZEIT) xstop(d, 0, 1); else xhalt(d, 0, 1);
    return r == 6 ? E_STALL : r == E_ZEIT ? E_ZEIT : E_FEHL;
}
static int xbulk(DEV *d, BYTE in, BYTE *buf, WORD len)
{
    BYTE k = in ? 1 : 2, dci = xdci(in ? d->epin : d->epout, in); DWORD st, t; int r;
    t = xput(d->ring[k], 8, &d->ri[k], &d->rc[k], PHYS(buf), 0, len, (1UL << 10) | 0x20 | 0x04);
    wr(d->hc->db + 4 * d->slot, dci);
    r = xwarte(d->hc, 32, d->slot, dci, t, &st);
    if (r == 1 || r == 13) return (int)(len - (WORD)(st & 0xFFFFFFUL));
    if (r == E_ZEIT) xstop(d, k, dci); else xhalt(d, k, dci);
    return r == 6 ? E_STALL : r == E_ZEIT ? E_ZEIT : E_FEHL;
}

BYTE xmsda(void);
#pragma aux xmsda = "mov ax,4300h" "int 2Fh" value [al] modify [ax]
void FAR *xmsein(void);
#pragma aux xmsein = "mov ax,4310h" "int 2Fh" value [es bx] modify [ax]
DWORD xmsruf(WORD ax, WORD dx, void FAR *e);      /* AX=1 ok, DX Handle (09h) */
#pragma aux xmsruf = "push bp" "push es" "push bx" "mov bp,sp" "call dword ptr ss:[bp]" "add sp,4" "pop bp" parm [ax] [dx] [es bx] value [dx ax] modify [bx cx si di]
DWORD xmssperr(WORD dx, void FAR *e);             /* 0Ch: DX:BX physisch */
#pragma aux xmssperr = "push bp" "push es" "push bx" "mov bp,sp" "mov ah,0Ch" "call dword ptr ss:[bp]" "add sp,4" "pop bp" "cmp ax,1" "je s1" "xor bx,bx" "xor dx,dx" "s1:" "mov ax,bx" parm [dx] [es bx] value [dx ax] modify [bx cx si di]
static void xms_an(WORD kb)
{
    void FAR *e; DWORD r;
    if (xmsda() != 0x80 || !(e = xmsein())) return;
    r = xmsruf(0x0900, kb, e);
    if ((WORD)r != 1) return;
    xms = xmssperr((WORD)(r >> 16), e); if (xms) xmskb = kb;
}
static void xbelegen(void)                        /* xHCI: Ringe, Kontexte, Scratchpads (nur wenn es einen xHCI gibt) */
{
    WORD i; DWORD xo = 0;
    for (i = 0; i < nhc; i++) {
        HC *h = &hc[i]; DWORD p2;
        if (h->typ != T_XHCI) continue;
        p2 = rd(h->mm + 8);
        h->nsp = (WORD)(((p2 >> 21) & 0x1F) << 5 | ((p2 >> 27) & 0x1F));
        h->a = dalloc(8 * 9, 64); h->b = dalloc(16 * 16, 64); h->c = dalloc(16 * 32, 64); h->erst = dalloc(16, 64);
        if (h->nsp) h->spl = dalloc(h->nsp * 8, 64);
        xo += 4096UL * h->nsp;
    }
    xin = dalloc(33 * 64, 64);
    for (i = 0; i < MAXDEV; i++) { dev[i].ring[0] = dalloc(128, 64); dev[i].ring[1] = dalloc(128, 64); dev[i].ring[2] = dalloc(128, 64); }
    xms_an((WORD)((xo + 4096UL + 2048UL * MAXDEV) / 1024 + 4));
    if (xms) {                                    /* XMS: Kontexte, dann Scratchpads (4 KB ausgerichtet); mit Nullen fuellen */
        DWORD p = (xms + 4095) & ~4095UL, z; WORD k;
        for (i = 0; i < MAXDEV; i++) dev[i].ctxp = p + 2048UL * i;
        p += 2048UL * MAXDEV;
        for (i = 0; i < nhc; i++) if (hc[i].typ == T_XHCI && hc[i].nsp) { hc[i].spp = p; p += 4096UL * hc[i].nsp; }
        nfill(bb, 0, BB);
        for (z = xms; z < xms + 1024UL * xmskb; z += BB) { if (v86) mov87(PHYS(bb), z, BB / 2); else for (k = 0; k < BB; k += 4) fswr(z + k, 0); }
    } else {
        for (i = 0; i < MAXDEV && i < 4; i++) { BYTE *c = dalloc(2048, 64); if (c) dev[i].ctxp = PHYS(c); }
        for (i = 0; i < nhc; i++) if (hc[i].typ == T_XHCI && hc[i].nsp) hc[i].spl = 0;   /* ohne XMS keine Scratchpads: Controller bleibt aus */
    }
}
#pragma code_seg()
/* ======================================================================== gemeinsam: Uebertragungen */
static BYTE *kb;                                  /* Puffer fuer Deskriptoren (256) und SETUP (8) */
static int ctrl(DEV *d, BYTE rt, BYTE rq, WORD wv, WORD wi, WORD len)   /* Daten in/aus kb */
{
    BYTE *su = kb + 256;
    int r;
    su[0] = rt; su[1] = rq; su[2] = (BYTE)wv; su[3] = (BYTE)(wv >> 8); su[4] = (BYTE)wi; su[5] = (BYTE)(wi >> 8); su[6] = (BYTE)len; su[7] = (BYTE)(len >> 8);
    switch (d->hc->typ) {
    case T_UHCI: r = uctrl(d, su, kb, len); break;
    case T_OHCI: r = octrl(d, su, kb, len); break;
    case T_EHCI: r = ectrl(d, su, kb, len); break;
    default:     r = xctrl(d, su, kb, len);
    }
    if (r < 0) dbg("ctrl Fehler Anfrage/Wert/r", ((DWORD)rq << 24) | ((DWORD)wv << 8) | (BYTE)r);
    return r;
}
static int bulk(DEV *d, BYTE in, BYTE *buf, WORD len)
{
    int r, n = 0, k;
    if (d->hc->typ == T_UHCI) {                   /* UHCI: hoechstens 64 Pakete je Lauf */
        WORD mp = in ? d->mpsin : d->mpsout;
        do { k = len - n > 64 * mp ? 64 * mp : len - n; r = ubulk(d, in, buf + n, (WORD)k); if (r < 0) return r; n += r; } while (r == k && n < (int)len);
        return n;
    }
    switch (d->hc->typ) {
    case T_OHCI: r = obulk(d, in, buf, len); break;
    case T_EHCI: r = ebulk(d, in, buf, len); break;
    default:     r = xbulk(d, in, buf, len);
    }
    if (r < 0 || (WORD)r != len) dbg("bulk in/Laenge/r", ((DWORD)in << 28) | ((DWORD)len << 12) | (r & 0xFFF));
    return r;
}
static int halt_weg(DEV *d, BYTE in)              /* CLEAR_FEATURE(ENDPOINT_HALT), Toggle auf 0 */
{
    BYTE ep = in ? (BYTE)(d->epin | 0x80) : d->epout;
    if (in) d->tin = 0; else d->tout = 0;
    return ctrl(d, 0x02, 1, 0, ep, 0);
}

/* ---- Wurzelports je Controller ---- */
static BYTE pconn(HC *h, BYTE p)
{
    switch (h->typ) { case T_UHCI: return uconn(h, p); case T_OHCI: return oconn(h, p); case T_EHCI: return econn(h, p); default: return xconn(h, p); }
}
static int preset(HC *h, BYTE p)
{
    switch (h->typ) { case T_UHCI: return ureset(h, p); case T_OHCI: return oreset(h, p); case T_EHCI: return ereset(h, p); default: return xreset(h, p); }
}

/* ======================================================================== Aufzaehlen */
static int msc_an(DEV *d);
static void hub_ports(DEV *h);
static DEV *neu(void) { WORD i; for (i = 0; i < MAXDEV; i++) if (dev[i].frei) { DEV *d = &dev[i]; BYTE *r0 = d->ring[0], *r1 = d->ring[1], *r2 = d->ring[2]; DWORD cp = d->ctxp; nfill(d, 0, sizeof *d); d->ring[0] = r0; d->ring[1] = r1; d->ring[2] = r2; d->ctxp = cp; return d; } return 0; }
static WORD w16(BYTE *p) { return p[0] | ((WORD)p[1] << 8); }
static WORD paket(BYTE speed, WORD n)             /* Paketgroesse eines Bulk-Endpunkts; was das Tempo nicht erlaubt (0, zu gross, keine Zweierpotenz), wird die groesste erlaubte */
{
    WORD m = speed == S_SS ? 1024 : speed == S_HS ? 512 : 64;
    n &= 0x7FF; return n >= 8 && n <= m && !(n & (n - 1)) ? n : m;
}
static void geraet(HC *h, BYTE speed, BYTE port, DEV *eltern, BYTE hport)
{
    DEV *d = neu(); WORD tl, i; BYTE *p, ifc = 0, ifs = 0, ifp = 0, gut = 0;
    if (!d) return;
    d->hc = h; d->speed = speed; d->eltern = eltern;
    d->port = eltern ? eltern->port : (BYTE)(port + 1);
    d->tief = eltern ? eltern->tief + 1 : 0;
    if (eltern) {
        d->route = eltern->route | ((DWORD)(hport > 15 ? 15 : hport) << (4 * eltern->tief));
        if (speed < S_HS) {                       /* Split: naechster HS-Hub darueber */
            if (eltern->speed == S_HS) { d->ttaddr = h->typ == T_XHCI ? eltern->slot : eltern->addr; d->ttport = hport; }
            else { d->ttaddr = eltern->ttaddr; d->ttport = eltern->ttport; }
        }
    }
    d->mps0 = speed == S_SS ? 512 : speed == S_HS ? 64 : 8;
    if (h->typ == T_XHCI) { if (xadresse(d) < 0) goto weg; mdelay(2); }
    dbg("Geraet Tempo", speed);
    if (ctrl(d, 0x80, 6, 0x100, 0, 8) < 8) { mdelay(100); if (ctrl(d, 0x80, 6, 0x100, 0, 8) < 8) goto weg; }   /* Geraetedeskriptor, erste 8 Bytes */
    if (speed == S_FS && kb[7] >= 8 && kb[7] <= 64 && !(kb[7] & (kb[7] - 1)) && kb[7] != d->mps0) { if (h->typ == T_XHCI) { if (xmps0(d, kb[7]) < 0) goto weg; } else d->mps0 = kb[7]; }
    if (h->typ != T_XHCI) {
        BYTE a = ++h->naddr; if (a > 127) goto weg;
        if (ctrl(d, 0x00, 5, a, 0, 0) < 0) goto weg;
        d->addr = a; mdelay(10);
    }
    if (ctrl(d, 0x80, 6, 0x100, 0, 18) < 18) goto weg;
    if (kb[4] == 9) d->hub = 1;
    if (ctrl(d, 0x80, 6, 0x200, 0, 9) < 9) goto weg;  /* Konfiguration: erst der Kopf, dann alles (hoechstens 255) */
    tl = w16(kb + 2); if (tl > 255) tl = 255;
    i = (WORD)ctrl(d, 0x80, 6, 0x200, 0, tl); if ((int)i < 9) goto weg;
    if (i < tl) tl = i;                           /* dahinter steht Altes */
    d->cfg = kb[5];
    for (p = kb, i = 0; i + 2 <= tl && p[0] >= 2 && i + p[0] <= tl; i += p[0], p += p[0]) {
        if (p[1] == 4 && p[0] >= 9) {           /* Schnittstelle: nur die erste mit Alternative 0 */
            if (gut) break;
            if (p[3] == 0) { d->ifn = p[2]; ifc = p[5]; ifs = p[6]; ifp = p[7]; gut = 1; }
            if (ifc == 9) d->hub = 1;
            if (ifc == 8 && (ifs == 6 || ifs == 2 || ifs == 5) && ifp == 0x50) d->msc = 1;
        } else if (p[1] == 5 && p[0] >= 7 && gut && (p[3] & 3) == 2) {   /* Bulk-Endpunkt */
            if (p[2] & 0x80) { d->epin = p[2] & 15; d->mpsin = paket(speed, w16(p + 4)); }
            else { d->epout = p[2] & 15; d->mpsout = paket(speed, w16(p + 4)); }
        }
    }
    if (speed == S_LS || !d->epin || !d->epout) d->msc = 0;   /* Low Speed kennt kein Bulk */
    if (!d->msc && !d->hub) goto weg;             /* anderes Geraet (Tastatur ...): in Ruhe lassen */
    if (ctrl(d, 0x00, 9, d->cfg, 0, 0) < 0) goto weg;
    if (d->hub) {
        if (ctrl(d, 0xA0, 6, 0x2900, 0, 9) < 7) goto weg;
        d->hports = kb[2] > 15 ? 15 : kb[2];
        if (h->typ == T_XHCI && xkonfig(d, 0) < 0) goto weg;
        if (d->tief < 4) hub_ports(d);
        return;
    }
    if (h->typ == T_XHCI && xkonfig(d, 0) < 0) goto weg;
    if (msc_an(d) == 0) return;
weg:
    if (h->typ == T_XHCI && d->slot) xbef(h, 0, ((DWORD)d->slot << 24) | (10UL << 10));   /* Slot freigeben */
    d->frei = 1;
}
static void hub_ports(DEV *h)
{
    BYTE p; WORD i; DWORD st;
    for (p = 1; p <= h->hports; p++) ctrl(h, 0x23, 3, 8, p, 0);   /* PORT_POWER */
    mdelay(100 + 2 * (WORD)kb[5]);
    for (p = 1; p <= h->hports; p++) {
        if (ctrl(h, 0xA3, 0, 0, p, 4) < 4) continue;
        st = W32(kb, 0);
        if (!(st & 1)) continue;
        ctrl(h, 0x23, 1, 16, p, 0);               /* C_PORT_CONNECTION loeschen */
        ctrl(h, 0x23, 3, 4, p, 0);                /* PORT_RESET */
        for (i = 0; i < 50; i++) { mdelay(10); if (ctrl(h, 0xA3, 0, 0, p, 4) == 4 && (W32(kb, 0) & 0x100000UL)) break; }
        st = W32(kb, 0);
        ctrl(h, 0x23, 1, 20, p, 0);               /* C_PORT_RESET loeschen */
        mdelay(20);
        if (!(st & 2)) continue;                  /* nicht freigegeben */
        geraet(h->hc, (st & 0x200) ? S_LS : (st & 0x400) ? S_HS : S_FS, 0, h, p);
    }
}

/* ======================================================================== Mass Storage (Bulk-Only, SCSI) */
static DWORD tag;
static BYTE *cbw;                                 /* 32 Byte CBW, 16 Byte CSW, ab 64 REQUEST SENSE (18) */
static WORD daten; static BYTE sns, asc, ascq;    /* letzter Befehl: uebertragene Bytes; Fehlerursache (Sense Key, Zusatz) */
static int reset_rec(DEV *d)                      /* Bulk-Only Mass Storage Reset, beide Halts weg */
{
    dbg("Reset Recovery", d->addr);
    if (ctrl(d, 0x21, 0xFF, 0, d->ifn, 0) != E_ZEIT) { halt_weg(d, 1); halt_weg(d, 0); }   /* antwortet gar nicht: nicht noch zweimal 5 s warten */
    if (d->hc->typ == T_XHCI) xneu(d);
    return E_FEHL;
}
/* SCSI-Befehl; Daten len Bytes in/aus bb. Liefert 0, 1 (CHECK CONDITION) oder Fehler. REQUEST SENSE hat einen
 * eigenen Puffer: in bb stehen beim Schreiben noch die Daten fuer die Wiederholung (16.12.2026) */
static int scsi(DEV *d, BYTE lun, const BYTE *cdb, BYTE cl, BYTE in, WORD len)
{
    BYTE *csw = cbw + 32; int r, k; WORD i;
    daten = 0;
    nfill(cbw, 0, 31);
    W32(cbw, 0) = 0x43425355UL; W32(cbw, 4) = ++tag; W32(cbw, 8) = len; cbw[12] = in ? 0x80 : 0; cbw[13] = lun; cbw[14] = cl;
    for (i = 0; i < cl; i++) cbw[15 + i] = cdb[i];
    r = bulk(d, 0, cbw, 31);
    if (r != 31) dbg("SCSI CBW Befehl/r", ((DWORD)cdb[0] << 16) | (WORD)r);
    if (r == E_STALL) { halt_weg(d, 0); if (d->hc->typ == T_XHCI) xhalt(d, 2, xdci(d->epout, 0)); return reset_rec(d); }
    if (r != 31) return reset_rec(d);
    if (len) {
        r = bulk(d, in, cdb[0] == 3 ? cbw + 64 : bb, len);
        if (r > 0) daten = (WORD)r;
        if (r == E_STALL) { halt_weg(d, in); if (d->hc->typ == T_XHCI) xhalt(d, in ? 1 : 2, xdci(in ? d->epin : d->epout, in)); }
        else if (r < 0) return reset_rec(d);
    }
    for (k = 0; k < 2; k++) {
        r = bulk(d, 1, csw, 13);
        if (r != E_STALL) break;
        halt_weg(d, 1); if (d->hc->typ == T_XHCI) xhalt(d, 1, xdci(d->epin, 1));
    }
    if (r != 13 || W32(csw, 0) != 0x53425355UL || W32(csw, 4) != tag || csw[12] > 1) { dbg("SCSI CSW Befehl/r/Status", ((DWORD)cdb[0] << 24) | ((DWORD)(r & 0xFF) << 8) | csw[12]); return reset_rec(d); }
    if (csw[12]) dbg("SCSI CHECK Befehl", cdb[0]);
    else if ((cdb[0] == 0x28 || cdb[0] == 0x2A) && (daten != len || (W32(csw, 8) && !d->resf))) { dbg("SCSI zu kurz, Daten/Rest", ((DWORD)daten << 16) | (WORD)W32(csw, 8)); return E_KURZ; }
    return csw[12];
}
static const BYTE rs[6] = { 3, 0, 0, 0, 18, 0 }, tur[6] = { 0, 0, 0, 0, 0, 0 };
static void ursache(DEV *d, BYTE lun)             /* nach CHECK CONDITION: REQUEST SENSE, Sense Key nach sns */
{
    sns = asc = ascq = 0;
    if (scsi(d, lun, rs, 6, 1, 18) == 0 && daten > 2) { sns = (BYTE)(cbw[64 + 2] & 15); if (daten > 13) { asc = cbw[64 + 12]; ascq = cbw[64 + 13]; } }
    dbg("Ursache Key/ASC/ASCQ", ((DWORD)sns << 16) | ((WORD)asc << 8) | ascq);
}
/* Kartenleser: Karte getauscht (28h) oder andere Kapazitaet (2Ah/09h). Den Befehl dann nie wiederholen, er traefe den neuen Datentraeger */
static BYTE getauscht(void) { return (BYTE)(sns == 6 && (asc == 0x28 || (asc == 0x2A && ascq == 9))); }
static int msc_lesen(EINHEIT *u, DWORD lba, WORD n, BYTE schreib)   /* n Sektoren (<= 8) ueber bb */
{
    BYTE c[10]; int r, k;
    cu = 0;                                       /* bb wird ueberschrieben */
    c[0] = schreib ? 0x2A : 0x28; c[1] = 0;
    c[2] = (BYTE)(lba >> 24); c[3] = (BYTE)(lba >> 16); c[4] = (BYTE)(lba >> 8); c[5] = (BYTE)lba;
    c[6] = 0; c[7] = (BYTE)(n >> 8); c[8] = (BYTE)n; c[9] = 0;
    for (k = 0; k < 3; k++) {
        r = scsi(u->d, u->lun, c, 10, !schreib, n * 512);
        if (r == 0) return 0;
        if (r == 1) { ursache(u->d, u->lun); if (schreib && sns == 7) return E_SCHUTZ; if (u->da && getauscht()) return E_WEG; }   /* da = 0: erste Meldung bei der Suche */
        else mdelay(50);
    }
    if (r == 1) return sns == 2 ? E_WEG : E_FEHL; /* 2 = nicht bereit (Karte entnommen) */
    if (r == E_KURZ) return E_FEHL;
    r = scsi(u->d, u->lun, tur, 6, 0, 0);         /* Uebertragung gescheitert: Speicher weg oder nur dieser Sektor? */
    if (r < 0) return E_WEG;
    if (r) { ursache(u->d, u->lun); if (u->da && getauscht()) return E_WEG; }
    return E_FEHL;
}
/* Schreibcache des Speichers leeren (SYNCHRONIZE CACHE), vor dem Auswerfen, Trennen und Neusuchen. 0 = ok oder unnoetig */
static BYTE leeren(EINHEIT *u)
{
    static const BYTE sy[10] = { 0x35, 0, 0, 0, 0, 0, 0, 0, 0, 0 }; int r; BYTE k;
    if (!u->d || !u->schr) return 0;
    if (!u->d->eltern && !pconn(u->d->hc, (BYTE)(u->d->port - 1))) return 1;   /* schon abgezogen: nicht auf Antworten warten */
    for (k = 0; k < 3; k++) {
        r = scsi(u->d, u->lun, sy, 10, 0, 0);
        if (r == 0) { u->schr = 0; return 0; }
        if (r == 1) { ursache(u->d, u->lun); if (sns == 5) { u->schr = 0; return 0; } if (getauscht()) return 1; }   /* 5 = Befehl unbekannt: kein Cache */
    }
    dbg("Cache leeren gescheitert", (WORD)r);
    return 1;
}
static void bpb_fest(EINHEIT *u);
static EINHEIT *frei_einheit(void) { WORD i; for (i = 0; i < nein; i++) if (!ein[i].d) return &ein[i]; return 0; }
static int msc_an(DEV *d)
{
    EINHEIT *u = frei_einheit(); BYTE c[12]; int r; WORD i, k;
    static const BYTE inq[6] = { 0x12, 0, 0, 0, 36, 0 }, anl[6] = { 0x1B, 0, 0, 0, 1, 0 };   /* INQUIRY, START STOP UNIT (anlaufen) */
    if (!u) return E_FEHL;
    if (scsi(d, 0, inq, 6, 1, 36) != 0) { if (scsi(d, 0, inq, 6, 1, 36) != 0) return E_FEHL; }
    k = 0;
    for (i = 8; i < 32; i++) { BYTE z = bb[i]; if (z < ' ' || z > 126) z = ' '; if (z == ' ' && (k == 0 || u->name[k - 1] == ' ')) continue; u->name[k++] = z; if (k == 24) break; }
    while (k && u->name[k - 1] == ' ') k--;
    u->name[k] = 0;
    for (i = k = 0; i < 150; i++) {               /* bis zu 15 s auf "bereit" warten (Festplatten laufen an) */
        r = scsi(d, 0, tur, 6, 0, 0);
        dbg("TEST UNIT READY", (WORD)r);
        if (r == 0) break;
        if (r == 1) {
            ursache(d, 0);
            if (sns == 2 && asc == 0x3A && i >= 5) return E_FEHL;   /* Kartenleser ohne Karte */
            if (sns == 2 && asc == 4 && ascq == 2) scsi(d, 0, anl, 6, 0, 0);   /* wartet auf den Startbefehl */
        } else if (++k == 3) return E_FEHL;       /* antwortet nicht */
        mdelay(100);
    }
    nfill(c, 0, 12); c[0] = 0x25;
    for (i = 0; i < 3; i++) { if (scsi(d, 0, c, 10, 1, 8) == 0 && daten == 8) break; scsi(d, 0, rs, 6, 1, 18); mdelay(100); }
    if (i == 3) return E_FEHL;
    d->resf = (BYTE)(W32(cbw + 32, 8) != 0);      /* alle 8 Bytes da und trotzdem ein Rest gemeldet: Angabe ist unbrauchbar */
    if (((DWORD)bb[4] << 24 | (DWORD)bb[5] << 16 | (WORD)bb[6] << 8 | bb[7]) != 512) return E_FEHL;   /* nur 512-Byte-Sektoren */
    u->sek = ((DWORD)bb[0] << 24 | (DWORD)bb[1] << 16 | (WORD)bb[2] << 8 | bb[3]) + 1;
    dbg("Sektoren", u->sek);
    u->d = d; u->lun = 0; u->schr = 0; u->hctyp = d->hc->typ; u->port = d->port;
    bpb_fest(u);
    return 0;
}
/* BPB suchen: Sektor 0 ist Bootsektor (Superfloppy) oder MBR mit FAT-Partition */
static BYTE ist_boot(BYTE *s) { return (s[0] == 0xEB || s[0] == 0xE9) && w16(s + 11) == 512 && s[13] && w16(s + 14) && s[16] && s[16] <= 2; }
static void bpb_fest(EINHEIT *u)
{
    WORD i;
    u->da = 0; u->off = 0; u->grund = 0;
    if (msc_lesen(u, 0, 1, 0) < 0 || bb[510] != 0x55 || bb[511] != 0xAA) return;
    if (!ist_boot(bb)) {
        for (i = 0; i < 4; i++) {
            BYTE *e = bb + 446 + 16 * i, t = e[4];
            if (t == 1 || t == 4 || t == 6 || t == 0x0E || t == 0x0B || t == 0x0C) { u->off = W32(e, 8); break; }
        }
        if (i == 4 || msc_lesen(u, u->off, 1, 0) < 0 || !ist_boot(bb)) return;
    }
    for (i = 0; i < 80; i++) u->bpb[i] = bb[11 + i];
    if (w16(u->bpb) != 512 || !u->bpb[2] || (u->bpb[2] & (u->bpb[2] - 1)) || !w16(u->bpb + 3) || !u->bpb[5] || u->bpb[5] > 2) return;   /* BPB unbrauchbar */
    if (!w16(u->bpb + 11) && !f32ok) { u->grund = 2; return; }   /* FAT32 (Sektoren je FAT 0): ein FAT16-DOS haengt sich daran auf (Micha 09.12.2026) */
    u->da = 1;
    dbg("bereit, Partition ab", u->off);
}

/* ======================================================================== Suche */
static WORD kennung(EINHEIT *u)                   /* Stick wiedererkennen: Name, Groesse, Partition, BPB (mit Seriennummer) */
{
    WORD k = 0x5555, i; BYTE *p = (BYTE *)&u->sek;
    for (i = 0; i < 8; i++) k = (WORD)((k << 3 | k >> 13) ^ p[i]);
    for (i = 0; i < 80; i++) k = (WORD)((k << 3 | k >> 13) ^ u->bpb[i]);
    for (i = 0; u->name[i]; i++) k = (WORD)((k << 3 | k >> 13) ^ (BYTE)u->name[i]);
    return k ? k : 1;
}
static void suche(void)
{
    WORD i, k, alt[MAXU]; BYTE nass[MAXU]; HC *h;
    for (i = 0; i < nein; i++) alt[i] = ein[i].d && ein[i].da ? kennung(&ein[i]) : 0;   /* vorher bereite Sticks behalten ihr Laufwerk (Micha 09.12.2026) */
    for (i = 0; i < nein; i++) { nass[i] = leeren(&ein[i]); ein[i].d = 0; ein[i].da = 0; ein[i].neu = 1; ein[i].name[0] = 0; }
    for (i = 0; i < MAXDEV; i++) dev[i].frei = 1;
    suchlauf = 0; gesucht = 1; cu = 0; dbg("Suche, Controller/V86", ((DWORD)nhc << 8) | v86);
    if (dbgan) { WORD t = takt(); dbg("Zeitfaktor Port 61h (soll 1)", zf); mdelay(500); dbg("500 ms Wartezeit = Takte (soll 9)", (WORD)(takt() - t)); }   /* Port 61h richtig? */
    if (keinhc) return;
    for (i = 0; i < nhc; i++) {                   /* Reihenfolge: xHCI, EHCI (gibt LS/FS an die Begleiter), OHCI/UHCI */
        h = &hc[i]; h->naddr = 0;
        pcicmd(h);
        switch (h->typ) { case T_UHCI: h->an = (BYTE)uinit(h); break; case T_OHCI: h->an = (BYTE)oinit(h); break; case T_EHCI: h->an = (BYTE)einit(h); break; default: h->an = (BYTE)xinit(h); }
    }
    for (i = 0; i < nhc; i++) {
        h = &hc[i];
        if (!h->an) continue;
        for (k = 0; k < h->nports; k++) {
            int sp;
            if (!pconn(h, (BYTE)k)) continue;
            dbg("Geraet an Controller/Port", ((DWORD)i << 8) | k);
            mdelay(100);                          /* Einschwingen nach dem Einstecken */
            sp = preset(h, (BYTE)k);
            dbg("Port-Reset Tempo", (WORD)sp);
            if (sp < 0) continue;
            mdelay(20);
            geraet(h, (BYTE)sp, (BYTE)k, 0, 0);
        }
    }
    for (i = 0; i < nein; i++) {                  /* gleicher Stick wieder da: gleiches Laufwerk. DOS liest trotzdem neu ein (neu = 1): es kann ein anderer mit gleicher Kennung sein */
        if (!alt[i]) continue;
        for (k = 0; k < nein; k++) if (ein[k].d && ein[k].da && kennung(&ein[k]) == alt[i]) break;
        if (k == nein) continue;
        if (k != i) { EINHEIT t = ein[i]; ein[i] = ein[k]; ein[k] = t; }
        ein[i].schr = nass[i]; dbg("wiedererkannt, Einheit", i);   /* Leeren vorhin gescheitert: beim Auswerfen noch einmal versuchen und melden */
    }
    for (i = 0; i < nein; i++) if (ein[i].d) suchlauf++;
    dbg("Suche fertig, Sticks", suchlauf);
}

/* ======================================================================== DOS */
static const BYTE bpb0[] = { 0x00, 0x02, 1, 1, 0, 2, 0xE0, 0, 0x40, 0x0B, 0xF0, 9, 0, 18, 0, 2, 0 };   /* 1,44 MB, nur fuer INIT */
static WORD bpbtab[MAXU];
typedef struct { BYTE len, unit, cmd; WORD st; BYTE res[8]; BYTE md; void FAR *adr; WORD n, sek; void FAR *vol; DWORD sek32; } RH;
static int io(EINHEIT *u, RH FAR *r, BYTE schreib)
{
    DWORD s = r->sek == 0xFFFF ? r->sek32 : r->sek; WORD n = r->n, k, f = 0; BYTE FAR *a = (BYTE FAR *)r->adr; BYTE einz = 0; int e;
    r->n = 0;
    if (!u->d || !u->da) return 0x8002;
    while (n) {
        if (!schreib && cu == u && s >= clba && s < clba + cn) {   /* aus dem Lesepuffer */
            k = (WORD)(clba + cn - s); if (k > n) k = n;
            fcopy(a, (BYTE FAR *)(bb + (WORD)(s - clba) * 512), k * 512);
            a += k * 512; s += k; n -= k; f += k; r->n = f;
            continue;
        }
        k = n > 8 ? 8 : n;
        if (s + k > u->sek - u->off) return 0x8008;
        if (!schreib) { DWORD rest = u->sek - u->off - s; k = einz ? 1 : rest < 8 ? (WORD)rest : 8; }   /* 4 KB voraus lesen */
        if (schreib) fcopy((BYTE FAR *)bb, a, k * 512);
        if (dbgan) dbg(schreib ? "Schreiben LBA" : "Lesen LBA", s + u->off);
        e = msc_lesen(u, s + u->off, k, schreib);
        if (e < 0) {                              /* Laufwerk nur abschalten, wenn der Speicher weg ist: sonst gehen Puffer verloren, die DOS noch schreiben will */
            dbg("E/A Fehler Sektoren/Art", ((DWORD)k << 16) | (WORD)e);
            if (e == E_WEG) u->da = 0;
            else if (e == E_SCHUTZ) return 0x8000;
            else if (!schreib && !einz) { einz = 1; continue; }   /* der Fehler kann im Vorausbereich liegen: nur noch Verlangtes lesen */
            return schreib ? 0x800A : 0x800B;
        }
        if (!schreib) { cu = u; clba = s; cn = k; continue; }
        u->schr = 1;
        a += k * 512; s += k; n -= k; f += k; r->n = f;
    }
    return 0;
}
static void init(RH FAR *r);
static void anfrage(void)
{
    RH FAR *r = (RH FAR *)rhp; EINHEIT *u = r->unit < nein ? &ein[r->unit] : 0; WORD st = 0;
    if (!v86 && r->cmd) unreal();                 /* FS-Grenze auffrischen (ein DPMI-Host kann sie zuruecksetzen) */
    switch (r->cmd) {
    case 0: init(r); return;
    case 1:                                       /* Medienwechsel? */
        if (!u) { st = 0x8001; break; }
        *((BYTE FAR *)r + 14) = (BYTE)(u->neu || !u->da ? 0xFF : 1); u->neu = 0;
        *(void FAR * FAR *)((BYTE FAR *)r + 15) = (void FAR *)"NO NAME";
        break;
    case 2:                                       /* BPB */
        if (!u) { st = 0x8001; break; }
        if (!u->da) { st = 0x8002; break; }
        *(void FAR * FAR *)((BYTE FAR *)r + 18) = (void FAR *)u->bpb;
        break;
    case 4: st = u ? (WORD)io(u, r, 0) : 0x8001; break;
    case 8: case 9: st = u ? (WORD)io(u, r, 1) : 0x8001; break;
    case 13: case 14: case 15: break;             /* Oeffnen, Schliessen, Wechselmedium (busy = 0) */
    default: st = 0x8003;
    }
    if (dbgan && (st || (r->cmd != 4 && r->cmd != 8 && r->cmd != 9))) dbg("DOS Befehl/Einheit/Status", ((DWORD)r->cmd << 24) | ((DWORD)r->unit << 16) | st);
    r->st = st | 0x100;
}
void text(const char *t);
#pragma aux text = "mov ah,9" "int 21h" parm [dx] modify [ax]
extern BYTE u_anf[], u_end[], o_anf[], o_end[], e_anf[], e_end[], x_anf[], x_end[], i_anf[], i_end[];
static void belegen(void)                         /* nach INIT: Speicher fuer die Controller, der INIT-Code ist jetzt frei */
{
    WORD i; BYTE t[5] = { 0 };
    for (i = 0; i < nhc; i++) t[hc[i].typ] = 1;
    frei((WORD)i_anf, (WORD)i_end);
    if (!t[T_UHCI]) frei((WORD)u_anf, (WORD)u_end);
    if (!t[T_OHCI]) frei((WORD)o_anf, (WORD)o_end);
    if (!t[T_EHCI]) frei((WORD)e_anf, (WORD)e_end);
    if (!t[T_XHCI]) frei((WORD)x_anf, (WORD)x_end);
    hoch = bss_ende;                              /* resident: bis zum Ende des letzten vorhandenen Typs */
    if (t[T_UHCI]) hoch = u_end;
    if (t[T_OHCI]) hoch = o_end;
    if (t[T_EHCI]) hoch = e_end;
    if (t[T_XHCI]) hoch = x_end;
    frei((WORD)i_end, 0xFFF0);                    /* dahinter (bild_ende ist nur auf 16 Byte gerundet) */
    if (dbgan) logb = dalloc(LOGN, 1);            /* grosse Bloecke zuerst, kleine fuellen die Luecken */
    bb = dalloc(BB, 16);
    if (t[T_UHCI]) ubelegen();
    if (t[T_XHCI]) xbelegen();
    utd = dalloc(t[T_UHCI] ? 70 * 32 + 64 : 4 * 64, 64);   /* UHCI: ein TD je Paket; OHCI/EHCI: hoechstens 3 TDs + Ende */
    kb = dalloc(256 + 16, 16); cbw = dalloc(96, 32);
    for (i = 0; i < nhc; i++) {
        HC *h = &hc[i];
        if (h->typ == T_OHCI) { h->a = dalloc(256, 256); h->b = dalloc(16, 16); h->c = dalloc(16, 16); }
        if (h->typ == T_EHCI) h->a = dalloc(96, 32);
    }
    dbg("Speicherende", (WORD)hoch);
    { static char m[] = "RDUSB: resident    KB\r\n$"; WORD k = (WORD)(((WORD)hoch + 1023) >> 10);   /* aufgerundet */
      m[16] = (char)(k >= 10 ? '0' + k / 10 : ' '); m[17] = (char)('0' + k % 10); text(m); }
    *(void FAR * FAR *)((BYTE FAR *)rhp + 14) = MK_FP(treiberseg, (WORD)hoch);
}
/* EMM386 kann auch nach RDUSB.SYS geladen werden: V86 bei jedem Aufruf pruefen (LGDT und CR0 stuerzen dort ab) */
static void modus(void) { v86 = (BYTE)(smsw() & 1); if (!v86) unreal(); }
void __cdecl dos_anfrage(void)
{
    BYTE c = ((RH FAR *)rhp)->cmd;
    if (c) { modus(); a20ein(); }
    anfrage();
    if (c) a20zu(); else belegen();
}
typedef struct { DWORD edi, esi, ebp, esp, ebx, edx, ecx, eax; WORD gs, fs, es, ds; } REGS;
static void api(REGS FAR *g);
/* /L:x (Micha 09.12.2026): DOS vergibt Laufwerksbuchstaben fuer Blocktreiber in der Reihenfolge der CONFIG.SYS.
 * Damit z. B. das CD-Laufwerk (MSCDEX, AUTOEXEC.BAT) direkt hinter den Festplatten liegt, verschiebt der Treiber
 * seine Laufwerke nach dem CONFIG.SYS: beim ersten INT 2Fh AX=AE00h (COMMAND.COM vor einem Befehl) oder beim
 * ersten Aufruf von RDUSB.EXE/USBSCAN. Dazu wandern die Eintraege in der Laufwerkstabelle (CDS, 88 Byte ab DOS 4)
 * an die neuen Buchstaben, die DPBs bekommen die neue Laufwerksnummer; die alten Buchstaben werden frei. */
static BYTE lwziel; static BYTE FAR *lol;
static void lw_verschieben(void)
{
    BYTE FAR *cds, FAR *e, FAR *dpb; BYTE i, n, alt = erstlw;
    if (!lwneu || !lol) return;
    lwneu = 0;
    cds = *(BYTE FAR * FAR *)(lol + 0x16);
    if (!cds || (WORD)((DWORD)cds >> 16) == 0xFFFF || lwziel + nein > lol[0x21] || alt + nein > lol[0x21]) { dbg("Laufwerke nicht verschoben (LASTDRIVE?)", lol[0x21]); return; }
    for (i = 0; i < nein; i++) {                  /* die alten Eintraege muessen unsere sein, die neuen frei */
        e = cds + 88 * (alt + i); dpb = *(BYTE FAR * FAR *)(e + 0x45);
        if (!(*(WORD FAR *)(e + 0x43) & 0x4000) || !dpb || *(void FAR * FAR *)(dpb + 0x13) != MK_FP(treiberseg, 0)) { dbg("Laufwerke nicht verschoben (CDS fremd)", alt + i); return; }
        n = (BYTE)(lwziel + i);
        if ((n < alt || n >= alt + nein) && (*(WORD FAR *)(cds + 88 * n + 0x43) & 0xC000)) { dbg("Laufwerke nicht verschoben (Ziel belegt)", n); return; }
    }
    for (i = nein; i--; ) {                       /* von hinten: Ziel und Quelle koennen sich ueberlappen */
        BYTE FAR *q = cds + 88 * (alt + i), FAR *z = cds + 88 * (lwziel + i); WORD k;
        for (k = 0; k < 88; k++) z[k] = q[k];
        z[0] = (BYTE)('A' + lwziel + i);
        dpb = *(BYTE FAR * FAR *)(z + 0x45); dpb[0] = (BYTE)(lwziel + i); dpb[0x18] = 0xFF;   /* neu: Laufwerksnummer, "neu lesen" */
    }
    for (i = 0; i < nein; i++) if (alt + i < lwziel || alt + i >= lwziel + nein) *(WORD FAR *)(cds + 88 * (alt + i) + 0x43) = 0;
    erstlw = lwziel;
    dbg("Laufwerke verschoben ab", erstlw);
}
void __cdecl api2f(REGS FAR *g)
{
    if ((BYTE)(g->eax >> 8) != 0xD5) { lw_verschieben(); return; }   /* AE00h: nur verschieben, dann weiter an den alten Haken */
    lw_verschieben();
    modus(); a20ein(); api(g); a20zu();
}
static void api(REGS FAR *g)
{
    BYTE al = (BYTE)g->eax, bl = (BYTE)g->ebx; WORD i;
    if (!v86) unreal();
    if (al) dbg("API AL/BL", ((WORD)al << 8) | bl);
    switch (al) {
    case 0: g->eax = (g->eax & ~0xFFUL) | 0xFF; g->ebx = 0x5552; g->ecx = 0x0100 | gesucht; g->edx = erstlw | ((WORD)nein << 8); break;
    case 1: suche(); g->eax = suchlauf; break;
    case 2:                                       /* Laufwerk bl: 32 Byte nach ES:DI */
        if (bl < nein) {
            EINHEIT *u = &ein[bl]; BYTE FAR *z = (BYTE FAR *)MK_FP(g->es, (WORD)g->edi);
            z[0] = (BYTE)(!u->d ? 0 : u->da ? 1 : u->grund); z[1] = (BYTE)(erstlw + bl); z[2] = u->d ? u->hctyp : 0; z[3] = u->port;
            *(DWORD FAR *)(z + 4) = u->d ? u->sek : 0; for (i = 0; i < 24; i++) z[8 + i] = u->name[i];
            g->eax &= ~0xFFUL;
        } else g->eax |= 0xFF;
        break;
    case 3: g->eax &= ~0xFFUL; if (bl < nein) { g->eax |= leeren(&ein[bl]); ein[bl].d = 0; ein[bl].da = 0; ein[bl].neu = 1; cu = 0; } break;   /* Auswerfen; AL = 1: Schreibcache nicht bestaetigt */
    case 5: if (bl) f32ok = 1; break;   /* nur freischalten: ein falsches "nein" liess FAT32-Sticks "nicht bereit" (Micha 09.12.2026) */
    case 6:                                       /* Protokoll (nur mit /D): bis CX Bytes nach ES:DI; CX = Laenge */
        { BYTE FAR *z = (BYTE FAR *)MK_FP(g->es, (WORD)g->edi); WORD n = 0, m = (WORD)g->ecx;
          if (logb) for (; n < logp && n < m; n++) z[n] = logb[n];
          g->ecx = n; }
        break;                    /* BL = 1: DOS kann FAT32 (RDUSB.EXE prueft INT 21h AX=7302h) */
    case 4:                                       /* Controller: CX = Zahl, ES:DI je 4 Byte Typ, Bus, Geraet/Funktion, Ports */
        for (i = 0; i < nhc; i++) { BYTE FAR *z = (BYTE FAR *)MK_FP(g->es, (WORD)g->edi + 4 * i); z[0] = hc[i].typ; z[1] = hc[i].bus; z[2] = hc[i].df; z[3] = hc[i].nports; }
        g->ecx = nhc; break;
    }
}

#pragma code_seg("I_TEXT", "TYP")
/* ======================================================================== INIT (laeuft einmal, danach frei fuer den Speicher der Controller) */
BYTE FAR *lolholen(void);
#pragma aux lolholen = "mov ah,52h" "int 21h" value [es bx] modify [ax]
WORD dosver(void);
#pragma aux dosver = "mov ax,3000h" "int 21h" value [ax] modify [bx cx]
static void pci_suche(void)
{
    WORD b, d, f, nb = 8; DWORD id, kl, bar; HC *h; BYTE t, df, mf;
    outl(0xCF8, 0x80000000UL); if (inl(0xCF8) != 0x80000000UL) return;   /* kein PCI-Mechanismus 1 */
    for (b = 0; b < nb && nhc < MAXHC; b++)
        for (d = 0; d < 32; d++) {
            mf = 0;
            for (f = 0; f < 8; f++) {
                if (f && !mf) break;
                df = (BYTE)(d << 3 | f); id = pcird((BYTE)b, df, 0);
                if ((WORD)id == 0xFFFF) { if (!f) break; continue; }
                if (!f) mf = (BYTE)((pcird((BYTE)b, df, 12) >> 23) & 1);
                kl = pcird((BYTE)b, df, 8) >> 8;
                if ((kl & 0xFFFF00UL) == 0x060400UL) { WORD sb = (WORD)((pcird((BYTE)b, df, 0x18) >> 8) & 0xFF); if (sb >= nb && sb < 64) nb = sb + 1; }   /* Bruecke: Busse dahinter */
                if ((kl & 0xFFFF00UL) != 0x0C0300UL) continue;
                t = (BYTE)kl == 0x00 ? T_UHCI : (BYTE)kl == 0x10 ? T_OHCI : (BYTE)kl == 0x20 ? T_EHCI : (BYTE)kl == 0x30 ? T_XHCI : 0;
                if (!t || nhc >= MAXHC) continue;
                h = &hc[nhc]; h->typ = t; h->bus = (BYTE)b; h->df = df;
                if (t == T_UHCI) { bar = pcird((BYTE)b, df, 0x20); if (!(bar & 1)) continue; h->io = (WORD)(bar & ~3UL); }
                else {
                    bar = pcird((BYTE)b, df, 0x10); if (bar & 1) continue;
                    if ((bar & 6) == 4 && pcird((BYTE)b, df, 0x14)) continue;   /* oberhalb 4 GB: nicht erreichbar */
                    h->mm = bar & ~0xFUL; if (!h->mm) continue;
                }
                nhc++;
            }
        }
    for (b = 0; b < nhc; b++) for (d = b + 1; d < nhc; d++) if (hc[d].typ > hc[b].typ) { HC x = hc[b]; hc[b] = hc[d]; hc[d] = x; }   /* xHCI, EHCI zuerst */
}
WORD flaggen(void);
#pragma aux flaggen = "pushf" "pop ax" value [ax]
static void eichen(void)                          /* zf: wie oft udelay(1000) in einen BIOS-Takt (55 ms) passt; der groessere von zwei Werten */
{
    WORD t, n, i, m = 0;
    if (!(flaggen() & 0x200)) return;             /* ohne Interrupts steht der Takt */
    t = takt(); for (n = 0; n < 20000 && takt() == t; n++) udelay(1000);
    for (i = 0; i < 2; i++) {
        t = takt(); for (n = 0; n < 20000 && takt() == t; n++) udelay(1000);
        if (n < 20000 && n > m) m = n;
    }
    if (m >= 110) zf = (m + 27) / 55;
}
static void init(RH FAR *r)
{
    BYTE FAR *c = *(BYTE FAR * FAR *)((BYTE FAR *)r + 18); WORD i;
    nfill(stapel_ende, 0, (WORD)(bss_ende - stapel_ende));   /* zuerst: BSS hinter dem Stapel (das raw-Bild enthaelt es nicht) */
    treiberseg = getcs();
    physbasis = (DWORD)treiberseg << 4;
    for (; *c && *c != '\r' && *c != '\n'; c++)
        if (*c == '/') {
            BYTE z = (BYTE)(c[1] & 0xDF);
            if (z == 'U' && c[2] == ':' && c[3] >= '1' && c[3] <= '4') nein = (BYTE)(c[3] - '0');
            if (z == 'K') keinhc = 1;
            if (z == 'L' && c[2] == ':' && (c[3] | 0x20) >= 'c' && (c[3] | 0x20) <= 'z') lwziel = (BYTE)((c[3] | 0x20) - 'a');
            if (z == 'D') { dbgan = 1; if ((c[2] & 0xDF) == 'S') dbgser = 1; }
        }
    erstlw = *((BYTE FAR *)r + 22);
    if (lwziel > erstlw) { lol = lolholen(); lwneu = 1; }
    { WORD v = dosver(); f32ok = (BYTE)((v & 0xFF) > 7 || ((v & 0xFF) == 7 && (v >> 8) >= 10)); }   /* FAT32 ab DOS 7.10 */
    v86 = (BYTE)(smsw() & 1);
    gdtr.b = physbasis + (WORD)gdt;
    if (!v86) unreal();
    eichen();
    if (!keinhc) pci_suche();
    for (i = 0; i < MAXDEV; i++) dev[i].frei = 1;
    for (i = 0; i < nein; i++) { bpbtab[i] = (WORD)bpb0; ein[i].neu = 1; }
    anzahl = nein;
    *((BYTE FAR *)r + 13) = nein;
    *(void FAR * FAR *)((BYTE FAR *)r + 18) = MK_FP(treiberseg, (WORD)bpbtab);
    { void (__interrupt FAR * FAR *v)(void) = (void (__interrupt FAR * FAR *)(void))MK_FP(0, 0x2F * 4);
      cli(); alt2f = *v; *v = (void (__interrupt FAR *)(void))MK_FP(treiberseg, (WORD)int2f); sti(); }
    text("RDUSB: USB-Speicher fuer RD2, Laufwerk $");
    { char t[4]; t[0] = (char)('A' + erstlw); t[1] = nein > 1 ? '-' : '$'; t[2] = (char)('A' + erstlw + nein - 1); t[3] = '$'; text(t); }
    { static char m[] = ", Controller: 0 UHCI, 0 OHCI, 0 EHCI, 0 xHCI\r\n$"; WORD n[5] = { 0 };
      for (i = 0; i < nhc; i++) n[hc[i].typ]++;
      m[14] = (char)('0' + n[1]); m[22] = (char)('0' + n[2]); m[30] = (char)('0' + n[3]); m[38] = (char)('0' + n[4]); text(m); }
    if (v86) text("RDUSB: V86-Modus (EMM386): langsamer Registerzugriff ueber INT 15h\r\n$");
}
