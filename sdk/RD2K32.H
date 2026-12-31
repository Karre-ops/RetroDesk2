/* RD2K32.H - Treiberschnittstelle des DOS-freien RD2-Kerns, Fassung 1.6 (docs/KERN32.md)
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 *
 * Ein Treiber ist eine Datei NAME.K32: flacher 32-Bit-Code, laeuft im Kern (Ring 0), gebaut mit tools/rdkmod.py. Er liefert
 *     int __cdecl TreiberStart(const KDIENST *d, const char *zeile);      0 = angenommen, sonst Fehler (wird entladen)
 * und meldet dort seine Geraete an. Geladen wird er mit DEVICE=C:\RD2\TREIBER\NAME.K32 PARAMETER in CONFIG.SYS oder zur Laufzeit
 * ueber INT 2Fh AX=D703h. Unter DOS ist dieselbe Zeile harmlos: vorn steht ein DOS-Treiberkopf, der sich sofort wieder abmeldet.
 *
 * ACHTUNG: ein Treiber laeuft in Ring 0 mit allen Rechten, ohne jeden Schutz. Ein falscher Zeiger oder ein DMA an die falsche Stelle zerstoert
 * den Kern, fremde Programme oder Daten auf den Platten; eine Endlosschleife haelt den Rechner an. Der Kern prueft nur, ob die Datei ein
 * Treiber ist, nicht, was er tut. Jede Warteschleife braucht deshalb eine Grenze.
 *
 * Regeln: Interrupts sind im Kern gesperrt und bleiben es, ausser in warteauf() und luft() (dort laufen IRQs und andere Behandler weiter).
 * IRQ-Behandler quittieren das Geraet und merken sich etwas, das EOI gibt der Kern. Kein DOS, kein BIOS, keine Gleitkomma-
 * befehle. luft() und warteauf() kehren immer zurueck: endet das Programm waehrenddessen, holt der Kern das nach, sobald der Aufruf
 * des Treibers beendet ist. Fassung: hohes Byte unvertraeglich (ablehnen), niedriges nur Ergaenzungen am Ende: KD_HAT(d, dienst) prueft, ob
 * der Kern einen Dienst schon kennt. */
#ifndef RD2K32_H
#define RD2K32_H
#ifndef K_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#endif
#define KD_FASSUNG 0x0106                         /* 1.1: luft, wechsel, medium, lwleeren, dienst2f; 1.2: ende, takt; 1.3: Uhr, Nacharbeit, Zeitgeber, klein; 1.4: nimm, gib; 1.5: Faeden, harre, sperr; 1.6: schnittstelle, Kopf RDK2 */
#define KD_HAT(d, dienst) ((d)->groesse >= (u32)(&((KDIENST *)0)->dienst + 1))
/* Besitz, ab 1.4: ein Treiber nimmt Ports und Geraetespeicher, BEVOR er sie anfasst (auch nur zum Suchen), und gibt sie zurueck, wenn dort nichts fuer ihn ist.
 * Leitungen und DMA-Kanaele traegt der Kern selbst ein (irqan, dmaan bis dmaaus). Scheitert TreiberStart, raeumt der Kern auf. Mit den beiden Makros laeuft ein
 * Treiber auch unter einem aelteren Kern */
#define KN_PORT     1
#define KN_IRQ      2
#define KN_DMA      3
#define KN_SPEICHER 4                             /* physische Adresse */
#define KN_TEILEN   1                             /* Flag: darf geteilt sein, wenn beide das sagen */
#define KD_NIMM(d, art, ab, n, flags) (KD_HAT(d, nimm) ? (d)->nimm(art, ab, n, flags) : 0)
#define KD_GIB(d, art, ab) { if (KD_HAT(d, gib)) (d)->gib(art, ab); }
#define KP_ISA   1                                /* puffer: unter 16 MB und in einer 64-KB-Seite (ISA-DMA) */
#define KI_TEILEN 1                               /* irqan: Leitung darf geteilt sein (PCI) */
typedef struct { u32 ort; u16 hst, ger; u32 klasse, irq, bar[6]; } KPCI;   /* ort: Bus << 8 | Geraet << 3 | Funktion */
typedef int (__cdecl *KIRQ)(void *g);             /* 1 = war mein Geraet */
#define KE_NEUSTART 1
#define KE_AUS      2
typedef void (__cdecl *KENDE)(void *g, u32 art); typedef void (__cdecl *KTAKT)(void *g);
/* Ab 1.3. Beide Strukturen gehoeren dem Treiber und muessen liegen bleiben, solange sie eingereiht sind; anfangs alles 0, dann f und g setzen.
 * f laeuft als NACHARBEIT: Interrupts offen, nie verschachtelt, 8 KB Stapel (abzueglich der IRQs). Erlaubt: Geraet bedienen, neue Auftraege, melde, warte
 * (kurz), empfang, einreihen, zeitan, zeitaus, klein (nur vorhandene Stuecke), frei. Verboten: auf etwas warten, luft, warteauf, Platten, DOS, BIOS.
 * Nacharbeit unterbricht den Treiber nur, waehrend er in luft() oder warteauf() ist: Daten, die beide benutzen, dabei mit nachhalt(1)..nachhalt(0) schuetzen */
typedef struct KNACH_ { struct KNACH_ *nx; KTAKT f; void *g; u32 da, kenn; } KNACH;
typedef struct KZEIT_ { struct KZEIT_ *nx; KTAKT f; void *g; u32 faellig, wieder, da, kenn; } KZEIT;   /* nx, faellig, da, kenn fuellt der Kern */

/* Ab 1.5: FAEDEN. Ein Faden ist Arbeit, die warten darf, ohne dass das Programm steht: Interrupts offen, 8 KB Stapel (abzueglich der IRQs). Er laeuft, wenn das
 * Programm in den Kern geht oder ein Interrupt kommt (also spaetestens nach 55 ms), im Leerlauf sofort, und auch waehrend ein Treiber in luft() oder warteauf()
 * ist. Er gibt nur ab, wenn er wartet (harre, sperr, luft, warteauf, abgeben) oder endet (f kehrt zurueck); rechnet er laenger als etwa 10 ms am Stueck, stehen
 * solange Programm, Maus und Klang. Verboten: platte, wechsel, netz, lwleeren, DOS, BIOS; Warten zwischen nachhalt(1) und nachhalt(0).
 * Was ein Faden und der Treiber sonst beide benutzen, schuetzt eine Sperre. Beide Strukturen anfangs alles 0; der Kern merkt sie sich, solange jemand wartet */
typedef struct { volatile u32 n; } KWARTE;        /* n: wie oft geweckt und noch nicht abgeholt */
typedef struct { void *volatile wer; u32 warten; KWARTE w; } KSPERRE;
#define KW_IMMER 0xFFFFFFFFUL

typedef struct {                                  /* Platte: Sektoren zu 512 Bytes */
    u32 groesse; void *g; char name[40]; u32 sektoren;
    int (__cdecl *lesen)(void *g, u32 lba, u32 n, void *z);            /* 0 = ok, sonst BIOS-Fehlercode (INT 13h) */
    int (__cdecl *schreiben)(void *g, u32 lba, u32 n, const void *q);
    int (__cdecl *leeren)(void *g);                                    /* Schreibcache der Platte; 0 = bestaetigt, 1 = kennt sie nicht. Darf fehlen (0 oder kuerzere groesse) */
} KPLATTE;
typedef struct {                                  /* Netzkarte (Ethernet) */
    u32 groesse; void *g; char name[40]; u8 mac[6], frei[2];
    int (__cdecl *senden)(void *g, const void *rahmen, u32 n);         /* 0 = ok; ohne Pruefsumme */
} KNETZ;

typedef struct {                                  /* Laufwerk mit Wechseldatentraeger, Sektoren zu 512 Bytes ab Anfang des Datentraegers */
    u32 groesse; void *g; char name[40];
    int (__cdecl *bereit)(void *g, u32 *sektoren);                     /* 0 = Datentraeger da, 6 = gewechselt (einmal melden, dann 0), 80h = keiner; darf nicht lange dauern */
    int (__cdecl *lesen)(void *g, u32 lba, u32 n, void *z);            /* wie KPLATTE; n beliebig; 6 = gewechselt, 3 = schreibgeschuetzt, 80h = weg */
    int (__cdecl *schreiben)(void *g, u32 lba, u32 n, const void *q);
    int (__cdecl *leeren)(void *g);                                    /* Schreibcache des Geraets; 0 = bestaetigt */
    u32 (__cdecl *block)(void *g);                                     /* Blockgroesse des Datentraegers: 512, 1024, 2048 oder 4096, gefragt nach bereit() = 0. Dann zaehlen bereit und lesen in solchen Bloecken,
                                                                        * und ueber 512 liest der Kern nur. Darf fehlen (0 oder kuerzere groesse) */
} KWECHSEL;
typedef struct {                                  /* Register bei INT 2Fh; Zeiger sind schon linear; wie viel dahinter gueltig ist, muss der Treiber wissen */
    u16 ax, bx, cx, dx, si, di; u8 cf, frei; u8 *dsdx, *dssi, *esdi;
} KREGS;

typedef struct {
    char sig[4];                                  /* "RDKD" */
    u32  fassung, groesse, cpu;                   /* cpu 3..6 */
    void (__cdecl *melde)(const char *f, ...);    /* %s %d %u %x %c; ins Kernprotokoll, mit RDKERN=COM1 in CONFIG.SYS auch auf COM1 */
    void *(__cdecl *hol)(u32 n);                  /* Speicher, mit Nullen gefuellt; 0 = keiner da */
    void (__cdecl *frei)(void *p);
    void *(__cdecl *puffer)(u32 n, u32 *bus, u32 flags);   /* zusammenhaengend fuer DMA, mit Busadresse; zurueck mit frei() */
    void *(__cdecl *abbild)(u32 phys, u32 n);     /* Geraetespeicher (MMIO), ohne Zwischenspeicher; Programme sehen ihn nicht */
    int  (__cdecl *irqan)(u32 irq, KIRQ f, void *g, u32 flags);        /* Nummer 1.., 0 = Leitung belegt */
    void (__cdecl *irqaus)(int nr);
    int  (__cdecl *dmaan)(u32 kanal, u32 bus, u32 n, u32 modus);       /* ISA-DMA; modus 48h Speicher -> Geraet, 44h zurueck */
    u32  (__cdecl *dmaaus)(u32 kanal);            /* anhalten; wie viele Bytes noch fehlten, 0 = fertig */
    void (__cdecl *warte)(u32 us);                /* mindestens so lange, auch im IRQ */
    int  (__cdecl *warteauf)(volatile u32 *z, u32 ms);     /* bis *z != 0 (1) oder die Zeit um ist (0); nicht im IRQ */
    int  (__cdecl *pcisuche)(u32 hst, u32 ger, u32 nr, KPCI *g);       /* nr-tes Geraet, 0 = gefunden; hst FFFFh: ger = Klasse */
    u32  (__cdecl *pcilies)(u32 ort, u32 reg);    /* Doppelwort */
    void (__cdecl *pcischr)(u32 ort, u32 reg, u32 v);
    int  (__cdecl *platte)(const KPLATTE *p);     /* anmelden: BIOS-Nummer 80h.. oder -1 */
    int  (__cdecl *netz)(const KNETZ *n);         /* anmelden: Nummer 0.. oder -1 */
    void (__cdecl *empfang)(int netz, const void *rahmen, u32 n);      /* aus IRQ oder senden(): Rahmen in die Warteschlange */
    /* ab 1.1 */
    void (__cdecl *luft)(u32 us);                 /* warten wie warte(), dabei IRQs zustellen; nicht im IRQ. Fuer alles ab etwa 1 ms */
    int  (__cdecl *wechsel)(const KWECHSEL *w, int lw);    /* anmelden: Laufwerk (0 = A:) oder -1; lw: gewuenschter Buchstabe oder -1 = naechster freier */
    void (__cdecl *medium)(int lw);               /* Datentraeger neu, getauscht oder weg: alles Gepufferte verwerfen, offene Dateien ungueltig */
    int  (__cdecl *lwleeren)(int lw);             /* Gepuffertes des Kerns auf den Datentraeger schreiben (ohne leeren()); 0 = ok */
    int  (__cdecl *dienst2f)(u32 ah, void (__cdecl *f)(KREGS *r));     /* INT 2Fh mit diesem AH beantworten (C0h..FFh ausser D7h); 0 = ok. Nicht wiedereintrittsfaehig, der Kern weist Aufrufe von innen ab */
    /* ab 1.2 */
    int  (__cdecl *ende)(KENDE f, void *g);       /* f vor Neustart (KE_NEUSTART) und Ausschalten (KE_AUS) rufen, wenn der Kern alles geschrieben hat; 0 = ok. f haelt das
                                                   * Geraet an (DMA, Interrupts) und wartet hoechstens Sekundenbruchteile. f kann mitten in luft() kommen, luft() wartet darin
                                                   * ohne IRQs. Schaltet der Rechner doch nicht ab, geht es weiter: danach Fehler melden oder das Geraet neu einrichten */
    int  (__cdecl *takt)(KTAKT f, void *g, u32 ms);        /* f etwa alle ms rufen (Raster 55 ms); 0 = ok; ms = 0: abmelden. Laeuft wie ein IRQ-Behandler: kurz, kein luft(),
                                                   * auch waehrend der Treiber selbst in luft() wartet. Nach langer Sperre der Interrupts nur einmal */
    /* ab 1.3 */
    u32  (__cdecl *us)(void);                     /* Uhr in Mikrosekunden, laeuft nie rueckwaerts, nach 71 Minuten wieder bei 0: nur Abstaende vergleichen */
    u32  (__cdecl *ms)(void);                     /* dasselbe in Millisekunden (49 Tage) */
    int  (__cdecl *einreihen)(KNACH *n);          /* aus dem IRQ: n->f(n->g) laeuft, sobald der IRQ fertig ist; aus der Nacharbeit nach dem naechsten IRQ, sonst sofort. 0 = ok, 1 = steht schon an */
    int  (__cdecl *nachaus)(KNACH *n);            /* 1 = stand noch an und kommt nicht mehr */
    void (__cdecl *nachhalt)(int an);             /* 1: Nacharbeit und Zeitgeber aufhalten, 0: wieder zulassen und nachholen; schachtelbar, nicht aus Interrupt oder Nacharbeit */
    int  (__cdecl *zeitan)(KZEIT *z, u32 ms, u32 wieder);  /* z->f fruehestens nach ms, danach alle wieder ms (0 = einmal); kommt hoechstens einen Systemtakt spaeter (55 ms, unter RD2 7 ms).
                                                   * Laeuft z schon, gilt die neue Zeit. Verpasste Male fallen aus. 0 = ok */
    int  (__cdecl *zeitaus)(KZEIT *z);            /* 1 = lief noch. Aus der Nacharbeit und aus f selbst erlaubt; aus dem IRQ kann f gerade laufen */
    int  (__cdecl *zeitauswarten)(KZEIT *z);      /* danach laeuft f sicher nicht mehr, z darf freigegeben werden; nicht aus Interrupt oder Nacharbeit (-1) */
    void *(__cdecl *klein)(u32 n);                /* Speicher fuer wenige Bytes, genullt, auf 32 Bytes ausgerichtet; ab 2017 Bytes wie hol(). Nicht fuer DMA. Zurueck mit frei() */
    /* ab 1.4 */
    int  (__cdecl *nimm)(u32 art, u32 ab, u32 n, u32 flags);   /* 0 = gehoert jetzt dir, 1 = gehoert schon jemandem (steht im Protokoll), 2 = unsinnig oder Liste voll */
    void (__cdecl *gib)(u32 art, u32 ab);
    /* ab 1.5 */
    int  (__cdecl *faden)(KTAKT f, void *g, const char *name);   /* f(g) als Faden; 0 = ok, 1 = kein Speicher. Nicht aus Interrupt oder Nacharbeit */
    void (__cdecl *abgeben)(void);                /* im Faden: andere vorlassen; sonst ohne Wirkung */
    int  (__cdecl *harre)(KWARTE *w, u32 ms);     /* warten, bis wecke(w) kam (1, ein Wecken ist damit verbraucht) oder die Zeit um ist (0). Ein frueheres Wecken gilt. ms = 0: nur nachsehen,
                                                   * auch im IRQ. Fristen im Faden wie bei zeitan. Ausserhalb eines Fadens wartet es wie warteauf() */
    void (__cdecl *wecke)(KWARTE *w);             /* von ueberall, auch aus IRQ und Nacharbeit */
    int  (__cdecl *sperr)(KSPERRE *s, u32 ms);    /* 1 = gehoert jetzt mir, 0 = belegt. Aus IRQ und Nacharbeit nie wartend. Wer sie schon hat, bekommt 0: auch ein Aufruf, der waehrend
                                                   * des eigenen luft() von oben kommt (Platte: Fehler 80h melden). Mehrere Sperren immer in derselben Reihenfolge */
    void (__cdecl *entsperr)(KSPERRE *s);         /* nur der Besitzer */
    /* ab 1.6; der letzte Dienst hier, alles Weitere liegt in Gebieten */
    const void *(__cdecl *schnittstelle)(u32 gebiet, u32 fassung);     /* Tabelle des Gebiets oder 0; sie beginnt mit u16 groesse, fassung. Solange ein Gebiet vorlaeufig ist, muss die Fassung genau stimmen */
} KDIENST;

/* ---- Ab 1.6: Kopf RDK2 und Lebenslauf (vorlaeufig). Treiber mit dem Kopf RDK1 (RDK0.ASM ohne -dZWEI) laufen unveraendert weiter ----
 * Ein Treiber mit dem Kopf RDK2 (RDK0.ASM mit -dZWEI) liefert ausser TreiberStart auch
 *     const KTINFO TreiberInfo;
 * Der Kern prueft Pruefsumme, Schnittstelle, Gebiete und Bedarf, bevor er etwas davon ausfuehrt, und gibt genau so viel BSS, wie der Treiber braucht. TreiberStart merkt sich dann nur
 * KDIENST, liest die Zeile und nennt mit neu() Geraete, die der Kern nicht selbst findet; Hardware fasst es nicht an. Danach ruft der Kern fuer jedes freie Geraet, das zur Passliste
 * gehoert oder das der Treiber genannt hat, pruefe() und start(). Findet sich keins, wird der Treiber wieder entladen.
 *
 * Alle Rueckrufe ausser abfragen laufen in einem Faden (siehe oben), nie zwei zugleich je Treiber, und haben eine Frist, die der Kern setzt. Darin duerfen TreiberStart und start auch
 * platte(), wechsel() und netz() rufen. Kommt ein Rueckruf nicht rechtzeitig zurueck, geht es ohne ihn weiter, und der Treiber wird bis dahin nicht mehr gerufen.
 *
 * Strukturen, die mit u16 groesse, fassung beginnen: groesse = sizeof, Unbekanntes und nicht Angegebenes null. Ist eine Struktur laenger, als der Kern sie kennt, muss der Rest null sein */
typedef u32 GERNR;                                /* Nummer in der Geraeteliste, 0 = keins */
#define KG_GERAETE 3                              /* Gebiet: Geraeteliste, Fassung 1, vorlaeufig */
#define KBUS_PCI 1                                /* traegt der Kern selbst ein */
#define KBUS_ISA 2
#define KBUS_USB 3
#define KBUS_SCSI 4                               /* ein Bus oder ein Laufwerk daran, siehe Gebiet 6 */
#define KGN_FREI  1                               /* merk bei neu(): das Geraet ist fuer einen anderen Treiber, der es in der Passliste hat */
#define KZ_FREI   1                               /* Zustand */
#define KZ_START  2
#define KZ_LAEUFT 3
#define KZ_RUHT   4
#define KZ_WEG    5                               /* abgezogen, ende folgt */
#define KZ_HAENGT 6                               /* ein Rueckruf kam nicht rechtzeitig zurueck */
#define KZ_FEHLT  7                               /* genannt, aber start scheiterte */
typedef struct {                                  /* 64 Bytes */
    u16 groesse, fassung, nr, eltern; u8 bus, zustand, irq, merk; u32 ort;   /* PCI: ort wie in KPCI; ISA: Port; USB: Anschluss */
    u16 hst, ger, uhst, uger; u32 klasse; u16 treiber, von;                   /* merk: KGN_*; von: wer es genannt hat, traegt der Kern ein; treiber: 1.. = Kerntreiber, ab 100h die PSP eines Programms; uhst, uger: Unterkennung */
    char name[32];
} KGER;
#define KP_UNGEPRUEFT 1                           /* Teststand je Zeile der Passliste, wie HT_* in RD2DRV.H */
#define KP_EMULATOR   2
#define KP_HARDWARE   3                           /* nur damit laedt ihn der Kern von selbst (TREIBER.KLS) */
typedef struct { u16 bus, hst, ger, stand; u32 klasse, maske; } KPASS;         /* hst, ger: FFFFh = jeder; klasse zaehlt nur in den Bits von maske (PCI: FFFF00h = Klasse und Unterklasse) */
typedef struct { u16 gebiet, fassung; } KGEB;
typedef struct {
    u16 groesse, fassung;                         /* 1 */
    int  (__cdecl *pruefe)(GERNR g);              /* 1 = passt; aendert nichts, behaelt nichts. Darf fehlen */
    int  (__cdecl *start)(GERNR g);               /* 0 = laeuft; sonst Fehler, und alles ist zurueckgegeben. Frist 30 s */
    int  (__cdecl *ruhe)(GERNR g, u32 ms);        /* vor Neustart, Ausschalten und Entladen: Auftraege beenden, Schreibcache leeren, Interrupt und DMA aus; 0 = ok, sonst beschaeftigt. ms: Frist.
                                                   * Beim Neustart laufen keine Programme mehr, Interrupts, Nacharbeit und Faeden schon. Fehlt sie: kein Entladen, beim Neustart nimmt der Kern den Busmaster weg */
    int  (__cdecl *weiter)(GERNR g);              /* nach ruhe doch weiter (Ausschalten misslungen, Entladen abgelehnt); 0 = laeuft */
    void (__cdecl *weg)(GERNR g);                 /* nach KGERAETE.weg(): Geraet abgezogen, nicht mehr anfassen, laufende Auftraege abbrechen. Es folgt immer ende */
    void (__cdecl *ende)(GERNR g);                /* alles zurueckgeben, was start angemeldet hat. Reste nennt das Protokoll, der Kern raeumt sie weg */
    void (__cdecl *abfragen)(GERNR g);            /* wie ein IRQ-Behandler: der Kern ruft es, solange der Treiber keine Leitung hat, mit jedem Systemtakt, und waehrend des Abschlusses jede Millisekunde */
    int  (__cdecl *schalter)(GERNR g, const char *name, const char *wert);    /* Einstellung im Betrieb (INT 2Fh AX=D708h), 0 = ok */
} KTREIBER2;
#define KTREIBER2_MIN 36
typedef struct {
    u16 groesse, fassung;                         /* 1 */
    char name[16], hersteller[24]; u16 version, art;                         /* version: 0102h = 1.2; art: KI_* */
    const KGEB *gebiete; u32 ngeb; const KPASS *pass; u32 npass;              /* Gebiete, ohne die er nicht laeuft; Passliste */
    const KTREIBER2 *leben;                       /* 0: alles geschieht in TreiberStart, wie bei RDK1 */
} KTINFO;
#define KTINFO_MIN 68
#define KI_WUNSCH 1                               /* laedt nur mit DEVICE=, nie von selbst: etwa Netzkarten, die RD2 mit einem eigenen Treiber bedient */
typedef struct {                                  /* Gebiet KG_GERAETE, Fassung 1 */
    u16 groesse, fassung;
    GERNR (__cdecl *neu)(const KGER *g);          /* aus TreiberStart, start oder Nacharbeit: Geraet nennen (bus, ort, hst, ger, klasse, irq, name, eltern); 0 = kein Platz oder unsinnig */
    int   (__cdecl *lies)(GERNR g, KGER *z);      /* z->groesse vorher setzen; 0 = ok */
    GERNR (__cdecl *naechstes)(GERNR nach, const KPASS *p);                   /* 0 = keins mehr; p = 0: alle */
    int   (__cdecl *weg)(GERNR g);                /* eigenes Geraet ist abgezogen, von ueberall: der Kern ruft bald weg und ende; 0 = ok */
    u32   (__cdecl *bereich)(GERNR g, u32 i);     /* PCI: Basisadresse i (0..5), wie im Konfigurationsraum */
} KGERAETE;

/* ---- Ab 1.6: Speicher fuer DMA, Auftraege, Platten (Gebiete 1, 2 und 5, Fassung 1, vorlaeufig) ----
 * Ein Auftrag gehoert dem Kern. absenden() nimmt ihn an (0) und kehrt gleich zurueck, spaeter ruft der Treiber genau einmal fertig(), auch nach einem Abbruch; bis dahin gehoeren
 * Auftrag, Liste und Puffer dem Geraet, danach fasst der Treiber nichts davon mehr an. fertig() darf aus dem Interrupt, der Nacharbeit, einem Faden und schon aus absenden() kommen.
 * Lehnt absenden() ab (BIOS-Fehlercode), folgt kein fertig(). Kommt es nicht binnen frist_ms, ruft der Kern der Reihe nach abbrechen, ruecksetzen 1 (Geraet) und 2 (Controller) und
 * wartet jedes Mal wenige Sekunden; hilft nichts, nimmt er der Karte den Busmaster und meldet die Platte ab. Diese Rueckrufe warten selbst nicht laenger als Sekundenbruchteile */
#define KG_GRUND    1
#define KG_SPEICHER 2
#define KG_PLATTE   5
typedef struct { void *p; u32 bus, n; } KSTUECK;  /* Adresse im Kern, Busadresse, Laenge */
typedef struct {                                  /* was das Geraet an DMA-Speicher vertraegt; 0 = egal */
    u16 groesse, fassung;                         /* 1 */
    u32 ausr, hoechst, grenze, maxstueck;         /* Ausrichtung jedes Stuecks (Zweierpotenz), hoechste Busadresse, Grenze, die kein Stueck ueberschreitet (Zweierpotenz), Bytes je Stueck */
    u16 stuecke, frei;                            /* hoechstens so viele, mindestens 1 */
} KDMA;
typedef struct {
    u16 groesse, fassung;                         /* 1 */
    void *(__cdecl *dmahol)(const KDMA *b, u32 n, KSTUECK *l, u32 *k);   /* fuer den Prozessor am Stueck, genullt, zurueck mit frei(); *k: Plaetze in l, danach Zahl der Stuecke. Nicht aus Interrupt oder Nacharbeit */
    int   (__cdecl *stuecke)(const KDMA *b, const void *p, u32 n, u32 schreibt, KSTUECK *l, u32 max);   /* Liste zu vorhandenem Speicher; schreibt: das Geraet schreibt hinein. 0 = nicht erreichbar, dann ueber dmahol() umkopieren */
} KSPEICHER;
typedef struct {
    u16 groesse, fassung, gebiet, befehl; GERNR geraet; void *puffer; KSTUECK *liste; u32 stuecke;
    u32 laenge, frist_ms, block, blockh, zahl;    /* Bytes; Platten: ab Sektor, Zahl der Sektoren */
    volatile long ergebnis; volatile u32 fertig; void *nutzer;            /* traegt der Kern bei fertig() ein; nutzer: gehoert dem Treiber */
} KAUFTRAG;
#define KA_ABGEBROCHEN (-2L)
typedef struct {                                  /* waechst am Ende: groesse pruefen */
    u16 groesse, fassung; void (__cdecl *fertig)(KAUFTRAG *a, long ergebnis, u32 bytes);   /* 0 = ok, sonst Fehlercode des Gebiets (Platten: INT 13h) oder KA_ABGEBROCHEN; bytes: wirklich uebertragen */
    int  (__cdecl *bieten)(u32 gebiet, const void *tabelle);                 /* nur aus TreiberStart: diese Schicht liefere ich; die Tabelle beginnt mit u16 groesse, fassung und liegt im Treiber. 0 = ok, 1 = unsinnig oder gibt es schon */
    const void *(__cdecl *schicht)(u32 gebiet, u32 fassung);                 /* wie schnittstelle(), laedt SCSI.K32 (6) oder USB.K32 (7) aber aus dem Ordner des Rufers nach. Nur aus TreiberStart und start; 0 = geht nicht.
                                                   * Eine benutzte Schicht laesst sich nicht entladen. Geraete, die sie dabei nennt, startet der Kern, sobald der Rufer fertig geladen ist */
} KGRUND;
#define KPB_LESEN     1                           /* Befehle an Platten */
#define KPB_SCHREIBEN 2
#define KPB_LEEREN    3                           /* Schreibcache der Platte; 0 = bestaetigt, 1 = kennt sie nicht */
#define KPB_NOT    0x100                          /* dazu bei sofort() mit KPL_NOT: jetzt geht kein Auftrag (nach einem Kernfehler, im Interrupt, im Faden) */
#define KPL_DMA     1                             /* Merkmale: das Geraet greift selbst auf die Liste zu, dma gilt */
#define KPL_LEEREN  2                             /* absenden() versteht KPB_LEEREN */
#define KPL_NOT     4                             /* sofort() versteht KPB_NOT und kann dann alles ohne Auftrag */
#define KPL_AUFTRAG (-1)                          /* sofort(): bitte als Auftrag */
typedef struct {
    u16 groesse, fassung; GERNR geraet; void *g; char name[40]; u32 sektoren, sektorenh, blockgroesse, merkmale, maxn, frist_ms;   /* 1; blockgroesse 512, 1024, 2048 oder 4096: sektoren, lba, n, block, zahl und maxn zaehlen in solchen Bloecken, ueber 512 liest der Kern nur; maxn: je Auftrag, zusammen bis 64 KB;
                                                   * frist_ms: 0 = 30 s, so lange darf eine Platte zum Anlaufen brauchen */
    KDMA dma;
    int (__cdecl *sofort)(void *g, u32 befehl, u32 lba, u32 n, void *p);  /* kurzer Weg ohne Auftrag, n beliebig: 0 oder BIOS-Fehlercode. Langes Warten mit luft(). Nur ueber ihn rettet der Kern nach
                                                   * einem Absturz noch Daten. Darf fehlen, wenn absenden da ist */
    int (__cdecl *absenden)(void *g, KAUFTRAG *a); /* darf fehlen, wenn sofort nie KPL_AUFTRAG liefert */
    void (__cdecl *abbrechen)(void *g, KAUFTRAG *a);
    void (__cdecl *ruecksetzen)(void *g, int stufe);
} KPLATTE2;
typedef struct { u16 groesse, fassung; int (__cdecl *anmelden)(const KPLATTE2 *p); } KPLATTEN;   /* aus start: Nummer 80h.. oder -1. Der Kern vergleicht vorher, ob BIOS und Treiber dasselbe lesen. Eine Platte, die nachweislich
                                                   * keine des BIOS ist, bekommt die naechste freie Nummer, ihre Laufwerke kommen hinten dazu */

/* INT 2Fh, AX=D70Bh: BX=0 liest KSTART nach ES:DI, BX=1 erlaubt den Treiber DS:SI wieder (leerer Name: alle), BX=2: der Absturzbericht ist gemeldet */
#define KS_MAX 8
typedef struct { u8 art, vermerk, gelungen, n, neu, bericht, res[2]; char zu[KS_MAX][12]; } KSTART;   /* art: 0 = gewoehnlicher Start, 1 = abgesichert gewaehlt, 2 = nach zwei Fehlstarts; vermerk: es wird einer gefuehrt; zu: gesperrte Treiber; neu: der zu[neu - 1] hing beim letzten Start; bericht: RDSTURZ.TXT enthaelt einen neuen */

#ifdef K_H                                        /* nur fuer den Kern selbst */
typedef struct { KPLATTE2 p; KPLATTE v1; u8 da, alt, tot, krank, bm, nr, nass, ohneleer; struct AUF_ *auf; u8 *puf; u8 fremd; u32 bmort, code, spt, koe, sekt, fak; } PL;   /* Platte 80h..; alt: Treiber nach 1.x (v1) */
int auf_neu(PL *p, const void *q, u16 w); void auf_weg(PL *p); int gross_lies(int (__cdecl *lies)(void *g, u32 lba, u32 n, void *z), void *g, u32 fak, u32 lba, u32 n, u8 *z, u8 *puf); int auf_platte(PL *p, u32 bef, u32 lba, u32 n, u8 *b); const void *auf_gebiet(u32 g); int __cdecl kdrv_platte2(const KPLATTE2 *p); int k_struktur(void *z, u32 zn, const void *q, u32 mind);
KGER *ger(GERNR g); int ger_passt(const KGER *x, const KPASS *p, u32 n); int kdrv_pcisuche(u32 hst, u32 ger, u32 nr, KPCI *g); extern KDIENST kd; void pruef_sperre(const void *w, const KSPERRE *s, int nimmt);
int __cdecl faden_harre(KWARTE *w, u32 ms); void __cdecl faden_wecke(KWARTE *w); int faden_neu(KTAKT f, void *g, const char *name, u16 wer);
#endif

/* Ports fuer Treiber (Open Watcom) */
u8 kd_in8(u32 p); void kd_out8(u32 p, u8 v); u16 kd_in16(u32 p); void kd_out16(u32 p, u16 v);
#pragma aux kd_in8 = "in al,dx" parm [edx] value [al];
#pragma aux kd_out8 = "out dx,al" parm [edx] [al];
#pragma aux kd_in16 = "in ax,dx" parm [edx] value [ax];
#pragma aux kd_out16 = "out dx,ax" parm [edx] [ax];
void kd_ins16(u32 p, void *z, u32 n); void kd_outs16(u32 p, const void *q, u32 n); void kd_ins32(u32 p, void *z, u32 n); void kd_outs32(u32 p, const void *q, u32 n);
#pragma aux kd_ins16 = "cld" "rep insw" parm [edx] [edi] [ecx] modify [edi ecx];
#pragma aux kd_outs16 = "cld" "rep outsw" parm [edx] [esi] [ecx] modify [esi ecx];
#pragma aux kd_ins32 = "cld" "rep insd" parm [edx] [edi] [ecx] modify [edi ecx];
#pragma aux kd_outs32 = "cld" "rep outsd" parm [edx] [esi] [ecx] modify [esi ecx];
#endif
