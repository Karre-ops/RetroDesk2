/* ORDNER.H - Gliederung des RD2-Ordners auf der Festplatte (24.12.2026), fuer INSTALL, RD2SETUP und RDORDNER.MOD.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 *   RD2          Kern, Shell, COMMAND.COM, RD2SETUP, RDSWAP.BIN, Einstellungen, Listen, Texte
 *   RD2\SYSTEM   Module, Schriften, Sprachen, Tastatur, Symbole, Hilfe, DPMI-Host, RDSYS
 *   RD2\TREIBER  Grafik, Klang, Drucker, Netz, 3D, Maus, CD, USB
 *   RD2\PROG     Programme
 *   RD2\DEMO     Vorfuehrungen (3D, 32 Bit, Vollbild)
 * Der Kern sucht <RD2>\NAME in dieser Reihenfolge selbst (HomePath, Nummern wie dort). Disketten bleiben flach. */
static const char *const od_n[5] = { "", "SYSTEM\\", "TREIBER\\", "PROG\\", "DEMO\\" };
static const char *const od_t[5] = {              /* einzelne Namen, gehen vor den Endungen */
    " RD2.EXE SHELL.EXE RD2SETUP.EXE COMMAND.COM KERNEL.SYS ", " RDKEYB.COM CWSDPMI.EXE RDSYS.EXE ", " RDMAUS.COM RDCD.COM ", " ",
    " VOLL2D.EXE VOLL32.EXE FEN32.EXE TAFEL3D.EXE WUERFEL.EXE SCHUTZ32.EXE GESAMT32.EXE TESTC32.EXE TESTMOD.EXE TESTM32.M32 VESA32.EXE TAKT32.EXE " };
static const char *const od_e[5] = { " ", " .MOD .FNT .LNG .DAT .HLP .KBD .M32 ", " .DRV .3DT .SYS .K32 .KLS ", " .EXE ", " " };
static int od_nr(const char *name)                /* Ordner einer mitgelieferten Datei (Name in Grossbuchstaben ohne Pfad) */
{
    static char t[16]; int i, r; const char *q;   /* static: Module laufen mit fremdem Stapel */
    if (strlen(name) > 12) return 0;
    t[0] = ' '; strcpy(t + 1, name); strcat(t, " ");
    for (i = 0; i < 5; i++) if (strstr(od_t[i], t)) return i;
    if (!(q = strchr(t + 1, '.'))) return 0;
    t[0] = ' '; r = (int)(q - t); for (i = 1; (t[i] = t[r]) != 0; i++, r++) ;
    for (i = 1; i < 5; i++) if (strstr(od_e[i], t)) return i;
    return 0;
}
static int od_start(const char *name)             /* laedt DOS beim Start (CONFIG.SYS, AUTOEXEC.BAT): alte Fassung erst weg, wenn die Zeile stimmt */
{
    const char *q = strchr(name, '.');
    return q && (strstr(".COM .SYS .KBD", q) || !strcmp(name, "CWSDPMI.EXE"));
}
