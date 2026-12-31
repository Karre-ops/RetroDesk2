/* K.H - RD2-Kern fuer 386+: gemeinsame Typen (docs/KERN32.md). GPL v2 oder spaeter.
 * Flaches 32-Bit-Modell. Kern ab C0110000h, dort liegt der ganze physische Speicher (P2V).
 * Unter 110000h liegt der Speicher der V86-Aufgabe, linear gleich ihrer Realmodus-Adresse. */
#ifndef K_H
#define K_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#define KBASE 0xC0000000UL
#define P2V(p) ((u8 *)((u32)(p) + KBASE))
#define V2P(v) ((u32)(v) - KBASE)
#define LIN(s, o) ((u8 *)(((u32)(u16)(s) << 4) + (u16)(o)))
#define W(p) (*(u16 *)(p))
#define D(p) (*(u32 *)(p))
typedef struct { u32 boot, ext, conv, len, wahl; } KINFO;   /* wie info in K16.ASM und LADER.ASM; wahl: 0 = ohne Lader, 1 = RDKERN.SYS, 2 = RDKERN.ALT, +100h = weil ein anderer Kern nicht ging, +200h = auf Probe, +400h = ohne Treiber; Bits 16 bis 31: Pruefsumme des Kerns */
#pragma pack(push, 1)
typedef struct {                                  /* Stapel nach ENTRY.ASM isr */
    u32 kgs, kfs, kes, kds, edi, esi, ebp, kesp, ebx, edx, ecx, eax, vec, err, eip, cs, fl, esp, ss, es, ds, fs, gs;
} FRAME;
#pragma pack(pop)
#define F_CF 1
#define F_ZF 0x40
#define F_TF 0x100
#define F_IF 0x200
#define F_DF 0x400
#define F_RF 0x10000UL
#define F_STAT 0xCD5                              /* CF PF AF ZF SF DF OF: was ein Aufrufer hin- und zurueckreicht */
#define F_VM 0x20000UL
#define AX(f) (*(u16 *)&(f)->eax)
#define BX(f) (*(u16 *)&(f)->ebx)
#define CX(f) (*(u16 *)&(f)->ecx)
#define DX(f) (*(u16 *)&(f)->edx)
#define SI(f) (*(u16 *)&(f)->esi)
#define DI(f) (*(u16 *)&(f)->edi)
#define BP(f) (*(u16 *)&(f)->ebp)
#define AL(f) (((u8 *)&(f)->eax)[0])
#define AH(f) (((u8 *)&(f)->eax)[1])
#define BL(f) (((u8 *)&(f)->ebx)[0])
#define BH(f) (((u8 *)&(f)->ebx)[1])
#define CL(f) (((u8 *)&(f)->ecx)[0])
#define CH(f) (((u8 *)&(f)->ecx)[1])
#define DL(f) (((u8 *)&(f)->edx)[0])
#define DH(f) (((u8 *)&(f)->edx)[1])

/* Unteres MB: feste Bereiche des Kerns */
#define STUBS   0x600                             /* je 4 Bytes: HLT, dann IRET/RETF */
#define SDAB    0x4E20                            /* DOS-Datenbereich (5D06h), davon belegt: Fehler- und InDOS-Byte, DTA, Namen */
#define INDOS   (SDAB + 1)
#define CDSB    0x55E0                            /* 26 Laufwerkseintraege zu 88 Bytes, fuer Netz- und CD-Laufwerke */
#define NSFT    0x5ED0                            /* Dateieintrag beim Ruf an ein Netzlaufwerk */
#define SYSV    0x726                             /* Liste der Listen (52h), davor bei -2 der erste MCB */
#define VSTAPEL 0x1000                            /* Stapel fuer BIOS-Aufrufe des Kerns, VSTUFEN zu VSTGR */
#define VSTGR   1280
#define VSTUFEN 6
#define BOUNCE  0x2E20                            /* 8 KB Plattenpuffer, ueberschreitet keine 64-KB-Grenze */
#define MCB0    0x5F1
#define DPBB    0x760                             /* DPB fuer 1Fh und 32h, 61 Bytes */
#define GERK    0x7A0                             /* Geraetekopf fuer INT 24h, 19 Bytes */
#define DPBL    0x930                             /* DPB-Kette fuer 52h: 11 Stueck zu 61 Bytes */
#define SFTB1   (SDAB + 0x320)                    /* bei DOS liegen dort seine Stapel */
#define PSTUBS  0x800                             /* HLT fuer den Schutzmodus, DPMI.C P_xxx */
#define CBSTUB  0xC00                             /* 16 x HLT: Rueckrufe aus dem V86-Modus (0303h) */
#define ENDCODE 0xC20                             /* INT 21h nach dem Ende eines DPMI-Programms */
#define SFTB2   0xC30                             /* 3 Dateieintraege fuer die Liste der Listen, die ersten 19 liegen in SFTB1 */
#define ENDSTK  0xD00
#define NLSB    0xE00                             /* 416 Bytes Tabellen fuer 65h */

/* BIOS-Nummern der Laufwerke: 0, 1 Disketten, 80h.. Platten, ab E0h Wechsellaufwerke der Kerntreiber (KWECHSEL), FFh kein Laufwerk */
#define WBIOS   0xE0
#define MAXW    8
#define MAXP    16                                /* Platten 80h bis 8Fh, mit und ohne BIOS */
#define MAXBP   8                                 /* so viele davon ueber das BIOS */
#define KEINLW  0xFF
#define WL(b)   ((b) >= WBIOS && (b) < WBIOS + MAXW)
#define TAUSCH(b) ((b) < 0x80 || WL(b))           /* der Datentraeger kann wechseln */

enum { S_RET, S_20, S_21, S_25, S_26, S_27, S_28, S_29, S_2F, S_15, S_13, S_XMS, S_19, S_IRET, S_NEXT, S_LAND, S_DPMI, S_R2P, S_RMSAVE, S_13R, S_2FR, S_STURZ, S_REST, S_23R, S_24, S_24R, S_1B, S_C5, S_ZAHL };   /* Stubs, hoechstens 32: ab 680h folgt der XMS-Einsprung */

/* ENTRY.ASM */
extern void k_pgon(u32 cr3, void *idtr); extern void v86_go(FRAME *f); extern void v86_exit(void); extern void k_idle(void); extern void k_ret(FRAME *f);
extern u32 tss[]; extern u32 gdt[]; extern u8 kstapel[]; extern u32 isrtab[48]; extern u32 go_esp; extern u8 edata, end;
u8 k_inb(u16 p); void k_outb(u16 p, u8 v); u16 k_inw(u16 p); void k_outw(u16 p, u16 v);
#pragma aux k_inb = "in al,dx" parm [dx] value [al];
#pragma aux k_outb = "out dx,al" parm [dx] [al];
#pragma aux k_inw = "in ax,dx" parm [dx] value [ax];
#pragma aux k_outw = "out dx,ax" parm [dx] [ax];
u32 k_cr3(void); void k_lldt(u16 s);
#pragma aux k_cr3 = "mov eax,cr3" value [eax];
#pragma aux k_lldt = "lldt ax" parm [ax];
u32 k_inl(u16 p); void k_outl(u16 p, u32 v);
#pragma aux k_inl = "in eax,dx" parm [dx] value [eax];
#pragma aux k_outl = "out dx,eax" parm [dx] [eax];
u32 k_cr0(void); void k_clts(void);
#pragma aux k_cr0 = "mov eax,cr0" value [eax];
#pragma aux k_clts = "clts";
u32 k_merkm(void);
#pragma aux k_merkm = "mov eax,1" "db 0fh,0a2h" value [edx] modify [eax ebx ecx];
void k_tsc(u32 *w);
#pragma aux k_tsc = "db 0fh,31h" "mov [ebx],eax" "mov [ebx+4],edx" parm [ebx] modify [eax edx];
u32 k_cr2(void); void k_flush(void); extern u8 k_a20da; int k_a20(int an);
#pragma aux k_cr2 = "mov eax,cr2" value [eax];
#pragma aux k_flush = "mov eax,cr3" "mov cr3,eax" modify [eax];
void k_fenster(void);                             /* wartende IRQs annehmen */
#pragma aux k_fenster = "sti" "nop" "nop" "cli";

/* KMAIN.C */
void kcpy(void *d, const void *s, u32 n); void kset(void *d, u8 v, u32 n); int kcmp(const void *a, const void *b, u32 n);
u32 kslen(const char *s);
void kputs(const char *s); void __cdecl kprintf(const char *fmt, ...); void panik(const char *grund, FRAME *f);
void k_register(FRAME *f); void k_com1(void); void kdrv_stumm(void);     /* Register ins Protokoll; Protokoll auch auf COM1 (CONFIG.SYS: RDKERN=COM1) */
extern KINFO ki; extern u8 *kheap_; u8 *kalloc(u32 n);   /* nur beim Start, wird nie frei */
u32 pg_alloc(void); void pg_free(u32 p); extern u32 pg_frei;
extern int ohnexms;                               /* CONFIG.SYS: RDKERN=NOXMS */
extern u32 xms0, xmsn;                            /* physischer Bereich fuer XMS (Bytes) */
extern u32 ramende; extern int k_fpu, k_halt; extern u8 k_zu, k_auto;             /* Ende des Hauptspeichers, physisch; Koprozessor vorhanden; k_halt: panik() laeuft; k_zu: bios_rw() schreibt nicht mehr, 2: nur noch auf Platten mit Treiber */
/* LISTE.C */
void liste_nenn(const char *z, u32 n); void liste_lade(void); extern u8 liste_mehr;   /* nenn: Name aus DEVICE=, laedt nicht von selbst */
/* V86.C */
void v86_init(void); void v86_int(u8 nr, FRAME *r); void fclr(FRAME *r); void trap(FRAME *f); void v86_wait(void); void v86_luft(void); int v86_stufe(void); void v86_sammeln(int tief); int v86_frei(void); void dos_probe(void); int dos_bewaehrt(void); void v86_sichern(void);   /* faellige Schreibabschnitte, wenn es gerade geht; alles, bevor der Rechner steht */
typedef struct { u16 psp; u8 stufe, tief, indos, krit, i13, a20, fs; int eigen, wechsel, ohnel, fest; u32 esp0, go, pmsp; } EBENE;   /* Kernebene, auf der ein Programm gestartet wurde oder ein Treiber wartet */
/* Zustand der DOS-Maschine: alles, was zu dem Programm gehoert, das gerade laeuft, zu seinen Vorfahren und zu den Kernebenen darunter. Vorerst gibt es genau
 * eine, darum steht dm fest da. Was dem Rechner gehoert (Dateisystem, Treiber, Uhr, Besitz, Speicherverwaltung, Faeden), hat hier nichts zu suchen */
#define NEB 24                                    /* Programme uebereinander */
#define NCL 4                                     /* DPMI-Programme uebereinander */
typedef struct {
    /* Ebenen und Interrupts (V86.C) */
    u32 offen;                                    /* waehrend des Kerns eingetroffene IRQs, Bit = Nummer */
    FRAME *rueck[VSTUFEN]; int stufe, v86_fest; const EBENE *fest_;   /* v86_fest > 0: das Dateisystem braucht den Aufruf, ein Programmende darin wartet; fest_: Ebene des innersten solchen Aufrufs */
    u32 basesp0, basgo, reste; int abgebr, v86_irq;   /* unterste Ebene: tss.esp0 und go_esp; Behandler, die ueber S_REST zurueckkommen; der Behandler kam nicht zurueck, das EOI fehlt vielleicht; v86_irq: dessen Behandler ruft der Kern gerade, -1 keiner */
    u8 im2f, lint, lebt, i13da, k60, pbas[2], fs;     /* CD-Dienste (INT 2Fh AH=15h) laufen gerade: RDCD spricht selbst mit dem Anschluss; letzter Softwareinterrupt des Programms; die Probe ist bestanden (dos_probe); ein INT 13h ist im BIOS
                                                   * und noch nicht zurueck; Port 60h gesperrt; Vektoren von IRQ 0 und IRQ 8, siehe v86_fremdirq(); fs: das Dateisystem arbeitet gerade, Laufwerk + 2, 1 = alle (FS.C) */
    /* Warten (KDRV.C, DISK.C, FAT.C) */
    int inluft; const EBENE *luft_; u8 imdienst, dosruht;   /* ein Treiber wartet, solange laufen fremde Behandler; Ebene des innersten */
    int d_eigen, d_wechsel, ohneleeren, erw; u16 eax_, ecx_, edx_;   /* > 0: der Kern ist mitten in einem Plattenzugriff; Fehler 6 (Wechsel) still wiederholen; Schreibcache des Geraets nicht leeren; Aufruf des Kerns, der noch nicht am BIOS angekommen ist */
    /* Programme (DOS.C) */
    u16 cur, wurzel, dtas, dtao, strat, retcode, lasterr; u8 brk_, verify_, in24, dos_raeumt;   /* in24: INT 24h laeuft oder kam nicht zurueck; dos_raeumt: ein abgestuerztes Programm wird gerade beendet */
    EBENE eb[NEB]; struct { u16 psp, bleibt; u8 code, art; } ende_;   /* je Programm: auf welcher Kernebene es laeuft (0, oder tiefer, wenn es aus einem gespiegelten INT 21h kam); Programmende, das auf einen Treiber wartet */
    u32 bild_[NEB]; u16 davor[NEB], oben, sturz; int sturzzahl; const char *sturzg; u32 sturzcs, sturzip; u8 sturzpm;
    u16 ss24, sp24; u8 e24, halb24, halbneu; u32 druck24, druckab; int nurfrei;   /* halbneu, druck24 gelten nur fuer den wiederholten Aufruf, nicht fuer Aufrufe des Behandlers oder aus Interrupts; druckab: so viele Zeichen des Aufrufs hat
                                                   * der Drucker schon, falls INT 24h wiederholt; nurfrei: naechstes szu() schreibt nicht mehr */
    u8 pause, conpend; char zeile[256], vorige[256]; u32 zl, zp; int vorl;   /* angefangene Eingabezeile von CON; die Zeile davor und ihre Laenge */
    /* Schutzmodus (DPMI.C) */
    struct CLIENT_ *cl, *kl[NCL]; int ncl;        /* laufendes Programm, kl[0..ncl-1] geschachtelt */
    struct { u8 da, cl; u16 psel, ssel, ssel2; u32 poff, soff; u16 stk; } cb[16];
    struct { FRAME *f; u32 alt; u8 n, gemeldet; } lauf_[8]; int tief;
    u8 wda, wtreffer, wcl; u32 wadr[4], w7;       /* Haltepunkte (INT 31h 0Bxxh) */
} DOSM;
extern DOSM dm;
void k_ebene(EBENE *e); int k_tiefer(const EBENE *e); void k_basis(FRAME *f, const EBENE *e);
void v86_unten(void); void v86_stand(u8 m1, u8 m2); void v86_text(void); void v86_not(void);   /* Einspruenge anlegen; PIC, Zeitgeber, Tastatur auf bekannten Stand; Textmodus ueber das BIOS, auch aus panik(); not: Vektoren und PIC fuer das letzte Speichern */
void k_abbruch(const EBENE *e);                   /* alles oberhalb eines wartenden Treibers verwerfen und dort weiter; kehrt nicht zurueck */
int v86_fremdirq(u32 vektor); int v86_0f(FRAME *f, u8 *p, int a32); extern void k_trap(FRAME *f);   /* ein Programm hat den PIC umgestellt: IRQ, der auf dem Vektor ankam, oder -1; 0F-Befehl nachbilden: Laenge, 0 = unbekannt; k_trap: als waere der Interrupt in f gerade gekommen */
void v86_ruf(u16 cs, u16 ip, FRAME *r, int mitfl, u8 *kop, u32 n);   /* mitfl: Ruecksprung mit IRET; kop: n Worte auf den Stapel */
void setcf(FRAME *f, int an);                     /* CF im gestapelten Flagwort des Aufrufers */
extern u16 bioscs[256], biosip[256]; extern u32 irq0;   /* Zeitgeberinterrupts */
/* DISK.C */
int bios_rw(int bios, u32 lba, u32 n, void *buf, int wr);   /* 0 = ok, sonst BIOS-Fehler */
int bios_geo(int bios, u32 *spt, u32 *heads);
u8 irqvek(int i);                                 /* Vektor von IRQ i im V86-Modus */
void k_int13(FRAME *r); int d_erwartet(FRAME *f); /* INT 13h des Kerns; ist der eingetroffene Aufruf dieser? */
/* FAT.C */
#define MAXDRV 26
typedef struct {
    u8 da, bios, ft, wechsel; u32 lba0, nsec, spt, heads, spc, fat0, fatsz, nfat, root0, rootn, rootcl, data0, ncl, frei, such, infos;
    u32 ab, nass, nassd, seit, letzt; u8 befreit, nurles, alt, lfehl, sfehl, verm, vneu, still; /* verm, vneu: Vermerk "sauber beendet", siehe FAT.C; still: alles ist dauerhaft, nur der Vermerk fehlt noch; Schreibabschnitte, siehe FAT.C; seit, letzt: Takt der aeltesten und der juengsten Aenderung; nurles: nach einem endgueltigen Schreibfehler; alt: fremdes Schreiben, vor dem naechsten Aufruf neu einlesen; lfehl: Leeren gescheitert, noch zu melden; sfehl: Schreibfehler, den noch kein Programm erfahren hat */
    u32 serial, zeit, offen; char label[12]; u8 media; char cwd[68]; u32 pn; u8 pt, prf, ordw; u32 gen, summe, msek;   /* prf: Datentraeger vor dem naechsten Zugriff vergleichen; ordw: danach den aktuellen Ordner pruefen; gen: zaehlt Wechsel; summe: Bootsektor; pn, pt: Partition (Sektoren, Typ); Diskette: pt = BIOS-Laufwerksart; msek: Sektoren des Wechseldatentraegers */
} DRV;
extern DRV drv[MAXDRV]; extern int ndrv, bootdrv;
typedef struct { u32 lba; u16 off; u32 start, size; u8 attr; u16 zeit, datum; u8 name[11]; } DENT;   /* gefundener Eintrag */
typedef struct { u8 ref, art, drv, attr, mode, neu, lose, wart, port, fcb, lang;   /* port: Nummer des Anschlusses (art 3, 4); fcb: ueber einen FCB geoeffnet; lang: hinter dem Dateiende koennen nach einem Fehler Cluster haengen; neu: 1 geaendert, 2 dazu Zeit gesetzt, 3 Aenderung nach Schreibfehler verloren; lose: kein Eintrag nennt die Kette; wart: eingetragen, aber noch nicht dauerhaft */
    u16 zeit, datum; u32 lba; u16 off; u32 start, size, pos, cl, cli, gen; u8 name[11];
    u32 ak, as, an[16]; } SFT;   /* an: Stuetzpunkte der Clusterkette, an[i] ist Cluster (i + 1) * as der Datei, ak Stueck; gelten nur, solange cl nicht 0 ist */
      /* art 0 Datei, 1 CON, 2 NUL, 3 AUX, 4 PRN, 5 Netzlaufwerk */
#define MAXSFT 128
extern SFT sft[MAXSFT];
void fat_init(void); void fat_vor(void); void lw_suchen(void); void lw_platte(int bios); /* Laufwerke einer Platte, die das BIOS nicht kennt, hinten anhaengen */ int drv_bereit(int d);       /* 0 oder DOS-Fehler */
int drv_gibt(int d);                              /* eigenes Laufwerk; zwischen den Buchstaben koennen Luecken sein */
void fat_neuedisk(int bios); int fat_alles(int d);   /* Gepuffertes verwerfen; alles samt offener Dateien schreiben, ohne den Schreibcache des Geraets */
int fat_pfad(const char *p, char *voll);          /* nach X:\A\B, gross; Fehler oder 0 */
int fat_such(const char *voll, DENT *e);          /* 0 ok, 2 Datei, 3 Pfad */
int fat_dir(const char *voll, u32 *cl);           /* Ordner -> Startcluster (0 = Wurzel) */
int fat_next(int d, u32 cl, u32 *pos, const u8 *muster, u8 attr, DENT *e);   /* naechster Treffer ab *pos; 18 = keiner */
int fat_open(const char *voll, SFT *s); int fat_neu(const char *voll, u8 attr, SFT *s, int nurneu);
int fat_read(SFT *s, u8 *b, u32 n, u32 *got); int fat_write(SFT *s, const u8 *b, u32 n, u32 *got); int fat_close(SFT *s);
int fat_del(const char *voll); int fat_ren(const char *a, const char *b); int fat_mk(const char *voll); int fat_rm(const char *voll);
int fat_attr(const char *voll, int neu); void fat_sah(int d, const DENT *t, int such); u32 fat_frei(int d); int fat_hat(int d); /* offene Dateien? */ int fat_flush(int d); /* alle Aenderungen dauerhaft auf die Platte */ int fat_ruhe(int d); /* dazu das Laufwerk als sauber vermerken */ int fat_unsauber(int d); void fat_weg(int d); void fat_fcb(const char *n, u8 *fcb);
void fat_bios13(int bios, int art);               /* fremder INT-13h-Zugriff: 1 schreibt (Zwischenspeicher verwerfen), 3 schreibt gleich ueber einen Treiber, 2 liest (koennte einen Wechsel verbraucht haben) */
int fat_wechsel(int bios);                        /* andere Diskette? 0 dieselbe, 1 andere (alles verworfen), 2 die des anderen Buchstabens, < 0 BIOS-Fehler */
extern u8 phantom, falschd; int fat_einlw(void); void fat_phantom(int d); void fat_stumm(u16 psp); int fat_waehl(int d);   /* ein Diskettenlaufwerk: Buchstabe, dessen Diskette gilt; 440Fh; Programmende; vor rohen Zugriffen fragen */
extern int fat_strich, fat_halb; u8 fat_gross(u8 c); int fat_name(int d, const u8 *n, int art);   /* siehe FAT.C */
extern u32 fat_wart; int fat_reif(void); void fat_faellig(int nurtreiber); void fat_ende(void); int fat_cache(int d); void fat_leerfehl(int bios, int e);   /* Festplatten sammeln: Bit je Laufwerk mit noch nicht Dauerhaftem; ist etwas faellig?; Faelliges schreiben; vor dem Ausschalten alles; nur den Schreibcache leeren */
/* FS.C: dasselbe mit Sperre, fuer alle ausser FAT.C */
#define FS_BESETZT 32
int fs_sperr(int d); void fs_frei(void); int fs_bereit(int d); int fs_pfad(const char *p, char *voll); int fs_such(const char *voll, DENT *e); int fs_dir(const char *voll, u32 *cl); int fs_next(int d, u32 cl, u32 *pos, const u8 *muster, u8 attr, DENT *e);
int fs_open(const char *voll, SFT *s); int fs_neu(const char *voll, u8 attr, SFT *s, int nurneu); int fs_read(SFT *s, u8 *b, u32 n, u32 *got); int fs_write(SFT *s, const u8 *b, u32 n, u32 *got); int fs_close(SFT *s);
int fs_del(const char *voll); int fs_ren(const char *a, const char *b); int fs_mk(const char *voll); int fs_rm(const char *voll); int fs_name(int d, const u8 *n, int art); int fs_flush(int d); int fs_ruhe(int d); int fs_alles(int d);
int fs_attr(const char *voll, int neu); int fs_unsauber(int d); u32 fs_platz(int d); /* freie Cluster */ void fs_weg(int d); void fs_bios13(int bios, int art); int fs_ioctl(int d, u8 fkt, int fat32, u8 *p);
/* DOS.C */
extern u8 aktlw; extern int letztlw; int lw_da(int d);   /* Laufwerk vorhanden, auch Netz und CD */ void lw_wurzel(int d); int dos_lwfrage(int d, const char *text, int nochmal);   /* Aufforderung zum Diskettenwechsel */ int lw_unsauber(int d); /* fragen und melden */ int lw_neu(int bios, int lw); void lw_weg(int d); int dos_next(FRAME *f); void landruf(FRAME *f);
void dos_init(void); void dos_vor(void); extern u8 *ger_sek; void dos_start(void); void int21(FRAME *f); void int2f(FRAME *f); void int20(FRAME *f); void int27(FRAME *f); void dos_23(FRAME *f); void dos_24(FRAME *f); void dos_c5(FRAME *f); u32 dos_par(u16 seg);   /* Absaetze eines Blocks */ 
void int2526(FRAME *f, int wr); u32 k_datum(void); u32 k_zeit(void);   /* DOS-Formate */
int dos_hol(u16 par, u16 *seg, u16 *gr); int dos_frei(u16 seg); int dos_gr(u16 seg, u16 par, u16 *gr); u16 dos_psp(void); const EBENE *dos_ebene(u16 psp);
void dos_sturz(FRAME *f, const char *grund, u16 psp); void dos_sturzende(FRAME *f);   /* Absturz: das Programm endet (0: das zuletzt gestartete). Kehrt nicht zurueck. sturzende: auf seiner Ebene, vom Stub S_STURZ */
void dos_spaeter(u16 psp, u8 code, u8 art, u16 bleibt); void dos_faellig(FRAME *f);   /* Programmende, waehrend ein Treiber wartet: merken, spaeter nachholen */
/* GERPAR.C */
void dpb_bau(int d, u8 *p); int ioctl_blk(int d, u8 fkt, int fat32, u8 *p);
/* DPMI.C */
void dpmi_vor(u32 stueck); u16 dpmi_psp(void); u16 dpmi_env(u16 psp); void dpmi_em(FRAME *f); void dpmi_ldt(void); int dpmi_wacht(FRAME *f); int dpmi_istint(FRAME *f);   /* laufendes DPMI-Programm; dessen Umgebung (im PSP steht ein Selektor); vor dem Wechsel zu f; 1 = Haltepunkt aus 0B00h, erledigt */ void dpmi_init(void); void dpmi_melden(FRAME *f); void dpmi_start(FRAME *f); void dpmi_weg(u16 psp); void dpmi_ende(FRAME *f, u16 ax); void dpmi_trap(FRAME *f); void dpmi_pruef(FRAME *f);
void dpmi_roh(FRAME *f); void dpmi_cb(FRAME *f, u32 i); int dpmi_irq(FRAME *f, u8 n); int dpmi_tief(u32 *sp); void dpmi_stand(FRAME *f); void dpmi_setz(int tief, u32 sp);
u32 dpmi_abbild(u32 phys, u32 n); int dpmi_abbildweg(int n);   /* fuer Treiber; weg: alle ab der n-ten aufgeben, < 0: nur zaehlen */
/* STURZ.C */
void sturz_an(void); int sturz_neu(int weg); int sturz_schreib(void); int fs_lage(SFT *s, u32 n); u32 fat_lage(const SFT *s, u32 n); void tr_nenne(void);
/* START.C */
void start_an(void); int start_vor(const char *name, u32 key); void start_ruhe(void); void start_innen(void *x, int an); void start_alle(void); void start_gut(void); int start_art(void); int start_api(u16 was, const char *name, u8 *p);
extern u8 probe_da;                               /* DOS.C: worauf dos_probe() wartet. 1 = neuer Kern auf Probe, 2 = Startvermerk */
void sagen(const char *s);
/* KDRV.C */
void kdrv_init(void); int kdrv_irq(int irq); int kdrv_platte(int bios); u32 kdrv_fak(int bios); /* Sektoren zu 512 Bytes je Block des Geraets */ int kdrv_fremd(int bios, u32 *spt, u32 *koe); /* Platte ohne BIOS */ int kdrv_rw(int bios, u32 lba, u32 n, void *b, int wr); int kdrv_13(FRAME *f); int kdrv_leeren(int bios);
extern u8 pruefpuf[4096]; int kdrv_belegt(int bios);   /* ein Plattentreiber wartet gerade mitten in einem Befehl */ void kdrv_enderuf(u32 ab, u32 n, u32 art);   /* ende() der Treiber dieses Bereichs */
int kdrv_lade(const char *zeile); u32 k_crc32(u32 c, const u8 *p, u32 n); int kdrv_api(FRAME *f, u8 *si, u8 *di); u32 k_cpu(void); u32 kprot(u32 ab, u8 *z, u32 n);
int kdrv_wbereit(int bios, u32 *n); int kdrv_wrw(int bios, u32 lba, u32 n, void *b, int wr); int kdrv_wleeren(int bios); int kdrv_wmeld(int bios);   /* Wechsellaufwerke; BIOS-Fehlercodes */
int kdrv_2f(FRAME *f, u8 *dx, u8 *si, u8 *di, int cf); int kdrv_2fda(int ah); const EBENE *kdrv_wartet(const EBENE *e); u32 kdrv_stand(void); int kdrv_geladen(const char *name);   /* api, 2f: neues CF; wartet: innerste Ebene oberhalb von e, auf der ein Treiber oder das Dateisystem wartet; stand: DMA fremder Kanaele aus, liefert die IRQs der Treiber */
int bes_nimm(u32 art, u32 ab, u32 n, u32 flags, u16 wer, const char *name, const void **hat); int bes_gib(u32 art, u32 ab, u16 wer); int bes_weg(u16 wer); int bes_menge(u16 wer); int bes_geraet(u16 wer, u32 g); int bes_api(FRAME *f, u8 *p);   /* BESITZ.C */
#define KN_STILL 0x80                             /* nur mit dmaan() genommen, dmaaus() gibt es zurueck */
int dos_da(u16 p);                                /* gibt es dieses Programm noch? */
void *kdrv_hol(u32 n, u16 wer); void *k_huelle(void *f); extern int imirq;   /* > 0: ein Interrupt oder Nacharbeit eines Treibers laeuft */
/* FADEN.C */
int faden_lauf(void); void faden_irq(void); int faden_ich(void); const char *faden_name(void); const char *faden_stapel(u32 a); int faden_treiber(u16 wer); const void *faden_wer(void); int faden_kenn(void); void __cdecl faden_ab(void); extern u8 faden_reif;   /* lauf: die DOS-Maschine gibt ab; ich: laeuft gerade ein Faden? */
int kdrv_warteauf(volatile u32 *z, u32 ms); u32 k_ms(void); u32 k_us(void);
/* ZEIT.C */
void zeit_eichen(u32 takte); void zeit_irq0(int pm); void zeit_nach(void); int zeit_will(void); u8 zeit_port(u32 p, int aus, u8 v); void zeit_stand(void); u32 zeit_grenze(void); int zeit_frei(void *v); u32 zeit_halt(void); void zeit_haltauf(u32 n); int zeit_treiber(u16 wer, const u8 *b, u32 n);
#define KB_TREIBER 250                            /* der Kern selbst; darunter je Treiber eine, darueber DPMI-Bloecke */
#define KB_VON(w) (KB_TREIBER - (w))              /* w: 0 = Kern, 1..16 Treiber */
/* TREIBER.C; w: 1.. = Treiber, 0 = Kern */
u16 tr_wer(u32 adresse); u16 tr_rufer(void); const char *tr_name(u16 w); int tr_zwei(u16 w); u16 tr_laed(void); u32 tr_akt(u16 w); int tr_zahl(void); int tr_lies(u32 nr, u8 *p); void tr_busmaster(u32 ort);
const void *tr_gebiet(u32 g, u32 f); int tr_nachlade(u32 g); int __cdecl tr_bieten(u32 g, const void *tab); const void *__cdecl tr_schicht(u32 g, u32 f); int tr_bitte(int art, const void *p, int lw, int *erg); int tr_entlade(const char *name); int tr_schalter(u32 g, const char *zeile); void tr_schluss(u32 art); int tr_faellig(void); void tr_nach(void); void tr_abgezogen(void); void tr_takt(void);
extern u8 tr_offen; int k_struktur(void *z, u32 zn, const void *q, u32 mind);
int kdrv_loese(u32 ab, u32 n, u16 wer); int kdrv_fuer(int art, const void *p, int lw); const void *kdrv_gebiet(u32 g, u32 f); int kdrv_benutzt(u32 ab, u32 n); int kdrv_hatirq(u32 ab, u32 n); void kdrv_dmastill(void);   /* KDRV.C fuer TREIBER.C */
u32 kdrv_pcilies(u32 ort, u32 reg); void kdrv_pcischr(u32 ort, u32 reg, u32 v); void kdrv_tastfat(int an); void kdrv_tasttakt(void); void v86_schluss(u32 art); void v86_neustart(void); void v86_eoi(void);   /* schluss: alles schreiben, Geraete anhalten: 1 Neustart, 2 Aus */
void v86_ffff0(void);
/* GERAET.C */
u32 ger_zahl(void); void ger_suche(void); u32 ger_fuer(u32 art, u32 ab, u16 wer); void ger_nimm(u32 g, u16 wer); int ger_eigen(u32 g); void ger_frei(u32 g); void ger_loesch(u32 g); int ger_api(u32 nr, u8 *p); const void *ger_gebiet(void);
/* PRUEF.C */
extern u8 k_pruef; void pruef_start(void); void pruef_weg(void); int pruef_scheitert(const char *was); int pruef_api(FRAME *f); void pruef_kontext(const char *was, u32 rueck); void pruef_dauer(const char *was, u32 f, u32 us, u32 grenze);
#define SOLL(was) (k_pruef && pruef_scheitert(was))
void kb_free1(u32 phys);
/* XMS.C */
u32 kb_alloc(u32 *seiten, int id); void kb_free(int id); u32 kb_menge(int id); u32 kb_frei(void);   /* Seiten aus dem XMS-Vorrat; *seiten: gewuenscht -> bekommen */
void xms_weg(u16 psp, int da); void xms_vor(u32 stueck); void xms_init(void); u32 kb_kurz(int id, u32 p, u32 n); void hma_c5(void); void xms_ruf(FRAME *f); int int15(FRAME *f);   /* 1 = erledigt */
#endif
