/* FS.C - Sperre um das Dateisystem (docs/KERN32.md, Etappe A4b2)
 *
 * FAT.C hat gemeinsame Puffer und Listen fuer alle Laufwerke. Waehrend es auf eine Platte wartet, laufen aber Interrupts, und deren Behandler (residente
 * Programme) koennen INT 21h rufen. Darum geht jeder Zugriff von aussen durch die Huellen hier: eine Sperre um jeden Vorgang, dm.fs nennt das Laufwerk.
 * Wer dazwischenkommt, wartet nie, denn der Vorgang liegt unter ihm und kaeme nicht weiter: er bekommt DOS-Fehler 32 (gerade in Benutzung), schon am
 * Eingang von INT 21h (int21() in DOS.C), bevor er etwas von dem unterbrochenen Aufruf ueberschreibt. INT 24h folgt daraus nicht: wiederholen hilft nicht.
 * FAT.C ruft sich selbst ohne Huelle. Die Frage nach einer anderen Diskette laeuft ohne Sperre (dos_lwfrage), INT 24h und INT 28h ebenso, sie kommen erst
 * nach dem Vorgang. Die Sperre gehoert zur Kernebene (EBENE): endet ein Programm mitten in einem Vorgang, gilt wieder der Stand vor seinem Start.
 * Es ist vorerst eine fuer alle Laufwerke. Jeder Aufruf nennt seines, damit sie sich spaeter teilen laesst.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "K.H"
int fs_sperr(int d)                               /* d: Laufwerk, -1 alle. 1 = gehoert jetzt mir */
{
    if (k_halt) return 1;                         /* nur noch panik() */
    if (imirq || faden_ich()) { kprintf("K32: Dateisystem ist im Interrupt, in der Nacharbeit und in einem Faden verboten\n"); return 0; }
    if (dm.fs) return 0; dm.fs = (u8)(d < 0 || d > 25 ? 1 : d + 2); return 1;
}
void fs_frei(void) { dm.fs = 0; }
#define LW(z) ((z)[1] == ':' ? ((z)[0] & 0xDF) - 'A' : aktlw)
#define HUELLE(d, ruf) { int e; if (!fs_sperr(d)) return FS_BESETZT; e = ruf; fs_frei(); return e; }
int fs_bereit(int d) HUELLE(d, drv_bereit(d))
int fs_pfad(const char *p, char *voll) HUELLE(LW(p), fat_pfad(p, voll))
int fs_such(const char *voll, DENT *e_) HUELLE(LW(voll), fat_such(voll, e_))
int fs_dir(const char *voll, u32 *cl) HUELLE(LW(voll), fat_dir(voll, cl))
int fs_next(int d, u32 cl, u32 *pos, const u8 *muster, u8 attr, DENT *e_) HUELLE(d, fat_next(d, cl, pos, muster, attr, e_))
int fs_open(const char *voll, SFT *s) HUELLE(LW(voll), fat_open(voll, s))
int fs_neu(const char *voll, u8 attr, SFT *s, int nurneu) HUELLE(LW(voll), fat_neu(voll, attr, s, nurneu))
int fs_read(SFT *s, u8 *b, u32 n, u32 *got) HUELLE(s->drv, fat_read(s, b, n, got))
int fs_write(SFT *s, const u8 *b, u32 n, u32 *got) HUELLE(s->drv, fat_write(s, b, n, got))
int fs_close(SFT *s) HUELLE(s->drv, fat_close(s))
int fs_del(const char *voll) HUELLE(LW(voll), fat_del(voll))
int fs_ren(const char *a, const char *b) HUELLE(LW(a), fat_ren(a, b))
int fs_mk(const char *voll) HUELLE(LW(voll), fat_mk(voll))
int fs_rm(const char *voll) HUELLE(LW(voll), fat_rm(voll))
int fs_name(int d, const u8 *n, int art) HUELLE(d, fat_name(d, n, art))
int fs_lage(SFT *s, u32 n) HUELLE(s->drv, (int)fat_lage(s, n))
int fs_flush(int d) HUELLE(d, fat_flush(d))
int fs_ruhe(int d) HUELLE(d, fat_ruhe(d))
int fs_alles(int d) HUELLE(d, fat_alles(d))
int fs_ioctl(int d, u8 fkt, int fat32, u8 *p) HUELLE(d, ioctl_blk(d, fkt, fat32, p))
int fs_attr(const char *voll, int neu) { int e; if (!fs_sperr(LW(voll))) return -FS_BESETZT; e = fat_attr(voll, neu); fs_frei(); return e; }
int fs_unsauber(int d) { int e; if (!fs_sperr(d)) return 0; e = fat_unsauber(d); fs_frei(); return e; }
u32 fs_platz(int d) { u32 n; if (!fs_sperr(d)) return drv[d].frei == 0xFFFFFFFFUL ? 0 : drv[d].frei; n = fat_frei(d); fs_frei(); return n; }
void fs_weg(int d) { if (fs_sperr(d)) { fat_weg(d); drv[d].da = 0; fs_frei(); } }   /* Gelesenes verwerfen und neu einlesen, bevor der naechste Zugriff kommt */
void fs_bios13(int bios, int art) { int g = fs_sperr(-1); fat_bios13(bios, art); if (g) fs_frei(); }   /* INT 13h eines Programms, auch mitten in einem Vorgang (Haken an INT 13h): FAT.C ist darauf eingerichtet */
