/* KOPTEST.C - Test fuer FileJob (RDKOPIE.MOD): arbeitet A:\JOBS.TXT ab, test/kopie.sh.
 * Je Zeile: ART FLAGS ORDNER NAME[,NAME...] [ZIEL]; meldet "KOPTEST: Zeile rc Fehler fertig flags art ziel" ueber DbgPrint. */
#include "RD2.H"
static char t[2048], z[200]; static WORD pos;
static void an(LPCSTR s) { while (*s && pos < sizeof z - 1) z[pos++] = *s++; z[pos] = 0; }
static void zahl(WORD v) { char b[8]; WORD i = 7; b[7] = 0; do b[--i] = (char)('0' + v % 10); while (v /= 10); an(" "); an(b + i); }
static WORD num(char **p) { WORD v = 0; while (**p >= '0' && **p <= '9') v = v * 10 + *(*p)++ - '0'; while (**p == ' ') (*p)++; return v; }
static char *wort(char **p) { char *a = *p; while (**p > ' ') (*p)++; if (**p == ' ') *(*p)++ = 0; return a; }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    short f = FileOpen("A:\\JOBS.TXT", FO_READ); WORD n, i, nr = 0; char *p = t, *e, *q, namen[120]; static FILEJOB a; WORD r; DWORD frei = 0;
    (void)inst; (void)cmd; (void)show;
    if (f < 0) return 1;
    n = FileRead(f, t, sizeof t - 2); t[n] = 0; FileClose(f);
    while (*p) {
        for (e = p; *e && *e != '\r' && *e != '\n'; e++) ;
        while (*e == '\r' || *e == '\n') *e++ = 0;
        a.groesse = sizeof a; a.art = num(&p); a.flags = num(&p); a.ordner = wort(&p); q = wort(&p);
        for (i = 0; q[i] && i < sizeof namen - 2; i++) namen[i] = q[i] == ',' ? (char)0 : q[i];
        namen[i] = namen[i + 1] = 0; a.namen = namen; a.attr = FA_RDONLY | FA_HIDDEN;
        for (i = 0; (a.ziel[i] = p[i]) != 0; i++) ;
        pos = 0; an("KOPTEST:"); zahl(++nr); r = FileJob(0, &a); n = r ? 0 : LastError();
        zahl(r); zahl(n); zahl(a.fertig); zahl(a.flags); zahl(a.art); an(" "); an(a.ziel); DbgPrint(z); p = e;
        if (nr == 3) frei = MemAvail(MEMA_KONV);   /* Dialogteile und Texte sind jetzt geladen */
    }
    pos = 0; an("KOPTEST: Speicher"); an(MemAvail(MEMA_KONV) >= frei ? " ok" : " fehlt"); DbgPrint(z); DbgPrint("KOPTEST: Ende");
    return 0;
}
