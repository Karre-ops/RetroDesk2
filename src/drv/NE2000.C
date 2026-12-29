/* NE2000.C - Netzkarten mit DP8390 und 16 KB Puffer (NE2000 ISA, RTL8029 und andere PCI-Nachbauten), 24.12.2026.
 * Erster Treiber der neuen Schnittstelle (docs/HARDWARE.md): NETDRV, Dienste von RDTREIB.MOD, kein DOS, kein BIOS, kein Interrupt.
 * Ankommendes puffert die Karte selbst (Ring 46h..80h, 14,5 KB), RDTCP holt es mit recv() ab.
 * Gebaut nach dem Datenblatt DP8390D/NS32490D. SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <conio.h>
#pragma intrinsic(inp, outp, inpw, outpw)
#include "RD2.H"
#include "RD2DRV.H"
#include "HWB.H"

#define CR    0x00
#define ISR   0x07
#define DATEN 0x10
#define RESET 0x1F
#define SENDE 0x40                                /* Seiten zu 256 Bytes: 6 zum Senden, der Rest Empfang */
#define VORN  0x46
static const RDDIENST FAR *d;
static WORD io; static BYTE wort, hinten = 0x80, naechste, an, haengt; static BYTE mac[6];

void lies8(WORD port, BYTE FAR *z, WORD n);
#pragma aux lies8 = "cld" "l1: in al,dx" "stosb" "loop l1" parm [dx] [es di] [cx] modify [ax]
void schr8(WORD port, const BYTE FAR *q, WORD n);
/* [es si], nicht [ax si]: dort waere SI das Segment */
#pragma aux schr8 = "push ds" "push es" "pop ds" "cld" "l1: lodsb" "out dx,al" "loop l1" "pop ds" parm [dx] [es si] [cx] modify [ax]
void lies16(WORD port, BYTE FAR *z, WORD n);      /* nur ab 286 benutzt */
#pragma aux lies16 = ".286" "cld" "rep insw" parm [dx] [es di] [cx]
void schr16(WORD port, const BYTE FAR *q, WORD n);
#pragma aux schr16 = ".286" "push ds" "push es" "pop ds" "cld" "rep outsw" "pop ds" parm [dx] [es si] [cx]
static void o(WORD r, BYTE v) { outp(io + r, v); }
static BYTE i(WORD r) { return (BYTE)inp(io + r); }
static void fern(WORD a, WORD n, BYTE art)        /* Zugriff auf den Kartenspeicher vorbereiten: 0Ah lesen, 12h schreiben */
{
    o(CR, 0x22); o(ISR, 0x40); o(0x0A, (BYTE)n); o(0x0B, (BYTE)(n >> 8)); o(0x08, (BYTE)a); o(0x09, (BYTE)(a >> 8)); o(CR, art);
}
static void hole(WORD a, BYTE FAR *z, WORD n)     /* a..a+n-1 ohne Umbruch */
{
    if (!n) return;
    if (wort) {                                   /* ungerade: das letzte Byte einzeln, der Puffer des Rufers endet dort */
        fern(a, (n + 1) & ~1, 0x0A); if (n > 1) lies16(io + DATEN, z, n >> 1);
        if (n & 1) z[n - 1] = (BYTE)inpw(io + DATEN);
    } else { fern(a, n, 0x0A); lies8(io + DATEN, z, n); }
    o(CR, 0x22);
}
static void einrichten(void)                      /* Ring leeren, Karte an */
{
    WORD k;
    o(CR, 0x21); o(0x0E, wort ? 0x49 : 0x48); o(0x0A, 0); o(0x0B, 0);
    o(0x0C, 0x20); o(0x0D, 2);                    /* noch nichts empfangen, Schleife */
    o(0x01, VORN); o(0x02, hinten); o(0x03, VORN); o(0x04, SENDE);
    o(ISR, 0xFF); o(0x0F, 0);                     /* keine Interrupts */
    o(CR, 0x61); for (k = 0; k < 6; k++) o(1 + k, mac[k]); for (k = 8; k < 16; k++) o(k, 0);
    naechste = VORN + 1; o(0x07, naechste);
    o(CR, 0x22); o(0x0D, 0); o(0x0C, 0x04);       /* eigene Adresse und Rundrufe */
    haengt = 0;
}
static BYTE karte(WORD p)                         /* zuruecksetzen, Adresse lesen; 1 = da */
{
    static BYTE pr[32]; WORD k; BYTE dopp = 1;
    io = p; if (i(CR) == 0xFF) return 0;
    o(RESET, i(RESET)); for (k = 0; k < 50 && !(i(ISR) & 0x80); k++) d->warte(100);
    o(CR, 0x21); d->warte(2000);                  /* laufendes Paket abwarten */
    if ((i(CR) & 0x3F) != 0x21) return 0;
    o(0x0E, 0x48); o(0x0A, 0); o(0x0B, 0); o(0x0C, 0x20); o(0x0D, 2); o(ISR, 0xFF); o(0x0F, 0);
    wort = 0; hole(0, pr, 32);
    for (k = 0; k < 32; k += 2) if (pr[k] != pr[k + 1]) dopp = 0;
    if (!dopp) return 0;                          /* 8-Bit-Karten (NE1000) haben einen anderen Speicher: nicht unterstuetzt */
    for (k = 0; k < 6; k++) mac[k] = pr[2 * k];
    for (k = 0; k < 6 && !mac[k]; k++) ;
    if (k == 6 || (mac[0] & 1)) return 0;         /* leer oder Gruppenadresse (auch FF): kein Netz-PROM */
    wort = (BYTE)((d->bus & RDB_AT) && !(pr[28] == 'B' && pr[30] == 'B'));   /* XT oder 8-Bit-Steckplatz (Kennung BB statt WW): nur Bytes */
    if (wort) {                                   /* nicht jede Karte meldet den Steckplatz: Kartenspeicher mit Woertern pruefen */
        static const BYTE mu[8] = { 'R', 'D', 0x55, 0xAA, 0, 0xFF, 0x3C, 0xC3 }; static BYTE rt[8];
        o(0x0E, 0x49); fern(SENDE << 8, 8, 0x12); schr16(io + DATEN, mu, 4); d->warte(100); o(CR, 0x22);
        hole(SENDE << 8, rt, 8);
        for (k = 0; k < 8; k++) if (rt[k] != mu[k]) wort = 0;
    }
    return 1;
}
static WORD nimm(WORD p)                          /* 1 = Karte da, ihre Ports gehoeren uns */
{
    if (d->nimm("NE2000.DRV", KN_PORT, p, 32, 0)) return 0;
    if (karte(p)) return 1;
    d->gib(KN_PORT, p); return 0;
}
static const HWID FAR *kenn(WORD FAR *n);
static WORD RDEXPORT n_init(WORD param)           /* param: Port der ISA-Karte, 0 = 300h; eine PCI-Karte geht vor (PnP-Karten: den Port traegt RDHW beim Installieren ein) */
{
    static RDPCI g; const HWID FAR *k; WORD n, j;
    if (!d) return RD_ERR_VERSION;                /* ohne RDTREIB geladen */
    an = 0;
    for (k = kenn(&n), j = 0; j < n; j++) if (k[j].bus == HK_PCI && !d->pcisuche(k[j].hst, k[j].ger, 0, &g) && (g.bar[0] & 1)) {
        d->pcischr(g.ort, 4, d->pcilies(g.ort, 4) & ~4 | 1);   /* Ports an, falls das BIOS sie nicht freigibt; den Bus braucht sie nicht */
        if (nimm((WORD)g.bar[0] & 0xFFE0)) break;
    }
    if (j == n && !nimm(param ? param : 0x300)) return RD_ERR_NOTFOUND;
    einrichten(); an = 1;
    return 0;
}
static void RDEXPORT n_done(void) { if (an) { o(CR, 0x21); o(0x0A, 0); o(0x0B, 0); o(0x0F, 0); o(ISR, 0xFF); an = 0; d->gib(KN_PORT, io); } }
static WORD RDEXPORT n_mac(BYTE FAR *m) { WORD k; for (k = 0; k < 6; k++) m[k] = mac[k]; return an ? 0 : RD_ERR_NOTSUP; }
static WORD RDEXPORT n_send(const BYTE FAR *f, WORD n)
{
    WORD k, l = (n + 1) & ~1;
    if (!an || n > 1514) return RD_ERR_NOTSUP;
    for (k = 0; k < 200 && (i(CR) & 4); k++) d->warte(10);      /* voriges Paket: hoechstens 1,2 ms, mit Kollisionen mehr */
    if (i(CR) & 4) {                              /* belegtes Netz, Kollisionen: das laufende Paket behalten, TCP wiederholt dieses */
        if (++haengt > 100) einrichten();         /* geht gar nichts mehr hinaus: Karte neu anfangen */
        return RD_ERR_BUSY;
    }
    haengt = 0;
    fern(SENDE << 8, l, 0x12);
    if (wort) schr16(io + DATEN, f, l >> 1); else schr8(io + DATEN, f, l);
    for (k = 0; k < 100 && !(i(ISR) & 0x40); k++) d->warte(10);
    if (!(i(ISR) & 0x40)) { einrichten(); return RD_ERR_TIMEOUT; }
    o(ISR, 0x4A);                                 /* auch PTX, TXE: der Ueberlauf muss wissen, ob dieses Paket hinausging */
    if (n < 60) n = 60;
    o(0x05, (BYTE)n); o(0x06, (BYTE)(n >> 8)); o(CR, 0x26);
    return 0;
}
static WORD RDEXPORT n_recv(BYTE FAR *z, WORD max)
{
    static BYTE k[4]; WORD n, t, a; BYTE c, voll = 0, nochmal = 0; short w;
    if (!an) return 0;
    if (i(ISR) & 0x10) {                          /* Ring voll, Ablauf nach Datenblatt: anhalten, Schleife, ein Paket holen, wieder an */
        nochmal = (BYTE)(i(CR) & 4); o(CR, 0x21); d->warte(2000);
        if (i(ISR) & 0x0A) nochmal = 0;           /* das laufende Paket ging noch hinaus */
        o(0x0A, 0); o(0x0B, 0); o(0x0D, 2); o(CR, 0x22); voll = 1;
    }
    for (w = 0; w < 32; w++) {                    /* Unbrauchbares ueberspringen, aber nicht endlos */
        o(CR, 0x62); c = i(0x07); o(CR, 0x22);
        if (c == naechste && !voll) return 0;     /* nach einem Ueberlauf heisst gleich: ganz voll */
        hole(naechste << 8, k, 4);
        n = (k[2] | k[3] << 8) - 4; t = naechste + ((n + 4 + 255) >> 8); if (t >= hinten) t -= hinten - VORN;
        if (c < VORN || c >= hinten || k[1] < VORN || k[1] >= hinten || n < 14 || n > 1518 || (k[1] != t && k[1] != (t + 1 >= hinten ? VORN : t + 1)))
            { einrichten(); return 0; }           /* Kopf passt nicht: Ring neu */
        a = 0;
        if ((k[0] & 1) && n <= max) {
            WORD p = (naechste << 8) + 4, r = (hinten << 8) - p;
            if (r > n) r = n;
            hole(p, z, r); hole(VORN << 8, z + r, n - r); a = n;
        }
        naechste = k[1]; o(0x03, naechste == VORN ? hinten - 1 : naechste - 1);
        if (voll) { o(ISR, 0x10); o(0x0D, 0); voll = 0; if (nochmal) o(CR, 0x26); }   /* vor dem naechsten Senden wieder auf die Leitung */
        if (a) return a;
    }
    return 0;
}
static NETDRV tab = { { { 'R', 'D', 'R', 'V' }, DRV_NET, 0x0100, sizeof(NETDRV), "NE2000", n_init, n_done }, n_mac, n_send, n_recv };
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
static WORD RDEXPORT DrvDienst(const RDDIENST FAR *x)
{
    if (x->version >> 8 != 1 || x->groesse < sizeof(RDDIENST)) return RD_ERR_VERSION;
    d = x; return 0;
}
HWK_ANF(8)
    HWK_PCI(0x10EC, 0x8029, HT_EMULATOR), HWK_PCI(0x1050, 0x0940, HT_UNGEPRUEFT), HWK_PCI(0x11F6, 0x1401, HT_UNGEPRUEFT),
    HWK_PCI(0x8E2E, 0x3000, HT_UNGEPRUEFT), HWK_PCI(0x4A14, 0x5000, HT_UNGEPRUEFT), HWK_PCI(0x1106, 0x0926, HT_UNGEPRUEFT),
    HWK_PCI(0x10BD, 0x0E34, HT_UNGEPRUEFT), HWK_PNP('P', 'N', 'P', 0x80D6, HT_EMULATOR)
HWK_ENDE
static const HWID FAR *kenn(WORD FAR *n) { *n = hwk.n; return hwk.id; }
HWB4(HB_NETZ, HE_HAND, 0, "NE2000 (ISA, PCI)", "Netz", "Adapter", "NE2000.DRV", 0, HV_KEINE, 0, 0)
