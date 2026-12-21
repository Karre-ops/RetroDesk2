/* HWTEST.C - prueft die Hardwarebeschreibung der Treiber (docs/HARDWARE.md, H3, 21.12.2026).
 * Je Treiber aus der Liste unten (die Befehlszeile von DOS ist fuer alle zu kurz): ModLoad, ModProc(m, 2), HWBESCHR ausgeben, pruefe() rufen.
 * Ausgabe auf COM1: "HWTEST: <Datei> sig=RDHW b=<bereich> e=<erkennung> f=<flags> <abschnitt>/<schluessel>=<wert>"
 * und "HWTEST: <Datei> pruefe=<Fehler> text=<Text>", am Ende "HWTEST: Ende". */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2DRV.H"

static char z[120], t[40];
static const char *const liste[] = { "VGA16.DRV", "EGA.DRV", "EGA4.DRV", "VGA4.DRV", "EGA200.DRV", "EGA320.DRV", "SVGA16.DRV",
    "EGAM.DRV", "CGA4.DRV", "MCGA.DRV", "VESA.DRV", "VESA800.DRV", "VESA1024.DRV", "BOCHS.DRV", "ADLIB.DRV", "SB.DRV",
    "COVOX.DRV", "EPSON9.DRV", "ESCP24.DRV", "PCL.DRV", "RDFB.MOD", "CGA.DRV" };
static void an(const char FAR *s) { WORD i = 0; while (z[i]) i++; while (*s && i < sizeof z - 1) z[i++] = *s++; z[i] = 0; }
static void zahl(WORD v) { static char b[6]; int i = 5; b[5] = 0; do b[--i] = (char)('0' + v % 10); while ((v /= 10) && i); an(b + i); }

short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    HMOD m; FARPROC f; HWBESCHR FAR *h; WORD e, i, k; const char *n;
    (void)inst; (void)show; (void)cmd;
    for (k = 0; k < sizeof liste / sizeof liste[0]; k++) {
        n = liste[k];
        z[0] = 0; an("HWTEST: "); an(n);
        if (!(m = ModLoad(n))) { an(" laedt nicht"); DbgPrint(z); continue; }
        f = ModProc(m, 2);
        h = f ? (HWBESCHR FAR *)((void FAR * (RDAPI *)(void))f)() : 0;
        if (!h) { an(" ohne HWBESCHR"); DbgPrint(z); ModFree(m); continue; }
        an(" sig="); { static char s[5]; for (i = 0; i < 4; i++) s[i] = h->sig[i]; s[4] = 0; an(s); }
        an(" b="); zahl(h->bereich); an(" e="); zahl(h->erkennung); an(" f="); zahl(h->flags);
        an(" "); an(h->abschnitt); an("/"); an(h->schluessel); an("="); an(h->wert);
        an(" name="); an(h->name);
        DbgPrint(z);
        z[0] = 0; an("HWTEST: "); an(n);
        if (h->pruefe) { t[0] = 0; e = h->pruefe((char FAR *)t, sizeof t); an(" pruefe="); zahl(e); an(" text="); an(t); }
        else an(" pruefe=keine");
        DbgPrint(z);
        ModFree(m);
    }
    DbgPrint("HWTEST: Ende");
    return 0;
}
