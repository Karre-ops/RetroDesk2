/* FAT.C - FAT12, FAT16 und FAT32 mit Zwischenspeicher (docs/KERN32.md)
 * Schreibreihenfolge: nie auf etwas zeigen, das noch nicht geschrieben ist, nie etwas neu vergeben, auf das der Datentraeger noch zeigt.
 * Daten gehen sofort hinaus, FAT und Verzeichnisse sammeln sich in Abschnitten ueber viele Dateien. Ein Abschnitt hat zwei Stufen: ab = FAT und
 * der Inhalt neuer Ordner (darauf zeigt noch nichts), ab + 1 = Verzeichnisse. Freigegebene Cluster bleiben belegt und stehen in fr[], bis die
 * Verzeichnisse dauerhaft sind; erst schreibe() traegt sie aus, danach duerfen sie wieder vergeben werden. bis() schreibt der Reihe nach, auch
 * beim Verdraengen, und leert zwischen den Stufen den Schreibcache des Geraets. Was mehr Ordnung braucht, setzt eine schranke().
 * Vor dem ersten Schreiben von FAT oder Verzeichnis verliert eine Festplatte den Vermerk "sauber beendet", nach LANGE Takten Ruhe bekommt sie ihn wieder.
 * Wechseldatentraeger schreiben beim Schliessen, Festplatten nach RUHE oder HOECHST Takten und bei allem, was Dauerhaftigkeit verspricht. */
#include "K.H"
DRV drv[MAXDRV]; int ndrv, bootdrv; SFT sft[MAXSFT];
#define NWEG 4
typedef struct { u32 lba, zeit, ab; u8 bios, da, schmutz, d; } SEKT;   /* schmutz: 1 Verzeichnis, 2 FAT; ab: Abschnitt und Stufe */
static SEKT *sk; static u8 *sd; static u32 nset, uhr_; static u8 *lauf;   /* lauf: 8 KB Vorauslesen */
static u8 dreckig[MAXDRV]; static u8 *pruef;   /* pruef: 8 KB zum Vergleichen von Disketten, dahinter ein Sektor fuer VPUF() */
/* Ein Diskettenlaufwerk, zwei Buchstaben: immer nur die Diskette eines Buchstabens (phantom) gilt als eingelegt, nur fuer ihn gibt es
 * Gepuffertes. zwilling: beide Buchstaben meinen gerade dieselbe Diskette; unsicher: mit 440Fh umgeschaltet, noch nicht geprueft; stumm: PSP des
 * Programms, das dabei selbst gefragt hat; falschd: es liegt die Diskette des anderen Buchstabens, der Aufruf ist zu wiederholen */
u8 phantom, falschd; static u8 zwilling, unsicher; static u16 stumm;
int fat_einlw(void) { return ndrv > 1 && !drv[0].bios && !drv[1].bios; }
static int aktiv(int d) { return d > 1 || d == phantom || !fat_einlw(); }
#define NKZ 40
static u32 (*kz)[NKZ];                            /* Summen der FAT- und Wurzelsektoren, die von der Diskette bekannt sind: der Bootsektor allein unterscheidet gleich formatierte nicht */
static struct { int d; u32 cl, k, c; } ovz = { -1 };   /* zuletzt gefundener Cluster eines Ordners: k-ter der Kette ab cl */
#define NSAH 8
static struct { u32 lba; u16 off, psp; u8 da, d, nein, such; } sah[NSAH]; static u32 nsah;   /* siehe fat_sah() */
static void sahweg(void) { int i; for (i = 0; i < NSAH; i++) sah[i].da = 0; }
static u32 fremdz;     /* fremdz: zaehlt fremdes Schreiben ueber INT 13h */
#define TICKS D(0x46C)
#define RUHE 18                                   /* 1 s ohne Aenderung */
#define HOECHST 91                                /* 5 s seit der ersten */
#define LANGE 91                                  /* 5 s ohne Aenderung: der Vermerk "sauber beendet" kommt zurueck */
#define STILL 1024                                /* so viele Zeitgeberinterrupts, ohne dass sich die Uhr des BIOS bewegt: ein Programm haelt sie an */
#define ALLE 0xFFFFFFFEUL
#define NFR 512
static struct { u32 c; u8 d, gez; } fr[NFR]; static u32 nfr;   /* freigegebene Ketten; gez: in v->frei schon mitgezaehlt */
#define NNAM 128
static struct NAM { u32 h, lba; u8 d; } *nam; static u32 nnam;   /* in diesem Abschnitt verschwundene Namen: derselbe Name an anderer Stelle darf nicht vor dem Loeschen stehen */
u32 fat_wart; static u32 stand, stand0;           /* zuletzt gesehene Uhr des BIOS und irq0 dazu */
static void gemerkt(int d) { DRV *v = &drv[d]; if (TAUSCH(v->bios)) return; v->letzt = TICKS; if (!(fat_wart >> d & 1) || v->still) { fat_wart |= 1UL << d; v->seit = v->letzt; v->still = 0; } }
static int hatfrei(int d) { u32 i; for (i = 0; i < nfr; i++) if (fr[i].d == d) return 1; return 0; }
#define LEER 0xFF                                 /* unbenutzter Platz in fr[] */
static void frkurz(void) { while (nfr && fr[nfr - 1].d == LEER) nfr--; }
static void vergiss(int d) { u32 i; for (i = 0; i < nfr; i++) if (fr[i].d == d) fr[i].d = LEER; frkurz();   /* nicht umordnen: freigeben() kann gerade fuer ein anderes Laufwerk mitten in fr[] stehen */
    for (i = 0; i < nnam; ) if (nam[i].d == d) nam[i] = nam[--nnam]; else i++; fat_wart &= ~(1UL << d); }

static int fehl(int e) { return e == 3 ? 19 : e == 0x80 ? 21 : e == 4 ? 27 : e == 0x10 ? 23 : e == 6 ? 34 : 31; }   /* BIOS -> DOS */
static SEKT *finde(int b, u32 lba)
{
    u32 i, s = (lba ^ (lba >> 7) ^ b) % nset * NWEG;
    for (i = 0; i < NWEG; i++) if (sk[s + i].da && sk[s + i].lba == lba && sk[s + i].bios == b) { sk[s + i].zeit = ++uhr_; return &sk[s + i]; }
    return 0;
}
static u32 summe(const u8 *p) { u32 i, s = 0x52443253UL; for (i = 0; i < 512; i++) s = (s << 5 | s >> 27) + p[i]; return s ? s : 1; }
static void merk(int d, u32 sek, const u8 *p)     /* p 0: unbekannt */
{
    DRV *v = &drv[d]; u32 i; if (d > 1 || v->bios & 0x80) return;
    if (sek >= v->fat0 && sek - v->fat0 < v->fatsz) i = sek - v->fat0; else if (sek >= v->root0 && sek < v->data0) i = sek - v->root0 + v->fatsz; else return;
    if (i < NKZ) kz[d][i] = p ? summe(p) : 0;
}
static u8 *dat(SEKT *s) { return sd + ((u32)(s - sk) << 9); }
/* nass: ab Abschnitt nass - 1 steht Geschriebenes vielleicht erst im Schreibcache; nassd: dasselbe fuer Daten, darauf warten nur Verzeichnisse */
static int leer(int d)                            /* Schreibcache des Geraets leeren; 0 oder DOS-Fehler */
{
    DRV *v = &drv[d]; int e; if (dm.ohneleeren) return 0;
    if ((e = WL(v->bios) ? kdrv_wleeren(v->bios) : kdrv_leeren(v->bios)) != 0) return fehl(e); v->nass = v->nassd = 0; return 0;
}
/* Endgueltiger Schreibfehler: Ungeschriebenes verwerfen (der Rest passt zueinander, dafuer sorgen die Abschnitte), Laufwerk nur noch lesbar */
static void defekt(int d, int e)
{
    DRV *v = &drv[d]; u32 i; int k; SFT *s; if (kdrv_belegt(v->bios)) return;   /* ein Behandler kam dazwischen, waehrend der Plattentreiber wartet: kein Fehler der Platte */
    if (!TAUSCH(v->bios) && !v->nurles) v->sfehl = (u8)e; vergiss(d); ovz.d = -1;
    if (!v->nurles) kprintf("K32: %c: Schreibfehler, nur noch lesbar (DOS-Fehler %d)\n", 'A' + d, e);
    for (i = 0; i < nset * NWEG; i++) if (sk[i].schmutz && sk[i].d == d) sk[i].da = sk[i].schmutz = 0;
    for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && sft[i].drv == d && sft[i].gen == v->gen && (sft[i].neu || sft[i].wart))
        for (k = 0; k < MAXSFT; k++) { s = &sft[k]; if (s->ref && !s->art && s->drv == d && s->lba == sft[i].lba && s->off == sft[i].off) { s->neu = 3; s->wart = 0; } }
    v->nurles = 1; v->verm = 4; v->befreit = 0; v->nass = v->nassd = 0; v->frei = 0xFFFFFFFFUL; v->such = 2; dreckig[d] = 0;
}
/* Fehler 3, 6 und 80h heilt bei Wechseldatentraegern der Benutzer: dort bleibt alles vorgemerkt */
static int endlich(int d, int e) { return !dm.i13da && !(TAUSCH(drv[d].bios) && (e == 19 || e == 21 || e == 34)); }
#define NLEER 0x100                              /* raus(): der Fehler kam vom Leeren. Wechseldatentraeger: fehlt er, spaeter nochmals; sonst weiterschreiben und am Ende melden */
static int zwischen(int d)                        /* Leeren zwischen zwei Stufen */
{
    DRV *v = &drv[d]; int e = leer(d); if (!e) return 0;
    if (!TAUSCH(v->bios) || e == 21 || e == 34) return e | NLEER; v->lfehl = (u8)e; v->nass = v->nassd = 0; return 0;
}
/* Vermerk "sauber beendet": FAT[1], bei FAT16 Bit 15, bei FAT32 Bit 27, 1 = sauber; nur auf Festplatten. Er ist nie gesetzt, solange auf der Platte etwas
 * unstimmig sein kann. verm: Bit 0 er steht vielleicht dort und muss vor dem naechsten Schreiben weg; Bit 1 er fehlt nur unsertwegen und kommt wieder;
 * Bit 2 nicht wieder setzen (Lese- oder Schreibfehler); 0 keiner, oder er fehlte schon beim Einlesen: dann nimmt erst ein Pruefprogramm das zurueck.
 * vneu: Laufwerk neu eingelesen, der Stand auf der Platte gilt */
#define UNSER(v) (((v)->verm & 6) == 2)
#define VBIT(v) ((v)->ft == 16 ? 0x80 : 8)
static int hatverm(DRV *v) { return v->pn && !TAUSCH(v->bios) && v->ft != 12; }
#define VPUF(v) (pruef + (kdrv_platte((v)->bios) ? 8192 : 0))   /* eigener Sektor je Ebene: waehrend das BIOS schreibt, kann ein residentes Programm auf eine Platte mit Treiber schreiben, und deren Vermerk kommt dazwischen */
static u8 *vlies(DRV *v)                          /* FAT-Sektor 0 von der Platte, nicht aus dem Zwischenspeicher: dort steht vielleicht mehr. Ergebnis: das Byte mit dem Vermerk */
{
    u32 l = v->lba0 + v->fat0; u8 *b = VPUF(v); if (bios_rw(v->bios, l, 1, b, 0) && (v->nfat < 2 || bios_rw(v->bios, l + v->fatsz, 1, b, 0))) return 0;
    return b + (v->ft == 16 ? 3 : 7);
}
static int vermerk(int d, int an)                 /* 0 oder DOS-Fehler, NLEER wie bei raus() */
{
    DRV *v = &drv[d]; u32 i, l = v->lba0 + v->fat0; int e; u8 *p, *b = VPUF(v); SEKT *x;
    if (an && !UNSER(v)) return 0; if (!an && !v->vneu && !(v->verm & 1)) return 0;
    if (!hatverm(v)) { v->verm = v->vneu = 0; return 0; }
    if (!(p = vlies(v))) { if (dm.i13da || kdrv_belegt(v->bios)) return 21; v->verm = v->vneu = 0; return 0; }   /* nicht lesbar: ohne Vermerk weiter wie bisher */
    if (v->vneu) { v->vneu = 0; v->verm = (u8)(*p & VBIT(v) ? 1 | v->verm & 4 : UNSER(v) ? 2 : 0); if (an ? !UNSER(v) : !(v->verm & 1)) return 0; }
    if (an) *p |= VBIT(v); else *p &= ~VBIT(v); v->verm |= 3;
    for (i = 0; i < v->nfat; i++) if ((e = bios_rw(v->bios, l + i * v->fatsz, 1, b, 1)) != 0) return fehl(e);
    if ((x = finde(v->bios, l)) != 0) { p = dat(x) + (p - b); if (an) *p |= VBIT(v); else *p &= ~VBIT(v); }
    v->nass = 1; if ((e = leer(d)) != 0) return e | NLEER; v->verm = (u8)(an ? 1 : v->verm & 4 | 2); return 0;
}
int fat_unsauber(int d) { DRV *v = &drv[d]; u8 *p; return !drv_bereit(d) && hatverm(v) && (p = vlies(v)) != 0 && !(*p & VBIT(v)); }   /* beim Start: das letzte Mal nicht sauber beendet? */
static int raus(SEKT *s)                          /* schmutzigen Sektor schreiben; FAT auch in die Kopien */
{
    DRV *v = &drv[s->d]; u32 i; int e;
    if (!s->schmutz) return 0;
    if ((v->vneu || v->verm & 1) && (e = vermerk(s->d, 0)) != 0) return e;
    if (v->nass && v->nass <= s->ab || s->schmutz == 1 && v->nassd && v->nassd <= s->ab) { if ((e = zwischen(s->d)) != 0) return e; }
    if (!v->nass || s->ab + 1 < v->nass) v->nass = s->ab + 1;
    merk(s->d, s->lba - v->lba0, 0); if ((e = bios_rw(s->bios, s->lba, 1, dat(s), 1)) != 0) return fehl(e); merk(s->d, s->lba - v->lba0, dat(s));
    if (s->schmutz == 2) for (i = 1; i < v->nfat; i++) if ((e = bios_rw(s->bios, s->lba + i * v->fatsz, 1, dat(s), 1)) != 0) return fehl(e);
    s->schmutz = 0; return 0;
}
static int bis(int d, u32 ab)                     /* alles bis einschliesslich Abschnitt ab schreiben, der Reihe nach */
{
    u32 i, k; int e;
    for (;;) {
        for (k = 0xFFFFFFFFUL, i = 0; i < nset * NWEG; i++) if (sk[i].schmutz && sk[i].d == d && sk[i].ab < k) k = sk[i].ab;
        if (k == 0xFFFFFFFFUL || k > ab) return 0;
        for (i = 0; i < nset * NWEG; i++) if (sk[i].schmutz && sk[i].d == d && sk[i].ab == k && (e = raus(&sk[i])) != 0) { if (e & NLEER ? !TAUSCH(drv[d].bios) : endlich(d, e)) defekt(d, e & ~NLEER); return e & ~NLEER; }
    }
}
static void schranke(int d) { u32 i; drv[d].ab += 2; for (i = 0; i < nnam; ) if (nam[i].d == d) nam[i] = nam[--nnam]; else i++; }   /* was jetzt folgt, kommt nach allem Bisherigen auf den Datentraeger */
static SEKT *platz(int b, u32 lba, int *e)
{
    u32 i, k, s = (lba ^ (lba >> 7) ^ b) % nset * NWEG, weg = 0; SEKT *x;
    for (;;) {                                    /* den aeltesten; laesst er sich nicht schreiben, den naechsten */
        for (k = NWEG, i = 0; i < NWEG; i++) { if (!sk[s + i].da) { k = i; break; } if (!(weg >> i & 1) && (k == NWEG || sk[s + i].zeit < sk[s + k].zeit)) k = i; }
        if (k == NWEG) return 0;
        x = &sk[s + k]; if (!x->da || !x->schmutz || !(*e = bis(x->d, x->ab))) break; weg |= 1UL << k;
    }
    *e = 0; x->da = 1; x->lba = lba; x->bios = (u8)b; x->zeit = ++uhr_; x->schmutz = 0; return x;
}
/* Sektor sek des Laufwerks d; vor = so viele Sektoren duerfen vorausgelesen werden */
static u8 *hole(int d, u32 sek, u32 vor, int *e)
{
    DRV *v = &drv[d]; u32 lba = v->lba0 + sek, n, i, z; int k = 0, kop = 0; SEKT *s = finde(v->bios, lba);
    *e = 0; if (!v->da) { *e = 34; return 0; }    /* mitten in der Arbeit gewechselt */
    if (sek >= v->nsec) { *e = 31; return 0; }    /* dahinter liegt etwas anderes */
    if (s) return dat(s);
    n = vor > 16 ? 16 : vor ? vor : 1;
    if (sek + n > v->nsec) n = v->nsec > sek ? v->nsec - sek : 1;
    if (v->ft != 32 && !(v->bios & 0x80)) { i = v->spt - lba % v->spt; if (n > i) n = i; }
nochmal:
    z = fremdz; if (bios_rw(v->bios, lba, n, lauf, 0)) { n = 1; if ((*e = bios_rw(v->bios, lba, 1, lauf, 0)) != 0) {
        *e = fehl(*e); if (!TAUSCH(v->bios) && endlich(d, *e) && !kdrv_belegt(v->bios)) v->verm |= 4; if (v->nfat < 2 || sek < v->fat0 || sek - v->fat0 >= v->fatsz || !endlich(d, *e)) return 0;   /* FAT nicht lesbar: die Kopie nehmen */
        if (bios_rw(v->bios, lba + v->fatsz, 1, lauf, 0)) return 0; *e = 0; kop = 1; kprintf("K32: %c: FAT-Sektor %u aus der Kopie\n", 'A' + d, sek - v->fat0);
    } }
    for (i = n; i-- > 0; ) {                      /* der gewuenschte Sektor zuletzt, damit ihn keiner verdraengt */
        if (finde(v->bios, lba + i)) continue;
        if (!(s = platz(v->bios, lba + i, e))) return 0;
        if (!v->da) { s->da = 0; *e = 34; return 0; }   /* beim Freimachen gewechselt: das Gelesene ist vom alten Datentraeger */
        s->d = (u8)d; kcpy(dat(s), lauf + (i << 9), 512); merk(d, sek + i, kop ? 0 : lauf + (i << 9));   /* gleich() liest nur die erste FAT */
    }
    if (z != fremdz && k++ < 3) { fat_weg(d); goto nochmal; }   /* inzwischen hat jemand geschrieben */
    return dat(finde(v->bios, lba));
}
/* Sektor zum Aendern holen und fuer Stufe st (0 FAT und neuer Ordnerinhalt, 1 Verzeichnis) vormerken; der Aufrufer aendert sofort, ohne BIOS-Aufruf
 * dazwischen. Gehoert der Sektor noch zu einem frueheren Abschnitt, wird der erst geschrieben. Der Inhalt eines neuen Ordners bleibt in Stufe 0:
 * bis der Verweis auf ihn hinausgeht, erreicht ihn niemand */
static u8 *heb(int d, u32 sek, u32 vor, int art, int st, int *e)
{
    DRV *v = &drv[d]; u8 *p; SEKT *s; u32 z;
    for (;;) {
        if (v->nurles) { *e = 19; return 0; }
        if (!(p = hole(d, sek, vor, e))) return 0;
        s = &sk[(p - sd) >> 9]; z = v->ab + st; if (s->schmutz && s->ab == v->ab) z = v->ab;
        if (!s->schmutz || s->ab == z) break; if ((*e = bis(d, s->ab)) != 0) return 0;
    }
    s->schmutz = (u8)art; s->d = (u8)d; s->ab = z; dreckig[d] = 1; gemerkt(d); return p;
}
static void verwerfen(int b)                      /* anderer Datentraeger: auch Ungeschriebenes gehoert nicht mehr hierher, offene Dateien sind ungueltig */
{
    u32 i; int d;
    for (i = 0; i < nset * NWEG; i++) if (sk[i].bios == b) sk[i].da = sk[i].schmutz = 0;
    ovz.d = -1; if (b < 0x80) { zwilling = 0; sahweg(); }
    for (d = 0; d < ndrv; d++) if (drv[d].bios == b && aktiv(d)) { if (d < 2) kset(kz[d], 0, sizeof kz[d]); drv[d].ordw = 1; drv[d].da = drv[d].prf = 0; drv[d].gen++; drv[d].summe = 0; drv[d].spt = 0; drv[d].nurles = drv[d].befreit = drv[d].alt = drv[d].lfehl = drv[d].sfehl = 0; drv[d].nass = drv[d].nassd = 0; dreckig[d] = 0; vergiss(d); }
}
static int freigeben(int d);
static int geaendert(int d)                       /* offene Datei, deren Eintrag noch nicht stimmt: ihre Cluster gelten bis zum Schliessen als verloren */
{
    int i; for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && sft[i].drv == d && sft[i].neu && sft[i].gen == drv[d].gen) return 1; return 0;
}
static void ruhig(int d) { if (UNSER(&drv[d])) drv[d].still = 1; else fat_wart &= ~(1UL << d); }   /* alles ist dauerhaft */
static int schreibe(int d, int ganz)              /* 0 oder der erste Fehler; Ungeschriebenes bleibt dann vorgemerkt. ganz: zuletzt auch den Schreibcache leeren, 2: und als sauber vermerken */
{
    int a, k, e, erg = 0; u8 *p; stand0 = irq0;
    for (k = 0; k < ndrv; k++) {
        if (d >= 0 && k != d) continue;
        if (drv[k].bios == KEINLW || drv[k].nurles) { fat_wart &= ~(1UL << k); continue; }
        if (!dreckig[k] && !WL(drv[k].bios) && !kdrv_platte(drv[k].bios) && !(ganz == 2 && UNSER(&drv[k]))) { ruhig(k); continue; }
        e = 0; if (!TAUSCH(drv[k].bios) && !kdrv_platte(drv[k].bios)) kdrv_tastfat(1);   /* Strg+Alt+Entf erst danach */
        if (hatfrei(k) && (e = bis(k, ALLE)) == 0) { schranke(k); e = freigeben(k); }
        if (!e && dreckig[k] && drv[k].ft == 32 && drv[k].infos && (p = heb(k, drv[k].infos, 1, 1, 0, &a)) != 0) { D(p + 488) = drv[k].frei; D(p + 492) = drv[k].such; }   /* davon haengt nichts ab */
        if (!e && dreckig[k]) e = bis(k, ALLE);
        if (!e) {
            dreckig[k] = 0;
            if (ganz) { if ((e = leer(k)) == 0) { for (a = 0; a < MAXSFT; a++) if (sft[a].drv == k) sft[a].wart = 0; if (!dm.ohneleeren) {
                drv[k].befreit = 0; if (ganz == 2 && drv[k].da && !geaendert(k) && (e = vermerk(k, 1)) != 0) { a = e & NLEER || endlich(k, e); e &= ~NLEER; if (a) defekt(k, e); }   /* FAT-Sektor 0 ist nicht mehr beschreibbar: gleich nur noch lesbar, sonst gelten die naechsten Aenderungen als gelungen und gehen beim Austragen verloren */
                if (!drv[k].nurles) ruhig(k);
            } } else if (!TAUSCH(drv[k].bios)) defekt(k, e); }
            if (!e) e = drv[k].lfehl; drv[k].lfehl = 0;
        }
        else if (e == 19 && TAUSCH(drv[k].bios)) verwerfen(drv[k].bios);   /* schreibgeschuetzt: nichts davon darf auf die naechste Diskette */
        if (fat_wart >> k & 1 && (e || !drv[k].still)) drv[k].seit = drv[k].letzt = TICKS;   /* ging noch nicht: nicht bei jedem Takt wieder */
        if (!erg) erg = e; kdrv_tastfat(0);
    }
    return erg;
}
int fat_flush(int d) { return schreibe(d, 1); }
int fat_ruhe(int d) { return schreibe(d, 2); }
int fat_halb;                                     /* Laufwerk + 1: der Vorgang ist fertig, nur das Schreiben ging noch nicht. Zum Wiederholen genuegt fat_flush() */
static int fertig(int d, int ganz) { int e = TAUSCH(drv[d].bios) ? schreibe(d, ganz) : 0; if (e && dreckig[d]) fat_halb = d + 1; return e; }   /* Ende eines Vorgangs: Festplatten sammeln weiter */
static int faellig(int d)                         /* 1 schreiben, 2 dazu als sauber vermerken; auch sofort, solange Strg und Alt gedrueckt sind: gleich kommt vielleicht Entf */
{
    DRV *v = &drv[d]; int s = (*(u8 *)0x417 & 12) == 12; if (!(fat_wart >> d & 1)) return 0; if (TICKS != stand) { stand = TICKS; stand0 = irq0; }
    if (!v->still) return s ? 2 : TICKS - v->letzt >= RUHE || TICKS - v->seit >= HOECHST || irq0 - stand0 >= STILL;
    if (!s && TICKS - v->letzt < LANGE && irq0 - stand0 < STILL * 4) return 0;
    if (!v->da || geaendert(d)) { v->letzt = TICKS; return 0; } return 2;
}
int fat_reif(void) { int d; for (d = 0; d < ndrv; d++) if (faellig(d)) return 1; return 0; }
void fat_faellig(int nurtreiber)                  /* nurtreiber: ohne BIOS-Aufruf, also auch mitten in einem Programm */
{
    int d, k; for (d = 0; d < ndrv; d++) if ((k = faellig(d)) != 0 && (!nurtreiber || kdrv_platte(drv[d].bios))) schreibe(d, k);
}
void fat_ende(void)                               /* Neustart, Ausschalten, Halt: Platten mit Treiber stehen nie mitten in einem Vorgang, die uebrigen nur, wenn das BIOS frei ist */
{
    int d; for (d = 0; d < ndrv; d++) if (fat_wart >> d & 1 && (kdrv_platte(drv[d].bios) || !dm.d_eigen && !dm.i13da && !kdrv_wartet(0))) schreibe(d, 2);
}
int fat_cache(int d) { return leer(d); }
void fat_leerfehl(int b, int e)                   /* Leeren der Platte gescheitert: das kann Geschriebenes jedes Laufwerks darauf treffen, das naechste Leeren meldet trotzdem Erfolg */
{
    int d; for (d = 0; d < ndrv; d++) if (drv[d].bios == b && (drv[d].nass || drv[d].nassd)) defekt(d, fehl(e));
}
static void raeum(int d) { u32 i; ovz.d = -1; if (aktiv(d)) for (i = 0; i < nset * NWEG; i++) if (sk[i].bios == drv[d].bios && !sk[i].schmutz) sk[i].da = 0; }   /* Gelesenes verwerfen, die Diskette ist dieselbe */
void fat_weg(int d) { raeum(d); if (d < 2) kset(kz[d], 0, sizeof kz[d]); }   /* dasselbe nach fremdem Schreiben: auch die Summen gelten nicht mehr */
void fat_bios13(int b, int art)
{
    int d; if (kdrv_belegt(b)) return;            /* der Zugriff wird abgelehnt */
    if (art == 1) fremdz++;                       /* das Dateisystem kann mitten in der Arbeit sein: eingelesen wird erst vor dem naechsten Aufruf neu */
    for (d = 0; d < ndrv; d++) if (drv[d].bios == b && aktiv(d)) {
        if (dreckig[d] || UNSER(&drv[d]) && (art & 1 || art == 2 && !geaendert(d))) { if (!dm.d_eigen) schreibe(d, art ? 2 : 1);   /* auch vor dem Lesen: sonst schreibt das Programm die FAT spaeter ohne den Vermerk zurueck */
            else if (kdrv_platte(b)) bis(d, ALLE); }   /* d_eigen: Lesepuffer und BIOS sind gerade belegt */
        if (art == 1) { fat_weg(d); drv[d].alt = 1; if (kdrv_platte(b)) gemerkt(d); } else if (art == 2 && b < 0x80) drv[d].prf = 1;
    }
}
int fat_hat(int d) { int i; for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && sft[i].drv == d && sft[i].gen == drv[d].gen) return 1; return 0; }   /* offene Dateien */
static int gleich(int d)                          /* liegt die Diskette, die zu Buchstabe d gehoert? 1 ja, 0 nein, < 0 BIOS-Fehler */
{
    DRV *v = &drv[d]; u32 i, k, n, g, sek; int e; if (!v->summe) return 0;
    if (v->spt) bios_geo(v->bios, &v->spt, &v->heads);
    dm.d_wechsel++; e = bios_rw(v->bios, 0, 1, pruef, 0); dm.d_wechsel--; if (e) return -e; if (summe(pruef) != v->summe) return 0;
    if (d < 2 && v->nsec) for (i = 0; i < NKZ; i = k) {   /* Stuecke bis 16 Sektoren, nicht ueber die Grenze zwischen FAT und Wurzel */
        k = i + 1; if (!kz[d][i]) continue; g = i < v->fatsz ? v->fatsz : NKZ;
        for (n = 1; k < g && k < NKZ && k - i < 16; k++) if (kz[d][k]) n = k - i + 1;
        sek = i < v->fatsz ? v->fat0 + i : v->root0 + i - v->fatsz; dm.d_wechsel++; e = bios_rw(v->bios, sek, n, pruef, 0); dm.d_wechsel--; if (e) return -e;
        while (n--) if (kz[d][i + n] && summe(pruef + (n << 9)) != kz[d][i + n]) return 0;
    }
    return 1;
}
int fat_wechsel(int b)                            /* Wechsel gemeldet oder moeglich. Ist etwas offen oder ungeschrieben, entscheidet der Inhalt: manche Laufwerke melden immer einen Wechsel */
{
    int d, e, auf;
    for (d = 0; d < ndrv && !(drv[d].bios == b && drv[d].da && aktiv(d)); d++) ;
    if (d >= ndrv) return 1;
    if ((auf = fat_hat(d)) != 0 || dreckig[d]) {
        if ((e = gleich(d)) < 0) return e;
        if (e) { raeum(d); drv[d].prf = 0; return 0; }
        if (auf && d < 2 && fat_einlw()) {        /* zu frueh gewechselt: nichts verwerfen, drv_bereit() fragt nach der richtigen */
            e = gleich(d ^ 1); if (drv[d].spt) bios_geo(b, &drv[d].spt, &drv[d].heads); if (e == 1) { raeum(d); drv[d].prf = falschd = 1; return 2; }
        }
        kprintf("K32: andere Diskette in %x, offene Dateien ungueltig\n", b);
    }
    verwerfen(b); return 1;
}

/* ---- FAT ---- */
static u32 clsek(DRV *v, u32 c) { return v->data0 + (c - 2) * v->spc; }
static u32 fatget(int d, u32 c, int *e)           /* 0 frei, >= 0FFFFFF8h Ende */
{
    DRV *v = &drv[d]; u8 *p; u32 o, w;
    if (v->ft == 12) {
        o = c + c / 2; if (!(p = hole(d, v->fat0 + (o >> 9), 8, e))) return 0;
        w = p[o & 511]; o++; if (!(p = hole(d, v->fat0 + (o >> 9), 8, e))) return 0;
        w |= (u32)p[o & 511] << 8; w = c & 1 ? w >> 4 : w & 0xFFF; return w >= 0xFF7 ? w | 0x0FFFF000UL : w;
    }
    o = v->ft == 16 ? c * 2 : c * 4;
    if (!(p = hole(d, v->fat0 + (o >> 9), 8, e))) return 0;
    if (v->ft == 16) { w = W(p + (o & 511)); return w >= 0xFFF7 ? w | 0x0FFF0000UL : w; }
    return D(p + (o & 511)) & 0x0FFFFFFFUL;
}
u32 fat_lage(const SFT *s, u32 n)                 /* erster Sektor auf dem Datentraeger, wenn die ersten n Sektoren der Datei am Stueck liegen, sonst 0 */
{
    DRV *v = &drv[s->drv]; u32 c = s->start, i; int e = 0; if (c < 2) return 0;
    for (i = v->spc; i < n; i += v->spc, c++) if (fatget(s->drv, c, &e) != c + 1 || e) return 0; return v->lba0 + clsek(v, s->start);
}
static int fatset(int d, u32 c, u32 w)
{
    DRV *v = &drv[d]; u8 *p; u32 o; int e;
    if (v->ft == 12) {
        o = c + c / 2; if (!(p = heb(d, v->fat0 + (o >> 9), 8, 2, 0, &e))) return e;
        p[o & 511] = (u8)(c & 1 ? (p[o & 511] & 15) | (w << 4) : w);
        o++; if (!(p = heb(d, v->fat0 + (o >> 9), 8, 2, 0, &e))) return e;
        p[o & 511] = (u8)(c & 1 ? w >> 4 : (p[o & 511] & 0xF0) | ((w >> 8) & 15));
        return 0;
    }
    o = v->ft == 16 ? c * 2 : c * 4;
    if (!(p = heb(d, v->fat0 + (o >> 9), 8, 2, 0, &e))) return e;
    if (v->ft == 16) W(p + (o & 511)) = (u16)w; else D(p + (o & 511)) = (D(p + (o & 511)) & 0xF0000000UL) | (w & 0x0FFFFFFFUL);
    return 0;
}
static int eins(int d, u32 a, u32 b)              /* stehen beide FAT-Eintraege im selben Sektor? */
{
    int t = drv[d].ft; if (t != 12) return a >> (t == 16 ? 8 : 7) == b >> (t == 16 ? 8 : 7);
    if (a > b) { u32 x = a; a = b; b = x; } return (a + a / 2) >> 9 == (b + b / 2 + 1) >> 9;
}
/* Verweis auf c, das am Kettenende steht. Nennt schon ein Eintrag die Kette (lose = 0), muss c vorher dauerhaft sein, ausser beides steht im selben
 * Sektor; inhalt: der Inhalt von c auch (Ordner) */
static int losen(int d, u32 c);
static int haenge(int d, u32 nach, u32 c, int lose, int inhalt)
{
    int e; if (!lose && (inhalt || !eins(d, nach, c))) { if ((e = bis(d, drv[d].ab)) == 0 && (e = zwischen(d)) != 0) { e &= ~NLEER; if (!TAUSCH(drv[d].bios)) defekt(d, e); } if (e) { losen(d, c); return e; } }
    return fatset(d, nach, c);
}
static u32 neucl(int d, u32 nach, int *e)         /* freien Cluster suchen, moeglichst hinter nach, und als Ende eintragen */
{
    DRV *v = &drv[d]; u32 i, c; int k;
  for (k = 0; k < 2; k++) {
    c = nach ? nach + 1 : v->such;
    if (v->befreit) {                             /* auf Freigegebenes zeigt der Datentraeger vielleicht noch */
        if ((*e = bis(d, ALLE)) != 0) return 0; if ((*e = leer(d)) != 0) { if (!TAUSCH(v->bios)) defekt(d, *e); return 0; }
        v->befreit = 0;
    }
    for (i = 0; i < v->ncl; i++, c++) {
        if (c < 2 || c >= v->ncl + 2) c = 2;
        if (!fatget(d, c, e)) {
            if (*e) return 0;
            if ((*e = fatset(d, c, 0x0FFFFFFFUL)) != 0) return 0;
            v->such = c + 1; if (v->frei != 0xFFFFFFFFUL && v->frei) v->frei--;
            return c;
        }
    }
    if (!hatfrei(d)) break; if ((*e = schreibe(d, 1)) != 0) return 0;   /* voll, aber es wartet Freigegebenes */
  }
    *e = 39; return 0;                            /* Datentraeger voll */
}
static int freigeben(int d)                       /* wartende Ketten austragen; die Eintraege, die auf sie zeigten, sind geschrieben, die Schranke steht */
{
    DRV *v = &drv[d]; u32 i, n, z; int e;
    for (i = 0; i < nfr; ) {
        if (fr[i].d != d) { i++; continue; }
        for (e = 0, z = 0; fr[i].c >= 2 && fr[i].c < v->ncl + 2 && z++ <= v->ncl; fr[i].c = n) {   /* fr[i] geht mit: wird die Arbeit abgebrochen, stimmt der Rest */
            u32 c = fr[i].c; n = fatget(d, c, &e); if (e || (e = fatset(d, c, 0)) != 0) break;
            v->befreit = 1; if (!fr[i].gez && v->frei != 0xFFFFFFFFUL) v->frei++; if (c < v->such) v->such = c;
        }
        if (e && (v->nurles || !endlich(d, e))) return e;
        if (i < nfr && fr[i].d == d) fr[i].d = LEER; i++;   /* nicht lesbar: der Rest der Kette bleibt belegt */
    }
    frkurz(); return 0;
}
static u32 frplatz(void) { u32 i; for (i = 0; i < nfr && fr[i].d != LEER; i++) ; return i; }   /* NFR: voll */
static int losen(int d, u32 c)                    /* Kette ab c freigeben, sobald nichts mehr auf sie zeigt; den Verweis hat der Aufrufer schon geaendert */
{
    int e; u32 i; ovz.d = -1; if (c < 2 || c >= drv[d].ncl + 2 || !drv[d].da || drv[d].nurles) return 0;
    if ((i = frplatz()) == NFR) { if ((e = schreibe(d, 1)) != 0 || (i = frplatz()) == NFR && (e = schreibe(-1, 1)) != 0) return e; if ((i = frplatz()) == NFR) return 31; }
    fr[i].c = c; fr[i].d = (u8)d; fr[i].gez = 0; if (i == nfr) nfr++; dreckig[d] = 1; gemerkt(d); return 0;
}
u32 fat_frei(int d)
{
    DRV *v = &drv[d]; u32 c, n = 0, i, z; int e = 0;
    if (v->frei == 0xFFFFFFFFUL) { for (c = 2; c < v->ncl + 2; c++) { if (!fatget(d, c, &e)) n++; if (e) return 0; } v->frei = n; for (i = 0; i < nfr; i++) if (fr[i].d == d) fr[i].gez = 0; }
    for (i = 0; i < nfr; i++) if (fr[i].d == d && !fr[i].gez) {   /* Wartendes zaehlt als frei */
        for (n = z = 0, c = fr[i].c; c >= 2 && c < v->ncl + 2 && z++ <= v->ncl; n++) { c = fatget(d, c, &e); if (e) return v->frei; }
        if (z > v->ncl) { if (schreibe(d, 1) || hatfrei(d)) return v->frei; v->frei = 0xFFFFFFFFUL; return fat_frei(d); }   /* Kette im Kreis: austragen, dann neu zaehlen */
        v->frei += n; fr[i].gez = 1;
    }
    return v->frei;
}

/* ---- Laufwerke ---- */
static int fattyp(u8 t) { return t == 1 || t == 4 || t == 6 || t == 0xB || t == 0xC || t == 0xE; }
static int fatboot(const u8 *b, u32 fak)                 /* glaubhafter Bootsektor mit FAT? */
{
    u32 n = W(b + 19) ? W(b + 19) : D(b + 32), f = W(b + 22) ? W(b + 22) : D(b + 36), s = b[13], w = W(b + 11) >> 9; if (!w) return 0;
    return (b[0] == 0xEB || b[0] == 0xE9) && (W(b + 11) == 512 || W(b + 11) == fak << 9) && s && !(s & (s - 1)) && W(b + 14) && b[16] && b[16] <= 4 && b[21] >= 0xF0 && f && f < 0x1000000UL && n > W(b + 14) + b[16] * f + (W(b + 17) + 16 * w - 1) / (16 * w);
}
static int wsuchen(int d)                         /* Wechseldatentraeger: ohne Einteilung ab Sektor 0, sonst die erste FAT-Partition, erste logische oder irgendeine */
{
    DRV *v = &drv[d]; u8 *b = lauf, tab[64], *p; int e, i, k, t; u32 a, n, ext, res, fak = kdrv_fak(v->bios); u8 med;   /* Partitionstabellen zaehlen in Bloecken des Geraets */
    if ((e = bios_rw(v->bios, 0, 1, b, 0)) != 0) return fehl(e);
    v->lba0 = 0; v->pn = v->msek; v->pt = (u8)(v->msek > 1048576UL ? 0x0C : 6);
    if (W(b + 510) != 0xAA55) return 0;
    kcpy(tab, b + 446, 64); for (i = k = 0; i < 4; i++) { if (tab[i * 16] & 0x7F) return 0; if (tab[i * 16 + 4]) k = 1; } if (!k) return 0;
    if (fatboot(b, fak)) {                           /* beides: gehoert der Bootsektor wirklich zu einer FAT? */
        res = W(b + 14) * (W(b + 11) >> 9); med = b[21]; if ((e = bios_rw(v->bios, res, 1, b, 0)) != 0) return fehl(e);
        if (b[0] == med && b[1] == 0xFF) return 0;
    }
    for (k = 0; k < 3; k++) for (i = 0; i < 4; i++) {
        p = tab + i * 16; t = p[4]; a = D(p + 8) * fak; n = D(p + 12) * fak; if (!t || t == 0xEE || !a || !n || a >= v->msek) continue;
        if (t == 5 || t == 0xF) {
            if (k != 1) continue;
            for (ext = a, t = 0; t < 24; t++) {
                if ((e = bios_rw(v->bios, ext, 1, b, 0)) != 0) return fehl(e); if (W(b + 510) != 0xAA55) break;
                if (fattyp(b[450]) && ext + D(b + 454) * fak < v->msek) { v->lba0 = ext + D(b + 454) * fak; v->pn = D(b + 458) * fak; v->pt = b[450]; goto da; }
                if (b[466] != 5 && b[466] != 0xF || a + D(b + 470) * fak >= v->msek) break; ext = a + D(b + 470) * fak;
            }
            continue;
        }
        if (k == 1 || !k && !fattyp((u8)t)) continue;
        v->lba0 = a; v->pn = n; v->pt = (u8)t; goto da;
    }
    return 0;
da: if (v->pn > v->msek - v->lba0) v->pn = v->msek - v->lba0; return 0;
}
static u32 aufbau(DRV *v) { return v->serial * 31 + v->data0 * 37 + v->fatsz * 41 + v->nsec * 43 + v->ncl * 47 + v->spc * 53 + v->rootcl; }
static int bpb(int d)
{
    static const u8 std[6] = { 9, 9, 15, 9, 18, 36 };
    DRV *v = &drv[d]; u8 *b = lauf; u32 s = 9, h = 2, n, res, f = 1, alt = fat_hat(d) ? aufbau(v) : 0; int e;
    if (WL(v->bios) && (e = wsuchen(d)) != 0) return e;
    if (bios_geo(v->bios, &s, &h)) return 21;
    dm.d_wechsel++; e = bios_rw(v->bios, v->lba0, 1, b, 0); dm.d_wechsel--; if (e) return fehl(e);
    if (v->bios < 0x80) { n = summe(b); if (v->summe && v->summe != n) { h = v->spt; s = v->heads; verwerfen(v->bios); v->spt = h; v->heads = s; } v->summe = n; }
    if (v->bios & 0x80 && (n = kdrv_fak(v->bios)) > 1) { if (W(b + 11) == n << 9) f = n; if (!v->nurles) kprintf("K32: %c: Bloecke zu %u Bytes, nur lesbar\n", 'A' + d, n << 9); v->nurles = 1; v->verm = 4; }   /* DISK.C nimmt nichts zum Schreiben an */
    if (W(b + 11) != f << 9 || !b[13] || !b[16] || (b[0] != 0xEB && b[0] != 0xE9) || WL(v->bios) && !fatboot(b, f)) {   /* auch DOS-1.x-Disketten ohne BPB */
        if (v->bios < 0x80) { s = v->spt ? v->spt : std[v->pt > 5 ? 5 : v->pt]; h = v->spt && v->heads ? v->heads : 2; bios_geo(v->bios, &s, &h); }   /* fuer rohe Zugriffe: wie mit 440Dh eingestellt oder nach der Laufwerksart */
        if (WL(v->bios)) { v->spt = s; v->heads = h; }
        return 26;
    }
    if (b[13] * f > 128 || (W(b + 22) ? W(b + 22) : D(b + 36)) > 0xFFFFFFUL / f || (W(b + 19) ? W(b + 19) : D(b + 32)) > 0xFFFFFFFFUL / f) return 26;
    ovz.d = -1; v->spc = b[13] * f; v->nfat = b[16]; v->rootn = W(b + 17); v->media = b[21];
    v->nsec = (W(b + 19) ? W(b + 19) : D(b + 32)) * f; v->fatsz = (W(b + 22) ? W(b + 22) : D(b + 36)) * f;   /* ab hier alles in Sektoren zu 512 Bytes */
    v->fat0 = res = W(b + 14) * f; v->root0 = v->fat0 + v->nfat * v->fatsz; v->data0 = v->root0 + (v->rootn + 16 * f - 1) / (16 * f) * f;
    if (!res || v->fatsz >= 0x1000000UL || v->nsec <= v->data0) return 26;
    v->ncl = (v->nsec - v->data0) / v->spc; v->ft = (u8)(!W(b + 22) ? 32 : v->ncl < 4085 ? 12 : 16);
    /* die Art folgt aus den Angaben, benutzt wird nur, was in der Partition und in der FAT Platz hat */
    if (v->bios & 0x80 && v->pn && v->nsec > v->pn) { v->nsec = v->pn; if (v->nsec <= v->data0) return 26; v->ncl = (v->nsec - v->data0) / v->spc; }
    n = v->ft == 12 ? v->fatsz * 1024 / 3 : v->fatsz * (v->ft == 16 ? 256 : 128); if (n > (v->ft == 16 ? 0xFFF7UL : 0x0FFFFFF7UL)) n = v->ft == 16 ? 0xFFF7UL : 0x0FFFFFF7UL;
    if (n < 3) return 26; if (v->ncl > n - 2) v->ncl = n - 2; if (!v->ncl) return 26;
    n = v->ft == 32 ? 64 : 36;
    v->rootcl = v->ft == 32 ? D(b + 44) & 0x0FFFFFFFUL : 0; v->infos = v->ft == 32 ? W(b + 48) * f : 0;
    if (v->ft == 32) {                            /* unbekannte Fassung oder Wurzel ausserhalb: Finger weg. Ohne Spiegelung gilt nur eine FAT */
        if (W(b + 42) || v->rootcl < 2 || v->rootcl >= v->ncl + 2) return 26;
        if (b[40] & 0x80) { if ((b[40] & 15) >= v->nfat) return 26; v->fat0 += (b[40] & 15) * v->fatsz; v->nfat = 1; }
    }
    v->serial = b[n + 2] == 0x29 || b[n + 2] == 0x28 ? D(b + n + 3) : 0;
    if (!(v->bios & 0x80)) { v->spt = W(b + 24) ? W(b + 24) : 9; v->heads = W(b + 26) ? W(b + 26) : 2; bios_geo(v->bios, &v->spt, &v->heads); }
    else { v->spt = s; v->heads = h; }
    if (alt && alt != aufbau(v) && fat_hat(d)) { v->gen++; v->verm = 0; vergiss(d); kprintf("K32: %c: neues Dateisystem, offene Dateien ungueltig\n", 'A' + d); }   /* jemand hat formatiert */
    v->frei = 0xFFFFFFFFUL; v->such = 2; v->da = v->vneu = 1;
    if (v->infos && v->infos < res && !bios_rw(v->bios, v->lba0 + v->infos, 1, b, 0) && D(b) == 0x41615252UL && D(b + 484) == 0x61417272UL) {
        if (D(b + 488) <= v->ncl) v->frei = D(b + 488);
        if (D(b + 492) >= 2 && D(b + 492) < v->ncl + 2) v->such = D(b + 492);
    } else v->infos = 0;
    return 0;
}
int drv_gibt(int d) { return d >= 0 && d < ndrv && drv[d].bios != KEINLW; }
void fat_neuedisk(int b)
{
    int i; for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && drv[sft[i].drv].bios == b && sft[i].gen == drv[sft[i].drv].gen) { kprintf("K32: %c: anderer Datentraeger, offene Dateien ungueltig\n", 'A' + sft[i].drv); break; }
    verwerfen(b);
}
static int alles(int d)
{
    int i, e, erg = 0;
    for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && sft[i].drv == d && sft[i].neu && sft[i].gen == drv[d].gen && (e = fat_close(&sft[i])) != 0 && !erg) erg = e;
    e = fat_flush(d); return erg ? erg : e;
}
int fat_alles(int d) { int e; dm.ohneleeren++; e = alles(d); dm.ohneleeren--; return e; }
static int wbereit(int d)                         /* Treiber fragen: Datentraeger da, derselbe? */
{
    DRV *v = &drv[d]; u32 n = 0; int i, e = 0;
    if (kdrv_wmeld(v->bios)) fat_neuedisk(v->bios);
    if (v->da && TICKS - v->zeit < 2) return 0;
    for (i = 0; i < 3 && (e = kdrv_wbereit(v->bios, &n)) == 6; i++) fat_neuedisk(v->bios);
    if (e) return fehl(e);
    if (!n) n = 0xFFFFFFFFUL; if (kdrv_wmeld(v->bios) || v->da && n != v->msek) fat_neuedisk(v->bios);
    v->msek = n; v->zeit = TICKS; return 0;      /* die Zeit zaehlt ab der Frage, sonst faellt bei pausenlosen Zugriffen kein Wechsel auf */
}
/* ---- Ein Diskettenlaufwerk, zwei Buchstaben ---- */
static void umstellen(int d) { raeum(phantom); phantom = (u8)d; *(u8 *)0x504 = (u8)d; }
void fat_phantom(int d)                           /* 440Fh: das Programm hat selbst gefragt. Die Diskette ist vielleicht schon eine andere: Gesammeltes nur auf die richtige */
{
    int a = phantom; stumm = dos_psp(); if (d == a) return;
    if (dreckig[a]) { if (gleich(a) == 1) alles(a); else fat_wechsel(0); if (dreckig[a]) verwerfen(0); }
    umstellen(d); unsicher = 1;
}
void fat_stumm(u16 p) { if (stumm == p) stumm = 0; sahweg(); }   /* das Programm endet */
/* Buchstabe d soll gelten: Ungeschriebenes hinaus, zum Wechsel auffordern, Diskette pruefen. Gehoeren zu d offene Dateien, muss es ihre Diskette sein.
 * Liegt noch die des anderen Buchstabens, wird noch einmal gefragt: ein COPY mit versehentlich nicht gewechselter Diskette leerte sonst die Quelle. Wer
 * es so will, nimmt mit G dieselbe fuer beide, dann schuetzt offen() die offenen Dateien. Wer mit 440Fh selbst fragt, bekommt Fehler 21 statt Text */
static int waehlen(int d)
{
    static const char *const text[] = { "Bitte Diskette", "Falsche oder keine Diskette.\nDie richtige", "Es liegt noch dieselbe Diskette.\nDie richtige" };
    DRV *v = &drv[d]; int o = d ^ 1, e = 0, grund = 0, frage = d != phantom, zw = 0, auf = fat_hat(d), laut = !stumm || stumm != dos_psp(), nochmal = !frage;
    if (frage && !drv[phantom].da && fat_hat(phantom)) drv_bereit(phantom);   /* roh beschrieben: neu einlesen, sonst ist ihre Diskette spaeter nicht mehr zu erkennen */
    if (frage) { if ((dreckig[phantom] || fat_hat(phantom)) && (e = alles(phantom)) != 0) return e; letztlw = d; if (auf && !laut || zwilling && gleich(o) == 1) frage = 0; }
    for (;; frage = 1) {
        if (frage && (e = dos_lwfrage(d, text[grund], grund)) != 0) { if (e == 1) return 21; zw = 1; break; }
        if (!auf) {
            if (!laut && !fat_hat(o)) break; e = gleich(o); if (e < 0 && laut && (e == -0x80 || !nochmal++)) { grund = 1; continue; }   /* leer oder unformatiert: das unterscheidet nicht jedes BIOS */
            if (e != 1) break; if (!laut || zwilling) { zw = 1; break; } grund = 2; continue;
        }
        if ((e = gleich(d)) == 1) { zw = zwilling && gleich(o) == 1; break; }
        if (!e && zwilling && gleich(o) == 1) { zw = 1; kcpy(kz[d], kz[o], sizeof kz[d]); v->summe = drv[o].summe; v->frei = 0xFFFFFFFFUL; v->such = 2; break; }   /* ueber den anderen Buchstaben veraendert */
        if (!laut) return 21; grund = 1;
    }
    if (!zw) sahweg(); umstellen(d); unsicher = (u8)(e < 0); zwilling = (u8)zw; v->prf = 0; v->zeit = TICKS;
    if (!auf) { v->da = 0; v->ordw = 1; kset(kz[d], 0, sizeof kz[d]); } if (v->spt) bios_geo(0, &v->spt, &v->heads); return 0;
}
int fat_waehl(int d) { return d < 2 && (d != phantom || unsicher) && fat_einlw() ? dm.dos_raeumt ? 21 : waehlen(d) : 0; }
int drv_bereit(int d)
{
    DRV *v; FRAME r; int e;
    if (!drv_gibt(d)) return 15;
    v = &drv[d]; letztlw = d;
    if ((e = fat_waehl(d)) != 0) return e;
    if (WL(v->bios) && (e = wbereit(d)) != 0) return e;
    if (v->sfehl) return v->sfehl;                /* spaet bemerkter Schreibfehler: int21() streicht ihn, sobald ihn das Programm erfaehrt */
    if (v->alt) { v->alt = 0; if (dreckig[d]) fat_flush(d); fat_weg(d); v->da = 0; if (v->sfehl) return v->sfehl; }
    if (!(v->bios & 0x80) && v->da && (v->prf || TICKS - v->zeit > 18)) {   /* Wechselleitung fragen, wenn laenger nichts war; Laufwerke ohne sie melden auch CF */
        fclr(&r); r.eax = 0x1600; r.edx = v->bios; k_int13(&r);
        if ((v->prf || r.fl & F_CF) && (e = fat_wechsel(v->bios)) < 0) { v->prf = 1; return fehl(-e); }
        if ((v->prf || r.fl & F_CF) && e == 2) { falschd = 0; if (dm.dos_raeumt) return 21; if ((e = waehlen(d)) != 0) return e; } v->zeit = TICKS;
    }
    if (!v->da) {
        if ((e = bpb(d)) != 0) return e; v->wechsel = 1; v->zeit = TICKS;
        if (fat_hat(d)) for (e = 0; e < MAXSFT; e++) {   /* nach rohem Schreiben (Formatieren): steht der Eintrag der offenen Datei noch da? */
            SFT *s = &sft[e]; int k; u8 *p; if (!s->ref || s->art || s->drv != d || s->gen != v->gen || !(p = hole(d, s->lba, 1, &k))) continue;
            p += s->off; if (kcmp(p + 1, s->name + 1, 10) || p[0] != (s->name[0] == 0xE5 ? 5 : s->name[0])) { s->gen--; kprintf("K32: %c: Eintrag weg, offene Datei ungueltig\n", 'A' + d); }
        }
    }
    if (v->ordw) {                                /* anderer Datentraeger: gibt es den aktuellen Ordner dort? */
        char z[72]; u32 c; v->ordw = 0; if (v->cwd[0]) { z[0] = (char)('A' + d); z[1] = ':'; z[2] = '\\'; kcpy(z + 3, v->cwd, sizeof v->cwd); if (fat_dir(z, &c) == 3) lw_wurzel(d); }
    }
    return 0;
}
static int neudrv(int bios, u32 lba0, u8 pt, u32 pn) { DRV *v = &drv[ndrv]; kset(v, 0, sizeof *v); v->pt = pt; v->pn = pn; v->bios = (u8)bios; v->lba0 = lba0; v->frei = 0xFFFFFFFFUL; return ndrv++; }
static u8 diskart(int b) { FRAME r; fclr(&r); r.eax = 0x0800; r.edx = b; k_int13(&r); return (u8)(r.fl & F_CF ? 0 : BL(&r)); }
void fat_init(void)
{
    nset = ki.ext > 7168 ? 256 : ki.ext > 3072 ? 128 : 64;   /* 512, 256, bis 4 MB 128 KB */
    sk = (SEKT *)kalloc(nset * NWEG * sizeof(SEKT)); sd = kalloc(nset * NWEG * 512); lauf = kalloc(8192); pruef = kalloc(8192 + 512);
}
void fat_vor(void) { nam = (struct NAM *)kalloc(NNAM * sizeof *nam); kz = (u32 (*)[NKZ])kalloc(2 * sizeof *kz); }   /* zuletzt: passt in die Enden der grossen Tabellen */
/* Partitionen einer Platte. art 0: die aktive primaere, sonst die erste; 1: die logischen; 2: die uebrigen primaeren. Die Tabellen zaehlen in Bloecken des Geraets */
static void teile(int bios, int art, void (*neu)(int bios, u32 lba0, u8 pt, u32 pn))
{
    static u8 p[512]; u8 m[64]; int i, erst = 4; u32 s, h, basis, ext, war[24], f = kdrv_fak(bios);
    if (bios_rw(bios, 0, 1, p, 0) || W(p + 510) != 0xAA55) return; kcpy(m, p + 446, 64);
    for (i = 3; i >= 0; i--) if (fattyp(m[i * 16 + 4]) && (m[i * 16] & 0x80 || erst == 4 || !(m[erst * 16] & 0x80))) erst = i;
    if (art != 1) { for (i = 0; i < 4; i++) if (fattyp(m[i * 16 + 4]) && (i == erst) == !art) neu(bios, D(m + i * 16 + 8) * f, m[i * 16 + 4], D(m + i * 16 + 12) * f); return; }
    for (i = 0; i < 4; i++) {
        u8 t = m[i * 16 + 4]; if (t != 5 && t != 0xF) continue;
        basis = ext = D(m + i * 16 + 8);
        for (s = 0; s < 24; s++) {
            for (h = 0; h < s && war[h] != ext; h++) ; if (h < s) break; war[s] = ext;   /* Kette im Kreis */
            if (bios_rw(bios, ext * f, 1, p, 0) || W(p + 510) != 0xAA55) break;
            if (fattyp(p[446 + 4])) neu(bios, (ext + D(p + 446 + 8)) * f, p[446 + 4], D(p + 446 + 12) * f);
            if (p[462 + 4] != 5 && p[462 + 4] != 0xF) break;
            ext = basis + D(p + 462 + 8);
        }
    }
}
static void vorn(int bios, u32 lba0, u8 pt, u32 pn) { if (ndrv < MAXDRV) neudrv(bios, lba0, pt, pn); }
static void hinten(int bios, u32 lba0, u8 pt, u32 pn)   /* vorhandene Buchstaben bleiben */
{
    int d = lw_neu(bios, -1); if (d < 0) { kprintf("K32: kein Laufwerksbuchstabe frei\n"); return; } drv[d].lba0 = lba0; drv[d].pt = pt; drv[d].pn = pn; kprintf("K32: %c: Platte %x ab %u\n", 'A' + d, bios, lba0);
    lw_unsauber(d);
}
void lw_platte(int bios) { int k; for (k = 0; k < 3; k++) teile(bios, k, hinten); }
void lw_suchen(void)                              /* nach v86_init: Disketten, dann Partitionen wie DOS (primaer je Platte, dann logische) */
{
    int b, i, k, nf, nh; u32 s, h;
    nf = W(0x410) & 1 ? ((W(0x410) >> 6) & 3) + 1 : 0; nh = *(u8 *)0x475; if (nh > MAXBP) nh = MAXBP; if (nf > 2) nf = 2;
    neudrv(0, 0, diskart(0), 0); neudrv(nf > 1 ? 1 : 0, 0, diskart(nf > 1), 0);
    if (!nf) drv[0].bios = drv[1].bios = 0x7F;
    for (k = 0; k < 3; k++) for (b = 0; b < nh; b++) if (!bios_geo(0x80 + b, &s, &h)) teile(0x80 + b, k, vorn);
    bootdrv = 0; for (i = 0; i < ndrv; i++) if (drv[i].bios == ki.boot) { bootdrv = i; break; }
    for (i = 2; i < ndrv; i++) kprintf("K32: %c: BIOS %x ab %u\n", 'A' + i, drv[i].bios, drv[i].lba0);
}

/* ---- Namen und Verzeichnisse ---- */
static const u8 gr8[] = { 0x80, 0x9A, 0x90, 'A', 0x8E, 'A', 0x8F, 0x80, 'E', 'E', 'E', 'I', 'I', 'I', 0x8E, 0x8F, 0x90, 0x92, 0x92, 'O', 0x99, 'O', 'U', 'U', 'Y', 0x99, 0x9A, 0x9B, 0x9C, 0x9D, 0x9E, 0x9F, 'A', 'I', 'O', 'U', 0xA5, 0xA5 };   /* 437, wie DOS */
u8 fat_gross(u8 c) { return (u8)(c >= 'a' && c <= 'z' ? c - 32 : c >= 0x80 && c < 0x80 + sizeof gr8 ? gr8[c - 0x80] : c); }
#define gr fat_gross
void fat_fcb(const char *n, u8 *f)                /* "NAME.EXT" -> 11 Zeichen, * wird zu ? */
{
    int i; kset(f, ' ', 11);
    if (n[0] == '.') { f[0] = '.'; if (n[1] == '.') f[1] = '.'; return; }
    for (i = 0; *n && *n != '.' && *n != '\\'; n++) { if (*n == '*') { while (i < 8) f[i++] = '?'; } else if (i < 8) f[i++] = gr(*n); }
    while (*n && *n != '.' && *n != '\\') n++;
    if (*n == '.') for (n++, i = 8; *n && *n != '\\' && *n != '.'; n++) { if (*n == '*') { while (i < 11) f[i++] = '?'; } else if (i < 11) f[i++] = gr(*n); }
}
static int schlecht(u8 c) { return c <= 32 || c == '"' || c == '/' || c == '[' || c == ']' || c == ':' || c == '|' || c == '<' || c == '>' || c == '+' || c == '=' || c == ';' || c == ','; }
int fat_strich;                                   /* der letzte Pfad endete mit \: nur ein Ordner kann gemeint sein */
int fat_pfad(const char *p, char *z)              /* z: 128 Zeichen */
{
    int d, n, k; char t[13]; fat_strich = 0;
    if (p[0] && p[1] == ':') { d = gr(p[0]) - 'A'; p += 2; } else { d = aktlw; }
    if (!lw_da(d)) return 3;
    z[0] = (char)('A' + d); z[1] = ':'; z[2] = '\\'; n = 3;
    if (*p == '\\' || *p == '/') p++; else { const char *c = drv[d].cwd; while (*c) z[n++] = *c++; if (n > 3) z[n++] = '\\'; }
    while (*p) {
        const char *s = p; int pk = 0, vor = 0, nach = 0;
        while (*p && *p != '\\' && *p != '/') p++;
        if (p == s) { if (!*p) break; p++; continue; }   /* doppelter Trenner */
        if (p - s == 1 && s[0] == '.') { if (*p) p++; continue; }
        if (p - s == 2 && s[0] == '.' && s[1] == '.') {
            if (n <= 3) return 3;
            n--; while (n > 3 && z[n - 1] != '\\') n--;
            if (*p) p++; continue;
        }
        for (k = 0; s < p; s++) {
            u8 c = gr(*s); if (schlecht(c) && c != ' ') return 3;   /* Leerzeichen im Namen gehoeren dazu, am Ende fallen sie weg wie im Verzeichnis */
            if (c == '.') { if (pk) return 3; pk = 1; while (k && t[k - 1] == ' ') k--; if (!k) return 3; t[k++] = '.'; continue; }
            if (pk ? nach++ < 3 : vor++ < 8) t[k++] = (char)c;
        }
        while (k && t[k - 1] == ' ') k--; if (k && t[k - 1] == '.') k--;
        if (!k) return 3;
        if (n + k > 126) return 3;
        for (d = 0; d < k; d++) z[n++] = t[d];
        if (*p) { while (*p == '\\' || *p == '/') p++; if (*p) z[n++] = '\\'; else { fat_strich = 1; z[n] = 0; return 0; } }
    }
    if (n > 3 && z[n - 1] == '\\') n--;
    z[n] = 0; return 0;
}
/* Sektor eines Verzeichnisses: pos = Eintrag (32 Bytes); cl 0 = Wurzel. Ergebnis Zeiger, lba im Laufwerk */
static u8 *deint(int d, u32 cl, u32 pos, u32 *lba, int *e, int neu)
{
    DRV *v = &drv[d]; u32 s = pos >> 4, k, i, c; u8 *p;
    if (pos >= 65536UL) { *e = 18; return 0; }    /* 2 MB sind bei DOS das Ende: so hoert auch eine Kette im Kreis auf */
    if (!cl && v->ft != 32) { if (pos >= v->rootn) { *e = 18; return 0; } *lba = v->root0 + s; }
    else {
        c = cl ? cl : v->rootcl; k = s / v->spc; i = 0; if (c < 2 || c >= v->ncl + 2) { *e = 31; return 0; }
        if (ovz.d == d && ovz.cl == cl && ovz.k <= k) { i = ovz.k; c = ovz.c; }
        for (; i < k; i++) {
            u32 n = fatget(d, c, e), j; if (*e) return 0;
            if (n < 2 || n >= v->ncl + 2) {
                if (!neu) { *e = 18; return 0; } if (n < 2) { *e = 31; return 0; }
                if (!(n = neucl(d, c, e))) return 0;
                for (j = 0; j < v->spc; j++) { if (!(p = heb(d, clsek(v, n) + j, 1, 1, 0, e))) { losen(d, n); return 0; } kset(p, 0, 512); }
                if ((*e = haenge(d, c, n, 0, 1)) != 0) return 0;
            }
            c = n;
        }
        ovz.d = d; ovz.cl = cl; ovz.k = k; ovz.c = c;
        *lba = clsek(v, c) + s % v->spc;
    }
    if (!(p = hole(d, *lba, v->spc, e))) return 0;
    return p + ((pos & 15) << 5);
}
static void lies(DENT *t, u32 lba, u32 pos, u8 *p, int ft)
{
    t->lba = lba; t->off = (u16)((pos & 15) << 5); t->attr = p[11]; t->zeit = W(p + 22); t->datum = W(p + 24);
    t->start = W(p + 26) | (ft == 32 ? (u32)(W(p + 20) & 0xFFF) << 16 : 0); t->size = D(p + 28); kcpy(t->name, p, 11);
    if (t->name[0] == 5) t->name[0] = 0xE5;
}
int fat_next(int d, u32 cl, u32 *pos, const u8 *m, u8 attr, DENT *t)
{
    u8 *p; u32 lba; int e = 0, i;
    for (;; ++*pos) {
        if (!(p = deint(d, cl, *pos, &lba, &e, 0))) return e;
        if (!p[0]) return 18;
        if (p[0] == 0xE5 || p[11] == 15) continue;
        if (attr == 8) { if ((p[11] & 0x18) != 8) continue; }
        else if (p[11] & ~attr & 0x1E) continue;
        for (i = 0; i < 11 && (m[i] == '?' || m[i] == (i || p[0] != 5 ? p[i] : 0xE5)); i++) ;
        if (i < 11) continue;
        lies(t, lba, *pos, p, drv[d].ft); ++*pos; return 0;
    }
}
static int frage(const u8 *f) { int i; for (i = 0; i < 11; i++) if (f[i] == '?') return 1; return 0; }   /* Platzhalter? */
static int eltern(const char *z, u32 *cl, const char **name)   /* Ordner von z oeffnen, letzten Namen liefern */
{
    int d = z[0] - 'A', e; const char *s = z + 3, *q; u8 f[11]; DENT t; u32 pos;
    if ((e = drv_bereit(d)) != 0) return e;
    *cl = 0;
    for (;;) {
        for (q = s; *q && *q != '\\'; q++) ;
        if (!*q) { *name = s; return 0; }
        fat_fcb(s, f); if (frage(f)) return 3; pos = 0; e = fat_next(d, *cl, &pos, f, 0x16, &t);
        if (e) return e == 18 ? 3 : e;
        if (!(t.attr & 0x10)) return 3;
        *cl = t.start; s = q + 1;
    }
}
int fat_such(const char *z, DENT *t)
{
    u32 cl, pos = 0; const char *n; u8 f[11]; int e = eltern(z, &cl, &n);
    if (e) return e;
    if (!*n) { kset(t, 0, sizeof *t); t->attr = 0x10; return 0; }
    fat_fcb(n, f); if (frage(f)) return 2; if ((e = fat_next(z[0] - 'A', cl, &pos, f, 0x16, t)) == 18) e = 2;
    return e;
}
int fat_dir(const char *z, u32 *cl)
{
    DENT t; int e = fat_such(z, &t);
    if (e) return e == 2 ? 3 : e;
    if (!(t.attr & 0x10)) return 3;
    *cl = t.start; return 0;
}
/* Uhrzeit immer vor der Arbeit holen: INT 1Ah ruft fremde Behandler, danach gilt kein Zeiger in den Zwischenspeicher mehr */
static u16 jzeit, jdatum;
static void stempel(void) { jzeit = (u16)k_zeit(); jdatum = (u16)k_datum(); }
static void setze(u8 *p, const u8 *n, u8 attr, u32 cl, u32 size)
{
    kset(p, 0, 32); kcpy(p, n, 11); if (p[0] == 0xE5) p[0] = 5;
    p[11] = attr; W(p + 22) = jzeit; W(p + 24) = W(p + 18) = jdatum; W(p + 26) = (u16)cl; W(p + 20) = (u16)(cl >> 16); D(p + 28) = size;
}
static u32 nhash(u32 cl, const u8 *n) { u32 i, h = cl * 31 + 7; for (i = 0; i < 11; i++) h = (h << 5 | h >> 27) ^ n[i]; return h; }
static void namweg(int d, u32 cl, const u8 *n, u32 lba)
{
    int k; if (nnam == NNAM) schranke(d); if (nnam == NNAM) for (k = 0; k < ndrv; k++) schranke(k);   /* Tabelle voll: dann ordnet die Schranke */
    nam[nnam].h = nhash(cl, n); nam[nnam].lba = lba; nam[nnam].d = (u8)d; nnam++;
}
static void namneu(int d, u32 cl, const u8 *n, u32 lba)   /* vor dem Eintragen: verschwand der Name eben erst an anderer Stelle, muss das zuerst hinaus */
{
    u32 i, h = nhash(cl, n); for (i = 0; i < nnam; i++) if (nam[i].d == d && nam[i].h == h && nam[i].lba != lba) { schranke(d); return; }
}
static int anlegen(int d, u32 cl, const u8 *n, u8 attr, u32 start, DENT *t)
{
    u32 pos, lba; u8 *p; int e = 0;
    for (pos = 0; ; pos++) {
        if (!(p = deint(d, cl, pos, &lba, &e, 1))) return e == 18 ? 5 : e;
        if (!p[0] || p[0] == 0xE5) break;
    }
    namneu(d, cl, n, lba); if (!(p = heb(d, lba, 1, 1, 1, &e))) return e; p += (pos & 15) << 5;
    setze(p, n, attr, start, 0); lies(t, lba, pos, p, drv[d].ft); return 0;
}
static int eintrag(int d, u32 lba, u16 off, u8 **p) { int e; u8 *q = heb(d, lba, 1, 1, 1, &e);   /* zum Aendern */ if (!q) return e; *p = q + off; return 0; }
static void lnweg(int d, u32 cl, u32 lba, u16 off)   /* lange Namen vor dem Eintrag loeschen; stehen sie in einem anderen Sektor, muss der zuerst hinaus */
{
    u32 pos, l; u8 *p; int e = 0, s = 0;
    for (pos = 0; (p = deint(d, cl, pos, &l, &e, 0)) != 0 && !(l == lba && ((pos & 15) << 5) == off); pos++) if (!p[0]) return;
    while (p && pos--) { p = deint(d, cl, pos, &l, &e, 0); if (!p || p[11] != 15 || p[0] == 0xE5 || !(p = heb(d, l, 1, 1, 1, &e))) break; p[(pos & 15) << 5] = 0xE5; if (l != lba) s = 1; }
    if (s) schranke(d);
}
/* Dieselbe Diskette fuer beide Buchstaben: COPY A:X B:X fragt die Quelle nur ab, leert das Ziel und oeffnet erst dann die Quelle. Gemerkt wird darum,
 * welche Eintraege ein Programm ueber einen Buchstaben abgefragt, aber nicht gelesen hat; ueber den anderen leert es sie nicht (3Ch, 16h: 32). Nach einer
 * Ablehnung (nein) hebt die naechste Abfrage ueber den anderen Buchstaben das auf */
void fat_sah(int d, const DENT *t, int such)      /* abgefragt; such: durch 4Eh, 4Fh, nur der letzte Treffer zaehlt, t 0: Suche zu Ende */
{
    u32 i; u16 psp; if (d > 1 || !fat_einlw()) return; psp = dos_psp();
    for (i = 0; i < NSAH; i++) if (sah[i].da && sah[i].psp == psp) {
        if (sah[i].d == d ? such && sah[i].such || t && sah[i].lba == t->lba && sah[i].off == t->off : sah[i].nein && t && sah[i].lba == t->lba && sah[i].off == t->off) sah[i].da = 0;
    }
    if (!t || !t->lba) return; i = nsah++ % NSAH; sah[i].da = 1; sah[i].nein = 0; sah[i].such = (u8)such; sah[i].d = (u8)d; sah[i].psp = psp; sah[i].lba = t->lba; sah[i].off = t->off;
}
static int selbst(int d, u32 lba, u16 off)
{
    u32 i; if (d > 1 || !zwilling) return 0;
    for (i = 0; i < NSAH; i++) if (sah[i].da && sah[i].d != d && sah[i].lba == lba && sah[i].off == off && sah[i].psp == dos_psp()) { sah[i].nein = 1; return 1; }
    return 0;
}
static SFT *offen(int d, u32 lba, u16 off, SFT *ausser)
{
    int i; for (i = 0; i < MAXSFT; i++) if (&sft[i] != ausser && sft[i].ref && !sft[i].art && (sft[i].drv == d || zwilling && d < 2 && sft[i].drv == (d ^ 1)) && sft[i].lba == lba && sft[i].off == off && sft[i].gen == drv[sft[i].drv].gen) return &sft[i];
    return 0;
}

/* ---- Dateien ---- */
static void fuell(SFT *s, int d, DENT *t)
{
    s->art = 0; s->drv = (u8)d; s->attr = t->attr; s->lba = t->lba; s->off = t->off; s->start = t->start; s->size = t->size;
    s->zeit = t->zeit; s->datum = t->datum; s->pos = 0; s->cl = 0; s->cli = 0; s->neu = 0; s->gen = drv[d].gen; kcpy(s->name, t->name, 11); drv[d].offen++;
}
int fat_open(const char *z, SFT *s)
{
    DENT t; int e = fat_such(z, &t); SFT *o;
    if (e) return e;
    if (t.attr & 0x18 || !z[3]) return 5;
    if ((s->mode & 3) && (t.attr & 1)) return 5;
    fuell(s, z[0] - 'A', &t);
    { SEKT *x = finde(drv[s->drv].bios, drv[s->drv].lba0 + s->lba); s->wart = (u8)(x && x->schmutz); }   /* der Eintrag ist noch nicht geschrieben: scheitert das, gilt auch dieses Handle nicht mehr */
    if ((o = offen(s->drv, s->lba, s->off, s)) != 0 && o->drv != s->drv && (s->mode | o->mode) & 3) return 32;   /* dieselbe Datei ueber beide Buchstaben: nur lesen */
    if (o) { s->size = o->size; s->start = o->start; }   /* schon offen: Laenge steht noch nicht auf der Platte */
    return 0;
}
int fat_neu(const char *z, u8 attr, SFT *s, int nurneu)
{
    DENT t; u32 cl, pos = 0; const char *n; u8 f[11], *p; int e, d = z[0] - 'A';
    stempel(); if ((e = eltern(z, &cl, &n)) != 0) return e;
    if (!*n) return 5;
    fat_fcb(n, f); if (frage(f)) return 3;
    e = fat_next(d, cl, &pos, f, 0x16, &t);
    if (!e) {
        if (nurneu) return 80;
        if (t.attr & 0x11 || t.attr & 6 & ~attr) return 5;   /* Verstecktes und Systemdateien nur, wer sie so nennt */
        if (offen(d, t.lba, t.off, s) || selbst(d, t.lba, t.off)) return 32;
        if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e; pos = t.start;
        setze(p, f, (u8)(attr | 0x20), 0, 0); lies(&t, t.lba, t.off >> 5, p, drv[d].ft);
        if ((e = losen(d, pos)) != 0) return e;
    } else { if (e != 18) return e; if ((e = anlegen(d, cl, f, (u8)(attr | 0x20), 0, &t)) != 0) return e; }
    fuell(s, d, &t); s->neu = 1; return 0;
}
/* Name des Datentraegers: n 0 loeschen, sonst setzen; art 1: nur, wenn noch keiner da ist; art 2: nur, wenn einer da ist */
int fat_name(int d, const u8 *n, int art)
{
    DENT t; u8 *p; u32 pos = 0; int e, da; stempel(); if ((e = drv_bereit(d)) != 0) return e;
    e = fat_next(d, 0, &pos, (const u8 *)"???????????", 8, &t); if (e && e != 18) return e; da = !e;
    if (da ? art == 1 : !n || art == 2) return da ? 80 : 2;
    if (!da) e = anlegen(d, 0, n, 8, 0, &t); else if ((e = eintrag(d, t.lba, t.off, &p)) == 0) { if (n) { kcpy(p, n, 11); if (p[0] == 0xE5) p[0] = 5; W(p + 22) = jzeit; W(p + 24) = jdatum; } else p[0] = 0xE5; }
    return e ? e : fertig(d, 1);
}
#define GROSS 128                                 /* Sektoren je Zugriff am Zwischenspeicher vorbei (64 KB); der Treiber laesst dazwischen Interrupts zu */
static int zucl(SFT *s, u32 k, int neu)           /* Cluster Nummer k der Datei nach s->cl */
{
    u32 n; int e = 0; DRV *v = &drv[s->drv]; int i;
    if (!s->start) {
        if (!neu) return 38;
        if (!(n = neucl(s->drv, 0, &e))) return e;
        s->start = n; s->lose = 1; s->cl = 0; for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && sft[i].drv == s->drv && sft[i].lba == s->lba && sft[i].off == s->off) sft[i].start = n;
    }
    if (s->start < 2 || s->start >= v->ncl + 2) return 31;   /* beschaedigter Eintrag */
    if (!s->cl) { s->cl = s->start; s->cli = 0; s->ak = 0; s->as = 16; }
    n = k / s->as; if (n > s->ak) n = s->ak;      /* naechster Stuetzpunkt davor: rueckwaerts und weit nach vorn nicht die ganze Kette laufen */
    if (k < s->cli || n * s->as > s->cli) { s->cl = n ? s->an[n - 1] : s->start; s->cli = n * s->as; }
    while (s->cli < k) {
        n = fatget(s->drv, s->cl, &e); if (e) return e;
        if (n < 2 || n >= v->ncl + 2) { if (!neu) return 38; if (n < 2) return 31; if (!(n = neucl(s->drv, s->cl, &e)) || (e = haenge(s->drv, s->cl, n, s->lose, 0)) != 0) return e; }
        s->cl = n; s->cli++;
        if (s->cli == (s->ak + 1) * s->as) { if (s->ak == 16) { for (i = 0; i < 8; i++) s->an[i] = s->an[i * 2 + 1]; s->ak = 8; s->as *= 2; } if (s->cli == (s->ak + 1) * s->as) s->an[s->ak++] = n; }
    }
    return 0;
}
int fat_read(SFT *s, u8 *b, u32 n, u32 *got)
{
    DRV *v = &drv[s->drv]; u32 bpc, o, k; u8 *p; int e = drv_bereit(s->drv);
    *got = 0; if (e) return e; if (s->gen != v->gen) return 34; if (s->neu == 3) return 29;
    bpc = v->spc << 9;
    if (s->pos >= s->size) return 0; if (s->drv < 2) for (k = 0; k < NSAH; k++) if (sah[k].d == s->drv && sah[k].lba == s->lba && sah[k].off == s->off) sah[k].da = 0;   /* das Programm hat den Inhalt */
    if (n > s->size - s->pos) n = s->size - s->pos;
    while (n) {
        if ((e = zucl(s, s->pos / bpc, 0)) != 0) return e == 38 ? 0 : e;
        o = s->pos % bpc;
        if (!(o & 511) && n >= 4096) {            /* grosse Stuecke ohne Umweg, auch ueber zusammenhaengende Cluster */
            u32 sek = clsek(v, s->cl) + (o >> 9), c = s->cl, m;
            for (k = v->spc - (o >> 9); k < GROSS && k < n >> 9; k += v->spc) { m = fatget(s->drv, c, &e); if (e) return e; if (m != c + 1) break; c = m; }
            if (k > GROSS) k = GROSS; if (k > n >> 9) k = n >> 9;
            if ((e = bios_rw(v->bios, v->lba0 + sek, k, b, 0)) != 0) return fehl(e);
            k <<= 9; b += k; n -= k; s->pos += k; *got += k; continue;
        }
        k = 512 - (o & 511); if (k > n) k = n;
        if (!(p = hole(s->drv, clsek(v, s->cl) + (o >> 9), v->spc - (o >> 9) > 1 ? v->spc - (o >> 9) : (n + 511) >> 9, &e))) return e;
        kcpy(b, p + (o & 511), k); b += k; n -= k; s->pos += k; *got += k;
    }
    return 0;
}
/* Hinter dem Dateiende angesetzt: reicht der Platz bis pos samt dem Cluster dort? Sonst wuerde alles Freie belegt, bevor es auffaellt */
static int zuweit(SFT *s, u32 pos)
{
    DRV *v = &drv[s->drv]; u32 bpc = v->spc << 9, hat = s->size ? (s->size - 1) / bpc + 1 : 0, soll = pos / bpc + 1;
    if (pos <= s->size || soll <= hat || soll - hat <= fat_frei(s->drv)) return 0;
    if (v->ft != 32) return 1; v->frei = 0xFFFFFFFFUL; return soll - hat > fat_frei(s->drv);   /* FSINFO kann falsch sein: zaehlen */
}
static int laenge(SFT *s, u32 start, u32 size)    /* Anfang und Laenge in den Eintrag; ohne Aenderung bleibt er, wie er ist */
{
    u8 *p; int i, e, f32 = drv[s->drv].ft == 32; if (!(p = hole(s->drv, s->lba, 1, &e))) return e; p += s->off;
    if (D(p + 28) == size && W(p + 26) == (u16)start && (!f32 || W(p + 20) == (u16)(start >> 16))) return 0;
    if ((e = eintrag(s->drv, s->lba, s->off, &p)) != 0) return e; for (i = 0; i < MAXSFT; i++) if (sft[i].drv == s->drv && sft[i].lba == s->lba && sft[i].off == s->off) sft[i].lose = 0;
    D(p + 28) = size; W(p + 26) = (u16)start; if (f32) W(p + 20) = (u16)(start >> 16); return 0;
}
static int daten(SFT *s, u32 sek, u32 n, const void *b)   /* Daten am Zwischenspeicher vorbei. Ein Fehler betrifft nur diese Datei: FAT und Verzeichnisse bleiben gueltig */
{
    DRV *v = &drv[s->drv]; int e; if (!v->nassd || v->ab + 1 < v->nassd) v->nassd = v->ab + 1; gemerkt(s->drv);
    if ((e = bios_rw(v->bios, v->lba0 + sek, n, (void *)b, 1)) == 0) return 0;
    for (e = fehl(e); n--; ) { SEKT *x = finde(v->bios, v->lba0 + sek + n); if (x && !x->schmutz) x->da = 0; }
    s->lang = 1; return e;
}
static int schreib(SFT *s, const u8 *b, u32 n, u32 *got)
{
    DRV *v = &drv[s->drv]; u32 bpc, o, k, sek, i; u8 *p; int e = drv_bereit(s->drv);
    *got = 0; if (e) return e; if (s->gen != v->gen) return 34; if (s->neu == 3) return 29; if (v->nurles) return 19;
    if (n && n > 0xFFFFFFFFUL - s->pos && !(n = 0xFFFFFFFFUL - s->pos)) return 0;   /* 4 GB - 1 ist das Ende */
    if (zuweit(s, n ? s->pos : s->pos ? s->pos - 1 : 0)) return n ? 0 : 39;
    bpc = v->spc << 9; s->neu = 1;
    if (!n) {                                     /* auf pos kuerzen oder verlaengern */
        if (s->pos < s->size) {
            k = s->start;                         /* Eintrag, neues Kettenende, dann erst freigeben */
            if (s->pos) { if ((e = zucl(s, (s->pos - 1) / bpc, 0)) != 0) return e; k = fatget(s->drv, s->cl, &e); if (e) return e; }
            if ((e = laenge(s, s->pos ? s->start : 0, s->pos)) != 0) return e;
            if (!s->pos) s->start = 0; else if (k >= 2 && k < v->ncl + 2) { schranke(s->drv); if ((e = fatset(s->drv, s->cl, 0x0FFFFFFFUL)) != 0) return e; }
            s->cl = 0; s->size = s->pos; e = losen(s->drv, k);
        } else if (s->pos > s->size && (e = zucl(s, (s->pos - 1) / bpc, 1)) != 0) return e;
        if (!e) s->size = s->pos;
        return e;
    }
    while (n) {
        if ((e = zucl(s, s->pos / bpc, 1)) != 0) return e == 39 ? 0 : e;   /* voll: kuerzer geschrieben, kein Fehler */
        o = s->pos % bpc; sek = clsek(v, s->cl) + (o >> 9);
        if (!(o & 511) && n >= 512) {             /* ganze Sektoren am Stueck */
            u32 m = n >> 9, c; if (m > GROSS) m = GROSS;
            for (k = (bpc - o) >> 9; k < m; k += v->spc) { c = s->cl; if (zucl(s, s->cli + 1, 1) || s->cl != c + 1) break; }   /* auch ueber zusammenhaengende Cluster. Ein Fehler (auch: voll) kommt im naechsten Durchgang an seiner Stelle wieder */
            if (k > m) k = m;
            if ((e = daten(s, sek, k, b)) != 0) return e;
            for (i = 0; i < k; i++) { SEKT *x = finde(v->bios, v->lba0 + sek + i); if (x) kcpy(dat(x), b + (i << 9), 512); }
            k <<= 9;
        } else {
            k = 512 - (o & 511); if (k > n) k = n;
            if (!(p = hole(s->drv, sek, 1, &e))) return e;
            kcpy(p + (o & 511), b, k); if ((e = daten(s, sek, 1, p)) != 0) return e;
        }
        b += k; n -= k; s->pos += k; *got += k; if (s->pos > s->size) s->size = s->pos;
    }
    return 0;
}
int fat_write(SFT *s, const u8 *b, u32 n, u32 *got)
{
    int i, e = schreib(s, b, n, got); SFT *x;     /* dieselbe Datei nochmals offen: Laenge und Anfang gelten fuer alle */
    if (e != 34) for (i = 0; i < MAXSFT; i++) { x = &sft[i]; if (x != s && x->ref && !x->art && x->drv == s->drv && x->lba == s->lba && x->off == s->off && x->gen == s->gen) { x->size = s->size; x->start = s->start; if (!n) x->cl = 0; } }
    return e;
}
static int kappen(SFT *s, u32 *c)                 /* nach einem Datenfehler: Cluster hinter dem Dateiende abtrennen; *c gibt der Aufrufer frei, wenn der Eintrag steht */
{
    u32 k = s->start; int e = 0, i; *c = 0; if (!k) return 0;
    if (s->size) { if ((e = zucl(s, (s->size - 1) / (drv[s->drv].spc << 9), 0)) != 0) return e; k = fatget(s->drv, s->cl, &e); if (e || k < 2 || k >= drv[s->drv].ncl + 2) return e; schranke(s->drv); if ((e = fatset(s->drv, s->cl, 0x0FFFFFFFUL)) != 0) return e; }
    for (i = 0; i < MAXSFT; i++) if (sft[i].ref && !sft[i].art && sft[i].drv == s->drv && sft[i].lba == s->lba && sft[i].off == s->off) { if (!s->size) sft[i].start = 0; sft[i].cl = 0; }
    *c = k; return 0;
}
int fat_close(SFT *s)                             /* Laenge und Start eintragen */
{
    u8 *p; int e; u32 c = 0;
    if (!s->neu) return 0; stempel();
    if ((e = drv_bereit(s->drv)) != 0) return e; if (s->gen != drv[s->drv].gen) { s->neu = 0; return 34; }
    if (s->neu == 3) return 29;
    if (s->lang) { if ((e = laenge(s, s->size ? s->start : 0, s->size)) != 0) return e; s->lang = 0; kappen(s, &c); }   /* erst der Eintrag: scheitert er, haengt noch alles an der Datei */
    if ((e = laenge(s, s->start, s->size)) != 0 || (e = losen(s->drv, c)) != 0 || (e = eintrag(s->drv, s->lba, s->off, &p)) != 0) return e;
    if (s->neu == 2) { W(p + 22) = s->zeit; W(p + 24) = s->datum; } else { W(p + 22) = jzeit; W(p + 24) = jdatum; p[11] |= 0x20; }
    if ((e = fertig(s->drv, 1)) == 0) { s->neu = 0; s->wart = 1; } return e;
}
static int weg(int d, u32 cl, DENT *t)            /* Datei oder leeren Ordner loeschen: Eintrag, dann Cluster */
{
    u8 *p; int e, k; lnweg(d, cl, t->lba, t->off);
    if ((e = eintrag(d, t->lba, t->off, &p)) != 0) return e; p[0] = 0xE5;
    namweg(d, cl, t->name, t->lba); e = losen(d, t->start); k = fertig(d, !t->start); return e ? e : k;   /* der Eintrag ist sicher weg, sobald die FAT geschrieben wird */
}
int fat_del(const char *z)
{
    DENT t; u32 cl; const char *n; int e = fat_such(z, &t), d = z[0] - 'A';
    if (e) return e;
    if (t.attr & 0x19 || !z[3]) return 5;
    if (offen(d, t.lba, t.off, 0)) return 32;
    eltern(z, &cl, &n); return weg(d, cl, &t);
}
int fat_attr(const char *z, int neu)              /* neu < 0: lesen; Ergebnis Attribut oder -Fehler */
{
    DENT t; u8 *p; int e = fat_such(z, &t);
    if (e) return -e;
    if (neu < 0) { fat_sah(z[0] - 'A', &t, 0); return t.attr; }
    if (!z[3] || neu & 0xC8 || neu & 0x10 && !(t.attr & 0x10)) return -5;
    if ((e = eintrag(z[0] - 'A', t.lba, t.off, &p)) != 0) return -e;
    p[11] = (u8)((p[11] & 0x18) | (neu & 0x27)); neu = p[11]; e = fertig(z[0] - 'A', 1); return e ? -e : neu;
}
int fat_ren(const char *a, const char *b)
{
    DENT t, u; u32 ca, cb; const char *n; u8 f[11], alt[32], *p; int e, d = a[0] - 'A'; SFT *o;
    if (a[0] != b[0]) return 17;
    if ((e = fat_such(a, &t)) != 0) return e;
    if (!a[3]) return 5;
    if (t.attr & 0x10) { const char *c = drv[d].cwd; for (e = 3; a[e] && a[e] == *c; e++) c++; if (!a[e] && (!*c || *c == '\\')) return 16; }   /* der aktuelle Ordner liegt darin */
    if ((e = fat_such(b, &u)) != 2) return e ? e : 5;
    if ((e = eltern(a, &ca, &n)) != 0 || (e = eltern(b, &cb, &n)) != 0) return e;
    if (ca != cb && t.attr & 0x10) return 5;      /* Ordner nur umbenennen */
    fat_fcb(n, f);
    if (ca == cb) { lnweg(d, ca, t.lba, t.off); namneu(d, cb, f, t.lba); namweg(d, ca, t.name, t.lba); if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e; kcpy(p, f, 11); if (p[0] == 0xE5) p[0] = 5; for (e = 0; e < MAXSFT; e++) if (sft[e].ref && !sft[e].art && sft[e].drv == d && sft[e].lba == t.lba && sft[e].off == t.off) kcpy(sft[e].name, f, 11); return fertig(d, 1); }
    /* anderer Ordner: erst der neue Eintrag. Laesst er sich nicht schreiben, bleibt der alte */
    if (!(p = hole(d, t.lba, 1, &e))) return e; kcpy(alt, p + t.off, 32); if ((e = anlegen(d, cb, f, alt[11], 0, &u)) != 0) return e;
    if ((e = eintrag(d, u.lba, u.off, &p)) != 0) return e; kcpy(p + 11, alt + 11, 21); schranke(d); lnweg(d, ca, t.lba, t.off);
    if ((e = eintrag(d, t.lba, t.off, &p)) != 0) return e; p[0] = 0xE5; namweg(d, ca, t.name, t.lba); e = fertig(d, 1);
    if (!e || !drv[d].nurles) while ((o = offen(d, t.lba, t.off, 0)) != 0) { o->lba = u.lba; o->off = u.off; kcpy(o->name, f, 11); }   /* offen: der Eintrag ist umgezogen */
    return e;
}
int fat_mk(const char *z)
{
    DENT t; u32 cl, c, k; const char *n; u8 f[11], *p; int e, d = z[0] - 'A'; DRV *v = &drv[d];
    stempel(); if (!(e = fat_such(z, &t))) return 5; if (e != 2) return e;
    if (kslen(z) > 66) return 3;                  /* laengere kann CHDIR nicht betreten */
    if ((e = eltern(z, &cl, &n)) != 0) return e;
    fat_fcb(n, f); if (frage(f)) return 3;
    if (!(c = neucl(d, 0, &e))) return e == 39 ? 5 : e;
    for (k = 0; k < v->spc; k++) {
        if (!(p = heb(d, clsek(v, c) + k, 1, 1, 0, &e))) { losen(d, c); return e; }
        kset(p, 0, 512);
        if (!k) { setze(p, (const u8 *)".          ", 0x10, c, 0); setze(p + 32, (const u8 *)"..         ", 0x10, cl, 0); }
    }
    if ((e = anlegen(d, cl, f, 0x10, c, &t)) != 0) losen(d, c);
    k = fertig(d, 1); return e ? e : (int)k;
}
int fat_rm(const char *z)
{
    DENT t, u; u32 pos = 0, cl; const char *n; int e = fat_such(z, &t), d = z[0] - 'A', i;
    if (e) return e == 2 ? 3 : e;
    if (!(t.attr & 0x10)) return 3; if (!z[3]) return 16;
    for (i = 0; drv[d].cwd[i] && drv[d].cwd[i] == z[3 + i]; i++) ; if (!drv[d].cwd[i] && !z[3 + i]) return 16;
    do e = fat_next(d, t.start, &pos, (const u8 *)"???????????", 0x16, &u); while (!e && (!kcmp(u.name, ".          ", 11) || !kcmp(u.name, "..         ", 11)));
    if (e != 18) return e ? e : 5;
    eltern(z, &cl, &n); return weg(d, cl, &t);
}
