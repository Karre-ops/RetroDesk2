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
typedef struct { u32 boot, ext, conv, len; } KINFO;
#pragma pack(push, 1)
typedef struct {                                  /* Stapel nach ENTRY.ASM isr */
    u32 kgs, kfs, kes, kds, edi, esi, ebp, kesp, ebx, edx, ecx, eax, vec, err, eip, cs, fl, esp, ss, es, ds, fs, gs;
} FRAME;
#pragma pack(pop)
#define F_CF 1
#define F_ZF 0x40
#define F_TF 0x100
#define F_IF 0x200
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
#define PSTUBS  0x800                             /* HLT fuer den Schutzmodus, DPMI.C P_xxx */
#define CBSTUB  0xC00                             /* 16 x HLT: Rueckrufe aus dem V86-Modus (0303h) */
#define ENDCODE 0xC20                             /* INT 21h nach dem Ende eines DPMI-Programms */
#define ENDSTK  0xD00

enum { S_RET, S_20, S_21, S_25, S_26, S_27, S_28, S_29, S_2F, S_15, S_13, S_XMS, S_19, S_IRET, S_NEXT, S_LAND, S_DPMI, S_R2P, S_RMSAVE, S_ZAHL };   /* Stubs */

/* ENTRY.ASM */
extern void k_pgon(u32 cr3, void *idtr); extern void v86_go(FRAME *f); extern void v86_exit(void); extern void k_idle(void); extern void k_ret(FRAME *f);
extern u32 tss[]; extern u32 isrtab[48]; extern u32 go_esp; extern u8 edata, end;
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
u32 k_cr2(void); void k_flush(void);
#pragma aux k_cr2 = "mov eax,cr2" value [eax];
#pragma aux k_flush = "mov eax,cr3" "mov cr3,eax" modify [eax];

/* KMAIN.C */
void kcpy(void *d, const void *s, u32 n); void kset(void *d, u8 v, u32 n); int kcmp(const void *a, const void *b, u32 n);
u32 kslen(const char *s);
void kputs(const char *s); void __cdecl kprintf(const char *fmt, ...); void panik(const char *grund, FRAME *f);
extern KINFO ki; extern u8 *kheap_; u8 *kalloc(u32 n);   /* nur beim Start, wird nie frei */
u32 pg_alloc(void); void pg_free(u32 p); extern u32 pg_frei;
extern int ohnexms;                               /* CONFIG.SYS: RDKERN=NOXMS */
extern u32 xms0, xmsn;                            /* physischer Bereich fuer XMS (Bytes) */
/* V86.C */
void v86_init(void); void v86_int(u8 nr, FRAME *r); void fclr(FRAME *r); void trap(FRAME *f); void v86_wait(void); int v86_stufe(void);
typedef struct { u16 psp; u8 stufe, tief, indos; u32 esp0, go, pmsp; } EBENE;   /* Kernebene, auf der ein Programm gestartet wurde */
void k_ebene(EBENE *e); int k_tiefer(const EBENE *e); void k_basis(FRAME *f, const EBENE *e);
void v86_ruf(u16 cs, u16 ip, FRAME *r, int mitfl, u8 *kop, u32 n);   /* mitfl: Ruecksprung mit IRET; kop: n Worte auf den Stapel */
void setcf(FRAME *f, int an);                     /* CF im gestapelten Flagwort des Aufrufers */
extern u16 bioscs[256], biosip[256];
/* DISK.C */
int bios_rw(int bios, u32 lba, u32 n, void *buf, int wr);   /* 0 = ok, sonst BIOS-Fehler */
int bios_geo(int bios, u32 *spt, u32 *heads);
extern int d_wechsel;                             /* > 0: Fehler 6 (Wechsel) still wiederholen */
extern int d_eigen;                               /* > 0: INT 13h kommt vom Kern selbst */
/* FAT.C */
#define MAXDRV 26
typedef struct {
    u8 da, bios, ft, wechsel; u32 lba0, nsec, spt, heads, spc, fat0, fatsz, nfat, root0, rootn, rootcl, data0, ncl, frei, such, infos;
    u32 serial, zeit, offen; char label[12]; u8 media; char cwd[68]; u32 pn; u8 pt, prf; u32 gen, summe;   /* prf: Datentraeger vor dem naechsten Zugriff vergleichen; gen: zaehlt Wechsel; summe: Bootsektor; pn, pt: Partition (Sektoren, Typ); Diskette: pt = BIOS-Laufwerksart */
} DRV;
extern DRV drv[MAXDRV]; extern int ndrv, bootdrv;
typedef struct { u32 lba; u16 off; u32 start, size; u8 attr; u16 zeit, datum; u8 name[11]; } DENT;   /* gefundener Eintrag */
typedef struct { u8 ref, art, drv, attr, mode, neu; u16 zeit, datum; u32 lba; u16 off; u32 start, size, pos, cl, cli, gen; u8 name[11]; } SFT;   /* art 0 Datei, 1 CON, 2 NUL, 3 AUX, 4 PRN, 5 Netzlaufwerk */
#define MAXSFT 128
extern SFT sft[MAXSFT];
void fat_init(void); void lw_suchen(void); int drv_bereit(int d);       /* 0 oder DOS-Fehler */
int fat_pfad(const char *p, char *voll);          /* nach X:\A\B, gross; Fehler oder 0 */
int fat_such(const char *voll, DENT *e);          /* 0 ok, 2 Datei, 3 Pfad */
int fat_dir(const char *voll, u32 *cl);           /* Ordner -> Startcluster (0 = Wurzel) */
int fat_next(int d, u32 cl, u32 *pos, const u8 *muster, u8 attr, DENT *e);   /* naechster Treffer ab *pos; 18 = keiner */
int fat_open(const char *voll, SFT *s); int fat_neu(const char *voll, u8 attr, SFT *s, int nurneu);
int fat_read(SFT *s, u8 *b, u32 n, u32 *got); int fat_write(SFT *s, const u8 *b, u32 n, u32 *got); int fat_close(SFT *s);
int fat_del(const char *voll); int fat_ren(const char *a, const char *b); int fat_mk(const char *voll); int fat_rm(const char *voll);
int fat_attr(const char *voll, int neu); u32 fat_frei(int d); int fat_flush(int d); void fat_weg(int d); void fat_fcb(const char *n, u8 *fcb);
void fat_bios13(int bios, int art);               /* fremder INT-13h-Zugriff: 1 schreibt (Zwischenspeicher verwerfen), 2 liest (koennte einen Wechsel verbraucht haben) */
int fat_wechsel(int bios);                        /* andere Diskette? 0 dieselbe, 1 andere (alles verworfen), < 0 BIOS-Fehler */
/* DOS.C */
extern u8 aktlw; extern int letztlw; int lw_da(int d);   /* Laufwerk vorhanden, auch Netz und CD */ void dos_next(FRAME *f); void landruf(FRAME *f);
void dos_init(void); void dos_start(void); void int21(FRAME *f); void int2f(FRAME *f); void int20(FRAME *f); void int27(FRAME *f);
void int2526(FRAME *f, int wr); u32 k_datum(void); u32 k_zeit(void);   /* DOS-Formate */
int dos_hol(u16 par, u16 *seg, u16 *gr); int dos_frei(u16 seg); int dos_gr(u16 seg, u16 par, u16 *gr); u16 dos_psp(void); const EBENE *dos_ebene(u16 psp);
/* GERPAR.C */
void dpb_bau(int d, u8 *p); int ioctl_blk(int d, u8 fkt, int fat32, u8 *p);
/* DPMI.C */
void dpmi_vor(void); void dpmi_init(void); void dpmi_melden(FRAME *f); void dpmi_start(FRAME *f); void dpmi_weg(u16 psp); void dpmi_trap(FRAME *f); void dpmi_pruef(FRAME *f);
void dpmi_roh(FRAME *f); void dpmi_cb(FRAME *f, u32 i); int dpmi_irq(FRAME *f, u8 n); int dpmi_tief(u32 *sp); void dpmi_setz(int tief, u32 sp);
u32 dpmi_abbild(u32 phys, u32 n);
/* KDRV.C */
void kdrv_init(void); int kdrv_irq(int irq); int kdrv_platte(int bios); int kdrv_rw(int bios, u32 lba, u32 n, void *b, int wr); int kdrv_13(FRAME *f);
int kdrv_lade(const char *zeile); void kdrv_api(FRAME *f); u32 k_cpu(void); u32 kprot(u32 ab, u8 *z, u32 n);
#define KB_TREIBER 250
void kb_free1(u32 phys);
/* XMS.C */
u32 kb_alloc(u32 *seiten, int id); void kb_free(int id); u32 kb_frei(void);   /* Seiten aus dem XMS-Vorrat; *seiten: gewuenscht -> bekommen */
void xms_init(void); void xms_ruf(FRAME *f); int int15(FRAME *f);   /* 1 = erledigt */
#endif
