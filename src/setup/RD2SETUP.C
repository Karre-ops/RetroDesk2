/* RD2SETUP.C - Einrichtung und Installation von RetroDesk 2.
 * Eigenes DOS-Programm (Textmodus, laeuft ab DOS 3 ohne RetroDesk). Erkennt die Hardware
 * EINMAL, zeigt sie als Liste, laesst jeden Wert aendern und schreibt [System] in RD2.INI.
 * RD2.EXE selbst tastet nichts mehr ab, es liest nur RD2.INI (und ruft dieses Programm
 * beim allerersten Start auf, wenn RD2.INI fehlt).
 *   RD2SETUP          Liste, Aendern, Speichern, Installieren
 *   RD2SETUP /ERST    wie oben, mit Hinweis "erster Start" (ruft RD2.EXE)
 *   RD2SETUP /AUTO    nur erkennen und speichern, ohne Rueckfrage (Tests, Stapeldateien)
 * Maus: heute nutzt RD2 den DOS-Treiber (INT 33h). Die Maus-Hardware wird trotzdem schon
 * erkannt und als MausHW= gespeichert, fuer den eigenen Treiber MAUS.DRV. */
#include <string.h>
#include <dos.h>
#include <conio.h>
#include "SETLIB.H"
#include "ORDNER.H"
#include "INIRAM.H"

typedef unsigned char BYTE; typedef unsigned short WORD; typedef unsigned long DWORD;
extern WORD rd_cpudet(void);
extern WORD rd_fpudet(WORD cpu);
#pragma aux rd_cpudet "_*" modify [ax bx cx dx];
#pragma aux rd_fpudet "_*" parm [ax] modify [ax bx cx dx];

/* ---- Bildschirm (BIOS, 80x25) ------------------------------------------------ */
static union REGS r;
static BYTE attr = 0x07;
/* Bildschirm direkt im Textspeicher (29.10.2026: BIOS-Ausgabe Zeichen fuer Zeichen war auf dem 8086 sehr langsam,
 * je Taste rund 5000 INT-10h-Aufrufe). Ohne 80-Spalten-Textmodus weiter ueber das BIOS. */
static WORD far *vid; static int cx, cy;
static void vinit(void)
{
    r.h.ah = 0x0F; int86(0x10, &r, &r);
    vid = (r.h.al <= 3 || r.h.al == 7) && r.h.ah == 80
        ? (WORD far *)MK_FP(r.h.al == 7 ? 0xB000 : 0xB800, *(WORD far *)MK_FP(0x40, 0x4E)) : 0;
}
static void gotoxy(int x, int y) { cx = x; cy = y; r.h.ah = 2; r.h.bh = 0; r.h.dl = (BYTE)x; r.h.dh = (BYTE)y; int86(0x10, &r, &r); }
static void putch_a(char c)                     /* Zeichen an (cx, cy), Cursor nur logisch weiter */
{
    if (vid) { if (cx < 80 && cy < 25) vid[cy * 80 + cx] = (WORD)((attr << 8) | (BYTE)c); cx++; return; }
    r.h.ah = 9; r.h.al = (BYTE)c; r.h.bh = 0; r.h.bl = attr; r.x.cx = 1; int86(0x10, &r, &r);
    gotoxy(cx + 1, cy);
}
static void puts_a(const char *s) { while (*s) putch_a(*s++); if (vid) gotoxy(cx, cy); }
static void zeile(int y, const char *s)          /* ganze Zeile, Rest mit Leerzeichen */
{
    int n = 0; gotoxy(0, y);
    while (*s && n < 80) { putch_a(*s++); n++; }
    while (n++ < 80) putch_a(' ');
}
static void cls(void) { vinit(); r.x.ax = 0x0600; r.h.bh = 0x07; r.x.cx = 0; r.x.dx = 0x184F; int86(0x10, &r, &r); gotoxy(0, 0); }
static WORD taste(void) { r.h.ah = 0; int86(0x16, &r, &r); return r.x.ax; }
#define T_HOCH 0x4800
#define T_RUNTER 0x5000
#define T_ENTER 0x1C0D
#define T_ESC   0x011B
#define T_LINKS 0x4B00
#define T_RECHTS 0x4D00
#define T_BS    0x0E08

/* ---- Zeit ---------------------------------------------------------------------- */
static volatile DWORD __far *tick = (DWORD __far *)MK_FP(0x40, 0x6C);
static void ticks(WORD n) { DWORD t = *tick; while (*tick - t < n) ; }   /* 1 Tick = 55 ms */

/* ---- Erkennung ----------------------------------------------------------------- */
static WORD cpu, fpu, dosv, konvkb, xmskb, umbkb, quelle_vga16, quelle_vesa, hw_vesa;
static BYTE hw_vga, hw_ega, hw_hgc, hw_cga, hw_adlib, hw_ps2, hw_sb;
static char sbwert[24] = "A220 I5 D1", sbanz[40];
static WORD pkt_int;                              /* Paketreiber-Interrupt, 0 = keiner */
static char mausinfo[40], mauswert[16];
static const char *cpuname[] = { "8088", "8086", "V20/V30", "80186", "80286", "80386", "80486", "Pentium" };

static int int33_da(void)
{
    BYTE __far * __far *v = (BYTE __far * __far *)MK_FP(0, 0x33 * 4);
    if (!*v || **v == 0xCF) return 0;
    r.x.ax = 0; int86(0x33, &r, &r);
    return r.x.ax == 0xFFFF;
}
static int hgc_da(void)                           /* Bit 7 von 3BAh wechselt bei Hercules */
{
    BYTE a = (BYTE)(inp(0x3BA) & 0x80); WORD i;
    for (i = 0; i < 30000; i++) if ((inp(0x3BA) & 0x80) != a) return 1;
    return 0;
}
static int crtc_da(WORD p)                        /* CRTC antwortet: Cursorregister schreiben/lesen */
{
    BYTE alt, neu;
    outp(p, 0x0F); alt = (BYTE)inp(p + 1);
    outp(p + 1, 0x5A); neu = (BYTE)inp(p + 1);
    outp(p + 1, alt);
    return neu == 0x5A;
}
static void grafik_erkennen(void)
{
    WORD equip;
    hw_vga = hw_ega = hw_hgc = hw_cga = 0;
    r.x.ax = 0x1A00; int86(0x10, &r, &r);
    if (r.h.al == 0x1A && (r.h.bl == 7 || r.h.bl == 8)) hw_vga = 1;
    if (hw_vga) {                                 /* VBE da? (INT 10h 4F00h, Block mit "VESA") */
        static char vb[512]; struct SREGS sr; segread(&sr);
        sr.es = FP_SEG((char far *)vb); r.x.di = FP_OFF((char far *)vb); r.x.ax = 0x4F00; int86x(0x10, &r, &r, &sr);
        hw_vesa = (WORD)(r.x.ax == 0x004F && !_fmemcmp(vb, "VESA", 4));
    }
    if (!hw_vga) { r.h.ah = 0x12; r.h.bl = 0x10; int86(0x10, &r, &r); if (r.h.bl != 0x10) hw_ega = 1; }
    int86(0x11, &r, &r); equip = r.x.ax;
    if ((equip & 0x30) == 0x30) hw_hgc = (BYTE)hgc_da();
    else if (!hw_vga && !hw_ega) hw_cga = (BYTE)crtc_da(0x3D4);
    if (hw_vga || hw_ega) hw_cga = 1;             /* Modus 6 kann jede EGA/VGA */
}
static int adlib_reg(BYTE reg, BYTE val)
{
    int i;
    outp(0x388, reg); for (i = 0; i < 6; i++) inp(0x388);
    outp(0x389, val); for (i = 0; i < 35; i++) inp(0x388);
    return 0;
}
static int dsp_da(WORD b)                         /* DSP-Reset: 1 an b+6, kurz warten, 0, dann AAh an b+0Ah */
{
    WORD i, j;
    outp(b + 6, 1); for (i = 0; i < 16; i++) inp(b + 6);
    outp(b + 6, 0);
    for (j = 0; j < 4; j++) for (i = 0; i < 0x4000; i++) if (inp(b + 0x0E) & 0x80) { if (inp(b + 0x0A) == 0xAA) return 1; break; }
    return 0;
}
static void sb_erkennen(void)                     /* BLASTER=A220 I5 D1 ... oder Ports 220h..280h abfragen */
{
    const char far *e = umgebung("BLASTER="); WORD a = 0, irq = 5, dma = 1, b;
    while (e && *e) {
        char c = (char)(*e & 0xDF); e++;
        if (c == 'A') a = zahl(&e, 16);
        else if (c == 'I') irq = zahl(&e, 10);
        else if (c == 'D') dma = zahl(&e, 10);
        else while (*e && *e != ' ') e++;
        while (*e == ' ') e++;
    }
    if (a && !dsp_da(a)) a = 0;
    for (b = 0x220; !a && b <= 0x280; b += 0x20) if (dsp_da(b)) a = b;
    hw_sb = (BYTE)(a != 0);
    if (!a) a = 0x220;
    sprintf(sbwert, "A%X I%u D%u", a, irq, dma);
    sprintf(sbanz, "%Xh, IRQ %u, DMA %u%s", a, irq, dma, hw_sb ? "" : " (nicht erkannt)");
}
static void klang_erkennen(void)                  /* AdLib: Zeitgeber 1 starten, Statusbits pruefen */
{
    BYTE s1, s2; int i;
    adlib_reg(4, 0x60); adlib_reg(4, 0x80);
    s1 = (BYTE)inp(0x388);
    adlib_reg(2, 0xFF); adlib_reg(4, 0x21);
    for (i = 0; i < 200; i++) inp(0x388);         /* > 80 us */
    s2 = (BYTE)inp(0x388);
    adlib_reg(4, 0x60); adlib_reg(4, 0x80);
    hw_adlib = (BYTE)((s1 & 0xE0) == 0 && (s2 & 0xE0) == 0xC0);
    sb_erkennen();
}
static int inport_da(WORD b)                      /* ID-Register: abwechselnd DEh und Version */
{
    BYTE a = (BYTE)inp(b + 2), c = (BYTE)inp(b + 2), d = (BYTE)inp(b + 2);
    return (a == 0xDE && d == 0xDE && c != 0xDE) || (c == 0xDE && a != 0xDE && d != 0xDE);
}
static int logibus_da(WORD b)                     /* 8255: Signatur in Port B schreiben und lesen */
{
    outp(b + 3, 0x91); outp(b + 1, 0xA5);
    if (inp(b + 1) != 0xA5) return 0;
    outp(b + 1, 0x5A);
    if (inp(b + 1) != 0x5A) return 0;
    outp(b + 2, 0x10);                            /* Interrupt der Karte aus */
    return 1;
}
static int seriell_da(WORD p)                     /* Microsoft-Protokoll: nach DTR/RTS meldet sich die Maus mit 'M' */
{
    BYTE lcr = (BYTE)inp(p + 3), mcr = (BYTE)inp(p + 4), c; int ok = 0; DWORD t;
    outp(p + 3, 0x80); outp(p, 0x60); outp(p + 1, 0); outp(p + 3, 0x02);   /* 1200 Baud, 7N1 */
    outp(p + 1, 0); outp(p + 4, 0); ticks(3);
    while (inp(p + 5) & 1) inp(p);
    outp(p + 4, 0x03);
    for (t = *tick; *tick - t < 6 && !ok; )
        if (inp(p + 5) & 1) { c = (BYTE)inp(p); if (c == 'M') ok = 1; }
    outp(p + 4, mcr); outp(p + 3, lcr);
    return ok;
}
static void maus_erkennen(void)
{
    WORD __far *com = (WORD __far *)MK_FP(0x40, 0); int i; struct SREGS sr;
    hw_ps2 = 0;
    if (int33_da()) {                             /* RDMAUS schon geladen (Startdiskette): Art und IRQ abfragen */
        r.x.ax = 0x4D; int86x(0x33, &r, &r, &sr);
        if (_fmemcmp(MK_FP(sr.es, r.x.di), "RDMS", 4) == 0) {
            r.x.ax = 0x24; int86(0x33, &r, &r);
            switch (r.h.ch) {
            case 1: strcpy(mausinfo, "Busmaus (RDMAUS)"); strcpy(mauswert, "BUS:23C"); return;
            case 2: sprintf(mauswert, "SERIELL:COM%d", r.h.cl == 3 ? 2 : 1); sprintf(mausinfo, "serielle Maus an COM%c (RDMAUS)", mauswert[11]); return;
            case 3: strcpy(mausinfo, "Busmaus InPort (RDMAUS)"); strcpy(mauswert, "INPORT:23C"); return;
            case 4: strcpy(mausinfo, "PS/2-Maus (RDMAUS)"); strcpy(mauswert, "PS2"); return;
            }
        }
        strcpy(mausinfo, "eigener Treiber (INT 33h) geladen"); strcpy(mauswert, "DOS"); return;
    }
    strcpy(mauswert, "KEINE");
    if (inport_da(0x23C)) { strcpy(mausinfo, "Busmaus InPort 23Ch"); strcpy(mauswert, "INPORT:23C"); return; }
    if (inport_da(0x238)) { strcpy(mausinfo, "Busmaus InPort 238h"); strcpy(mauswert, "INPORT:238"); return; }
    if (logibus_da(0x23C)) { strcpy(mausinfo, "Busmaus Logitech 23Ch"); strcpy(mauswert, "BUS:23C"); return; }
    for (i = 0; i < 4; i++)
        if (com[i] && seriell_da(com[i])) {
            sprintf(mausinfo, "serielle Maus an COM%d", i + 1); sprintf(mauswert, "SERIELL:COM%d", i + 1); return;
        }
    if (cpu >= 4) {                               /* PS/2 ueber das BIOS: initialisieren, zuruecksetzen = Maus steckt */
        r.x.ax = 0xC205; r.h.bh = 3; int86(0x15, &r, &r);
        if (!r.x.cflag && !r.h.ah) { r.x.ax = 0xC201; int86(0x15, &r, &r); }
        if (!r.x.cflag && !r.h.ah) { r.x.ax = 0xC200; r.h.bh = 0; int86(0x15, &r, &r); hw_ps2 = 1; strcpy(mausinfo, "PS/2-Maus"); strcpy(mauswert, "PS2"); return; }
    }
    strcpy(mausinfo, "keine gefunden");
}
static void netz_erkennen(void)                   /* Paketreiber: "PKT DRVR" 3 Bytes hinter dem Einsprung */
{
    WORD i;
    pkt_int = 0;
    for (i = 0x60; i <= 0x80 && !pkt_int; i++) {
        char __far * __far *v = (char __far * __far *)MK_FP(0, i * 4);
        if (*v && _fmemcmp(*v + 3, "PKT DRVR", 8) == 0) pkt_int = i;
    }
}
/* 3D-Karte (PLAN_32BIT Schritt 1, 19.11.2026): PCI-BIOS (INT 1Ah B1xxh), erst ab 386. 3dfx hat Vorrang (Glide zuerst). */
static WORD d3_v, d3_d; static BYTE d3_typ;
static const char *const d3wert[] = { "KEINE", "VOODOO1", "VOODOO2", "BANSHEE", "VOODOO3", "VOODOO4", "RAGE", "RAGE128", "ATI", "RIVA128", "TNT", "NVIDIA" };
static const char *const d3anz[] = { "keine (Software)", "3dfx Voodoo 1", "3dfx Voodoo 2", "3dfx Banshee", "3dfx Voodoo 3", "3dfx Voodoo 4/5",
                                     "ATI Rage", "ATI Rage 128", "ATI (neuer)", "nVidia Riva 128", "nVidia TNT", "nVidia (neuer)" };
static WORD pciwort(WORD bd, WORD reg) { r.x.ax = 0xB109; r.x.bx = bd; r.x.di = reg; int86(0x1A, &r, &r); return r.x.cflag ? 0xFFFF : r.x.cx; }
static void d3_erkennen(void)
{
    WORD b, nb, df, v, d, k, bd; BYTE t;
    d3_typ = 0; d3_v = d3_d = 0;
    if (cpu < 5) return;
    r.x.ax = 0xB101; r.x.di = 0; int86(0x1A, &r, &r);
    if (r.x.cflag || r.h.ah || r.x.dx != 0x4350) return;   /* EDX = "PCI " */
    nb = r.h.cl;
    for (b = 0; b <= nb && b < 8; b++) for (df = 0; df < 256; df++) {
        bd = (b << 8) | df;
        if ((v = pciwort(bd, 0)) == 0xFFFF) { if (!(df & 7)) df += 7; continue; }   /* kein Geraet: alle Funktionen auslassen */
        k = pciwort(bd, 10) >> 8;                 /* Klasse 03 Anzeige, 04 Multimedia (Voodoo 1/2) */
        if (k != 3 && k != 4) continue;
        d = pciwort(bd, 2); t = 0;
        if (v == 0x121A) t = d == 1 ? 1 : d == 2 ? 2 : d == 3 ? 3 : d == 5 ? 4 : d >= 9 ? 5 : 0;
        else if (k != 3) continue;
        else if (v == 0x1002) t = (d >= 0x4742 && d <= 0x475A) || (d >= 0x4C42 && d <= 0x4C54 && d != 0x4C45 && d != 0x4C46) || (d >= 0x5654 && d <= 0x5656) ? 6
                              : (d >= 0x5041 && d <= 0x5058) || (d >= 0x5245 && d <= 0x524C) || (d >= 0x5345 && d <= 0x534E) || (d >= 0x5446 && d <= 0x5458)
                                || d == 0x4C45 || d == 0x4C46 || (d >= 0x4D46 && d <= 0x4D4C) ? 7 : 8;
        else if (v == 0x12D2 && (d == 0x18 || d == 0x19)) t = 9;
        else if (v == 0x10DE) t = (d == 0x20 || (d >= 0x28 && d <= 0x2D) || d == 0xA0) ? 10 : 11;
        if (t && (!d3_typ || (v == 0x121A && d3_v != 0x121A))) { d3_typ = t; d3_v = v; d3_d = d; }
    }
}
static char d3text[40], d3pci[12], d3z[24];
static void d3liste(void);
static void speicher_erkennen(void)
{
    WORD strat, link, seg;
    int86(0x12, &r, &r); konvkb = r.x.ax;
    r.x.ax = 0x3000; intdos(&r, &r); dosv = (WORD)(r.h.al << 8 | r.h.ah);
    xmskb = 0; umbkb = 0;
    r.x.ax = 0x4300; int86(0x2F, &r, &r);
    if (r.h.al == 0x80) {
        struct SREGS sr; void (__far *xms)(void);
        r.x.ax = 0x4310; int86x(0x2F, &r, &r, &sr);
        xms = (void (__far *)(void))MK_FP(sr.es, r.x.bx);
        { WORD kb = 0; _asm { mov ah, 8
                          call dword ptr xms
                          mov kb, dx } xmskb = kb; }
    }
    if (dosv >= 0x0500) {                         /* hoher Speicher: groessten UMB abfragen */
        r.x.ax = 0x5800; intdos(&r, &r); strat = r.x.ax;
        r.x.ax = 0x5802; intdos(&r, &r); link = r.h.al;
        r.x.ax = 0x5803; r.x.bx = 1; intdos(&r, &r);
        if (!r.x.cflag) {
            r.x.ax = 0x5801; r.x.bx = 0x40; intdos(&r, &r);
            r.h.ah = 0x48; r.x.bx = 0xFFFF; intdos(&r, &r);
            seg = r.x.bx;
            r.h.ah = 0x48; intdos(&r, &r);
            if (!r.x.cflag) { if (r.x.ax >= 0xA000) umbkb = seg / 64; { struct SREGS sr; segread(&sr); sr.es = r.x.ax; r.h.ah = 0x49; intdosx(&r, &r, &sr); } }
        }
        r.x.ax = 0x5801; r.x.bx = strat; intdos(&r, &r);
        r.x.ax = 0x5803; r.x.bx = link; intdos(&r, &r);
    }
}

/* ---- Einstellungen ------------------------------------------------------------- */
typedef struct { const char *titel, *key; const char *wert[14]; const char *anzeige[14]; BYTE n, v, erk; } PUNKT;
static PUNKT p[] = {
    { "Grafik",     "Grafik", { 0 }, { 0 }, 0, 0, 0 },
    { "Profil",     "Profil", { "SCHNELL", "KOMFORT" }, { "Schnell (1 Bit)", "Komfort (Farbe, ab 386)" }, 2, 0, 0 },
    { "Maus",       "Maus",   { "SERIELL:COM1", "SERIELL:COM2", "SERIELL:COM3", "SERIELL:COM4", "MSYS:COM1", "MSYS:COM2",
                                "PS2", "BUS:23C", "INPORT:23C", "INPORT:238", "DOS", "KEINE" },
                              { "seriell COM1", "seriell COM2", "seriell COM3", "seriell COM4", "Mouse Systems COM1",
                                "Mouse Systems COM2", "PS/2", "Busmaus", "InPort 23Ch", "InPort 238h",
                                "eigener Treiber", "keine" }, 12, 11, 11 },
    { "Klang",      "Sound",  { "SPEAKER", "ADLIB", "SB", "COVOX" }, { "PC-Lautsprecher", "AdLib (388h)", "Sound Blaster", "Covox (LPT1)" }, 4, 0, 0 }   /* Minimum PC-Lautsprecher (30.10.) */,
    { "Sound Blaster", "SB",  { 0 }, { 0 }, 0, 0, 0 },
    { "XMS-Ablage", "XMS",    { "0", "64", "128", "256", "512" }, { "aus", "64 KB", "128 KB", "256 KB", "512 KB" }, 5, 0, 0 },
    { "Netz",       "Netz",   { "KEIN", "PAKET" }, { "keins", "Paketreiber" }, 2, 0, 0 },
    { "3D-Karte",   "3D",     { 0 }, { 0 }, 0, 0, 0 },   /* nur ab 386 sichtbar (PLAN_32BIT) */
    { "Tastatur",   "Tastatur", { "DE", "US", "PC10" }, { "Deutsch (RDKEYB)", "US-Englisch (RDKEYB)", "XT/Commodore PC10 (RDKEYB)" }, 3, 0, 0 },   /* PC10: PC10.KBD, wie aufgedruckt (31.10.) */
};
#define NP (sizeof p / sizeof p[0])
enum { P_GRAFIK, P_PROFIL, P_MAUS, P_KLANG, P_SB, P_XMS, P_NETZ, P_3D, P_TAST };
static char ini[80], quelle[80];

static void setze(PUNKT *q, const char *w) { BYTE i; for (i = 0; i < q->n; i++) if (!stricmp(q->wert[i], w)) { q->v = i; return; } }
static void grafikliste(void)                    /* nur was die Hardware kann (und dessen Treiber da ist) */
{
    PUNKT *g = &p[P_GRAFIK]; g->n = 0;
    if (hw_vga && quelle_vga16) { g->wert[g->n] = "VGA16"; g->anzeige[g->n++] = "VGA 16 Farben 640x480"; }
    if (hw_vesa && quelle_vesa) { g->wert[g->n] = "VESA"; g->anzeige[g->n++] = "VESA 256 Farben 640x480"; }
    if (hw_vga) { g->wert[g->n] = "VGA";   g->anzeige[g->n++] = "VGA mono 640x480"; }
    if (hw_hgc) { g->wert[g->n] = "HGC";   g->anzeige[g->n++] = "Hercules 720x348"; }
    if (hw_cga) { g->wert[g->n] = "CGA";   g->anzeige[g->n++] = "CGA 640x200"; }
    if (!g->n)  { g->wert[g->n] = "CGA";   g->anzeige[g->n++] = "CGA 640x200 (nichts erkannt)"; }
}
static void d3liste(void)                         /* erkannte Karte zuerst, dann keine */
{
    PUNKT *q = &p[P_3D]; q->n = 0;
    if (d3_typ) { sprintf(d3text, "%s (PCI %04X:%04X)", d3anz[d3_typ], d3_v, d3_d); q->wert[q->n] = d3wert[d3_typ]; q->anzeige[q->n++] = d3text; }
    q->wert[q->n] = d3wert[0]; q->anzeige[q->n++] = d3anz[0];
}
static void sbliste(void)                         /* erkannter Wert zuerst, dann uebliche Einstellungen */
{
    static const char *const w[] = { "A220 I5 D1", "A220 I7 D1", "A240 I5 D1", "A240 I7 D1", "A220 I10 D1" };
    PUNKT *q = &p[P_SB]; BYTE i;
    q->n = 0; q->wert[q->n] = sbwert; q->anzeige[q->n++] = sbanz;
    for (i = 0; i < 5; i++) if (stricmp(w[i], sbwert)) { q->wert[q->n] = w[i]; q->anzeige[q->n++] = w[i]; }
}
#define XTKBD (!(*(unsigned char __far *)0x00400096UL & 0x10) && (*(unsigned char __far *)0xF000FFFEUL == 0xFF || *(unsigned char __far *)0xF000FFFEUL == 0xFE || *(unsigned char __far *)0xF000FFFEUL == 0xFB))
static void vorschlag(int i)                     /* Wert aus der Erkennung */
{
    PUNKT *q = &p[i];
    switch (i) {
    case P_GRAFIK: grafikliste(); q->v = (BYTE)((cpu >= 5 && hw_vga && quelle_vga16) ? 0 : (hw_vga && quelle_vga16) ? 1 : 0); break;
    case P_PROFIL: q->v = (BYTE)(cpu >= 5); break;
    case P_MAUS:   q->v = (BYTE)(q->n - 1); setze(q, mauswert); break;
    case P_KLANG:  q->v = (BYTE)(hw_sb ? 2 : hw_adlib ? 1 : 0); break;
    case P_SB:     sbliste(); q->v = 0; break;
    case P_XMS:    q->v = (BYTE)(xmskb >= 256 ? 3 : xmskb >= 128 ? 2 : xmskb >= 64 ? 1 : 0);
                   q->n = (BYTE)(xmskb >= 512 ? 5 : q->v + 1); break;   /* nur anbieten, was da ist */
    case P_NETZ:   q->v = (BYTE)(pkt_int != 0); break;
    case P_3D:     d3liste(); q->v = 0; break;
    case P_TAST:   q->v = (BYTE)(XTKBD ? 2 : 0); break;   /* XT-Rechner (Modellbyte FF/FE/FB) ohne 101er-Tastatur: XT-Belegung (31.10.) */
    }
    q->erk = q->v;
}
static void erkennen(int i)                      /* -1 = alles */
{
    if (i < 0 || i == P_GRAFIK || i == P_PROFIL) { cpu = rd_cpudet(); fpu = rd_fpudet(cpu); grafik_erkennen(); }
    if (i < 0 || i == P_MAUS) maus_erkennen();
    if (i < 0 || i == P_KLANG || i == P_SB) klang_erkennen();
    if (i < 0 || i == P_XMS) speicher_erkennen();
    if (i < 0 || i == P_NETZ) netz_erkennen();
    if (i < 0 || i == P_3D) d3_erkennen();
    if (i < 0) { for (i = 0; i < (int)NP; i++) vorschlag(i); }
    else vorschlag(i);
}

/* ---- RD2.INI: Schluessel in [System] ersetzen oder anhaengen, Rest bleibt ------- */
#define GR 16384                                  /* wie RD2.INI im Kern (PMAX); groessere Dateien nie anfassen */
static char buf[GR + 1], neu[GR + 1];
static int inst_grafisch;                         /* 1: RD2.INI in den Speicher statt auf die Diskette, der Kern startet dann INSTALL.EXE */
static void maus_auswahl(void)                    /* gewaehlte Maus gilt fuer MausHW= und den RDMAUS-Schalter */
{
    const char *w = p[P_MAUS].wert[p[P_MAUS].v];
    if (stricmp(w, "DOS")) strcpy(mauswert, w);
}
static const char *d3zeile(void)                  /* PCI-Kennung nur, wenn die erkannte Karte gewaehlt ist */
{
    if (d3_typ && p[P_3D].v == 0) sprintf(d3pci, "%04X:%04X", d3_v, d3_d); else d3pci[0] = 0;
    sprintf(d3z, "3DPCI=%s\r\n", d3pci); return d3z;
}
static void daneben(char *t, const char *d) { char *x; strcpy(t, d); x = strrchr(t, '.'); strcpy(x ? x : t + strlen(t), ".$$$"); }
static int tausch(const char *t, const char *d)   /* fertige Datei t an die Stelle von d: das alte d geht erst danach weg */
{
    char a[80]; int da, at;
    daneben(a, d); strcpy(a + strlen(a) - 1, "0");   /* .$$0 */
    da = dosn(0x4300, d); at = da ? lr.x.cx : 0;
    if (da) remove(a);
    if ((at & 1) || (da && !umbenennen(d, a))) { remove(t); return 0; }   /* schreibgeschuetzt */
    if (!umbenennen(t, d)) { if (da) umbenennen(a, d); remove(t); return 0; }
    if (da) remove(a);
    if (at & 6) { lr.x.ax = 0x4301; lr.x.cx = at; lr.x.dx = (unsigned)d; intdos(&lr, &lr); }
    return 1;
}
static int sschreib(const char *d, size_t o)      /* neu[0..o) sicher schreiben: erst .$$$, dann umbenennen (Audit 24.11.) */
{
    char t[80]; int f, ok;
    daneben(t, d);
    if ((f = neue(t)) < 0) return 0;
    ok = schreib(f, neu, o);
    if (!zu(f) || !ok) { remove(t); return 0; }
    return tausch(t, d);
}
static int uebergeben(const char *t, size_t o)   /* Text t dem Kern hinterlassen (INIRAM.H) */
{
    unsigned seg, f;
    r.x.ax = 0x5801; r.x.bx = 2; intdos(&r, &r);  /* ganz oben: der Speicher darunter bleibt in einem Stueck */
    f = _dos_allocmem((o + 15) / 16, &seg);
    r.x.ax = 0x5801; r.x.bx = 0; intdos(&r, &r);  /* zurueck: gilt in DOS weiter, die Arena des Kerns muss unten liegen (RunDos) */
    if (f) return 0;
    _fmemcpy(MK_FP(seg, 0), t, o);
    *(WORD far *)MK_FP(seg - 1, 1) = *(WORD far *)MK_FP(_psp, 0x16);   /* gehoert ab jetzt dem Kern */
    INIRAM[1] = seg; INIRAM[2] = o; INIRAM[0] = INIRAM_DA;
    return 1;
}
static int fortsetzen(void)                      /* RDFORMAT hat waehrend der Installation neu gestartet: Werte aus dem Merker, keine Fragen */
{
    struct SREGS s; WORD d, n;
    for (d = 0x80; d < 0x84; d++) {
        segread(&s); s.es = s.ds; r.x.ax = 0x0201; r.x.cx = 2; r.x.dx = d; r.x.bx = (WORD)neu; int86x(0x13, &r, &r, &s);
        if (!r.x.cflag && !memcmp(neu, "RD2FMT1", 8) && (n = *(WORD *)(neu + MK_INI)) - 1 < 510 - MK_INI) return uebergeben(neu + MK_INI + 2, n);
    }
    return 0;
}
static size_t lesen(const char *d);
static int ini_schreiben(const char *datei)
{
    size_t n, o = 0; char *z, *e; int insys = 0, sysda = 0, voll = 0; BYTE done[NP + 3]; WORD i;
    char zeile_[80];
    memset(done, 0, sizeof done);
    maus_auswahl();
    n = lesen(datei);
    if (n >= GR) return -1;                       /* zu gross oder Lesefehler: nicht kuerzen, nicht schreiben */
    buf[n] = 0;
    #define AUS(s) do { size_t l_ = strlen(s); if (o + l_ < GR) { memcpy(neu + o, s, l_); o += l_; } else voll = 1; } while (0)
    #define REST() do { for (i = 0; i < NP; i++) if (!done[i]) { sprintf(zeile_, "%s=%s\r\n", p[i].key, p[i].wert[p[i].v]); AUS(zeile_); done[i] = 1; } \
                        if (!done[NP]) { sprintf(zeile_, "MausHW=%s\r\n", mauswert); AUS(zeile_); done[NP] = 1; } \
                        if (!done[NP + 2]) { AUS(d3zeile()); done[NP + 2] = 1; } } while (0)
    for (z = buf; *z; z = e) {
        char k[24]; int kl = 0;
        for (e = z; *e && *e != '\n'; e++) ;
        if (*e) e++;
        if (*z == '[') {
            if (insys) REST();
            insys = !strnicmp(z, "[System]", 8); if (insys) sysda = 1;
        } else if (insys) {
            while (z + kl < e && z[kl] != '=' && kl < 23) { k[kl] = z[kl]; kl++; }
            k[kl] = 0;
            for (i = 0; i < NP; i++) if (!stricmp(k, p[i].key)) break;
            if (!stricmp(k, "3DPCI")) { if (!done[NP + 2]) { AUS(d3zeile()); done[NP + 2] = 1; } continue; }
            if (!stricmp(k, "Installieren")) continue;   /* bis 24.12.2026 */
            if (i < NP || !stricmp(k, "MausHW")) {        /* eigene Zeile ersetzen */
                if (i == NP) { sprintf(zeile_, "MausHW=%s\r\n", mauswert); done[NP] = 1; }
                else { sprintf(zeile_, "%s=%s\r\n", p[i].key, p[i].wert[p[i].v]); done[i] = 1; }
                AUS(zeile_); continue;
            }
        }
        { char c = *e; *e = 0; AUS(z); *e = c; }
    }
    if (insys) REST();
    if (!sysda) { if (o && neu[o - 1] != '\n') AUS("\r\n"); AUS("[System]\r\n"); REST(); }
    if (voll) return -1;
    return inst_grafisch ? uebergeben(neu, o) : sschreib(datei, o);
}
static void ini_lesen(const char *datei)         /* vorhandene Werte uebernehmen */
{
    char *z, *e, *g; int insys = 0; WORD i;
    lesen(datei);
    for (z = buf; *z; z = e) {
        if ((e = strchr(z, '\n')) != NULL) *e++ = 0; else e = z + strlen(z);
        if (*z == '[') { insys = !strnicmp(z, "[System]", 8); continue; }
        if (!insys || (g = strchr(z, '=')) == NULL) continue;
        *g++ = 0; g[strcspn(g, "\r\n ")] = 0;
        for (i = 0; i < NP; i++) if (!stricmp(z, p[i].key)) setze(&p[i], g);
    }
}

/* ---- Installation -------------------------------------------------------------- */
static int kopieren(const char *von, const char *nach)
{
    int a, b, n, ok = 0; DWORD g, s = 0; char t[80];
    if ((a = auf(von)) < 0) return 0;
    g = ort(a, 0, 2); ort(a, 0, 0); daneben(t, nach);
    if ((b = neue(t)) < 0) { zu(a); return 0; }
    while ((n = lies(a, buf, GR)) > 0) if (!schreib(b, buf, n)) break; else s += n;
    ok = !n && s == g;                            /* Laenge: ein Lesefehler sieht unter manchem DOS wie das Dateiende aus */
    zu(a); if (!zu(b)) ok = 0;
    if (!ok) { remove(t); return 0; }             /* die alte Fassung bleibt */
    return tausch(t, nach);
}
static int eingabe(int x, int y, char *s, int max)
{
    WORD k; int n = (int)strlen(s);
    for (;;) {
        gotoxy(x, y); attr = 0x70; puts_a(s); attr = 0x07; puts_a("  "); gotoxy(x + n, y);
        k = taste();
        if (k == T_ESC) return 0;
        if (k == T_ENTER) return n > 0;
        if ((k & 0xFF) == 8) { if (n) s[--n] = 0; gotoxy(x + n, y); putch_a(' '); continue; }
        if ((k & 0xFF) >= ' ' && n < max) { s[n++] = (char)((k & 0xFF) >= 'a' && (k & 0xFF) <= 'z' ? (k & 0xFF) - 32 : k & 0xFF); s[n] = 0; }
    }
}
static char boot(void) { r.x.ax = 0x3305; intdos(&r, &r); return (char)(dosv >= 0x0400 && r.h.dl ? 'A' - 1 + r.h.dl : 'C'); }
static int gibts(const char *d) { unsigned a; return !_dos_getfileattr(d, &a) && !(a & _A_SUBDIR); }
/* Zielordner gegliedert (ORDNER.H, 24.12.2026). Liegt dort schon eine alte flache Installation, bleibt sie flach: das Umstellen
 * samt CONFIG.SYS macht nur die grafische Installation. RD2 findet seine Dateien in beiden Faellen. */
static BYTE flach;
static char *zpfad(char *d, const char *ziel, const char *n) { sprintf(d, "%s%s%s", ziel, flach ? "" : od_n[od_nr(n)], n); return d; }
static size_t lesen(const char *d)                /* ganze Datei nach buf, GR = zu gross */
{
    int f, n = 0; size_t g = 0;
    if ((f = auf(d)) >= 0) { g = ort(f, 0, 2) >= GR ? GR : (size_t)lr.x.ax; ort(f, 0, 0); n = lies(f, buf, GR); zu(f); if (n != (int)g) g = GR; }
    else if (lr.x.ax != 2 && lr.x.ax != 3) g = GR;   /* da, aber nicht zu oeffnen */
    n = (int)g; if (n == GR) n = 0;
    buf[n] = 0; return g;   /* Lesefehler wie zu gross: nichts zurueckschreiben */
}
static int finden(const char *w, char *aus, char lw)   /* Programm mit vollem Pfad: direkt, im Wurzelverzeichnis, im PATH */
{
    static const char *ext[] = { "", ".COM", ".EXE" }; const char far *pa = umgebung("PATH="); char d[64]; int i, l, pf = strchr(w, '\\') || strchr(w, ':');
    sprintf(d, "%c:", lw);
    for (;;) {
        for (i = 0; i < 3 && !(i && strchr(w, '.')) && strlen(d) + strlen(w) < 72; i++) {   /* aus[80] */
            if (!pf) sprintf(aus, "%s\\%s%s", d, w, ext[i]);
            else if (w[1] == ':') sprintf(aus, "%s%s", w, ext[i]); else sprintf(aus, "%c:%s%s", lw, w, ext[i]);
            if (gibts(aus)) { strupr(aus); return 1; }
        }
        if (pf || !pa || !*pa) return 0;
        for (l = 0; l < 60 && pa[l] && pa[l] != ';'; l++) d[l] = pa[l];
        d[l] = 0; if (l && d[l - 1] == '\\') d[l - 1] = 0;
        pa += l; if (*pa) pa++;
    }
}
static WORD janein(int y, const char *frage) { WORD t; zeile(y, frage); t = taste() & 0xFF; return t == 'j' || t == 'J' || t == 'y' || t == 'Y'; }
static const char *nicht[] = { "REM", "ECHO", "SET", "PATH", "PROMPT", "CLS", "GOTO", "IF", "CALL", "PAUSE", "FOR", "SHIFT",
                               "VER", "CD", "CHDIR", "COMMAND", "WIN", "DOSSHELL", "EXIT", 0 };
#include "../cd/CDDA.H"
/* G21: RD2.EXE als Shell (SHELL= in CONFIG.SYS). Ohne CONFIG.SYS und AUTOEXEC.BAT (neues System) ohne Rueckfrage,
   sonst Sicherung CONFIG.RDA und Rueckfrage je Programmzeile der AUTOEXEC.BAT (wird als INSTALL= uebernommen).
   Rueckgabe: 1 geaendert (Sicherung CONFIG.RDA), 3 neu angelegt, 2 schon eingetragen, 0 Fehler, -1 Datei zu gross, -2 abgelehnt */
static int drin(const char *s)                    /* steht s in neu (Grossbuchstaben), nicht nur hinter REM? */
{
    const char *q, *a;
    for (q = neu; (q = strstr(q, s)) != 0; q++) {
        for (a = q; a > neu && a[-1] != '\n'; a--) ;
        while (*a == ' ' || *a == '\t') a++;
        if (strncmp(a, "REM", 3) && *a != ';') return 1;
    }
    return 0;
}
static int shell_eintragen(const char *ziel, int y, int *verloren)
{
    char cs[16], z[160], w[64], pf[80]; size_t n, o = 0, m; char *a, *e, *q; int alt, i, mausda = 0, kbda;
    strcpy(cs, "C:\\CONFIG.SYS"); strcpy(z, "C:\\AUTOEXEC.BAT");   /* gestartet wird immer von C:, auch wenn RD2 auf D: liegt */
    alt = gibts(cs) || gibts(z); *verloren = 0;
    n = lesen(cs); if (n >= GR) return -1;
    strcpy(neu, buf); strupr(neu); kbda = strstr(neu, "KEYB") != 0; sprintf(z, "%sRD2.EXE", ziel);   /* Tastaturtreiber schon in CONFIG.SYS */
    if (drin(z)) return 2;
    if (alt && !janein(y, "RD2 als Shell in CONFIG.SYS eintragen (J/N)?")) return -2;
    if (gibts(cs)) { strcpy(z, "C:\\CONFIG.RDA");
        if (!(gibts(z) && strstr(neu, "RD2.EXE")) && (!kopieren(cs, z) || lesen(cs) >= GR)) return 0; }   /* Sicherung, aber nie die urspruengliche durch eine schon von RD2 geaenderte ersetzen */
    #define NEU(t) do { m = strlen(t); if (o + m >= GR) return -1; memcpy(neu + o, t, m); o += m; } while (0)
    for (a = buf; *a; a = e) {                    /* alte SHELL=-Zeile bleibt als REM stehen */
        char c;
        for (e = a; *e && *e != '\n'; e++) ;
        if (*e) e++;
        for (q = a; *q == ' ' || *q == '\t'; q++) ;
        if (!strnicmp(q, "SHELL", 5) && (q[5] == '=' || q[5] == ' ')) NEU("REM ");
        c = *e; *e = 0; NEU(a); *e = c;
    }
    if (o && neu[o - 1] != '\n') NEU("\r\n");
    sprintf(z, "SHELL=%sRD2.EXE /P %sSHELL.EXE\r\n", ziel, ziel); NEU(z);   /* Startprogramm: ohne es meldet RD nur den Aufruf */
    if (alt) {                                    /* Programme aus AUTOEXEC.BAT uebernehmen? */
        n = lesen("C:\\AUTOEXEC.BAT"); if (n >= GR) return -1;
        for (a = buf; *a; a = e) {
            for (e = a; *e && *e != '\n'; e++) ;
            q = a; if (*e) *e++ = 0;
            q[strcspn(q, "\r")] = 0;
            while (*q == ' ' || *q == '\t' || *q == '@') q++;
            if (!*q || *q == ':' || *q == ';') continue;
            for (i = 0; i < 2; i++) {               /* LH / LOADHIGH samt /L:-Schaltern ueberspringen */
                if (!strnicmp(q, "LH ", 3)) q += 3; else if (!strnicmp(q, "LOADHIGH ", 9)) q += 9; else break;
                while (*q == ' ' || *q == '/') { if (*q == '/') q += strcspn(q, " "); else q++; }
            }
            m = strcspn(q, " \t="); if (!m || m >= sizeof w) continue;
            memcpy(w, q, m); w[m] = 0; strupr(w);
            for (i = 0; nicht[i] && stricmp(w, nicht[i]); i++) ;
            if (nicht[i]) { if (i == 3 || i == 2) *verloren = 1; continue; }   /* SET/PATH gelten ohne COMMAND.COM nicht */
            if (strstr(w, "RD2.EXE") || strstr(w, "RD.EXE") || strstr(w, "RD2SETUP")) continue;
            if (!finden(w, pf, 'C')) continue;
            sprintf(z, "Uebernehmen (J/N)? %.58s", q);
            if (!janein(y, z)) continue;
            if (strstr(pf, "MOUSE")) mausda = 1;
            if (strstr(pf, "KEYB")) kbda = 1;       /* eigener Treiber (z. B. Commodore) bleibt, kein RDKEYB */
            sprintf(z, "INSTALL=%s%.60s\r\n", pf, q + m); NEU(z);
        }
    }
    zpfad(pf, ziel, "RDKEYB.COM");           /* Tastatur DE/US, gilt auch in DOS-Programmen */
    if (!kbda && gibts(pf)) { const char *t = p[P_TAST].wert[p[P_TAST].v];
        if (p[P_TAST].v < 2) sprintf(z, "INSTALL=%s %s\r\n", pf, t); else { sprintf(w, "%s.KBD", t); sprintf(z, "INSTALL=%s ", pf); zpfad(z + strlen(z), ziel, w); strcat(z, "\r\n"); } NEU(z); }
    if (!mausda) {                                /* eigener Maustreiber RDMAUS: Schalter nach der Erkennung */
        zpfad(pf, ziel, "RDMAUS.COM"); w[0] = 0;
        maus_auswahl();
        if (!strncmp(mauswert, "SERIELL:COM", 11)) sprintf(w, " /S%c", mauswert[11]);
        else if (!strncmp(mauswert, "MSYS:COM", 8)) sprintf(w, " /M%c", mauswert[8]);
        else if (!strcmp(mauswert, "PS2")) strcpy(w, " /P");
        else if (!strncmp(mauswert, "BUS", 3)) strcpy(w, " /B");
        else if (!strcmp(mauswert, "INPORT:238")) strcpy(w, " /I2");
        else if (!strncmp(mauswert, "INPORT", 6)) strcpy(w, " /I1");
        i = p[P_MAUS].v;                          /* "keine" oder "eigener Treiber" gewaehlt: kein RDMAUS */
        if ((w[0] || !alt) && gibts(pf) && stricmp(p[P_MAUS].wert[i], "KEINE") && stricmp(p[P_MAUS].wert[i], "DOS"))
            { sprintf(z, "INSTALL=%s%s\r\n", pf, w); NEU(z); }
    }
    neu[o] = 0;                                   /* MSCDEX, SHSUCDX: Name steht in Grossbuchstaben (finden) */
    if (!strstr(neu, "CDEX") && !strstr(neu, "UCDX") && cd_da()) { sprintf(z, "INSTALL=%s\r\n", zpfad(pf, ziel, "RDCD.COM")); NEU(z); }   /* CD-Laufwerk, kein anderer CD-Treiber (22.12.2026) */
    zpfad(pf, ziel, "CWSDPMI.EXE");           /* ab 386: DPMI-Host resident (RD2/32, DJGPP ohne PATH); kommt erst danach mit Diskette 5 */
    if (cpu >= 5) { sprintf(z, "INSTALL=%s -p -s-\r\n", pf); NEU(z); }
    return sschreib(cs, o) ? (alt ? 1 : 3) : 0;
}
static int ordner(const char *ziel)               /* G22: Ebene fuer Ebene anlegen; ziel endet mit '\' */
{
    static const char *sf[3] = { "RDKEYB", "RDMAUS", "CWSDPMI" }; char d[80]; int i; unsigned a;
    for (i = 3; ziel[i]; i++) if (ziel[i] == '\\') { memcpy(d, ziel, i); d[i] = 0; mkdir(d); }
    if (_dos_getfileattr(d, &a) || !(a & _A_SUBDIR)) return 0;
    sprintf(d, "%sRDUSER.MOD", ziel); flach = (BYTE)gibts(d);
    lesen("C:\\CONFIG.SYS"); strupr(buf);   /* nennt sie noch Startdateien am alten Platz: auch flach (abgebrochenes Update, RD2 von Hand geloescht) */
    for (i = 0; i < 3; i++) { sprintf(d, "%s%s", ziel, sf[i]); if (strstr(buf, d)) flach = 1; }
    for (i = 1; i < 5 && !flach; i++) { sprintf(d, "%s%s", ziel, od_n[i]); d[strlen(d) - 1] = 0; mkdir(d); }
    return 1;
}
static int fat32c(void)                          /* C: ist FAT32 (7303h, ab 65525 Cluster); FAT16-Kern kennt 7303h nicht */
{
    static char b[48]; union REGS r; struct SREGS sr;
    segread(&sr); sr.es = sr.ds; r.x.ax = 0x7303; r.x.dx = (unsigned)"C:\\"; r.x.di = (unsigned)b; r.x.cx = sizeof b;
    int86x(0x21, &r, &r, &sr);
    return !r.x.cflag && r.x.ax != 0x7300 && *(unsigned long *)(b + 0x10) >= 65525UL;
}
static int hatsys(char lw)                        /* Platte hat schon ein System */
{
    char p[16];
    sprintf(p, "%c:\\KERNEL.SYS", lw); if (gibts(p)) return 1;
    sprintf(p, "%c:\\IO.SYS", lw); if (gibts(p)) return 1;
    sprintf(p, "%c:\\IBMBIO.COM", lw); return gibts(p);
}
#define KERN32 "C:\\RDKERN.SYS"
static int startfaehig(char lw, int y, const char *k)   /* Variante A: leere Platte mit FreeDOS SYS startfaehig machen */
{                                                 /* k: Zielordner mit KERNEL.SYS (von Diskette 1) und RDSYS.EXE (Diskette 3) */
    char p[80], z[80]; int e;
    if (hatsys(lw)) return 0;
    sprintf(p, "%sKERNEL.SYS", k);
    if (!gibts(p)) return 0;                      /* Diskette mit eigenem DOS (SYS A:): kein FreeDOS-Kern da */
    zpfad(p, k, "RDSYS.EXE"); if (!gibts(p)) return 0;
    if (!janein(y, "Festplatte startfaehig machen (FreeDOS-Kern) (J/N)?")) { remove(KERN32); zeile(y, "Festplatte nicht startfaehig gemacht."); return 0; }
    zeile(y, "Uebertrage FreeDOS-Kern ...");
    sprintf(z, " %s %c: /UPDATE", k, lw); e = starte(p, z);
    zeile(y, e == 0 ? "Festplatte ist startfaehig (FreeDOS-Kern)." : "FEHLER: Festplatte nicht startfaehig (SYS).");
    return e == 0 ? 1 : -1;
}
static const char *muster[] = { "*.EXE", "*.MOD", "*.DRV", "*.FNT", "*.LNG", "*.BIN", "*.DAT", "*.HLP", "*.COM", "*.KBD", "*.M32", "*.K32", "*.KLS", "*.3DT", "*.SYS", 0 };   /* BIN: RDSWAP.BIN, DAT: FARBSYM.DAT, HLP: Hilfe, COM: RDKEYB */
/* BEDARF CPU einer RD2-Datei (Ressource 10 im RD2-Block, PLAN_32BIT): 32-Bit-Teile nicht auf Rechner unter 386 (Karsten, 20.11.2026) */
static int zu_neu(const char *p)
{
    struct { char k[4]; unsigned long off; } t; struct { unsigned typ, nr, sp, fl; unsigned long off, len; } d;
    unsigned h[19], i;   /* RD2-Block: "RD2!", api, flags, stack, kb, name[16], ver, nexp, nres (h[16]), oexp, ores (h[18]) */ unsigned char b[3]; int f, r = 0;
    if (cpu < 5 && strstr(p, "CWSDPMI")) return 1;    /* DPMI-Host fuer DJGPP-Programme (PLAN_32BIT Schritt 3) erst ab 386 */
    if ((f = auf(p)) < 0) return 0;
    if (ort(f, -16L, 2) != 0xFFFFFFFFUL && lies(f, &t, 8) == 8 && !memcmp(t.k, "RD2!", 4) &&
        (ort(f, t.off, 0), lies(f, h, 38)) == 38)
        for (ort(f, t.off + h[18], 0), i = 0; i < h[16] && lies(f, &d, 16) == 16; i++)
            if (d.typ == 10 && d.nr == 1) { ort(f, t.off + d.off, 0); if (lies(f, b, 3) == 3 && b[2] > cpu) r = 1; break; }
    zu(f);
    return r;
}
static void alle(const char *ziel, int y, int *k, int *fehl)       /* alle RD2-Dateien aus quelle nach ziel */
{
    char von[80], nach[80], z[80]; struct find_t ft; int i, o; unsigned a;
    sprintf(von, "%sSYSTEM", quelle);             /* Quelle selbst gegliedert: ihre Unterordner mitnehmen */
    for (o = _dos_getfileattr(von, &a) ? 0 : 4; o >= 0; o--) for (i = 0; muster[i]; i++) {
        if (i == 12 && cpu < 5) break;            /* RDUSB.SYS */
        sprintf(von, "%s%s%s", quelle, od_n[o], muster[i]);
        if (_dos_findfirst(von, _A_NORMAL, &ft)) continue;
        do {
            sprintf(von, "%s%s%s", quelle, od_n[o], ft.name); zpfad(nach, ziel, ft.name);
            if (i < 3 && zu_neu(von)) { sprintf(z, "%s braucht eine neuere CPU, weggelassen", ft.name); zeile(y, z); continue; }
            sprintf(z, "kopiere %s", ft.name); zeile(y, z);
            if (kopieren(von, nach)) { (*k)++; if (!flach && od_nr(ft.name) && !od_start(ft.name)) { sprintf(von, "%s%s", ziel, ft.name); remove(von); } } else (*fehl)++;   /* alte flache Fassung ginge der neuen vor */
        } while (!_dos_findnext(&ft));
    }
}
static int nochmal(int y, int fehl)               /* Kopierfehler melden, 1 = wiederholen */
{
    char z[80];
    sprintf(z, "FEHLER: %d Dateien nicht kopiert. Enter = noch einmal, Esc = weiter", fehl); zeile(y, z);
    return (taste() & 0xFF) != 27;
}
static void treiber(const char *ziel, int y, int gr);
static void weitere(const char *ziel, int y)      /* SPEC 12: Disketten 2 (Programme), 3 (Netz), Treiber, ab 386 auch RD2 32 (Reihenfolge 22.12.2026) */
{
    static const char *nm[2][3] = { { "2 (RD2 PROG)", "3 (RD2 NETZ)", "5 (RD2 32)" }, { "", "B (RD2 TREIBER)", "C (RD2 32)" } }, *mk[] = { "RDFDISK.EXE", "RDNET.EXE", "RD32.MOD" };   /* 5 nur ab 386 */
    char p[80], z[80]; int d, k, fehl, gr, da32; WORD t;
    if ((quelle[0] & 0xDF) > 'B') { treiber(ziel, y, 0); return; }   /* Quelle Festplatte: alles lag schon im Ordner */
    sprintf(p, "%s%s", quelle, mk[0]); gr = gibts(p);   /* 720 KB, 1,44 MB: Programme schon auf A */
    sprintf(p, "%s%s", quelle, mk[2]); da32 = gibts(p);
    for (d = 0; d < 3; d++) {
        if (d == 2) { treiber(ziel, y, gr); if (cpu < 5 || da32) break; }   /* Treiber vor RD2 32 */
        sprintf(p, "%s%s", quelle, mk[d]);
        if (gibts(p)) continue;                   /* lag schon mit Diskette 1 vor (grosse Diskette) */
        while (!gibts(p)) {
            sprintf(z, "Diskette %s einlegen: Enter = weiter, Esc = auslassen", nm[gr][d]); zeile(y, z);
            if (((t = taste()) & 0xFF) == 27) break;
        }
        if (!gibts(p)) continue;
        do {
            k = fehl = 0; alle(ziel, y, &k, &fehl);
            if (!fehl) { sprintf(z, "Diskette %s: %d Dateien kopiert.", nm[gr][d], k); zeile(y, z); }
        } while (fehl && nochmal(y, fehl));
    }
}
static void tpfad(char *v, const char *n)        /* Treiber: quelle\TREIBER\ (Festplattenordner), sonst X:\TREIBER\ (docs/HARDWARE.md) */
{
    unsigned a; sprintf(v, "%sTREIBER", quelle);
    if (_dos_getfileattr(v, &a)) sprintf(v, "%c:\\TREIBER", quelle[0]);
    strcat(v, "\\"); strcat(v, n);
}
static void treiber(const char *ziel, int y, int gr)   /* nur gebrauchte Treiber: Grafik, Klang */
{
    const char *w[2]; char n[13], v[80], z[80]; int i, frag = 1;
    w[0] = p[P_GRAFIK].wert[p[P_GRAFIK].v]; w[1] = p[P_KLANG].wert[p[P_KLANG].v];   /* Vorgabe-Drucker EPSON9 kommt mit den Programmen */
    for (i = 0; i < 2; i++) {
        sprintf(z, " %s ", w[i]); if (strstr(" AUTO CGA HGC VGA VGA16 EGA SPEAKER KEINE ", z)) continue;   /* Grundtreiber */
        sprintf(n, "%.8s.DRV", w[i]); zpfad(z, ziel, n);
        if (gibts(z)) continue;
        tpfad(v, n);
        while (!gibts(v) && (quelle[0] & 0xDF) <= 'B' && frag) {
            sprintf(z, "Diskette %s einlegen: Enter = weiter, Esc = auslassen", gr ? "B (RD2 TREIBER)" : "4 (RD2 TREIBER)"); zeile(y, z);
            if ((taste() & 0xFF) == 27) frag = 0;
        }
        zpfad(z, ziel, n);                      /* die Meldung oben stand in z */
        sprintf(z, kopieren(v, z) ? "Treiber %s kopiert." : "Treiber %s: FEHLER", n); zeile(y, z);
    }
}
static void installieren(void)
{
    char ziel[64], nach[80], z[80]; int i, k = 0, fehl = 0, y = 19;
    sprintf(ziel, "%c:\\RD2", boot() == 'A' ? 'C' : boot());
    zeile(y, "Installieren nach:"); 
    if (!eingabe(19, y, ziel, 40)) { zeile(y, "Installation abgebrochen."); return; }
    if (ziel[strlen(ziel) - 1] != '\\') strcat(ziel, "\\");
    if (!stricmp(ziel, quelle)) { zeile(y + 1, "Ziel ist das Quellverzeichnis."); return; }
    if (strlen(ziel) < 4 || !ordner(ziel)) { zeile(y + 1, "Zielordner kann nicht angelegt werden."); return; }
    do { k = fehl = 0; alle(ziel, y + 1, &k, &fehl); } while (fehl && nochmal(y + 1, fehl));
    sprintf(nach, "%sRD2.INI", ziel);
    if ((i = ini_schreiben(nach)) != 1) fehl++;
    sprintf(z, "%d Dateien kopiert%s.", k, i < 0 ? ", RD2.INI nicht lesbar oder ueber 16 KB: nicht geaendert" : fehl ? ", FEHLER" : "");
    zeile(y + 1, z);
    i = fehl ? -3 : shell_eintragen(ziel, y + 2, &k);   /* unvollstaendig: der Rechner muss mit der alten CONFIG.SYS starten koennen */
    zeile(y + 2, i == -3 ? "CONFIG.SYS bleibt unveraendert, weil Dateien fehlen. Bitte noch einmal installieren." : i == 2 ? "CONFIG.SYS: RD2 ist schon die Shell." : i == -2 ? "CONFIG.SYS bleibt unveraendert."
               : i == -1 ? "CONFIG.SYS nicht lesbar oder ueber 16 KB: nicht geaendert." : !i ? "CONFIG.SYS: FEHLER"
               : i == 1 ? "CONFIG.SYS: RD2 ist die Shell, alte Fassung: CONFIG.RDA." : "CONFIG.SYS angelegt, RD2 ist die Shell.");
    if (i == 1 && k) zeile(y + 3, "Hinweis: SET und PATH der AUTOEXEC.BAT gelten mit RD2 als Shell nicht.");
    sprintf(z, "%sKERNEL.SYS", ziel);            /* FreeDOS-Kern von Diskette 1 mitnehmen, RDSYS kommt mit Diskette 3 */
    if ((ziel[0] & 0xDF) == 'C' && i != -2 && i != -3 && !hatsys('C')) {   /* 386-Medien: FAT16-Kern in RD2\K16, Startkern FAT32 nur fuer FAT32 (PLAN_FS 5) */
        int k32; sprintf(nach, "%c:\\FDKERN.SYS", quelle[0]); if (gibts(nach)) kopieren(nach, "C:\\FDKERN.SYS");   /* FreeDOS: den nimmt der Lader, wenn RDKERN.SYS nicht geht */
        sprintf(nach, "%c:\\RDKERN.SYS", quelle[0]);   /* DOS-freier Kern: KERNEL.SYS ist nur der Lader, RDKERN.SYS kommt gleich nach C:\ (RDSYS kennt ihn nicht) */
        if ((k32 = gibts(nach)) != 0 && !kopieren(nach, KERN32)) { z[0] = 0; zeile(y + 4, "FEHLER: Festplatte nicht startfaehig (RDKERN.SYS)."); }
        sprintf(nach, "%c:\\RD2\\K16\\KERNEL.SYS", quelle[0]); if (k32 || !gibts(nach) || fat32c()) sprintf(nach, "%c:\\KERNEL.SYS", quelle[0]);
        if (z[0] && (!gibts(nach) || !kopieren(nach, z))) z[0] = 0;
    } else z[0] = 0;
    weitere(ziel, y + 5);
    if (z[0]) { startfaehig('C', y + 4, ziel); remove(z); }   /* G24: nur C: startet (aktive Partition der 1. Platte) */
    sprintf(nach, "%sRD2.INI", ziel);
    zpfad(z, ziel, "PAPIERK.EXE");           /* Papierkorb-Symbol auf den Schreibtisch (nur neue PROGRAMM.LST) */
    if (gibts(z)) { int f; sprintf(z, "%sPROGRAMM.LST", ziel); if (!gibts(z) && (f = neue(z)) >= 0) { i = sprintf(buf, "[Papierk]\r\nDatei=%s\r\nSchreibtisch=1\r\n", zpfad(nach, ziel, "PAPIERK.EXE")); zpfad(z, ziel, "OPTIONEN.EXE"); if (gibts(z)) i += sprintf(buf + i, "[Optionen]\r\nDatei=%s\r\nSchreibtisch=1\r\n", z); schreib(f, buf, i); zu(f); } }
    sprintf(ini, "%sRD2.INI", ziel);
}

/* ---- Liste --------------------------------------------------------------------- */
static int inst_da(void) { char q[80]; sprintf(q, "%sINSTALL.EXE", quelle); if (!gibts(q)) sprintf(q, "%sPROG\\INSTALL.EXE", quelle); return gibts(q); }
static int sichtbar(WORD i) { return (i != P_SB || !stricmp(p[P_KLANG].wert[p[P_KLANG].v], "SB")) && (i != P_3D || cpu >= 5); }
static void zeigen(int sel, int erst)
{
    char z[100]; WORD i;
    attr = 0x70; zeile(0, " RetroDesk 2 - Einrichtung"); attr = 0x07;
    zeile(1, erst ? " Erster Start: I installiert damit, S speichert hier."
                 : " I installiert damit, S speichert hier.");
    sprintf(z, " Rechner: %s, %s, DOS %d.%02d, %u KB, XMS %u KB, hoher Speicher %u KB",
            cpuname[cpu & 7], fpu ? "8087" : "kein 8087", dosv >> 8, dosv & 0xFF, konvkb, xmskb, umbkb);
    zeile(3, z);
    sprintf(z, " Maus: %s.   Netz: %s", mausinfo, pkt_int ? "Paketreiber" : "kein Paketreiber");
    if (pkt_int) sprintf(z + strlen(z), " an INT %Xh", pkt_int);
    zeile(4, z);
    for (i = 0; i < NP; i++) {
        if (!sichtbar(i)) { sprintf(z, "   %-12s -", p[i].titel); attr = 0x08; zeile(6 + i, z); continue; }
        z[0] = 0;
        if (p[i].v != p[i].erk) sprintf(z, "geaendert, erkannt: %.18s", p[i].anzeige[p[i].erk]);
        { char a[48]; strcpy(a, z);
          sprintf(z, " %c %-13s %-23s %s", (int)i == sel ? 16 : ' ', p[i].titel, p[i].anzeige[p[i].v], a); }
        attr = (BYTE)((int)i == sel ? 0x70 : 0x07); zeile(6 + i, z);
    }
    attr = 0x07;
    zeile(15, " Hoch/runter: waehlen   Enter/links/rechts: aendern   E: neu erkennen   A: alle");
    zeile(16, " S: auf Diskette speichern   I: installieren (T: im Textmodus)   Esc: Ende");
    sprintf(z, " Einstellungen: %s", ini); zeile(17, z);
}

int haupt(void)                                   /* aus SETASM.ASM; hiesse es main, zoege der Compiler den Startcode der Bibliothek nach */
{
    int i, sel = 0, erst = 0, aut = 0, geaendert = 0; WORD k; char *s; const char far *q = umgebung(0);
    { char t[128]; _fmemcpy(t, MK_FP(_psp, 0x81), 127); t[*(BYTE far *)MK_FP(_psp, 0x80) & 127] = 0; strupr(t);
      if (strstr(t, "/ERSTW")) erst = 2; else if (strstr(t, "/ERST")) erst = 1; if (strstr(t, "/AUTO")) aut = 1; }
    for (i = 0; q && i < 79 && (quelle[i] = q[i]) != 0; i++) ;
    s = strrchr(quelle, '\\'); if (s) s[1] = 0; else quelle[0] = 0;
    sprintf(ini, "%sRD2.INI", quelle);
    { char v[80]; sprintf(v, "%sVGA16.DRV", quelle); quelle_vga16 = (WORD)(_dos_findfirst(v, _A_NORMAL, (struct find_t *)buf) == 0);
      if (!quelle_vga16) { sprintf(v, "%sTREIBER\\VGA16.DRV", quelle); quelle_vga16 = (WORD)gibts(v); } }   /* gegliedert */
    { char v[80]; sprintf(v, "%sVESA.DRV", quelle); quelle_vesa = (WORD)(_dos_findfirst(v, _A_NORMAL, (struct find_t *)buf) == 0);
      if (!quelle_vesa) { tpfad(v, "VESA.DRV"); quelle_vesa = (WORD)gibts(v); } }   /* Treiber im Ordner TREIBER (CD, Festplattenordner) */
    if (erst == 2 && fortsetzen()) return 3;
    erkennen(-1);
    ini_lesen(ini);
    if (aut) {
        k = ini_schreiben(ini) == 1;
        i = sprintf(buf, "RD2SETUP: %s, Grafik=%s Profil=%s Maus=%s (%s) Sound=%s SB=%s XMS=%s Netz=%s -> %s %s\r\n", cpuname[cpu & 7],
               p[0].wert[p[0].v], p[1].wert[p[1].v], p[2].wert[p[2].v], mauswert, p[P_KLANG].wert[p[P_KLANG].v], p[P_SB].wert[p[P_SB].v], p[P_XMS].wert[p[P_XMS].v], p[P_NETZ].wert[p[P_NETZ].v],
               ini, k ? "gespeichert" : "FEHLER: nicht gespeichert (Lesefehler, voll oder ueber 16 KB)");
        schreib(1, buf, i);
        return k ? 0 : 1;
    }
    cls();
    for (;;) {
        zeigen(sel, erst);
        k = taste();
        if (k == T_HOCH && sel > 0) { sel--; if (!sichtbar(sel) && sel > 0) sel--; }
        else if (k == T_RUNTER && sel < (int)NP - 1) { sel++; if (!sichtbar(sel)) sel++; }
        else if (k == T_ENTER || k == T_RECHTS || (k & 0xFF) == ' ') { p[sel].v = (BYTE)((p[sel].v + 1) % p[sel].n); geaendert = 1; }
        else if (k == T_LINKS || k == T_BS) { p[sel].v = (BYTE)((p[sel].v + p[sel].n - 1) % p[sel].n); geaendert = 1; }
        else if ((k & 0xFF) == 'e' || (k & 0xFF) == 'E') { zeile(18, " erkenne ..."); erkennen(sel); zeile(18, ""); geaendert = 1; }
        else if ((k & 0xFF) == 'a' || (k & 0xFF) == 'A') { zeile(18, " erkenne alles ..."); erkennen(-1); zeile(18, ""); geaendert = 1; }
        else if ((k & 0xFF) == 's' || (k & 0xFF) == 'S') { char g[90]; sprintf(g, (i = ini_schreiben(ini)) == 1 ? " Gespeichert in %s." : " FEHLER beim Speichern in %s.", ini); zeile(18, g); if (i == 1) geaendert = 0; }
        else if (((k & 0xFF) == 'i' || (k & 0xFF) == 'I') && erst && inst_da()) {   /* grafisch in RD2 (auch aus einem Festplattenordner, z. B. per FTP geladen) */
            inst_grafisch = 1;
            if (ini_schreiben(ini) < 0) { inst_grafisch = 0; zeile(18, " RD2.INI ist zu gross oder nicht lesbar."); continue; }
            cls(); return 3;  /* der Kern startet die Shell mit /I; ohne Speicherblock: Einrichtung beim ersten Start von der Platte */
        }
        else if ((k & 0xFF) == 't' || (k & 0xFF) == 'T' || (k & 0xFF) == 'i' || (k & 0xFF) == 'I') { for (i = 18; i < 25; i++) zeile(i, ""); installieren(); }   /* Notweg: Text; auch I, wenn RD2SETUP von Hand unter DOS laeuft */
        else if (k == T_ESC) {
            if (geaendert || erst) { zeile(18, " Auf Diskette speichern (J/N)?"); k = taste() & 0xFF; if ((k == 'j' || k == 'J') && ini_schreiben(ini) != 1) { zeile(18, " FEHLER: nicht gespeichert. Esc = trotzdem beenden"); if (taste() != T_ESC) continue; } }
            break;
        }
    }
    cls();
    return 0;
}
