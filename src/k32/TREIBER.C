/* TREIBER.C - Lader, Lebenslauf und Abschluss der Kerntreiber (sdk/RD2K32.H, docs/KERN32.md, Etappe A4a)
 *
 * RDK1: TreiberStart laeuft auf dem Kernstapel und meldet alles selbst an, wie bisher. RDK2: der Kern ruft je Geraet pruefe, start, ruhe, weiter, ende; jeder
 * Aufruf laeuft in einem eigenen Faden, die DOS-Maschine wartet mit einer Frist darauf. Ein Faden laesst sich nicht abbrechen: wer rechnet, ohne abzugeben, haelt
 * den Rechner weiter an. Wer aber nur wartet, haelt niemanden auf, und der naechste Aufruf unterbleibt, bis der alte zurueck ist.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "K.H"
#include "RD2K32.H"
#define MAXT 16
enum { L_PRUEFE, L_START, L_RUHE, L_WEITER, L_ENDE, L_SCHALTER, L_BEGINN };
static const char *const lname[] = { "pruefe", "start", "ruhe", "weiter", "ende", "schalter", "TreiberStart" };
typedef struct {                                  /* der laufende Rueckruf eines Treibers, hoechstens einer */
    volatile u32 signal, laeuft; int art, erg; const void *faden; GERNR g; u32 ms; const char *a, *b;
    int bart; const void *bp; int blw, berg; KWARTE bw;   /* Bitte an die DOS-Maschine: platte(), wechsel(), netz() */
} RUF;
typedef struct { char name[13]; u8 da, zwei; u32 groesse, ab, n, bm[4], nutzt; const KTINFO *info; KTREIBER2 l; RUF r; } TR;   /* ab, n: wo er liegt, mit BSS; bm: wo er den Busmaster eingeschaltet hat, + 1; nutzt: welche Schichten, Bit = Gebiet */
static TR tr[MAXT]; static int ntr, schluss; static u16 laed;   /* laed: startet gerade, + 1 */
static int tiefe; static char kopie[104];   /* tiefe: Laden im Laden (Schicht) */
 extern u32 hret;
static u32 ausms; static u8 ausruht, nachda; u8 tr_offen;

/* ---- Wem gehoert was ---- */
u16 tr_wer(u32 a) { int i; for (i = 0; i < ntr; i++) if (a - tr[i].ab < tr[i].n) return (u16)(i + 1); return 0; }
u16 tr_rufer(void) { u16 w = tr_wer(hret); return w ? w : !imirq && !faden_ich() ? laed : 0; }   /* nur in einem Dienst mit Huelle */
const char *tr_name(u16 w) { return w && w <= ntr ? tr[w - 1].name : "Kern"; }
int tr_zwei(u16 w) { return w && w <= ntr && tr[w - 1].zwei; }
u16 tr_laed(void) { return laed; }
GERNR tr_akt(u16 w) { return tr_zwei(w) && tr[w - 1].r.laeuft ? tr[w - 1].r.g : 0; }
void tr_nenne(void) { int i; for (i = 0; i < ntr; i++) if (tr[i].n) kprintf("  Treiber %s ab %x, %u Bytes\n", tr[i].name, tr[i].ab, tr[i].n); }
int tr_zahl(void) { int i, n = 0; for (i = 0; i < ntr; i++) n += tr[i].da; return n; }
int tr_lies(u32 nr, u8 *p) { int i; for (i = 0; i < ntr; i++) if (tr[i].da && !nr--) { kset(p, 0, 20); kcpy(p, tr[i].name, 13); D(p + 16) = tr[i].groesse; return 0; } return 18; }
int kdrv_geladen(const char *n) { int i; for (i = 0; i < ntr; i++) if (tr[i].da && !kcmp(tr[i].name, n, kslen(n) + 1)) return 1; return 0; }
void tr_busmaster(u32 ort) { u16 w = tr_rufer(); int i; if (w) for (i = 0; i < 4; i++) { if (tr[w - 1].bm[i] == ort + 1) return; if (!tr[w - 1].bm[i]) { tr[w - 1].bm[i] = ort + 1; return; } } }
static int bmaus(TR *t) { int i, n = 0; for (i = 0; i < 4; i++) if (t->bm[i]) { u32 o = t->bm[i] - 1, v = kdrv_pcilies(o, 4); if (v & 4) { n++; kdrv_pcischr(o, 4, v & 0xFFFB); } t->bm[i] = 0; } return n; }

/* ---- Ein Rueckruf mit Frist ---- */
static int hat(const TR *t, int art) { return art == L_BEGINN || (art == L_PRUEFE ? (u32)t->l.pruefe : art == L_START ? (u32)t->l.start : art == L_RUHE ? (u32)t->l.ruhe : art == L_WEITER ? (u32)t->l.weiter : art == L_ENDE ? (u32)t->l.ende : (u32)t->l.schalter) != 0; }
static int rufe(TR *t)
{
    RUF *r = &t->r;
    switch (r->art) {
    case L_BEGINN: return ((int (__cdecl *)(const KDIENST *, const char *))D(t->ab + 68))(&kd, r->a);
    case L_PRUEFE: return t->l.pruefe(r->g); case L_START: return t->l.start(r->g); case L_RUHE: return t->l.ruhe(r->g, r->ms);
    case L_WEITER: return t->l.weiter(r->g); case L_ENDE: t->l.ende(r->g); return 0; default: return t->l.schalter(r->g, r->a, r->b);
    }
}
static void __cdecl rufer(void *g) { TR *t = (TR *)g; t->r.faden = faden_wer(); t->r.erg = rufe(t); t->r.faden = 0; t->r.laeuft = 0; t->r.signal = 1; }
static void abfragen(TR *t) { u32 g; KGER *x; u16 w = (u16)(t - tr + 1); if (t->l.abfragen) for (g = 1; (x = ger(g)) != 0; g++) if (x->treiber == w && x->zustand == KZ_LAEUFT) { imirq++; t->l.abfragen(g); imirq--; } }
static void schlusswarte(TR *t, u32 ms)           /* Abschluss: Interrupts, Nacharbeit und Faeden laufen, Programme und ihre Behandler nicht mehr */
{
    u32 t0 = k_ms(), a, v = t0; while (!t->r.signal && (a = k_ms()) - t0 < ms) { k_fenster(); v86_eoi(); if (a != v) { v = a; abfragen(t); } faden_lauf(); }
}
/* 0 = zurueck (*erg), 1 = gibt es nicht, 2 = Frist um oder ein frueherer Aufruf haengt noch, 3 = kein Speicher fuer den Faden */
static int leb(TR *t, int art, GERNR g, u32 frist, const char *a, const char *b, int *erg)
{
    RUF *r = &t->r; u32 t0, n; if (!hat(t, art)) return 1;
    if (r->laeuft) { kprintf("K32: %s: %s entfaellt, %s ist noch nicht zurueck\n", t->name, lname[art], lname[r->art]); return 2; }
    kset(r, 0, sizeof *r); r->art = art; r->g = g; r->ms = frist; r->a = a; r->b = b; r->laeuft = 1;
    if (faden_neu(rufer, t, t->name, (u16)(t - tr + 1))) { r->laeuft = 0; return 3; }
    for (t0 = k_ms();;) {
        n = k_ms() - t0; n = n < frist ? frist - n : 0; if (schluss) schlusswarte(t, n); else kdrv_warteauf(&r->signal, n);
        if (!r->signal) { kprintf("K32: %s: %s ist nach %u ms nicht fertig, es geht ohne weiter\n", t->name, lname[art], frist); return 2; }
        r->signal = 0; if (!r->laeuft) break;
        r->berg = kdrv_fuer(r->bart, r->bp, r->blw); r->bart = 0; faden_wecke(&r->bw);
    }
    *erg = r->erg; return 0;
}
/* platte(), wechsel() und netz() brauchen die DOS-Maschine (sie rufen das BIOS). Kommen sie aus einem Rueckruf, erledigt sie der, der auf ihn wartet. 1 = erledigt */
int tr_bitte(int art, const void *p, int lw, int *erg)
{
    RUF *r; int i; for (i = 0; i < ntr; i++) if (tr[i].r.laeuft && tr[i].r.faden == faden_wer() && (tr[i].r.art == L_BEGINN || tr[i].r.art == L_START)) break;
    if (i == ntr) return 0; r = &tr[i].r; r->bart = art; r->bp = p; r->blw = lw; r->signal = 1; faden_harre(&r->bw, KW_IMMER); *erg = r->berg; return 1;
}

static int drinnen(const TR *t, const void *p, u32 n) { u32 o = (u32)p - t->ab; return o < t->n && n <= t->n - o; }
/* ---- Schichten: ein Treiber bietet ein Gebiet an, ein anderer laesst es nachladen ---- */
#define GAB 6
#define GBIS 7
static struct { u16 wer; const u16 *tab; } gb[GBIS - GAB + 1]; static char ordner[104];   /* ordner: aus dem der letzte Treiber kam, mit \ */
const void *tr_gebiet(u32 g, u32 f) { return g >= GAB && g <= GBIS && gb[g - GAB].wer && gb[g - GAB].tab[1] == f ? gb[g - GAB].tab : 0; }
int __cdecl tr_bieten(u32 g, const void *tab)
{
    u16 w = tr_rufer(); const u16 *q = (const u16 *)tab; TR *t; if (!tr_zwei(w) || g < GAB || g > GBIS || gb[g - GAB].wer) return 1; t = &tr[w - 1];
    if (!t->r.laeuft || t->r.art != L_BEGINN || t->r.faden != faden_wer() || !drinnen(t, q, 4) || q[0] < 4 || !drinnen(t, q, q[0])) return 1; gb[g - GAB].wer = w; gb[g - GAB].tab = q; return 0;
}
int tr_nachlade(u32 g)                            /* aus der DOS-Maschine, waehrend ein anderer Treiber startet */
{
    static const char *const nm[] = { "SCSI.K32", "USB.K32" }; static char pf[120]; static u8 drin; u32 x[4]; u16 l; int e; u32 n = kslen(ordner), z; if (g < GAB || g > GBIS || drin) return 1; if (gb[g - GAB].wer) return 0;
    kcpy(pf, ordner, n); kcpy(pf + n, nm[g - GAB], kslen(nm[g - GAB]) + 1); drin = 1; l = laed; z = zeit_halt(); start_innen(x, 1); (tiefe++, e = kdrv_lade(pf), tiefe--, e); laed = l; zeit_haltauf(z);
    if (e != 100) start_innen(x, 0); drin = 0; if (e) kprintf("K32: Schicht %s fehlt, Fehler %d\n", nm[g - GAB], e); return e || !gb[g - GAB].wer;
}
static int schicht(TR *t, u32 g, u32 f) { int e; if (!tr_gebiet(g, f)) { if (tr_bitte(5, (const void *)g, 0, &e) ? e : imirq || faden_ich() || tr_nachlade(g)) return 0; if (!tr_gebiet(g, f)) return 0; } t->nutzt |= 1UL << g; return 1; }
const void *__cdecl tr_schicht(u32 g, u32 f)      /* wartet, deshalb ohne Huelle: der Rufer steht vor dem ersten Argument auf dem Stapel */
{
    u16 w = tr_wer(((u32 *)&g)[-1]); if (g < GAB) return kdrv_gebiet(g, f); return tr_zwei(w) && tr[w - 1].r.laeuft && tr[w - 1].r.faden == faden_wer() && schicht(&tr[w - 1], g, f) ? tr_gebiet(g, f) : 0;
}

/* ---- Aufraeumen ---- */
static void raeume(TR *t, int melden, int ab)     /* gescheitert oder entladen: was er angemeldet hat, geht; ab >= 0: auch die Abbildungen ab dieser Nummer */
{
    u16 w = (u16)(t - tr + 1); u32 g, a, f, z, b, s, m; KGER *x;
    m = bmaus(t); a = kdrv_loese(t->ab, t->n, w); f = faden_treiber(w); z = zeit_treiber(w, (u8 *)t->ab, t->n); b = bes_weg(w); s = kb_menge(KB_VON(w)); g = (t->n + 4095) >> 12; s = s > g ? s - g : 0;
    if (melden && (m | a | f | z | b | s)) kprintf("K32: %s gibt nicht zurueck: %u Leitungen, Takte und DMA, %u Faeden, %u Zeitgeber und kleine Stuecke, %u Eintraege der Besitzliste, %u KB, %u Busmaster\n", t->name, a, f, z, b, s * 4, m);
    for (g = 1; (x = ger(g)) != 0; g++) if (x->treiber == w) ger_frei(g);
    for (g = 1; (x = ger(g)) != 0; g++) if (x->zustand && x->bus != KBUS_PCI && x->von == w) kset(x, 0, sizeof *x);
    for (g = 0; g <= GBIS - GAB; g++) if (gb[g].wer == w) gb[g].wer = 0;
    if (ab >= 0) dpmi_abbildweg(ab); kb_free(KB_VON(w)); pruef_weg(); kset(t, 0, sizeof *t); while (ntr && !tr[ntr - 1].n) ntr--;
}

/* ---- Laden ---- */
u32 k_crc32(u32 c, const u8 *p, u32 n)  /* CRC-32, wie tools/rdkmod.py */
{
    static u32 tab[16]; u32 i, v; int j; if (!tab[1]) for (i = 0; i < 16; i++) { for (v = i, j = 0; j < 4; j++) v = v & 1 ? v >> 1 ^ 0xEDB88320UL : v >> 1; tab[i] = v; }
    while (n--) { c ^= *p++; c = c >> 4 ^ tab[c & 15]; c = c >> 4 ^ tab[c & 15]; } return c;
}
int k_struktur(void *z, u32 zn, const void *q, u32 mind)   /* Anmeldestruktur { u16 groesse, fassung; ... } uebernehmen: 0 = ok, 1 = zu kurz, 2 = neuere Fassung, die etwas verlangt, was dieser Kern nicht kennt */
{
    const u8 *b = (const u8 *)q; u32 n = *(const u16 *)q, i; if (n < mind) return 1; for (i = zn; i < n; i++) if (b[i]) return 2;
    kset(z, 0, zn); kcpy(z, q, n < zn ? n : zn); *(u16 *)z = (u16)zn; return 0;
}
static const char *info(TR *t)                    /* RDK2 nach den Verschiebungen; 0 = ok, sonst der Grund */
{
    const KTINFO *i = (const KTINFO *)D(t->ab + 92); const u32 *p; u32 k; int e; static char grund[] = "braucht Gebiet .. in einer anderen Fassung";
    if (!drinnen(t, i, 4) || !drinnen(t, i, i->groesse) || i->groesse < KTINFO_MIN) return "TreiberInfo fehlt oder ist zu kurz";
    for (k = sizeof(KTINFO); k < i->groesse; k++) if (((const u8 *)i)[k]) return "TreiberInfo in neuerer Fassung";
    for (k = 0; k < 16 && i->name[k]; k++) ; if (!k || k == 16) return "TreiberInfo ohne Namen";
    if (i->ngeb > 32 || i->npass > 256 || i->ngeb && !drinnen(t, i->gebiete, i->ngeb * sizeof(KGEB)) || i->npass && !drinnen(t, i->pass, i->npass * sizeof(KPASS))) return "Gebiete oder Passliste ausserhalb";
    for (k = 0; k < i->ngeb; k++) if (i->gebiete[k].gebiet >= GAB ? !schicht(t, i->gebiete[k].gebiet, i->gebiete[k].fassung) : !kdrv_gebiet(i->gebiete[k].gebiet, i->gebiete[k].fassung)) { grund[15] = (char)('0' + i->gebiete[k].gebiet / 10 % 10); grund[16] = (char)('0' + i->gebiete[k].gebiet % 10); return grund; }
    if (i->leben) {
        if (!drinnen(t, i->leben, 4) || !drinnen(t, i->leben, i->leben->groesse)) return "Lebenslauf ausserhalb";
        if ((e = k_struktur(&t->l, sizeof t->l, i->leben, KTREIBER2_MIN)) != 0) return e == 1 ? "Lebenslauf zu kurz" : "Lebenslauf in neuerer Fassung";
        for (p = (const u32 *)&t->l + 1, k = 0; k < (sizeof t->l - 4) / 4; k++) if (p[k] && !drinnen(t, (const void *)p[k], 1)) return "Rueckruf ausserhalb"; if (!t->l.start) return "Lebenslauf ohne start";
    }
    t->info = i; return 0;
}
static int genannt(u16 w) { u32 g; KGER *x; for (g = 1; (x = ger(g)) != 0; g++) if (x->treiber == w && x->bus != KBUS_PCI) return 1; return 0; }
static int geraete(TR *t, int nurneue)             /* jedes freie Geraet, das passt oder das der Treiber selbst genannt hat; nurneue: er laeuft schon, nur was inzwischen jemand genannt hat */
{
    u32 g, vor, nach; KGER *x; int n = 0, e, f; u16 w = (u16)(t - tr + 1); ger_suche();
    for (g = 1; (x = ger(g)) != 0; g++) {
        if (nurneue && x->bus == KBUS_PCI) continue; if (x->zustand != KZ_FREI || x->treiber && x->treiber != w || !x->treiber && !ger_passt(x, t->info->pass, t->info->npass)) continue;
        if ((f = leb(t, L_PRUEFE, g, 3000, 0, 0, &e)) >= 2) { if (f == 2) break; continue; } if (!f && e != 1) continue;
        x->treiber = w; x->zustand = KZ_START; vor = kb_menge(KB_VON(w)) + bes_menge(w);
        if (!(f = leb(t, L_START, g, 30000, 0, 0, &e)) && !e) { x->zustand = KZ_LAEUFT; n++; kprintf("K32: %s: Geraet %u laeuft\n", t->name, g); continue; }
        if (!f) kprintf("K32: %s: Geraet %u: start meldet Fehler %d\n", t->name, g, e); else if (f == 3) kprintf("K32: %s: Geraet %u: kein Speicher\n", t->name, g);
        nach = kb_menge(KB_VON(w)) + bes_menge(w); if (nach > vor) kprintf("K32: %s: nach dem Fehler nicht zurueckgegeben: %u\n", t->name, nach - vor);
        if (f == 2) { x->zustand = KZ_HAENGT; break; } if (ger_eigen(g)) x->zustand = KZ_FEHLT; else ger_frei(g);
    }
    return n;
}
static void zuordnen(void)                        /* Geraete, die waehrend des Ladens genannt wurden (Bus, Laufwerke daran): starten, bis nichts Neues mehr kommt */
{
    int i, n, r; for (r = 0; r < 8; r++) { for (i = n = 0; i < ntr; i++) if (tr[i].da && tr[i].zwei && tr[i].info->leben && !tr[i].r.laeuft) { laed = (u16)(i + 1); n += geraete(&tr[i], 1); } laed = 0; if (!n) break; }
}
int kdrv_lade(const char *zeile)                  /* "PFAD PARAMETER"; 0 oder DOS-Fehler, 100 = bleibt beim Start weg (START.C) */
{
    static char z[128]; static SFT s; static u8 kopf[96]; u32 i, n, g, g2 = 0, bild, mem, nrel, ein, p, soll, lang; u8 *b; const char *q, *grund = 0; int e, f, ab, alt, zwei; TR *t;
    for (i = 0; zeile[i] && zeile[i] != ' ' && zeile[i] != 9 && i < 100; i++) kopie[i] = zeile[i]; kopie[i] = 0; while (zeile[i] == ' ') i++; q = zeile + i;
    if ((e = fs_pfad(kopie, z)) != 0) return e;
    if (z[0] - 'A' >= ndrv) return 15;
    /* NAME.K3A gehoert zum vorigen Kern (KERNNEU): er nimmt sie zuerst, der andere nur, wenn NAME.K32 fehlt */
    n = kslen(z); alt = n > 4 && !kcmp(z + n - 4, ".K32", 4); p = alt && (ki.wahl & 3) == 2;
    for (i = 0; i < 1 + alt; i++) { if (alt) z[n - 1] = (char)(i ^ p ? 'A' : '2'); kset(&s, 0, sizeof s); if ((e = fs_open(z, &s)) != 2) break; }
    if (e) return e; if (alt && z[n - 1] == 'A') { kprintf("K32: nehme %s\n", z); z[n - 1] = '2'; } n = s.size;
    for (p = i = 0; z[i]; i++) if (z[i] == '\\') p = i + 1; if (p < sizeof ordner) { kcpy(ordner, z, p); ordner[p] = 0; } if (kdrv_geladen(z + p)) { drv[s.drv].offen--; kprintf("K32: %s ist schon geladen\n", z + p); return 5; }   /* ein zweiter Start setzte dasselbe Geraet zurueck */
    if (n < 100 || n > 0x100000UL) { drv[s.drv].offen--; kprintf("K32: %s: kein Treiber\n", z + p); return 11; }
    e = fs_read(&s, kopf, 96, &g); mem = D(kopf + 76); zwei = !kcmp(kopf + 64, "RDK2", 4); if (!e && g != 96) e = 11;
    if (e || !zwei && kcmp(kopf + 64, "RDK1", 4)) grund = e ? "nicht lesbar" : "kein Treiber";
    else if (D(kopf + 84) >> 8 != KD_FASSUNG >> 8 || zwei && D(kopf + 84) > KD_FASSUNG) { kprintf("K32: %s braucht Schnittstelle %x, dieser Kern hat %x\n", z + p, D(kopf + 84), KD_FASSUNG); drv[s.drv].offen--; return 11; }
    else if (zwei && mem > 0x400000UL) grund = "Bedarf an Speicher unsinnig";
    for (f = 0; f < MAXT && (f < ntr ? tr[f].n : 0); f++) ; if (!grund && f == MAXT) { grund = "zu viele Treiber"; e = 8; }
    if (grund) { drv[s.drv].offen--; kprintf("K32: %s: %s\n", z + p, grund); return e ? e : 11; }
    if (start_vor(z + p, k_crc32(k_crc32(n, kopf, 96), (const u8 *)q, kslen(q)))) { drv[s.drv].offen--; return 100; }
    lang = zwei ? mem > n ? mem : n : n + 65536UL;   /* RDK1: 64 KB BSS, wie immer zugesagt */
    t = &tr[f]; if (!(b = (u8 *)kdrv_hol(lang, (u16)(f + 1)))) { drv[s.drv].offen--; kprintf("K32: %s: zu wenig Speicher, %u KB noetig\n", z + p, (lang + 1023) >> 10); return 8; }
    kcpy(b, kopf, 96); e = fs_read(&s, b + 96, n - 96, &g2); drv[s.drv].offen--;
    bild = D(b + 80); nrel = bild >= 92 && bild <= n - 4 ? D(b + bild) : 0; ein = D(b + 68); soll = D(b + 88);
    if (e || g2 != n - 96) grund = "nicht lesbar";
    else if (zwei && (kset(b + 88, 0, 4), k_crc32(0xFFFFFFFFUL, b, n) != ~soll)) grund = "Pruefsumme falsch, Datei beschaedigt";
    else if (bild < 92 || bild > n - 4 || nrel > (n - 4 - bild) / 4 || ein < 88 || ein >= bild || mem > lang || zwei && mem < bild) grund = "Kopf beschaedigt";
    for (i = 0; !grund && i < nrel; i++) { p = D(b + bild + 4 + i * 4); if (p > bild - 4) grund = "Verschiebung ausserhalb"; else D(b + p) += (u32)b; }
    if (!grund && D(b + 68) != ein + (u32)b) grund = "Einsprung nicht verschoben";
    for (p = i = 0; z[i]; i++) if (z[i] == '\\') p = i + 1;
    kset(t, 0, sizeof *t); for (i = 0; i < 12 && z[p + i]; i++) t->name[i] = z[p + i]; t->ab = (u32)b; t->n = lang; if (f == ntr) ntr++;
    if (!grund) { kset(b + bild, 0, lang - bild); if (zwei) grund = info(t); }
    if (grund) { kprintf("K32: %s: %s\n", t->name, grund); raeume(t, 0, -1); return e ? e : 11; }
    if (zwei) kprintf("K32: Treiber %s, %s %u.%u, %u KB %s\n", t->name, t->info->name, (u32)t->info->version >> 8, (u32)t->info->version & 255, (lang + 1023) >> 10, q); else kprintf("K32: Treiber %s %s\n", t->name, q);
    t->zwei = (u8)zwei; ab = dpmi_abbildweg(-1); laed = (u16)(f + 1); pruef_start(); i = zeit_halt();
    if (!zwei) e = ((int (__cdecl *)(const KDIENST *, const char *))D(b + 68))(&kd, q);
    else if ((f = leb(t, L_BEGINN, 0, 10000, q, 0, &e)) != 0) e = f == 3 ? 8 : 98;
    else if (!e && t->info->leben && !geraete(t, 0) && (t->info->npass || genannt((u16)(t - tr + 1)))) { kprintf("K32: %s: kein passendes Geraet\n", t->name); e = 99; }
    laed = 0; if (e) { kprintf("K32: %s meldet Fehler %d\n", t->name, e); raeume(t, 0, ab); zeit_haltauf(i); return 31; }
    zeit_nach(); t->da = 1; t->groesse = n; if (!tiefe) zuordnen(); return 0;
}

/* ---- Entladen, Schalter ---- */
static int findetr(const char *n) { int i; u32 k; for (i = 0; i < ntr; i++) { for (k = 0; tr[i].name[k] && (n[k] & 0xDF) == (tr[i].name[k] & 0xDF); k++) ; if (tr[i].da && !tr[i].name[k] && !n[k]) return i; } return -1; }
int tr_entlade(const char *name)                  /* DOS-Fehler: 2 nicht geladen, 1 kann das nicht, 5 in Benutzung oder will nicht, 21 beschaeftigt */
{
    int i = findetr(name), e, f, schlecht = 0; u32 g; KGER *x; TR *t; u16 w = (u16)(i + 1); if (i < 0) return 2; t = &tr[i];
    if (!t->zwei || !t->l.ende || !t->l.ruhe) { kprintf("K32: %s laesst sich nicht entladen\n", t->name); return 1; } if (t->r.laeuft || nachda) return 21; for (f = 0; f <= GBIS - GAB; f++) if (gb[f].wer == w) for (e = 0; e < ntr; e++) if (tr[e].n && tr[e].nutzt >> f + GAB & 1) { kprintf("K32: %s wird von %s gebraucht\n", t->name, tr[e].name); return 5; }
    if (kdrv_benutzt(t->ab, t->n)) { kprintf("K32: %s wird benutzt\n", t->name); return 5; }
    for (g = 1; (x = ger(g)) != 0; g++) if (x->zustand == KZ_LAEUFT && x->treiber != w && x->eltern && ger(x->eltern)->treiber == w) { kprintf("K32: %s: Geraet %u haengt daran\n", t->name, g); return 5; }
    for (g = ger_zahl(); g && !schlecht; g--) if ((x = ger(g)) != 0 && x->treiber == w && x->zustand == KZ_LAEUFT) { f = leb(t, L_RUHE, g, 5000, 0, 0, &e); if (f || e) schlecht = 1; else x->zustand = KZ_RUHT; }
    if (schlecht) {                               /* einer will nicht: die anderen laufen weiter */
        kprintf("K32: %s bleibt geladen, ein Geraet ist beschaeftigt\n", t->name);
        for (g = 1; (x = ger(g)) != 0; g++) if (x->treiber == w && x->zustand == KZ_RUHT) { f = leb(t, L_WEITER, g, 10000, 0, 0, &e); x->zustand = (u8)(f == 1 || !f && !e ? KZ_LAEUFT : KZ_HAENGT); } return 5;
    }
    for (g = ger_zahl(); g; g--) if ((x = ger(g)) != 0 && x->treiber == w && x->zustand == KZ_RUHT) { if (leb(t, L_ENDE, g, 5000, 0, 0, &e) >= 2) schlecht = 1; }
    if (schlecht) return 5; kprintf("K32: %s entladen\n", t->name); raeume(t, 1, -1); return 0;
}
int tr_schalter(GERNR g, const char *zeile)       /* "NAME=WERT" an den Treiber des Geraets */
{
    static char a[32], b[96]; KGER *x = ger(g); int i, k, e; if (!x || !tr_zwei(x->treiber) || x->zustand != KZ_LAEUFT) return 18; if (tr[x->treiber - 1].r.laeuft) return 21;
    for (i = 0; zeile[i] && zeile[i] != '='; i++) if (i < 31) a[i] = zeile[i]; else return 13; a[i] = 0; if (zeile[i]) i++; for (k = 0; zeile[i]; i++) if (k < 95) b[k++] = zeile[i]; else return 13; b[k] = 0;
    i = leb(&tr[x->treiber - 1], L_SCHALTER, g, 5000, a, b, &e); return i == 1 ? 1 : i || e ? 31 : 0;
}

/* ---- Abschluss: jeder Weg zu Neustart und Ausschalten kommt hier vorbei (v86_schluss) ---- */
static void stille(u32 g, u32 t0, int tief)       /* erst alles, was an diesem Geraet haengt: eine Platte leert ihren Schreibcache ueber die Karte, die dafuer noch laufen muss */
{
    KGER *x = ger(g), *k; TR *t; u32 i, n; int e, f; if (tief < 8) for (i = ger_zahl(); i; i--) if ((k = ger(i)) != 0 && k->eltern == g && k->zustand == KZ_LAEUFT) stille(i, t0, tief + 1);
    if (x->zustand != KZ_LAEUFT || !tr_zwei(x->treiber) || !(t = &tr[x->treiber - 1])->l.ruhe) return;
    n = k_ms() - t0; n = n < 10000 ? 5000 : n < 15000 ? 15000 - n : 0; if (!n) { kprintf("K32: %s: keine Zeit mehr\n", t->name); return; }
    f = imirq || faden_ich() ? 3 : leb(t, L_RUHE, g, n, 0, 0, &e); if (f == 3) { imirq++; e = t->l.ruhe(g, n); imirq--; f = 0; }   /* ohne Faden: Warten geht dann nur noch mit gesperrten Interrupts */
    if (!f && !e) x->zustand = KZ_RUHT; else if (!f) kprintf("K32: %s: ruhe meldet %d\n", t->name, e);
}
void tr_schluss(u32 art)                          /* der juengste Treiber zuerst, Kinder vor ihrer Karte. Wer seine Frist nicht haelt, wird uebergangen; danach greift kein Geraet mehr auf den Speicher zu */
{
    static u8 drin; int i, e; u32 g, t0 = k_ms(); KGER *x; TR *t; if (drin || k_halt) return;
    drin = 1; schluss = 1;
    for (i = ntr; i--; ) {
        t = &tr[i]; for (g = ger_zahl(); g; g--) if ((x = ger(g)) != 0 && x->treiber == i + 1 && x->zustand == KZ_LAEUFT) stille(g, t0, 0);
        if (t->n) kdrv_enderuf(t->ab, t->n, art);
    }
    if (art == KE_NEUSTART) { for (i = 0; i < ntr; i++) if ((e = bmaus(&tr[i])) != 0) kprintf("K32: %s: Busmaster abgeschaltet\n", tr[i].name); kdrv_dmastill(); }
    else { ausms = k_ms(); ausruht = 1; tr_offen |= 1; }
    schluss = 0; drin = 0;
}

/* ---- Was warten muss: abgezogene Geraete, und Geraete, die nach einem misslungenen Ausschalten weiterlaufen sollen ---- */
static void rufdirekt(TR *t, GERNR g, int art, int *e) { RUF *r = &t->r; kset(r, 0, sizeof *r); r->art = art; r->g = g; r->laeuft = 1; r->faden = faden_wer(); if (hat(t, art)) *e = rufe(t); r->faden = 0; r->laeuft = 0; }
static void __cdecl nacharbeiter(void *p)
{
    u32 g; KGER *x; TR *t; int e, offen, wach, spaeter; (void)p;
    for (;;) {
        tr_offen = 0; offen = spaeter = 0; wach = ausruht && k_ms() - ausms > 3000;
        for (g = 1; (x = ger(g)) != 0; g++) {
            if (!tr_zwei(x->treiber) || x->zustand != KZ_WEG && !(x->zustand == KZ_RUHT && wach)) continue; t = &tr[x->treiber - 1]; if (t->r.laeuft) { offen = 1; continue; }
            e = 0; if (x->zustand == KZ_RUHT) { KGER *o = ger(x->eltern); if (o && o->zustand == KZ_RUHT && tr_zwei(o->treiber) && !tr[o->treiber - 1].r.laeuft) { spaeter = 1; continue; }   /* erst die Karte */
                rufdirekt(t, g, L_WEITER, &e); x->zustand = (u8)(e ? KZ_HAENGT : KZ_LAEUFT); kprintf("K32: %s: Geraet %u laeuft weiter, %d\n", t->name, g, e); continue; }
            t->r.laeuft = 1; if (t->l.weg) t->l.weg(g); t->r.laeuft = 0; rufdirekt(t, g, L_ENDE, &e); if ((e = bes_geraet((u16)(t - tr + 1), g)) != 0) kprintf("K32: %s: Geraet %u war weg, nicht zurueckgegeben: %d\n", t->name, g, e); ger_frei(g); ger_loesch(g);
        }
        if (wach && !spaeter) ausruht = 0; if (!offen && !spaeter) break; { KWARTE w; w.n = 0; faden_harre(&w, 100); }
    }
    nachda = 0; if (ausruht) tr_offen |= 1;
}
int tr_faellig(void) { return tr_offen && !nachda && !schluss && (tr_offen & 2 || k_ms() - ausms > 3000); }
void tr_nach(void) { if (tr_faellig() && !imirq && !faden_ich()) { nachda = 1; if (faden_neu(nacharbeiter, 0, "Geraete", 0)) nachda = 0; } }
void tr_abgezogen(void) { tr_offen |= 2; }
void tr_takt(void) { int i; if (imirq) return; for (i = 0; i < ntr; i++) if (tr[i].da && tr[i].l.abfragen && faden_kenn() != i + 1 && !kdrv_hatirq(tr[i].ab, tr[i].n)) abfragen(&tr[i]); }   /* ohne Leitung fragt der Kern mit jedem Systemtakt nach */
