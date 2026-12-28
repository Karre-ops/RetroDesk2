/* RDDISK.H - Laufwerkszugriff ueber RDDISK.MOD (fuer RDFORMAT, RD2SETUP) */
#ifndef RDDISK_H
#define RDDISK_H
#define RDD_INT 2                                 /* ModProc-Nummer: wie int86x, Positivliste */
#define RDD_OFFEN 4                               /* WORD (RDAPI *)(WORD lw): Zahl offener Dateien auf dem Laufwerk (0 = A:) */
#define RDD_XMS 5                                 /* WORD (RDAPI *)(WORD was, DWORD ab, void FAR *p, WORD n): ein Block XMS, 1 = gelungen; geht mit dem Modul wieder weg */
#define RDX_HOLEN 0                               /* n KB holen; 0 auch, wenn der Block schon vergeben ist */
#define RDX_HIN 1                                 /* n Bytes (gerade) von p nach XMS ab "ab" */
#define RDX_HER 2                                 /* und zurueck */
#define RDX_FREI 3
#define RDD_MERKER 3                              /* WORD (RDAPI *)(void): 1 = RDFORMAT /W noetig */
typedef WORD (RDAPI *RDD_MERKER_F)(void);
typedef WORD (RDAPI *RDD_OFFEN_F)(WORD lw);
typedef WORD (RDAPI *RDD_XMS_F)(WORD was, DWORD ab, void FAR *p, WORD n);
typedef WORD (RDAPI *RDD_INT_F)(WORD nr, union REGS FAR *ein, union REGS FAR *aus, struct SREGS FAR *s);
#endif
