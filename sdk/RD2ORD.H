/* RD2ORD.H - Funktionsnummern als Konstanten RDO_<Name> (aus RD2API.H) */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#ifndef RD2ORD_H
#define RD2ORD_H
enum {
#define RDF(n, ret, name, args) RDO_##name = n,
#include "RD2API.H"
#undef RDF
    RDO_TASKENDE = 0x036,   /* kein Aufruf: Zeiger auf RDENDE (unten) */
    RDO_NETHAKEN = 0x143,   /* kein Aufruf: Zeiger auf k_netpause fuer RDTCP.MOD */
    RDO_TASTEN = 0x035,     /* kein Aufruf: Zeiger auf k_tasten (16 Byte, Bit je Scancode) fuer RDUSER KeyState */
    RDO_MAX = 0x160
};
/* Aufgabe beendet: eine Stelle fuer alle, die etwas je Programm halten (reap() in src/kern/TASK.C).
   f: feste Module tragen sich ein (0 RD32, 1 Klang, 2 Druck, 3 frei) und beim Entladen wieder aus; der Ruf kommt, bevor
   Fenster, Dateien und Speicher weg sind, im Zusammenhang eines anderen Programms. kx: Dauerblock von RDKX (Texte, Symbole).
   zahl: je Task ein Zaehler; verwerfbare Module merken sich den Stand und erkennen daran, dass ihr Eintrag einem beendeten
   Programm gehoerte. Bit 15 (RDENDE_STILL): DiskAsk(FALSE), setzt das Programm selbst, RDUSER nimmt es am Programmende weg. */
#define RD_TASKS 12
typedef struct { void (__far __pascal *f[4])(WORD t); void __far *kx; WORD zahl[RD_TASKS]; } RDENDE;
#define RDENDE_STILL 0x8000
#endif
