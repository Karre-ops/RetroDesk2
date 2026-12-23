/* RD3DDRV.H - Schnittstelle zwischen dem Kern (RD3D.M32) und den 3D-Treibern (*.3DT), docs/RD3D.md.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Ein Treiber ist ein 32-Bit-Modul mit dem Export R3Treiber: const R3TREIBER *R3Treiber(void). Er bekommt nur fertige, abgeschnittene
 * Dreiecke in Bildpunkten und zeichnet sie. In den Tabellen steht nie float als Wert: Mit und ohne 387 (-fpi87, -fpc) uebergibt Watcom
 * ihn verschieden, und Programm, Kern und Treiber duerfen verschieden uebersetzt sein. Alles andere (Licht, Abschneiden, Ersatzwege, Texturverwaltung) macht der Kern. */
#ifndef RD3DDRV_H
#define RD3DDRV_H
#include "RD3D.H"
struct R3TEX {
    WORD w, h, stufen, format;                    /* stufen: 1 = keine Mip-Stufen */
    BYTE lw, lh, loch, neu;                       /* Zweierlogarithmen; loch: hat durchsichtige Punkte; neu: Daten geaendert */
    DWORD schluessel, pal[256]; BYTE hatschl;
    DWORD *bild[12];                              /* ARGB je Stufe (Kern), Stufe 0 ganz gross */
    DWORD bytes, zuletzt;                         /* Groesse aller Stufen; Zaehler fuer die Verdraengung */
    void *drv; DWORD platz;                       /* gehoert dem Treiber; platz: 0 = nicht in der Karte */
    R3TEX *vor, *nach;
    R3TEX *emb[2]; float staerke; BYTE *hoch;     /* aus R3TexHoehe: Hoehen; Hoehe und Umkehrung als graue Texturen, erst bei Bedarf */
};
typedef struct { HWND fenster; WORD w, h, bpp, art; } R3BILD;   /* der Treiber traegt w, h, bpp ein, wie sie wirklich sind */
typedef struct {
    DWORD w[R3Z_ANZ];                             /* Werte wie bei R3Set; NEBEL_NAH, FERN, DICHTE als float-Bits */
    R3TEX *tex[2];                                /* 0 = Stufe aus */
} R3ZUST;
typedef struct {
    WORD groesse, fassung;                        /* 0x0200 */
    char name[32];
    DWORD kann;                                   /* R3K_*: nur, was geprueft ist */
    WORD texmax, texseite, texte, ungefaehr;      /* groesste Textur, groesstes Seitenverhaeltnis, Texturen je Durchgang; ungefaehr 1: Addieren wird angenaehert */
    WORD rang, frei1;                             /* sind mehrere Karten da, gewinnt der hoechste Rang: ViRGE 10, Voodoo 50 */
    int  (*finden)(void);                         /* 1 = Karte da; verstellt nichts */
    int  (*open)(R3BILD *b);                      /* 1 = ok, Selbsttest bestanden */
    void (*close)(void);
    void (*clear)(WORD was, DWORD farbe, DWORD tiefe, BYTE stencil);   /* tiefe: 0..0xFFFFFFFF */
    int  (*zustand)(const R3ZUST *z);             /* 0 = kann diese Verbindung nicht (der Kern vereinfacht) */
    int  (*texladen)(R3TEX *t);                   /* alle Stufen in die Karte; 0 = kein Platz (der Kern verdraengt) */
    void (*texweg)(R3TEX *t);
    void (*dreiecke)(const R3TL *e, const WORD *index, WORD n);   /* n Dreiecke, 3 n Nummern */
    void (*flip)(WORD warten);
    int  (*lesen)(WORD x, WORD y, WORD w, WORD h, DWORD *argb);
    int  (*tot)(void);                            /* 1 = Chip antwortet nicht mehr, 2 = Bildspeicher war fort: der Kern laedt alles neu */
    int  (*neu)(void);                            /* nach fremdem Moduswechsel; Texturen laedt der Kern neu */
    void (*park)(void);                           /* 0 = nichts zu tun; Alt+Tab: Monitor abgeben, neu() holt ihn wieder */
    void *frei[7];
} R3TREIBER;
#define R3K_SCHL 0x80000000UL                      /* intern: Farbschluessel aus R3TEX.hatschl ohne Hilfe; sonst Alpha-Test oder Mischen */
#define R3FASSUNG 0x0200
/* Was die Bibliothek dem Kern gibt: Module laden geht nur aus dem Programm (RD32PRG.C) */
typedef struct { WORD groesse, fassung; void *(*laden)(const char *); void *(*proc)(void *, const char *); void (*weg)(void *); } R3LADER;
/* Tabelle des Kerns, Reihenfolge fest; neue Funktionen hinten */
typedef struct {
    WORD groesse, fassung;
    int  (*open)(HWND, WORD, WORD, WORD, WORD); void (*close)(void); void (*info)(R3INFO *); WORD (*kann)(DWORD);
    void (*clear)(WORD, DWORD, DWORD, BYTE); void (*flip)(WORD); int (*neu)(void); int (*lesen)(WORD, WORD, WORD, WORD, DWORD *);
    void (*set)(WORD, DWORD); void (*draw)(WORD, const R3TL *, WORD, const WORD *, WORD); void (*draw3)(WORD, const R3ECKE *, WORD, const WORD *, WORD);
    R3TEX *(*texneu)(WORD, WORD, WORD, WORD); void (*texpal)(R3TEX *, const DWORD *); void (*texschl)(R3TEX *, DWORD);
    int  (*texladen)(R3TEX *, const void *, WORD); void (*texweg)(R3TEX *); void (*tex)(WORD, R3TEX *);
    void (*matrix)(WORD, const R3MAT *); void (*material)(const R3MATERIAL *); void (*licht)(WORD, const R3LICHT *);
    int  (*texhoehe)(R3TEX *, const BYTE *, const float *); void (*park)(void);
} R3TAB;
const R3TAB *R3Kern(const R3LADER *l);            /* Export von RD3D.M32 */
const R3TREIBER *R3Treiber(void);                 /* Export jedes Treibers */
#endif
