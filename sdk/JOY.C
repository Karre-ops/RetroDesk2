/* JOY.C - JoyRead/JoyCalibrate/JoyReadEx (API 0x12F..0x131) in RD2.LIB: laufen im Programm, Kern und Module wachsen nicht
 * (32-Bit-Programme: RD32.MOD traegt sie in die API-Tabelle ein).
 * Analog: Gameport 201h, Schreiben startet die vier Monoflops, Bit 0..3 fallen nach der Zeit ab, die der Widerstand der
 * Achse bestimmt (bis ca. 1,1 ms). Gemessen wird mit dem Zeitgeber (PIT Kanal 0), damit die Werte auf XT und Pentium
 * gleich sind. Tasten: Bit 4..7, 0 = gedrueckt. Joystick 0 = A (Bit 0/1, Tasten 4/5), 1 = B (Bit 2/3, Tasten 6/7).
 * RD2 stellt den Zeitgeber auf Teiler 8192 (RD_TEILER): Zeiten immer modulo 8192 rechnen, sonst scheitert jede
 * sechste Messung am Ueberlauf (16.12.2026). 65536 ist ein Vielfaches davon, unter reinem DOS stimmt es also auch.
 * RD2.INI [Joystick] A0=..A3= "klein,mitte,gross" (JOYSTICK.EXE) je Achse; ohne Eintrag: erste Messung oder
 * JoyCalibrate = Mitte, Grenzen lernt JoyRead mit. Vier=1: ein Joystick mit vier Achsen und vier Tasten.
 * Digital: Microsoft SideWinder 3D Pro, Precision Pro (und Force Feedback Pro ohne Kraefte) als Joystick 0. Taste 1 (Bit 4)
 * ist der Takt, Bit 5..7 bringen bei steigender Flanke 1 oder 3 Datenbits. Ablauf, Zeiten und Paketaufbau nach
 * drivers/input/joystick/sidewinder.c aus dem Linux-Kern, (c) 1998-2005 Vojtech Pavlik, GPL 2 oder spaeter.
 * Braucht einen Rechner, der den Port alle 3,5 us lesen kann (ab 386); langsamere bleiben analog und schalten
 * den 3D Pro auch nicht um.
 * SPDX-License-Identifier: GPL-2.0-or-later
 * Uebersetzt mit -zu: auch aus Modulen (SS != DS) aufrufbar, alle Zeiger far. test/joy_kern.c uebersetzt diese Datei
 * auf dem Entwicklungsrechner (JOYHOST) gegen nachgebildete Joysticks. */
#ifdef JOYHOST
#include "joyhost.h"
#else
#include <conio.h>
#include <i86.h>
#include "RD2.H"
#pragma intrinsic(inp, outp)
#define LIES()  inp(0x201)
#define START() outp(0x201, 0xFF)
static WORD pit(void) { WORD l; outp(0x43, 0); l = inp(0x40); return l | ((WORD)inp(0x40) << 8); }
#endif

#define SEIT(t)  ((WORD)(((t) - pit()) & 0x1FFF)) /* PIT-Schritte seit t, hoechstens 8191 (3,4 ms); Modus 3 zaehlt in Zweierschritten */
#define US(n)    ((WORD)((n) * 2386UL / 1000))    /* Mikrosekunden in PIT-Schritten */
/* Zu jeder Zeitgrenze gehoert eine Grenze der Durchlaeufe: spielt ein Klang ueber Lautsprecher oder Covox, laeuft Kanal 0 mit
 * der Abtastrate, und SEIT erreicht seinen Wert nie (der Rechner stand bei gesperrten Interrupts). */
#define ZEITMAX 7000                              /* ca. 2,9 ms */
#define NPAK    200                               /* laengstes Paket: Kennung des 3D Pro, 160 */
#define FEHLMAX 16                                /* so viele schlechte Pakete hintereinander: neu erkennen */

/* ---- Digital (SideWinder) ------------------------------------------------------------------------------------------- */
BYTE rd2_jpak[NPAK];                              /* letztes Paket, je Takt Bit 0..2 (auch fuer das Protokoll von JOYSTICK.EXE) */
WORD rd2_jdiag[8];                                /* Laenge, Bits je Takt, Laenge der Kennung, PIT-Schritte fuer 200 Abfragen, gute, schlechte Pakete, Umschalten, Neu erkannt */
BYTE *rd2_jkenn;                                  /* 200 Bytes fuer die Kennung, 0 = nicht aufheben */
#define jlen  rd2_jdiag[0]
#define jbit  rd2_jdiag[1]
#define jken  rd2_jdiag[2]
#define jtmp  rd2_jdiag[3]
static BYTE erk, art, fehl, ruht;                 /* erk: schon gesucht; ruht: letzt gilt */
static WORD tstart, tbit, tkick, tges;            /* Wartezeiten in Durchlaeufen der Schleife in paket() */
static DWORD letzt; static JOYEX jd;              /* letztes gutes Paket */

/* Ein Paket lesen. id = 0: Daten. Sonst Laenge des Datenpakets: kurz vor dessen Ende noch einmal starten, dann schickt
 * der Joystick seine Kennung (und stellt sich auf 3 Bits je Takt). kal: nur Durchlaeufe zaehlen, nichts starten.
 * rest zaehlt Durchlaeufe bis zum Aufgeben: ph 1/2 Gesamtzeit tges, sonst tstart bis zum ersten und tbit bis zum naechsten
 * Takt. Ohne Flanke nur wenige Befehle je Durchlauf (nichts einbauen: 386 und langsame 486 brauchen die Zeit). */
static short paket(short n, short id, WORD kal)
{
    register WORD v, u, rest = tstart; register short i = (short)-id; WORD x, ziel = 0; BYTE ph = (BYTE)(id != 0);
    _disable();
    if (!kal) START();
    u = v = LIES();
    if (!kal) {                                   /* erste fallende Flanke des Takts */
        while (--rest) { v = LIES(); if (~v & u & 0x10) break; u = v; }
        if (!rest && !id) { _enable(); return i; }
        u = v; rest = id ? tges : tbit;
    } else rest = kal;
    while (--rest) {
        v = LIES(); x = v ^ u;
        if (x & 0x11) {
            if (x & v & 0x10) {                   /* steigende Flanke: Daten */
                if (i >= 0) rd2_jpak[i] = (BYTE)(v >> 5);
                if (++i >= n) break;
                if (!ph) rest = tbit;
            }
            if (ph == 1 && (x & u & 1)) { ph = 2; ziel = (WORD)(rest > tkick ? rest - tkick : 1); }   /* Achse 0 faellt: zweiter Start folgt */
            u = v;
        }
        if (ph == 2 && rest <= ziel && i > -8) { START(); rest = tstart; ph = 0; }
    }
    _enable();
    return i;
}
static void pause(WORD ms)                        /* wartet mindestens ms, Interrupts an */
{
    WORD t = pit(), d, g = 0; DWORD s = 0;
    while (s < ms * 2386UL && --g) { if ((d = SEIT(t)) != 0) g = 0; t = (WORD)(t - d); s += d; }
}
static void warte(WORD schritte) { WORD t = pit(), g = 0; while (SEIT(t) < schritte && --g) ; }
static BYTE klang(void)                           /* Kanal 0 gehoert gerade einem Klang (Teiler 54 bis 596, sonst 8192)? */
{
    WORD v, w = 0xFFFF, g = 0; BYTE r = 0;
    _disable();
    while ((v = pit()) <= 600 && r < 2 && --g) { if (v > w) r++; w = v; }   /* unten angekommen: springt er auf 8192 oder (zweimal) nur ein Stueck hoch? */
    _enable();
    return (BYTE)(r > 1);
}
static WORD umr(WORD us)                          /* Mikrosekunden -> Durchlaeufe */
{
    DWORD n = (DWORD)us * 477 / jtmp;             /* 200 Durchlaeufe dauern jtmp PIT-Schritte zu 0,419 us */
    return (WORD)(n > 30000 ? 30000 : n ? n : 1);
}
static BYTE schnell(void)                         /* Rechner schnell genug? Wartezeiten eichen */
{
    WORD t = pit(), z;
    paket(1, 0, 20); z = SEIT(t);                 /* erst kurz: ein XT liefe sonst ueber */
    jtmp = (WORD)(z < 6000 ? z * 10 : 60000U);
    if (z > US(80)) return 0;
    t = pit(); paket(1, 0, 200); jtmp = SEIT(t);
    if (!jtmp) jtmp = 1;
    if (jtmp > US(700)) return 0;                 /* 3,5 us je Abfrage */
    tstart = umr(900); tbit = umr(60); tkick = umr(45); tges = umr(6000);
    return 1;
}
static BYTE umschalten(void)                      /* 3D Pro aus der Analog-Nachbildung holen; 0 = Achse 0 faellt nie: nichts da */
{
    static const WORD w[3] = { US(140), US(865), US(440) }; WORD k, t, g;
    rd2_jdiag[6]++;
    _disable();
    for (k = 0; k < 3; k++) {
        START(); t = pit(); g = 0;
        while ((LIES() & 1) && SEIT(t) < ZEITMAX && --g) ;
        if (LIES() & 1) { _enable(); return 0; }
        warte(w[k]);
    }
    START();
    _enable();
    return 1;
}
static WORD bits(WORD pos, WORD n)                /* n Bits ab Bit pos des Pakets, niedrigstes zuerst */
{
    WORD v = 0, k;
    for (k = 0; k < n; k++, pos++) if ((rd2_jpak[pos / jbit] >> (pos % jbit)) & 1) v |= (WORD)(1 << k);
    return v;
}
static BYTE dreier(short n)                       /* 3 Bits je Takt: die oberen zwei Datenleitungen aendern sich */
{
    BYTE x = 0; short i;
    for (i = 1; i < n; i++) x |= (BYTE)((rd2_jpak[i - 1] ^ rd2_jpak[i]) & 6);
    return (BYTE)(x ? 3 : 1);
}
static short rund(WORD roh, WORD halb)            /* 0..2*halb-1 -> -1000..1000, tote Zone 1/16 */
{
    short v = (short)(roh - halb), z = (short)(halb >> 4);
    if (v > -z && v < z) return 0;
    v = (short)((long)v * 1000 / (short)(halb - 1));
    return (short)(v < -1000 ? -1000 : v > 1000 ? 1000 : v);
}
static BYTE auswerten(void)                       /* rd2_jpak -> jd; 0 = Pruefsumme falsch */
{
    WORD k, s = 0, hut, t;
    if (art == JA_3DPRO) {
        if (!bits(7, 1)) return 0;                /* Gleichlauf: Bit 7 gesetzt, 15, 23 .. 63 nicht */
        for (k = 15; k < 64; k += 8) if (bits(k, 1)) return 0;
        for (k = 0; k < 64; k += 4) s += bits(k, 4);
        hut = (WORD)(bits(6, 1) << 3 | bits(60, 3));
        if ((s & 15) || hut > 8) return 0;
        jd.roh[0] = (WORD)(bits(3, 3) << 7 | bits(16, 7)); jd.roh[1] = (WORD)(bits(0, 3) << 7 | bits(24, 7));
        jd.roh[2] = (WORD)(bits(35, 2) << 7 | bits(40, 7)); jd.roh[3] = (WORD)(bits(32, 3) << 7 | bits(48, 7));
        t = (WORD)(bits(8, 7) | bits(38, 1) << 7 | bits(37, 1) << 8);
        jd.ruder = rund(jd.roh[2], 256); jd.schub = (short)(jd.roh[3] * 1000UL / 1023);
    } else {
        for (k = 0; k < 48; k++) s ^= bits(k, 1);
        hut = bits(42, 4);
        if (!s || hut > 8) return 0;              /* ungerade Paritaet */
        jd.roh[0] = bits(9, 10); jd.roh[1] = bits(19, 10); jd.roh[2] = bits(36, 6); jd.roh[3] = bits(29, 7);
        t = bits(0, 9);
        jd.ruder = rund(jd.roh[2], 32); jd.schub = (short)(jd.roh[3] * 1000UL / 127);
    }
    jd.x = rund(jd.roh[0], 512); jd.y = rund(jd.roh[1], 512);
    jd.hut = hut; jd.tasten = (WORD)(~t & 0x1FF); jd.art = art; jd.achsen = JX_X | JX_Y | JX_RUDER | JX_SCHUB | JX_HUT;
    return 1;
}
static void erkennen(void)
{
    short i, j, l = 0; BYTE k, m = 1;
    erk = 1; art = JA_ANALOG; fehl = 0; jlen = jken = 0; jbit = 1; ruht = 0;
    if (!schnell()) return;
    i = paket(NPAK, 0, 0); pause(6);
    if (i <= 0) {                                 /* keine Daten: 3D Pro in der Analog-Nachbildung? */
        if (!umschalten()) return;
        pause(6); i = paket(NPAK, 0, 0); pause(6);
        if (i <= 0) return;
    }
    j = paket(NPAK, i, 0); m |= dreier(j);        /* Kennung */
    if (j <= 0) {                                 /* kommt beim Precision Pro mit 1 Bit je Takt vor: noch einmal */
        pause(6); i = paket(NPAK, 0, 0); m |= dreier(i);
        if (i <= 0) return;
        pause(6); j = paket(NPAK, i, 0);
    }
    jken = (WORD)(j > 0 ? j : 0);
    if (rd2_jkenn) for (i = 0; i < j; i++) rd2_jkenn[i] = rd2_jpak[i];
    for (k = 0; k < FEHLMAX && art == JA_ANALOG; k++) {
        pause(6); i = paket(NPAK, 0, 0);
        if (i <= l) continue;                     /* Takte gehen nur verloren: kuerzer als vorher zaehlt nicht */
        l = i; jlen = (WORD)i; jbit = m;
        switch (i * m) {
        case 48: art = (BYTE)(j == 14 ? JA_FFPRO : JA_PREC); break;
        case 66: jbit = 3;                        /* weiter */
        case 198: jlen = 22;                      /* Paket kommt dreimal, eines genuegt */
        case 64: art = JA_3DPRO; break;
        }
    }
}
static BYTE digital(void)                         /* jd auffrischen; 0 = seit 16 Paketen nichts Brauchbares */
{
    BYTE v; DWORD t = TaktCount();
    if (ruht && t - letzt < 2) return 1;         /* der Joystick braucht Ruhe zwischen zwei Paketen (Systemtakt 6,9 ms) */
    for (v = 0; v < 2; v++) {
        if (v) pause(6);
        if (paket((short)jlen, 0, 0) == (short)jlen && auswerten()) { rd2_jdiag[4]++; fehl = 0; letzt = TaktCount(); ruht = 1; return 1; }
        rd2_jdiag[5]++; fehl++;
    }
    letzt = TaktCount(); ruht = 1;                /* einzelne Stoerung: letzte Werte gelten weiter */
    if (fehl < FEHLMAX && jd.art) return 1;
    erk = 0; jd.art = 0; rd2_jdiag[7]++;          /* abgezogen oder in der falschen Betriebsart: beim naechsten Mal neu suchen */
    return 0;
}

/* ---- Analog ----------------------------------------------------------------------------------------------------------- */
static WORD mi[4], mn[4], mx[4]; static BYTE kal[4], gelesen, vier;

static BYTE messen(BYTE maske, WORD FAR *a)          /* a[0..3] in PIT-Schritten (0 = fehlt); Rueckgabe Tasten 0..3 */
{
    BYTE offen = maske, b, w, k; WORD t0, z = 0, g = 0;
    for (z = 0; z < 2000 && (LIES() & maske); z++) ;   /* vorige Messung abklingen lassen */
    a[0] = a[1] = a[2] = a[3] = 0;
    _disable();
    START(); t0 = pit();
    do {
        b = LIES(); z = SEIT(t0);
        if ((w = (BYTE)(offen & ~b)) != 0) {
            for (k = 0; k < 4; k++) if (w & (1 << k)) a[k] = z ? z : 1;
            offen &= b;
        }
    } while (offen && z < ZEITMAX && --g);
    _enable();
    return (BYTE)((~LIES() >> 4) & 15);
}
static void mitte(WORD k, WORD v) { mi[k] = v; mn[k] = (WORD)(v / 8); mx[k] = (WORD)(v * 2 - v / 8); kal[k] = 1; }
void rd2_jini(void)                               /* gespeicherte Kalibrierung, einmal je Programm (JOYSTICK.EXE: nach dem Speichern) */
{
    static char p[80], z[24], n[3] = "A0"; static SYSINFO si; WORD k, j, w[3]; const char *q; LPCSTR h;
    gelesen = 1; for (k = 0; k < 4; k++) kal[k] = 0;
    KernInfo(&si);
    for (k = 0, h = si.home; *h && k < 66; ) p[k++] = *h++;
    if (k && p[k - 1] != '\\') p[k++] = '\\';
    for (h = "RD2.INI"; (p[k++] = *h++) != 0; ) ;
    vier = (BYTE)(ProfileGetInt(p, "Joystick", "Vier", 0) == 1);
    for (k = 0; k < 4; k++) {
        n[1] = (char)('0' + k); ProfileGetStr(p, "Joystick", n, "", z, sizeof z);
        for (q = z, j = 0; j < 3; j++) { w[j] = 0; while (*q >= '0' && *q <= '9') w[j] = (WORD)(w[j] * 10 + *q++ - '0'); if (*q == ',') q++; }
        if (w[0] && w[0] < w[1] && w[1] < w[2] && w[2] < 8192) { mn[k] = w[0]; mi[k] = w[1]; mx[k] = w[2]; kal[k] = 1; }
    }
}
static short wert(WORD k, WORD v)                 /* -1000..1000 */
{
    long r; WORD m;
    if (!kal[k]) mitte(k, v);
    m = mi[k];
    if (v < mn[k]) mn[k] = v;
    if (v > mx[k]) mx[k] = v;
    if (v < m) r = -1000L * (long)(m - v) / (long)(m - mn[k] ? m - mn[k] : 1);
    else       r =  1000L * (long)(v - m) / (long)(mx[k] - m ? mx[k] - m : 1);
    if (r > -40 && r < 40) r = 0;                 /* tote Zone um die Mitte */
    return (short)r;
}
static JOYEX la[2];                               /* letzte Werte (analog), gelten weiter, solange ein Klang den Zeitgeber hat */
static WORD belegt(void) { SetLastError(RD_ERR_BUSY); return RD_ERR_BUSY; }
static WORD fehlt(void) { SetLastError(RD_ERR_NOTSUP); return RD_ERR_NOTSUP; }

WORD RDAPI JoyReadEx(WORD nr, JOYEX FAR *je)
{
    WORD a[4], k; BYTE t, b;
    if (nr > 1) return fehlt();
    if (klang()) {                                /* nicht messbar: letzte Lage, Tasten frisch; noch nie gemessen: belegt */
        if (erk && art != JA_ANALOG) { if (nr) return fehlt(); if (!jd.art) return belegt(); if (je) *je = jd; return 0; }
        if (!la[nr].art) return belegt();
        t = (BYTE)((~LIES() >> 4) & 15); la[nr].tasten = (WORD)(vier ? t : (t >> (nr ? 2 : 0)) & 3);
        if (je) *je = la[nr];
        return 0;
    }
    if (!erk) erkennen();
    if (art != JA_ANALOG) {
        if (nr || !digital()) return fehlt();     /* ein SideWinder belegt den ganzen Anschluss */
        if (je) *je = jd;
        return 0;
    }
    if (!gelesen) rd2_jini();
    b = (BYTE)(nr ? 2 : 0);
    t = messen((BYTE)(vier && !nr ? 15 : 3 << b), a);
    if (!a[b] || !a[b + 1] || (vier && nr)) { la[nr].art = 0; return fehlt(); }
    if (!je) return 0;
    for (k = 0; k < 4; k++) je->roh[k] = 0;
    je->art = JA_ANALOG; je->achsen = JX_X | JX_Y; je->ruder = je->schub = 0; je->hut = 0;
    je->roh[0] = a[b]; je->roh[1] = a[b + 1]; je->x = wert(b, a[b]); je->y = wert((WORD)(b + 1), a[b + 1]);
    je->tasten = (WORD)(vier ? t : (t >> b) & 3);
    if (vier) {                                   /* CH/Thrustmaster-Belegung: Ruder an B-X, Schub an B-Y */
        if (a[2]) { je->achsen |= JX_RUDER; je->roh[2] = a[2]; je->ruder = wert(2, a[2]); }
        if (a[3]) { je->achsen |= JX_SCHUB; je->roh[3] = a[3]; je->schub = (short)((wert(3, a[3]) + 1000) / 2); }
    }
    la[nr] = *je;
    return 0;
}
WORD RDAPI JoyRead(WORD nr, JOYSTATE FAR *js)
{
    JOYEX e; WORD r = JoyReadEx(nr, &e);
    if (r) return r;
    if (js) { js->x = (short)(e.x / 10); js->y = (short)(e.y / 10); js->tasten = (WORD)(e.tasten & 3); }
    return 0;
}
WORD RDAPI JoyCalibrate(WORD nr)
{
    WORD a[4], k, b = nr ? 2 : 0; 
    if (nr > 1) return fehlt();
    if (klang()) return belegt();
    if (!nr) erkennen();                          /* auch: anderer Joystick angesteckt */
    else if (!erk) erkennen();
    if (art != JA_ANALOG) return nr ? fehlt() : 0;   /* digital: kalibriert sich selbst */
    if (!gelesen) rd2_jini();
    messen((BYTE)(3 << b), a);
    if (!a[b] || !a[b + 1]) return fehlt();
    for (k = b; k < (WORD)(b + 2); k++) mitte(k, a[k]);
    return 0;
}
