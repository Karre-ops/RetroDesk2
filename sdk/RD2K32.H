/* RD2K32.H - Treiberschnittstelle des DOS-freien RD2-Kerns, Fassung 1.0 (docs/KERN32.md)
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 *
 * Ein Treiber ist eine Datei NAME.K32: flacher 32-Bit-Code, laeuft im Kern (Ring 0), gebaut mit tools/rdkmod.py. Er liefert
 *     int __cdecl TreiberStart(const KDIENST *d, const char *zeile);      0 = angenommen, sonst Fehler (wird entladen)
 * und meldet dort seine Geraete an. Geladen wird er mit DEVICE=C:\RD2\TREIBER\NAME.K32 PARAMETER in CONFIG.SYS oder zur Laufzeit
 * ueber INT 2Fh AX=D703h. Unter DOS ist dieselbe Zeile harmlos: vorn steht ein DOS-Treiberkopf, der sich sofort wieder abmeldet.
 *
 * Regeln: Interrupts sind im Kern gesperrt und bleiben es, ausser in warteauf() (dort laufen IRQs und andere Behandler weiter).
 * IRQ-Behandler quittieren das Geraet und merken sich etwas, das EOI gibt der Kern. Kein DOS, kein BIOS, keine Gleitkomma-
 * befehle. Fassung: hohes Byte unvertraeglich (ablehnen), niedriges nur Ergaenzungen am Ende; groesse pruefen. */
#ifndef RD2K32_H
#define RD2K32_H
#ifndef K_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#endif
#define KD_FASSUNG 0x0100
#define KP_ISA   1                                /* puffer: unter 16 MB und in einer 64-KB-Seite (ISA-DMA) */
#define KI_TEILEN 1                               /* irqan: Leitung darf geteilt sein (PCI) */
typedef struct { u32 ort; u16 hst, ger; u32 klasse, irq, bar[6]; } KPCI;   /* ort: Bus << 8 | Geraet << 3 | Funktion */
typedef int (__cdecl *KIRQ)(void *g);             /* 1 = war mein Geraet */

typedef struct {                                  /* Platte: Sektoren zu 512 Bytes */
    u32 groesse; void *g; char name[40]; u32 sektoren;
    int (__cdecl *lesen)(void *g, u32 lba, u32 n, void *z);            /* 0 = ok, sonst BIOS-Fehlercode (INT 13h) */
    int (__cdecl *schreiben)(void *g, u32 lba, u32 n, const void *q);
} KPLATTE;
typedef struct {                                  /* Netzkarte (Ethernet) */
    u32 groesse; void *g; char name[40]; u8 mac[6], frei[2];
    int (__cdecl *senden)(void *g, const void *rahmen, u32 n);         /* 0 = ok; ohne Pruefsumme */
} KNETZ;

typedef struct {
    char sig[4];                                  /* "RDKD" */
    u32  fassung, groesse, cpu;                   /* cpu 3..6 */
    void (__cdecl *melde)(const char *f, ...);    /* %s %d %u %x %c; ins Kernprotokoll und auf COM1 */
    void *(__cdecl *hol)(u32 n);                  /* Speicher, mit Nullen gefuellt; 0 = keiner da */
    void (__cdecl *frei)(void *p);
    void *(__cdecl *puffer)(u32 n, u32 *bus, u32 flags);   /* zusammenhaengend fuer DMA, mit Busadresse; zurueck mit frei() */
    void *(__cdecl *abbild)(u32 phys, u32 n);     /* Geraetespeicher (MMIO), ohne Zwischenspeicher */
    int  (__cdecl *irqan)(u32 irq, KIRQ f, void *g, u32 flags);        /* Nummer 1.., 0 = Leitung belegt */
    void (__cdecl *irqaus)(int nr);
    int  (__cdecl *dmaan)(u32 kanal, u32 bus, u32 n, u32 modus);       /* ISA-DMA; modus 48h Speicher -> Geraet, 44h zurueck */
    u32  (__cdecl *dmaaus)(u32 kanal);            /* anhalten; wie viele Bytes noch fehlten */
    void (__cdecl *warte)(u32 us);                /* mindestens so lange, auch im IRQ */
    int  (__cdecl *warteauf)(volatile u32 *z, u32 ms);     /* bis *z != 0 (1) oder die Zeit um ist (0); nicht im IRQ */
    int  (__cdecl *pcisuche)(u32 hst, u32 ger, u32 nr, KPCI *g);       /* nr-tes Geraet, 0 = gefunden; hst FFFFh: ger = Klasse */
    u32  (__cdecl *pcilies)(u32 ort, u32 reg);    /* Doppelwort */
    void (__cdecl *pcischr)(u32 ort, u32 reg, u32 v);
    int  (__cdecl *platte)(const KPLATTE *p);     /* anmelden: BIOS-Nummer 80h.. oder -1 */
    int  (__cdecl *netz)(const KNETZ *n);         /* anmelden: Nummer 0.. oder -1 */
    void (__cdecl *empfang)(int netz, const void *rahmen, u32 n);      /* aus IRQ oder senden(): Rahmen in die Warteschlange */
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
