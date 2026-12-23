/* RD3D.H - 3D fuer RD2/32-Programme, eine API fuer alle Karten (docs/RD3D.md, ab 23.12.2026). Umfang wie DirectX 7.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Das Programm kennt nur diese Datei und linkt RD3D.LIB. R3Open laedt den Kern (RD3D.M32) und den Treiber der eingebauten Karte
 * (*.3DT); ohne Karte zeichnet SOFT3D.3DT. Je Programm ein Bild. Farben sind ARGB (0xAARRGGBB), Matrizen wie Direct3D (Zeilenvektoren,
 * v' = v * M), Bildpunkt (0,0) oben links, seine Mitte liegt bei (0.5, 0.5). */
#ifndef RD3D_H
#define RD3D_H
#ifdef R3HOST
#include "r3host.h"
#else
#include "RD2_32.H"
#endif

typedef struct {                                  /* fertige Ecke in Bildpunkten */
    float x, y, z, rhw;                           /* z 0..1 (nah..fern), rhw = 1 / Entfernung */
    DWORD farbe, glanz;                           /* glanz: RGB wird addiert, Alpha = Nebel (255 klar, 0 ganz im Nebel) bei R3N_ECKE */
    float u0, v0, u1, v1;                         /* 0..1 = ganze Textur */
} R3TL;
typedef struct {                                  /* Ecke im Raum: der Kern rechnet Lage und Licht */
    float x, y, z, nx, ny, nz;
    DWORD farbe;
    float u0, v0, u1, v1;
} R3ECKE;
typedef struct { float m[4][4]; } R3MAT;
typedef struct { float r, g, b, a; } R3FARBE;
typedef struct { R3FARBE diffus, umgebung, glanz, eigen; float haerte; } R3MATERIAL;
typedef struct {
    WORD art;                                     /* R3L_* */
    R3FARBE diffus, umgebung, glanz;
    float x, y, z, rx, ry, rz;                    /* Ort und Richtung im Weltraum */
    float weite, a0, a1, a2;                      /* Reichweite; Abnahme 1 / (a0 + a1 d + a2 d d) */
    float innen, aussen, abfall;                  /* Kegel: halbe Winkel (Bogenmass) */
} R3LICHT;
#define R3L_AUS      0
#define R3L_RICHTUNG 1
#define R3L_PUNKT    2
#define R3L_KEGEL    3

/* R3Open */
#define R3_VOLL      1                            /* Vollbild, vorher ScreenAcquire */
#define R3_FENSTER   2                            /* ganzer Client-Bereich ab (0, 0) */
#define R3_STENCIL   0x10                         /* Wunsch: Stencil */
#define R3_AA        0x20                         /* Wunsch: Kantenglaettung */
typedef struct {
    char name[32];                                /* "3dfx Voodoo", "Software" */
    WORD w, h, bpp, chip;                         /* chip: 1 = Karte, 0 = Software */
    DWORD kann;                                   /* R3K_*, die der Treiber selbst macht */
    WORD texmax, texte;                           /* groesste Textur, Texturen je Durchgang */
} R3INFO;
/* Merkmale fuer R3Kann */
#define R3K_TEXTUR   0x00000001UL
#define R3K_GLATT    0x00000002UL                 /* bilinear */
#define R3K_MIP      0x00000004UL
#define R3K_TRILIN   0x00000008UL
#define R3K_MISCHEN  0x00000010UL                 /* nach Alpha */
#define R3K_MISCHF   0x00000020UL                 /* alle Faktoren, auch nach der Farbe im Bild */
#define R3K_ATEST    0x00000040UL
#define R3K_NEBEL    0x00000080UL                 /* je Ecke */
#define R3K_NEBELP   0x00000100UL                 /* je Bildpunkt */
#define R3K_GLANZ    0x00000200UL                 /* Glanzfarbe im selben Durchgang */
#define R3K_TEX2     0x00000400UL                 /* zwei Texturen je Durchgang */
#define R3K_STENCIL  0x00000800UL
#define R3K_AA       0x00001000UL
#define R3K_TUL      0x00002000UL                 /* Transformation und Licht im Chip */
#define R3K_CUBE     0x00004000UL
#define R3K_DOT3     0x00008000UL
#define R3K_BUMP     0x00010000UL
#define R3K_DXT      0x00020000UL
#define R3K_FENSTER  0x00040000UL
#define R3_FEHLT     0                            /* Antworten von R3Kann */
#define R3_CHIP      1
#define R3_ERSATZ    2                            /* mit dem Chip, auf einem Umweg */
#define R3_SOFTWARE  3

/* Zustaende (R3Set); Vorgabe in Klammern */
enum {
    R3Z_TIEFE, R3Z_TIEFE_SCHREIBEN, R3Z_TIEFE_VGL,                      /* (1) (1) (R3V_KLEINERGL) */
    R3Z_ATEST, R3Z_ATEST_VGL, R3Z_ATEST_WERT,                           /* (0) (R3V_GROESSER) (0) */
    R3Z_MISCHEN, R3Z_QUELLE, R3Z_ZIEL,                                  /* (0) (R3F_QALPHA) (R3F_1_QALPHA) */
    R3Z_VERLAUF, R3Z_GLANZ,                                             /* (1) Farbe je Ecke; (0) Glanzfarbe addieren */
    R3Z_NEBEL, R3Z_NEBELFARBE, R3Z_NEBEL_NAH, R3Z_NEBEL_FERN, R3Z_NEBEL_DICHTE,   /* R3N_*; nah, fern, dichte mit R3SetF */
    R3Z_WEG,                                                            /* R3W_KEINE; Rueckseiten weglassen */
    R3Z_OP0, R3Z_AOP0, R3Z_FILTER0, R3Z_RAND0,                          /* (MAL) (MAL) (R3T_GLATT) (WIEDER) */
    R3Z_OP1, R3Z_AOP1, R3Z_FILTER1, R3Z_RAND1,                          /* (AUS) (AUS) */
    R3Z_ERZEUGE1,                                                       /* 1 = u1, v1 aus der Normalen (Spiegelung, nur R3ECKE) */
    R3Z_STENCIL, R3Z_ST_VGL, R3Z_ST_WERT, R3Z_ST_MASKE, R3Z_ST_SCHREIBMASKE, R3Z_ST_FEHL, R3Z_ST_ZFEHL, R3Z_ST_GUT,
    R3Z_FARBE_SCHREIBEN,                                                /* (1) */
    R3Z_RASTER,                                                         /* (1) Streuraster bei 8, 15, 16 Bit */
    R3Z_LICHT, R3Z_UMGEBUNG, R3Z_ECKFARBE,                              /* (0) (0) (1) farbe der Ecke statt material.diffus */
    R3Z_ANZ
};
enum { R3V_NIE, R3V_KLEINER, R3V_GLEICH, R3V_KLEINERGL, R3V_GROESSER, R3V_UNGLEICH, R3V_GROESSERGL, R3V_IMMER };   /* Vergleiche: neu gegen alt */
enum { R3F_NULL, R3F_EINS, R3F_QFARBE, R3F_1_QFARBE, R3F_QALPHA, R3F_1_QALPHA, R3F_ZALPHA, R3F_1_ZALPHA, R3F_ZFARBE, R3F_1_ZFARBE, R3F_QALPHASAT };   /* Q neu, Z im Bild */
enum { R3N_AUS, R3N_ECKE, R3N_LINEAR, R3N_EXP, R3N_EXP2 };              /* Nebel: aus der Ecke oder nach Entfernung */
enum { R3W_KEINE, R3W_RECHTS, R3W_LINKS };                              /* weglassen, was im Bild rechts- bzw. linksherum laeuft */
enum { R3O_AUS, R3O_NIMM, R3O_MAL, R3O_MAL2, R3O_MAL4, R3O_PLUS, R3O_PLUSV, R3O_MINUS, R3O_MISCH, R3O_DOT3 };   /* Texturstufe; MISCH nach Texturalpha; DOT3: Normalentextur mal Richtung
    zum Licht in der Eckfarbe (128 + 127 * x, y, z im System der Textur: u, v, nach aussen). Ohne DOT3 im Chip nimmt der Kern Emboss oder rechnet die Textur vor */
#define R3T_PUNKT    0                            /* Filter */
#define R3T_GLATT    1
#define R3T_MIP      2                            /* dazu: Mip-Stufen (naechste) */
#define R3T_TRILIN   4                            /* dazu: zwischen den Stufen mischen */
enum { R3R_WIEDER, R3R_SPIEGEL, R3R_KLEMMEN };
enum { R3S_LASSEN, R3S_NULL, R3S_WERT, R3S_PLUS, R3S_MINUS, R3S_UMKEHR, R3S_PLUSU, R3S_MINUSU };   /* Stencil; U = laeuft ueber */

/* Zeichnen */
enum { R3P_PUNKTE = 1, R3P_LINIEN, R3P_LINIENZUG, R3P_DREIECKE, R3P_STREIFEN, R3P_FAECHER };
/* Texturen */
typedef struct R3TEX R3TEX;
enum { R3X_P8, R3X_565, R3X_1555, R3X_4444, R3X_8888, R3X_A8, R3X_L8, R3X_ANZ };
#define R3C_FARBE   1                             /* R3Clear */
#define R3C_TIEFE   2
#define R3C_STENCIL 4
enum { R3M_WELT, R3M_KAMERA, R3M_PROJ, R3M_ANZ };

int    R3Open(HWND fenster, WORD w, WORD h, WORD bpp, WORD art);   /* 1 = ok; Fenster: bpp 0 */
void   R3Close(void);
void   R3Info(R3INFO *i);
WORD   R3Kann(DWORD merkmal);
void   R3Clear(WORD was, DWORD farbe, float tiefe, BYTE stencil);
void   R3Flip(WORD warten);                       /* Bild zeigen */
void   R3Park(void);                              /* bei M_SCREENLOST: Monitor an die VGA-Karte zurueck (Voodoo); R3Neu holt ihn wieder */
int    R3Neu(void);                               /* nach M_SCREENBACK: Modus, Karte und Texturen neu; 0 = geht nicht */
int    R3Lesen(WORD x, WORD y, WORD w, WORD h, DWORD *argb);   /* aus dem Bild, das gerade entsteht */
void   R3Set(WORD zustand, DWORD wert);
void   R3SetF(WORD zustand, float wert);
void   R3Draw(WORD art, const R3TL *e, WORD n);   /* fertige Ecken */
void   R3DrawIndex(WORD art, const R3TL *e, WORD n, const WORD *index, WORD m);
void   R3Draw3(WORD art, const R3ECKE *e, WORD n);   /* Ecken im Raum */
void   R3Draw3Index(WORD art, const R3ECKE *e, WORD n, const WORD *index, WORD m);
R3TEX *R3TexNeu(WORD w, WORD h, WORD format, WORD mip);   /* Zweierpotenzen; mip 1 = Stufen selbst rechnen */
void   R3TexPal(R3TEX *t, const DWORD *argb256);  /* vor R3TexLaden */
void   R3TexSchluessel(R3TEX *t, DWORD rgb);      /* diese Farbe wird durchsichtig; vor R3TexLaden */
int    R3TexLaden(R3TEX *t, const void *daten, WORD zeile);   /* zeile in Bytes, 0 = dicht; 1 = ok */
int    R3TexHoehe(R3TEX *t, const BYTE *hoehe, float staerke);   /* aus einem Hoehenbild (w x h, 0..255) die Normalentextur fuer R3O_DOT3 rechnen, Vorgabe
                                                     fuer staerke 0.5. So kann der Kern auf Karten ohne DOT3 das Emboss-Verfahren nehmen */
void   R3TexWeg(R3TEX *t);
void   R3Tex(WORD stufe, R3TEX *t);               /* 0 oder 1; t = 0: keine */
void   R3Matrix(WORD welche, const R3MAT *m);
void   R3Material(const R3MATERIAL *m);
void   R3Licht(WORD nr, const R3LICHT *l);        /* 0..7; l = 0: aus */
/* Hilfen, brauchen kein offenes Bild (in RD3D.LIB) */
void   R3Eins(R3MAT *m);
void   R3Mal(R3MAT *e, const R3MAT *a, const R3MAT *b);   /* erst a, dann b */
void   R3Dreh(R3MAT *m, float x, float y, float z);       /* erst um x, dann y, dann z; Bogenmass */
void   R3Versch(R3MAT *m, float x, float y, float z);
void   R3Gross(R3MAT *m, float x, float y, float z);
void   R3Blick(R3MAT *m, float vx, float vy, float vz, float nx, float ny, float nz);   /* von, nach; oben = +y, z in das Bild */
void   R3Proj(R3MAT *m, float winkel, float seiten, float nah, float fern);   /* senkrechter Winkel, Breite / Hoehe */
#endif
