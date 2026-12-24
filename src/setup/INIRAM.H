/* INIRAM.H - RD2.INI im Speicher statt auf der Installationsdiskette (24.12.2026, Wunsch Karsten: Installation schreibt nicht auf die Disketten).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * RD2SETUP /ERST, Taste I: legt den Text von RD2.INI in einen DOS-Block, der dem Kern gehoert, und endet mit Code 3. Adresse und Laenge
 * stehen im Datenbereich des BIOS fuer Programme (0040:00F0): [0] Kennung, [1] Segment, [2] Laenge. Der Kern liest RD2.INI von dort
 * (pload in FILE.C), INSTALL schreibt sie in den Zielordner, KernHome und ein ausdrueckliches Speichern auf Diskette beenden das.
 * RDFORMAT startet beim Wechsel FAT16/FAT32 den Rechner neu: Der Text steht solange mit im Merker (2. Sektor der Platte). */
#define INIRAM ((WORD __far *)MK_FP(0x40, 0xF0))
#define INIRAM_DA 0x4952
#define MK_INI 120                                /* Merker: WORD Laenge, danach der Text */
