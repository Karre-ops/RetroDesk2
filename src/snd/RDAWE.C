/* RDAWE.C - Sound Blaster AWE32/AWE64 (RDAWE.MOD, verwerfbar, 28.12.2026): FM hoerbar machen. Auf diesen Karten laeuft der FM-Chip durch
 * den Wavetable-Chip EMU8000 und bleibt nach dem Einschalten stumm, bis jemand dessen Kanaele 30 und 31 einrichtet (unter DOS sonst
 * AWEUTIL /S). RDSND laedt das Modul einmal, wenn SB.DRV eine Karte mit 16 Bit und OPL3 meldet, und wirft es gleich wieder weg.
 * Der Chip braucht drei Adressbereiche (620h, A20h, E20h), die Plug-and-Play-Beschreibung der Karte nennt dem BIOS nur den ersten: die
 * beiden anderen werden hier nachgetragen. Karten ohne Plug and Play: E620 hinter [System] SB= (wie in BLASTER). Andere Karten fasst
 * das Modul nicht an.
 * Registerfolge und Tabellen nach sound/isa/sb/emu8000.c aus dem Linux-Kern (GPL-2.0-or-later, (c) Jaroslav Kysela, Steve Ratcliffe,
 * Takashi Iwai). Gemessen am Pentium (ASUS SP97-V, AWARD 4.51PG) mit AWE64 CT4500.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <conio.h>
#include "RD2DRV.H"

static const WORD fa[128] = {
    0x03FF, 0x0030, 0x07FF, 0x0130, 0x0BFF, 0x0230, 0x0FFF, 0x0330, 0x13FF, 0x0430, 0x17FF, 0x0530, 0x1BFF, 0x0630, 0x1FFF, 0x0730,
    0x23FF, 0x0830, 0x27FF, 0x0930, 0x2BFF, 0x0A30, 0x2FFF, 0x0B30, 0x33FF, 0x0C30, 0x37FF, 0x0D30, 0x3BFF, 0x0E30, 0x3FFF, 0x0F30,
    0x43FF, 0x0030, 0x47FF, 0x0130, 0x4BFF, 0x0230, 0x4FFF, 0x0330, 0x53FF, 0x0430, 0x57FF, 0x0530, 0x5BFF, 0x0630, 0x5FFF, 0x0730,
    0x63FF, 0x0830, 0x67FF, 0x0930, 0x6BFF, 0x0A30, 0x6FFF, 0x0B30, 0x73FF, 0x0C30, 0x77FF, 0x0D30, 0x7BFF, 0x0E30, 0x7FFF, 0x0F30,
    0x83FF, 0x0030, 0x87FF, 0x0130, 0x8BFF, 0x0230, 0x8FFF, 0x0330, 0x93FF, 0x0430, 0x97FF, 0x0530, 0x9BFF, 0x0630, 0x9FFF, 0x0730,
    0xA3FF, 0x0830, 0xA7FF, 0x0930, 0xABFF, 0x0A30, 0xAFFF, 0x0B30, 0xB3FF, 0x0C30, 0xB7FF, 0x0D30, 0xBBFF, 0x0E30, 0xBFFF, 0x0F30,
    0xC3FF, 0x0030, 0xC7FF, 0x0130, 0xCBFF, 0x0230, 0xCFFF, 0x0330, 0xD3FF, 0x0430, 0xD7FF, 0x0530, 0xDBFF, 0x0630, 0xDFFF, 0x0730,
    0xE3FF, 0x0830, 0xE7FF, 0x0930, 0xEBFF, 0x0A30, 0xEFFF, 0x0B30, 0xF3FF, 0x0C30, 0xF7FF, 0x0D30, 0xFBFF, 0x0E30, 0xFFFF, 0x0F30 };
static const WORD fb[128] = {
    0x0C10, 0x8470, 0x14FE, 0xB488, 0x167F, 0xA470, 0x18E7, 0x84B5, 0x1B6E, 0x842A, 0x1F1D, 0x852A, 0x0DA3, 0x8F7C, 0x167E, 0xF254,
    0x0000, 0x842A, 0x0001, 0x852A, 0x18E6, 0x8BAA, 0x1B6D, 0xF234, 0x229F, 0x8429, 0x2746, 0x8529, 0x1F1C, 0x86E7, 0x229E, 0xF224,
    0x0DA4, 0x8429, 0x2C29, 0x8529, 0x2745, 0x87F6, 0x2C28, 0xF254, 0x383B, 0x8428, 0x320F, 0x8528, 0x320E, 0x8F02, 0x1341, 0xF264,
    0x3EB6, 0x8428, 0x3EB9, 0x8528, 0x383A, 0x8FA9, 0x3EB5, 0xF294, 0x3EB7, 0x8474, 0x3EBA, 0x8575, 0x3EB8, 0xC4C3, 0x3EBB, 0xC5C3,
    0x0000, 0xA404, 0x0001, 0xA504, 0x141F, 0x8671, 0x14FD, 0x8287, 0x3EBC, 0xE610, 0x3EC8, 0x8C7B, 0x031A, 0x87E6, 0x3EC8, 0x86F7,
    0x3EC0, 0x821E, 0x3EBE, 0xD208, 0x3EBD, 0x821F, 0x3ECA, 0x8386, 0x3EC1, 0x8C03, 0x3EC9, 0x831E, 0x3ECA, 0x8C4C, 0x3EBF, 0x8C55,
    0x3EC9, 0xC208, 0x3EC4, 0xBC84, 0x3EC8, 0x8EAD, 0x3EC8, 0xD308, 0x3EC2, 0x8F7E, 0x3ECB, 0x8219, 0x3ECB, 0xD26E, 0x3EC5, 0x831F,
    0x3EC6, 0xC308, 0x3EC3, 0xB2FF, 0x3EC9, 0x8265, 0x3EC9, 0x8319, 0x1342, 0xD36E, 0x3EC7, 0xB3FF, 0x0000, 0x8365, 0x1420, 0x9570 };
static const BYTE fbm[16] = {
    0x00, 0xA0, 0xA0, 0xA0, 0xA0, 0xA0, 0xA0, 0xA0, 0xA0, 0x28, 0xA0, 0x8A, 0x20, 0x88, 0x28, 0x08 };

static WORD io;                                   /* 620h; Daten 1 und 2 bei +400h, Daten 3 und Zeiger bei +800h */
static void reg(WORD r, WORD k) { outpw(io + 0x802, r << 5 | k); }
static void ww(WORD p, WORD r, WORD k, WORD v) { reg(r, k); outpw(io + p, v); }
static void wd(WORD p, WORD r, WORD k, DWORD v) { reg(r, k); outpw(io + p, (WORD)v); outpw(io + p + 2, (WORD)(v >> 16)); }
static WORD rw(WORD p, WORD r, WORD k) { reg(r, k); return inpw(io + p); }
static BYTE da(void) { return (BYTE)((rw(0x400, 1, 29) & 0x7E) == 0x58 && (rw(0x400, 1, 30) & 3) == 3); }
static void feld(BYTE n)                          /* Programm der Ausgabestufe: 4 mal 128 Worte, Paare unterscheiden sich nur im obersten Bit */
{
    WORD i, v;
    for (i = 0; i < 128; i++) {
        v = n < 2 ? fa[i] : fb[i];
        if (n == 1 ? i & 1 : n == 3 && fbm[i >> 3] >> (i & 7) & 1) v ^= 0x8000;
        ww(i & 32 ? 0x402 : 0x400, i & 64 ? 3 : 2, i & 31, v);
    }
}
static void einrichten(void)
{
    WORD i, k, t;
    ww(0x400, 1, 29, 0x0059); ww(0x400, 1, 30, 0x0020); ww(0x400, 1, 31, 0);   /* Grundeinstellung, Ausgang aus */
    for (k = 0; k < 32; k++) ww(0x400, 5, k, 0x80);                           /* Huellkurven aus */
    for (k = 0; k < 32; k++) {
        ww(0x400, 4, k, 0); ww(0x400, 6, k, 0); ww(0x400, 7, k, 0);
        for (i = 4; i < 8; i++) ww(0x402, i, k, 0);
        for (i = 0; i < 6; i++) ww(0x800, i, k, 0);
        wd(0, 1, k, 0); wd(0, 3, k, 0); wd(0, 6, k, 0); wd(0, 7, k, 0); wd(0x400, 0, k, 0); wd(0, 0, k, 0); wd(0, 2, k, 0);
    }
    for (i = 20; i < 24; i++) wd(0x400, 1, i, 0);                             /* DMA-Adressen */
    feld(0);
    t = rw(0x402, 1, 27); for (i = 0; i < 60000 && inpw(io + 0x402) - t < 1024; i++) ;   /* 1024 Takte der Karte: 23 ms */
    feld(1); feld(2);
    wd(0x400, 1, 9, 0); wd(0x400, 1, 10, 0x83); wd(0x400, 1, 13, 0x8000);
    feld(3);
    for (k = 30; k < 32; k++) {                                               /* 30 links, 31 rechts: Durchgang fuer den FM-Chip */
        i = k == 30 ? 0xFFE0 : 0xFFF0;
        ww(0x400, 5, k, 0x80); wd(0, 6, k, (k == 30 ? 0xFFFF0000UL : 0x00FF0000UL) | i); wd(0, 7, k, 0x00FF0008UL + i); wd(0, 1, k, 0);
        wd(0, 0, k, k == 30 ? 0 : 0x8000); wd(0x400, 0, k, 0x00FF0003UL + i);
    }
    ww(0, 1, 30, 0);
    for (i = 0; i < 60000 && !(inpw(io + 0x802) & 0x1000); i++) ;
    for (i = 0; i < 60000 && inpw(io + 0x802) & 0x1000; i++) ;
    ww(0, 1, 30, 0x4828); outp(io + 0x802, 0x3C); outp(io + 0x400, 0);
    wd(0, 3, 30, 0x8000FFFFUL); wd(0, 3, 31, 0x8000FFFFUL);
    ww(0x400, 1, 31, 4);                                                      /* Ausgang an */
}
static void pnp(BYTE r, BYTE v) { outp(0x279, r); outp(0xA79, v); }
static void bereiche(WORD ort)                    /* Karte wecken, die drei Adressen eintragen, wieder schlafen legen */
{
    WORD i; BYTE t;
    outp(0x279, 0); outp(0x279, 0);
    for (i = 0, t = 0x6A; i < 32; i++) { outp(0x279, t); t = (BYTE)(t >> 1 | ((t ^ t >> 1) & 1) << 7); }
    pnp(3, (BYTE)(ort >> 8)); pnp(7, (BYTE)ort); pnp(0x30, 0);
    for (i = 0; i < 3; i++) { pnp((BYTE)(0x60 + 2 * i), (BYTE)((io >> 8) + 4 * i)); pnp((BYTE)(0x61 + 2 * i), (BYTE)io); }
    pnp(0x30, 1); pnp(2, 2);
}
static WORD suche(void)                           /* AWE-Teil (CTL002x) in der Geraeteliste; Ort oder 0 */
{
    HMOD m = ModLoad("?RDGERAT.MOD"); HMEM h; HWGERAET FAR *g; WORD i, n, r = 0;
    if (!m) return 0;
    if ((h = MemAlloc(40 * (DWORD)sizeof *g, MEM_FIXED)) != 0) {
        g = (HWGERAET FAR *)MemLock(h); n = ((GERSUCHE)ModProc(m, 1))("", g, 40, sizeof *g, 0);
        for (i = 0; i < n; i++, g++) if (g->bus == HK_PNP && g->hst == HK_EISA('C', 'T', 'L') && (g->ger & 0xFFF0) == 0x20) { r = g->ort; io = g->aus || g->io < 0x600 ? 0x620 : g->io; break; }
        MemFree(h);
    }
    ModFree(m);
    return r;
}
static WORD RDEXPORT awe(LPCSTR sb)               /* sb: Wert von [System] SB=; 1 = AWE gefunden, FM geht */
{
    WORD ort = 0;
    for (io = 0; *sb; sb++) if ((*sb & 0xDF) == 'E') { while (*++sb >= '0' && *sb <= '9') io = io << 4 | (*sb - '0'); break; }
    if (io < 0x600 || io > 0x6E0) { if (!(ort = suche())) return 0; }
    if (!da() && ort) bereiche(ort);
    ww(0x400, 1, 29, 0x0059); ww(0x400, 1, 30, 0x0020);
    if (!da()) { DbgPrint("RDAWE: EMU8000 antwortet nicht"); return 0; }
    if (rw(0, 7, 30) != 0xFFE8 || rw(0x400, 1, 31) != 4) einrichten();       /* sonst schon eingerichtet (RD2 neu gestartet, AWEUTIL) */
    DbgHex("RDAWE: FM ueber EMU8000", io);
    return 1;
}
static void RDEXPORT ende(void) { }
static struct { WORD n; FARPROC f[2]; } ext = { 2, { (FARPROC)ende, (FARPROC)awe } };
void FAR * RDAPI RdModInit(void) { return &ext; }
