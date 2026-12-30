/* KERNNEU.C - neuen RD2-Kern aufspielen, ohne den vorigen zu verlieren (docs/KERN32.md), GPL v2 oder spaeter. DOS, ab 8088, laeuft unter
 * FreeDOS und unter dem RD2-Kern.
 *   KERNNEU QUELLE LAUFWERK:      RDKERN.SYS und RDLADER.SYS aus dem Ordner QUELLE; der vorige Kern wird RDKERN.ALT, FreeDOS FDKERN.SYS
 *   KERNNEU /ZURUECK LAUFWERK:    RDKERN.SYS und RDKERN.ALT tauschen
 * Treiber: NAME.K32 aus QUELLE ersetzt dieselbe Datei in jedem Ordner, aus dem CONFIG.SYS Treiber laedt, und in \RD2. Die vorige bleibt als
 * NAME.K3A, die nimmt der vorige Kern (KDRV.C, kdrv_lade).
 * RDKERN.TST: der neue Kern ist auf Probe (LADER.C, vermerk). Der Kern loescht sie, sobald die Oberflaeche laeuft.
 * Erst liegt alles Neue geprueft auf dem Laufwerk, dann wird nur noch umbenannt.
 * Nach jedem Umbenennen darf der Strom ausfallen: Die Namen auf dem Laufwerk sagen eindeutig, was noch fehlt, der naechste Aufruf (rest()) macht es fertig.
 *   Aufspielen: RDKERN.ALT weg, alle NAME.K3A weg, SYS -> ALT, NEU -> SYS, dann je Treiber K32 -> K3A, NEU -> K32. Ein NAME.K3A gehoert immer zu RDKERN.ALT
 *   /ZURUECK:   SYS -> TMP, ALT -> SYS, je Treiber K32 -> TMP, K3A -> K32, dann RDKERN.TMP -> ALT, je Treiber TMP -> K3A */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include <fcntl.h>
#include <io.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
enum { FEHLT, LADER, RDK, ANDERER, KAPUTT, TREIBER };
#define NTR 24
static u8 puf[16384]; static u32 tab[16];
static char lw[3], von[80];
static char ordn[6][66]; static int nordn;        /* Ordner mit Treibern, ohne Laufwerk, mit \ am Ende */
static struct { u8 o, da; char name[9]; u32 c; } tr[NTR]; static int ntr; static u32 sm;   /* zu ersetzen: Ordner, vorhandene, Name, Pruefsumme der neuen */

static u32 sum(u32 c, const u8 *p, unsigned n) { while (n--) { c ^= *p++; c = c >> 4 ^ tab[(u8)c & 15]; c = c >> 4 ^ tab[(u8)c & 15]; } return c; }
/* Art der Datei; *c: Pruefsumme ueber die ganze Datei */
static int art(const char *p, u32 *c)
{
    int f, a = ANDERER, neu = 0; unsigned n; u32 pos = 0, off = 0, len = 0, soll = 0, k = 0xFFFFFFFFUL, x = 0xFFFFFFFFUL, v, b;
    if (_dos_open(p, O_RDONLY, &f)) return FEHLT;
    for (;;) {
        if (_dos_read(f, puf, sizeof puf, &n)) { _dos_close(f); return KAPUTT; }
        if (!n) break;
        if (!pos && n >= 44) {
            if (!memcmp(puf + 2, "RD2L", 4)) a = LADER;
            if (!memcmp(puf + 2, "RD2K", 4)) a = RDK;
            if (a == ANDERER && n >= 92 && (!memcmp(puf + 64, "RDK1", 4) || !memcmp(puf + 64, "RDK2", 4))) a = TREIBER;
            if (a != ANDERER && !memcmp(puf + 28, "KOPF", 4)) { neu = 1; off = *(u32 *)(puf + 32); len = *(u32 *)(puf + 36); soll = *(u32 *)(puf + 40); }
        }
        x = sum(x, puf, n);
        if (neu) { v = off > pos ? off - pos : 0; b = off + len > pos ? off + len - pos : 0; if (b > n) b = n; if (v < b) k = sum(k, puf + (unsigned)v, (unsigned)(b - v)); }
        pos += n;
    }
    _dos_close(f); *c = x;
    if (neu ? ~k != soll || off + len > pos : a == LADER) a = KAPUTT;
    return pos ? a : KAPUTT;
}
static char *auf(const char *name) { static char z[4][90]; static int i; i = (i + 1) & 3; sprintf(z[i], "%s\\%s", lw, name); return z[i]; }
static char lname[13]; static int gemeint;        /* so heisst der laufende Kern jetzt, "" = unbekannt; seit dem Start umbenannt oder neuer Kern auf Probe */
static void leeren(void) { union REGS r; r.h.ah = 0x0D; intdos(&r, &r); }   /* sofort auf die Platte, damit die Reihenfolge auch bei Stromausfall gilt */
static int weg(const char *name) { int e; char *p = auf(name); _dos_setfileattr(p, 0); e = unlink(p); if (!e) leeren(); return e; }
static int um(const char *a, const char *b)
{
    int e; _dos_setfileattr(auf(a), 0); e = rename(auf(a), auf(b)); leeren();
    if (!e && !strcmp(a, lname)) { strcpy(lname, b); gemeint = 1; }
    return e;
}
static int kopiere(const char *q, const char *name, u32 soll)   /* 0 = gut und nachgelesen */
{
    int f, g, e = 1; unsigned n, m; u32 c; char *z = auf(name);
    if (_dos_open(q, O_RDONLY, &f)) return 1;
    _dos_setfileattr(z, 0);
    if (!_dos_creat(z, 0, &g)) {
        while (!(e = _dos_read(f, puf, sizeof puf, &n)) && n) if (_dos_write(g, puf, n, &m) || m != n) { e = 1; break; }
        if (_dos_close(g)) e = 1;
    }
    _dos_close(f); leeren();
    if (!e && (art(z, &c) == FEHLT || c != soll)) e = 1;
    if (e) weg(name);
    return e;
}
/* Waehrend der Arbeit: Strg+C ohne Wirkung, Geraetefehler geben sofort einen Fehler zurueck statt zu fragen */
static void __interrupt h23(void) { }
#pragma warning 303 9
static void __interrupt h24(union INTPACK r) { r.h.al = 3; }
static int gibts(const char *name) { unsigned a; return !_dos_getfileattr(auf(name), &a) && !(a & _A_SUBDIR); }
static char *trn(int o, const char *name, const char *endung) { static char z[4][84]; static int i; i = (i + 1) & 3; sprintf(z[i], "%s%s.%s", ordn[o], name, endung); return z[i]; }
static void ordner(const char *p, int n)          /* p ab dem ersten Zeichen hinter dem Laufwerk */
{
    int i; if (n < 0 || n > 64 || nordn == 6) return;
    if (*p == '\\') p++, n--; if (n < 0) return;
    memcpy(ordn[nordn], p, n); ordn[nordn][n] = 0; strupr(ordn[nordn]);
    for (i = 0; i < nordn; i++) if (!strcmp(ordn[i], ordn[nordn])) return;
    nordn++;
}
static void ordnerliste(void)                     /* \RD2 und die Ordner aus DEVICE=...K32 (auch RDUSB.SYS: daneben liegt USB.K32) */
{
    int f, i; unsigned n; char *z, *e, *p, *w;
    ordner("RD2\\", 4);
    if (_dos_open(auf("FDCONFIG.SYS"), O_RDONLY, &f) && _dos_open(auf("CONFIG.SYS"), O_RDONLY, &f)) return;
    if (_dos_read(f, puf, 8192, &n)) n = 0; _dos_close(f); puf[n] = 0;
    for (z = strtok((char *)puf, "\r\n\x1A"); z; z = strtok(0, "\r\n\x1A")) {
        while (*z == ' ' || *z == 9 || *z == '!' || *z == '?' || *z >= '0' && *z <= '9') z++;
        if (strnicmp(z, "DEVICE", 6) || !(z = strchr(z, '='))) continue;
        do z++; while (*z == ' ' || *z == 9);
        for (e = p = z; *e && *e != ' ' && *e != 9; e++) if (*e == '\\' || *e == ':') p = e + 1;
        i = (int)(e - z); w = e - 4; if (i < 5 || strnicmp(w, ".K32", 4) && !(e - p == 9 && !strnicmp(p, "RDUSB.SYS", 9))) continue;
        if (z[1] == ':') { if ((z[0] & 0xDF) != lw[0]) continue; z += 2; }
        ordner(z, (int)(p - z));
    }
}
/* Was zu ersetzen ist: vorhandene Treiber, die in QUELLE anders sind */
static void treiberliste(const char *pfad)
{
    struct find_t t; char q[96]; u32 c, d; int o, e; char *p;
    sprintf(q, "%s*.K32", pfad);
    for (e = _dos_findfirst(q, 0, &t); !e; e = _dos_findnext(&t)) {
        sprintf(q, "%s%s", pfad, t.name); if (art(q, &c) != TREIBER) continue;
        if ((p = strchr(t.name, '.')) != 0) *p = 0;
        for (o = 0; o < nordn && ntr < NTR; o++) {
            if (!gibts(trn(o, t.name, "K32")) && !gibts(trn(o, t.name, "K3A"))) continue;
            if (art(auf(trn(o, t.name, "K32")), &d) == TREIBER && c == d) continue;
            tr[ntr].o = (u8)o; tr[ntr].c = c; strcpy(tr[ntr].name, t.name); ntr++;
        }
    }
}
static void neuweg(void) { int i; for (i = 0; i < ntr; i++) if (gibts(trn(tr[i].o, tr[i].name, "K32"))) weg(trn(tr[i].o, tr[i].name, "NEU")); }   /* fehlt K32, setzt rest() NEU ein */
/* Alle Treiber NAME.endung in den Ordnern: Namen nach n, Anzahl zurueck */
static char nam[NTR][9];
static int suche(int o, const char *endung)
{
    static struct find_t t; char m[90], *p; int k, e; u32 c;
    sprintf(m, "%s\\%s*.%s", lw, ordn[o], endung);
    for (k = 0, e = _dos_findfirst(m, 0, &t); !e && k < NTR; e = _dos_findnext(&t)) { if ((p = strchr(t.name, '.')) != 0) *p = 0; strcpy(nam[k++], t.name); }
    for (e = 0; e < k; ) if (art(auf(trn(o, nam[e], endung)), &c) == TREIBER) e++; else { k--; if (e < k) strcpy(nam[e], nam[k]); }   /* fremde Dateien bleiben unberuehrt */
    return k;
}
static void altweg(void) { int o, k; for (o = 0; o < nordn; o++) for (k = suche(o, "K3A"); k--; ) weg(trn(o, nam[k], "K3A")); }
/* Jeder NAME.K3A wird NAME.K32, der bisherige bleibt als NAME.TMP, bis RDKERN.ALT wieder da ist: Wo es noch ein K3A gibt, ist nicht getauscht */
static int tausche(void)
{
    int o, k, i, f = 0; char *a, *n, *t;
    for (o = 0; o < nordn; o++) for (k = suche(o, "K3A"); k--; ) {
        a = trn(o, nam[k], "K3A"); n = trn(o, nam[k], "K32"); t = trn(o, nam[k], "TMP");
        if ((i = gibts(n)) != 0) { weg(t); if (um(n, t)) { f = 1; continue; } }
        if (um(a, n)) { if (gibts(t)) um(t, n); f = 1; }
    }
    return f;
}
static int fertig(void)                           /* 1 = es war noch etwas zu tun */
{
    int o, k, r = 0; char *t;
    for (o = 0; o < nordn; o++) for (k = suche(o, "TMP"); k--; ) {
        t = trn(o, nam[k], "TMP");
        if (!gibts(trn(o, nam[k], "K32"))) um(t, trn(o, nam[k], "K32"));
        else if (!gibts(trn(o, nam[k], "K3A"))) { if (!um(t, trn(o, nam[k], "K3A"))) r = 1; }
        else weg(t);
    }
    return r;
}
static int zurueck(void)                          /* ab da, wo RDKERN.SYS schon RDKERN.TMP heisst */
{
    int f; weg("RDKERN.TST");
    if (art(auf("RDKERN.SYS"), &sm) == FEHLT && um("RDKERN.ALT", "RDKERN.SYS")) { um("RDKERN.TMP", "RDKERN.SYS"); return -1; }
    f = tausche(); if (gibts("RDKERN.TMP")) um("RDKERN.TMP", "RDKERN.ALT"); fertig(); return f;
}
/* Was ein Stromausfall liegen liess. 1 = ein /ZURUECK ist jetzt fertig */
static int rest(void)
{
    int o, k, r = 0;
    for (o = 0; o < nordn; o++) for (k = suche(o, "NEU"); k--; )   /* K32 fehlt: NEU war schon geprueft und an der Reihe */
        if (gibts(trn(o, nam[k], "K32"))) weg(trn(o, nam[k], "NEU")); else um(trn(o, nam[k], "NEU"), trn(o, nam[k], "K32"));
    if (art(auf("RDKERN.TMP"), &sm) == RDK) {
        if (!gibts("RDKERN.ALT") && !gibts("RDKERN.SYS")) um("RDKERN.TMP", "RDKERN.SYS");
        else if (gibts("RDKERN.ALT") && gibts("RDKERN.SYS")) weg("RDKERN.TMP");
        else r = zurueck() >= 0;
    }
    return fertig() | r;
}
static int probe(void)                            /* RDKERN.TST anlegen: ein Sektor, den der Lader an Ort und Stelle aendert */
{
    int f, e; unsigned n;
    memset(puf, 0, 512); memcpy(puf, "RD2PROBE1", 9); weg("RDKERN.TST");
    if (_dos_creat(auf("RDKERN.TST"), 0, &f)) return 1;
    e = _dos_write(f, puf, 512, &n) || n != 512; if (_dos_close(f)) e = 1;
    if (e) weg("RDKERN.TST"); else leeren(); gemeint = 1; return e;
}
static int laeuft(void)                           /* vom Startlaufwerk lw laeuft: 0 = unbekannt (FreeDOS), 1 = RDKERN.SYS, 2 = RDKERN.ALT */
{
    union REGS r;
    r.x.ax = 0x3305; r.x.dx = 0; intdos(&r, &r); if (r.h.dl + 'A' - 1 != lw[0]) return 0;
    r.x.ax = 0xD700; r.x.cx = 0; int86(0x2F, &r, &r); return r.x.ax == 0x5244 ? r.h.ch & 3 : 0;
}
/* Dem laufenden Kern sagen, wie er jetzt heisst: Davon haengt beim naechsten Aufruf ab, welcher Kern der vorige wird. Auf Probe ist er nicht mehr */
static void melde(void)
{
    union REGS r;
    r.x.bx = !strcmp(lname, "RDKERN.SYS") ? 1 : !strcmp(lname, "RDKERN.ALT") ? 2 : 0;
    if (r.x.bx && gemeint) { r.x.ax = 0xD706; int86(0x2F, &r, &r); }
}
static int ja(const char *s)
{
    union REGS r;
    printf("%s (J/N)? ", s); fflush(stdout);
    for (;;) { r.h.ah = 8; intdos(&r, &r); r.h.al &= 0xDF; if (r.h.al == 'J' || r.h.al == 'N') { printf("%c\n", r.h.al); return r.h.al == 'J'; } }
}
static int tu(int n, char **v)
{
    u32 ck, cl, c, ca; int i, j, k, a, alt, geht; char q[2][96]; const char *w; static char qp[84]; int altneu, tf = 0, war, tn = 0;
    for (i = 0; i < 16; i++) { c = i; for (j = 0; j < 4; j++) c = c & 1 ? c >> 1 ^ 0xEDB88320UL : c >> 1; tab[i] = c; }
    if (n != 3 || strlen(v[2]) != 2 || v[2][1] != ':' || strlen(v[1]) > 78) {
        printf("KERNNEU QUELLE LAUFWERK:    neuen RD2-Kern aufspielen, der vorige bleibt als RDKERN.ALT\n"
               "KERNNEU /ZURUECK LAUFWERK:  auf den vorigen Kern zur\x81" "ckstellen\n");
        return 1;
    }
    strcpy(lw, v[2]); lw[0] = (char)(lw[0] & 0xDF);
    _dos_setvect(0x23, (void (__interrupt *)())h23); _dos_setvect(0x24, (void (__interrupt *)())h24);
    i = laeuft(); strcpy(lname, i == 1 ? "RDKERN.SYS" : i == 2 ? "RDKERN.ALT" : "");
    ordnerliste(); war = rest();
    k = art(auf("KERNEL.SYS"), &c);
    if (!stricmp(v[1], "/ZURUECK")) {
        if (k != LADER) { printf("Auf %s ist der Lader nicht eingerichtet.\n", lw); return 1; }
        if (war) i = 0;                           /* der Strom fiel mitten in /ZURUECK aus: nicht noch einmal tauschen */
        else {
            if (art(auf("RDKERN.ALT"), &c) != RDK) { printf("Auf %s liegt kein brauchbarer voriger Kern (RDKERN.ALT).\n", lw); return 1; }
            weg("RDKERN.TMP"); i = gibts("RDKERN.SYS") && um("RDKERN.SYS", "RDKERN.TMP") ? -1 : zurueck();
        }
        if (i < 0) { printf("Umbenennen auf %s geht nicht.\n", lw); return 1; }
        if (i) printf("Nicht alle Treiber lie\xE1" "en sich zur\x81" "cktauschen.\n");
        printf("Der vorige Kern startet jetzt wieder.\n"); return 0;
    }
    strcpy(von, v[1]); i = strlen(von); w = i && von[i - 1] != '\\' && !(i == 2 && von[1] == ':') ? "\\" : "";
    sprintf(qp, "%s%s", von, w); sprintf(q[0], "%s%sRDKERN.SYS", von, w); sprintf(q[1], "%s%sRDLADER.SYS", von, w);
    if (art(q[0], &ck) != RDK) { printf("%s fehlt oder ist besch\x84" "digt.\n", q[0]); return 1; }
    if (art(q[1], &cl) != LADER) { printf("%s fehlt oder ist besch\x84" "digt.\n", q[1]); return 1; }
    if (k == FEHLT) { printf("Auf %s liegt kein KERNEL.SYS. Bitte das Laufwerk zuerst mit RDSYS startf\x84hig machen.\n", lw); return 1; }
    a = art(auf("RDKERN.SYS"), &ca); if (a == FEHLT) ca = ~ck;
    /* Welcher Kern soll der vorige sein? Der, der laeuft: nicht ein RDKERN.SYS, der beim Start haengt, waehrend RDKERN.ALT oder FreeDOS arbeitet */
    geht = a == RDK && ca != ck && k != RDK;      /* k == RDK: bisher ohne Lader, KERNEL.SYS selbst ist der vorige */
    if (geht && art(auf("RDKERN.ALT"), &c) == RDK) {
        if (!strcmp(lname, "RDKERN.ALT") || !*lname && !war && !ja("Hat der bisherige RDKERN.SYS funktioniert")) { geht = 0; printf("RDKERN.ALT bleibt der vorige Kern.\n"); }
    }
    k = art(auf("KERNEL.SYS"), &c);
    /* 1. Neues daneben legen und nachlesen */
    printf("Kopiere und pr\x81" "fe ...\n");
    if ((a != RDK || ca != ck) && kopiere(q[0], "RDKERN.NEU", ck)) { printf("RDKERN.SYS l\x84\xE1t sich nicht auf %s schreiben. Der bisherige Kern bleibt.\n", lw); return 1; }
    if ((k != LADER || c != cl) && kopiere(q[1], "RDLADER.NEU", cl)) { weg("RDKERN.NEU"); printf("RDLADER.SYS l\x84\xE1t sich nicht auf %s schreiben. Der bisherige Kern bleibt.\n", lw); return 1; }
    treiberliste(qp);
    for (i = 0; i < ntr; i++) {
        sprintf(q[0], "%s%s.K32", qp, tr[i].name);
        if (kopiere(q[0], trn(tr[i].o, tr[i].name, "NEU"), tr[i].c)) { neuweg(); weg("RDKERN.NEU"); weg("RDLADER.NEU"); printf("%s.K32 l\x84\xE1t sich nicht auf %s schreiben. Der bisherige Kern bleibt.\n", tr[i].name, lw); return 1; }
    }
    /* 2. umbenennen, ohne Ausgabe dazwischen. Zuerst der Lader: er startet, was da ist, auch wenn es danach nicht weitergeht */
    alt = 0; w = 0;
    if (k != LADER || c != cl) {
        if (k == RDK) w = "RDKERN.ALT"; else if (k == ANDERER) w = "FDKERN.SYS"; else w = "KERNEL.TMP";
        weg(w); if (k == RDK) altweg(); if (um("KERNEL.SYS", w)) goto f;
        if (um("RDLADER.NEU", "KERNEL.SYS")) { um(w, "KERNEL.SYS"); goto f; }
        if (k == RDK) alt = 1;
        if (k == LADER || k == KAPUTT) weg("KERNEL.TMP");
    }
    if (a != RDK || ca != ck) {
        if (geht) { weg("RDKERN.ALT"); altweg(); if (um("RDKERN.SYS", "RDKERN.ALT")) goto f; alt = 1; }
        else if (a != FEHLT) weg("RDKERN.SYS");
    }
    altneu = gibts("RDKERN.ALT");
    if ((a != RDK || ca != ck || ntr) && (altneu || gibts("FDKERN.SYS"))) probe();
    if ((a != RDK || ca != ck) && um("RDKERN.NEU", "RDKERN.SYS")) goto f;
    /* Faellt der Strom hier aus, laeuft der neue Kern mit den bisherigen Treibern, bis KERNNEU noch einmal laeuft */
    for (i = 0; i < ntr; i++) {
        char *t = trn(tr[i].o, tr[i].name, "K32"), *x = trn(tr[i].o, tr[i].name, "K3A"), *u = trn(tr[i].o, tr[i].name, "NEU");
        j = 0; if (gibts(t)) { if (altneu && !gibts(x)) { if ((j = um(t, x)) == 0 && (j = um(u, t)) != 0) um(x, t); } else if ((j = weg(t)) == 0) j = um(u, t); } else j = um(u, t);
        if (j) tf = 1; else tn++;
    }
    neuweg();
    if (a == RDK && ca == ck) printf("Dieser Kern war schon aufgespielt.\n");
    if (w && k == ANDERER) printf("FreeDOS bleibt als FDKERN.SYS erhalten.\n");
    if (ntr) printf(tf ? "Nicht alle Treiber lie\xE1" "en sich ersetzen.\n" : "%d Treiber ersetzt.\n", tn);
    if (alt) printf("Der vorige Kern bleibt als RDKERN.ALT erhalten.\n");
    printf("Fertig. Beim Start w\x84hlt F8 den Kern aus.\n");
    return 0;
f:  printf("Umbenennen auf %s geht nicht. Bitte vor dem Neustart pr\x81" "fen: KERNEL.SYS mu\xE1 da sein.\n", lw);
    return 1;
}
int main(int n, char **v) { int e = tu(n, v); melde(); return e; }
