/* ATAT.C - ATA.K32 mit eingebauten Stoerungen am DMA (test/treiber32.sh dma). FALL: 1 Probelesen liefert andere Daten, 2 kein Interrupt,
 * 3 ab dem 10. Befehl faengt der Busmaster nicht an, 4 ab dem 10. Befehl lehnt die Platte ab, 5 nur der 10. Befehl scheitert
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2K32.H"
static u32 zahl; static volatile u8 fall = FALL;
static void t_out8(u32 p, u8 v)
{
    if (p == 0x1F7 && (v == 0xC8 || v == 0xCA || v == 0x25 || v == 0x35)) {
        zahl++;
        if (fall == 1) kd_out8(0x1F3, (u8)(kd_in8(0x1F3) + 1));
        if (fall == 2) kd_out8(0x3F6, 2);
        if (fall == 4 && zahl >= 10 || fall == 5 && zahl == 10) v = 0xFF;
    }
    if (fall == 3 && zahl >= 10 && p > 0x400 && (p & 7) == 0) v &= ~1;
    kd_out8(p, v);
}
#define kd_out8 t_out8
#include "../../src/k32/drv/ATA.C"
