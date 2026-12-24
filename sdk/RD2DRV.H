/* RD2DRV.H - Treiber-Schnittstellen RetroDesk 2 (API 1.0)
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 *
 * Ein Treiber (.DRV) ist ein Modul wie jedes andere (siehe SPEC.md 2/3).
 * Der Kern ruft nach dem Laden Exportnummer 1 auf; sie liefert einen
 * FAR-Zeiger auf eine der Tabellen unten. Die Tabelle beginnt immer mit
 * DRVHEAD. Neue Felder kommen nur hinten dazu (groesse zeigt die Laenge).
 *
 * Treiber kennen kein Clipping, keine Fenster und keine Farbumrechnung:
 * das macht RDGDI. Ein Grafiktreiber muss deshalb nur Grundfunktionen
 * liefern; alles mit NULL wird von RDGDI aus den Grundfunktionen nachgebaut.
 */
#ifndef RD2DRV_H
#define RD2DRV_H
#include "RD2.H"

#define DRV_GFX 1
#define DRV_SND 2
#define DRV_PRN 3
#define DRV_IN  4                                 /* Maus, Tastatur, Joystick */
#define DRV_NET 5                                 /* Paketzugang (Packet-Treiber) */

#pragma pack(push, 1)
typedef struct {
    char  sig[4];                                 /* "RDRV" */
    WORD  typ;                                    /* DRV_* */
    WORD  version;                                /* Treiber-Schnittstelle, 0x0100 */
    WORD  groesse;                                /* sizeof der ganzen Tabelle */
    char  name[16];                               /* "CGA 640x200" */
    WORD  (RDAPI *init)(WORD param);              /* 0 = ok, sonst RD_ERR_* */
    void  (RDAPI *done)(void);
} DRVHEAD;

/* ---- Grafik ------------------------------------------------------------ */
typedef struct {
    WORD w, h, bpp, farben;                       /* 640, 200, 1, 2 */
    WORD aspx, aspy;                              /* Pixelseitenverhaeltnis */
    WORD zeilenbytes;                             /* fuer Bitmaps im Geraeteformat */
    WORD flags;                                   /* GD_* */
} GFXMODE;

#define GD_PALETTE 0x0001                         /* Farbtabelle aenderbar */
#define GD_LINEAR  0x0002                         /* Bildspeicher am Stueck (Modus P, VESA) */
#define GD_HWCURSOR 0x0004                        /* Zeiger zeichnet der Maustreiber */
#define GD_KOPIE8  0x0008                         /* copy geht in Farbe, wenn Quelle und Ziel gleich im Byte liegen ((sx ^ dx) & 7 = 0) (18.12.2026) */
#define GD_KOPIE1  0x0010                         /* copy geht in Farbe bei jeder Lage; ohne beides kopiert RDGDI bunt nicht Schirm auf Schirm */

typedef struct {
    DRVHEAD h;
    WORD  (RDAPI *modes)(GFXMODE FAR *m, WORD max);           /* moegliche Modi */
    WORD  (RDAPI *setmode)(WORD nr);                          /* Grafik an */
    void  (RDAPI *textmode)(void);                            /* zurueck in den Textmodus */
    /* Pflicht: */
    void  (RDAPI *span)(short y, short x0, short x1, WORD farbe, const BYTE FAR *muster8, WORD rop);
    void  (RDAPI *pixel)(short x, short y, WORD farbe, WORD rop);
    WORD  (RDAPI *getpixel)(short x, short y);
    void  (RDAPI *put)(short x, short y, short w, short h, const BYTE FAR *src, WORD srcbytes, WORD srcbpp, WORD rop, WORD fg, WORD bg);
    void  (RDAPI *get)(short x, short y, short w, short h, BYTE FAR *dst, WORD dstbytes);
    /* Optional (NULL = RDGDI baut es nach): */
    void  (RDAPI *vline)(short x, short y0, short y1, WORD farbe, WORD rop);
    void  (RDAPI *line)(short x0, short y0, short x1, short y1, WORD farbe, WORD rop);
    void  (RDAPI *copy)(short sx, short sy, short w, short h, short dx, short dy); /* Schirm -> Schirm (Rollen) */
    /* glyphs: n Zeichen je 8 Pixel breit ab x,y, Zeichen i = h Bytes am Stueck ab seg:offs[i].
       rop ROP_MASK (nur gesetzte Bits in fg), ROP_XOR (gesetzte Bits umkehren) oder
       ROP_COPY (deckend: fg auf bg, nur bei x nicht durch 8 teilbar). Liegt ganz im Schirm. */
    void  (RDAPI *glyphs)(short x, short y, const WORD FAR *offs, WORD seg, WORD h, WORD n, WORD fg, WORD bg, WORD rop);
    void  (RDAPI *palette)(WORD first, WORD n, const COLOR FAR *c);
    void  (RDAPI *cursor)(short x, short y, const BYTE FAR *maske_bild); /* NULL bei GD_HWCURSOR */
    void  (RDAPI *cursorhide)(BOOL aus);          /* 1 = ausblenden, 2 = nur waehrend darunter gezeichnet wird (Zeiger im Chip: nichts tun), 22.12.2026 */
    void  (RDAPI *vsync)(void);
    /* ab 22.10.2026 Pflicht fuer Schirmtreiber (RDGDI prueft h.groesse, cursor, box):
       box = ganzes Rechteck x0..x1, y0..y1 (inklusive) in einem Aufruf, Zeilen in Assembler.
       cursor/cursorhide: Zeiger zeichnet der Treiber selbst (mb = 32 Bytes UND, 32 Bytes XOR) */
    void  (RDAPI *box)(short x0, short y0, short x1, short y1, WORD farbe, const BYTE FAR *muster8, WORD rop);
} GFXDRV;
/* Treiber mit mehr als 1 Bit (ab 27.10.2026): GFXDRV und dahinter RGB -> naechster Index und zurueck
   (RDGDI rechnet damit Stift, Pinsel, Text, GetPixel und ColorNearest um). h.groesse = sizeof(GFXDRVF). */
typedef struct {
    GFXDRV g;
    WORD  (RDAPI *farbe)(COLOR c);
    COLOR (RDAPI *rgb)(WORD index);
} GFXDRVF;
/* Hintergrund roh retten (ab 30.10.2026, optional, h.groesse = sizeof(GFXDRVR)): Bildspeicher unveraendert
   kopieren (Ebenen bzw. Schirmbytes), nur fuer Menue-Hintergruende (BmpCreate mit BMP_ROH), nie bemalt.
   rohgr: Bytes je Zeile fuer w Punkte ab x. rohget: Rechteck ganz (liegt im Schirm). rohput: Teil qx..qx+qw-1
   eines bei x0 mit Breite w0 geretteten Blocks an dieselbe Stelle zurueck; z = Anfang der Zeile qy. */
typedef struct {
    GFXDRVF f;
    WORD  (RDAPI *rohgr)(short x, short w);
    void  (RDAPI *rohget)(short x, short y, short w, short h, BYTE FAR *z, WORD bpr);
    void  (RDAPI *rohput)(short qx, short qy, short qw, short qh, const BYTE FAR *z, WORD bpr, short x0, short w0);
    /* Farbiges Symbol mit Maske (30.10.2026): nur Punkte mit gesetztem Maskenbit schreiben. s = Zeile 0 ab dem
       ersten Punkt (unten: erster Punkt im unteren Halbbyte, nur 4 Bit), m = Maskenzeile 0, erstes Bit mbit (0 = Bit 7).
       Darf 0 sein (dann setzt RDGDIX die Punkte ueber BitBlt ein). */
    void  (RDAPI *symput)(short x, short y, short w, short h, const BYTE FAR *s, WORD sbpr, WORD unten, const BYTE FAR *m, WORD mbpr, WORD mbit);
} GFXDRVR;
/* Ablage im unsichtbaren Bildspeicher (01.11.2026, optional, h.groesse = sizeof(GFXDRVV)): vrneu reserviert Platz
   fuer einen rohen Block w x h und liefert eine Nummer 1..255 (0 = kein Platz, dann RAM wie bisher). BmpCreate
   setzt dann bpr = 0x8000 | Nummer; rohget/rohput erkennen das und kopieren ueber die Latches. vrfrei gibt frei. */
typedef struct {
    GFXDRVR r;
    WORD  (RDAPI *vrneu)(short w, short h);
    void  (RDAPI *vrfrei)(WORD n);
} GFXDRVV;

/* ---- Kartentreiber (Treiberfassung 2, 21.12.2026, docs/TREIBER2.md) ---------------------
 * Wird nicht von RDGDI geladen, sondern von RDFB.MOD (Software-Weg). RDFB macht alles, was der Chip
 * nicht kann (Eintrag 0 oder Kennzeichen KF_* fehlt). Koordinaten unter dem Bild (y >= h) sind Ablage. */
#define DRV_KARTE 6
typedef struct {
    char  chip[24];                               /* "S3 Trio64V+", "Bochs VBE" */
    DWORD speicher;                               /* Bildspeicher in Bytes */
    DWORD fbphys, mmiophys;                       /* physische Adressen (0 = keine) */
    WORD  pcihst, pcigeraet;                      /* PCI-Kennung (0 = kein PCI) */
    char  bios[40];                               /* Text aus dem Karten-BIOS */
    WORD  flags;                                  /* KI_* */
} KARTEINFO;
#define KI_UNGEPRUEFT 0x0001                      /* Chipweg fuer diese Karte noch nicht geprueft: RDFB nutzt ihn nur mit Beschleunigung=2 */
typedef struct {
    WORD  w, h, bpp;                              /* bpp 8, 16 oder 32 */
    WORD  zeile;                                  /* Bytes je Zeile im Bildspeicher */
    BYTE  rpos, rbit, gpos, gbit, bpos, bbit;     /* Lage der Farbanteile (8 Bit: alles 0) */
    WORD  nr;                                     /* Modusnummer des Treibers */
} KMODE;
/* rop: ROP_COPY, ROP_XOR, ROP_OR, ROP_AND (die letzten drei nur mit KF_ROP); Farben sind Punktwerte des Modus.
   muster und expand: ROP_MASK = Nullbits lassen das Bild stehen, sonst wirkt bg mit derselben Verknuepfung.
   Der Chip darf noch arbeiten, wenn der Aufruf zurueckkehrt; RDFB ruft warte() vor jedem eigenen Zugriff. */
#define KF_FUELL   0x0001
#define KF_MUSTER  0x0002
#define KF_KOPIE   0x0004
#define KF_EXPAND  0x0008
#define KF_LINIE   0x0010
#define KF_ZEIGER  0x0020
#define KF_ROP     0x0040
#define KF_DURCH   0x0080                         /* durch(): Kopieren mit durchsichtiger Farbe, 22.12.2026 */
typedef struct {
    DRVHEAD h;                                    /* typ DRV_KARTE, version 0x0200; init erkennt die Karte */
    void  (RDAPI *info)(KARTEINFO FAR *ki);
    WORD  (RDAPI *modes)(KMODE FAR *m, WORD max);
    WORD  (RDAPI *setmode)(WORD nr);              /* 0 = ok */
    void  (RDAPI *textmode)(void);
    void  (RDAPI *neu)(void);                     /* Chip neu einrichten (nach DOS-Programmen) */
    WORD  fenster;                                /* Segment des 64-KB-Fensters, meist A000h */
    WORD  schritt;                                /* Bankschritt in KB */
    void  (RDAPI *bank)(WORD n);                  /* Bank n = Adresse n * schritt KB */
    WORD  kf;                                     /* KF_*; 0 = kein Chip */
    WORD  (RDAPI *warte)(void);                   /* 0 = fertig, sonst Zeitgrenze abgelaufen */
    void  (RDAPI *fuell)(short x0, short y0, short x1, short y1, DWORD farbe, WORD rop);
    void  (RDAPI *muster)(short x0, short y0, short x1, short y1, const BYTE FAR *m8, DWORD fg, DWORD bg, WORD rop);
    void  (RDAPI *kopie)(short sx, short sy, short w, short h, short dx, short dy);
    void  (RDAPI *expand)(short x, short y, short w, short h, const BYTE FAR *bits, WORD bpr, DWORD fg, DWORD bg, WORD rop);
    void  (RDAPI *linie)(short x0, short y0, short x1, short y1, DWORD farbe, WORD rop);
    WORD  zeigermax;                              /* Zeiger in Hardware (KF_ZEIGER): groesste Kante */
    void  (RDAPI *zform)(WORD w, WORD h, const BYTE FAR *und, const BYTE FAR *xor_);
    void  (RDAPI *zlage)(short x, short y);       /* auch im Maus-Interrupt: Indexregister sichern */
    void  (RDAPI *zan)(BOOL an);
    void  (RDAPI *vsync)(void);
    void  (RDAPI *durch)(short sx, short sy, short w, short h, short dx, short dy, DWORD farbe);   /* KF_DURCH: Punkte mit dieser Farbe bleiben weg; Quelle und Ziel ueberlappen nicht */
    DWORD (RDAPI *linear)(void);                  /* linearen Bildspeicher im laufenden Modus einschalten; physische Adresse, 0 = geht nicht (NULL erlaubt) */
} KARTE;

/* ---- Sound --------------------------------------------------------------- */
typedef struct {
    DRVHEAD h;
    WORD  (RDAPI *caps)(void);                                /* SC_* */
    void  (RDAPI *beep)(WORD hz, WORD ms);                    /* ms 0 = aus */
    void  (RDAPI *reg)(WORD reg, BYTE wert);                  /* OPL-Register direkt (NULL ohne FM) */
    WORD  (RDAPI *note)(WORD kanal, WORD note, WORD lautst);
    void  (RDAPI *noteoff)(WORD kanal);
    WORD  (RDAPI *instr)(WORD kanal, const INSTR FAR *ins);
    WORD  (RDAPI *pcm_start)(const BYTE FAR *buf, WORD n, WORD rate, void (RDAPI *nachfuellen)(void)); /* NULL ohne PCM */
    void  (RDAPI *pcm_stop)(void);
    void  (RDAPI *volume)(WORD art, WORD wert);
    void  (RDAPI *tick)(void);                                /* vom Zeitgeber, z. B. fuer Speaker-Huellkurven */
    WORD  (RDAPI *strm_start)(const BYTE FAR *ring, WORD n, WORD rate, WORD fmt, void (RDAPI *halbe)(WORD h)); /* Ring (SC_STREAM), SF_*; NULL ohne */
    void  (RDAPI *strm_stop)(void);
} SNDDRV;
#define SF_16BIT  0x0001                                      /* strm_start: 16 Bit vorzeichenbehaftet (SC_PCM16) */
#define SF_STEREO 0x0002                                      /* links, rechts abwechselnd (SC_STEREO) */

/* ---- Drucker ------------------------------------------------------------- */
/* RDPRN gibt dem Treiber eine Ausgaberoutine (LPT-Port oder Datei); 0 = ok, sonst RD_ERR_* (z. B. RD_ERR_ABORT). */
typedef WORD (RDAPI *PRNOUT)(const BYTE FAR *p, WORD n);
typedef struct {
    DRVHEAD h;
    WORD  (RDAPI *open)(PRNJOB FAR *job, PRNOUT aus);         /* setzt dpi_x, dpi_y, breite, hoehe; PJ_ENTWURF beachten */
    WORD  bandhoehe;                                          /* Zeilen je Durchgang (9-Nadel: 8); RDPRN gibt Vielfache */
    WORD  (RDAPI *band)(const BYTE FAR *bits, WORD zeilenbytes, WORD zeilen); /* 1 Bit, 1 = Punkt, links oben */
    WORD  (RDAPI *page)(void);                                /* Seitenvorschub */
    WORD  (RDAPI *close)(BOOL abbruch);
} PRNDRV;

/* ---- Eingabe ------------------------------------------------------------- */
typedef struct {
    DRVHEAD h;
    WORD  (RDAPI *mouse)(short FAR *x, short FAR *y);         /* Tasten, Position */
    void  (RDAPI *mouserange)(short w, short h);
    WORD  (RDAPI *key)(void);                                 /* 0 = keine Taste */
    WORD  (RDAPI *shift)(void);                               /* KS_* */
    WORD  (RDAPI *joy)(WORD nr, JOYSTATE FAR *js);            /* NULL ohne Joystick */
} INDRV;

/* ---- Netz (Paketzugang fuer RDNET) --------------------------------------- */
typedef struct {
    DRVHEAD h;
    WORD  (RDAPI *mac)(BYTE FAR *mac6);
    WORD  (RDAPI *send)(const BYTE FAR *frame, WORD n);
    WORD  (RDAPI *recv)(BYTE FAR *frame, WORD max);           /* 0 = nichts da */
} NETDRV;

/* ---- Hardwarebeschreibung (docs/HARDWARE.md, H1, 21.12.2026) ----------------------------------------------------------
 * Freiwillig: ModProc(m, 2) ist eine Funktion ohne Parameter, die den Zeiger auf HWBESCHR liefert (wie DrvTab bei
 * ModProc(m, 1); Vorlage src/drv/HWB.H). Die Hardwareverwaltung fragt damit jeden Treiber, ob
 * seine Hardware da ist, und weiss, welchen Eintrag in RD2.INI er braucht. Treiber ohne diese Ausfuhr gelten als HE_HAND.
 * pruefe() darf nichts am laufenden Betrieb aendern (kein Moduswechsel, kein Ruecksetzen, keine Ausgabe an die Hardware,
 * die man hoert oder sieht) - auch nicht, wenn derselbe Treiber gerade benutzt wird. 0 = da, sonst RD_ERR_*.
 * text bekommt kurz, was gefunden wurde ("Trio64V+, 2 MB", "A220 I5 D1"); bei HB_KLANG ist das der Wert fuer SB=. */
#define HB_GRAFIK  1
#define HB_KLANG   2
#define HB_DRUCKER 3
#define HB_MAUS    4
#define HB_NETZ    5
#define HB_JOY     6
#define HB_3D      7
#define HE_SICHER  1                              /* Pruefung ohne Risiko, laeuft bei "Erkennen" von selbst */
#define HE_RISKANT 2                              /* kann fremde Hardware stoeren: nur nach Rueckfrage */
#define HE_HAND    3                              /* kann nicht erkennen (Covox, Druckermodell): nur von Hand */
#define HF_GRUND   0x0001                         /* Grundtreiber: liegt immer im RD2-Ordner, nicht entfernbar */
#define HF_386     0x0002                         /* nur ab 386 */
/* Bedingung (ab Fassung 0x0101): pruefen Setup und Hardwareverwaltung selbst aus TREIBER.LST, ohne den Treiber zu laden.
   Passt sie nicht, wird der Treiber gar nicht erst gelesen (docs/HARDWARE.md, Liste der Treiber, 21.12.2026). */
#define HV_KEINE   0                              /* immer Kandidat */
#define HV_VGA     1                              /* VGA-BIOS (INT 10h 1A00h) */
#define HV_EGA     2                              /* EGA oder VGA (INT 10h 12h/BL=10h) */
#define HV_VBE     3                              /* VESA-BIOS (INT 10h 4F00h) */
#define HV_PCI     4                              /* PCI-Geraet: bed1 Hersteller, bed2 Geraet (0xFFFF = jedes) */
typedef struct {
    char  sig[4];                                 /* "RDHW" */
    WORD  version;                                /* 0x0101 (0x0100: ohne bed) */
    BYTE  bereich;                                /* HB_* */
    BYTE  erkennung;                              /* HE_* */
    WORD  flags;                                  /* HF_* */
    char  name[32];                               /* Anzeige: "Sound Blaster", "S3 Trio64 und Vision" */
    char  abschnitt[12];                          /* RD2.INI: "System", "Drucker" */
    char  schluessel[12];                         /* "Grafik", "Sound", "Karte", "Treiber" */
    char  wert[12];                               /* "VGA16", "SB", "S3.DRV", "EPSON9" */
    WORD  (RDAPI *pruefe)(char FAR *text, WORD n);   /* NULL bei HE_HAND */
    BYTE  bed;                                    /* HV_*, ab 0x0101 */
    BYTE  bedfrei;                                /* 0 */
    WORD  bed1, bed2;                             /* Werte zu bed */
} HWBESCHR;

/* ---- Hardwareverwaltung: RDHW.MOD (docs/HARDWARE.md, H4, 21.12.2026) ------------------------------------------------
 * Liest TREIBER.LST, prueft Bedingungen und ruft pruefe() nur dort, wo sie passen. Aufruf ueber ModLoad("RDHW.MOD") und
 * ModProc(m, nr); die Typen unten.
 *   1 HWSUCHE  WORD HwSuche(LPCSTR quelle, HWFUND FAR *f, WORD max, WORD art)   Anzahl; 0 und LastError: Liste fehlt
 *   2 HWINST   WORD HwInstall(LPCSTR quelle, HWFUND FAR *f)   0 = ok; kopiert und traegt in RD2.INI ein
 *   3 HWWEG    WORD HwEntfernen(HWFUND FAR *f)                0 = ok; nicht bei Grundtreibern und dem gewaehlten
 *   4 HWMODI   WORD HwModi(LPCSTR datei, KMODE FAR *m, WORD max)   Modi eines installierten Kartentreibers
 *   5 HW3D     WORD Hw3D(WORD mit, HWKARTE3D FAR *k)         H3_*: gibt es eine 3D-Karte mit Treiber, die alle B3_* aus mit kann?
 * quelle ist ein Ordner mit TREIBER.LST und den Treibern, etwa "A:\TREIBER". */
#define HA_GRUND   0x0002                         /* art: nur die Grundtreiber der Systemdiskette, ohne TREIBER.LST */
#define HA_RISKANT 0x0001                         /* art: auch riskante Pruefungen (nach Rueckfrage) */
#define HS_DA      0                              /* status: gefunden */
#define HS_NICHT   1                              /* Bedingung passt nicht, CPU zu klein oder pruefe findet nichts */
#define HS_OFFEN   2                              /* nicht geprueft: von Hand, riskant ohne HA_RISKANT, Treiber fehlt */
#define HI_DATEI   0x01                           /* inst: liegt im RD2-Ordner */
#define HI_GEWAEHLT 0x02                          /* inst: in RD2.INI gewaehlt */
typedef struct {
    char  datei[13];
    BYTE  bereich, erkennung, bed;                /* wie HWBESCHR */
    WORD  flags;
    BYTE  status, inst;                           /* HS_*, HI_* */
    char  name[32], abschnitt[12], schluessel[12], wert[12];
    char  text[32];                               /* was pruefe meldet ("A220 I5 D1") */
} HWFUND;
typedef WORD (RDAPI *HWSUCHE)(LPCSTR quelle, HWFUND FAR *f, WORD max, WORD art);
typedef WORD (RDAPI *HWINST)(LPCSTR quelle, HWFUND FAR *f);
typedef WORD (RDAPI *HWWEG)(HWFUND FAR *f);
typedef WORD (RDAPI *HWMODI)(LPCSTR datei, KMODE FAR *m, WORD max);
#define H3_OK      0
#define H3_KEINE   1                              /* keine 3D-Karte, die RD2 kennt */
#define H3_FREMD   2                              /* Karte da, aber RD2 hat keinen Treiber */
#define H3_DATEI   3                              /* der Treiber fehlt im RD2-Ordner */
#define H3_AUS     4                              /* Beschleunigung=0, Treiber3D=SOFT oder ein anderer Treiber gewaehlt */
#define H3_FEHLT   5                              /* die Karte kann nicht alles: fehlt */
typedef struct { char name[32], treiber[13]; BYTE fehlt; } HWKARTE3D;
typedef WORD (RDAPI *HW3D)(WORD mit, HWKARTE3D FAR *k);
#pragma pack(pop)

#endif /* RD2DRV_H */
