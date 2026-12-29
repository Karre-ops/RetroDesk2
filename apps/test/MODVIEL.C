/* MODVIEL.C - Test (test/modplatz.sh): wie viele Module nimmt der Kern neben denen auf, die schon geladen sind?
 * M01.MOD bis M30.MOD sind Kopien von TESTMOD.MOD. Alle rufen, alles freigeben, noch einmal; zuletzt bei vollem Speicher. */
#include "RD2.H"
typedef WORD (RDAPI *QFN)(WORD);
static HMOD m[30]; static HMEM h[180];
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static char n[] = "M00.MOD"; WORD k, i, j = 0, r, e, falsch = 0; QFN q; (void)inst; (void)cmd; (void)show;
    for (r = 0; r < 3; r++) {
        if (r == 2) { for (j = 0; j < 150 && (h[j] = MemAlloc(8192, 0)) != 0; j++) ; while (j < 180 && (h[j] = MemAlloc(256, 0)) != 0) j++; }
        for (k = 0; k < 30; k++) { n[1] = (char)('0' + (k + 1) / 10); n[2] = (char)('0' + (k + 1) % 10); if (!(m[k] = ModLoad(n))) break; }
        e = k < 30 ? LastError() : 0;
        for (i = 0; i < k; i++) if (!(q = (QFN)ModProc(m[i], 1)) || q(i + 3) != (i + 3) * (i + 3)) falsch++;
        DbgHex(r == 2 ? "MODVIEL: Speicher voll" : r ? "MODVIEL: noch einmal" : "MODVIEL: geladen", k); DbgHex(r == 2 ? "MODVIEL: Fehler dabei" : "MODVIEL: Fehler", e);
        while (k) ModFree(m[--k]);
    }
    while (j) MemFree(h[--j]);
    DbgHex("MODVIEL: falsche Ergebnisse", falsch); return 0;
}
