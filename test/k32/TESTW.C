/* TESTW.C - Kerntreiber zum Pruefen der Schnittstelle 1.1 (sdk/RD2K32.H): ein Laufwerk mit Wechseldatentraegern, die nur Bereiche einer
 * IDE-Platte am zweiten Anschluss sind (test/k32wechsel.sh). INT 2Fh AH=DEh steuert Wechsel, Schreibschutz und Fehler.
 * Zeile: /L:x Buchstabe, FEHLER = anmelden und dann den Start scheitern lassen.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
#define IO 0x170
#define PLATZ 81920UL                             /* Sektoren je Datentraeger, ab Sektor 2048; Groessen stehen in Sektor 1 */
static const KDIENST *d; static KWECHSEL w; static u32 gr[128];
static int lw, da = -1, neu, schutz, leercode, scharf = -1, danach; static u32 nles, nschr, nleer, nber, nach, langsam;   /* nach: Schreibzugriffe seit dem letzten leeren() */
static int warte(void) { u32 i; u8 s; for (i = 0; i < 1000000UL; i++) { s = kd_in8(IO + 7); if (!(s & 0x80)) return s & 0x21 ? 1 : 0; } return 1; }
static int ein(u32 lba, void *p, int wr)
{
    int i; if (warte()) return 0x20;
    kd_out8(0x376, 2); kd_out8(IO + 6, (u8)(0xE0 | lba >> 24)); for (i = 0; i < 4; i++) kd_in8(0x376);
    kd_out8(IO + 2, 1); kd_out8(IO + 3, (u8)lba); kd_out8(IO + 4, (u8)(lba >> 8)); kd_out8(IO + 5, (u8)(lba >> 16)); kd_out8(IO + 7, (u8)(wr ? 0x30 : 0x20));
    for (i = 0; i < 4; i++) kd_in8(0x376); if (warte()) return 0x20;
    if (wr) { kd_outs16(IO, p, 256); for (i = 0; i < 4; i++) kd_in8(0x376); return warte() ? 0x20 : 0; }
    kd_ins16(IO, p, 256); return 0;
}
static void tausch(int m) { da = m; neu = 1; }
static int zugriff(u32 lba, u32 n, u8 *p, int wr)
{
    int e;
    if (langsam) d->luft(langsam * 1000);
    for (; n; n--, lba++, p += 512) {
        if (scharf >= 0 && !scharf--) tausch(danach);
        if (neu) { neu = 0; return 6; } if (da < 0) return 0x80; if (wr && schutz) return 3;
        if (lba >= gr[da]) return 4;
        if ((e = ein(2048 + da * PLATZ + lba, p, wr)) != 0) return e;
    }
    return 0;
}
static int __cdecl bereit(void *g, u32 *n) { (void)g; nber++; if (neu) { neu = 0; return 6; } if (da < 0) return 0x80; *n = gr[da]; return 0; }
static int __cdecl lesen(void *g, u32 lba, u32 n, void *z) { (void)g; nles++; return zugriff(lba, n, z, 0); }
static int __cdecl schreiben(void *g, u32 lba, u32 n, const void *q) { (void)g; nschr++; nach++; return zugriff(lba, n, (u8 *)q, 1); }
static int __cdecl leeren(void *g) { (void)g; nleer++; nach = 0; return leercode; }
static void __cdecl dienst(KREGS *r)
{
    u32 i;
    switch (r->ax & 0xFF) {
    case 0: r->ax = 0x5457; r->bx = (u16)lw; break;
    case 1: tausch((r->bx & 0xFF) == 0xFF ? -1 : r->bx & 0xFF); schutz = r->bx >> 8; if (r->cx & 1) d->medium(lw); if (r->cx & 2) neu = 0; break;   /* CX: 1 medium() rufen, 2 bereit() meldet nichts */
    case 2: r->bx = (u16)nleer; r->cx = (u16)nles; r->dx = (u16)nber; r->si = (u16)nschr; r->di = (u16)nach; break;
    case 3: r->ax = (u16)d->lwleeren(lw); break;
    case 4: scharf = r->cx; danach = r->dx & 0xFF; break;
    case 5: langsam = r->bx; break;
    case 6: for (i = 0; r->dsdx[i]; i++) r->esdi[i] = (u8)(r->dsdx[i] + 1); r->esdi[i] = 0; r->ax = r->dssi[0]; break;
    case 7: d->luft(r->bx * 1000UL); break;
    case 8: leercode = r->bx; break;
    default: r->ax = 1; r->cf = 1; return;
    }
    r->cf = 0;
}
int __cdecl TreiberStart(const KDIENST *k, const char *z)
{
    int wl = -1, f = 0;
    d = k; if (d->fassung >> 8 != 1 || d->groesse < sizeof(KDIENST)) return 1;
    for (; *z; z++) { if (z[0] == '/' && z[1] == 'L' && z[2] == ':') wl = z[3] - 'A'; if (z[0] == 'F' && z[1] == 'E') f = 1; }
    if (ein(1, gr, 0)) return 2;
    w.groesse = sizeof w; for (lw = 0; "Testlaufwerk"[lw]; lw++) w.name[lw] = "Testlaufwerk"[lw];
    w.bereit = bereit; w.lesen = lesen; w.schreiben = schreiben; w.leeren = leeren;
    if ((lw = d->wechsel(&w, wl)) < 0) return 3;
    if (d->dienst2f(0xD7, dienst) == 0 || d->dienst2f(0x16, dienst) == 0) return 4;   /* gehoeren anderen */
    if (d->dienst2f(0xDE, dienst)) return 5; if (d->dienst2f(0xDE, dienst) == 0) return 6;
    return f ? 7 : 0;
}
