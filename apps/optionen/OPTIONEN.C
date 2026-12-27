/* OPTIONEN.C - RD > Optionen: ein Fenster fuer alle Einstellungen (24.12.2026, Karsten: "vieles ist doppelt gemoppelt"). Links sieben
 * Bereiche, rechts gleich die Einstellungen, jede nur an einer Stelle; vorher ZENTRALE.EXE (Verteiler) plus Karteikarten. Je Bereich ein
 * Dialog (11..16, 18), DM_SEITE wechselt ihn; die Werte bleiben beim Wechsel erhalten, geschrieben wird erst bei OK.
 *  1 Anzeige:   Grafik (GfxList; mit Kartentreiber dazu seine Modi aus RDHW.MOD: eine Liste fuer Karte, Aufloesung und Farben),
 *               Profil, Farben, Bildschirmschoner. [System] Grafik=, Modus=, Profil=, [Farben], [Schoner].
 *  2 Klang:     Geraet, Sound-Blaster-Einstellung, Systemklaenge, Lautstaerke (LAUT.EXE). [System] Sound=, SB=, Systemklang=.
 *  3 Eingabe:   Maus: Tempo, Doppelklick, Tasten tauschen ([Maus]), Anschluss (Schalter der RDMAUS-Zeile in CONFIG.SYS, [System] MausHW=;
 *               ohne RDMAUS-Zeile gesperrt). Tastatur: Liste aller *.KBD im RD2-Ordner; geladenes RDKEYB (INT 2Fh AD80h, "RDKB") schaltet
 *               sofort um, dazu [System] Tastatur= und die RDKEYB-Zeile in CONFIG.SYS. Fremder KEYB: gesperrt. Joystick (JOYSTICK.EXE).
 *  4 Drucker:   Art, Anschluss, Entwurf. [Drucker].
 *  5 Netzwerk:  RDNET.EXE.   6 Programme: RD2AVERW.EXE, RDSETUP.EXE.
 *  7 System:    Start nach dem Booten, Auslagern, XMS, neue Hardware suchen (HWVERW.EXE), USB suchen.
 * Klang- und Druckertreiber, die noch nicht im RD2-Ordner liegen, holt OK von der Treiberdiskette (hole).
 * Start nach dem Booten: RD2 startet als SHELL= in CONFIG.SYS (RD2SETUP). Aus: die RD-Zeile und INSTALL=-Zeilen, deren
 * Programm auch in AUTOEXEC.BAT steht, werden "REM RD2 ", die alte "REM SHELL="-Zeile gilt wieder. An: umgekehrt.
 * Aus geht nur, wenn danach eine Shell da ist (alte SHELL=-Datei oder COMMAND.COM), sonst startet der Rechner nicht.
 * Grafik gilt sofort (Karsten, 29.10.2026): nach OK startet RD2 neu (RunDos RD_DOS_NEU, andere Programme enden), die
 * alten Werte stehen in [System] GrafikAlt=/ModusAlt=/ProfilAlt=. Die Shell startet dann "OPTIONEN.EXE B": "Behalten?" mit 15 s;
 * Ja loescht GrafikAlt, Nein oder Zeit um stellt die alten Werte zurueck und startet RD2 noch einmal neu.
 * Befehlszeile: "n" = Bereich n (1..7) zuerst; "T[n] [Ordner]": Testmodus, CONFIG.SYS/AUTOEXEC.BAT/COMMAND.COM aus dem Ordner. */
#include "RD2.H"
#include "RD2DRV.H"

#define MKFP(s, o) ((BYTE FAR *)(((DWORD)(s) << 16) | (WORD)(o)))
#define ID_BER  40                                /* Bereiche; Seiten = Dialoge DLG(0..6) */
#define ID_SYM  43
#define NS      7                                 /* 17 ist "Behalten?" */
#define DLG(k)  ((WORD)((k) < 6 ? 11 + (k) : 18))
#define CMAX    8192
static HINST hi; static BYTE test, seite; static char ord[64], cs[80], home[66], ini[80];
static HMEM hm; static char FAR *ein, FAR *aus, FAR *ae; static WORD nein; static BYTE csneu, zugross;
static SYSINFO si;

/* Werte aller Karten (0 = erste Auswahl), *0 = Stand beim Oeffnen */
static GFXINFO gl[16]; static WORD gn; static BYTE gsel, gsel0, prof, prof0;
static KMODE km[16]; static struct { BYTE g, m; } gz[32]; static WORD gzn;   /* Zeile der Grafikliste -> Eintrag in gl, Modus in km + 1 (0 = keiner) */
static char kname[10], quelle[66];
static BYTE snd, snd0, sb, sb0, sysk; static char sbeig[16];
static BYTE tempo, dk, tausch, mw0, mhw, mhw0, rdm; static DWORD letzt;
static BYTE tast, tast0, kbart; static BYTE FAR *kbm;    /* kbart 0 kein Treiber, 1 RDKEYB, 2 fremd */
static BYTE sart, szeit, szeit0, start, start0, xms, xms0;
static BYTE drv, drv0, dport, dent; static const char *const drvw[] = { "EPSON9", "ESCP24", "PCL" };
static BYTE swap, swap0; static WORD swmax, swmax0, swfrei, swfrei0;
static const WORD swkb[] = { 0, 64, 128, 256, 512, 1024, 4096, 16384 };

static const char *const sndw[] = { "SPEAKER", "ADLIB", "SB", "COVOX" };   /* Minimum PC-Lautsprecher, altes AUS -> SPEAKER */
static const char *const sbw[] = { "A220 I5 D1", "A220 I7 D1", "A240 I5 D1", "A240 I7 D1", "A220 I10 D1" };
static const char *const sbt[] = { "220h, IRQ 5, DMA 1", "220h, IRQ 7, DMA 1", "240h, IRQ 5, DMA 1", "240h, IRQ 7, DMA 1", "220h, IRQ 10, DMA 1" };
static const char *const mschalter[] = { "", "/S1", "/S2", "/S3", "/S4", "/M1", "/M2", "/P", "/B", "/I1", "/I2" };
static const char *const mhww[] = { "", "SERIELL:COM1", "SERIELL:COM2", "SERIELL:COM3", "SERIELL:COM4", "MSYS:COM1", "MSYS:COM2",
                                    "PS2", "BUS:23C", "INPORT:23C", "INPORT:238" };
#define NM 11
static const short dz[3] = { 300, 500, 700 };
static const short zt[6] = { 0, 60, 120, 300, 600, 900 };
static const short xw[5] = { 0, 64, 128, 256, 512 };
static const char *const xt[] = { 0, "64 KB", "128 KB", "256 KB", "512 KB" };

static WORD slen(LPCSTR s) { WORD n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, LPCSTR s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void scat(char *d, LPCSTR s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, (WORD)(n - l)); }
static BYTE gr(BYTE c) { return (BYTE)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static BYTE gleich(LPCSTR a, LPCSTR b) { while (*a && gr(*a) == gr(*b)) a++, b++; return *a == *b; }
static void zahl(char *p, short v) { char r[6]; short n = 0; do r[n++] = (char)('0' + v % 10); while (v /= 10); while (n) *p++ = r[--n]; *p = 0; }
static BYTE inif;                                 /* RD2.INI liess sich nicht aendern (voll, Schreibschutz) */
static WORD pset(LPCSTR f, LPCSTR sec, LPCSTR k, LPCSTR v) { WORD e = ProfileSetStr(f, sec, k, v); if (e) inif = 1; return e; }
static WORD setze(LPCSTR sec, LPCSTR k, short v) { char t[8]; zahl(t, v); return pset(ini, sec, k, t); }
static void en(HWND d, WORD id, BYTE an) { EnableWindow(DlgItem(d, id), an); }
static HWND it(HWND d, WORD id) { return DlgItem(d, id); }
static void ladd(HWND d, WORD id, LPCSTR s) { SendMessage(it(d, id), L_ADD, 0, (DWORD)s); }
static void lsel(HWND d, WORD id, WORD i) { SendMessage(it(d, id), L_SETSEL, i, 0); }
static BYTE lget(HWND d, WORD id) { WORD i = (WORD)SendMessage(it(d, id), L_GETSEL, 0, 0); return (BYTE)(i == 0xFFFF ? 0 : i); }
static void sadd(HWND d, WORD id, WORD t) { ladd(d, id, StrGet(hi, t)); }   /* die Liste kopiert den Text */

/* ---- CONFIG.SYS ---------------------------------------------------------------------------------- */
static BYTE beginnt(const char FAR *a, LPCSTR k) { while (*k) if (gr(*a++) != (BYTE)*k++) return 0; return 1; }
static const char FAR *suche(const char FAR *a, WORD n, LPCSTR k)   /* k gross, in a[0..n) ohne Gross/Klein */
{
    WORD i, l = slen(k);
    for (i = 0; i + l <= n; i++) { WORD j = 0; while (j < l && gr(a[i + j]) == (BYTE)k[j]) j++; if (j == l) return a + i; }
    return 0;
}
static BYTE gibts(LPCSTR p) { short f = FileOpen(p, FO_READ); if (f < 0) return 0; FileClose(f); return 1; }   /* <RD2>\NAME auch in den Unterordnern */
static WORD lesen(LPCSTR n, char FAR *b)
{
    short f; WORD r = 0;
    zugross = 0;                                  /* unlesbar oder zu gross: nie zurueckschreiben */
    if ((f = FileOpen(n, FO_READ)) >= 0) { r = FileRead(f, b, CMAX - 1); if (LastError() || r == CMAX - 1) zugross = 1; FileClose(f); }
    else if (LastError() != RD_ERR_NOTFOUND) zugross = 1;
    b[r] = 0; return r;
}
static const char FAR *sp(const char FAR *a) { while (*a == ' ' || *a == '\t') a++; return a; }
static BYTE shellz(const char FAR *a) { a = sp(a); return beginnt(a, "SHELL") && (*sp(a + 5) == '='); }
static WORD zlen(const char FAR *a) { WORD n = 0; while (a[n] && a[n] != '\n') n++; return n; }
static BYTE rdz(const char FAR *a) { return suche(a, zlen(a), "RD2.EXE") || suche(a, zlen(a), "RD.EXE"); }
#define ZEILEN(a) for (a = ein; *a; a += zlen(a) + (a[zlen(a)] != 0))
static BYTE an(void)                              /* aktive SHELL=-Zeile mit RD2.EXE? */
{
    const char FAR *a;
    ZEILEN(a) if (shellz(a) && rdz(a)) return 1;
    return 0;
}
static const char FAR *instz(LPCSTR prog)         /* aktive INSTALL=-Zeile mit prog (gross) */
{
    const char FAR *a;
    ZEILEN(a) if (beginnt(sp(a), "INSTALL") && suche(a, zlen(a), prog)) return a;
    return 0;
}
static BYTE inae(const char FAR *a)               /* INSTALL=-Programm steht auch in AUTOEXEC.BAT */
{
    char n[13]; WORD i = 0; const char FAR *e, FAR *s;
    a = sp(sp(a) + 7); if (*a == '=') a = sp(a + 1);
    for (e = a; *e && *e != ' ' && *e != '\r' && *e != '\n'; e++) ;
    for (s = e; s > a && s[-1] != '\\' && s[-1] != ':'; s--) ;
    while (s < e && *s != '.' && i < 8) n[i++] = (char)gr(*s++);
    n[i] = 0;
    if (i) for (a = ae; *a; a += zlen(a) + (a[zlen(a)] != 0)) if (!beginnt(sp(a), "REM") && suche(a, zlen(a), n)) return 1;
    return 0;
}
static WORD put(WORD o, const char FAR *s, WORD n) { while (n--) { if (o >= CMAX - 1) { zugross = 1; break; } aus[o++] = *s++; } return o; }
static void zurueck(WORD o)                       /* aus -> ein (naechste Aenderung baut darauf auf) */
{
    WORD i; if (zugross) { csneu = 1; return; }
    for (i = 0; i < o; i++) ein[i] = aus[i];
    ein[o] = 0; nein = o; csneu = 1;
}
/* Schalter der INSTALL=-Zeile von prog ersetzen: alles hinter "prog" bis Zeilenende wird " neu" (neu "" = nichts) */
static void schalter(LPCSTR prog, LPCSTR neu)
{
    const char FAR *z = instz(prog), FAR *p; WORD o, l;
    if (!z) return;
    p = suche(z, zlen(z), prog) + slen(prog);
    o = put(0, ein, (WORD)(p - ein));
    if (*neu) { o = put(o, " ", 1); o = put(o, neu, slen(neu)); }
    l = zlen(z); if (l && z[l - 1] == '\r') l--;
    o = put(o, z + l, slen(z + l));
    zurueck(o);
}
/* Start nach dem Booten. Rueckgabe 0 ok, 2 keine Shell fuer "aus" */
static WORD schalten(BYTE soll)
{
    const char FAR *a; WORD o = 0, l, alt = 0; BYTE neu = 0; char p[80];
    for (a = ein; *a; a += l + (a[l] != 0)) {
        l = zlen(a);
        if (soll) {
            if (beginnt(sp(a), "REM RD2 ")) { a = sp(a) + 8; l = zlen(a); if (shellz(a)) neu = 1; }
            else if (shellz(a) && !rdz(a)) o = put(o, "REM ", 4);
            else if (shellz(a)) neu = 1;
        } else {
            if ((shellz(a) && rdz(a)) || (beginnt(sp(a), "INSTALL") && inae(a))) o = put(o, "REM RD2 ", 8);
            else if (!alt && beginnt(sp(a), "REM ") && shellz(sp(a) + 4) && !rdz(a)) {   /* alte Shell wieder */
                WORD i = 0; const char FAR *q = sp(sp(a) + 4); q = sp(sp(q + 5) + 1);
                while (q[i] && q[i] != ' ' && q[i] != '\r' && q[i] != '\n' && i < sizeof p - 1) { p[i] = q[i]; i++; }
                p[i] = 0;
                if (gibts(p)) { a = sp(a) + 4; l = zlen(a); alt = 1; }
            }
        }
        o = put(o, a, l); if (a[l]) o = put(o, "\n", 1);
    }
    if (soll && !neu) {                           /* keine RD-Zeile mehr da: neu anlegen wie RD2SETUP */
        if (o && aus[o - 1] != '\n') o = put(o, "\r\n", 2);
        o = put(o, "SHELL=", 6); o = put(o, home, slen(home)); o = put(o, "RD2.EXE /P ", 11);
        o = put(o, home, slen(home)); o = put(o, "SHELL.EXE\r\n", 11);
    }
    if (!soll && !alt) { scpy(p, ord, sizeof p); scat(p, "COMMAND.COM", sizeof p); if (!gibts(p)) return 2; }
    zurueck(o);
    return 0;
}

/* ---- RDKEYB (INT 2Fh AX=AD80h: AL=FFh, BX=0100h, ES:DI -> "RDKB", danach Belegung 0 US / 1 DE) ---- */
typedef struct { WORD ax, bx, di, es; } KB;
extern void kb2f(KB *k);
#pragma aux kb2f = "push si" "mov ax,0AD80h" "xor bx,bx" "xor di,di" "mov es,di" "int 2Fh" "pop si" \
                   "mov [si],ax" "mov [si+2],bx" "mov [si+4],di" "mov [si+6],es" parm [si] modify [ax bx cx dx di es];
static char kbn[13];                              /* Dateiname des Eintrags "wahl" aus kbliste */
static BYTE kbliste(HWND d, BYTE wahl, LPCSTR such) /* *.KBD im RD2-Ordner: d -> Klartextnamen in die Liste; such -> Index */
{                                                 /* dieser Belegung (0xFF = keine); sonst Anzahl (31.10.) */
    FINDDATA f; char p[96]; BYTE n = 0, r = 0xFF; WORD i, k;
    for (i = 0; i < 2; i++)                       /* eigene direkt im RD2-Ordner, die mitgelieferten in SYSTEM */
    if (HomePath(i, "*.KBD", p, sizeof p) && FileFindFirst(p, 0, &f) == 0) do {
        char b[26]; short h;
        if (i && HomePath(0, f.name, p, sizeof p) && FileAttr(p, 0, 0) != 0xFFFF) continue;   /* gleicher Name direkt im RD2-Ordner geht vor */
        if (d) {
            scpy(p, home, sizeof p); scat(p, f.name, sizeof p); b[6] = 0;
            if ((h = FileOpen(p, FO_READ)) != -1) { if (FileRead(h, b, 26) != 26 || b[5] != 2) b[6] = 0; b[25] = 0; FileClose(h); }
            ladd(d, 161, b[6] ? b + 6 : f.name);
        }
        if (n == wahl) scpy(kbn, f.name, sizeof kbn);
        if (such) { scpy(p, f.name, sizeof p); for (k = 0; p[k] && p[k] != '.'; k++) ; p[k] = 0; if (gleich(p, such)) r = n; }
        n++;
    } while (n < 40 && FileFindNext(&f) == 0);
    return such ? r : n;
}
static BYTE kbsetz(LPCSTR p)                      /* laufendes RDKEYB auf Belegungsdatei p umschalten */
{
    char b[205]; short f; WORD n, i;
    if ((f = FileOpen(p, FO_READ)) == -1) return 0;
    n = FileRead(f, b, sizeof b); FileClose(f);
    if (n != 204 || b[0] != 'R' || b[4] != 'D' || b[5] != 2) return 0;
    _asm cli;
    for (i = 0; i < 178; i++) kbm[18 + i] = b[26 + i];   /* yz liegt 22 Bytes hinter "RDKB" */
    *kbm = 1;
    _asm sti;
    return 1;
}
static void tastatur(void)
{
    KB k; char w[10];
    kb2f(&k); kbart = 0; kbm = 0;
    if ((k.ax & 0xFF) == 0xFF) {
        BYTE FAR *p = MKFP(k.es, k.di);
        kbart = 2;
        if (k.bx == 0x0100 && k.es && p[0] == 'R' && p[1] == 'D' && p[2] == 'K' && p[3] == 'B') { kbart = 1; kbm = p + 4; }
    }
    ProfileGetStr(ini, "System", "Tastatur", "DE", w, sizeof w);
    if (kbm && !*kbm) scpy(w, "US", sizeof w);   /* "RDKEYB US": Tabelle aus */
    tast = kbliste(0, 0xFF, w); if (tast == 0xFF) tast = 0;
}

/* Modi des Kartentreibers ([System] Karte=) aus RDHW.MOD */
static WORD karte(void)
{
    char n[14]; HMOD h; WORD k = 0, i;
    ProfileGetStr(ini, "System", "Karte", "", n, sizeof n);
    if (n[0] && (h = ModLoad("?RDHW.MOD")) != 0) { k = ((HWMODI)ModProc(h, 4))(n, km, 16); ModFree(h); }
    for (i = 0; i < 9 && n[i] && n[i] != '.'; i++) kname[i] = n[i];
    kname[i] = 0; return k;
}
static void modname(char *p, const KMODE *m) { zahl(p, (short)m->w); scat(p, "x", 16); zahl(p + slen(p), (short)m->h); scat(p, "x", 16); zahl(p + slen(p), (short)m->bpp); }
static void gzeile(BYTE g, WORD m) { if (gzn < 32) { gz[gzn].g = g; gz[gzn++].m = (BYTE)m; } }

/* ---- Werte laden ---------------------------------------------------------------------------------- */
static BYTE cgaf, deskf, farb0;                   /* [Farben] CGA= (Vordergrund Modus 6), Schreibtisch= (Farbmodi), 29./30.10.2026 */
static void laden(void)
{
    char w[20]; WORD i; short v; const char FAR *z;
    gn = GfxList(gl, 16); gsel = 0;
    for (i = 1; i < gn; i++) {                    /* 30.10.: nach Aufloesung (Pixel), dann Farben, jeweils absteigend */
        GFXINFO t = gl[i]; WORD j = i;
        while (j && ((DWORD)gl[j - 1].w * gl[j - 1].h < (DWORD)t.w * t.h || ((DWORD)gl[j - 1].w * gl[j - 1].h == (DWORD)t.w * t.h && gl[j - 1].farben < t.farben))) { gl[j] = gl[j - 1]; j--; }
        gl[j] = t;
    }
    gzn = 0;
    { char mo[16], t[16]; WORD k, n, hoch = 0; ProfileGetStr(ini, "System", "Modus", "", mo, sizeof mo);
      for (i = 0; i < gn; i++) if (gl[i].h > hoch) hoch = gl[i].h;
      for (i = 0; i < gn; i++) {
        BYTE w1 = (BYTE)(gl[i].flags & GI_GEWAEHLT);
        if (gl[i].typ == GFX_KARTE && (n = karte()) != 0) {   /* statt "Karte" jeder Modus der Karte */
            if (w1) gsel = (BYTE)(gzn + 1);
            for (k = 0; k < n; k++) { modname(t, &km[k]); if (w1 && gleich(t, mo)) gsel = (BYTE)(gzn + 1); gzeile((BYTE)i, k + 1); }
        } else if (hoch < 480 || gl[i].h >= 480 || w1) { if (w1) gsel = (BYTE)(gzn + 1); gzeile((BYTE)i, 0); }   /* CGA, EGA nur, wo es nichts Besseres gibt */
      } }
    ProfileGetStr(ini, "System", "Profil", "AUTO", w, sizeof w);
    prof = (BYTE)((w[0] | 0x20) == 's' ? 1 : (w[0] | 0x20) == 'k' ? 2 : 0);
    ProfileGetStr(ini, "System", "Sound", "SPEAKER", w, sizeof w);
    for (snd = 0; snd < 4 && !gleich(w, sndw[snd]); snd++) ;
    if (snd == 4) snd = 0;
    ProfileGetStr(ini, "System", "SB", "A220 I5 D1", sbeig, sizeof sbeig);
    for (sb = 0; sb < 5 && !gleich(sbeig, sbw[sb]); sb++) ;
    sysk = (BYTE)(ProfileGetInt(ini, "System", "Systemklang", 1) != 0);
    v = ProfileGetInt(ini, "Maus", "Tempo", 3); tempo = (BYTE)(v < 1 || v > 5 ? 2 : v - 1);
    v = ProfileGetInt(ini, "Maus", "Doppelklick", 500); dk = (BYTE)(v < 400 ? 0 : v < 600 ? 1 : 2);
    tausch = (BYTE)(ProfileGetInt(ini, "Maus", "Tasten", 0) != 0);
    rdm = 0; mhw = 0;
    if ((z = instz("RDMAUS.COM")) != 0) {         /* Schalter der RDMAUS-Zeile */
        const char FAR *p = suche(z, zlen(z), "RDMAUS.COM") + 10; WORD k;
        rdm = 1; p = sp(p);
        for (k = 1; k < NM; k++) { WORD j = 0; const char *s = mschalter[k]; while (s[j] && gr(p[j]) == (BYTE)s[j]) j++; if (!s[j] && (p[j] <= ' ')) { mhw = (BYTE)k; break; } }
    }
    tastatur();
    { char w2[10]; ProfileGetStr(ini, "Drucker", "Treiber", "EPSON9", w2, sizeof w2);
      for (drv = 0; drv < 3 && !gleich(w2, drvw[drv]); drv++) ; if (drv == 3) drv = 0; }
    v = ProfileGetInt(ini, "Drucker", "Port", 1); dport = (BYTE)(v == 1 ? 0 : v == 2 ? 1 : 2);
    dent = (BYTE)(ProfileGetInt(ini, "Drucker", "Entwurf", 0) != 0);
    sart = (BYTE)ProfileGetInt(ini, "Schoner", "Art", 0); if (sart > 2) sart = 0;
    v = ProfileGetInt(ini, "Schoner", "Zeit", 300);
    for (szeit = 5; szeit > 0 && zt[szeit] > v; szeit--) ;
    start = an();
    v = ProfileGetInt(ini, "System", "XMS", 256);
    for (xms = 4; xms > 0 && xw[xms] > v; xms--) ;
    swap = swap0 = (BYTE)(ProfileGetInt(ini, "System", "Auslagern", 1) != 0);
    v = ProfileGetInt(ini, "System", "SwapMaxKB", 0); swmax = swmax0 = v < 0 ? 0 : (WORD)v;
    v = ProfileGetInt(ini, "System", "SwapReserveKB", 64); swfrei = swfrei0 = v < 0 ? 64 : (WORD)v;
    cgaf = (BYTE)(ProfileGetInt(ini, "Farben", "CGA", 15) & 15); deskf = (BYTE)(ProfileGetInt(ini, "Farben", "Schreibtisch", 3) & 15); farb0 = (BYTE)(cgaf | deskf << 4);
    mw0 = (BYTE)(tempo | dk << 3 | tausch << 5); gsel0 = gsel; prof0 = prof; snd0 = snd; drv0 = drv; sb0 = sb; mhw0 = mhw; tast0 = tast; szeit0 = szeit; start0 = start; xms0 = xms;
}

/* ---- Karten fuellen und lesen --------------------------------------------------------------------- */
static void klang_en(HWND d) { en(d, 127, (BYTE)(lget(d, 121) == 2)); }
static void cga_en(HWND d) { HDC c = GetDC(d); WORD fw = (WORD)GetCaps(c, CAPS_FARBEN); BYTE i = lget(d, 101); ReleaseDC(d, c); en(d, 107, (BYTE)(i ? gl[gz[i - 1].g].farben == 2 : fw == 2)); }   /* Farbe von Modus 6 */
static void swap_en(HWND d) { BYTE an = (BYTE)DlgChecked(d, 211); en(d, 212, an); en(d, 213, an); }
static WORD swindex(WORD v) { WORD i; for (i = 0; i < 8 && swkb[i] != v; i++) ; return i; }
static void swliste(HWND d, WORD id, WORD v, WORD nulltext)
{
    WORD i; char t[12];
    ladd(d, id, StrGet(hi, nulltext));
    for (i = 1; i < 8; i++) { zahl(t, (short)swkb[i]); ladd(d, id, t); }
    i = swindex(v); if (i == 8) { zahl(t, (short)v); ladd(d, id, t); }
    lsel(d, id, i);
}
static const char *const pexe[] = { "RDNET.EXE", "RD2AVERW.EXE", "RDSETUP.EXE", 0, "HWVERW.EXE", "RDUSB.EXE", 0, "LAUT.EXE", "JOYSTICK.EXE", "SCHONER.EXE" };   /* Knopf 230 + n */
#define ID_PRG 230
static WORD farbtext(WORD bpp) { return (WORD)(bpp == 8 ? 104 : bpp == 15 ? 105 : bpp == 16 ? 106 : 107); }
WORD u2f(void);                                   /* RDUSB.SYS geladen? AL = FFh */
#pragma aux u2f = "push bp" "push si" "push di" "push es" "mov ax,0D500h" "xor bx,bx" "xor cx,cx" "xor dx,dx" "int 2Fh" "pop es" "pop di" "pop si" "pop bp" value [ax] modify [bx cx dx];
static void fuellen(HWND d)
{
    WORD i; char t[80];
    for (i = 0; i < 10; i++) if (it(d, (WORD)(ID_PRG + i))) {   /* was es hier nicht gibt, steht nicht da */
        scpy(t, home, sizeof t); scat(t, pexe[i], sizeof t);
        if (!gibts(t) || (i == 5 && (u2f() & 0xFF) != 0xFF)) { ShowWindow(it(d, (WORD)(ID_PRG + i)), SW_HIDE); if (it(d, (WORD)(240 + i))) ShowWindow(it(d, (WORD)(240 + i)), SW_HIDE); }
    }
    switch (seite) {
    case 0:
        sadd(d, 101, 7);
        for (i = 0; i < gzn; i++) {               /* "VGA 640x480, 16 Farben", "S3 1024x768, 65.536 Farben" */
            GFXINFO *g = &gl[gz[i].g]; KMODE *k = gz[i].m ? &km[gz[i].m - 1] : 0;
            scpy(t, k ? kname : g->name, sizeof t); scat(t, " ", sizeof t); zahl(t + slen(t), (short)(k ? k->w : g->w));
            scat(t, "x", sizeof t); zahl(t + slen(t), (short)(k ? k->h : g->h));
            if (k || g->farben >= 0x7FFF) scat(t, StrGet(hi, farbtext(k ? k->bpp : 16)), sizeof t);
            else if (g->farben == 2) scat(t, StrGet(hi, 67), sizeof t);
            else { scat(t, ", ", sizeof t); zahl(t + slen(t), (short)g->farben); scat(t, StrGet(hi, 66), sizeof t); }
            ladd(d, 101, t);
        }
        lsel(d, 101, gsel);
        sadd(d, 102, 7); sadd(d, 102, 100); sadd(d, 102, 101); lsel(d, 102, prof);
        if (si.grafik) DlgSetText(d, 106, StrGet(hi, 18));
        for (i = 0; i < 16; i++) { sadd(d, 107, (WORD)(50 + i)); sadd(d, 108, (WORD)(50 + i)); }
        lsel(d, 107, cgaf); lsel(d, 108, deskf); cga_en(d);
        for (i = 0; i < 3; i++) sadd(d, 181, (WORD)(95 + i));
        lsel(d, 181, sart);
        sadd(d, 184, 31); sadd(d, 184, 98);
        for (i = 2; i < 6; i++) { zahl(t, (short)(zt[i] / 60)); scat(t, StrGet(hi, 99), sizeof t); ladd(d, 184, t); }
        lsel(d, 184, szeit);
        break;
    case 1:
        sadd(d, 121, 102); ladd(d, 121, "AdLib"); ladd(d, 121, "Sound Blaster"); sadd(d, 121, 103); lsel(d, 121, snd);
        DlgCheck(d, 126, sysk);
        for (i = 0; i < 5; i++) ladd(d, 127, sbt[i]);
        if (sb == 5) ladd(d, 127, sbeig);
        lsel(d, 127, sb); klang_en(d);
        break;
    case 2:
        sadd(d, 141, 90); for (i = 2; i < 5; i++) { zahl(t, (short)i); ladd(d, 141, t); } sadd(d, 141, 91); lsel(d, 141, tempo);
        for (i = 0; i < 3; i++) sadd(d, 146, (WORD)(92 + i));
        lsel(d, 146, dk); DlgCheck(d, 149, tausch);
        if (rdm) for (i = 0; i < NM; i++) sadd(d, 153, (WORD)(20 + i));
        else sadd(d, 153, 16);
        lsel(d, 153, rdm ? mhw : 0); en(d, 153, rdm);
        i = kbliste(d, 0xFF, 0); lsel(d, 161, tast);
        if (kbart == 2 || !i) en(d, 161, 0);
        DlgSetText(d, 165, StrGet(hi, (WORD)(kbart == 1 ? 11 : kbart == 2 ? 12 : 15)));   /* eine Zeile genuegt */
        break;
    case 3:
        for (i = 0; i < 3; i++) sadd(d, 221, (WORD)(72 + i));
        ladd(d, 222, "LPT1"); ladd(d, 222, "LPT2"); sadd(d, 222, 75);
        lsel(d, 221, drv); lsel(d, 222, dport); DlgCheck(d, 223, dent);
        break;
    case 6:
        DlgCheck(d, 201, start); sadd(d, 207, 31);
        for (i = 1; i < 5; i++) ladd(d, 207, xt[i]);
        lsel(d, 207, xms); DlgCheck(d, 211, swap);
        swliste(d, 212, swmax, 70); swliste(d, 213, swfrei, 31); swap_en(d);
        break;
    }
}
static void holen(HWND d)
{
    switch (seite) {
    case 0: gsel = lget(d, 101); prof = lget(d, 102); cgaf = lget(d, 107); deskf = lget(d, 108); sart = lget(d, 181); szeit = lget(d, 184); break;
    case 1: snd = lget(d, 121); sysk = (BYTE)DlgChecked(d, 126); sb = lget(d, 127); break;
    case 2: tempo = lget(d, 141); dk = lget(d, 146); tausch = (BYTE)DlgChecked(d, 149); if (rdm) mhw = lget(d, 153); if (kbart != 2) tast = lget(d, 161); break;
    case 3: drv = lget(d, 221); dport = lget(d, 222); dent = (BYTE)DlgChecked(d, 223); break;
    case 6: { BYTE m = lget(d, 212), f = lget(d, 213);
        start = (BYTE)DlgChecked(d, 201); xms = lget(d, 207);
        swap = (BYTE)DlgChecked(d, 211); if (m < 8) swmax = swkb[m]; if (f < 8) swfrei = swkb[f]; break; }
    }
}
/* Treiber nach RD2\TREIBER holen, wenn er fehlt: aus der Quelle der Hardwaresuche. 0 = abgebrochen */
static BYTE hole(HWND d, LPCSTR name)
{
    char q[80], z[80]; WORD n, e; HMOD m; HWHOLEN h;
    scpy(z, home, sizeof z); scat(z, name, sizeof z); scat(z, ".DRV", sizeof z);
    if (gibts(z)) return 1;
    ProfileGetStr(ini, "Hardware", "Quelle", "A:\\TREIBER", quelle, sizeof quelle);
    for (;;) {
        scpy(q, quelle, sizeof q); if (slen(q) && q[slen(q) - 1] != '\\') scat(q, "\\", sizeof q);
        scat(q, name, sizeof q); scat(q, ".DRV", sizeof q);
        if (gibts(q)) break;
        if (MsgBox(d, StrGet(hi, 76), StrGet(hi, 1), MB_OKCANCEL | MB_INFO) != ID_OK) return 0;
        _asm { mov ah, 0Dh
               int 21h }                          /* neue Diskette: DOS-Puffer verwerfen */
    }
    for (n = slen(q); n && q[n - 1] != '\\'; n--) ;
    q[n] = 0; scpy(z, name, sizeof z); scat(z, ".DRV", sizeof z);
    e = 1; if ((m = ModLoad("RDHW.MOD")) != 0) { h = (HWHOLEN)ModProc(m, 6); e = h ? h(q, z) : RD_ERR_VERSION; ModFree(m); }   /* prueft gegen TREIBER.LST */
    if (e) MsgBox(d, StrGet(hi, 77), StrGet(hi, 1), MB_OK | MB_WARN);
    if (test) DbgHex("OPTIONEN: Treiber geholt, Fehler", e);
    return (BYTE)!e;
}

/* ---- Speichern: 0 ok, sonst Text-Nr. der Warnung ------------------------------------------------- */
static BYTE neurd, neupc, gneu, rest = 15;
static WORD speichern(void)
{
    char t[8]; WORD e;
    neurd = neupc = gneu = 0; csneu = inif = 0; ProfileSave();   /* fremde Fehler von vorher zaehlen nicht */
    if ((gsel != gsel0 || prof != prof0) && !test &&   /* Grafik geaendert: Hinweis auf den Neustart, Abbrechen verwirft sie (30.10.2026) */
        MsgBox(GetActive(), StrGet(hi, 40), StrGet(hi, 1), MB_OKCANCEL | MB_INFO) != ID_OK) { gsel = gsel0; prof = prof0; }
    if (gsel != gsel0 || prof != prof0) {         /* alte Werte fuer "Behalten?" merken */
        char a[16];
        ProfileGetStr(ini, "System", "Grafik", "AUTO", a, sizeof a); pset(ini, "System", "GrafikAlt", a);
        ProfileGetStr(ini, "System", "Profil", "AUTO", a, sizeof a); pset(ini, "System", "ProfilAlt", a);
        ProfileGetStr(ini, "System", "Modus", "", a, sizeof a); pset(ini, "System", "ModusAlt", a);
        if (gsel && gz[gsel - 1].m) { modname(a, &km[gz[gsel - 1].m - 1]); pset(ini, "System", "Modus", a); if (gsel != gsel0) prof = 2; }   /* Kartentreiber: Farbe */
        GfxSelect(gsel ? gl[gz[gsel - 1].g].typ : 0); gneu = 1;
        pset(ini, "System", "Profil", prof == 1 ? "SCHNELL" : prof == 2 ? "KOMFORT" : "AUTO");
    }
    if ((BYTE)(cgaf | deskf << 4) != farb0) { setze("Farben", "CGA", cgaf); setze("Farben", "Schreibtisch", deskf); neurd = 1; }   /* gilt nach dem Neustart von RD2 */
    pset(ini, "System", "Sound", sndw[snd]);
    if (sb < 5) pset(ini, "System", "SB", sbw[sb]);
    if (snd != snd0 || sb != sb0) neurd = 1;
    pset(ini, "System", "Systemklang", sysk ? "1" : "0");
    setze("Maus", "Tempo", (short)(tempo + 1)); setze("Maus", "Doppelklick", dz[dk]); setze("Maus", "Tasten", tausch);
    if ((BYTE)(tempo | dk << 3 | tausch << 5) != mw0) neurd = 1;   /* Tempo, Doppelklick, Tasten liest RD2 beim Start */
    if (rdm && mhw != mhw0) {
        schalter("RDMAUS.COM", mschalter[mhw]);
        if (mhw) pset(ini, "System", "MausHW", mhww[mhw]);
        neupc = 1;
    }
    if (kbart != 2 && kbliste(0, tast, 0) > tast) {   /* Belegung: RDKEYB.COM <RD2>\PC10.KBD */
        char a[96]; WORD i; const char FAR *z = instz("RDKEYB.COM");   /* echter Pfad: DOS sucht nicht in SYSTEM */
        if (!HomePath(1, kbn, a, sizeof a) || FileAttr(a, 0, 0) == 0xFFFF) HomePath(0, kbn, a, sizeof a);
        for (i = 0; a[i]; i++) a[i] = (char)gr(a[i]);   /* gross fuer suche (DOS-Pfad bleibt gleich) */
        i = z && !suche(z, zlen(z), a);           /* CONFIG.SYS passt nicht (z. B. "RDKEYB.COM DE" der Installation): auch ohne Aenderung richten */
        if (i) schalter("RDKEYB.COM", a);
        if ((i || tast != tast0) && (!kbm || !kbsetz(a))) neupc = 1;
        for (i = 0; kbn[i] && kbn[i] != '.'; i++) ; kbn[i] = 0;
        pset(ini, "System", "Tastatur", kbn);
    }
    t[0] = (char)('0' + sart); t[1] = 0; pset(ini, "Schoner", "Art", t);
    setze("Schoner", "Zeit", zt[szeit]); if (szeit != szeit0) neurd = 1;
    pset(ini, "Drucker", "Treiber", drvw[drv < 3 ? drv : 0]);
    t[0] = (char)(dport == 0 ? '1' : dport == 1 ? '2' : '0'); t[1] = 0; pset(ini, "Drucker", "Port", t);
    pset(ini, "Drucker", "Entwurf", dent ? "1" : "0");
    if (xms != xms0) { setze("System", "XMS", xw[xms]); neurd = 1; }
    if (swap != swap0 || swmax != swmax0 || swfrei != swfrei0) {
        if (setze("System", "SwapMaxKB", (short)swmax) || setze("System", "SwapReserveKB", (short)swfrei) ||
            pset(ini, "System", "Auslagern", swap ? "1" : "0")) return 71;
        neurd = 1;
    }
    if (zugross && start != start0) { start = start0; return 79; }
    if (start != start0 && (e = schalten(start)) != 0) { start = start0; return 3; }
    if (csneu) {
        if (test) { WORD i = 0, j; char p[80]; while (i < nein) { for (j = 0; i < nein && ein[i] != '\n' && j < 78; i++) if (ein[i] != '\r') p[j++] = ein[i];
                    p[j] = 0; i++; DbgPrint(p); } }   /* neue CONFIG.SYS Zeile fuer Zeile */
        if (zugross) return 79;                   /* nie gekuerzt zurueckschreiben */
        if (FileSaveSafe(cs, ein, nein)) return 2;
        start0 = start;
    }
    if (ProfileSave()) inif = 1;                  /* erst hier zeigt sich ein Schreibfehler */
    return inif ? 78 : 0;
}
static void starte(HWND d, LPCSTR n, LPCSTR a)    /* Programm aus dem RD2-Verzeichnis */
{
    char p[80]; scpy(p, home, sizeof p); scat(p, n, sizeof p);
    if (!gibts(p)) { MsgBox(d, StrGet(hi, 17), StrGet(hi, 1), MB_OK | MB_WARN); return; }
    TaskExec(p, a, SW_SHOW);
}
static DWORD RDCALLBACK sproc(HWND w, WORD msg, WORD p1, DWORD p2)   /* Symbol des Bereichs, unter der Liste */
{
    PAINT ps; HDC d; RECT r;
    if (msg != M_PAINT) return DefWindowProc(w, msg, p1, p2);
    d = BeginPaint(w, &ps); GetClientRect(w, &r); SetBrush(d, C_WHITE, PAT_SOLID); FillRect(d, &r);
    IconDraw(d, 0, 0, hi, (WORD)(2 + seite)); EndPaint(w, &ps); return 0;
}
static void zeige(HWND d)                         /* Bereich seite in den stehenden Dialog */
{
    SendMessage(d, DM_SEITE, DLG(seite), 0); InvalidateRect(it(d, ID_SYM + 100), 0, FALSE); fuellen(d);
    if (test) { char t[24]; scpy(t, "OPTIONEN: Karte ", sizeof t); t[16] = (char)('1' + seite); t[17] = 0; DbgPrint(t); }
}
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    WORD e;
    if (msg == M_INITDIALOG) {
        HWND h = it(d, ID_SYM); RECT r; POINT o; HDC c = GetDC(d); short hoch = (short)(GetCaps(c, CAPS_H) > 200 ? 32 : 16); ReleaseDC(d, c);
        for (e = 0; e < NS; e++) sadd(d, ID_BER, (WORD)(110 + e));
        lsel(d, ID_BER, seite); GetWindowRect(h, &r); o.x = r.l; o.y = r.t; ScreenToClient(d, &o);
        CreateWindow("RdOptSym", "", WS_CHILD | WS_VISIBLE, o.x, o.y, 32, hoch, d, ID_SYM + 100, hi);
        zeige(d); return FALSE;
    }
    if (msg != M_COMMAND) return FALSE;
    if (p1 == ID_BER) {
        static const WORD erst[NS] = { 101, 121, 153, 221, 230, 231, 201 };
        e = lget(d, ID_BER); if (e != seite) { holen(d); seite = (BYTE)e; zeige(d); }
        if (HIWORD(p2) == N_ENTER || HIWORD(p2) == N_DBLCLK) SetFocus(it(d, erst[seite]));
        return TRUE;
    }
    if (p1 >= ID_PRG && p1 < ID_PRG + 10) {
        if (p1 == ID_PRG + 9) { char t[2]; t[0] = (char)('0' + lget(d, 181)); t[1] = 0; pset(ini, "Schoner", "Art", t); }   /* Vorschau: Art gilt sofort */
        starte(d, pexe[p1 - ID_PRG], p1 == ID_PRG + 9 ? "S" : p1 == ID_PRG + 7 ? "200" : ""); return TRUE;
    }
    if (p1 == ID_OK) {
        holen(d);
        if ((snd != snd0 && snd && !hole(d, sndw[snd])) || (drv != drv0 && !hole(d, drvw[drv < 3 ? drv : 0]))) return TRUE;
        e = speichern();
        if (test) DbgHex("OPTIONEN: gespeichert, Fehler", e);
        if (e) { MsgBox(d, StrGet(hi, e), StrGet(hi, 1), MB_OK | MB_WARN); if (seite == 6) DlgCheck(d, 201, start); return TRUE; }
        if (!test && !gneu) {
            char m[200]; scpy(m, StrGet(hi, 4), sizeof m);
            if (neurd) scat(m, StrGet(hi, 5), sizeof m);
            if (neupc) scat(m, StrGet(hi, 6), sizeof m);
            MsgBox(d, m, StrGet(hi, 1), MB_OK | MB_INFO);
        }
        DialogEnd(d, ID_OK); return TRUE;
    }
    if (p1 == 101) { cga_en(d); return FALSE; }
    if (p1 == 121) { klang_en(d); return FALSE; }
    if (p1 == 150) {                              /* Doppelklick-Test mit der gewaehlten Zeit */
        DWORD n = TickCount(), g = (DWORD)dz[lget(d, 146)];
        DlgSetText(d, 151, StrGet(hi, (WORD)(letzt && n - letzt < g ? 8 : 9)));
        letzt = letzt && n - letzt < g ? 0 : n;
        return TRUE;
    }
    if (p1 == 211) { swap_en(d); return TRUE; }
    (void)p2;
    return FALSE;
}
/* "B": nach dem Neustart mit neuer Grafik (die Shell startet es, solange [System] GrafikAlt= gesetzt ist) */
static void zaehler(HWND d)
{
    char m[80]; scpy(m, StrGet(hi, 42), sizeof m); zahl(m + slen(m), rest); scat(m, StrGet(hi, 43), sizeof m); DlgSetText(d, 172, m);
}
static BOOL RDCALLBACK bproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    (void)p2;
    if (msg == M_INITDIALOG) { zaehler(d); TimerSet(d, 1, 1000); if (test) DbgPrint("OPTIONEN: Behalten?"); return FALSE; }
    if (msg == M_TIMER) { if (!--rest) DialogEnd(d, ID_NO); else zaehler(d); return TRUE; }
    if (msg == M_COMMAND && (p1 == ID_YES || p1 == ID_NO)) { DialogEnd(d, (short)p1); return TRUE; }
    return FALSE;
}
static void neustart(void) { if (test) DbgPrint("OPTIONEN: RD2 startet neu"); RunDos("", "", RD_DOS_NEU); }
static void behalten(void)
{
    char a[16];
    if (DialogRun(hi, 17, 0, bproc, 0) == ID_YES) { pset(ini, "System", "GrafikAlt", ""); if (test) DbgPrint("OPTIONEN: Grafik behalten"); return; }
    ProfileGetStr(ini, "System", "GrafikAlt", "AUTO", a, sizeof a); pset(ini, "System", "Grafik", a);
    ProfileGetStr(ini, "System", "ProfilAlt", "AUTO", a, sizeof a); pset(ini, "System", "Profil", a);
    ProfileGetStr(ini, "System", "ModusAlt", "", a, sizeof a); if (a[0]) pset(ini, "System", "Modus", a);
    pset(ini, "System", "GrafikAlt", "");
    if (test) DbgPrint("OPTIONEN: alte Grafik");
    neustart();
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    (void)show; hi = inst;
    KernInfo(&si); scpy(home, si.home, sizeof home); if (slen(home) && home[slen(home) - 1] != '\\') scat(home, "\\", sizeof home);
    scpy(ini, home, sizeof ini); scat(ini, "RD2.INI", sizeof ini);   /* im RD2-Verzeichnis wie RD2SETUP */
    ord[0] = (char)('@' + (si.bootlw ? si.bootlw : 3)); ord[1] = ':'; ord[2] = '\\'; ord[3] = 0;
    if (cmd && cmd[0] == 'B') { test = (BYTE)(cmd[1] == 'T'); behalten(); return 0; }
    if (cmd && *cmd >= '1' && *cmd <= '0' + NS) seite = (BYTE)(*cmd - '1');   /* Bereich zuerst */
    if (cmd && cmd[0] == 'T') {
        test = 1; cmd++;
        if (*cmd >= '1' && *cmd <= '0' + NS) seite = (BYTE)(*cmd++ - '1');
        while (*cmd == ' ') cmd++;
        if (*cmd) scpy(ord, cmd, sizeof ord);
    }
    if (!(hm = MemAlloc(3L * CMAX, MEM_MOVABLE)) || !(ein = (char FAR *)MemLock(hm))) return 1;
    aus = ein + CMAX; ae = aus + CMAX;
    scpy(cs, ord, sizeof cs); scat(cs, "AUTOEXEC.BAT", sizeof cs); lesen(cs, ae);
    scpy(cs, ord, sizeof cs); scat(cs, "CONFIG.SYS", sizeof cs); nein = lesen(cs, ein);
    laden();
    if (test) DbgPrint(start ? "OPTIONEN: bereit, Start an" : "OPTIONEN: bereit, Start aus");
    { WNDCLASS wc; wc.name = "RdOptSym"; wc.proc = sproc; wc.stil = 0; wc.daten = 0; wc.inst = hi; wc.symbol = 0; wc.hinter = RD_NOBG; RegisterClass(&wc); }
    DialogRun(inst, 20, 0, dproc, 0);
    MemUnlock(hm); MemFree(hm);
    if (gneu) neustart();                          /* neue Grafik gilt sofort (beim OK bestaetigt): RD2 neu starten, danach "Behalten?" */
    return 0;
}
