/* RD2K32.H - Treiberschnittstelle des DOS-freien RD2-Kerns, Fassung 1.5 (docs/KERN32.md)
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
#define KD_FASSUNG 0x0105                         /* 1.1: luft, wechsel, medium, lwleeren, dienst2f; 1.2: ende, takt; 1.3: Uhr, Nacharbeit, Zeitgeber, klein; 1.4: nimm, gib; 1.5: Faeden, harre, sperr */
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
} KDIENST;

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
