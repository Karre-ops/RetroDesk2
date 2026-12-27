/* GERAET.H - Geraetenamen: CON, AUX.C, COM1 ... oeffnet DOS in jedem Ordner als Geraet statt als Datei (RDPACK, RD2AVERW).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
static BYTE geraet(const char FAR *d)               /* d: ein Namensteil in Grossbuchstaben */
{
    static const char g[] = "CON\0PRN\0AUX\0NUL\0CLOCK$\0COM\0LPT\0"; const char *s; WORD i;
    for (s = g; *s; s += slen(s) + 1) {
        for (i = 0; s[i] && d[i] == s[i]; i++) ;
        if (s[i]) continue;
        if (*(WORD *)s == 0x4F43 && s[2] == 'M' || *s == 'L') { if (d[i] < '1' || d[i] > '9') continue; i++; }
        if (!d[i] || d[i] == '.') return 1;
    }
    return 0;
}
