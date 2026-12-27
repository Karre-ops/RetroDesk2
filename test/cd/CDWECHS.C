/* CDWECHS.C - CD-Wechsel bei offener Datei und laufender Suche (test/cdfehler.sh). GROSS.BIN: Byte i = i * 7 + i / 512 + 85 * CD.
 * Ablauf: oeffnen, 2000 Bytes, "WARTE n", 5 s, weiterlesen ... Ausgabe auf die Standardausgabe. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include <i86.h>
#include <fcntl.h>
static unsigned char b[6000];
static void warte(int n) { unsigned volatile far *t = (unsigned volatile far *)MK_FP(0x40, 0x6C); unsigned a = *t; printf("WARTE %d\n", n); fflush(stdout); while (*t - a < 90) ; }
static unsigned long pos;
static void lies(int h, char *was)
{
    unsigned g = 0, i, e = _dos_read(h, b, 5000, &g); int cd;
    if (e) { printf("%s: Fehler %u\n", was, e); return; }
    for (cd = 0; cd < 2; cd++) { for (i = 0; i < g && b[i] == (unsigned char)((pos + i) * 7 + (pos + i) / 512 + 85 * cd); i++) ; if (i == g && g) break; }
    printf("%s: %u Bytes von CD %d\n", was, g, cd + 1); pos += g;
}
int main(void)
{
    int h, h2; unsigned g, e; struct find_t f; char z[13];
    if (_dos_open("D:\\GROSS.BIN", O_RDONLY, &h)) { printf("nicht offen\n"); return 1; }
    _dos_read(h, b, 2000, &g); pos = g; lies(h, "vorher");
    _dos_findfirst("D:\\*.*", _A_SUBDIR, &f); strcpy(z, f.name);
    warte(1); lies(h, "gleiche CD"); e = _dos_findnext(&f); printf("Suche gleiche CD: %u\n", e);
    warte(2); lies(h, "andere CD"); e = _dos_findnext(&f); printf("Suche andere CD: %u\n", e);
    { unsigned long p = pos; if (_dos_open("D:\\GROSS.BIN", O_RDONLY, &h2)) printf("nicht offen\n"); else { pos = 0; lies(h2, "neu geoeffnet"); _dos_close(h2); } pos = p; }
    warte(3); lies(h, "erste CD zurueck"); _dos_close(h); return 0;
}
