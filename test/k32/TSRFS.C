/* TSRFS.EXE - Vordergrund zu TSR21.COM: legt an, kopiert, haengt an, benennt um, loescht, liest zurueck. TSRFS [QUELLE [ERGEBNIS]], sonst A:\Q.DAT und COM1. GPL v2 oder spaeter */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dos.h>
#include <direct.h>
#include <io.h>
#include <conio.h>
#define RUNDEN 12
static void takt(unsigned t) { _disable(); outp(0x43, 0x36); outp(0x40, t & 255); outp(0x40, t >> 8); _enable(); }   /* der schnelle Zeitgeber laesst das residente Programm 16-mal so oft dazwischenkommen */
static unsigned char p[8192], q[8192]; static FILE *com;
static void zeile(int gut, const char *t, long w) { fprintf(com, "%s %s (%ld)\r\n", gut ? "ok    " : "FEHLER", t, w); fflush(com); }
int main(int c, char **v)
{
    const char *von = c > 1 ? v[1] : "A:\\Q.DAT";
    volatile unsigned __far *b = *(volatile unsigned __far * __far *)MK_FP(0, 0x61 * 4); char n[60], m[60]; FILE *f, *g; long len = 0, l2; int i, k, r, e = 0, ev = 0, el = 0; unsigned long t0;
    com = fopen(c > 2 ? v[2] : "COM1", "wb"); if (!com) return 1; setvbuf(com, 0, _IONBF, 0);
    f = fopen("C:\\TSR.DAT", "wb"); fclose(f); mkdir("C:\\ORD"); takt(4096); b[0] = 1; t0 = *(volatile unsigned long __far *)MK_FP(0x40, 0x6C);
    for (r = 0; r < RUNDEN; r++) {
        f = fopen(von, "rb"); sprintf(n, "C:\\ORD\\KOPIE%d.DAT", r); g = fopen(n, "wb"); if (!f || !g) { e++; break; }
        while (k = fread(p, 1, sizeof p, f), k > 0) { if ((int)fwrite(p, 1, k, g) != k) e++; len += k; } if (fclose(g)) e++; fclose(f);
        for (i = 0; i < 25; i++) { sprintf(n, "C:\\ORD\\K%d_%d.TMP", r, i); if (!(g = fopen(n, "wb"))) { e++; continue; } fprintf(g, "Datei %d %d", r, i); if (fclose(g)) e++; }
        for (i = 0; i < 25; i++) { sprintf(n, "C:\\ORD\\K%d_%d.TMP", r, i); if (i % 5 == 0) { sprintf(m, "C:\\ORD\\B%d_%d.TXT", r, i); if (rename(n, m)) e++; } else if (remove(n)) e++; }
        sprintf(m, "C:\\ORD\\U%d", r); if (mkdir(m)) e++;
    }
    zeile(!e, "Anlegen, Schreiben, Umbenennen, Loeschen ohne Fehler", e);
    for (r = 0; r < RUNDEN; r++) {
        f = fopen(von, "rb"); sprintf(n, "C:\\ORD\\KOPIE%d.DAT", r); g = fopen(n, "rb"); if (!f || !g) { ev++; continue; }
        while (k = fread(p, 1, sizeof p, f), k > 0) if ((int)fread(q, 1, k, g) != k || memcmp(p, q, k)) ev++; if (fgetc(g) != EOF) ev++; fclose(f); fclose(g);
        for (i = 0; i < 25; i += 5) { sprintf(m, "C:\\ORD\\B%d_%d.TXT", r, i); if (!(g = fopen(m, "rb"))) { ev++; continue; } fgets((char *)q, 40, g); fclose(g); sprintf(n, "Datei %d %d", r, i); if (strcmp(n, (char *)q)) ev++; }
    }
    zeile(!ev, "Gelesen wie geschrieben", ev);
    t0 = *(volatile unsigned long __far *)MK_FP(0x40, 0x6C) - t0; for (l2 = *(volatile unsigned long __far *)MK_FP(0x40, 0x6C); *(volatile unsigned long __far *)MK_FP(0x40, 0x6C) - l2 < 100; ) ;   /* rechnen: hier muss es gelingen */
    b[0] = 0; takt(0); f = fopen("C:\\TSR.DAT", "rb"); fseek(f, 0, SEEK_END); l2 = ftell(f); fclose(f); el = l2 != b[2] * 3L;
    fprintf(com, "info   %lu Takte, Durchlaeufe %u, gelungen %u, abgewiesen %u, andere Fehler %u, mittendrin gescheitert %u (%u), Suchen %u\r\n", t0, b[1], b[2], b[3], b[4], b[5], b[6], b[8]);
    zeile(b[1] > 200 && b[2] > 50 && b[3] > 20, "Residentes Programm kam oft zum Zug", b[1]); zeile(!el, "Laenge seiner Datei passt zu den Erfolgen", l2);
    zeile(!b[4] && !b[5], "Kein halber Zugriff: abgewiesen oder ganz gelungen", b[4] + b[5]); zeile(!b[7], "Datum und Version gehen immer", b[7]); fprintf(com, "PROBE ENDE %u\r\n", b[3]); fclose(com); return 0;
}
