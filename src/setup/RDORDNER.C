/* RDORDNER.C - RDORDNER.MOD: eine vorhandene flache Installation in die Unterordner bringen (24.12.2026, src/setup/ORDNER.H).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * INSTALL hat die neuen Dateien schon in die Unterordner kopiert und die alten daneben geloescht, ausser denen, die DOS beim Start
 * laedt. Hier: Pfade in CONFIG.SYS, AUTOEXEC.BAT (auch FDCONFIG.SYS, FDAUTO.BAT) und PROGRAMM.LST anpassen (Sicherung *.RDB), dann
 * die alten Startdateien loeschen. Zeigt noch eine Zeile auf eine alte Datei oder liess sich eine Datei nicht aendern, bleibt die
 * Startdatei liegen und bekommt die neue Fassung: Der Rechner startet auf jeden Fall wie vorher.
 * Zuletzt wandern uebrige Treiber (*.DRV, *.3DT) nach TREIBER. Alles andere bleibt, wo es ist.
 * Modul Nr. 1: WORD Umbau(LPCSTR ziel), ziel endet mit '\'; Rueckgabe = Zahl der verschobenen oder geloeschten alten Dateien. */
#include <string.h>
/* Modul: SS != DS, nahe Zeiger nur auf static */
#include "RD2.H"
#include "ORDNER.H"

#define MAXT 12288                                /* groesste Datei, die geaendert wird */
static char ziel[66], p1[96], p2[96], nm[14]; static char FAR *ein, FAR *aus; static BYTE offen; static WORD anz;
static WORD lz; static char lw;                   /* lw: Laufwerk der Datei in Arbeit */
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static char *kop(char *d, const char *s) { while ((*d = *s++) != 0) d++; return d; }
static BYTE da(const char *p) { return (BYTE)(FileAttr(p, 0, 0) != 0xFFFF); }
static char *flach(const char *n) { kop(kop(p1, ziel), n); return p1; }
static char *neu(const char *n) { kop(kop(kop(p2, ziel), od_n[od_nr(n)]), n); return p2; }
static BYTE weg(const char *p) { FileAttr(p, 0, 1); if (FileDelete(p)) return 0; anz++; return 1; }
static BYTE namz(char c) { return (BYTE)(c > ' ' && !strchr("\\/:=,;\"<>|+[]", c)); }

static WORD lesen(const char *n)                  /* nach ein, 0 = fehlt oder leer, 0xFFFF = zu gross oder Lesefehler */
{
    short f; WORD k;
    if (!da(n)) return LastError() == RD_ERR_NOTFOUND ? 0 : 0xFFFF;
    if ((f = FileOpen(n, FO_READ)) < 0) return 0xFFFF;
    k = FileRead(f, ein, MAXT);
    if (LastError()) k = 0xFFFF;
    FileClose(f);
    return k >= MAXT ? 0xFFFF : k;
}
/* Steht bei ein + i der RD2-Ordner (C:\RD2\ oder \RD2\)? Laenge oder 0 */
static WORD pfad(WORD i, WORD n)
{
    WORD a = ein[i] == '\\' ? 2 : 0, k;
    if (a && lw != ziel[0]) return 0;             /* \RD2\ ohne Laufwerk meint eine andere Installation */
    if (i && (namz(ein[i - 1]) || ein[i - 1] == ':')) return 0;
    for (k = a; k < lz; k++) if (i + k - a >= n || gr(ein[i + k - a]) != ziel[k]) return 0;
    return lz - a;
}
static BYTE sicher(const char *n, WORD l)         /* CONFIG.SYS -> CONFIG.RDB */
{
    char *q; short f; BYTE ok;
    q = strrchr(kop(p1, n) - strlen(n), '.'); if (!q) return 0;
    kop(q, ".RDB");
    if ((f = FileCreate(p1, 0)) < 0) return 0;
    ok = (BYTE)(FileWrite(f, ein, l) == l); if (FileClose(f)) ok = 0;
    return ok;
}
/* Pfade in einer Textdatei anpassen. 0 = geht nicht (Datei unveraendert) */
static BYTE datei(const char *n, BYTE dos)
{
    WORD l = lesen(n), i, o = 0, k, a; BYTE anders = 0; const char *u;
    if (!l) return 1;
    if (l == 0xFFFF) return 0;
    lw = gr(n[0]);
    for (i = 0; i < l; ) {
        if ((a = pfad(i, l)) != 0) {
            for (k = 0; k < 13 && i + a + k < l && namz(ein[i + a + k]); k++) nm[k] = gr(ein[i + a + k]);
            nm[k] = 0;
            if (k && k < 13 && ein[i + a + k] != '\\' && od_nr(nm) && da(neu(nm))) {
                u = od_n[od_nr(nm)]; if (o + a + 8 >= MAXT) return 0;
                while (a--) aus[o++] = ein[i++];
                while (*u) aus[o++] = *u++;
                anders = 1; continue;
            }
        }
        if (o + 1 >= MAXT) return 0;
        aus[o++] = ein[i++];
    }
    if (!anders) return 1;
    if (dos && !sicher(n, l)) return 0;
    k = FileAttr(n, 0, 0); FileAttr(n, 0, 1);     /* schreibgeschuetzte CONFIG.SYS */
    a = FileSaveSafe(n, aus, o);
    if (k & 7) FileAttr(n, k & 7, 1);
    DbgPrint(a ? "RDORDNER: Fehler" : "RDORDNER: angepasst"); DbgPrint(n);
    return (BYTE)!a;
}
/* Nennt der Text die Startdatei noch an einer anderen Stelle als im neuen Ordner? */
static BYTE genannt(const char *name, WORD l)
{
    static char b[14]; const char *u = od_n[od_nr(name)]; WORD i, k, lu = strlen(u);
    kop(b, name); k = (WORD)(strchr(b, '.') - b); if (k > 2) b[k] = 0;   /* RDMAUS statt RDMAUS.COM; DE.KBD ganz */
    for (i = 0; i < l; i++) {
        for (k = 0; b[k] && i + k < l && gr(ein[i + k]) == b[k]; k++) ;
        if (b[k] || (i && namz(ein[i - 1]))) continue;
        if (i >= lu) { for (k = 0; k < lu && gr(ein[i - lu + k]) == u[k]; k++) ; if (k == lu) continue; }
        return 1;
    }
    return 0;
}
static const char *const df[4] = { "?:\\CONFIG.SYS", "?:\\FDCONFIG.SYS", "?:\\AUTOEXEC.BAT", "?:\\FDAUTO.BAT" };
static char dn[20];
static BYTE dosdatei(WORD i)                      /* Startdatei i (0..7): C: und das Laufwerk von RD2; 0 = gibt es nicht */
{
    kop(dn, df[i & 3]); dn[0] = i < 4 ? 'C' : ziel[0];
    return (BYTE)((i < 4 || ziel[0] != 'C') && da(dn));
}
static BYTE kopie(const char *von, const char *nach)
{
    short a, b; WORD n; BYTE ok = 1;
    if ((a = FileOpen(von, FO_READ)) < 0) return 0;
    if ((b = FileCreate(nach, 0)) < 0) { FileClose(a); return 0; }
    for (;;) { SetLastError(0); n = FileRead(a, aus, MAXT); if (LastError()) ok = 0; if (!n || !ok) break; if (FileWrite(b, aus, n) != n) { ok = 0; break; } }
    FileClose(a); if (FileClose(b)) ok = 0;
    return ok;
}
static void startdatei(void)                      /* nm liegt direkt im RD2-Ordner und im neuen Ordner */
{
    WORD i, l; BYTE bleibt = offen;
    for (i = 0; i < 8 && !bleibt; i++) if (dosdatei(i)) { l = lesen(dn); if (l == 0xFFFF || genannt(nm, l)) bleibt = 1; }
    flach(nm); neu(nm);
    if (!bleibt) { weg(p1); return; }
    DbgPrint("RDORDNER: bleibt"); DbgPrint(nm);
    { static char t[96]; WORD at;                 /* erst neben die alte schreiben: nie eine halbe Startdatei */
      if (FileBeside(p1, t)) return;
      if (!kopie(p2, t)) { FileDelete(t); return; }
      at = FileAttr(p1, 0, 0); FileAttr(p1, 0, 1);
      if (FileReplace(t, p1)) { DbgPrint("RDORDNER: Fehler"); FileAttr(p1, at & 7, 1); FileDelete(t); } }
}
/* alle Dateien mit dem Muster direkt im RD2-Ordner: erst die Namen sammeln, dann aendern */
static void muster(const char *m, BYTE start)
{
    static FINDDATA f; static char l[64][13]; WORD k = 0, i;
    kop(kop(p1, ziel), m);
    if (!FileFindFirst(p1, FA_RDONLY, &f)) do kop(l[k++], f.name); while (k < 64 && !FileFindNext(&f));
    for (i = 0; i < k; i++) {
        kop(nm, l[i]);
        if (start) { if (od_start(nm) && od_nr(nm) && da(neu(nm))) startdatei(); }
        else if (od_nr(nm) == 2) {
            flach(nm);
            if (da(neu(nm))) weg(p1); else { FileAttr(p1, 0, 1); if (!FileRename(p1, p2)) anz++; }
        }
    }
}
static WORD RDEXPORT k_umbau(LPCSTR z)
{
    static const char *const s[4] = { "*.COM", "*.SYS", "*.KBD", "CWSDPMI.EXE" }; HMEM h; WORD i;
    for (lz = 0; lz < 64 && z[lz]; lz++) ziel[lz] = gr(z[lz]);
    ziel[lz] = 0; anz = 0; offen = 0;
    if (!(h = MemAlloc(2UL * MAXT, MEM_MOVABLE)) || !(ein = (char FAR *)MemLock(h))) { if (h) MemFree(h); return 0; }
    aus = ein + MAXT;
    { static const char *const w[3] = { "RD2.STA", "RD.EXE", "ZENTRALE.EXE" };   /* alter Fensterzustand, alter Kern (bis 12.11.2026), altes Optionen-Fenster (bis 24.12.2026) */
      for (i = 0; i < 3; i++) FileDelete(flach(w[i])); }
    for (i = 0; i < 8; i++) if (dosdatei(i) && !datei(dn, 1)) offen = 1;
    { static char t[96]; kop(kop(t, ziel), "PROGRAMM.LST"); datei(t, 0); }   /* geht es nicht: Der Kern findet <RD2>\NAME auch so */
    for (i = 0; i < 4; i++) muster(s[i], 1);
    muster("*.DRV", 0); muster("*.3DT", 0);
    MemUnlock(h); MemFree(h);
    DbgHex("RDORDNER: alte Dateien", anz);
    return anz;
}
static struct { WORD n; FARPROC f[1]; } ext = { 1, { (FARPROC)k_umbau } };
void FAR * RDAPI RdModInit(void) { return &ext; }
