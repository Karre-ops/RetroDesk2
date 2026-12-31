/* START.C - Startvermerk des RD2-Kerns (docs/KERN32.md, Abschnitt Sicheres Laden), GPL v2 oder spaeter.
 * Vor jedem Treiber aus CONFIG.SYS steht sein Name dauerhaft in RDSTART.TST auf dem Startlaufwerk. Haengt der Rechner dabei, steht er beim naechsten
 * Start noch da, und der Treiber bleibt weg, bis ihn jemand wieder erlaubt oder sich Kern, Treiber oder Parameter aendern. Kommen alle Treiber hoch, die
 * Oberflaeche aber zweimal hintereinander nicht, faengt der dritte Start ohne Treiber an. Die Datei bleibt liegen: spaeter aendert sich nur ihr einer Sektor. */
#include "K.H"
#include "RD2K32.H"
typedef struct { char name[12]; u32 key; } SE;
typedef struct { char k[4]; u32 kern; u8 fehl, dran, res[2]; SE jetzt, zu[KS_MAX]; u8 leer[352]; u32 summe; } SV;   /* dran: 1 = jetzt wird geladen, 2 = alle da, die Oberflaeche noch nicht */
typedef char sv_512[sizeof(SV) == 512 ? 1 : -1];
static SV v; static u8 phase, sicher, geht, neu;         /* phase: CONFIG.SYS laeuft; sicher: 1 = gewaehlt (F8), 2 = nach zwei Fehlstarts */
static char dat[] = "C:\\RDSTART.TST";
static void schreib(void)                         /* dauerhaft, samt Vermerk "sauber": gleich haengt der Rechner vielleicht */
{
    static SFT s; u32 g = 0; int e, d = bootdrv; if (!geht) return;
    v.summe = k_crc32(0xFFFFFFFFUL, (u8 *)&v, 508); kset(&s, 0, sizeof s); e = fs_open(dat, &s); if (e == 2) { kset(&s, 0, sizeof s); e = fs_neu(dat, 0x06, &s, 1); }
    if (!e) { s.mode = 2; e = fs_write(&s, (u8 *)&v, 512, &g); if (!e && g != 512) e = 39; if (!e) e = fs_close(&s); if (drv[d].offen) drv[d].offen--; }
    if (!e) e = fs_ruhe(d); if (e) { geht = 0; kprintf("K32: RDSTART.TST: Fehler %d, kein Startvermerk\n", e); }
}
static int sperren(const SE *x)
{
    int i; for (i = 0; i < KS_MAX && v.zu[i].name[0]; i++) if (v.zu[i].key == x->key && !kcmp(v.zu[i].name, x->name, 12)) return i + 1;
    if (i == KS_MAX) { for (i = 0; i < KS_MAX - 1; i++) v.zu[i] = v.zu[i + 1]; } v.zu[i] = *x; return i + 1;
}
void start_an(void)                               /* vor der ersten Zeile aus CONFIG.SYS */
{
    static SFT s; u32 g = 0; int e; phase = 1; dat[0] = (char)('A' + bootdrv); if (ki.wahl & 0x400) sicher = 1;
    { FRAME r; fclr(&r); r.eax = 0x0100; v86_int(0x16, &r); if (!(r.fl & 0x40) && (r.eax & 0xFFFF) == 0x4200) { fclr(&r); v86_int(0x16, &r); sicher = 1; } }   /* F8 kam erst nach dem Lader */
    if (drv[bootdrv].bios < 0x80) return;         /* Disketten schreibt der Start nie: dort hilft nur F8 */
    geht = 1; if (!(e = fs_open(dat, &s))) { e = fs_read(&s, (u8 *)&v, 512, &g); if (drv[bootdrv].offen) drv[bootdrv].offen--; }
    if (e || g != 512 || kcmp(v.k, "RDS1", 4) || v.summe != k_crc32(0xFFFFFFFFUL, (u8 *)&v, 508)) kset(&v, 0, sizeof v);
    kcpy(v.k, "RDS1", 4); if (v.kern != ki.wahl >> 16) { v.fehl = 0; if (v.dran == 2) v.dran = 0; v.kern = ki.wahl >> 16; }
    if (v.dran == 1) { kprintf("K32: %s kam beim letzten Start nicht zurueck\n", v.jetzt.name); neu = (u8)sperren(&v.jetzt); } else if (v.dran == 2 && v.fehl < 2) { v.fehl++; kputs("K32: der letzte Start kam nicht bis zur Oberflaeche\n"); }
    if (v.fehl >= 2 && !sicher) sicher = 2; if (v.dran) { v.dran = 0; schreib(); }
}
int start_vor(const char *name, u32 key)          /* 0 = laden, sonst bleibt der Treiber weg */
{
    SE x; int i; if (!phase) return 0; if (sicher) { kprintf("K32: %s: abgesicherter Start, nicht geladen\n", name); return 1; }
    kset(&x, 0, sizeof x); for (i = 0; i < 12 && name[i]; i++) x.name[i] = name[i]; x.key = key ^ (ki.wahl >> 16) * 0x10001UL;
    for (i = 0; i < KS_MAX; i++) if (v.zu[i].name[0] && v.zu[i].key == x.key && !kcmp(v.zu[i].name, x.name, 12)) {
        kprintf("K32: %s gesperrt, hing bei einem frueheren Start\n", name); sagen("RD2-Kern: "); sagen(name); sagen(" hing bei einem frueheren Start und bleibt weg\n"); return 2;
    }
    v.jetzt = x; v.dran = 1; schreib(); return 0;
}
void start_innen(void *x, int an) { if (an) kcpy(x, &v.jetzt, sizeof(SE)); else if (phase) { kcpy(&v.jetzt, x, sizeof(SE)); v.dran = 1; schreib(); } }   /* ein Treiber laedt eine Schicht nach: danach steht wieder er im Vermerk */
void start_alle(void)                             /* CONFIG.SYS ist durch, die Oberflaeche beginnt */
{
    if (!phase) return; phase = 0;
    if (sicher) { kprintf("K32: abgesicherter Start%s\n", sicher == 2 ? " nach zwei Fehlstarts" : ""); sagen(sicher == 2 ? "RD2-Kern: zwei Fehlstarts, diesmal ohne Treiber\n" : "RD2-Kern: abgesicherter Start, ohne Treiber\n"); }
    if (v.dran) { v.dran = 2; schreib(); } if (geht && (v.dran || v.fehl)) probe_da |= 2;
}
void start_gut(void)                              /* die Oberflaeche laeuft oder ist geordnet zu Ende */
{
    if (!(probe_da & 2)) return; probe_da &= ~2; v.dran = v.fehl = 0; schreib(); kputs("K32: Start gelungen\n");
}
void start_ruhe(void) { if (phase && v.dran == 1) { v.dran = 2; schreib(); } }   /* INSTALL= startet ein Programm: haengt es, liegt es nicht am letzten Treiber */
int start_art(void) { return sicher; }
int start_api(u16 was, const char *name, u8 *p)   /* D70Bh: 0 = KSTART lesen, 1 = Treiber wieder erlauben (leer: alle) */
{
    KSTART *k = (KSTART *)p; int i, j, n, l = 0;
    if (!was) { kset(k, 0, sizeof *k); k->art = sicher; k->neu = neu; k->bericht = (u8)sturz_neu(0); k->vermerk = geht; k->gelungen = (u8)!(probe_da & 2); for (i = 0; i < KS_MAX; i++) if (v.zu[i].name[0]) kcpy(k->zu[k->n++], v.zu[i].name, 12); return 0; }
    if (was == 2) { if (*(u8 *)INDOS || dm.inluft || dm.imdienst) return 21; return sturz_neu(1) ? 0 : 2; }
    if (was != 1) return 1; if (*(u8 *)INDOS || dm.inluft || dm.imdienst) return 21; if (!geht) return 18;
    for (i = j = 0; i < KS_MAX; i++) { for (n = 0; n < 12 && name[n] && (name[n] & 0xDF) == (v.zu[i].name[n] & 0xDF); n++) ; if (v.zu[i].name[0] && *name && (n < 12 && (name[n] || v.zu[i].name[n]))) { v.zu[j++] = v.zu[i]; continue; } if (v.zu[i].name[0]) l++; }
    if (l) neu = 0; while (j < KS_MAX) kset(&v.zu[j++], 0, sizeof(SE)); if (!l) return 2; schreib(); return geht ? 0 : 29;
}
