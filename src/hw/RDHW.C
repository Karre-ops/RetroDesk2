/* RDHW.C - Hardwareverwaltung: Treiber erkennen, installieren, entfernen (RDHW.MOD, verwerfbar; docs/HARDWARE.md, H4).
 * Liest <quelle>\TREIBER.LST (tools/mktlst.py), prueft je Treiber CPU und Bedingung selbst (INT 10h, INT 1Ah PCI) und
 * laedt den Treiber nur, wenn beides passt; dann ruft es dessen pruefe() (HWBESCHR, ModProc 2). Treiber mit HE_HAND
 * werden nie geladen, HE_RISKANT nur mit HA_RISKANT. Ausfuhren und Typen in sdk/RD2DRV.H (HWSUCHE ...).
 * Module laufen mit SS != DS (-zu): alles, was als Zeiger weitergeht, ist static.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <i86.h>
#include <conio.h>
#pragma intrinsic(inp)
#include "RD2.H"
#include "RD2DRV.H"

#define SATZ 101                                  /* tools/mktlst.py: 13 Bytes Name, 88 Bytes HWBESCHR */
static SYSINFO si; static char ini[80], pf[80], pz[80], w[16], vb[512];
static BYTE satz[SATZ], puf[1024];

static char *kopie(char *p, const char FAR *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static BYTE gleich(const char FAR *a, const char FAR *b) { while (*a && (*a | 32) == (*b | 32)) a++, b++; return (BYTE)(!*a && !*b); }
static void fkopie(char FAR *z, const BYTE *q, WORD n) { WORD i; for (i = 0; i < n - 1 && q[i]; i++) z[i] = q[i]; z[i] = 0; }
static void home(void)
{
    char *p;
    KernInfo(&si); p = kopie(ini, si.home); if (p > ini && p[-1] != '\\') p = kopie(p, "\\"); kopie(p, "RD2.INI");
}
static char *imhome(char *z, const char FAR *datei)          /* <RD2-Ordner>\datei */
{
    char *p = kopie(z, si.home); if (p > z && p[-1] != '\\') p = kopie(p, "\\"); return kopie(p, datei);
}
static char *inquelle(char *z, LPCSTR q, const char FAR *datei)
{
    char *p = kopie(z, q); if (p > z && p[-1] != '\\') p = kopie(p, "\\"); return kopie(p, datei);
}

/* ---- Bedingungen ----------------------------------------------------------------------------------------------- */
/* BIOS direkt: int86() der Watcom-Bibliothek legt REGS auf den Stack und braucht SS = DS (wie src/drv/GFX1.C) */
WORD b10(WORD ax, WORD bx);
#pragma aux b10 = "push bp" "int 10h" "pop bp" parm [ax] [bx] value [ax] modify [bx cx dx si di es]
WORD b10bl(WORD ax, WORD bx);
#pragma aux b10bl = "push bp" "int 10h" "pop bp" parm [ax] [bx] value [bx] modify [ax cx dx si di es]
WORD vbe0(void FAR *p);
#pragma aux vbe0 = "push bp" "mov ax,4F00h" "int 10h" "pop bp" parm [es di] value [ax] modify [bx cx dx si es di]
WORD pci1(void);           /* B101h: AH 0 und EDX "PCI " -> 1 */
#pragma aux pci1 = "push bp" "mov ax,0B101h" "xor dx,dx" "xor di,di" "int 1Ah" "pop bp" "mov ax,0" "jc l1" "or ah,ah" "jnz l1" \
    "cmp dx,4350h" "jne l1" "inc ax" "l1:" value [ax] modify [bx cx dx si di es]
WORD pci2(WORD ger, WORD hst);   /* B102h: Geraet finden, 0 = gefunden */
#pragma aux pci2 = "push bp" "mov ax,0B102h" "xor si,si" "int 1Ah" "pop bp" "mov al,ah" "mov ah,0" "jnc l2" "mov ax,0FFh" "l2:" \
    parm [cx] [dx] value [ax] modify [bx cx dx si di es]
WORD pci9(WORD bdf);             /* B109h Register 0 (Hersteller), FFFFh bei Fehler */
#pragma aux pci9 = "push bp" "mov ax,0B109h" "xor di,di" "int 1Ah" "pop bp" "jc l3" "or ah,ah" "jz l4" "l3:" "mov cx,0FFFFh" "l4:" \
    parm [bx] value [cx] modify [ax bx dx si di es]

static BYTE vga(void) { return (BYTE)((b10(0x1A00, 0) & 0xFF) == 0x1A); }
static BYTE ega(void) { if (vga()) return 1; return (BYTE)((b10bl(0x1200, 0x0010) & 0xFF) != 0x10); }
static BYTE vbe(void)
{
    return (BYTE)(vbe0((void FAR *)vb) == 0x004F && vb[0] == 'V' && vb[1] == 'E' && vb[2] == 'S' && vb[3] == 'A');
}
static BYTE pci(WORD hst, WORD ger)               /* PCI-BIOS (INT 1Ah B1xxh); ger 0xFFFF: jedes Geraet des Herstellers */
{
    WORD b, d;
    if (!pci1()) return 0;
    if (ger != 0xFFFF) return (BYTE)(pci2(ger, hst) == 0);
    for (b = 0; b < 8; b++) for (d = 0; d < 256; d += 8)        /* Funktion 0 jedes Geraets auf Bus 0..7 */
        if (pci9((b << 8) | d) == hst) return 1;
    return 0;
}
static BYTE bedingung(BYTE bed, WORD b1, WORD b2)
{
    switch (bed) {
    case HV_KEINE: return 1;
    case HV_VGA: return vga();
    case HV_EGA: return ega();
    case HV_VBE: return (BYTE)(vga() && vbe());
    case HV_PCI: return pci(b1, b2);
    }
    return 0;                                     /* unbekannte Bedingung (neuere Liste): nicht laden */
}

/* ---- Liste ---------------------------------------------------------------------------------------------------- */
static WORD w16(WORD o) { return satz[o] | (satz[o + 1] << 8); }
static void eintragen(HWFUND FAR *f)              /* Satz -> HWFUND, ohne Pruefung */
{
    WORD i; BYTE FAR *p = (BYTE FAR *)f;
    for (i = 0; i < sizeof *f; i++) p[i] = 0;
    fkopie(f->datei, satz, 13);
    f->bereich = satz[13 + 6]; f->erkennung = satz[13 + 7]; f->flags = w16(13 + 8); f->bed = satz[13 + 82];
    fkopie(f->name, satz + 13 + 10, 32); fkopie(f->abschnitt, satz + 13 + 42, 12);
    fkopie(f->schluessel, satz + 13 + 54, 12); fkopie(f->wert, satz + 13 + 66, 12);
}
static void zustand(HWFUND FAR *f)                /* liegt im RD2-Ordner? in RD2.INI gewaehlt? */
{
    static FINDDATA fd;
    imhome(pz, f->datei);
    if (!FileFindFirst(pz, 0, &fd)) f->inst |= HI_DATEI;
    ProfileGetStr(ini, f->abschnitt, f->schluessel, "", w, sizeof w);
    if (gleich(w, f->wert)) {
        if (!gleich(f->schluessel, "Karte")) f->inst |= HI_GEWAEHLT;
        else { ProfileGetStr(ini, "System", "Grafik", "", w, sizeof w); if (gleich(w, "KARTE")) f->inst |= HI_GEWAEHLT; }
    }
}
static WORD fragen(LPCSTR q, HWFUND FAR *f)       /* Treiber laden und pruefe() rufen */
{
    HMOD m; FARPROC p; HWBESCHR FAR *h; WORD e;
    char *s = pf; *s++ = '?'; kopie(s, f->datei);  /* "?": nicht nach der Treiberdiskette fragen */
    if (!(m = ModLoad(pf))) { inquelle(pf, q, f->datei); if (!(m = ModLoad(pf))) return HS_OFFEN; }
    p = ModProc(m, 2); h = p ? (HWBESCHR FAR *)((void FAR * (RDAPI *)(void))p)() : 0;
    e = h && h->pruefe ? h->pruefe((char FAR *)f->text, sizeof f->text) : RD_ERR_NOTSUP;
    ModFree(m);
    return e ? HS_NICHT : HS_DA;
}
/* Grundtreiber der Systemdiskette: haben aus Platzgruenden keine eigene Beschreibung (HWB.H), stehen also hier (22.12.2026) */
WORD int11(void);
#pragma aux int11 = "int 11h" value [ax]
static BYTE hgc(void)                              /* wie HGC.DRV: Bit 7 von 3BAh wechselt mit dem Bild (nur an einer Mono-Karte) */
{
    BYTE a; WORD i;
    if (vga() || (int11() & 0x30) != 0x30) return 0;
    a = (BYTE)(inp(0x3BA) & 0x80); for (i = 0; i < 0x8000U; i++) if ((inp(0x3BA) & 0x80) != a) return 1;
    return 0;
}
static const struct { char *datei, *name, *wert; BYTE bereich; } gr[4] = {
    { "CGA.DRV", "CGA (640x200)", "CGA", HB_GRAFIK }, { "HGC.DRV", "Hercules (720x348)", "HGC", HB_GRAFIK },
    { "VGAM.DRV", "VGA schwarzweiss", "VGA", HB_GRAFIK }, { "SPEAKER.DRV", "PC-Lautsprecher", "SPEAKER", HB_KLANG } };
static WORD grund(HWFUND FAR *f, WORD max)
{
    WORD i, k; BYTE FAR *p, da;
    for (i = 0; i < 4 && i < max; i++, f++) {
        for (p = (BYTE FAR *)f, k = 0; k < sizeof *f; k++) p[k] = 0;
        fkopie(f->datei, (BYTE *)gr[i].datei, 13); fkopie(f->name, (BYTE *)gr[i].name, 32); fkopie(f->abschnitt, (BYTE *)"System", 12);
        fkopie(f->schluessel, (BYTE *)(i == 3 ? "Sound" : "Grafik"), 12); fkopie(f->wert, (BYTE *)gr[i].wert, 12);
        f->bereich = gr[i].bereich; f->erkennung = HE_SICHER; f->flags = HF_GRUND;
        da = (BYTE)(i == 0 ? (int11() & 0x30) != 0x30 : i == 1 ? hgc() : i == 2 ? vga() : 1);
        f->status = da ? HS_DA : HS_NICHT; zustand(f);
        if (i == 3) { ProfileGetStr(ini, "System", "Sound", "", w, sizeof w); if (!w[0]) f->inst |= HI_GEWAEHLT; }   /* Vorgabe */
    }
    return i;
}
static WORD RDEXPORT d_Suche(LPCSTR q, HWFUND FAR *f, WORD max, WORD art)
{
    short d; WORD n = 0, k, i;
    home();
    if (art & HA_GRUND) { SetLastError(0); return grund(f, max); }
    inquelle(pz, q, "TREIBER.LST");
    if ((d = FileOpen(pz, FO_READ | FO_DENYNONE)) < 0) { SetLastError(RD_ERR_NOTFOUND); return 0; }
    if (FileRead(d, satz, 10) != 10 || satz[0] != 'R' || satz[1] != 'D' || satz[2] != 'T' || satz[3] != 'L' || w16(8) != SATZ)
        { FileClose(d); SetLastError(RD_ERR_FORMAT); return 0; }
    k = w16(6); n = grund(f, max);
    for (i = 0; i < k && n < max; i++) {
        if (FileRead(d, satz, SATZ) != SATZ) break;
        eintragen(&f[n]); zustand(&f[n]);
        if ((f[n].flags & HF_386) && si.cpu < CPU_386) f[n].status = HS_NICHT;
        else if (f[n].erkennung == HE_HAND || (f[n].erkennung == HE_RISKANT && !(art & HA_RISKANT))) f[n].status = HS_OFFEN;
        else if (!bedingung(f[n].bed, w16(13 + 84), w16(13 + 86))) f[n].status = HS_NICHT;
        else f[n].status = (BYTE)fragen(q, &f[n]);
        n++;
    }
    FileClose(d);
    SetLastError(0);
    return n;
}

/* ---- Installieren und Entfernen ------------------------------------------------------------------------------- */
static WORD kopieren(const char *von, const char *nach)
{
    short a, b; WORD n, e = 0;
    if ((a = FileOpen(von, FO_READ | FO_DENYNONE)) < 0) return RD_ERR_NOTFOUND;
    if ((b = FileCreate(nach, 0)) < 0) { FileClose(a); return LastError() ? LastError() : RD_ERR_DISK; }
    for (;;) {
        SetLastError(0); n = FileRead(a, puf, sizeof puf);
        if (LastError()) { e = LastError(); break; }
        if (!n) break;
        if (FileWrite(b, puf, n) != n) { e = LastError() ? LastError() : RD_ERR_FULL; break; }
    }
    FileClose(a); FileClose(b);
    if (e) FileDelete(nach);
    return e;
}
static WORD hol(LPCSTR q, const char FAR *datei)
{
    static char von[80], nach[80];
    inquelle(von, q, datei); imhome(nach, datei);
    return kopieren(von, nach);
}
static WORD setz(const char FAR *a, const char FAR *k, const char FAR *v) { static char ab[12], ke[12], va[32]; kopie(ab, a); kopie(ke, k); kopie(va, v); return ProfileSetStr(ini, ab, ke, va); }
static WORD RDEXPORT d_Install(LPCSTR q, HWFUND FAR *f)
{
    WORD e;
    home();
    if (!(f->flags & HF_GRUND) && (e = hol(q, f->datei)) != 0) return e;
    if (f->bereich == HB_GRAFIK) {                 /* alte Grafik merken: OPTIONEN.EXE B fragt nach dem Neustart "Behalten?" */
        ProfileGetStr(ini, "System", "GrafikAlt", "", w, sizeof w);
        if (!w[0]) {
            ProfileGetStr(ini, "System", "Grafik", "AUTO", w, sizeof w); setz("System", "GrafikAlt", w);
            ProfileGetStr(ini, "System", "Profil", "AUTO", w, sizeof w); setz("System", "ProfilAlt", w);
        }
        if (gleich(f->schluessel, "Karte")) {
            if ((e = hol(q, "RDFB.MOD")) != 0) return e;
            if ((e = setz("System", "Karte", f->wert)) != 0) return e;
            setz("System", "Profil", "KOMFORT");
            e = setz("System", "Grafik", "KARTE");
        } else e = setz(f->abschnitt, f->schluessel, f->wert);
    } else {
        e = setz(f->abschnitt, f->schluessel, f->wert);
        if (!e && f->bereich == HB_KLANG && gleich(f->wert, "SB") && f->text[0]) e = setz("System", "SB", f->text);
    }
    if (!e) f->inst |= HI_DATEI | HI_GEWAEHLT;
    return e;
}
static WORD RDEXPORT d_Entfernen(HWFUND FAR *f)
{
    home(); f->inst = 0; zustand(f);
    if ((f->flags & HF_GRUND) || (f->inst & HI_GEWAEHLT)) return RD_ERR_BUSY;   /* Grundtreiber und der gewaehlte bleiben */
    if (!(f->inst & HI_DATEI)) return 0;
    imhome(pz, f->datei);
    if (FileDelete(pz)) return LastError() ? LastError() : RD_ERR_BUSY;
    f->inst = 0;
    return 0;
}
static WORD RDEXPORT d_Modi(LPCSTR datei, KMODE FAR *m, WORD max)
{
    HMOD h; FARPROC p; KARTE FAR *k; WORD n = 0;
    kopie(pf, datei);
    if (!(h = ModLoad(pf))) return 0;
    p = ModProc(h, 1); k = p ? (KARTE FAR *)((void FAR * (RDAPI *)(void))p)() : 0;
    if (k && k->h.typ == DRV_KARTE && k->h.version >= 0x0200 && !k->h.init(0)) { n = k->modes(m, max); k->h.done(); }
    ModFree(h);
    return n;
}
static struct { WORD n; FARPROC f[4]; } ext = { 4, { (FARPROC)d_Suche, (FARPROC)d_Install, (FARPROC)d_Entfernen, (FARPROC)d_Modi } };
void FAR * RDAPI RdModInit(void) { return &ext; }
