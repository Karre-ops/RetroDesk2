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

/* ---- Netz (Paketzugang fuer RDTCP) --------------------------------------- */
/* init(EA) macht die Karte bereit (EA: Port einer ISA-Karte, 0 = Vorgabe; PCI-Karten sucht der Treiber selbst), done() haelt sie an.
 * RDTCP ruft done() vor jedem DOS-Programm und am Ende, danach wieder init(). Abgeholt wird durch Abfragen: recv() bei jedem
 * Durchgang, bis 0 kommt. Der Treiber braucht deshalb keinen Interrupt; die Karte muss Pakete selbst puffern. recv und send
 * koennen aus dem Zeitgeber-Interrupt kommen (nie beide zugleich): kurz warten nur mit Obergrenze, kein DOS, keine RD2-API.
 * send: 0 = ok, Rahmen ohne Pruefsumme, mindestens 60 Bytes; recv: Laenge ohne Pruefsumme, Unbrauchbares verwirft der Treiber. */
typedef struct {
    DRVHEAD h;
    WORD  (RDAPI *mac)(BYTE FAR *mac6);
    WORD  (RDAPI *send)(const BYTE FAR *frame, WORD n);
    WORD  (RDAPI *recv)(BYTE FAR *frame, WORD max);           /* 0 = nichts da */
} NETDRV;
/* Auskunft fuer NETPRUEF.EXE (freiwillig, 28.12.2026): h.groesse >= sizeof(NETDRVS). Geht auch nach einem gescheiterten init():
 * schritt sagt dann, woran es lag. Aufruf nur, solange weder send noch recv laeuft. */
#define NZ_OK       0
#define NZ_KEINE    1                             /* keine passende Karte */
#define NZ_PORT     2                             /* Karte ohne Ports */
#define NZ_STUMM    3                             /* antwortet nicht */
#define NZ_RESET    4                             /* Ruecksetzen wird nicht fertig */
#define NZ_EEPROM   5
#define NZ_ADRESSE  6                             /* keine gueltige Netzadresse im EEPROM */
#define NZ_SPEICHER 7
typedef struct {
    WORD  groesse;                                /* setzt der Rufer; der Treiber fuellt hoechstens so viel */
    WORD  schritt;                                /* NZ_* */
    char  karte[24];                              /* "3Com 3C905B-TX" */
    WORD  ort, ea, irq;                           /* PCI: Bus << 8 | Geraet << 3 | Funktion, sonst FFFFh */
    BYTE  verb, voll;                             /* verb: 0 unbekannt, 1 keine Verbindung, 2 Verbindung; voll: 1 = Vollduplex */
    WORD  mbit;                                   /* 10, 100; 0 = noch nicht bekannt */
    DWORD gesendet, empfangen, sfehler, efehler;  /* Rahmen seit dem Laden */
    WORD  neu;                                    /* so oft musste der Treiber die Karte neu einrichten */
    WORD  nreg;                                   /* so viele Eintraege in reg[] */
    struct { char name[12]; WORD wert; } reg[20]; /* Register und Zaehler der Karte */
} NETSTAND;
typedef struct { NETDRV n; WORD (RDAPI *stand)(NETSTAND FAR *s); } NETDRVS;   /* 0 = ok */

/* ---- Dienste fuer Treiber: RDTREIB.MOD (docs/HARDWARE.md, Treiberschnittstelle, 24.12.2026) ----------------------------
 * Neue Treiber rufen weder DOS noch BIOS und fassen Interruptvektoren, PIC, DMA-Baustein und PCI-Konfiguration nicht selbst an,
 * nur die Ports ihres Geraets. Dafuer liefern sie ModProc(m, 4): WORD DrvDienst(const RDDIENST FAR *d), 0 = angenommen. Der Lader
 * ruft das vor init(). So laeuft derselbe Quelltext spaeter auch ohne DOS (docs/PLAN_V86.md). Alte Treiber laufen unveraendert.
 *   RDTREIB: 1 Abschluss (nur der Kern), 2 TRLADEN, 3 TRFREI. Das Modul bleibt geladen, solange ein Treiber es braucht.
 * Fassung: hohes Byte unvertraeglich (ablehnen), niedriges nur Ergaenzungen; neue Dienste kommen hinten dazu, groesse pruefen. */
#define RDB_AT   0x0001                           /* zweiter PIC und 16-Bit-DMA */
#define RDB_PCI  0x0002
#define RDI_TEILEN 0x0001                         /* irqan: Leitung darf geteilt sein (PCI) */
typedef struct { void FAR *p; DWORD bus; WORD n, h; } RDPUFFER;   /* Zeiger und Busadresse; h gehoert dem Dienst */
typedef struct { WORD ort, hst, ger, klasse, irq; DWORD bar[6]; } RDPCI;
typedef BYTE (RDAPI *RDIRQ)(void FAR *g);         /* 1 = war mein Geraet. Interrupts sind gesperrt und bleiben es: nur quittieren und merken */
typedef struct {
    char  sig[4];                                 /* "RDDI" */
    WORD  version, groesse;                       /* 0x0101 */
    WORD  cpu, bus;                               /* CPU_*, RDB_* */
    WORD  (RDAPI *puffer)(RDPUFFER FAR *b, WORD n);   /* 0 = ok: fester Speicher fuer DMA, unter 640 KB, in einer 64-KB-Seite, gehoert keinem Programm */
    void  (RDAPI *pufrei)(RDPUFFER FAR *b);
    WORD  (RDAPI *irqan)(WORD irq, RDIRQ f, void FAR *g, WORD flags);   /* Nummer 1..8, 0 = Fehler (LastError); done() muss alles wieder abmelden */
    void  (RDAPI *irqaus)(WORD nr);
    WORD  (RDAPI *dmaan)(WORD kanal, DWORD bus, WORD n, WORD modus);    /* ISA-DMA, 0 = ok; modus 0x48 Speicher -> Geraet, 0x44 zurueck, +0x10 Ring */
    WORD  (RDAPI *dmaaus)(WORD kanal);            /* anhalten; liefert, wie viele Bytes noch fehlten */
    void  (RDAPI *warte)(WORD us);                /* mindestens so lange; auch im Interrupt */
    WORD  (RDAPI *pcisuche)(WORD hst, WORD ger, WORD nr, RDPCI FAR *g); /* nr-tes Geraet mit dieser Kennung, 0 = gefunden */
    WORD  (RDAPI *pcilies)(WORD ort, WORD reg);   /* Konfigurationswort, reg gerade */
    void  (RDAPI *pcischr)(WORD ort, WORD reg, WORD v);   /* reg 4 mit Bit 2 (Karte schreibt selbst): done() loescht es wieder; bei Strg+Alt+Entf tut es RDTREIB */
    /* ab 0x0101: Ports oder Geraetespeicher nehmen, BEVOR der Treiber sie anfasst; done() gibt sie zurueck. Der 32-Bit-Kern fuehrt darueber Buch
     * (docs/KERN32.md), damit nicht auch einer seiner Treiber dieselbe Karte bedient. Unter DOS gelingt es immer. Leitungen und DMA meldet RDTREIB an */
    WORD  (RDAPI *nimm)(LPCSTR wer, WORD art, DWORD ab, DWORD n, WORD flags);   /* 0 = ok, RD_ERR_BUSY = gehoert schon jemandem */
    void  (RDAPI *gib)(WORD art, DWORD ab);
} RDDIENST;
#define KN_PORT     1                             /* art, wie in RD2K32.H */
#define KN_IRQ      2
#define KN_DMA      3
#define KN_SPEICHER 4
typedef WORD (RDAPI *DRVDIENST)(const RDDIENST FAR *d);
typedef DRVHEAD FAR * (RDAPI *TRLADEN)(LPCSTR datei, WORD typ);   /* laden, Tabelle pruefen, Dienste uebergeben; init() ruft der Aufrufer. 0 = LastError */
typedef void (RDAPI *TRFREI)(DRVHEAD FAR *t);     /* nach done() */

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
 *   6 HWHOLEN  WORD HwHolen(LPCSTR quelle, LPCSTR datei)   0 = ok; Datei in den RD2-Ordner holen: erst daneben, dann gegen TREIBER.LST pruefen
 *              (RD_ERR_FORMAT = beschaedigt), erst dann die alte ersetzen. Bei jedem Fehler bleibt die alte (24.12.2026)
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
typedef WORD (RDAPI *HWHOLEN)(LPCSTR quelle, LPCSTR datei);
typedef WORD (RDAPI *HWMODI)(LPCSTR datei, KMODE FAR *m, WORD max);
#define H3_OK      0
#define H3_KEINE   1                              /* keine 3D-Karte, die RD2 kennt */
#define H3_FREMD   2                              /* Karte da, aber RD2 hat keinen Treiber */
#define H3_DATEI   3                              /* der Treiber fehlt im RD2-Ordner */
#define H3_AUS     4                              /* Beschleunigung=0, Treiber3D=SOFT oder ein anderer Treiber gewaehlt */
#define H3_FEHLT   5                              /* die Karte kann nicht alles: fehlt */
typedef struct { char name[32], treiber[13]; BYTE fehlt; } HWKARTE3D;
typedef WORD (RDAPI *HW3D)(WORD mit, HWKARTE3D FAR *k);
/* ---- Kennungen (docs/HARDWARE.md, Treiberschnittstelle, 24.12.2026) ----------------------------------------------------
 * Freiwillig: ModProc(m, 3) ist HwKenn und liefert HWKENN: an welchen PCI- und ISA-PnP-Kennungen der Treiber seine Geraete
 * erkennt. tools/mktlst.py schreibt sie in TREIBER.LST; zugeordnet wird allein aus der Liste, ohne den Treiber zu laden.
 * Der Rang ergibt sich aus dem Treffer (GerSuche), nicht aus einer Angabe des Treibers. Der Teststand gilt je Kennung. */
#define HK_PCI 1
#define HK_PNP 2                                  /* ISA Plug and Play */
#define HK_EISA(a, b, c) (WORD)(((a) - 64) << 10 | ((b) - 64) << 5 | ((c) - 64))   /* hst bei HK_PNP: HK_EISA('P', 'N', 'P'), ger = 0x80D6 */
#define HK_ALLE 0xFFFF                            /* dieses Feld nicht vergleichen */
#define HT_UNBEKANNT  0
#define HT_UNGEPRUEFT 1                           /* nach Unterlagen gebaut, nie gelaufen */
#define HT_EMULATOR   2
#define HT_HARDWARE   3                           /* auf einer echten Karte gelaufen */
typedef struct {                                  /* 12 Bytes */
    BYTE  bus, stand;                             /* HK_*, HT_* */
    WORD  hst, ger;                               /* PCI: Hersteller, Geraet; PnP: EISA-Kennung, zwei Worte wie von der Karte gelesen */
    WORD  subhst, subger;                         /* PCI: Untersystem oder HK_ALLE */
    WORD  klasse;                                 /* PCI: Klasse << 8 | Unterklasse oder HK_ALLE */
} HWID;
typedef struct {
    char  sig[4];                                 /* "RDKN" */
    WORD  version;                                /* 0x0100: hohes Byte unvertraeglich, niedriges nur Ergaenzungen */
    WORD  groesse;                                /* Bytes bis id[]; neue Felder kommen davor */
    BYTE  n, frei;                                /* Anzahl Kennungen */
    HWID  id[1];
} HWKENN;

/* ---- Geraete finden und zuordnen: RDGERAT.MOD (24.12.2026) ------------------------------------------------------------
 *   1 GERSUCHE  WORD GerSuche(LPCSTR quelle, HWGERAET FAR *f, WORD max, WORD satz, WORD art)   Anzahl; satz = sizeof(HWGERAET) des Aufrufers.
 *               LastError: 0, RD_ERR_NOTFOUND (keine Liste), RD_ERR_FORMAT (Liste beschaedigt), RD_ERR_NOTSUP (alte Liste ohne Kennungen);
 *               die Geraete stehen auch dann in f, nur ohne Treiber.
 *   2 GERBERICHT WORD GerBericht(LPCSTR datei, LPCSTR quelle, WORD art)     Textdatei schreiben, 0 = ok
 *   3 GERPRUEFEN WORD GerPruefen(LPCSTR quelle, LPCSTR datei, LPCSTR kopie)  kopie (leer: quelle\datei) gegen Laenge und Pruefsumme der Liste:
 *               0 = stimmt, RD_ERR_FORMAT = beschaedigt, RD_ERR_NOTSUP = steht nicht in der Liste (ungeprueft), sonst Dateifehler
 * ISA Plug and Play: nur Karten, die das PnP-BIOS des Rechners schon eingerichtet hat; ohne PnP-BIOS oder unter einem fremden
 * V86-Monitor (EMM386) stehen sie nicht dabei. Alte ISA-Karten haben keine Kennung.
 * Nur ab 386; darunter liefert GerSuche 0 Geraete. Es wird nur gelesen, kein Geraet wird umgestellt. */
#define HG_KEIN    0                              /* status: kein Treiber bekannt */
#define HG_TREIBER 1                              /* treiber[] passt */
#define HG_GRUND   2                              /* Grafikkarte ohne eigenen Treiber: laeuft mit VGA oder VESA */
#define HG_SYSTEM  3                              /* braucht keinen RD2-Treiber (Bruecken, Laufwerke, USB) */
#define HG_ZUNEU   4                              /* treiber[] passt, braucht aber ein neueres RD2 */
typedef struct {
    BYTE  bus, status, stufe, stand;              /* HK_*, HG_*, 0..5, HT_* */
    WORD  ort;                                    /* PCI: Bus << 8 | Geraet << 3 | Funktion; PnP: Karte << 8 | Teilgeraet */
    WORD  hst, ger, subhst, subger, klasse;       /* PnP: subhst und subger sind die kompatible Kennung (HK_ALLE = keine), klasse nach PNPxxxx */
    WORD  io, irq;                                /* 0 = keine */
    WORD  ver, api;                               /* des Treibers */
    char  treiber[13]; BYTE aus;                  /* aus 1: PnP-Karte ist da, aber nicht eingeschaltet (kein io, irq) */
} HWGERAET;
typedef WORD (RDAPI *GERSUCHE)(LPCSTR quelle, HWGERAET FAR *f, WORD max, WORD satz, WORD art);
typedef WORD (RDAPI *GERBERICHT)(LPCSTR datei, LPCSTR quelle, WORD art);
typedef WORD (RDAPI *GERPRUEFEN)(LPCSTR quelle, LPCSTR datei, LPCSTR kopie);
/* Anhang von TREIBER.LST hinter den alten Saetzen: LSTKOPF, ndat mal ldat Bytes LSTDAT, nid mal lid Bytes LSTID.
   Gelesen wird mit ldat und lid als Schrittweite, neue Felder kommen hinten dazu. */
typedef struct { char sig[4]; WORD fassung, ndat, ldat, nid, lid, crc; DWORD frei; } LSTKOPF;   /* "RDTX", 0x0100; crc ueber die ganze Datei, das Feld selbst als 0 */
typedef struct { char datei[13]; BYTE frei; DWORD laenge; WORD crc, ver, api, frei2[4]; } LSTDAT;   /* ver, api aus dem RD2-Block der Datei */
typedef struct { WORD dat; HWID id; WORD frei; } LSTID;
/* Pruefsumme: CRC-16/CCITT (1021h, Anfang FFFFh). Schuetzt gegen beschaedigte Dateien, nicht gegen gefaelschte. */
#pragma pack(pop)

#endif /* RD2DRV_H */
