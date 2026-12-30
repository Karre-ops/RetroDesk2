/* STURZ.C - Absturzbericht des RD2-Kerns (docs/KERN32.md, Abschnitt Absturzbericht), GPL v2 oder spaeter.
 * RDSTURZ.TXT liegt fertig angelegt und zusammenhaengend auf dem Startlaufwerk. Jeder ihrer 16 Sektoren beginnt mit einer Kennzeile samt Nummer und Zufallszahl.
 * Haelt der Kern an, taugen weder Dateisystem noch BIOS noch Treiber: Er setzt die IDE-Anschluesse zurueck, sucht die Platte, auf der an der gemerkten Stelle
 * genau diese 16 Kennzeilen stehen, und schreibt nur dort. Findet er sie nicht (SCSI, andere Ports, verschobene Datei), schreibt er nichts. */
#include "K.H"
#include "RD2K32.H"
#define NS 16                                     /* Sektoren */
#define NK 22                                     /* Kennzeile: "RDSTURZ1 nn xxxxxxxx\r\n" */
static struct { u32 da, lba, id, summe; } lage;   /* summe: ist sie falsch, hat jemand den Speicher des Kerns ueberschrieben */
static char dat[] = "C:\\RDSTURZ.TXT"; static u8 neu;
static u8 sek[512], pr[512]; static char kopf[] = "BERICHT neu\nRD2-Kern angehalten. Gestartet am 00.00.0000 um 00:00, Kennung 0000\n\n";
static u32 lsum(void) { return ~(lage.da * 7 + lage.lba * 31 + lage.id * 131); }
static void kenn(u8 *z, int i, u32 id)
{
    int k; kcpy(z, "RDSTURZ1 ", 9); z[9] = (u8)('0' + i / 10); z[10] = (u8)('0' + i % 10); z[11] = ' ';
    for (k = 0; k < 8; k++) z[12 + k] = (u8)"0123456789ABCDEF"[id >> (28 - k * 4) & 15]; z[20] = 13; z[21] = 10;
}
static u32 hexz(const u8 *z) { u32 v = 0; int k; for (k = 0; k < 8; k++) v = v << 4 | (z[k] > '9' ? z[k] - 55 : z[k] - 48) & 15; return v; }
static void leersek(int i, u32 id) { kset(sek, ' ', 512); kenn(sek, i, id); sek[510] = 13; sek[511] = 10; }
static int stimmt(SFT *s, u32 *id)                /* 1 = alle Kennzeilen da */
{
    int i; u32 g; if (s->size != NS * 512UL) return 0;
    for (i = 0; i < NS; i++) { if (fs_read(s, sek, 512, &g) || g != 512) return 0; if (!i) { *id = hexz(sek + 12); neu = !kcmp(sek + NK, "BERICHT neu", 11); } kenn(pr, i, *id); if (kcmp(sek, pr, NK)) return 0; }
    return 1;
}
static void zwei(char *z, u32 n) { z[0] = (char)('0' + n / 10); z[1] = (char)('0' + n % 10); }
void sturz_an(void)                               /* beim Start: Datei anlegen, wenn sie fehlt oder nicht passt; Lage merken */
{
    static SFT s; u32 id = 0, g; int e, i, gut, d = bootdrv; lage.da = 0; if (drv[d].bios < 0x80 || drv[d].nurles) return; dat[0] = (char)('A' + d);
    kset(&s, 0, sizeof s); gut = !(e = fs_open(dat, &s)) && stimmt(&s, &id); if (!e && drv[d].offen) drv[d].offen--; if (e && e != 2) return;
    if (!gut) {
        neu = 0; id = *(volatile u32 *)0x46C * 0x343FDUL + k_datum() * 0x269EC3UL + k_zeit() ^ ki.wahl; kset(&s, 0, sizeof s); if ((e = fs_neu(dat, 0x20, &s, 0)) != 0) return; s.mode = 2;
        for (i = 0; i < NS && !e; i++) { leersek(i, id); if (!i) kcpy(sek + NK, "noch kein Absturz\r\n", 19); e = fs_write(&s, sek, 512, &g); if (!e && g != 512) e = 39; }
        if (!e) e = fs_close(&s); if (drv[d].offen) drv[d].offen--; if (!e) e = fs_ruhe(d); if (e) { kprintf("K32: RDSTURZ.TXT: Fehler %d\n", e); fs_del(dat); return; }
        kset(&s, 0, sizeof s); if (fs_open(dat, &s)) return; if (drv[d].offen) drv[d].offen--;
    }
    if (!(lage.lba = (u32)fs_lage(&s, NS))) { kputs("K32: RDSTURZ.TXT liegt in Stuecken, kein Absturzbericht\n"); return; }
    { u32 t = k_datum(), h = k_zeit(); char *k = kopf + 46; zwei(k, t & 31); zwei(k + 3, t >> 5 & 15); zwei(k + 6, (1980 + (t >> 9)) / 100); zwei(k + 8, (1980 + (t >> 9)) % 100); zwei(k + 14, h >> 11); zwei(k + 17, h >> 5 & 63); for (i = 0; i < 4; i++) k[29 + i] = "0123456789ABCDEF"[ki.wahl >> (28 - i * 4) & 15]; }
    lage.id = id; lage.da = 1; lage.summe = lsum(); if (neu) kputs("K32: der letzte Absturz steht in RDSTURZ.TXT\n");
}
int sturz_neu(int weg)                            /* liegt ein ungelesener Bericht da? weg: jetzt gemeldet */
{
    static SFT s; u32 g; int e, d = bootdrv; if (!neu || !weg) return neu; neu = 0; kset(&s, 0, sizeof s); if (fs_open(dat, &s)) return 1;
    s.mode = 2; e = fs_read(&s, sek, 512, &g); if (!e && g == 512) { kcpy(sek + NK + 8, "alt", 3); s.pos = 0; s.cl = 0; fs_write(&s, sek, 512, &g); } fs_close(&s); if (drv[d].offen) drv[d].offen--; fs_ruhe(d); return 1;
}

/* ---- Ab hier nach dem Anhalten: gesperrt, ohne Dienste des Kerns ---- */
static void us(u32 n) { while (n--) k_inb(0x80); }
static int frei(u32 io, u8 drq, u32 ms)           /* 0 = bereit (mit DRQ), sonst Fehler */
{
    u32 i; u8 s; us(1); for (i = 0; i < ms * 100; i++) { s = k_inb(io + 0x206); if (!(s & 0x80)) { if (s & 0x21) return 1; if (!drq || s & 8) return 0; } us(10); } return 2;
}
static int pio(u32 io, u8 ger, u8 bef, u32 lba, u8 *p, int wr)
{
    if (frei(io, 0, 2000) == 2) return 1; k_outb(io + 6, (u8)(0xE0 | ger << 4 | lba >> 24 & 15)); us(2); if (frei(io, 0, 2000) == 2) return 1;
    k_outb(io + 2, 1); k_outb(io + 3, (u8)lba); k_outb(io + 4, (u8)(lba >> 8)); k_outb(io + 5, (u8)(lba >> 16)); k_outb(io + 7, bef); us(2);
    if (!p) return frei(io, 0, 10000); if (!k_inb(io + 0x206) || frei(io, 8, 10000)) return 1;
    if (wr) kd_outs16(io, p, 256); else kd_ins16(io, p, 256); return frei(io, 0, 10000);
}
static const char *kopft; static u32 pk, pp;      /* Quelle: Kopfzeilen, dann Protokoll ab pp */
static int zeichen(void) { u8 c; if (kopft[pk]) return (u8)kopft[pk++]; if (!kprot(pp, &c, 1)) return -1; pp++; return c; }
static void fuelle(int i)                         /* Sektor i: nur ganze Zeilen, so weit sie passen */
{
    int n = NK, c, z; u32 k0, p0; leersek(i, lage.id);
    for (;;) {
        z = n; k0 = pk; p0 = pp;
        while ((c = zeichen()) >= 0 && c != '\n') { if (c == 13 || c == 26) continue; if (n >= 508) break; sek[n++] = (u8)(c < 32 && c != 9 ? '.' : c); }
        if (c >= 0 && c != '\n') {                /* passt nicht mehr */
            if (z > NK) { kset(sek + z, ' ', 510 - z); pk = k0; pp = p0; } return;
        }
        if (c < 0 && n == z) return; sek[n++] = 13; sek[n++] = 10; if (c < 0 || n >= 508) return;
    }
}
int sturz_schreib(void)               /* 1 = Bericht steht auf der Platte */
{
    static const u16 ios[2] = { 0x1F0, 0x170 }; u32 io, ab = 0, r; int a, g, i, v; u8 c;
    if (lage.da != 1 || lage.summe != lsum() || lage.lba + NS > 0x0FFFFFFFUL) return 0; kopft = kopf;
    for (v = 0; v < 40; v++) {                    /* so viel vom Ende des Protokolls, wie hineinpasst */
        pk = 0; pp = ab; for (i = 0; i < NS; i++) fuelle(i); for (r = 0; kprot(pp + r, &c, 1); r++) ; if (!r) break;
        for (ab += r; kprot(ab, &c, 1) && c != '\n'; ab++) ; ab++;
    }
    for (a = 0; a < 2; a++) {
        io = ios[a]; if (k_inb(io + 0x206) == 0xFF && k_inb(io + 7) == 0xFF) continue;
        frei(io, 0, 1000); k_outb(io + 0x206, 6); us(50); k_outb(io + 0x206, 2); us(5000); if (frei(io, 0, 10000) == 2) continue;
        for (g = 0; g < 2; g++) {
            k_outb(io + 6, (u8)(0xA0 | g << 4)); us(2); if (k_inb(io + 7) == 0 || k_inb(io + 7) == 0xFF) continue;
            if (pio(io, (u8)g, 0xEC, 0, sek, 0) || !(W(sek + 98) & 0x200) || D(sek + 120) < lage.lba + NS) continue;   /* LBA, Groesse */
            for (i = 0; i < NS; i++) { if (pio(io, (u8)g, 0x20, lage.lba + i, sek, 0)) break; kenn(pr, i, lage.id); if (kcmp(sek, pr, NK)) break; } if (i < NS) continue;
            pk = 0; pp = ab; for (i = 0; i < NS; i++) { fuelle(i); if (pio(io, (u8)g, 0x30, lage.lba + i, sek, 1)) return 0; }
            pio(io, (u8)g, 0xE7, 0, 0, 0); pk = 0; pp = ab;
            for (i = 0; i < NS; i++) { fuelle(i); if (pio(io, (u8)g, 0x20, lage.lba + i, pr, 0) || kcmp(sek, pr, 512)) return 0; } return 1;
        }
    }
    return 0;
}
