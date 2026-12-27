/* joy_kern.c - prueft sdk/JOY.C auf dem Entwicklungsrechner (gcc) gegen nachgebildete Joysticks: analog, SideWinder 3D Pro
 * (startet in der Analog-Nachbildung), Precision Pro, Force Feedback Pro. Die Nachbildung folgt dem Ablauf, den der
 * Linux-Treiber sidewinder.c erwartet; sie ersetzt keinen Test am echten Geraet. Zeit laeuft in ns, der Zeitgeber wie in RD2
 * (Teiler 8192, Modus 3). */
#define JOYHOST
#include "../../sdk/JOY.C"
#undef short
#include <stdlib.h>
#include <math.h>
const char *sim_ini[5];
static double jetzt, tlies = 1500, takt_us = 5, vorlauf = 100;      /* Zeiten: ein Portzugriff, halber Takt (us), bis zum ersten Takt */
static int typ, digi, drei, ifl = 1, stoer, fehlstart; static double ifzu, ifmax;   /* typ 0 nichts, 1 analog, 2 3DP, 3 PP, 4 FFP */
static double ax[4] = { 500, 500, 0, 0 }; static int kn;   /* analoge Zeiten us, Tasten gedrueckt */
static double t0 = -1e12, trig[4];        /* letzter Start */
static BYTE strom[600]; static int nstrom, ndaten, kennung; static uint64_t paketwert;
static int f_ges, f_ok;
void sim_if(int an) { if (!an && ifl) ifzu = jetzt; if (an && !ifl && jetzt - ifzu > ifmax) ifmax = jetzt - ifzu; ifl = an; }
static int teiler = 8192; static uint64_t nlies;                 /* Klang ueber den Zeitgeber: Teiler der Abtastrate */
WORD pit(void) { jetzt += 2500; if (++nlies > 4000000) { printf("FEHLER Endlosschleife (Teiler %d)\n", teiler); exit(2); } { uint64_t n = (uint64_t)(jetzt * 1.193182e-3) * 2; return (WORD)(teiler - n % teiler); } }
DWORD TaktCount(void) { return (DWORD)(jetzt / 1e9 * 145.65) + 5; }
static void daten(void)                           /* Datenpaket in den Strom */
{
    int i, k, n = typ == 2 ? 64 : 48; nstrom = 0; kennung = 0;
    if (!drei) for (i = 0; i < n; i++) strom[nstrom++] = (BYTE)((paketwert >> i) & 1);
    else if (typ == 2) { for (k = 0; k < 3; k++) for (i = 0; i < 22; i++) strom[nstrom++] = (BYTE)(i == 21 ? (paketwert >> 63) & 1 : (paketwert >> (3 * i)) & 7); }
    else for (i = 0; i < 16; i++) strom[nstrom++] = (BYTE)((paketwert >> (3 * i)) & 7);
    ndaten = nstrom;
    if (stoer && rand() % 100 < stoer) { k = rand() % nstrom; memmove(strom + k, strom + k + 1, (size_t)(nstrom - k - 1)); nstrom--; ndaten--; }
}
void sim_start(void)
{
    double d; jetzt += tlies; d = (jetzt - t0) / 1000;
    if (!typ) return;
    memmove(trig, trig + 1, 3 * sizeof *trig); trig[3] = jetzt;
    if (typ == 2 && !digi) {                      /* Umschaltfolge: Abstaende = Achszeit + 140, 865, 440 us */
        double a = ax[0];
        if (fabs((trig[1] - trig[0]) / 1000 - a - 140) < 40 && fabs((trig[2] - trig[1]) / 1000 - a - 865) < 40 && fabs((trig[3] - trig[2]) / 1000 - a - 440) < 40) { digi = 1; drei = 0; t0 = jetzt - 1e9; nstrom = 0; return; }
    }
    if (digi && nstrom && !kennung) {             /* zweiter Start im Paket: nur in den letzten 8 Takten -> Kennung */
        int n = (int)((d - vorlauf) / (2 * takt_us));
        if (d < vorlauf + nstrom * 2 * takt_us) {
            if (n >= ndaten - 8) {
                int i, l = typ == 2 ? 160 : typ == 4 ? 14 : 16; nstrom = ndaten;
                for (i = 0; i < l; i++) strom[nstrom++] = (BYTE)((i * 5 + 1) & 7);
                kennung = 1; drei = 1;
            } else fehlstart++;
            return;
        }
    }
    t0 = jetzt; if (digi) daten();
}
BYTE sim_lies(void)
{
    BYTE v = 0xF0; double d; int i;
    jetzt += tlies; d = (jetzt - t0) / 1000;
    if (!typ) return 0xFF;
    if (!digi) { for (i = 0; i < 4; i++) if (!ax[i] || d < ax[i]) v |= (BYTE)(1 << i); return (BYTE)(v & ~(kn << 4)); }
    if (d < vorlauf + 60) v |= 15;                /* Achsen fallen erst, wenn das Paket laeuft: der Linux-Treiber sucht die Flanke erst dann */
    if (nstrom && d > vorlauf && d < vorlauf + nstrom * 2 * takt_us) {
        double x = (d - vorlauf) / (2 * takt_us); int k = (int)x;
        v = (BYTE)((v & 0x0F) | (strom[k] << 5) | (x - k >= 0.5 ? 0x10 : 0));   /* erst tief, steigende Flanke in der Mitte */
    }
    return v;
}
static void pr(const char *t, int ok) { f_ges++; if (ok) f_ok++; printf("%s %s\n", ok ? "ok    " : "FEHLER", t); }
static void neu(int t) { typ = t; digi = t >= 3; drei = 0; nstrom = 0; erk = gelesen = vier = 0; memset(kal, 0, sizeof kal); memset(rd2_jdiag, 0, sizeof rd2_jdiag); memset(&jd, 0, sizeof jd); kn = 0; ax[0] = ax[1] = 500; ax[2] = ax[3] = 0; stoer = fehlstart = 0; memset(sim_ini, 0, sizeof sim_ini); jetzt += 1e8; }
static void setz(uint64_t *p, int pos, int n, unsigned v) { int i; for (i = 0; i < n; i++) { *p &= ~(1ULL << (pos + i)); *p |= (uint64_t)((v >> i) & 1) << (pos + i); } }
static uint64_t p3d(unsigned x, unsigned y, unsigned r, unsigned s, unsigned hut, unsigned t)
{
    uint64_t p = 0; unsigned u = ~t, q, sum = 0; int i;
    setz(&p, 7, 1, 1); setz(&p, 3, 3, x >> 7); setz(&p, 16, 7, x); setz(&p, 0, 3, y >> 7); setz(&p, 24, 7, y);
    setz(&p, 35, 2, r >> 7); setz(&p, 40, 7, r); setz(&p, 32, 3, s >> 7); setz(&p, 48, 7, s); setz(&p, 6, 1, hut >> 3); setz(&p, 60, 3, hut);
    setz(&p, 8, 7, u); setz(&p, 38, 1, u >> 7); setz(&p, 37, 1, u >> 8);
    for (i = 0; i < 16; i++) sum += (unsigned)(p >> (4 * i)) & 15;
    q = (16 - (sum & 15)) & 15; setz(&p, 56, 4, q);      /* freie Bits 56..59 gleichen die Summe aus */
    return p;
}
static uint64_t ppp(unsigned x, unsigned y, unsigned r, unsigned s, unsigned hut, unsigned t)
{
    uint64_t p = 0; int i, n = 0;
    setz(&p, 0, 9, ~t); setz(&p, 9, 10, x); setz(&p, 19, 10, y); setz(&p, 29, 7, s); setz(&p, 36, 6, r); setz(&p, 42, 4, hut);
    for (i = 0; i < 47; i++) n += (int)((p >> i) & 1);
    setz(&p, 47, 1, !(n & 1)); return p;
}
static void ruhe(void) { jetzt += 2e7; }
static void digitaltest(int t, const char *name, double l, double h)
{
    JOYEX e; JOYSTATE s; int i, gut = 0; char z[120]; unsigned rm = t == 2 ? 511 : 63, sm = t == 2 ? 1023 : 127;
    uint64_t (*p)(unsigned, unsigned, unsigned, unsigned, unsigned, unsigned) = t == 2 ? p3d : ppp;
    neu(t); tlies = l; takt_us = h;
    paketwert = p(512, 512, (rm + 1) / 2, 0, 0, 0);
    i = JoyReadEx(0, &e);
    snprintf(z, sizeof z, "%s (%.1f us je Zugriff, %.1f us je Halbtakt): erkannt als %d, %d x %d Bit, Kennung %d", name, l / 1000, h, e.art, rd2_jdiag[0], rd2_jdiag[1], rd2_jdiag[2]);
    pr(z, !i && e.art == t && e.achsen == 31 && !e.x && !e.y && !e.ruder && !e.schub && !e.hut && !e.tasten);
    for (i = 0; i < 400; i++) {
        unsigned x = rand() & 1023, y = rand() & 1023, r = rand() & rm, c = rand() & sm, u = rand() % 9, k = rand() & 511;
        paketwert = p(x, y, r, c, u, k); ruhe();
        if (!JoyReadEx(0, &e) && e.roh[0] == x && e.roh[1] == y && e.roh[2] == r && e.roh[3] == c && e.hut == u && e.tasten == k
            && e.x >= -1000 && e.x <= 1000 && (x >= 544) == (e.x > 0) && (x <= 480) == (e.x < 0) && e.schub == (int)(c * 1000UL / sm)) gut++;
        else if (gut + 3 > i) printf("   x %u/%u %d y %u/%u r %u/%u s %u/%u %d hut %u/%u t %u/%u schlecht %d\n", x, e.roh[0], e.x, y, e.roh[1], r, e.roh[2], c, e.roh[3], e.schub, u, e.hut, k, e.tasten, rd2_jdiag[5]);
    }
    snprintf(z, sizeof z, "%s: 400 Zufallslagen richtig gelesen (%d)", name, gut); pr(z, gut == 400);
    paketwert = p(0, 1023, 0, sm, 3, 3); ruhe();
    pr("  JoyRead: x -100, y 100, zwei Tasten", !JoyRead(0, &s) && s.x == -100 && s.y == 100 && s.tasten == 3);
    ruhe(); pr("  JoyReadEx: Ruder -1000, Schub 1000, Rundblick 3", !JoyReadEx(0, &e) && e.ruder == -1000 && e.schub == 1000 && e.hut == 3);
    pr("  Joystick B: nicht da", JoyReadEx(1, &e) == 8 && JoyRead(1, &s) == 8);
    stoer = 30; gut = 0;
    for (i = 0; i < 400; i++) { unsigned x = rand() & 1023; static unsigned vor; paketwert = p(x, 7, 5, 9, 1, 2); ruhe(); if (!JoyReadEx(0, &e) && (e.roh[0] == x || e.roh[0] == vor || rd2_jdiag[5])) gut += e.roh[1] == 7 || i < 2; vor = x; }
    snprintf(z, sizeof z, "  30 %% gestoerte Pakete: nie falsche Werte (%d), %d schlechte erkannt, %d x neu gesucht", gut, rd2_jdiag[5], rd2_jdiag[7]); pr(z, gut >= 399 && rd2_jdiag[5] > 20);
    stoer = 0; typ = 0; for (i = 0; i < 12 && !JoyReadEx(0, &e); i++) ruhe();
    pr("  abgezogen: wird gemeldet", i < 12);
    typ = t; digi = t >= 3; drei = 0; paketwert = p(100, 200, 1, 2, 4, 5); ruhe(); erk = 0;
    pr("  wieder angesteckt: erkannt", !JoyReadEx(0, &e) && e.art == t && e.roh[0] == 100 && e.tasten == 5);
    snprintf(z, sizeof z, "  kein zweiter Start an falscher Stelle (%d)", fehlstart); pr(z, !fehlstart);
}
int main(void)
{
    JOYEX e; JOYSTATE s; int i, n; char z[120];
    srand(1);
    neu(0); pr("kein Gameport: Fehler 8", JoyRead(0, &s) == 8 && JoyReadEx(1, &e) == 8 && JoyCalibrate(0) == 8);
    neu(1); for (i = n = 0; i < 5000; i++) { jetzt += 1000.0 * (rand() % 9000); n += JoyRead(0, &s) != 0 || s.x || s.y || s.tasten; }
    snprintf(z, sizeof z, "analog: 5000 Messungen in der Mitte, Ueberlauf des Zeitgebers egal (%d falsch)", n); pr(z, !n);
    ax[0] = 20; ax[1] = 1100; kn = 2; JoyRead(0, &s); pr("analog: links unten, Feuer 2", s.x < -90 && s.y > 90 && s.tasten == 2);
    pr("analog: kein Joystick B", JoyRead(1, &s) == 8);
    ax[2] = 300; ax[3] = 300; pr("analog: Joystick B", !JoyRead(1, &s) && !s.x && !s.y);
    neu(1); ax[0] = 300; ax[1] = 900; sim_ini[1] = "120,1200,2600"; sim_ini[2] = "120,1200,2600"; i = JoyReadEx(0, &e);
    snprintf(z, sizeof z, "analog: Kalibrierung aus RD2.INI (x %d, y %d)", e.x, e.y); pr(z, !i && e.x < -300 && e.x > -600 && e.y > 500 && e.y < 800);
    neu(1); sim_ini[0] = "1"; ax[2] = 400; ax[3] = 800; kn = 13; JoyReadEx(0, &e);
    ax[3] = 80; JoyReadEx(0, &e);
    snprintf(z, sizeof z, "analog: vier Achsen, vier Tasten (Schub %d, Tasten %d)", e.schub, e.tasten); pr(z, e.achsen == 15 && e.tasten == 13 && e.schub < 100 && !e.ruder && JoyReadEx(1, &e) == 8);
    neu(2); ax[0] = ax[1] = 600; tlies = 12000; i = JoyRead(0, &s); pr("langsamer Rechner (12 us): 3D Pro bleibt analog und lesbar", !i && art == JA_ANALOG && !digi && !s.x); tlies = 1500;
    digitaltest(2, "3D Pro", 1500, 5); digitaltest(2, "3D Pro", 400, 5); digitaltest(2, "3D Pro", 3000, 5);
    digitaltest(3, "Precision Pro", 1500, 5); digitaltest(3, "Precision Pro", 400, 8); digitaltest(4, "Force Feedback Pro", 1500, 5);
    neu(2); paketwert = p3d(1, 2, 3, 4, 0, 0); JoyReadEx(0, &e); gelesen = 0; erk = 0; art = 0; n = JoyReadEx(0, &e);
    pr("3D Pro schon digital (naechstes Programm): erkannt", !n && e.art == 2 && e.roh[0] == 1);
    for (i = n = 0; i < 6; i++) {                 /* Klang laeuft: Teiler zu 22050 bis 4000 Hz, ohne und mit Joystick */
        static const int tl[6] = { 54, 74, 108, 298, 433, 596 }; int j, k; double m = ifmax;
        for (j = 0; j < 4; j++) {
            neu(j); memset(la, 0, sizeof la); teiler = 8192; paketwert = j == 3 ? ppp(700, 7, 5, 9, 1, 2) : p3d(700, 7, 5, 9, 1, 2); if (j) { ax[0] = 300; JoyReadEx(0, &e); if (JoyReadEx(0, &e)) n++; } k = e.x;
            teiler = tl[i]; nlies = 0; memset(&e, 0, sizeof e);
            { WORD r = JoyReadEx(0, &e), c = JoyCalibrate(0); if (j ? r || e.x != k || c != RD_ERR_BUSY : r != RD_ERR_BUSY || c != RD_ERR_BUSY) { n++; printf("       Teiler %d, Art %d: Lesen %d, Lage %d statt %d, Kalibrieren %d\n", teiler, j, r, e.x, k, c); } }
            teiler = 8192; jetzt += 1e8; if (JoyReadEx(0, &e) != (j ? 0 : 8)) n++;
        }
        ifmax = m;
    }
    snprintf(z, sizeof z, "Klang ueber den Zeitgeber: kein Stillstand, letzte Lage gilt weiter (%d falsch)", n); pr(z, !n);
    snprintf(z, sizeof z, "Interrupts hoechstens %.1f ms gesperrt", ifmax / 1e6); pr(z, ifmax < 9e6);
    printf("%d von %d ok\n", f_ok, f_ges);
    return f_ok != f_ges;
}
